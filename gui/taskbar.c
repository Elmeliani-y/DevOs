#include "taskbar.h"
#include "font.h"
#include "wm.h"
#include "apps/terminal.h"
#include "apps/editor.h"
#include "apps/filemanager.h"
#include "apps/browser.h"
#include "../drivers/fb.h"
#include "../kernel/timer.h"
#include "../libc/string.h"
#include "../net/net.h"

/* ── State ── */
static uint32_t screen_w, screen_h;
static int active_menu = -1; /* -1 = none active, 0-4 = file/edit/etc. */

/* ── Menu Definitions ── */
static const char *menus[] = { "DevOS", "File", "Edit", "View", "Help" };
#define MENU_COUNT 5

/* ── Dock Definitions ── */
enum icon_type { ICON_TERM, ICON_EDITOR, ICON_FILES, ICON_WEB };

typedef struct {
    const char *label;
    enum icon_type type;
    uint32_t    bg_col;
    int32_t     x, y, w, h;
    void        (*action)(void);
} dock_item_t;

static void open_terminal(void)    { active_menu=-1; terminal_open(100, 130); }
static void open_editor(void)      { active_menu=-1; editor_open(220, 110);   }
static void open_filemanager(void) { active_menu=-1; filemanager_open(180, 130); }
static void open_browser(void)     { active_menu=-1; browser_open(80, 60);    }

static dock_item_t dock[] = {
    { "Terminal", ICON_TERM,   RGB(0x28,0x28,0x38), 0,0,0,0, open_terminal    },
    { "Code",     ICON_EDITOR, RGB(0x30,0x60,0xb0), 0,0,0,0, open_editor      },
    { "Finder",   ICON_FILES,  RGB(0xe0,0xc0,0x40), 0,0,0,0, open_filemanager },
    { "Web",      ICON_WEB,    RGB(0x20,0xa0,0xe0), 0,0,0,0, open_browser     },
};
#define DOCK_ITEMS 4

void taskbar_init(void)
{
    screen_w = fb_width();
    screen_h = fb_height();
    active_menu = -1;
}

/* ── Helper: Draw a pill/rounded-rect (approximated with rects+circles) ── */
static void draw_pill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t col)
{
    int32_t r = h / 2;
    fb_rect(x + r, y, w - r*2, h, col);
    fb_circle_fill(x + r,     y + r, r, col);
    fb_circle_fill(x + w - r, y + r, r, col);
}

/* ── Top menu bar ── */
static void draw_menubar(void)
{
    int32_t sw = (int32_t)screen_w;

    /* Frosted dark bar */
    fb_rect(0, 0, sw, TASKBAR_H_PX, RGB(0x1a, 0x1a, 0x28));
    /* Bottom separator */
    fb_line(0, TASKBAR_H_PX - 1, sw, TASKBAR_H_PX - 1, RGB(0x40,0x40,0x60));
    /* Top highlight */
    fb_line(0, 0, sw, 0, RGB(0x50,0x50,0x78));

    /* Menu items (Apple logo is replaced by "DevOS" in the array) */
    int32_t mx = 12;
    for (int i = 0; i < MENU_COUNT; i++) {
        int32_t mw = font_str_width(menus[i]) + 20;

        /* Highlight if active */
        if (active_menu == i) {
            fb_rect(mx, 4, mw, TASKBAR_H_PX - 8, RGB(0x40,0x60,0xff));
        }

        uint32_t tc = (active_menu == i) ? COL_WHITE : (i==0 ? COL_WHITE : COL_TEXT_DIM);
        font_putstr_transparent(mx + 10, (TASKBAR_H_PX - FONT_H)/2, menus[i], tc);

        /* Draw Dropdown if active */
        if (active_menu == i) {
            int32_t dx = mx;
            int32_t dy = TASKBAR_H_PX;
            int32_t dw = 160;
            int32_t dh = 80; /* 3 generic items */
            
            fb_rect(dx+4, dy+4, dw, dh, RGB(0,0,0)); /* Shadow */
            fb_rect(dx, dy, dw, dh, RGB(0x28,0x28,0x38)); /* Menu bg */
            fb_rect_outline(dx, dy, dw, dh, RGB(0x50,0x50,0x70), 1);
            
            /* Fake items */
            font_putstr_transparent(dx + 16, dy + 12, "New Window", COL_TEXT);
            fb_line(dx, dy+34, dx+dw, dy+34, RGB(0x38,0x38,0x48));
            font_putstr_transparent(dx + 16, dy + 42, "Preferences...", COL_TEXT);
        }

        mx += mw;
    }

    /* Right side items */
    /* Clock */
    uint32_t ticks = timer_get_ticks();
    uint32_t secs  = ticks / 100;
    uint32_t hh    = (secs / 3600) % 24;
    uint32_t mm    = (secs / 60)   % 60;
    char clock_buf[16];
    char tmp[8];
    itoa((int32_t)hh, tmp, 10);
    if (hh < 10) { clock_buf[0]='0'; strcpy(clock_buf+1,tmp); } else strcpy(clock_buf,tmp);
    strcat(clock_buf, ":");
    itoa((int32_t)mm, tmp, 10);
    if (mm < 10) strcat(clock_buf, "0");
    strcat(clock_buf, tmp);

    int32_t cw = font_str_width(clock_buf);
    font_putstr_transparent(sw - cw - 14, (TASKBAR_H_PX - FONT_H)/2, clock_buf, COL_TEXT);

    /* WiFi status pill */
    bool up = net_is_up();
    const char *wifi_txt = up ? "WiFi" : "No Net";
    uint32_t wifi_col    = up ? COL_TEXT : COL_TEXT_DIM;
    int32_t wfw = font_str_width(wifi_txt);
    /* Signal bars icon */
    int32_t s_x = sw - cw - wfw - 36;
    int32_t s_y = (TASKBAR_H_PX)/2;
    for (int b=0; b<3; b++) {
        uint32_t bc = up ? COL_TEXT : RGB(0x50,0x50,0x60);
        fb_rect(s_x + b*4, s_y + 4 - b*2, 2, 4 + b*2, bc);
    }
    font_putstr_transparent(s_x + 16, (TASKBAR_H_PX - FONT_H)/2, wifi_txt, wifi_col);

    /* Battery */
    int32_t bat_x = s_x - 30;
    fb_rect_outline(bat_x, s_y - 4, 18, 10, COL_TEXT, 1);     /* body */
    fb_rect(bat_x + 18, s_y - 2, 2, 6, COL_TEXT);             /* nub */
    fb_rect(bat_x + 2, s_y - 2, 11, 6, COL_TEXT);             /* charge (approx 65%) */
}

