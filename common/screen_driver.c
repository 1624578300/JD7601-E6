/* JD7601 shared protocol for color and monochrome. Adapted from OSPTEK 4927d91, CC BY 4.0. */
#include "e6_port.h"
#include <string.h>
#define BUSY_BIT 4U
/* At the entry to screen_driver_init, override via debugger if needed.
 * 2 MHz restores original clock. Fast waveform is disabled. */
volatile uint32_t epd_spi_mhz = 8;
volatile const uint32_t epd_fast = 0; /* diagnostic only, no temperature override */
/* Select before init. DMA1 channel 1 / DMAMUX channel 0 reserved when enabled. */
volatile uint32_t epd_use_dma = 1;
typedef struct {
    uint32_t before_ms, sent_ms, low_ms, end_ms;
    uint16_t before_idr, sent_idr, low_idr, end_idr;
} phase_trace_t;
typedef struct {
    uint32_t init_ms, transfer_ms, power_on_ms, refresh_ms, power_off_ms, total_ms;
    uint32_t busy_seen_low; /* bit 0 PON, bit 1 DRF, bit 2 POF */
    uint32_t bus_ms, reset_ms, ram_wait_ms, payload_ms, sleep_ms, cycle_ms;
    uint32_t idle_seen_high, dma_used, frames, accounted_ms;
    uint16_t ram_idr, data_idr, sleep_idr, parked_idr;
    phase_trace_t pon, drf, pof;
    uint32_t bytes_done, blocks_done, source_tag, prepare_ms, pattern, spi_mhz;
    uint32_t dma_flags, dma_left, sleep_edges_busy, sleep_edges_rst;
    uint16_t sleep_sent_idr, pre_park_idr, rst_set_idr;
} epd_timing_t;
volatile epd_timing_t epd_timing, epd_white_timing, epd_color_timing;
typedef struct {
    epd_timing_t timing;
    uint32_t sequence, status, off_status, fault, gap_ms;
} run_record_t;
volatile run_record_t epd_history[4];
volatile uint32_t epd_runs;
static uint32_t started, dma_enabled, selected_mhz;
/* Previous successful POF handshake to next run's first PON (running ticks). */
static uint32_t previous_pof, run_gap, frame_finished_ms;
#define EPD_WHITE_DWELL_MS 10000U /* observed protocol, not a rated minimum */
static int have_pof;

static void trace_start(volatile phase_trace_t *t, uint32_t tick)
{
    t->before_idr = e6_pins();
    t->before_ms = tick - started;
}
static void trace_end(volatile phase_trace_t *t)
{
    t->end_idr = e6_pins();
    t->end_ms = e6_ms() - started;
}
static int ready;
#define FRAME_LIMIT_MS 60000U
#define OFF_RESERVE_MS 2000U
#define ASSERT_MS 500U
#define MIN_DRF_MS 3000U
#define SLEEP_SETTLE_MS 20U
volatile uint32_t epd_fault, epd_drive_ms, epd_max_drive_ms;
volatile screen_status_t epd_off_status;

static void archive_run(screen_status_t result)
{
    volatile run_record_t *r = &epd_history[epd_runs & 3U];
    r->timing = epd_timing;
    r->status = result;
    r->off_status = epd_off_status;
    r->fault = epd_fault;
    r->gap_ms = run_gap;
    r->sequence = ++epd_runs;
}

void e6_dma_snapshot(uint32_t flags,uint32_t remaining)
{
    epd_timing.dma_flags=flags;
    epd_timing.dma_left=remaining;
}
static void park_bus(int fault)
{
    epd_timing.rst_set_idr=e6_park(fault);
    ready=0;
    if(fault) epd_fault=1;
}
static screen_status_t fail_stop(screen_status_t rc)
{
    park_bus(1);
    epd_timing.parked_idr = e6_pins();
    archive_run(rc);
    return rc;
}

#define CHECK(expr) do { screen_status_t rc = (expr);     if (rc != SCREEN_OK) { return fail_stop(rc); } } while (0)

static screen_status_t cmd(uint8_t c) { return e6_write(0, &c, 1); }
static screen_status_t param(uint8_t d) { return e6_write(1, &d, 1); }

