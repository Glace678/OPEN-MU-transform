// Purpose: Mu Helper Window Render behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"

#include <algorithm>
#include <vector>
#include <array>
#include "I18N/All.h"

#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/NewUIMuHelper.h"
#include "Character/CharacterManager.h"
#include "MUHelper/MuHelper.h"
#include "Core/Input/FocusNavigator.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdint>

using namespace MUHelper;

extern unsigned int WindowHeight;
float               ConvertX(float x);
float               ConvertY(float y);

#include "MuHelperControlDefinitions.h"
#include "MuHelperLayout.h"
using namespace SEASON3B;
void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse);
float MuHelperFocusPulse();

void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse)
{
    DisableTexture2D();

    const float gx    = ConvertX(static_cast<float>(x));
    const float gyRaw = ConvertY(static_cast<float>(y));
    const float gw    = ConvertX(static_cast<float>(w));
    const float gh    = ConvertY(static_cast<float>(h));
    const float gy    = static_cast<float>(WindowHeight) - gyRaw;

    IR::Begin(GL_LINE_LOOP);
    PassthroughShader::Instance().SetUseTexture(false);
    const float brightness = 0.75f + 0.25f * pulse;
    IR::Color4f(1.0f, 0.82f * brightness, 0.20f * brightness, 1.0f);
    IR::Vertex2f(gx, gy);
    IR::Vertex2f(gx + gw, gy);
    IR::Vertex2f(gx + gw, gy - gh);
    IR::Vertex2f(gx, gy - gh);
    IR::End();

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    EnableTexture2D();
}

float MuHelperFocusPulse()
{
    const std::uint64_t nowMs = SDL_GetTicks();
    return 0.65f + 0.35f * static_cast<float>(0.5 + 0.5 * std::sin(nowMs / 140.0));
}


void CNewUIMuHelper::DrawTabPanes()
{
    if (m_iCurrentOpenTab == 1)
    {
        RenderBack(m_Pos.x + 12, m_Pos.y + 73, 68, 50);
        RenderBack(m_Pos.x + 75, m_Pos.y + 73, 102, 50);
        RenderBack(m_Pos.x + 12, m_Pos.y + 120, 165, 30);
        RenderBack(m_Pos.x + 12, m_Pos.y + 147, 165, 195);
        RenderBack(m_Pos.x + 16, m_Pos.y + 235, 158, 75);

        RenderImage(BITMAP_DISTANCE_BEGIN + _TempConfig.iObtainingRange, m_Pos.x + 29, m_Pos.y + 92, 15, 19, 0.f, 0.f,
                    15.f / 16.f, 19.f / 32.f);

        m_ItemFilter.Render();
    }
    else if (m_iCurrentOpenTab == 2)
    {
        RenderBack(m_Pos.x + 12, m_Pos.y + 73, 165, 50);
        RenderBack(m_Pos.x + 12, m_Pos.y + 120, 165, 222);
    }
    else
    {
        RenderBack(m_Pos.x + 12, m_Pos.y + 73, 68, 50);
        RenderBack(m_Pos.x + 75, m_Pos.y + 73, 102, 50);
        RenderBack(m_Pos.x + 12, m_Pos.y + 120, 165, 39);
        RenderBack(m_Pos.x + 12, m_Pos.y + 156, 165, 135);
        RenderBack(m_Pos.x + 12, m_Pos.y + 288, 165, 69);

        RenderImage(BITMAP_DISTANCE_BEGIN + _TempConfig.iHuntingRange, m_Pos.x + 29, m_Pos.y + 92, 15, 19, 0.f, 0.f,
                    15.f / 16.f, 19.f / 32.f);
    }
}
bool CNewUIMuHelper::Render()
{
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);

    DWORD TextColor = g_pRenderText->GetTextColor();

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(0xFFFFFFFF);
    g_pRenderText->SetBgColor(0);

    RenderImage(IMAGE_BASE_WINDOW_BACK, m_Pos.x, m_Pos.y, float(WINDOW_WIDTH), float(WINDOW_HEIGHT));
    RenderImage(IMAGE_BASE_WINDOW_TOP, m_Pos.x, m_Pos.y, float(WINDOW_WIDTH), 64.f);
    RenderImage(IMAGE_BASE_WINDOW_LEFT, m_Pos.x, m_Pos.y + 64.f, 21.f, float(WINDOW_HEIGHT) - 64.f - 45.f);
    RenderImage(IMAGE_BASE_WINDOW_RIGHT, m_Pos.x + float(WINDOW_WIDTH) - 21.f, m_Pos.y + 64.f, 21.f,
                float(WINDOW_HEIGHT) - 64.f - 45.f);
    RenderImage(IMAGE_BASE_WINDOW_BOTTOM, m_Pos.x, m_Pos.y + float(WINDOW_HEIGHT) - 45.f, float(WINDOW_WIDTH), 45.f);

    g_pRenderText->SetFont(g_hFontBold);

    g_pRenderText->RenderText(m_Pos.x, m_Pos.y + 13, I18N::Game::OfficialMUHelper, 190, 0, RT3_SORT_CENTER);

    if (m_iCurrentOpenTab != 0)
    {
        RenderBack(m_Pos.x + 12, m_Pos.y + 340, 165, 46);

        g_pRenderText->SetFont(g_hFont);
        g_pRenderText->RenderText(m_Pos.x + 20, m_Pos.y + 347, I18N::Game::UsedExtensionFunction, 0, 0,
                                  RT3_SORT_CENTER);

        g_pRenderText->SetTextColor(0xFF00B4FF);
        g_pRenderText->RenderText(m_Pos.x + 20, m_Pos.y + 365, I18N::Game::NoExtensionFunctionBeingUsed, 0, 0,
                                  RT3_SORT_CENTER);
    }

    g_pRenderText->SetTextColor(TextColor);

    m_TabBtn.Render();

    DrawTabPanes();

    RenderBoxList();
    RenderIconList();
    RenderTextList();
    RenderBtnList();

    if (m_iCurrentOpenTab == 0)
    {
        m_DistanceTimeInput.Render();
        m_Skill2DelayInput.Render();

        if (gCharacterManager.GetBaseClass(Hero->Class) != CLASS_DARK_LORD)
        {
            m_Skill3DelayInput.Render();
        }
    }
    else if (m_iCurrentOpenTab == 1)
    {
        m_ItemInput.Render();
    }

    RenderFocusHighlight();

    DisableAlphaBlend();

    return true;
}

