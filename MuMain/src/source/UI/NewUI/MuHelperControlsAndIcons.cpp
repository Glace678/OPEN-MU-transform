// Purpose: Mu Helper Controls And Icons behavior and layout.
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
#include "MuHelperSkillAtlas.h"
using namespace SEASON3B;
void DrawMuHelperFocusOutline(int x, int y, int w, int h, float pulse);
float MuHelperFocusPulse();

void CNewUIMuHelper::RegisterButton(int Identifier, CButtonTap button)
{
    auto it = m_ButtonList.find(Identifier);
    if (it != m_ButtonList.end())
    {
        SafeDelete(it->second.btn);
        it->second = button;
    }
    else
    {
        m_ButtonList.emplace(Identifier, button);
    }
}

void CNewUIMuHelper::RegisterBtnCharacter(BYTE class_character, int Identifier)
{
    auto li = m_ButtonList.find(Identifier);

    if (li != m_ButtonList.end())
    {
        CButtonTap* cBTN = &li->second;
        if (class_character >= 0 && class_character < MAX_CLASS)
        {
            cBTN->class_character[class_character] = TRUE;
        }
        else
        {
            memset(cBTN->class_character, 1, sizeof(cBTN->class_character));
        }
    }
}

void CNewUIMuHelper::InsertButton(int imgindex, int x, int y, int sx, int sy, bool overflg, bool isimgwidth,
                                  bool bClickEffect, bool MoveTxt, const wchar_t* const* btnameSlot,
                                  const wchar_t* const* tooltipSlot, int Identifier, int iNumTab)
{
    CButtonTap cBTN;
    const auto r = cBTN.bounds = {x, y, sx, sy};
    auto*      button = new CNewUIButton();

    button->ChangeButtonImgState(1, imgindex, overflg, isimgwidth, bClickEffect);
    UI::HelperLayout::PlaceButton(*button, r);

    if (btnameSlot != nullptr)
        button->ChangeText(btnameSlot);
    if (tooltipSlot != nullptr)
        button->ChangeToolTipText(tooltipSlot, TRUE);

    if (MoveTxt)
    {
        button->MoveTextPos(0, -1);
    }

    cBTN.btn     = button;
    cBTN.iNumTab = iNumTab;
    memset(cBTN.class_character, 0, sizeof(cBTN.class_character));

    RegisterButton(Identifier, cBTN);
}

void CNewUIMuHelper::RenderBtnList()
{
    UI::HelperLayout::VisitVisible(m_ButtonList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [](int, auto& entry) {
            if (entry.btn)
                entry.btn->Render();
            return false;
        });
}

int CNewUIMuHelper::UpdateMouseBtnList()
{
    return UI::HelperLayout::VisitVisible(m_ButtonList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [](int, auto& entry) { return entry.btn && entry.btn->UpdateMouseEvent(); });
}

//===============================================================================================================
//===============================================================================================================

void CNewUIMuHelper::RegisterBoxCharacter(BYTE class_character, int Identifier)
{
    auto li = m_CheckBoxList.find(Identifier);

    if (li != m_CheckBoxList.end())
    {
        CheckBoxTap* cBOX = &li->second;

        if (class_character >= 0 && class_character < MAX_CLASS)
        {
            cBOX->class_character[class_character] = TRUE;
        }
        else
        {
            memset(cBOX->class_character, 1, sizeof(cBOX->class_character));
        }
    }
}

void CNewUIMuHelper::RegisterCheckBox(int Identifier, CheckBoxTap button)
{
    auto it = m_CheckBoxList.find(Identifier);
    if (it != m_CheckBoxList.end())
    {
        SafeDelete(it->second.box);
        it->second = button;
    }
    else
    {
        m_CheckBoxList.emplace(Identifier, button);
    }
}

void CNewUIMuHelper::InsertCheckBox(int imgindex, int x, int y, int sx, int sy, bool overflg,
                                    const wchar_t* const* btnameSlot, int Identifier, int iNumTab)
{
    CheckBoxTap cBOX;
    const auto r = cBOX.bounds = {x, y, sx, sy};

    auto* cbox = new CNewUICheckBox;

    cbox->CheckBoxImgState(imgindex);
    UI::HelperLayout::PlaceCheck(*cbox, r);

    if (btnameSlot != nullptr)
        cbox->ChangeText(btnameSlot);
    cbox->RegisterBoxState(overflg);

    cBOX.box     = cbox;
    cBOX.iNumTab = iNumTab;
    memset(cBOX.class_character, 0, sizeof(cBOX.class_character));

    RegisterCheckBox(Identifier, cBOX);
}

void CNewUIMuHelper::RenderBoxList()
{
    UI::HelperLayout::VisitVisible(m_CheckBoxList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [](int, auto& entry) {
            if (entry.box)
                entry.box->Render();
            return false;
        });
}

int CNewUIMuHelper::UpdateMouseBoxList()
{
    const int job = gCharacterManager.GetBaseClass(Hero->Class);
    return UI::HelperLayout::VisitVisible(m_CheckBoxList, m_iCurrentOpenTab, job,
        [](int, auto& entry) { return entry.box && entry.box->UpdateMouseEvent(); });
}

