#include "menu.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../amio.h"
#include "../core/homelayout.h"
#include "../core/ovmenu.h"
#include "../core/store.h"
#include "../core/title.h"
#include "../fsio.h"
#include "home.h"
#include "service.h"

#define IDLE_MS 90000 /* HOME stays frozen while the menu is up: give it back after this long with no key */
#define HIDDEN_MAX 64
#define CELLS_MAX (OM_MAX_ITEMS + HL_FOLDERS)

typedef struct {
    HomeData home;
    Installed inst;
    bool amio_up, have_inst;
    OmItem *items;
    HlCell *cells;
    OmFolder folders[OM_MAX_FOLDERS];
    size_t nfolders;
    uint64_t hidden[HIDDEN_MAX]; /* titles removed in this session: HOME drops their icons when it runs again */
    size_t nhidden;
    /* what the last OMA_DETAILS found out, used by the uninstall that may follow */
    uint8_t *undo_l, *undo_s; /* the layout before a move, until the restart that makes it final is on its way */
    bool pending;             /* a move is written and HOME has not restarted yet */
    bool app_loaded;          /* a game or app is loaded: it must not be uninstalled from under itself */
    TitleKind kind;
    uint8_t media;
    UnPlan plan;
    char rom[256];
    bool rom_known;
} Session;

static Session S;

static int64_t now_ms(void) { return (int64_t)(svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000)); }

static bool is_hidden(uint64_t tid)
{
    for (size_t i = 0; i < S.nhidden; i++)
        if (S.hidden[i] == tid) return true;
    return false;
}

static void title_label(uint64_t tid, char *out, size_t cap)
{
    const NameEntry *nm = namedb_find(S.home.names, tid);
    if (nm) snprintf(out, cap, "%.*s", (int)cap - 1, nm->name);
    else snprintf(out, cap, "%08X%08X", (unsigned)(tid >> 32), (unsigned)tid);
}

static void rebuild_folders(void)
{
    HlFolder hf[HL_FOLDERS];
    size_t n = hl_folders(S.home.launcher, S.home.save, hf, HL_FOLDERS);
    S.nfolders = n < OM_MAX_FOLDERS ? n : OM_MAX_FOLDERS;
    for (size_t i = 0; i < S.nfolders; i++) {
        snprintf(S.folders[i].label, OM_LABEL, "%s", hf[i].name);
        S.folders[i].idx = hf[i].idx;
        S.folders[i].count = hf[i].count;
    }
}

static const OmFolder *folder_by_idx(int idx)
{
    for (size_t i = 0; i < S.nfolders; i++)
        if (S.folders[i].idx == idx) return &S.folders[i];
    return NULL;
}

/* The items of one level, and the name to show for it. */
static size_t rebuild_items(int level, char *level_name, size_t cap)
{
    size_t n = level < 0 ? hl_top(S.home.launcher, S.home.save, S.cells, CELLS_MAX)
                         : hl_in_folder(S.home.launcher, S.home.save, level, S.cells, CELLS_MAX);
    size_t out = 0;
    for (size_t i = 0; i < n && out < OM_MAX_ITEMS; i++) {
        const HlCell *c = &S.cells[i];
        OmItem *it = &S.items[out];
        memset(it, 0, sizeof *it);
        if (c->is_folder) {
            const OmFolder *fo = folder_by_idx(c->folder);
            it->is_folder = true;
            it->folder = c->folder;
            snprintf(it->label, OM_LABEL, "%.32s (%d)", fo ? fo->label : "?", fo ? fo->count : 0);
        } else {
            if (is_hidden(c->tid)) continue;
            it->tid = c->tid;
            title_label(c->tid, it->label, OM_LABEL);
        }
        out++;
    }
    const OmFolder *cur = level >= 0 ? folder_by_idx(level) : NULL;
    snprintf(level_name, cap, "%s", cur ? cur->label : "HOME");
    return out;
}

/* ---- what an uninstall would do ---------------------------------------------------------- */

