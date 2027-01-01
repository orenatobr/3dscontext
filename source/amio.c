#include "amio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Result amio_init(void)
{
    Result rc = amInit();
    if (R_FAILED(rc)) return rc;
    bool available = false;
    if (R_SUCCEEDED(AM_QueryAvailableExternalTitleDatabase(&available)) && !available) AM_InitializeExternalTitleDatabase(false);
    return 0;
}

void amio_exit(void) { amExit(); }

static bool list_media(FS_MediaType m, uint64_t **out, size_t *n)
{
    u32 count = 0;
    *out = NULL;
    *n = 0;
    if (R_FAILED(AM_GetTitleCount(m, &count))) return true; /* no SD card, or no titles: an empty list, not a failure */
    uint64_t *ids = malloc(sizeof *ids * (count ? count : 1));
    if (!ids) return false;
    u32 read = 0;
    if (count && R_FAILED(AM_GetTitleList(&read, m, count, ids))) read = 0;
    *out = ids;
    *n = read;
    return true;
}

bool amio_list(Installed *in)
{
    memset(in, 0, sizeof *in);
    if (!list_media(MEDIATYPE_SD, &in->sd, &in->nsd) || !list_media(MEDIATYPE_NAND, &in->nand, &in->nnand)) {
        amio_free(in);
        return false;
    }
    return true;
}

void amio_free(Installed *in)
{
    free(in->sd);
    free(in->nand);
    memset(in, 0, sizeof *in);
}

void amio_product_code(uint8_t media, uint64_t tid, char out[16])
{
    memset(out, 0, 16);
    if (R_FAILED(AM_GetTitleProductCode((FS_MediaType)media, tid, out))) out[0] = '\0';
    out[15] = '\0';
}

bool amio_rom_text(uint8_t media, uint64_t tid, char *out, size_t cap)
{
    if (R_FAILED(romfsMountFromTitle(tid, (FS_MediaType)media, "ctxrom"))) return false;
    FILE *f = fopen("ctxrom:/path.txt", "rb");
    size_t n = 0;
    if (f) {
        n = fread(out, 1, cap - 1, f);
        fclose(f);
    }
    romfsUnmount("ctxrom");
    out[n] = '\0';
    return n > 0;
}

Result amio_delete(const UnStep *s)
{
    Result rc = AM_DeleteTitle((FS_MediaType)s->media, s->tid);
    if (R_FAILED(rc)) return rc;
    if (s->ticket) AM_DeleteTicket(s->tid); /* a missing ticket is not a failure of the uninstall */
    return 0;
}
