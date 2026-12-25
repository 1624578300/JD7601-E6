#ifndef SCREEN_DRIVER_H
#define SCREEN_DRIVER_H

typedef enum { SCREEN_OK, SCREEN_SPI_TIMEOUT, SCREEN_RESET_TIMEOUT,
    SCREEN_RAM_TIMEOUT, SCREEN_POWER_ON_TIMEOUT, SCREEN_REFRESH_TIMEOUT,
    SCREEN_POWER_OFF_TIMEOUT, SCREEN_BAD_STATE, SCREEN_BAD_COLOR,
    SCREEN_PON_NO_LOW, SCREEN_DRF_NO_LOW, SCREEN_POF_NO_LOW,
    SCREEN_DRF_SHORT, SCREEN_BUSY_NOT_IDLE, SCREEN_BAD_RECT } screen_status_t;
#include <stddef.h>
#include <stdint.h>

/* 3.7" E6 480x720 JD7601；每像素 4bit，保留旧竖屏尺寸，区域接口采用横向扫描坐标 */
/* Set to 1 only for powered sleep current comparisons. */
#ifndef EPD_SLEEP_RST_HIGH
#define EPD_SLEEP_RST_HIGH 0
#endif
#ifndef VDD_EN
#define VDD_EN(on) ((void)(on))
#endif
#define SCREEN_WIDTH       480
#define SCREEN_HEIGHT      720
#define SCREEN_FRAME_BYTES (SCREEN_WIDTH * SCREEN_HEIGHT / 2)

/* 与厂商 3D7_E6_480x720_7601.c 色值一致 */
typedef enum {
    SCREEN_COLOR_BLACK  = 0x0,
    SCREEN_COLOR_WHITE  = 0x1,
    SCREEN_COLOR_YELLOW = 0x2,
    SCREEN_COLOR_RED    = 0x3,
    SCREEN_COLOR_BLUE   = 0x5,
    SCREEN_COLOR_GREEN  = 0x6,
} screen_color_t;

#define SCREEN_SCAN_WIDTH 720U
#define SCREEN_SCAN_HEIGHT 480U
#define SCREEN_ROW_BYTES (SCREEN_SCAN_WIDTH / 2U)
#define SCREEN_BLOCK_ROWS 8U
typedef struct {
    uint16_t x, y, width, height;
    screen_color_t color;
} screen_rect_t;
/* Supply all eight background rows, high nibble first, before overlay.
 * Synchronous, no reentry. Return zero to abort before power-on. */
typedef int (*screen_background_t)(uint8_t *out, unsigned first_y, void *ctx);
/* Scan origin = first transmitted pixel. Full waveform, caller owns sleep. */
screen_status_t screen_driver_stream_full(screen_background_t source, void *ctx);
screen_status_t screen_driver_fill_rect_full(const screen_rect_t *rect,
                                             screen_background_t background, void *ctx);

screen_status_t screen_driver_init(void);
screen_status_t screen_driver_fill(screen_color_t color);
/* After init: one full white frame, including POF. Caller owns deep sleep.
 * Keep the tested 10 s dwell after a prior frame in this session. */
screen_status_t screen_driver_clear_white(void);
/* 沿 720 方向画六色条：黑 / 白 / 黄 / 红 / 蓝 / 绿 */
screen_status_t screen_driver_mosaic(void);
/* Full-frame comparison only. No physical partial waveform. */
screen_status_t screen_driver_mosaic_center_white_full(void);
screen_status_t screen_driver_pattern(void);
screen_status_t screen_driver_show_bars(void);
screen_status_t screen_driver_deep_sleep(void);

#endif /* SCREEN_DRIVER_H */

