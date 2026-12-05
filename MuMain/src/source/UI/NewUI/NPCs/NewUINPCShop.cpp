// NewUINPCShop.cpp: implementation of the CNewUINPCShop class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/NPCs/NewUINPCShop.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUIChatCommandWindow.h"
#include "Network/Server/ChronicleReader.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "Engine/Object/ZzzInventory.h"
#include "Network/Server/MerchantPricePackets.h"

#include "GameLogic/Social/GambleSystem.h"

using namespace SEASON3B;

extern int BuyCost;

SEASON3B::CNewUINPCShop::CNewUINPCShop()
{
    Init();
}

SEASON3B::CNewUINPCShop::~CNewUINPCShop()
{
    Release();
}

void SEASON3B::CNewUINPCShop::Init()
{
    m_pNewUIMng         = NULL;
    m_pNewInventoryCtrl = NULL;
    m_Pos.x = m_Pos.y  = 0;
    m_dwShopState      = SHOP_STATE_BUYNSELL;
    m_iTaxRate         = 0;
    m_bRepairShop      = false;
    m_bIsNPCShopOpen   = false;
    m_dwStandbyItemKey = 0;
    m_bSellingItem     = false;
}

bool SEASON3B::CNewUINPCShop::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng || NULL == g_pNewItemMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_NPCSHOP, this);

    m_pNewInventoryCtrl = new CNewUIInventoryCtrl;
    if (false == m_pNewInventoryCtrl->Create(STORAGE_TYPE::UNDEFINED, g_pNewUI3DRenderMng, g_pNewItemMng, this, x + 15,
                                             y + 50, 8, 15))
    {
        SafeDelete(m_pNewInventoryCtrl);
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
        return false;
    }

    if (m_pNewInventoryCtrl)
    {
        m_pNewInventoryCtrl->SetToolTipType(TOOLTIP_TYPE_NPC_SHOP);
    }

    SetPos(x, y);

    LoadImages();

    SetButtonInfo();

    Show(false);

    return true;
}

void SEASON3B::CNewUINPCShop::Release()
{
    SafeDelete(m_pNewInventoryCtrl);

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUINPCShop::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;

    if (m_pNewInventoryCtrl)
    {
        m_pNewInventoryCtrl->SetPanelRightEdge(x + NPCSHOP_WIDTH);
        m_pNewInventoryCtrl->SetPos(x + 15, y + 50);
    }
}

UI::Layout::SidePanel CNewUINPCShop::Panel() const
{
    return UI::Layout::SidePanel(m_Pos.x + NPCSHOP_WIDTH);
}

void CNewUINPCShop::PlacePanelButtons()
{
    const auto panel = Panel();
    panel.Button(m_BtnRepair, m_Pos.x + 54, m_Pos.y + 390, 36, 29);
    panel.Button(m_BtnRepairAll, m_Pos.x + 98, m_Pos.y + 390, 36, 29);
}

bool SEASON3B::CNewUINPCShop::UpdateMouseEvent()
{
    PlacePanelButtons();
    if (m_pNewInventoryCtrl)
    {
        if (false == m_pNewInventoryCtrl->UpdateMouseEvent())
        {
            return false;
        }

        if (InventoryProcess() == true)
        {
            return false;
        }

        if (m_pNewInventoryCtrl->CheckPtInRect(MouseX, MouseY) == true)
        {
            ITEM* pItem = m_pNewInventoryCtrl->FindItemAtPt(MouseX, MouseY);

            if ((m_bIsNPCShopOpen == true) && (pItem) && (SEASON3B::IsRelease(VK_LBUTTON)))
            {
                int           iIndex     = (pItem->y * m_pNewInventoryCtrl->GetNumberOfColumn()) + pItem->x;
                GambleSystem& _gambleSys = GambleSystem::Instance();

                if (_gambleSys.IsGambleShop())
                {
                    _gambleSys.SetBuyItemInfo(iIndex, ItemValue(pItem, 0));
                    g_pNPCShop->SetStandbyItemKey(pItem->Key);

                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGambleBuyMsgBoxLayout));

                    return false;
                }
                if (BuyCost == 0)
                {
                    RequestPurchase(pItem, iIndex);
                }

                return false;
            }
            if (SEASON3B::IsRelease(VK_LBUTTON))
            {
                m_bIsNPCShopOpen = true;
                return false;
            }
            if (SEASON3B::IsPress(VK_LBUTTON))
            {
                return false;
            }
        }
    }

    if (BtnProcess() == true)
    {
        return false;
    }

    if (Panel().Hit(m_Pos.x, m_Pos.y, NPCSHOP_WIDTH, NPCSHOP_HEIGHT))
    {
        if (SEASON3B::IsNone(VK_LBUTTON) == false)
        {
            return false;
        }
    }

    return true;
}

