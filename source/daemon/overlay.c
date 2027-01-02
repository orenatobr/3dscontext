#include "overlay.h"

#include "../core/trigger.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define PA_PTR(pa) ((volatile uint32_t *)((uint32_t)(pa) | 0x80000000u)) /* Luma3DS: all physical memory, uncached, in every process */

#define GPU_TOP_ADDR_1 0x10400468
#define GPU_TOP_ADDR_2 0x1040046C
#define GPU_TOP_FMT 0x10400470
#define GPU_TOP_SEL 0x10400478
#define GPU_TOP_STRIDE 0x10400490
#define GPU_BOT_ADDR_1 0x10400568
#define GPU_BOT_ADDR_2 0x1040056C
#define GPU_BOT_FMT 0x10400570
#define GPU_BOT_SEL 0x10400578
#define GPU_BOT_STRIDE 0x10400590
static const uint32_t GPU_BUSY[4] = {0x1040001C, 0x1040002C, 0x10400C18, 0x104018F0}; /* memory fills, transfer, command list: bit 0 = running */

#define FREEZE_ALL 0x10000, 2 | 1 /* KernelSetState: toggles the freeze of applets, applications and the GPU service */

uint32_t overlay_pad(void) { return pad_from_io(*(volatile uint32_t *)0x1EC46000); }

static uint32_t reg(uint32_t pa) { return *PA_PTR(pa); }

int overlay_open(Overlay *ov)
{
    memset(ov, 0, sizeof *ov);
    svcKernelSetState(FREEZE_ALL);
    ov->frozen = true;
    svcSleepThread(1000 * 1000LL);
    for (int i = 0; i < 100; i++) { /* let the GPU finish what it was doing, at most 100 ms */
        uint32_t busy = 0;
        for (int k = 0; k < 4; k++) busy |= reg(GPU_BUSY[k]);
        if (!(busy & 1)) break;
        svcSleepThread(1000 * 1000LL);
    }
    ov->bottom_fmt = reg(GPU_BOT_FMT);
    ov->bottom_stride = reg(GPU_BOT_STRIDE);
    ov->bottom_sel = reg(GPU_BOT_SEL);
    ov->bottom_pa = reg((ov->bottom_sel & 1) ? GPU_BOT_ADDR_2 : GPU_BOT_ADDR_1);
    ov->top_fmt = reg(GPU_TOP_FMT);
    ov->top_stride = reg(GPU_TOP_STRIDE);
    ov->top_sel = reg(GPU_TOP_SEL);
    ov->top_pa = reg((ov->top_sel & 1) ? GPU_TOP_ADDR_2 : GPU_TOP_ADDR_1);
    bool ok = fb_range_ok(ov->bottom_pa, ov->bottom_stride, 320) &&
              fb_open(&ov->bottom, (uint8_t *)PA_PTR(ov->bottom_pa), ov->bottom_fmt, ov->bottom_stride, 320, 240);
    ov->have_top = fb_range_ok(ov->top_pa, ov->top_stride, 400) &&
                   fb_open(&ov->top, (uint8_t *)PA_PTR(ov->top_pa), ov->top_fmt, ov->top_stride, 400, 240);
    if (!ok) { /* the registers hold nothing a framebuffer can be: draw on nothing */
        overlay_close(ov);
        return -1;
    }
    return 0;
}

/* The framebuffer is mapped through Luma's bit31 window, and a buffer in that window cannot go through an IPC call:
 * the kernel dies trying to map it into the fs process (the first run crashed fs this way). Every byte goes through
 * this chunk of ordinary memory. */
#define CHUNK 8192
static uint8_t g_chunk[CHUNK];

static bool write_file(const char *path, const uint8_t *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = true;
    for (size_t off = 0; off < n && ok; off += CHUNK) {
        size_t k = n - off < CHUNK ? n - off : CHUNK;
        memcpy(g_chunk, data + off, k);
        ok = fwrite(g_chunk, 1, k, f) == k;
    }
    return fclose(f) == 0 && ok;
}

void overlay_shot(const Overlay *ov, long long seconds)
{
    char p[96], info[400];
    mkdir("sdmc:/3ds/3dscontext/shot", 0777);
    snprintf(info, sizeof info,
             "bottom pa=%08lX fmt=%08lX stride=%lu sel=%lu\ntop pa=%08lX fmt=%08lX stride=%lu sel=%lu\n",
             (unsigned long)ov->bottom_pa, (unsigned long)ov->bottom_fmt, (unsigned long)ov->bottom_stride, (unsigned long)ov->bottom_sel,
             (unsigned long)ov->top_pa, (unsigned long)ov->top_fmt, (unsigned long)ov->top_stride, (unsigned long)ov->top_sel);
    snprintf(p, sizeof p, "sdmc:/3ds/3dscontext/shot/%lld.txt", seconds);
    write_file(p, (const uint8_t *)info, strlen(info));
    snprintf(p, sizeof p, "sdmc:/3ds/3dscontext/shot/%lld-bottom.bin", seconds);
    write_file(p, ov->bottom.base, (size_t)ov->bottom.stride * 320);
    if (ov->have_top) {
        snprintf(p, sizeof p, "sdmc:/3ds/3dscontext/shot/%lld-top.bin", seconds);
        write_file(p, ov->top.base, (size_t)ov->top.stride * 400);
    }
}

bool overlay_backup(Overlay *ov)
{
    mkdir("sdmc:/3ds/3dscontext/shot", 0777);
    bool ok = write_file(RESTORE_PATH, ov->bottom.base, (size_t)ov->bottom.stride * 320);
    ov->backed_up = ok;
    return ok;
}

void overlay_close(Overlay *ov)
{
    if (ov->backed_up) {
        FILE *f = fopen(RESTORE_PATH, "rb");
        if (f) {
            size_t n = (size_t)ov->bottom.stride * 320;
            fseek(f, 0, SEEK_END);
            bool whole = (size_t)ftell(f) == n; /* only a file that is exactly the screen goes back */
            fseek(f, 0, SEEK_SET);
            for (size_t off = 0; whole && off < n; off += CHUNK) { /* through the chunk, see write_file */
                size_t k = n - off < CHUNK ? n - off : CHUNK;
                if (fread(g_chunk, 1, k, f) != k) break;
                memcpy(ov->bottom.base + off, g_chunk, k);
            }
            fclose(f);
        }
        ov->backed_up = false;
    }
    if (ov->frozen) {
        svcKernelSetState(FREEZE_ALL);
        ov->frozen = false;
    }
}
