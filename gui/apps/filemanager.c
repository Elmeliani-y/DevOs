/*
 * File Manager — DevOS
 *
 * Left click  : select row
 * Double-click: open/view file content
 * Right click : context menu (Open / Copy / Rename / Delete)
 */

#include "filemanager.h"
#include "../font.h"
#include "../../drivers/fb.h"
#include "../../libc/string.h"
#include "../../kernel/timer.h"

#define FM_PAD   12
#define FM_ROW_H 26
#define FM_CTX_W 120
#define FM_CTX_H 80
#define FM_CTX_ROW_H 20

typedef struct {
    const char *name;
    const char *size;
    bool        is_dir;
    const char *content;   /* for text file preview */
} fm_entry_t;

static const fm_entry_t fm_entries[] = {
    { "readme.txt", "254 B",  false, "Welcome to DevOS!\nAn OS written from scratch in C & x86 Assembly.\n\nType 'help' in Terminal for commands.\n" },
    { "hello.c",    "112 B",  false, "#include <stdio.h>\nint main() {\n    printf(\"Hello, DevOS!\\n\");\n    return 0;\n}\n" },
    { "notes.txt",  "98 B",   false, "DevOS TODO:\n- Add networking  [DONE]\n- Web browser     [DONE]\n- Port a compiler\n" },
    { "src/",       "3 files", true, NULL },
    { "lib/",       "1 file",  true, NULL },
};
#define FM_ENTRY_COUNT 5

/* Context menu options */
static const char *ctx_labels[] = { "Open", "Copy", "Rename", "Delete" };
#define CTX_COUNT 4

typedef struct {
    int32_t  selected;
    int32_t  scroll;

    /* Double-click detection */
    int32_t  last_click_row;
    uint32_t last_click_tick;

    /* Right-click context menu */
    bool     ctx_visible;
    int32_t  ctx_row;
    int32_t  ctx_x, ctx_y;  /* position of menu in client coords */
    int32_t  ctx_hover;

    /* File preview overlay */
    bool     preview_visible;
    int32_t  preview_row;
} fm_state_t;

