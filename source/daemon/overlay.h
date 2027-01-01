/** @file overlay.h
 *  Draw over the HOME Menu from the background service, the way Rosalina's menu does: freeze the
 *  other processes, draw into the bottom screen's own framebuffer, put the pixels back, thaw.
 *
 *  Needs Luma3DS: its kernel extension maps all physical memory at (address | 1 << 31) for every
 *  process, and its KernelSetState(0x10000) freezes every process that is not a system module.
 */
#ifndef CTX_OVERLAY_H
#define CTX_OVERLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../core/fb.h"

typedef struct {
    Fb bottom, top;
    bool frozen, have_top;
    uint32_t bottom_pa, top_pa; /* physical addresses of the buffers on display */
    uint32_t bottom_fmt, bottom_stride, top_fmt, top_stride, bottom_sel, top_sel;
    int rx, ry, rw, rh; /* the rectangle saved for restoring */
} Overlay;

/** Freeze the system, find the framebuffers on display. @return 0, or a negative code (the system is thawed again). */
int overlay_open(Overlay *ov);

/** Write both screens as they are now to sdmc:/3ds/3dscontext/shot/<seconds>.{txt,-bottom.bin,-top.bin}. */
void overlay_shot(const Overlay *ov, long long seconds);

/** Save the rectangle about to be drawn over, so overlay_close can put it back. Call once. */
bool overlay_claim(Overlay *ov, int x, int y, int w, int h);

/** Put the saved pixels back and thaw the system. Safe to call when nothing was claimed. */
void overlay_close(Overlay *ov);

#endif
