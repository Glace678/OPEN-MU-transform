// NewUICharacterInfoWindow.cpp: implementation of the CNewUICharacterInfoWindow class.
//////////////////////////////////////////////////////////////////////

#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/Chat/Chat.h"
#include "UI/NewUI/Character/NewUICharacterInfoWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzCharacter.h"
#include "UI/Legacy/UIControls.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/SceneCore.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "UI/Legacy/UIManager.h"
#include "Network/Server/ServerListManager.h"
#include "I18N/All.h"

using namespace SEASON3B;

SEASON3B::CNewUICharacterInfoWindow::CNewUICharacterInfoWindow()
{
    m_pNewUIMng = NULL;
    m_Pos.x = m_Pos.y = 0;
}

SEASON3B::CNewUICharacterInfoWindow::~CNewUICharacterInfoWindow()
{
    Release();
}

bool SEASON3B::CNewUICharacterInfoWindow::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_CHARACTER, this);

    SetPos(x, y);

    LoadImages();

    SetButtonInfo();

    Show(false);

    return true;
}

void SEASON3B::CNewUICharacterInfoWindow::SetButtonInfo()
{
    wchar_t strText[256];

    m_BtnStat[STAT_STRENGTH].ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_STAT, false);

    m_BtnStat[STAT_DEXTERITY].ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_STAT, false);

    m_BtnStat[STAT_VITALITY].ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_STAT, false);

    m_BtnStat[STAT_ENERGY].ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_STAT, false);

    m_BtnStat[STAT_CHARISMA].ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_STAT, false);

    m_BtnExit.ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_EXIT, false);
    swprintf_s(strText, _countof(strText), I18N::Game::CloseS, L"C");
    m_BtnExit.ChangeToolTipText(strText, true);
    m_BtnQuest.ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_QUEST, false);
    swprintf_s(strText, _countof(strText), L"%ls(%ls)", I18N::Game::Quest, L"T");
    m_BtnQuest.ChangeToolTipText(strText, true);
    m_BtnPet.ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_PET, false);
    m_BtnPet.ChangeToolTipText(&I18N::Game::Pet, true);

    m_BtnMasterLevel.ChangeButtonImgState(true, IMAGE_CHAINFO_BTN_MASTERLEVEL, false);
    m_BtnMasterLevel.ChangeToolTipText(&I18N::Game::MasterSkillTreeA, true);
    PlacePanelButtons();
}

void SEASON3B::CNewUICharacterInfoWindow::Release()
{
    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUICharacterInfoWindow::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

UI::Layout::SidePanel CNewUICharacterInfoWindow::Panel() const
{
    return UI::Layout::SidePanel(m_Pos.x + CHAINFO_WINDOW_WIDTH);
}

void CNewUICharacterInfoWindow::PlacePanelButtons()
{
    const auto panel = Panel();
    using Layout = UI::CharacterInfo::CharacterPanelLayout;
    const Layout geometry{static_cast<int>(m_Pos.x), static_cast<int>(m_Pos.y),
                          UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y)};
    for (int i = 0; i < BTN_STAT_COUNT; ++i)
    {
        const auto bounds = geometry.Stat(i);
        auto& button = m_BtnStat[i];
        button.SetSourceSize(Layout::ArtButtonWidth, Layout::ButtonHeight);
        button.ChangeButtonInfo(bounds.x, bounds.y, bounds.width, bounds.height);
    }
    panel.Button(m_BtnExit, m_Pos.x + 13, m_Pos.y + 392, 36, 29);
    panel.Button(m_BtnQuest, m_Pos.x + 50, m_Pos.y + 392, 36, 29);
    panel.Button(m_BtnPet, m_Pos.x + 87, m_Pos.y + 392, 36, 29);
    panel.Button(m_BtnMasterLevel, m_Pos.x + 124, m_Pos.y + 392, 36, 29);
}

bool SEASON3B::CNewUICharacterInfoWindow::UpdateMouseEvent()
{
    PlacePanelButtons();
    if (BtnProcess() == true)
    {
        return false;
    }

    if (Panel().Hit(m_Pos.x, m_Pos.y, CHAINFO_WINDOW_WIDTH, CHAINFO_WINDOW_HEIGHT))
    {
        return false;
    }

    return true;
}

