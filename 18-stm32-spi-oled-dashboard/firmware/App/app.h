/* Application glue: scheduling, ADC, button, serial report. */
#ifndef APP_H
#define APP_H
#include "main.h"

void app_init(SPI_HandleTypeDef *hspi, ADC_HandleTypeDef *hadc, UART_HandleTypeDef *huart);
void app_poll(void);

#endif
