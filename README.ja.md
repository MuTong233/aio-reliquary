<p align="right">
  <a href="README.md">English</a> · <a href="README.zh_CN.md">简体中文</a> · <strong>日本語</strong>
</p>

# aio-reliquary

**FoloToy AI Passport** ハードウェアプラットフォーム上で **ESP-IDF v6.1.1** と **LVGL 9.6.0** を用いて構築された、スタンドアロン ESP32-C3 ハンドヘルド計測器 UI ファームウェアです。

> [!IMPORTANT]
> **著作権および非商用利用に関するご注意（『アークナイツ』ゲーム素材）**
>
> 本リポジトリは**非公式・非商用のファンメイドプロジェクト**であり、Hypergryph、Studio Montagne、および Yostar とは一切関係ありません。
>
> 本リポジトリにはゲーム **『アークナイツ』（*Arknights* / 《明日方舟》）** の著作権保護対象リソースが含まれています——具体的には**ロスモンティス（Rosmontis / `391_rosmon`）** の事前レンダリング済み Spine 3.8 ちびスプライト（`main/pet_rosmon_sprites.*`）、**`2025#sale#4`（*《軽やかな夢》*）** ダイナミックイラスト（`main/showcase_rosmon_data.*`）、およびローカライズ済み PRTS ドシエ・ボイステキスト（`main/i18n.c`、`main/ui/app_pets.c`、`main/ui/app_showcase.c`）です。
>
> 『アークナイツ』のキャラクター、イラスト、アニメーション、および設定に関するすべての権利は **© Hypergryph（上海鷹角網絡科技有限公司） / Studio Montagne / Yostar** に帰属します。**これらの素材および素材を含むファームウェアビルドの商用利用は固く禁じられています。**

## 機能と UI アーキテクチャ

- **常駐シェル & ステータスバー**（`main/ui/ui_shell.c`）:
  - 上部ステータスバー（`240×40`、30 px の角丸コーナーから内側へオフセット配置）に現在の画面名・時計、録音中ピル（`REC`）、色分けされたバッテリーアイコンと残量（SOC%）を表示します。
  - クリップされた中央ビューポート（`240×246`）により、ホーム画面・アプリメニュー・各アプリ間を滑らかな水平スライド遷移で切り替えます。
  - 下部 `240×34` エリアは有効時に LVGL 組み込み **Sysmon** オーバーレイ（`PERF` FPS/CPU% + `MEM` ヒープ/断片化率）専用領域となり、無効時はコンテキストに応じたボタンヒントを表示します。
- **スクロール可能なマルチページ・ホーム画面**（`main/ui/ui_home.c`）:
  - **ページ 1 — 時計文字盤（4 テーマ）**: `ミニマル`（`Minimal`）、`大型デジタル`（`Big Digital`）、`アナログ`（`Analog`、文字盤＋3 針）、`オービタル`（`Orbital`、同心二重リング）。ページ 1 で `OK` をダブルクリックするとテーマをリアルタイム切り替えできます。
  - **ページ 2 — デスクカレンダー**: 大きな日付数字、曜日・月、今日を強調表示する 7 日間ストリップ、月間進捗バーを表示します。
  - **ページ 3 — パーソナル名刺・ムード & ペット状態**: オーナープロフィール（`host/reliquary_bt.py profile get|set` で取得・設定可能）、カラームードバッジ（**ムード**アプリでカスタマイズ可能）、パートナーキャラクターの信頼度＆ 4 項目ステータスバーを `分割` / `名刺重視` / `ペット重視` レイアウトで表示します。
  - **ページ 4 — 電源 & オーディオ一覧**: CW2017 バッテリー残量アークゲージ・mV 値とともに CW2017 と ES8311 の状態タイルを表示します。
