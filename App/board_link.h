#ifndef BOARD_LINK_H
#define BOARD_LINK_H

#include <stdbool.h>
#include <stdint.h>

enum {
    LINK_STATE_SIZE = 12, LINK_ACK_SIZE = 7, LINK_VERSION = 1,
    LINK_STATE_HEAD = 0xA5, LINK_ACK_HEAD = 0xB5, LINK_TAIL = 0x5A,
    LINK_PERIOD_MS = 20, LINK_TIMEOUT_MS = 400, LINK_LINES = 6, LINK_TEXT = 17
};

/**
 * @brief 结构体，表示链接状态
 * @param joystick 操纵杆状态
 * @param servo 舵机状态
 * @param reverse 反转状态
 * @param blink 闪烁状态
 * @param gear 齿轮状态
 * @param angle 角度状态
 * @param cycles 循环状态
 * @param d3 第三灯状态
 * @param d4 第四灯状态
 */
typedef struct {
    uint8_t joystick, servo, reverse, blink; /* blink: 0=off, 1=A, 2=B */
    uint8_t gear, angle, cycles, d3, d4;     /* brightness is 0..100 */
} LinkState;

/**
 * @brief 结构体，表示链接解析器
 * @param bytes 解析器缓冲区
 * @param used 已使用字节数
 */
typedef struct {
    uint8_t bytes[LINK_STATE_SIZE];
    uint8_t used;
} LinkParser;

/* B-side state machine; no STM32 or display dependencies. */
typedef struct {
    LinkParser rx;
    LinkState state;
    uint32_t last_rx;
    bool synced, online;
} LinkPeer;

LinkState Link_Initial(void);
void Link_EncodeState(uint8_t out[LINK_STATE_SIZE], uint8_t seq, bool run,
                      const LinkState *state);
bool Link_FeedAck(LinkParser *rx, uint8_t byte, uint8_t *seq, bool *ready);
void Link_PeerInit(LinkPeer *peer);
void Link_PeerTick(LinkPeer *peer, uint32_t now);
bool Link_PeerByte(LinkPeer *peer, uint32_t now, uint8_t byte, uint8_t ack[LINK_ACK_SIZE]);
void Link_Format(const LinkState *s, bool online, char lines[LINK_LINES][LINK_TEXT]);

#endif
