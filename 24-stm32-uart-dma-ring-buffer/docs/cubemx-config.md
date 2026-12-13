# CubeMX settings

Board: NUCLEO-F411RE (STM32F411RET6). Create the project from the board selector, accept the default
peripheral initialisation, then change the items below. Keep SysTick as the HAL time base.

You need STM32CubeF4 1.26.0 or newer. Older HAL versions do not have `HAL_UARTEx_ReceiveToIdle_DMA`
or `HAL_UARTEx_RxEventCallback`.

## Clocks

| Setting | Value |
|---|---|
| RCC, High Speed Clock (HSE) | BYPASS Clock Source (8 MHz from the ST-LINK) |
| PLL source | HSE |
| PLLM / PLLN / PLLP | 8 / 200 / 2 |
| SYSCLK | 100 MHz |
| AHB prescaler | 1 (HCLK 100 MHz) |
| APB1 prescaler | 2 (PCLK1 50 MHz, feeds USART2) |
| APB2 prescaler | 1 (PCLK2 100 MHz, feeds USART1) |

HSI also works. Its accuracy is about 1 percent at room temperature, which is inside what a UART
tolerates, but it uses up part of the error budget. HSE from the ST-LINK is the better choice.

## USART1: the frame link

| Setting | Value |
|---|---|
| Mode | Asynchronous |
| Pins | PA9 = USART1_TX (D8), PA10 = USART1_RX (D2) |
| Baud rate | 115200 |
| Word length | 8 bits, no parity, 1 stop bit |
| Hardware flow control | None |
| Oversampling | 16 samples |
| DMA | USART1_RX on DMA2 Stream 2 (channel 4), Peripheral to Memory, **Circular**, byte, memory increment on |
| DMA priority | High |
| NVIC | USART1 global interrupt on, DMA2 stream2 global interrupt on |
| GPIO, PA10 | Pull-up (keeps RX high when the adapter is unplugged) |

Both interrupts are needed. The idle line event comes from the USART interrupt, the half and full
transfer events come from the DMA interrupt. The HAL turns them into one callback,
`HAL_UARTEx_RxEventCallback`.

Do not add a DMA channel for USART1_TX. Replies are sent with the blocking `HAL_UART_Transmit`.
See `architecture.md` for why that is fine here and when to change it.

Baud rate error at PCLK2 = 100 MHz with 16x oversampling:

| Baud | USARTDIV | Real baud | Error |
|---|---|---|---|
| 115200 | 54.25 | 115207 | +0.01 % |
| 460800 | 13.5625 | 460829 | +0.01 % |
| 921600 | 6.8125 | 917431 | -0.45 % |

All three are well inside the roughly 2 percent a UART link can take between both ends.

## USART2: report

Default from the board template: PA2 / PA3, 115200 8N1, connected to the ST-LINK virtual COM port.
No DMA, no interrupt.

## GPIO

| Pin | Label | Mode |
|---|---|---|
| PA5 (D13) | `LD2` | Output push-pull, the green user LED. The board template already sets this. |

## SYS

| Setting | Value |
|---|---|
| Debug | Serial Wire |

## main.c

```c
/* USER CODE BEGIN Includes */
#include "app.h"
/* USER CODE END Includes */

  /* USER CODE BEGIN 2 */
  app_init(&huart1, &huart2);
  /* USER CODE END 2 */

  while (1)
  {
    app_poll();
    /* USER CODE END WHILE */
```

`app.c` defines `HAL_UARTEx_RxEventCallback` and `HAL_UART_ErrorCallback`. Both check the handle and
ignore every UART except the link. If your project already has either callback, merge them.

## Other STM32 families

- Same code on any F4 or L4 part with a free USART and a DMA channel for its RX. Change the pins and
  the DMA stream in CubeMX, nothing in the code.
- On an F7 or H7 with the data cache on, the DMA buffer must be in non-cached RAM, or the callback must
  invalidate the cache lines of `dma[]` before copying. The F411 has no data cache.
- On G0, G4, L4+ and H7 parts with a UART FIFO the same HAL call works. The FIFO is not needed.
