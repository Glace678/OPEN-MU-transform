// Purpose: Draw slots, drag previews, and inventory contents.
// Entry points: CNewUIInventoryCtrl rendering and its preview helpers.
// Collaborators: Inventory control, item manager, and the shared panel layout.
// Invariant: Grid occupancy and drawn item footprints agree with placement records.
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "UI/NewUI/Inventory/NewUIItemMng.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Items/MixMgr.h"
#include "UI/Items/Touch/InventoryTouchAdapter.h"
using namespace SEASON3B;

void SEASON3B::CNewUIInventoryCtrl::Render()
{
    if (!m_grid.Ready())
        return;
    DrawGridCells();
    DrawGridBorder();
    DrawDragPreview();
    if (!m_pNew3DRenderMng)
        return;
    m_pNew3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, RENDER_NUMBER_OF_ITEM, 0);
    if (m_pToolTipItem && !GetPickedItem())
        m_pNew3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, RENDER_ITEM_TOOLTIP, 0);
}

void SEASON3B::CNewUIInventoryCtrl::DrawGridImage(
    std::uint32_t texture, float x, float y, float width, float height) const
{
    if (m_panelRightEdge < 0)
        RenderImage(texture, x, y, width, height);
    else
        UI::Layout::SidePanel(m_panelRightEdge).Image(texture, x, y, width, height);
}

void SEASON3B::CNewUIInventoryCtrl::FillGridRect(UI::Inventory::GridRect rect) const
{
    const float x = m_Pos.x + rect.column * INVENTORY_SQUARE_WIDTH;
    const float y = m_Pos.y + rect.row * INVENTORY_SQUARE_HEIGHT;
    RenderColor(MapGridX(x), y, MapGridWidth(rect.width * INVENTORY_SQUARE_WIDTH),
                rect.height * INVENTORY_SQUARE_HEIGHT);
}

void SEASON3B::CNewUIInventoryCtrl::DrawGridCells()
{
    for (int y = 0; y < m_nRow; ++y)
        for (int x = 0; x < m_nColumn; ++x)
            DrawGridCell(x, y);
}

void SEASON3B::CNewUIInventoryCtrl::DrawGridCell(int x, int y)
{
    if (m_grid.KeyAt(y * m_nColumn + x) > 1)
    {
        EnableAlphaTest();
        auto* item = FindItemFromSlotIndex(y * m_nColumn + x, true);
        if (item)
            ApplyItemTint(*item);
        else
            glColor4f(0.f, 0.f, 0.f, 0.f);
        FillGridRect({x, y, 1, 1});
        EndRenderColor();
    }
    EnableAlphaTest();
    constexpr int artExtent = 21;
    DrawGridImage(IMAGE_ITEM_SQUARE, m_Pos.x + x * INVENTORY_SQUARE_WIDTH, m_Pos.y + y * INVENTORY_SQUARE_HEIGHT,
                  artExtent, artExtent);
}

void SEASON3B::CNewUIInventoryCtrl::ApplyItemTint(ITEM& item)
{
    if (CanChangeItemColorState(&item))
        SetItemColorState(&item);
    switch (item.byColorState)
    {
        case ITEM_COLOR_NORMAL: glColor4f(0.3f, 0.5f, 0.5f, 0.6f); break;
        case ITEM_COLOR_DURABILITY_50: glColor4f(1.f, 1.f, 0.f, 0.4f); break;
        case ITEM_COLOR_DURABILITY_70: glColor4f(1.f, 0.66f, 0.f, 0.4f); break;
        case ITEM_COLOR_DURABILITY_80: glColor4f(1.f, 0.33f, 0.f, 0.4f); break;
        case ITEM_COLOR_DURABILITY_100: glColor4f(1.f, 0.f, 0.f, 0.4f); break;
        case ITEM_COLOR_TRADE_WARNING: glColor4f(1.f, 0.2f, 0.1f, 0.4f); break;
    }
}

