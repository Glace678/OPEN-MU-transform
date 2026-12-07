// Purpose: Show skill tree icons, branches and requirements.
// Entry points: Master level render helpers.
// Collaborators: Master level window and its configured skill records.
// Invariant: Read-only presentation of the current master tree.
#include "stdafx.h"
#include "App/Platform/Windows/Winmain.h"
#include "Render/Textures/ZzzTexture.h"
#include "GameLogic/Items/CSItemOption.h"
#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/HUD/NewUIMasterLevel.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "GameLogic/Skills/SkillManager.h"

void SEASON3B::CNewUIMasterLevel::RenderText() const
{
    g_pRenderText->SetFont(g_hFont);

    if (SEASON3B::IsPress(VK_LBUTTON) == false && SEASON3B::CheckMouseIn(458, 11, 81, 10) == true)
    {
        TextList[0][0]   = 0;
        TextBold[0]      = 0;
        TextListColor[0] = 0;
        mu_swprintf(TextList[0], L"%I64d / %I64d", Master_Level_Data.lMasterLevel_Experince,
                    Master_Level_Data.lNext_MasterLevel_Experince);
        RenderTipTextList(466, 26, 1, 0, 3, 0, 1);
    }

    g_pRenderText->SetTextColor(255, 255, 255, 0xFFu);

    g_pRenderText->SetBgColor(0, 0, 0, 1u);

    wchar_t Buffer[256] = {};

    mu_swprintf(Buffer, I18N::Game::MasterLevelD, Master_Level_Data.nMLevel);

    g_pRenderText->RenderText(275, 11, Buffer, 0, 0, 1, 0);

    mu_swprintf(Buffer, I18N::Game::LevelPointD, Master_Level_Data.nMLevelUpMPoint);

    g_pRenderText->RenderText(372, 11, Buffer, 0, 0, 1, 0);

    if (Master_Level_Data.lNext_MasterLevel_Experince != 0)
    {
        const __int64 iTotalLevel = Master_Level_Data.nMLevel + 400;  // \uc885\ud569\ub808\ubca8 - 400\ub819\uc774 \ub9cc\ub819\uc774\uae30 \ub54c\ubb38\uc5d0 \ub354\ud574\uc900\ub2e4.
        const __int64 iTOverLevel = iTotalLevel - 255;                // 255\ub808\ubca8 \uc774\uc0c1 \uae30\uc900 \ub808\ubca8
        __int64       iBaseExperience = 0;                            // \ub808\ubca8 \ucd08\uae30 \uacbd\ud5d8\uce58

        const __int64 iData_Master =  // A
            (((__int64)9 + (__int64)iTotalLevel) * (__int64)iTotalLevel * (__int64)iTotalLevel * (__int64)10) +
            (((__int64)9 + (__int64)iTOverLevel) * (__int64)iTOverLevel * (__int64)iTOverLevel * (__int64)1000);

        iBaseExperience = (iData_Master - (__int64)3892250000) / (__int64)2;  // B

        // \ub808\ubca8\uc5c5 \uacbd\ud5d8\uce58
        const double fNeedExp = (double)Master_Level_Data.lNext_MasterLevel_Experince - (double)iBaseExperience;

        // \ud604\uc7ac \ud68d\ub4dd\ud55c \uacbd\ud5d8\uce58
        const double fExp = (double)Master_Level_Data.lMasterLevel_Experince - (double)iBaseExperience;

        mu_swprintf(Buffer, I18N::Game::EXP62f, fExp / fNeedExp * 100.0);

        g_pRenderText->RenderText(466, 11, Buffer, 0, 0, 1, 0);
    }

    g_pRenderText->RenderText(154, 11, I18N::Game::Lookup(this->ClassNameTextIndex), 0, 0, 1, nullptr);

    g_pRenderText->SetTextColor(255, 155, 0, 0xFFu);

    mu_swprintf(Buffer, I18N::Game::Lookup(this->CategoryTextIndex), this->CategoryPoint[0]);

    g_pRenderText->RenderText(92, 40, Buffer, 0, 0, RT3_SORT_CENTER, 0);

    mu_swprintf(Buffer, I18N::Game::Lookup(this->CategoryTextIndex + 1), this->CategoryPoint[1]);

    g_pRenderText->RenderText(302, 40, Buffer, 0, 0, RT3_SORT_CENTER, 0);

    mu_swprintf(Buffer, I18N::Game::Lookup(this->CategoryTextIndex + 2), this->CategoryPoint[2]);

    g_pRenderText->RenderText(513, 40, Buffer, 0, 0, RT3_SORT_CENTER, 0);
}

