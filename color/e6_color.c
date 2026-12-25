/* COLOR ONLY: index 4 is mapped to physical code 5 (blue). */
#include "e6_color.h"
static const uint16_t triples[216] = {
#include "triples.inc"
};
static int decode(uint8_t *out,unsigned y,void *ctx)
{
    const uint8_t *image=*(const uint8_t *const *)ctx;
    const uint8_t *src=image+y*(SCREEN_SCAN_WIDTH/3);
    for(unsigned i=0;i<SCREEN_BLOCK_ROWS*SCREEN_SCAN_WIDTH/6;i++){
        unsigned a=*src++, b=*src++;
        if(a>=216 || b>=216) return 0;
        unsigned p=triples[a], q=triples[b];
        *out++=p>>4;
        *out++=((p&15)<<4)|(q>>8);
        *out++=q;
    }
    return 1;
}
screen_status_t e6_color_show(const uint8_t *image,size_t bytes)
{
    if(!image || bytes!=E6_COLOR_BYTES) return SCREEN_BAD_STATE;
    return screen_driver_stream_full(decode,&image);
}
