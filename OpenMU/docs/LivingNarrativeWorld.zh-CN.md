# 世界编年史：可重写的大陆，不能重写的账本

**入口：游戏内指令列表 → 世界编年史，或输入 `/story`。** 这是 Season 6 的可选投影，不是另开一个网页聊天机器人。默认服务器不开启，玩家不会收到扩展数据。开启后也可以完全不用模型。客户端用原生指令窗口而不是 MuEditor 的 ImGui：发布版、无编辑器构建、触屏及手柄应有同一个入口。

## 十分钟跑一条真实路线

1. 管理员为当前 GameServer 设置 `OPENMU_NARRATIVE_STORE`，指向持久化的**专用本地目录**。普通启动命令不变。例如 Linux：`export OPENMU_NARRATIVE_STORE="$PWD/chronicles"`；PowerShell：`$env:OPENMU_NARRATIVE_STORE='D:\OpenMU-Data\chronicles'`。该目录不能是发布包中的临时解压目录。**不设置即关闭**。不需要建库或修改原版存档。
2. 在编年史菜单点 `start family 0`。初次创建，已有则重开。输入 `/story genre mystery`、`/story theme 深海古神苏醒，勇者大陆的路碑是一座被遗忘的声呐阵列`。面板的地图层不改变传送、坐标、怪物或物品 ID；同一区域可呈现截然不同的场所、阵营和证词。用 `/story genre 20,75,95,30` 精确设置战斗、探索、悬疑社交、生存，或输入带可识别主题的混合描述（如“推理与探索”）。完全自创类型也能保存，例如 `/story genre 雨夜邮差歌剧 | 15,75,95,20`。只填陌生名称时保留原有四维玩法（回显数值），把名称交给导演而不胡乱猜权重；命名风格属于世界版本与共享提示词，错误数值不会被悄悄当成名称。
3. 到一名真实村镇 NPC 三格内，输入 `/story talk 你见过那枚裂开的铜印吗`。靠近两名见证人可点 `scene` 看一问一答；`memories` 整理当前 NPC 对你的回忆；`ties` 查看当地已知联系及强度。没有 NPC 的地图可以通过野外手册继续，不会阻塞商人买卖。
4. 点 `commission` 得到可选委托，点 `accept` 才生效。行动派要实打敌人，探索派检查不同区域，推理派访问见证人，生存派履行誓约。不想跨图或唯一目标已被别人击杀？在本地图依次 `inspect`、`listen`、`record` 完成同级替代证据链。纪念印记每个角色最多三枚，**没有从空气里产生 Zen、经验、道具或属性**。
5. 宣誓 `pledge`，然后 `keep` 或 `break`。如果已记录本地证据，主线可以直接汇合。否则在所在地图 `record` 完成归档。`chapter` 从上一卷印记开启下一卷。同账号新角色能读家族遗产，而非继承对方背包或私人对话。
6. `/story classic` 立即退出；重新 `start` 可恢复。用 `new family 1` 明确创建第二条线，不会覆写已存在的槽。每类 0–7 共八个槽。`party` 取**当前队长账号**为创立者，成员可互动但不能重写世界；`realm` 由 GM 创立和修改。队伍解散或换队长后重新选择合适的时间线。
7. 如果启用了原有服务器 Bots，可邀请一名真正的 BotPlayer 入队，在八格内 `companion escort`。队长能传达靠拢/留守狩猎中心的意图，须在 bot 的下一次原有 AI tick 重查队伍、地图和距离；原生导航、释放技能、治疗、掉落机制保持权威。不会占用真人帐号、强制踢人下线或凭空生成一个“同伴”。个人对话留在私人阅读面板。公开演出另行开启：在同一条队伍／服务器线，每位听众先选 `audience on`；队长带同伴选 `perform party` 或 `perform nearby`，真实同伴会在原有队伍/附近聊天框说一句话。演出不接受自由文本，也不读取私信；八格内的附近听众、当前队友、账号禁言、聊天审核、世界线与冷却都会核验。用 `audience off` 退出；经典玩家不收台词。

### 接在线模型：可选、由玩家主动选择

复制 [双本地端点示例](narrative-models.example.json) 到站点配置目录，改成推理服务**实际提供的模型名**。将 `OPENMU_NARRATIVE_MODELS` 设为该文件的绝对路径，然后重启服务。`models` 显示可用路由名称与角色，不显示 URL 或凭据。玩家进入某时间线后需显式输入 `online`，这允许管理员所配端点处理这次会话的输入、世界观和选中的角色记忆；`offline` 恢复本地模板并取消在途请求。经典模式、换号、换时间线不会自动继承这一许可。

