/* rxring: UART receive path between a circular DMA buffer and the main loop.
 *
 * The DMA writes received bytes into dma[] in circular mode and never stops.
 * The UART interrupt (half transfer, transfer complete or idle line) calls
 * rx_ring_on_event() with the current DMA write position. That call copies the
 * new bytes into a larger software FIFO. The main loop takes bytes out of the
 * FIFO with rx_ring_read() whenever it has time.
 *
 * One writer (the interrupt) and one reader (the main loop), so no locks.
 * Pure C, no HAL, so it can be tested on a PC.
 */
#ifndef RXRING_H
#define RXRING_H

#include <stdint.h>

#define RX_DMA_SIZE   256u   /* circular DMA buffer, bytes */
#define RX_FIFO_SIZE  1024u  /* software FIFO, bytes, must be a power of two */

typedef struct {
    uint8_t  dma[RX_DMA_SIZE];    /* written by the DMA only */
    uint32_t last;                /* dma[] index up to which bytes were copied, 0..RX_DMA_SIZE-1 */

    uint8_t  fifo[RX_FIFO_SIZE];
    volatile uint32_t head;       /* free running, written by the interrupt only */
    volatile uint32_t tail;       /* free running, written by the main loop only */

    /* statistics, written by the interrupt */
    volatile uint32_t events;     /* calls to rx_ring_on_event */
    volatile uint32_t bytes_in;   /* bytes taken out of dma[] */
    volatile uint32_t dropped;    /* bytes lost because the FIFO was full */
    volatile uint32_t bad_pos;    /* calls with a position outside the buffer */
    volatile uint32_t max_chunk;  /* most bytes copied in one event */
    volatile uint32_t max_fill;   /* highest FIFO fill seen */
} rx_ring_t;

/* Clear everything. Call before starting the DMA. */
void rx_ring_init(rx_ring_t *r);

/* The DMA was restarted from the start of dma[]. Keeps the FIFO and the statistics. */
void rx_ring_dma_restarted(rx_ring_t *r);

/* Interrupt side. pos is the DMA write position, 0..RX_DMA_SIZE, which is the
 * Size argument of HAL_UARTEx_RxEventCallback in circular mode.
 * Returns the number of new bytes. */
uint32_t rx_ring_on_event(rx_ring_t *r, uint32_t pos);

/* Main loop side. */
uint32_t rx_ring_count(const rx_ring_t *r);
uint32_t rx_ring_read(rx_ring_t *r, uint8_t *out, uint32_t max);

#endif
