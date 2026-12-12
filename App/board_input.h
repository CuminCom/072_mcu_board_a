#ifndef BOARD_INPUT_H
#define BOARD_INPUT_H

#include "stm32f1xx_hal.h"

void BoardInput_Init(ADC_HandleTypeDef *adc);
void BoardInput_Poll(uint32_t now);
void BoardInput_Publish(void);

#endif
