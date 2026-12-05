# 高清素材工具链导览

分析模型与贴图，在本机生成独立覆盖包、原生加载证据与渲染对照。

日常玩家无需 Python 或 Blender；工具只给素材制作与验收人员使用。

## 主要文件

- [remaster.py](remaster.py)：旧流程入口，扫描、运行与夹具。
- [overhaul_models.py](overhaul_models.py)：全量模型重制入口。
- [overhaul_native_frames.py](overhaul_native_frames.py)：原生帧渲染验收。
- [overhaul_package.py](overhaul_package.py)：整合覆盖包和证据。
- [bmd.py](bmd.py)：BMD 读取与格式检查。
- [geometry.py](geometry.py)：离线几何算法。
- [geometry_batch.py](geometry_batch.py)：几何批处理。
- [textures.py](textures.py)：贴图处理。
- [materials.py](materials.py)：材质槽位与映射。
- [compare.py](compare.py)：对比任务与清单。
- [compare_blender.py](compare_blender.py)：Blender 渲染对照。
- [real_contract.py](real_contract.py)：真实输入的资产契约核验。
- [overhaul](overhaul)：第二阶段程序与装配。
- [remodel](remodel)：美术包制作与文档。
- [requirements.txt](requirements.txt)：离线程序依赖。

## 动手顺序

1. 决定需要运行时缓存、原生导出还是 Blender 重制。
2. 先选择夹具或具有授权的本地资产，而非网上下载 Data。
3. 设置独立输出目录并检查是否与源路径嵌套。
4. 记录输入指纹、工具版本、骨骼动画或材质槽位。
5. 对同一光照、同一视角和动画帧做对照。

## 不能破坏的契约

- 原始模型、贴图及授权资源不外传不改写。
- 发布前验证输入布局、骨骼/动画、材质名和导出包。
- 对照图片与真实商业游戏帧不是同一种证据。
- RGB 序列要检查黑底，BGRA 要保留透明轮廓。
- 缓存不是签名或发行渠道。
- 不能把合成夹具通过吹成全部游戏资产验收。
- 安装包和回退缓存不能重复放大。
- 校验出错不能生成可发布的半成品。

## 如何验证

- 使用 unittest discover 执行测试目录。
- Blender 测试使用明确版本及同一夹具。
- 用生产加载器验证，而非只看几何统计。
- 核对无额外依赖的工具分支。
- 详细参数看现有玩家与美术手册。

## 下一站

- [架构导航](../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。
- [现有玩家与美术手册](README.zh-CN.md)：运行参数、对照报告及真实加载器。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