void SEASON3B::CNewUIMasterLevel::RenderIcon()
{
    constexpr int SKILL_ICON_WIDTH  = 20;
    constexpr int SKILL_ICON_HEIGHT = 28;

    for (auto it = this->map_masterData.begin(); it != this->map_masterData.end(); it++)
    {
        const auto group = it->second.Group;
        const auto skill = it->second.Skill;
        if (group >= MAX_MASTER_SKILL_CATEGORY || skill < 0 || skill >= MAX_SKILLS)
        {
            continue;
        }
        const auto skillAttribute = &SkillAttribute[skill];
        const auto skillLevel     = CharacterAttribute->MasterSkillInfo[skill].GetSkillLevel();

        const int  index = (it->second.Index - 1) % 4;
        const BYTE rank  = skillAttribute->SkillRank;

        const int CalcX = (int)(index * 49.0f + this->categoryPos[group].x);
        const int CalcY = (int)(this->categoryPos[group].y + (skillAttribute->SkillRank - 1) * 41.0f);

        DWORD textColor;

        RenderImage(IMAGE_MASTER_INTERFACE + 4, CalcX, CalcY, 50, 38, 0, 0, 50.f / 64.f, 38.f / 64.f);

        if (!this->CheckParentSkill(it->second) || !this->CheckRankPoint(group, rank, skillLevel) ||
            !this->CheckBeforeSkill(skill, skillLevel) || !g_csItemOption.IsNonWeaponSkillOrIsSkillEquipped(skill))
        {
            textColor = RGBA(120, 120, 120, 255);

            g_pRenderText->SetTextColor(textColor);
            RenderImage(IMAGE_MASTER_INTERFACE + 3, CalcX + 8, CalcY + 5, SKILL_ICON_WIDTH, SKILL_ICON_HEIGHT,
                        (20.f / 512.f) * (skillAttribute->Magic_Icon % 25),
                        ((28.f / 512.f) * ((skillAttribute->Magic_Icon / 25))), 20.f / 512, 28.f / 512.f);
        }
        else
        {
            textColor = RGBA(255, 255, 255, 255);

            g_pRenderText->SetTextColor(textColor);

            RenderImage(IMAGE_MASTER_INTERFACE + 2, CalcX + 8, CalcY + 5, SKILL_ICON_WIDTH, SKILL_ICON_HEIGHT,
                        (20.f / 512.f) * (skillAttribute->Magic_Icon % 25),
                        ((28.f / 512.f) * ((skillAttribute->Magic_Icon / 25))), 20.f / 512.f, 28.f / 512.f);
        }

        if (it->second.ArrowDirection == 1)
            RenderImage(IMAGE_MASTER_INTERFACE + 6, CalcX + 8 + (SKILL_ICON_WIDTH) + 2, CalcY + (SKILL_ICON_HEIGHT / 2),
                        28, 7, 0, 0, 28 / 32.f, 7 / 8.f);
        if (it->second.ArrowDirection == 2)
            RenderImage(IMAGE_MASTER_INTERFACE + 7, CalcX + 8 + (SKILL_ICON_WIDTH) + 2, CalcY + (SKILL_ICON_HEIGHT / 2),
                        28, 7, 0, 0, 28 / 32.f, 7 / 8.f);
        if (it->second.ArrowDirection == 3)
            RenderImage(IMAGE_MASTER_INTERFACE + 8, CalcX + 8 + (SKILL_ICON_WIDTH / 2) - 3.5,
                        CalcY + SKILL_ICON_HEIGHT + 7, 7, 12, 0, 0, 7 / 8.f, 12 / 16.f);
        if (it->second.ArrowDirection == 4)
            RenderImage(IMAGE_MASTER_INTERFACE + 9, CalcX + 8 + (SKILL_ICON_WIDTH / 2) - 3.5,
                        CalcY + SKILL_ICON_HEIGHT + 7, 7, 52, 0, 0, 7 / 8.f, 12 / 16.f);
        if (it->second.ArrowDirection == 5)
            RenderImage(IMAGE_MASTER_INTERFACE + 10, CalcX, CalcY, 42, 31, 0, 0, 42 / 64.f, 31 / 32.f);
        if (it->second.ArrowDirection == 6)
            RenderImage(IMAGE_MASTER_INTERFACE + 11, CalcX, CalcY, 42, 31, 0, 0, 42 / 64.f, 31 / 32.f);
        if (it->second.ArrowDirection == 7)
            RenderImage(IMAGE_MASTER_INTERFACE + 12, CalcX + 8 + (SKILL_ICON_WIDTH / 2) - 1.5,
                        CalcY + SKILL_ICON_HEIGHT + 8, 40, 28, 0, 0, 40 / 64.f, 28 / 32.f);
        if (it->second.ArrowDirection == 8)
            RenderImage(IMAGE_MASTER_INTERFACE + 13, CalcX, CalcY, 40, 28, 0, 0, 40 / 64.f, 28 / 32.f);

        g_pRenderText->RenderText(CalcX + 8 + 30, CalcY + 28 - 5, std::to_wstring(skillLevel).c_str());
    }

    this->RenderToolTip();
}

