/* JD7601 port for a synchronous SPI BSP. No vendor SDK or pin assumptions. */
#include "e6_port.h"
#include "board.h"
#ifndef E6_BOARD_SPI_MHZ
#error Define E6_BOARD_SPI_MHZ to match the actual board_start clock
#endif
#if E6_BOARD_SPI_MHZ < 1 || E6_BOARD_SPI_MHZ > 8
#error Use the validated project speed range
#endif
uint32_t e6_ms(void) {return board_ms();}
void e6_delay(uint32_t ms) {board_delay_ms(ms);}
void e6_reset(int high) {board_rst(high);}
uint16_t e6_pins(void)
{
    return (board_busy_level()?4u:0u) | (board_rst_level()?2u:0u);
}
void e6_start(uint32_t *mhz,uint32_t *dma)
{
    board_power(1);
    board_delay_ms(10);
    board_start();
    *mhz=E6_BOARD_SPI_MHZ;
    *dma=0;
}
uint16_t e6_park(int fault)
{
    (void)fault;
    board_rst(0);
    uint16_t snapshot=e6_pins();
    board_park();
    board_delay_ms(1);
    board_power(0);
    return snapshot;
}
screen_status_t e6_write(int data,const uint8_t *p,unsigned n)
{
    board_dc(data);
    board_cs(0);
    int rc=board_spi_send(p,n,n>1?100u:5u);
    board_cs(1);
    return rc==0?SCREEN_OK:SCREEN_SPI_TIMEOUT;
}
