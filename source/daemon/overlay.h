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
    bool backed_up; /* the bottom screen is saved in RESTORE_PATH */
} Overlay;

/** The bottom screen as it was, kept on the SD card: the service has no spare memory for a 300 KB copy. */
#define RESTORE_PATH "sdmc:/3ds/3dscontext/shot/restore.bin"

/** Freeze the system, find the framebuffers on display. @return 0, or a negative code (the system is thawed again). */
int overlay_open(Overlay *ov);

/** Write both screens as they are now to sdmc:/3ds/3dscontext/shot/<seconds>.{txt,-bottom.bin,-top.bin}. */
void overlay_shot(const Overlay *ov, long long seconds);

/** The keys held right now, from the pad register (bits 0..11 as in core/ovmenu.h). */
uint32_t overlay_pad(void);

/** Save the whole bottom screen to RESTORE_PATH before drawing on it. @return false when it could not be saved:
 *  then do not draw, HOME repaints the screen by itself once it runs again. */
bool overlay_backup(Overlay *ov);

/** Put the saved screen back and thaw the system. Safe to call when nothing was saved. */
void overlay_close(Overlay *ov);

#endif
