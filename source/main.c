/* 3dscontext: the context menu app. It shows the HOME layout (top level and folders, with the icons
 * HOME caches) and opens a menu on Y for the selected title: move it into a folder, or uninstall it.
 *
 * Runs as a CIA on Luma3DS, opened by the background service on Y or from HOME by hand. Every
 * write to the HOME files is preceded by a backup on the SD card and checked by reading it back;
 * a failed write puts the original bytes back.
 */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "amio.h"
#include "core/homelayout.h"
#include "core/smdh.h"
#include "core/store.h"
#include "core/title.h"
#include "fsio.h"
#include "region.h"
#include "sysmod.h"
#include "ui.h"

#ifndef CTX_VERSION
#define CTX_VERSION "dev" /* normally set by the Makefile from the VERSION file */
#endif

#define GRID_COLS 5
#define GRID_ROWS 3
#define CELL_W 64
#define CELL_H 62
#define GRID_Y0 26
#define VISIBLE (GRID_COLS * GRID_ROWS)
#define ITEMS_MAX (HL_SLOTS * 2 + HL_FOLDERS)
#define HIDDEN_MAX 64
#define LIST_PAGE 5
#define LINE 30.0f /* height of one line of the system font at scale 1 */

typedef enum { ST_LOADING, ST_BROWSE, ST_MENU, ST_PICK, ST_CONFIRM, ST_WORK, ST_DONE, ST_RESTART, ST_REBOOT, ST_ERROR } State;

typedef struct {
    bool is_folder;
    uint64_t tid;
    int folder; /* index of the folder itself */
    const NameEntry *nm;
} Item;

typedef struct {
    State state, after_error;
    bool quit, dirty;
    bool restart_pending; /* the layout on the card is newer than what HOME holds: leaving the app restarts the console */
    char msg[256], detail[200], backup[96];

    const Region *region;
    HomeFs fs;
    uint8_t *launcher, *save, *cached;
    size_t ll, sl, dl;
    uint8_t *new_l, *new_s;
    NameDB *names;
    Installed inst;
    bool have_inst;

    Item *items;
    size_t nitems;
    HlFolder folders[HL_FOLDERS];
    size_t nfolders;
    int level; /* -1 top level, else the folder being shown */
    int sel, scroll, back_sel;
    bool icons_dirty;
    UiIcon *icons[VISIBLE], *big;
    bool has_icon[VISIBLE], has_big;

    uint64_t hidden[HIDDEN_MAX]; /* titles uninstalled in this session: HOME drops them on its own later */
    size_t nhidden;

    int menu_focus;
    int pick[HL_FOLDERS + 1]; /* folder indexes offered by the move screen, -1 = top level */
    size_t npick;
    int pick_focus, pick_scroll;

    /* details of the title the menu is open for */
    uint64_t tid;
    TitleKind kind;
    uint8_t media;
    bool installed, rom_known;
    char name[NAME_MAX_BYTES], product[16], rom[256];
    UnPlan plan;
    bool opt_ticket, opt_rom;

    DaemonState daemon;
    uint32_t daemon_rc;
    u64 reboot_at;
    u32 reboot_rc;
} App;

static App g_app; /* off the 3DS main thread stack, which is small */
static Item g_items[ITEMS_MAX];
static HlCell g_cells[ITEMS_MAX];
static NameDB g_names;

/* ---- helpers ------------------------------------------------------------------------- */

static void fail_msg(App *a, State next, const char *msg)
{
    snprintf(a->msg, sizeof a->msg, "%s", msg);
    a->after_error = next;
    a->state = ST_ERROR;
}

static bool hit(const touchPosition *t, float x, float y, float w, float h)
{
    return t->px >= x && t->px < x + w && t->py >= y && t->py < y + h;
}

static void draw(App *a);

static void progress(App *a, const char *what)
{
    snprintf(a->msg, sizeof a->msg, "%s", what);
    State prev = a->state;
    a->state = ST_WORK;
    draw(a);
    a->state = prev;
}

static bool is_hidden(const App *a, uint64_t tid)
{
    for (size_t i = 0; i < a->nhidden; i++)
        if (a->hidden[i] == tid) return true;
    return false;
}

static const char *folder_name(const App *a, int idx)
{
    for (size_t i = 0; i < a->nfolders; i++)
        if (a->folders[i].idx == idx) return a->folders[i].name;
    return "?";
}

static int folder_count(const App *a, int idx)
{
    for (size_t i = 0; i < a->nfolders; i++)
        if (a->folders[i].idx == idx) return a->folders[i].count;
    return 0;
}

