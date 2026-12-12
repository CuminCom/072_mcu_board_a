#ifndef BOARD_HW_H
#define BOARD_HW_H

#include "stm32f1xx_hal.h"

void BoardHW_Init(ADC_HandleTypeDef *adc, TIM_HandleTypeDef *timer,
                  UART_HandleTypeDef *uart, I2C_HandleTypeDef *i2c);
void BoardHW_Poll(void);

#endif
