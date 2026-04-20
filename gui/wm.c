#include "wm.h"
#include "font.h"
#include "../drivers/fb.h"
#include "../libc/string.h"

static window_t windows[WM_MAX_WINDOWS];
static int      win_count = 0;

/* Z-order array – index 0 is backmost, last is front */
static window_t *zorder[WM_MAX_WINDOWS];
static int       zcount = 0;

static bool last_left = false;

void wm_init(void)
{
    memset(windows, 0, sizeof(windows));
    win_count = 0;
    zcount    = 0;
}

window_t *wm_create_window(const char *title, int32_t x, int32_t y,
                            int32_t w, int32_t h,
                            win_draw_fn draw, win_key_fn key,
                            win_mouse_fn mouse, void *userdata)
{
    if (win_count >= WM_MAX_WINDOWS) return NULL;

    window_t *win = &windows[win_count++];
    memset(win, 0, sizeof(*win));

    strncpy(win->title, title, 63);
    win->x        = x; win->y = y;
    win->w        = w; win->h = h;
    win->flags    = WIN_VISIBLE;
    win->on_draw  = draw;
    win->on_key   = key;
    win->on_mouse = mouse;
    win->userdata = userdata;

    zorder[zcount++] = win;
    wm_bring_to_front(win);
    return win;
}

void wm_destroy_window(window_t *win)
{
    win->flags = 0;  /* invisible + dead */
    /* Remove from z-order */
    for (int i = 0; i < zcount; i++) {
        if (zorder[i] == win) {
            for (int j = i; j < zcount - 1; j++)
                zorder[j] = zorder[j + 1];
            zcount--;
            break;
        }
    }
}

void wm_bring_to_front(window_t *win)
{
    /* Clear focused flag from all */
    for (int i = 0; i < zcount; i++)
        zorder[i]->flags &= ~WIN_FOCUSED;

    /* Move win to top of z-order */
    int idx = -1;
    for (int i = 0; i < zcount; i++) {
        if (zorder[i] == win) { idx = i; break; }
    }
    if (idx >= 0) {
        for (int i = idx; i < zcount - 1; i++)
            zorder[i] = zorder[i + 1];
        zorder[zcount - 1] = win;
    }
    win->flags |= WIN_FOCUSED;
}

void wm_minimize(window_t *win)
{
    win->saved_x = win->x;
    win->saved_y = win->y;
    win->flags  |= WIN_MINIMIZED;
    win->flags  &= ~WIN_VISIBLE;
}

void wm_restore(window_t *win)
{
    win->x = win->saved_x;
    win->y = win->saved_y;
    win->flags &= ~WIN_MINIMIZED;
    win->flags |= WIN_VISIBLE;
    wm_bring_to_front(win);
}

/* ── Draw a single window ── */
static void draw_window(window_t *win)
{
    if (!(win->flags & WIN_VISIBLE)) return;

    bool focused = (win->flags & WIN_FOCUSED) != 0;
    int32_t tx = win->x;
    int32_t ty = win->y;
    int32_t tw = win->w;
    int32_t th = WM_TITLEBAR_H;

    /* Shadow */
    fb_rect(tx + 4, ty + 4, tw + WM_BORDER * 2, th + win->h + WM_BORDER * 2,
            RGB(0x00, 0x00, 0x00));

    /* Window border */
    fb_rect_outline(tx - WM_BORDER, ty - WM_BORDER,
                    tw + WM_BORDER * 2, th + win->h + WM_BORDER * 2,
                    focused ? COL_ACCENT : COL_SURFACE2, 1);

    /* Title bar gradient */
    if (focused)
        fb_gradient_rect(tx, ty, tw, th, COL_SURFACE, COL_WIN_TITLE);
    else
        fb_rect(tx, ty, tw, th, COL_WIN_TITLE);

    /* Title text */
    int32_t title_x = tx + 12;
    int32_t title_y = ty + (th - FONT_H) / 2;
    font_putstr_transparent(title_x, title_y, win->title,
                            focused ? COL_TEXT : COL_TEXT_DIM);

    /* Traffic-light buttons */
    int32_t btn_y = ty + th / 2;
    /* Close */
    fb_circle_fill(tx + tw - 20, btn_y, 6, COL_HIGHLIGHT);
    /* Minimise */
    fb_circle_fill(tx + tw - 38, btn_y, 6, COL_YELLOW);

    /* Client area background */
    fb_set_clip(tx, ty + th, tw, win->h);
    fb_rect(tx, ty + th, tw, win->h, COL_WIN_BODY);

    /* Let the app draw itself */
    if (win->on_draw)
        win->on_draw(tx, ty + th, tw, win->h, win->userdata);

    fb_clear_clip();
}

void wm_draw_all(void)
{
    for (int i = 0; i < zcount; i++)
        draw_window(zorder[i]);
}

/* ── Mouse handling ── */
void wm_handle_mouse(int32_t mx, int32_t my, bool left, bool right)
{
    bool just_pressed  = left && !last_left;
    bool just_released = !left && last_left;

    /* Find topmost window under cursor */
    window_t *top = NULL;
    for (int i = zcount - 1; i >= 0; i--) {
        window_t *w = zorder[i];
        if (!(w->flags & WIN_VISIBLE)) continue;
        if (mx >= w->x && mx < w->x + w->w &&
            my >= w->y && my < w->y + w->h + WM_TITLEBAR_H) {
            top = w;
            break;
        }
    }

    /* Handle dragging */
    for (int i = 0; i < win_count; i++) {
        window_t *w = &windows[i];
        if (w->flags & WIN_DRAGGING) {
            if (just_released) {
                w->flags &= ~WIN_DRAGGING;
            } else if (left) {
                w->x = mx - w->drag_off_x;
                w->y = my - w->drag_off_y;
                if (w->y < 0) w->y = 0;
            }
            last_left = left;
            return;
        }
    }

    if (just_pressed && top) {
        wm_bring_to_front(top);

        int32_t th   = WM_TITLEBAR_H;
        int32_t btn_y_top = top->y + th / 2;

        /* Close button – red circle */
        int32_t close_cx = top->x + top->w - 20;
        int32_t min_cx   = top->x + top->w - 38;

        int32_t dx_close = mx - close_cx, dy_close = my - (top->y + th / 2);
        int32_t dx_min   = mx - min_cx,   dy_min   = my - btn_y_top;

        if (dx_close*dx_close + dy_close*dy_close <= 36) {
            wm_destroy_window(top);
        } else if (dx_min*dx_min + dy_min*dy_min <= 36) {
            wm_minimize(top);
        } else if (my >= top->y && my < top->y + th) {
            /* Start drag */
            top->flags    |= WIN_DRAGGING;
            top->drag_off_x = mx - top->x;
            top->drag_off_y = my - top->y;
        } else if (top->on_mouse) {
            /* Pass click into client area */
            int32_t cx = mx - top->x;
            int32_t cy = my - (top->y + th);
            top->on_mouse(cx, cy, left, right, top->userdata);
        }
    } else if (left && top && top->on_mouse) {
        /* Drag inside client area */
        int32_t cx = mx - top->x;
        int32_t cy = my - (top->y + WM_TITLEBAR_H);
        top->on_mouse(cx, cy, left, right, top->userdata);
    }

    (void)right;   /* right-click reserved for context menus */
    last_left = left;
}

/* ── Key handling – send to focused window ── */
void wm_handle_key(char c, uint8_t scancode)
{
    if (zcount == 0) return;
    window_t *top = zorder[zcount - 1];
    if (top->on_key) top->on_key(c, scancode, top->userdata);
}
