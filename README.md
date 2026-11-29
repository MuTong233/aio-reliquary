<p align="right">
  <strong>English</strong> · <a href="README.zh_CN.md">简体中文</a> · <a href="README.ja.md">日本語</a>
</p>

# aio-reliquary

Standalone ESP32-C3 handheld instrument UI firmware built on the **FoloToy AI Passport** hardware platform using **ESP-IDF v6.1.1** and **LVGL 9.6.0**.

> [!IMPORTANT]
> **Copyright & Non-Commercial Notice (*Arknights* Assets)**
>
> This repository is an **unofficial, non-commercial fan project** and is **not** affiliated with or endorsed by Hypergryph, Studio Montagne, or Yostar.
>
> It includes copyrighted game resources from ***Arknights* (《明日方舟》 / アークナイツ)** — specifically **Rosmontis (`391_rosmon`)** pre-rendered Spine 3.8 chibi sprites (`main/pet_rosmon_sprites.*`), the **`2025#sale#4` (*Weightless Dream*)** dynamic illustration (`main/showcase_rosmon_data.*`), and localized PRTS dossier/voice-line text (`main/i18n.c`, `main/ui/app_pets.c`, `main/ui/app_showcase.c`).
>
> All rights to *Arknights* characters, artwork, animations, and lore belong to **© Hypergryph (上海鹰角网络科技有限公司) / Studio Montagne / Yostar**. **Commercial use of these assets or firmware builds containing them is strictly prohibited.**

## Features & UI Architecture

- **Persistent Shell & Status Bar** (`main/ui/ui_shell.c`):
  - Top status bar (`240×40`, inset from the 30 px rounded display corners) showing the active view/clock, recording indicator pill (`REC`), and color-coded battery icon + SOC%.
  - Clipped center viewport (`240×246`) with smooth horizontal slide transitions between the Home Screen, App Menu, and active applications.
  - Bottom `240×34` strip dedicated to LVGL's built-in **Sysmon** overlay (`PERF` FPS/CPU% + `MEM` heap/fragmentation) when enabled, or contextual button hints when Sysmon is off.
- **Scrollable Multi-Page Home Screen** (`main/ui/ui_home.c`):
  - **Page 1 — Clockface (4 Themes)**: `Minimal`, `Big Digital`, `Analog` (simulated dial + 3 hands), and `Orbital` (concentric dual rings). Double-click `OK` on Page 1 to cycle themes live.
  - **Page 2 — Desk Calendar**: Large day number, weekday/month, 7-day week strip highlighting today, and month progress bar.
  - **Page 3 — Personal Card, Mood & Pet Status**: Owner profile card (`Name`, `Title`, `Contact` / custom note provisioned via `host/reliquary_bt.py profile get|set`), live colored Mood badge (`Mood` app), and active companion character Trust & 4-bar vitals (`Split` / `Card` / `Pet` layouts).
  - **Page 4 — Power & Audio Glance**: CW2017 battery SOC arc gauge with mV readout alongside CW2017 and ES8311 status tiles.