static void ensure_titles(void)
{
    if (S.amio_up) return;
    S.amio_up = R_SUCCEEDED(amio_init());
    S.have_inst = S.amio_up && amio_list(&S.inst);
}

static void resolve_details(uint64_t tid, OmDetails *d)
{
    memset(d, 0, sizeof *d);
    ensure_titles();
    bool installed = S.have_inst && title_media(tid, S.inst.sd, S.inst.nsd, S.inst.nand, S.inst.nnand, &S.media);
    char product[16] = "", raw[256] = "";
    bool has_raw = false;
    if (installed) {
        amio_product_code(S.media, tid, product);
        if (strncmp(product, "CTR-H-", 6) == 0 && (uint32_t)(tid >> 32) == 0x00040000) has_raw = amio_rom_text(S.media, tid, raw, sizeof raw);
    }
    S.kind = title_kind(tid, product, has_raw ? raw : NULL);
    S.rom[0] = '\0';
    S.rom_known = false;
    if (S.kind == TK_FORWARDER) {
        char clean[256];
        if (rom_path_clean(raw, strlen(raw), clean, sizeof clean)) {
            FILE *f = fopen(clean, "rb"); /* only offer a ROM that is really there */
            if (f) {
                fclose(f);
                snprintf(S.rom, sizeof S.rom, "%s", clean);
                S.rom_known = true;
            }
        }
    }
    snprintf(d->kind, sizeof d->kind, "%s", title_kind_name(S.kind));
    snprintf(d->media, sizeof d->media, "%s", S.media == MEDIA_NAND ? "console memory" : "SD card");
    if (!title_removable(S.kind)) {
        snprintf(d->note, sizeof d->note, "%s", title_refusal(S.kind));
        return;
    }
    if (!S.have_inst) {
        snprintf(d->note, sizeof d->note, "The list of installed titles could not be read, so uninstalling is switched off.");
        return;
    }
    if (!installed) {
        snprintf(d->note, sizeof d->note, "This title is not installed (HOME still lists it). Nothing to remove.");
        return;
    }
    if (S.app_loaded) {
        snprintf(d->note, sizeof d->note, "A game or app is loaded. Close it first, then uninstall.");
        return;
    }
    d->tickets_default = title_tickets_default(S.kind);
    if (!uninstall_plan(&S.plan, S.kind, tid, S.inst.sd, S.inst.nsd, S.inst.nand, S.inst.nnand, d->tickets_default)) {
        snprintf(d->note, sizeof d->note, "Could not work out how to remove this title.");
        return;
    }
    d->removable = true;
    d->extras = (int)S.plan.extras;
    d->dsiware = S.kind == TK_DSIWARE;
    if (S.rom_known) snprintf(d->rom, sizeof d->rom, "%.*s", (int)sizeof d->rom - 1, S.rom + 5); /* without "sdmc:" */
}

static void do_uninstall(const OmAction *a, char *msg, size_t cap)
{
    char name[OM_LABEL];
    title_label(a->tid, name, sizeof name);
    size_t failed = 0;
    Result first = 0;
    for (size_t i = 0; i < S.plan.n; i++) {
        UnStep st = S.plan.steps[i];
        st.ticket = a->ticket;
        Result rc = amio_delete(&st);
        if (R_SUCCEEDED(rc)) continue;
        if (i == 0) { /* the title itself stayed: stop before touching anything else */
            snprintf(msg, cap, "Could not uninstall %s (error 0x%08lX). Nothing was removed.", name, (unsigned long)rc);
            return;
        }
        if (!failed) first = rc;
        failed++;
    }
    char extra[64] = "";
    if (a->rom && S.rom_known) snprintf(extra, sizeof extra, remove(S.rom) == 0 ? " The ROM file was deleted." : " The ROM file could not be deleted.");
    if (S.nhidden < HIDDEN_MAX) S.hidden[S.nhidden++] = a->tid;
    if (failed) snprintf(msg, cap, "Removed %s, but %u related item(s) could not be removed (error 0x%08lX).%s", name, (unsigned)failed, (unsigned long)first, extra);
    else snprintf(msg, cap, "Removed %s. Its save data was kept.%s", name, extra);
}

