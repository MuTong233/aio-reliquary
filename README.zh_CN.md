<p align="right">
  <a href="README.md">English</a> · <strong>简体中文</strong> · <a href="README.ja.md">日本語</a>
</p>

# aio-reliquary

基于 **FoloToy AI Passport** 硬件平台、采用 **ESP-IDF v6.1.1** 与 **LVGL 9.6.0** 构建的独立 ESP32-C3 掌上仪器 UI 固件。

> [!IMPORTANT]
> **版权与非商业用途声明（《明日方舟》游戏素材）**
>
> 本项目为**非官方、非商业性质的同人爱好者项目**，与鹰角网络（Hypergryph）、Studio Montagne 或悠星（Yostar）无任何官方关联或授权关系。
>
> 本仓库包含来自游戏 **《明日方舟》（*Arknights*）** 的受版权保护素材——包括**迷迭香（Rosmontis / `391_rosmon`）** 预渲染 Spine 3.8 Q 版精灵帧（`main/pet_rosmon_sprites.*`）、**`2025#sale#4`（*《轻盈一梦》*）** 动态立绘（`main/showcase_rosmon_data.*`），以及本地化 PRTS 档案与语音台词文本（`main/i18n.c`、`main/ui/app_pets.c`、`main/ui/app_showcase.c`）。
>
> 《明日方舟》相关角色、美术立绘、动画及世界观设定之全部版权均归 **© 上海鹰角网络科技有限公司（Hypergryph） / Studio Montagne / Yostar** 所有。**严禁将上述素材或包含该素材的固件用于任何商业用途。**

## 功能特性与 UI 架构

- **常驻外壳与状态栏**（`main/ui/ui_shell.c`）：
  - 顶部状态栏（`240×40`，避开 30 px 圆角屏幕拐角内缩布局）显示当前视图/时钟、录音状态指示胶囊（`REC`）以及带电量百分比和分色图标的电池状态。
  - 裁剪后的中心视口（`240×246`），在主屏幕、应用菜单与各应用之间提供平滑横向滑动切换过渡。
  - 底部 `240×34` 区域在开启时专用于显示 LVGL 内置 **Sysmon** 监控条（`PERF` 帧率/CPU 占用率 + `MEM` 堆内存/碎片率），关闭时显示上下文按键提示。
- **可滚动多页主屏幕**（`main/ui/ui_home.c`）：
  - **第 1 页 — 表盘（4 种主题）**：`极简数字`（`Minimal`）、`大号数字`（`Big Digital`）、`模拟指针`（`Analog`，带表盘刻度与三针）以及 `双环星轨`（`Orbital`，同心双环）。在第 1 页双击 `OK` 可实时切换表盘主题。
  - **第 2 页 — 桌面日历**：大号日期数字、星期/月份、高亮今日的 7 天周条以及本月进度条。
  - **第 3 页 — 个人名片、心情与桌宠状态**：展示主人名片（可通过 `host/reliquary_bt.py profile get|set` 获取或更新姓名、头衔、联系方式与签名）、彩色心情徽章以及当前角色信赖度与四维状态条，可在 **心情卡片（Mood）** 中切换 `双卡分栏` / `名片优先` / `桌宠优先` 版式。
  - **第 4 页 — 电源与音频概览**：CW2017 电池电量圆弧仪表与毫伏（mV）读数，并列显示 CW2017 与 ES8311 状态卡片。
