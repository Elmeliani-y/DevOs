#include "desktop.h"
#include "wm.h"
#include "font.h"
#include "taskbar.h"
#include "../drivers/fb.h"
#include "../kernel/mouse.h"
#include "../kernel/keyboard.h"
#include "../kernel/timer.h"
#include "../libc/string.h"

static uint32_t screen_w, screen_h;

/* Draw a subtle star-field / grid background */
static void draw_background(void)
{
    /* Base gradient */
    fb_gradient_rect(0, 0, (int32_t)screen_w, (int32_t)screen_h,
                     COL_BG, RGB(0x05, 0x08, 0x1a));

    /* Subtle grid dots */
    for (uint32_t y = 40; y < screen_h - 80; y += 40) {
        for (uint32_t x = 0; x < screen_w; x += 40) {
            fb_putpixel((int32_t)x, (int32_t)y, RGB(0x1a, 0x25, 0x40));
        }
    }

    /* Subtle glow circles */
    fb_circle_fill((int32_t)screen_w / 4, (int32_t)screen_h / 2,
                   180, RGB(0x00, 0x14, 0x3d));
    fb_circle_fill(3 * (int32_t)screen_w / 4, (int32_t)screen_h / 3,
                   140, RGB(0x00, 0x10, 0x30));

    /* OS name watermark */
    const char *devos = "DevOS";
    int32_t nw = font_str_width(devos) * 4;  /* scaled */
    /* Draw large letters manually – just draw the string 4x bigger by repeating */
    font_putstr_transparent((int32_t)(screen_w / 2) - nw / 2,
                            (int32_t)(screen_h / 2) - FONT_H * 2,
                            devos, RGB(0x10, 0x1e, 0x40));
}

/* Draw the mouse cursor (16×16 arrow) */
static void draw_cursor(int32_t x, int32_t y)
{
    /* Simple arrow cursor */
    for (int r = 0; r < 12; r++) {
        fb_line(x, y, x + r / 2, y + r, COL_WHITE);
    }
    fb_line(x + 6, y + 11, x + 9, y + 16, COL_WHITE);
    fb_circle_fill(x, y, 2, COL_ACCENT);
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
    bool prev_left  = false;
    bool prev_right = false;
    uint32_t last_ticks = 0;

    for (;;) {
        uint32_t now = timer_get_ticks();
        /* Redraw at ~60 FPS (every ~17ms at 100 Hz timer → every 2 ticks) */
        if (now - last_ticks < 2) {
            /* Poll keyboard without blocking */
            if (keyboard_has_key()) {
                /* Real scancode handling */
                char c = keyboard_getchar();
                wm_handle_key(c, 0);
            }
            continue;
        }
        last_ticks = now;

        /* Poll mouse */
        mouse_state_t ms = mouse_get_state();
        bool left  = ms.left;
        bool right = ms.right;

        /* Check taskbar dock clicks */
        static bool was_left = false;
        if (left && !was_left) {
            taskbar_handle_click(ms.x, ms.y);
        }
        was_left = left;

        wm_handle_mouse(ms.x, ms.y, left, right);

        /* Poll keyboard */
        if (keyboard_has_key()) {
            char c = keyboard_getchar();
            wm_handle_key(c, 0);
        }

        /* Redraw */
        desktop_redraw();
        draw_cursor(ms.x, ms.y);
        fb_swap();

        prev_left  = left;
        prev_right = right;
    }
}
