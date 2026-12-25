#pragma once
#include <stdint.h>
/* Implement in your own BSP. All calls are synchronous and bounded. */
uint32_t board_ms(void); /* monotonic 1 ms tick, runs during SPI and waits */
void board_delay_ms(uint32_t ms);
void board_power(int on); /* no-op if always on */
void board_start(void); /* restore GPIO, CS/DC/RST high, BUSY input, SPI mode 0 */
void board_park(void);  /* disable SPI, CS/DC/SCK/MOSI/RST low, BUSY analog */
void board_cs(int high);
void board_dc(int high);
void board_rst(int high);
int board_rst_level(void);
int board_busy_level(void); /* raw pin high=idle */
int board_spi_send(const uint8_t *p,unsigned n,uint32_t timeout_ms);
/* Return 0 only after FIFO empty AND final bit shifted. On error reset SPI
 * before returning; ensure command writes remain usable for emergency POF. */