| API 配置 | Endpoint（完整 URI，不自动拼接） | 缓存模式 |
|---|---|---|
| `openai` | OpenAI/DeepSeek 或 Ollama、vLLM、SGLang、KoboldCPP **兼容的** `/v1/chat/completions` | `implicit`；提供方支持时选 `openai` 或 `vllm` 上报 usage |
| `anthropic` | `https://api.anthropic.com/v1/messages` | `anthropic` 给共享 system 文本块加 ephemeral breakpoint |
| `gemini` | 与实际模型匹配的 `.../v1beta/models/<id>:streamGenerateContent?alt=sse` | `implicit`；`gemini` 仅在管理员配置的 CachedHash 精确匹配稳定前缀时使用预建的 CachedContent |

云凭据仅通过 `SecretEnv` 指定的**服务端环境变量名**读取；不要把 API key 放在 URL、角色提示词、版本库或游戏客户端。除回环开发服务外必须 HTTPS，不跟随跨地址重定向。端点从不取自玩家输入。配置可设 `Roles` 为 `genesis/director/actor/companion/reflection/scene`、稳定的具体 speaker key 或通配符；同一模型模拟多个角色只需一条通配路由。更具体的 speaker 优先，之后保持管理员给定顺序，只尝试最多两处。切换模型和端点是管理员部署操作，不是在多人游戏包里发送凭据的功能。

## 架构与数据流

```text
原生触屏、手柄、输入法 → /story 或原生编年史面板
    ↕ C2:ED:1，显式请求、完整页、战后便笺；校验相关 ID 与分片序号
RemotePlayer 已串行化的收包边界
    ├─ 主动请求：采样 account/party/character、地图 gate、附近见证人/伙伴、可见装备
    ├─ 实际击杀：只更新定长计数；达到阈值后最多挂一个安静窗口
    └─ TryWrite → 64 个待办位置，8 个 worker，无容量直接响应/丢弃低优先级便笺
         ├─ 读独立投影 → 主线/任务前置条件 → CAS 版本提交
         ├─ 信封：版本化共享规则 + 选中的角色视角/事实索引
         ├─ 角色路由 → 有界 HTTP/SSE → 校验言语行为 → 可达任务提案
         └─ 重验请求、人物、地图、队长 → 面板；具身意图投递原有 bot tick 队列
```

地图实例、玩家属性、EF context 和可变对象不送给语言模型。模型 worker 只推演快照。开始 worker 时不继承收包逻辑的可重入异步锁上下文。文件 I/O、HTTP、模型等待都在玩家锁之外。战后静默检查三秒一次，连续刷怪未安静则放弃这一轮；每角色最多每 30 秒发一个便笺。拒收过期提示不会阻塞主线。玩家走动、战斗、吃药、购物不依赖模型。此处的“实时”指交互可继续、回包异步显示，不是给出网络或 GPU 延迟上界。

### 主线、流言和世界状态

每个角色有独立活动证据，世界线共享设定、版本与公共见闻。办案路线、旅人路线、战斗路线、生存路线在“路标 → 三种线索 → 誓约 → 汇合/遗产”的**有限无环目标图**上替换通过条件，早杀首领可追认，掉落或丢弃实物不会引发死锁。热度上升步长、安静节拍、战斗阈值、流言速度与任务目标都由类型影响，不只改文风。已完成的卷不会二次结算。世界观修改增加 edition，保留十二次最近归档并保留角色资产、已获得证据与已接委托；过期模型结果不能跨 edition 确认提案。地图仍用真实 ID+discriminator，NPC 用类型、区域和出生地，不使用重登会变化的显示名作外键。职业决定卷中的身份线索，同账号多角色的遗产不依赖被删除角色外键。

见证人有不同立场、语气、过往与诉求。私信只按角色+见证人挂载；显示最近三段，并从累计往来提炼有限印象。公共事件只有现场见证人立即知道。真实地图出口或本地联系建立社会边，边可表现为盟友、导师、亲族、旧怨、秘密合作等；传闻保留来源、时间、可信度和跳数。公共见闻每次传播会衰减，立场影响关系演化；对重复事件/目标去重，最多三跳。家族编年册可以给出家族遗产，不能用它给所有 NPC “灌输”同一份远方情报。真实角色最近佩戴的卓越/套装和击杀累积来自服务器，而不是自然语言自报。若陌生人不在附近，私信不拿另一名玩家的故事填充。节点、边、私信、流言和排队递送均有上限；这是受限的持久记忆，不是无限聊天记录。普通角色对话的一句即兴形容，不会被登记成服务器事实。

