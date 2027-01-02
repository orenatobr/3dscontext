/* Host tests for the portable core. Run with `make -C tests test`.
 * Set CTX_FIXTURE_DIR to a folder holding a real Launcher.dat and SaveData.dat to also check them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "fb.h"
#include "homelayout.h"
#include "ovmenu.h"
#include "probe.h"
#include "smdh.h"
#include "store.h"
#include "title.h"
#include "trigger.h"

static int g_checks, g_failed;

#define CHECK(cond) \
    do { \
        g_checks++; \
        if (!(cond)) { \
            g_failed++; \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

/* ---- synthetic HOME files ------------------------------------------------------------ */

static uint8_t L[HL_LAUNCHER_SIZE], S[HL_SAVEDATA_SIZE];
static const size_t T[2] = {0x8, 0x8}, P[2] = {0xD9A, 0xCB0}, F[2] = {0x106A, 0xF80};
#define FOLDER_POS 0x11DC
#define FOLDER_NAMES 0x1560

static void put16(uint8_t *p, int v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((unsigned)v >> 8); }

static void blank(int card_cell)
{
    memset(L, 0, sizeof L);
    memset(S, 0, sizeof S);
    uint8_t *b[2] = {L, S};
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++) {
            memset(b[x] + T[x] + 8 * (size_t)i, 0xFF, 8);
            put16(b[x] + P[x] + 2 * (size_t)i, -1);
            b[x][F[x] + (size_t)i] = 0xFF;
        }
    for (int i = 0; i < HL_FOLDERS; i++) put16(L + FOLDER_POS + 2 * i, -1);
    put16(L + 2, card_cell);
}

static void put(int file, int slot, uint64_t tid, int folder, int pos)
{
    uint8_t *b = file ? S : L;
    for (int i = 0; i < 8; i++) b[T[file] + 8 * (size_t)slot + (size_t)i] = (uint8_t)(tid >> (8 * i));
    put16(b + P[file] + 2 * (size_t)slot, pos);
    b[F[file] + (size_t)slot] = (uint8_t)(int8_t)folder;
}

static void mkfolder(int idx, const char *utf16_ascii_or_wide, int pos)
{
    put16(L + FOLDER_POS + 2 * idx, pos);
    const char *s = utf16_ascii_or_wide;
    for (int i = 0; s[i]; i++) put16(L + FOLDER_NAMES + HL_FOLDER_NAME_BYTES * (size_t)idx + 2 * (size_t)i, (unsigned char)s[i]);
}

#define GAME(n) (0x0004000000000100ULL + ((uint64_t)(n) << 8))

/* Top level: cells 0, 2 (card at 1) hold G1 and G2; folder "GBA" at cell 3 holds G3, G4, G5 (slots 0..2);
 * folder "DS" at cell 4 holds G6 (SaveData) and a system app (Launcher) at slot 0..1. */
static void sample(void)
{
    blank(1);
    put(1, 0, GAME(1), -1, 0);
    put(1, 1, GAME(2), -1, 2);
    mkfolder(0, "GBA", 3);
    put(1, 2, GAME(3), 0, 0);
    put(1, 3, GAME(4), 0, 1);
    put(1, 4, GAME(5), 0, 2);
    mkfolder(1, "DS", 4);
    put(1, 5, GAME(6), 1, 0);
    put(0, 0, 0x00040010000A1000ULL, 1, 1);
}

static int folder_at(uint64_t tid) { return hl_folder_of(L, S, tid); }
static int pos_of(uint64_t tid, int folder)
{
    HlCell c[HL_SLOTS * 2 + HL_FOLDERS];
    size_t n = folder < 0 ? hl_top(L, S, c, sizeof c / sizeof *c) : hl_in_folder(L, S, folder, c, sizeof c / sizeof *c);
    for (size_t i = 0; i < n; i++)
        if (!c[i].is_folder && c[i].tid == tid) return c[i].pos;
    return -99;
}

static void test_reading(void)
{
    sample();
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
    HlCell top[16];
    size_t n = hl_top(L, S, top, 16);
    CHECK(n == 4); /* G1, G2, GBA, DS */
    CHECK(!top[0].is_folder && top[0].tid == GAME(1) && top[0].pos == 0);
    CHECK(!top[1].is_folder && top[1].tid == GAME(2) && top[1].pos == 2);
    CHECK(top[2].is_folder && top[2].folder == 0 && top[2].pos == 3);
    CHECK(top[3].is_folder && top[3].folder == 1);
    HlCell in[16];
    CHECK(hl_in_folder(L, S, 0, in, 16) == 3 && in[0].tid == GAME(3) && in[2].tid == GAME(5));
    CHECK(hl_in_folder(L, S, 1, in, 16) == 2 && in[0].tid == GAME(6) && in[1].tid == 0x00040010000A1000ULL); /* across both files */
    CHECK(hl_in_folder(L, S, -1, in, 16) == 0);
    HlFolder fo[8];
    CHECK(hl_folders(L, S, fo, 8) == 2);
    CHECK(strcmp(fo[0].name, "GBA") == 0 && fo[0].count == 3 && fo[1].count == 2);
    CHECK(folder_at(GAME(1)) == -1 && folder_at(GAME(4)) == 0 && folder_at(0xDEAD) == -2);
    CHECK(n == hl_top(L, S, top, 2) + 2); /* cap respected */
}

static void test_folder_names(void)
{
    sample();
    put16(L + FOLDER_NAMES + HL_FOLDER_NAME_BYTES * 2, 0x00E9); /* e acute */
    put16(L + FOLDER_NAMES + HL_FOLDER_NAME_BYTES * 2 + 2, 0x65E5); /* a CJK character */
    put16(L + FOLDER_POS + 4, 9);
    HlFolder fo[8];
    size_t n = hl_folders(L, S, fo, 8);
    CHECK(n == 3 && strcmp(fo[2].name, "\xC3\xA9\xE6\x97\xA5") == 0);
    CHECK(fo[2].count == 0); /* an existing but empty folder is listed as is */
}

static void test_move_into_folder(void)
{
    sample();
    CHECK(hl_move(L, sizeof L, S, sizeof S, GAME(1), 0) == HL_OK);
    CHECK(folder_at(GAME(1)) == 0 && pos_of(GAME(1), 0) == 3); /* last in GBA */
    CHECK(pos_of(GAME(2), -1) == 2); /* the top level keeps its other cells */
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
    CHECK(hl_move(L, sizeof L, S, sizeof S, 0x00040010000A1000ULL, 0) == HL_OK); /* a Launcher.dat title joins it */
    CHECK(pos_of(0x00040010000A1000ULL, 0) == 4);
    CHECK(pos_of(GAME(6), 1) == 0); /* DS closed the gap: G6 stays at slot 0 */
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
}

static void test_move_to_top(void)
{
    sample();
    CHECK(hl_move(L, sizeof L, S, sizeof S, GAME(4), -1) == HL_OK);
    CHECK(folder_at(GAME(4)) == -1);
    CHECK(pos_of(GAME(4), -1) == 5); /* cells 0,2,3,4 used and 1 is the card: first free is 5 */
    CHECK(pos_of(GAME(3), 0) == 0 && pos_of(GAME(5), 0) == 1); /* the gap closed */
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
}

