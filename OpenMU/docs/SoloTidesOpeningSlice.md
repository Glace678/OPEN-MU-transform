# 潮汐远征：开荒阶段实现候选

目标基线：729a0bdf28b9ad527607d006dbb9f4c06c0c2c3d。此处记录初期开荒切片，仅面向 Season 6 的默认 `-solo` 路径。最新版的 [全域数据](SoloTidesCoverageAndReview.md)、[七职业时长模型](SoloTidesSoloRouteAndPace.md)、[本机网络实测](SoloTidesLoopbackAdmission.md) 另有独立边界；下文不表示最终候选范围。

- 启动完成旧版 solo 初始化和强制数据更新后，再一次性保存 SoloTides 版本标记。安装不会重写存档等级、经验、物品、货币、账号解锁或其他玩法配置；其他玩法模式不自动安装。运行中的普通怪按具体地图实例套用开荒值，不靠改旧怪物数据表去越过更新。
- 洛伦西亚、仙踪林、Elveland 三个新手区 共 24 种普通出场绑定（地图号 0、3、51）。蜘蛛 158→32 HP、哥布林 182→36 HP、奇怪兔 207→40 HP。减小防御、躲闪和输出，不改用于掉落、经验和任务判断的原始等级。事件、主动指定血量的实例、召唤物、同怪号的异区实例和地图变体保留原样。
- 单次成功的低级普攻用平缓、单调的输出曲线，避免对不同职业一刀切或让已有高基础伤害瞬间清光新手区；8 级后平滑退出，25 级返回原始结算。未命中仍未命中；魔法、多段、持续伤害、PvP 或装备词条自身不在本切片修改范围。
- 两种客户端角色列表和服务端角色创建使用同一规则。默认 solo 打开现有七个基础职业，不会解锁进阶形态，不更改存档中的账号位；保留客户端现有角色槽上限。
- 对上述普通怪的重生间隔，按已进世界的去重真实账号每 30 秒采样，60 秒半衰；离线角色或服务器 Bot 不计数。约 22 人潮汐最高，接近 500 人回落。单人不因其他地图有玩家而被强化或减速。只在击杀时冻结重生时长，最长缩短约 22%，原本不超过 8 秒的时长保留。现有战斗血量与进度不跳变。此切片未接入队伍生命、贡献奖励或限流扩容。

## 在允许、可写的普通环境验证

先确认 `git apply --check`，然后应用补丁，使用仓库指定 .NET 10 SDK。运行：

    dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj --filter "FullyQualifiedName~SoloTides"
    dotnet test OpenMU/tests/MUnique.OpenMU.Persistence.Initialization.Tests/MUnique.OpenMU.Persistence.Initialization.Tests.csproj --filter "FullyQualifiedName~SoloCombatBalance"
    dotnet build OpenMU/src/Startup/MUnique.OpenMU.Startup.csproj

用桌面启动器默认本地参数连接隔离试验存档：新旧存档、二次启动、两个角色列表包互相一致；七职业各用全新账号背包和真实客户端攻击，核对药水、箭及初学技能发挥。新增自动化测试围绕真实建号和伤害函数，但不替代动画、走路、资源、掉落、延迟或真人试玩。

尚需消费和收费路径收尾、早中晚经验与首通路线、玩家和技能全量表、装备与进阶、事件与 Boss、迁移、非 solo 回归、多人战斗预算和真实并发验证。所有阶段冻结后再进入独立复验，不将本切片或数学检查当作通过。
