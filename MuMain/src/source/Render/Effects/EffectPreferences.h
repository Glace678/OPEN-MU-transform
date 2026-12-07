// 职责：解析特效显示开关。
// 入口：EffectsEnabled。
// 上游：特效池。
// 下游：已初始化的场景 UI。
// 不变量：登录或无界面时不解引用空选项窗口。
#pragma once
#include "UI/NewUI/NewUISystem.h"
namespace Render::Effects
{
inline bool EffectsEnabled()
{
    const auto option = g_pOption;
    return !option || option->GetRenderAllEffects();
}
}
