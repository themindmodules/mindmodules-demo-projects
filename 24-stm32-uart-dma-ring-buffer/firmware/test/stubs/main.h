/* Stub of the CubeMX main.h: the pin labels set in docs/cubemx-config.md. Compile check only. */
#ifndef MAIN_H
#define MAIN_H
#include "stm32f4xx_hal.h"

extern GPIO_TypeDef *const GPIOA_stub;

#define LD2_GPIO_Port  GPIOA_stub
#define LD2_Pin        ((uint16_t)0x0020u) /* PA5, green LED on the Nucleo */

#endif
