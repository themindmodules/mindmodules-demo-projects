# CubeMX settings

Board: NUCLEO-F411RE (STM32F411RET6). Create the project from the board selector, accept the default
peripheral initialisation, then change the items below. Keep SysTick as the HAL time base.

## Clocks

A frequency meter is only as good as its clock, so this project uses the 8 MHz clock that the
ST-LINK part of the Nucleo feeds into the target (HSE bypass). It comes from a crystal. The internal
HSI oscillator is only good to about 1 percent, which is far too coarse here.

| Setting | Value |
|---|---|
| RCC, High Speed Clock (HSE) | BYPASS Clock Source |
| PLL source | HSE |
| PLLM / PLLN / PLLP | 8 / 200 / 2 |
| SYSCLK | 100 MHz |
| AHB prescaler | 1 (HCLK 100 MHz) |
| APB1 prescaler | 2 (PCLK1 50 MHz, timer clock x2 = 100 MHz for TIM2, TIM3, TIM5) |
| APB2 prescaler | 1 (PCLK2 100 MHz, timer clock 100 MHz for TIM11) |

All four timers run from 100 MHz. `TCLK_HZ` at the top of `app.c` must match.
Check in the board user manual (UM1724, the section on the HSE clock) that your board revision
has the ST-LINK clock output connected. If it does not, fit the 8 MHz crystal the manual describes.

## SYS

| Setting | Value |
|---|---|
| Debug | Serial Wire |

This frees PA15, which is a JTAG pin after reset.

## TIM5: period and high time (reciprocal method)

| Setting | Value |
|---|---|
| Combined channels | PWM Input on CH1 |
| Pin | PA0 = TIM5_CH1 (Arduino A0) |
| Prescaler | 0 |
| Counter mode | Up |
| Counter period (ARR) | 249999999 (2.5 s at 100 MHz) |
| auto-reload preload | Disable |
| Slave mode | Reset Mode, trigger TI1FP1 (CubeMX sets this for PWM input) |
| IC1 | Rising edge, Direct, prescaler 1, filter 0 |
| IC2 | Falling edge, Indirect, prescaler 1, filter 0 |
| GPIO pull | No pull (the input stage has its own pull-down) |
| NVIC | TIM5 global interrupt enabled, preemption priority 1 |

Every rising edge copies the counter into CCR1 and then resets it, so CCR1 is always the last
period in ticks. The falling edge copies the counter into CCR2, the high time. `app_init` sets the
URS bit so that only a real overflow at ARR sets the update flag.

## TIM2: edge counter (counting method)

| Setting | Value |
|---|---|
| Clock source | ETR2 |
| Pin | PA15 = TIM2_ETR (Morpho CN7 pin 17). CubeMX may pick PA0 or PA5 first: ctrl+click the pin and move it to PA15 |
| Prescaler | 0 |
| Counter period | 4294967295 (0xFFFFFFFF, TIM2 is 32 bit) |
| ETR polarity | Non inverted (counts rising edges) |
| ETR prescaler | No division |
| ETR filter | 0 |
| NVIC | off |

PA0 cannot feed both timers because a pin has only one alternate function at a time. That is
why the signal goes to two pins.

## TIM11: 10 Hz tick

| Setting | Value |
|---|---|
| Activated | yes |
| Prescaler | 9999 (100 MHz / 10000 = 10 kHz) |
| Counter period | 999 (10 kHz / 1000 = 10 Hz) |
| NVIC | TIM1 trigger and commutation interrupts and TIM11 global interrupt enabled, preemption priority 1 |

TIM5 and TIM11 must use the **same** preemption priority. Then neither can interrupt the other, and
the window state they share needs no locking.

## TIM3: test signal

| Setting | Value |
|---|---|
| Channel 1 | PWM Generation CH1, pin PA6 (Arduino D12) |
| Prescaler | 1 |
| Counter period | 49999 |
| Pulse | 25000 |
| auto-reload preload | Enable |
| NVIC | off |

These are only start values (1 kHz, 50 percent). The `gen` command sets PSC, ARR and CCR itself.

## USART2: serial port

| Setting | Value |
|---|---|
| Mode | Asynchronous, 115200 8N1 |
| Pins | PA2 TX, PA3 RX (wired to the ST-LINK virtual COM port) |
| NVIC | USART2 global interrupt enabled, preemption priority 2 |

## main.c

```c
/* USER CODE BEGIN Includes */
#include "app.h"
/* USER CODE END Includes */

/* USER CODE BEGIN 2 */
app_init(&htim5, &htim2, &htim11, &htim3, &huart2);
/* USER CODE END 2 */

while (1) {
  /* USER CODE BEGIN 3 */
  app_poll();
  /* USER CODE END 3 */
}
```

`app.c` defines `HAL_TIM_IC_CaptureCallback`, `HAL_TIM_PeriodElapsedCallback` and
`HAL_UART_RxCpltCallback`. Do not define them again in `main.c`.
