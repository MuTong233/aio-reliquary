#include "doc_rosmon_data.h"

/* Source: PRTS Wiki (prts.wiki) — 迷迭香 / Rosmontis (RE45 / char_391_rosmon) */

const rosmon_doc_t g_rosmon_docs[DOC_ROSMON_COUNT] = {
    /* 0: Basic Profile, Physical Exam & Objective Resume */
    {
        .title_id = STR_DOC_T0,
        .tag_id = STR_DOC_S0,
        .body = {
            "[Code Name] Rosmontis\n"
            "[Gender] Female\n"
            "[Combat Exp] 1 Year\n"
            "[Place of Birth] Columbia\n"
            "[Birthday] July 6\n"
            "[Race] Feline\n"
            "[Height] 142 cm\n"
            "[Infection] Originium crystals present on body surface; confirmed Infected.\n\n"
            "[Physical Exam]\n"
            "Physical Strength: Normal / [REDACTED]\n"
            "Mobility: Standard / Excellent\n"
            "Physiological Endurance: Normal / Outstanding\n"
            "Tactical Acumen: Standard / --\n"
            "Combat Skill: Normal / Standard\n"
            "Originium Arts Assimilation: Outstanding / --\n\n"
            "These test results reflect the upper limits measurable for Rosmontis and her Originium Arts. All active Arts tests involving her are conducted outdoors.\n\n"
            "[Objective Resume]\n"
            "Rosmontis, Rhodes Island Elite Operator, commands an exceedingly rare form of Originium Arts. She excels in engaging large creatures, breaching hard targets, halting failing facilities, and terminating localized conflicts, demonstrating immense battlefield control in assault, positional, and annihilation operations. Assigned by Kal'tsit as a core annihilation initiator. All other files are sealed in high-clearance archives.",

            "【代号】迷迭香\n"
            "【性别】女\n"
            "【战斗经验】一年\n"
            "【出身地】哥伦比亚\n"
            "【生日】7月6日\n"
            "【种族】菲林\n"
            "【身高】142cm\n"
            "【矿石病感染情况】体表有源石结晶分布，参照医学检测报告，确认为感染者。\n\n"
            "【综合体检测试】\n"
            "物理强度：普通 / [已涂黑]\n"
            "战场机动：标准 / 优良\n"
            "生理耐受：普通 / 卓越\n"
            "战术规划：标准 / ——\n"
            "战斗技巧：普通 / 标准\n"
            "源石技艺适应性：卓越 / ——\n\n"
            "以上测试结果分属于干员迷迭香及其源石技艺所能达到的测量上限。与迷迭香源石技艺有关的可用测试将全部迁移至室外进行。\n\n"
            "【客观履历】\n"
            "迷迭香，罗德岛精英干员，熟练掌握极稀有的源石技艺，于对抗大型生物，破坏硬目标，设施紧急制动与中断小规模冲突等任务中表现出色，并于攻坚战、阵地战与歼灭战中体现出极强的战场掌控力与显著的战术价值。现由凯尔希指派，作为歼灭战的核心发起人之一发挥作用。迷迭香的所有其他档案皆移入高权限资料库。",

            "【コードネーム】ロスモンティス\n"
            "【性別】女\n"
            "【戦闘経験】1年\n"
            "【出身地】クルビア\n"
            "【誕生日】7月6日\n"
            "【種族】フェリーン\n"
            "【身長】142cm\n"
            "【鉱石病感染状況】体表に源石結晶が分布。検査報告に基づき感染者と認定。\n\n"
            "【総合身体検査】\n"
            "物理強度：普通 / [黒塗り]\n"
            "戦場機動：標準 / 優秀\n"
            "生理耐性：普通 / 卓越\n"
            "戦術立案：標準 / ——\n"
            "戦闘技術：普通 / 標準\n"
            "アーツ適性：卓越 / ——\n\n"
            "上記はロスモンティス本人及び彼女のアーツが到達し得る測定上限の結果である。彼女のアーツに関する実技試験はすべて屋外へ移行される。\n\n"
            "【経歴】\n"
            "ロドス・アイランドのエリートオペレーター。極めて希少なアーツを操り、大型生物の制圧、硬目標の破壊、施設の緊急停止などで際立つ戦場掌握力を発揮する。現在はケルシーの指揮の下、殲滅戦の中核として作戦に従事。その他の記録はすべて高機密アーカイブへ移管済み。"
        },
    },

    /* 1: Clinical Analysis */
    {
        .title_id = STR_DOC_T1,
        .tag_id = STR_DOC_S1,
        .body = {
            "Imaging tests show blurred outlines in several organs with abnormal shadows and irregular Originium particles in her circulatory system.\n"
            "[Cell-Originium Assimilation] <1%\n"
            "[Blood Originium-Crystal Density] 0.13 u/L\n\n"
            "Yes, Touch, your deduction is largely accurate. While this special subject may be classified as Infected, calling it Oripathy is imprecise. The infected organ at her brainstem is not natural -- as Raidian's scan confirms, it is 100% artificial.\n\n"
            "Unlike Specter, whose CSF is flooded with lethal liquid Originium, the Loken Watertank project sought to suppress Oripathy's side effects -- to manufacture an Infected without Oripathy, a caster needing no staff or theory.\n\n"
            "Remove this artificial organ while it governs her breathing, swallowing, and blood flow? Impossible. It has become part of her life. The Loken Watertank Lab is scrap metal now; Maylander rescued her from the ruins and handed her to us so Columbian corporations could never claim Loken's work.\n\n"
            "Maylander doesn't care if she lives or dies. Her Originium arts unit became her very life -- I have no right to ask her to surrender that.\n"
            "...Morality is our concern, though, not Rhodes Island's.\n\n"
            "-- Dr. Kal'tsit",

            "造影检测结果显示，该干员部分器官轮廓模糊，可见异常阴影，循环系统内源石颗粒检测异常，有矿石病感染迹象。\n"
            "【体细胞与源石融合率】<1%\n"
            "【血液源石结晶密度】0.13u/L\n\n"
            "是的，Touch，你的推论大体上是准确的。这个特殊个体也许可以被称作是感染者，但这很难说是矿石病。处于她脑干处的感染器官并非天然生成。没错……人工植入。参考过Raidian的探测报告以后，我们可以确定，这个装置是百分百的人造产物。\n\n"
            "被施加在这个特殊个体身上的实验，目标之一就是要克制矿石病的不良影响。从立项开始，他们就想要生产一个没有被矿石病感染的感染者，一个不用施术单元的术师，一个无需精深源石技艺理论培训的大师。\n\n"
            "洛肯水箱实验室已是一摊废铁。梅兰德儿童权益保障基金会从废墟中救出了这个特殊个体并秘密转移出国。取出这个令她正常呼吸、吞咽、令血液正常流动的人造器官？我们没这个条件。他们让她的施术单元……成为了她的生命。我还没资格要她放弃自己的生命。\n"
            "……但是，道德是你我的事，却不是罗德岛的。\n\n"
            "——凯尔希医生",

            "造影検査の結果、一部臓器の輪郭が不鮮明で異常な影が見られ、循環器内の源石粒子にも異常が確認された。\n"
            "【細胞と源石の融合率】1%未満\n"
            "【血液中源石結晶密度】0.13u/L\n\n"
            "そうだ、Touch。君の推論は概ね正しい。彼女を感染者と呼ぶことはできても、鉱石病とは言い難い。脳幹にある感染器官は先天的なものではなく、100%人工的なインプラントだ。\n\n"
            "ロケン水槽実験の目的は、鉱石病に侵されぬ感染者——杖も理論も要さぬ術師を造り出すことだった。ラボは今や鉄屑となり、メイランダー財団が廃墟から彼女を救い出し我々へ託した。\n\n"
            "呼吸や嚥下、血流を司るこの人工器官を摘出することは不可能だ。アーツの触媒は彼女の生命そのものとなった。私に彼女の命を諦めろと求める資格はない。\n"
            "……だが、倫理は私と君の問題であって、ロドスの問題ではない。\n\n"
            "——Dr. ケルシー"
        },
    },

    /* 2: Archive File 1 */
    {
        .title_id = STR_DOC_T2,
        .tag_id = STR_DOC_S2,
        .body = {
            "Look, she's just a petite Feline girl on the outside, right? But her Arts... we halted all indoor testing after seeing the data.\n\n"
            "Some people call her Arts a 'psychic entity.' It can spread out into a huge net sensing any motion -- targets usually feel nothing -- or focus on one target like a giant hand. Even at minimum scale it covers several square meters, because she imagines trying to 'grasp' things. Yet she can't burst a transparent kettle from the inside; she can only crush it from the outside, like a physical force entity being molded.\n\n"
            "Based on that 'hand' and 'grip' imagery, at peak focus she wields up to FOUR huge invisible 'hands.' Before impact, we can't even detect the Arts forming! In big temperature swings she even feels 'cold' or 'pain' in her nerves -- and her brain scan proves she genuinely feels it.\n\n"
            "(Voice lowers)\n"
            "I heard an unsettling rumor... They say her brother is still alive inside her. That her Arts are just her brother... reaching out to embrace the earth, or slamming down with all his might.\n"
            "I don't know who started saying that. It gives me the chills.\n\n"
            "-- Recording by Field Recorder Caster KK",

            "唔，她本人就和外表一样，是个小小的菲林姑娘。但是她的法术，虽然我们已经停止在室内进行测试了，不过之前的数据还是能说明很多问题的。\n\n"
            "已经有人开始把她的法术叫做精神实体了。她的法术既能延展成一张感知范围内物体运动状态的“网”，也能单纯地作用在单一个体上，很像一只大手……即使控制在最小范围也会影响好几平方米，大概是因为她想“握住”目标吧。就算是一个透明水壶，她也没办法从里面撑破它，只能从外面挤压。\n\n"
            "根据“手”和“握”的意象，我们推测她在注意力极度集中时最多能运用“四只”巨大但无形的“手”。甚至在它打碎目标前，连法术形成的征兆都观测不到！温差较大时，她使用法术还会感到“冷”或“疼”，而且大脑皮层的活跃度证明这是真的。\n\n"
            "（录音声音逐渐变轻）\n"
            "我听过一个很不靠谱的说法……甚至有些可怕。他们说她的兄弟还活在她的身体里。她的法术就是她的兄弟在……伸出手，拥抱土地，或者用力捶打。真令人不安。\n\n"
            "——场记员术师干员KK的录音",

            "彼女は見た目通りの小さなフェリーンの少女だ。だがそのアーツの危険性から、屋内実験はすべて中止された。\n\n"
            "彼女のアーツは「精神実体」とも呼ばれている。広範囲の動きを感知する「網」にもなり、単体に作用する巨大な「手」にもなる。最小限に抑えても数平方メートルに及ぶのは、対象を「掴む」イメージによるものだろう。透明な水筒さえ内側から壊すことはできず、外側から握り潰すことしかできない。\n\n"
            "集中時には最大4本の見えない巨大な「手」を操り、発動の予兆すら観測できない。寒暖差の下では彼女自身の神経にも「冷たさ」や「痛み」が走るという。\n\n"
            "（録音の声が小さくなる）\n"
            "不穏な噂を聞いたことがある……彼女の中には、まだ兄妹（きょうだい）が生きていると。彼女のアーツは、その兄弟が大地を抱きしめ、叩きつけているのだという噂だ。本当に気味が悪い。\n\n"
            "——記録術師KKの録音データ"
        },
    },

    /* 3: Archive File 2 */
    {
        .title_id = STR_DOC_T3,
        .tag_id = STR_DOC_S3,
        .body = {
            "The patient from Maylander has been training for a while. Unlike other test victims who scream or curl up in fear, she clearly came from a decent, educated family -- until her panic flares up. She fears labs and hates medical gear, and she crushed armor plates into fist-sized lumps midair. Without Logos here, we might've died a few times.\n\n"
            "She exhibits amnesia -- even forgetting technical skills, though reinforcement training helps. Touch guesses she seals memories away, or her Arts erase what haunts her, leaving tangled, anxious emotions behind.\n\n"
            "She gets frustrated with herself whenever she forgets. Her mind burns away concepts just to cope with constant stress. So I decided: she needs a recorder. I built her an easy-input terminal so she can flip back through saved scenes and phrases, reconnecting her feelings to real memories -- like returning lines to a movie.\n\n"
            "Once she asked why shoes weren't allowed indoors; I explained safety and borrowed a pair from Amiya for going out. Amiya brought new shoes herself. They fit well, and the two became friends. Even with all the mysteries left, her life starts from now.\n\n"
            "-- Faded personal note tucked in a folder",

            "梅兰德送来的患者接受干员训练已经一段时间了。她是个受过一定教育的儿童，这是最初印象。只是在精神不稳定时，她对实验室感到恐惧，对医疗器材感到憎恨，甚至能把强度数倍于标准护甲的装置在半空压成拳头大小的一团，若非Logos在场，我们大抵已死过几次。\n\n"
            "她已经暴露出了类似于记忆丧失的症状。Touch猜测她只是把痛苦的记忆封存了起来。她会懊恼自己为什么又忘了，很焦虑，很自责。\n\n"
            "我想她需要一个记录器。我会给她造一台终端，方便输入的那种。这样她就能时常翻阅记录，去重新挖掘出那些场景和词句，让她的情感重新回归事实，规整起来。像是把台词还给电影。\n\n"
            "有一次她问为什么在房间里不让她穿鞋，我一边解释安全问题，一边从阿米娅那里借鞋。阿米娅亲自带着新鞋过来了，很合适，两个孩子交上了朋友。这个患者的生活应该从现在开始，而不是她以前的什么时候。\n\n"
            "——模糊不清的个人记录，被夹在了资料夹里",

            "メイランダーから送られた患者は訓練を続けている。普段は礼儀正しい子だが、発作時は実験室や医療器具への恐怖から、装甲板を一瞬で拳大に圧縮するほど暴走する。Logosがいなければ何度命を落としていたか。\n\n"
            "彼女は解離性健忘に近い症状を抱え、辛い記憶をアーツで封じ込めてしまう。忘れてしまった自分を責め、いつも不安に駆られていた。\n\n"
            "彼女には記録器が必要だと思った。入力しやすい端末を作ってあげれば、いつでも言葉や記憶を読み返し、感情を事実へ繋ぎ止められる。「映画にセリフを返す」ように。\n\n"
            "部屋で靴を履けない理由を聞かれた日、アーミヤが彼女にぴったりの新しい靴を持って来てくれた。二人は友達になった。彼女の人生は「今」から始まるのだ。\n\n"
            "——ファイルに挟まれていた不鮮明な個人メモ"
        },
    },

    /* 4: Archive File 3 */
    {
        .title_id = STR_DOC_T4,
        .tag_id = STR_DOC_S4,
        .body = {
            "[Elite Operator File]\n"
            "1. Infected.\n"
            "2. Personality:\n"
            "   Empathy / Pragmatist.\n"
            "3. Affiliation Notes:\n"
            "   Columbia.\n"
            "   Cooperative tie, catastrophic incident, contract terminated.\n"
            "   Infected, ward, experimental product.\n"
            "   Further details classified.\n"
            "4. Infected Stance:\n"
            "   Belonging, understanding, protection.\n"
            "5. Tactical Doctrine:\n"
            "   Squad core, annihilation, focus.\n"
            "6. [REDACTED] Likelihood:\n"
            "   Moderate.\n"
            "7. Class-B Incidents:\n"
            "   Permitted. Handle with careful guidance.\n"
            "8. Deployment Authority:\n"
            "   Kal'tsit, Amiya\n\n"
            "Added Deployment Authority: Doctor.",

            "【精英干员档案】\n"
            "1 感染者。\n"
            "2 性格：\n"
            "连结感，实践派。\n"
            "3 身份相关：\n"
            "哥伦比亚。\n"
            "合作关系，灾难性突发事件，合同终止。\n"
            "感染者，受保护者，实验产物。\n"
            "禁止透露更多内容。\n"
            "4 感染者身份相关：\n"
            "归属，理解，维护。\n"
            "5 战术要旨：\n"
            "小队核心，歼灭，专注。\n"
            "6 [已涂黑]可能性：\n"
            "中等。\n"
            "7 B类事件：\n"
            "允许。谨慎指导。\n"
            "8 调动许可：\n"
            "凯尔希，阿米娅\n\n"
            "新增调动许可：博士。",

            "【エリートオペレーター資料】\n"
            "1 感染者。\n"
            "2 性格：\n"
            "連結感、実践派。\n"
            "3 身元関連：\n"
            "クルビア。\n"
            "協力関係、破局的事象発生、契約終了。\n"
            "感染者、被保護者、実験産物。\n"
            "詳細の開示は禁止。\n"
            "4 感染者としての意識：\n"
            "帰属、理解、擁護。\n"
            "5 戦術要旨：\n"
            "小隊の中核、殲滅、集中。\n"
            "6 [黒塗り]の可能性：\n"
            "中程度。\n"
            "7 B級事案：\n"
            "許可。慎重な指導が必要。\n"
            "8 配属許可権限：\n"
            "ケルシー、アーミヤ\n\n"
            "追加配属許可：ドクター。"
        },
    },

    /* 5: Archive File 4 */
    {
        .title_id = STR_DOC_T5,
        .tag_id = STR_DOC_S5,
        .body = {
            "Loken Watertank wasn't the root of the rot -- only its symptom. Desperate for data, Loken murdered her brother, and the tragedy began when he forced her brother's extracted 'consciousness' to ignite her artificial organ. Perhaps imagined, perhaps an artifact of scans -- her 'brother' may still linger inside a corner of her mind.\n\n"
            "Whoever backed Loken will meet far worse disaster down that road.\n\n"
            "As for the Elite Operator vote -- two voted no, Pith's side no doubt, while Logos agreed. I'll persuade them. Why? This morning during her checkup, she asked if I remembered her real name. She is beginning to face a past that once shattered her.\n\n"
            "It may be too soon for her to choose a true name, so we can give her a codename first. She will become your family... your teammate.\n\n"
            "[In ancient myth, there was a wondrous herb said to give those who could not face their memories the courage to go on. From this day forward, her codename is Rosmontis.]",

            "洛肯水箱不是问题的源头。事发时，洛肯迫切需要实验结果，梅兰德的报告里明确指出，洛肯出于实验目的已经谋杀了她的兄弟，事故的起因正是洛肯强行以她兄弟被提取出的“意识”，启动了她的感染器官。无论如何，她的“兄弟”可能依然还存在于她大脑的某个部分中。她可能也还不想知道这件事。\n\n"
            "不管洛肯水箱背后的支持者究竟是谁，迟早会有更大的灾难在这条路上等着他们。\n\n"
            "所以，投票的结果……我猜有两个人投了反对票。Logos也同意了，对吧。投反对票的，Pith她们不同意是再正常不过的事，我会去说服她们。原因？今天早上做检查的时候，她问我记不记得她叫什么名字。她在逐步开始面对自己的过去……\n\n"
            "也许现在为她取名还为时尚早，但代号我们现在就可以给她。她会成为你们的家人……你们的队友。她做得到。\n\n"
            "【过往的神话中，有一种神奇的植物能令无法面对记忆的人最终变得勇敢。以后她的代号就叫迷迭香。】",

            "ロケン水槽事件の根源はクルビアの特権的研究にある。報告書によれば、ロケンは実験のため彼女の兄弟を殺害し、抽出された「意識」で彼女の感染器官を強制起動した。彼女の脳のどこかに「兄弟」が今も留まっている可能性はある。\n\n"
            "エリートオペレーターの投票では2名が反対し、Logosは賛成した。反対派は私が説得しよう。今朝、診察中に彼女が「自分の本当の名前を覚えているか」と聞いてきたのだ。自らを壊した過去と、ようやく向き合い始めている。\n\n"
            "彼女はいずれあなたたちの家族となり、仲間となるだろう。できる子だ。\n\n"
            "【かつての神話に、記憶と向き合えぬ者に勇気を与える不思議な植物があった。これから彼女のコードネームは「ロスモンティス」としよう。】"
        },
    },

    /* 6: Promotion Record (Whitesmith) */
    {
        .title_id = STR_DOC_T6,
        .tag_id = STR_DOC_S6,
        .body = {
            "'Can she ever return to a normal life?'\n\n"
            "...What kind of life counts as 'normal'? Is it coarse bark-cloth in the wild settlements, or Leithanian Arts-woven silk? Three-cent sour-bean soup in a Columbian slum, or a dozens-of-courses banquet in a Victorian shire?\n\n"
            "Every person born on this earth is shaped by the ground that raised them. Believing only one fixed version of life is 'normal' is just prejudice on a platter, garnished with arrogance and served with ignorance.\n\n"
            "All you and I need to trust is her -- who she is. Give her time. When she lifts her chin, whatever choices she makes and whatever future she strives for, THAT will be her normal life. It's really that simple.\n\n"
            "You are her land. How you treat her is how she will treat this land.\n\n"
            "-- Whitesmith",

            "“她有可能回归正常生活吗？”\n\n"
            "……什么样的生活是“正常”的？是荒野上聚落居民身上勉强披着的叶杆粗衣，还是莱塔尼亚人引以为豪的法术精纺？是哥伦比亚贫民窟里三分钱一碗的酸豆汤，还是维多利亚某郡宴席上动辄数十道佳肴的排场？\n\n"
            "生在这片大地上的每一个人，都是被他们的生长环境打磨出来的。在这时候相信某一种生活是“正常”的，不过是偏见打底，傲慢装盘，装点上大量的无知，一股脑盛上来。\n\n"
            "你我该相信的就只有她这个人。给她时间，等她挺起胸来，她所做出的决定、想要实现的某种未来，就是她的正常生活。那就是正常的生活。就这么简单。\n\n"
            "你就是她的大地。你怎么对待她，她就会怎么对待这片大地。\n\n"
            "——Whitesmith",

            "「彼女は普通の生活に戻れるだろうか？」\n\n"
            "……何が「普通」の生活だというんだ？荒野の民が纏う粗布か、リターニアの術式織物か。クルビアのスラムの安いスープか、ヴィクトリアの豪奢な晩餐か。\n\n"
            "この大地に生きる者は皆、己が育った環境に磨かれて形作られる。一つの型だけを「普通」と信じるのは、偏見と傲慢と無知を盛り付けたに過ぎない。\n\n"
            "私たちが信じるべきは彼女自身だけだ。時間をやればいい。彼女が胸を張って下す決断と望む未来こそが、彼女の「普通の生活」になる。ただそれだけのことさ。\n\n"
            "君が彼女の大地だ。君がどう彼女に接するかで、彼女がこの大地とどう向き合うかが決まる。\n\n"
            "——Whitesmith"
        },
    },

    /* 7: Module Story "Notes" */
    {
        .title_id = STR_DOC_T7,
        .tag_id = STR_DOC_S7,
        .body = {
            "\"Outcast, I'm worried. Since Chernobog, Rosmontis has been drastic. Those traffickers in Minos deserved justice, yet we only meant to rescue the kids.\"\n"
            "\"Changing plans mid-op happens, Pith. Trust her.\"\n"
            "\"Survivors called her 'the Calamity of Milia.' Thankfully, she forgot before reaching the ship... Can her mind even learn from missions without burden or bias?\"\n"
            "\"Memories aren't always lessons; they can be heavy chains. Like an untainted mirror, Rosmontis may be fairer than us all.\"\n"
            "\"Then who judges the mirror once we're gone?\"\n"
            "\"She's awake. Let's ask her.\"\n\n"
            "\"Hello, Outcast. Are you leaving?\"\n"
            "\"Yes, a small errand in Victoria. Pith is right: Kal'tsit, Amiya, and I will all leave one day. Little judge Rosmontis, will you watch over yourself for us?\"\n\n"
            "Okay, I promise. I'll write down everything, and remember every story you told me. Don't worry.\n"
            "If I ever turn bad... no, whatever I become:\n"
            "I will record, and I will examine.\n"
            "The last person I judge will be myself.",

            "“Outcast，我有点担心。从切尔诺伯格核心城回来之后，最近几次任务Rosmontis完成得都很激进。人贩子固然可恨，但按照原计划我们只需救出孩子，而不是消灭所有恶人。”\n"
            "“幸好这孩子自己并不记得。不过Pith，记忆未必都是经验，也可能是负担。Rosmontis就像一面不会被污染的镜子，清楚地反射着是非善恶。”\n"
            "“我们离去之后，谁去评判镜子本身的善恶？”\n"
            "“她醒了，我们可以问问她自己。”\n\n"
            "“你好，Outcast。你要离开了吗？”\n"
            "“是的，我要去一趟维多利亚。终有一天我们都会离开。我们小小的法官，Rosmontis女士，你能帮我们好好看着你自己吗？”\n\n"
            "好的，我答应你。我答应大家，会把这些都写下来。你跟我讲的故事我也都记得。我不会忘记。\n"
            "如果我变坏的话……不，无论未来我会变成什么样子。\n"
            "我会记录，会审视。\n"
            "我评判的最后一个人将会是我自己。",

            "「Outcast、少し心配なの。チェルノボーグ以来、Rosmontisの任務のやり方が激しすぎるわ。幸い彼女は忘れているけれど、この先私たちが去った後、鏡そのものの善悪は誰が裁くの？」\n"
            "「記憶は時に重い鎖になる。偏見に染まらない彼女は、私たちより公正かもしれないよ。ほら、目が覚めたようだ」\n\n"
            "「こんにちは、Outcast。出かけるの？」\n"
            "「ああ、ヴィクトリアへ少しね。いずれケルシーもアーミヤも、皆いなくなる。私たちの小さな裁判官さん、自分のこともちゃんと見張っていてくれるかい？」\n\n"
            "うん、約束する。全部書き留めて、教えてくれたお話も忘れない。\n"
            "もし私が悪くなってしまったら……ううん、どんな姿になっても。\n"
            "私は記録し、見つめ直す。\n"
            "私が最後に裁くのは、私自身だから。"
        },
    },
};

const size_t g_rosmon_doc_count = sizeof(g_rosmon_docs) / sizeof(g_rosmon_docs[0]);
