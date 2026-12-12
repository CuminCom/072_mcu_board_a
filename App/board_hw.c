#include "board_hw.h"
#include "board_data.h"
#include "board_input.h"
#include "board_led.h"
#include "oled_status.h"
#include "main.h"

enum { RX_SIZE = 64 };

static BoardA app;                                                      // 定义板卡A实例
static UART_HandleTypeDef *link_uart;                                   // 定义UART句柄指针
static uint32_t last_send, last_update;
static uint8_t rx_byte, tx_frame[LINK_STATE_SIZE];

/**
 * @brief 定义接收FIFO缓冲区及相关变量
 * @param rx_wr 写指针，始终指向下一次接收数据应写入的位置。
 * @param rx_rd 读指针，始终指向下一次应从缓冲区读取的位置。
 * @param rx_fault 故障标志
 * @param rx_fifo 接收FIFO缓冲区
 */
static volatile uint8_t rx_wr, rx_rd, rx_fault, rx_fifo[RX_SIZE];       

/**
 * @brief 发布输出状态到板卡数据模块
 * @param sample 指向BoardOutputs结构体的指针
 */
static void publish_outputs(void)
{
    BoardOutputs sample = {
        .state = app.control.state,
        .online = app.online,
        .duty = { app.control.duty[0], app.control.duty[1] }
    };
    BoardData_WriteOutputs(&sample);
}

/**
 * @brief 初始化硬件接口
 */
void BoardHW_Init(ADC_HandleTypeDef *adc, TIM_HandleTypeDef *timer,
                  UART_HandleTypeDef *uart, I2C_HandleTypeDef *i2c)
{
    link_uart = uart;
    BoardLed_Init(timer);
    BoardInput_Init(adc);
    OledStatus_Init(i2c);
    if (HAL_UART_Receive_IT(link_uart, &rx_byte, 1) != HAL_OK) Error_Handler();
    uint32_t now = HAL_GetTick();
    BoardA_Init(&app, now);
    publish_outputs();
    last_send = now - LINK_PERIOD_MS;
}

/**
 * @brief 接收数据并处理
 * @param now 当前时间戳
 */
static void receive(uint32_t now)
{
    //如果接收缓冲区发生故障，禁用UART中断，清空接收缓冲区，并重新启动接收
    if (rx_fault) {
        HAL_NVIC_DisableIRQ(USART1_IRQn);
        rx_rd = rx_wr;
        rx_fault = 0;
        app.rx.used = 0;
        /* 出现 ORE/FE/NE 后丢弃未完成的数据帧，然后重新启动接收。 */
        (void)HAL_UART_AbortReceive(link_uart);
        __HAL_UART_CLEAR_OREFLAG(link_uart);
        (void)HAL_UART_Receive_IT(link_uart, &rx_byte, 1);
        HAL_NVIC_EnableIRQ(USART1_IRQn);
    }
    if (link_uart->RxState == HAL_UART_STATE_READY) {
        (void)HAL_UART_Receive_IT(link_uart, &rx_byte, 1);
    }
    // 处理接收缓冲区中的数据
    uint8_t limit = rx_wr;      
    while (rx_rd != limit && !rx_fault) {
        uint8_t byte = rx_fifo[rx_rd];
        rx_rd = (rx_rd + 1u) % RX_SIZE;
        BoardA_RxByte(&app, now, byte);
    }
}

/**
 * @brief 轮询硬件状态
 */
void BoardHW_Poll(void)
{
    uint32_t now = HAL_GetTick();
    bool was_online = app.online;
    receive(now);
    BoardInput_Poll(now);
    //如果当前时间戳与上次更新时间不同，则更新板卡A状态并发布输出
    if (now != last_update) {
        last_update = now;
        BoardInput_Publish();
        BoardInputs input = BoardData_ReadInputs();
        BoardA_Tick(&app, now, input.pressed_keys, input.joy);
        publish_outputs();
        BoardLed_Apply();
    } else if (was_online != app.online) {
        //否则如果板卡A的在线状态发生变化，则发布输出
        publish_outputs();
    }

    //如果距离上次发送数据超过LINK_PERIOD_MS，并且UART处于就绪状态，则发送数据
    if (now - last_send >= LINK_PERIOD_MS && link_uart->gState == HAL_UART_STATE_READY) {
        BoardOutputs output = BoardData_ReadOutputs();
        Link_EncodeState(tx_frame, app.next_seq, output.online, &output.state);
        if (HAL_UART_Transmit_IT(link_uart, tx_frame, sizeof tx_frame) == HAL_OK) {
            BoardA_MarkSent(&app, now);
            last_send = now;
        }
    }
    OledStatus_Poll(now);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart != link_uart) return;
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
    if (huart == link_uart) rx_fault = 1;
}
