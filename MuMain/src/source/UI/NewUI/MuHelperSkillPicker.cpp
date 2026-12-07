// Purpose: Mu Helper Skill Picker behavior and layout.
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

CNewUIMuHelperSkillList::CNewUIMuHelperSkillList()
{
    m_pNewUIMng             = NULL;
    m_pNewUI3DRenderMng     = NULL;
    m_bFilterByAttackSkills = false;
    m_bFilterByBuffSkills   = false;
    Reset();
}

CNewUIMuHelperSkillList::~CNewUIMuHelperSkillList()
{
    Release();
}

bool CNewUIMuHelperSkillList::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(INTERFACE_MUHELPER_SKILL_LIST, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;

    LoadImages();

    Show(false);

    return true;
}

void CNewUIMuHelperSkillList::Release()
{
    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);
        m_pNewUI3DRenderMng = NULL;
    }

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void CNewUIMuHelperSkillList::Reset()
{
    m_bRenderSkillInfo     = false;
    m_iRenderSkillInfoType = 0;
    m_iRenderSkillInfoPosX = 0;
    m_iRenderSkillInfoPosY = 0;

    m_EventState = EVENT_NONE;
}

void CNewUIMuHelperSkillList::LoadImages()
{
    LoadBitmap(L"Interface\\newui_skill.jpg", IMAGE_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill2.jpg", IMAGE_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_command.jpg", IMAGE_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox.jpg", IMAGE_SKILLBOX, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skillbox2.jpg", IMAGE_SKILLBOX_USE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill.jpg", IMAGE_NON_SKILL1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill2.jpg", IMAGE_NON_SKILL2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_command.jpg", IMAGE_NON_COMMAND, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_skill3.jpg", IMAGE_SKILL3, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_non_skill3.jpg", IMAGE_NON_SKILL3, GL_LINEAR);
}

void CNewUIMuHelperSkillList::UnloadImages()
{
    DeleteBitmap(IMAGE_SKILL1);
    DeleteBitmap(IMAGE_SKILL2);
    DeleteBitmap(IMAGE_COMMAND);
    DeleteBitmap(IMAGE_SKILLBOX);
    DeleteBitmap(IMAGE_SKILLBOX_USE);
    DeleteBitmap(IMAGE_NON_SKILL1);
    DeleteBitmap(IMAGE_NON_SKILL2);
    DeleteBitmap(IMAGE_NON_COMMAND);
    DeleteBitmap(IMAGE_SKILL3);
    DeleteBitmap(IMAGE_NON_SKILL3);
}

bool CNewUIMuHelperSkillList::UpdateMouseEvent()
{
    RegisterFocusNodes();

    if (IsRelease(VK_LBUTTON))
    {
        int skillId = UpdateMouseSkillList();
        if (skillId != -1)
        {
            g_ConsoleDebug->Write(MCD_NORMAL, L"[MU Helper] Clicked skill [%d]", skillId);
            g_pNewUIMuHelper->AssignSkill(skillId);
            Show(false);
            return false;
        }

        return true;
    }

    return false;
}

bool CNewUIMuHelperSkillList::UpdateKeyEvent()
{
    if (IsVisible())
    {
        if (IsPress(VK_ESCAPE) == true)
        {
            g_pNewUISystem->Hide(INTERFACE_MUHELPER_SKILL_LIST);
            SetFocus(g_hWnd);
            CUITextInputBox::ReleaseFocus();
            //PlayBuffer(SOUND_CLICK01);

            return false;
        }
    }
    return true;
}

void CNewUIMuHelperSkillList::PrepareSkillsToRender()
{
    m_aiSkillsToRender.clear();
    m_skillIconMap.clear();

    if (!CharacterAttribute)
        return;

    if (CharacterAttribute->SkillNumber == 0)
        return;
    for (int i = 0; i < MAX_MAGIC; ++i)
    {
        const int type = CharacterAttribute->Skill[i];
        if (type <= 0 || type >= MAX_SKILLS || (type >= AT_SKILL_STUN && type <= AT_SKILL_REMOVAL_BUFF))
            continue;
        const auto mode = SkillAttribute[type].SkillUseType;
        if (mode == SKILL_USE_TYPE_MASTER || mode == SKILL_USE_TYPE_MASTERLEVEL)
            continue;
        if ((m_bFilterByAttackSkills && IsAttackSkill(type)) || (m_bFilterByBuffSkills && IsBuffSkill(type)))
            m_aiSkillsToRender.push_back(type);
    }
}

bool CNewUIMuHelperSkillList::Update()
{
    return true;
}

bool CNewUIMuHelperSkillList::Render()
{
    float scale       = 1.0f;  //
    float boxWidth    = 32.f * scale;
    float boxHeight   = 38.f * scale;
    float iconWidth   = 20.f * scale;
    float iconHeight  = 28.f * scale;
    float iconOffsetX = (boxWidth - iconWidth) / 2.f;
    float iconOffsetY = (boxHeight - iconHeight) / 2.f;

    // x position relative to the position of mu helper window
    float startX = (float)REFERENCE_WIDTH - 190.f - 32.f;
    // y position relative to the skill/buff selection in mu helper window
    float startY = m_bFilterByAttackSkills ? 171.f : 293.f;

    int itemsPerColumn = m_bFilterByAttackSkills ? 10 : 5;

    for (int i = 0; i < m_aiSkillsToRender.size(); i++)
    {
        int iSkillType = m_aiSkillsToRender[i];

        int col         = i / itemsPerColumn;
        int rowInColumn = i % itemsPerColumn;

        int  offset         = (rowInColumn + 1) / 2;
        bool skillCountEven = (rowInColumn % 2 == 0);

        float x = startX - col * boxWidth;  // left to right
        float y = skillCountEven            // bounce up and down from center
                      ? startY - offset * boxHeight
                      : startY + offset * boxHeight;

        RenderImage(IMAGE_SKILLBOX, x, y, boxWidth, boxHeight);
        RenderSkillIcon(iSkillType, x + iconOffsetX, y + iconOffsetY, iconWidth, iconHeight);

        m_skillIconMap.insert_or_assign(iSkillType,
                                        cSkillIcon{iSkillType,
                                                   {static_cast<LONG>(x), static_cast<LONG>(y)},
                                                   {static_cast<LONG>(boxWidth), static_cast<LONG>(boxHeight)}});
    }

    if (m_bRenderSkillInfo && m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);
        m_bRenderSkillInfo = false;
    }

    RenderFocusHighlight();

    return true;
}

