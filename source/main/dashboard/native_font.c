#include "native_font.h"
#include <string.h>
#ifdef HLF_HOST
extern const uint8_t hlf_host_blob[];
extern const size_t hlf_host_size;
#define FONT_START hlf_host_blob
#define FONT_LENGTH hlf_host_size
#else
extern const uint8_t hlf_blob_start[] asm("_binary_native_font_bin_start");
extern const uint8_t hlf_blob_end[] asm("_binary_native_font_bin_end");
#define FONT_START hlf_blob_start
#define FONT_LENGTH ((size_t)(hlf_blob_end-hlf_blob_start))
#endif
#define HEADER 20u
#define RECORD 16u
static uint32_t u32(const uint8_t *p) {return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint16_t u16(const uint8_t *p) {return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
unsigned hlf_size_for_style(int style)
{
    static const uint8_t sizes[]={20,20,28,40,56,72,96,96,128,128,128};
    if(style<1) return 20;
    return sizes[style>10?10:style];
}
bool hlf_exact(unsigned code, unsigned size, hlf_glyph_t *g)
{
    const uint8_t *b=FONT_START;
    const size_t length=FONT_LENGTH;
    if(!g||size>128||code>0x10ffff||length<HEADER||memcmp(b,"HLF1",4)||u32(b+4)!=1) return false;
    const uint32_t count=u32(b+8),payload=u32(b+12);
    if(payload!=length-HEADER||count>payload/RECORD) return false;
    uint32_t lo=0,hi=count,key=(size<<21)|code;
    while(lo<hi){
        uint32_t mid=lo+(hi-lo)/2;
        const uint8_t *r=b+HEADER+mid*RECORD;
        uint32_t k=u32(r);
        if(k<key){lo=mid+1;continue;} if(k>key){hi=mid;continue;}
        uint32_t off=u32(r+4); unsigned w=r[10],h=r[11],stride=(w+7)/8;
        if(off<count*RECORD||off>payload||(size_t)stride*h>payload-off) return false;
        *g=(hlf_glyph_t){.bits=b+HEADER+off,.advance=u16(r+8),.width=w,.height=h,.stride=stride,.size=size,
            .bearing_x=(int16_t)u16(r+12),.bearing_y=(int16_t)u16(r+14)};
        return true;
    }
    return false;
}
bool hlf_lookup(unsigned code,unsigned size,hlf_glyph_t *g)
{
    static const uint8_t sizes[]={128,96,72,56,40,32,28,24,20};
    if(hlf_exact(code,size,g))return true;
    for(unsigned i=0;i<sizeof(sizes);++i)
        if(sizes[i]<size&&hlf_exact(code,sizes[i],g))return true;
    return false;
}
int hlf_advance(unsigned code,unsigned size)
{
    hlf_glyph_t g;
    if(hlf_lookup(code,size,&g)) return g.advance;
    return code<128?(int)size/2:(int)size;
}
