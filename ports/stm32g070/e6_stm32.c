/* Adapted from OSPTEK 4927d91, CC BY 4.0. See JD7601.md.
 * STM32G070, blocking, single caller, requires running HAL tick. */
#include "main.h"
#include "stm32g0xx_ll_dmamux.h"
#include "screen_driver.h"
#include <string.h>

#define CS(v) HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, (v))
#define DC(v) HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, (v))
#define RST(v) HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, (v))
#include "e6_port.h"
static uint32_t selected_mhz,dma_enabled;
extern volatile uint32_t epd_spi_mhz,epd_use_dma;
uint32_t e6_ms(void){return HAL_GetTick();}
void e6_delay(uint32_t ms){HAL_Delay(ms);}
void e6_reset(int high){RST(high ? GPIO_PIN_SET : GPIO_PIN_RESET);}
uint16_t e6_pins(void){return GPIOB->IDR;}
uint16_t e6_park(int fault)
{
    if (fault) RST(GPIO_PIN_RESET);
    SPI1->CR1 &= ~SPI_CR1_SPE;
    /* Preload output latches before switching AF pins to GPIO. */
    GPIO_InitTypeDef g = {.Mode=GPIO_MODE_OUTPUT_PP, .Pull=GPIO_NOPULL,
                          .Speed=GPIO_SPEED_FREQ_LOW, .Pin=GPIO_PIN_5 | GPIO_PIN_7};
    HAL_GPIO_WritePin(GPIOA, g.Pin, GPIO_PIN_RESET);
    HAL_GPIO_Init(GPIOA, &g);
    DC(GPIO_PIN_RESET);
    RST(!fault && EPD_SLEEP_RST_HIGH ? GPIO_PIN_SET : GPIO_PIN_RESET);
    uint16_t snapshot = GPIOB->IDR;
    CS(GPIO_PIN_RESET);
    g.Pin = GPIO_PIN_2;
    g.Mode = GPIO_MODE_ANALOG;
    HAL_GPIO_Init(GPIOB, &g);

    if (fault || !EPD_SLEEP_RST_HIGH) {
        HAL_Delay(1);
        VDD_EN(0);
    }
    return snapshot;
}
static void spi_config(void)
{
    /* Mode 0. Only allow 2/4/8 MHz from 64 MHz PCLK. */
    uint32_t div = selected_mhz == 8 ? SPI_CR1_BR_1 :
                   selected_mhz == 4 ? (SPI_CR1_BR_1 | SPI_CR1_BR_0) : SPI_CR1_BR_2;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | div |
                 SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE;
    SPI1->CR2 = SPI_CR2_DS_2 | SPI_CR2_DS_1 | SPI_CR2_DS_0;
    SPI1->CR1 |= SPI_CR1_SPE;
}

static void bus_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    VDD_EN(1);
    HAL_Delay(10);
    __HAL_RCC_SPI1_CLK_ENABLE();
    __HAL_RCC_SPI1_FORCE_RESET();
    __HAL_RCC_SPI1_RELEASE_RESET();
    CS(GPIO_PIN_SET);
    RST(GPIO_PIN_SET);
    DC(GPIO_PIN_SET);
    GPIO_InitTypeDef g = {.Mode=GPIO_MODE_OUTPUT_PP, .Speed=GPIO_SPEED_FREQ_HIGH,
                          .Pull=GPIO_NOPULL, .Pin=GPIO_PIN_4};
    HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    HAL_GPIO_Init(GPIOB, &g);
    g.Pin = GPIO_PIN_2;
    g.Mode = GPIO_MODE_INPUT;
    HAL_GPIO_Init(GPIOB, &g);
    g.Pin = GPIO_PIN_5 | GPIO_PIN_7;
    g.Mode = GPIO_MODE_AF_PP;
    g.Alternate = GPIO_AF0_SPI1;
    HAL_GPIO_Init(GPIOA, &g);
    uint32_t mhz = epd_spi_mhz;
    selected_mhz = (mhz == 8 || mhz == 4) ? mhz : 2;
    spi_config();
    dma_enabled = (epd_use_dma == 1U);
    if (dma_enabled) {
        __HAL_RCC_DMA1_CLK_ENABLE();
        DMAMUX1_Channel0->CCR = LL_DMAMUX_REQ_SPI1_TX;
    }
}

