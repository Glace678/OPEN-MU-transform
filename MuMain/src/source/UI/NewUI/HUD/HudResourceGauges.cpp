// Purpose: Present resources and normal and master experience gauges.
// Entry points: Main-frame resource and experience drawing and update methods.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: Existing resource and experience math stay intact.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"

#include <optional>
#include <array>
#include <cmath>
#include <algorithm>
#include "I18N/All.h"

#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"  // self
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/UIBaseDef.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"

#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "Core/Time/CTimCheck.h"
#include "GameLogic/Social/MonkSystem.h"

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/InGameShopSystem.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

#include "UI/NewUI/HUD/HudBarPresentation.h"

using namespace UI::HUD::Presentation;

namespace
{
constexpr float kOrbWidth = 45.f;
constexpr float kOrbHeight = 39.f;
constexpr float kOrbAtlasSize = 64.f;
constexpr float kOrbYOffset = 48.f;
constexpr float kOrbNumberYOffset = 18.f;

void DrawResourceOrb(int bitmap, float orbX, float textOffset, DWORD value, DWORD limit, const wchar_t* format)
{
    const float orbY = static_cast<float>(REFERENCE_HEIGHT) - kOrbYOffset;
    float emptyFraction = 0.f;
    if (limit > 0)
        emptyFraction = (limit - value) / static_cast<float>(limit);

    const float drawnTop = orbY + emptyFraction * kOrbHeight;
    const float drawnHeight = kOrbHeight - emptyFraction * kOrbHeight;
    const float uvTop = emptyFraction * kOrbHeight / kOrbAtlasSize;
    const float uvHeight = (1.0f - emptyFraction) * kOrbHeight / kOrbAtlasSize;
    RenderBitmap(bitmap, HudX(orbX), HudY(drawnTop), HudW(kOrbWidth), HudH(drawnHeight), 0.f, uvTop,
                 kOrbWidth / kOrbAtlasSize, uvHeight);
    RenderHudNumber(orbX + textOffset, static_cast<float>(REFERENCE_HEIGHT) - kOrbNumberYOffset, value);

    if (!CheckHudMouseIn(orbX, orbY, kOrbWidth, kOrbHeight))
        return;

    wchar_t tooltip[256];
    mu_swprintf(tooltip, format, value, limit);
    RenderTipText(static_cast<int>(HudX(orbX)), static_cast<int>(HudY(418)), tooltip);
}
}

void SEASON3B::CNewUIMainFrameWindow::RenderLifeMana()
{
    const bool masterLevel = gCharacterManager.IsMasterLevel(Hero->Class);
    const DWORD maxLife = masterLevel ? Master_Level_Data.wMaxLife : CharacterAttribute->LifeMax;
    const DWORD life = std::min<int>(std::max<int>(0, CharacterAttribute->Life), maxLife);
    const DWORD maxMana = masterLevel ? Master_Level_Data.wMaxMana : CharacterAttribute->ManaMax;
    const DWORD mana = std::min<int>(std::max<int>(0, CharacterAttribute->Mana), maxMana);

    const bool poisoned = g_isCharacterBuff(&Hero->Object, eDeBuff_Poison);
    const int lifeBitmap = poisoned ? IMAGE_GAUGE_GREEN : IMAGE_GAUGE_RED;
    DrawResourceOrb(lifeBitmap, 158.f, 25.f, life, maxLife, I18N::Game::LifeDD);
    DrawResourceOrb(IMAGE_GAUGE_BLUE, 437.f, 30.f, mana, maxMana, I18N::Game::ManaDD359);
}

void SEASON3B::CNewUIMainFrameWindow::UpdateLowLifeHeartbeat()
{
    if (!Hero || !CharacterAttribute)
        return;

    const bool masterLevel = gCharacterManager.IsMasterLevel(Hero->Class);
    const int maxLife = masterLevel ? Master_Level_Data.wMaxLife : CharacterAttribute->LifeMax;
    const int life = (std::min)((std::max)(0, static_cast<int>(CharacterAttribute->Life)), maxLife);
    if (m_heartbeatGate.Step(life, maxLife, static_cast<std::uint64_t>(timeGetTime())))
        PlayBuffer(SOUND_HEART);
}

