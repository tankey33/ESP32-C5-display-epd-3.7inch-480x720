#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* 原生字号字体。x/y 为相对基线的 bearing，位图按行 1bpp。 */
typedef struct {
    const uint8_t *bits;
    uint16_t advance;
    uint8_t width, height, stride, size;
    int16_t bearing_x, bearing_y;
} hlf_glyph_t;
/* 内置 Flash 字库为只读，查找不分配内存。 */
bool hlf_lookup(unsigned code, unsigned size, hlf_glyph_t *glyph);
bool hlf_exact(unsigned code, unsigned size, hlf_glyph_t *glyph);
int hlf_advance(unsigned code, unsigned size);
unsigned hlf_size_for_style(int style);
