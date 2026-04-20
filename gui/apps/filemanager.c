#include "filemanager.h"
#include "../font.h"
#include "../../drivers/fb.h"
#include "../../libc/string.h"

#define FM_PAD  12
#define FM_ROW_H 24

typedef struct {
    const char *name;
    const char *size;
    bool is_dir;
} fm_entry_t;

static const fm_entry_t fm_entries[] = {
    { "readme.txt",  "254 B",  false },
    { "hello.c",     "112 B",  false },
    { "notes.txt",   "98 B",   false },
    { "src/",        "3 files",true  },
    { "lib/",        "1 file", true  },
};
#define FM_ENTRY_COUNT 5

typedef struct {
    int32_t selected;
    int32_t scroll;
} fm_state_t;

static void fm_draw(int32_t x, int32_t y, int32_t w, int32_t h, void *ud)
{
    fm_state_t *s = (fm_state_t *)ud;

    /* Background */
    fb_rect(x, y, w, h, RGB(0x08, 0x0f, 0x1a));

    /* Header bar */
    fb_rect(x, y, w, 28, COL_SURFACE);
    font_putstr_transparent(x + FM_PAD, y + 6, "Name",      COL_TEXT_DIM);
    font_putstr_transparent(x + w - 80, y + 6, "Size",      COL_TEXT_DIM);
    fb_line(x, y + 28, x + w, y + 28, COL_SURFACE2);

    /* Separator line between name and size */
    fb_line(x + w - 90, y, x + w - 90, y + h, COL_SURFACE2);

    for (int i = 0; i < FM_ENTRY_COUNT; i++) {
        int32_t ry = y + 28 + i * FM_ROW_H;
        bool sel = (i == s->selected);

        /* Row background */
        fb_rect(x, ry, w, FM_ROW_H, sel ? COL_SURFACE : (i % 2 == 0 ? RGB(0x08,0x0f,0x1a) : RGB(0x0a,0x12,0x20)));

        /* Icon */
        uint32_t icon_col = fm_entries[i].is_dir ? COL_YELLOW : COL_ACCENT;
        fb_rect(x + FM_PAD, ry + 4, 14, 14, icon_col);
        font_putchar_transparent(x + FM_PAD + 3, ry + 4,
                                 fm_entries[i].is_dir ? 'D' : 'F',
                                 COL_BLACK);

        /* Name */
        font_putstr_transparent(x + FM_PAD + 20, ry + (FM_ROW_H - FONT_H) / 2,
                                fm_entries[i].name,
                                sel ? COL_WHITE : COL_TEXT);
        /* Size */
        font_putstr_transparent(x + w - 84, ry + (FM_ROW_H - FONT_H) / 2,
                                fm_entries[i].size, COL_TEXT_DIM);

        /* Row divider */
        fb_line(x, ry + FM_ROW_H - 1, x + w, ry + FM_ROW_H - 1, RGB(0x10,0x18,0x28));
    }

    /* Status bar */
    fb_rect(x, y + h - FONT_H - 6, w, FONT_H + 6, COL_TASKBAR);
    char info[64];
    strcpy(info, "/ – ");
    char tmp[8]; itoa(FM_ENTRY_COUNT, tmp, 10);
    strcat(info, tmp);
    strcat(info, " items");
    if (s->selected >= 0) {
        strcat(info, "  Selected: ");
        strcat(info, fm_entries[s->selected].name);
    }
    font_putstr_transparent(x + 8, y + h - FONT_H - 3, info, COL_TEXT_DIM);
}

static void fm_mouse(int32_t mx, int32_t my, bool left, bool right, void *ud)
{
    (void)mx; (void)right;
    if (!left) return;
    fm_state_t *s = (fm_state_t *)ud;
    int32_t row = (my - 28) / FM_ROW_H;
    if (row >= 0 && row < FM_ENTRY_COUNT)
        s->selected = row;
}

window_t *filemanager_open(int32_t x, int32_t y)
{
    static fm_state_t state;
    state.selected = -1;
    state.scroll   = 0;

    return wm_create_window("File Manager",
        x, y, 480, FM_ENTRY_COUNT * FM_ROW_H + 28 + FONT_H + 6 + 8,
        fm_draw, NULL, fm_mouse, &state);
}