static void test_move_first_free_skips_card(void)
{
    blank(0); /* card at cell 0 */
    mkfolder(0, "X", 5);
    put(1, 0, GAME(1), 0, 0);
    put(1, 1, GAME(2), 0, 1);
    CHECK(hl_move(L, sizeof L, S, sizeof S, GAME(1), -1) == HL_OK);
    CHECK(pos_of(GAME(1), -1) == 1); /* 0 is the card */
    CHECK(pos_of(GAME(2), 0) == 0);
}

static void test_last_title_removes_folder(void)
{
    sample();
    CHECK(hl_move(L, sizeof L, S, sizeof S, GAME(6), -1) == HL_OK);
    CHECK(hl_move(L, sizeof L, S, sizeof S, 0x00040010000A1000ULL, -1) == HL_OK);
    HlFolder fo[8];
    CHECK(hl_folders(L, S, fo, 8) == 1 && fo[0].idx == 0); /* "DS" is gone */
    CHECK(rd16s(L + FOLDER_POS + 2) == -1);
    uint8_t zero[HL_FOLDER_NAME_BYTES] = {0};
    CHECK(memcmp(L + FOLDER_NAMES + HL_FOLDER_NAME_BYTES, zero, sizeof zero) == 0);
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
    CHECK(pos_of(GAME(6), -1) == 5 && pos_of(0x00040010000A1000ULL, -1) == 6); /* cells are taken before the folder goes */
    CHECK(hl_move(L, sizeof L, S, sizeof S, GAME(1), 1) == HL_NO_SUCH_FOLDER); /* and the index is free again */
}

static void untouched(HlStatus want, uint64_t tid, int folder)
{
    static uint8_t l0[HL_LAUNCHER_SIZE], s0[HL_SAVEDATA_SIZE];
    memcpy(l0, L, sizeof L);
    memcpy(s0, S, sizeof S);
    CHECK(hl_move(L, sizeof L, S, sizeof S, tid, folder) == want);
    CHECK(memcmp(l0, L, sizeof L) == 0 && memcmp(s0, S, sizeof S) == 0);
}

static void test_refusals(void)
{
    sample();
    untouched(HL_SAME_FOLDER, GAME(3), 0);
    untouched(HL_SAME_FOLDER, GAME(1), -1);
    untouched(HL_NOT_FOUND, GAME(99), 0);
    untouched(HL_NO_SUCH_FOLDER, GAME(1), 7);   /* unused slot */
    untouched(HL_NO_SUCH_FOLDER, GAME(1), 60);  /* out of range */
    untouched(HL_NO_SUCH_FOLDER, GAME(1), -5);
    CHECK(hl_move(L, 10, S, sizeof S, GAME(1), 0) == HL_BAD_SIZE);
    CHECK(hl_move(L, sizeof L, S, 10, GAME(1), 0) == HL_BAD_SIZE);
    CHECK(strlen(hl_status_text(HL_FOLDER_FULL)) > 3);
}

static void test_invalid_layouts(void)
{
    sample();
    put(1, 10, GAME(50), -1, 0); /* two titles in cell 0 */
    CHECK(!hl_valid(L, sizeof L, S, sizeof S));
    untouched(HL_INVALID, GAME(1), 0);

    sample();
    put(1, 10, GAME(50), 3, 0); /* folder 3 does not exist */
    CHECK(!hl_valid(L, sizeof L, S, sizeof S));

    sample();
    put(1, 10, GAME(50), 0, 7); /* GBA has a hole: slots 0,1,2,7 */
    CHECK(!hl_valid(L, sizeof L, S, sizeof S));

    sample();
    put16(L + FOLDER_POS, 0); /* folder GBA sits on G1's cell */
    CHECK(!hl_valid(L, sizeof L, S, sizeof S));
    CHECK(!hl_valid(L, 5, S, sizeof S));
}

static void test_folder_full_and_top_full(void)
{
    blank(1);
    mkfolder(0, "Big", 0);
    for (int i = 0; i < HL_FOLDER_CAP; i++) put(1, i, GAME(i), 0, i);
    put(1, 100, GAME(200), -1, 2);
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
    untouched(HL_FOLDER_FULL, GAME(200), 0);

    blank(1); /* every cell 0..359 used (the card owns cell 1), so a title can not come out of the folder */
    mkfolder(0, "F", 360);
    int slot = 0;
    for (int c = 0; c < HL_SLOTS; c++)
        if (c != 1) put(1, slot++, GAME(c), -1, c);
    put(0, 0, GAME(500), 0, 0);
    CHECK(hl_valid(L, sizeof L, S, sizeof S));
    untouched(HL_TOP_FULL, GAME(500), -1);
}

static uint32_t rng_state = 12345;
static uint32_t rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static int count_tids(uint64_t *sum)
{
    int n = 0;
    *sum = 0;
    uint8_t *b[2] = {L, S};
    for (int x = 0; x < 2; x++)
        for (int i = 0; i < HL_SLOTS; i++) {
            uint64_t t = rd64(b[x] + T[x] + 8 * (size_t)i);
            if (t != TID_EMPTY && rd16s(b[x] + P[x] + 2 * (size_t)i) >= 0) {
                n++;
                *sum += t;
            }
        }
    return n;
}

/* Test helper: what HOME does when the user makes a folder, in the first free top level cell. */
static void new_folder(void)
{
    HlFolder fo[HL_FOLDERS];
    size_t nf = hl_folders(L, S, fo, HL_FOLDERS);
    int idx = 0;
    for (size_t k = 0; k < nf; k++)
        if (fo[k].idx == idx) idx++, k = (size_t)-1;
    HlCell top[HL_SLOTS * 2];
    size_t nt = hl_top(L, S, top, sizeof top / sizeof *top);
    int cell = 0;
    for (size_t k = 0; k < nt; k++)
        if (cell == 1 || top[k].pos == cell) cell++, k = (size_t)-1;
    if (idx < HL_FOLDERS) mkfolder(idx, "N", cell);
}

static void test_random_moves_keep_layout_valid(void)
{
    sample();
    uint64_t sum0, sum;
    int n0 = count_tids(&sum0), ok = 0, refused = 0;
    for (int step = 0; step < 3000; step++) {
        uint64_t tid = rnd() % 3 == 0 ? 0x00040010000A1000ULL : GAME(1 + rnd() % 6);
        if (rnd() % 8 == 0) new_folder();
        HlFolder fo[HL_FOLDERS];
        size_t nf = hl_folders(L, S, fo, HL_FOLDERS);
        size_t pick = rnd() % (nf + 2);              /* -1, each folder, and one index that may not exist */
        int folder = pick == 0 ? -1 : pick <= nf ? fo[pick - 1].idx : (int)(rnd() % HL_FOLDERS);
        HlStatus st = hl_move(L, sizeof L, S, sizeof S, tid, folder);
        if (st == HL_OK) {
            ok++;
            CHECK(hl_folder_of(L, S, tid) == folder);
        } else {
            refused++;
        }
        CHECK(hl_valid(L, sizeof L, S, sizeof S));
        CHECK(count_tids(&sum) == n0 && sum == sum0);
    }
    printf("random moves: %d ok, %d refused\n", ok, refused);
    CHECK(ok > 1000 && refused > 0);
}

/* ---- the real console files, when given ---------------------------------------------- */

static uint8_t *slurp(const char *dir, const char *name, size_t want)
{
    char p[512];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    uint8_t *b = malloc(want);
    size_t n = b ? fread(b, 1, want, f) : 0;
    fclose(f);
    if (n != want) { free(b); return NULL; }
    return b;
}

