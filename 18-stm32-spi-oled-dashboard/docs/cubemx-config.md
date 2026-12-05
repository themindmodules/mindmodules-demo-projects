# CubeMX settings

Board: NUCLEO-F411RE (STM32F411RET6). Create the project from the board selector, accept the default
peripheral initialisation, then change the items below. Keep SysTick as the HAL time base.

## Clocks

| Setting | Value |
|---|---|
| RCC, High Speed Clock (HSE) | BYPASS Clock Source (8 MHz from the ST-LINK) |
| PLL source | HSE |
| PLLM / PLLN / PLLP | 8 / 200 / 2 |
| SYSCLK | 100 MHz |
| AHB prescaler | 1 (HCLK 100 MHz) |
| APB1 prescaler | 2 (PCLK1 50 MHz) |
| APB2 prescaler | 1 (PCLK2 100 MHz, feeds SPI1 and ADC1) |

The internal HSI is fine for this project too, nothing here needs an accurate clock. If you use HSI,
pick PLL values that still give PCLK2 = 100 MHz or redo the SPI clock sum below.

## SPI1: the display

| Setting | Value |
|---|---|
| Mode | Transmit Only Master |
| Hardware NSS | Disable (CS is a normal GPIO) |
| Pins | PA5 = SPI1_SCK (D13), PA7 = SPI1_MOSI (D11) |
| Frame format | Motorola, 8 bits, MSB first |
| Prescaler | 16, so 100 MHz / 16 = 6.25 Mbit/s |
| CPOL / CPHA | Low / 1 Edge (SPI mode 0) |
| CRC | Disabled |
| DMA | SPI1_TX on DMA2 Stream 3 (channel 3), Memory to Peripheral, Normal, byte, memory increment on |
| NVIC | DMA2 stream3 global interrupt on, SPI1 global interrupt on |

The SSD1306 datasheet gives a 100 ns minimum clock period, which is 10 MHz. Prescaler 8 would give
12.5 MHz. Many modules still work there, but it is outside the datasheet, so this project stays at 6.25 MHz.

DMA mode must be **Normal**, not Circular. The driver relies on the HAL waiting for the SPI busy flag
before it calls the transfer complete callback, and the HAL only does that in normal mode
(see `architecture.md`, "When can DC change").

## GPIO

| Pin | Label | Mode | Initial level |
|---|---|---|---|
| PB6 (D10) | `OLED_CS` | Output push-pull, speed High | High |
| PA8 (D7) | `OLED_DC` | Output push-pull, speed High | Low |
| PA9 (D8) | `OLED_RES` | Output push-pull, speed Low | High |
| PC13 | `B1` | Input, no pull (the board has a pull-up) | |

The labels matter: CubeMX turns them into `OLED_CS_GPIO_Port`, `OLED_CS_Pin` and so on in `main.h`,
and `oled.c` uses those names. The board template already labels PC13 as `B1`.

## ADC1: die temperature and VREFINT

| Setting | Value |
|---|---|
| Channels | Temperature Sensor Channel and Vrefint Channel ticked |
| Clock prescaler | PCLK2 divided by 4 (25 MHz) |
| Resolution | 12 bits |
| Scan conversion mode | Enabled |
| Continuous conversion | Disabled |
| DMA continuous requests | Disabled |
| End of conversion selection | EOC flag at the end of all conversions |
| Number of conversions | 2 |
| Rank 1 | Channel Vrefint, sampling time 480 cycles |
| Rank 2 | Channel Temperature Sensor, sampling time 480 cycles |
| External trigger | Software |
| DMA | ADC1 on DMA2 Stream 0 (channel 0), Peripheral to Memory, Normal, half word |
| NVIC | DMA2 stream0 global interrupt on |

The temperature sensor needs at least 10 us of sampling time. 480 cycles at 25 MHz is 19.2 us.
The rank order is fixed in `app.c`: `adc_buf[0]` is VREFINT, `adc_buf[1]` is the temperature sensor.
On the F411 the sensor shares its input with VBAT. Leave VBAT monitoring off.

## USART2: report

Default from the board template: PA2 / PA3, 115200 8N1, connected to the ST-LINK virtual COM port.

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
  app_init(&hspi1, &hadc1, &huart2);
  /* USER CODE END 2 */

  while (1)
  {
    app_poll();
    /* USER CODE END WHILE */
```

`app.c` defines `HAL_SPI_TxCpltCallback` and `HAL_ADC_ConvCpltCallback`. If your project already has
either of these, call `oled_spi_done(hspi)` from yours and remove the copy in `app.c`.
