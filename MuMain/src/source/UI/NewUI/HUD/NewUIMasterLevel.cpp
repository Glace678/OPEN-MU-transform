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

SEASON3B::CNewUIMasterLevel::CNewUIMasterLevel()
{
    m_pNewUIMng              = nullptr;
    this->PosX               = 0;
    this->PosY               = 0;
    this->width              = 0;
    this->height             = 0;
    this->ConsumePoint       = 0;
    this->CurSkillID         = 0;
    this->classCode          = MASTER_SKILL_TREE_CLASS_NONE;
    this->CategoryTextIndex  = 0;
    this->ClassNameTextIndex = 0;
    this->categoryPos[0]     = {11, 55};
    this->categoryPos[1]     = {221, 55};
    this->categoryPos[2]     = {431, 55};
    for (int i = 0; i < MAX_MASTER_SKILL_CATEGORY; i++)
    {
        this->ButtonX[i] = 0;
        this->ButtonY[i] = 0;
    }
    this->InitMasterSkillPoint();
    this->ClearSkillTreeData();
    this->ClearSkillTooltipData();
}

SEASON3B::CNewUIMasterLevel::~CNewUIMasterLevel()
{
    this->Release();
}

BYTE SEASON3B::CNewUIMasterLevel::GetConsumePoint() const
{
    return this->ConsumePoint;
}

int SEASON3B::CNewUIMasterLevel::GetCurSkillID() const
{
    return this->CurSkillID;
}

bool SEASON3B::CNewUIMasterLevel::Create(CNewUIManager* pNewUIMng)
{
    if (nullptr == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_MASTER_LEVEL, this);

    this->SetPos();

    this->LoadImages();

    this->m_CloseBT.ChangeButtonImgState(true, IMAGE_MASTER_INTERFACE + 5, false, false, false);

    this->m_CloseBT.ChangeButtonInfo(611, 9, 13, 14);

    this->m_CloseBT.ChangeToolTipText(&I18N::Game::Close388);

    for (int i = 0; i < MAX_MASTER_SKILL_CATEGORY; i++)
    {
        this->ButtonX[i] = 0;

        this->ButtonY[i] = 0;
    }

    return true;
}

void SEASON3B::CNewUIMasterLevel::Release()
{
    this->ClearSkillTreeData();
    this->ClearSkillTooltipData();
    if (m_pNewUIMng)
    {
        this->UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = nullptr;
    }
}

void SEASON3B::CNewUIMasterLevel::SetPos()
{
    this->PosX   = 0;
    this->PosY   = 0;
    this->width  = REFERENCE_WIDTH;
    this->height = 428;
}

void SEASON3B::CNewUIMasterLevel::InitMasterSkillPoint()
{
    for (int i = 0; i < 3; i++)
    {
        this->CategoryPoint[i] = 0;
        for (int k = 0; k < 10; k++)
        {
            this->skillPoint[i][k] = 0;
        }
    }
}