static void test_fixture(void)
{
    const char *dir = getenv("CTX_FIXTURE_DIR");
    if (!dir) return;
    uint8_t *l = slurp(dir, "Launcher.dat", HL_LAUNCHER_SIZE), *s = slurp(dir, "SaveData.dat", HL_SAVEDATA_SIZE);
    CHECK(l && s);
    if (!l || !s) return;
    CHECK(hl_valid(l, HL_LAUNCHER_SIZE, s, HL_SAVEDATA_SIZE));
    HlFolder fo[HL_FOLDERS];
    size_t nf = hl_folders(l, s, fo, HL_FOLDERS);
    static HlCell top[HL_SLOTS * 2 + HL_FOLDERS];
    size_t nt = hl_top(l, s, top, sizeof top / sizeof *top);
    printf("fixture: %zu folders, %zu top-level cells\n", nf, nt);
    int moves = 0;
    for (size_t i = 0; i < nt; i++) { /* every top level title into every folder and back out */
        if (top[i].is_folder) continue;
        uint64_t tid = top[i].tid;
        for (size_t k = 0; k < nf; k++) {
            uint8_t *wl = malloc(HL_LAUNCHER_SIZE), *ws = malloc(HL_SAVEDATA_SIZE);
            memcpy(wl, l, HL_LAUNCHER_SIZE);
            memcpy(ws, s, HL_SAVEDATA_SIZE);
            HlStatus st = hl_move(wl, HL_LAUNCHER_SIZE, ws, HL_SAVEDATA_SIZE, tid, fo[k].idx);
            CHECK(st == HL_OK || st == HL_FOLDER_FULL);
            if (st == HL_OK) {
                moves++;
                CHECK(hl_valid(wl, HL_LAUNCHER_SIZE, ws, HL_SAVEDATA_SIZE) && hl_folder_of(wl, ws, tid) == fo[k].idx);
                CHECK(hl_move(wl, HL_LAUNCHER_SIZE, ws, HL_SAVEDATA_SIZE, tid, -1) == HL_OK);
                CHECK(hl_valid(wl, HL_LAUNCHER_SIZE, ws, HL_SAVEDATA_SIZE) && hl_folder_of(wl, ws, tid) == -1);
            }
            free(wl);
            free(ws);
        }
    }
    printf("fixture: %d moves checked\n", moves);
    free(l);
    free(s);
}

/* ---- titles ---------------------------------------------------------------------------- */

static void test_kinds(void)
{
    CHECK(title_kind(0x00040000000D1A00ULL, "CTR-P-ABCD", NULL) == TK_CIA);
    CHECK(title_kind(0x00040000000D1A00ULL, NULL, NULL) == TK_CIA);
    CHECK(title_kind(0x00040002000D1A00ULL, "CTR-N-ABCD", NULL) == TK_CIA); /* demo */
    CHECK(title_kind(0x000400000FF42800ULL, "CTR-H-YQUP", "sd:/roms/nds/x.nds") == TK_FORWARDER);
    CHECK(title_kind(0x000400000FF42800ULL, "CTR-H-YQUP", NULL) == TK_CIA);            /* homebrew without a ROM path */
    CHECK(title_kind(0x000400000FF42800ULL, "CTR-P-YQUP", "sd:/roms/nds/x.nds") == TK_CIA); /* a path alone proves nothing */
    CHECK(title_kind(0x00048004484E4100ULL, "TWL-HNA", NULL) == TK_DSIWARE);
    CHECK(title_kind(0x0004800453524C41ULL, NULL, NULL) == TK_SYSTEM); /* "SRLA", the DS cartridge launcher in a real layout */
    CHECK(title_kind(0x0004001000021000ULL, NULL, NULL) == TK_SYSTEM);
    CHECK(title_kind(0x0004003000008F02ULL, NULL, NULL) == TK_SYSTEM);
    CHECK(title_kind(0x0004013000001502ULL, NULL, NULL) == TK_SYSTEM);
    CHECK(title_kind(0x00048005484E4441ULL, NULL, NULL) == TK_SYSTEM);
    CHECK(title_kind(0x0004000E00000000ULL, NULL, NULL) == TK_SYSTEM); /* not an icon: never removed by hand here */
    CHECK(title_kind(CTX_APP_TID, NULL, NULL) == TK_SELF && title_kind(CTX_DAEMON_TID, NULL, NULL) == TK_SELF);
    CHECK(title_removable(TK_CIA) && title_removable(TK_FORWARDER) && title_removable(TK_DSIWARE));
    CHECK(!title_removable(TK_SYSTEM) && !title_removable(TK_SELF));
    CHECK(title_refusal(TK_SYSTEM) && title_refusal(TK_SELF) && !title_refusal(TK_CIA));
    CHECK(title_tickets_default(TK_FORWARDER) && !title_tickets_default(TK_CIA) && !title_tickets_default(TK_DSIWARE));
    CHECK(strlen(title_kind_name(TK_FORWARDER)) > 0);
}

static void rom_ok(const char *raw, const char *want)
{
    char out[300];
    bool ok = rom_path_clean(raw, strlen(raw), out, sizeof out);
    CHECK(ok);
    if (ok) CHECK(strcmp(out, want) == 0);
    if (ok && strcmp(out, want)) printf("  got %s want %s\n", out, want);
}

static void rom_bad(const char *raw)
{
    char out[300] = "untouched";
    CHECK(!rom_path_clean(raw, strlen(raw), out, sizeof out));
    if (rom_path_clean(raw, strlen(raw), out, sizeof out)) printf("  accepted: %s\n", raw);
}

static void test_rom_paths(void)
{
    rom_ok("sd:/roms/nds/Chrono Trigger (Europe) (En,Fr).nds", "sdmc:/roms/nds/Chrono Trigger (Europe) (En,Fr).nds"); /* the real path.txt */
    rom_ok("sdmc:/roms/gba/Game.GBA", "sdmc:/roms/gba/Game.GBA");
    rom_ok("/roms/nds/a.nds\n", "sdmc:/roms/nds/a.nds");
    rom_ok("  sd:/_nds/x.dsi  ", "sdmc:/_nds/x.dsi");
    rom_ok("sd:/_gba/x.gba", "sdmc:/_gba/x.gba");
    rom_ok("sd:/ROMS/Nds/x.nds", "sdmc:/ROMS/Nds/x.nds");
    rom_bad("");
    rom_bad("sd:/");
    rom_bad("roms/x.nds");                    /* relative */
    rom_bad("fat:/roms/x.nds");
    rom_bad("sd:/roms/../boot.firm");
    rom_bad("sd:/roms/..hidden/x.nds");       /* any ".." is refused */
    rom_bad("sd:/roms//x.nds");
    rom_bad("sd:/roms/x.nds/");               /* a folder */
    rom_bad("sd:/roms/readme.txt");
    rom_bad("sd:/roms/x");
    rom_bad("sd:/roms.d/x");
    rom_bad("sd:/boot.firm");
    rom_bad("sd:/luma/payloads/x.nds");       /* not a ROM folder */
    rom_bad("sd:/Luma/config.nds");
    rom_bad("sd:/Nintendo 3DS/abc/title.nds");
    rom_bad("sd:/3ds/app/app.nds");
    rom_bad("sd:/cias/x.nds");
    rom_bad("sd:/x.nds");                     /* at the root */
    rom_bad("sd:/roms/x.nds/");
    rom_bad("sd:/roms/x.nds/..");
    rom_bad("sd:/./3ds/a.nds");               /* "." hides the folder from a text match */
    rom_bad("sd:/roms/./a.nds");
    rom_bad("sd:/luma./x.nds");               /* trailing dot: FAT drops it */
    rom_bad("sd:/3ds /x.nds");                /* trailing space: so does it */
    rom_bad("sd:/NINTEN~1/x.nds");            /* short name of "Nintendo 3DS" */
    rom_bad("sd:/roms/NDSROM~1.NDS");
    rom_bad("sd:/roms/sub./a.nds");
    rom_bad("sd:/roms /a.nds");
    rom_bad("sd:/_nds_/a.nds");               /* looks like a root but is not one */
    rom_bad("sd:/rom/a.nds");
    rom_bad("sd:/roms/a\tb.nds");
    rom_bad("sd:/roms/a\\b.nds");
    rom_bad("sd:/roms/a:b.nds");
    rom_bad("sd:/roms/a\x01.nds");
    char big[400];
    memset(big, 'a', sizeof big);
    memcpy(big, "sd:/", 4);
    memcpy(big + 300, ".nds", 5);
    rom_bad(big);
    char tiny[8];
    CHECK(!rom_path_clean("sd:/roms/x.nds", 14, tiny, sizeof tiny));
}

