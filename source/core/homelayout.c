#include "homelayout.h"

#include <stdlib.h>
#include <string.h>

#include "smdh.h"

#define L_CARD 0x2
#define L_FOLDER_POS 0x11DC
#define L_FOLDER_NAMES 0x1560

typedef struct {
    size_t titles, pos, fidx;
} FileMap;

static const FileMap MAP[2] = {{0x8, 0xD9A, 0x106A}, {0x8, 0xCB0, 0xF80}}; /* Launcher.dat, SaveData.dat */

typedef struct {
    uint8_t *b[2];
} Files;

static uint64_t tid_at(const Files *f, int x, int i) { return rd64(f->b[x] + MAP[x].titles + 8 * (size_t)i); }
static int pos_at(const Files *f, int x, int i) { return rd16s(f->b[x] + MAP[x].pos + 2 * (size_t)i); }
static int fol_at(const Files *f, int x, int i) { return (int8_t)f->b[x][MAP[x].fidx + (size_t)i]; }
static bool placed(const Files *f, int x, int i) { return tid_at(f, x, i) != TID_EMPTY && pos_at(f, x, i) >= 0; }
static void set_pos(Files *f, int x, int i, int v) { wr16(f->b[x] + MAP[x].pos + 2 * (size_t)i, (int16_t)v); }
static void set_fol(Files *f, int x, int i, int v) { f->b[x][MAP[x].fidx + (size_t)i] = (uint8_t)(int8_t)v; }

static int folder_pos(const Files *f, int idx) { return rd16s(f->b[0] + L_FOLDER_POS + 2 * (size_t)idx); }

/* UTF-16LE folder name to UTF-8 (BMP only, as HOME limits names to 16 characters). */
static void folder_name(const Files *f, int idx, char *out, size_t cap)
{
    const uint8_t *p = f->b[0] + L_FOLDER_NAMES + HL_FOLDER_NAME_BYTES * (size_t)idx;
    size_t n = 0;
    for (size_t i = 0; i < HL_FOLDER_NAME_BYTES / 2; i++) {
        unsigned c = (unsigned)(p[2 * i] | p[2 * i + 1] << 8);
        if (!c) break;
        if (c < 0x80) {
            if (n + 1 < cap) out[n++] = (char)c;
        } else if (c < 0x800) {
            if (n + 2 < cap) {
                out[n++] = (char)(0xC0 | c >> 6);
                out[n++] = (char)(0x80 | (c & 0x3F));
            }
        } else if (n + 3 < cap) {
            out[n++] = (char)(0xE0 | c >> 12);
            out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[n++] = (char)(0x80 | (c & 0x3F));
        }
    }
    out[n] = '\0';
}

static bool folder_exists(const Files *f, int idx)
{
    if (idx < 0 || idx >= HL_FOLDERS || folder_pos(f, idx) < 0) return false;
    const uint8_t *p = f->b[0] + L_FOLDER_NAMES + HL_FOLDER_NAME_BYTES * (size_t)idx;
    return p[0] || p[1]; /* an empty name means unused */
}

static int folder_count(const Files *f, int idx)
{
    int n = 0;
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++)
            n += placed(f, x, i) && fol_at(f, x, i) == idx;
    return n;
}

static int cmp_cell(const void *a, const void *b)
{
    const HlCell *x = a, *y = b;
    if (x->pos != y->pos) return x->pos - y->pos;
    return (x->is_folder > y->is_folder) - (x->is_folder < y->is_folder);
}

static size_t gather(const Files *f, int folder, bool with_folders, HlCell *out, size_t cap)
{
    size_t n = 0;
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS && n < cap; i++)
            if (placed(f, x, i) && fol_at(f, x, i) == folder)
                out[n++] = (HlCell){false, tid_at(f, x, i), folder, pos_at(f, x, i)};
    for (int i = 0; with_folders && i < HL_FOLDERS && n < cap; i++)
        if (folder_exists(f, i)) out[n++] = (HlCell){true, 0, i, folder_pos(f, i)};
    qsort(out, n, sizeof *out, cmp_cell);
    return n;
}