//===============================================================================================================
//===============================================================================================================

void CNewUIMuHelper::RenderIconList()
{
    UI::HelperLayout::VisitVisible(m_IconList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [this](int id, const auto& entry) {
            const auto r = entry.bounds;
            RenderImage(entry.s_ImgIndex, r.x, r.y, r.width, r.height);
            if (id >= 0 && id < MAX_SKILLS_SLOT && m_aiSelectedSkills[id] >= 0 && m_aiSelectedSkills[id] < MAX_SKILLS)
                RenderSkillIcon(m_aiSelectedSkills[id], r.x + 6, r.y + 6, 20, 28);
            return false;
        });
}

int CNewUIMuHelper::UpdateMouseIconList()
{
    return UI::HelperLayout::VisitVisible(m_IconList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [](int, const auto& entry) {
            const auto r = entry.bounds;
            return CheckMouseIn(r.x, r.y, r.width, r.height);
        });
}

void CNewUIMuHelper::RegisterIconCharacter(BYTE class_character, int Identifier)
{
    auto li = m_IconList.find(Identifier);

    if (li != m_IconList.end())
    {
        cTexture* cImage = &li->second;

        if (class_character >= 0 && class_character < MAX_CLASS)
        {
            cImage->class_character[class_character] = TRUE;
        }
        else
        {
            memset(cImage->class_character, 1, sizeof(cImage->class_character));
        }
    }
}

void CNewUIMuHelper::RegisterIcon(int Identifier, cTexture button)
{
    m_IconList.insert(std::pair<int, cTexture>(Identifier, button));
}

void CNewUIMuHelper::InsertIcon(int imgindex, int x, int y, int sx, int sy, int Identifier, int iNumTab)
{
    cTexture cImage;

    cImage.s_ImgIndex = imgindex;
    cImage.bounds = {x, y, sx, sy};
    cImage.iNumTab    = iNumTab;

    memset(cImage.class_character, 0, sizeof(cImage.class_character));

    RegisterIcon(Identifier, cImage);
}

//===============================================================================================================
//===============================================================================================================

void CNewUIMuHelper::RenderTextList()
{
    UI::HelperLayout::VisitVisible(m_TextNameList, m_iCurrentOpenTab, gCharacterManager.GetBaseClass(Hero->Class),
        [](int, const auto& entry) {
            g_pRenderText->RenderText(entry.m_Pos.x, entry.m_Pos.y, entry.m_Name.c_str());
            return false;
        });
}

void CNewUIMuHelper::RegisterTextCharacter(BYTE class_character, int Identifier)
{
    auto li = m_TextNameList.find(Identifier);

    if (li != m_TextNameList.end())
    {
        cTextName* cImage = &li->second;

        if (class_character >= 0 && class_character < MAX_CLASS)
        {
            cImage->class_character[class_character] = TRUE;
        }
        else
        {
            memset(cImage->class_character, 1, sizeof(cImage->class_character));
        }
    }
}

void CNewUIMuHelper::RegisterText(int Identifier, cTextName button)
{
    m_TextNameList.insert(std::pair<int, cTextName>(Identifier, button));
}

void CNewUIMuHelper::InsertText(int x, int y, std::wstring Name, int Identifier, int iNumTab)
{
    cTextName cText;

    cText.m_Pos.x = x;
    cText.m_Pos.y = y;
    cText.m_Name  = Name;
    cText.iNumTab = iNumTab;

    memset(cText.class_character, 0, sizeof(cText.class_character));
    RegisterText(Identifier, cText);
}

void CNewUIMuHelper::AssignSkill(int iSkill)
{
    if (m_iSelectedSkillSlot >= 0 && m_iSelectedSkillSlot < MAX_SKILLS_SLOT)
    {
        if (!IsSkillAssigned(iSkill))
        {
            m_aiSelectedSkills[m_iSelectedSkillSlot] = iSkill;
            ApplyConfigFromSkillSlot(m_iSelectedSkillSlot, iSkill);

            g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Assign m_aiSelectedSkills[%d] = %d", m_iSelectedSkillSlot,
                                  iSkill);
        }
        else
        {
            int iPrevIndex = GetSkillIndex(iSkill);
            if (iPrevIndex >= 0 && iPrevIndex < MAX_SKILLS_SLOT)
            {
                m_aiSelectedSkills[iPrevIndex] = -1;
                ApplyConfigFromSkillSlot(iPrevIndex, 0);
            }
            m_aiSelectedSkills[m_iSelectedSkillSlot] = iSkill;
            ApplyConfigFromSkillSlot(m_iSelectedSkillSlot, iSkill);

            if (GetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO))
            {
                SetCheckBoxCtrlState(m_CheckBoxList, CHECKBOX_ID_COMBO, false);
                _TempConfig.bUseCombo = false;
            }
        }
    }
}

