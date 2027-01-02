#include "fb.h"

#include <string.h>

#include "font8x8.h"

static const uint8_t BPP[5] = {4, 3, 2, 2, 2};

bool fb_open(Fb *fb, uint8_t *base, uint32_t fmt_reg, uint32_t stride, int w, int h)
{
    uint8_t fmt = fmt_reg & 7;
    if (!base || fmt > 4 || w <= 0 || h <= 0 || stride < (uint32_t)h * BPP[fmt]) return false;
    *fb = (Fb){base, stride, fmt, BPP[fmt], w, h};
    return true;
}

bool fb_range_ok(uint32_t pa, uint32_t stride, int cols)
{
    if (cols <= 0 || cols > 400 || stride == 0 || stride > 1024) return false; /* 240 pixels of 4 bytes is 960 */
    uint32_t bytes = stride * (uint32_t)cols; /* at most 1024 * 400: no overflow */
    struct { uint32_t lo, hi; } const area[2] = {{0x18000000u, 0x18600000u}, {0x20000000u, 0x30000000u}};
    for (int i = 0; i < 2; i++)
        if (pa >= area[i].lo && pa <= area[i].hi && bytes <= area[i].hi - pa) return true;
    return false;
}

static uint8_t *at(const Fb *fb, int x, int y) { return fb->base + (size_t)x * fb->stride + (size_t)(fb->h - 1 - y) * fb->bpp; }
static bool inside(const Fb *fb, int x, int y) { return x >= 0 && y >= 0 && x < fb->w && y < fb->h; }

void fb_pixel(const Fb *fb, int x, int y, uint32_t rgb)
{
    if (!inside(fb, x, y)) return;
    uint8_t r = (uint8_t)(rgb >> 16), g = (uint8_t)(rgb >> 8), b = (uint8_t)rgb;
    uint8_t *p = at(fb, x, y);
    switch (fb->fmt) {
    case 0: p[0] = 0xFF; p[1] = b; p[2] = g; p[3] = r; break;
    case 1: p[0] = b; p[1] = g; p[2] = r; break;
    case 2: { uint16_t v = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); break; }
    case 3: { uint16_t v = (uint16_t)((r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | 1); p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); break; }
    default: { uint16_t v = (uint16_t)((r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | 0xF); p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); break; }
    }
}

uint32_t fb_read(const Fb *fb, int x, int y)
{
    if (!inside(fb, x, y)) return 0;
    const uint8_t *p = at(fb, x, y);
    uint32_t r, g, b;
    switch (fb->fmt) {
    case 0: r = p[3]; g = p[2]; b = p[1]; break;
    case 1: r = p[2]; g = p[1]; b = p[0]; break;
    case 2: { uint32_t v = (uint32_t)(p[0] | p[1] << 8); r = (v >> 11) << 3; g = ((v >> 5) & 0x3F) << 2; b = (v & 0x1F) << 3; break; }
    case 3: { uint32_t v = (uint32_t)(p[0] | p[1] << 8); r = (v >> 11) << 3; g = ((v >> 6) & 0x1F) << 3; b = ((v >> 1) & 0x1F) << 3; break; }
    default: { uint32_t v = (uint32_t)(p[0] | p[1] << 8); r = (v >> 12) << 4; g = ((v >> 8) & 0xF) << 4; b = ((v >> 4) & 0xF) << 4; break; }
    }
    return r << 16 | g << 8 | b;
}

void fb_fill(const Fb *fb, int x, int y, int w, int h, uint32_t rgb)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) fb_pixel(fb, i, j, rgb);
}

void fb_frame(const Fb *fb, int x, int y, int w, int h, uint32_t rgb)
{
    fb_fill(fb, x, y, w, 1, rgb);
    fb_fill(fb, x, y + h - 1, w, 1, rgb);
    fb_fill(fb, x, y, 1, h, rgb);
    fb_fill(fb, x + w - 1, y, 1, h, rgb);
}

int fb_text(const Fb *fb, int x, int y, const char *s, uint32_t rgb)
{
    for (; *s; s++, x += 8) {
        unsigned char c = (unsigned char)*s;
        if (c > 127) c = '?';
        for (int row = 0; row < 8; row++)
            for (int col = 0; col < 8; col++)
                if (font8x8[c][row] >> col & 1) fb_pixel(fb, x + col, y + row, rgb);
    }
    return x;
}

size_t fb_rect_bytes(const Fb *fb, int w, int h) { return w > 0 && h > 0 ? (size_t)w * (size_t)h * fb->bpp : 0; }

void fb_save(const Fb *fb, int x, int y, int w, int h, uint8_t *buf)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++, buf += fb->bpp)
            if (inside(fb, x + i, y + j)) memcpy(buf, at(fb, x + i, y + j), fb->bpp);
}

void fb_load(const Fb *fb, int x, int y, int w, int h, const uint8_t *buf)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++, buf += fb->bpp)
            if (inside(fb, x + i, y + j)) memcpy(at(fb, x + i, y + j), buf, fb->bpp);
}