void CNewUIMuHelperSkillList::RegisterFocusNodes()
{
    auto& navigator = Core::Input::FocusNavigator::Instance();
    for (const auto& pair : m_skillIconMap)
    {
        const cSkillIcon& icon = pair.second;
        // Every map entry is rendered by Render(); there is no separate
        // visibility flag on these icons.
        navigator.Register(this, static_cast<std::uint32_t>(icon.skillId), static_cast<float>(icon.location.x),
                           static_cast<float>(icon.location.y), static_cast<float>(icon.area.cx),
                           static_cast<float>(icon.area.cy));
    }
}

void CNewUIMuHelperSkillList::RenderFocusHighlight()
{
    const auto current = Core::Input::FocusNavigator::Instance().Current();
    if (!current.has_value() || current->owner != reinterpret_cast<std::uintptr_t>(this))
    {
        return;
    }

    auto it = m_skillIconMap.find(static_cast<int>(current->id));
    if (it == m_skillIconMap.end())
        return;

    const cSkillIcon& icon = it->second;
    DrawMuHelperFocusOutline(icon.location.x, icon.location.y, icon.area.cx, icon.area.cy,
                             MuHelperFocusPulse());
}

void CNewUIMuHelperSkillList::RenderSkillInfo()
{
    UI::Skills::Tooltip::Render(m_iRenderSkillInfoPosX + 15, m_iRenderSkillInfoPosY - 10, m_iRenderSkillInfoType);
}

