// Asset-backed, network-free production item grid, frame and drag geometry proof.
#include "stdafx.h"
#include "Core/Input/Input.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/WebzenScene.h"
#include "Scenes/SceneCore.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/Widgets/PanelCanvas.h"
#include <cstdio>
#include <fstream>

namespace
{
using namespace SEASON3B;
constexpr int Cols = 8, Rows = 8, Cell = INVENTORY_SQUARE_WIDTH;
constexpr int SourceX = 56, SourceY = 165, DestX = 420, PanelWidth = 190;

UI::Layout::PanelCanvas Layout(int inventoryX)
{
    return UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y)
        .AtRightEdge(inventoryX - 15 + PanelWidth);
}
using Frame = std::vector<unsigned char>;

Frame Draw(CNewUIInventoryCtrl& source, CNewUIInventoryCtrl& destination, CNewUIManager& ui, bool models)
{
    RHI::BeginFrame();
    BeginOpengl();
    SetClearColor(.12f, .17f, .21f, 1.f);
    ClearColorAndDepthBuffers();
    BeginBitmap();
    source.Render();
    destination.Render();
    if (models)
        ui.Render();
    EndBitmap();
    EndOpengl();
    IR::Flush();
    Frame frame(static_cast<std::size_t>(WindowWidth) * WindowHeight * 3);
    if (!RHI::ReadWindowBackbuffer(WindowWidth, WindowHeight, frame.data()))
        return {};
    return frame;
}

int ChangedIn(const Frame& frame, const Frame& reference, int x, int y, int w, int h)
{
    if (frame.size() != reference.size() || frame.empty())
        return 0;
    int count = 0;
    for (int py = y * g_fScreenRate_y; py < (y + h) * g_fScreenRate_y; ++py)
        for (int px = x * g_fScreenRate_x; px < (x + w) * g_fScreenRate_x; ++px)
        {
            const std::size_t i = 3 * (static_cast<std::size_t>(py) * WindowWidth + px);
            count += (std::abs(int(frame[i]) - reference[i]) + std::abs(int(frame[i+1]) - reference[i+1]) +
                      std::abs(int(frame[i+2]) - reference[i+2])) > 24;
        }
    return count;
}

bool TestTarget(CNewUIInventoryCtrl& source, CNewUIInventoryCtrl& dest, ITEM* item, const ITEM_ATTRIBUTE& attr,
                int x = DestX, int y = SourceY)
{
    if (!CNewUIInventoryCtrl::CreatePickedItem(&source, item))
        return false;
    auto* picked = CNewUIInventoryCtrl::GetPickedItem();
    RECT bounds{};
    dest.GetRect(bounds);
    const auto layout = Layout(x);
    const int dragCenter = static_cast<int>(std::lround(layout.W((attr.Width - 1) * Cell * 0.5f)));
    bool ok = bounds.left == layout.TextX(x) && bounds.right == layout.TextX(x + Cols * Cell) &&
              bounds.top == y && bounds.bottom == y + Rows * Cell;
    for (int col = 0; col < Cols; ++col)
    {
        for (int row = 0; row < Rows; ++row)
        {
            MouseX = layout.TextX(x + col * Cell) + dragCenter;
            MouseY = bounds.top + row * Cell + ((attr.Height - 1) * Cell) / 2 + 1;
            int foundCol = -1, foundRow = -1;
            const bool expected = col + attr.Width <= Cols && row + attr.Height <= Rows;
            ok &= picked->GetTargetPos(&dest, foundCol, foundRow) && foundCol == col && foundRow == row &&
                  dest.CanMove(col, row, item) == expected;
        }
    }
    for (int edge : {bounds.left - 1, bounds.right})
    {
        MouseX = edge + dragCenter;
        MouseY = bounds.top + ((attr.Height - 1) * Cell) / 2;
        int col = 0, row = 0;
        ok &= !picked->GetTargetPos(&dest, col, row);
    }
    CNewUIInventoryCtrl::DeletePickedItem();
    MouseX = MouseY = 0;
    return ok;
}

int DragPixels(CNewUIInventoryCtrl& source, CNewUIInventoryCtrl& destination, CNewUIManager& ui,
               ITEM* item, const ITEM_ATTRIBUTE& attr, const Frame& reference, int col)
{
    const auto layout = Layout(DestX);
    const int x = DestX + col * Cell, y = SourceY + 2 * Cell;
    MouseX = layout.TextX(x) + static_cast<int>(std::lround(layout.W((attr.Width - 1) * Cell * 0.5f))) + 1;
    MouseY = y + ((attr.Height - 1) * Cell) / 2 + 1;
    if (!CNewUIInventoryCtrl::CreatePickedItem(&source, item))
        return 0;
    const auto frame = Draw(source, destination, ui, true);
    const int width = std::min<int>(attr.Width, Cols - col) * Cell;
    const int pixels = ChangedIn(frame, reference, layout.TextX(x), y, layout.TextWidth(width), Cell * attr.Height);
    CNewUIInventoryCtrl::DeletePickedItem();
    MouseX = MouseY = 0;
    return pixels;
}

}