static screen_status_t wait_idle(screen_status_t error)
{
    uint32_t start = e6_ms();
    while ((e6_pins() & BUSY_BIT) == 0) {
        if (e6_ms() - start >= 60000U) return error;
        e6_delay(1);
    }
    return SCREEN_OK;
}

/* The first 10 ms of DRF are sampled, not a blind delay.
 * Both limits use unsigned elapsed time, including tick rollover. */
/* Experimental idle qualification, not a JD7601 specification. */
volatile uint32_t drf_rejected, drf_first_high_ms, drf_max_rejected_ms;
static screen_status_t busy_cycle(uint32_t on, uint32_t start, uint32_t bit,
                                  screen_status_t missing, screen_status_t timeout)
{
    uint32_t rise = 0, tracking = 0;
    if (bit == 2) drf_rejected = drf_first_high_ms = drf_max_rejected_ms = 0;
    uint32_t budget = bit == 4 ? FRAME_LIMIT_MS : FRAME_LIMIT_MS - OFF_RESERVE_MS;
    volatile phase_trace_t *t = bit == 1 ? &epd_timing.pon :
                                bit == 2 ? &epd_timing.drf : &epd_timing.pof;
    uint16_t raw = e6_pins();
    uint32_t sent = e6_ms();
    t->sent_idr = raw;
    t->sent_ms = sent - started;
    for (;;) {
        uint32_t now = e6_ms();
        if (now - on >= budget || (bit == 4 && now - start >= OFF_RESERVE_MS))
            return timeout;
        if (!(epd_timing.busy_seen_low & bit) && now - sent >= ASSERT_MS)
            return missing;
        if (!(raw & BUSY_BIT)) {
            if (bit == 2 && tracking) {
                ++drf_rejected;
                if (now-rise > drf_max_rejected_ms) drf_max_rejected_ms = now-rise;
                tracking = 0;
            }
            if (!(epd_timing.busy_seen_low & bit)) {
                t->low_ms = now - started;
                t->low_idr = raw;
                epd_timing.busy_seen_low |= bit;
            }
            e6_delay(1);
        } else if (epd_timing.busy_seen_low & bit) {
            if (bit == 2) {
                if (!tracking) {
                    rise = now;
                    tracking = 1;
                    if (!drf_rejected) drf_first_high_ms = now-start;
                }
                if (now-rise < 8U) {
                    raw = e6_pins();
                    continue;
                }
            }
            epd_timing.idle_seen_high |= bit;
            if (bit == 2 && now - start < MIN_DRF_MS) return SCREEN_DRF_SHORT;
            return SCREEN_OK;
        }
        raw = e6_pins();
    }
}

static screen_status_t drive_frame(uint32_t on)
{
    trace_start(&epd_timing.pon, on);
    screen_status_t rc = cmd(0x04);
    if (rc == SCREEN_OK)
        rc = busy_cycle(on, on, 1, SCREEN_PON_NO_LOW, SCREEN_POWER_ON_TIMEOUT);
    trace_end(&epd_timing.pon);
    if (rc == SCREEN_OK) e6_delay(10);
    uint32_t refresh = e6_ms();
    epd_timing.power_on_ms = refresh - on;
    if (rc != SCREEN_OK) return rc;
    if (refresh - on >= FRAME_LIMIT_MS - OFF_RESERVE_MS) return SCREEN_POWER_ON_TIMEOUT;
    if (!(e6_pins() & BUSY_BIT)) return SCREEN_BUSY_NOT_IDLE;
    trace_start(&epd_timing.drf, refresh);
    rc = cmd(0x12);
    if (rc == SCREEN_OK) rc = param(0);
    if (rc == SCREEN_OK)
        rc = busy_cycle(on, refresh, 2, SCREEN_DRF_NO_LOW, SCREEN_REFRESH_TIMEOUT);
    trace_end(&epd_timing.drf);
    epd_timing.refresh_ms = e6_ms() - refresh;
    if (rc == SCREEN_DRF_SHORT && epd_timing.refresh_ms < 10U)
        e6_delay(10U - epd_timing.refresh_ms);
    return rc;
}

