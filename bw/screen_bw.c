/* MONO ONLY: 1 bit -> black/white JD7601 codes. */
#include "screen_bw.h"
#include <string.h>

void bw_rect(bw_band_t *b, uint16_t x, uint16_t y, uint16_t w, uint16_t h, int black)
{
    if (!b || x >= SCREEN_SCAN_WIDTH || y >= SCREEN_SCAN_HEIGHT) return;
    unsigned end = y+h, right = x+w;
    if (end > b->y+SCREEN_BLOCK_ROWS) end = b->y+SCREEN_BLOCK_ROWS;
    if (right > SCREEN_SCAN_WIDTH) right = SCREEN_SCAN_WIDTH;
    for (unsigned j = y < b->y ? b->y : y; j < end; ++j) {
        uint8_t *row = b->bits+(j-b->y)*BW_STRIDE;
        for (unsigned i=x; i<right; ++i) {
            uint8_t m = 0x80U >> (i&7);
            if (black) row[i/8] |= m;
            else row[i/8] &= ~m;
        }
    }
}

void bw_pixel(bw_band_t *b, uint16_t x, uint16_t y, int black)
{
    bw_rect(b,x,y,1,1,black);
}

typedef struct {
    bw_draw_t draw;
    void *ctx;
    const uint8_t *image;
    int invert;
} source_t;

static int expand(uint8_t *out, unsigned y, void *ctx)
{
    static bw_band_t band;
    static const uint8_t pairs[] = {0x11,0x10,0x01,0x00};
    const source_t *s = ctx;
    const uint8_t *in;
    if (s->draw) {
        band.y = y;
        memset(band.bits,0,sizeof band.bits);
        s->draw(&band,s->ctx);
        in = band.bits;
    } else {
        in = s->image+y*BW_STRIDE;
    }
    for (unsigned i=0; i<sizeof band.bits; ++i) {
        unsigned v = in[i] ^ (s->invert ? 255U : 0U);
        *out++ = pairs[v>>6];
        *out++ = pairs[(v>>4)&3];
        *out++ = pairs[(v>>2)&3];
        *out++ = pairs[v&3];
    }
    return 1;
}

screen_status_t bw_render(bw_draw_t draw, void *ctx)
{
    if (!draw) return SCREEN_BAD_STATE;
    source_t s = {.draw=draw,.ctx=ctx};
    return screen_driver_stream_full(expand,&s);
}

screen_status_t bw_bitmap(const uint8_t *data, size_t bytes, int invert)
{
    if (!data || bytes != BW_BYTES) return SCREEN_BAD_STATE;
    source_t s = {.image=data,.invert=invert};
    return screen_driver_stream_full(expand,&s);
}

static void chart(bw_band_t *b, void *ctx)
{
    (void)ctx;
    bw_rect(b,8,8,704,464,1);
    bw_rect(b,12,12,696,456,0);
    bw_rect(b,31,31,321,418,1);
    bw_rect(b,79,79,225,322,0);
    for (unsigned i=0; i<8; ++i) {
        unsigned step = 1U << (i/2);
        for (unsigned x=376; x<688; x+=2*step)
            bw_rect(b,x,32+i*52,step,44,1);
    }
    bw_pixel(b,719,479,1);
    bw_pixel(b,0,0,1);
}

screen_status_t bw_demo(void)
{
    return bw_render(chart,NULL);
}