bool SEASON3B::CNewUICharacterInfoWindow::BtnProcess()
{
    // Top-right corner close "X" (shared frame). Hides + swallows the click.
    if (Panel().CloseCorner(*g_pNewUISystem, m_Pos.x, m_Pos.y, SEASON3B::INTERFACE_CHARACTER))
        return true;

    if (CharacterAttribute->LevelUpPoint > 0)
    {
        int iBaseClass = gCharacterManager.GetBaseClass(Hero->Class);
        int iCount     = 0;
        if (iBaseClass == CLASS_DARK_LORD)
        {
            iCount = 5;
        }
        else
        {
            iCount = 4;
        }
        for (int i = 0; i < iCount; ++i)
        {
            if (m_BtnStat[i].UpdateMouseEvent() == true)
            {
                SocketClient->ToGameServer()->SendIncreaseCharacterStatPoint(static_cast<CharacterStatAttribute>(i));
                PlayBuffer(SOUND_CLICK01);
                return true;
            }
        }
    }

    if (m_BtnExit.UpdateMouseEvent() == true)
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_CHARACTER);
        return true;
    }

    if (m_BtnQuest.UpdateMouseEvent() == true)
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_MYQUEST);
        return true;
    }

    if (m_BtnPet.UpdateMouseEvent() == true)
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_PET);
        return true;
    }

    if (m_BtnMasterLevel.UpdateMouseEvent() == true)
    {
        if (gCharacterManager.IsMasterLevel(Hero->Class) && Hero->Class != CLASS_TEMPLENIGHT)
            g_pNewUISystem->Toggle(SEASON3B::INTERFACE_MASTER_LEVEL);
        return true;
    }
    return false;
}

bool SEASON3B::CNewUICharacterInfoWindow::UpdateKeyEvent()
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER) == true)
    {
        if (SEASON3B::IsPress(VK_ESCAPE) == true)
        {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_CHARACTER);
            PlayBuffer(SOUND_CLICK01);

            return false;
        }
    }

    return true;
}

bool SEASON3B::CNewUICharacterInfoWindow::Update()
{
    return true;
}

void SEASON3B::CNewUICharacterInfoWindow::RenderFrame()
{
    Panel().Image(IMAGE_CHAINFO_BACK, m_Pos.x, m_Pos.y, 190.f, 429.f);
    Panel().Image(IMAGE_CHAINFO_TOP, m_Pos.x, m_Pos.y, 190.f, 64.f);
    Panel().Image(IMAGE_CHAINFO_LEFT, m_Pos.x, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_CHAINFO_RIGHT, m_Pos.x + 190 - 21, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_CHAINFO_BOTTOM, m_Pos.x, m_Pos.y + 429 - 45, 190.f, 45.f);

    glColor4f(0.0f, 0.0f, 0.0f, 0.3f);
    Panel().Color(m_Pos.x + 12, m_Pos.y + 48, 160, 66);
    EndRenderColor();
    Panel().Image(IMAGE_CHAINFO_TABLE_TOP_LEFT, m_Pos.x + 12, m_Pos.y + 48, 14, 14);
    Panel().Image(IMAGE_CHAINFO_TABLE_TOP_RIGHT, m_Pos.x + 12 + 165 - 14, m_Pos.y + 48, 14, 14);
    Panel().Image(IMAGE_CHAINFO_TABLE_BOTTOM_LEFT, m_Pos.x + 12, m_Pos.y + 119 - 14, 14, 14);
    Panel().Image(IMAGE_CHAINFO_TABLE_BOTTOM_RIGHT, m_Pos.x + 12 + 165 - 14, m_Pos.y + 119 - 14, 14, 14);

    for (int x = m_Pos.x + 12 + 14; x < m_Pos.x + 12 + 165 - 14; ++x)
    {
        Panel().Image(IMAGE_CHAINFO_TABLE_TOP_PIXEL, x, m_Pos.y + 48, 1, 14);
        Panel().Image(IMAGE_CHAINFO_TABLE_BOTTOM_PIXEL, x, m_Pos.y + 119 - 14, 1, 14);
    }

    for (int x = m_Pos.x + 14; x < m_Pos.x + 12 + 165 - 4; ++x)
    {
        Panel().Image(IMAGE_CHAINFO_TABLE_BOTTOM_PIXEL, x, m_Pos.y + 48 + 12, 1, 14);
    }

    for (int y = m_Pos.y + 48 + 14; y < m_Pos.y + 119 - 14; y++)
    {
        Panel().Image(IMAGE_CHAINFO_TABLE_LEFT_PIXEL, m_Pos.x + 12, y, 14, 1);
        Panel().Image(IMAGE_CHAINFO_TABLE_RIGHT_PIXEL, m_Pos.x + 12 + 165 - 14, y, 14, 1);
    }

    Panel().Image(IMAGE_CHAINFO_TEXTBOX, m_Pos.x + 11, m_Pos.y + HEIGHT_STRENGTH, 170.f, 21.f);
    Panel().Image(IMAGE_CHAINFO_TEXTBOX, m_Pos.x + 11, m_Pos.y + HEIGHT_DEXTERITY, 170.f, 21.f);
    Panel().Image(IMAGE_CHAINFO_TEXTBOX, m_Pos.x + 11, m_Pos.y + HEIGHT_VITALITY, 170.f, 21.f);
    Panel().Image(IMAGE_CHAINFO_TEXTBOX, m_Pos.x + 11, m_Pos.y + HEIGHT_ENERGY, 170.f, 21.f);
    if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK_LORD)
    {
        Panel().Image(IMAGE_CHAINFO_TEXTBOX, m_Pos.x + 11, m_Pos.y + HEIGHT_CHARISMA, 170.f, 21.f);
    }
}