screen_status_t screen_driver_init(void)
{
    if (epd_fault || epd_fast != 0U) return SCREEN_BAD_STATE;
    if (ready) return SCREEN_OK;
    epd_off_status = SCREEN_BAD_STATE;
    run_gap = UINT32_MAX;
    started = e6_ms();
    epd_timing = (epd_timing_t){0};
    e6_start(&selected_mhz,&dma_enabled);
    epd_timing.bus_ms = e6_ms() - started;
    for (int i=0; i<2; ++i) {
        e6_reset(0);
        e6_delay(20);
        e6_reset(1);
        e6_delay(10);
    }
    epd_timing.reset_ms = e6_ms() - started - epd_timing.bus_ms;
    CHECK(wait_idle(SCREEN_RESET_TIMEOUT));
    e6_delay(10);
    CHECK(wait_idle(SCREEN_RESET_TIMEOUT));
    CHECK(cmd(0xE9));
    CHECK(param(1));
    epd_timing.init_ms = e6_ms() - started;
    ready = 1;
    return SCREEN_OK;
}

/* Stream coordinates, 720 lines x 240 packed bytes. No physical rotation assumed. */
static void diagnostic_block(uint8_t *out, unsigned block)
{
    static const uint8_t pairs[8] = {0x01,0x23,0x56,0x10,0x32,0x65,0x15,0x62};
    for (unsigned y=block*12; y<(block+1)*12; ++y) {
        for (unsigned x=0; x<240; ++x) {
            uint8_t v;
            if (y<4) v=0x33;
            else if (y>=712) v=0x55;
            else if (x<3) v=0x00;
            else if (x>=235) v=0x66;
            else if (x<23) v=(y & (1U << ((x-3)>>1))) ? 0x33 : 0x11;
            else if ((y%12)==0 || (y%12)==11)
                v=pairs[(x*5U+y*3U+(x>>3)) & 7U];
            else if (x<80) v=((x+y)&1) ? 0x01 : 0x10;
            else if (x<160) v=((x/8 + y/16)&1) ? 0x22 : 0x55;
            else v=pairs[(x+(y>>2)+(x>>4)) & 7U];
            *out++ = v;
        }
    }
}

/* Preserve the tested mosaic byte stream: 18 tiles per physical row. */
static int mosaic_block(uint8_t *out, unsigned first_y, void *ctx)
{
    (void)ctx;
    static const uint8_t ink[] = {0x00,0x33,0x22,0x55,0x66,0x11};
    unsigned row = first_y / 32U;
    for (unsigned x=0; x<18; ++x)
        memset(out + 20*x, ink[(x+5*row+1)%6], 20);
    for (unsigned y=1; y<SCREEN_BLOCK_ROWS; ++y)
        memcpy(out+SCREEN_ROW_BYTES*y,out,SCREEN_ROW_BYTES);
    return 1;
}

static void overlay(uint8_t *out, unsigned first_y, const screen_rect_t *r)
{
    unsigned right = r->x + r->width;
    for (unsigned i=0; i<SCREEN_BLOCK_ROWS; ++i) {
        unsigned y = first_y+i;
        if (y < r->y || y >= r->y+r->height) continue;
        uint8_t *row = out+i*SCREEN_ROW_BYTES;
        unsigned x = r->x;
        if (x & 1U) {
            row[x/2] = (row[x/2] & 0xf0U) | r->color;
            ++x;
        }
        memset(row+x/2, r->color*0x11U, (right-x)/2);
        if (right & 1U)
            row[right/2] = (row[right/2] & 0x0fU) | (r->color << 4);
    }
}

