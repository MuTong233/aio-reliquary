#include "i18n.h"
#include "app_settings.h"

static const char *const STRINGS[STR_COUNT][LANG_COUNT] = {
    [STR_SHELL_APPS]         = { "APPS",          "应用",          "アプリ" },
    [STR_HOME_OPEN_APPS]     = { "OK  Apps →",    "OK  应用 →",    "OK  アプリ →" },
    [STR_HOME_MONTH_DAY]     = { "DAY %d/%d",     "本月 %d/%d",    "今月 %d/%d" },
    [STR_HOME_CPU]           = { "CPU",           "CPU",           "CPU" },
    [STR_HOME_FREE]          = { "FREE",          "空闲",          "空き" },
    [STR_HOME_FPS]           = { "FPS",           "帧率",          "FPS" },
    [STR_HOME_TASKS]         = { "TASKS",         "任务",          "タスク" },
    [STR_HOME_UPTIME]        = { "UPTIME",        "运行",          "稼働" },
    [STR_HOME_READY]         = { "OK",            "就绪",          "正常" },
    [STR_HOME_INIT]          = { "INIT",          "初始化",        "初期化" },
    [STR_HOME_NA]            = { "N/A",           "未连接",        "未接続" },
    [STR_HOME_VOL]           = { "VOL",           "音量",          "音量" },
    [STR_HOME_BAT]           = { "BAT",           "电量",          "電池" },
    [STR_HOME_BL]            = { "BL",            "亮度",          "輝度" },

    [STR_HINT_HOME]          = { "UP/DN Page · OK Apps",   "上下翻页 · OK 应用",   "上下ページ · OK アプリ" },
    [STR_HINT_MENU]          = { "UP/DN Move · Hold Back", "上下选择 · 长按返回",  "上下選択 · 長押し戻る" },
    [STR_HINT_BACK]          = { "Hold OK Back",           "长按 OK 返回",         "OK長押しで戻る" },
    [STR_HINT_CALENDAR]      = { "UP/DN Month · OK Today", "上下切月 · OK 今天",   "上下月切替 · OK 今日" },
    [STR_HINT_RECORDER]      = { "UP/DN Select · OK Run",  "上下选择 · OK 执行",   "上下選択 · OK 実行" },
    [STR_HINT_MIDI]          = { "UP/DN Track · OK Play · Dbl Vol", "上下选曲 · OK 播放 · 双击音量", "上下選曲 · OK 再生 · 2回音量" },
    [STR_HINT_GALLERY]       = { "UP/DN Art · Dbl Full", "上下切图 · 双击全屏",  "上下切替 · 2回全画面" },
    [STR_HINT_STOPWATCH]     = { "OK Run · Dbl Lap/Reset", "OK 启停 · 双击计次",   "OK 開始 · 2回ラップ" },
    [STR_HINT_COUNTDOWN]     = { "UP/DN Preset · OK Run",  "上下预设 · OK 启停",   "上下設定 · OK 開始" },
    [STR_HINT_DICE]          = { "UP/DN Die · OK Roll",    "上下切骰 · OK 掷骰",   "上下選択 · OK 振る" },
    [STR_HINT_PONG]          = { "Hold UP/DN · OK Pause",  "按住上下 · OK 暂停",   "長押し移動 · OK 一時停止" },
    [STR_HINT_TOTP]          = { "UP/DN Account · Demo",   "上下切号 · 演示密钥",  "上下切替 · デモ鍵" },
    [STR_HINT_SYSTEM]        = { "UP/DN Scroll · OK Bench","上下滚动 · OK 基准",   "上下移動 · OK 計測" },
    [STR_HINT_SETTINGS]      = { "UP/DN Move · OK Edit",   "上下移动 · OK 修改",   "上下移動 · OK 編集" },

    [STR_APP_CALENDAR]       = { "Calendar",      "日历",          "カレンダー" },
    [STR_SUB_CALENDAR]       = { "Monthly View",  "月历视图",      "月間表示" },
    [STR_APP_RECORDER]       = { "Recorder",      "录音机",        "レコーダー" },
    [STR_SUB_RECORDER]       = { "2.5s Voice",    "2.5秒录音",     "2.5秒録音" },
    [STR_APP_MIDI]           = { "MIDI Player",   "MIDI 音乐",     "MIDI再生" },
    [STR_SUB_MIDI]           = { "Piano Synth",   "钢琴合成器",    "ピアノ音源" },
    [STR_APP_GALLERY]        = { "Gallery",       "画廊",          "ギャラリー" },
    [STR_SUB_GALLERY]        = { "Canvas Art",    "程序画布",      "描画アート" },
    [STR_APP_STOPWATCH]      = { "Stopwatch",     "秒表",          "ストップウォッチ" },
    [STR_SUB_STOPWATCH]      = { "Lap Timer",     "计次计时",      "ラップ計測" },
    [STR_APP_COUNTDOWN]      = { "Countdown",     "倒计时",        "タイマー" },
    [STR_SUB_COUNTDOWN]      = { "Focus Timer",   "定时提醒",      "アラーム付" },
    [STR_APP_DICE]           = { "Dice",          "骰子",          "サイコロ" },
    [STR_SUB_DICE]           = { "d4 - d100",     "多面掷骰",      "多面ダイス" },
    [STR_APP_PONG]           = { "Pong",          "弹球",          "ポン" },
    [STR_SUB_PONG]           = { "vs CPU",        "人机对战",      "CPU対戦" },
    [STR_APP_TOTP]           = { "TOTP 2FA",      "动态口令",      "2FA認証" },
    [STR_SUB_TOTP]           = { "NVS 2FA Vault", "NVS 口令库",    "NVS 認証庫" },
    [STR_APP_PETS]           = { "Pets",          "桌宠",          "ペット" },
    [STR_SUB_PETS]           = { "Rosmontis",     "迷迭香",        "ロスモンティス" },
    [STR_HINT_PETS]          = { "UP/DN Act · OK Do · Dbl Talk", "上下选操作 · OK 执行 · 双击对话", "上下選択 · OK 実行 · 2回会話" },
    [STR_PETS_STAGE4]        = { "STAGE 4",       "第4阶段",       "第4段階" },
    [STR_PETS_SOON]          = { "PRTS Chibi · Coming Soon", "PRTS 基建桌宠 · 即将上线", "PRTS 基地ペット · 近日実装" },
    [STR_PETS_RELAX]         = { "Relax",         "休闲",          "リラックス" },
    [STR_PETS_INTERACT]      = { "Interact",      "互动",          "反応" },
    [STR_PETS_MOVE]          = { "Move",          "移动",          "移動" },
    [STR_PETS_SIT]           = { "Sit",           "坐下",          "座る" },
    [STR_PETS_SLEEP]         = { "Sleep",         "睡眠",          "睡眠" },
    [STR_PET_ROSMON]         = { "Rosmontis",     "迷迭香",        "ロスモンティス" },
    [STR_PET_ACT_PAT]        = { "Pat",           "摸头",          "撫で" },
    [STR_PET_ACT_FEED]       = { "Feed",          "喂食",          "食事" },
    [STR_PET_ACT_DRINK]      = { "Sip",           "喝水",          "水分" },
    [STR_PET_ACT_PLAY]       = { "Play",          "散步",          "散歩" },
    [STR_PET_ACT_SLEEP]      = { "Nap",           "小憩",          "休憩" },
    [STR_PET_ACT_WAKE]       = { "Wake",          "唤醒",          "起床" },
    [STR_PET_LBL_H]          = { "Food",          "饱食",          "満腹" },
    [STR_PET_LBL_W]          = { "H2O",           "水分",          "水分" },
    [STR_PET_LBL_M]          = { "Mood",          "心情",          "機嫌" },
    [STR_PET_LBL_E]          = { "Engy",          "体力",          "体力" },
    [STR_PET_V_GREET]        = { "Ah, it's you, Doctor.", "啊，你是，博士。", "あ、あなたは、ドクター。" },
    [STR_PET_V_TAP_SHY]      = { "P-Please don't lock me in a small room...", "请不要把我关在小房间里，我很害怕……", "お、お願い、狭い部屋に閉じ込めないで…" },
    [STR_PET_V_TAP_TRUST]    = { "Um... I'll try not to break your hand...", "嗯……我，我会忍住不搞折你的手……", "うっ…手を折らないよう我慢するね…" },
    [STR_PET_V_MEOW]         = { "Thank you for caring for us. Meow.", "谢谢你一直照顾我们。喵。", "いつもお世話してくれてありがとう。にゃあ。" },
    [STR_PET_V_IDLE_HUG]     = { "A hug should help you feel better.", "抱抱博士，应该能让博士感觉好一点吧。", "ドクターを抱きしめれば、少し楽になるかな。" },
    [STR_PET_V_NOTES]        = { "I reviewed my notes. I remember you!", "我复习了终端上的记事，想起来了，博士。", "メモを復習したの。思い出したよ、ドクター。" },
    [STR_PET_V_WEIRDO]       = { "Just hang out here? You're a weirdo.", "只需要待在这里就好？博士真是个怪人。", "ここにいるだけでいいの？ドクターって変なの。" },
    [STR_PET_V_FEED]         = { "Mmm... tasty! I'll note this down.", "唔……好吃！我要记在终端上。", "んっ…おいしい！メモしておこう。" },
    [STR_PET_V_DRINK]        = { "Gulp... thanks for the water, Doctor.", "咕噜咕噜……谢谢博士递来的水。", "ごくごく…お水ありがとう、ドクター。" },
    [STR_PET_V_HUNGRY]       = { "I'm a little hungry... any snacks?", "肚子有点饿了……有小零食吗？", "少しお腹が空いたな…おやつある？" },
    [STR_PET_V_THIRSTY]      = { "My throat is dry... water please?", "嘴巴有点干……想喝点水。", "喉が渇いたな…お水が飲みたい。" },
    [STR_PET_V_TIRED]        = { "A little sleepy... let me rest.", "有点困了……先让我歇一会儿吧。", "少し眠いな…先に休ませて。" },
    [STR_PET_V_SLEEPING]     = { "Softly... sleep well, Doctor...", "轻轻地，安稳地睡吧……", "そっと、安らかに眠ろうね…" },
    [STR_APP_SHOWCASE]       = { "Showcase",      "动态展示",      "ショーケース" },
    [STR_SUB_SHOWCASE]       = { "Weightless Dream", "轻盈一梦",   "軽やかな夢" },
    [STR_HINT_SHOWCASE]      = { "UP/DN Zoom · OK Card · Dbl Pause", "上下缩放 · OK 翻页 · 双击暂停", "上下ズーム · OK ページ · 2回停止" },
    [STR_SC_HUD_HINT]        = { "OK Info · UP/DN Zoom", "OK 信息 · 上下缩放", "OK 情報 · 上下ズーム" },
    [STR_SC_SKIN_NAME]       = { "Weightless Dream", "轻盈一梦",   "軽やかな夢" },
    [STR_SC_SKIN_SERIES]     = { "Test Collection / XVIII", "忒斯特收藏 / XVIII", "テストコレクション / XVIII" },
    [STR_SC_FULL]            = { "FULL",          "全景",          "全体" },
    [STR_SC_MID]             = { "MID",           "中景",          "中景" },
    [STR_SC_FOCUS]           = { "FOCUS",         "特写",          "注目" },
    [STR_SC_CLOSE]           = { "CLOSE",         "近景",          "拡大" },
    [STR_SC_PAUSED]          = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SC_BDAY_TODAY]      = { "★ Happy Birthday 07.06! ★", "★ 07.06 迷迭香生日快乐! ★", "★ 07.06 お誕生日おめでとう! ★" },
    [STR_SC_BDAY_IN]         = { "B-Day 07.06 · in %dd", "生日 07.06 · 还有 %d 天", "誕生日 07.06 · あと %d 日" },
    [STR_SC_PROFILE]         = { "Feline · 142cm · Columbia", "菲林 · 142cm · 哥伦比亚", "フェリーン · 142cm · コロンビア" },
    [STR_SC_QUOTE]           = { "These chess pieces will always walk beside her.", "不论前进的方向是哪里，这些棋子都会陪着她。", "どこへ進んでも、この駒たちはいつも傍にいる。" },
    [STR_APP_SYSTEM]         = { "System",        "系统",          "システム" },
    [STR_SUB_SYSTEM]         = { "Telemetry",     "硬件遥测",      "状態監視" },
    [STR_APP_SETTINGS]       = { "Settings",      "设置",          "設定" },
    [STR_SUB_SETTINGS]       = { "System Config", "系统配置",      "本体設定" },

    [STR_CAL_TODAY]          = { "Today",         "今天",          "今日" },

    [STR_REC_READY]          = { "READY",         "就绪",          "待機中" },
    [STR_REC_SELECT_ACTION]  = { "Select action below", "选择下方操作", "下の操作を選択" },
    [STR_REC_AUDIO_NA]       = { "AUDIO N/A",     "音频不可用",    "音声無効" },
    [STR_REC_NO_DEVICE]      = { "ES8311 not ready", "ES8311 未就绪", "ES8311 未準備" },
    [STR_REC_RECORDING]      = { "RECORDING",     "录音中",        "録音中" },
    [STR_REC_SAVED]          = { "SAVED",         "已保存",        "保存完了" },
    [STR_REC_PLAYING]        = { "PLAYING",       "播放中",        "再生中" },
    [STR_REC_CHIME]          = { "CHIME",         "提示音",        "チャイム" },
    [STR_REC_EMPTY]          = { "EMPTY",         "空录音",        "録音なし" },
    [STR_REC_RECORD_FIRST]   = { "Record a clip first", "请先录制音频", "先に録音して" },
    [STR_REC_ACT_REC]        = { "● REC",         "● 录音",        "● 録音" },
    [STR_REC_ACT_PLAY]       = { "▶ PLAY",        "▶ 播放",        "▶ 再生" },
    [STR_REC_ACT_CHIME]      = { "♪ CHIME",       "♪ 铃音",        "♪ 鳴動" },

    [STR_MIDI_READY]         = { "READY",         "就绪",          "待機中" },
    [STR_MIDI_PLAYING]       = { "PLAYING",       "播放中",        "再生中" },
    [STR_MIDI_PAUSED]        = { "PAUSED",        "已暂停",        "一時停止" },
    [STR_MIDI_TRACKS]        = { "%d Tracks",     "%d 首曲目",     "%d 曲" },
    [STR_MIDI_VOL_EDIT]      = { "UP/DN Vol · OK Save", "上下调音 · OK 保存", "上下音量 · OK 保存" },

    [STR_GAL_AURORA]         = { "Aurora Wave",   "极光波纹",      "オーロラ波" },
    [STR_GAL_METABALLS]      = { "Metaballs",     "融球流体",      "メタボール" },
    [STR_GAL_MANDELBROT]     = { "Mandelbrot",    "曼德勃罗",      "マンデルブロ" },
    [STR_GAL_SUNSET]         = { "Sunset Grid",   "落日网格",      "夕日グリッド" },
    [STR_GAL_STARFIELD]      = { "Starfield",     "星海跃迁",      "星間ワープ" },
    [STR_GAL_MATRIX]         = { "Matrix Rain",   "代码雨幕",      "マトリックス" },
    [STR_GAL_FIRE]           = { "Ember Fire",    "余烬火焰",      "炎のゆらぎ" },
    [STR_GAL_COLORBARS]      = { "Color Bars",    "彩条校准",      "カラーバー" },
    [STR_GAL_LIVE]           = { "LIVE",          "动态",          "動画" },
    [STR_GAL_PAUSED]         = { "PAUSED",        "暂停",          "停止" },
    [STR_GAL_SLIDE]          = { "SLIDE",         "幻灯",          "自動" },
    [STR_GAL_STATIC]         = { "STATIC",        "静态",          "静止" },
    [STR_GAL_ARTWORKS]       = { "%d Artworks",   "%d 幅画作",     "%d 作品" },

    [STR_SW_READY]           = { "READY",         "就绪",          "待機" },
    [STR_SW_RUNNING]         = { "RUNNING",       "计时中",        "計測中" },
    [STR_SW_PAUSED]          = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SW_NO_LAPS]         = { "No laps recorded",   "暂无计次记录",     "ラップなし" },
    [STR_SW_LAP]             = { "LAP",                "计次",             "ラップ" },

    [STR_CD_READY]           = { "READY",         "就绪",          "待機" },
    [STR_CD_RUNNING]         = { "RUNNING",       "倒计时中",      "計測中" },
    [STR_CD_PAUSED]          = { "PAUSED",        "已暂停",        "一時停止" },
    [STR_CD_TIMEUP]          = { "TIME UP!",      "时间到!",       "終了!" },
    [STR_CD_PRESETS]         = { "PRESET",        "预设",          "プリセット" },

    [STR_DICE_ROLLING]       = { "ROLLING...",    "投掷中...",     "回転中..." },
    [STR_DICE_ROLL]          = { "ROLL",          "投掷",          "結果" },
    [STR_DICE_HISTORY]       = { "RECENT",        "最近",          "履歴" },
    [STR_DICE_TAP_OK]        = { "OK Roll · Dbl Qty", "OK 掷骰 · 双击数量", "OK 振る · 2回数" },

    [STR_PONG_YOU]           = { "YOU",           "玩家",          "自分" },
    [STR_PONG_CPU]           = { "CPU",           "电脑",          "CPU" },
    [STR_PONG_READY]         = { "OK START",      "OK 开始",       "OK 開始" },
    [STR_PONG_PAUSED]        = { "PAUSED",        "已暂停",        "一時停止" },
    [STR_PONG_WIN]           = { "YOU WIN!",      "你赢了!",       "勝利!" },
    [STR_PONG_LOSE]          = { "CPU WINS",      "电脑获胜",      "CPU勝利" },
    [STR_PONG_RALLY]         = { "RALLY",         "回合",          "ラリー" },

    [STR_TOTP_DEMO_BADGE]    = { "DEMO",          "演示",          "デモ" },
    [STR_TOTP_VAULT_BADGE]   = { "VAULT",         "密钥库",        "保管庫" },
    [STR_TOTP_DEMO_NOTE]     = { "Demo keys · Set RTC time", "演示密钥 · 请先校准时间", "デモ鍵 · 時刻設定推奨" },
    [STR_TOTP_EMPTY]         = { "No Accounts",   "暂无账号",      "登録なし" },
    [STR_TOTP_EMPTY_NOTE]    = { "Send keys via BT", "通过蓝牙推送密钥", "BTで鍵を送信" },

    [STR_SYS_BENCH_RUN]      = { "BENCHMARK",     "渲染基准",      "ベンチマーク" },
    [STR_SYS_BENCH_PAUSE]    = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SYS_BENCH_LINEAR]   = { "LINEAR",        "线性",          "線形" },
    [STR_SYS_BENCH_EASE]     = { "EASE",          "缓动",          "イーズ" },
    [STR_SYS_BENCH_HINT]     = { "OK Pause · Dbl Curve", "OK 启停 · 双击曲线", "OK 停止 · 2回曲線" },

    [STR_SET_BRIGHTNESS]     = { "Brightness",    "屏幕亮度",      "画面輝度" },
    [STR_SET_VOLUME]         = { "Volume",        "系统音量",      "音量" },
    [STR_SET_APPEARANCE]     = { "Theme",         "外观模式",      "外観" },
    [STR_SET_ACCENT]         = { "Accent",        "强调色",        "アクセント" },
    [STR_SET_CLOCK_THEME]    = { "Clockface",     "表盘主题",      "時計テーマ" },
    [STR_SET_TIME_FMT]       = { "Time Format",   "时间制式",      "時刻形式" },
    [STR_SET_LANGUAGE]       = { "Language",      "语言",          "言語" },
    [STR_SET_SYSMON]         = { "Sysmon",        "性能浮窗",      "Sysmon" },
    [STR_SET_TIME]           = { "Time",          "时间",          "時刻" },
    [STR_SET_DATE]           = { "Date",          "日期",          "日付" },
    [STR_SET_TIMEZONE]       = { "Timezone",      "时区",          "タイムゾーン" },
    [STR_SET_DST]            = { "Daylight",      "夏令时",        "夏時間" },
    [STR_SET_NTP_SYNC]       = { "NTP Sync",      "NTP 校时",      "NTP 同期" },
    [STR_SET_AUTODIM]        = { "Auto-Dim",      "自动息屏",      "自動減光" },
    [STR_SET_NETWORK]        = { "Network",       "网络配置",      "ネットワーク" },
    [STR_SET_ABOUT]          = { "About",         "关于本机",      "端末情報" },
    [STR_SET_DEFAULTS]       = { "Defaults",      "恢复默认",      "初期化" },
    [STR_SET_RESTORE]        = { "Restore",       "重置",          "戻す" },
    [STR_SET_CONFIRM]        = { "Confirm?",      "确认重置?",     "確認?" },
    [STR_HINT_NETWORK]       = { "UP/DN Move · OK Action", "上下选择 · OK 执行", "上下移動 · OK 実行" },
    [STR_HINT_ABOUT]         = { "UP/DN Scroll · Hold Back", "上下滚动 · 长按返回", "上下移動 · 長押し戻る" },
    [STR_DST_PLUS1]          = { "+1h",           "+1时",          "+1時間" },
    [STR_NET_WIFI]           = { "Wi-Fi",         "Wi-Fi",         "Wi-Fi" },
    [STR_NET_SSID]           = { "SSID",          "网络名称",      "SSID" },
    [STR_NET_IP]             = { "IP Addr",       "IP 地址",       "IP アドレス" },
    [STR_NET_NTP_AUTO]       = { "Auto NTP",      "自动校时",      "自動同期" },
    [STR_NET_NTP_NOW]        = { "NTP Sync",      "立即校时",      "今すぐ同期" },
    [STR_NET_BT]             = { "Bluetooth",     "蓝牙",          "Bluetooth" },
    [STR_NET_BT_NAME]        = { "BT Name",       "蓝牙名称",      "BT名" },
    [STR_NET_AUTO]           = { "Auto",          "自动",          "自動" },
    [STR_NET_MANUAL]         = { "Manual",        "手动",          "手動" },
    [STR_NET_ON]             = { "On",            "开启",          "オン" },
    [STR_NET_CONNECTING]     = { "Joining...",    "连接中...",     "接続中..." },
    [STR_NET_CONNECTED]      = { "Online",        "已连接",        "接続済" },
    [STR_NET_FAILED]         = { "Failed",        "失败",          "失敗" },
    [STR_NET_SYNC_BTN]       = { "Sync Now",      "立即同步",      "今すぐ同期" },
    [STR_NET_SYNCING]        = { "Syncing...",    "同步中...",     "同期中..." },
    [STR_NET_SYNCED]         = { "Synced",        "已校准",        "同期済" },
    [STR_NET_NO_WIFI]        = { "No Wi-Fi",      "未连网",        "Wi-Fi未接続" },
    [STR_NET_BT_ADV]         = { "Ready",         "广播中",        "待機中" },
    [STR_NET_BT_CONN]        = { "Peer",          "已连接",        "接続中" },
    [STR_NET_BT_AUTH]        = { "Authed",        "已认证",        "認証済" },
    [STR_NET_STUB]           = { "On",            "开启",          "オン" },
    [STR_NET_UNCONF]         = { "Unset",         "未配置",        "未設定" },
    [STR_NET_NOTICE]         = { "Pair via BLE with SN AR-... to send Wi-Fi, NTP & TOTP", "开启蓝牙后用主机工具配对并输入序列号 SN，可下发 Wi-Fi、校时与 2FA 密钥", "BLE接続後にシリアル番号(SN)で認証し、Wi-Fi・時刻・2FA鍵を送信できます" },
    [STR_ABOUT_FW]           = { "FIRMWARE",      "固件信息",      "ファームウェア" },
    [STR_ABOUT_HW]           = { "HARDWARE & SN", "硬件与序列号",  "ハードウェア" },
    [STR_ABOUT_MEM]          = { "MEMORY & STORAGE", "存储与内存", "メモリ・保存領域" },
    [STR_ABOUT_CONN]         = { "CONNECTIVITY & TIME", "网络与时钟", "通信と時刻" },
    [STR_ABOUT_VER]          = { "Version",       "版本",          "バージョン" },
    [STR_ABOUT_BUILD]        = { "Build",         "构建",          "ビルド" },
    [STR_ABOUT_SN]           = { "SN",            "序列号",        "シリアル" },
    [STR_ABOUT_STORAGE]      = { "Storage",       "持久区",        "保存領域" },
    [STR_ABOUT_DRAM]         = { "Free DRAM",     "可用内存",      "空きDRAM" },

    [STR_THEME_DARK]         = { "Dark",          "深色",          "ダーク" },
    [STR_THEME_LIGHT]        = { "Light",         "浅色",          "ライト" },
    [STR_ACCENT_TEAL]        = { "Teal",          "青绿",          "ティール" },
    [STR_ACCENT_GOLD]        = { "Gold",          "琥珀",          "ゴールド" },
    [STR_ACCENT_CORAL]       = { "Coral",         "珊瑚",          "コーラル" },
    [STR_ACCENT_ASTRAL]      = { "Astral",        "星蓝",          "アストラル" },
    [STR_SYSMON_OFF]         = { "Off",           "关闭",          "オフ" },
    [STR_SYSMON_PERF]        = { "Perf",          "仅性能",        "性能のみ" },
    [STR_SYSMON_BOTH]        = { "Both",          "全部",          "両方" },
    [STR_DIM_OFF]            = { "Off",           "关闭",          "オフ" },

    [STR_CLK_MINIMAL]        = { "Minimal",       "极简数字",      "ミニマル" },
    [STR_CLK_BIG_DIG]        = { "Big Digital",   "大号数字",      "大型デジタル" },
    [STR_CLK_ANALOG]         = { "Analog",        "模拟指针",      "アナログ" },
    [STR_CLK_ORBITAL]        = { "Orbital",       "双环星轨",      "オービタル" },
};