void SEASON3B::CNewUIInventoryCtrl::DrawGridBorder() const
{
    EnableAlphaTest();
    DrawGridImage(IMAGE_ITEM_TABLE_TOP_LEFT, m_Pos.x - WND_LEFT_EDGE, m_Pos.y - WND_TOP_EDGE, 14, 14);
    DrawGridImage(IMAGE_ITEM_TABLE_TOP_RIGHT, m_Pos.x + m_Size.cx - WND_RIGHT_EDGE, m_Pos.y - WND_TOP_EDGE, 14, 14);
    DrawGridImage(IMAGE_ITEM_TABLE_BOTTOM_LEFT, m_Pos.x - WND_LEFT_EDGE, m_Pos.y + m_Size.cy - WND_BOTTOM_EDGE, 14, 14);
    DrawGridImage(IMAGE_ITEM_TABLE_BOTTOM_RIGHT, m_Pos.x + m_Size.cx - WND_RIGHT_EDGE,
                m_Pos.y + m_Size.cy - WND_BOTTOM_EDGE, 14, 14);

    for (int x = m_Pos.x - WND_LEFT_EDGE + 14; x < m_Pos.x + m_Size.cx - WND_RIGHT_EDGE; x++)
    {
        DrawGridImage(IMAGE_ITEM_TABLE_TOP_PIXEL, x, m_Pos.y - WND_TOP_EDGE, 1, 14);
        DrawGridImage(IMAGE_ITEM_TABLE_BOTTOM_PIXEL, x, m_Pos.y + m_Size.cy - WND_BOTTOM_EDGE, 1, 14);
    }
    for (int y = m_Pos.y - WND_TOP_EDGE + 14; y < m_Pos.y + m_Size.cy - WND_BOTTOM_EDGE; y++)
    {
        DrawGridImage(IMAGE_ITEM_TABLE_LEFT_PIXEL, m_Pos.x - WND_LEFT_EDGE, y, 14, 1);
        DrawGridImage(IMAGE_ITEM_TABLE_RIGHT_PIXEL, m_Pos.x + m_Size.cx - WND_RIGHT_EDGE, y, 14, 1);
    }
}

void SEASON3B::CNewUIInventoryCtrl::DrawDragPreview()
{
    auto* picked = GetPickedItem();
    if (!picked || !picked->IsVisible())
        return;
    RECT pickedBounds, gridBounds, overlap;
    picked->GetRect(pickedBounds);
    GetRect(gridBounds);
    if (!IntersectRect(&overlap, &pickedBounds, &gridBounds))
        return;
    ITEM* item = picked->GetItem();
    if (!item || item->Type < 0 || item->Type >= MAX_ITEM)
        return;
    const auto& shape = ItemAttribute[item->Type];
    const int anchorX = DragAnchorX(MouseX, shape.Width);
    const int anchorY = MouseY - (shape.Height - 1) * INVENTORY_SQUARE_HEIGHT / 2;
    const int column = ColumnAt(anchorX);
    const int row = static_cast<int>(std::floor((anchorY - gridBounds.top) /
                                               static_cast<float>(INVENTORY_SQUARE_HEIGHT)));
    const int left = std::max(0, column);
    const int top = std::max(0, row);
    const int right = std::min(m_nColumn, column + shape.Width);
    const int bottom = std::min(m_nRow, row + shape.Height);
    if (left >= right || top >= bottom)
        return;

    const UI::Inventory::GridRect visible{left, top, right - left, bottom - top};
    m_bCanPushItem = visible.width != shape.Width || visible.height != shape.Height;
    EnableAlphaTest();
    if (m_bCanPushItem)
    {
        glColor4f(1.f, 0.2f, 0.2f, 0.4f);
        FillGridRect(visible);
    }
    else
        DrawDragPreviewCells(*item, visible);
    EndRenderColor();
}

void SEASON3B::CNewUIInventoryCtrl::DrawDragPreviewCells(ITEM& source, UI::Inventory::GridRect rect)
{
    for (int row = rect.row; row < rect.row + rect.height; ++row)
        for (int column = rect.column; column < rect.column + rect.width; ++column)
            DrawDragPreviewCell(source, column, row);
}