- **Scrollable Animated Application Menu & 15 Apps** (`main/ui/ui_menu.c`):
  - **Calendar** (`app_calendar.c`): Interactive monthly `lv_calendar` grid with month stepping and quick jump to today.
  - **Recorder** (`app_recorder.c`): 12-bar live VU visualizer, 2.5 s 16 kHz ES8311 microphone recording with session playback, C5→E5→G5 test chime, and inline volume control.
  - **MIDI Player** (`app_midi.c`): iPod-style Now Playing / Playlist / Info player backed by a 12-voice polyphonic piano synthesizer (`22,050 Hz` ES8311 playback) with Casio CTK-230 `Piano1` wavetable, 15 embedded MIDI tracks, 12-bar spectrum visualizer, and inline volume control.
  - **Gallery** (`app_gallery.c`): `120×160` LUT-accelerated RGB565 `lv_canvas` featuring 8 artworks (Aurora Wave, Metaballs, Sunset Grid, Starfield, Matrix Rain, Ember Fire, Mandelbrot, Color Bars) with **double-click `OK` fullscreen toggle** (`240×320`).
  - **Stopwatch** (`app_stopwatch.c`): Microsecond-accurate `esp_timer` `MM:SS.d` timer, start/pause, up to 4 laps, and scrollable lap list.
  - **Countdown** (`app_countdown.c`): Focus timer with 11 presets (`1m–60m`) plus custom `MM:SS` picker, arc ring, and ES8311 alarm chime.
  - **Dice** (`app_dice.c`): Visual d6 pip die + multi-die polyhedral roller (`d4`–`d100`, `1–4` dice) with roll animation and history.
  - **Pong** (`app_pong.c`): Low-latency arcade Pong vs CPU (`UP`/`DOWN` hold paddle control, first to 7).
  - **TOTP 2FA** (`app_totp.c`, `totp_store.c`): RFC 6238 SHA-1 6/8-digit authenticator backed by persistent `user_nvs` secret storage (with Base32 support for BLE provisioning) and 30 s countdown bar.
  - **Pets** (`app_pets.c`): Stage 4 **Rosmontis (`391_rosmon`)** virtual deskpet featuring 62 pre-rendered Spine 3.8 chibi sprite frames (`Relax`, `Interact`, `Move`, `Sit`, `Sleep`), hunger/thirst/mood/energy/trust gameplay, NVS persistence, localized PRTS Wiki voice lines, and BLE Pet Beacon advertising.
  - **Showcase** (`app_showcase.c`): Full-screen `240×320` 2× SSAA Dual-LOD live dynamic illustration of Rosmontis (`2025#sale#4` — *Weightless Dream*) with stationary Bayer texture smoothing, `~22.7 FPS` temporal sub-frame interpolation, streaming bilinear zoom (`Full` / `Mid` / `Focus` / `Close`), multi-dialog PRTS dossier cards (`1/2` & `2/2`), and July 6 birthday notice.
  - **Documents** (`app_documents.c`, `doc_rosmon_data.c`): Localized PRTS Wiki archive reader containing 8 Rosmontis operator profiles, medical/clinical notes, Elite Operator files, promotion record, and `"Notes"` module story with manual or auto-scroll reading.
  - **Mood** (`app_mood.c`, `profile_store.c`): Select from 8 colored mood presets, toggle Home Page 3 layout (`Split` / `Card` / `Pet`) and detail line (`Note` / `Handle`), and preview live changes synced with BLE `profile get`/`set`.
  - **System** (`app_system.c`): 4 scrollable telemetry & diagnostic cards (Perf & Memory, CW2017 Battery, Live GPIO0 Button ADC Monitor, and Render Benchmark).
  - **Settings & Host BLE** (`app_settings.c`, `net_service.c`, `bt_service.c`, `host/`): Persistent `user_nvs` (128 KB) configuration for Brightness, Volume, Dark/Light Theme, Accent Color, Clockface Theme, `24h`/`12h` Time Format, Language (`English` / `简体中文` / `日本語` rendered in **Sarasa Gothic**), Sysmon Overlay, Status Bar Title/Time Cycle, Time, Date, UTC+/- Timezone, Daylight (`+1h`), Auto/Manual NTP calibration, Wi-Fi STA + NimBLE BLE 5.0 coexistence with SN HMAC-SHA256 authentication (plus `host/reliquary_bt.py` CLI & `host/reliquary_web_bt.html` Web Bluetooth companion), Auto-Dim, extended non-clipping About cards (`v0.7.0`), and Reset Defaults.

## Controls

The hardware provides three ADC-ladder buttons (`UP`, `DOWN`, `OK`):

| View | `UP` / `DOWN` | `OK` Click | `OK` Double-Click | `OK` Long Press (500 ms) |
| --- | --- | --- | --- | --- |
| Home Screen | Scroll between 4 Home subpages | Open App Menu | Jump to Clockface (Page 1) | — |
| App Menu | Scroll through 15 apps | Launch selected app | — | Return to Home Screen |
| Apps | App navigation / value edit | Primary action / confirm | Secondary action (where supported) | Return to App Menu |

## Hardware Summary

Source of truth: [`components/bsp/include/bsp_pins.h`](components/bsp/include/bsp_pins.h)

| Subsystem | Hardware / Pins | Notes |
| --- | --- | --- |
| MCU & Memory | ESP32-C3, 8 MB Flash (DIO 80 MHz), no PSRAM | ~320 KB internal DRAM |
| Display | ST7789P3 240×320 RGB565, SPI2 80 MHz (`MOSI=9, SCLK=8, CS=1, DC=20, RST=-1, BL=21`) | `BSP_LCD_INVERT_COLOR=1`, 30 px rounded corner mask |
| Buttons | 3-key resistor ladder on `GPIO0 / ADC1_CH0` | 10 kΩ external pull-up; `UP` / `DOWN` / `OK` |
| Shared I2C0 | `SDA=10, SCL=7` | ES8311 (`0x18`) + CW2017 fuel gauge (`0x63`) |
| Audio | ES8311 + I2S0 full duplex (`MCLK=6, BCLK=5, WS=3, DOUT=2, DIN=4`) | 16 kHz 16-bit mono PCM |
| Console | Native USB Serial/JTAG (`GPIO18/19`) | Do not use UART0 TX (`GPIO21` drives backlight) |

## Build & Vendor NVS Import

Use the unified build script from the repository root:

```bash
./tools/build.sh
```

Options:
- `./tools/build.sh --clean-config` — remove `sdkconfig` and regenerate from `sdkconfig.defaults` before building.
- `./tools/build.sh --no-nvs-import` — skip importing NVS from a vendor backup.
- `./tools/build.sh --backup-dir <dir>` — override the backup directory (defaults to `${FOLOTOY_BACKUP_DIR:-$HOME/Documents/FoloToy恢复出厂备份}`).

