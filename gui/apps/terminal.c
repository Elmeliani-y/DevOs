#include "terminal.h"
#include "../font.h"
#include "../../drivers/fb.h"
#include "../../libc/string.h"

#define TERM_COLS 70
#define TERM_ROWS 22
#define TERM_PAD  8

typedef struct {
    char    buf[TERM_ROWS][TERM_COLS + 1];  /* screen buffer */
    char    input[256];                      /* current input line */
    int32_t input_len;
    int32_t scroll;

    /* Ramdisk files – very simple */
    char cwd[64];
} term_state_t;

/* ── Built-in filesystem ── */
typedef struct { const char *name; const char *content; } fs_file_t;
static const fs_file_t fs_files[] = {
    { "readme.txt",  "Welcome to DevOS!\nAn OS written from scratch in C and Assembly.\n\nType 'help' for available commands.\n" },
    { "hello.c",     "#include <stdio.h>\nint main() {\n    printf(\"Hello, DevOS!\\n\");\n    return 0;\n}\n" },
    { "notes.txt",   "DevOS TODO:\n- Add networking\n- Port a C compiler\n- Write more apps\n" },
};
#define FS_FILE_COUNT 3

/* ── Terminal draw callback ── */
static void term_draw(int32_t x, int32_t y, int32_t w, int32_t h, void *ud)
{
    term_state_t *t = (term_state_t *)ud;
    (void)w; (void)h;

    /* Background */
    fb_rect(x, y, w, h, RGB(0x05, 0x0d, 0x10));

    /* Rendered lines */
    for (int row = 0; row < TERM_ROWS; row++) {
        font_putstr(x + TERM_PAD, y + TERM_PAD + row * FONT_H,
                    t->buf[row], COL_GREEN, RGB(0x05, 0x0d, 0x10));
    }

    /* Input line */
    char prompt_line[TERM_COLS + 1];
    strcpy(prompt_line, "$ ");
    strncat(prompt_line, t->input, TERM_COLS - 2);
    font_putstr(x + TERM_PAD, y + TERM_PAD + TERM_ROWS * FONT_H + 4,
                prompt_line, COL_ACCENT, RGB(0x05, 0x0d, 0x10));

    /* Blinking cursor */
    uint32_t coff = 2 + (uint32_t)t->input_len;
    fb_rect(x + TERM_PAD + (int32_t)coff * FONT_W,
            y + TERM_PAD + TERM_ROWS * FONT_H + 4,
            FONT_W, FONT_H, COL_ACCENT);
}

/* ── Scroll the terminal up one line ── */
static void term_scroll(term_state_t *t)
{
    for (int i = 0; i < TERM_ROWS - 1; i++)
        strcpy(t->buf[i], t->buf[i + 1]);
    memset(t->buf[TERM_ROWS - 1], 0, TERM_COLS + 1);
}

static int term_row = 0;

static void term_print(term_state_t *t, const char *s)
{
    /* Print s into the term buffer, wrapping/scrolling as needed */
    while (*s) {
        if (term_row >= TERM_ROWS) { term_scroll(t); term_row = TERM_ROWS - 1; }
        if (*s == '\n') {
            term_row++;
            if (term_row >= TERM_ROWS) { term_scroll(t); term_row = TERM_ROWS - 1; }
            s++;
            continue;
        }
        int col = (int)strlen(t->buf[term_row]);
        if (col < TERM_COLS) {
            t->buf[term_row][col]     = *s;
            t->buf[term_row][col + 1] = '\0';
        } else {
            term_row++;
            if (term_row >= TERM_ROWS) { term_scroll(t); term_row = TERM_ROWS - 1; }
            t->buf[term_row][0] = *s;
            t->buf[term_row][1] = '\0';
        }
        s++;
    }
}

/* ── Command dispatcher ── */
static void term_exec(term_state_t *t, const char *cmd)
{
    term_print(t, "$ ");
    term_print(t, cmd);
    term_print(t, "\n");

    if (strcmp(cmd, "") == 0) {
        /* nothing */
    } else if (strcmp(cmd, "help") == 0) {
        term_print(t, "Commands: help, ls, cat <file>, echo <text>,\n");
        term_print(t, "          clear, uname, free, uptime\n");
    } else if (strcmp(cmd, "ls") == 0) {
        for (int i = 0; i < FS_FILE_COUNT; i++) {
            term_print(t, fs_files[i].name);
            term_print(t, "\n");
        }
    } else if (strncmp(cmd, "cat ", 4) == 0) {
        const char *fname = cmd + 4;
        bool found = false;
        for (int i = 0; i < FS_FILE_COUNT; i++) {
            if (strcmp(fs_files[i].name, fname) == 0) {
                term_print(t, fs_files[i].content);
                found = true;
                break;
            }
        }
        if (!found) { term_print(t, "cat: "); term_print(t, fname); term_print(t, ": No such file\n"); }
    } else if (strncmp(cmd, "echo ", 5) == 0) {
        term_print(t, cmd + 5);
        term_print(t, "\n");
    } else if (strcmp(cmd, "clear") == 0) {
        for (int i = 0; i < TERM_ROWS; i++) memset(t->buf[i], 0, TERM_COLS + 1);
        term_row = 0;
    } else if (strcmp(cmd, "uname") == 0) {
        term_print(t, "DevOS 0.1.0  x86  (built with love)\n");
    } else if (strcmp(cmd, "free") == 0) {
        term_print(t, "MemTotal:    65536 KB\n");
        term_print(t, "MemFree:     ~60000 KB\n");
    } else if (strcmp(cmd, "uptime") == 0) {
        char buf[32];
        itoa((int32_t)(/* timer_get_ticks() */ 0 / 100), buf, 10);
        term_print(t, "Uptime: ");
        term_print(t, buf);
        term_print(t, " seconds\n");
    } else {
        term_print(t, cmd);
        term_print(t, ": command not found\n");
    }
}

/* ── Key callback ── */
static void term_key(char c, uint8_t sc, void *ud)
{
    (void)sc;
    term_state_t *t = (term_state_t *)ud;

    if (c == '\n' || c == '\r') {
        t->input[t->input_len] = '\0';
        term_exec(t, t->input);
        t->input_len = 0;
        memset(t->input, 0, sizeof(t->input));
    } else if (c == 8) {   /* backspace */
        if (t->input_len > 0)
            t->input[--t->input_len] = '\0';
    } else if (c >= 0x20 && t->input_len < 253) {
        t->input[t->input_len++] = c;
        t->input[t->input_len]   = '\0';
    }
}

/* ── Public: open a terminal window ── */
window_t *terminal_open(int32_t x, int32_t y)
{
    static term_state_t state;
    memset(&state, 0, sizeof(state));
    strcpy(state.cwd, "/");
    term_row = 0;
    term_print(&state, "DevOS Terminal v0.1\n");
    term_print(&state, "Type 'help' for commands.\n\n");

    return wm_create_window("Terminal",
        x, y,
        TERM_COLS * FONT_W + TERM_PAD * 2,
        (TERM_ROWS + 2) * FONT_H + TERM_PAD * 3,
        term_draw, term_key, NULL, &state);
}
