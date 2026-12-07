// 职责：构造不拥有引擎堆资源的绘制视图。
// 入口：CopyModelForDraw。
// 上游：绘制调度与特效插值。
// 下游：模型渲染与材质辅助函数。
// 不变量：辅助函数只能改绘制副本；不复制模拟插值容器。
#pragma once
class OBJECT;
namespace Render::Effects
{
bool VisibleForCamera(OBJECT& view);
bool EligibleForBlend(const OBJECT& view);
bool SampleEffectDraw(int index, double time, OBJECT& output);
void CopyModelForDraw(OBJECT& draw, const OBJECT& source);
}
