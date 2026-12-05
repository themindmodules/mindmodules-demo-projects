/* Stub of the CubeMX main.h: the pin labels set in docs/cubemx-config.md. Compile check only. */
#ifndef MAIN_H
#define MAIN_H
#include "stm32f4xx_hal.h"

extern GPIO_TypeDef *const GPIOA_stub;
extern GPIO_TypeDef *const GPIOB_stub;
extern GPIO_TypeDef *const GPIOC_stub;

#define OLED_CS_GPIO_Port  GPIOB_stub
#define OLED_CS_Pin        ((uint16_t)0x0040u) /* PB6 */
#define OLED_DC_GPIO_Port  GPIOA_stub
#define OLED_DC_Pin        ((uint16_t)0x0100u) /* PA8 */
#define OLED_RES_GPIO_Port GPIOA_stub
#define OLED_RES_Pin       ((uint16_t)0x0200u) /* PA9 */
#define B1_GPIO_Port       GPIOC_stub
#define B1_Pin             ((uint16_t)0x2000u) /* PC13 */

#endif
