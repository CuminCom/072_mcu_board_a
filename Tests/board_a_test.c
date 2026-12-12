#include "board_data.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    BoardA a;
    LinkPeer b;
    uint32_t now, next_tx;
    bool forward, reply, corrupt;
} Rig;

static void check_initial(const LinkState *s)
{
    LinkState initial = Link_Initial();
    assert(memcmp(s, &initial, sizeof initial) == 0);
}

static bool feed_state(LinkPeer *b, uint32_t now, const uint8_t *f, uint8_t *ack)
{
    bool ok = false;
    for (size_t i = 0; i < LINK_STATE_SIZE; ++i) ok |= Link_PeerByte(b, now, f[i], ack);
    return ok;
}

static void exchange(Rig *r)
{
    uint8_t state[LINK_STATE_SIZE], ack[LINK_ACK_SIZE];
    BoardA_MakeFrame(&r->a, state);
    BoardA_MarkSent(&r->a, r->now);
    if (r->forward) {
        assert(feed_state(&r->b, r->now, state, ack));
        if (r->corrupt) ack[4] ^= 0x11;
        if (r->reply) {
            for (size_t j = 0; j < LINK_ACK_SIZE; ++j) BoardA_RxByte(&r->a, r->now, ack[j]);
        }
    }
    if (r->a.online && r->b.online && r->forward) {
        char a[LINK_LINES][LINK_TEXT], b[LINK_LINES][LINK_TEXT];
        Link_Format(&r->a.control.state, true, a);
        Link_Format(&r->b.state, true, b);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(r->a.control.state.d3 == r->b.state.d3 && r->a.control.state.d4 == r->b.state.d4);
    }
}

static void run(Rig *r, uint32_t ms, uint8_t keys, JoyDir joy)
{
    for (uint32_t t = 0; t < ms; ++t) {
        r->now++;
        BoardA_Tick(&r->a, r->now, keys, joy);
        Link_PeerTick(&r->b, r->now);
        if (r->next_tx == r->now) {
            exchange(r);
            r->next_tx += LINK_PERIOD_MS;
        }
    }
}

static void init(Rig *r, uint32_t now)
{
    *r = (Rig){ .now = now, .next_tx = now + 1, .forward = true, .reply = true };
    BoardA_Init(&r->a, now);
    Link_PeerInit(&r->b);
    assert(!r->a.online && !r->b.online);
    run(r, 55, 0, JOY_CENTER);
    assert(r->a.online && r->b.online);
    check_initial(&r->a.control.state);
    check_initial(&r->b.state);
}

static void tap(Rig *r, uint8_t key)
{
    run(r, 50, key, JOY_CENTER);
    run(r, 31, 0, JOY_CENTER);
}

static void long_k1(Rig *r)
{
    run(r, 1002, 1, JOY_CENTER);
    run(r, 31, 0, JOY_CENTER);
}

static uint8_t duty(const Rig *r, unsigned lamp)
{
    const BoardControl *c = &r->a.control;
    if (lamp < 2) return c->duty[lamp];
    return lamp == 2 ? c->state.d3 : c->state.d4;
}

static void expect_lamp(const Rig *r, unsigned lamp)
{
    for (unsigned l = 0; l < 4; ++l) assert(duty(r, l) == (l == lamp ? 100 : 0));
}

static void test_lights(void)
{
    static const unsigned periods[3] = {500, 1000, 2000};
    Rig r;
    init(&r, UINT32_MAX - 900); /* rollover mid-breath */
    LinkState *s = &r.a.control.state;
    for (uint8_t gear = 1; gear <= 3; ++gear) {
        run(&r, 12, 1, JOY_CENTER); /* contact bounce */
        run(&r, 7, 0, JOY_CENTER);
        tap(&r, 1);
        assert(s->gear == gear);
        uint8_t cycles = s->cycles;
        unsigned period = periods[gear - 1];
        run(&r, period / 2 - (r.now - r.a.control.led_at), 0, JOY_CENTER);
        for (unsigned lamp = 0; lamp < 4; ++lamp) {
            expect_lamp(&r, lamp);
            if (lamp < 3) run(&r, period, 0, JOY_CENTER);
        }
        run(&r, period / 2, 0, JOY_CENTER);
        assert(s->cycles == (cycles + 1) % 10);
        expect_lamp(&r, 4);
    }
    tap(&r, 1);
    assert(s->gear == 0);
    run(&r, 2200, 1, JOY_CENTER);
    assert(s->reverse); /* Still held: one reversal, not one every tick. */
    run(&r, 31, 0, JOY_CENTER);
    assert(s->gear == 0 && s->reverse);
    run(&r, 200, 0, JOY_CENTER);
    expect_lamp(&r, 4);
    tap(&r, 1);
    uint8_t cycles = s->cycles;
    run(&r, 250 - (r.now - r.a.control.led_at), 0, JOY_CENTER);
    for (unsigned lamp = 4; lamp > 0; --lamp) {
        expect_lamp(&r, lamp - 1);
        if (lamp > 1) run(&r, 500, 0, JOY_CENTER);
    }
    run(&r, 250 + 3 * 2000, 0, JOY_CENTER);
    assert(s->cycles == (cycles + 6) % 10);
    long_k1(&r);
    assert(s->gear == 1 && !s->reverse);
}