- **带动画的可滚动应用菜单与 15 款内置应用**（`main/ui/ui_menu.c`）：
  - **日历**（`app_calendar.c`）：可交互月历 `lv_calendar` 网格，支持按月翻页与双击 `OK` 快速跳转年月。
  - **录音机**（`app_recorder.c`）：12 段实时音量柱（VU）可视化、基于 ES8311 麦克风的 4 s 16 kHz IMA-ADPCM 录音与回放、C5→E5→G5 测试提示音以及页内音量调节。
  - **MIDI 音乐**（`app_midi.c`）：iPod 风格播放器（播放 / 歌单 / 自动滚动背景简介），搭载 Casio CTK-230 `Piano1` 波表 12 复音钢琴合成器（`22,050 Hz` ES8311 播放）、15 首内置 MIDI 乐曲、12 段频谱可视化与页内音量调节。
  - **画廊**（`app_gallery.c`）：基于 `120×160` 查找表加速的 RGB565 `lv_canvas`，内置 8 种程序化视觉作品（极光波、融球、日落网格、星空、代码雨、余烬火焰、曼德博分形、彩条），支持**双击 `OK` 全屏切换**（`240×320`）。
  - **秒表**（`app_stopwatch.c`）：微秒级精度 `esp_timer` 计时器（`MM:SS.d`），支持开始/暂停、最多 4 组计次及可滚动计次列表。
  - **倒计时**（`app_countdown.c`）：11 档预设专注倒计时（`1m–60m`）加自定义 `MM:SS` 输入，带圆弧进度环与 ES8311 闹铃提示音。
  - **骰子**（`app_dice.c`）：可视化六面点数骰子 + 多面骰投掷器（`d4`–`d100`，`1–4` 颗），带投掷动画与历史记录。
  - **弹球**（`app_pong.c`）：低延迟街机弹球对战 CPU（长按 `UP`/`DOWN` 控制球拍，先得 7 分获胜）。
  - **动态口令（TOTP 2FA）**（`app_totp.c`、`totp_store.c`）：RFC 6238 SHA-1 6/8 位动态验证码生成器，密钥持久化存储于 `user_nvs`（支持通过 BLE 写入 Base32 密钥）并附带 30 s 倒计时条。
  - **桌宠**（`app_pets.c`）：第 4 阶段**迷迭香（`391_rosmon`）**虚拟桌面宠物，包含 62 帧预渲染 Spine 3.8 Q 版精灵动作（`Relax`、`Interact`、`Move`、`Sit`、`Sleep`）、饥饿/口渴/心情/精力/信赖值养成、NVS 存档持久化、本地化 PRTS Wiki 语音台词及 BLE 宠物信标广播。
  - **动态展示（Showcase）**（`app_showcase.c`）：全屏 `240×320` 2× SSAA 双分辨率层级（Dual-LOD）迷迭香动态立绘（`2025#sale#4` — *《轻盈一梦》*），结合静止 Bayer 有序抖动纹理平滑、`~22.7 FPS` 时间子帧插值、流式双线性缩放（`Full` / `Mid` / `Focus` / `Close`）、无遮挡双页 PRTS 档案卡片（`1/2` & `2/2`）及 7 月 6 日生日提示。
  - **档案文献（Documents）**（`app_documents.c`、`doc_rosmon_data.c`）：迷迭香 PRTS Wiki 档案故事阅读器，收录基础履历、临床诊断分析、档案资料一至四、晋升资料及模组《“记事”》共 8 篇记录，支持三语阅读与手动/自动滚屏。
  - **心情卡片（Mood）**（`app_mood.c`、`profile_store.c`）：内置 8 种彩色心情预设与主屏第 3 页实时预览，支持切换分栏/名片/桌宠版式与心情签名/联系方式显示，并通过 BLE `profile get`/`set` 同步。
  - **系统**（`app_system.c`）：4 张可滚动遥测与诊断卡片（性能与内存、CW2017 电池、实时 GPIO0 按键 ADC 监控、渲染基准测试）。
  - **设置与上位机 BLE**（`app_settings.c`、`net_service.c`、`bt_service.c`、`host/`）：基于 128 KB `user_nvs` 的持久化配置，涵盖屏幕亮度、音量、深色/浅色主题、强调色、表盘主题、`24h`/`12h` 时间制式、界面语言（`English` / `简体中文` / `日本語`，使用 **Sarasa Gothic** 字体渲染）、Sysmon 浮层开关、顶栏标题/时间轮播周期、时间、日期、`UTC+/-` 时区、夏令时（`+1h`）、自动/手动 NTP 校时、Wi-Fi STA + NimBLE BLE 5.0 共存及设备 SN HMAC-SHA256 认证（配套 [`host/reliquary_bt.py`](host/reliquary_bt.py) 命令行工具与 [`host/reliquary_web_bt.html`](host/reliquary_web_bt.html) Web Bluetooth 网页伴侣，详见 [`host/README.md`](host/README.md)）、自动暗屏、不截断文本的扩展关于页卡片（`v0.7.0`）以及恢复默认设置。