- **アニメーション付きアプリメニュー & 15 種類のアプリ**（`main/ui/ui_menu.c`）:
  - **Calendar**（`app_calendar.c`）: 月送りや `OK` ダブルクリックでの年月ジャンプに対応した対話型月間 `lv_calendar` グリッド。
  - **Recorder**（`app_recorder.c`）: 12 バンドリアルタイム VU メーター、ES8311 マイクによる 4 s 16 kHz IMA-ADPCM 録音・再生、C5→E5→G5 テストチャイム、画面内音量調整。
  - **MIDI 再生**（`app_midi.c`）: iPod 風 Now Playing / 一覧 / 解説 UI と Casio CTK-230 `Piano1` ウェーブテーブル 12 音ピアノ音源（`22,050 Hz` ES8311 再生）、内蔵 MIDI 15 曲、12 バンドスペクトラム表示、画面内音量調整。
  - **Gallery**（`app_gallery.c`）: `120×160` LUT 高速化 RGB565 `lv_canvas` 上で 8 種類のプロシージャルアート（オーロラ波、メタボール、サンセットグリッド、スターフィールド、マトリックスレイン、残り火、マンデルブロ集合、カラーバー）を描画。**`OK` ダブルクリックでフルスクリーン切替**（`240×320`）。
  - **Stopwatch**（`app_stopwatch.c`）: マイクロ秒精度 `esp_timer` による `MM:SS.d` 計測、開始・一時停止、最大 4 ラップとスクロール可能なラップ一覧。
  - **Timer**（`app_countdown.c`）: 11 種類のプリセット（`1m–60m`）＋カスタム `MM:SS` 設定、アーク進捗リング、ES8311 アラームチャイム付き。
  - **Dice**（`app_dice.c`）: 視覚的な 6 面サイコロ表示＋多面体ダイスローラー（`d4`–`d100`、`1–4` 個）、ロールアニメーションと履歴付き。
  - **Pong**（`app_pong.c`）: 低遅延アーケード Pong vs CPU（`UP`/`DOWN` 長押しでパドル操作、7 点先取）。
  - **2FA 認証（TOTP）**（`app_totp.c`、`totp_store.c`）: RFC 6238 SHA-1 6/8 桁ワンタイムパスワード認証器。シークレットは `user_nvs` に永続保存（BLE プロビジョニング向け Base32 対応）し、30 秒カウントダウンバーを備えます。
  - **Pets**（`app_pets.c`）: Stage 4 **Rosmontis（`391_rosmon`）** バーチャルデスクペット。62 フレームの事前レンダリング済み Spine 3.8 ちびスプライト（`Relax`、`Interact`、`Move`、`Sit`、`Sleep`）、満腹度・水分・機嫌・体力・信頼度ゲームプレイ、NVS セーブデータ永続化、多言語ローカライズ済み PRTS Wiki ボイスセリフ、BLE ペットビーコン発信を搭載。
  - **Showcase**（`app_showcase.c`）: ロスモンティス（`2025#sale#4` — *《軽やかな夢》*）の全画面 `240×320` 2× SSAA Dual-LOD ライブダイナミックイラスト。固定 4×4 Bayer ディザによるテクスチャ平滑化、`~22.7 FPS` 時間サブフレーム補間、ストリーミング双線形ズーム（`Full` / `Mid` / `Focus` / `Close`）、重なりのない 2 ページ構成 PRTS ドシエカード（`1/2` & `2/2`）、7 月 6 日誕生日通知を搭載。
  - **アーカイブ**（`app_documents.c`、`doc_rosmon_data.c`）: PRTS Wiki 由来のロスモンティス関連アーカイブ（基本情報、臨床診断、第一〜第四資料、昇進記録、モジュール「覚え書き」全 8 編）を収録した多言語ドキュメントリーダー。手動・自動スクロール対応。
  - **ムード**（`app_mood.c`、`profile_store.c`）: 8 種類のカラームード設定とホーム画面ページ 3 のレイアウト（`分割` / `名刺重視` / `ペット重視`）・表示行（`一言メモ` / `連絡先`）をライブプレビュー付きでカスタマイズでき、BLE `profile get`/`set` とも連携します。
  - **システム**（`app_system.c`）: スクロール可能な 4 枚のテレメトリ & 診断カード（性能 & メモリ、CW2017 バッテリー、リアルタイム GPIO0 ボタン ADC モニター、描画ベンチマーク）。
  - **設定 & ホスト BLE**（`app_settings.c`、`net_service.c`、`bt_service.c`、`host/`）: 128 KB `user_nvs` に永続保存される設定群（輝度、音量、ダーク/ライトテーマ、アクセントカラー、文字盤テーマ、`24h`/`12h` 時刻形式、表示言語 `English` / `简体中文` / `日本語` を **Sarasa Gothic** フォントで描画、Sysmon オーバーレイ、上部バーのタイトル/時刻切替周期、時刻、日付、`UTC+/-` タイムゾーン、夏時間 `+1h`、自動/手動 NTP 時刻同期、Wi-Fi STA + NimBLE BLE 5.0 共存およびシリアル番号 HMAC-SHA256 認証 — コンパニオンツール [`host/reliquary_bt.py`](host/reliquary_bt.py) CLI・[`host/reliquary_web_bt.html`](host/reliquary_web_bt.html) Web Bluetooth UI は [`host/README.md`](host/README.md) を参照、自動減光、文字切れしない拡張版「この機器について」カード（`v0.7.0`）、初期設定リセット）。

