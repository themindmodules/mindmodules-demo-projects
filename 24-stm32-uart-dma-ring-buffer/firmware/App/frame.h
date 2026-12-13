/* frame: a small binary frame format, its CRC and a byte by byte parser.
 *
 *   A5 5A  LEN  CMD  payload (LEN bytes)  CRC_HI CRC_LO
 *
 * LEN is 0..FRAME_MAX_PAYLOAD. The CRC is CRC-16/CCITT-FALSE (poly 0x1021,
 * init 0xFFFF, no reflection) over LEN, CMD and the payload, sent high byte first.
 * Pure C, no HAL.
 */
#ifndef FRAME_H
#define FRAME_H

#include <stddef.h>
#include <stdint.h>

#define FRAME_SYNC0        0xA5u
#define FRAME_SYNC1        0x5Au
#define FRAME_MAX_PAYLOAD  64u
#define FRAME_OVERHEAD     6u
#define FRAME_MAX_SIZE     (FRAME_MAX_PAYLOAD + FRAME_OVERHEAD)

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t payload[FRAME_MAX_PAYLOAD];
} frame_t;

typedef enum {
    FP_SYNC0 = 0,
    FP_SYNC1,
    FP_LEN,
    FP_CMD,
    FP_DATA,
    FP_CRC_HI,
    FP_CRC_LO
} fp_state_t;

typedef struct {
    fp_state_t state;
    uint8_t  len;
    uint8_t  cmd;
    uint8_t  idx;
    uint8_t  crc_hi;
    uint16_t crc;
    uint8_t  buf[FRAME_MAX_PAYLOAD];

    uint32_t ok;        /* good frames */
    uint32_t crc_err;   /* complete frames with a wrong CRC */
    uint32_t len_err;   /* LEN above FRAME_MAX_PAYLOAD */
    uint32_t aborted;   /* partial frames dropped by frame_parser_abort */
    uint32_t skipped;   /* bytes thrown away while looking for A5 5A */
} frame_parser_t;

uint16_t crc16_update(uint16_t crc, uint8_t b);
uint16_t crc16(const uint8_t *data, size_t n);

void frame_parser_init(frame_parser_t *p);

/* Feed one byte. Returns 1 and fills *out when a frame with a good CRC is complete. */
int frame_parser_feed(frame_parser_t *p, uint8_t b, frame_t *out);

/* 1 while the parser is inside a frame. */
int frame_parser_busy(const frame_parser_t *p);

/* Drop a partial frame (the line went quiet in the middle of it). Returns 1 if one was dropped. */
int frame_parser_abort(frame_parser_t *p);

/* Build a frame into out. Returns its size, or 0 if len is too long or cap too small. */
size_t frame_encode(uint8_t cmd, const uint8_t *payload, uint8_t len, uint8_t *out, size_t cap);

#endif