float CNewUIMuHelperSkillList::GetLayerDepth()
{
    return 5.2f;
}

void CNewUIMuHelperSkillList::RenderSkillIcon(int iSkillType, float x, float y, float width, float height)
{
    UI::HelperLayout::RenderSkillAtlas(iSkillType, x, y, width, height,
                                       {IMAGE_COMMAND, IMAGE_SKILL1, IMAGE_SKILL2, IMAGE_SKILL3});
}

bool CNewUIMuHelperSkillList::IsAttackSkill(int iSkillType)
{
    if (IsBuffSkill(iSkillType))
    {
        return false;
    }

    if (IsDefenseSkill(iSkillType))
    {
        return false;
    }

    if (IsHealingSkill(iSkillType))
    {
        return false;
    }

    return true;
}

bool CNewUIMuHelperSkillList::IsBuffSkill(int iSkillType)
{
    // To-do: Complete list of buffs

    switch (iSkillType)
    {
        // BK buffs
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
            return true;
        // Elf buffs
        case AT_SKILL_INFINITY_ARROW:
        case AT_SKILL_INFINITY_ARROW_STR:
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
        case AT_SKILL_DEFENSE_MASTERY:
        case AT_SKILL_ATTACK:
        case AT_SKILL_ATTACK_STR:
        case AT_SKILL_ATTACK_MASTERY:
            return true;
        // Wiz buffs
        case AT_SKILL_SOUL_BARRIER:
        case AT_SKILL_SOUL_BARRIER_STR:
        case AT_SKILL_SOUL_BARRIER_PROFICIENCY:
        case AT_SKILL_EXPANSION_OF_WIZARDRY:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_STR:
        case AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY:
            return true;
        // DL buffs
        case AT_SKILL_ADD_CRITICAL:
        case AT_SKILL_ADD_CRITICAL_STR1:
        case AT_SKILL_ADD_CRITICAL_STR2:
        case AT_SKILL_ADD_CRITICAL_STR3:
            return true;
        // Summoner buffs
        case AT_SKILL_ALICE_BERSERKER:
        case AT_SKILL_ALICE_BERSERKER_STR:
        case AT_SKILL_ALICE_THORNS:
            return true;
            // RF Buffs
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
            return true;
    }

    return false;
}

bool CNewUIMuHelperSkillList::IsHealingSkill(int iSkillType)
{
    // To-do: Complete list of healing skills

    switch (iSkillType)
    {
        case AT_SKILL_HEALING:
        case AT_SKILL_HEALING_STR:
            return true;
        case AT_SKILL_ALICE_DRAINLIFE:
        case AT_SKILL_ALICE_DRAINLIFE_STR:
            return true;
    }

    return false;
}

bool CNewUIMuHelperSkillList::IsDefenseSkill(int iSkillType)
{
    switch (iSkillType)
    {
        case AT_SKILL_DEFENSE:
        case AT_SKILL_DEFENSE_STR:
            return true;
    }

    return false;
}

void CNewUIMuHelperSkillList::FilterByAttackSkills()
{
    m_bFilterByAttackSkills = true;
    m_bFilterByBuffSkills   = false;

    PrepareSkillsToRender();
}

void CNewUIMuHelperSkillList::FilterByBuffSkills()
{
    m_bFilterByBuffSkills   = true;
    m_bFilterByAttackSkills = false;

    PrepareSkillsToRender();
}

void CNewUIMuHelperSkillList::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pSkillList = (CNewUIMuHelperSkillList*)(pClass);
        pSkillList->RenderSkillInfo();
    }
}

int CNewUIMuHelperSkillList::UpdateMouseSkillList()
{
    auto li = m_skillIconMap.begin();

    for (; li != m_skillIconMap.end(); li++)
    {
        cSkillIcon* pIcon = &li->second;

        if (CheckMouseIn(pIcon->location.x, pIcon->location.y, pIcon->area.cx, pIcon->area.cy))
        {
            return li->first;
        }
    }

    return -1;
}
