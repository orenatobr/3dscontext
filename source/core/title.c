#include "title.h"

#include <ctype.h>
#include <strings.h>
#include <string.h>

#define HI_APP 0x00040000u
#define HI_DEMO 0x00040002u
#define HI_DSIWARE 0x00048004u
#define HI_PATCH 0x0004000Eu
#define HI_DLC 0x0004008Cu
#define TID_DS_LAUNCHER 0x0004800453524C41ULL /* "SRLA": the DS cartridge icon, a system title that shares the DSiWare id range */

TitleKind title_kind(uint64_t tid, const char *product_code, const char *rom_path)
{
    uint32_t hi = (uint32_t)(tid >> 32);
    if (tid == CTX_APP_TID || tid == CTX_DAEMON_TID) return TK_SELF;
    if (tid == TID_DS_LAUNCHER) return TK_SYSTEM;
    if (hi == HI_DSIWARE) return TK_DSIWARE;
    if (hi != HI_APP && hi != HI_DEMO) return TK_SYSTEM; /* applets, system apps, modules, TWL system titles, unknown */
    if (product_code && strncmp(product_code, "CTR-H-", 6) == 0 && rom_path) return TK_FORWARDER;
    return TK_CIA;
}

const char *title_kind_name(TitleKind k)
{
    switch (k) {
    case TK_CIA: return "Game / app (CIA)";
    case TK_FORWARDER: return "Forwarder";
    case TK_DSIWARE: return "DSiWare";
    case TK_SYSTEM: return "System title";
    case TK_SELF: return "3dscontext";
    }
    return "Unknown";
}

bool title_removable(TitleKind k) { return k == TK_CIA || k == TK_FORWARDER || k == TK_DSIWARE; }

const char *title_refusal(TitleKind k)
{
    if (k == TK_SYSTEM) return "System titles can't be removed here.";
    if (k == TK_SELF) return "This is 3dscontext itself. Remove it with FBI.";
    return NULL;
}

static const char *const ROM_EXT[] = {"nds", "dsi", "srl", "gba", "gb", "gbc", "nes", "sfc", "smc", "md", "gen", "smd", "sms", "gg"};
static const char *const ROM_ROOTS[] = {"roms", "_nds", "_gba"}; /* the only top level folders a forwarder may point into */

static bool has_rom_ext(const char *p)
{
    const char *dot = strrchr(p, '.');
    if (!dot || strchr(dot, '/')) return false;
    for (size_t i = 0; i < sizeof ROM_EXT / sizeof *ROM_EXT; i++) {
        const char *a = dot + 1, *b = ROM_EXT[i];
        while (*a && *b && tolower((unsigned char)*a) == *b) a++, b++;
        if (!*a && !*b) return true;
    }
    return false;
}

bool rom_path_clean(const char *raw, size_t len, char *out, size_t cap)
{
    while (len && (raw[len - 1] == '\n' || raw[len - 1] == '\r' || raw[len - 1] == ' ' || raw[len - 1] == '\0')) len--;
    while (len && *raw == ' ') raw++, len--;
    if (!len || len > 240 || cap < len + 8) return false;
    for (size_t i = 0; i < len; i++)
        if ((unsigned char)raw[i] < 0x20 || raw[i] == 0x7F) return false;

    const char *rest = raw;
    size_t n = len;
    if (n >= 6 && strncmp(rest, "sdmc:/", 6) == 0) rest += 5, n -= 5;
    else if (n >= 4 && strncmp(rest, "sd:/", 4) == 0) rest += 3, n -= 3;
    else if (*rest != '/') return false;

    char path[256];
    memcpy(path, rest, n);
    path[n] = '\0';
    if (strstr(path, "..") || strstr(path, "//") || strchr(path, '\\') || strchr(path, ':')) return false;
    if (path[n - 1] == '/' || !has_rom_ext(path)) return false;

    /* Check component by component. FAT has short names ("NINTEN~1" is "Nintendo 3DS"), ignores a trailing
     * dot or space, and takes "." as the folder itself, so no text comparison of the whole path is safe:
     * the first folder must be one of ROM_ROOTS and no component may be one of those tricks. */
    size_t comp = 0;
    for (const char *c = path + 1; *c; comp++) {
        size_t cl = strcspn(c, "/");
        if (cl == 0 || (cl == 1 && c[0] == '.') || c[cl - 1] == '.' || c[cl - 1] == ' ' || memchr(c, '~', cl)) return false;
        if (comp == 0) {
            bool root = false;
            for (size_t i = 0; i < sizeof ROM_ROOTS / sizeof *ROM_ROOTS; i++)
                root |= strlen(ROM_ROOTS[i]) == cl && strncasecmp(c, ROM_ROOTS[i], cl) == 0;
            if (!root) return false;
        }
        c += cl + (c[cl] == '/');
    }
    if (comp < 2) return false; /* a file inside a ROM folder, not the folder itself */
    memcpy(out, "sdmc:", 5);
    memcpy(out + 5, path, n + 1);
    return true;
}

static bool in_list(const uint64_t *v, size_t n, uint64_t tid)
{
    for (size_t i = 0; i < n; i++)
        if (v[i] == tid) return true;
    return false;
}

bool title_media(uint64_t tid, const uint64_t *sd, size_t nsd, const uint64_t *nand, size_t nnand, uint8_t *media)
{
    if (in_list(sd, nsd, tid)) *media = MEDIA_SD;
    else if (in_list(nand, nnand, tid)) *media = MEDIA_NAND;
    else return false;
    return true;
}

static void add(UnPlan *p, uint64_t tid, uint8_t media, bool tickets)
{
    if (p->n < UN_MAX_STEPS) p->steps[p->n++] = (UnStep){tid, media, tickets};
}

bool uninstall_plan(UnPlan *p, TitleKind k, uint64_t tid, const uint64_t *sd, size_t nsd, const uint64_t *nand,
                    size_t nnand, bool tickets)
{
    memset(p, 0, sizeof *p);
    uint8_t media;
    if (!title_removable(k) || !title_media(tid, sd, nsd, nand, nnand, &media)) return false;
    add(p, tid, media, tickets);
    if (k == TK_DSIWARE) return true; /* TWL titles have no update or add-on content */

    uint32_t low = (uint32_t)tid;
    uint64_t patch = (uint64_t)HI_PATCH << 32 | low;
    uint8_t m;
    if (title_media(patch, sd, nsd, nand, nnand, &m)) add(p, patch, m, tickets);
    const uint64_t *lists[2] = {sd, nand};
    const size_t counts[2] = {nsd, nnand};
    const uint8_t medias[2] = {MEDIA_SD, MEDIA_NAND};
    for (int l = 0; l < 2; l++)
        for (size_t i = 0; i < counts[l]; i++)
            if ((uint32_t)(lists[l][i] >> 32) == HI_DLC && (uint32_t)lists[l][i] >> 8 == low >> 8) add(p, lists[l][i], medias[l], tickets);
    p->extras = p->n - 1;
    return true;
}

bool title_tickets_default(TitleKind k) { return k == TK_FORWARDER; }
