#include "stdafx.h"
#include "UI/Windows/OptionWin.h"
#include "UI/NewUI/NewUISystem.h"

void COptionWin::Create()
{
    CWin::Create(0, 0);
}
void COptionWin::Show(bool visible)
{
    // NewUI owns rendering, hit testing and the active tab in every scene.
    // Hiding/recreating legacy sprites during resize must not reset its countdown.
    CWin::Show(false);
    if (visible && g_pOption && !g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_OPTION))
        g_pNewUISystem->Show(SEASON3B::INTERFACE_OPTION);
}
