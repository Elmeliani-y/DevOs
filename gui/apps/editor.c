#include "editor.h"
#include "../font.h"
#include "../../drivers/fb.h"
#include "../../libc/string.h"

#define ED_COLS  72
#define ED_ROWS  28
#define ED_PAD   8

typedef struct {
    char    lines[ED_ROWS][ED_COLS + 1];
    int32_t cur_row, cur_col;
    int32_t line_count;
    char    filename[64];
    bool    modified;
} editor_state_t;

/* Very simple syntax-highlight colour for C */
static uint32_t highlight_color(const char *line, int col)
{
    /* Keywords */
    static const char *kws[] = {
        "int","char","void","return","if","else","while","for",
        "struct","typedef","include","define","bool","uint8_t",
        "uint16_t","uint32_t","uint64_t","static","const","extern",NULL
    };

    /* Check if we're in a comment */
    for (int i = 0; i < col; i++) {
        if (line[i] == '/' && line[i+1] == '/') return COL_TEXT_DIM;
    }

    /* Check if current position is inside a string */
    bool in_str = false;
    for (int i = 0; i < col; i++) {
        if (line[i] == '"') in_str = !in_str;
    }
    if (in_str || (col > 0 && line[col-1] == '"')) return COL_YELLOW;

    /* Check if it's a preprocessor line */
    if (line[0] == '#') return COL_HIGHLIGHT;

    /* Check for keyword at this position */
    for (int k = 0; kws[k]; k++) {
        size_t kl = strlen(kws[k]);
        if ((size_t)col < kl) continue;
        const char *pos = line + col - kl + 1;
        /* boundary check */
        bool left_ok  = (col == (int32_t)kl - 1) || !(line[col - kl] >= 'a' && line[col - kl] <= 'z');
        bool right_ok = !(line[col + 1] >= 'a' && line[col + 1] <= 'z');
        if (left_ok && right_ok && strncmp(pos, kws[k], kl) == 0)
            return COL_ACCENT;
    }

    return COL_TEXT;
}

static void editor_draw(int32_t x, int32_t y, int32_t w, int32_t h, void *ud)
{
    editor_state_t *e = (editor_state_t *)ud;
    (void)w; (void)h;

    /* Background */
    fb_rect(x, y, w, h, RGB(0x0a, 0x0f, 0x18));

    /* Line number gutter */
    fb_rect(x, y, 32, h, RGB(0x0d, 0x13, 0x22));

    for (int row = 0; row < ED_ROWS && row < e->line_count + 1; row++) {
        int32_t ly = y + ED_PAD + row * FONT_H;
        bool is_cur = (row == e->cur_row);

        /* Highlight current line */
        if (is_cur)
            fb_rect(x + 32, ly, w - 32, FONT_H, RGB(0x10, 0x1c, 0x30));

        /* Line number */
        char lnum[8];
        itoa(row + 1, lnum, 10);
        font_putstr_transparent(x + 2, ly, lnum, COL_TEXT_DIM);

        /* Text with basic syntax highlight (char by char) */
        const char *line = e->lines[row];
        for (int col = 0; line[col]; col++) {
            uint32_t fg = highlight_color(line, col);
            font_putchar_transparent(x + 32 + ED_PAD + col * FONT_W, ly,
                                     line[col], fg);
        }

        /* Cursor */
        if (is_cur) {
            fb_rect(x + 32 + ED_PAD + e->cur_col * FONT_W, ly,
                    2, FONT_H, COL_ACCENT);
        }
    }

    /* Status bar */
    fb_rect(x, y + h - FONT_H - 4, w, FONT_H + 4, COL_TASKBAR);
    char status[64];
    strcpy(status, e->filename);
    strcat(status, e->modified ? " [modified]  " : "             ");
    strcat(status, "Ln:");
    char tmp[8]; itoa(e->cur_row + 1, tmp, 10); strcat(status, tmp);
    strcat(status, " Col:");
    itoa(e->cur_col + 1, tmp, 10); strcat(status, tmp);
    font_putstr_transparent(x + 8, y + h - FONT_H - 2, status, COL_TEXT_DIM);
}

static void editor_key(char c, uint8_t sc, void *ud)
{
    (void)sc;
    editor_state_t *e = (editor_state_t *)ud;

    if (c == '\n' || c == '\r') {
        /* New line */
        if (e->line_count < ED_ROWS - 1) {
            for (int i = e->line_count; i > e->cur_row + 1; i--)
                strcpy(e->lines[i], e->lines[i-1]);
            e->line_count++;
            e->cur_row++;
            memset(e->lines[e->cur_row], 0, ED_COLS + 1);
            e->cur_col = 0;
        }
    } else if (c == 8) {  /* backspace */
        if (e->cur_col > 0) {
            char *line = e->lines[e->cur_row];
            memmove(line + e->cur_col - 1, line + e->cur_col,
                    strlen(line) - e->cur_col + 1);
            e->cur_col--;
            e->modified = true;
        } else if (e->cur_row > 0) {
            /* Merge with previous line */
            e->cur_row--;
            e->cur_col = (int32_t)strlen(e->lines[e->cur_row]);
        }
    } else if (c >= 0x20 && e->cur_col < ED_COLS - 1) {
        char *line = e->lines[e->cur_row];
        size_t len = strlen(line);
        memmove(line + e->cur_col + 1, line + e->cur_col, len - e->cur_col + 1);
        line[e->cur_col] = c;
        e->cur_col++;
        e->modified = true;
    }
}

static void editor_mouse(int32_t mx, int32_t my, bool left, bool right, void *ud)
{
    (void)right;
    if (!left) return;
    editor_state_t *e = (editor_state_t *)ud;
    int32_t row = (my - ED_PAD) / FONT_H;
    int32_t col = (mx - 32 - ED_PAD) / FONT_W;
    if (row >= 0 && row < e->line_count + 1) e->cur_row = row;
    if (col >= 0 && col < ED_COLS)           e->cur_col = col;
}

window_t *editor_open(int32_t x, int32_t y)
{
    static editor_state_t state;
    memset(&state, 0, sizeof(state));
    strcpy(state.filename, "untitled.c");
    /* Pre-fill with a hello world */
    strcpy(state.lines[0], "#include <stdio.h>");
    strcpy(state.lines[1], "");
    strcpy(state.lines[2], "int main(void) {");
    strcpy(state.lines[3], "    printf(\"Hello, DevOS!\\n\");");
    strcpy(state.lines[4], "    return 0;");
    strcpy(state.lines[5], "}");
    state.line_count = 6;
    state.cur_row = 0;
    state.cur_col = 0;

    return wm_create_window("Code Editor",
        x, y,
        ED_COLS * FONT_W + 32 + ED_PAD * 2,
        (ED_ROWS + 2) * FONT_H + ED_PAD * 2,
        editor_draw, editor_key, editor_mouse, &state);
}