static void item_name(const App *a, const Item *it, char *out, size_t cap)
{
    if (it->is_folder) snprintf(out, cap, "%s", folder_name(a, it->folder));
    else if (it->nm) snprintf(out, cap, "%s", it->nm->name);
    else snprintf(out, cap, "%08X%08X", (unsigned)(it->tid >> 32), (unsigned)it->tid);
}

/* ---- the list on screen -------------------------------------------------------------- */

static void clamp_view(App *a)
{
    if (a->sel >= (int)a->nitems) a->sel = (int)a->nitems - 1;
    if (a->sel < 0) a->sel = 0;
    int row = a->sel / GRID_COLS, rows = ((int)a->nitems + GRID_COLS - 1) / GRID_COLS;
    if (row < a->scroll) a->scroll = row;
    if (row >= a->scroll + GRID_ROWS) a->scroll = row - GRID_ROWS + 1;
    if (a->scroll > rows - GRID_ROWS) a->scroll = rows - GRID_ROWS;
    if (a->scroll < 0) a->scroll = 0;
    a->icons_dirty = true;
}

static void build_view(App *a)
{
    a->nfolders = hl_folders(a->launcher, a->save, a->folders, HL_FOLDERS);
    if (a->level >= 0 && folder_name(a, a->level)[0] == '?') a->level = -1; /* the folder went away */
    size_t n = a->level < 0 ? hl_top(a->launcher, a->save, g_cells, ITEMS_MAX)
                            : hl_in_folder(a->launcher, a->save, a->level, g_cells, ITEMS_MAX);
    a->nitems = 0;
    for (size_t i = 0; i < n; i++) {
        const HlCell *c = &g_cells[i];
        if (!c->is_folder && is_hidden(a, c->tid)) continue;
        g_items[a->nitems++] = (Item){c->is_folder, c->tid, c->folder, c->is_folder ? NULL : namedb_find(a->names, c->tid)};
    }
    a->items = g_items;
    clamp_view(a);
}

static bool block_of(const App *a, const Item *it, const uint8_t **block)
{
    if (it->is_folder || !it->nm) return false;
    size_t off = it->nm->cache_idx * SMDH_SIZE;
    if (off + SMDH_SIZE > a->dl || !smdh_valid(a->cached + off)) return false;
    *block = a->cached + off + SMDH_ICON_LARGE;
    return true;
}

static void refresh_icons(App *a)
{
    for (int v = 0; v < VISIBLE; v++) {
        size_t idx = (size_t)a->scroll * GRID_COLS + (size_t)v;
        const uint8_t *blk;
        a->has_icon[v] = idx < a->nitems && a->icons[v] && block_of(a, &a->items[idx], &blk);
        if (a->has_icon[v]) ui_icon_set(a->icons[v], blk, 48);
    }
    const uint8_t *blk;
    a->has_big = a->nitems && a->big && block_of(a, &a->items[a->sel], &blk);
    if (a->has_big) ui_icon_set(a->big, blk, 48);
    a->icons_dirty = false;
}

/* ---- loading ------------------------------------------------------------------------- */

static void load_all(App *a)
{
    /* The saves are open only while reading: if HOME resumed while this app held them, it could not
     * open its own and would abort. */
    Result rc = fsio_open(&a->fs, a->region);
    if (R_FAILED(rc)) {
        snprintf(a->msg, sizeof a->msg, "Could not open the HOME Menu saves (error 0x%08lX). This build is for the %s region: install the CIA that matches the console.",
                 (unsigned long)rc, a->region->name);
        a->after_error = ST_ERROR; /* fatal: leaving the screen exits the app */
        a->state = ST_ERROR;
        return;
    }
    uint8_t *cache = NULL;
    size_t cl = 0, bad = 0;
    struct {
        FS_Archive ar;
        const char *path;
        uint8_t **buf;
        size_t *len;
        size_t *bad;
    } files[] = {
        {a->fs.sys, "/Launcher.dat", &a->launcher, &a->ll, NULL},
        {a->fs.ext, "/SaveData.dat", &a->save, &a->sl, NULL},
        {a->fs.ext, "/Cache.dat", &cache, &cl, NULL},
        {a->fs.ext, "/CacheD.dat", &a->cached, &a->dl, &bad}, /* some blocks are unreadable on some consoles: their icons stay blank */
    };
    const char *failed = NULL;
    for (size_t i = 0; i < sizeof files / sizeof *files && !failed; i++) {
        rc = fsio_read_all(files[i].ar, files[i].path, files[i].buf, files[i].len, files[i].bad);
        if (R_FAILED(rc)) failed = files[i].path + 1;
    }
    fsio_close(&a->fs);
    if (failed) {
        snprintf(a->msg, sizeof a->msg, "Could not read %s (error 0x%08lX).", failed, (unsigned long)rc);
        a->after_error = ST_ERROR;
        a->state = ST_ERROR;
        free(cache);
        return;
    }
    a->new_l = malloc(HL_LAUNCHER_SIZE);
    a->new_s = malloc(HL_SAVEDATA_SIZE);
    if (a->ll != HL_LAUNCHER_SIZE || a->sl != HL_SAVEDATA_SIZE || !a->new_l || !a->new_s) {
        free(cache);
        fail_msg(a, ST_ERROR, "The HOME Menu files have an unexpected size. Nothing was changed.");
        return;
    }
    memset(&g_names, 0, sizeof g_names);
    a->names = &g_names;
    namedb_load_cache(a->names, cache, cl, a->cached, a->dl);
    free(cache);

    a->have_inst = R_SUCCEEDED(amio_init()) && amio_list(&a->inst);
    uint32_t rc2 = 0;
    a->daemon = daemon_start(&rc2);
    a->daemon_rc = rc2;

    for (int v = 0; v < VISIBLE; v++) a->icons[v] = ui_icon_new();
    a->big = ui_icon_new();
    a->level = -1;
    build_view(a);
    a->state = ST_BROWSE;
    if (!hl_valid(a->launcher, a->ll, a->save, a->sl)) {
        snprintf(a->msg, sizeof a->msg, "The HOME layout looks inconsistent. You can look around, but moving is switched off.");
        a->after_error = ST_BROWSE;
        a->state = ST_ERROR;
    }
}

