/* HAL glue: starts the circular DMA reception, handles the UART callbacks,
 * runs the frame parser in the main loop, answers commands and prints a
 * CSV report once a second. */
#include "app.h"
#include "rxring.h"
#include "frame.h"
#include <stdio.h>
#include <string.h>

#define GAP_MS     5u      /* a partial frame is dropped after this long with no new byte */
#define REPORT_MS  1000u
#define TX_TIMEOUT 20u     /* ms, blocking reply on USART1 */

static UART_HandleTypeDef *s_link;
static UART_HandleTypeDef *s_log;

static rx_ring_t      s_rx;
static frame_parser_t s_parser;
static frame_t        s_frame;

static volatile uint8_t  s_need_restart;
static volatile uint32_t s_uart_errors;
static uint32_t s_restarts;
static uint32_t s_seen_pos;
static uint32_t s_activity_ms;
static uint32_t s_next_report_ms;
static uint8_t  s_led;

/* DMA write position from the stream counter, 0..RX_DMA_SIZE. */
static uint32_t dma_pos(void)
{
    return RX_DMA_SIZE - (uint32_t)__HAL_DMA_GET_COUNTER(s_link->hdmarx);
}

static void start_rx(void)
{
    rx_ring_dma_restarted(&s_rx);
    s_seen_pos = 0u;
    if (HAL_UARTEx_ReceiveToIdle_DMA(s_link, s_rx.dma, (uint16_t)RX_DMA_SIZE) != HAL_OK) {
        s_need_restart = 1u;       /* try again on the next poll */
    }
}

static void log_text(const char *s)
{
    (void)HAL_UART_Transmit(s_log, (uint8_t *)s, (uint16_t)strlen(s), 100u);
}

static void put_u32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)(v >> 24);
}

static void send_reply(uint8_t cmd, const uint8_t *payload, uint8_t len)
{
    uint8_t buf[FRAME_MAX_SIZE];
    size_t n = frame_encode(cmd, payload, len, buf, sizeof buf);
    if (n > 0u) {
        (void)HAL_UART_Transmit(s_link, buf, (uint16_t)n, TX_TIMEOUT);
    }
}

static void handle_frame(const frame_t *f)
{
    uint8_t out[FRAME_MAX_PAYLOAD];
    uint8_t reply = (uint8_t)(f->cmd | 0x80u);

    switch (f->cmd) {
    case CMD_PING:
        send_reply(reply, NULL, 0u);
        break;

    case CMD_ECHO:
        send_reply(reply, f->payload, f->len);
        break;

    case CMD_LED:
        if (f->len >= 1u) {
            s_led = (f->payload[0] != 0u) ? 1u : 0u;
            HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, s_led ? GPIO_PIN_SET : GPIO_PIN_RESET);
        }
        out[0] = s_led;
        send_reply(reply, out, 1u);
        break;

    case CMD_STATS:
        put_u32le(&out[0],  s_rx.bytes_in);
        put_u32le(&out[4],  s_rx.events);
        put_u32le(&out[8],  s_parser.ok);
        put_u32le(&out[12], s_parser.crc_err);
        put_u32le(&out[16], s_parser.len_err);
        put_u32le(&out[20], s_parser.aborted);
        put_u32le(&out[24], s_rx.dropped);
        put_u32le(&out[28], s_uart_errors);
        send_reply(reply, out, 32u);
        break;

    default:
        out[0] = f->cmd;
        send_reply(CMD_NAK, out, 1u);
        break;
    }
}

static void report(uint32_t now)
{
    char line[160];
    int n = snprintf(line, sizeof line,
                     "%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\r\n",
                     (unsigned long)(now / 1000u),
                     (unsigned long)s_rx.bytes_in,
                     (unsigned long)s_rx.events,
                     (unsigned long)s_parser.ok,
                     (unsigned long)s_parser.crc_err,
                     (unsigned long)s_parser.len_err,
                     (unsigned long)s_parser.aborted,
                     (unsigned long)s_parser.skipped,
                     (unsigned long)s_rx.dropped,
                     (unsigned long)s_uart_errors,
                     (unsigned long)s_rx.max_chunk,
                     (unsigned long)s_rx.max_fill);
    if (n > 0) {
        log_text(line);
    }
}

void app_init(UART_HandleTypeDef *link, UART_HandleTypeDef *log)
{
    s_link = link;
    s_log = log;
    rx_ring_init(&s_rx);
    frame_parser_init(&s_parser);
    s_need_restart = 0u;
    s_uart_errors = 0u;
    s_restarts = 0u;
    s_led = 0u;

    log_text("\r\nuart-dma-ring: USART1 115200 8N1, frames A5 5A LEN CMD DATA CRC16\r\n");
    log_text("t_s,bytes,events,frames,crc_err,len_err,aborted,skipped,dropped,uart_err,max_chunk,max_fill\r\n");

    start_rx();
    s_activity_ms = HAL_GetTick();
    s_next_report_ms = s_activity_ms + REPORT_MS;
}

void app_poll(void)
{
    uint8_t chunk[64];
    uint32_t n;
    uint32_t got = 0u;
    uint32_t now = HAL_GetTick();
    uint32_t pos;

    /* 1. A UART error stopped the reception. Keep what arrived before it, then start again. */
    if (s_need_restart != 0u) {
        s_need_restart = 0u;
        (void)rx_ring_on_event(&s_rx, dma_pos());
        s_restarts++;
        start_rx();
    }

    /* 2. Drain the FIFO into the parser. */
    while ((n = rx_ring_read(&s_rx, chunk, (uint32_t)sizeof chunk)) > 0u) {
        got += n;
        for (uint32_t i = 0u; i < n; i++) {
            if (frame_parser_feed(&s_parser, chunk[i], &s_frame) != 0) {
                handle_frame(&s_frame);
            }
        }
    }

    /* 3. Gap timeout. New bytes from the FIFO, or a moved DMA counter (a byte that no
     *    interrupt has reported yet), both count as activity. The counter alone is not
     *    enough: after a long blocking reply it can come back to the same value one or
     *    more whole buffers later. A whole buffer always passes the half and full
     *    transfer interrupts, so in that case the FIFO had bytes. */
    now = HAL_GetTick();
    pos = dma_pos();
    if (got > 0u || pos != s_seen_pos) {
        s_seen_pos = pos;
        s_activity_ms = now;
    } else if (frame_parser_busy(&s_parser) != 0 && rx_ring_count(&s_rx) == 0u &&
               (now - s_activity_ms) > GAP_MS) {
        (void)frame_parser_abort(&s_parser);
    }

    /* 4. Once a second, the CSV report on the ST-LINK port. */
    if ((int32_t)(now - s_next_report_ms) >= 0) {
        s_next_report_ms += REPORT_MS;
        report(now);
    }
}

/* ---- HAL callbacks (weak in the HAL, defined here) ---- */

/* Called on half transfer, transfer complete and idle line.
 * In circular mode size is the DMA write position in the buffer. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
    if (huart != s_link) {
        return;
    }
    (void)rx_ring_on_event(&s_rx, size);
}

/* In DMA mode the HAL stops the reception on any UART error (overrun, framing,
 * noise, parity) before it calls this. The restart happens in app_poll. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != s_link) {
        return;
    }
    s_uart_errors++;
    s_need_restart = 1u;
}