static const uint64_t SD[] = {0x00040000000D1A00ULL, 0x0004000E000D1A00ULL, 0x0004008C000D1A01ULL, 0x0004008C000D1B00ULL,
                              0x000400000FF42800ULL, 0x0004000E000FFFFFULL};
static const uint64_t NAND[] = {0x00048004484E4100ULL, 0x0004008C000D1A05ULL};
#define N(a) (sizeof(a) / sizeof *(a))

static void test_uninstall_plan(void)
{
    UnPlan p;
    uint8_t m;
    CHECK(title_media(0x00040000000D1A00ULL, SD, N(SD), NAND, N(NAND), &m) && m == MEDIA_SD);
    CHECK(title_media(0x00048004484E4100ULL, SD, N(SD), NAND, N(NAND), &m) && m == MEDIA_NAND);
    CHECK(!title_media(0x1234ULL, SD, N(SD), NAND, N(NAND), &m));

    CHECK(uninstall_plan(&p, TK_CIA, 0x00040000000D1A00ULL, SD, N(SD), NAND, N(NAND), false));
    CHECK(p.n == 4 && p.extras == 3); /* title, update, 2 DLC (one on SD, one on NAND) and not the other game's DLC */
    CHECK(p.steps[0].tid == 0x00040000000D1A00ULL && p.steps[0].media == MEDIA_SD && !p.steps[0].ticket);
    CHECK(p.steps[1].tid == 0x0004000E000D1A00ULL);
    CHECK(p.steps[2].tid == 0x0004008C000D1A01ULL && p.steps[2].media == MEDIA_SD);
    CHECK(p.steps[3].tid == 0x0004008C000D1A05ULL && p.steps[3].media == MEDIA_NAND);

    CHECK(uninstall_plan(&p, TK_FORWARDER, 0x000400000FF42800ULL, SD, N(SD), NAND, N(NAND), true));
    CHECK(p.n == 1 && p.steps[0].ticket); /* no update, no DLC for a forwarder */

    CHECK(uninstall_plan(&p, TK_DSIWARE, 0x00048004484E4100ULL, SD, N(SD), NAND, N(NAND), false));
    CHECK(p.n == 1 && p.steps[0].media == MEDIA_NAND && p.extras == 0);

    CHECK(!uninstall_plan(&p, TK_SYSTEM, 0x00040000000D1A00ULL, SD, N(SD), NAND, N(NAND), false) && p.n == 0);
    CHECK(!uninstall_plan(&p, TK_SELF, CTX_APP_TID, SD, N(SD), NAND, N(NAND), false));
    CHECK(!uninstall_plan(&p, TK_CIA, 0x0004000000999900ULL, SD, N(SD), NAND, N(NAND), false)); /* not installed */
    CHECK(uninstall_plan(&p, TK_CIA, 0x00040000000D1A00ULL, NULL, 0, NAND, 0, false) == false);

    static uint64_t sd2[1 + 2 * UN_MAX_STEPS];
    sd2[0] = 0x00040000000D1A00ULL;
    for (int i = 0; i < 40; i++) sd2[1 + i] = 0x0004008C000D1A00ULL + (uint64_t)i;
    CHECK(uninstall_plan(&p, TK_CIA, sd2[0], sd2, 41, NAND, 0, false) && p.n == 41 && p.extras == 40); /* a game with many add-ons is removed whole */
    for (int i = 0; i < 2 * UN_MAX_STEPS; i++) sd2[1 + i] = 0x0004008C000D1A00ULL + (uint64_t)i;
    CHECK(uninstall_plan(&p, TK_CIA, sd2[0], sd2, 1 + 2 * UN_MAX_STEPS, NAND, 0, false) && p.n == UN_MAX_STEPS); /* capped, never overrun */
}

/* ---- trigger and config ---------------------------------------------------------------- */

static void test_trigger(void)
{
    Trigger t = {0};
    CHECK(!trigger_step(&t, 0, true, 0));
    CHECK(trigger_step(&t, KEY_BIT_Y, true, 1000));          /* a press */
    CHECK(!trigger_step(&t, KEY_BIT_Y, true, 1050));         /* held: no repeat */
    CHECK(!trigger_step(&t, 0, true, 1100));
    CHECK(!trigger_step(&t, KEY_BIT_Y, true, 2000));         /* cooldown */
    CHECK(!trigger_step(&t, 0, true, 2100));
    CHECK(trigger_step(&t, KEY_BIT_Y, true, 1000 + TRIGGER_COOLDOWN_MS)); /* cooldown over */
    CHECK(!trigger_step(&t, 0, true, 9000));

    Trigger u = {0};
    CHECK(!trigger_step(&u, KEY_BIT_Y, false, 0));           /* a game is loaded: Y belongs to it */
    CHECK(!trigger_step(&u, 0, true, 100));
    CHECK(trigger_step(&u, KEY_BIT_Y, true, 200));           /* first press counts even with a tiny clock */
    Trigger v = {0};
    CHECK(!trigger_step(&v, KEY_BIT_Y | (1u << 10), true, 0)); /* Y with X: some other gesture */
    CHECK(!trigger_step(&v, 0, true, 100));
    Trigger w = {0};
    CHECK(!trigger_step(&w, KEY_BIT_Y, false, 0));
    CHECK(!trigger_step(&w, KEY_BIT_Y, true, 100));          /* Y was already down when the game closed: no surprise menu */
    CHECK(trigger_idle(0, 100) && trigger_idle(100, 100) && !trigger_idle(101, 100));
    CHECK(pad_from_io(0xFFFFFFFF) == 0 && pad_from_io(0) == 0xFFF); /* nothing pressed reads all ones */
    CHECK(pad_from_io(~KEY_BIT_Y) == KEY_BIT_Y && pad_from_io(0xFFFFF7FF) == KEY_BIT_Y); /* Y is bit 11 */
    CHECK(pad_from_io(0xFFFFFFFF & ~(1u << 0)) == 1u); /* A */
    CHECK(pad_from_io(0xFFFFF000 | 0x0FFE) == 1u && pad_from_io(0xABCDE000 | 0xFFF) == 0); /* the bits above 11 are never keys */
    int64_t long_up = 3600 * 1000;
    CHECK(heartbeat_fresh(1000000, 1000000, long_up) && heartbeat_fresh(1000000, 1000000 + HEARTBEAT_MAX_MS, long_up));
    CHECK(!heartbeat_fresh(1000000, 1000001 + HEARTBEAT_MAX_MS, long_up) && !heartbeat_fresh(0, 5, long_up) && !heartbeat_fresh(-1, 5, long_up));
    CHECK(heartbeat_fresh(1004000, 1000000, long_up) && !heartbeat_fresh(1006000, 1000000, long_up)); /* the future, beyond skew */
    CHECK(!heartbeat_fresh(1000000 - 60000, 1000000, 20000)); /* written 60 s ago, but the console booted 20 s ago */
    CHECK(heartbeat_fresh(1000000 - 10000, 1000000, 20000));  /* written after this boot */
}