void SEASON3B::CNewUIMainFrameWindow::RenderGuageAG()
{
    float x, y, width, height;
    float fY, fH, fV;

    DWORD dwMaxSkillMana, dwSkillMana;

    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        dwMaxSkillMana = std::max<int>(1, Master_Level_Data.wMaxBP);
        dwSkillMana    = std::min<int>(dwMaxSkillMana, CharacterAttribute->SkillMana);
    }
    else
    {
        dwMaxSkillMana = std::max<int>(1, CharacterAttribute->SkillManaMax);
        dwSkillMana    = std::min<int>(dwMaxSkillMana, CharacterAttribute->SkillMana);
    }

    float fSkillMana = 0.0f;

    if (dwMaxSkillMana > 0)
    {
        fSkillMana = (dwMaxSkillMana - dwSkillMana) / (float)dwMaxSkillMana;
    }

    width = 16.f, height = 39.f;
    x  = 256 + 128 + 36;
    y  = (float)REFERENCE_HEIGHT - 49.f;
    fY = y + (fSkillMana * height);
    fH = height - (fSkillMana * height);
    fV = fSkillMana;

    RenderBitmap(IMAGE_GAUGE_AG, HudX(x), HudY(fY), HudW(width), HudH(fH), 0.f, fV * height / 64.f, width / 16.f,
                 (1.0f - fV) * height / 64.f);
    RenderHudNumber(x + 10.f, static_cast<float>(REFERENCE_HEIGHT) - 18.f, (int)dwSkillMana);

    if (CheckHudMouseIn(x, y, width, height) == true)
    {
        wchar_t strTipText[256];

        mu_swprintf(strTipText, I18N::Game::AGDD, dwSkillMana, dwMaxSkillMana);
        RenderTipText((int)HudX(x - 20), (int)HudY(418), strTipText);
    }
}

void SEASON3B::CNewUIMainFrameWindow::RenderGuageSD()
{
    float x, y, width, height;
    float fY, fH, fV;
    DWORD wMaxShield, wShield;

    //Master_Level_Data.wMaxShield
    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        wMaxShield = std::max<int>(1, Master_Level_Data.wMaxShield);
        wShield    = std::min<int>(wMaxShield, CharacterAttribute->Shield);
    }
    else
    {
        wMaxShield = std::max<int>(1, CharacterAttribute->ShieldMax);
        wShield    = std::min<int>(wMaxShield, CharacterAttribute->Shield);
    }

    float fShield = 0.0f;

    if (wMaxShield > 0)
    {
        fShield = (wMaxShield - wShield) / (float)wMaxShield;
    }

    width = 16.f, height = 39.f;
    x  = 204;
    y  = (float)REFERENCE_HEIGHT - 49.f;
    fY = y + (fShield * height);
    fH = height - (fShield * height);
    fV = fShield;

    RenderBitmap(IMAGE_GAUGE_SD, HudX(x), HudY(fY), HudW(width), HudH(fH), 0.f, fV * height / 64.f, width / 16.f,
                 (1.0f - fV) * height / 64.f);
    RenderHudNumber(x + 15.f, static_cast<float>(REFERENCE_HEIGHT) - 18.f, (int)wShield);

    height = 39.f;
    y      = (float)REFERENCE_HEIGHT - 10.f - 39.f;
    if (CheckHudMouseIn(x, y, width, height) == true)
    {
        wchar_t strTipText[256];

        mu_swprintf(strTipText, I18N::Game::SDDD, wShield, wMaxShield);
        RenderTipText((int)HudX(x - 20), (int)HudY(418), strTipText);
    }
}

namespace
{
constexpr float kExperienceGaugeStartX = 2.f;
constexpr float kExperienceGaugeY = 473.f;
constexpr float kExperienceGaugeWidth = 629.f;
constexpr float kExperienceGaugeHeight = 4.f;
constexpr int kClassicMasterStartLevel = 400;
constexpr int kClassicCurveKneeLevel = 255;
constexpr __int64 kMasterCurveOffset = 3892250000;

struct ExperienceGauge
{
    __int64 lowerBound;
    __int64 next;
    __int64 current;
    __int64 previous;
    int bitmap;
    float gainAlpha;
};

struct ExperienceSegment
{
    int digit;
    double portion;
};

__int64 ClassicExperienceAtLevel(__int64 level)
{
    return (9 + level) * level * level * 10;
}

__int64 ExperienceOverKnee(__int64 overKnee)
{
    return (9 + overKnee) * overKnee * overKnee * 1000;
}

__int64 StandardExperienceLowerBound(__int64 level)
{
    const auto previousLevel = level - 1;
    if (previousLevel <= 0)
        return 0;

    auto experience = ClassicExperienceAtLevel(previousLevel);
    if (previousLevel > kClassicCurveKneeLevel)
        experience += ExperienceOverKnee(previousLevel - kClassicCurveKneeLevel);
    return experience;
}

__int64 MasterExperienceLowerBound(__int64 masterLevel)
{
    const auto totalLevel = masterLevel + kClassicMasterStartLevel;
    const auto overKnee = totalLevel - kClassicCurveKneeLevel;
    const auto classicExperience = ClassicExperienceAtLevel(totalLevel) + ExperienceOverKnee(overKnee);
    return (classicExperience - kMasterCurveOffset) / 2;
}

ExperienceSegment CalculateExperienceSegment(__int64 value, __int64 lowerBound, __int64 next)
{
    const auto upperBound = std::max(lowerBound, next);
    const auto required = static_cast<double>(upperBound - lowerBound);
    if (required <= 0.0)
        return {0, 0.0};

    const auto lower = static_cast<double>(lowerBound);
    const auto gained = std::clamp(static_cast<double>(value), lower, static_cast<double>(upperBound));
    const auto ratio = std::clamp((gained - lower) / required, 0.0, 1.0);
    if (ratio >= 1.0)
        return {9, 1.0};

    const double tenths = ratio * 10.0;
    const int digit = std::clamp(static_cast<int>(tenths), 0, 9);
    const auto remainder = tenths - static_cast<double>(static_cast<long long>(tenths));
    return {digit, std::clamp(remainder, 0.0, 1.0)};
}

void DrawExperienceSegment(int bitmap, double x, double width)
{
    const float drawX = HudX(x);
    const float drawY = HudY(kExperienceGaugeY);
    const float drawWidth = HudW(width);
    const float drawHeight = HudH(kExperienceGaugeHeight);
    RenderBitmap(bitmap, drawX, drawY, drawWidth, drawHeight, 0.f, 0.f, 6.f / 8.f, 1.f);
}

void DrawExperienceGain(double x, double width, float alpha)
{
    glColor4f(1.f, 1.f, 1.f, alpha);
    RenderColor(HudX(x), HudY(kExperienceGaugeY), HudW(width), HudH(kExperienceGaugeHeight));
    EndRenderColor();
}

void DrawExperienceProgress(const ExperienceGauge& gauge, const ExperienceSegment& progress, bool animateGain)
{
    const auto fullWidth = progress.portion * kExperienceGaugeWidth;
    if (!animateGain)
    {
        DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, fullWidth);
        return;
    }