void CNewUIMuHelper::RenderFocusHighlight()
{
    if (g_pNewUISystem->IsVisible(INTERFACE_MUHELPER_EXT))
        return;
    const auto node = Core::Input::FocusNavigator::Instance().Current();
    if (node && node->owner == reinterpret_cast<std::uintptr_t>(this))
        DrawMuHelperFocusOutline(node->x, node->y, node->width, node->height, MuHelperFocusPulse());
}

void CNewUIMuHelper::RegisterFocusNodes()
{
    if (g_pNewUISystem->IsVisible(INTERFACE_MUHELPER_EXT))
        return;
    auto& navigator = Core::Input::FocusNavigator::Instance();
    const auto add = [&](unsigned id, UI::HelperLayout::Rect r) {
        UI::HelperLayout::Publish(navigator, this, id, r);
    };
    add(MUHELPER_FOCUS_CLOSE, UI::HelperLayout::Close(m_Pos.x, m_Pos.y));
    for (int tab = 0; tab < 3; ++tab)
        add(MUHELPER_FOCUS_TAB_BASE + tab, UI::HelperLayout::Tab(tab, m_Pos.x, m_Pos.y));
    const int job = gCharacterManager.GetBaseClass(Hero->Class);
    const auto publish = [&](auto& entries, unsigned base) {
        UI::HelperLayout::VisitVisible(entries, m_iCurrentOpenTab, job, [&](int id, const auto& entry) {
            add(base + static_cast<unsigned>(id), entry.bounds);
            return false;
        });
    };
    publish(m_ButtonList, MUHELPER_FOCUS_BUTTON_BASE);
    publish(m_CheckBoxList, MUHELPER_FOCUS_CHECKBOX_BASE);
    publish(m_IconList, MUHELPER_FOCUS_SLOT_BASE);
}

void CNewUIMuHelper::RenderBack(int x, int y, int width, int height)
{
    EnableAlphaTest();
    glColor4f(0.0, 0.0, 0.0, 0.4f);
    RenderColor(x + 3.f, y + 2.f, width - 7.f, height - 7, 0.0, 0);
    EndRenderColor();

    RenderImage(IMAGE_TABLE_TOP_LEFT, x, y, 14.0, 14.0);
    RenderImage(IMAGE_TABLE_TOP_RIGHT, (x + width) - 14.f, y, 14.0, 14.0);
    RenderImage(IMAGE_TABLE_BOTTOM_LEFT, x, (y + height) - 14.f, 14.0, 14.0);
    RenderImage(IMAGE_TABLE_BOTTOM_RIGHT, (x + width) - 14.f, (y + height) - 14.f, 14.0, 14.0);
    RenderImage(IMAGE_TABLE_TOP_PIXEL, x + 6.f, y, (width - 12.f), 14.0);
    RenderImage(IMAGE_TABLE_RIGHT_PIXEL, (x + width) - 14.f, y + 6.f, 14.0, (height - 14.f));
    RenderImage(IMAGE_TABLE_BOTTOM_PIXEL, x + 6.f, (y + height) - 14.f, (width - 12.f), 14.0);
    RenderImage(IMAGE_TABLE_LEFT_PIXEL, x, (y + 6.f), 14.0, (height - 14.f));
}

void CNewUIMuHelper::LoadImages()
{
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_RangeMinus.tga", IMAGE_MACROUI_HELPER_RAGEMINUS, GL_LINEAR, GL_CLAMP, 1,
               0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_OptionButton.tga", IMAGE_MACROUI_HELPER_OPTIONBUTTON, GL_LINEAR, GL_CLAMP,
               1, 0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_InputNumber.tga", IMAGE_MACROUI_HELPER_INPUTNUMBER, GL_LINEAR, GL_CLAMP, 1,
               0);
    LoadBitmap(L"Interface\\MacroUI\\MacroUI_InputString.tga", IMAGE_MACROUI_HELPER_INPUTSTRING, GL_LINEAR, GL_CLAMP, 1,
               0);
    //--
    LoadBitmap(L"Interface\\InGameShop\\Ingame_Bt03.tga", IMAGE_IGS_BUTTON, GL_LINEAR, GL_CLAMP, 1, 0);
}

void CNewUIMuHelper::UnloadImages()
{
    DeleteBitmap(IMAGE_MACROUI_HELPER_RAGEMINUS);
    DeleteBitmap(IMAGE_MACROUI_HELPER_OPTIONBUTTON);
    DeleteBitmap(IMAGE_MACROUI_HELPER_INPUTNUMBER);
    DeleteBitmap(IMAGE_MACROUI_HELPER_INPUTSTRING);
    //--
    DeleteBitmap(IMAGE_IGS_BUTTON);
}

//===============================================================================================================
//===============================================================================================================
