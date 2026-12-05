# 世界编年史 2：用原生导演台重塑大陆

默认仍是经典 Season 6。管理员先将 `OPENMU_NARRATIVE_STORE` 指向一个专用、可写、持久的本机目录，重启只用于首次启用；目录未配置时不会发送任何外部模型请求。此模式不改角色背包、经验、掉落、传送、SoloTides 或原版 PostgreSQL `config/data`。兼容旧编年史卷册，首次打开会升级 NPC 名录与结构化蓝图，而不是抹掉进度。

## 从游戏内开始，不必记命令

打开游戏内的**指令列表 → 世界编年史**（也可只输入 `/story` 叫出面板）。四页均使用原生鼠标／触屏点击和手柄焦点导航。滑条可以拖动；手柄在选中滑条时左右键每次调整 5，上下键仍可换焦点。键盘、SDL 文本事件、客户端输入法和虚拟键盘沿用同一文本输入框。

| 页签 | 推荐先做什么 |
|---|---|
| **创世** | 选择家族独享、队伍共享或全服纪元；用左右箭头选择槽位 0–7。首次点「新建」，已有档点「开启」。在主题框写下想象中的大陆，例如「深海潮汐吞没旧城，守夜人用珊瑚封印互通信号」，点「重塑世界」。可选择四个类型预设，或输入自创名称、拖动四维权重后点「应用类型」。本页可随时切回经典。 |
| **剧情** | 顶部是当前卷章、所在势力与明确目标。下方对话可自动换行、翻页或滚动；输入话语，选择附近见证人或随行 Bot，再点「交谈」。支持现场对戏、回忆、关系、请领／接受委托、勘察、倾听、铭刻、立誓／守誓／破誓和开启下一卷。 |
| **同伴** | 真实 `BotPlayer` 队友沿用原游戏跟队、寻路、战斗、治疗。队长可令附近同伴跟随护卫或留守。队伍／附近演出需要同一队伍或全服卷册；队长及听众需各自按「开启公开演出」。经典会话不接收、零私信转发、已禁言不可发，演出有冷却。 |
| **模型** | 默认本地模板。点启用在线模型时面板会说明文字与选定记忆的外发，再点一次确认；会话和世界线切换时不会隐式重复授权。路由页显示已载入角色分配、请求数、输入词元、提供方实际报告的缓存词元、近期相同前缀重用与本地回退。配置页只显示路由名与角色，不返回 URL、环境变量或凭据。 |

客户端 15 个语言资源集的页签、按钮、说明和输入占位符成套提供。服务器按客户端的 UI 语言握手，不改账号原来的文化值；简中、繁中、英文都有本地模板和地图人物词条。其他界面语言保留各自 UI 译文，服务器本地叙事无该语种模板时回退到英文；在线模型仍收到玩家选定语言。原版客户端及脚本可以继续发送旧版 `/story` 请求；将它当兼容入口，而不是新面板的使用方法。

### 多模型热重载

复制 [配置样例](narrative-models.example.json) 到服务器配置目录，设置 `OPENMU_NARRATIVE_MODELS` 为文件绝对路径。更换 JSON 时在同目录写新文件，再原子替换。**管理员，或用本地启动器在回环地址启动的 SoloTides 本机房主**可在模型页点击「重新加载配置」。平日模型请求及路由面板也会在后台按 2 秒节流检查文件路径、大小和修改时间；一定要强制应用同样大小的配置修订时用热重载按钮。配置非法时保留上一个可用代次，已在运行的请求继续持有旧快照。变更无需重启 GameServer。密钥仅用环境变量 `SecretEnv`，地址由管理员配置；不得把密钥放进 URL、JSON、客户端或提交。

同一模型可以分饰多个角色，也可单独分配 `genesis`、`director`、`actor`、`companion`、`reflection`、`scene`、单个稳定 NPC／Bot 键或通配 `*`。OpenAI 兼容、本地 vLLM/SGLang/Ollama、Anthropic Messages 和 Gemini GenerateContent 各自走其适配器。厂商断线、超时、限流或无效结构均回到已准备好的本地文本；游戏 Tick 不等待。

## 数据与权限

```text
Native Chronicle Window
    └─ C2:ED v1  + 可选 @UI语言
        └─ 真实玩家串行路径：采样 NPC、地图、战果、角色权限
            └─ 有界邮箱 → 按世界线排队 → 短事务 / 持久证据
                         ├─ 渲染本地文案及独立卷章状态
                         └─ 有效授权 → 推理／结构验证
                             └─ 校验版号／委托凭据／角色 → 写回有限增量
```