    ExperienceSegment previous{0, 0.0};
    if (gauge.previous >= gauge.lowerBound)
        previous = CalculateExperienceSegment(gauge.previous, gauge.lowerBound, gauge.next);

    if (gauge.previous < gauge.lowerBound || progress.digit > previous.digit)
    {
        DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, fullWidth);
        DrawExperienceGain(kExperienceGaugeStartX, fullWidth, gauge.gainAlpha);
        return;
    }

    const auto previousWidth = previous.portion * kExperienceGaugeWidth;
    const auto gainWidth = std::clamp(progress.portion - previous.portion, 0.0, 1.0) * kExperienceGaugeWidth;
    const double gainStart = kExperienceGaugeStartX + previousWidth;
    DrawExperienceSegment(gauge.bitmap, kExperienceGaugeStartX, previousWidth);
    DrawExperienceSegment(gauge.bitmap, gainStart, gainWidth);
    DrawExperienceGain(gainStart, gainWidth, gauge.gainAlpha);
}

void DrawExperienceTooltip(const ExperienceGauge& gauge)
{
    if (!CheckHudMouseIn(kExperienceGaugeStartX, kExperienceGaugeY, kExperienceGaugeWidth, kExperienceGaugeHeight))
        return;

    wchar_t tooltip[256];
    mu_swprintf(tooltip, I18N::Game::EXPI64dI64d, static_cast<unsigned long long>(gauge.current),
                static_cast<unsigned long long>(gauge.next));
    RenderTipText(static_cast<int>(HudX(280)), static_cast<int>(HudY(418)), tooltip);
}
}

void SEASON3B::CNewUIMainFrameWindow::RenderExperience()
{
    ExperienceGauge gauge;
    if (gCharacterManager.IsMasterExperienceActive(CharacterAttribute->Class, CharacterAttribute->Level))
    {
        gauge = {MasterExperienceLowerBound(Master_Level_Data.nMLevel),
                 static_cast<__int64>(Master_Level_Data.lNext_MasterLevel_Experince),
                 static_cast<__int64>(Master_Level_Data.lMasterLevel_Experince), m_loPreExp,
                 IMAGE_MASTER_GAUGE_BAR, 0.6f};
    }
    else
    {
        gauge = {StandardExperienceLowerBound(CharacterAttribute->Level),
                 static_cast<__int64>(CharacterAttribute->NextExperience),
                 static_cast<__int64>(CharacterAttribute->Experience), m_dwPreExp, IMAGE_GAUGE_EXBAR, 0.4f};
    }

    const auto progress = CalculateExperienceSegment(gauge.current, gauge.lowerBound, gauge.next);
    DrawExperienceProgress(gauge, progress, m_bExpEffect);
    RenderHudNumber(635.f, 469.f, progress.digit);
    DrawExperienceTooltip(gauge);
}

void SEASON3B::CNewUIMainFrameWindow::SetPreExp_Wide(__int64 dwPreExp)
{
    m_loPreExp = dwPreExp;
}

void SEASON3B::CNewUIMainFrameWindow::SetGetExp_Wide(__int64 dwGetExp)
{
    m_loGetExp = dwGetExp;

    if (m_loGetExp > 0)
    {
        m_bExpEffect      = true;
        m_dwExpEffectTime = timeGetTime();
    }
}

void SEASON3B::CNewUIMainFrameWindow::SetPreExp(__int64 dwPreExp)
{
    m_dwPreExp = dwPreExp;
}

void SEASON3B::CNewUIMainFrameWindow::SetGetExp(__int64 dwGetExp)
{
    m_dwGetExp = dwGetExp;

    if (m_dwGetExp > 0)
    {
        m_bExpEffect      = true;
        m_dwExpEffectTime = timeGetTime();
    }
}