/* ---- moving a title -------------------------------------------------------------------- */

static int st_read(void *ctx, StoreFile f, uint64_t off, uint8_t *buf, size_t len)
{
    const HomeFs *fs = ctx;
    return (int)fsio_read_at(f == STORE_LAUNCHER ? fs->sys : fs->ext, f == STORE_LAUNCHER ? "/Launcher.dat" : "/SaveData.dat", off, buf, len);
}

static int st_write(void *ctx, StoreFile f, uint64_t off, const uint8_t *buf, size_t len)
{
    const HomeFs *fs = ctx;
    return (int)fsio_write_at(f == STORE_LAUNCHER ? fs->sys : fs->ext, f == STORE_LAUNCHER ? "/Launcher.dat" : "/SaveData.dat", off, buf, len);
}

static int st_commit(void *ctx, StoreFile f)
{
    const HomeFs *fs = ctx;
    return (int)fsio_commit(f == STORE_LAUNCHER ? fs->sys : fs->ext);
}

/* Backup, write the changed bytes, read them back, undo on any failure. @return true when HOME's files now hold the move. */
static bool do_move(const OmAction *a, char *msg, size_t cap)
{
    uint8_t *nl = malloc(HL_LAUNCHER_SIZE), *ns = malloc(HL_SAVEDATA_SIZE);
    if (!nl || !ns) {
        free(nl);
        free(ns);
        snprintf(msg, cap, "Out of memory. Nothing was changed.");
        return false;
    }
    memcpy(nl, S.home.launcher, HL_LAUNCHER_SIZE);
    memcpy(ns, S.home.save, HL_SAVEDATA_SIZE);
    bool ok = false;
    if (!S.pending && !S.undo_l) { /* one copy is enough: a second move before the restart goes on from the first */
        S.undo_l = malloc(HL_LAUNCHER_SIZE + HL_SAVEDATA_SIZE);
        if (S.undo_l) {
            S.undo_s = S.undo_l + HL_LAUNCHER_SIZE;
            memcpy(S.undo_l, S.home.launcher, HL_LAUNCHER_SIZE);
            memcpy(S.undo_s, S.home.save, HL_SAVEDATA_SIZE);
        }
    }
    if (!S.undo_l) {
        free(nl);
        free(ns);
        snprintf(msg, cap, "Out of memory. Nothing was changed.");
        return false;
    }
    HlStatus st = hl_move(nl, HL_LAUNCHER_SIZE, ns, HL_SAVEDATA_SIZE, a->tid, a->folder);
    if (st != HL_OK) {
        snprintf(msg, cap, "%s", hl_status_text(st));
    } else {
        char dir[96], p[160];
        bool saved = backup_dir_new(dir, sizeof dir);
        if (saved) {
            snprintf(p, sizeof p, "%s/Launcher.dat", dir);
            saved = sd_write(p, S.home.launcher, HL_LAUNCHER_SIZE);
            snprintf(p, sizeof p, "%s/SaveData.dat", dir);
            saved = saved && sd_write(p, S.home.save, HL_SAVEDATA_SIZE);
        }
        HomeFs fs;
        Result orc = saved ? fsio_open(&fs, S.home.region) : 0;
        if (!saved) {
            snprintf(msg, cap, "Could not save a backup on the SD card. Nothing was changed.");
        } else if (R_FAILED(orc)) {
            snprintf(msg, cap, "Could not open the HOME saves for writing (0x%08lX). Nothing was changed.", (unsigned long)orc);
        } else {
            Store store = {&fs, st_read, st_write, st_commit};
            int err = 0;
            StoreStatus res = store_apply_layout(&store, S.home.launcher, S.home.save, nl, ns, &err);
            fsio_close(&fs);
            if (res == STORE_OK) {
                memcpy(S.home.launcher, nl, HL_LAUNCHER_SIZE);
                memcpy(S.home.save, ns, HL_SAVEDATA_SIZE);
                S.pending = true;
                ok = true;
            } else if (res == STORE_WRITE_FAILED) {
                snprintf(msg, cap, "Writing failed (0x%08lX). It tried to put the original layout back; a copy is in the backup folder.", (unsigned long)err);
            } else {
                snprintf(msg, cap, "The written layout did not read back the same. It tried to put the original layout back; a copy is in the backup folder.");
            }
        }
    }
    free(nl);
    free(ns);
    return ok;
}