bool SEASON3B::CNewUICharacterInfoWindow::Render()
{
    PlacePanelButtons();
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CNewUICharacterInfoWindow::RenderTexts()
{
    RenderSubjectTexts();
    RenderTableTexts();
    RenderAttribute();
}

void SEASON3B::CNewUICharacterInfoWindow::RenderSubjectTexts()
{
    wchar_t strID[256];
    mu_swprintf(strID, L"%ls", CharacterAttribute->Name);
    wchar_t strClassName[256];
    mu_swprintf(strClassName, L"(%ls)", gCharacterManager.GetCharacterClassText(CharacterAttribute->Class));

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(20, 20, 20, 20);
    UI::Chat::SetPlayerColor(Hero->PK);
    Panel().Text(m_Pos.x, m_Pos.y + 12, strID, 190, 0, RT3_SORT_CENTER);

    wchar_t strServerName[MAX_TEXT_LENGTH];

    const wchar_t* apszGlobalText[4] = {I18N::Game::SDServer, I18N::Game::SDNonPvPServer, I18N::Game::SDGoldPvPServer,
                                        I18N::Game::SDGoldServer};
    mu_swprintf(strServerName, apszGlobalText[g_ServerListManager->GetNonPVPInfo()],
                g_ServerListManager->GetSelectServerName(), g_ServerListManager->GetSelectServerIndex());

    // Alternate the shared row without drawing two translucent labels on top
    // of one another. Long localized server names must fit inside the header.
    constexpr float titleCycleRate = 0.001f;
    constexpr int   titleRowHeight = 12;
    const wchar_t*  title          = sinf(WorldTime * titleCycleRate) >= 0.f ? strServerName : strClassName;
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    Panel().Text(m_Pos.x, m_Pos.y + 27, title, 190, titleRowHeight, RT3_SORT_CENTER_FIT);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderButtons()
{
    int iBaseClass = gCharacterManager.GetBaseClass(Hero->Class);
    int iCount     = 0;
    if (iBaseClass == CLASS_DARK_LORD)
    {
        iCount = 5;
    }
    else
    {
        iCount = 4;
    }

    if (CharacterAttribute->LevelUpPoint > 0)
    {
        for (int i = 0; i < iCount; ++i)
        {
            m_BtnStat[i].Render();
        }
    }

    m_BtnExit.Render();
    m_BtnQuest.Render();
    m_BtnPet.Render();
    m_BtnMasterLevel.Render();
}

float SEASON3B::CNewUICharacterInfoWindow::GetLayerDepth()
{
    return 5.1f;
}

void SEASON3B::CNewUICharacterInfoWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_CHAINFO_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back04.tga", IMAGE_CHAINFO_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-L.tga", IMAGE_CHAINFO_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-R.tga", IMAGE_CHAINFO_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_CHAINFO_BOTTOM, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_item_table01(L).tga", IMAGE_CHAINFO_TABLE_TOP_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table01(R).tga", IMAGE_CHAINFO_TABLE_TOP_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table02(L).tga", IMAGE_CHAINFO_TABLE_BOTTOM_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table02(R).tga", IMAGE_CHAINFO_TABLE_BOTTOM_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table03(Up).tga", IMAGE_CHAINFO_TABLE_TOP_PIXEL, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table03(Dw).tga", IMAGE_CHAINFO_TABLE_BOTTOM_PIXEL, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table03(L).tga", IMAGE_CHAINFO_TABLE_LEFT_PIXEL, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_table03(R).tga", IMAGE_CHAINFO_TABLE_RIGHT_PIXEL, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_exit_00.tga", IMAGE_CHAINFO_BTN_EXIT, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_cha_textbox02.tga", IMAGE_CHAINFO_TEXTBOX, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_chainfo_btn_level.tga", IMAGE_CHAINFO_BTN_STAT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_chainfo_btn_quest.tga", IMAGE_CHAINFO_BTN_QUEST, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_chainfo_btn_pet.tga", IMAGE_CHAINFO_BTN_PET, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_chainfo_btn_master.tga", IMAGE_CHAINFO_BTN_MASTERLEVEL, GL_LINEAR);
}

void SEASON3B::CNewUICharacterInfoWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_CHAINFO_BTN_MASTERLEVEL);
    DeleteBitmap(IMAGE_CHAINFO_BTN_PET);
    DeleteBitmap(IMAGE_CHAINFO_BTN_QUEST);
    DeleteBitmap(IMAGE_CHAINFO_BTN_STAT);
    DeleteBitmap(IMAGE_CHAINFO_TEXTBOX);

    DeleteBitmap(IMAGE_CHAINFO_BTN_EXIT);

    DeleteBitmap(IMAGE_CHAINFO_BOTTOM);
    DeleteBitmap(IMAGE_CHAINFO_RIGHT);
    DeleteBitmap(IMAGE_CHAINFO_LEFT);
    DeleteBitmap(IMAGE_CHAINFO_TOP);
    DeleteBitmap(IMAGE_CHAINFO_BACK);

    DeleteBitmap(IMAGE_CHAINFO_TABLE_RIGHT_PIXEL);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_LEFT_PIXEL);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_BOTTOM_PIXEL);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_TOP_PIXEL);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_BOTTOM_RIGHT);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_BOTTOM_LEFT);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_TOP_RIGHT);
    DeleteBitmap(IMAGE_CHAINFO_TABLE_TOP_LEFT);
}

