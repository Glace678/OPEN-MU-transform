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
