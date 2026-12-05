# 服务端传输与协议导览

为游戏、连接和聊天服务提供包边界、连接、流水线和协议编解码。

先区分 TCP 字节流、完整 wire packet 与 C# 类型视图，再处理游戏逻辑。

## 主要文件

- [Connection.cs](Connection.cs)：底层连接、收发和队列边界。
- [Listener.cs](Listener.cs)：建立连接并向上游交接。
- [ExtendedPipeWriter.cs](ExtendedPipeWriter.cs)：可靠的写入管道。
- [PacketPipeReaderBase.cs](PacketPipeReaderBase.cs)：从管道抽取完整数据包。
- [ConnectionExtensions.cs](ConnectionExtensions.cs)：连接相关发送辅助。
- [NumberConversionExtensions.cs](NumberConversionExtensions.cs)：数值字节序转换。
- [PipelinedEncryptor.cs](PipelinedEncryptor.cs)：加密管道。
- [PipelinedDecryptor.cs](PipelinedDecryptor.cs)：解密管道。
- [ConfigurableIpResolver.cs](ConfigurableIpResolver.cs)：监听/连接地址配置。
- [CapturedPacketReader.cs](CapturedPacketReader.cs)：受支持的包记录读取。
- [IPacketCaptureSink.cs](IPacketCaptureSink.cs)：包捕获输出边界。
- [Packets](Packets)：包定义、生成器输入及协议类型。
- [PacketDefinitions.xsd](Packets/PacketDefinitions.xsd)：协议描述的 XML schema。
- [GenerateRefStructs.xslt](Packets/GenerateRefStructs.xslt)：从定义生成 ref struct；新协议修改走定义和生成流程，不改产物。
- [PacketTwister](PacketTwister)：旧协议混淆兼容与生成代码。

## 动手顺序

1. 先核对 C1/C3 的单字节长度和 C2/C4 的双字节长度。
2. 查生成定义对应版本及上下行方向。
3. 涉及可变长数组时先检查边界再切 Span。
4. 使用复合帧时核对 Flush 和 ownership。
5. 连接结束异常要按原约定向上游传递。

## 不能破坏的契约

- wire layout 不能被 CLR 默认结构体对齐改变。
- 包长包含头部，具体阶序以定义为准。
- ref struct 的 Span 不跨 await 保存。
- 流水线缓冲区归还后不能继续读。
- 旧加密适配是协议兼容，不是现代安全保证。
- 不手改自动生成字段。
- 不记录真实账户密码或私聊原文作为常规日志。
- 暴露监听地址仍受私有地址政策约束。

## 如何验证

- 同时跑报文分包、黏包和短包测试。
- 复跑序列化或 NativeAOT 相关的契约测例。
- 模拟连接关闭和写取消。
- 增加新协议前核对枚举/opcode 冲突。
- 超过测试夹具范围的真实联机不能声称已验收。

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