void SEASON3B::CNewUICharacterInfoWindow::OpenningProcess()
{
    ResetEquipmentLevel();

    if (gCharacterManager.IsMasterLevel(Hero->Class) == true && Hero->Class != CLASS_TEMPLENIGHT)
    {
        m_BtnMasterLevel.UnLock();
        m_BtnMasterLevel.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
        m_BtnMasterLevel.ChangeTextColor(RGBA(255, 255, 255, 255));
    }
    else
    {
        m_BtnMasterLevel.Lock();
        m_BtnMasterLevel.ChangeImgColor(BUTTON_STATE_UP, RGBA(100, 100, 100, 255));
        m_BtnMasterLevel.ChangeTextColor(RGBA(100, 100, 100, 255));
    }

    g_csItemOption.init();

    if (CharacterMachine->IsZeroDurability())
    {
        CharacterMachine->CalculateAll();
    }

    if (g_QuestMng.IsIndexInCurQuestIndexList(0x10009))
    {
        if (g_QuestMng.IsEPRequestRewardState(0x10009))
        {
            g_pMyQuestInfoWindow->UnselectQuestList();
            SocketClient->ToGameServer()->SendQuestClientActionRequest(1, 9);
            g_QuestMng.SetEPRequestRewardState(0x10009, false);
        }
    }
}

void SEASON3B::CNewUICharacterInfoWindow::ResetEquipmentLevel()
{
    ITEM* pItem                           = CharacterMachine->Equipment;
    Hero->Weapon[0].Level                 = pItem[EQUIPMENT_WEAPON_RIGHT].Level;
    Hero->Weapon[1].Level                 = pItem[EQUIPMENT_WEAPON_LEFT].Level;
    Hero->BodyPart[BODYPART_HELM].Level   = pItem[EQUIPMENT_HELM].Level;
    Hero->BodyPart[BODYPART_ARMOR].Level  = pItem[EQUIPMENT_ARMOR].Level;
    Hero->BodyPart[BODYPART_PANTS].Level  = pItem[EQUIPMENT_PANTS].Level;
    Hero->BodyPart[BODYPART_GLOVES].Level = pItem[EQUIPMENT_GLOVES].Level;
    Hero->BodyPart[BODYPART_BOOTS].Level  = pItem[EQUIPMENT_BOOTS].Level;

    CheckFullSet(Hero);
}
