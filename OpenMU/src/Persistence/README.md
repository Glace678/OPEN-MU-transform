# 服务端持久化导览

定义上下文与仓库接口，区分 EntityFramework、内存库和配置序列化。

业务代码依赖上下文接口，不直接引用持久化生成实现。

## 主要文件

- [IPersistenceContextProvider.cs](IPersistenceContextProvider.cs)：按用途创建持久化上下文。
- [IContext.cs](IContext.cs)：上下文生命周期与数据访问契约。
- [IPlayerContext.cs](IPlayerContext.cs)：玩家加载、创建与保存上下文。
- [IGuildServerContext.cs](IGuildServerContext.cs)：公会数据访问边界。
- [IRepository.cs](IRepository.cs)：仓库基础访问接口。
- [GameConfigurationDataSource.cs](GameConfigurationDataSource.cs)：配置数据来源。
- [AccountDataSource.cs](AccountDataSource.cs)：账户数据来源。
- [EntityDataContext.cs](EntityFramework/EntityDataContext.cs)：EF 数据上下文。
- [PersistenceContextProvider.cs](EntityFramework/PersistenceContextProvider.cs)：EF 上下文提供者。
- [InMemoryPersistenceContextProvider.cs](InMemory/InMemoryPersistenceContextProvider.cs)：内存测试的上下文提供者。
- [JsonObjectDeserializer.cs](Json/JsonObjectDeserializer.cs)：配置 JSON 反序列化。
- [GuidV7.cs](GuidV7.cs)：持久实体标识辅助。
- [Migrations](EntityFramework/Migrations)：持久化历史与生成快照。
- [Initialization](Initialization)：静态初始化数据。

## 动手顺序

1. 从业务 SaveAsync 调用确认是谁控制上下文寿命。
2. 区分配置对象、账号、角色和社交状态的作用域。
3. 读到缓存对象时检查是否允许跨上下文复用。
4. 先在空库上验证夹具，再测旧架构库迁移。
5. 出现竞态时保留保存顺序、回滚边界及调用栈。

## 不能破坏的契约

- 内存测试不能代替关系约束和 SQL 类型的验证。
- 对象创建要通过正确类型的上下文。
- 禁止在维护性重构悄悄修改 EF schema。
- 不手改历史迁移及静态种子。
- 凭据数据不进入日志、夹具或截图。
- 并发保存路径应保持顺序与合并行为。
- 缓存失效前不能暴露半写状态。
- JSON 引用解析不能改 ID 类型或默认值。

## 如何验证

- 在隔离库验证 SaveBurst 或命名 PgTests。
- 比较进程重启前后的状态。
- 记录是否用内存提供者或 PostgreSQL。
- 复查事务回滚后缓存是否一致。
- 明确区分旧与新数据库样本。

## 下一站

- [架构导航](../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。
- [上游笔记](UPSTREAM-NOTES.md)：保留历史术语和背景，测试仍以本分支为准。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