int RunInventoryFramebufferProof()
{
    if (std::getenv("MU_GUILD_FRAME_PROOF"))
    {
        extern int RunGuildFramebufferProof();
        return RunGuildFramebufferProof();
    }
    g_bWndActive = true;
    WebzenScene(g_hDC);
    if (SceneFlag != LOG_IN_SCENE)
        return 61;
    SceneFlag = MAIN_SCENE;
    CNewUIManager ui;
    CNewUI3DRenderMng cameras;
    CNewUIInventoryCtrl source, destination;
    if (!cameras.Create(&ui) ||
        !source.Create(STORAGE_TYPE::INVENTORY, &cameras, g_pNewItemMng, nullptr, SourceX, SourceY, Cols, Rows) ||
        !destination.Create(STORAGE_TYPE::INVENTORY, &cameras, g_pNewItemMng, nullptr, DestX, SourceY, Cols, Rows))
        return 62;
    source.SetPanelRightEdge(SourceX - 15 + PanelWidth);
    destination.SetPanelRightEdge(DestX - 15 + PanelWidth);
    source.ShowInventory();
    destination.ShowInventory();
    for (DWORD camera = INTERFACE_3DRENDERING_CAMERA_BEGIN; camera < INTERFACE_3DRENDERING_CAMERA_END; ++camera)
        ui.ShowInterface(camera);

    constexpr int sword = ITEM_SWORD + 9, potion = ITEM_POTION + 1;
    // Open-source asset checkout ships JSON item metadata instead of Item_Eng.bmd.
    // Seed just the two fixture dimensions from Group00_Sword and Group14_Potion.
    ItemAttribute[sword].Width = 2;
    ItemAttribute[sword].Height = 3;
    ItemAttribute[potion].Width = 1;
    ItemAttribute[potion].Height = 1;
    if (!source.AddItem(1, 1, sword / MAX_ITEM_INDEX, sword % MAX_ITEM_INDEX, 0, 255) ||
        !source.AddItem(5, 1, potion / MAX_ITEM_INDEX, potion % MAX_ITEM_INDEX, 0, 30))
        return 63;
    auto* item = source.FindItem(1, 1);
    if (!item || item->Type != sword)
        return 64;
    const auto& attr = ItemAttribute[sword];
    if (attr.Width * attr.Height <= 1 || !TestTarget(source, destination, item, attr))
        return 65;

    {
        CNewUIMyInventory player;
        const int playerX = static_cast<int>(GetScreenWidth()) - PanelWidth;
        if (!player.Create(&ui, &cameras, playerX, 0))
            return 71;
        const auto playerLayout = Layout(playerX + 15);
        const auto weapon = player.GetEquipmentSlotRect(EQUIPMENT_WEAPON_RIGHT);
        if (weapon.left != playerLayout.TextX(playerX + 16) ||
            weapon.right != playerLayout.TextX(playerX + 58) || weapon.top != 87 || weapon.bottom != 149 ||
            player.GetEquipmentSlotAt(weapon.left, weapon.top) != EQUIPMENT_WEAPON_RIGHT ||
            player.GetEquipmentSlotAt(weapon.right - 1, weapon.bottom - 1) != EQUIPMENT_WEAPON_RIGHT ||
            player.GetEquipmentSlotAt(weapon.left - 1, weapon.top) == EQUIPMENT_WEAPON_RIGHT ||
            player.GetEquipmentSlotAt(weapon.right, weapon.top) == EQUIPMENT_WEAPON_RIGHT ||
            player.GetEquipmentSlotAt(weapon.left, weapon.bottom) == EQUIPMENT_WEAPON_RIGHT)
            return 72;
        RECT playerGrid{};
        player.GetInventoryCtrl()->GetRect(playerGrid);
        if (playerGrid.left != playerLayout.TextX(playerX + 15) ||
            playerGrid.right != playerLayout.TextX(playerX + 15 + Cols * Cell) ||
            playerGrid.top != 200 || playerGrid.bottom != 200 + Rows * Cell)
            return 73;
        if (!TestTarget(source, *player.GetInventoryCtrl(), item, attr, playerX + 15, 200))
            return 74;
    }

    const auto grid = Draw(source, destination, ui, false);
    const auto frame = Draw(source, destination, ui, true);
    const auto layout = Layout(SourceX);
    const int modelLeft = layout.TextX(SourceX + Cell), itemWidth = layout.TextWidth(Cell * attr.Width);
    const int potionLeft = layout.TextX(SourceX + 5 * Cell), potionWidth = layout.TextWidth(Cell);
    const int model = ChangedIn(frame, grid, modelLeft, SourceY + Cell, itemWidth, Cell * attr.Height);
    const int count = ChangedIn(frame, grid, potionLeft, SourceY + Cell, potionWidth, Cell);
    std::fprintf(stderr, "inventory viewport=%ux%u sword=%dx%d modelPixels=%d potionPixels=%d\n",
                 WindowWidth, WindowHeight, attr.Width, attr.Height, model, count);
    const int insideDrag = DragPixels(source, destination, ui, item, attr, frame, 2);
    const int edgeDrag = DragPixels(source, destination, ui, item, attr, frame, Cols - 1);
    std::fprintf(stderr, "inventory dragPixels=%d edgeDragPixels=%d\n", insideDrag, edgeDrag);
    if (model < 16 || count < 16 || insideDrag < 16 || edgeDrag < 16)
        return 66;
    std::ofstream out("inventory.ppm", std::ios::binary);
    out << "P6\n" << WindowWidth << " " << WindowHeight << "\n255\n";
    out.write(reinterpret_cast<const char*>(frame.data()), frame.size());
    return out.good() ? 0 : 67;
}
