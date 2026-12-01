/* Minimal stub so app.c can be compile-checked without the Cube HAL installed.
   NOT for building real firmware. Use the real STM32CubeF4 headers there. */
#ifndef STUB_HAL_H
#define STUB_HAL_H
#include <stdint.h>

typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
} TIM_TypeDef;

typedef enum {
    HAL_TIM_ACTIVE_CHANNEL_1 = 0x01,
    HAL_TIM_ACTIVE_CHANNEL_2 = 0x02,
    HAL_TIM_ACTIVE_CHANNEL_CLEARED = 0x00
} HAL_TIM_ActiveChannel;

typedef struct {
    TIM_TypeDef *Instance;
    HAL_TIM_ActiveChannel Channel;
} TIM_HandleTypeDef;
typedef struct { int x; } UART_HandleTypeDef;
typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
#define RESET 0u

#define TIM_CHANNEL_1    0x00000000u
#define TIM_CHANNEL_2    0x00000004u
#define TIM_FLAG_UPDATE  0x0001u
#define TIM_FLAG_CC1     0x0002u
#define TIM_IT_UPDATE    0x0001u
#define TIM_IT_CC1       0x0002u
#define TIM_EGR_UG       0x0001u
#define TIM_CR1_URS      0x0004u

#define __HAL_TIM_GET_COUNTER(h)        ((h)->Instance->CNT)
#define __HAL_TIM_SET_COUNTER(h, v)     ((h)->Instance->CNT = (v))
#define __HAL_TIM_SET_PRESCALER(h, v)   ((h)->Instance->PSC = (v))
#define __HAL_TIM_SET_AUTORELOAD(h, v)  ((h)->Instance->ARR = (v))
#define __HAL_TIM_SET_COMPARE(h, ch, v) \
    ((ch) == TIM_CHANNEL_1 ? ((h)->Instance->CCR1 = (v)) : ((h)->Instance->CCR2 = (v)))
#define __HAL_TIM_GET_FLAG(h, f)        ((((h)->Instance->SR & (f)) == (f)) ? 1u : 0u)
#define __HAL_TIM_CLEAR_FLAG(h, f)      ((h)->Instance->SR = ~(f))
#define __HAL_TIM_ENABLE_IT(h, i)       ((h)->Instance->DIER |= (i))
#define __HAL_TIM_DISABLE_IT(h, i)      ((h)->Instance->DIER &= ~(i))
#define __HAL_TIM_URS_ENABLE(h)         ((h)->Instance->CR1 |= TIM_CR1_URS)

static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}

HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *);
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *);
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *, uint8_t *, uint16_t, uint32_t);
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *, uint8_t *, uint16_t);
uint32_t HAL_GetTick(void);
#endif
