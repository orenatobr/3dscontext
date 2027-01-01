/* Host tool: list or edit real HOME layout files with the same code the console runs.
 *
 *   ctx_cli list Launcher.dat SaveData.dat
 *   ctx_cli move Launcher.dat SaveData.dat TITLE_ID_HEX FOLDER_INDEX OUT_DIR   (FOLDER_INDEX -1 = top level)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "homelayout.h"

static uint8_t *slurp(const char *path, size_t want)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *b = malloc(want + 1);
    size_t n = b ? fread(b, 1, want + 1, f) : 0;
    fclose(f);
    if (n != want) { free(b); return NULL; }
    return b;
}

static int spit(const char *dir, const char *name, const uint8_t *b, size_t n)
{
    char p[512];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) return 1;
    int bad = fwrite(b, 1, n, f) != n;
    return fclose(f) || bad;
}

static int run(int argc, char **argv, uint8_t *l, uint8_t *s)
{
    if (strcmp(argv[1], "list") == 0) {
        static HlCell top[HL_SLOTS * 2 + HL_FOLDERS], in[HL_SLOTS * 2];
        size_t n = hl_top(l, s, top, sizeof top / sizeof *top);
        HlFolder fo[HL_FOLDERS];
        size_t nf = hl_folders(l, s, fo, HL_FOLDERS);
        for (size_t i = 0; i < n; i++) {
            if (!top[i].is_folder) { printf("%3d %016llX\n", top[i].pos, (unsigned long long)top[i].tid); continue; }
            for (size_t k = 0; k < nf; k++) {
                if (fo[k].idx != top[i].folder) continue;
                printf("%3d [folder %d] %s (%d)\n", top[i].pos, fo[k].idx, fo[k].name, fo[k].count);
                size_t m = hl_in_folder(l, s, fo[k].idx, in, sizeof in / sizeof *in);
                for (size_t j = 0; j < m; j++) printf("      %3d %016llX\n", in[j].pos, (unsigned long long)in[j].tid);
            }
        }
        return 0;
    }
    if (strcmp(argv[1], "move") == 0 && argc == 7) {
        HlStatus st = hl_move(l, HL_LAUNCHER_SIZE, s, HL_SAVEDATA_SIZE, strtoull(argv[4], NULL, 16), atoi(argv[5]));
        printf("%s\n", hl_status_text(st));
        if (st != HL_OK) return 1;
        return spit(argv[6], "Launcher.dat", l, HL_LAUNCHER_SIZE) || spit(argv[6], "SaveData.dat", s, HL_SAVEDATA_SIZE);
    }
    fprintf(stderr, "unknown command\n");
    return 2;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: see the top of tools/ctx_cli.c\n"); return 2; }
    uint8_t *l = slurp(argv[2], HL_LAUNCHER_SIZE), *s = slurp(argv[3], HL_SAVEDATA_SIZE);
    if (!l || !s) {
        fprintf(stderr, "cannot read the layout files (wrong size?)\n");
        free(l);
        free(s);
        return 1;
    }
    int rc = run(argc, argv, l, s);
    free(l);
    free(s);
    return rc;
}
