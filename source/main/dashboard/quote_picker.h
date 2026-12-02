#pragma once
#include <stdint.h>
#include <stddef.h>
#define QUOTE_PICK_MAX 128
#define QUOTE_PICK_MAGIC 0x51504b32u
/* 持久化哈希序列，pos 前为本轮已用。最近六条按新到旧。 */
typedef struct {
    uint32_t magic,mode,day,last,recent[6],order[QUOTE_PICK_MAX],count,pos,signature;
} quote_picker_t;
uint32_t quote_pick(quote_picker_t *s,const uint32_t *ids,size_t n,uint32_t day,uint32_t random);
