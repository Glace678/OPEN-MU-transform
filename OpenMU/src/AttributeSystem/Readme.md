# Attribute System

This project contains all what's required to create a so-called "Attribute System".
I'm sure it could be helpful also for other games, even other kind of games,
because it's pretty generic and not bound to MU Online or RPGs in general.

## What is it?

In OpenMU, every object which attacks and is attackable (interface IAttackable),
has an instance of an Attribute System. This Attribute System contains all attributes
of this entity.

## And how is it used?

For example a attribute system of a player can contain the following attributes:

* Strength
* Agility
* Vitality
* Health
* Level
* Physical Damage (min)
* Physical Damage (max)

Attributes can depend on each other and attributes values are calculated automatically.
For example we can define that Health is calculated by multiplying Vitality by
2 and adding the Level. Or that the minimum physical damage is Strength divided
by 6.
We can define such relationships by AttributeRelationship objects.

To make this work there need to be attributes which don't depend on other ones
and can be influenced by the player. These are called "StatAttributes".
StatAttributes are for example:

* Level (increasable by gaining experience)
* Base Strength (increasable by distributing free level up points)

Attribute values can get increased by equipping items. For example, there are
ancient items which increase Strength when they are equipped. Or more classical,
Swords which would increase the minimum and maximum physical damage attributes.

E.g. for Strength we usually have another attribute which is called "Total Strength",
which is basically the "Base Strength", but it can be a target attribute of an
AttributeRelationship. This "Total Strength" is then used for item requirements
or the further damage calculation. The "Base Strength" is the value which is
usually persisted to the database for a specific player.

In case of this server project, these relationships are all defined the
configuration for each character class. For some examples you can have a look
at the CharacterClassInitialization of the MUnique.OpenMU.Persistence.Initialization
project.

## Tests

This project also includes some unit tests for AttributeSystem, so check it out
if you want to find out how that works as a whole.

## 同步批量更新

装备或加点的一组同步修改可以共享一个作用域。属性名仅作示例：

```csharp
using (attributes.BeginUpdate())
{
    attributes[strength] = 50;
    attributes[energy] = 40;
    attributes.AddElement(bonus, attack);
}

var finalAttack = attributes[attack];
```

- 已挂载的常用定义使用整型槽。相同 GUID 的不同定义对象共享槽；只查询陌生 GUID 不会占用新槽。
  全局最多保留 1024 个标识，多余的自定义项走角色自己的后备表。运行时不改变持久化标识。
- 求值使用不可变元素序列和带失效版本的原子缓存。每个输入只取样一次，不改变原公式和累加顺序。
  `Elements` 是不可写的旧快照，不会随着后来挂载或过期的增益而变化。
- 批次只收集当前线程触及的依赖，包括跨角色光环。外层退出时按最终依赖边从上游到下游失效，再拉取稳定值，
  最后通知观察者。这样并发读取不会把中间值永久写回末端；受影响的边并发变动时重新排序。未被读取或观察的派生值保持惰性；多个下游共享同一上游缓存。
- 这是同步通知合并，不是数据库事务或跨线程快照隔离。基础值立即写入；需要稳定派生值时，
  请在最外层退出后读取。嵌套必须后进先出，不要跨 `await`；异常展开会提交已经做出的更改，不会回滚。
- 自定义 `IElement` 仍使用原事件接入；其内部自行派发的事件不受引擎控制。依赖关系必须是无环图。
  不在作用域中操作时，仍同步通知；稳定值的去重只在批次内进行。

## 可复现实验

属性测试包含六输入三层菱形、相消/跨角色回调、边界值和 16 个同时起跑的专用线程。
另有[原版与候选对拍驱动](../../tests/MUnique.OpenMU.AttributeSystem.Tests/Evidence/run.py)，
从 Git 直接编译参考实现与当前源码，不用复制一份公式充当旧引擎。需要 .NET 10、Python 3、
Git，以及提交 `cb65f76a`（浅克隆须先获取这一提交）。

```bash
python3 OpenMU/tests/MUnique.OpenMU.AttributeSystem.Tests/Evidence/run.py
```

在 Linux 上驱动固定一个允许使用的 CPU：预热、交替先后顺序测试 11 对各百万次读取，
输出两边耗时、分配、Gen0、校验和及中位数。随后比较实际末端重算/事件、六种关系运算
以及固定种子的 50 万组角色状态。Debian Linux x64（.NET SDK 10.0.404 Release，单核固定）实测摘要：
11 对各 100 万次热读取中位耗时由 34.4391 ms 降至 8.3859 ms（两侧每轮均为 0 B 分配、0 次 Gen0，校验和均为 `119670191.898942`）；
6 个根属性变更的末端求值与事件均由 30 次合并为 1 次（末端值同为 `13881.895`）；
50 万组随机状态（1,250,491 条指令、650 万次逐位比对）0 差异；8 读 8 写并发共 5,120 万次校验读取全部一致。
机器负载会影响绝对耗时；原始跑分 JSON 已移出 Git 版本控制，可通过上述 `run.py` 脚本在本地直接生成。
