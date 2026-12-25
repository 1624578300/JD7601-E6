#ifndef SCREEN_BW_H
#define SCREEN_BW_H
#include "screen_driver.h"
#define BW_STRIDE (SCREEN_SCAN_WIDTH / 8U)
#define BW_BYTES (BW_STRIDE * SCREEN_SCAN_HEIGHT)
/* MSB first, 1 = black. Each band starts white. Use absolute scan coordinates. */
typedef struct { unsigned y; uint8_t bits[BW_STRIDE * SCREEN_BLOCK_ROWS]; } bw_band_t;
typedef void (*bw_draw_t)(bw_band_t *, void *);
void bw_rect(bw_band_t *band, uint16_t x, uint16_t y, uint16_t w, uint16_t h, int black);
void bw_pixel(bw_band_t *band, uint16_t x, uint16_t y, int black);
/* Init before use, deep sleep after last frame. Single caller, no reentry. */
screen_status_t bw_render(bw_draw_t draw, void *ctx);
screen_status_t bw_bitmap(const uint8_t *data, size_t bytes, int invert);
screen_status_t bw_demo(void);
#endif
