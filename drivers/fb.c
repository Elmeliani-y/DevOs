#include "fb.h"
#include "../libc/string.h"
#include "../libc/stdio.h"

static uint32_t *fb_buf  = NULL;   /* back buffer (in RAM) */
static uint32_t *fb_phys = NULL;   /* physical framebuffer */
static uint32_t  fb_w    = 0;
static uint32_t  fb_h    = 0;
static uint32_t  fb_pitch_px = 0;

/* Software clipping rectangle */
static int32_t clip_x = 0, clip_y = 0;
static int32_t clip_w = 0, clip_h = 0;
static bool    clipping = false;

/* ── Inline bounds check ── */
static ALWAYS_INLINE bool in_clip(int32_t x, int32_t y)
{
    if (!clipping) return (x >= 0 && y >= 0 && (uint32_t)x < fb_w && (uint32_t)y < fb_h);
    return (x >= clip_x && x < clip_x + clip_w &&
            y >= clip_y && y < clip_y + clip_h);
}

void fb_init(multiboot_info_t *mbi)
{
    if (!(mbi->flags & (1 << 12))) {
        kprintf("FB: no framebuffer info from GRUB!\n");
        return;
    }

    fb_phys    = (uint32_t *)(uint32_t)mbi->framebuffer_addr;
    fb_w       = mbi->framebuffer_width;
    fb_h       = mbi->framebuffer_height;
    fb_pitch_px = mbi->framebuffer_pitch / (mbi->framebuffer_bpp / 8);

    /* Allocate back buffer in the first 3 MB free region */
    /* Simple: place it at 1.5 MB (after kernel) */
    fb_buf = (uint32_t *)0x00180000;

    clip_w = (int32_t)fb_w;
    clip_h = (int32_t)fb_h;

    kprintf("FB: %ux%u @ 0x%x (pitch=%u bpp=%u)\n",
            fb_w, fb_h, (uint32_t)fb_phys,
            mbi->framebuffer_pitch, mbi->framebuffer_bpp);
}

uint32_t fb_width(void)  { return fb_w; }
uint32_t fb_height(void) { return fb_h; }

void fb_putpixel(int32_t x, int32_t y, uint32_t color)
{
    if (!in_clip(x, y)) return;
    fb_buf[(uint32_t)y * fb_pitch_px + (uint32_t)x] = color;
}

void fb_fill(uint32_t color)
{
    uint32_t total = fb_h * fb_pitch_px;
    for (uint32_t i = 0; i < total; i++)
        fb_buf[i] = color;
}

void fb_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    /* Clamp to screen/clip region */
    int32_t x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    int32_t cx0 = clipping ? clip_x : 0;
    int32_t cy0 = clipping ? clip_y : 0;
    int32_t cx1 = clipping ? clip_x + clip_w : (int32_t)fb_w;
    int32_t cy1 = clipping ? clip_y + clip_h : (int32_t)fb_h;
    if (x0 < cx0) x0 = cx0;
    if (y0 < cy0) y0 = cy0;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    if (x0 >= x1 || y0 >= y1) return;

    int32_t rw = x1 - x0;
    for (int32_t row = y0; row < y1; row++) {
        uint32_t *dst = fb_buf + (uint32_t)row * fb_pitch_px + (uint32_t)x0;
        /* Fill row using word stores for speed */
        for (int32_t c = 0; c < rw; c++) dst[c] = color;
    }
}

/* fb_rect_fast: no clip checks, for calling inside already-clipped paths */
void fb_rect_fast(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    for (int32_t row = y; row < y + h; row++) {
        uint32_t *dst = fb_buf + (uint32_t)row * fb_pitch_px + (uint32_t)x;
        for (int32_t c = 0; c < w; c++) dst[c] = color;
    }
}

void fb_rect_outline(int32_t x, int32_t y, int32_t w, int32_t h,
                     uint32_t color, uint32_t t)
{
    fb_rect(x,         y,         w, (int32_t)t, color);          /* top */
    fb_rect(x,         y + h - (int32_t)t, w, (int32_t)t, color);/* bottom */
    fb_rect(x,         y,         (int32_t)t, h, color);          /* left */
    fb_rect(x + w - (int32_t)t, y, (int32_t)t, h, color);        /* right */
}

void fb_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color)
{
    int32_t dx = (x1 > x0 ? x1 - x0 : x0 - x1);
    int32_t dy = (y1 > y0 ? y1 - y0 : y0 - y1);
    int32_t sx = (x0 < x1 ? 1 : -1);
    int32_t sy = (y0 < y1 ? 1 : -1);
    int32_t err = dx - dy;

    while (1) {
        fb_putpixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

void fb_circle(int32_t cx, int32_t cy, int32_t r, uint32_t color)
{
    int32_t x = 0, y = r, d = 3 - 2 * r;
    while (x <= y) {
        fb_putpixel(cx + x, cy + y, color); fb_putpixel(cx - x, cy + y, color);
        fb_putpixel(cx + x, cy - y, color); fb_putpixel(cx - x, cy - y, color);
        fb_putpixel(cx + y, cy + x, color); fb_putpixel(cx - y, cy + x, color);
        fb_putpixel(cx + y, cy - x, color); fb_putpixel(cx - y, cy - x, color);
        if (d < 0) d += 4 * x + 6;
        else { d += 4 * (x - y) + 10; y--; }
        x++;
    }
}

void fb_circle_fill(int32_t cx, int32_t cy, int32_t r, uint32_t color)
{
    for (int32_t y = -r; y <= r; y++)
        for (int32_t x = -r; x <= r; x++)
            if (x*x + y*y <= r*r)
                fb_putpixel(cx + x, cy + y, color);
}

void fb_gradient_rect(int32_t x, int32_t y, int32_t w, int32_t h,
                      uint32_t col_top, uint32_t col_bottom)
{
    uint8_t r0 = (col_top >> 16) & 0xFF, g0 = (col_top >> 8) & 0xFF, b0 = col_top & 0xFF;
    uint8_t r1 = (col_bottom >> 16) & 0xFF, g1 = (col_bottom >> 8) & 0xFF, b1 = col_bottom & 0xFF;

    for (int32_t row = 0; row < h; row++) {
        uint8_t r = (uint8_t)(r0 + (int32_t)(r1 - r0) * row / h);
        uint8_t g = (uint8_t)(g0 + (int32_t)(g1 - g0) * row / h);
        uint8_t b = (uint8_t)(b0 + (int32_t)(b1 - b0) * row / h);
        uint32_t color = RGB(r, g, b);
        for (int32_t col = x; col < x + w; col++)
            fb_putpixel(col, y + row, color);
    }
}

void fb_set_clip(int32_t x, int32_t y, int32_t w, int32_t h)
{
    clip_x   = x; clip_y = y;
    clip_w   = w; clip_h = h;
    clipping = true;
}

void fb_clear_clip(void)
{
    clipping = false;
}

/* Blit back buffer → physical framebuffer */
void fb_swap(void)
{
    memcpy(fb_phys, fb_buf, fb_h * fb_pitch_px * 4);
}
