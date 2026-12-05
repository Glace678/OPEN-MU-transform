# 架构导航

先看表找入口，再沿下图定位本次改动的契约。构建与测试命令见[贡献指南](CONTRIBUTING.md)。

| 目录 | 类型 | 维护边界 |
| --- | --- | --- |
| [MuMain](MuMain) | 客户端 C++20、C# ABI 与构建 | C++ 游戏循环在 src/source；C# 网络桥在 ClientLibrary |
| [MuMain/src/source](MuMain/src/source) | 核心手写维护区 | App、Engine、Core、UI、Render、Network 与玩法 |
| [OpenMU/src](OpenMU/src) | 核心手写维护区及生成区 | GameLogic 是玩法；GameServer 连接玩家及远端视图 |
| [数值实验室](OpenMU-数值重设计) | 可编辑设计与模拟 | 线上实际规则仍由服务端 BalanceV1 等运行时实现加载 |
| [tools/hd-remaster](tools/hd-remaster) | 可编辑工具链 | 离线分析、运动与材质契约、合成量具 |
| [Android](OpenMU-Android)、[HarmonyOS](OpenMU-HarmonyOS)、[iOS](OpenMU-iOS) | 平台壳 | 可编辑入口/构建配置；生成的包装、二进制及依赖不手改 |
| [Network/Packets](OpenMU/src/Network/Packets)、[PacketTwister](OpenMU/src/Network/PacketTwister) | 生成/协议只读区 | 重构不直接改包结构和混淆器。新功能须从定义链出发 |
| [EntityFramework/Migrations](OpenMU/src/Persistence/EntityFramework/Migrations) | 已发布迁移与生成文件 | 不改快照、历史迁移、Designer/Generated 工件 |
| [Initialization](OpenMU/src/Persistence/Initialization)、[Stats.cs](OpenMU/src/GameLogic/Attributes/Stats.cs) | 静态配置/属性定义 | 维护性重构不改刷怪、物品、属性定义或种子顺序 |
| [BundledFonts.h](MuMain/src/source/Core/Platform/BundledFonts.h)、[Localization](MuMain/src/Localization)、[ThirdParty](MuMain/src/ThirdParty) | 字体数组、资源及供应商 | 不手改生成数组、locale 资源或第三方源码 |

## 1. 客户端帧循环与渲染

```mermaid
flowchart LR
    SDL[SDL与平台入口] --> Tick[FrameClock和主线程游戏更新]
    Tick --> Pose[姿态变换与网格提交]
    Tick --> Terrain[地形可见性与动态光照]
    Tick --> Fx[特效固定步长]
    Pose --> Draw[CPU或GPU绘制]
    Terrain --> Draw
    Fx --> Draw
    Assets[原始素材和高清缓存] --> Draw
    Draw --> UI[UI排版和字体绘制]
    UI --> Present[交换缓冲]
```

1. [Core](MuMain/src/source/Core/README.md) 采事件和时间；同帧状态消费顺序不能颠倒。
2. [BMDPoseDispatch](MuMain/src/source/Render/Models/BMDPoseDispatch.h) 封装姿态调度；[BoneUBO](MuMain/src/source/Render/Core/BoneUBO.h) 为 200 骨骼的矩阵调色板分配布局。提交侧保持行布局、骨骼编号和 CPU 回退。
3. [TerrainVisibility](MuMain/src/source/Render/Terrain/TerrainVisibility.h) 提供地形可见性边界；[TerrainLightGrid](MuMain/src/source/Render/Terrain/TerrainLightGrid.h) 帮助限制光照更新范围，不把画面裁剪当逻辑裁剪。
4. [EffectStep](MuMain/src/source/Render/Effects/EffectStep.h) 按 40 ms（25 Hz）推进效果事件，绘制帧用插值，不重复发射粒子或处理伤害。模型与贴图从合法的资产加载，衍生缓存不覆盖原件。
5. [UI](MuMain/src/source/UI/README.md) 使用共享文本排版/字体度量；屏幕缩放、输入命中区和字体字形缓存不能各用一套坐标。

## 2. C++、NativeAOT 与 OpenMU 跨端协议

```mermaid
flowchart LR
    Server[GameServer包处理和远端视图] <--> Transport[服务端解包与连接]
    Transport <--> AOT[NativeAOT客户端桥]
    AOT --> Queue[IncomingPacketQueue]
    Queue --> Dispatch[WSclient主线程分派]
    Dispatch --> UI[场景与UI状态]
    Dispatch --> AOT
```

服务端连接读完整帧，分发到对应会话处理器；返回帧由客户端 ABI 接收，拥有有效副本的队列随后在主线程分派。协议变更同时审查 C# 定义、C++ 打包/读取、连接长短帧及契约测试。见[客户端网络](MuMain/src/source/Network/README.md)与[服务端网络](OpenMU/src/Network/README.md)。

## 3. 服务端 AI、战斗、掉落与持久化

```mermaid
flowchart LR
    Map[GameMap和对象生命周期] --> Scheduler[MapAiScheduler]
    Scheduler --> AI[NPC与寻路判断]
    AI --> Combat[AttackableExtensions 与 BalanceV1]
    Combat --> Loot[掉落、钱和经验分配]
    Loot --> Player[Player与角色状态]
    Player --> Store[持久化上下文]
    Player --> View[AOI与远端视图]
```

- 地图拥有 AI 调度与寻路生命周期。[MapAiScheduler](OpenMU/src/GameLogic/NPC/MapAiScheduler.cs) 按分片堆管理单调截止时刻，仅非空分片启动定时器；[PathFinder](OpenMU/src/Pathfinding/PathFinder.cs) 的工作区不能跨并发任务共用。
- 战斗和掉落要保持随机数使用位置、阶段顺序和整数舍入。数值实验室不代替生产线路测试。
- 角色通过上下文保存，PostgreSQL 与内存测试约束不同。详见 [GameLogic](OpenMU/src/GameLogic/README.md)、[Persistence](OpenMU/src/Persistence/README.md)。

## 4. 世界编年史与高清资产：两个独立的可选边界

```mermaid
flowchart LR
    Panel[编年史面板] <--> Story[Story远端视图与StoryWire]
    Story --> Director[StoryDirector与WorldChronicle]
    Director <--> Save[ChronicleStore修订检查]
    Director <--> Model[可选模型路由]
    Data[本地原始游戏资源] --> Runtime[运行时素材加载与缓存]
    Data --> Bakery[离线Python和Blender工具]
    Bakery --> Verify[合成量具或原生加载验证]
    Verify --> Overlay[发布独立素材覆盖目录]
    Overlay --> Runtime
```

[StoryPacketHandlerPlugIn](OpenMU/src/GameServer/Narrative/StoryPacketHandlerPlugIn.cs) 是当前服务端协议入口，[StoryHost](OpenMU/src/GameServer/Narrative/StoryHost.cs) 与 [StorySession](OpenMU/src/GameServer/Narrative/StorySession.cs) 负责调用边界和会话。
编年史不依赖高清资源；高清导出无需世界存档或模型 API。叙事启用、隔离与模型路由见 [Narrative](OpenMU/src/GameLogic/Narrative/README.md)。原始资产、缓存与覆盖目录的规则见 [高清工具](tools/hd-remaster/README.md)。
