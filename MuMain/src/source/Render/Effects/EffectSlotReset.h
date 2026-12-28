// 职责：清理复用特效槽位遗留的模型字段与插值容器。
// 入口：ResetReusedModelFields。
// 上游：ZzzEffect.cpp 中的 InitializeModelFields。
// 下游：OBJECT 槽位字段与 CInterpolateContainer。
// 不变量：仅清空复用的陈旧状态，不覆盖调用方参数与子类型默认值。
#pragma once

namespace Render::Effects
{
inline void ResetReusedModelFields(auto& o)
{
    o.HeadAngle[0]   = 0.f;
    o.HeadAngle[1]   = 0.f;
    o.HeadAngle[2]   = 0.f;
    o.PriorAction    = 0;
    o.ChromeEnable   = false;
    o.ContrastEnable = false;
    o.AlphaTarget    = 0.f;
    o.Timer          = 0.f;
    o.ExtState       = 0;
    o.m_Interpolates.ClearContainer();
}
}
