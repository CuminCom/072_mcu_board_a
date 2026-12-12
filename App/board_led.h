#ifndef BOARD_LED_H
#define BOARD_LED_H

#include "stm32f1xx_hal.h"

void BoardLed_Init(TIM_HandleTypeDef *timer);
void BoardLed_Apply(void);

#endif