/* RM0454 SPI master, transmit only. Do not infer wire completion from TC. */
static int tx_drained(void)
{
    uint32_t start = HAL_GetTick();
    while (!(SPI1->SR & SPI_SR_TXE) || (SPI1->SR & (SPI_SR_FTLVL | SPI_SR_BSY)))
        if (HAL_GetTick() - start >= 100U) return 0;
    return 1;
}

static int dma_block(const uint8_t *p, unsigned n)
{
    /* Entered only after the preceding CPU transaction has drained. */
    DMA1_Channel1->CCR = DMA_CCR_DIR | DMA_CCR_MINC; /* both widths 8 bit */
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMA1_Channel1->CPAR = (uint32_t)&SPI1->DR;
    DMA1_Channel1->CMAR = (uint32_t)p;
    DMA1_Channel1->CNDTR = n;
    __DMB();
    DMA1_Channel1->CCR |= DMA_CCR_EN;
    SPI1->CR2 |= SPI_CR2_TXDMAEN;
    SPI1->CR1 |= SPI_CR1_SPE;
    uint32_t start = HAL_GetTick();
    uint32_t flags;
    do {
        flags = DMA1->ISR & 15U;
        if (flags & (DMA_ISR_TEIF1 | DMA_ISR_TCIF1)) break;
    } while (HAL_GetTick() - start < 100U);

    /* Keep the first failing observation even if a late transfer completes. */
    uint32_t left = DMA1_Channel1->CNDTR;
    DMA1_Channel1->CCR &= ~DMA_CCR_EN;
    uint32_t stop = HAL_GetTick();
    while (DMA1_Channel1->CCR & DMA_CCR_EN)
        if (HAL_GetTick() - stop >= 2U) break;
    __DMB();
    int stopped = !(DMA1_Channel1->CCR & DMA_CCR_EN);
    e6_dma_snapshot(flags,left);
    int drained = stopped && tx_drained();
    if (drained) {
        SPI1->CR1 &= ~SPI_CR1_SPE;
        SPI1->CR2 &= ~SPI_CR2_TXDMAEN;
    } else {
        /* A stuck shifter cannot be closed normally. Hold SPI reset until abort. */
        __HAL_RCC_SPI1_FORCE_RESET();
    }
    DMA1->IFCR = DMA_IFCR_CGIF1;
    if (!drained || left || (flags & DMA_ISR_TEIF1) || !(flags & DMA_ISR_TCIF1))
        return 0;
    return 1;
}

screen_status_t e6_write(int data, const uint8_t *p, unsigned n)
{
    int use_dma = dma_enabled && n > 1U;
    if (use_dma) SPI1->CR1 &= ~SPI_CR1_SPE;
    DC(data);
    CS(GPIO_PIN_RESET);
    if (use_dma) {
        if (!dma_block(p,n)) goto abort_spi;
    } else {
        uint32_t start = HAL_GetTick();
        while (n--) {
            while (!(SPI1->SR & SPI_SR_TXE))
                if (HAL_GetTick() - start >= 100U) goto abort_spi;
            *(__IO uint8_t *)&SPI1->DR = *p++;
        }
        if (!tx_drained()) goto abort_spi;
    }
    CS(GPIO_PIN_SET);
    if (use_dma) SPI1->CR1 |= SPI_CR1_SPE;
    return SCREEN_OK;
abort_spi:
    __HAL_RCC_SPI1_FORCE_RESET();
    CS(GPIO_PIN_SET);
    __HAL_RCC_SPI1_RELEASE_RESET();
    spi_config(); /* command path may still need an emergency POF */
    return SCREEN_SPI_TIMEOUT;
}


void e6_start(uint32_t *mhz,uint32_t *dma)
{
    bus_init();
    *mhz=selected_mhz;
    *dma=dma_enabled;
}