void SEASON3B::CNewUIInventoryCtrl::DrawDragPreviewCell(ITEM& source, int column, int row)
{
    const int slot = row * m_nColumn + column;
    const float* color = m_afColorStateNormal;
    if (m_grid.KeyAt(slot) > 1)
    {
        if (CanApplyDraggedItem(source, FindItemFromSlotIndex(slot, true)))
            SetSquareColorWarning(0.2f, 0.4f, 0.2f);
        else
            SetSquareColorWarning(1.f, 0.2f, 0.2f);
        color = m_afColorStateWarning;
    }
    glColor4f(color[0], color[1], color[2], 0.4f);
    FillGridRect({column, row, 1, 1});
}

bool SEASON3B::CNewUIInventoryCtrl::CanApplyDraggedItem(ITEM& source, ITEM* target)
{
    if (!target)
        return false;
    bool accepted = false;
    if (source.Type == ITEM_JEWEL_OF_BLESS || source.Type == ITEM_JEWEL_OF_SOUL)
        accepted = CanUpgradeItem(&source, target);
    else if (source.Type == ITEM_JEWEL_OF_HARMONY && target->Jewel_Of_Harmony_Option == 0)
    {
        const auto strength = g_pUIJewelHarmonyinfo->GetItemType(static_cast<int>(target->Type));
        accepted = strength != SI_None && !g_SocketItemMgr.IsSocketItem(target) && target->AncientDiscriminator > 0;
    }
    else if (source.Type == ITEM_LOWER_REFINE_STONE || source.Type == ITEM_HIGHER_REFINE_STONE)
        accepted = target->Jewel_Of_Harmony_Option != 0;
    if (source.Type == ITEM_JEWEL_OF_BLESS && target->Type == ITEM_HORN_OF_FENRIR && target->Durability != 255)
        accepted = true;
    if (!accepted && m_pOwner == g_pMyInventory)
        accepted = AreItemsStackable(&source, target);
    if (!Check_LuckyItem(target->Type))
        return accepted;

    constexpr int LuckyRestoreOption = ITEM_POTION + 161;
    constexpr int LuckyRepairOption = ITEM_POTION + 160;
    return (source.Type == LuckyRestoreOption && target->Jewel_Of_Harmony_Option == 0) ||
           (source.Type == LuckyRepairOption && target->Durability > 0);
}

