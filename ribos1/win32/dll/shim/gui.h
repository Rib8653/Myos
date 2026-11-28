/* RibOS - what gui/font_ui.c and gui/font_big.c need when gdi32.dll
 * includes them: just the glyph types. */
#pragma once
#include <stdint.h>
typedef struct { int8_t xoff; uint8_t adv; uint16_t rows[16]; } ui_glyph_t;
typedef struct { int8_t xoff; uint8_t adv; uint32_t rows[32]; } big_glyph_t;
typedef struct { int height; const big_glyph_t *glyphs; } big_font_t;
extern const ui_glyph_t font_ui[2][95];
extern const big_font_t font_title, font_large, font_large_bold, font_huge;