/* ── Draw ── */
static void fm_draw(int32_t x, int32_t y, int32_t w, int32_t h, void *ud)
{
    fm_state_t *s = (fm_state_t *)ud;

    /* Background */
    fb_rect(x, y, w, h, RGB(0x1c, 0x1c, 0x2a));

    /* Header bar */
    fb_rect(x, y, w, 28, RGB(0x28, 0x28, 0x3c));
    fb_line(x, y + 27, x + w, y + 27, RGB(0x40, 0x40, 0x60));

    /* Breadcrumb path */
    font_putstr_transparent(x + FM_PAD, y + 6, "/ (root)", COL_TEXT_DIM);
    int32_t count_x = x + w - 80;
    char info[16]; itoa(FM_ENTRY_COUNT, info, 10); strcat(info, " items");
    font_putstr_transparent(count_x, y + 6, info, COL_TEXT_DIM);

    /* Column header */
    int32_t hdr_y = y + 30;
    fb_rect(x, hdr_y, w, 22, RGB(0x22, 0x22, 0x34));
    font_putstr_transparent(x + FM_PAD + 20, hdr_y + 4, "Name",  COL_TEXT_DIM);
    font_putstr_transparent(x + w - 80,      hdr_y + 4, "Size",  COL_TEXT_DIM);
    fb_line(x, hdr_y + 21, x + w, hdr_y + 21, RGB(0x38, 0x38, 0x58));
    fb_line(x + w - 90, hdr_y, x + w - 90, y + h, RGB(0x30, 0x30, 0x50));

    int32_t list_y = hdr_y + 22;

    for (int i = 0; i < FM_ENTRY_COUNT; i++) {
        int32_t ry = list_y + i * FM_ROW_H;
        bool sel = (i == s->selected);

        /* Row background */
        uint32_t row_bg = sel
            ? RGB(0x00, 0x5a, 0xc8)   /* macOS blue selection */
            : (i % 2 == 0 ? RGB(0x1c,0x1c,0x2a) : RGB(0x20,0x20,0x30));
        fb_rect(x, ry, w, FM_ROW_H, row_bg);

        /* Icon */
        uint32_t icon_col = fm_entries[i].is_dir
            ? COL_TL_YELLOW
            : COL_ACCENT;
        fb_rect(x + FM_PAD, ry + 5, 16, 16, icon_col);
        font_putchar_transparent(x + FM_PAD + 4, ry + 5,
                                 fm_entries[i].is_dir ? 'D' : 'F',
                                 sel ? COL_WHITE : COL_BLACK);

        /* Name */
        font_putstr_transparent(x + FM_PAD + 22, ry + (FM_ROW_H - FONT_H) / 2,
                                fm_entries[i].name,
                                sel ? COL_WHITE : COL_TEXT);

        /* Size */
        font_putstr_transparent(x + w - 84, ry + (FM_ROW_H - FONT_H) / 2,
                                fm_entries[i].size,
                                sel ? COL_ACCENT2 : COL_TEXT_DIM);

        /* Row divider */
        fb_line(x, ry + FM_ROW_H - 1, x + w, ry + FM_ROW_H - 1,
                RGB(0x28, 0x28, 0x40));
    }

    /* Status bar */
    int32_t sb_y = y + h - FONT_H - 8;
    fb_rect(x, sb_y, w, FONT_H + 8, RGB(0x18,0x18,0x28));
    fb_line(x, sb_y, x + w, sb_y, RGB(0x30,0x30,0x48));
    char stat[80];
    strcpy(stat, "/ – ");
    char tmp[8]; itoa(FM_ENTRY_COUNT, tmp, 10); strcat(stat, tmp);
    strcat(stat, " items");
    if (s->selected >= 0) {
        strcat(stat, "   \xbb ");
        strcat(stat, fm_entries[s->selected].name);
    }
    font_putstr_transparent(x + 8, sb_y + 4, stat, COL_TEXT_DIM);
    /* Hint */
    const char *hint = "L-click: select  Dbl-click: open  R-click: menu";
    int32_t hw = font_str_width(hint);
    font_putstr_transparent(x + w - hw - 8, sb_y + 4, hint, RGB(0x50,0x50,0x70));

    /* ── File preview overlay ── */
    if (s->preview_visible && s->preview_row >= 0 &&
        s->preview_row < FM_ENTRY_COUNT &&
        fm_entries[s->preview_row].content) {

        int32_t pv_x = x + 20, pv_y = y + 60;
        int32_t pv_w = w - 40, pv_h = h - 120;
        /* Shadow */
        fb_rect(pv_x + 4, pv_y + 4, pv_w, pv_h, RGB(0,0,0));
        /* Panel */
        fb_rect(pv_x, pv_y, pv_w, pv_h, RGB(0x15,0x15,0x25));
        fb_rect_outline(pv_x, pv_y, pv_w, pv_h, COL_ACCENT, 1);
        /* Title */
        fb_rect(pv_x, pv_y, pv_w, 24, RGB(0x22,0x22,0x38));
        font_putstr_transparent(pv_x + 8, pv_y + 6,
                                fm_entries[s->preview_row].name, COL_TEXT);
        font_putstr_transparent(pv_x + pv_w - 30, pv_y + 6, "[X]", COL_TL_RED);
        /* Content */
        const char *c = fm_entries[s->preview_row].content;
        int32_t ty2 = pv_y + 28;
        char line2[80];
        int li2 = 0;
        while (*c && ty2 < pv_y + pv_h - 8) {
            if (*c == '\n' || li2 >= 79) {
                line2[li2] = '\0';
                font_putstr_transparent(pv_x + 8, ty2, line2, COL_GREEN);
                ty2 += FONT_H + 2;
                li2 = 0;
                if (*c == '\n') c++;
            } else {
                line2[li2++] = *c++;
            }
        }
    }

    /* ── Context menu ── */
    if (s->ctx_visible) {
        int32_t cm_x = x + s->ctx_x;
        int32_t cm_y = y + s->ctx_y;
        /* Clamp to window */
        if (cm_x + FM_CTX_W > x + w) cm_x = x + w - FM_CTX_W - 4;
        if (cm_y + FM_CTX_H > y + h) cm_y = y + h - FM_CTX_H - 4;

        /* Shadow */
        fb_rect(cm_x + 3, cm_y + 3, FM_CTX_W, FM_CTX_H, RGB(0,0,0));
        /* Panel */
        fb_rect(cm_x, cm_y, FM_CTX_W, FM_CTX_H, RGB(0x2a,0x2a,0x40));
        fb_rect_outline(cm_x, cm_y, FM_CTX_W, FM_CTX_H, RGB(0x55,0x55,0x80), 1);

        for (int i = 0; i < CTX_COUNT; i++) {
            int32_t iy = cm_y + i * FM_CTX_ROW_H;
            bool hov = (i == s->ctx_hover);
            if (hov) fb_rect(cm_x, iy, FM_CTX_W, FM_CTX_ROW_H, COL_ACCENT);
            font_putstr_transparent(cm_x + 10, iy + 3,
                                    ctx_labels[i],
                                    hov ? COL_WHITE : COL_TEXT);
            if (i < CTX_COUNT - 1)
                fb_line(cm_x, iy + FM_CTX_ROW_H - 1,
                        cm_x + FM_CTX_W, iy + FM_CTX_ROW_H - 1,
                        RGB(0x40,0x40,0x60));
        }
    }
}

