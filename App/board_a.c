#include "board_a.h"

enum { KEY_DEBOUNCE_MS = 30, KEY_LONG_MS = 1000, SCAN_MS = 2000, JOG_MS_PER_DEG = 10 };
enum { KEY_NONE, KEY_SHORT, KEY_LONG };

/**
 * @brief 重置板卡A的控制信息
 * @param c 指向BoardControl结构体的指针
 * @param now 当前时间戳
 */
static void reset_control(BoardControl *c, uint32_t now)
{
    *c = (BoardControl){ .state = Link_Initial(), .idle_at = now, .led_at = now, .motion_at = now };
}

void BoardA_Init(BoardA *a, uint32_t now)
{
    *a = (BoardA){0};
    reset_control(&a->control, now);
}

/**
 * @brief 将板卡A设置为离线状态
 * @param a 指向BoardA结构体的指针
 * @param now 当前时间戳
 */
static void go_offline(BoardA *a, uint32_t now)
{
    a->online = false;
    a->pending = false;
    a->rx.used = 0;
    reset_control(&a->control, now);
}

/**
 * @brief 处理接收到的字节
 * @param a 指向BoardA结构体的指针
 * @param now 当前时间戳
 * @param byte 接收到的字节
 */
void BoardA_RxByte(BoardA *a, uint32_t now, uint8_t byte)
{
    uint8_t seq;        // 序列号
    bool ready;         // 准备状态
    if (!Link_FeedAck(&a->rx, byte, &seq, &ready) || !a->pending ||
        seq != (uint8_t)(a->next_seq - 1u) || now - a->sent_at >= 2u * LINK_PERIOD_MS) return;
    a->pending = false; // 收到ACK后，标记为不再等待
    if (!ready || (a->online && now - a->last_ack >= LINK_TIMEOUT_MS)) {
        go_offline(a, now);
        return;
    }
    if (!a->online) reset_control(&a->control, now);
    a->online = true;
    a->last_ack = now;
}

void BoardA_MakeFrame(const BoardA *a, uint8_t frame[LINK_STATE_SIZE])
{
    Link_EncodeState(frame, a->next_seq, a->online, &a->control.state);
}

/**
 * @brief 标记板卡A已发送数据
 * @param a 指向BoardA结构体的指针
 * @param now 当前时间戳
 */
void BoardA_MarkSent(BoardA *a, uint32_t now)
{
    a->next_seq++;
    a->sent_at = now;
    a->pending = true;
}
/**
 * @brief 处理按钮事件
 * @param b 指向Button结构体的指针
 * @param down 按钮是否被按下
 * @param now 当前时间戳
 * @param long_enabled 是否启用长按功能
 * @return 按钮事件类型
 */
static uint8_t button_event(Button *b, bool down, uint32_t now, bool long_enabled)
{
    if (b->raw != down) {
        b->raw = down;
        b->changed = now;
    }
    if (b->down != down && now - b->changed >= KEY_DEBOUNCE_MS) {
        b->down = down;
        if (down) {
            b->pressed = b->changed;
            b->consumed = false;
        } else if (!b->consumed && b->changed - b->pressed <= KEY_LONG_MS) {
            return KEY_SHORT;
        }
    }
    if (long_enabled && b->down && down && !b->consumed && now - b->pressed > KEY_LONG_MS) {
        b->consumed = true;
        return KEY_LONG;
    }
    return KEY_NONE;
}

static void change_mode(BoardControl *c, uint32_t now)
{
    c->state.gear = 0;
    c->state.blink = 0;
    c->state.reverse = 0;
    c->state.angle = 90;
    c->step_down = false;
    c->scanning = false;
    c->joy = JOY_CENTER;
    c->joy_armed = false;
    c->led_at = now;
    /* A K1 press begun before a mode switch cannot act in the new mode. */
    if (c->keys[0].raw || c->keys[0].down) c->keys_armed = false;
}

static void begin_scan(BoardControl *c, uint32_t now, bool down_first)
{
    c->scanning = true;
    c->scan_down_first = down_first;
    c->motion_at = now;
    c->scan_from = c->state.angle;
}

static void step_servo(BoardControl *c)
{
    LinkState *s = &c->state;
    if (s->angle == 180) c->step_down = true;
    if (s->angle == 0) c->step_down = false;
    if (c->step_down) s->angle = s->angle < 10 ? 0 : (uint8_t)(s->angle - 10);
    else s->angle = s->angle > 170 ? 180 : (uint8_t)(s->angle + 10);
}

