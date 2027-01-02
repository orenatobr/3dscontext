#include "home.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/homelayout.h"
#include "../fsio.h"

#define LANG_BYTES 0x80 /* a short title: 64 UTF-16 units */

/* The name of every title HOME has cached. A whole CacheD.dat is 5 MB and the service has no such memory,
 * so read only the short title of each block, English first and the other languages if it is empty. */
static void load_names(const HomeFs *fs, const uint8_t *cache, size_t cache_len, NameDB *db)
{
    Handle fh;
    if (R_FAILED(FSUSER_OpenFile(&fh, fs->ext, fsMakePath(PATH_ASCII, "/CacheD.dat"), FS_OPEN_READ, 0))) return;
    uint8_t *blk = malloc(8 + 0x200 * 17); /* an SMDH with only the titles filled in */
    if (!blk) {
        FSFILE_Close(fh);
        return;
    }
    static const int order[17] = {1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    size_t count = cache_len / CACHE_ENTRY;
    for (size_t i = 0; i < count; i++) {
        uint64_t tid = rd64(cache + i * CACHE_ENTRY + 8);
        if (tid == 0 || tid == TID_EMPTY) continue;
        memset(blk, 0, 8 + 0x200 * 17);
        memcpy(blk, "SMDH", 4);
        bool any = false;
        for (int k = 0; k < 17 && !any; k++) {
            u32 got = 0;
            uint8_t *dst = blk + 8 + 0x200 * order[k];
            if (R_FAILED(FSFILE_Read(fh, &got, (u64)i * SMDH_SIZE + 8 + 0x200 * (u64)order[k], dst, LANG_BYTES)) || got != LANG_BYTES) continue;
            any = dst[0] || dst[1];
        }
        char title[NAME_MAX_BYTES];
        if (any && smdh_title(blk, title, sizeof title)) namedb_set(db, tid, i, title);
    }
    free(blk);
    FSFILE_Close(fh);
}

int home_load(HomeData *h, char *err, size_t cap)
{
    memset(h, 0, sizeof *h);
    h->region = region_detect();
    HomeFs fs;
    Result rc = fsio_open(&fs, h->region);
    if (R_FAILED(rc)) {
        snprintf(err, cap, "Could not open the HOME saves (0x%08lX). This service is built for another region or HOME keeps them open.", (unsigned long)rc);
        return -1;
    }
    uint8_t *cache = NULL;
    size_t cache_len = 0;
    rc = fsio_read_all(fs.sys, "/Launcher.dat", &h->launcher, &h->nlauncher, NULL);
    if (R_SUCCEEDED(rc)) rc = fsio_read_all(fs.ext, "/SaveData.dat", &h->save, &h->nsave, NULL);
    if (R_SUCCEEDED(rc)) rc = fsio_read_all(fs.ext, "/Cache.dat", &cache, &cache_len, NULL);
    if (R_SUCCEEDED(rc)) {
        h->names = calloc(1, sizeof *h->names);
        if (h->names) load_names(&fs, cache, cache_len, h->names);
    }
    fsio_close(&fs);
    free(cache);
    if (R_FAILED(rc) || !h->names) {
        snprintf(err, cap, "Could not read the HOME saves (0x%08lX).", (unsigned long)rc);
        home_free(h);
        return -1;
    }
    if (h->nlauncher != HL_LAUNCHER_SIZE || h->nsave != HL_SAVEDATA_SIZE) {
        snprintf(err, cap, "The HOME files have an unexpected size. Nothing was changed.");
        home_free(h);
        return -1;
    }
    return 0;
}

void home_free(HomeData *h)
{
    free(h->launcher);
    free(h->save);
    free(h->names);
    memset(h, 0, sizeof *h);
}
