#include "board_link.h"
#include <string.h>

enum { RUN_FLAG = 0x20 };

/**
 * @brief 初始化链接状态
 * @return 返回一个初始化的LinkState结构体，角度设置为90度
 */
LinkState Link_Initial(void)
{
    return (LinkState){ .angle = 90 };
}

/**
 * @brief 计算CRC16校验码
 * @param bytes 指向要计算CRC的字节数组
 * @param count 字节数组的长度
 * @return 返回计算得到的CRC16校验码
 */
static uint16_t crc16(const uint8_t *bytes, uint8_t count)
{
    uint16_t crc = 0xFFFF;
    for (uint8_t i = 0; i < count; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            uint16_t poly = (crc & 0x8000u) ? 0x1021u : 0u;
            crc = (uint16_t)((crc << 1) ^ poly);
        }
    }
    return crc;
}

/**
 * @brief 完成帧的编码，计算CRC并添加尾部标志
 * @param f 指向帧缓冲区的指针
 * @param n 帧长度
 */
static void finish_frame(uint8_t *f, uint8_t n)
{
    uint16_t crc = crc16(f, n - 3u);
    f[n - 3u] = (uint8_t)crc;
    f[n - 2u] = (uint8_t)(crc >> 8);
    f[n - 1u] = LINK_TAIL;
}

/**
 * @brief 编码链接状态为字节流
 * @param f 输出字节流缓冲区
 * @param seq 序列号
 * @param run 运行状态标志
 * @param s 指向LinkState结构体的指针，表示要编码的链接状态
 */
void Link_EncodeState(uint8_t f[LINK_STATE_SIZE], uint8_t seq, bool run, const LinkState *s)
{
    LinkState initial = Link_Initial();
    if (!run) s = &initial;
    f[0] = LINK_STATE_HEAD;
    f[1] = LINK_VERSION;
    f[2] = seq;
    f[3] = (uint8_t)(s->joystick | (s->servo << 1) | (s->reverse << 2) |
                     (s->blink << 3) | (run ? RUN_FLAG : 0));
    f[4] = s->gear;
    f[5] = s->angle;
    f[6] = s->cycles;
    f[7] = s->d3;
    f[8] = s->d4;
    finish_frame(f, LINK_STATE_SIZE);
}

/**
 * @brief 解析接收到的字节流，提取完整的帧
 * @param rx 指向LinkParser结构体的指针
 * @param b 接收到的字节
 * @param head 帧头标志
 * @param n 帧长度
 * @return 如果成功解析出完整帧，则返回true；否则返回false
 */
static bool feed(LinkParser *rx, uint8_t b, uint8_t head, uint8_t n)
{
    if (rx->used == 0 && b != head) return false;
    uint8_t *f = rx->bytes;
    f[rx->used++] = b;
    if (rx->used < n) return false;
    uint16_t wire_crc = (uint16_t)(f[n - 3u] | ((uint16_t)f[n - 2u] << 8));
    if (f[1] == LINK_VERSION && f[n - 1u] == LINK_TAIL && wire_crc == crc16(f, n - 3u)) {
        rx->used = 0;
        return true;
    }
    uint8_t start = 1;
    while (start < n && f[start] != head) ++start;
    rx->used = (uint8_t)(n - start);
    if (rx->used != 0) memmove(f, f + start, rx->used);
    return false;
}


/**
 * @brief 解析接收到的ACK帧
 * @param rx 指向LinkParser结构体的指针
 * @param byte 接收到的字节
 * @param seq 输出参数，返回解析出的序列号
 * @param ready 输出参数，返回解析出的准备状态
 * @return 如果成功解析出ACK帧，则返回true；否则返回false
 */
bool Link_FeedAck(LinkParser *rx, uint8_t byte, uint8_t *seq, bool *ready)
{
    /* ACK帧未收完整，或准备状态无效时，直接拒绝。 */
    if (!feed(rx, byte, LINK_ACK_HEAD, LINK_ACK_SIZE) || rx->bytes[3] > 1u) return false;
    *seq = rx->bytes[2];                // 返回解析出的序列号
    *ready = rx->bytes[3] != 0;         // 返回解析出的准备状态
    return true;
}

void Link_PeerInit(LinkPeer *peer)
{
    *peer = (LinkPeer){ .state = Link_Initial() };
}

void Link_PeerTick(LinkPeer *peer, uint32_t now)
{
    if (peer->synced && now - peer->last_rx >= LINK_TIMEOUT_MS) Link_PeerInit(peer);
}

bool Link_PeerByte(LinkPeer *peer, uint32_t now, uint8_t byte, uint8_t ack[LINK_ACK_SIZE])
{
    Link_PeerTick(peer, now);
    if (!feed(&peer->rx, byte, LINK_STATE_HEAD, LINK_STATE_SIZE)) return false;
    const uint8_t *f = peer->rx.bytes;
    bool run = (f[3] & RUN_FLAG) != 0;
    LinkState s = { f[3] & 1u, (f[3] >> 1) & 1u, (f[3] >> 2) & 1u, (f[3] >> 3) & 3u,
                    f[4], f[5], f[6], f[7], f[8] };
    if ((f[3] & 0xC0u) || s.blink > 2 || s.gear > 3 || s.angle > 180 ||
        s.cycles > 9 || s.d3 > 100 || s.d4 > 100) return false;
    if (!run && (f[3] != 0 || s.gear || s.angle != 90 || s.cycles || s.d3 || s.d4)) return false;
    if ((s.servo && (s.gear || s.blink || s.d3 || s.d4)) ||
        (!s.servo && s.angle != 90) || (s.blink && (!s.joystick || s.gear)) ||
        (!s.gear && s.blink != 2 && (s.d3 || s.d4))) return false;

    if (!run) {
        peer->synced = true;
        peer->online = false;
        peer->state = Link_Initial();
        peer->last_rx = now;
    } else if (peer->synced) {
        peer->state = s;
        peer->online = true;
        peer->last_rx = now;
    }
    ack[0] = LINK_ACK_HEAD;
    ack[1] = LINK_VERSION;
    ack[2] = f[2];
    ack[3] = peer->synced ? 1u : 0u;
    finish_frame(ack, LINK_ACK_SIZE);
    return true;
}

/**
 * @brief 格式化链接状态为文本行
 * @param s 指向LinkState结构体的指针，表示要格式化的链接状态
 * @param online 在线状态标志
 * @param lines 输出参数，返回格式化后的文本行数组
 */
void Link_Format(const LinkState *s, bool online, char lines[LINK_LINES][LINK_TEXT])
{
    memset(lines, 0, LINK_LINES * LINK_TEXT);
    strcpy(lines[0], "Gear: 0");
    lines[0][6] += s->gear;
    strcpy(lines[1], "Angle: ");
    uint8_t p = 7;
    if (s->angle >= 100) lines[1][p++] = (char)('0' + s->angle / 100u);
    if (s->angle >= 10) lines[1][p++] = (char)('0' + (s->angle / 10u) % 10u);
    lines[1][p] = (char)('0' + s->angle % 10u);
    strcpy(lines[2], s->joystick ? "Ctrl: joystick" : "Ctrl: K1");
    strcpy(lines[3], s->servo ? "Act: Servo" : "Act: LED");
    strcpy(lines[4], "Cycles: 0");
    lines[4][8] += s->cycles;
    strcpy(lines[5], online ? "Comm: Y" : "Comm: N");
}
