#include "desktop.h"
#include "wm.h"
#include "font.h"
#include "taskbar.h"
#include "../drivers/fb.h"
#include "../kernel/mouse.h"
#include "../kernel/keyboard.h"
#include "../kernel/timer.h"
#include "../libc/string.h"
#include "../net/net.h"

static uint32_t screen_w, screen_h;

/* ── macOS-style wallpaper ── */
static void draw_background(void)
{
    /* Multi-stop gradient: deep purple → dark blue → midnight */
    int32_t sw = (int32_t)screen_w;
    int32_t sh = (int32_t)screen_h;
    fb_gradient_rect(0, 0, sw, sh / 2,
                     RGB(0x1a, 0x08, 0x3e),  /* deep purple top */
                     RGB(0x0d, 0x1b, 0x50)); /* navy mid */
    fb_gradient_rect(0, sh / 2, sw, sh - sh / 2,
                     RGB(0x0d, 0x1b, 0x50),  /* navy mid */
                     RGB(0x07, 0x0e, 0x28)); /* near-black bottom */

    /* Large soft glow orbs (macOS Monterey/Ventura style) */
    fb_circle_fill(sw / 4,         sh / 2,      220, RGB(0x28, 0x00, 0x6c));
    fb_circle_fill(3 * sw / 4,     sh / 3,      180, RGB(0x00, 0x20, 0x80));
    fb_circle_fill(sw / 2,         sh * 3 / 4,  160, RGB(0x10, 0x08, 0x55));
    fb_circle_fill(sw / 8,         sh / 5,      100, RGB(0x18, 0x04, 0x48));
    fb_circle_fill(7 * sw / 8,     4 * sh / 5,  120, RGB(0x00, 0x18, 0x60));

    /* Subtle star dots */
    for (uint32_t yi = 30; yi < screen_h - 80; yi += 48) {
        for (uint32_t xi = 0; xi < screen_w; xi += 64) {
            /* randomise position slightly using xi*yi hash */
            uint32_t sx = (xi + (yi * 7) % 60) % screen_w;
            uint32_t sy = (yi + (xi * 3) % 40) % (screen_h - 80);
            fb_putpixel((int32_t)sx, (int32_t)sy, RGB(0x50, 0x50, 0x80));
        }
    }

    /* DevOS watermark (very subtle) */
    font_putstr_transparent(sw / 2 - 20, sh / 2 - FONT_H / 2,
                            "DevOS", RGB(0x20, 0x20, 0x40));
}

/* ── Windows-style arrow cursor ── */
static void draw_cursor(int32_t x, int32_t y)
{
    /*
     * Classic Windows arrow: white filled polygon with a 1-px black outline.
     * Shape (relative to hotspot at x,y):
     *
     *   (0,0) tip
     *    |\\        row 0 : 1 px wide
     *    | \\       row 1 : 2 px wide
     *    |  \\      ...
     *    |___\\     row 11: 12 px wide  <- bottom of shaft
     *    |   /
     *    |  /
     *    | /
     *    |/ row 16  <- tail
     */

    /* Draw black outline first (1px border offset on each edge) */
    for (int r = 0; r <= 15; r++) {
        int inner_w = (r <= 11) ? (r + 1) : (15 - r + 1);
        int bx = x;
        int by = y + r;
        /* left outline */
        fb_putpixel(bx - 1, by, COL_BLACK);
        /* right outline */
        fb_putpixel(bx + inner_w, by, COL_BLACK);
        /* diagonal outline (right edge of arrow) */
        if (r <= 11)
            fb_putpixel(bx + r + 1, by, COL_BLACK);
    }
    /* Bottom outline */
    for (int c = 0; c <= 4; c++)
        fb_putpixel(x + c, y + 16, COL_BLACK);

    /* Fill white interior */
    for (int r = 0; r <= 11; r++) {
        /* Arrow shaft growing 1px wider each row */
        for (int c = 0; c <= r; c++)
            fb_putpixel(x + c, y + r, COL_WHITE);
    }
    /* Narrow tail (rows 12-15) */
    for (int r = 12; r <= 15; r++) {
        int tw = 15 - r + 1; /* 4, 3, 2, 1 */
        for (int c = 0; c < tw; c++)
            fb_putpixel(x + c, y + r, COL_WHITE);
    }

    /* Black tip dot for crispness */
    fb_putpixel(x, y, COL_BLACK);
}

void desktop_init(void)
{
    screen_w = fb_width();
    screen_h = fb_height();
    wm_init();
    taskbar_init();
    font_init();
    mouse_set_bounds((int32_t)screen_w, (int32_t)screen_h);
}

void desktop_redraw(void)
{
    draw_background();
    taskbar_draw();
    wm_draw_all();
}

void desktop_run(void)
{
    static bool was_left  = false;
    static bool was_right = false;
    uint32_t last_ticks = 0;

    for (;;) {
        uint32_t now = timer_get_ticks();

        /* Poll keyboard without waiting */
        if (keyboard_has_key()) {
            char c = keyboard_getchar();
            wm_handle_key(c, 0);
        }

        /* Redraw at ~60 FPS: every tick at 100 Hz timer = every ~1-2 ticks */
        if (now - last_ticks < 1) continue;
        last_ticks = now;

        /* Net stack pump */
        net_poll();

        /* Poll mouse */
        mouse_state_t ms = mouse_get_state();
        bool left  = ms.left;
        bool right = ms.right;

        /* Dock click-through (only on fresh press) */
        if (left && !was_left)
            taskbar_handle_click(ms.x, ms.y);

        was_left  = left;
        was_right = right;

        wm_handle_mouse(ms.x, ms.y, left, right);

        /* Redraw */
        desktop_redraw();
        draw_cursor(ms.x, ms.y);
        fb_swap();
    }

    (void)was_right;
}