static uint8_t cur_lang(void) {
    const uint8_t l = app_settings_get()->language;
    return l < LANG_COUNT ? l : 0U;
}

const char *i18n_str(str_id_t id) {
    if (id >= STR_COUNT) return "";
    return STRINGS[id][cur_lang()];
}

const char *i18n_lang_name(uint8_t lang) {
    static const char *const names[LANG_COUNT] = { "English", "简体中文", "日本語" };
    return names[lang < LANG_COUNT ? lang : 0U];
}

const char *i18n_wday_short(int wday) {
    static const char *const w[LANG_COUNT][7] = {
        { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" },
        { "周日", "周一", "周二", "周三", "周四", "周五", "周六" },
        { "日", "月", "火", "水", "木", "金", "土" },
    };
    const int idx = (wday >= 0 && wday < 7) ? wday : 0;
    return w[cur_lang()][idx];
}

const char *i18n_wday_full(int wday) {
    static const char *const w[LANG_COUNT][7] = {
        { "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY" },
        { "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六" },
        { "日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日" },
    };
    const int idx = (wday >= 0 && wday < 7) ? wday : 0;
    return w[cur_lang()][idx];
}

const char *i18n_month_short(int mon) {
    static const char *const m[LANG_COUNT][12] = {
        { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" },
        { "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月" },
        { "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月" },
    };
    const int idx = (mon >= 0 && mon < 12) ? mon : 0;
    return m[cur_lang()][idx];
}

const char *i18n_month_full(int mon) {
    static const char *const m[LANG_COUNT][12] = {
        { "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
          "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER" },
        { "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月" },
        { "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月" },
    };
    const int idx = (mon >= 0 && mon < 12) ? mon : 0;
    return m[cur_lang()][idx];
}

const char **i18n_cal_day_names(void) {
    static const char *const cal_days[LANG_COUNT][7] = {
        { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" },
        { "日", "一", "二", "三", "四", "五", "六" },
        { "日", "月", "火", "水", "木", "金", "土" },
    };
    return (const char **)cal_days[cur_lang()];
}

const char *i18n_clock_theme_name(uint8_t idx) {
    static const str_id_t ids[4] = {
        STR_CLK_MINIMAL,
        STR_CLK_BIG_DIG,
        STR_CLK_ANALOG,
        STR_CLK_ORBITAL,
    };
    return i18n_str(ids[idx < 4U ? idx : 0U]);
}
