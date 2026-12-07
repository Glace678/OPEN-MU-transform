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

### 固定步特效：模拟、挂接与绘制职责

模型与技能、粒子和飘带在 25 Hz（40 ms）推进。动作内使用固定步的时间、单位增量及可播种的随机流。
真实帧入口仍使用原有的帧率概率。模型的前后位姿由模拟写入；绘制只采样副本，使用最短角插值。
同一槽世代内位移达到 800 时直接采用新位姿，不在地图切换或槽复用时插值。

- `Effects/Families/`：模型、粒子、飘带分别有出生与移动上下文。类型分派使用编译期有序表。
- `Effects/Behaviors/`：注册的模型运动按追踪弹、箭矢、召唤、首领武器、节庆与环境等视觉行为组织。
- `Effects/ModelDrawPass.cpp` 与 `Effects/GroundDrawPass.cpp`：分别绘制模型材质与地面效果。
- `Effects/RibbonDrawPass.cpp`：飘带的材质、UV、逐段颜色和面片只读，粒子、地形光和音效不会随重绘重复。
- `Effects/TickEmissions.cpp`、`Effects/GaionSwordVisual.cpp`：一次性发射在模拟步发生；Gaion 的骨位缓冲有固定上限。
- `Effects/OwnerLease.cpp` 与 `Effects/HandAttachment.cpp`：通过基址、步长及边界查槽；绘制不重新绑定所有者。
  模拟可绑定新的存活目标，原槽换键、换世代或切图即失效。不能把粒子或飘带当成模型解引用。
  未公开世代信息的堆式场景物体不能跨帧保留裸指针。可脱离的手部闪光使用传入的出生位置值；
  不可证明安全的原始挂接会失效，不会借用主角的武器骨骼。

Linux 验证入口：`test_effects_render_purity`、`test_effects_refresh_lockstep`、`test_effects_owner_lease_lifetime`
和 `test_effects_offscreen_frame`。测试生成合成三角模型、骨架与纹理；无需商业资源。特效声明的 GL 结果和数值
结果必须分别验证：非空像素不能证明状态不变，状态散列也不能证明图像有效。

追踪链最多到显式使用的二级挂接。替换一级目标时重新绑定，二级目标在原地址复用后不允许借用新世代。
同一对象或飘带不在一个固定步内递归调用 Move；光晕/蓝色飘带寿命按模拟时钟而非显示次数消耗。
