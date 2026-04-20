#ifndef FB_H
#define FB_H

#include "../include/types.h"
#include "../kernel/pmm.h"   /* multiboot_info_t */

/* ── Colour packing ── */
#define RGB(r,g,b)   ((uint32_t)(((r)<<16)|((g)<<8)|(b)))
#define RGBA(r,g,b,a) ((uint32_t)(((a)<<24)|((r)<<16)|((g)<<8)|(b)))

/* ── DevOS colour palette ── */
#define COL_BG          RGB(0x0d, 0x11, 0x17)   /* near-black blue */
#define COL_SURFACE     RGB(0x16, 0x21, 0x3e)   /* dark navy */
#define COL_SURFACE2    RGB(0x1a, 0x2a, 0x4a)
#define COL_ACCENT      RGB(0x00, 0xb4, 0xd8)   /* cyan */
#define COL_ACCENT2     RGB(0x90, 0xe0, 0xef)   /* light cyan */
#define COL_HIGHLIGHT   RGB(0xe9, 0x45, 0x60)   /* pink-red */
#define COL_TEXT        RGB(0xe0, 0xe6, 0xf0)   /* near-white */
#define COL_TEXT_DIM    RGB(0x8a, 0x99, 0xb0)
#define COL_WHITE       RGB(0xff, 0xff, 0xff)
#define COL_BLACK       RGB(0x00, 0x00, 0x00)
#define COL_WIN_TITLE   RGB(0x0f, 0x34, 0x60)
#define COL_WIN_BODY    RGB(0x13, 0x1c, 0x2e)
#define COL_TASKBAR     RGB(0x0a, 0x0e, 0x1a)
#define COL_DOCK        RGB(0x12, 0x1a, 0x2e)
#define COL_GREEN       RGB(0x39, 0xd3, 0x53)
#define COL_YELLOW      RGB(0xff, 0xd1, 0x66)
#define COL_RED         RGB(0xe9, 0x45, 0x60)

void fb_init(multiboot_info_t *mbi);
uint32_t fb_width(void);
uint32_t fb_height(void);

/* ── Primitive drawing ── */
void fb_putpixel(int32_t x, int32_t y, uint32_t color);
void fb_fill(uint32_t color);
void fb_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
void fb_rect_outline(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t thickness);
void fb_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
void fb_circle(int32_t cx, int32_t cy, int32_t r, uint32_t color);
void fb_circle_fill(int32_t cx, int32_t cy, int32_t r, uint32_t color);
void fb_gradient_rect(int32_t x, int32_t y, int32_t w, int32_t h,
                      uint32_t col_top, uint32_t col_bottom);
/* ── Clipping ── */
void fb_set_clip(int32_t x, int32_t y, int32_t w, int32_t h);
void fb_clear_clip(void);

/* ── Buffer swap (double buffer) ── */
void fb_swap(void);

#endif /* FB_H */
