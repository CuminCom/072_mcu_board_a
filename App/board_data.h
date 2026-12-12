#ifndef BOARD_DATA_H
#define BOARD_DATA_H

#include "board_a.h"

/**
 * @brief 结构体，表示板卡A的输入信息
 * @param pressed_keys 按下的按键状态
 * @param joy 操纵杆方向
 */
typedef struct {
    uint8_t pressed_keys;
    JoyDir joy;
} BoardInputs;

/**
 * @brief 结构体，表示板卡A的输出信息
 * @param state 链接状态
 * @param online 在线状态
 * @param duty 调光值
 */
typedef struct {
    LinkState state;
    bool online;
    uint8_t duty[2]; /* D1/D2, percent */
} BoardOutputs;

void BoardData_WriteInputs(const BoardInputs *sample);
BoardInputs BoardData_ReadInputs(void);
void BoardData_WriteOutputs(const BoardOutputs *sample);
BoardOutputs BoardData_ReadOutputs(void);

#endif
