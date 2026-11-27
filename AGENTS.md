# aio-reliquary Repository Guidelines for AI Agents

`aio-reliquary` is a standalone ESP32-C3 application built on the FoloToy AI Passport hardware platform. Do not assume this directory is a Git repository (`git status` is unavailable here).

## Toolchain & Build

- **ESP-IDF**: `v6.1.1` (`source /home/mutong233/.espressif/tools/activate_idf_v6.1.1.sh`)
- **LVGL**: `9.6.0` (symlinked at `components/lvgl -> /home/mutong233/Projects/lvgl-9.6.0`)
- **Standard build, merge & size** (preferred unified script):
  ```bash
  ./tools/build.sh              # builds, merges build/aio-reliquary-full.bin, and optionally imports NVS into build/aio-reliquary-local-with-nvs.bin
  ./tools/build.sh --clean-config  # removes sdkconfig first so Kconfig regenerates from sdkconfig.defaults
  ```
  Manual ESP-IDF steps:
  ```bash
  source /home/mutong233/.espressif/tools/activate_idf_v6.1.1.sh
  idf.py build
  idf.py merge-bin -o aio-reliquary-full.bin   # writes build/aio-reliquary-full.bin
  idf.py size
  ```
- `tools/import_backup_nvs.py` extracts only `nvs` (and non-blank `phy_init`) from `${FOLOTOY_BACKUP_DIR:-$HOME/Documents/FoloToy恢复出厂备份}` and explicitly ignores `cardid`; never share `build/aio-reliquary-local-with-nvs.bin`.
- After changing `sdkconfig.defaults`, pass `--clean-config` (or remove `sdkconfig`) before `idf.py build` so Kconfig regenerates cleanly.
- **Partitions** (`partitions.csv`): `nvs` (`0x9000`, `0x6000`), `phy_init` (`0xF000`, `0x1000`), `factory` (`0x10000`, `0x7D0000`), `user_nvs` (`0x7E0000`, `0x20000` — 128 KB persistent settings/RTC storage preserved across firmware reflashes).
- **Flashing policy**: Never flash automatically without user approval; no prior Flash readback backup is required. `build/aio-reliquary-full.bin` (at `0x0`) is the complete single-file image for blank/full refresh and may reset NVS; use segmented `idf.py flash` to preserve NVS during development.

## Hardware Baseline (`components/bsp/include/bsp_pins.h` is source of truth)

| Subsystem | Hardware / Pins | Critical Rules |
| --- | --- | --- |
| MCU & RAM | ESP32-C3, 8 MB Flash (DIO 80 MHz), **no PSRAM** | ~320 KB internal DRAM shared across LVGL, DMA, audio, and tasks |
| Display | ST7789P3 240×320 RGB565, SPI2 80 MHz (`MOSI=9, SCLK=8, CS=1, DC=20, RST=-1, BL=21`) | `BSP_LCD_INVERT_COLOR=1`; `bsp_display_lvgl.c` masks final flush to `BSP_LVGL_SCREEN_RADIUS=30` px—keep top/bottom UI inset from corners |
| Console | Native USB Serial/JTAG (`GPIO18/19`) | Never enable UART0 TX (`GPIO21` conflicts with backlight PWM) |
| Buttons | 3-key ADC ladder on `GPIO0` / `ADC1_CH0` (10 kΩ ext pull-up) | `UP [0,150)`, `DOWN [150,447)`, `OK [447,1900)`, released ~3300 mV; short 180 ms, long 500 ms. Single ADC1 owner in `bsp_button` |
| Shared I2C0 | `SDA=10, SCL=7` (owned solely by `bsp_i2c`) | ES8311 (`0x18`, 8-bit `0x30` in `esp_codec_dev`) + CW2017 (`0x63`, Wanli 500 mAh profile2). Never create a second I2C0 bus |
| Audio | ES8311 + I2S0 full duplex (`MCLK=6, BCLK=5, WS=3, DOUT=2, DIN=4, PA=-1`) | Always call `bsp_audio_set_format()` before I/O (close/reopen on rate change); `no_dac_ref=true` for mono mic; run blocking PCM I/O in worker tasks only |

## Software Architecture & UI Invariants

- **Layer split**: Reusable drivers stay in `components/bsp/`; app services and UI live in `main/` (`main.c`, `app_settings.c`, `i18n.c`, `time_fmt.c`, `totp_core.c`, `rtc_clock.c`, `battery_service.c`, `sys_stats.c`, `ui/ui_shell.c`, `ui/ui_home.c`, `ui/ui_menu.c`, `ui/app_*.c`).
- **LVGL 9.6.0 & Sysmon**: `CONFIG_LV_USE_BUILTIN_MALLOC=y` (`90112` B) enables `LV_USE_SYSMON` (`PERF` + `MEM` monitors ON by default in the bottom `y=286..320` safe strip). Use `lv_obj_set_hidden()`, `lv_obj_set_scrollable()`, `lv_obj_set_clickable()`, and `lv_obj_set_state()` instead of deprecated `lv_obj_add_flag()` / `lv_obj_clear_flag()`.
- **Themes, Time & i18n**: Supports `24h` (default) / `12h` time format, global Dark/Light mode, 4 accents, 4 Home clock themes (`Minimal`, `Big Digital`, `Analog`, `Orbital`), and EN / ZH-CN / JA via `main/i18n.c`. Always use `ui_*_color()` helpers instead of hardcoded dark colors. App version is set in `CMakeLists.txt` (`PROJECT_VER` = `0.3.1`).
- **Concurrency & lifecycle**:
  - LVGL is not thread-safe; hold `bsp_lvgl_lock()` outside the LVGL task.
  - Button callbacks run in `esp_timer` and must only enqueue messages.
  - On view/app `exit()`, delete all `lv_timer_t` / `lv_anim_t` objects and stop worker tasks (via cancel flag + semaphore handshake) before deleting UI objects or freeing audio buffers. Free canvas pixel buffers in `LV_EVENT_DELETE` so slide-out animations stay valid.
- **Fonts (Sarasa UI SC)**:
  - `font_sarasa_14` & `font_sarasa_18`: ASCII + `EXTRA_CODEPOINTS` + all UTF-8 glyphs scanned from `main/i18n.c` (EN, Simplified Chinese, Japanese). Re-run `tools/gen_font.py --scan-files main/i18n.c` whenever adding new CJK/Kana strings.
  - `font_sarasa_28`: ASCII + `EXTRA_CODEPOINTS`.
  - `font_sarasa_48`: **ONLY** `' '`, `'%'`, `'-'`, `'0'..'9'`, `':'`, `'.'` — never put letters in `font_sarasa_48` labels.
  - `font_sarasa_64`: **ONLY** `' '`, `'0'..'9'`, `':'`.
  - `LV_SYMBOL_*` icons must use `&lv_font_montserrat_14`.

## Reporting

Report `Build`, `Host tests`, `Device tests`, and `Unverified` separately; never equate a clean build with on-device verification.
