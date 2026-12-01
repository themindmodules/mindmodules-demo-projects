#ifndef APP_H
#define APP_H

#include "stm32f4xx_hal.h"

/* cap  : TIM5, PWM input mode on PA0 (period and high time, reciprocal method)
   cnt  : TIM2, external clock mode 2 from ETR on PA15 (edge counter)
   tick : TIM11, 10 Hz update interrupt (gate timing)
   gen  : TIM3, PWM on PA6 (built in test signal)
   uart : USART2, the ST-LINK virtual COM port */
void app_init(TIM_HandleTypeDef *cap, TIM_HandleTypeDef *cnt, TIM_HandleTypeDef *tick,
              TIM_HandleTypeDef *gen, UART_HandleTypeDef *uart);
void app_poll(void);

#endif