**世界蓝图。** 离线使用版本化[大陆图册](../src/GameLogic/Narrative/Content/continent.v2.json)，将蒸汽、深海、星界、神祇、长夜、古路的主题特征混合。基调权重与主题签名共同改变各地区阵营、地标、异兆及四幕冲突；任意陌生主题也确定性选定世界风貌。勇者大陆、地下城、冰风谷、仙踪林、失落之塔、亚特兰蒂斯、死亡沙漠、天空之城、狼魂要塞、坎特鲁北境、冰霜之城共 11 个实际地图锚点。保留原版区域编号、角色 ID、寻路和可达性，另外提供环境叙事，**不替换原版地图网格**。

通过地图与真实怪物/NPC ID 给角色稳定身份：`251` 铁匠汉斯、`255` 老板娘莉雅、`250` 流浪商人、`242` 精灵拉拉、`235` 塞维娜、`245` 苏菲（上游 Izabel）、`246` 武器商齐安娜、`229` 马龙、`406` 德文。两者间关系可从初始化即生效，例如汉斯与苏菲的争执、塞维娜与马龙旧盟、拉拉与德文的守望承诺。已演化的边不因换风格重置。未知或自定义 NPC 用实际出生点身份与本地规则，绝不会用一段随意模型文本当服务器角色地址。已知角色被重复拜访不会重复初始化关系。

**在线创世。** 修改世界观或类型先按规则完成一个独立版本，再用专属创世路线尝试提交[蓝图增量](../src/GameLogic/Narrative/Prompts/blueprint.v2.schema.json)。可改 4 个幕名和冲突、阵营、1–3 个现有地区风貌及 2–3 则待递送的传闻种子；不支持新地图 ID、脚本、装备、经验或金币。拒绝重复序号、未知区域、超长字段和非法字符；中文生成须有中文字。版本已换或权限失效则忽略迟到结果；无效或超时保留完整的离线创世。不把一个语言模型生成的专属文案强行塞给另一个文案语言。创世圣经中的地区是写作背景；未送达的传闻并不是角色已知事实。

**证据与主线。** 发现地标、收集证明、立誓与归档四道关口一直可通过本地证据完成，不会因丢包、地图关闭、首领先被别人击杀或切换类型造成死锁。委托分清剿、探索、跨证人核实、护送、同伴巡逻、复仇、查兆与守关；选择考虑四维配比、眼下地域、附近同伴及宿敌记录。地理证据取真实地图，互证需不同立场；保底仍是本地勘察＋倾听＋归档。纪念印记不是经济货币，也不占背包。真实胜负事件使用实际怪 ID 和引擎结算，支持前期的戈登、冰后，至菲尼斯、玛雅、梦魇、塞鲁潘、昆顿等，按等级、生命与刷新属性识别自定义精英。骷髅王按定义名确认，不把原版 `12` 的幼虫误认成首领。人被怪打败或反复与同一族交锋才可出现宿敌；死亡和胜利依序去重，目标战胜后结案。热路径只做定长计数、短记录，无 DB 或外部请求。

**记忆与协作。** 公共消息带发生者、发生时间、递送时间与置信度；当前 NPC 只读亲历和已送达消息。每位玩家与一个 NPC 的私对话以 12 条滚动保存；挤出的回合提取承诺、名字或关键事实，合入最多 6 份带时间戳的阶段摘要。优先保留最早关键往事；严格有限的空闲反思最多补一段印象，不能覆盖原引用，玩家转离线或换角色后不会继续外发。玩家私聊有明确绑定的同伴时，可每 14 秒附一轮独立插话；第二个模型只看它自己的公开事实，**既没有玩家的私信，也没有上一位模型的私人改述**。公开对戏最多两轮；模型返回的数值请求或多余字段不执行。

**并发与磁盘。** 同一规范化路径进程内以细粒度异步信号量顺序处理（等待者也记引用，空闲条目按时间／容量回收），不使用四次乐观 CAS 碰运气。当前投影缓存核对文件时间、大小及文件开头的 revision；跨进程仍在稳定锁文件上串行，抖动退避后写临时文件、`Flush(true)`、同卷原子改名。取消或错误不把未提交状态放进缓存；本次临时文件立即清理，异常退出遗留的同卷旧临时文件在下一次维护回收。**不能热删正在作为租约标识的 .lock**，否则进程会在两份不同文件上同时持锁。跨机器共享写盘须使用能保证文件锁和原子替换的存储，或者改用有等价语义的数据库；本版不承诺任意 NFS、对象存储部署安全。

## 可测的上下文缓存，不再把字节与计费混为一谈

[提示词 v2](../src/GameLogic/Narrative/Prompts/v2.json) 的方向、语言和结构示例在共享参考中；时间、玩家、NPC、地区局部证据和私人上下文都进请求尾部，而非刷新共享前缀。按固定顺序序列化，不因语言、说话者、地区、当前玩家或回合漂移。蓝图或类型修改是有意的前缀变更。分享的是规范化文本，绝不跨服务发送 KV 张量。