/* ── macOS-style Dock ── */
static void draw_dock(void)
{
    int32_t icon_sz  = 64;
    int32_t pad      = 10;
    int32_t label_h  = FONT_H + 4;
    int32_t dock_h   = DOCK_H_PX;
    int32_t inner_w  = DOCK_ITEMS * (icon_sz + pad) + pad;
    int32_t dock_x   = ((int32_t)screen_w - inner_w) / 2 - pad;
    int32_t dock_y   = (int32_t)screen_h - dock_h - 8;
    int32_t pill_w   = inner_w + pad * 2;
    int32_t pill_h   = dock_h;

    /* === Dock background pill === */
    /* Shadow */
    fb_rect(dock_x + 4, dock_y + 4, pill_w, pill_h, RGB(0,0,0));
    /* Main pill body */
    draw_pill(dock_x, dock_y, pill_w, pill_h, RGB(0x28,0x28,0x40));
    /* Inner highlight */
    draw_pill(dock_x + 1, dock_y + 1, pill_w - 2, pill_h - 2, RGB(0x30,0x30,0x4c));
    /* Top sheen */
    fb_rect(dock_x + 10, dock_y + 2, pill_w - 20, 3, RGB(0x55,0x55,0x80));
    /* Border */
    draw_pill(dock_x, dock_y, pill_w, pill_h, RGB(0,0,0));  /* re-draw outline */
    /* Re-fill so border is just 1px wide */
    draw_pill(dock_x + 1, dock_y + 1, pill_w - 2, pill_h - 2, RGB(0x30,0x30,0x4c));
    fb_rect(dock_x + 10, dock_y + 2, pill_w - 20, 3, RGB(0x55,0x55,0x80));

    for (int i = 0; i < DOCK_ITEMS; i++) {
        int32_t ix = dock_x + pad + i * (icon_sz + pad) + pad;
        int32_t iy = dock_y + (pill_h - icon_sz - label_h) / 2;

        dock[i].x = ix; dock[i].y = iy;
        dock[i].w = icon_sz; dock[i].h = icon_sz;

        /* Icon shadow */
        fb_rect(ix + 3, iy + 3, icon_sz, icon_sz, RGB(0x00,0x00,0x00));

        /* Base rounded square */
        uint32_t ic = dock[i].bg_col;
        fb_rect(ix,     iy,     icon_sz,     icon_sz,     ic);
        fb_rect(ix,     iy,     icon_sz,     4,           RGB(
            (uint8_t)(((ic>>16)&0xFF) + 40),
            (uint8_t)(((ic>>8 )&0xFF) + 40),
            (uint8_t)(((ic    )&0xFF) + 40)));
        fb_rect(ix + 4, iy + 2, icon_sz - 8, 2, RGB(0xFF,0xFF,0xFF));
        fb_rect_outline(ix, iy, icon_sz, icon_sz, RGB(0,0,0), 1);

        /* Draw custom pixel-art content based on icon type */
        switch (dock[i].type) {
            case ICON_TERM:
                /* Inner black screen */
                fb_rect(ix + 8, iy + 8, icon_sz - 16, icon_sz - 16, RGB(0x11,0x11,0x15));
                /* >_ prompt */
                font_putstr_transparent(ix + 12, iy + 14, ">", COL_GREEN);
                fb_rect(ix + 22, iy + 26, 8, 2, COL_GREEN);
                break;
            case ICON_EDITOR:
                /* Document sheet */
                fb_rect(ix + 12, iy + 8, icon_sz - 24, icon_sz - 16, COL_WHITE);
                fb_rect(ix + 12 + icon_sz - 24 - 12, iy + 8, 12, 12, RGB(0xd0,0xd0,0xd0)); /* fold */
                for(int line=0; line<5; line++)
                    fb_rect(ix + 18, iy + 24 + line*6, icon_sz - 40, 2, RGB(0xa0,0xb0,0xc0));
                break;
            case ICON_FILES:
                /* macOS-style folder */
                /* Back tab */
                fb_rect(ix + 6, iy + 12, 24, 10, RGB(0xc8,0x80,0x00));
                /* Front body */
                fb_rect(ix + 6, iy + 20, icon_sz - 12, icon_sz - 28, RGB(0xff,0xdc,0x60));
                fb_rect_outline(ix + 6, iy + 20, icon_sz - 12, icon_sz - 28, RGB(0xc8,0x80,0x00), 1);
                /* Center face cutout/line */
                fb_rect(ix + 14, iy + 20, icon_sz - 28, 4, RGB(0xe0,0xb0,0x40));
                break;
            case ICON_WEB:
                /* Safari-style compass/globe */
                fb_circle_fill(ix + icon_sz/2, iy + icon_sz/2, icon_sz/2 - 6, RGB(0x20,0xa0,0xe0));
                fb_circle_fill(ix + icon_sz/2, iy + icon_sz/2, icon_sz/2 - 8, RGB(0x10,0x40,0x80));
                /* Grid lines */
                fb_line(ix + 8, iy + icon_sz/2, ix + icon_sz - 8, iy + icon_sz/2, RGB(0x60,0xc0,0xff));
                fb_line(ix + icon_sz/2, iy + 8, ix + icon_sz/2, iy + icon_sz - 8, RGB(0x60,0xc0,0xff));
                /* Compass needle */
                fb_line(ix + 16, iy + icon_sz - 16, ix + icon_sz/2, iy + icon_sz/2, COL_WHITE);
                fb_line(ix + icon_sz/2, iy + icon_sz/2, ix + icon_sz - 16, iy + 16, COL_HIGHLIGHT);
                break;
        }

        /* Label below icon */
        int32_t lw = font_str_width(dock[i].label);
        int32_t label_x = ix + (icon_sz - lw) / 2;
        int32_t label_y = iy + icon_sz + 4;
        font_putstr_transparent(label_x, label_y, dock[i].label, COL_TEXT);

        /* Active dot (always on for now as a decoration) */
        fb_circle_fill(ix + icon_sz/2, dock_y + pill_h - 5, 2, COL_TEXT_DIM);
    }
}