/* Put the layout from before the move back, so what is on the card is what HOME holds in memory. */
static bool undo_move(void)
{
    if (!S.pending || !S.undo_l) return true;
    HomeFs fs;
    if (R_FAILED(fsio_open(&fs, S.home.region))) return false;
    Store store = {&fs, st_read, st_write, st_commit};
    int err = 0;
    bool ok = store_apply_layout(&store, S.home.launcher, S.home.save, S.undo_l, S.undo_s, &err) == STORE_OK;
    fsio_close(&fs);
    if (ok) {
        memcpy(S.home.launcher, S.undo_l, HL_LAUNCHER_SIZE);
        memcpy(S.home.save, S.undo_s, HL_SAVEDATA_SIZE);
        S.pending = false;
    }
    return ok;
}

/* Ask for a restart while HOME is still frozen, so it never gets to write its own copy of the layout back. The system
 * tells the service to stop when it shuts down: answer that instead of sleeping through it. */
static bool restart_console(void)
{
    Result rc = ptmSysmInit();
    if (R_SUCCEEDED(rc)) rc = PTMSYSM_RebootAsync(0);
    if (R_FAILED(rc)) return false;
    for (int i = 0; i < 300 && !service_stopping(); i++) svcSleepThread(100 * 1000 * 1000LL); /* up to 30 s */
    return true;
}

/* Leaving with a move that HOME has not seen: restart, and if the console does not go down put the old layout
 * back, because the moment HOME thaws it holds the old one and may write it. @return the sentence for the screen
 * when something went wrong, else NULL. */
static const char *settle_pending(void)
{
    if (!S.pending) return NULL;
    if (restart_console() && service_stopping()) return NULL; /* the system is going down */
    if (undo_move()) return "The console did not restart, so the move was undone. Nothing changed.";
    return "The console did not restart and the move could not be undone. HOME may undo it by itself: restart the console by hand.";
}

/* ---- the session ----------------------------------------------------------------------- */

typedef struct {
    uint32_t prev;
    int64_t down[12], rep[12];
} Keys;

/* The keys pressed since the last call, plus a repeat for the direction keys and the shoulders held down. */
static uint32_t keys_pressed(Keys *k, int64_t now)
{
    uint32_t held = overlay_pad(), pressed = held & ~k->prev;
    for (int i = 0; i < 12; i++) {
        uint32_t b = 1u << i;
        if (pressed & b) {
            k->down[i] = k->rep[i] = now;
        } else if ((held & b) && (b & (OMK_UP | OMK_DOWN | OMK_L | OMK_R)) && now - k->down[i] > 350 && now - k->rep[i] > 90) {
            pressed |= b;
            k->rep[i] = now;
        }
    }
    k->prev = held;
    return pressed;
}

static void show(OvMenu *m, const Overlay *ov, const char *text)
{
    ovmenu_message(m, text, false);
    ovmenu_draw(m, &ov->bottom);
}

