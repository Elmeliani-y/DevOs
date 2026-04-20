#ifndef WM_H
#define WM_H

#include "../include/types.h"

#define WM_MAX_WINDOWS 16
#define WM_TITLEBAR_H  32
#define WM_BORDER      1

/* Window flags */
#define WIN_VISIBLE    (1 << 0)
#define WIN_FOCUSED    (1 << 1)
#define WIN_DRAGGING   (1 << 2)
#define WIN_MINIMIZED  (1 << 3)
#define WIN_RESIZABLE  (1 << 4)

typedef void (*win_draw_fn)(int32_t x, int32_t y, int32_t w, int32_t h, void *userdata);
typedef void (*win_key_fn)(char c, uint8_t scancode, void *userdata);
typedef void (*win_mouse_fn)(int32_t mx, int32_t my, bool left, bool right, void *userdata);

typedef struct window {
    int32_t  x, y, w, h;           /* position & size (client area) */
    int32_t  saved_x, saved_y;     /* for restore from minimise */
    char     title[64];
    uint32_t flags;

    win_draw_fn  on_draw;
    win_key_fn   on_key;
    win_mouse_fn on_mouse;
    void        *userdata;

    /* internal drag state */
    int32_t drag_off_x, drag_off_y;
} window_t;

void      wm_init(void);
window_t *wm_create_window(const char *title, int32_t x, int32_t y,
                            int32_t w, int32_t h,
                            win_draw_fn draw, win_key_fn key,
                            win_mouse_fn mouse, void *userdata);
void      wm_destroy_window(window_t *win);
void      wm_bring_to_front(window_t *win);
void      wm_minimize(window_t *win);
void      wm_restore(window_t *win);

/* Called every frame from the main loop */
void      wm_draw_all(void);
void      wm_handle_mouse(int32_t mx, int32_t my, bool left, bool right);
void      wm_handle_key(char c, uint8_t scancode);

#endif /* WM_H */
