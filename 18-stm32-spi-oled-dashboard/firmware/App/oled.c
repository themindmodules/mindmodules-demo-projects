/* SSD1306 driver: blocking init, then DMA flushes of only the changed spans.

   One flush is a chain of DMA transfers driven from the transfer complete callback:
     for each span:  DC low, 3 command bytes (page, column low, column high)
                     DC high, the span's data bytes straight out of `shown`
   CS stays low for the whole chain. `shown` is only written by gfx_plan, and gfx_plan only runs
   while no flush is active, so the DMA never reads a byte that is being changed. */
#include "oled.h"
#include <string.h>

#define CS_LOW()   HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_RESET)
#define CS_HIGH()  HAL_GPIO_WritePin(OLED_CS_GPIO_Port, OLED_CS_Pin, GPIO_PIN_SET)
#define DC_CMD()   HAL_GPIO_WritePin(OLED_DC_GPIO_Port, OLED_DC_Pin, GPIO_PIN_RESET)
#define DC_DATA()  HAL_GPIO_WritePin(OLED_DC_GPIO_Port, OLED_DC_Pin, GPIO_PIN_SET)
#define RES_LOW()  HAL_GPIO_WritePin(OLED_RES_GPIO_Port, OLED_RES_Pin, GPIO_PIN_RESET)
#define RES_HIGH() HAL_GPIO_WritePin(OLED_RES_GPIO_Port, OLED_RES_Pin, GPIO_PIN_SET)

enum { PH_IDLE = 0, PH_CMD, PH_DATA };

static SPI_HandleTypeDef *spi;
static gfx_fb_t shown;                 /* what the panel holds once the current flush is done */
static gfx_span_t spans[GFX_MAX_SPANS];
static uint8_t cmd[3];
static volatile uint32_t n_spans;
static volatile uint32_t idx;
static volatile uint8_t phase = PH_IDLE;
static uint32_t t_start;
static volatile bool need_full;
static oled_stats_t st;

/* Power on sequence from the SSD1306 datasheet for a 128 x 64 module with the internal charge pump. */
static const uint8_t init_seq[] = {
    0xAE,       /* display off */
    0xD5, 0x80, /* clock divide 1, oscillator default */
    0xA8, 0x3F, /* multiplex 64 */
    0xD3, 0x00, /* no display offset */
    0x40,       /* start line 0 */
    0x8D, 0x14, /* charge pump on */
    0x20, 0x02, /* page addressing mode */
    0xA1,       /* column 127 is SEG0 (mirror X) */
    0xC8,       /* scan COM63 to COM0 (mirror Y) */
    0xDA, 0x12, /* alternative COM pin layout, used by 64 row panels */
    0x81, 0xCF, /* contrast */
    0xD9, 0xF1, /* pre-charge 15 / 1 clocks, needed with the internal charge pump */
    0xDB, 0x40, /* VCOMH level */
    0xA4,       /* show RAM contents */
    0xA6,       /* normal, not inverted */
};

static void cmd_blocking(const uint8_t *c, uint16_t n)
{
    CS_LOW();
    DC_CMD();
    (void)HAL_SPI_Transmit(spi, (uint8_t *)c, n, 10u);
    CS_HIGH();
}

static void set_cursor_blocking(uint8_t page, uint8_t x)
{
    uint32_t col = (uint32_t)x + OLED_COL_OFFSET;
    uint8_t c[3] = { (uint8_t)(0xB0u | page), (uint8_t)(col & 0x0Fu), (uint8_t)(0x10u | (col >> 4)) };
    cmd_blocking(c, 3u);
}

static uint32_t cycles(void) { return DWT->CYCCNT; }

void oled_init(SPI_HandleTypeDef *hspi)
{
    spi = hspi;

    /* cycle counter for the flush timing */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    CS_HIGH();
    RES_HIGH();
    HAL_Delay(1u);
    RES_LOW(); /* datasheet: at least 3 us */
    HAL_Delay(1u);
    RES_HIGH();
    HAL_Delay(1u);

    cmd_blocking(init_seq, (uint16_t)sizeof init_seq);

    /* clear the panel RAM before switching on, so no random pixels flash up */
    gfx_clear(&shown);
    for (uint8_t p = 0; p < GFX_PAGES; p++) {
        set_cursor_blocking(p, 0u);
        CS_LOW();
        DC_DATA();
        (void)HAL_SPI_Transmit(spi, &shown.buf[(size_t)p * GFX_W], GFX_W, 10u);
        CS_HIGH();
    }

    const uint8_t on = 0xAF;
    cmd_blocking(&on, 1u);
    HAL_Delay(100u); /* datasheet: wait 100 ms after display on with the charge pump */
}

bool oled_busy(void) { return phase != PH_IDLE; }

static void finish(void)
{
    CS_HIGH();
    st.last_us = (cycles() - t_start) / (SystemCoreClock / 1000000u);
    phase = PH_IDLE;
}

static void fail(void)
{
    /* A transfer did not start. `shown` already claims the new bytes, so force a full resend. */
    CS_HIGH();
    phase = PH_IDLE;
    need_full = true;
    st.errors++;
    n_spans = 0u;
}

static void start_cmd(void)
{
    const gfx_span_t *s = &spans[idx];
    uint32_t col = (uint32_t)s->x0 + OLED_COL_OFFSET;
    cmd[0] = (uint8_t)(0xB0u | s->page);
    cmd[1] = (uint8_t)(col & 0x0Fu);
    cmd[2] = (uint8_t)(0x10u | (col >> 4));
    DC_CMD();
    phase = PH_CMD;
    if (HAL_SPI_Transmit_DMA(spi, cmd, 3u) != HAL_OK) {
        fail();
    }
}

static void start_data(void)
{
    const gfx_span_t *s = &spans[idx];
    DC_DATA();
    phase = PH_DATA;
    if (HAL_SPI_Transmit_DMA(spi, &shown.buf[(size_t)s->page * GFX_W + s->x0], s->len) != HAL_OK) {
        fail();
    }
}

uint32_t oled_flush(const gfx_fb_t *draw)
{
    if (phase != PH_IDLE) {
        return 0u;
    }
    if (need_full) {
        gfx_invalidate(&shown, draw);
        need_full = false;
    }
    size_t n = gfx_plan(draw, &shown, spans, GFX_MAX_SPANS);
    if (n == 0u) {
        return 0u;
    }
    n_spans = (uint32_t)n;
    idx = 0u;
    st.flushes++;
    st.last_spans = (uint32_t)n;
    st.last_bytes = gfx_plan_bytes(spans, n);
    st.bytes += st.last_bytes;
    t_start = cycles();
    CS_LOW();
    start_cmd();
    return (uint32_t)n;
}

void oled_spi_done(SPI_HandleTypeDef *hspi)
{
    /* In normal (not circular) DMA mode the HAL waits for the BSY flag to clear before it calls
       the complete callback, so the last bit has left the pin and DC can change safely here. */
    if (hspi != spi || phase == PH_IDLE) {
        return;
    }
    if (phase == PH_CMD) {
        start_data();
        return;
    }
    idx++;
    if (idx < n_spans) {
        start_cmd();
    } else {
        finish();
    }
}

void oled_full_refresh(void)
{
    need_full = true; /* applied at the start of the next flush */
}

bool oled_contrast(uint8_t level)
{
    if (phase != PH_IDLE) {
        return false;
    }
    uint8_t c[2] = { 0x81u, level };
    cmd_blocking(c, 2u);
    return true;
}

const oled_stats_t *oled_stats(void) { return &st; }