size_t hl_top(const uint8_t *launcher, const uint8_t *save, HlCell *out, size_t cap)
{
    Files f = {{(uint8_t *)launcher, (uint8_t *)save}};
    return gather(&f, -1, true, out, cap);
}

size_t hl_in_folder(const uint8_t *launcher, const uint8_t *save, int folder, HlCell *out, size_t cap)
{
    Files f = {{(uint8_t *)launcher, (uint8_t *)save}};
    return folder < 0 ? 0 : gather(&f, folder, false, out, cap);
}

size_t hl_folders(const uint8_t *launcher, const uint8_t *save, HlFolder *out, size_t cap)
{
    Files f = {{(uint8_t *)launcher, (uint8_t *)save}};
    size_t n = 0;
    for (int i = 0; i < HL_FOLDERS && n < cap; i++) {
        if (!folder_exists(&f, i)) continue;
        out[n].idx = i;
        out[n].pos = folder_pos(&f, i);
        out[n].count = folder_count(&f, i);
        folder_name(&f, i, out[n].name, sizeof out[n].name);
        n++;
    }
    for (size_t i = 1; i < n; i++) { /* by cell */
        HlFolder x = out[i];
        size_t j = i;
        while (j > 0 && out[j - 1].pos > x.pos) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = x;
    }
    return n;
}

int hl_folder_of(const uint8_t *launcher, const uint8_t *save, uint64_t tid)
{
    Files f = {{(uint8_t *)launcher, (uint8_t *)save}};
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++)
            if (placed(&f, x, i) && tid_at(&f, x, i) == tid) return fol_at(&f, x, i);
    return -2;
}

static bool valid(const Files *f)
{
    static bool top[HL_SLOTS * 2 + HL_FOLDERS + 1];
    static uint8_t occ[HL_FOLDERS][HL_SLOTS * 2 / 8]; /* slots taken inside each folder, one bit each */
    int used[HL_FOLDERS] = {0};
    memset(top, 0, sizeof top);
    memset(occ, 0, sizeof occ);
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++) {
            if (!placed(f, x, i)) continue;
            int pos = pos_at(f, x, i), fo = fol_at(f, x, i);
            if (fo < -1 || fo >= HL_FOLDERS || (fo >= 0 && !folder_exists(f, fo))) return false;
            if (pos >= HL_SLOTS * 2) return false;
            if (fo < 0) {
                if (top[pos]) return false; /* two titles in one cell */
                top[pos] = true;
            } else {
                if (occ[fo][pos / 8] >> (pos % 8) & 1) return false;
                occ[fo][pos / 8] |= (uint8_t)(1u << (pos % 8));
                used[fo]++;
            }
        }
    for (int i = 0; i < HL_FOLDERS; i++) {
        if (!folder_exists(f, i)) continue;
        int pos = folder_pos(f, i);
        if (pos >= HL_SLOTS * 2 || top[pos]) return false;
        top[pos] = true;
    }
    for (int fo = 0; fo < HL_FOLDERS; fo++) /* packed from 0: slots 0..n-1 all taken */
        for (int k = 0; k < used[fo]; k++)
            if (!(occ[fo][k / 8] >> (k % 8) & 1)) return false;
    return true;
}

bool hl_valid(const uint8_t *launcher, size_t launcher_len, const uint8_t *save, size_t save_len)
{
    if (launcher_len != HL_LAUNCHER_SIZE || save_len != HL_SAVEDATA_SIZE) return false;
    Files f = {{(uint8_t *)launcher, (uint8_t *)save}};
    return valid(&f);
}

static int free_top_cell(const Files *f)
{
    static bool used[HL_SLOTS * 2 + 1];
    memset(used, 0, sizeof used);
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++)
            if (placed(f, x, i) && fol_at(f, x, i) < 0) used[pos_at(f, x, i)] = true;
    for (int i = 0; i < HL_FOLDERS; i++)
        if (folder_exists(f, i)) used[folder_pos(f, i)] = true;
    int card = f->b[0][L_CARD] | f->b[0][L_CARD + 1] << 8; /* HOME draws the game card in this cell */
    if (card <= HL_SLOTS * 2) used[card] = true;
    for (int c = 0; c < HL_SLOTS; c++)
        if (!used[c]) return c;
    return -1;
}