void SEASON3B::CNewUINPCShop::RequestPurchase(ITEM* item, int index)
{
    if (!Network::MerchantPrices::Cache().CanBuy(item->Key, CharacterMachine->Gold))
    {
        if (Network::MerchantPrices::Quote quote; Network::MerchantPrices::Cache().TryGet(item->Key, quote) &&
                                                  quote.payable && CharacterMachine->Gold < quote.totalPrice)
            g_pSystemLogBox->AddText(I18N::Game::YouAreShortOfZen, SEASON3B::TYPE_ERROR_MESSAGE);
        return;
    }
    std::int64_t base     = 0;
    std::int64_t total    = 0;
    const auto   hasQuote = TryGetBuyingQuote(item, base, total);
    const auto   price    = hasQuote ? std::max<std::int64_t>(1, total) : ItemValue(item, 0);
    SocketClient->ToGameServer()->SendBuyItemFromNpcRequest(index);
    BuyCost = static_cast<int>(price);
    g_ConsoleDebug->Write(MCD_SEND, L"0x32 [SendRequestBuy(%d)]", index);
}

bool SEASON3B::CNewUINPCShop::TryGetBuyingQuote(const ITEM* item, std::int64_t& basePrice,
                                                std::int64_t& totalPrice) const
{
    if (!item || !m_pNewInventoryCtrl || m_pNewInventoryCtrl->FindItemByKey(item->Key) != item)
        return false;
    Network::MerchantPrices::Quote quote;
    if (!Network::MerchantPrices::Cache().TryGet(item->Key, quote) || !quote.payable)
        return false;
    basePrice  = quote.basePrice;
    totalPrice = quote.totalPrice;
    return true;
}

bool SEASON3B::CNewUINPCShop::IsServerPricedItem(const ITEM* item) const
{
    return item && m_pNewInventoryCtrl && m_pNewInventoryCtrl->FindItemByKey(item->Key) == item &&
           Network::MerchantPrices::Cache().IsAuthoritative();
}

bool SEASON3B::CNewUINPCShop::UpdateKeyEvent()
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP) == false)
    {
        return true;
    }

    if (SEASON3B::IsRepeat(VK_SHIFT) && SEASON3B::IsPress('L'))
    {
        SocketClient->ToGameServer()->SendRepairItemRequest(0xFF, 0);
        return false;
    }
    if (SEASON3B::IsPress('L'))
    {
        if (m_bRepairShop && CNewUIInventoryCtrl::GetPickedItem() == NULL)
        {
            ToggleState();
            return false;
        }
    }

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP) == true)
    {
        if (SEASON3B::IsPress(VK_ESCAPE) == true && m_bSellingItem == false)
        {
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_NPCSHOP);
            PlayBuffer(SOUND_CLICK01);
            return false;
        }
    }
    return true;
}

bool SEASON3B::CNewUINPCShop::Update()
{
    if (m_bRepairShop)
    {
        RepairAllGold();
    }
    if (m_pNewInventoryCtrl && false == m_pNewInventoryCtrl->Update())
    {
        return false;
    }
    return true;
}

bool SEASON3B::CNewUINPCShop::Render()
{
    PlacePanelButtons();
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButton();
    RenderRepairMoney();

    if (m_pNewInventoryCtrl)
    {
        m_pNewInventoryCtrl->Render();
    }

    DisableAlphaBlend();
    return true;
}