/* ---- writing ------------------------------------------------------------------------- */

static FS_Archive archive_of(const App *a, StoreFile f) { return f == STORE_LAUNCHER ? a->fs.sys : a->fs.ext; }
static const char *path_of(StoreFile f) { return f == STORE_LAUNCHER ? "/Launcher.dat" : "/SaveData.dat"; }

static int store_read(void *ctx, StoreFile f, uint64_t off, uint8_t *buf, size_t len)
{
    return (int)fsio_read_at(archive_of(ctx, f), path_of(f), off, buf, len);
}

static int store_write(void *ctx, StoreFile f, uint64_t off, const uint8_t *buf, size_t len)
{
    return (int)fsio_write_at(archive_of(ctx, f), path_of(f), off, buf, len);
}

static int store_commit(void *ctx, StoreFile f) { return (int)fsio_commit(archive_of(ctx, f)); }

static bool save_backup(App *a)
{
    char p[160];
    if (!backup_dir_new(a->backup, sizeof a->backup)) return false;
    snprintf(p, sizeof p, "%s/Launcher.dat", a->backup);
    if (!sd_write(p, a->launcher, a->ll)) return false;
    snprintf(p, sizeof p, "%s/SaveData.dat", a->backup);
    return sd_write(p, a->save, a->sl);
}

/* Replace the live layout with (to_l, to_s): backup, write, read back, undo on any failure. */
static bool apply_layout(App *a, const uint8_t *to_l, const uint8_t *to_s)
{
    progress(a, "Saving a backup...");
    if (!save_backup(a)) { fail_msg(a, ST_BROWSE, "Could not save a backup on the SD card. Nothing was changed."); return false; }

    progress(a, "Writing the HOME layout...");
    Result orc = fsio_open(&a->fs, a->region);
    if (R_FAILED(orc)) {
        snprintf(a->msg, sizeof a->msg, "Could not open the HOME Menu saves for writing (error 0x%08lX). Nothing was changed.", (unsigned long)orc);
        a->after_error = ST_BROWSE;
        a->state = ST_ERROR;
        return false;
    }
    Store st = {a, store_read, store_write, store_commit};
    int err = 0;
    StoreStatus res = store_apply_layout(&st, a->launcher, a->save, to_l, to_s, &err);
    fsio_close(&a->fs);
    if (res == STORE_WRITE_FAILED) {
        snprintf(a->msg, sizeof a->msg, "Writing failed (error 0x%08lX). The original layout was put back.", (unsigned long)err);
        a->after_error = ST_BROWSE;
        a->state = ST_ERROR;
        return false;
    }
    if (res == STORE_VERIFY_FAILED) { fail_msg(a, ST_BROWSE, "The written layout did not read back the same. The original layout was put back."); return false; }

    memcpy(a->launcher, to_l, HL_LAUNCHER_SIZE);
    memcpy(a->save, to_s, HL_SAVEDATA_SIZE);
    a->dirty = true;
    aptSetHomeAllowed(false); /* HOME would write its own copy of the layout over ours */
    return true;
}

static void start_reboot(App *a)
{
    Result rc = ptmSysmInit();
    if (R_SUCCEEDED(rc)) rc = PTMSYSM_RebootAsync(0);
    a->reboot_rc = (u32)rc;
    a->reboot_at = osGetTime();
    a->state = ST_REBOOT;
}