| 配置 | 实际用途 |
|---|---|
| `Window < 8192` 或 `PrefixProfile: compact` | 紧凑规则与当前局部证据，先裁私有低优先级材料，保留输入和输出预算。 |
| `Window >= 8192` 默认 `auto` | 包含四幕、11 地图、人物谱系与导演规则的长前缀。默认夹具实测 **5,281 UTF-8 字节、1,210 cl100k / 1,191 o200k tokens**，跨越许多模型的 1,024 门槛。具体世界观字数会变；超大创世请求的输出预算不足时允许创世单独改用紧凑档。 |
| `Window >= 32768` 并明确 `PrefixProfile: extended` | 扩展手册及三语 atlas。默认夹具实测 **22,708 字节、6,816 cl100k / 5,861 o200k tokens**，给需要更高门槛的路由预留容量；部署前用对应供应商的 tokenizer 或 count API 计量，不要为简单 NPC 混闲无效成本。 |

[OpenAI](https://developers.openai.com/api/docs/guides/prompt-caching)、[Anthropic](https://platform.claude.com/docs/en/build-with-claude/prompt-caching)、[Gemini](https://ai.google.dev/gemini-api/docs/caching) 门槛、缓存 TTL 和支持接口随模型变化。相同前缀、字节数或两个 OpenAI tokenizer 的数值不能保证 Claude、Gemini 计费命中，特别是 4,096 门槛；面板如实显示**实际提供方响应**报告的值。Gemini 配置已有 cache handle 时必须匹配精确前缀哈希，否则走普通系统指令。无真实 API 账单样本，不把 Mock 字段或静态哈希计作账单优惠。

## 可复现验证

```sh
python3 OpenMU/tests/NarrativeContract/check_opcode.py
dotnet run -c Release --project OpenMU/tests/NarrativeContract -- "$PWD/chronicle.bin"
dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release --filter FullyQualifiedName~NarrativeWorldTests
cmake -S MuMain/tests/chronicle_contract -B build-chronicle -DNARRATIVE_FIXTURE="$PWD/chronicle.bin"
cmake --build build-chronicle --config Release
ctest --test-dir build-chronicle -C Release --output-on-failure
dotnet run -c Release --no-build --project OpenMU/tests/NarrativeContract -- --native-request build-chronicle/native-request.bin
dotnet run -c Release --no-build --project OpenMU/tests/NarrativeContract -- --export-prefix "$PWD/prefix"
# 可选实测计量工具；生产不依赖它。
python OpenMU/tests/NarrativeContract/check_tokens.py "$PWD/prefix"
```

`0xED` 仍为独立 C2 主码；请求头 13 字节，旧客户端和工具仍可发送不带语种的请求。新客户端带可选 `@zh-CN` 等语言声明，服务端只在协商后发送 kind 4 状态帧（标题、地域、目标，各 240 字节），之后才是旧 kind 2 正文。正文和状态独立，因此 UI 不需要解析英文日志；剧情、同伴控制与模型页按请求归类，切页不会拿上一页的台词当模型用量，也不会把私聊填进公开演出区。重连、换人、换地图或切换世界线后清空缓存并拒绝迟到帧，旧任务与旧聊天协议不碰撞。测试在 [Actions 矩阵](../../.github/workflows/narrative-world.yml) 运行，并与原有全仓测试分开标示结果。真实图形客户端试玩依赖授权游戏数据、真实厂商费用与延迟需专门测量；它们不等同于 Mock、二进制契约或 30 用户并发持久化用例。

## 研究取舍

[StoryVerse](https://arxiv.org/abs/2405.13042) 与 [IBSEN](https://arxiv.org/abs/2407.01093) 启发四幕收敛与导演／见证人分工；[Story2Game](https://arxiv.org/abs/2505.03547) 启发受控前置条件。参考 [Generative Agents](https://arxiv.org/abs/2304.03442)、[MemGPT](https://arxiv.org/abs/2310.08560) 与 [Zep](https://arxiv.org/abs/2501.13956) 做局部认知、记忆压缩与流言送达，不把所有档案发给每个演员。[Project Sid](https://arxiv.org/abs/2411.00114) 与 [OpenMU Bots](https://github.com/MUnique/OpenMU/blob/master/docs-website/docs/server-features/bots.md) 启发实时游戏与慢模型解耦。[KVCOMM](https://arxiv.org/abs/2510.12872)、[KVFlow](https://arxiv.org/abs/2507.07400)、[vLLM KV](https://github.com/vllm-project/vllm/blob/main/vllm/v1/core/kv_cache_utils.py) 与 [SGLang Radix](https://github.com/sgl-project/sglang/blob/main/python/sglang/srt/mem_cache/radix_cache.py) 启发独立缓存块；本版本不移用论文性能数字、不在推理服务外实现缓存张量共享。