void SEASON3B::CNewUIMasterLevel::RenderToolTip()
{
    for (const auto& [nodeId, node] : map_masterData)
    {
        const BYTE group = node.Group;
        const auto skillId = node.Skill;
        if (group >= MAX_MASTER_SKILL_CATEGORY || skillId < 0 || skillId >= MAX_SKILLS)
            continue;
        const auto& skill = SkillAttribute[skillId];
        const int x = static_cast<int>(((node.Index - 1) % 4) * 49.f + categoryPos[group].x);
        const int y = static_cast<int>(categoryPos[group].y + (skill.SkillRank - 1) * 41.f);
        if (IsPress(VK_LBUTTON) || !CheckMouseIn(x + 8, y + 5, 20, 28))
            continue;
        const auto tooltip = map_masterSkillToolTip.find(skillId);
        if (tooltip == map_masterSkillToolTip.end())
            return;
        const int lines = FormatTooltip(node, skill, tooltip->second);
        const int sort = y > 300 ? STRP_BOTTOMCENTER : 0;
        RenderTipTextList(x + 8, y + 33, lines, 0, 3, sort, 1);
    }
}

int SEASON3B::CNewUIMasterLevel::FormatTooltip(
    const _MASTER_SKILLTREE_DATA& node, const SKILL_ATTRIBUTE& skill, const _MASTER_SKILL_TOOLTIP& info)
{
    const auto state = CharacterAttribute->MasterSkillInfo[node.Skill];
    const TooltipValue value{state.GetSkillLevel(), state.GetSkillValue(), state.GetSkillNextValue()};
    for (int i = 0; i < 30; ++i)
    {
        TextList[i][0] = 0;
        TextListColor[i] = i == 0 ? TEXT_COLOR_YELLOW : TEXT_COLOR_WHITE;
    }
    memset(TextBold, 0, sizeof(TextBold));
    swprintf_s(TextList[0], 100, L"%ls", skill.Name);
    TextBold[0] = true;
    swprintf_s(TextList[1], 100, info.Info1, skill.SkillRank, value.level, node.MaxLevel);
    wchar_t text[512]{};
    if (node.DefValue == -1.f)
        swprintf_s(text, L"%ls", info.Info2);
    else
        swprintf_s(text, info.Info2, value.level != 0 ? value.current : node.DefValue);
    const int lines = SetDivideString(text, 0, 2, 0, 0, true);
    return AppendRequirementsTip(node, skill, info, value, AppendNextLevelTip(node, info, value, lines));
}

int SEASON3B::CNewUIMasterLevel::AppendNextLevelTip(
    const _MASTER_SKILLTREE_DATA& node, const _MASTER_SKILL_TOOLTIP& info, TooltipValue value, int lines)
{
    if (value.level == 0 || value.level >= node.MaxLevel)
        return lines;
    wchar_t text[512]{};
    swprintf_s(text, L"%ls", I18N::Game::NextLevel);
    lines = SetDivideString(text, 0, lines, 4, 0, true);
    if (lines < 30)
        TextBold[lines] = 1;
    swprintf_s(text, info.Info2, value.next);
    return SetDivideString(text, 0, lines, 0, 0, true);
}

int SEASON3B::CNewUIMasterLevel::AppendRequirementsTip(
    const _MASTER_SKILLTREE_DATA& node, const SKILL_ATTRIBUTE& skill, const _MASTER_SKILL_TOOLTIP& info,
    TooltipValue value, int lines)
{
    wchar_t text[512]{};
    if (value.level < node.MaxLevel)
    {
        swprintf_s(text, L"%ls", I18N::Game::Requirements3329);
        lines = SetDivideString(text, 0, lines, 1, 0, true);
        if (lines < 30)
            TextBold[lines] = 1;
        swprintf_s(text, info.Info3, node.RequiredPoints);
        const int pointsColor = node.RequiredPoints <= Master_Level_Data.nMLevelUpMPoint ? 0 : 2;
        lines = SetDivideString(text, 0, lines, pointsColor, 0, true);
    }
    swprintf_s(text, L"%ls", info.Info4);
    const int parentColor = CheckBeforeSkill(node.Skill, value.level) ? 0 : 2;
    lines = SetDivideString(text, 0, lines, parentColor, 0, true);
    if (value.level >= node.MaxLevel || skill.SkillRank == 1)
        return lines;

    swprintf_s(text, L"%ls", info.Info5);
    const int rankColor = CheckRankPoint(node.Group, skill.SkillRank, value.level) ? 0 : 2;
    lines = SetDivideString(text, 0, lines, rankColor, 0, true);
    for (int i = 0; i < MAX_MASTER_SKILL_REQUIRES; ++i)
    {
        const auto dependency = node.RequireSkill[i];
        if (dependency < AT_SKILL_MASTER_BEGIN || dependency > AT_SKILL_MASTER_END || dependency >= MAX_SKILLS)
            continue;
        const auto required = CharacterAttribute->MasterSkillInfo[dependency];
        swprintf_s(text, L"%ls", i == 0 ? info.Info6 : info.Info7);
        lines = SetDivideString(text, 0, lines, required.GetSkillValue() < 10 ? 2 : 0, 0, true);
    }
    return lines;
}