/* ---- the actions --------------------------------------------------------------------- */

static void do_move(App *a, int folder)
{
    const Item *it = &a->items[a->sel];
    memcpy(a->new_l, a->launcher, HL_LAUNCHER_SIZE);
    memcpy(a->new_s, a->save, HL_SAVEDATA_SIZE);
    HlStatus st = hl_move(a->new_l, a->ll, a->new_s, a->sl, it->tid, folder);
    if (st != HL_OK) { fail_msg(a, ST_BROWSE, hl_status_text(st)); return; }
    char name[NAME_MAX_BYTES], where[64];
    item_name(a, it, name, sizeof name);
    snprintf(where, sizeof where, "%s", folder < 0 ? "the top level" : folder_name(a, folder));
    if (!apply_layout(a, a->new_l, a->new_s)) return;
    a->restart_pending = true;
    build_view(a);
    snprintf(a->msg, sizeof a->msg, "Moved %s to %s. HOME has to restart to show it.", name, where);
    a->state = ST_RESTART;
}

static void do_uninstall(App *a)
{
    progress(a, "Uninstalling...");
    size_t failed = 0;
    Result first = 0;
    for (size_t i = 0; i < a->plan.n; i++) {
        UnStep s = a->plan.steps[i];
        s.ticket = a->opt_ticket;
        Result rc = amio_delete(&s);
        if (R_SUCCEEDED(rc)) continue;
        if (i == 0) { /* the title itself stayed: stop before touching anything else */
            snprintf(a->msg, sizeof a->msg, "Could not uninstall %s (error 0x%08lX). Nothing was removed.", a->name, (unsigned long)rc);
            a->after_error = ST_BROWSE;
            a->state = ST_ERROR;
            return;
        }
        if (!failed) first = rc;
        failed++;
    }
    char extra[64] = "";
    if (a->opt_rom && a->rom_known)
        snprintf(extra, sizeof extra, remove(a->rom) == 0 ? " The ROM file was deleted." : " The ROM file could not be deleted.");
    if (a->nhidden < HIDDEN_MAX) a->hidden[a->nhidden++] = a->tid;
    if (a->have_inst) { /* what is installed changed */
        amio_free(&a->inst);
        a->have_inst = amio_list(&a->inst);
    }
    build_view(a);
    if (failed) snprintf(a->msg, sizeof a->msg, "Removed %s, but %zu related item(s) could not be removed (error 0x%08lX).%s", a->name, failed, (unsigned long)first, extra);
    else snprintf(a->msg, sizeof a->msg, "Removed %s. Its save data was kept.%s", a->name, extra);
    a->state = ST_DONE;
}

/* What the menu needs to know about the selected title: where it is installed, what it is. */
static void resolve_details(App *a)
{
    const Item *it = &a->items[a->sel];
    a->tid = it->tid;
    item_name(a, it, a->name, sizeof a->name);
    a->installed = a->have_inst && title_media(a->tid, a->inst.sd, a->inst.nsd, a->inst.nand, a->inst.nnand, &a->media);
    a->product[0] = '\0';
    a->rom[0] = '\0';
    a->rom_known = false;
    char raw[256] = "";
    bool has_raw = false;
    if (a->installed) {
        amio_product_code(a->media, a->tid, a->product);
        if (strncmp(a->product, "CTR-H-", 6) == 0 && (uint32_t)(a->tid >> 32) == 0x00040000)
            has_raw = amio_rom_text(a->media, a->tid, raw, sizeof raw);
    }
    a->kind = title_kind(a->tid, a->product, has_raw ? raw : NULL);
    if (a->kind == TK_FORWARDER) {
        char clean[256];
        if (rom_path_clean(raw, strlen(raw), clean, sizeof clean)) {
            FILE *f = fopen(clean, "rb"); /* only offer a ROM that is really there */
            if (f) {
                fclose(f);
                snprintf(a->rom, sizeof a->rom, "%s", clean);
                a->rom_known = true;
            }
        }
    }
}

static void open_menu(App *a)
{
    if (!a->nitems || a->items[a->sel].is_folder) return;
    resolve_details(a);
    a->menu_focus = 0;
    a->state = ST_MENU;
}

static void open_pick(App *a)
{
    a->npick = 0;
    if (a->level >= 0) a->pick[a->npick++] = -1;
    for (size_t i = 0; i < a->nfolders; i++)
        if (a->folders[i].idx != a->level) a->pick[a->npick++] = a->folders[i].idx;
    if (!a->npick) {
        fail_msg(a, ST_MENU, "There is no folder yet. Make one in HOME first (hold a title and choose a folder), then come back.");
        return;
    }
    a->pick_focus = a->pick_scroll = 0;
    a->state = ST_PICK;
}