void SEASON3B::CNewUIMasterLevel::SetMasterType(CLASS_TYPE Class)
{
    switch (Class)
    {
        case CLASS_GRANDMASTER:
            this->classCode = MASTER_SKILL_TREE_CLASS_GRANDMASTER;
            break;
        case CLASS_BLADEMASTER:
            this->classCode = MASTER_SKILL_TREE_CLASS_BLADEMASTER;
            break;
        case CLASS_HIGHELF:
            this->classCode = MASTER_SKILL_TREE_CLASS_HIGHELF;
            break;
        case CLASS_DUELMASTER:
            this->classCode = MASTER_SKILL_TREE_CLASS_DUELMASTER;
            break;
        case CLASS_LORDEMPEROR:
            this->classCode = MASTER_SKILL_TREE_CLASS_LORDEMPEROR;
            break;
        case CLASS_DIMENSIONMASTER:
            this->classCode = MASTER_SKILL_TREE_CLASS_DIMENSIONMASTER;
            break;
        case CLASS_TEMPLENIGHT:
            this->classCode = MASTER_SKILL_TREE_CLASS_TEMPLEKNIGHT;
            break;
        default:
            break;
    }

    this->SetMasterSkillTreeData();

    this->SetMasterSkillToolTipData();

    switch (Class)
    {
        case CLASS_WIZARD:
        case CLASS_SOULMASTER:
        case CLASS_GRANDMASTER:
            this->CategoryTextIndex  = 1751;
            this->ClassNameTextIndex = 1669;
            break;
        case CLASS_KNIGHT:
        case CLASS_BLADEKNIGHT:
        case CLASS_BLADEMASTER:
            this->CategoryTextIndex  = 1755;
            this->ClassNameTextIndex = 1668;
            break;
        case CLASS_ELF:
        case CLASS_MUSEELF:
        case CLASS_HIGHELF:
            this->CategoryTextIndex  = 1759;
            this->ClassNameTextIndex = 1670;
            break;
        case CLASS_DARK:
        case CLASS_DUELMASTER:
            this->CategoryTextIndex  = 1763;
            this->ClassNameTextIndex = 1671;
            break;
        case CLASS_DARK_LORD:
        case CLASS_LORDEMPEROR:
            this->CategoryTextIndex  = 1767;
            this->ClassNameTextIndex = 1672;
            break;
        case CLASS_SUMMONER:
        case CLASS_BLOODYSUMMONER:
        case CLASS_DIMENSIONMASTER:
            this->CategoryTextIndex  = 3136;
            this->ClassNameTextIndex = 1689;
            break;
        case CLASS_RAGEFIGHTER:
        case CLASS_TEMPLENIGHT:
            this->CategoryTextIndex  = 3330;
            this->ClassNameTextIndex = 3151;
            break;
        default:
            return;
    }
}

bool SEASON3B::CNewUIMasterLevel::SetMasterSkillTreeInfo(int index, BYTE skillLevel, float value, float nextvalue)
{
    const auto it = this->map_masterData.find(index);

    if (it == this->map_masterData.end())
    {
        return false;
    }

    if (it->second.Group >= MAX_MASTER_SKILL_CATEGORY || it->second.Skill < 0 || it->second.Skill >= MAX_SKILLS)
    {
        return false;
    }

    const CSkillTreeInfo skillInfo                        = {skillLevel, value, nextvalue};
    CharacterAttribute->MasterSkillInfo[it->second.Skill] = skillInfo;

    this->CategoryPoint[it->second.Group] += skillLevel;

    return true;
}

int SEASON3B::CNewUIMasterLevel::SetDivideString(const wchar_t* text, int isItemTollTip, int TextNum, int iTextColor,
                                                 int iTextBold, bool isPercent)
{
    if (text == nullptr || TextNum < 0 || TextNum >= 30)
    {
        return TextNum;
    }

    wchar_t alpszDst[10][256] = {};

    int nLine = 0;

    if (isItemTollTip == 0)
    {
        nLine = DivideStringByPixel(&alpszDst[0][0], 10, 256, text, 150, true, 35);
    }
    else if (isItemTollTip == 1)
    {
        nLine = DivideStringByPixel(&alpszDst[0][0], 10, 256, text, 200, true, 35);
    }

    (void)isPercent;
    for (int i = 0; i < nLine && TextNum < 30; i++)
    {
        TextListColor[TextNum] = iTextColor;
        TextBold[TextNum]      = iTextBold;
        wcsncpy_s(TextList[TextNum], 100, alpszDst[i], _TRUNCATE);
        TextNum++;
    }

    return TextNum;
}

