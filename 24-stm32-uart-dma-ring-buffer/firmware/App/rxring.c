#include "rxring.h"
#include <string.h>

_Static_assert((RX_FIFO_SIZE & (RX_FIFO_SIZE - 1u)) == 0u, "RX_FIFO_SIZE must be a power of two");
_Static_assert(RX_DMA_SIZE >= 16u && (RX_DMA_SIZE % 2u) == 0u, "RX_DMA_SIZE must be even");

#define FIFO_MASK (RX_FIFO_SIZE - 1u)

/* Keeps the compiler from moving the data copy past the index update.
 * A Cortex-M4 has no data cache and does not reorder these stores, so a compiler
 * barrier is enough on one core. */
#if defined(__GNUC__)
#define RX_BARRIER() __asm__ volatile ("" ::: "memory")
#else
#define RX_BARRIER() do { } while (0)
#endif

void rx_ring_init(rx_ring_t *r)
{
    memset(r, 0, sizeof *r);
}

void rx_ring_dma_restarted(rx_ring_t *r)
{
    r->last = 0u;
}

static void fifo_push(rx_ring_t *r, const uint8_t *src, uint32_t n)
{
    uint32_t head = r->head;
    uint32_t used = head - r->tail;
    uint32_t space = RX_FIFO_SIZE - used;

    if (n > space) {
        r->dropped += n - space;   /* newest bytes are lost, the FIFO keeps its order */
        n = space;
    }
    for (uint32_t i = 0u; i < n; i++) {
        r->fifo[(head + i) & FIFO_MASK] = src[i];
    }
    RX_BARRIER();
    r->head = head + n;

    used += n;
    if (used > r->max_fill) {
        r->max_fill = used;
    }
}

uint32_t rx_ring_on_event(rx_ring_t *r, uint32_t pos)
{
    uint32_t last = r->last;
    uint32_t n;

    if (pos > RX_DMA_SIZE) {
        r->bad_pos++;
        return 0u;
    }
    r->events++;
    if (pos == last) {
        return 0u;                 /* an idle event right after half or full transfer */
    }

    if (pos > last) {
        n = pos - last;
        fifo_push(r, &r->dma[last], n);
    } else {
        /* the DMA wrapped: tail of the buffer, then the start */
        n = RX_DMA_SIZE - last;
        fifo_push(r, &r->dma[last], n);
        fifo_push(r, &r->dma[0], pos);
        n += pos;
    }

    r->last = (pos == RX_DMA_SIZE) ? 0u : pos;
    r->bytes_in += n;
    if (n > r->max_chunk) {
        r->max_chunk = n;
    }
    return n;
}

uint32_t rx_ring_count(const rx_ring_t *r)
{
    return r->head - r->tail;
}

uint32_t rx_ring_read(rx_ring_t *r, uint8_t *out, uint32_t max)
{
    uint32_t tail = r->tail;
    uint32_t n = r->head - tail;

    RX_BARRIER();
    if (n > max) {
        n = max;
    }
    for (uint32_t i = 0u; i < n; i++) {
        out[i] = r->fifo[(tail + i) & FIFO_MASK];
    }
    RX_BARRIER();
    r->tail = tail + n;
    return n;
}
