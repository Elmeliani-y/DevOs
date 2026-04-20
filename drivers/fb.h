#ifndef FB_H
#define FB_H

#include "../include/types.h"
#include "../kernel/pmm.h"   /* multiboot_info_t */

/* ── Colour packing ── */
#define RGB(r,g,b)   ((uint32_t)(((r)<<16)|((g)<<8)|(b)))
#define RGBA(r,g,b,a) ((uint32_t)(((a)<<24)|((r)<<16)|((g)<<8)|(b)))

/* ── DevOS / macOS-inspired colour palette ── */
#define COL_BG          RGB(0x1c, 0x1c, 0x2a)   /* macOS dark bg */
#define COL_SURFACE     RGB(0x28, 0x28, 0x3c)   /* elevated surface */
#define COL_SURFACE2    RGB(0x34, 0x34, 0x4e)
#define COL_ACCENT      RGB(0x00, 0x7a, 0xff)   /* macOS blue */
#define COL_ACCENT2     RGB(0x5a, 0xc8, 0xfa)   /* light blue */
#define COL_HIGHLIGHT   RGB(0xff, 0x37, 0x5d)   /* macOS red */
#define COL_TEXT        RGB(0xf2, 0xf2, 0xf7)   /* near-white */
#define COL_TEXT_DIM    RGB(0x8e, 0x8e, 0x93)
#define COL_WHITE       RGB(0xff, 0xff, 0xff)
#define COL_BLACK       RGB(0x00, 0x00, 0x00)
/* macOS window chrome */
#define COL_WIN_TITLE   RGB(0x2d, 0x2d, 0x3f)   /* vibrancy dark */
#define COL_WIN_BODY    RGB(0x1e, 0x1e, 0x2e)
#define COL_TASKBAR     RGB(0x18, 0x18, 0x28)
#define COL_DOCK        RGB(0x2c, 0x2c, 0x3e)
/* Traffic-light button colours (macOS) */
#define COL_TL_RED      RGB(0xff, 0x5f, 0x57)   /* close */
#define COL_TL_YELLOW   RGB(0xff, 0xbd, 0x2e)   /* minimise */
#define COL_TL_GREEN    RGB(0x28, 0xc8, 0x40)   /* maximise */
/* General purpose */
#define COL_GREEN       RGB(0x30, 0xd1, 0x58)   /* macOS green */
#define COL_YELLOW      RGB(0xff, 0xd6, 0x0a)
#define COL_RED         RGB(0xff, 0x37, 0x5d)
#define COL_ORANGE      RGB(0xff, 0x9f, 0x0a)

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
/* Fast solid rect – uses memset32 row-by-row, honours clip */
void fb_rect_fast(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
/* ── Clipping ── */
void fb_set_clip(int32_t x, int32_t y, int32_t w, int32_t h);
void fb_clear_clip(void);

/* ── Buffer swap (double buffer) ── */
void fb_swap(void);

#endif /* FB_H */