void menu_session(Overlay *ov, bool app_loaded)
{
    memset(&S, 0, sizeof S);
    S.app_loaded = app_loaded;
    OvMenu m;
    Keys keys = {.prev = overlay_pad()};
    char err[160];

    if (home_load(&S.home, err, sizeof err)) {
        ovmenu_init(&m, NULL, 0, NULL, 0, -1, "HOME");
        ovmenu_message(&m, err, false);
        ovmenu_draw(&m, &ov->bottom);
        for (int64_t t0 = now_ms(); now_ms() - t0 < 15000;) {
            svcSleepThread(16 * 1000 * 1000LL);
            if (keys_pressed(&keys, now_ms()) & (OMK_A | OMK_B)) break;
        }
        return;
    }
    S.items = malloc(sizeof *S.items * OM_MAX_ITEMS);
    S.cells = malloc(sizeof *S.cells * CELLS_MAX);
    if (!S.items || !S.cells) {
        free(S.items);
        free(S.cells);
        home_free(&S.home);
        ovmenu_init(&m, NULL, 0, NULL, 0, -1, "HOME");
        ovmenu_message(&m, "Out of memory. Nothing was changed.", false);
        ovmenu_draw(&m, &ov->bottom);
        svcSleepThread(3000 * 1000 * 1000LL);
        return;
    }

    char level_name[OM_LABEL];
    rebuild_folders();
    size_t n = rebuild_items(-1, level_name, sizeof level_name);
    ovmenu_init(&m, S.items, n, S.folders, S.nfolders, -1, level_name);
    ovmenu_draw(&m, &ov->bottom);

    int64_t last_input = now_ms();
    bool running = true;
    while (running) {
        svcSleepThread(16 * 1000 * 1000LL);
        int64_t now = now_ms();
        uint32_t pressed = keys_pressed(&keys, now);
        if (service_stopping()) break; /* the system is shutting down: thaw and let it */
        if (!pressed) {
            if (now - last_input > IDLE_MS) break;
            continue;
        }
        last_input = now;
        OmAction a = ovmenu_key(&m, pressed);
        switch (a.kind) {
        case OMA_NONE: break;
        case OMA_CLOSE: running = false; break;
        case OMA_OPEN_FOLDER:
        case OMA_TOP: {
            int level = a.kind == OMA_TOP ? -1 : a.folder;
            size_t cnt = rebuild_items(level, level_name, sizeof level_name);
            ovmenu_set_items(&m, S.items, cnt, level, level_name);
            break;
        }
        case OMA_DETAILS: {
            show(&m, ov, "Reading what is installed...");
            OmDetails d;
            resolve_details(a.tid, &d);
            ovmenu_details(&m, &d);
            break;
        }
        case OMA_UNINSTALL: {
            char msg[160];
            show(&m, ov, "Uninstalling...");
            do_uninstall(&a, msg, sizeof msg);
            size_t cnt = rebuild_items(m.level, level_name, sizeof level_name);
            ovmenu_set_items(&m, S.items, cnt, m.level, level_name);
            ovmenu_message(&m, msg, false);
            break;
        }
        case OMA_MOVE: {
            char msg[160];
            show(&m, ov, "Moving...");
            if (do_move(&a, msg, sizeof msg)) {
                char name[OM_LABEL], where[OM_LABEL];
                title_label(a.tid, name, sizeof name);
                const OmFolder *fo = a.folder >= 0 ? folder_by_idx(a.folder) : NULL;
                snprintf(where, sizeof where, "%s", a.folder < 0 ? "the top level" : fo ? fo->label : "the folder");
                snprintf(msg, sizeof msg, "Moved %s to %s. HOME has to restart to show it.", name, where);
                rebuild_folders();
                size_t cnt = rebuild_items(m.level, level_name, sizeof level_name);
                ovmenu_set_items(&m, S.items, cnt, m.level, level_name);
                ovmenu_message(&m, msg, true);
            } else {
                ovmenu_message(&m, msg, false);
            }
            break;
        }
        case OMA_RESTART: {
            show(&m, ov, "Restarting...");
            const char *bad = settle_pending();
            if (bad) ovmenu_message(&m, bad, false);
            break;
        }
        }
        ovmenu_draw(&m, &ov->bottom);
    }

    const char *bad = settle_pending(); /* closed by the idle timer, START or the system with a move still pending */
    if (bad) {
        ovmenu_message(&m, bad, false);
        ovmenu_draw(&m, &ov->bottom);
        svcSleepThread(4000 * 1000 * 1000LL); /* long enough to read before HOME thaws */
    }
    free(S.undo_l);
    if (S.amio_up) {
        if (S.have_inst) amio_free(&S.inst);
        amio_exit();
    }
    free(S.items);
    free(S.cells);
    home_free(&S.home);
}