/**
    * @brief 更新板卡A的按键状态
    * @param c 指向BoardControl结构体的指针
    * @param now 当前时间戳
    * @param raw 按键原始状态
 */
static void keys_update(BoardControl *c, uint32_t now, uint8_t raw)
{
    if (!c->keys_armed) {
        if (raw != 0) c->idle_at = now;
        else if (now - c->idle_at >= KEY_DEBOUNCE_MS) {
            for (uint8_t i = 0; i < 3; ++i) c->keys[i] = (Button){0};
            c->keys_armed = true;
        }
        return;
    }
    uint8_t k1 = button_event(&c->keys[0], (raw & 1u) != 0, now, true);
    bool k2 = button_event(&c->keys[1], (raw & 2u) != 0, now, false) == KEY_SHORT;
    bool k3 = button_event(&c->keys[2], (raw & 4u) != 0, now, false) == KEY_SHORT;
    LinkState *s = &c->state;
    if (k2 || k3) {
        if (k2) s->joystick ^= 1u;
        if (k3) s->servo ^= 1u;
        c->idle_at = now;
        change_mode(c, now);
        return;
    }
    if (s->joystick || k1 == KEY_NONE) return;
    if (!s->servo) {
        if (k1 == KEY_SHORT) s->gear = (s->gear + 1u) % 4u;
        else s->reverse ^= 1u;
        c->led_at = now;
    } else if (k1 == KEY_SHORT) {
        c->scanning = false;
        step_servo(c);
    } else if (c->scanning) {
        c->scanning = false;
    } else {
        begin_scan(c, now, false);
    }
}

/**
 * @brief 更新板卡A的操纵杆状态
 * @param c 指向BoardControl结构体的指针
 * @param now 当前时间戳
 * @param dir 当前操纵杆方向
 */
static void joystick_update(BoardControl *c, uint32_t now, JoyDir dir)
{
    LinkState *s = &c->state;
    if (!s->joystick) return;
    if (!c->joy_armed) {
        if (dir == JOY_CENTER) c->joy_armed = true;
        return;
    }
    if (dir != c->joy) {
        c->joy = dir;
        if (!s->servo) {
            s->gear = (dir == JOY_X_POS || dir == JOY_X_NEG) ? 2 : 0;
            s->reverse = dir == JOY_X_NEG;
            s->blink = dir == JOY_Y_POS ? 1 : (dir == JOY_Y_NEG ? 2 : 0);
            c->led_at = now;
        } else {
            c->scanning = false;
            c->motion_at = now;
            if (dir == JOY_CENTER) s->angle = 90;
            if (dir == JOY_Y_POS || dir == JOY_Y_NEG) begin_scan(c, now, dir == JOY_Y_NEG);
        }
    }
    if (s->servo && (dir == JOY_X_POS || dir == JOY_X_NEG)) {
        uint32_t step = (now - c->motion_at) / JOG_MS_PER_DEG;
        c->motion_at += step * JOG_MS_PER_DEG;
        if (dir == JOY_X_POS) {
            uint32_t left = 180u - s->angle;
            s->angle = step >= left ? 180 : (uint8_t)(s->angle + step);
        } else {
            s->angle = step >= s->angle ? 0 : (uint8_t)(s->angle - step);
        }
    }
}

/**
 * @brief 更新板卡A的扫描状态
 * @param c 指向BoardControl结构体的指针
 * @param now 当前时间戳
 */
static void scan_update(BoardControl *c, uint32_t now)
{
    if (!c->scanning) return;
    if (c->scan_from != 90) {
        uint32_t distance = c->scan_from < 90 ? 90u - c->scan_from : c->scan_from - 90u;
        uint32_t lead = (distance * 1000u + 179u) / 180u;
        uint32_t elapsed = now - c->motion_at;
        if (elapsed < lead) {
            uint32_t step = elapsed * 180u / 1000u;
            c->state.angle = (uint8_t)(c->scan_from < 90 ? c->scan_from + step : c->scan_from - step);
            return;
        }
        c->scan_from = 90;
        c->motion_at += lead;
    }
    uint32_t time = (now - c->motion_at) % SCAN_MS;
    c->motion_at = now - time;
    uint32_t phase = (time + (c->scan_down_first ? 1500u : 500u)) % SCAN_MS;
    if (phase > 1000u) phase = SCAN_MS - phase;
    c->state.angle = (uint8_t)((phase * 180u + 500u) / 1000u);
}

/**
 * @brief 更新板卡A的灯光状态
 * @param c 指向BoardControl结构体的指针
 * @param now 当前时间戳
 */
