#pragma once
#include "screen_driver.h"
#define E6_COLOR_BYTES (SCREEN_SCAN_WIDTH*SCREEN_SCAN_HEIGHT/3U)
/* COLOR ONLY. Base-6 triples, not RGB or native 4 bpp. */
screen_status_t e6_color_show(const uint8_t *image,size_t bytes);
