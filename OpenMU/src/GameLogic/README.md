# 服务端游戏逻辑导览

连接玩家、地图、NPC、战斗经济与持久化的业务层。

从 Player 或 GameContext 找到业务所有者，按状态变更而非网络包名组织规则。

## 主要文件

- [Player.cs](Player.cs)：玩家运行状态与核心生命周期。
- [GameContext.cs](GameContext.cs)：玩法服务与地图协调。
- [GameMap.cs](GameMap.cs)：地图对象与生命周期。
- [AttackableExtensions.cs](AttackableExtensions.cs)：战斗与受击入口。
- [BalanceV1.cs](BalanceV1.cs)：V1 运行时数值计算边界。
- [BalanceV1Economy.cs](BalanceV1Economy.cs)：经济规则。
- [DefaultDropGenerator.cs](DefaultDropGenerator.cs)：掉落生成。
- [ItemPriceCalculator.cs](ItemPriceCalculator.cs)：物品计价。
- [MoneyDistribution.cs](MoneyDistribution.cs)：金币分配。
- [BucketAreaOfInterestManager.cs](BucketAreaOfInterestManager.cs)：区域观察与对象可见性。
- [MapAiScheduler.cs](NPC/MapAiScheduler.cs)：地图定时任务调度。
- [BotNavigator.cs](Bots/BotNavigator.cs)：机器人行为与导航。
- [CombatHandler.cs](Offline/CombatHandler.cs)：离线战斗流程。
- [MiniGameContext.cs](MiniGames/MiniGameContext.cs)：活动赛局与状态。

## 动手顺序

1. 从消息处理器追到实际业务类，避免把判定移到传输层。
2. 画出受击到掉落过程，区分随机采样、取整与展示。
3. 调度问题先找启动、取消与地图销毁路径。
4. 存储问题区分加载上下文和保存事务。
5. 更改报价前对照客户端的展示与刷新。

## 不能破坏的契约

- 数值等价包含边界、零值、舍入和随机源消费次数。
- 不能在同地图多线程并行共享寻路临时状态。
- AOI 订阅顺序和解绑必须保持。
- 事件释放不能漏掉同一个玩家的视图通知。
- 从回调里读到的视图不等于新状态已保存。
- 服务端决定战斗、经济与背包结果。
- 两种模式的功能开关不得互相开启。
- 加载配置与默认规则要兼容旧数据。

## 如何验证

- 跑内存测试与 BalanceLab，但不要冒称覆盖 PostgreSQL。
- 检查 SoloTides 契约的练级、消耗、产出。
- 检查地图销毁、移图和取消调度。
- 以固定种子核对战斗与掉落的长期分布。
- 如修改持久化边界，跑隔离数据库测试。

## 下一站

- [架构导航](../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。

## 经济写事务与补偿

1. 先按两个角色的 `PlayerState.InstanceId` 从小到大进入持久化作用域。只涉及一人时只取一个锁。
   同一异步调用链可重入已持有的锁；逆序进入尚未持有的锁会立即抛出异常。不要把锁内任务并行分叉。
2. 在持久化作用域内才按同样顺序进入状态机转换；个人商店的 `StoreLock` 最后取得。
   组包只做分派；双人业务自己解析参与者，普通操作与定期保存仍串行。
3. 合成、交易和商店先验证格子、价格、状态和余额，再放置或扣费。合成保留原对象和词条链接身份，
   错误时恢复原格子、属性、附着与实付费用。交易账本保存成功之后，不再从旧备份复原；
   成功的业务通知不能重新触发资产补偿。内存测试不代表已覆盖真实数据库连接故障。

## 宝箱和固定等级物品的初始耐久

新生成的宝箱奖励与固定等级掉落，在等级上限截断和卓越/套装选项确定后，按现有公式赋予满耐久。
例如经典幸运箱的 +6 装备不会再沿用 +0 装备的初始耐久；非装备物品仍表示一件。
此规则不改变掉落概率、等级范围、选项或随机抽样顺序，也不修复背包中已有物品的耐久。
