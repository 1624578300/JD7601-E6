#pragma once
#include "screen_driver.h"
/* Shared by color and monochrome. Implement exactly one board port. */
uint32_t e6_ms(void);
void e6_delay(uint32_t ms);
void e6_reset(int high);
/* Bit 1 = RST, bit 2 = raw BUSY (low means busy). */
uint16_t e6_pins(void);
void e6_start(uint32_t *mhz, uint32_t *dma);
uint16_t e6_park(int fault);
screen_status_t e6_write(int data,const uint8_t *bytes,unsigned count);
/* Optional diagnostics for DMA ports. */
void e6_dma_snapshot(uint32_t flags,uint32_t remaining);
