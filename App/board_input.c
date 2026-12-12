#include "board_input.h"
#include "board_data.h"
#include "main.h"

enum { SAMPLE_MS = 5, ADC_STALE_MS = 50 };

static ADC_HandleTypeDef *input_adc;
static JoyFilter joystick;
static JoyDir joy_dir;
static uint32_t last_sample, last_good_sample;
static volatile uint16_t adc_pair[2] __ALIGNED(4);
static volatile uint8_t adc_ready, adc_error;

void BoardInput_Init(ADC_HandleTypeDef *adc)
{
    input_adc = adc;
    if (HAL_ADCEx_Calibration_Start(input_adc) != HAL_OK) Error_Handler();
}

/**
 * @brief 轮询输入状态
 * @param now 当前时间戳
 */
void BoardInput_Poll(uint32_t now)
{
    if (adc_error) {
        (void)HAL_ADC_Stop_DMA(input_adc);
        adc_error = 0;
        adc_ready = 0;
    }
    if (adc_ready) {
        adc_ready = 0;
        joy_dir = BoardA_FilterJoy(&joystick, adc_pair[0], adc_pair[1]);
        last_good_sample = now;
    }
    if (now - last_good_sample >= ADC_STALE_MS) joy_dir = JOY_CENTER;
    if (now - last_sample >= SAMPLE_MS) {
        last_sample = now;
        if ((HAL_ADC_GetState(input_adc) & HAL_ADC_STATE_REG_BUSY) != 0u) {
            //ADC仍在转换中，停止DMA以重新启动
            (void)HAL_ADC_Stop_DMA(input_adc);
        }
        if (HAL_ADC_Start_DMA(input_adc, (uint32_t *)adc_pair, 2) != HAL_OK) adc_error = 1;
    }
}

/**
 * @brief 发布输入状态到板卡数据模块
 */
void BoardInput_Publish(void)
{
    uint32_t pins = GPIOA->IDR;
    BoardInputs sample = {
        .pressed_keys = (uint8_t)(~pins & (KEY1_Pin | KEY2_Pin | KEY3_Pin)),
        .joy = joy_dir
    };
    BoardData_WriteInputs(&sample);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == input_adc) adc_ready = 1;
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == input_adc) adc_error = 1;
}
