/* SSD1306 128 x 64 over 4 wire SPI with DMA partial updates. */
#ifndef OLED_H
#define OLED_H
#include "gfx.h"
#include "main.h"
#include <stdbool.h>
#include <stdint.h>

/* Some 1.3 inch modules use an SH1106, which has 132 columns with the glass on 2..129.
   Set this to 2 for those and use the same code. */
#ifndef OLED_COL_OFFSET
#define OLED_COL_OFFSET 0u
#endif

typedef struct {
    uint32_t flushes;
    uint32_t bytes;       /* total bytes sent since start */
    uint32_t last_bytes;
    uint32_t last_spans;
    uint32_t last_us;     /* start of flush to last DMA complete */
    uint32_t errors;      /* DMA starts that failed; each one forces a full resend */
} oled_stats_t;

/* Reset and configure the panel (blocking, about 110 ms), then clear it. */
void oled_init(SPI_HandleTypeDef *hspi);

/* true while a flush is still on the wire */
bool oled_busy(void);

/* Start sending whatever changed in `draw` since the last flush.
   Returns the number of spans started, 0 if nothing changed or a flush is still running. */
uint32_t oled_flush(const gfx_fb_t *draw);

/* resend the whole frame on the next flush */
void oled_full_refresh(void);

/* false if a flush is running; try again later */
bool oled_contrast(uint8_t level);
const oled_stats_t *oled_stats(void);

/* call from HAL_SPI_TxCpltCallback */
void oled_spi_done(SPI_HandleTypeDef *hspi);

#endif