static void lights_update(BoardControl *c, uint32_t now)
{
    static const uint16_t periods[] = {0, 500, 1000, 2000};
    LinkState *s = &c->state;
    uint8_t duty[4] = {0};
    uint32_t time = now - c->led_at;
    if (s->gear != 0) {
        uint16_t period = periods[s->gear];
        uint32_t loop = period * 4u;
        uint32_t loops = (time / loop) % 10u;
        time %= loop;
        c->led_at = now - time;
        s->cycles = (uint8_t)((s->cycles + (s->reverse ? 10u - loops : loops)) % 10u);
        uint32_t slot = time / period;
        uint32_t in_slot = time % period;
        uint32_t ramp = (in_slot < period - in_slot ? in_slot : period - in_slot) * 200u / period;
        /* Integer smoothstep: endpoints have zero slope, no floating point. */
        duty[s->reverse ? 3u - slot : slot] = (uint8_t)((ramp * ramp * (300u - 2u * ramp) + 5000u) / 10000u);
    } else if (s->blink != 0) {
        time %= 1000u;
        c->led_at = now - time;
        uint8_t first = (s->blink - 1u) * 2u;
        if (time < 500u) duty[first] = duty[first + 1u] = 100;
    }
    c->duty[0] = duty[0];
    c->duty[1] = duty[1];
    s->d3 = duty[2];
    s->d4 = duty[3];
}

/**
 * @brief 更新板卡A的状态
 * @param a 指向BoardA结构体的指针
 * @param now 当前时间戳
 * @param raw 按键原始状态
 * @param joy 当前操纵杆方向
 */
void BoardA_Tick(BoardA *a, uint32_t now, uint8_t raw, JoyDir joy)
{
    if (!a->online) return;
    if (now - a->last_ack >= LINK_TIMEOUT_MS) {
        go_offline(a, now);
        return;
    }
    keys_update(&a->control, now, raw);
    joystick_update(&a->control, now, joy);
    scan_update(&a->control, now);
    lights_update(&a->control, now);
}

static bool near_center(uint16_t adc) { return adc >= 1450 && adc <= 2650; }
static uint16_t min_u16(uint16_t a, uint16_t b) { return a < b ? a : b; }
static uint16_t max_u16(uint16_t a, uint16_t b) { return a > b ? a : b; }
static int32_t abs_i32(int32_t v) { return v < 0 ? -v : v; }

JoyDir BoardA_FilterJoy(JoyFilter *f, uint16_t x, uint16_t y)
{
    if (f->samples < 32) {
        if (!near_center(x) || !near_center(y)) {
            *f = (JoyFilter){0};
            return JOY_CENTER;
        }
        if (f->samples == 0) {
            f->min_x = f->max_x = x;
            f->min_y = f->max_y = y;
        }
        f->min_x = min_u16(x, f->min_x);
        f->max_x = max_u16(x, f->max_x);
        f->min_y = min_u16(y, f->min_y);
        f->max_y = max_u16(y, f->max_y);
        if (f->max_x - f->min_x > 120 || f->max_y - f->min_y > 120) {
            *f = (JoyFilter){0};
            return JOY_CENTER;
        }
        f->sum_x += x;
        f->sum_y += y;
        if (++f->samples == 32) {
            f->center_x = (uint16_t)(f->sum_x / 32u);
            f->center_y = (uint16_t)(f->sum_y / 32u);
            f->filtered_x = (int32_t)f->center_x * 16;
            f->filtered_y = (int32_t)f->center_y * 16;
        }
        return JOY_CENTER;
    }
    f->filtered_x += ((int32_t)x * 16 - f->filtered_x) / 4;
    f->filtered_y += ((int32_t)y * 16 - f->filtered_y) / 4;
    int32_t dx = f->filtered_x / 16 - f->center_x;
    int32_t dy = f->filtered_y / 16 - f->center_y;
    int32_t ax = abs_i32(dx), ay = abs_i32(dy);
    bool x_wins = ax > ay || (ax == ay && f->direction != JOY_Y_POS && f->direction != JOY_Y_NEG);
    int32_t threshold = f->direction == JOY_CENTER ? 512 : 360;
    if (ax < threshold && ay < threshold) f->direction = JOY_CENTER;
    else if (x_wins) f->direction = dx > 0 ? JOY_X_POS : JOY_X_NEG;
    else f->direction = dy > 0 ? JOY_Y_POS : JOY_Y_NEG;
    return f->direction;
}
