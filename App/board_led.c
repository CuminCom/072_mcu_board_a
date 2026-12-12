#include "board_led.h"
#include "board_data.h"
#include "main.h"

static TIM_HandleTypeDef *led_timer;

void BoardLed_Init(TIM_HandleTypeDef *timer)
{
    led_timer = timer;
    if (HAL_TIM_PWM_Start(led_timer, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(led_timer, TIM_CHANNEL_2) != HAL_OK) Error_Handler();
}

/**
 * @brief 应用板卡A的灯光状态
 * @note 该函数从板卡数据模块读取最新的输出状态，并将其应用到LED灯光上。
 */
void BoardLed_Apply(void)
{
    BoardOutputs output = BoardData_ReadOutputs();
    __HAL_TIM_SET_COMPARE(led_timer, TIM_CHANNEL_1, 10u * output.duty[0]);
    __HAL_TIM_SET_COMPARE(led_timer, TIM_CHANNEL_2, 10u * output.duty[1]);
}