void SEASON3B::CNewUINPCShop::RenderFrame()
{
    Panel().Image(IMAGE_NPCSHOP_BACK, m_Pos.x, m_Pos.y, 190.f, 429.f);
    Panel().Image(IMAGE_NPCSHOP_TOP, m_Pos.x, m_Pos.y, 190.f, 64.f);
    Panel().Image(IMAGE_NPCSHOP_LEFT, m_Pos.x, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_NPCSHOP_RIGHT, m_Pos.x + 190 - 21, m_Pos.y + 64, 21.f, 320.f);
    Panel().Image(IMAGE_NPCSHOP_BOTTOM, m_Pos.x, m_Pos.y + 429 - 45, 190.f, 45.f);
}

void SEASON3B::CNewUINPCShop::RenderTexts()
{
    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor(220, 220, 220, 255);

    Panel().Text(m_Pos.x + 6, m_Pos.y + 12, I18N::Game::Merchant, NPCSHOP_WIDTH - 12, 13,
                              RT3_SORT_CENTER_FIT);

    wchar_t strText[256];
    mu_swprintf(strText, I18N::Game::TaxRateDChangedInRealTime, m_iTaxRate);
    Panel().Text(m_Pos.x + 6, m_Pos.y + 27, strText, NPCSHOP_WIDTH - 12, 13, RT3_SORT_CENTER_FIT);
}

void SEASON3B::CNewUINPCShop::RenderButton()
{
    if (m_bRepairShop)
    {
        m_BtnRepair.Render();
        m_BtnRepairAll.Render();
    }
    const int bx = m_Pos.x + (m_bRepairShop ? 138 : 45);
    const int bw = m_bRepairShop ? 44 : 100;
    const int by = m_Pos.y + 395;
    const bool over = Panel().Hit(bx, by, bw, 20);
    glColor4ub(over ? 214 : 125, over ? 180 : 98, over ? 117 : 56, 255);
    Panel().Color(float(bx), float(by), float(bw), 20.f);
    glColor4ub(over ? 58 : 34, over ? 48 : 32, over ? 36 : 38, 248);
    Panel().Color(float(bx + 1), float(by + 1), float(bw - 2), 18.f);
    EndRenderColor();
    glColor4f(1.f, 1.f, 1.f, 1.f);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor(253, 211, 136, 255);
    Panel().Text(bx + 2, by + 3, I18N::Chronicle::Title, bw - 4, 14, RT3_SORT_CENTER_FIT);
}

void SEASON3B::CNewUINPCShop::RenderRepairMoney()
{
    if (m_bRepairShop)
    {
        Panel().Image(IMAGE_NPCSHOP_REPAIR_MONEY, m_Pos.x + 10, m_Pos.y + 355, 170.f, 24.f);
        g_pRenderText->SetBgColor(255, 255, 255, 0);
        g_pRenderText->SetTextColor(255, 220, 150, 255);
        wchar_t strText[256];
        ConvertGold(AllRepairGold, strText);
        g_pRenderText->SetFont(g_hFontBold);
        Panel().Text(m_Pos.x + 20, m_Pos.y + 360, I18N::Game::RepairAll, 74, 16, RT3_SORT_LEFT_FIT);
        g_pRenderText->SetTextColor(getGoldColor(AllRepairGold));
        Panel().Text(m_Pos.x + 100, m_Pos.y + 360, strText, 69, 16, RT3_SORT_LEFT_FIT);
    }
}

float SEASON3B::CNewUINPCShop::GetLayerDepth()
{
    return 4.55;
}

void SEASON3B::CNewUINPCShop::LoadImages()
{
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_NPCSHOP_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back04.tga", IMAGE_NPCSHOP_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-L.tga", IMAGE_NPCSHOP_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-R.tga", IMAGE_NPCSHOP_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_NPCSHOP_BOTTOM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_repair_00.tga", IMAGE_NPCSHOP_BTN_REPAIR, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_money2.tga", IMAGE_NPCSHOP_REPAIR_MONEY, GL_LINEAR);
}

void SEASON3B::CNewUINPCShop::UnloadImages()
{
    DeleteBitmap(IMAGE_NPCSHOP_BACK);
    DeleteBitmap(IMAGE_NPCSHOP_TOP);
    DeleteBitmap(IMAGE_NPCSHOP_LEFT);
    DeleteBitmap(IMAGE_NPCSHOP_RIGHT);
    DeleteBitmap(IMAGE_NPCSHOP_BOTTOM);
    DeleteBitmap(IMAGE_NPCSHOP_BTN_REPAIR);
    DeleteBitmap(IMAGE_NPCSHOP_REPAIR_MONEY);
}

