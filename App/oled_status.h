#ifndef OLED_STATUS_H
#define OLED_STATUS_H

#include "stm32f1xx_hal.h"

void OledStatus_Init(I2C_HandleTypeDef *i2c);
void OledStatus_Poll(uint32_t now);

#endif