## 操作方法

ハードウェアには抵抗分圧ラダー接続の 3 つのボタン（`UP`、`DOWN`、`OK`）が搭載されています。

| 画面 | `UP` / `DOWN` | `OK` 短押し | `OK` ダブルクリック | `OK` 長押し（500 ms） |
| --- | --- | --- | --- | --- |
| ホーム画面 | 4 つのホームサブページを移動 | アプリメニューを開く | 文字盤（ページ 1）へ戻る | — |
| アプリメニュー | 15 個のアプリをスクロール選択 | 選択中のアプリを起動 | — | ホーム画面へ戻る |
| 各アプリ内 | アプリ内操作 / 数値変更 | メイン操作 / 決定 | サブ操作（対応アプリのみ） | アプリメニューへ戻る |

## ハードウェア概要

仕様の一次情報源: [`components/bsp/include/bsp_pins.h`](components/bsp/include/bsp_pins.h)

| サブシステム | ハードウェア / ピン配置 | 備考 |
| --- | --- | --- |
| MCU & メモリ | ESP32-C3、8 MB Flash（DIO 80 MHz）、PSRAM なし | 内蔵 DRAM 約 320 KB |
| ディスプレイ | ST7789P3 240×320 RGB565、SPI2 80 MHz（`MOSI=9, SCLK=8, CS=1, DC=20, RST=-1, BL=21`） | `BSP_LCD_INVERT_COLOR=1`、30 px 角丸マスク |
| ボタン | `GPIO0 / ADC1_CH0` 接続 3 キー抵抗ラダー | 10 kΩ 外部プルアップ、`UP` / `DOWN` / `OK` |
| 共有 I2C0 | `SDA=10, SCL=7` | ES8311（`0x18`）+ CW2017 残量計（`0x63`） |
| オーディオ | ES8311 + I2S0 全二重（`MCLK=6, BCLK=5, WS=3, DOUT=2, DIN=4`） | 16 kHz 16-bit モノラル PCM |
| コンソール | ネイティブ USB Serial/JTAG（`GPIO18/19`） | UART0 TX は使用不可（`GPIO21` がバックライト PWM と競合） |

## ビルド & 純正 NVS インポート

リポジトリルートで統合ビルドスクリプトを実行します:

```bash
./tools/build.sh
```

オプション:
- `./tools/build.sh --clean-config` — ビルド前に `sdkconfig` を削除し、`sdkconfig.defaults` から設定を再生成します。
- `./tools/build.sh --no-nvs-import` — 純正バックアップからの NVS インポートをスキップします。
- `./tools/build.sh --backup-dir <dir>` — バックアップディレクトリを上書き指定します（既定値: `${FOLOTOY_BACKUP_DIR:-$HOME/Documents/FoloToy恢复出厂备份}`）。

### 出力ファイル

1. **`build/aio-reliquary-full.bin`** — 配布可能なクリーンな `0x0` 単一イメージ（`bootloader` + `partition-table` + `aio-reliquary`）。
2. **`build/aio-reliquary-local-with-nvs.bin`** *（純正 `*-full-flash.bin` ダンプが見つかった場合のみ生成）* — `tools/import_backup_nvs.py` により最新ダンプから抽出した `nvs` パーティション（および空でない `phy_init`）を埋め込んだローカル専用 `0x0` イメージです。純正 `cardid`（`folotoy-key`）パーティションは意図的に除外されます。

> **セキュリティ注意:** `build/aio-reliquary-local-with-nvs.bin`、`build/imported/`、および純正バックアップファイルを共有またはコミットしないでください。配布時は `build/aio-reliquary-full.bin` を使用し、開発中の反復書き込みで実機の `NVS` 設定を保持したい場合は分割書き込みの `idf.py flash` を使用してください。

### 手動書き込み

```bash
# 実機上の既存 NVS / PHY データを保持して書き込み:
idf.py -p /dev/ttyACM0 flash monitor

# 0x0 からの完全書き込み（クリーンイメージ）:
python -m esptool --chip esp32c3 -p /dev/ttyACM0 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 build/aio-reliquary-full.bin
```