bool SEASON3B::CNewUIMasterLevel::Render()
{
    EnableAlphaTest();
    glColor4f(1.0, 1.0, 1.0, 1.0);
    RenderImage(IMAGE_MASTER_INTERFACE, this->PosX, this->PosY, Bitmaps[IMAGE_MASTER_INTERFACE].Width,
                Bitmaps[IMAGE_MASTER_INTERFACE].Height);
    RenderImage(IMAGE_MASTER_INTERFACE + 1, this->PosX + Bitmaps[IMAGE_MASTER_INTERFACE].Width, this->PosY,
                Bitmaps[IMAGE_MASTER_INTERFACE + 1].Width, Bitmaps[IMAGE_MASTER_INTERFACE + 1].Height);
    this->RenderIcon();
    this->m_CloseBT.Render();
    DisableAlphaBlend();
    this->RenderText();

    return true;
}

bool SEASON3B::CNewUIMasterLevel::Update()
{
    return true;
}

bool SEASON3B::CNewUIMasterLevel::UpdateMouseEvent()
{
    if (this->m_CloseBT.UpdateMouseEvent() == true)
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_MASTER_LEVEL);

        return true;
    }

    bool result = true;

    if (SEASON3B::IsPress(VK_LBUTTON) == true)
    {
        result = this->CheckMouse(MouseX, MouseY);

        if (result == false)
        {
            PlayBuffer(SOUND_CLICK01);
        }
    }

    for (int i = 0; i < MAX_MASTER_SKILL_CATEGORY; i++)
    {
        if (this->ButtonX[i] == 1 && SEASON3B::IsPress(VK_LBUTTON) == true)
        {
            this->ButtonX[i] = 0;

            return true;
        }
    }

    this->CheckBtn();

    if (SEASON3B::CheckMouseIn(this->PosX, this->PosY, this->width, this->height) == true)
    {
        return false;
    }

    return result;
}

bool SEASON3B::CNewUIMasterLevel::UpdateKeyEvent()
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MASTER_LEVEL) == false ||
        SEASON3B::IsPress(VK_ESCAPE) == false && SEASON3B::IsPress('A') == false)
    {
        return true;
    }

    g_pNewUISystem->Hide(SEASON3B::INTERFACE_MASTER_LEVEL);

    PlayBuffer(SOUND_CLICK01);

    return false;
}

float SEASON3B::CNewUIMasterLevel::GetLayerDepth()
{
    return 10.1000004;
}

