# esp-sh1107

A small, self-contained **ESP-IDF** driver for SH1107-based **128×128 I²C OLEDs**
(e.g. the HiLetgo 1.5" module). Framebuffer-based, with a 5×7 font and basic
drawing primitives. Uses the modern `driver/i2c_master.h` API.

- **Target:** ESP-IDF ≥ 5.2 (any chip with the I²C master driver)
- **Footprint:** one `.c`, two headers, a 2 KB framebuffer
- **No extra deps** beyond `esp_driver_i2c`

## Install

### Option A — Component Manager (git dependency)

In your project's main component manifest (`main/idf_component.yml`, or
`src/idf_component.yml` under PlatformIO):

```yaml
dependencies:
  sh1107:
    git: https://github.com/manorastroman/esp-sh1107.git
    version: "main"        # or a release tag like "1.0.0"
```

It's fetched into `managed_components/` on the next build.

### Option B — Git submodule

```bash
git submodule add https://github.com/manorastroman/esp-sh1107.git components/sh1107
```

ESP-IDF (and PlatformIO's IDF build) auto-discovers components in `components/`.

> For `framework = espidf` under PlatformIO, use the mechanisms above — not
> `lib_deps` (that's the Arduino LDF path and conflicts with IDF components).

## Quick start

```c
#include "sh1107.h"

void app_main(void) {
    sh1107_init(8, 9, 0x3C);      // SDA=GPIO8, SCL=GPIO9, addr (auto-tries 0x3D)
    sh1107_clear();
    sh1107_str(0, 0, "Hello, OLED!");
    sh1107_hline(10, 0, 127, true);
    sh1107_flush();               // nothing shows until you flush
}
```

### Sharing an I²C bus with other devices

`sh1107_init()` creates and owns a bus on `I2C_NUM_0`. If your project already
has an I²C bus (other sensors, etc.), pass it in instead:

```c
i2c_master_bus_handle_t bus = /* your existing bus */;
sh1107_init_bus(bus, 0x3C);
```

## API

| Function | Notes |
|---|---|
| `esp_err_t sh1107_init(int sda, int scl, uint8_t addr)` | Create+own `I2C_NUM_0`, then init. |
| `esp_err_t sh1107_init_bus(i2c_master_bus_handle_t bus, uint8_t addr)` | Init on an existing bus. |
| `void sh1107_clear(void)` | Clear framebuffer (not panel until flush). |
| `void sh1107_pixel(int x, int y, bool on)` | One pixel, bounds-checked. |
| `void sh1107_vline(int x, int y0, int y1, bool on)` | Vertical line. |
| `void sh1107_hline(int y, int x0, int x1, bool on)` | Horizontal line. |
| `void sh1107_char(int x, int y, char c)` | One 5×7 glyph at pixel (x,y). |
| `void sh1107_str(int x, int y, const char *s)` | String; 6 px/char. |
| `esp_err_t sh1107_flush(void)` | Push the whole framebuffer to the panel. |

Both `init` functions probe the bus, log what they find, and accept the alternate
of `0x3C`/`0x3D` if the hinted address doesn't ACK. Returns `ESP_ERR_NOT_FOUND`
if no panel responds.

Constants: `SH1107_WIDTH` (128), `SH1107_HEIGHT` (128), `SH1107_PAGES` (16).
Coordinates: origin top-left, x→right, y→down, 1 bit/pixel.

## Panel orientation

Tuned for the HiLetgo 1.5" panel: `SH1107_COMSCAN = 0xC8` plus a software
horizontal mirror in `sh1107_pixel()`. If a different panel looks wrong, adjust
in `sh1107.c`:

| Symptom | Fix |
|---|---|
| Upside-down | toggle `SH1107_COMSCAN` (`0xC0` ↔ `0xC8`) |
| Mirrored L-R | toggle `SH1107_SEGREMAP` (`0xA0` ↔ `0xA1`), or remove the `x = SH1107_WIDTH-1-x;` line in `sh1107_pixel()` |
| Shifted N columns | adjust the display-offset byte (`0xD3`) in the init sequence |
| Blank but ACKs | charge pump: try `0xAD,0x8B` instead of `0xAD,0x8A` |

## Limitations

- `sh1107_flush()` always sends the full framebuffer (~2 KB) — no partial updates.
- Single-instance (static framebuffer); one panel per firmware.
- Not thread-safe; draw/flush from one task.

## License

MIT — see [LICENSE](LICENSE).
