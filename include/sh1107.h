// SH1107 128x128 OLED driver (I2C, page-addressed framebuffer) for ESP-IDF.
//
// Target: ESP-IDF >= 5.2 (uses driver/i2c_master.h).
//
// Quick start (driver owns its own I2C bus):
//     sh1107_init(8, 9, 0x3C);   // SDA, SCL, addr (auto-tries 0x3D)
//     sh1107_clear();
//     sh1107_str(0, 0, "Hello");
//     sh1107_flush();            // nothing shows until you flush
//
// Sharing an existing bus with other I2C devices:
//     i2c_master_bus_handle_t bus = ...;       // your already-created bus
//     sh1107_init_bus(bus, 0x3C);
//
// Coordinates: origin top-left, x->right (0..127), y->down (0..127). 1bpp.
// Orientation defaults suit a HiLetgo 1.5" panel (software X-mirror +
// COMSCAN=0xC8 in sh1107.c). If another panel looks mirrored/flipped, see the
// SH1107_SEGREMAP / SH1107_COMSCAN knobs and the README.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#define SH1107_WIDTH  128
#define SH1107_HEIGHT 128
#define SH1107_PAGES  (SH1107_HEIGHT / 8) // 16

// Create and own an I2C bus on I2C_NUM_0, then initialize the panel.
esp_err_t sh1107_init(int sda_gpio, int scl_gpio, uint8_t i2c_addr);

// Initialize the panel on an existing (caller-owned) I2C master bus.
esp_err_t sh1107_init_bus(i2c_master_bus_handle_t bus, uint8_t i2c_addr);

// Framebuffer operations (call sh1107_flush() to push to the panel).
void sh1107_clear(void);
void sh1107_pixel(int x, int y, bool on);
void sh1107_vline(int x, int y0, int y1, bool on);
void sh1107_hline(int y, int x0, int x1, bool on);
void sh1107_char(int x, int y, char c);
void sh1107_str(int x, int y, const char *s);
esp_err_t sh1107_flush(void);
