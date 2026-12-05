# 客户端网络导览

NativeAOT 回调到游戏线程的交接，连接初始化、收包分派与消息解析。

先用头标记与 opcode 找包，再追端上分派；避免从 UI 文案反推协议。

## 主要文件

- [IncomingPacketQueue.cpp](IncomingPacketQueue.cpp)：处理跨线程的到达队列。
- [IncomingPacketQueue.h](IncomingPacketQueue.h)：入队、DrainTo 及预算接口。
- [WSclient.cpp](Server/WSclient.cpp)：游戏包分派及场景副作用。
- [SocketSystem.cpp](Server/SocketSystem.cpp)：客户端连接状态及 ABI 调用。
- [PacketBoundsGuards.h](Server/PacketBoundsGuards.h)：包边界检查。
- [ChronicleReader.cpp](Server/ChronicleReader.cpp)：编年史载荷读取。
- [MerchantPricePackets.cpp](Server/MerchantPricePackets.cpp)：商家报价包。
- [MerchantPriceQuoteCache.cpp](Server/MerchantPriceQuoteCache.cpp)：商人报价缓存。
- [TravelQuoteCache.cpp](Server/TravelQuoteCache.cpp)：传送报价缓存。
- [ReconnectManager.cpp](Reconnect/ReconnectManager.cpp)：重连状态和阶段。
- [AccountPortal.cpp](Login/AccountPortal.cpp)：登录入口辅助。
- [LocalLoginCredentials.cpp](Login/LocalLoginCredentials.cpp)：本机凭据装载。

## 动手顺序

1. 确认 AOT 回调是否还拥有底层缓冲。
2. 确定队列在当前连接周期的丢弃与排空条件。
3. 定位消费线程，不在 IO 线程改世界对象。
4. 按线格式逐字段核对字节序、与版本对应的长度。
5. 分辨本地重放、重连补发和实时数据。

## 不能破坏的契约

- 保留每连接会话的包顺序及边界。
- 跨线程数据拥有独立生命周期。
- 坏包不能污染下一帧。
- 同一报价的关联 ID、会话和过期规则成套检查。
- 连接终止时不能把旧包混入新会话。
- UTF-8 文本不可截断在多字节字符中间。
- 协议常量由两端契约维护。
- 未握手状态不能接受正常游戏副作用。

## 如何验证

- 走 C# → C++ → C# 编年史夹具。
- 补充短包、超长声明、错连接和重复报价边界。
- 回归正常联机与重连后首次场景更新。
- 检查队列预算、到达顺序和超时行为。
- 凡涉及 _WIN32 的修改至少做 CI 复核。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
