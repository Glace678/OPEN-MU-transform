// 职责：表示特效分派的控制流。
// 入口：Outcome。
// 上游：创建与固定步动作。
// 下游：调用者的共享收尾。
// 不变量：未知类型与显式提前终止不可混淆。
#pragma once
namespace EffectFamilies
{
enum class Outcome
{
    Miss,
    Done,
    Stop,
    Resume
};
}