### 缓存、跨模型通信与约束输出

[五类角色及对戏提示词](../src/GameLogic/Narrative/Prompts/v1.json) 与 [v1 JSON Schema](../src/GameLogic/Narrative/Prompts/utterance.v1.schema.json) 随源码版本化。稳定共享前缀按固定属性顺序写入全局约束、世界观、四维类型、区域和排序去重后的道路；**随后**才放角色、语言、私有记忆、当前话语。事件时间、追踪 ID、说话顺序、费用统计均不在前缀顶部。按目标窗口先剔除低优先级记忆、再裁剪玩家输入，预留输出/框架开销；裁不下基本规则则走本地。没有逐厂商 tokenizer，因此按 UTF-8 字节保守预算，不宣称任意 tokenizer 均能达到最优填充率。

固定顺序前缀的 SHA-256 只是**潜在复用**的本地证据；只有提供方返回的 cached/input token 才计入 `OpenMU.Narrative` 的 `narrative.cached_input_tokens` 与 `narrative.input_tokens`（按路由）；本地兜底计 `narrative.local_fallbacks`。不要把重复哈希数当计费缓存命中，也不要把不同权重模型的 KV 张量当通用格式。模型之间交换的是经验证的事实索引和可公开话语。现场二人对戏只发两轮，第二位获得自己的知识和第一位已公开的一句话；通信事件不会递归再触发演员。

输出形如 `{"act":"ask","line":"潮声停过几次？","facts":[0]}`。委托可以有允许列表内的 `proposal`，但服务器决定前置条件与效果，玩家明确接受后才进入任务。模型无脚本执行、数值写入、跨角色寻址能力。解析器支持受限的前导思考标签、Markdown JSON 围栏与末尾逗号；拒绝未配对标签、重复字段、未知动作、虚构事实索引、非法 Unicode 或超界数据，不会把语法修复成任意命令。来自 SSE 的碎片先有界收齐，经过整句契约校验后才发客户端分片；**不把尚未审定的模型原始 token 或思考流显示给玩家**。单路线最多四个并行调用、失败两次开路三十秒；剩余候选不可用就退到本地。没有实测任何厂商真实账户的计费命中、TPS 或 P99；不能从 mock 的延迟推出生产性能。

### 存储、协议与经典回退

当前采用任务书允许的**独立时间线投影**，没有对 PostgreSQL 的 `data`/`config` 架构、Season 6 配置、角色背包或 SoloTides 曲线进行写入。使用稳定的账号摘要及服务端身份决定槽，文件名不接受玩家路径。保存由同机文件锁、期望 revision、写临时文件、fsync 和同卷原子改名组成；损坏或超界不静默重置，冲突重读，未成功则不给成功回执。备份应在停服或卷快照上进行。多 GameServer 各有命名域；**不把无可靠锁语义的跨机 NFS/对象存储当数据库**。若要在多主机以同一分区键跨服写入，应替换为具有相同 CAS 契约的持久层并独立验证，不要拿本机文件测试冒充多机验证。

`check_opcode.py` 读取全部 494 条 XML 包声明和整个 WSclient 分派，另核对服务器手写 handler。独立 C2、主码 **0xED** 双向使用，完全不占用 0xF6–0xF9、0xFA:0..4 或 0xD2 商城。头共 13 字节：C2、两字节大端总长度、ED、版本 1、类型（1 请求/2 显示页/3 战后便笺）、四字节小端请求 ID、两字节小端分片序号、末片标志。请求上限 768 B；页上限 192 B；最多 48 页。已有 AOT 原始 Connection.Send 通道负责外层网络收发，不篡改 NuGet 生成的原版固定包结构，不需伪造 GenWireSizes 条目。客户端按 UTF-8 完整码点验证；超长请求不发送，不把一半玩家指令当另一条指令；重复、跳页、短帧、错角色、旧地图的迟到包不沿用旧显示。退出、断开、角色列表与地图切换重置阅读器，classic 停止流入并保留存档。

## 研究取舍与可复查来源