## 按键操作

硬件通过电阻分压梯形电路在单路 ADC 上提供三枚按键（`UP`、`DOWN`、`OK`）：

| 视图 | `UP` / `DOWN` | `OK` 单击 | `OK` 双击 | `OK` 长按（500 ms） |
| --- | --- | --- | --- | --- |
| 主屏幕 | 在 4 个主屏子页面间切换 | 打开应用菜单 | 跳转回表盘（第 1 页） | — |
| 应用菜单 | 在 15 个应用间滚动选择 | 启动选中应用 | — | 返回主屏幕 |
| 应用内 | 应用内导航 / 数值调节 | 主操作 / 确认 | 次操作（部分应用支持） | 返回应用菜单 |

## 硬件概览

权威定义见 [`components/bsp/include/bsp_pins.h`](components/bsp/include/bsp_pins.h)：

| 子系统 | 硬件 / 引脚定义 | 说明 |
| --- | --- | --- |
| MCU 与内存 | ESP32-C3，8 MB Flash（DIO 80 MHz），无 PSRAM | 约 320 KB 片内 DRAM |
| 显示屏 | ST7789P3 240×320 RGB565，SPI2 80 MHz（`MOSI=9, SCLK=8, CS=1, DC=20, RST=-1, BL=21`） | `BSP_LCD_INVERT_COLOR=1`，30 px 圆角遮罩 |
| 按键 | `GPIO0 / ADC1_CH0` 3 键电阻分压阶梯 | 10 kΩ 外部上拉；`UP` / `DOWN` / `OK` |
| 共享 I2C0 | `SDA=10, SCL=7` | ES8311 音频编解码（`0x18`）+ CW2017 电量计（`0x63`） |
| 音频 | ES8311 + I2S0 全双工（`MCLK=6, BCLK=5, WS=3, DOUT=2, DIN=4`） | 16 kHz 16-bit 单声道 PCM |
| 调试控制台 | 原生 USB Serial/JTAG（`GPIO18/19`） | 切勿启用 UART0 TX（`GPIO21` 用于背光驱动） |

## 构建与原厂 NVS 导入

在仓库根目录运行统一构建脚本：

```bash
./tools/build.sh
```

可选参数：
- `./tools/build.sh --clean-config` — 构建前删除 `sdkconfig`，并根据 `sdkconfig.defaults` 重新生成配置。
- `./tools/build.sh --no-nvs-import` — 跳过从原厂备份镜像导入 NVS。
- `./tools/build.sh --backup-dir <dir>` — 指定备份目录（默认为 `${FOLOTOY_BACKUP_DIR:-$HOME/Documents/FoloToy恢复出厂备份}`）。

### 输出产物

1. **`build/aio-reliquary-full.bin`** — 干净、可分享的 `0x0` 单文件整包镜像（`bootloader` + `partition-table` + `aio-reliquary`）。
2. **`build/aio-reliquary-local-with-nvs.bin`** *（仅当检测到原厂 `*-full-flash.bin` 备份转储时生成）* — 仅限本地使用的 `0x0` 镜像，通过 `tools/import_backup_nvs.py` 从最新备份中提取并嵌入 `nvs` 分区（及非空 `phy_init`）。脚本会刻意忽略原厂 `cardid`（`folotoy-key`）分区。

> **安全提示：** 切勿分享或提交 `build/aio-reliquary-local-with-nvs.bin`、`build/imported/` 或原厂备份文件。对外分享请使用 `build/aio-reliquary-full.bin`；日常迭代开发如需保留设备当前 `NVS` 配置，请使用分段 `idf.py flash` 烧录。

### 手动烧录

```bash
# 保留设备上现有的 NVS / PHY 数据：
idf.py -p /dev/ttyACM0 flash monitor

# 从 0x0 全量烧录（干净镜像）：
python -m esptool --chip esp32c3 -p /dev/ttyACM0 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 build/aio-reliquary-full.bin
```