void SEASON3B::CNewUINPCShop::SetTaxRate(int iTaxRate)
{
    m_iTaxRate = iTaxRate;
}

int SEASON3B::CNewUINPCShop::GetTaxRate()
{
    return m_iTaxRate;
}

bool SEASON3B::CNewUINPCShop::InsertItem(int iIndex, std::span<const BYTE> pbyItemPacket)
{
    if (m_pNewInventoryCtrl)
    {
        const auto inserted = m_pNewInventoryCtrl->AddItem(iIndex, pbyItemPacket);
        if (inserted)
        {
            const auto item = m_pNewInventoryCtrl->FindItem(iIndex);
            if (item)
                Network::MerchantPrices::Cache().Bind(static_cast<std::uint8_t>(iIndex), pbyItemPacket, item->Key);
        }
        return inserted;
    }

    return false;
}

bool SEASON3B::CNewUINPCShop::InventoryProcess()
{
    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

    if (!m_pNewInventoryCtrl)
        return false;
    if (!pPickedItem)
        return false;
    ITEM* pItem = pPickedItem->GetItem();
    if (!pItem)
        return false;

    if (IsSellingBan(pItem))
        m_pNewInventoryCtrl->SetSquareColorNormal(1.0f, 0.0f, 0.0f);
    else
        m_pNewInventoryCtrl->SetSquareColorNormal(0.1f, 0.4f, 0.8f);

    if (SEASON3B::IsRelease(VK_LBUTTON) == true && m_pNewInventoryCtrl->CheckPtInRect(MouseX, MouseY) == true &&
        m_bSellingItem == false)
    {
        if (static_cast<long long>(CharacterMachine->Gold) + ItemValue(pItem) > 2000000000LL)
        {
            g_pSystemLogBox->AddText(I18N::Game::ExceededMaximumAmountOfZenYouCanPossess,
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);

            return true;
        }

        if (pItem && pItem->Jewel_Of_Harmony_Option != 0)
        {
            g_pSystemLogBox->AddText(I18N::Game::ReinforcedItemCanTBeSold, SEASON3B::TYPE_ERROR_MESSAGE);

            return true;
        }
        if (pItem && IsSellingBan(pItem) == true)
        {
            g_pSystemLogBox->AddText(I18N::Game::TheseItemsCannotBeTraded, SEASON3B::TYPE_ERROR_MESSAGE);
            m_pNewInventoryCtrl->BackupPickedItem();

            return true;
        }
        if (pItem && IsHighValueItem(pItem) == true)
        {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CHighValueItemCheckMsgBoxLayout));
            pPickedItem->HidePickedItem();

            return true;
        }

        if (pPickedItem->GetSourceStorageType() == STORAGE_TYPE::INVENTORY)
        {
            const int iSourceIndex = pPickedItem->GetSourceLinealPos();
            if (iSourceIndex >= MAX_EQUIPMENT_INDEX && iSourceIndex < MAX_MY_INVENTORY_EX_INDEX)
            {
                SocketClient->ToGameServer()->SendSellItemToNpcRequest(iSourceIndex);
                g_pNPCShop->SetSellingItem(true);
                return true;
            }
        }
    }

    return false;
}

bool SEASON3B::CNewUINPCShop::BtnProcess()
{
    // Top-right corner close "X" (shared frame): hides + swallows the click.
    if (m_bSellingItem == false && g_pNewUISystem->HandleFrameCornerClose(m_Pos, SEASON3B::INTERFACE_NPCSHOP))
    {
        return true;
    }

    if (m_bRepairShop)
    {
        if (m_BtnRepair.UpdateMouseEvent() == true)
        {
            ToggleState();

            return true;
        }
        if (m_BtnRepairAll.UpdateMouseEvent() == true)
        {
            SocketClient->ToGameServer()->SendRepairItemRequest(0xFF, 0);

            return true;
        }
    }

    const int bx = m_Pos.x + (m_bRepairShop ? 138 : 45);
    const int bw = m_bRepairShop ? 44 : 100;
    if (Panel().Hit(bx, m_Pos.y + 395, bw, 20) && SEASON3B::IsRelease(VK_LBUTTON))
    {
        PlayBuffer(SOUND_CLICK01);
        g_pNewUISystem->Show(SEASON3B::INTERFACE_COMMAND_LIST);
        if (g_pChatCommandWindow)
            g_pChatCommandWindow->OpenChronicle(Network::Chronicle::Journal().Panel()[0].empty());
        return true;
    }

    return false;
}