## ディレクトリ構成

```text
aio-reliquary/
├── AGENTS.md                   # AI エージェント向けリポジトリ開発ガイドライン
├── CMakeLists.txt
├── partitions.csv              # nvs (24 KB), phy_init (4 KB), factory (0x7D0000), user_nvs (128 KB)
├── sdkconfig.defaults          # ESP32-C3、8 MB DIO、LVGL 9.6 + Sysmon 既定設定
├── components/
│   ├── bsp/                    # 再利用可能な BSP ドライバ（表示、LVGL、音声、ADC キー、I2C、バッテリー）
│   └── lvgl/                   # LVGL 9.6.0 へのシンボリックリンク
├── host/
│   ├── README.md               # ホスト BLE CLI & Web Bluetooth コンパニオンドキュメント
│   ├── reliquary_bt.py         # BLE 5.0 経由の対話型 Rich CLI & JSON 自動化ツール
│   ├── reliquary_web_bt.html   # インストール不要の Chrome/Edge Web Bluetooth コンパニオン UI
│   └── requirements.txt        # ホスト Python 依存パッケージ（bleak, rich）
├── main/
│   ├── main.c                  # アプリ初期化 & ボタン/ティックタイマー
│   ├── app_settings.[ch]       # 128 KB user_nvs 設定、タイムゾーン/夏時間 & アクセントテーマ
│   ├── rtc_clock.[ch]          # 内蔵 RTC 時計 & user_nvs 永続化
│   ├── time_fmt.[ch]           # 純粋 C 12h/24h 時刻フォーマット補助関数
│   ├── totp_core.[ch]          # 純粋 C RFC 6238 TOTP & Base32 補助関数
│   ├── totp_store.[ch]         # 永続 user_nvs TOTP シークレットストレージ
│   ├── bt_proto.[ch]           # 純粋 C フレーム化 BLE パケットコーデック & HMAC-SHA256 認証
│   ├── bt_service.[ch]         # NimBLE GATT サーバー & ペットビーコンアドバタイズ
│   ├── net_service.[ch]        # Wi-Fi STA & NTP 時刻校正サービス
│   ├── battery_service.[ch]    # バックグラウンド CW2017 ポーリングタスク
│   ├── sys_stats.[ch]          # FreeRTOS CPU/ヒープ/DMA/稼働時間サンプラー
│   ├── midi_*.[ch]             # チップチューン MIDI パーサー & シンセサイザー
│   ├── pet_*.[ch]              # ロスモンティス デスクペット状態機械 & スプライトデータ
│   ├── showcase_*.[ch]         # Dual-LOD ダイナミックショーケースアセット & レンダラー
│   ├── fonts/                  # Sarasa UI SC ラスタライズ済み C フォント（14/18/28/48/64）
│   └── ui/                     # シェル、ホーム画面、アプリメニュー & 13 種類のアプリ
├── tests/
│   ├── test_*.c                # 純粋 C ホスト単体テスト（TOTP、時刻、MIDI、ペット、ショーケース、BLE プロトコル）
│   └── test_host_bt.py         # ホスト Python BLE CLI & プロトコル単体テスト
└── tools/
    ├── build.sh                # ビルド、マージ、検証、オプションの NVS バックアップインポート
    ├── import_backup_nvs.py    # 純正 *-full-flash.bin から NVS/PHY を抽出
    ├── gen_font.py             # TrueType -> LVGL 9.6 4bpp フォント生成スクリプト
    └── pack_showcase_rosmon.py # ショーケースアセットパッカー
```

## ライセンスと著作権

- **ファームウェアおよびホストツール**：**GNU General Public License v3.0**（[`LICENSE`](LICENSE)）の下で公開されています。本ファームウェアを改変・再配布する場合（コンパイル済みバイナリを含む）、GPL-3.0 に従い対応する完全なソースコードを公開する必要があります。
- **非商用アセットに関する注意**：著作権で保護された『アークナイツ』ゲーム素材（`main/pet_rosmon_sprites.*`、`main/showcase_rosmon_data.*`、PRTS テキスト）およびその他のサードパーティ製メディア素材は GPL-3.0 の対象外であり、**非商用のファン活動・個人利用のみ**に限定されます。詳細は [`NOTICE`](NOTICE) をご覧ください。