| 方向 | 从一手材料得到什么 | 在 MMO 中如何取舍 |
|---|---|---|
| 记忆与视角 | [Generative Agents](https://arxiv.org/abs/2304.03442)、[MemGPT](https://arxiv.org/abs/2310.08560)、[Zep](https://arxiv.org/abs/2501.13956)、[AriGraph](https://arxiv.org/abs/2407.04363) | 结合近期双向私信、重要度、拥有者、见证/送达时刻与局部图；不把全库塞进提示词。本版本不是完整双时态数据库。 |
| 涌现与收敛 | [StoryVerse](https://arxiv.org/abs/2405.13042)、[IBSEN](https://arxiv.org/abs/2407.01093)、[Story2Game](https://arxiv.org/abs/2505.03547) | 保留开放对白和可选桥段，提交边界采用有限动作及显式证据，而不是让模型生成可执行脚本。 |
| 多人运行与演出 | [Project Sid](https://arxiv.org/abs/2411.00114)、[LARP](https://arxiv.org/abs/2312.17653)、[Mantella](https://github.com/art-from-the-machine/Mantella)、[OpenMU 原生 Bots](https://github.com/MUnique/OpenMU/blob/master/docs-website/docs/server-features/bots.md) | 高频行为与低频语言推演分离，使用真实 BotPlayer 而非镜像真人登录；每场对戏严格限两轮。 |
| 近期补充研究 | [AdaMARP，ACL Findings 2026](https://aclanthology.org/2026.findings-acl.1563/)、[结构化知识树与推理游戏，AIIDE 2026](https://pages.cpsc.ucalgary.ca/~richard.zhao1/publications/2026aiide-structured_knowledge_trees.pdf)、[Orchestrated Reality，2026 预印本](https://arxiv.org/abs/2606.16014) | 离散场景动作、披露门槛和“计划→验证→提交”适合游戏；没有移用项目论文的评测数字，也没有以计划中的实验宣称实证。 |
| 缓存 | [KVCOMM](https://arxiv.org/abs/2510.12872)、[KVFlow](https://arxiv.org/abs/2507.07400)、[vLLM 哈希块实现](https://github.com/vllm-project/vllm/blob/main/vllm/v1/core/kv_cache_utils.py)、[SGLang radix cache 实现](https://github.com/sgl-project/sglang/blob/main/python/sglang/srt/mem_cache/radix_cache.py) | 模型分叉破坏前缀命中；可控的方案是整理前缀和明确路由。跨模型 KV 修正/预测性预取属于专用推理引擎研究，不是本 PR 偷渡的通用能力。 |
| 协议 | [A2A](https://github.com/a2aproject/A2A)、[OpenAI Prompt Caching](https://developers.openai.com/api/docs/guides/prompt-caching)、[Anthropic Prompt Caching](https://platform.claude.com/docs/en/build-with-claude/prompt-caching)、[Gemini Caching](https://ai.google.dev/gemini-api/docs/caching) | 借鉴能力卡和协议边界，但不宣称实现整套 A2A 联邦。不同厂商只共享 canonical 文本；缓存 handle、凭据和指标按路由隔离。 |

## 验证入口

```sh
python3 OpenMU/tests/NarrativeContract/check_opcode.py
dotnet run -c Release --project OpenMU/tests/NarrativeContract -- "$PWD/chronicle.bin"
dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release --filter FullyQualifiedName~NarrativeWorldTests
cmake -S MuMain/tests/chronicle_contract -B build-chronicle -DNARRATIVE_FIXTURE="$PWD/chronicle.bin"
cmake --build build-chronicle --config Release
ctest --test-dir build-chronicle -C Release --output-on-failure
dotnet run -c Release --no-build --project OpenMU/tests/NarrativeContract -- --native-request "$PWD/build-chronicle/native-request.bin"
```

[CI](../../.github/workflows/narrative-world.yml) 会在 Linux 与 Windows 使用同一生产 codec 分别生成并消费夹具，并单独编译 i686/x86_64 MinGW。完整客户端和既有服务端回归仍由原 CI 守护。测试包括小窗口、跨角色/多轮稳定前缀、不同 HTTP 协议、7B 一段的模拟 SSE、超时→备用路由、限流/开路、本地兜底、世界线并发 CAS、同伴角色权限、失效/重连与经典协议隔离。原生图形客户端、实际游戏数据、在线 API、真实移动设备以及共享文件系统的部署不等于这些自动化用例；本机结果与缺口见 PR。
