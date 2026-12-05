#include "board_hw.h"
#include "board_a.h"
#include "oled_status.h"
#include "adc.h"
#include "tim.h"
#include "usart.h"

enum { RX_SIZE = 64, SAMPLE_MS = 5, ADC_STALE_MS = 50 };

static BoardA app;
static JoyFilter joystick;
static JoyDir joy_dir;
static uint32_t last_sample, last_good_sample, last_send, last_update;
static volatile uint16_t adc_pair[2] __ALIGNED(4);
static volatile uint8_t adc_ready, adc_error;
static uint8_t rx_byte, tx_frame[LINK_STATE_SIZE];
static volatile uint8_t rx_wr, rx_rd, rx_fault, rx_fifo[RX_SIZE];

void BoardHW_Init(void)
{
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK ||
        HAL_UART_Receive_IT(&huart1, &rx_byte, 1) != HAL_OK) Error_Handler();
    uint32_t now = HAL_GetTick();
    BoardA_Init(&app, now);
    last_send = now - LINK_PERIOD_MS;
}

static void receive(uint32_t now)
{
    if (rx_fault) {
        HAL_NVIC_DisableIRQ(USART1_IRQn);
        rx_rd = rx_wr;
        rx_fault = 0;
        app.rx.used = 0;
        /* Discard a partial frame after ORE/FE/NE, then re-arm receive. */
        (void)HAL_UART_AbortReceive(&huart1);
        __HAL_UART_CLEAR_OREFLAG(&huart1);
        (void)HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
        HAL_NVIC_EnableIRQ(USART1_IRQn);
    }
    if (huart1.RxState == HAL_UART_STATE_READY) {
        (void)HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
    }
    uint8_t limit = rx_wr;
    while (rx_rd != limit && !rx_fault) {
        uint8_t byte = rx_fifo[rx_rd];
        rx_rd = (rx_rd + 1u) % RX_SIZE;
        BoardA_RxByte(&app, now, byte);
    }
}

static void sample_joystick(uint32_t now)
{
    if (adc_error) {
        (void)HAL_ADC_Stop_DMA(&hadc1);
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
        if ((HAL_ADC_GetState(&hadc1) & HAL_ADC_STATE_REG_BUSY) != 0u) {
            /* A scan should finish in microseconds, not span two samples. */
            (void)HAL_ADC_Stop_DMA(&hadc1);
        }
        if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_pair, 2) != HAL_OK) adc_error = 1;
    }
}

void BoardHW_Poll(void)
{
    uint32_t now = HAL_GetTick();
    receive(now);
    sample_joystick(now);
    if (now != last_update) {
        last_update = now;
        uint32_t pins = GPIOA->IDR;
        uint8_t keys = (uint8_t)(~pins & (KEY1_Pin | KEY2_Pin | KEY3_Pin));
        BoardA_Tick(&app, now, keys, joy_dir);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 10u * app.control.duty[0]);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 10u * app.control.duty[1]);
    }
    if (now - last_send >= LINK_PERIOD_MS && huart1.gState == HAL_UART_STATE_READY) {
        BoardA_MakeFrame(&app, tx_frame);
        if (HAL_UART_Transmit_IT(&huart1, tx_frame, sizeof tx_frame) == HAL_OK) {
            BoardA_MarkSent(&app, now);
            last_send = now;
        }
    }
    OledStatus_Poll(now, &app.control.state, app.online);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uint8_t next = (rx_wr + 1u) % RX_SIZE;
    if (next == rx_rd || huart->ErrorCode != HAL_UART_ERROR_NONE) rx_fault = 1;
    else {
        rx_fifo[rx_wr] = rx_byte;
        rx_wr = next;
    }
    if (!rx_fault) (void)HAL_UART_Receive_IT(huart, &rx_byte, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) rx_fault = 1;
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) adc_ready = 1;
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) adc_error = 1;
}