static void open_confirm(App *a)
{
    if (!title_removable(a->kind)) { fail_msg(a, ST_MENU, title_refusal(a->kind)); return; }
    if (!a->have_inst) { fail_msg(a, ST_MENU, "The list of installed titles could not be read, so uninstalling is switched off."); return; }
    if (!a->installed) { fail_msg(a, ST_MENU, "This title is not installed (HOME still lists it). Nothing to remove."); return; }
    a->opt_ticket = title_tickets_default(a->kind);
    a->opt_rom = false;
    if (!uninstall_plan(&a->plan, a->kind, a->tid, a->inst.sd, a->inst.nsd, a->inst.nand, a->inst.nnand, a->opt_ticket)) {
        fail_msg(a, ST_MENU, "Could not work out how to remove this title.");
        return;
    }
    a->state = ST_CONFIRM;
}

/* ---- update -------------------------------------------------------------------------- */

/* Leave the app. After a move HOME would write its old copy of the layout back when it resumes, so leaving
 * means restarting the console instead: the change is never undone by leaving "for later". */
static void leave(App *a)
{
    if (a->restart_pending) {
        start_reboot(a);
        return;
    }
    if (a->dirty) aptSetHomeAllowed(true);
    a->quit = true;
}

static void move_sel(App *a, int d)
{
    if (!a->nitems) return;
    a->sel += d;
    clamp_view(a);
}

static void update_browse(App *a, u32 down, const touchPosition *t)
{
    if (down & KEY_RIGHT) move_sel(a, 1);
    if (down & KEY_LEFT) move_sel(a, -1);
    if (down & KEY_DOWN) move_sel(a, GRID_COLS);
    if (down & KEY_UP) move_sel(a, -GRID_COLS);
    if (down & KEY_R) move_sel(a, VISIBLE);
    if (down & KEY_L) move_sel(a, -VISIBLE);
    if (down & KEY_TOUCH) {
        for (int v = 0; v < VISIBLE; v++) {
            size_t idx = (size_t)a->scroll * GRID_COLS + (size_t)v;
            float x = (float)((v % GRID_COLS) * CELL_W), y = (float)(GRID_Y0 + (v / GRID_COLS) * CELL_H);
            if (idx < a->nitems && hit(t, x, y, CELL_W, CELL_H)) {
                if ((int)idx == a->sel && a->items[idx].is_folder) down |= KEY_A; /* a second tap on a folder opens it */
                a->sel = (int)idx;
                clamp_view(a);
            }
        }
    }
    if ((down & KEY_A) && a->nitems && a->items[a->sel].is_folder) {
        a->back_sel = a->sel;
        a->level = a->items[a->sel].folder;
        a->sel = a->scroll = 0;
        build_view(a);
    }
    if (down & KEY_Y) open_menu(a);
    if (down & KEY_B) {
        if (a->level >= 0) {
            a->level = -1;
            a->sel = a->back_sel;
            build_view(a);
        } else {
            leave(a);
        }
    }
    if (down & KEY_START) leave(a);
}

static void update_menu(App *a, u32 down, const touchPosition *t)
{
    if (down & KEY_DOWN) a->menu_focus = (a->menu_focus + 1) % 3;
    if (down & KEY_UP) a->menu_focus = (a->menu_focus + 2) % 3;
    int act = -1;
    if (down & KEY_A) act = a->menu_focus;
    if (down & KEY_TOUCH)
        for (int i = 0; i < 3; i++)
            if (hit(t, 60, 70 + (float)i * 48, 200, 38)) act = a->menu_focus = i;
    if (down & (KEY_B | KEY_Y)) act = 2;
    if (act == 0) open_pick(a);
    else if (act == 1) open_confirm(a);
    else if (act == 2) a->state = ST_BROWSE;
}

static void update_pick(App *a, u32 down, const touchPosition *t)
{
    int n = (int)a->npick;
    if (down & KEY_DOWN) a->pick_focus = (a->pick_focus + 1) % n;
    if (down & KEY_UP) a->pick_focus = (a->pick_focus + n - 1) % n;
    if (down & KEY_R) a->pick_focus = a->pick_focus + LIST_PAGE < n ? a->pick_focus + LIST_PAGE : n - 1;
    if (down & KEY_L) a->pick_focus = a->pick_focus - LIST_PAGE > 0 ? a->pick_focus - LIST_PAGE : 0;
    if (a->pick_focus < a->pick_scroll) a->pick_scroll = a->pick_focus;
    if (a->pick_focus >= a->pick_scroll + LIST_PAGE) a->pick_scroll = a->pick_focus - LIST_PAGE + 1;
    bool go = down & KEY_A;
    if (down & KEY_TOUCH)
        for (int i = 0; i < LIST_PAGE && a->pick_scroll + i < n; i++)
            if (hit(t, 20, 34 + (float)i * 36, 280, 32)) {
                go = a->pick_focus == a->pick_scroll + i;
                a->pick_focus = a->pick_scroll + i;
            }
    if (go) do_move(a, a->pick[a->pick_focus]);
    else if (down & KEY_B) a->state = ST_MENU;
}

