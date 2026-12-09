# 叙事与世界编年史导览

管理可选叙事模式内的世界线、NPC 关系、角色目标和模型路由。

协议包由远端视图处理；核心叙事状态由 StoryDirector 和 WorldChronicle 推进。

## 主要文件

- [StoryDirector.cs](StoryDirector.cs)：Step 推进世界线，Panel 读取展示。
- [WorldChronicle.cs](WorldChronicle.cs)：世界线和人物进度的状态模型。
- [WorldBlueprint.cs](WorldBlueprint.cs)：剧本和世界前提。
- [BlueprintPatch.cs](BlueprintPatch.cs)：重写世界前提相关变更。
- [ChronicleStore.cs](ChronicleStore.cs)：读写存档、修订与并发控制。
- [StoryWire.cs](StoryWire.cs)：请求、页和面板二进制布局。
- [StoryPacketHandlerPlugIn.cs](../../GameServer/Narrative/StoryPacketHandlerPlugIn.cs)：当前远端收包及访问控制的入口。
- [StorySession.cs](../../GameServer/Narrative/StorySession.cs)：当前服务端会话与命令衔接。
- [StoryView.cs](StoryView.cs)：玩家能读取的叙事视图。
- [ModelCluster.cs](ModelCluster.cs)：候选模型集群和路由调用。
- [ModelRegistry.cs](ModelRegistry.cs)：路由/模型装载。
- [ProviderTransport.cs](ProviderTransport.cs)：供应商调用边界。
- [PromptBook.cs](PromptBook.cs)：提示词组合。
- [QuestBoard.cs](QuestBoard.cs)：叙事任务。
- [WitnessNetwork.cs](WitnessNetwork.cs)：见证人与角色关系。
- [ThreatRegistry.cs](ThreatRegistry.cs)：威胁状态。

## 动手顺序

1. 先辨别命令、世界状态、对话输入还是模型输出。
2. 追踪玩家视图和聊天渠道的同意范围。
3. 确认是同世界线并发写还是多个世界线彼此独立。
4. 查询模型注册、配额和回退，不把本地前缀复用当计费命中。
5. 异常诊断记录修订号，不记录访问密钥。

## 不能破坏的契约

- 未启用叙事的玩家仍按经典模式运行。
- 不把私聊回传团队或附近频道。
- 静态提示词与可变角色上下文分开。
- 同世界线存档避免写入覆盖较新修订。
- 请求 ID、页序和字段长度不能改。
- 本地存档不要求外部模型可用。
- 保持游戏事件与小说式描述区分。
- 不把模型请求和响应当成可执行指令。

## 如何验证

- 校验 opcode 并用 C# / C++ 双向夹具。
- 用并发写入和取消检查修订状态。
- 用经典玩家、同意及撤回事件覆盖聊天范围。
- 模型不可用条件下仍验证状态机。
- 对接口/模型费用的真实验收和模拟测试分开写。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。

## 共享系统前缀与快照备份

`PrefixProfile = "auto"` 保留原有默认行为。可在单条模型路由上选择 `"shared"`，并设置 `PrefixMinimumTokens`（默认 4096，范围 1–13028）。系统从静态写作规则、创世地图/人物、词汇表三个逐步扩展的档位中选择满足门槛的最短档；地图进度、世界线、角色、对白、时间和本轮请求均只放在后缀。上下文太小则退回普通前缀，不宣称命中缓存。

| 请求门槛 | 前缀 UTF-8 字节 | cl100k_base | o200k_base |
| ---: | ---: | ---: | ---: |
| 1024 | 9829 | 1886 | 1877 |
| 4096 | 25529 | 7993 | 6708 |
| 8192 | 46260 | 15691 | 13028 |

这是本地对两套指定词表的精确计数，不能代表其他供应商的分词器，更不能证明线上命中。生产遥测将前缀字节直方图 `narrative.prefix_bytes` 与供应商实报的 `narrative.cached_input_tokens` 分开；重复哈希只表明前缀相同。

每次保存把世界状态和 SHA-256 放进同一份新 JSON；临时文件先刷盘再原子替换。归档前只接受校验完整的上一代。首选损坏时读取 `.previous`，两代都损坏则明确失败，绝不静默重置。老式 JSON 首次读可兼容，下一次保存转为带校验格式。外部备份应使用 `ChronicleStore.ExportAsync` 把一个已校验的完整快照写入自有流，不要拷贝进程锁或正在生成的临时文件。