void taskbar_draw(void)
{
    draw_menubar();
    draw_dock();
}

void taskbar_handle_click(int32_t x, int32_t y)
{
    /* 1. Check Menubar */
    if (y < TASKBAR_H_PX) {
        int32_t mx = 12;
        for (int i = 0; i < MENU_COUNT; i++) {
            int32_t mw = font_str_width(menus[i]) + 20;
            if (x >= mx && x < mx + mw) {
                if (active_menu == i) active_menu = -1; /* Toggle off */
                else active_menu = i;                   /* Toggle on */
                return;
            }
            mx += mw;
        }
    }

    /* 2. Check Dropdown clicks (if active) */
    if (active_menu >= 0) {
        /* Dropdown area is roughly x=mx..mx+160, y=TASKBAR_H_PX..+80 */
        /* Currently we just dismiss it on any click in the body */
        if (y >= TASKBAR_H_PX) {
            active_menu = -1;
            /* Don't return, let it fall through to desktop/dock clicks! */
        }
    }

    /* 3. Check Dock */
    for (int i = 0; i < DOCK_ITEMS; i++) {
        if (x >= dock[i].x && x < dock[i].x + dock[i].w &&
            y >= dock[i].y && y < dock[i].y + dock[i].h) {
            if (dock[i].action) dock[i].action();
            active_menu = -1; /* Dismiss menu */
            return;
        }
    }
}
