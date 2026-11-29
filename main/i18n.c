#include "i18n.h"
#include "app_settings.h"

static const char *const STRINGS[STR_COUNT][LANG_COUNT] = {
    [STR_SHELL_APPS]         = { "APPS",          "应用",          "アプリ" },
    [STR_HOME_OPEN_APPS]     = { "OK  Apps →",    "OK  应用 →",    "OK  アプリ →" },
    [STR_HOME_MONTH_DAY]     = { "DAY %d/%d",     "本月 %d/%d",    "今月 %d/%d" },
    [STR_HOME_CPU]           = { "CPU",           "CPU",           "CPU" },
    [STR_HOME_FREE]          = { "FREE",          "空闲",          "空き" },
    [STR_HOME_FPS]           = { "FPS",           "帧率",          "FPS" },
    [STR_HOME_TASKS]         = { "TASKS",         "任务",          "TASKS" },
    [STR_HOME_UPTIME]        = { "UPTIME",        "运行",          "稼働" },
    [STR_HOME_READY]         = { "OK",            "就绪",          "正常" },
    [STR_HOME_INIT]          = { "INIT",          "初始化",        "初期化" },
    [STR_HOME_NA]            = { "N/A",           "未连接",        "未接続" },
    [STR_HOME_VOL]           = { "VOL",           "音量",          "音量" },
    [STR_HOME_BAT]           = { "BAT",           "电量",          "電池" },
    [STR_HOME_BL]            = { "BL",            "亮度",          "輝度" },

    [STR_HINT_HOME]          = { "UP/DN Page · OK Apps",   "上下翻页 · OK 应用",   "上下ページ · OK Apps" },
    [STR_HINT_MENU]          = { "UP/DN Move · Hold Back", "上下选择 · 长按返回",  "上下選択 · 長押し戻る" },
    [STR_HINT_BACK]          = { "Hold OK Back",           "长按 OK 返回",         "OK長押しで戻る" },
    [STR_HINT_CALENDAR]      = { "UP/DN Month · Dbl Jump",   "上下切月 · 双击跳转",    "上下月 · 2回年月移動" },
    [STR_HINT_RECORDER]      = { "UP/DN Select · OK Run",  "上下选择 · OK 执行",   "上下選択 · OK 実行" },
    [STR_HINT_MIDI]          = { "OK Play · UP/DN · Dbl View", "OK 启停 · 上下切曲 · 双击切页", "OK 再生 · 上下選曲 · 2回切替" },
    [STR_HINT_GALLERY]       = { "UP/DN Art · Dbl Full", "上下切图 · 双击全屏",  "上下切替 · 2回全画面" },
    [STR_HINT_STOPWATCH]     = { "OK Run · Dbl Lap/Reset", "OK 启停 · 双击计次",   "OK 開始 · 2回Lap" },
    [STR_HINT_COUNTDOWN]     = { "UP/DN Set · Dbl Custom", "上下设时 · 双击自定义", "上下設定 · 2回Custom" },
    [STR_HINT_DICE]          = { "UP/DN Die · OK Roll",    "上下切骰 · OK 掷骰",   "上下選択 · OK 振る" },
    [STR_HINT_PONG]          = { "Hold UP/DN · OK Pause",  "按住上下 · OK 暂停",   "長押し移動 · OK 一時停止" },
    [STR_HINT_TOTP]          = { "UP/DN Account · Demo",   "上下切号 · 演示密钥",  "上下切替 · Demo鍵" },
    [STR_HINT_SYSTEM]        = { "UP/DN Scroll · OK Bench","上下滚动 · OK 基准",   "上下移動 · OK 計測" },
    [STR_HINT_SETTINGS]      = { "UP/DN Move · OK Edit",   "上下移动 · OK 修改",   "上下移動 · OK 編集" },

    [STR_APP_CALENDAR]       = { "Calendar",      "日历",          "カレンダー" },
    [STR_SUB_CALENDAR]       = { "Monthly View",  "月历视图",      "月間表示" },
    [STR_APP_RECORDER]       = { "Recorder",      "录音机",        "レコーダー" },
    [STR_SUB_RECORDER]       = { "4s ADPCM",      "4秒录音",       "4秒録音" },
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
    [STR_PETS_STAGE4]        = { "STAGE 4",       "第4阶段",       "STAGE 4" },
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
    [STR_SC_SKIN_SERIES]     = { "Test Collection / XVIII", "忒斯特收藏 / XVIII", "Test Collection / XVIII" },
    [STR_SC_FULL]            = { "FULL",          "全景",          "全体" },
    [STR_SC_MID]             = { "MID",           "中景",          "中景" },
    [STR_SC_FOCUS]           = { "FOCUS",         "特写",          "注目" },
    [STR_SC_CLOSE]           = { "CLOSE",         "近景",          "拡大" },
    [STR_SC_PAUSED]          = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SC_BDAY_TODAY]      = { "★ Happy Birthday 07.06! ★", "★ 07.06 迷迭香生日快乐! ★", "★ 07.06 お誕生日おめでとう! ★" },
    [STR_SC_BDAY_IN]         = { "B-Day 07.06 · in %dd", "生日 07.06 · 还有 %d 天", "誕生日 07.06 · あと %d 日" },
    [STR_SC_PROFILE]         = { "Feline · 142cm · Columbia", "菲林 · 142cm · 哥伦比亚", "フェリーン · 142cm · コロンビア" },
    [STR_SC_QUOTE]           = { "These chess pieces will always walk beside her.", "不论前进的方向是哪里，这些棋子都会陪着她。", "どこへ進んでも、この駒たちはいつも傍にいる。" },
    [STR_APP_DOCUMENTS]      = { "Documents",     "档案文献",      "アーカイブ" },
    [STR_SUB_DOCUMENTS]      = { "Rosmontis Files", "迷迭香档案",  "ロスモンティス資料" },
    [STR_HINT_DOCUMENTS_LIST]= { "UP/DN Move · OK Open · Hold Back", "上下选篇 · OK 阅读 · 长按返回", "上下選択 · OK 開く · 長押し戻る" },
    [STR_HINT_DOCUMENTS_READ]= { "UP/DN Scroll · OK Auto · Dbl Top", "上下翻页 · OK 自动 · 双击回顶", "上下移動 · OK 自動 · 2回先頭" },
    [STR_DOC_FILES_FMT]      = { "%d Files",      "%d 篇档案",     "%d 件の資料" },
    [STR_DOC_AUTO]           = { "AUTO",          "自动",          "AUTO" },
    [STR_DOC_T0]             = { "Basic Profile & Resume", "基础档案与客观履历", "基本情報・経歴" },
    [STR_DOC_T1]             = { "Clinical Analysis", "临床诊断分析", "臨床診断分析" },
    [STR_DOC_T2]             = { "Archive File 1", "档案资料一", "第一資料" },
    [STR_DOC_T3]             = { "Archive File 2", "档案资料二", "第二資料" },
    [STR_DOC_T4]             = { "Archive File 3", "档案资料三", "第三資料" },
    [STR_DOC_T5]             = { "Archive File 4", "档案资料四", "第四資料" },
    [STR_DOC_T6]             = { "Promotion Record", "晋升资料", "昇進記録" },
    [STR_DOC_T7]             = { "Module: \"Notes\"", "模组故事《“记事”》", "モジュール「覚え書き」" },
    [STR_DOC_S0]             = { "RE45 · Profile", "RE45 · 履历", "RE45 · 経歴" },
    [STR_DOC_S1]             = { "Kal'tsit · Medical", "凯尔希 · 临床", "Kal'tsit · 診断" },
    [STR_DOC_S2]             = { "KK · Field Audio", "场记员 KK 录音", "KK · 録音" },
    [STR_DOC_S3]             = { "Engineering Log", "工程部个人记录", "開発部メモ" },
    [STR_DOC_S4]             = { "Elite Op Dossier", "精英干员档案", "Elite Op" },
    [STR_DOC_S5]             = { "Naming & Loken", "命名与水箱", "命名・ロケン" },
    [STR_DOC_S6]             = { "Whitesmith · E2", "Whitesmith · 精二", "Whitesmith · E2" },
    [STR_DOC_S7]             = { "Outcast & Pith", "Outcast · 记事", "Outcast・Pith" },
    [STR_APP_MOOD]           = { "Mood",          "心情卡片",      "ムード" },
    [STR_SUB_MOOD]           = { "Home3 & Mood",  "状态与主页定制", "気分とカード設定" },
    [STR_HINT_MOOD]          = { "OK Mood · Dbl Style · Hold Line", "OK 设心情 · 双击版式 · 长按切行", "OK 設定 · 2回様式 · 長押し切替" },
    [STR_MOOD_STYLE_SPLIT]   = { "Split",         "双卡分栏",      "分割表示" },
    [STR_MOOD_STYLE_CARD]    = { "Card",          "名片优先",      "名刺重視" },
    [STR_MOOD_STYLE_PET]     = { "Pet",           "桌宠优先",      "ペット重視" },
    [STR_MOOD_SHOW_NOTE]     = { "Note",          "心情签名",      "一言メモ" },
    [STR_MOOD_SHOW_HANDLE]   = { "Handle",        "联系方式",      "連絡先" },
    [STR_MOOD_0]             = { "Focused",       "专注中",        "集中" },
    [STR_MOOD_1]             = { "Chill",         "轻松惬意",      "リラックス" },
    [STR_MOOD_2]             = { "Happy",         "心情很好",      "ハッピー" },
    [STR_MOOD_3]             = { "Creative",      "灵感涌现",      "創作中" },
    [STR_MOOD_4]             = { "Gaming",        "游戏中",        "ゲーム中" },
    [STR_MOOD_5]             = { "Break",         "小憩一杯",      "休憩中" },
    [STR_MOOD_6]             = { "Sleepy",        "有点困了",      "眠い" },
    [STR_MOOD_7]             = { "Busy",          "忙碌勿扰",      "多忙" },
    [STR_MOOD_TAG_0]         = { "Locked in on the task ahead", "专注当下，稳步推进", "目の前の作業に集中中" },
    [STR_MOOD_TAG_1]         = { "Slow pace and steady breath", "放慢节奏，惬意片刻", "ゆるやかに過ごす時間" },
    [STR_MOOD_TAG_2]         = { "Good vibes all around today", "今日份的好心情已送达", "今日はなんだかいい気分" },
    [STR_MOOD_TAG_3]         = { "Turning sparks into code & art", "把闪光点化作代码与旋律", "ひらめきを形にする時間" },
    [STR_MOOD_TAG_4]         = { "Ready for co-op & duels", "准备就绪，欢迎联机对局", "協力・対戦いつでもOK" },
    [STR_MOOD_TAG_5]         = { "Stepping away for a warm cup", "暂别屏幕，享受片刻茶歇", "コーヒーブレイク中" },
    [STR_MOOD_TAG_6]         = { "Running on low battery", "电量告急，准备小睡一会儿", "バッテリー残量わずか…" },
    [STR_MOOD_TAG_7]         = { "Headphones on, please knock", "处理要务中，请稍候联系", "取り込み中・通知オフ" },
    [STR_HOME3_PET_TRUST]    = { "Trust %u%%",    "信赖 %u%%",     "信頼 %u%%" },
    [STR_APP_SYSTEM]         = { "System",        "系统",          "システム" },
    [STR_SUB_SYSTEM]         = { "Telemetry",     "硬件遥测",      "状態監視" },
    [STR_APP_SETTINGS]       = { "Settings",      "设置",          "設定" },
    [STR_SUB_SETTINGS]       = { "System Config", "系统配置",      "本体設定" },

    [STR_CAL_TODAY]          = { "Today",         "今天",          "今日" },
    [STR_CAL_JUMP_TITLE]     = { "Jump to Date",  "跳转年月",      "年月へ移動" },
    [STR_CAL_JUMP_HINT]      = { "UP/DN ±1 · OK Next", "上下调值 · OK 下步", "上下±1 · OK 次へ" },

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
    [STR_HINT_MIDI_LIST]     = { "UP/DN Move · OK Play · Hold Back", "上下选曲 · OK 播放 · 长按返回", "上下選択 · OK 再生 · 長押し戻る" },
    [STR_HINT_MIDI_INFO]     = { "UP/DN Track · Dbl Now · Hold Back", "上下切曲 · 双击回播 · 长按返回", "上下切替 · 2回再生 · 長押し戻る" },
    [STR_MIDI_NOW]           = { "Now",           "播放",          "再生" },
    [STR_MIDI_LIST]          = { "List",          "歌单",          "一覧" },
    [STR_MIDI_INFO]          = { "Info",          "背景",          "解説" },
    [STR_MIDI_NOTES_FMT]     = { "%u notes · Casio CTK-230", "%u 音符 · Casio CTK-230", "%u 音符 · Casio CTK-230" },
    [STR_MIDI_SUB_FALLBACK]  = { "Embedded SMF · Piano Synth", "内置 MIDI · 钢琴合成", "内蔵 MIDI · ピアノ音源" },
    [STR_MIDI_BG_FALLBACK]   = {
        "Classic MIDI arrangement rendered on the onboard 12-voice Casio CTK-230 wavetable piano synth.",
        "使用内置 Casio CTK-230 钢琴波表与 12 复音合成器实时演奏的经典 MIDI 曲目。",
        "内蔵 Casio CTK-230 ピアノウェーブテーブルと12音ポリフォニー音源で奏でるクラシック MIDI 楽曲。"
    },
    [STR_MIDI_SUB_DAL]       = { "sweet ARMS · Date A Live (2013)", "sweet ARMS · 约会大作战 OP1 (2013)", "sweet ARMS · デート・ア・ライブ OP1 (2013)" },
    [STR_MIDI_BG_DAL]        = {
        "Opening theme of the 2013 anime Date A Live by sweet ARMS (composed by Go Sakabe). Known for its dramatic string-and-piano arpeggios and sweeping chorus.",
        "2013年动画《约会大作战》第一季片头曲，由 sweet ARMS 演唱、坂部刚作曲。以急促的钢琴琶音与宏大的交响式副歌广为人知。",
        "2013年アニメ『デート・ア・ライブ』第1期OP主題歌（歌：sweet ARMS、作曲：坂部剛）。劇的なピアノのアルペジオと壮大なサビが印象的な一曲。"
    },
    [STR_MIDI_SUB_GOS]       = { "Takeshi Abo · Steins;Gate (2009)", "阿保刚 · 命运石之门 (2009)", "阿保剛 · シュタインズ・ゲート (2009)" },
    [STR_MIDI_BG_GOS]        = {
        "Main theme of the 2009 visual novel Steins;Gate, composed by Takeshi Abo. Its poignant, recurring piano motif captures the loneliness and resolve of crossing worldlines.",
        "2009年科学幻想视觉小说《命运石之门》核心主题曲，由阿保刚作曲。忧郁而坚定的标志性钢琴旋律贯穿全作，象征跨越世界线的抉择。",
        "2009年ADV『STEINS;GATE』のメインテーマ（作曲：阿保剛）。世界線を越える孤独と決意を静かに描く、切なくも象徴的なピアノ曲。"
    },
    [STR_MIDI_SUB_L5J]       = { "fripSide · Railgun OP2 (2010)", "fripSide · 某科学的超电磁炮 OP2 (2010)", "fripSide · 超電磁砲 OP2 (2010)" },
    [STR_MIDI_BG_L5J]        = {
        "Second opening theme of A Certain Scientific Railgun (2010) by fripSide. Blends Satoshi Yaginuma's driving synth leads with uplifting trance-pop chords.",
        "2010年动画《某科学的超电磁炮》后期片头曲，由 fripSide 创作演唱。八木沼悟志疾走感十足的电子旋律与高音副歌极具代表性。",
        "2010年アニメ『とある科学の超電磁砲』後期OP（fripSide）。疾走感あふれるシンセと伸びやかなメロディが光る代表曲。"
    },
    [STR_MIDI_SUB_OMR]       = { "fripSide · Railgun OP1 (2009)", "fripSide · 某科学的超电磁炮 OP1 (2009)", "fripSide · 超電磁砲 OP1 (2009)" },
    [STR_MIDI_BG_OMR]        = {
        "Iconic 2009 debut single of fripSide's second era and first OP of A Certain Scientific Railgun. Famous across Niconico and Bilibili for its electrifying intro riff.",
        "2009年动画《某科学的超电磁炮》首支片头曲，也是 fripSide 二期出道单曲。凭借极具穿透力的前奏与副歌，成为日系二次元经典曲目之一。",
        "2009年アニメ『とある科学の超電磁砲』初代OPで、第2期fripSideのデビュー曲。象徴的なイントロでアニメ音楽史に刻まれた名曲。"
    },
    [STR_MIDI_SUB_SB]        = { "Anohana ED (2011 / ZONE 2001)", "未闻花名 ED (2011 / ZONE 2001)", "あの花 ED (2011 / ZONE 2001)" },
    [STR_MIDI_BG_SB]         = {
        "Originally a 2001 hit by ZONE, covered as the 2011 ending theme of Anohana: The Flower We Saw That Day. A nostalgic farewell ballad about summer memories and promises.",
        "原曲为 ZONE 于 2001 年发行的名曲，2011 年作为动画《未闻花名》片尾曲由角色声优翻唱。温柔的旋律寄托着关于盛夏与十年前约定的怀念。",
        "2001年にZONEが発表した名曲の2011年アニメ『あの花』EDカバー版。夏の思い出と10年後の約束を歌う不朽のバラード。"
    },
    [STR_MIDI_SUB_SN]        = { "fripSide · Railgun S OP1 (2013)", "fripSide · 超电磁炮 S OP1 (2013)", "fripSide · 超電磁砲S OP1 (2013)" },
    [STR_MIDI_BG_SN]         = {
        "Opening theme for the Sisters arc of A Certain Scientific Railgun S (2013) by fripSide. Topped the Oricon chart with a tense, emotional drive matching Misaka's resolve.",
        "2013年《某科学的超电磁炮 S》妹妹篇片头曲，由 fripSide 演唱并夺得 Oricon 周榜冠军。紧凑沉稳的节奏映衬出御坂美琴面对命运时的挣扎与决意。",
        "2013年アニメ『とある科学の超電磁砲S』OP1（fripSide）。オリコン週間1位を獲得し、シスターズ編の緊迫感と想いを力強く描いた楽曲。"
    },
    [STR_MIDI_SUB_TIY]       = { "sweet ARMS · Date A Live II (2014)", "sweet ARMS · 约会大作战 II OP (2014)", "sweet ARMS · デート・ア・ライブII (2014)" },
    [STR_MIDI_BG_TIY]        = {
        "Opening theme of Date A Live II (2014) by sweet ARMS. Continues the series' signature symphonic-rock energy with bright piano runs and urgent harmonies.",
        "2014年动画《约会大作战》第二季片头曲，依然由 sweet ARMS 演唱。延续首季华丽弦乐与明快钢琴交织的疾走感，展现更加热血的氛围。",
        "2014年アニメ『デート・ア・ライブII』OP主題歌（sweet ARMS）。華やかなストリングスと軽快なピアノが疾走する続編の定番曲。"
    },
    [STR_MIDI_SUB_THSMS]     = { "U2 Akiyama · Touhou (2004)", "秋山うに · 东方萃梦想 (2004)", "あきやまうに · 東方萃夢想 (2004)" },
    [STR_MIDI_BG_THSMS]      = {
        "Title theme of the 2004 Touhou Project fighting game Immaterial and Missing Power by U2 Akiyama. A beloved festive yet wistful Eastern-style melody.",
        "2004年东方Project格斗作《东方萃梦想》标题曲，由黄昏边境的秋山うに（U2）作曲。以和风笛韵与钢琴旋律描绘宴会喧嚣过后淡淡的哀愁。",
        "2004年格闘ゲーム『東方萃夢想』タイトル曲（作曲：あきやまうに）。和風テイストと切なさが溶け合う、東方アレンジでも屈指の人気曲。"
    },
    [STR_MIDI_SUB_FLANDRE]   = { "BeatMARIO · Touhou Remix (2006)", "BeatMARIO · 东方同人经典 (2006)", "ビートまりお · 東方アレンジ (2006)" },
    [STR_MIDI_BG_FLANDRE]    = {
        "Iconic 2006 doujin remix by BeatMARIO (COOL&CREATE) of ZUN's U.N. Owen Was Her? from Touhou EoSD. Renowned in rhythm games and Niconico for its frantic arpeggios.",
        "2006年 COOL&CREATE 的 BeatMARIO 对《东方红魔乡》芙兰朵露主题曲的传奇二次创作，也是音游与早期弹幕站最具代表性的高燃神曲之一。",
        "2006年にビートまりお（COOL&CREATE）が発表した『U.N.オーエンは彼女なのか？』の伝説的アレンジ。音ゲーや動画サイトで一世を風靡。"
    },
    [STR_MIDI_SUB_NYARUKO]   = { "Nyaruko-san W OP (2013)", "潜行吧！奈亚子W OP (2013)", "這いよれ！ニャル子さんW OP (2013)" },
    [STR_MIDI_BG_NYARUKO]    = {
        "Opening theme Koi wa Chaos no Shimobe Nari of Nyaruko-san W (2013), composed by Hidekazu Tanaka. Famous for its hyper-energetic tempo and catchy chants.",
        "2013年动画《潜行吧！奈亚子W》片头曲（原名《恋は渾沌の隷也》，田中秀和作曲）。以极高能量的爵士摇滚编曲与洗脑的“SAN值归零”节奏闻名。",
        "2013年アニメ『這いよれ！ニャル子さんW』OP『恋は渾沌の隷也』（作曲：田中秀和）。ハイテンションなブラスとピアノが炸裂する電波ソング。"
    },
    [STR_MIDI_SUB_FAIRY]     = { "Yuki Kajiura · Mai-HiME (2004)", "梶浦由记 · 舞-HiME 插曲 (2004)", "梶浦由記 · 舞-HiME 挿入歌 (2004)" },
    [STR_MIDI_BG_FAIRY]      = {
        "Hauntingly delicate insert song from the 2004 anime Mai-HiME, composed by Yuki Kajiura and sung by Yuko Miyamura (Alyssa Searrs). Built around crystalline piano and tragic waltz-like chords.",
        "2004年动画《舞-HiME》知名插曲，由梶浦由记作词作曲、宫村优子（饰 艾丽莎·西亚斯）演唱。清冷的钢琴旋律如童话般哀伤动人。",
        "2004年アニメ『舞-HiME』挿入歌（作詞・作曲：梶浦由記、歌：宮村優子）。澄んだピアノの響きが切なさと儚さを紡ぐ名曲。"
    },
    [STR_MIDI_SUB_LOSTONE]   = { "Neru feat. Kagamine Rin (2013)", "Neru feat. 镜音铃 (2013)", "Neru feat. 鏡音リン (2013)" },
    [STR_MIDI_BG_LOSTONE]    = {
        "Landmark 2013 Vocaloid rock anthem written and composed by Neru, sung by Kagamine Rin. Expresses youthful disillusionment and academic pressure with relentless, driving riffs.",
        "2013年由 Neru 词曲、镜音铃演唱的殿堂级 Vocaloid 摇滚名曲（《ロストワンの号哭》）。以凌厉急促的节奏抒发青春期的迷茫与挣扎。",
        "2013年にNeruが作詞・作曲し鏡音リンが歌うボーカロイド・ロックの金字塔。疾走する旋律で思春期の葛藤を鋭く描き出した代表作。"
    },
    [STR_MIDI_SUB_STYX]      = { "MYTH & ROID · Re:ZERO ED1 (2016)", "MYTH & ROID · Re:从零开始 ED1 (2016)", "MYTH & ROID · リゼロ ED1 (2016)" },
    [STR_MIDI_BG_STYX]       = {
        "First ending theme of Re:ZERO -Starting Life in Another World- (2016) by MYTH & ROID. Its dark, hypnotic piano motif mirrors Subaru's endless cycle of Return by Death.",
        "2016年动画《Re:从零开始的异世界生活》第一片尾曲，由 MYTH & ROID 演唱。沉郁循环的钢琴乐句与“死亡回归”的宿命感紧紧相扣。",
        "2016年アニメ『Re:ゼロから始める異世界生活』前期ED（MYTH & ROID）。死に戻りの輪廻を映す重厚で幻想的なピアノが際立つ楽曲。"
    },
    [STR_MIDI_SUB_SHINKAI]   = { "Yuuyu feat. Hatsune Miku (2010)", "ゆうゆ feat. 初音未来 (2010)", "ゆうゆ feat. 初音ミク (2010)" },
    [STR_MIDI_BG_SHINKAI]    = {
        "Beloved 2010 Vocaloid classic by Yuuyu-P featuring Hatsune Miku. Traces a lonely girl sinking to the abyssal sea until a hand of light pulls her back toward the surface.",
        "2010年由ゆうゆ（Yuuyu-P）创作、初音未来演唱的百万再生经典名曲。旋律从深海般的压抑逐步推向高潮，象征绝望中伸出的希望之手。",
        "2010年にゆうゆ（Yuuyu-P）が投稿した初音ミクの名曲。深海の底に沈む少女が光へ手を伸ばす情景をドラマチックに描く名バラード。"
    },
    [STR_MIDI_SUB_OWARI]     = { "Nagi Yanagi × Jun Maeda (2012)", "やなぎなぎ × 麻枝准 (2012)", "やなぎなぎ × 麻枝准 (2012)" },
    [STR_MIDI_BG_OWARI]      = {
        "Title track of the 2012 concept album Owari no Hoshi no Love Song by Nagi Yanagi and Key composer Jun Maeda. A soaring, bittersweet ballad about love at the end of a dying world.",
        "2012年概念专辑《終末の惑星のLove Song》同名主题曲，由麻枝准词曲、やなぎなぎ演唱。以宏大却温柔的旋律讲述末日旅途中的告别与爱。",
        "2012年のコラボアルバム表題曲（作詞・作曲：麻枝准、歌：やなぎなぎ）。滅びゆく星を巡る切ない愛を壮大なメロディで歌い上げる一曲。"
    },

    [STR_GAL_AURORA]         = { "Aurora Wave",   "极光波纹",      "Aurora" },
    [STR_GAL_METABALLS]      = { "Metaballs",     "融球流体",      "Metaballs" },
    [STR_GAL_MANDELBROT]     = { "Mandelbrot",    "曼德勃罗",      "Mandelbrot" },
    [STR_GAL_SUNSET]         = { "Sunset Grid",   "落日网格",      "Sunset Grid" },
    [STR_GAL_STARFIELD]      = { "Starfield",     "星海跃迁",      "星間ワープ" },
    [STR_GAL_MATRIX]         = { "Matrix Rain",   "代码雨幕",      "Matrix" },
    [STR_GAL_FIRE]           = { "Ember Fire",    "余烬火焰",      "炎のゆらぎ" },
    [STR_GAL_COLORBARS]      = { "Color Bars",    "彩条校准",      "Color Bars" },
    [STR_GAL_LIVE]           = { "LIVE",          "动态",          "LIVE" },
    [STR_GAL_PAUSED]         = { "PAUSED",        "暂停",          "停止" },
    [STR_GAL_SLIDE]          = { "SLIDE",         "幻灯",          "自動" },
    [STR_GAL_STATIC]         = { "STATIC",        "静态",          "静止" },
    [STR_GAL_ARTWORKS]       = { "%d Artworks",   "%d 幅画作",     "%d 作品" },

    [STR_SW_READY]           = { "READY",         "就绪",          "待機" },
    [STR_SW_RUNNING]         = { "RUNNING",       "计时中",        "計測中" },
    [STR_SW_PAUSED]          = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SW_NO_LAPS]         = { "No laps recorded",   "暂无计次记录",     "Lap記録なし" },
    [STR_SW_LAP]             = { "LAP",                "计次",             "LAP" },

    [STR_CD_READY]           = { "READY",         "就绪",          "待機" },
    [STR_CD_RUNNING]         = { "RUNNING",       "倒计时中",      "計測中" },
    [STR_CD_PAUSED]          = { "PAUSED",        "已暂停",        "一時停止" },
    [STR_CD_TIMEUP]          = { "TIME UP!",      "时间到!",       "終了!" },
    [STR_CD_PRESETS]         = { "PRESET",        "预设",          "PRESET" },
    [STR_CD_CUSTOM]          = { "Custom",        "自定义",        "Custom" },
    [STR_CD_CUSTOM_TITLE]    = { "Custom Timer",  "自定义倒计时",  "Custom Timer" },
    [STR_CD_CUSTOM_HINT]     = { "UP/DN ±1 · OK Next", "上下调值 · OK 下步", "上下±1 · OK 次へ" },

    [STR_DICE_ROLLING]       = { "ROLLING...",    "投掷中...",     "回転中..." },
    [STR_DICE_ROLL]          = { "ROLL",          "投掷",          "結果" },
    [STR_DICE_HISTORY]       = { "RECENT",        "最近",          "履歴" },
    [STR_DICE_TAP_OK]        = { "OK Roll · Dbl Qty", "OK 掷骰 · 双击数量", "OK 振る · 2回数" },

    [STR_PONG_YOU]           = { "YOU",           "玩家",          "YOU" },
    [STR_PONG_CPU]           = { "CPU",           "电脑",          "CPU" },
    [STR_PONG_READY]         = { "OK START",      "OK 开始",       "OK 開始" },
    [STR_PONG_PAUSED]        = { "PAUSED",        "已暂停",        "一時停止" },
    [STR_PONG_WIN]           = { "YOU WIN!",      "你赢了!",       "勝利!" },
    [STR_PONG_LOSE]          = { "CPU WINS",      "电脑获胜",      "CPU勝利" },
    [STR_PONG_RALLY]         = { "RALLY",         "回合",          "RALLY" },

    [STR_TOTP_DEMO_BADGE]    = { "DEMO",          "演示",          "DEMO" },
    [STR_TOTP_VAULT_BADGE]   = { "VAULT",         "密钥库",        "保管庫" },
    [STR_TOTP_DEMO_NOTE]     = { "Demo keys · Set RTC time", "演示密钥 · 请先校准时间", "Demo鍵 · 時刻設定推奨" },
    [STR_TOTP_EMPTY]         = { "No Accounts",   "暂无账号",      "登録なし" },
    [STR_TOTP_EMPTY_NOTE]    = { "Send keys via BT", "通过蓝牙推送密钥", "BTで鍵を送信" },

    [STR_SYS_BENCH_RUN]      = { "BENCHMARK",     "渲染基准",      "BENCHMARK" },
    [STR_SYS_BENCH_PAUSE]    = { "PAUSED",        "已暂停",        "停止中" },
    [STR_SYS_BENCH_LINEAR]   = { "LINEAR",        "线性",          "LINEAR" },
    [STR_SYS_BENCH_EASE]     = { "EASE",          "缓动",          "EASE" },
    [STR_SYS_BENCH_HINT]     = { "OK Pause · Dbl Curve", "OK 启停 · 双击曲线", "OK 停止 · 2回曲線" },

    [STR_SET_BRIGHTNESS]     = { "Brightness",    "屏幕亮度",      "画面輝度" },
    [STR_SET_VOLUME]         = { "Volume",        "系统音量",      "音量" },
    [STR_SET_APPEARANCE]     = { "Theme",         "外观模式",      "外観" },
    [STR_SET_ACCENT]         = { "Accent",        "强调色",        "Accent" },
    [STR_SET_CLOCK_THEME]    = { "Clockface",     "表盘主题",      "時計Theme" },
    [STR_SET_TIME_FMT]       = { "Time Format",   "时间制式",      "時刻形式" },
    [STR_SET_LANGUAGE]       = { "Language",      "语言",          "言語" },
    [STR_SET_SYSMON]         = { "Sysmon",        "性能浮窗",      "Sysmon" },
    [STR_SET_STATUS_BAR]     = { "Status Bar",    "顶栏显示",      "上部バー" },
    [STR_SB_TITLE_ONLY]      = { "Title",         "仅标题",        "タイトル" },
    [STR_SET_TIME]           = { "Time",          "时间",          "時刻" },
    [STR_SET_DATE]           = { "Date",          "日期",          "日付" },
    [STR_SET_TIMEZONE]       = { "Timezone",      "时区",          "Timezone" },
    [STR_SET_DST]            = { "Daylight",      "夏令时",        "夏時間" },
    [STR_SET_NTP_SYNC]       = { "NTP Sync",      "NTP 校时",      "NTP 同期" },
    [STR_SET_AUTODIM]        = { "Auto-Dim",      "自动息屏",      "自動減光" },
    [STR_SET_NETWORK]        = { "Network",       "网络配置",      "Network" },
    [STR_SET_ABOUT]          = { "About",         "关于本机",      "端末情報" },
    [STR_SET_DEFAULTS]       = { "Defaults",      "恢复默认",      "初期化" },
    [STR_SET_RESTORE]        = { "Restore",       "重置",          "戻す" },
    [STR_SET_CONFIRM]        = { "Confirm?",      "确认重置?",     "確認?" },
    [STR_HINT_NETWORK]       = { "UP/DN Move · OK Action", "上下选择 · OK 执行", "上下移動 · OK 実行" },
    [STR_HINT_ABOUT]         = { "UP/DN Scroll · Hold Back", "上下滚动 · 长按返回", "上下移動 · 長押し戻る" },
    [STR_DST_PLUS1]          = { "+1h",           "+1时",          "+1時間" },
    [STR_NET_WIFI]           = { "Wi-Fi",         "Wi-Fi",         "Wi-Fi" },
    [STR_NET_SSID]           = { "SSID",          "网络名称",      "SSID" },
    [STR_NET_IP]             = { "IP Addr",       "IP 地址",       "IP Addr" },
    [STR_NET_NTP_AUTO]       = { "Auto NTP",      "自动校时",      "自動同期" },
    [STR_NET_NTP_NOW]        = { "NTP Sync",      "立即校时",      "今すぐ同期" },
    [STR_NET_BT]             = { "Bluetooth",     "蓝牙",          "Bluetooth" },
    [STR_NET_BT_NAME]        = { "BT Name",       "蓝牙名称",      "BT名" },
    [STR_NET_AUTO]           = { "Auto",          "自动",          "Auto" },
    [STR_NET_MANUAL]         = { "Manual",        "手动",          "Manual" },
    [STR_NET_ON]             = { "On",            "开启",          "On" },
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
    [STR_NET_STUB]           = { "On",            "开启",          "On" },
    [STR_NET_UNCONF]         = { "Unset",         "未配置",        "未設定" },
    [STR_NET_NOTICE]         = { "Pair via BLE with SN AR-... to send Wi-Fi, NTP & TOTP", "开启蓝牙后用主机工具配对并输入序列号 SN，可下发 Wi-Fi、校时与 2FA 密钥", "BLE接続後にシリアル番号(SN)で認証し、Wi-Fi・時刻・2FA鍵を送信できます" },
    [STR_ABOUT_FW]           = { "FIRMWARE",      "固件信息",      "FIRMWARE" },
    [STR_ABOUT_HW]           = { "HARDWARE & SN", "硬件与序列号",  "HARDWARE & SN" },
    [STR_ABOUT_MEM]          = { "MEMORY & STORAGE", "存储与内存", "MEMORY & STORAGE" },
    [STR_ABOUT_CONN]         = { "CONNECTIVITY & TIME", "网络与时钟", "通信と時刻" },
    [STR_ABOUT_VER]          = { "Version",       "版本",          "Version" },
    [STR_ABOUT_BUILD]        = { "Build",         "构建",          "Build" },
    [STR_ABOUT_SN]           = { "SN",            "序列号",        "SN" },
    [STR_ABOUT_STORAGE]      = { "Storage",       "持久区",        "保存領域" },
    [STR_ABOUT_DRAM]         = { "Free DRAM",     "可用内存",      "Free DRAM" },

    [STR_THEME_DARK]         = { "Dark",          "深色",          "Dark" },
    [STR_THEME_LIGHT]        = { "Light",         "浅色",          "Light" },
    [STR_ACCENT_TEAL]        = { "Teal",          "青绿",          "Teal" },
    [STR_ACCENT_GOLD]        = { "Gold",          "琥珀",          "Gold" },
    [STR_ACCENT_CORAL]       = { "Coral",         "珊瑚",          "Coral" },
    [STR_ACCENT_ASTRAL]      = { "Astral",        "星蓝",          "Astral" },
    [STR_SYSMON_OFF]         = { "Off",           "关闭",          "Off" },
    [STR_SYSMON_PERF]        = { "Perf",          "仅性能",        "性能のみ" },
    [STR_SYSMON_BOTH]        = { "Both",          "全部",          "両方" },
    [STR_DIM_OFF]            = { "Off",           "关闭",          "Off" },

    [STR_CLK_MINIMAL]        = { "Minimal",       "极简数字",      "Minimal" },
    [STR_CLK_BIG_DIG]        = { "Big Digital",   "大号数字",      "Big Digital" },
    [STR_CLK_ANALOG]         = { "Analog",        "模拟指针",      "Analog" },
    [STR_CLK_ORBITAL]        = { "Orbital",       "双环星轨",      "Orbital" },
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
