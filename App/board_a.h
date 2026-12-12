#ifndef BOARD_A_H
#define BOARD_A_H

#include "board_link.h"

typedef enum { JOY_CENTER, JOY_X_POS, JOY_X_NEG, JOY_Y_POS, JOY_Y_NEG } JoyDir;

/**
 * @brief 结构体，表示按钮状态
 */
typedef struct {
    uint32_t changed, pressed;
    bool raw, down, consumed;
} Button;

/**
 * @brief 结构体，表示板卡A的控制信息
 * @param state 链接状态
 * @param keys 按钮状态
 * @param idle_at 空闲时间戳
 * @param led_at LED闪烁时间戳
 * @param motion_at 运动时间戳
 * @param duty 调光值
 * @param scan_from 扫描起始角度
 * @param joy 操纵杆方向
 * @param keys_armed 按钮已激活
 * @param joy_armed 操纵杆已激活
 * @param scanning 扫描中
 * @param scan_down_first 先扫描向下
 * @param step_down 步进向下
 */
typedef struct {
    LinkState state;
    Button keys[3];
    uint32_t idle_at, led_at, motion_at;    //记录上次空闲、LED闪烁和运动的时间戳
    uint8_t duty[2], scan_from;             // duty: 0..100, scan_from: 0..180
    JoyDir joy;                             //当前操纵杆方向
    bool keys_armed, joy_armed, scanning, scan_down_first, step_down;
} BoardControl;

/**
 * @brief 结构体，表示板卡A的状态和控制信息
 * @param control 板卡A的控制信息
 * @param rx 链接解析器
 * @param last_ack 上次确认时间戳
 * @param sent_at 上次发送时间戳
 * @param next_seq 下一个序列号
 * @param online 在线状态
 * @param pending 待处理状态
 */
typedef struct {
    BoardControl control;
    LinkParser rx;
    uint32_t last_ack, sent_at;
    uint8_t next_seq;
    bool online, pending;
} BoardA;

void BoardA_Init(BoardA *a, uint32_t now);
void BoardA_RxByte(BoardA *a, uint32_t now, uint8_t byte);
void BoardA_Tick(BoardA *a, uint32_t now, uint8_t pressed_keys, JoyDir joystick);
void BoardA_MakeFrame(const BoardA *a, uint8_t frame[LINK_STATE_SIZE]);
void BoardA_MarkSent(BoardA *a, uint32_t now);

typedef struct {
    int32_t filtered_x, filtered_y; /* ADC counts scaled by 16 for IIR */
    uint32_t sum_x, sum_y;
    uint16_t center_x, center_y, min_x, max_x, min_y, max_y;
    uint8_t samples;
    JoyDir direction;
} JoyFilter;

JoyDir BoardA_FilterJoy(JoyFilter *f, uint16_t x, uint16_t y);

#endif
