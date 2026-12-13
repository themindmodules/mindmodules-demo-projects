/* Expected results for rxring.c and frame.c. The numbers come from
 * tools/uart_model.py --vectors. Build on a PC with any C compiler:
 *
 *   cc -std=c11 -Wall -I../App test_rx.c ../App/rxring.c ../App/frame.c -o test_rx && ./test_rx
 *
 * check_build.sh only compiles this file for the MCU. It has not been run on a PC yet.
 */
#include <stdio.h>
#include <string.h>
#include "rxring.h"
#include "frame.h"

static int fails;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } } while (0)

static rx_ring_t ring;

static void fill_pattern(rx_ring_t *r)
{
    for (uint32_t i = 0u; i < RX_DMA_SIZE; i++) {
        r->dma[i] = (uint8_t)(i & 0xFFu);
    }
}

static void test_crc(void)
{
    const uint8_t check[] = "123456789";
    CHECK(crc16(check, 9u) == 0x29B1u);       /* CRC-16/CCITT-FALSE check value */
}

static void test_encode(void)
{
    uint8_t out[FRAME_MAX_SIZE];
    const uint8_t ping[] = { 0xA5, 0x5A, 0x00, 0x01, 0x0D, 0x2E };
    const uint8_t led[]  = { 0xA5, 0x5A, 0x01, 0x03, 0x01, 0xBE, 0xDE };
    const uint8_t echo[] = { 0xA5, 0x5A, 0x02, 0x02, 0x68, 0x69, 0x78, 0xC4 };
    const uint8_t on = 1u;
    uint8_t big[FRAME_MAX_PAYLOAD + 1u];

    CHECK(frame_encode(0x01u, NULL, 0u, out, sizeof out) == sizeof ping);
    CHECK(memcmp(out, ping, sizeof ping) == 0);
    CHECK(frame_encode(0x03u, &on, 1u, out, sizeof out) == sizeof led);
    CHECK(memcmp(out, led, sizeof led) == 0);
    CHECK(frame_encode(0x02u, (const uint8_t *)"hi", 2u, out, sizeof out) == sizeof echo);
    CHECK(memcmp(out, echo, sizeof echo) == 0);
    memset(big, 0, sizeof big);
    CHECK(frame_encode(0x02u, big, (uint8_t)sizeof big, out, sizeof out) == 0u);   /* too long */
    CHECK(frame_encode(0x01u, NULL, 0u, out, 5u) == 0u);                           /* no room */
}

static void test_parser(void)
{
    /* noise, a good ECHO, a frame with a bad CRC, A5 A5 5A start, a bad LEN, a good PING */
    const uint8_t stream[] = {
        0x00, 0x13, 0xA5, 0x77,
        0xA5, 0x5A, 0x02, 0x02, 0x68, 0x69, 0x78, 0xC4,
        0xA5, 0x5A, 0x02, 0x02, 0x68, 0x69, 0x78, 0xC5,
        0xA5, 0xA5, 0x5A, 0x00, 0x01, 0x0D, 0x2E,
        0xA5, 0x5A, 0x41,
        0xA5, 0x5A, 0x00, 0x01, 0x0D, 0x2E
    };
    frame_parser_t p;
    frame_t f;
    int got = 0;
    uint8_t cmds[4];

    frame_parser_init(&p);
    for (size_t i = 0u; i < sizeof stream; i++) {
        if (frame_parser_feed(&p, stream[i], &f) != 0 && got < 4) {
            cmds[got] = f.cmd;
            got++;
        }
    }
    CHECK(got == 3);
    CHECK(cmds[0] == 0x02u && cmds[1] == 0x01u && cmds[2] == 0x01u);
    CHECK(p.ok == 3u);
    CHECK(p.crc_err == 1u);
    CHECK(p.len_err == 1u);
    CHECK(p.skipped == 5u);      /* 00, 13, (A5 77) as 2, the first A5 of A5 A5 5A */
    CHECK(frame_parser_busy(&p) == 0);

    /* abort in the middle of a frame */
    (void)frame_parser_feed(&p, 0xA5u, &f);
    (void)frame_parser_feed(&p, 0x5Au, &f);
    (void)frame_parser_feed(&p, 0x10u, &f);
    CHECK(frame_parser_busy(&p) == 1);
    CHECK(frame_parser_abort(&p) == 1);
    CHECK(frame_parser_abort(&p) == 0);
    CHECK(p.aborted == 1u);
}

static void test_ring(void)
{
    uint8_t out[300];
    uint32_t n;

    /* events at 100, half (128), full (256), idle at 40, idle again at 40 */
    rx_ring_init(&ring);
    fill_pattern(&ring);
    CHECK(rx_ring_on_event(&ring, 100u) == 100u);
    CHECK(rx_ring_on_event(&ring, 128u) == 28u);
    CHECK(rx_ring_on_event(&ring, 256u) == 128u);
    CHECK(rx_ring_on_event(&ring, 40u) == 40u);
    CHECK(rx_ring_on_event(&ring, 40u) == 0u);
    CHECK(rx_ring_count(&ring) == 296u);
    n = rx_ring_read(&ring, out, sizeof out);
    CHECK(n == 296u);
    CHECK(out[0] == 0u && out[255] == 255u && out[256] == 0u && out[295] == 39u);
    CHECK(ring.max_chunk == 128u);

    /* wrap without a full transfer event: last 200, next event at 30 */
    rx_ring_init(&ring);
    fill_pattern(&ring);
    (void)rx_ring_on_event(&ring, 200u);
    (void)rx_ring_read(&ring, out, 200u);
    CHECK(rx_ring_on_event(&ring, 30u) == 86u);
    n = rx_ring_read(&ring, out, 100u);
    CHECK(n == 86u && out[0] == 200u && out[85] == 29u);

    /* bad position is ignored */
    CHECK(rx_ring_on_event(&ring, RX_DMA_SIZE + 1u) == 0u);
    CHECK(ring.bad_pos == 1u);

    /* FIFO full: 4 x 256 fills it, the fifth buffer is dropped */
    rx_ring_init(&ring);
    fill_pattern(&ring);
    for (int i = 0; i < 5; i++) {
        (void)rx_ring_on_event(&ring, 128u);
        (void)rx_ring_on_event(&ring, 256u);
    }
    CHECK(rx_ring_count(&ring) == RX_FIFO_SIZE);
    CHECK(ring.dropped == 256u);
    CHECK(ring.max_fill == RX_FIFO_SIZE);
}

int main(void)
{
    test_crc();
    test_encode();
    test_parser();
    test_ring();
    printf("%s (%d failures)\n", fails ? "FAILED" : "all tests passed", fails);
    return fails ? 1 : 0;
}
