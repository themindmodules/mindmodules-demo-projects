/* Minimal stub so oled.c and app.c can be compile-checked without the Cube HAL installed.
   NOT for building real firmware. Use the real STM32CubeF4 headers there. */
#ifndef STUB_HAL_H
#define STUB_HAL_H
#include <stdint.h>

typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
typedef struct { volatile uint32_t ODR; volatile uint32_t IDR; } GPIO_TypeDef;
typedef struct { void *Instance; } SPI_HandleTypeDef;
typedef struct { void *Instance; } ADC_HandleTypeDef;
typedef struct { void *Instance; } UART_HandleTypeDef;

typedef struct { volatile uint32_t CTRL; volatile uint32_t CYCCNT; } DWT_Type;
typedef struct { volatile uint32_t DEMCR; } CoreDebug_Type;
extern DWT_Type *const DWT;
extern CoreDebug_Type *const CoreDebug;
#define DWT_CTRL_CYCCNTENA_Msk        (1u << 0)
#define CoreDebug_DEMCR_TRCENA_Msk    (1u << 24)
extern uint32_t SystemCoreClock;

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *data, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *h, uint8_t *data, uint16_t n);
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, uint8_t *data, uint16_t n, uint32_t timeout);
void HAL_Delay(uint32_t ms);
uint32_t HAL_GetTick(void);

#endif