bool CNewUIMuHelper::IsSkillAssigned(int iSkill)
{
    return std::find(m_aiSelectedSkills.begin(), m_aiSelectedSkills.end(), iSkill) != m_aiSelectedSkills.end();
}

int CNewUIMuHelper::GetSkillIndex(int iSkill)
{
    auto it = std::find(m_aiSelectedSkills.begin(), m_aiSelectedSkills.end(), iSkill);

    if (it != m_aiSelectedSkills.end())
    {
        return std::distance(m_aiSelectedSkills.begin(), it);
    }

    return -1;
}

namespace
{
struct AtlasCell { unsigned sheet; int col, row; };
AtlasCell SkillCell(int skill, int useType, int icon)
{
    if (skill >= AT_PET_COMMAND_DEFAULT && skill <= AT_PET_COMMAND_END)
        return {0, ((skill - AT_PET_COMMAND_DEFAULT) % 8), ((skill - AT_PET_COMMAND_DEFAULT) / 8)};
    if (skill == AT_SKILL_PLASMA_STORM_FENRIR)
        return {0, 4, 0};
    if ((skill >= AT_SKILL_ALICE_DRAINLIFE && skill <= AT_SKILL_ALICE_THORNS))
        return {2, ((skill - AT_SKILL_ALICE_DRAINLIFE) % 8), 3};
    if (skill >= AT_SKILL_ALICE_SLEEP && skill <= AT_SKILL_ALICE_BLIND)
        return {2, ((skill - AT_SKILL_ALICE_SLEEP + 4) % 8), 3};
    if (skill == AT_SKILL_ALICE_BERSERKER || skill == AT_SKILL_ALICE_BERSERKER_STR)
        return {2, 10, 3};
    if (skill >= AT_SKILL_ALICE_WEAKNESS && skill <= AT_SKILL_ALICE_ENERVATION)
        return {2, (skill - AT_SKILL_ALICE_WEAKNESS + 8), 3};
    if (skill >= AT_SKILL_SUMMON_EXPLOSION && skill <= AT_SKILL_SUMMON_REQUIEM)
        return {2, ((skill - AT_SKILL_SUMMON_EXPLOSION + 6) % 8), 3};
    if (skill == AT_SKILL_SUMMON_POLLUTION)
        return {2, 11, 3};
    if (skill == AT_SKILL_STRIKE_OF_DESTRUCTION)
        return {2, 7, 2};
    if (skill == AT_SKILL_CHAOTIC_DISEIER)
        return {2, 3, 8};
    if (skill == AT_SKILL_RECOVER)
        return {2, 9, 2};
    if (skill == AT_SKILL_MULTI_SHOT)
        return {2, 0, 8};
    if (skill == AT_SKILL_FLAME_STRIKE)
        return {2, 1, 8};
    if (skill == AT_SKILL_GIGANTIC_STORM)
        return {2, 2, 8};
    if (skill == AT_SKILL_LIGHTNING_SHOCK)
        return {2, 2, 3};
    if (skill == AT_SKILL_LIGHTNING_SHOCK_STR)
        return {2, 6, 8};
    if (skill == AT_SKILL_EXPANSION_OF_WIZARDRY)
        return {2, 8, 2};
    if (useType == 4)
        return {2, (icon % 12), ((icon / 12) + 4)};
    if (skill >= AT_SKILL_KILLING_BLOW)
        return {3, ((skill - AT_SKILL_KILLING_BLOW) % 12), ((skill - AT_SKILL_KILLING_BLOW) / 12)};
    if (skill >= AT_SKILL_SPIRAL_SLASH)
        return {2, ((skill - AT_SKILL_SPIRAL_SLASH) % 8), ((skill - AT_SKILL_SPIRAL_SLASH) / 8)};
    return {1, (skill - 1) % 8, (skill - 1) / 8};
}
}

void UI::HelperLayout::RenderSkillAtlas(int skill, float x, float y, float width, float height,
                                       const std::array<int, 4>& sheets)
{
    if (skill <= 0 || skill >= MAX_SKILLS)
        return;
    const int icon = SkillAttribute[skill].Magic_Icon;
    if (skill >= AT_SKILL_MASTER_BEGIN)
    {
        SEASON3B::RenderImage(BITMAP_INTERFACE_MASTER_BEGIN + 2, x, y, width, height, (20.f / 512.f) * (icon % 25),
                              (28.f / 512.f) * (icon / 25), 20.f / 512.f, 28.f / 512.f);
        return;
    }
    const auto cell = SkillCell(skill, SkillAttribute[skill].SkillUseType, icon);
    if (sheets[cell.sheet] != 0)
        RenderBitmap(sheets[cell.sheet], x, y, width, height, cell.col * width / 256.f, cell.row * height / 256.f,
                     width / 256.f, height / 256.f);
}
void CNewUIMuHelper::RenderSkillIcon(int skill, float x, float y, float width, float height)
{
    UI::HelperLayout::RenderSkillAtlas(skill, x, y, width, height,
                                       {IMAGE_COMMAND, IMAGE_SKILL1, IMAGE_SKILL2, IMAGE_SKILL3});
}