static void update_confirm(App *a, u32 down, const touchPosition *t)
{
    if (down & KEY_X) a->opt_ticket = !a->opt_ticket;
    if ((down & KEY_Y) && a->rom_known) a->opt_rom = !a->opt_rom;
    if (down & KEY_TOUCH) {
        if (hit(t, 20, 150, 280, 24)) a->opt_ticket = !a->opt_ticket;
        if (a->rom_known && hit(t, 20, 176, 280, 24)) a->opt_rom = !a->opt_rom;
    }
    if (down & KEY_A) do_uninstall(a);
    else if (down & KEY_B) a->state = ST_MENU;
}

static void update(App *a, u32 down, const touchPosition *t)
{
    switch (a->state) {
    case ST_BROWSE: update_browse(a, down, t); break;
    case ST_MENU: update_menu(a, down, t); break;
    case ST_PICK: update_pick(a, down, t); break;
    case ST_CONFIRM: update_confirm(a, down, t); break;
    case ST_DONE:
        if (down & (KEY_A | KEY_B)) a->state = ST_BROWSE;
        break;
    case ST_RESTART:
        if (down & KEY_A) start_reboot(a);
        else if (down & KEY_B) a->state = ST_BROWSE;
        break;
    case ST_ERROR:
        if (down & (KEY_A | KEY_B)) {
            if (a->after_error == ST_ERROR) a->quit = true;
            else a->state = a->after_error;
        }
        break;
    case ST_REBOOT:
        if (osGetTime() - a->reboot_at > 6000) {
            snprintf(a->msg, sizeof a->msg, "The restart request was not accepted (0x%08lX). Restart the console by hand (power menu) to show the change.", (unsigned long)a->reboot_rc);
            a->restart_pending = false; /* nothing more to do from here: let the app be left, HOME unlocked */
            a->after_error = ST_BROWSE;
            a->state = ST_ERROR;
        }
        break;
    default: break;
    }
    if (a->icons_dirty) refresh_icons(a);
}

/* ---- drawing ------------------------------------------------------------------------- */

static void draw_folder_glyph(float x, float y, int count)
{
    ui_rrect(x + 6, y + 4, 52, 42, 7, COL_WARN);
    ui_rrect(x + 6, y + 1, 22, 10, 4, COL_WARN);
    char n[12];
    snprintf(n, sizeof n, "%d", count);
    ui_text_center(x + 32, y + 12, 0.6f, COL_ON_ACCENT, n);
}

static void draw_grid(App *a)
{
    char name[NAME_MAX_BYTES];
    for (int v = 0; v < VISIBLE; v++) {
        size_t idx = (size_t)a->scroll * GRID_COLS + (size_t)v;
        if (idx >= a->nitems) break;
        const Item *it = &a->items[idx];
        float x = (float)((v % GRID_COLS) * CELL_W), y = (float)(GRID_Y0 + (v / GRID_COLS) * CELL_H);
        if ((int)idx == a->sel) {
            ui_rrect(x + 1, y, CELL_W - 2, CELL_H - 2, 8, COL_ACCENT);
            ui_rrect(x + 3, y + 2, CELL_W - 6, CELL_H - 6, 6, COL_CARD);
        }
        if (it->is_folder) draw_folder_glyph(x, y, folder_count(a, it->folder));
        else if (a->has_icon[v]) ui_icon_draw(a->icons[v], x + 8, y + 2, 1.0f);
        else ui_rrect(x + 8, y + 2, 48, 48, 6, COL_MUTED);
        item_name(a, it, name, sizeof name);
        ui_text(x + 3, y + 46, 0.36f, COL_FG, name, CELL_W - 6);
    }
}

static const char *daemon_text(const App *a)
{
    switch (a->daemon) {
    case DAEMON_RUNNING: return "Background service: running";
    case DAEMON_LAUNCHED: return "Background service: started";
    case DAEMON_NOT_INSTALLED: return "Background service: not installed";
    case DAEMON_FAILED: return "Background service: could not start";
    }
    return "";
}

