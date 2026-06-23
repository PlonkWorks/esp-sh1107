#include "sh1107.h"
#include "font5x7.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "sh1107";

// If the image is mirrored or upside-down, flip these:
//   segment remap:  0xA0 (normal) <-> 0xA1 (reversed)  -- horizontal mirror
//   common scan:    0xC0 (normal) <-> 0xC8 (reversed)  -- vertical flip
#define SH1107_SEGREMAP 0xA0
#define SH1107_COMSCAN  0xC8

#define I2C_TIMEOUT_MS 100

static i2c_master_bus_handle_t s_bus;   // not owned when using sh1107_init_bus()
static i2c_master_dev_handle_t s_dev;
static uint8_t s_fb[SH1107_WIDTH * SH1107_PAGES]; // 1 byte = 8 vertical px

static esp_err_t cmd(uint8_t c) {
    uint8_t buf[2] = {0x00, c}; // control byte 0x00 = command
    return i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

esp_err_t sh1107_init_bus(i2c_master_bus_handle_t bus, uint8_t i2c_addr) {
    s_bus = bus;

    // Scan the whole bus so we can see exactly what (if anything) responds.
    ESP_LOGI(TAG, "I2C scan:");
    int found_count = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(s_bus, a, 50) == ESP_OK) {
            ESP_LOGI(TAG, "  device at 0x%02X", a);
            found_count++;
        }
    }
    if (found_count == 0)
        ESP_LOGE(TAG, "  nothing responded (check wiring/power/pullups)");

    // Use the hinted address if it ACKs, otherwise try the alternate (0x3C/0x3D).
    uint8_t cand[2] = {i2c_addr, (uint8_t)(i2c_addr == 0x3C ? 0x3D : 0x3C)};
    uint8_t addr = 0;
    for (int i = 0; i < 2; i++) {
        if (i2c_master_probe(s_bus, cand[i], I2C_TIMEOUT_MS) == ESP_OK) {
            addr = cand[i];
            break;
        }
    }
    if (addr == 0) {
        ESP_LOGE(TAG, "no OLED ACK at 0x%02X or 0x%02X", cand[0], cand[1]);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_LOGI(TAG, "OLED found at 0x%02X", addr);

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    esp_err_t err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) return err;

    static const uint8_t init[] = {
        0xAE,             // display off
        0xD5, 0x51,       // clock divide / osc freq
        0x81, 0x4F,       // contrast
        0xAD, 0x8A,       // DC-DC control: internal charge pump on (try 0x8B if blank)
        SH1107_SEGREMAP,  // segment remap
        SH1107_COMSCAN,   // common output scan direction
        0xDC, 0x00,       // display start line = 0
        0xD3, 0x00,       // display offset = 0
        0xD9, 0x22,       // pre-charge period
        0xDB, 0x35,       // VCOMH deselect level
        0xA8, 0x7F,       // multiplex ratio = 128
        0xA4,             // output follows RAM
        0xA6,             // normal (non-inverted)
    };
    for (size_t i = 0; i < sizeof(init); i++) {
        err = cmd(init[i]);
        if (err != ESP_OK) return err;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    sh1107_clear();
    err = sh1107_flush();
    if (err != ESP_OK) return err;
    return cmd(0xAF); // display on
}

esp_err_t sh1107_init(int sda_gpio, int scl_gpio, uint8_t i2c_addr) {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = sda_gpio,
        .scl_io_num = scl_gpio,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);
    if (err != ESP_OK) return err;
    return sh1107_init_bus(bus, i2c_addr);
}

void sh1107_clear(void) { memset(s_fb, 0, sizeof(s_fb)); }

void sh1107_pixel(int x, int y, bool on) {
    if (x < 0 || x >= SH1107_WIDTH || y < 0 || y >= SH1107_HEIGHT) return;
    x = SH1107_WIDTH - 1 - x; // this panel reads horizontally mirrored; undo it
    uint8_t *p = &s_fb[(y / 8) * SH1107_WIDTH + x];
    uint8_t mask = 1 << (y & 7);
    if (on) *p |= mask; else *p &= ~mask;
}

void sh1107_vline(int x, int y0, int y1, bool on) {
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++) sh1107_pixel(x, y, on);
}

void sh1107_hline(int y, int x0, int x1, bool on) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    for (int x = x0; x <= x1; x++) sh1107_pixel(x, y, on);
}

void sh1107_char(int x, int y, char c) {
    if (c < FONT_FIRST_CHAR || c > FONT_LAST_CHAR) c = '?';
    const uint8_t *glyph = font5x7[c - FONT_FIRST_CHAR];
    for (int col = 0; col < FONT_WIDTH; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++)
            if (bits & (1 << row)) sh1107_pixel(x + col, y + row, true);
    }
}

void sh1107_str(int x, int y, const char *s) {
    for (; *s; s++) {
        sh1107_char(x, y, *s);
        x += FONT_WIDTH + 1; // 1px spacing
    }
}

esp_err_t sh1107_flush(void) {
    uint8_t line[1 + SH1107_WIDTH];
    line[0] = 0x40; // control byte 0x40 = data stream
    for (int page = 0; page < SH1107_PAGES; page++) {
        esp_err_t err = cmd(0xB0 | page); // set page address
        if (err != ESP_OK) return err;
        if ((err = cmd(0x00)) != ESP_OK) return err; // lower column = 0
        if ((err = cmd(0x10)) != ESP_OK) return err; // higher column = 0
        memcpy(&line[1], &s_fb[page * SH1107_WIDTH], SH1107_WIDTH);
        err = i2c_master_transmit(s_dev, line, sizeof(line), I2C_TIMEOUT_MS);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}
