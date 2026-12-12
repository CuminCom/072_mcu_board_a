#include "oled_status.h"
#include "board_data.h"
#include <string.h>

enum { SSD1306_WIDTH = 128, PAGES = 8, OLED_RETRY_MS = 250 };

/* Small 5x7 font: only the glyphs required by the six status lines. */
static const uint8_t glyphs[95][5] = {
    ['0' - ' '] = {0x3E,0x51,0x49,0x45,0x3E}, ['1' - ' '] = {0x00,0x42,0x7F,0x40,0x00},
    ['2' - ' '] = {0x42,0x61,0x51,0x49,0x46}, ['3' - ' '] = {0x21,0x41,0x45,0x4B,0x31},
    ['4' - ' '] = {0x18,0x14,0x12,0x7F,0x10}, ['5' - ' '] = {0x27,0x45,0x45,0x45,0x39},
    ['6' - ' '] = {0x3C,0x4A,0x49,0x49,0x30}, ['7' - ' '] = {0x01,0x71,0x09,0x05,0x03},
    ['8' - ' '] = {0x36,0x49,0x49,0x49,0x36}, ['9' - ' '] = {0x06,0x49,0x49,0x29,0x1E},
    [':' - ' '] = {0x00,0x36,0x36,0x00,0x00}, ['A' - ' '] = {0x7E,0x11,0x11,0x11,0x7E},
    ['C' - ' '] = {0x3E,0x41,0x41,0x41,0x22}, ['D' - ' '] = {0x7F,0x41,0x41,0x22,0x1C},
    ['E' - ' '] = {0x7F,0x49,0x49,0x49,0x41}, ['G' - ' '] = {0x3E,0x41,0x49,0x49,0x7A},
    ['K' - ' '] = {0x7F,0x08,0x14,0x22,0x41}, ['L' - ' '] = {0x7F,0x40,0x40,0x40,0x40},
    ['N' - ' '] = {0x7F,0x04,0x08,0x10,0x7F}, ['S' - ' '] = {0x46,0x49,0x49,0x49,0x31},
    ['Y' - ' '] = {0x07,0x08,0x70,0x08,0x07}, ['a' - ' '] = {0x20,0x54,0x54,0x54,0x78},
    ['c' - ' '] = {0x38,0x44,0x44,0x44,0x20}, ['e' - ' '] = {0x38,0x54,0x54,0x54,0x18},
    ['g' - ' '] = {0x0C,0x52,0x52,0x52,0x3E}, ['i' - ' '] = {0x00,0x44,0x7D,0x40,0x00},
    ['j' - ' '] = {0x20,0x40,0x44,0x3D,0x00}, ['k' - ' '] = {0x7F,0x10,0x28,0x44,0x00},
    ['l' - ' '] = {0x00,0x41,0x7F,0x40,0x00}, ['m' - ' '] = {0x7C,0x04,0x18,0x04,0x78},
    ['n' - ' '] = {0x7C,0x08,0x04,0x04,0x78}, ['o' - ' '] = {0x38,0x44,0x44,0x44,0x38},
    ['r' - ' '] = {0x7C,0x08,0x04,0x04,0x08}, ['s' - ' '] = {0x48,0x54,0x54,0x54,0x20},
    ['t' - ' '] = {0x04,0x3F,0x44,0x40,0x20}, ['v' - ' '] = {0x1C,0x20,0x40,0x20,0x1C},
    ['y' - ' '] = {0x0C,0x50,0x50,0x50,0x3C},
};

static I2C_HandleTypeDef *oled_i2c;             //指向一个I2C句柄结构体，用于管理和配置I2C外设的操作。
static uint8_t address, dirty, next_page;
static uint8_t probe_addr = 0x78;
static bool display_on;
static uint32_t last_poll;
static uint16_t wait_ms = 80;
static char shown[LINK_LINES][LINK_TEXT];