static void test_config(void)
{
    DaemonConfig c;
    config_parse(&c, NULL);
    CHECK(c.launch == LAUNCH_OVERLAY && c.app_mem_limit == DEFAULT_APP_MEM_LIMIT);
    config_parse(&c, "launch = overlay\n");
    CHECK(c.launch == LAUNCH_OVERLAY && c.shots);
    config_parse(&c, "launch = panel\nshots = 0\n");
    CHECK(c.launch == LAUNCH_PANEL && !c.shots);
    config_parse(&c, "shots = maybe\n");
    CHECK(c.shots);
    config_parse(&c, "# comment\nlaunch = ns\napp_mem_limit = 0x200000\n");
    CHECK(c.launch == LAUNCH_NS && c.app_mem_limit == 0x200000);
    config_parse(&c, "launch=reboot\r\napp_mem_limit=1048576\r\n");
    CHECK(c.launch == LAUNCH_REBOOT && c.app_mem_limit == 1048576);
    config_parse(&c, "launch = warp\napp_mem_limit = lots\nnothing\n=\nunknown = 1\n");
    CHECK(c.launch == LAUNCH_OVERLAY && c.app_mem_limit == DEFAULT_APP_MEM_LIMIT);
    config_parse(&c, "launch = ns"); /* no trailing newline */
    CHECK(c.launch == LAUNCH_NS);
    char long_line[600];
    memset(long_line, 'x', sizeof long_line);
    long_line[599] = '\0';
    config_parse(&c, long_line);
    CHECK(c.launch == LAUNCH_OVERLAY);
}

static void test_probe(void)
{
    CHECK(probe_is_home(0x0004003000009802ULL) && probe_is_home(0x0004003000008F02ULL) && probe_is_home(0x0004003000008202ULL));
    CHECK(probe_is_home(0x000400300000A102ULL) && probe_is_home(0x000400300000A902ULL) && probe_is_home(0x000400300000B102ULL));
    CHECK(!probe_is_home(0x0004003000008F03ULL) && !probe_is_home(0x0004001000021000ULL) && !probe_is_home(0) && !probe_is_home(CTX_APP_TID));
    CHECK(probe_region_wanted(5, 3) && probe_region_wanted(3, 3)); /* private and static data */
    CHECK(!probe_region_wanted(4, 5) && !probe_region_wanted(5, 1) && !probe_region_wanted(5, 7)); /* code, read only, executable */
    CHECK(!probe_region_wanted(0, 3) && !probe_region_wanted(2, 3) && !probe_region_wanted(6, 3) && !probe_region_wanted(1, 3)); /* free, I/O, shared, reserved */
    const uint32_t L = 1u << 9, R = 1u << 8, Y = 1u << 11;
    CHECK(probe_chord(L | R, L | R | Y) && probe_chord(0, L | R | Y)); /* completed now */
    CHECK(!probe_chord(L | R | Y, L | R | Y)); /* still held: no repeat */
    CHECK(!probe_chord(0, Y) && !probe_chord(L | R, L | R) && !probe_chord(0, L | R | Y | 1u)); /* an extra key spoils it */
    CHECK(!probe_chord(L | R | Y, 0));
}

/* ---- framebuffer ------------------------------------------------------------------------ */