## 目录结构

```text
aio-reliquary/
├── AGENTS.md                   # AI 助手仓库开发规范
├── CMakeLists.txt
├── partitions.csv              # nvs (24 KB), phy_init (4 KB), factory (0x7D0000), user_nvs (128 KB)
├── sdkconfig.defaults          # ESP32-C3、8 MB DIO、LVGL 9.6 与 Sysmon 默认配置
├── components/
│   ├── bsp/                    # 可复用板级支持驱动（显示、LVGL、音频、ADC 按键、I2C、电量计）
│   └── lvgl/                   # 指向 LVGL 9.6.0 的符号链接
├── host/
│   ├── README.md               # 上位机 BLE 命令行与 Web Bluetooth 使用文档
│   ├── reliquary_bt.py         # 基于 BLE 5.0 的交互式 Rich CLI 与 JSON 自动化工具
│   ├── reliquary_web_bt.html   # 零安装 Chrome/Edge Web Bluetooth 伴侣网页
│   └── requirements.txt        # 上位机 Python 依赖（bleak, rich）
├── main/
│   ├── main.c                  # 应用初始化与按键/节拍定时器
│   ├── app_settings.[ch]       # 128 KB user_nvs 设置、时区/夏令时与强调色主题
│   ├── rtc_clock.[ch]          # 内部 RTC 时钟与 user_nvs 持久化
│   ├── time_fmt.[ch]           # 纯 C 12h/24h 时间格式化辅助函数
│   ├── totp_core.[ch]          # 纯 C RFC 6238 TOTP 与 Base32 解码核心
│   ├── totp_store.[ch]         # 基于 user_nvs 的 TOTP 密钥持久化存储
│   ├── bt_proto.[ch]           # 纯 C BLE 分帧协议编解码与 HMAC-SHA256 鉴权
│   ├── bt_service.[ch]         # NimBLE GATT 服务端与宠物信标广播
│   ├── net_service.[ch]        # Wi-Fi STA 与 NTP 网络校时服务
│   ├── battery_service.[ch]    # 后台 CW2017 轮询任务
│   ├── sys_stats.[ch]          # FreeRTOS CPU/堆/DMA/运行时间采样器
│   ├── midi_*.[ch]             # Chiptune MIDI 解析器与合成器
│   ├── pet_*.[ch]              # 迷迭香桌宠状态机与精灵帧数据
│   ├── showcase_*.[ch]         # 双分辨率层级动态展示资源与渲染器
│   ├── fonts/                  # Sarasa UI SC 点阵化 C 字体（14/18/28/48/64）
│   └── ui/                     # 外壳、主屏页面、应用菜单与 13 款应用界面
├── tests/
│   ├── test_*.c                # 纯 C 宿主机单元测试（TOTP、时间、MIDI、桌宠、动态展示、BLE 协议）
│   └── test_host_bt.py         # 上位机 Python BLE CLI 与协议单元测试
└── tools/
    ├── build.sh                # 构建、合并、校验与可选 NVS 备份导入脚本
    ├── import_backup_nvs.py    # 从原厂 *-full-flash.bin 提取 NVS/PHY
    ├── gen_font.py             # TrueType -> LVGL 9.6 4bpp 字体生成器
    └── pack_showcase_rosmon.py # 动态展示资源打包脚本
```

## 许可证与版权声明

- **固件与上位机代码**：基于 **GNU General Public License v3.0**（[`LICENSE`](LICENSE)）开源。任何修改或再分发本固件（含编译后的二进制镜像）的行为，均须按照 GPL-3.0 协议公开对应的完整源代码。
- **非商业素材声明**：受版权保护的《明日方舟》游戏素材（`main/pet_rosmon_sprites.*`、`main/showcase_rosmon_data.*` 及 PRTS 文本）与其他第三方媒体素材**不包含**在 GPL-3.0 授权范围内，仅限**非商业同人及个人学习交流使用**。完整说明请参阅 [`NOTICE`](NOTICE)。