/* ── Mouse ── */
static void fm_mouse(int32_t mx, int32_t my, bool left, bool right, void *ud)
{
    fm_state_t *s = (fm_state_t *)ud;

    /* Dismiss ctx menu then handle its clicks */
    if (s->ctx_visible) {
        if (left) {
            /* Check if click is inside context menu */
            if (mx >= s->ctx_x && mx < s->ctx_x + FM_CTX_W &&
                my >= s->ctx_y && my < s->ctx_y + FM_CTX_H) {

                int item = (my - s->ctx_y) / FM_CTX_ROW_H;
                if (item >= 0 && item < CTX_COUNT) {
                    /* Open → same as double click */
                    if (item == 0 && fm_entries[s->ctx_row].content) {
                        s->preview_visible = true;
                        s->preview_row     = s->ctx_row;
                    }
                    /* Copy/Rename/Delete → stub (no real FS yet) */
                }
            }
            s->ctx_visible = false;
        }
        /* Update hover */
        if (mx >= s->ctx_x && mx < s->ctx_x + FM_CTX_W &&
            my >= s->ctx_y && my < s->ctx_y + FM_CTX_H)
            s->ctx_hover = (my - s->ctx_y) / FM_CTX_ROW_H;
        else
            s->ctx_hover = -1;
        return;
    }

    /* Close preview when clicking [X] */
    if (s->preview_visible && left) {
        /* Check [X] button area */
        int32_t pv_x = 20, pv_y = 60, pv_w2 = 700 - 40; /* approx */
        if (mx >= pv_x + pv_w2 - 30 && mx < pv_x + pv_w2 &&
            my >= pv_y && my < pv_y + 24) {
            s->preview_visible = false;
            return;
        }
        /* Click outside preview closes it too */
        if (mx < pv_x || mx > pv_x + pv_w2) {
            s->preview_visible = false;
        }
    }

    /* ── Right click → context menu ── */
    if (right) {
        int32_t hdr_total = 28 + 22;  /* breadcrumb + column header */
        int32_t row = (my - hdr_total) / FM_ROW_H;
        if (row >= 0 && row < FM_ENTRY_COUNT) {
            s->selected    = row;
            s->ctx_row     = row;
            s->ctx_x       = mx;
            s->ctx_y       = my;
            s->ctx_visible = true;
            s->ctx_hover   = -1;
        }
        return;
    }

    /* ── Left click → select + double-click open ── */
    if (!left) return;
    int32_t hdr_total = 28 + 22;
    int32_t row = (my - hdr_total) / FM_ROW_H;
    if (row < 0 || row >= FM_ENTRY_COUNT) return;

    uint32_t now = timer_get_ticks();
    bool dbl = (row == s->last_click_row && (now - s->last_click_tick) < 30);

    s->last_click_row  = row;
    s->last_click_tick = now;
    s->selected        = row;

    if (dbl && fm_entries[row].content) {
        s->preview_visible = true;
        s->preview_row     = row;
    }
}

/* ── Open ── */
window_t *filemanager_open(int32_t x, int32_t y)
{
    static fm_state_t state;
    state.selected          = -1;
    state.scroll            = 0;
    state.ctx_visible       = false;
    state.preview_visible   = false;
    state.last_click_row    = -1;
    state.last_click_tick   = 0;
    state.ctx_hover         = -1;

    int32_t win_h = FM_ENTRY_COUNT * FM_ROW_H + 28 + 22 + FONT_H + 10 + 16;
    return wm_create_window("File Manager",
        x, y, 520, win_h,
        fm_draw, NULL, fm_mouse, &state);
}