static void test_fb(void)
{
    static uint8_t mem[400 * 240 * 4];
    Fb fb;
    CHECK(!fb_open(&fb, mem, 5, 960, 400, 240) && !fb_open(&fb, mem, 2, 100, 320, 240) && !fb_open(&fb, NULL, 2, 480, 320, 240));
    CHECK(fb_open(&fb, mem, 0x0302, 480, 320, 240) && fb.fmt == 2 && fb.bpp == 2); /* bits above the format are ignored */

    /* the turned layout: (0, h-1) is the first pixel in memory, (0, 0) is one step up the column, (1, h-1) one column over */
    memset(mem, 0, sizeof mem);
    fb_pixel(&fb, 0, 239, 0xFFFFFF);
    CHECK(mem[0] == 0xFF && mem[1] == 0xFF);
    fb_pixel(&fb, 0, 0, 0xFFFFFF);
    CHECK(mem[478] == 0xFF && mem[479] == 0xFF);
    fb_pixel(&fb, 1, 239, 0xFFFFFF);
    CHECK(mem[480] == 0xFF);

    /* every format: what is written reads back (16 bit formats keep the high bits) */
    const uint32_t colors[] = {0x000000, 0xFFFFFF, 0xF80000, 0x00FC00, 0x0000F8, 0x1B2336};
    for (uint32_t fmt = 0; fmt <= 4; fmt++) {
        uint32_t stride = 240u * (fmt == 0 ? 4 : fmt == 1 ? 3 : 2);
        CHECK(fb_open(&fb, mem, fmt, stride, 320, 240));
        for (size_t i = 0; i < sizeof colors / sizeof *colors; i++) {
            fb_pixel(&fb, 7, 9, colors[i]);
            uint32_t got = fb_read(&fb, 7, 9), want = colors[i];
            if (fmt >= 2) { /* drop the bits the format cannot hold */
                uint32_t r = want >> 16 & 0xFF, g = want >> 8 & 0xFF, b = want & 0xFF;
                int rb = fmt == 4 ? 4 : 5, gb = fmt == 2 ? 6 : fmt == 3 ? 5 : 4, bb = fmt == 4 ? 4 : 5;
                want = ((r >> (8 - rb)) << (8 - rb)) << 16 | ((g >> (8 - gb)) << (8 - gb)) << 8 | ((b >> (8 - bb)) << (8 - bb));
            }
            CHECK(got == want);
        }
    }
    CHECK(fb_read(&fb, -1, 0) == 0 && fb_read(&fb, 320, 0) == 0 && fb_read(&fb, 0, 240) == 0);
    fb_pixel(&fb, -5, 3, 0xFFFFFF); /* clipped, no crash, nothing written */
    fb_pixel(&fb, 400, 3, 0xFFFFFF);

    /* byte order of the wide formats */
    CHECK(fb_open(&fb, mem, 1, 720, 320, 240));
    fb_pixel(&fb, 2, 239, 0x112233);
    CHECK(mem[2 * 720] == 0x33 && mem[2 * 720 + 1] == 0x22 && mem[2 * 720 + 2] == 0x11); /* B G R */
    CHECK(fb_open(&fb, mem, 0, 960, 320, 240));
    fb_pixel(&fb, 2, 239, 0x112233);
    CHECK(mem[2 * 960] == 0xFF && mem[2 * 960 + 1] == 0x33 && mem[2 * 960 + 3] == 0x11); /* A B G R */

    /* save, draw over, load: the screen comes back byte for byte, also for a rectangle that hangs off the edge */
    static uint8_t before[sizeof mem], saved[400 * 240 * 4];
    for (uint32_t fmt = 0; fmt <= 4; fmt++) {
        uint32_t stride = 240u * (fmt == 0 ? 4 : fmt == 1 ? 3 : 2);
        CHECK(fb_open(&fb, mem, fmt, stride, 320, 240));
        for (size_t i = 0; i < stride * 320; i++) mem[i] = (uint8_t)rnd();
        memcpy(before, mem, stride * 320);
        const int rects[][4] = {{40, 70, 240, 100}, {-20, -20, 60, 60}, {300, 220, 60, 60}, {0, 0, 320, 240}, {500, 500, 10, 10}};
        for (size_t r = 0; r < sizeof rects / sizeof *rects; r++) {
            const int *q = rects[r];
            CHECK(fb_rect_bytes(&fb, q[2], q[3]) <= sizeof saved);
            fb_save(&fb, q[0], q[1], q[2], q[3], saved);
            fb_fill(&fb, q[0], q[1], q[2], q[3], 0x123456);
            fb_frame(&fb, q[0], q[1], q[2], q[3], 0xFFFFFF);
            fb_text(&fb, q[0] + 3, q[1] + 3, "3dscontext", 0xFFFFFF);
            fb_load(&fb, q[0], q[1], q[2], q[3], saved);
            CHECK(memcmp(before, mem, stride * 320) == 0);
        }
    }

    /* the range a GPU register may point a read or a write at */
    CHECK(fb_range_ok(0x1848F000u, 480, 320) && fb_range_ok(0x18000000u, 960, 400) && fb_range_ok(0x20000000u, 480, 320));
    CHECK(fb_range_ok(0x2FFFF000u, 480, 320) == false);              /* runs past the end of FCRAM */
    CHECK(fb_range_ok(0x185FF000u, 480, 320) == false);              /* runs past the end of VRAM */
    CHECK(fb_range_ok(0x1000u, 480, 320) == false && fb_range_ok(0, 480, 320) == false && fb_range_ok(0x50000000u, 480, 320) == false);
    CHECK(fb_range_ok(0x18000000u, 0, 320) == false && fb_range_ok(0x18000000u, 4096, 320) == false && fb_range_ok(0x18000000u, 0xFFFFFFFFu, 320) == false);
    CHECK(fb_range_ok(0x18000000u, 480, 0) == false && fb_range_ok(0x18000000u, 480, -3) == false && fb_range_ok(0x18000000u, 480, 100000) == false);
    CHECK(fb_range_ok(0xFFFFFFF0u, 480, 320) == false && fb_range_ok(0x30000000u, 480, 320) == false); /* at the edge, and wrapping around */
    CHECK(fb_range_ok(0x18600000u - 480 * 320, 480, 320) && !fb_range_ok(0x18600000u - 480 * 320 + 1, 480, 320)); /* exactly to the end */

    /* text: a glyph lands in its cell and the return value is where the next one starts */
    CHECK(fb_open(&fb, mem, 2, 480, 320, 240));
    memset(mem, 0, sizeof mem);
    CHECK(fb_text(&fb, 10, 20, "Hi", 0xFFFFFF) == 26);
    int lit = 0;
    for (int y = 20; y < 28; y++)
        for (int x = 10; x < 26; x++) lit += fb_read(&fb, x, y) != 0;
    CHECK(lit > 10);
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++)
            if (fb_read(&fb, x, y) && !(x >= 10 && x < 26 && y >= 20 && y < 28)) { CHECK(0); y = 240; break; }
    fb_fill(&fb, 100, 100, 3, 2, 0xFF0000);
    CHECK(fb_read(&fb, 100, 100) == 0xF80000 && fb_read(&fb, 102, 101) == 0xF80000 && fb_read(&fb, 103, 100) == 0 && fb_read(&fb, 100, 102) == 0);
}

/* ---- the overlay menu -------------------------------------------------------------------- */

static OmItem g_it[OM_MAX_ITEMS];
static OmFolder g_fo[3];

static void om_fill(size_t titles)
{
    snprintf(g_it[0].label, OM_LABEL, "GBA");
    g_it[0].is_folder = true;
    g_it[0].folder = 0;
    snprintf(g_it[1].label, OM_LABEL, "DS");
    g_it[1].is_folder = true;
    g_it[1].folder = 1;
    for (size_t i = 0; i < titles; i++) {
        g_it[2 + i] = (OmItem){0};
        snprintf(g_it[2 + i].label, OM_LABEL, "Game number %zu", i);
        g_it[2 + i].tid = GAME(i);
    }
    g_fo[0] = (OmFolder){"GBA", 0, 3};
    g_fo[1] = (OmFolder){"DS", 1, 2};
}

static OmAction om_press(OvMenu *m, uint32_t k) { return ovmenu_key(m, k); }

static void test_ovmenu_navigation(void)
{
    OvMenu m;
    om_fill(30);
    ovmenu_init(&m, g_it, 32, g_fo, 2, -1, "HOME");
    CHECK(m.screen == OMS_LIST && m.sel == 0);
    CHECK(om_press(&m, OMK_UP).kind == OMA_NONE && m.sel == 0); /* no wrap at the top */
    om_press(&m, OMK_DOWN);
    om_press(&m, OMK_DOWN);
    CHECK(m.sel == 2);
    for (int i = 0; i < 40; i++) om_press(&m, OMK_DOWN);
    CHECK(m.sel == 31 && m.scroll == 31 - OM_PAGE + 1); /* no wrap at the bottom, the cursor stays on screen */
    om_press(&m, OMK_L);
    CHECK(m.sel == 31 - OM_PAGE && m.sel >= m.scroll && m.sel < m.scroll + OM_PAGE);
    om_press(&m, OMK_R | OMK_R);
    CHECK(m.sel == 31);
    om_press(&m, OMK_L);
    om_press(&m, OMK_L);
    om_press(&m, OMK_L);
    CHECK(m.sel == 0 && m.scroll == 0);

    /* a folder opens, B comes back, B at the top closes, START closes from anywhere */
    OmAction a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_OPEN_FOLDER && a.folder == 0);
    om_press(&m, OMK_Y); /* Y on a folder does nothing */
    CHECK(m.screen == OMS_LIST);
    ovmenu_set_items(&m, g_it + 2, 30, 0, "GBA");
    CHECK(m.level == 0 && m.sel == 0 && m.screen == OMS_LIST);
    CHECK(om_press(&m, OMK_B).kind == OMA_TOP);
    ovmenu_set_items(&m, g_it, 32, -1, "HOME");
    CHECK(om_press(&m, OMK_B).kind == OMA_CLOSE && om_press(&m, OMK_START).kind == OMA_CLOSE);

    /* an empty list does not crash */
    ovmenu_init(&m, g_it, 0, g_fo, 2, -1, "HOME");
    CHECK(om_press(&m, OMK_A).kind == OMA_NONE && om_press(&m, OMK_DOWN).kind == OMA_NONE && om_press(&m, OMK_Y).kind == OMA_NONE && m.sel == 0);
}