static void draw_details(const App *a)
{
    ui_header("3dscontext", "v" CTX_VERSION);
    if (!a->nitems) {
        ui_text_center(200, 100, 0.6f, COL_FG_MUTED, "Nothing here");
        return;
    }
    const Item *it = &a->items[a->sel];
    char name[NAME_MAX_BYTES], line[96];
    item_name(a, it, name, sizeof name);
    ui_card(20, 48, 112, 112);
    if (it->is_folder) draw_folder_glyph(38, 66, folder_count(a, it->folder));
    else if (a->has_big) ui_icon_draw(a->big, 28, 56, 2.0f);
    ui_text_wrap(148, 44, 240, 0.62f, COL_FG, name);
    if (it->is_folder) {
        snprintf(line, sizeof line, "Folder, %d title(s). A opens it.", folder_count(a, it->folder));
        ui_text(148, 104, 0.45f, COL_FG_MUTED, line, 240);
    } else {
        snprintf(line, sizeof line, "%s", title_kind_name(title_kind(it->tid, NULL, NULL)));
        ui_text(148, 104, 0.45f, COL_FG_MUTED, line, 240);
        snprintf(line, sizeof line, "ID %016llX", (unsigned long long)it->tid);
        ui_text(148, 122, 0.4f, COL_FG_MUTED, line, 240);
        snprintf(line, sizeof line, "In: %s", a->level < 0 ? "top level" : folder_name(a, a->level));
        ui_text(148, 140, 0.4f, COL_FG_MUTED, line, 240);
    }
    ui_text(20, 176, 0.42f, a->daemon == DAEMON_FAILED || a->daemon == DAEMON_NOT_INSTALLED ? COL_WARN : COL_FG_MUTED, daemon_text(a), 360);
    ui_text(20, 196, 0.42f, COL_FG_MUTED, "Y: menu for the selected title   A: open folder", 360);
    ui_text(20, 214, 0.42f, COL_FG_MUTED, a->level < 0 ? "B / START: exit" : "B: back to the top level   START: exit", 360);
}

static void draw_browse(App *a)
{
    ui_begin();
    ui_top();
    draw_details(a);
    ui_bottom();
    char head[96];
    snprintf(head, sizeof head, "%s", a->level < 0 ? "HOME" : folder_name(a, a->level));
    ui_text(8, 2, 0.55f, COL_FG, head, 220);
    char pos[32];
    snprintf(pos, sizeof pos, "%zu / %zu", a->nitems ? (size_t)a->sel + 1 : 0, a->nitems);
    ui_text(250, 5, 0.42f, COL_FG_MUTED, pos, 66);
    draw_grid(a);
    ui_text(8, 220, 0.4f, COL_FG_MUTED, "Y: context menu", 150);
    ui_end();
}

static void draw_menu(App *a)
{
    ui_begin();
    ui_top();
    draw_details(a);
    ui_bottom();
    ui_card(30, 8, 260, 222);
    ui_text(44, 14, 0.5f, COL_FG, a->name, 232);
    char line[80];
    snprintf(line, sizeof line, "%s", title_kind_name(a->kind));
    ui_text(44, 36, 0.4f, COL_FG_MUTED, line, 232);
    ui_button(60, 70, 200, 38, "Move to folder", a->menu_focus == 0, false);
    ui_button(60, 118, 200, 38, "Uninstall", a->menu_focus == 1, false);
    ui_button(60, 166, 200, 38, "Cancel", a->menu_focus == 2, false);
    ui_end();
}

static void draw_pick(App *a)
{
    ui_begin();
    ui_top();
    draw_details(a);
    ui_bottom();
    ui_text(20, 6, 0.5f, COL_FG, "Move to which folder?", 280);
    for (int i = 0; i < LIST_PAGE && a->pick_scroll + i < (int)a->npick; i++) {
        int k = a->pick_scroll + i, f = a->pick[k];
        char line[96];
        if (f < 0) snprintf(line, sizeof line, "Top level");
        else snprintf(line, sizeof line, "%s (%d)", folder_name(a, f), folder_count(a, f));
        float y = 34 + (float)i * 36;
        if (k == a->pick_focus) ui_rrect(17, y - 3, 286, 38, 9, COL_ACCENT);
        ui_rrect(20, y, 280, 32, 7, COL_MUTED);
        ui_text(30, y + 3, 0.55f, COL_FG, line, 260);
    }
    ui_text(20, 220, 0.4f, COL_FG_MUTED, "A: move here   B: back", 280);
    ui_end();
}

