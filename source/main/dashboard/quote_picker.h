#pragma once
#include <stdint.h>
#include <stddef.h>
#define QUOTE_PICK_MAX 128
typedef struct {
    uint32_t magic, mode, day, last, recent[6], used[QUOTE_PICK_MAX];
    uint32_t count;
} quote_picker_t;
uint32_t quote_pick(quote_picker_t *s, const uint32_t *ids, size_t n, uint32_t day, uint32_t random);