static HlStatus move_in(uint8_t *wl, uint8_t *ws, uint8_t *launcher, uint8_t *save, uint64_t tid, int folder);

HlStatus hl_move(uint8_t *launcher, size_t launcher_len, uint8_t *save, size_t save_len, uint64_t tid, int folder)
{
    if (launcher_len != HL_LAUNCHER_SIZE || save_len != HL_SAVEDATA_SIZE) return HL_BAD_SIZE;
    uint8_t *wl = malloc(HL_LAUNCHER_SIZE + HL_SAVEDATA_SIZE); /* work copies, off the stack and out of the static memory of the service */
    if (!wl) return HL_INVALID;
    uint8_t *ws = wl + HL_LAUNCHER_SIZE;
    HlStatus res = move_in(wl, ws, launcher, save, tid, folder);
    free(wl);
    return res;
}

static HlStatus move_in(uint8_t *wl, uint8_t *ws, uint8_t *launcher, uint8_t *save, uint64_t tid, int folder)
{
    memcpy(wl, launcher, HL_LAUNCHER_SIZE);
    memcpy(ws, save, HL_SAVEDATA_SIZE);
    Files f = {{wl, ws}};
    if (!valid(&f)) return HL_INVALID;

    int fx = -1, fi = -1;
    for (int x = 0; x < 2 && fx < 0; x++)
        for (int i = 0; i < HL_SLOTS; i++)
            if (placed(&f, x, i) && tid_at(&f, x, i) == tid) {
                fx = x;
                fi = i;
                break;
            }
    if (fx < 0) return HL_NOT_FOUND;
    int from = fol_at(&f, fx, fi), from_pos = pos_at(&f, fx, fi);
    if (from == folder) return HL_SAME_FOLDER;
    if (folder < -1 || folder >= HL_FOLDERS || (folder >= 0 && !folder_exists(&f, folder))) return HL_NO_SUCH_FOLDER;

    int to_pos;
    if (folder >= 0) {
        int n = folder_count(&f, folder);
        if (n >= HL_FOLDER_CAP) return HL_FOLDER_FULL;
        to_pos = n;
    } else {
        to_pos = free_top_cell(&f);
        if (to_pos < 0) return HL_TOP_FULL;
    }

    set_fol(&f, fx, fi, folder);
    set_pos(&f, fx, fi, to_pos);
    if (from >= 0) {
        for (int x = 0; x < 2; x++) /* close the gap left in the old folder */
            for (int i = 0; i < HL_SLOTS; i++)
                if (placed(&f, x, i) && fol_at(&f, x, i) == from && pos_at(&f, x, i) > from_pos)
                    set_pos(&f, x, i, pos_at(&f, x, i) - 1);
        if (folder_count(&f, from) == 0) { /* HOME removes a folder when its last title leaves */
            wr16(wl + L_FOLDER_POS + 2 * (size_t)from, -1);
            memset(wl + L_FOLDER_NAMES + HL_FOLDER_NAME_BYTES * (size_t)from, 0, HL_FOLDER_NAME_BYTES);
        }
    }
    if (!valid(&f)) return HL_INVALID;
    memcpy(launcher, wl, HL_LAUNCHER_SIZE);
    memcpy(save, ws, HL_SAVEDATA_SIZE);
    return HL_OK;
}

const char *hl_status_text(HlStatus s)
{
    switch (s) {
    case HL_OK: return "Done";
    case HL_BAD_SIZE: return "The HOME files have an unexpected size";
    case HL_INVALID: return "The HOME layout looks inconsistent, nothing was changed";
    case HL_NOT_FOUND: return "This title is not in the HOME layout";
    case HL_SAME_FOLDER: return "The title is already there";
    case HL_NO_SUCH_FOLDER: return "That folder does not exist";
    case HL_FOLDER_FULL: return "That folder is full";
    case HL_TOP_FULL: return "There is no free cell on the top level";
    }
    return "Unknown error";
}