static void draw_confirm(App *a)
{
    ui_begin();
    ui_top();
    draw_details(a);
    ui_bottom();
    char line[200];
    ui_text(16, 4, 0.5f, COL_DANGER, "Uninstall this title?", 290);
    ui_text(16, 26, 0.5f, COL_FG, a->name, 290);
    snprintf(line, sizeof line, "%s, installed on the %s.", title_kind_name(a->kind), a->media == MEDIA_NAND ? "console memory" : "SD card");
    ui_text(16, 48, 0.4f, COL_FG_MUTED, line, 290);
    if (a->plan.extras) snprintf(line, sizeof line, "Removes the title and %zu update / add-on item(s).", a->plan.extras);
    else snprintf(line, sizeof line, "Removes the title.");
    ui_text(16, 66, 0.4f, COL_FG, line, 290);
    if (a->kind == TK_DSIWARE) ui_text(16, 84, 0.4f, COL_WARN, "DSiWare keeps its save inside the title: it goes too.", 290);
    else ui_text(16, 84, 0.4f, COL_FG_MUTED, "Save data is kept, so a reinstall picks up where you were.", 290);
    if (a->kind == TK_FORWARDER && a->rom_known) {
        ui_text(16, 104, 0.36f, COL_FG_MUTED, a->rom + 5, 290); /* without "sdmc:" */
    } else if (a->kind == TK_FORWARDER) {
        ui_text(16, 104, 0.36f, COL_FG_MUTED, "The ROM it starts could not be found on the SD card.", 290);
    }
    snprintf(line, sizeof line, "[%c] X: also delete the ticket", a->opt_ticket ? 'x' : ' ');
    ui_text(20, 150, 0.45f, a->opt_ticket ? COL_WARN : COL_FG, line, 280);
    if (a->rom_known) {
        snprintf(line, sizeof line, "[%c] Y: also delete the ROM file", a->opt_rom ? 'x' : ' ');
        ui_text(20, 176, 0.45f, a->opt_rom ? COL_WARN : COL_FG, line, 280);
    }
    ui_button(20, 204, 130, 28, "A: Uninstall", false, true);
    ui_button(170, 204, 130, 28, "B: Cancel", false, false);
    ui_end();
}

static void draw_message(App *a, const char *title, u32 color, const char *hint)
{
    ui_begin();
    ui_top();
    ui_header("3dscontext", "v" CTX_VERSION);
    ui_bottom();
    ui_card(10, 14, 300, 200);
    ui_text(22, 22, 0.6f, color, title, 276);
    ui_text_wrap(22, 56, 276, 0.45f, COL_FG, a->msg);
    ui_text(22, 190, 0.4f, COL_FG_MUTED, hint, 276);
    ui_end();
}

static void draw(App *a)
{
    switch (a->state) {
    case ST_LOADING: snprintf(a->msg, sizeof a->msg, "Reading the HOME Menu..."); draw_message(a, "Loading", COL_FG, ""); break;
    case ST_BROWSE: draw_browse(a); break;
    case ST_MENU: draw_menu(a); break;
    case ST_PICK: draw_pick(a); break;
    case ST_CONFIRM: draw_confirm(a); break;
    case ST_WORK: draw_message(a, "Working", COL_FG, "Please wait. Do not turn the console off."); break;
    case ST_DONE: draw_message(a, "Done", COL_ACCENT, "A / B: continue"); break;
    case ST_RESTART: draw_message(a, "Restart needed", COL_WARN, "A: restart now   B: later (it restarts when you leave)"); break;
    case ST_REBOOT: snprintf(a->msg, sizeof a->msg, "Restarting the console..."); draw_message(a, "Restarting", COL_FG, ""); break;
    case ST_ERROR: draw_message(a, "Notice", COL_DANGER, a->after_error == ST_ERROR ? "A / B: exit" : "A / B: continue"); break;
    }
}

int main(void)
{
    App *a = &g_app;
    mkdir("sdmc:/3ds", 0777); /* the service keeps its log and heartbeat here; a fresh SD card has neither folder */
    mkdir("sdmc:/3ds/3dscontext", 0777);
    if (!ui_init()) return 1;
    a->region = region_detect();
    a->state = ST_LOADING;
    draw(a);
    load_all(a);

    while (aptMainLoop() && !a->quit) {
        hidScanInput();
        u32 down = hidKeysDown();
        touchPosition t;
        hidTouchRead(&t);
        update(a, down, &t);
        draw(a);
    }

    if (a->dirty) aptSetHomeAllowed(true);
    for (int v = 0; v < VISIBLE; v++) ui_icon_free(a->icons[v]);
    ui_icon_free(a->big);
    if (a->have_inst) amio_free(&a->inst);
    amio_exit();
    free(a->launcher);
    free(a->save);
    free(a->cached);
    free(a->new_l);
    free(a->new_s);
    ui_exit();
    return 0;
}
