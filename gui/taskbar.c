#include "taskbar.h"
#include "font.h"
#include "wm.h"
#include "apps/terminal.h"
#include "apps/editor.h"
#include "apps/filemanager.h"
#include "../drivers/fb.h"
#include "../kernel/timer.h"
#include "../libc/string.h"

/* Dock icons */
typedef struct {
    const char *label;
    uint32_t    color;
    int32_t     x, y, w, h;
    void        (*action)(void);
} dock_item_t;

static void open_terminal(void)   { terminal_open(120, 150); }
static void open_editor(void)     { editor_open(200, 120); }
static void open_filemanager(void){ filemanager_open(160, 140); }

static dock_item_t dock[] = {
    { "Term",   COL_GREEN,   0, 0, 52, 52, open_terminal    },
    { "Code",   COL_ACCENT,  0, 0, 52, 52, open_editor      },
    { "Files",  COL_YELLOW,  0, 0, 52, 52, open_filemanager },
};
#define DOCK_ITEMS 3

static uint32_t screen_w, screen_h;

static bool last_click = false;

void taskbar_init(void)
{
    screen_w = fb_width();
    screen_h = fb_height();
}

static const char *month_names[] = {
    "", "Jan","Feb","Mar","Apr","May","Jun",
    "Jul","Aug","Sep","Oct","Nov","Dec"
};

void taskbar_draw(void)
{
    /* ── Top menubar ── */
    fb_gradient_rect(0, 0, (int32_t)screen_w, TASKBAR_H_PX,
                     COL_TASKBAR, RGB(0x0a,0x10,0x20));
    font_putstr_transparent(12, (TASKBAR_H_PX - FONT_H) / 2,
                            "DevOS", COL_ACCENT);

    /* Clock */
    uint32_t ticks = timer_get_ticks();
    uint32_t secs  = ticks / 100;
    uint32_t hh    = (secs / 3600) % 24;
    uint32_t mm    = (secs / 60)   % 60;
    uint32_t ss    =  secs         % 60;
    char clock_buf[16];
    char tmp[8];
    /* HH:MM:SS */
    itoa((int32_t)hh, tmp, 10); if (hh < 10) { clock_buf[0]='0'; strcpy(clock_buf+1, tmp); }
    else strcpy(clock_buf, tmp);
    strcat(clock_buf, ":");
    itoa((int32_t)mm, tmp, 10);
    if (mm < 10) { strcat(clock_buf, "0"); }
    strcat(clock_buf, tmp);
    strcat(clock_buf, ":");
    itoa((int32_t)ss, tmp, 10);
    if (ss < 10) strcat(clock_buf, "0");
    strcat(clock_buf, tmp);

    int32_t cw = font_str_width(clock_buf);
    font_putstr_transparent((int32_t)screen_w - cw - 12,
                            (TASKBAR_H_PX - FONT_H) / 2,
                            clock_buf, COL_TEXT);

    /* ── Dock at bottom ── */
    int32_t dock_total_w = DOCK_ITEMS * 60 + 20;
    int32_t dock_x = ((int32_t)screen_w - dock_total_w) / 2;
    int32_t dock_y = (int32_t)screen_h - DOCK_H_PX - 8;

    /* Dock background pill */
    fb_rect(dock_x - 10, dock_y - 4,
            dock_total_w + 20, DOCK_H_PX + 12,
            COL_DOCK);
    fb_rect_outline(dock_x - 10, dock_y - 4,
                    dock_total_w + 20, DOCK_H_PX + 12,
                    RGB(0x1e,0x36,0x5a), 1);

    for (int i = 0; i < DOCK_ITEMS; i++) {
        int32_t ix = dock_x + i * 60 + 4;
        int32_t iy = dock_y + 4;
        dock[i].x = ix; dock[i].y = iy;
        dock[i].w = 52; dock[i].h = 52;

        /* Icon background */
        fb_rect(ix, iy, 52, 52, dock[i].color);
        /* Icon label */
        int32_t lw = font_str_width(dock[i].label);
        font_putstr_transparent(ix + (52 - lw) / 2, iy + (52 - FONT_H) / 2,
                                dock[i].label, COL_BLACK);
    }
}

void taskbar_handle_click(int32_t x, int32_t y)
{
    for (int i = 0; i < DOCK_ITEMS; i++) {
        if (x >= dock[i].x && x < dock[i].x + dock[i].w &&
            y >= dock[i].y && y < dock[i].y + dock[i].h) {
            if (dock[i].action) dock[i].action();
            return;
        }
    }
}