void SEASON3B::CNewUINPCShop::DeleteAllItems()
{
    if (m_pNewInventoryCtrl)
        m_pNewInventoryCtrl->RemoveAllItems();
}

void SEASON3B::CNewUINPCShop::OpenningProcess()
{
    if (SEASON3B::IsRepeat(VK_LBUTTON))
    {
        m_bIsNPCShopOpen = false;
    }
    else
    {
        m_bIsNPCShopOpen = true;
    }
}

void SEASON3B::CNewUINPCShop::ClosingProcess()
{
    Network::MerchantPrices::Cache().Reset();
    SocketClient->ToGameServer()->SendCloseNpcRequest();

    m_dwShopState      = SHOP_STATE_BUYNSELL;
    m_iTaxRate         = 0;
    m_bRepairShop      = false;
    m_dwStandbyItemKey = 0;

    m_bIsNPCShopOpen = false;

    if (m_pNewInventoryCtrl)
    {
        m_pNewInventoryCtrl->RemoveAllItems();
    }

    GambleSystem::Instance().SetGambleShop(false);
    m_bSellingItem = false;
}

void SEASON3B::CNewUINPCShop::SetButtonInfo()
{
    m_BtnRepair.ChangeButtonImgState(true, IMAGE_NPCSHOP_BTN_REPAIR, false);
    m_BtnRepair.ChangeToolTipText(&I18N::Game::RepairL, true);

    m_BtnRepairAll.ChangeButtonImgState(true, IMAGE_NPCSHOP_BTN_REPAIR, false);
    m_BtnRepairAll.ChangeToolTipText(&I18N::Game::RepairAllA, true);
}

void SEASON3B::CNewUINPCShop::SetRepairShop(bool bRepair)
{
    m_bRepairShop = bRepair;
}

bool SEASON3B::CNewUINPCShop::IsRepairShop()
{
    return m_bRepairShop;
}

void SEASON3B::CNewUINPCShop::ToggleState()
{
    if (m_dwShopState == SHOP_STATE_BUYNSELL)
    {
        m_dwShopState = SHOP_STATE_REPAIR;

        g_pMyInventory->SetRepairMode(true);
    }
    else
    {
        m_dwShopState = SHOP_STATE_BUYNSELL;
        g_pMyInventory->SetRepairMode(false);
    }
}

DWORD SEASON3B::CNewUINPCShop::GetShopState()
{
    return m_dwShopState;
}

int SEASON3B::CNewUINPCShop::GetPointedItemIndex()
{
    return m_pNewInventoryCtrl->GetPointedSquareIndex();
}

void SEASON3B::CNewUINPCShop::SetStandbyItemKey(DWORD dwItemKey)
{
    m_dwStandbyItemKey = dwItemKey;
}

DWORD SEASON3B::CNewUINPCShop::GetStandbyItemKey() const
{
    return m_dwStandbyItemKey;
}

int SEASON3B::CNewUINPCShop::GetStandbyItemIndex()
{
    ITEM* pItem = GetStandbyItem();
    if (pItem)
        return pItem->y * m_pNewInventoryCtrl->GetNumberOfColumn() + pItem->x;
    return -1;
}

ITEM* SEASON3B::CNewUINPCShop::GetStandbyItem()
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindItemByKey(m_dwStandbyItemKey);
    return NULL;
}

void SEASON3B::CNewUINPCShop::SetSellingItem(bool bFlag)
{
    m_bSellingItem = bFlag;
}

bool SEASON3B::CNewUINPCShop::IsSellingItem()
{
    return m_bSellingItem;
}