void SEASON3B::CNewUIInventoryCtrl::RenderNumberOfItem()
{
    EnableAlphaTest();
    glColor3f(1.f, 1.f, 1.f);
    const bool fitColumn = m_panelRightEdge >= 0;
    // Three stack digits must fit in a single slot, even on the 21:9 panel.
    constexpr float legacyInset = 6.f, atlasMinimumScale = 0.3f, compactInkScale = 0.62f;
    const float stackScale = fitColumn ? atlasMinimumScale + compactInkScale * MapGridWidth(1.f) : 1.f;
    const float stackInset = fitColumn ? static_cast<float>(INVENTORY_SQUARE_WIDTH) * 0.5f : legacyInset;
    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
    {
        const ITEM* pItem = *li;
        const auto* record = m_grid.Find(pItem->Key);
        if (!record)
            continue;
        const auto& rect = record->rect;
        const float           x         = m_Pos.x + (rect.column * INVENTORY_SQUARE_WIDTH);
        const float           y         = m_Pos.y + (rect.row * INVENTORY_SQUARE_HEIGHT);
        const float           width     = rect.width * INVENTORY_SQUARE_WIDTH;
        const float stackX = MapGridX(x + width - stackInset);
        const auto drawStack = [=](int quantity) { SEASON3B::RenderNumber(stackX, y + 1, quantity, stackScale); };

        if (pItem->Type >= ITEM_POTION && pItem->Type <= ITEM_ANTIDOTE && pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type >= ITEM_JACK_OLANTERN_BLESSINGS && pItem->Type <= ITEM_JACK_OLANTERN_DRINK &&
                 pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type >= ITEM_SMALL_SHIELD_POTION && pItem->Type <= ITEM_LARGE_COMPLEX_POTION &&
                 pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type >= ITEM_POTION + 70 && pItem->Type <= ITEM_POTION + 71 && pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type == ITEM_POTION + 94 && pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type >= ITEM_POTION + 78 && pItem->Type <= ITEM_POTION + 82 && pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type >= ITEM_CHERRY_BLOSSOM_WINE && pItem->Type <= ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH &&
                 pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (pItem->Type == ITEM_POTION + 133 && pItem->Durability > 1)
        {
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack(pItem->Durability);
        }
        else if (COMGEM::isCompiledGem(pItem))
        {
            const int Level = pItem->Level;
            glColor3f(1.f, 0.9f, 0.7f);
            drawStack((Level + 1) * COMGEM::FIRST);
        }
    }
    glColor3f(1.f, 1.f, 1.f);
    DisableAlphaBlend();
}

void SEASON3B::CNewUIInventoryCtrl::RenderItemToolTip()
{
    if (m_pToolTipItem)
    {
        const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[m_pToolTipItem->Type];
        const int             iTargetX =
            static_cast<int>(std::lround(MapGridX(m_Pos.x + m_pToolTipItem->x * INVENTORY_SQUARE_WIDTH +
                                                pItemAttr->Width * static_cast<float>(INVENTORY_SQUARE_WIDTH) * 0.5f)));
        int iTargetY = m_Pos.y + m_pToolTipItem->y * INVENTORY_SQUARE_HEIGHT;

        if (pItemAttr->Height == 1)
        {
            iTargetY += INVENTORY_SQUARE_HEIGHT / 2;
        }

        if (m_ToolTipType == TOOLTIP_TYPE_INVENTORY)
        {
            RenderItemInfo(iTargetX, iTargetY, m_pToolTipItem, false);
        }
        else if (m_ToolTipType == TOOLTIP_TYPE_REPAIR)
        {
            RenderRepairInfo(iTargetX, iTargetY, m_pToolTipItem, false);
        }
        else if (m_ToolTipType == TOOLTIP_TYPE_NPC_SHOP)
        {
            RenderItemInfo(iTargetX, iTargetY, m_pToolTipItem, true);
        }
        else if (m_ToolTipType == TOOLTIP_TYPE_MY_SHOP)
        {
            RenderItemInfo(iTargetX, iTargetY, m_pToolTipItem, false, m_ToolTipType);
        }
        else if (m_ToolTipType == TOOLTIP_TYPE_PURCHASE_SHOP)
        {
            RenderItemInfo(iTargetX, iTargetY, m_pToolTipItem, false, m_ToolTipType);
        }
    }
}

void SEASON3B::CNewUIInventoryCtrl::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pInventoryCtrl = static_cast<CNewUIInventoryCtrl*>(pClass);
        if (dwParamA == RENDER_NUMBER_OF_ITEM)
            pInventoryCtrl->RenderNumberOfItem();
        else if (dwParamA == RENDER_ITEM_TOOLTIP)
            pInventoryCtrl->RenderItemToolTip();
    }
}

void SEASON3B::CNewUIInventoryCtrl::Render3D()
{
    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
    {
        const ITEM* pItem = *li;
        const auto* record = m_grid.Find(pItem->Key);
        if (!record)
            continue;
        const auto& rect = record->rect;

        const float x      = m_Pos.x + (rect.column * INVENTORY_SQUARE_WIDTH);
        const float y      = m_Pos.y + (rect.row * INVENTORY_SQUARE_HEIGHT);
        const float width  = rect.width * INVENTORY_SQUARE_WIDTH;
        const float height = rect.height * INVENTORY_SQUARE_HEIGHT;
        glColor4f(1.f, 1.f, 1.f, 1.f);

        RenderItem3D(MapGridX(x), y, MapGridWidth(width), height, pItem->Type, pItem->Level,
                     pItem->ExcellentFlags, pItem->AncientDiscriminator, false);
    }
}
