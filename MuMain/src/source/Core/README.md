# 客户端基础设施导览

统一时间、事件、字形、平台接口和全局常量；不要在 Core 引入上层玩法。

接口尽可能提供局部状态与单位，不要扩大对 stdafx.h 或平台全局态的依赖。

## 主要文件

- [FrameClock.cpp](Time/FrameClock.cpp)：帧时钟与时间戳换算。
- [FramePacer.cpp](Time/FramePacer.cpp)：帧率调度。
- [FrameTimerScheduler.cpp](Time/FrameTimerScheduler.cpp)：帧内定时调度。
- [DisplayFrameRates.h](Time/DisplayFrameRates.h)：显示器刷新率与设置选项。
- [GamepadService.cpp](Input/GamepadService.cpp)：手柄事件、映射调用与状态。
- [FocusNavigator.cpp](Input/FocusNavigator.cpp)：可获得焦点的几何查找。
- [MobileGestureMapper.cpp](Input/MobileGestureMapper.cpp)：触摸手势转业务输入。
- [SdlGamepadBackend.cpp](Input/SdlGamepadBackend.cpp)：SDL 手柄设备 I/O。
- [OutlineText.cpp](Text/OutlineText.cpp)：字体轮廓的渲染与缓存。
- [GamePixelFont.cpp](Text/GamePixelFont.cpp)：游戏像素字体装载。
- [TextLineWrap.cpp](Text/TextLineWrap.cpp)：按宽度断行。
- [UIFontMetrics.h](Text/UIFontMetrics.h)：共享字形与布局尺度。
- [UnicodeScalar.h](Text/UnicodeScalar.h)：字符边界辅助。
- [BundledFonts.h](Platform/BundledFonts.h)：内嵌字体生成物，只读。

## 动手顺序

1. 定位当前目标平台及编译开关。
2. 测量帧间隔和固定时钟，不拿操作系统 wall clock 代替。
3. 手柄输入分清物理按键、绑定动作和窗口焦点。
4. 文字问题区分编码、排版、度量、字形和光栅化。
5. 复查移动安全区和桌面缩放所用坐标。

## 不能破坏的契约

- 持续时间与频率在变量名中带单位。
- 时钟读数不能在帧内任意更新。
- 热路径保持无额外锁和堆分配。
- 输入释放和手柄断开要复位保留状态。
- 断行不切坏 Unicode 字符。
- 缓存键必须含影响像素结果的配置。
- 内嵌资源及本地化生成物不手改。
- 基础设施不判断物品或战斗业务。

## 如何验证

- 测试慢帧、恢复、长时间运行和刷新率切换。
- 测试焦点空集合、隐藏控件与断开手柄。
- 确认字体尺寸、断行和命中框一致。
- 检查 Windows 和 Linux 的编译宏与入口是否相同。
- PR 中分开记运行结果与静态核对。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
