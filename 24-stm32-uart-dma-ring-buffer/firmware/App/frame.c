#include "frame.h"
#include <string.h>

uint16_t crc16_update(uint16_t crc, uint8_t b)
{
    crc = (uint16_t)(crc ^ (uint16_t)((uint16_t)b << 8));
    for (int i = 0; i < 8; i++) {
        if ((crc & 0x8000u) != 0u) {
            crc = (uint16_t)((uint16_t)(crc << 1) ^ 0x1021u);
        } else {
            crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint16_t crc16(const uint8_t *data, size_t n)
{
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0u; i < n; i++) {
        crc = crc16_update(crc, data[i]);
    }
    return crc;
}

void frame_parser_init(frame_parser_t *p)
{
    memset(p, 0, sizeof *p);
    p->state = FP_SYNC0;
}

int frame_parser_busy(const frame_parser_t *p)
{
    return p->state != FP_SYNC0;
}

int frame_parser_abort(frame_parser_t *p)
{
    if (p->state == FP_SYNC0) {
        return 0;
    }
    p->aborted++;
    p->state = FP_SYNC0;
    return 1;
}

int frame_parser_feed(frame_parser_t *p, uint8_t b, frame_t *out)
{
    switch (p->state) {
    case FP_SYNC0:
        if (b == FRAME_SYNC0) {
            p->state = FP_SYNC1;
        } else {
            p->skipped++;
        }
        return 0;

    case FP_SYNC1:
        if (b == FRAME_SYNC1) {
            p->state = FP_LEN;
        } else if (b == FRAME_SYNC0) {
            p->skipped++;          /* A5 A5 5A: the second A5 may be the real start */
        } else {
            p->skipped += 2u;
            p->state = FP_SYNC0;
        }
        return 0;

    case FP_LEN:
        if (b > FRAME_MAX_PAYLOAD) {
            p->len_err++;
            p->state = FP_SYNC0;
            return 0;
        }
        p->len = b;
        p->crc = crc16_update(0xFFFFu, b);
        p->state = FP_CMD;
        return 0;

    case FP_CMD:
        p->cmd = b;
        p->crc = crc16_update(p->crc, b);
        p->idx = 0u;
        p->state = (p->len > 0u) ? FP_DATA : FP_CRC_HI;
        return 0;

    case FP_DATA:
        p->buf[p->idx] = b;
        p->idx++;
        p->crc = crc16_update(p->crc, b);
        if (p->idx >= p->len) {
            p->state = FP_CRC_HI;
        }
        return 0;

    case FP_CRC_HI:
        p->crc_hi = b;
        p->state = FP_CRC_LO;
        return 0;

    case FP_CRC_LO: {
        uint16_t rx = (uint16_t)(((uint16_t)p->crc_hi << 8) | b);
        p->state = FP_SYNC0;
        if (rx != p->crc) {
            p->crc_err++;
            return 0;
        }
        out->cmd = p->cmd;
        out->len = p->len;
        memcpy(out->payload, p->buf, p->len);
        p->ok++;
        return 1;
    }

    default:
        p->state = FP_SYNC0;
        return 0;
    }
}

size_t frame_encode(uint8_t cmd, const uint8_t *payload, uint8_t len, uint8_t *out, size_t cap)
{
    size_t size = (size_t)len + FRAME_OVERHEAD;
    uint16_t crc;

    if (len > FRAME_MAX_PAYLOAD || cap < size) {
        return 0u;
    }
    out[0] = FRAME_SYNC0;
    out[1] = FRAME_SYNC1;
    out[2] = len;
    out[3] = cmd;
    if (len > 0u) {
        memcpy(&out[4], payload, len);
    }
    crc = crc16(&out[2], (size_t)len + 2u);
    out[4u + len] = (uint8_t)(crc >> 8);
    out[5u + len] = (uint8_t)(crc & 0xFFu);
    return size;
}
