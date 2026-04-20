#ifndef FONT_H_INC
#define FONT_H_INC

#include "../include/types.h"

/* Glyph dimensions for the built-in 8×16 bitmap font */
#define FONT_W  8
#define FONT_H  16

void font_init(void);
void font_putchar(int32_t x, int32_t y, char c, uint32_t fg, uint32_t bg);
void font_putchar_transparent(int32_t x, int32_t y, char c, uint32_t fg);
void font_putstr(int32_t x, int32_t y, const char *s, uint32_t fg, uint32_t bg);
void font_putstr_transparent(int32_t x, int32_t y, const char *s, uint32_t fg);
int32_t font_str_width(const char *s);  /* returns pixel width */

#endif /* FONT_H */