static void test_joystick(void)
{
    JoyFilter f = {0};
    for (int i = 0; i < 80; ++i) assert(BoardA_FilterJoy(&f, 4095, 2100) == JOY_CENTER);
    assert(f.samples == 0);
    for (int i = 0; i < 32; ++i) assert(BoardA_FilterJoy(&f, 1980, 2200 + (i % 3)) == JOY_CENTER);
    assert(f.center_x == 1980 && f.center_y == 2200);
    for (int i = 0; i < 25; ++i) BoardA_FilterJoy(&f, 3200, 300);
    assert(f.direction == JOY_Y_NEG);
    for (int i = 0; i < 25; ++i) BoardA_FilterJoy(&f, 4000, 1200);
    assert(f.direction == JOY_X_POS);
    for (int i = 0; i < 25; ++i) BoardA_FilterJoy(&f, 2100, 2350);
    assert(f.direction == JOY_CENTER);

    Rig r;
    init(&r, 0);
    LinkState *s = &r.a.control.state;
    tap(&r, 2);
    assert(s->joystick && !s->gear);
    run(&r, 4001, 0, JOY_X_POS);
    assert(s->gear == 2 && s->cycles == 1 && s->reverse == 0);
    run(&r, 8001, 0, JOY_X_NEG);
    assert(s->gear == 2 && s->cycles == 9 && s->reverse == 1);
    run(&r, 500, 0, JOY_Y_POS);
    assert(s->gear == 0 && s->cycles == 9 && s->blink == 1 && duty(&r, 0) == 100 && duty(&r, 1) == 100);
    run(&r, 1, 0, JOY_Y_POS);
    expect_lamp(&r, 4);
    run(&r, 500, 0, JOY_Y_NEG);
    assert(s->blink == 2 && s->d3 == 100 && s->d4 == 100);
    run(&r, 1, 0, JOY_Y_NEG);
    expect_lamp(&r, 4);
    run(&r, 1000, 0, JOY_CENTER);
    assert(!s->blink && !s->gear && s->cycles == 9);
    expect_lamp(&r, 4);
}

static void test_servo(void)
{
    Rig r;
    init(&r, 0);
    LinkState *s = &r.a.control.state;
    run(&r, 1100, 2 | 4, JOY_CENTER);
    run(&r, 31, 0, JOY_CENTER);
    assert(!s->servo && !s->joystick);
    tap(&r, 4);
    assert(s->servo && s->angle == 90);
    for (int angle = 100; angle <= 180; angle += 10) {
        tap(&r, 1);
        assert(s->angle == angle);
    }
    for (int angle = 170; angle >= 0; angle -= 10) {
        tap(&r, 1);
        assert(s->angle == angle);
    }
    tap(&r, 1);
    assert(s->angle == 10);
    long_k1(&r);
    assert(r.a.control.scanning);
    assert(s->angle > 10 && s->angle < 90); /* No jump from 10 to 90. */
    run(&r, 445 - (r.now - r.a.control.motion_at), 0, JOY_CENTER);
    assert(s->angle == 90);
    run(&r, 500 - (r.now - r.a.control.motion_at), 0, JOY_CENTER);
    assert(s->angle == 180);
    run(&r, 1000, 0, JOY_CENTER);
    assert(s->angle == 0);
    run(&r, 1000, 0, JOY_CENTER);
    assert(s->angle == 180);
    tap(&r, 2);
    assert(s->joystick && !r.a.control.scanning && s->angle == 90);
    run(&r, 2000, 0, JOY_X_POS);
    assert(s->angle == 180);
    run(&r, 2000, 0, JOY_X_NEG);
    assert(s->angle == 0);
    run(&r, 1, 0, JOY_CENTER);
    assert(s->angle == 90);
    run(&r, 501, 0, JOY_Y_NEG);
    assert(s->angle == 0);
    run(&r, 1000, 0, JOY_Y_NEG);
    assert(s->angle == 180);
    run(&r, 1001, 0, JOY_Y_POS);
    assert(s->angle == 180);
    run(&r, 1000, 0, JOY_Y_POS);
    assert(s->angle == 0);
    assert(s->gear == 0 && s->cycles == 0);
    expect_lamp(&r, 4);
}