static screen_status_t display(const screen_color_t *colors, unsigned count, unsigned pattern,
                               screen_background_t bg, void *ctx, const screen_rect_t *rect)
{
    static uint8_t line[SCREEN_BLOCK_ROWS * SCREEN_ROW_BYTES];
    if (!count || SCREEN_SCAN_HEIGHT % (count * SCREEN_BLOCK_ROWS)) return SCREEN_BAD_STATE;
    if (!ready) return SCREEN_BAD_STATE;
    epd_timing = (epd_timing_t){.init_ms=epd_timing.init_ms,
        .bus_ms=epd_timing.bus_ms, .reset_ms=epd_timing.reset_ms,
        .pattern=pattern, .spi_mhz=selected_mhz,
        .dma_used=dma_enabled, .frames=epd_timing.frames+1,
        .accounted_ms=epd_timing.accounted_ms};
    epd_off_status = SCREEN_BAD_STATE;
    epd_drive_ms = 0;
    uint32_t frame = e6_ms();
    epd_timing.ram_idr = e6_pins();
    CHECK(cmd(0x10));
    CHECK(wait_idle(SCREEN_RAM_TIMEOUT));
    uint32_t payload = e6_ms();
    epd_timing.data_idr = e6_pins();
    epd_timing.ram_wait_ms = payload - frame;
    uint32_t tag = 2166136261U;
    for (unsigned i=0; i<count; ++i) {
        if (colors) memset(line, colors[i] * 0x11, sizeof line);
        for (unsigned j=0; j<SCREEN_SCAN_HEIGHT/(count * SCREEN_BLOCK_ROWS); ++j) {
            if (!colors) {
                uint32_t t = e6_ms();
                if (bg) {
                    unsigned y = j*SCREEN_BLOCK_ROWS;
                    if (!bg(line, y, ctx)) return fail_stop(SCREEN_BAD_STATE);
                    if (rect) overlay(line, y, rect);
                }
                else diagnostic_block(line, j);
                if (pattern != 4) for (unsigned k=0; k<sizeof line; ++k)
                    tag = (tag ^ line[k]) * 16777619U;
                epd_timing.prepare_ms += e6_ms() - t;
            }
            CHECK(e6_write(1, line, sizeof line));
            epd_timing.bytes_done += sizeof line;
            ++epd_timing.blocks_done;
            if (!colors && pattern != 4) epd_timing.source_tag = tag;
        }
    }
    if (epd_timing.bytes_done != SCREEN_FRAME_BYTES) return fail_stop(SCREEN_BAD_STATE);
    if (!(e6_pins() & BUSY_BIT)) return fail_stop(SCREEN_BUSY_NOT_IDLE);
    uint32_t on = e6_ms();
    if (epd_timing.frames == 1 && have_pof) run_gap = on - previous_pof;
    epd_timing.transfer_ms = on - frame;
    epd_timing.payload_ms = on - payload;

    screen_status_t rc = drive_frame(on);
    /* Always attempt POF, including PON, DRF and SPI failures. */
    uint32_t off = e6_ms();
    trace_start(&epd_timing.pof, off);
    int already_low = !(e6_pins() & BUSY_BIT);
    screen_status_t po = cmd(0x02);
    if (po == SCREEN_OK) po = param(0);
    if (po == SCREEN_OK && already_low) {
        epd_timing.pof.sent_idr = e6_pins();
        epd_timing.pof.sent_ms = e6_ms() - started;
        /* A stale low is not evidence of a new POF pulse. */
        while (!(e6_pins() & BUSY_BIT) &&
               e6_ms() - off < OFF_RESERVE_MS &&
               e6_ms() - on < FRAME_LIMIT_MS) e6_delay(1);
        po = (e6_pins() & BUSY_BIT) ? SCREEN_BUSY_NOT_IDLE : SCREEN_POWER_OFF_TIMEOUT;
    } else if (po == SCREEN_OK) {
        po = busy_cycle(on, off, 4, SCREEN_POF_NO_LOW, SCREEN_POWER_OFF_TIMEOUT);
    }
    trace_end(&epd_timing.pof);
    if (po != SCREEN_OK) e6_reset(0);
    epd_off_status = po;
    epd_drive_ms = e6_ms() - on;
    if (epd_drive_ms > epd_max_drive_ms) epd_max_drive_ms = epd_drive_ms;
    if (po == SCREEN_OK) e6_delay(20);
    uint32_t end = e6_ms();
    epd_timing.power_off_ms = end - off;
    if (rc != SCREEN_OK || po != SCREEN_OK) {
        return fail_stop(rc != SCREEN_OK ? rc : po);
    }
    frame_finished_ms = end; /* successful POF including settling delay */
    previous_pof = started + epd_timing.pof.end_ms;
    have_pof = 1;
    epd_timing.total_ms = end - frame;
    epd_timing.accounted_ms += end - frame;
    return SCREEN_OK;
}

screen_status_t screen_driver_mosaic(void)
{
    screen_status_t rc = display(NULL, 1, 2, mosaic_block, NULL, NULL);
    epd_color_timing = epd_timing;
    return rc;
}

