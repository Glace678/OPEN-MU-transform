# 客户端世界与对象导览

维护本地角色、世界物体、动作、物品与寻路；远端权威由服务端同步。

对象的创建、更新、渲染取样与销毁分属不同阶段，先确认修改是否改变顺序。

## 主要文件

- [ZzzCharacter.cpp](Object/ZzzCharacter.cpp)：角色状态、动作和表现调度。
- [ZzzObject.cpp](Object/ZzzObject.cpp)：世界物体创建、更新和绘制入口。
- [ZzzInventory.cpp](Object/ZzzInventory.cpp)：物品提示、状态、规则展示与交互辅助。
- [GroundItemWorld.cpp](Object/GroundItemWorld.cpp)：地面物品与世界对象交接。
- [InventoryItemPricing.cpp](Object/InventoryItemPricing.cpp)：物品价格展示规则。
- [InventoryItemEligibility.cpp](Object/InventoryItemEligibility.cpp)：本地展示的可用性判断。
- [CharacterEquipment.cpp](Object/CharacterEquipment.cpp)：角色装备表现。
- [MonsterAppearance.cpp](Object/MonsterAppearance.cpp)：怪物模型与外观。
- [WorldObjectPlacement.cpp](Object/WorldObjectPlacement.cpp)：地图物体定位。
- [AnimationTaskPool.cpp](Object/AnimationTaskPool.cpp)：动画任务并行生命周期。
- [ZzzAI.cpp](AI/ZzzAI.cpp)：客户端 AI 表现辅助。
- [ZzzPath.cpp](Pathing/ZzzPath.cpp)：客户端路径处理。
- [PhysicsManager.cpp](Physics/PhysicsManager.cpp)：客户端物理辅助。

## 动手顺序

1. 先找到创建入口和最终所有权，再调查跨帧指针。
2. 依包到达顺序重现对象新增、更新、脱离视野。
3. 对动作与表现拆分时对比特殊职业、地图和模型分支。
4. 遇到重复装备状态，梳理哪些是派生展示。
5. 遇到不稳定帧，固定初始状态和动画时间。

## 不能破坏的契约

- 对象索引不可冒充可持久化实体 ID。
- 对象池返回前不留裸引用到下一帧。
- 地图格、世界坐标和屏幕坐标不可混算。
- 装备与物品变更遵循网络确认。
- 动画任务结束前不能释放所用资源。
- 同一帧内更新次数不得随绘制次数改变。
- 骨骼状态不是模型共享缓存的可写全局。
- 离线显示不等于服务端状态发生。

## 如何验证

- 分别走移动、切地图、拾取和角色退出路径。
- 收集正反例验证旧对象本帧销毁后不会调用。
- 对比物品提示里旧规则和服务器新报价。
- 对动作变更至少覆盖一条非默认职业分支。
- 保持全客户端以及 Editor 两套测试可测。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。


## 场景对象：一次模拟，多次绘制

- `MoveObjects` 是场景特效时钟的唯一写入点。地图块可见性、登录场景渐显、动作门、烟雾计数和服装物理属于模拟。固定 25 Hz 的环境发射器复用现有的 40 ms 特效时钟；间隔帧只重放短命的光照/精灵请求，不重发粒子、声音或随机数。
- 普通和角色后置绘制按行、列和链表次序访问。特殊地图仍可在普通块视锥之外提交；预览或其他摄像机使用本次绘制的视锥，不覆盖模拟可见性。外部地图材质需要临时改变位置、淡化或 UV 时，只在该次提交中生效；对象身份不变，骨骼投影与拾取盒仍可按实际渲染更新。
- 物品的基础、主着色与附加着色通道均恢复调用者的 `BMD::BodyLight`、纹理流索引与显示设置。暴风之翼按 4 个参考 tick 切换一格图集；昆顿标志按时间采样三角波；两面带抖动的盾牌按模型、tick 和坐标轴采样，不再消费全局 RNG。
- 添加强化、翅膀或武器材质时，将模型加入相应家族与测试目录表；有不同混合标志、纹理或网格顺序的配方不要强行合并。

验证可在构建目录运行 `ctest --output-on-failure -R 'material -|world objects -|world_object_native_bounds_contract'`。无显示器测试编译实际材质家族、场景通道、帧入口和混合地图配方：用记录器核对提交，不将模拟端点当作 GPU 输出。另有链接完整客户端的原生 BMD 边界盒测试。美术材质的最终像素仍由客户端的帧缓冲测试或游戏内截图验证。