void SEASON3B::CNewUIMasterLevel::LoadImages()
{
    LoadBitmap(L"Interface\\new_Master_back01.jpg", IMAGE_MASTER_INTERFACE, GL_LINEAR, GL_REPEAT, true, false);
    LoadBitmap(L"Interface\\new_Master_back02.jpg", IMAGE_MASTER_INTERFACE + 1, GL_LINEAR, GL_REPEAT, true, false);
    LoadBitmap(L"Interface\\new_Master_Icon.jpg", IMAGE_MASTER_INTERFACE + 2, GL_LINEAR, GL_CLAMP, true, false);
    LoadBitmap(L"Interface\\new_Master_Non_Icon.jpg", IMAGE_MASTER_INTERFACE + 3, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_box.tga", IMAGE_MASTER_INTERFACE + 4, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_exit.jpg", IMAGE_MASTER_INTERFACE + 5, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow01.tga", IMAGE_MASTER_INTERFACE + 6, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow02.tga", IMAGE_MASTER_INTERFACE + 7, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow03.tga", IMAGE_MASTER_INTERFACE + 8, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow04.tga", IMAGE_MASTER_INTERFACE + 9, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow05.tga", IMAGE_MASTER_INTERFACE + 10, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow06.tga", IMAGE_MASTER_INTERFACE + 11, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow07.tga", IMAGE_MASTER_INTERFACE + 12, GL_LINEAR);
    LoadBitmap(L"Interface\\new_Master_arrow08.tga", IMAGE_MASTER_INTERFACE + 13, GL_LINEAR);
}

void SEASON3B::CNewUIMasterLevel::UnloadImages()
{
    for (int i = 0; i < 14; i++)
    {
        DeleteBitmap(i + IMAGE_MASTER_INTERFACE, false);
    }
}

bool SEASON3B::CNewUIMasterLevel::CheckMouse(int posx, int posy)
{
    constexpr POINT position[3] = {{185, 65}, {385, 65}, {585, 65}};

    for (int i = 0; i < MAX_MASTER_SKILL_CATEGORY; i++)
    {
        if (SEASON3B::CheckMouseIn(position[i].x + this->PosX, this->ButtonY[i] + position[i].y + this->PosY, 15, 30) ==
                true &&
            this->ButtonX[i] == 0)
        {
            this->ButtonY[i] = 1;

            return false;
        }
    }

    return true;
}

bool SEASON3B::CNewUIMasterLevel::CheckBtn()
{
    constexpr int posX = 220;

    for (int i = 0; i < MAX_MASTER_SKILL_CATEGORY; i++)
    {
        if (this->ButtonX[i] == 1 && SEASON3B::IsRelease(VK_LBUTTON))
        {
            this->ButtonX[i] = 0;
            return false;
        }

        if (this->ButtonX[i] == 1)
        {
            this->ButtonY[i] = MouseY - 65;

            if (this->ButtonY[i] > posX)
            {
                this->ButtonY[i] = posX;
            }
            else if (this->ButtonY[i] <= 0)
            {
                this->ButtonY[i] = 0;
            }
        }
    }

    for (auto it = this->map_masterData.begin(); it != this->map_masterData.end(); it++)
    {
        auto selectedSkill = it->second;

        switch (selectedSkill.Group)
        {
            case 0:
            case 1:
            case 2:
                this->CheckAttributeArea(selectedSkill);
                break;
        }
    }

    return true;
}

bool SEASON3B::CNewUIMasterLevel::CheckAttributeArea(const _MASTER_SKILLTREE_DATA& skillData)
{
    if (skillData.Group < 0 || skillData.Group >= MAX_MASTER_SKILL_CATEGORY || skillData.Skill < 0 ||
        skillData.Skill >= MAX_SKILLS)
    {
        return false;
    }

    const auto lpskill = &SkillAttribute[skillData.Skill];

    if (lpskill == nullptr)
    {
        return false;
    }

    const int tindex = (skillData.Index - 1) % 4;

    const int posX = (int)((double)this->categoryPos[skillData.Group].x + tindex * 49.0);

    const int posY = (int)((double)this->categoryPos[skillData.Group].y + (lpskill->SkillRank - 1) * 41.0);

    if (!SEASON3B::IsPress(VK_LBUTTON) || SEASON3B::CheckMouseIn(posX + 8, posY + 5, 20, 28) == false)
    {
        return true;
    }

    const auto skillPoint = CharacterAttribute->MasterSkillInfo[skillData.Skill].GetSkillLevel();

    PlayBuffer(SOUND_CLICK01);

    if (!this->CheckSkillPoint(Master_Level_Data.nMLevelUpMPoint, skillData, skillPoint))
    {
        return true;
    }

    if (!g_csItemOption.IsNonWeaponSkillOrIsSkillEquipped(skillData.Skill))
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouNeedToWearTheRequiredEquipmentToLevelUpThisSkill);
        return true;
    }

    if (!this->CheckParentSkill(skillData) || !this->CheckRankPoint(skillData.Group, lpskill->SkillRank, skillPoint) ||
        !this->CheckBeforeSkill(skillData.Skill, skillPoint))
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouMustMeetAllSkillRequirements);

        return true;
    }

    this->ConsumePoint = skillData.RequiredPoints;

    this->CurSkillID = skillData.Skill;

    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CMaster_Level_Interface));

    MouseLButton = false;

    MouseLButtonPop = false;

    MouseLButtonPush = false;

    return true;
}

bool SEASON3B::CNewUIMasterLevel::CheckSkillPoint(WORD mLevelUpPoint, const _MASTER_SKILLTREE_DATA& skillData,
                                                  BYTE skillLevel)
{

    if (skillLevel >= skillData.MaxLevel)
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouCanTRaiseAnyMoreLevels);
        return false;
    }

    if (mLevelUpPoint >= skillData.RequiredPoints)
    {
        return true;
    }

    wchar_t Buffer[358] = {};

    swprintf_s(Buffer, L"%ls", I18N::Game::YouCanTRaiseAnyMoreLevels);

    SEASON3B::CreateOkMessageBox(Buffer);

    return false;
}