static void test_ovmenu_context(void)
{
    OvMenu m;
    om_fill(5);
    ovmenu_init(&m, g_it, 7, g_fo, 2, -1, "HOME");
    om_press(&m, OMK_DOWN);
    om_press(&m, OMK_DOWN); /* first title */
    om_press(&m, OMK_A);
    CHECK(m.screen == OMS_CONTEXT && m.tid == GAME(0) && strcmp(m.title, "Game number 0") == 0 && m.ctx_focus == 0);
    om_press(&m, OMK_B);
    CHECK(m.screen == OMS_LIST);
    om_press(&m, OMK_Y);
    CHECK(m.screen == OMS_CONTEXT);
    om_press(&m, OMK_UP);
    CHECK(m.ctx_focus == 2); /* wraps */
    om_press(&m, OMK_A);     /* Cancel */
    CHECK(m.screen == OMS_LIST);

    /* move: the folders on offer */
    om_press(&m, OMK_A);
    om_press(&m, OMK_A); /* focus 0: Move to folder */
    CHECK(m.screen == OMS_PICK && m.npick == 2 && m.pick[0] == 0 && m.pick[1] == 1);
    om_press(&m, OMK_DOWN);
    om_press(&m, OMK_DOWN);
    CHECK(m.pick_focus == 0); /* wraps */
    om_press(&m, OMK_UP);
    OmAction a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_MOVE && a.tid == GAME(0) && a.folder == 1);
    om_press(&m, OMK_B);
    CHECK(m.screen == OMS_CONTEXT);

    /* inside a folder the top level is offered first and the folder itself is not */
    ovmenu_set_items(&m, g_it + 2, 5, 0, "GBA");
    om_press(&m, OMK_A);
    om_press(&m, OMK_A);
    CHECK(m.screen == OMS_PICK && m.npick == 2 && m.pick[0] == -1 && m.pick[1] == 1);
    a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_MOVE && a.folder == -1);

    /* no folder at all: a message, and A brings the list back */
    ovmenu_init(&m, g_it + 2, 5, g_fo, 0, -1, "HOME");
    om_press(&m, OMK_A);
    om_press(&m, OMK_A);
    CHECK(m.screen == OMS_MESSAGE && strstr(m.msg, "no folder"));
    CHECK(om_press(&m, OMK_A).kind == OMA_NONE && m.screen == OMS_LIST);
}

static void test_ovmenu_uninstall(void)
{
    OvMenu m;
    om_fill(3);
    ovmenu_init(&m, g_it + 2, 3, g_fo, 2, -1, "HOME");
    om_press(&m, OMK_A);
    om_press(&m, OMK_DOWN);
    OmAction a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_DETAILS && a.tid == GAME(0));

    OmDetails d = {.removable = true, .extras = 2, .tickets_default = true};
    snprintf(d.kind, sizeof d.kind, "Forwarder");
    snprintf(d.media, sizeof d.media, "SD card");
    snprintf(d.rom, sizeof d.rom, "/roms/nds/Chrono Trigger (Europe).nds");
    ovmenu_details(&m, &d);
    CHECK(m.screen == OMS_CONFIRM && m.opt_ticket && !m.opt_rom);
    om_press(&m, OMK_X);
    CHECK(!m.opt_ticket);
    om_press(&m, OMK_Y);
    CHECK(m.opt_rom);
    om_press(&m, OMK_B);
    CHECK(m.screen == OMS_CONTEXT);
    ovmenu_details(&m, &d); /* asked again: the switches start from the defaults */
    CHECK(m.opt_ticket && !m.opt_rom);
    om_press(&m, OMK_Y);
    a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_UNINSTALL && a.tid == GAME(0) && a.ticket && a.rom);

    d.rom[0] = '\0'; /* no ROM: Y does nothing and the action never asks for it */
    ovmenu_details(&m, &d);
    om_press(&m, OMK_Y);
    a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_UNINSTALL && !a.rom);

    OmDetails no = {.removable = false};
    snprintf(no.note, sizeof no.note, "System titles can't be removed here.");
    ovmenu_details(&m, &no);
    CHECK(m.screen == OMS_MESSAGE && strstr(m.msg, "System titles"));
    om_press(&m, OMK_B);
    CHECK(m.screen == OMS_LIST);

    ovmenu_message(&m, "Moved it. HOME has to restart.", true);
    CHECK(om_press(&m, OMK_A).kind == OMA_RESTART);
    ovmenu_message(&m, "Moved it. HOME has to restart.", true);
    CHECK(om_press(&m, OMK_B).kind == OMA_RESTART && m.screen == OMS_MESSAGE); /* no "later": both keys restart */
    ovmenu_message(&m, "Done.", false);
    CHECK(om_press(&m, OMK_B).kind == OMA_NONE && m.screen == OMS_LIST);
}

static void test_ovmenu_draw(void)
{
    static uint8_t mem[320 * 240 * 4 + 64]; /* guard bytes after the screen */
    Fb fb;
    OvMenu m;
    for (uint32_t fmt = 0; fmt <= 4; fmt++) {
        memset(mem, 0xAB, sizeof mem);
        uint32_t stride = 240u * (fmt == 0 ? 4 : fmt == 1 ? 3 : 2);
        CHECK(fb_open(&fb, mem, fmt, stride, 320, 240));
        om_fill(700);
        ovmenu_init(&m, g_it, 702, g_fo, 2, -1, "HOME");
        ovmenu_draw(&m, &fb);
        CHECK(fb_read(&fb, 2, 2) == fb_read(&fb, 100, 3)); /* the header is one color */
        CHECK(fb_read(&fb, 100, 100) != fb_read(&fb, 2, 2)); /* and it is not the background */
    }
    CHECK(fb_open(&fb, mem, 2, 480, 320, 240));

    /* the highlighted row moves with the cursor */
    om_fill(10);
    ovmenu_init(&m, g_it, 12, g_fo, 2, -1, "HOME");
    ovmenu_draw(&m, &fb);
    uint32_t hi = fb_read(&fb, 200, 28 + 0 * 16 + 2);
    CHECK(hi != fb_read(&fb, 200, 28 + 3 * 16 + 2));
    om_press(&m, OMK_DOWN);
    om_press(&m, OMK_DOWN);
    om_press(&m, OMK_DOWN);
    ovmenu_draw(&m, &fb);
    CHECK(fb_read(&fb, 200, 28 + 3 * 16 + 2) == hi && fb_read(&fb, 200, 28 + 0 * 16 + 2) != hi);

    /* every screen draws, with long names, with no folders and with nothing, inside the guard bytes */
    snprintf(g_it[5].label, OM_LABEL, "%.39s", "A very very long title name that must be cut at the edge");
    memset(mem + 320 * 240 * 2, 0xAB, 64);
    ovmenu_init(&m, g_it, 12, g_fo, 2, -1, "HOME");
    for (int i = 0; i < 5; i++) om_press(&m, OMK_DOWN);
    ovmenu_draw(&m, &fb);
    om_press(&m, OMK_A);
    ovmenu_draw(&m, &fb); /* context */
    om_press(&m, OMK_A);
    ovmenu_draw(&m, &fb); /* pick */
    om_press(&m, OMK_B);
    om_press(&m, OMK_DOWN);
    OmAction a = om_press(&m, OMK_A);
    CHECK(a.kind == OMA_DETAILS);
    OmDetails d = {.removable = true, .extras = 1, .dsiware = true};
    snprintf(d.kind, sizeof d.kind, "DSiWare");
    snprintf(d.media, sizeof d.media, "console memory");
    snprintf(d.rom, sizeof d.rom, "/roms/nds/%0100d.nds", 7);
    ovmenu_details(&m, &d);
    ovmenu_draw(&m, &fb); /* confirm */
    ovmenu_message(&m, "Removed it. Its save data was kept. Removed it. Its save data was kept. Removed it. Its save data was kept. Removed it. Its save data was kept.", true);
    ovmenu_draw(&m, &fb); /* message */
    ovmenu_init(&m, g_it, 0, g_fo, 0, 1, "A folder with a name that is long");
    ovmenu_draw(&m, &fb);
    for (int i = 0; i < 64; i++) CHECK(mem[320 * 240 * 2 + i] == 0xAB); /* nothing written past the screen */
}

