// Purpose: Route mix item placement, transfer, and effects.
// Entry points: Automatic item movement, grid status and effect drawing.
// Collaborators: The inventory window, item model, and panel geometry.
// Invariant: Input and draw ordering preserve the existing inventory contract.
#include "stdafx.h"
#include "UI/NewUI/Inventory/NewUIMixInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "GameLogic/Items/MixMgr.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "Network/Server/SocketSystem.h"

using namespace SEASON3B;

bool CNewUIMixInventory::BtnProcess()
{
    // Top-right corner close "X" (shared frame): hides + swallows the click.
    g_pNewUISystem->HandleFrameCornerClose(m_Pos, SEASON3B::INTERFACE_MIXINVENTORY);

    if (GetMixState() == MIX_FINISHED)
    {
        return false;
    }

    if (m_BtnMix.UpdateMouseEvent() == true)
    {
        Mix();
        return true;
    }

    return false;
}

int CNewUIMixInventory::Rtn_MixRequireZen(int _nMixZen, int _nTax)
{
    if (_nTax)
        _nMixZen += ((LONGLONG)_nMixZen * g_nChaosTaxRate) / 100;
    return _nMixZen;
}

bool CNewUIMixInventory::AutoMoveItem(CNewUIInventoryCtrl* srcCtrl, STORAGE_TYPE srcType, CNewUIInventoryCtrl* dstCtrl,
                                      STORAGE_TYPE dstType, bool requireMixSource)
{
    if (CNewUIInventoryCtrl::GetPickedItem())
        return false;

    if (srcCtrl == nullptr || dstCtrl == nullptr || GetMixState() != MIX_READY)
        return false;

    ITEM* pItemObj = srcCtrl->FindItemAtPt(MouseX, MouseY);
    if (pItemObj == nullptr)
        return false;

    if (requireMixSource && !g_MixRecipeMgr.IsMixSource(pItemObj))
        return false;

    const ITEM_ATTRIBUTE* pItemAttr    = &ItemAttribute[pItemObj->Type];
    const int             iTargetIndex = dstCtrl->FindEmptySlot(pItemAttr->Width, pItemAttr->Height);
    if (iTargetIndex < 0 || !dstCtrl->CanMove(iTargetIndex, pItemObj))
        return false;

    if (!CNewUIInventoryCtrl::CreatePickedItem(srcCtrl, pItemObj))
        return false;

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();
    if (pPickedItem == nullptr)
        return false;

    srcCtrl->RemoveItem(pItemObj);
    pPickedItem->HidePickedItem();

    if (!SendRequestEquipmentItem(srcType, pPickedItem->GetSourceLinealPos(), pPickedItem->GetItem(),
                                  dstType, iTargetIndex))
    {
        CNewUIInventoryCtrl::BackupPickedItem();
        return false;
    }

    PlayBuffer(SOUND_GET_ITEM01);
    return true;
}

bool CNewUIMixInventory::ProcessMyInvenItemAutoMove(CNewUIInventoryCtrl* sourceCtrl)
{
    if (sourceCtrl == nullptr)
        sourceCtrl = g_pMyInventory ? g_pMyInventory->GetInventoryCtrl() : nullptr;

    if (sourceCtrl == nullptr || sourceCtrl->GetStorageType() != STORAGE_TYPE::INVENTORY)
        return false;

    return AutoMoveItem(sourceCtrl, STORAGE_TYPE::INVENTORY, m_pNewInventoryCtrl,
                        g_MixRecipeMgr.GetMixInventoryEquipmentIndex(),
                        /*requireMixSource*/ true);
}

bool CNewUIMixInventory::ProcessMixItemAutoMoveToInventory()
{
    CNewUIInventoryCtrl* dstCtrl = g_pMyInventory ? g_pMyInventory->GetInventoryCtrl() : nullptr;
    return AutoMoveItem(m_pNewInventoryCtrl, g_MixRecipeMgr.GetMixInventoryEquipmentIndex(), dstCtrl,
                        STORAGE_TYPE::INVENTORY,
                        /*requireMixSource*/ false);
}

void CNewUIMixInventory::CheckMixInventory()
{
    g_MixRecipeMgr.ResetMixItemInventory();
    if (m_pNewInventoryCtrl == nullptr)
    {
        g_MixRecipeMgr.CheckMixInventory();
        return;
    }
    ITEM* pItem = NULL;
    for (int i = 0; i < (int)m_pNewInventoryCtrl->GetNumberOfItems(); ++i)
    {
        pItem = m_pNewInventoryCtrl->GetItem(i);
        g_MixRecipeMgr.AddItemToMixItemInventory(pItem);
    }
    g_MixRecipeMgr.CheckMixInventory();
}

void CNewUIMixInventory::RenderMixEffect()
{
    if (m_iMixEffectTimer <= 0)
    {
        return;
    }
    else
    {
        --m_iMixEffectTimer;
    }
    EnableAlphaBlend();

    for (int i = 0; i < (int)m_pNewInventoryCtrl->GetNumberOfItems(); ++i)
    {
        int iWidth  = ItemAttribute[m_pNewInventoryCtrl->GetItem(i)->Type].Width;
        int iHeight = ItemAttribute[m_pNewInventoryCtrl->GetItem(i)->Type].Height;

        for (int h = 0; h < iHeight; ++h)
        {
            for (int w = 0; w < iWidth; ++w)
            {
                glColor3f((float)(rand() % 6 + 6) * 0.1f, (float)(rand() % 4 + 4) * 0.1f, 0.2f);
                float Rotate = (float)((int)(WorldTime) % 100) * 20.f;
                float Scale  = 5.f + (rand() % 10);
                float x      = m_pNewInventoryCtrl->GetPos().x +
                          (m_pNewInventoryCtrl->GetItem(i)->x + w) * INVENTORY_SQUARE_WIDTH +
                          (rand() % INVENTORY_SQUARE_WIDTH);
                float y = m_pNewInventoryCtrl->GetPos().y +
                          (m_pNewInventoryCtrl->GetItem(i)->y + h) * INVENTORY_SQUARE_WIDTH +
                          (rand() % INVENTORY_SQUARE_WIDTH);
                RenderBitmapRotate(BITMAP_SHINY, x, y, Scale, Scale, 0);
                RenderBitmapRotate(BITMAP_SHINY, x, y, Scale, Scale, Rotate);
                RenderBitmapRotate(BITMAP_SHINY + 1, x, y, Scale * 3.f, Scale * 3.f, Rotate);
                RenderBitmapRotate(BITMAP_LIGHT, x, y, Scale * 6.f, Scale * 6.f, 0);
            }
        }
    }
    DisableAlphaBlend();
}

int SEASON3B::CNewUIMixInventory::GetPointedItemIndex()
{
    return m_pNewInventoryCtrl->GetPointedSquareIndex();
}
