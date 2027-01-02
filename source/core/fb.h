/** @file fb.h
 *  Drawing into a 3DS screen framebuffer, as the GPU reads it: a column-major picture turned 90
 *  degrees, so pixel (x, y) of a screen h pixels high sits at x * stride + (h - 1 - y) * bpp.
 *  Pure code over a byte buffer: the service points it at the real framebuffer, the tests at an array.
 */
#ifndef CTX_FB_H
#define CTX_FB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *base;   /* first byte of the buffer */
    uint32_t stride; /* bytes from one column to the next */
    uint8_t fmt;     /* GPU format: 0 RGBA8, 1 RGB8, 2 RGB565, 3 RGB5A1, 4 RGBA4 */
    uint8_t bpp;     /* bytes per pixel */
    int w, h;        /* the screen as it is seen: 320x240 bottom, 400x240 top */
} Fb;

/** Describe a framebuffer from the GPU's format register (its low three bits) and stride.
 *  @return false when the format is unknown or the stride too small for @p h pixels. */
bool fb_open(Fb *fb, uint8_t *base, uint32_t fmt_reg, uint32_t stride, int w, int h);

/** True when @p cols columns of @p stride bytes starting at physical address @p pa lie entirely inside VRAM
 *  (0x18000000..0x18600000) or FCRAM (0x20000000..0x30000000), and the stride is one a screen can have.
 *  The GPU registers are read from a running console: this is what keeps a bad value from sending a read or a
 *  write across unrelated memory. */
bool fb_range_ok(uint32_t pa, uint32_t stride, int cols);

/** Colors are 0xRRGGBB. Everything is clipped to the screen. */
void fb_pixel(const Fb *fb, int x, int y, uint32_t rgb);
uint32_t fb_read(const Fb *fb, int x, int y); /* 0 when off screen; low bits lost in 16 bit formats */
void fb_fill(const Fb *fb, int x, int y, int w, int h, uint32_t rgb);
void fb_frame(const Fb *fb, int x, int y, int w, int h, uint32_t rgb); /* one pixel border */

/** Draw text with the 8x8 font, a cell per character, no background. @return the x after the last character. */
int fb_text(const Fb *fb, int x, int y, const char *s, uint32_t rgb);

/** Copy a rectangle out of the screen and back in, exactly (raw bytes, not colors). Pixels off screen are
 *  skipped on both sides, so save then load always gives the screen it started from. @p buf holds
 *  fb_rect_bytes(fb, w, h). */
size_t fb_rect_bytes(const Fb *fb, int w, int h);
void fb_save(const Fb *fb, int x, int y, int w, int h, uint8_t *buf);
void fb_load(const Fb *fb, int x, int y, int w, int h, const uint8_t *buf);

#endif