/* ---- names ----------------------------------------------------------------------------- */

static void test_names(void)
{
    static uint8_t cache[2 * CACHE_ENTRY], cached[2 * SMDH_SIZE];
    memset(cache, 0, sizeof cache);
    memset(cached, 0, sizeof cached);
    uint64_t tid = GAME(7);
    for (int i = 0; i < 8; i++) cache[CACHE_ENTRY + 8 + i] = (uint8_t)(tid >> (8 * i));
    memcpy(cached + SMDH_SIZE, "SMDH", 4);
    const char *title = "  Zelda  The   Minish Cap";
    for (size_t i = 0; title[i]; i++) cached[SMDH_SIZE + 8 + 0x200 * 1 + 2 * i] = (uint8_t)title[i]; /* English */
    static NameDB db;
    memset(&db, 0, sizeof db);
    namedb_load_cache(&db, cache, sizeof cache, cached, sizeof cached);
    const NameEntry *e = namedb_find(&db, tid);
    CHECK(db.n == 1 && e && strcmp(e->name, "Zelda The Minish Cap") == 0 && e->cache_idx == 1);
    CHECK(!namedb_find(&db, GAME(8)));
    namedb_set(&db, tid, 1, "Renamed");
    CHECK(db.n == 1 && strcmp(namedb_find(&db, tid)->name, "Renamed") == 0);
}

/* ---- safe writes ----------------------------------------------------------------------- */

typedef struct {
    uint8_t l[HL_LAUNCHER_SIZE], s[HL_SAVEDATA_SIZE];
    int ops, fail_at, corrupt_after_write, commit_fail_launcher, writes;
    size_t last_len;
} Mem;

static int m_read(void *c, StoreFile f, uint64_t off, uint8_t *buf, size_t len)
{
    Mem *m = c;
    memcpy(buf, (f == STORE_LAUNCHER ? m->l : m->s) + off, len);
    return 0;
}

static int m_write(void *c, StoreFile f, uint64_t off, const uint8_t *buf, size_t len)
{
    Mem *m = c;
    if (++m->ops == m->fail_at) return 0x77;
    memcpy((f == STORE_LAUNCHER ? m->l : m->s) + off, buf, len);
    if (m->corrupt_after_write && f == STORE_LAUNCHER && buf[0] != 0xEE) (f == STORE_LAUNCHER ? m->l : m->s)[off] ^= 0x40;
    m->writes++;
    m->last_len = len;
    return 0;
}

static int m_commit(void *c, StoreFile f)
{
    Mem *m = c;
    return f == STORE_LAUNCHER && m->commit_fail_launcher ? 0x55 : 0;
}

static void test_store(void)
{
    static Mem m;
    static uint8_t cl[HL_LAUNCHER_SIZE], cs[HL_SAVEDATA_SIZE], tl[HL_LAUNCHER_SIZE], ts[HL_SAVEDATA_SIZE];
    sample();
    memcpy(cl, L, sizeof L);
    memcpy(cs, S, sizeof S);
    memcpy(tl, L, sizeof L);
    memcpy(ts, S, sizeof S);
    CHECK(hl_move(tl, sizeof tl, ts, sizeof ts, GAME(6), -1) == HL_OK); /* G6 is in SaveData, the folder's other title in Launcher: both change */
    CHECK(memcmp(tl, cl, sizeof tl) != 0 && memcmp(ts, cs, sizeof ts) != 0);
    Store st = {&m, m_read, m_write, m_commit};
    int err = 0;

    memset(&m, 0, sizeof m);
    memcpy(m.l, cl, sizeof cl);
    memcpy(m.s, cs, sizeof cs);
    CHECK(store_apply_layout(&st, cl, cs, tl, ts, &err) == STORE_OK);
    CHECK(memcmp(m.l, tl, sizeof tl) == 0 && memcmp(m.s, ts, sizeof ts) == 0);
    CHECK(m.writes == 2 && m.last_len < 1024); /* only the changed span, not whole files */

    for (int fail = 1; fail <= 2; fail++) { /* a failing write puts the originals back */
        memset(&m, 0, sizeof m);
        memcpy(m.l, cl, sizeof cl);
        memcpy(m.s, cs, sizeof cs);
        m.fail_at = fail;
        CHECK(store_apply_layout(&st, cl, cs, tl, ts, &err) == STORE_WRITE_FAILED && err == 0x77);
        CHECK(memcmp(m.l, cl, sizeof cl) == 0 && memcmp(m.s, cs, sizeof cs) == 0);
    }

    memset(&m, 0, sizeof m); /* Launcher.dat refuses to commit */
    memcpy(m.l, cl, sizeof cl);
    memcpy(m.s, cs, sizeof cs);
    m.commit_fail_launcher = 1;
    CHECK(store_apply_layout(&st, cl, cs, tl, ts, &err) == STORE_WRITE_FAILED && err == 0x55);
    CHECK(memcmp(m.s, cs, sizeof cs) == 0);

    memset(&m, 0, sizeof m); /* what reads back differs */
    memcpy(m.l, cl, sizeof cl);
    memcpy(m.s, cs, sizeof cs);
    m.corrupt_after_write = 1;
    CHECK(store_apply_layout(&st, cl, cs, tl, ts, &err) == STORE_VERIFY_FAILED);

    memset(&m, 0, sizeof m); /* nothing to write */
    memcpy(m.l, cl, sizeof cl);
    memcpy(m.s, cs, sizeof cs);
    CHECK(store_apply_layout(&st, cl, cs, cl, cs, &err) == STORE_OK && m.writes == 0);
}

int main(void)
{
    test_reading();
    test_folder_names();
    test_move_into_folder();
    test_move_to_top();
    test_move_first_free_skips_card();
    test_last_title_removes_folder();
    test_refusals();
    test_invalid_layouts();
    test_folder_full_and_top_full();
    test_random_moves_keep_layout_valid();
    test_fixture();
    test_kinds();
    test_rom_paths();
    test_uninstall_plan();
    test_trigger();
    test_config();
    test_probe();
    test_fb();
    test_ovmenu_navigation();
    test_ovmenu_context();
    test_ovmenu_uninstall();
    test_ovmenu_draw();
    test_names();
    test_store();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