screen_status_t screen_driver_pattern(void)
{
    return display(NULL, 1, 1, NULL, NULL, NULL);
}

screen_status_t screen_driver_show_bars(void)
{
    static const screen_color_t bars[] = {SCREEN_COLOR_BLACK, SCREEN_COLOR_WHITE,
        SCREEN_COLOR_YELLOW, SCREEN_COLOR_RED, SCREEN_COLOR_BLUE, SCREEN_COLOR_GREEN};
    return display(bars, sizeof bars / sizeof bars[0], 0, NULL, NULL, NULL);
}

screen_status_t screen_driver_fill(screen_color_t color)
{
    if ((unsigned)color > SCREEN_COLOR_GREEN || color == 4) return SCREEN_BAD_COLOR;
    screen_status_t result = display(&color, 1, 0, NULL, NULL, NULL);
    if (result == SCREEN_OK && color == SCREEN_COLOR_WHITE)
        epd_white_timing = epd_timing;
    return result;
}

static void wait_after_frame(void)
{
    if (epd_timing.frames != 0U) {
        uint32_t elapsed = e6_ms() - frame_finished_ms;
        if (elapsed < EPD_WHITE_DWELL_MS)
            e6_delay(EPD_WHITE_DWELL_MS - elapsed);
    }
}

screen_status_t screen_driver_stream_full(screen_background_t source, void *ctx)
{
    if (!ready || epd_fault || !source) return SCREEN_BAD_STATE;
    wait_after_frame();
    return display(NULL, 1, 4, source, ctx, NULL);
}

screen_status_t screen_driver_fill_rect_full(const screen_rect_t *rect,
                                             screen_background_t background, void *ctx)
{
    if (!ready || epd_fault || !background) return SCREEN_BAD_STATE;
    if (!rect) return SCREEN_BAD_RECT;
    const screen_rect_t r = *rect;
    if (!r.width || !r.height || r.x+r.width > SCREEN_SCAN_WIDTH ||
        r.y+r.height > SCREEN_SCAN_HEIGHT) return SCREEN_BAD_RECT;
    if ((unsigned)r.color > SCREEN_COLOR_GREEN || r.color == 4) return SCREEN_BAD_COLOR;
    wait_after_frame();
    return display(NULL, 1, 3, background, ctx, &r);
}

screen_status_t screen_driver_mosaic_center_white_full(void)
{
    if (!ready || epd_fault || epd_timing.pattern != 2U) return SCREEN_BAD_STATE;
    const screen_rect_t r = {288, 180, 144, 120, SCREEN_COLOR_WHITE};
    return screen_driver_fill_rect_full(&r, mosaic_block, NULL);
}

screen_status_t screen_driver_clear_white(void)
{
    if (!ready || epd_fault) return SCREEN_BAD_STATE;
    wait_after_frame();
    /* Standard waveform, 0x11 for every pixel pair. No pre-black or retry. */
    return screen_driver_fill(SCREEN_COLOR_WHITE);
}

screen_status_t screen_driver_deep_sleep(void)
{
    if (!ready) return SCREEN_BAD_STATE;
    uint32_t sleep = e6_ms();
    epd_timing.sleep_idr = e6_pins();
    CHECK(cmd(0x07));
    CHECK(param(0xA5));
    uint32_t settle = e6_ms();
    uint16_t prev = e6_pins();
    epd_timing.sleep_sent_idr = prev;
    /* Preserve e6_delay's extra tick. Observations, not hardware edge capture. */
    do {
        uint16_t cur = e6_pins();
        if ((cur ^ prev) & BUSY_BIT) ++epd_timing.sleep_edges_busy;
        if ((cur ^ prev) & 2U) ++epd_timing.sleep_edges_rst;
        prev = cur;
    } while (e6_ms() - settle < SLEEP_SETTLE_MS + 1U);
    epd_timing.pre_park_idr = prev;
    park_bus(0);
    uint32_t end = e6_ms();
    epd_timing.parked_idr = e6_pins(); /* PB2 analog, only PB1 is meaningful */
    epd_timing.sleep_ms = end - sleep;
    epd_timing.cycle_ms = end - started;
    archive_run(SCREEN_OK);
    return SCREEN_OK;
}

