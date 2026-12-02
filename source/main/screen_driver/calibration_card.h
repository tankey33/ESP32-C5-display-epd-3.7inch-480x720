#ifndef CALIBRATION_CARD_H
#define CALIBRATION_CARD_H
#include <stdint.h>
#include <stddef.h>
/* 原生墨色码，非波形表。三张卡固定为物理竖屏方向。 */
static inline uint8_t calibration_pixel(unsigned card, unsigned x, unsigned y) {
    static const uint8_t ink[6]={0,1,2,3,5,6};
    static const uint8_t pairs[8][2]={{0,1},{0,2},{2,1},{3,1},{5,1},{6,1},{2,3},{5,6}};
    static const uint8_t bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    if (card==0) return ink[(y/240)*2+x/240];
    if (card==1) {
        unsigned row=y/90, col=x/60;
        unsigned threshold=(col*16+3)/7;
        return bayer[(y%4)*4+x%4]<threshold?pairs[row][1]:pairs[row][0];
    }
    unsigned a=y/120,b=x/80;
    return ((x+y)&1)?ink[b]:ink[a];
}
static inline uint8_t calibration_byte(unsigned card,size_t offset) {
    unsigned x=479-(unsigned)(offset/360), y=(unsigned)(offset%360)*2;
    return (uint8_t)((calibration_pixel(card,x,y)<<4)|calibration_pixel(card,x,y+1));
}
#endif
