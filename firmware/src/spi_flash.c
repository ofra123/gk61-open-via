#include "wt59f164.h"
#include "spi_flash.h"

/* External SPI1 NOR Flash (U3):
 *   CS   = GPIOD2 (manual GPIO push-pull, active LOW)
 *   SCK  = GPIOD3 (SPI1 special function)
 *   MOSI = GPIOB3 (SPI1 special function)
 *   MISO = GPIOB4 (SPI1 special function)
 *   SPI1 = 0x0020_4800, CR1 = 0xA3, CR2 = 0x00C0_0000
 */

/* If the settings memory does not answer, give up on it instead of hanging:
 * reads then return 0xFF, so defaults are used and nothing is saved. */
#define SPI_SPINS    20000UL
#define SPI_READY_MS 1000UL
static bool g_spi_dead = false;

static bool spi_wait(uint32_t mask) {
    for (uint32_t i = 0; i < SPI_SPINS; i++) {
        if (SPI1->ISR & mask) return true;
    }
    g_spi_dead = true;
    return false;
}

static inline void cs_low(void)  { GPIOD->BR = (1UL << 2); }
static inline void cs_high(void) { GPIOD->BS = (1UL << 2); }

static void spi1_tx_byte(uint8_t tx) {
    if (g_spi_dead) return;
    SPI1->CR2 |= (1UL << 23);
    SPI1->TDR  = tx;
    (void)spi_wait(1UL << 16);
}

static uint8_t spi1_rx_byte(void) {
    if (g_spi_dead) return 0xFF;
    SPI1->CR2 |= (1UL << 22);
    SPI1->CR2 |= (1UL << 23);
    SPI1->TDR  = 0;
    if (!spi_wait(1UL << 16) || !spi_wait(1UL << 0)) return 0xFF;
    return (uint8_t)(SPI1->RDR & 0xFFUL);
}

void spi_flash_init(void) {
    /* CS = GPIOD2 push-pull HIGH */
    gpio_config_output_pp(GPIOD, 1UL << 2, true);
    delay_ms(1);

    /* Configure B3 (MOSI), B4 (MISO), D3 (SCK) as SPI1 special functions */
    GPIOB->ACT  &= ~((1UL << 3) | (1UL << 4));
    GPIOB->OEN  &= ~((1UL << 3) | (1UL << 4));
    GPIOB->OMOD &= ~((1UL << 3) | (1UL << 4));

    GPIOD->ACT  &= ~(1UL << 3);
    GPIOD->OEN  &= ~(1UL << 3);
    GPIOD->OMOD &= ~(1UL << 3);

    SPI1->CR1 = 0x000000A3UL;
    SPI1->CR2 = 0x00C00000UL;
}

void spi_flash_read_id(uint8_t id[3]) {
    cs_low();
    spi1_tx_byte(0x9F);
    for (uint8_t i = 0; i < 3; i++) id[i] = spi1_rx_byte();
    cs_high();
}

/* Let go of the memory's pins again (chip select held up weakly) */
void spi_flash_release(void) {
    uint32_t b = (1UL << 3) | (1UL << 4), d = (1UL << 2) | (1UL << 3);
    cs_high();
    gpio_config_input_pullup(GPIOB, b);
    gpio_config_input_pullup(GPIOD, d);
}

void spi_flash_read(uint32_t addr, uint8_t *buf, uint32_t len) {
    cs_low();
    spi1_tx_byte(0x03);
    spi1_tx_byte((uint8_t)((addr >> 16) & 0xFF));
    spi1_tx_byte((uint8_t)((addr >> 8)  & 0xFF));
    spi1_tx_byte((uint8_t)(addr & 0xFF));
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = spi1_rx_byte();
    }
    cs_high();
}

static void spi_flash_wait_ready(void) {
    uint8_t status;
    uint32_t start = timer_read_ms();
    do {
        if (g_spi_dead) return;
        if ((uint32_t)(timer_read_ms() - start) > SPI_READY_MS) {
            g_spi_dead = true;
            return;
        }
        cs_low();
        spi1_tx_byte(0x05); /* RDSR */
        status = spi1_rx_byte();
        cs_high();
        wdt_kick();
    } while (status & 0x01U);
}

static void spi_flash_write_enable(void) {
    cs_low();
    spi1_tx_byte(0x06); /* WREN */
    cs_high();
}

void spi_flash_erase_4k(uint32_t addr) {
    spi_flash_wait_ready();
    spi_flash_write_enable();
    cs_low();
    spi1_tx_byte(0x20); /* 4 KiB sector erase */
    spi1_tx_byte((uint8_t)((addr >> 16) & 0xFF));
    spi1_tx_byte((uint8_t)((addr >> 8)  & 0xFF));
    spi1_tx_byte((uint8_t)(addr & 0xFF));
    cs_high();
    spi_flash_wait_ready();
}

void spi_flash_program_page(uint32_t addr, const uint8_t *buf, uint32_t len) {
    if (len == 0 || len > 256) return;
    spi_flash_wait_ready();
    spi_flash_write_enable();
    cs_low();
    spi1_tx_byte(0x02); /* Page program */
    spi1_tx_byte((uint8_t)((addr >> 16) & 0xFF));
    spi1_tx_byte((uint8_t)((addr >> 8)  & 0xFF));
    spi1_tx_byte((uint8_t)(addr & 0xFF));
    for (uint32_t i = 0; i < len; i++) {
        spi1_tx_byte(buf[i]);
    }
    cs_high();
    spi_flash_wait_ready();
}