bool SEASON3B::CNewUIMasterLevel::CheckParentSkill(const _MASTER_SKILLTREE_DATA& masterSkill)
{
    for (int i = 0; i < MAX_MASTER_SKILL_REQUIRES; i++)
    {
        const auto requiredSkill = masterSkill.RequireSkill[i];
        if (requiredSkill == AT_SKILL_UNDEFINED)
        {
            return true;
        }

        if (requiredSkill < AT_SKILL_MASTER_BEGIN || requiredSkill > AT_SKILL_MASTER_END ||
            requiredSkill >= MAX_SKILLS)
        {
            return true;
        }

        const auto reqSkillLevel = CharacterAttribute->MasterSkillInfo[requiredSkill].GetSkillLevel();
        if (reqSkillLevel < MASTER_SKILL_LEVEL_REQ_FOR_NEXT_RANK)
        {
            return false;
        }
    }

    return true;
}

bool SEASON3B::CNewUIMasterLevel::CheckRankPoint(BYTE group, BYTE rank, BYTE skillLevel)
{
    if (group >= MAX_MASTER_SKILL_CATEGORY || rank < 1 || rank > MAX_MASTER_TREE_RANK)
    {
        return false;
    }

    if (this->skillPoint[group][rank - 1] < skillLevel)
    {
        this->skillPoint[group][rank - 1] = skillLevel;
    }

    if (rank == 1)
    {
        return true;
    }

    return this->skillPoint[group][rank - 2] >= 10;
}

bool SEASON3B::CNewUIMasterLevel::CheckBeforeSkill(ActionSkillType skill, BYTE skillLevel)
{
    if (skillLevel != 0)
    {
        return true;
    }

    if (skill < 0 || skill >= MAX_SKILLS)
    {
        return false;
    }

    const auto Index = SkillAttribute[skill].SkillBrand;

    if (Index == 0)
    {
        return true;
    }

    if (Index < 0 || Index >= MAX_SKILLS)
    {
        return false;
    }

    const SKILL_ATTRIBUTE* lpSkill = &SkillAttribute[Index];

    if (lpSkill == nullptr)
    {
        return false;
    }

    if (lpSkill->SkillUseType == 4)
    {
        return true;
    }

    for (int i = 0; i < MAX_MAGIC; i++)
    {
        if (static_cast<int>(CharacterAttribute->Skill[i]) == static_cast<int>(Index))
        {
            return true;
        }
    }

    return false;
}

void SEASON3B::CNewUIMasterLevel::SkillUpgrade(int index, BYTE skillLevel, float value, float nextValue)
{
    const auto it = this->map_masterData.find(index);
    if (it == this->map_masterData.end())
    {
        return;
    }

    const auto realSkill = it->second.Skill;
    if (it->second.Group >= MAX_MASTER_SKILL_CATEGORY || realSkill < 0 || realSkill >= MAX_SKILLS)
    {
        return;
    }
    const int  oldLevel  = CharacterAttribute->MasterSkillInfo[realSkill].GetSkillLevel();

    const CSkillTreeInfo skillTreeInfo             = {skillLevel, value, nextValue};
    CharacterAttribute->MasterSkillInfo[realSkill] = skillTreeInfo;

    // And update the category points
    const int addedPoints = skillLevel - oldLevel;
    this->CategoryPoint[it->second.Group] += addedPoints;
}

void SEASON3B::CNewUIMasterLevel::ClearSkillTreeData()
{
    if (!this->map_masterData.empty())
        this->map_masterData.clear();
}

void SEASON3B::CNewUIMasterLevel::ClearSkillTooltipData()
{
    if (!map_masterSkillToolTip.empty())
        this->map_masterSkillToolTip.clear();
}