### Outputs

1. **`build/aio-reliquary-full.bin`** — clean, shareable single-file `0x0` image (`bootloader` + `partition-table` + `aio-reliquary`).
2. **`build/aio-reliquary-local-with-nvs.bin`** *(generated only when a vendor `*-full-flash.bin` dump is found)* — local-only `0x0` image that also embeds the `nvs` partition (and non-blank `phy_init`) extracted from the newest dump via `tools/import_backup_nvs.py`. The vendor `cardid` (`folotoy-key`) partition is intentionally ignored.

> **Security note:** Never share or commit `build/aio-reliquary-local-with-nvs.bin`, `build/imported/`, or vendor backup files. Keep `build/aio-reliquary-full.bin` for sharing and use segmented `idf.py flash` during iterative development if you want to preserve live device NVS settings.

### Manual Flashing

```bash
# Preserves existing NVS / PHY data on the device:
idf.py -p /dev/ttyACM0 flash monitor

# Full 0x0 flash (clean image):
python -m esptool --chip esp32c3 -p /dev/ttyACM0 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 build/aio-reliquary-full.bin
```

## Directory Structure

```text
aio-reliquary/
├── AGENTS.md                 # Repository guidelines for AI assistants
├── CMakeLists.txt
├── partitions.csv            # nvs (24 KB), phy_init (4 KB), factory (0x7D0000), user_nvs (128 KB)
├── sdkconfig.defaults        # ESP32-C3, 8 MB DIO, LVGL 9.6 + Sysmon defaults
├── components/
│   ├── bsp/                  # Reusable board support drivers (display, LVGL, audio, ADC keys, I2C, battery)
│   └── lvgl/                 # Symlink to LVGL 9.6.0
├── host/
│   ├── README.md             # Companion BLE CLI & Web Bluetooth documentation
│   ├── reliquary_bt.py       # Interactive Rich CLI & JSON automation tool over BLE 5.0
│   ├── reliquary_web_bt.html # Zero-install Chrome/Edge Web Bluetooth companion UI
│   └── requirements.txt      # Host Python dependencies (bleak, rich)
├── main/
│   ├── main.c                # App initialization & button/tick timers
│   ├── app_settings.[ch]     # 128 KB user_nvs settings, timezone/DST & accent themes
│   ├── rtc_clock.[ch]        # Internal RTC clock & user_nvs persistence
│   ├── time_fmt.[ch]         # Pure-C 12h/24h time formatting helpers
│   ├── totp_core.[ch]        # Pure-C RFC 6238 TOTP & Base32 helpers
│   ├── totp_store.[ch]       # Persistent user_nvs TOTP secret storage
│   ├── bt_proto.[ch]         # Pure-C framed BLE packet codec & HMAC-SHA256 auth
│   ├── bt_service.[ch]       # NimBLE GATT server & Pet Beacon advertising
│   ├── net_service.[ch]      # Wi-Fi STA & NTP time calibration service
│   ├── battery_service.[ch]  # Background CW2017 polling task
│   ├── sys_stats.[ch]        # FreeRTOS CPU/heap/DMA/uptime sampler
│   ├── midi_*.[ch]           # Chiptune MIDI parser & synthesizer
│   ├── pet_*.[ch]            # Rosmontis deskpet state machine & sprite frames
│   ├── showcase_*.[ch]       # Dual-LOD dynamic Showcase asset & renderer
│   ├── fonts/                # Sarasa UI SC rasterized C fonts (14/18/28/48/64)
│   └── ui/                   # Shell, Home pages, App Menu, and 13 applications
├── tests/
│   ├── test_*.c              # Pure-C host unit tests (TOTP, time, MIDI, Pet, Showcase, BLE proto)
│   └── test_host_bt.py       # Host Python BLE CLI & protocol unit tests
└── tools/
    ├── build.sh              # Build, merge, verify, and optional NVS backup import
    ├── import_backup_nvs.py  # Extracts NVS/PHY from vendor *-full-flash.bin dumps
    ├── gen_font.py           # TrueType -> LVGL 9.6 4bpp font generator
    └── pack_showcase_rosmon.py # Showcase asset packer
```

## License & Copyright

- **Firmware & Host Tools**: Licensed under the **GNU General Public License v3.0** ([`LICENSE`](LICENSE)). Any modified or redistributed firmware (including compiled binaries) must be accompanied by its corresponding source code under GPL-3.0.
- **Non-Commercial Asset Notice**: Copyrighted *Arknights* game assets (`main/pet_rosmon_sprites.*`, `main/showcase_rosmon_data.*`, and PRTS text) and third-party media assets are **excluded** from GPL-3.0 and are strictly for **non-commercial fan/personal use**. See [`NOTICE`](NOTICE) for full details.
