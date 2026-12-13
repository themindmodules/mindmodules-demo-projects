#ifndef APP_H
#define APP_H

#include "main.h"

/* link: USART1, the frame link (RX on circular DMA with idle line events).
 * log:  USART2, the ST-LINK virtual COM port, for the banner and the CSV report. */
void app_init(UART_HandleTypeDef *link, UART_HandleTypeDef *log);

/* Call as often as possible from the main loop. Never blocks for long. */
void app_poll(void);

/* Command bytes. Replies use the same value with bit 7 set. */
#define CMD_PING   0x01u
#define CMD_ECHO   0x02u
#define CMD_LED    0x03u
#define CMD_STATS  0x04u
#define CMD_NAK    0xFFu

#endif
