# 客户端渲染导览

把游戏状态变成绘制命令；资产解析、场景更新和 UI 不应直接操作 GL 资源。

Render 阶段读取游戏状态、已加载素材和平台能力；退出或重载后不拥有旧上下文。

## 主要文件

- [ZzzBMD.cpp](Models/ZzzBMD.cpp)：BMD 载入、姿态变换与网格渲染入口。
- [BMDMeshShader.cpp](Shaders/BMDMeshShader.cpp)：模型着色器与渲染提交。
- [PlanarShadowShader.cpp](Shaders/PlanarShadowShader.cpp)：模型平面阴影。
- [TerrainShader.cpp](Shaders/TerrainShader.cpp)：地形着色器。
- [ZzzLodTerrain.cpp](Terrain/ZzzLodTerrain.cpp)：地形可见性、绘制和光照。
- [TerrainVisibility.h](Terrain/TerrainVisibility.h)：地形边界测试与包围数据。
- [TerrainLightGrid.h](Terrain/TerrainLightGrid.h)：地形光照脏网格辅助。
- [JointRibbonGpu.h](Effects/JointRibbonGpu.h)：刀光条带几何数据。
- [EffectStep.h](Effects/EffectStep.h)：特效按固定步长推进。
- [HDAssetCache.cpp](HD/HDAssetCache.cpp)：衍生资源缓存、命中与落盘。
- [BMDHDRemaster.cpp](Models/BMDHDRemaster.cpp)：BMD 高清网格处理。
- [TextureHDRemaster.cpp](Sprites/TextureHDRemaster.cpp)：贴图采样与色值处理。
- [GlobalBitmap.cpp](Sprites/GlobalBitmap.cpp)：图像加载与上传前解码。
- [RHI_GL.cpp](RHI/RHI_GL.cpp)：OpenGL 后端资源和绘制。

## 动手顺序

1. 先检查纹理尺寸、格式和坐标单位，再追资源创建者。
2. 比较原生 stock 与高清路径，排除原素材本身的问题。
3. 检查实际 GPU 能力与回退分支，而不是依赖编译宏。
4. 抓住同一相机、帧号和输入，避免动态场景污染比较。
5. 先跑最小真实加载器夹具，再找带材质和动作的合成探针。

## 不能破坏的契约

- 模型位置、法线、UV 及骨骼索引不混用。
- GPU 路不可运行时保留 CPU 路语义。
- GL 资源从所属的渲染上下文创建和释放。
- 无修改的光照区域不应重复上传。
- 缓存命中不能绕过指纹与布局校验。
- 固定步长特效不拿绘制帧率当模拟频率。
- 原始 Data 素材只读。
- 不改变合法旧素材的报错和兼容边界。

## 如何验证

- 对比同一帧的可见网格数和实际绘制结果。
- 确认分配次数、上传字节和缓存失效率不增加。
- 验证 Editor ON 与 OFF 两套目标。
- 用 Mesa 真加载器测 BMD/OZJ/OZT，不只读测试 JSON。
- 检查无资源场景与真实资源场景的验证区别。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
