#ifndef BOARD_A_H
#define BOARD_A_H

#include "board_link.h"

typedef enum { JOY_CENTER, JOY_X_POS, JOY_X_NEG, JOY_Y_POS, JOY_Y_NEG } JoyDir;

typedef struct {
    uint32_t changed, pressed;
    bool raw, down, consumed;
} Button;

typedef struct {
    LinkState state;
    Button keys[3];
    uint32_t idle_at, led_at, motion_at;
    uint8_t duty[2], scan_from;
    JoyDir joy;
    bool keys_armed, joy_armed, scanning, scan_down_first, step_down;
} BoardControl;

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