static bool send(uint8_t addr, uint8_t control, uint8_t *bytes, uint16_t len)
{
    /*
     * Let HAL handle the bus state.  On STM32F1 the BUSY flag can linger
     * briefly after a transfer; rejecting the next command makes every
     * page refresh fail even though the bus is usable.
     */
    return HAL_I2C_Mem_Write(oled_i2c, addr, control, I2C_MEMADD_SIZE_8BIT, bytes, len, 8) == HAL_OK;
}

/**
 * @brief 初始化OLED显示屏
 * @param addr OLED的I2C地址
 * @return 如果初始化成功返回true，否则返回false
 */
static bool start(uint8_t addr)
{
    uint8_t init[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0, 0x40, 0x8D, 0x14,
                      0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x8F, 0xD9, 0xF1,
                      0xDB, 0x40, 0xA4, 0xA6};
    return send(addr, 0x00, init, sizeof init);
}

static bool set_display(bool on)
{
    uint8_t command = on ? 0xAF : 0xAE;
    return send(address, 0x00, &command, 1);
}

static bool draw(uint8_t page, const char *text)
{
    uint8_t data[SSD1306_WIDTH] = {0};
    for (uint8_t i = 0; i < LINK_TEXT - 1 && text[i]; ++i) {
        unsigned char ch = text[i];
        if (ch >= ' ' && ch <= '~') memcpy(data + 4 + 7u * i, glyphs[ch - ' '], 5);
    }
    uint8_t commands[] = { (uint8_t)(0xB0u | page), 0x00, 0x10 };
    return send(address, 0x00, commands, sizeof commands) &&
           send(address, 0x40, data, sizeof data);
}

void OledStatus_Init(I2C_HandleTypeDef *i2c)
{
    oled_i2c = i2c;
    address = 0;
    dirty = 0;
    next_page = 0;
    probe_addr = 0x78;
    display_on = false;
    last_poll = 0;
    wait_ms = 80;
    memset(shown, 0, sizeof shown);
}

/**
 * @brief OLED状态轮询函数
 * @param now 当前时间戳
 * @note 该函数应定期调用，以更新OLED显示的状态信息。
 */
void OledStatus_Poll(uint32_t now)
{
    if (now - last_poll < wait_ms) return;
    last_poll = now;
    if (!address) {
        if (start(probe_addr)) address = probe_addr;
        else {
            probe_addr ^= 2u;
            wait_ms = OLED_RETRY_MS;
            return;
        }
        dirty = 0xFF;
        display_on = false;
    }

    char lines[LINK_LINES][LINK_TEXT];
    BoardOutputs output = BoardData_ReadOutputs();
    Link_Format(&output.state, output.online, lines);
    for (uint8_t i = 0; i < LINK_LINES; ++i) {
        if (strcmp(lines[i], shown[i]) != 0) dirty |= 1u << (i + 1u);
    }
    /* Refresh the communication marker first, then round-robin the other lines. */
    uint8_t page = (dirty & (1u << 6)) ? 6 : next_page;
    if (dirty != 0) {
        for (uint8_t i = 0; i < PAGES && !(dirty & (1u << page)); ++i) page = (page + 1u) % PAGES;
        const char *text = page > 0 && page < 7 ? lines[page - 1u] : "";
        if (!draw(page, text)) {
            address = 0;
            wait_ms = OLED_RETRY_MS;
            return;
        }
        if (page > 0 && page < 7) strcpy(shown[page - 1u], text);
        dirty &= (uint8_t)~(1u << page);
        next_page = (page + 1u) % PAGES;
    }

    /*
     * Keep the panel blank while the first complete frame is transferred.
     * SSD1306 GDDRAM is not guaranteed to be zero after power-up; enabling
     * the panel before all eight pages are written produces random pixels and
     * a visible flashing/garbled screen.
     */
    if (!display_on && dirty == 0) {
        if (!set_display(true)) {
            address = 0;
            wait_ms = OLED_RETRY_MS;
            return;
        }
        display_on = true;
    }
    wait_ms = 5;
}
