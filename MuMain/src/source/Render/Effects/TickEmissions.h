// 职责：在模拟步生成一次性视觉事件。
// 入口：AdvanceVisuals。
// 上游：特效池每次固定步，而不是绘制遍历。
// 下游：粒子新生、地形光照与精灵记录。
// 不变量：随机数与发射次数均与重绘次数无关。
#pragma once
class OBJECT;
namespace Render::Effects
{
void AdvanceVisuals(OBJECT* o);
void DrawCastleSmoke(OBJECT* o);
void DrawGaionSword(OBJECT* o);
void EmitGaionSword(OBJECT* o);
}