static void test_reconnect(void)
{
    for (int fault = 0; fault < 4; ++fault) {
        Rig r;
        init(&r, 0);
        tap(&r, 1);
        run(&r, 200, 0, JOY_CENTER);
        assert(r.b.state.gear == 1);
        if (fault == 0) r.forward = false;
        if (fault == 1) r.reply = false;
        if (fault == 2) r.corrupt = true;
        if (fault == 3) Link_PeerInit(&r.b);
        run(&r, fault == 3 ? 21 : 420, 1, JOY_CENTER);
        assert(!r.a.online && !r.b.online);
        check_initial(&r.a.control.state);
        check_initial(&r.b.state);
        expect_lamp(&r, 4);
        r.reply = r.forward = true;
        r.corrupt = false;
        run(&r, 45, 1, JOY_CENTER);
        assert(r.a.online && r.b.online);
        run(&r, 60, 0, JOY_CENTER);
        check_initial(&r.a.control.state);
        tap(&r, 1);
        assert(r.a.control.state.gear == 1);
    }
    Rig r;
    init(&r, 0);
    tap(&r, 1);
    run(&r, 21, 0, JOY_CENTER);
    assert(r.b.state.gear == 1);
    BoardA_Init(&r.a, r.now); /* A reboots inside the 400ms timeout. */
    run(&r, 40, 0, JOY_CENTER);
    assert(r.a.online && r.b.online);
    check_initial(&r.b.state);
}

static void test_parser(void)
{
    LinkPeer b;
    Link_PeerInit(&b);
    const uint8_t reset[] = {0xA5,1,7,0,0,90,0,0,0,0xF7,0x34,0x5A};
    const uint8_t ready[] = {0xB5,1,7,1,0xD2,0x77,0x5A};
    uint8_t f[LINK_STATE_SIZE], ack[LINK_ACK_SIZE];
    LinkState s = Link_Initial();
    Link_EncodeState(f, 7, false, &s);
    assert(memcmp(f, reset, sizeof reset) == 0);
    assert(!Link_PeerByte(&b, 10, 0x00, ack));
    assert(!Link_PeerByte(&b, 10, 0xA5, ack));
    assert(!Link_PeerByte(&b, 10, 0x01, ack));
    assert(feed_state(&b, 10, reset, ack));
    assert(memcmp(ack, ready, sizeof ready) == 0);
    assert(b.synced && !b.online);
    BoardA a;
    BoardA_Init(&a, 11);
    BoardA_MarkSent(&a, 11); /* pending 0, not 7 */
    for (size_t j = 0; j < LINK_ACK_SIZE; ++j) BoardA_RxByte(&a, 11, ack[j]);
    assert(!a.online);
    s.angle = 183;
    Link_EncodeState(f, 8, true, &s);
    assert(!feed_state(&b, 20, f, ack)); /* correct CRC, invalid field */
    Link_PeerTick(&b, 410);
    assert(!b.synced && !b.online);
}

static void test_data_bus(void)
{
    BoardInputs input = BoardData_ReadInputs();
    assert(input.pressed_keys == 0 && input.joy == JOY_CENTER);

    input = (BoardInputs){ .pressed_keys = 2, .joy = JOY_X_POS };
    BoardData_WriteInputs(&input);
    input.pressed_keys = 4;
    input.joy = JOY_Y_NEG;
    BoardInputs sample = BoardData_ReadInputs();
    assert(sample.pressed_keys == 2 && sample.joy == JOY_X_POS);
    BoardData_WriteInputs(&input);
    sample = BoardData_ReadInputs();
    assert(sample.pressed_keys == 4 && sample.joy == JOY_Y_NEG);

    BoardOutputs output = {
        .state = { .joystick = 1, .servo = 1, .angle = 123 },
        .online = true,
        .duty = { 0, 0 }
    };
    BoardData_WriteOutputs(&output);
    BoardOutputs snapshot = BoardData_ReadOutputs();
    assert(snapshot.online && snapshot.state.angle == 123);
    assert(snapshot.state.joystick && snapshot.state.servo);
    snapshot.state.angle = 12;
    assert(BoardData_ReadOutputs().state.angle == 123); /* No shared alias. */

    output = (BoardOutputs){ .state = { .gear = 2, .angle = 90 },
                             .online = true, .duty = { 23, 45 } };
    BoardData_WriteOutputs(&output);
    snapshot = BoardData_ReadOutputs();
    assert(snapshot.online && snapshot.state.gear == 2 && snapshot.state.angle == 90);
    assert(snapshot.duty[0] == 23 && snapshot.duty[1] == 45);

    output = (BoardOutputs){ .state = Link_Initial() };
    BoardData_WriteOutputs(&output);
    snapshot = BoardData_ReadOutputs();
    assert(!snapshot.online && !snapshot.duty[0] && !snapshot.duty[1]);
    check_initial(&snapshot.state);
    sample = BoardData_ReadInputs();
    assert(sample.pressed_keys == 4 && sample.joy == JOY_Y_NEG); /* Other node untouched. */
}

int main(void)
{
    test_data_bus();
    test_lights();
    test_joystick();
    test_servo();
    test_reconnect();
    test_parser();
    puts("072: static data bus, K1 LED, joystick LED, both servo modes, parser and reset tests passed");
    return 0;
}
