// Purpose: render inventory and item information; dispatch inventory UI actions.
// Start here: RenderItemInfo, RenderRepairInfo and SendRequestUse.
// Zen display and repair pricing live in InventoryItemPricing.cpp.
// Eligibility, trade and disposal rules live in InventoryItemEligibility.cpp.
// Tooltips: InventoryTooltipPresentation.cpp. Inventory item thumbnails: InventoryPreview3D.cpp.
// Invariant: item identity, player/server price authority and UI ordering remain unchanged.

#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/SoloItemSheet.h"
#include "stdafx.h"
#include "Engine/Object/InventoryItemIdentity.h"
#include "Engine/Object/AfterImageAndLabelCache.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Platform/BundledFonts.h"
#include "UI/Items/TooltipRows.h"
#include "Data/GameConfig/GameConfig.h"
#include "UI/Legacy/UIManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/RHI/RHI.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Core/Input/GamepadService.h"
#include "Core/Platform/PlatformDetect.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Scenes/SceneCore.h"

#include "Core/Utilities/Debouncer.h"
#include "GameLogic/Quests/CSQuest.h"
#include "App/Platform/Windows/Local.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Character/CSParts.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Items/MixMgr.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/PortalMgr.h"
#include "UI/NewUI/NewUISystem.h"
#include "Network/Server/ServerListManager.h"
#include <algorithm>
#include <array>
#include <time.h>
#include <unordered_map>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"


extern CUITextInputBox* g_pSingleTextInputBox;
extern int              g_iChatInputType;
extern CUIGuildListBox* g_pGuildListBox;

int g_nTaxRate      = 0;
int g_nChaosTaxRate = 0;

wchar_t      g_GuildNotice[3][128];
GUILD_LIST_t GuildList[MAX_GUILDS];
int          g_nGuildMemberCount = 0;
int          GuildTotalScore     = 0;
int          GuildPlayerKey      = 0;
int          SelectMarkColor     = 0;
MARK_t       GuildMark[MAX_MARKS];

PARTY_t Party[MAX_PARTYS];
int     PartyNumber = 0;
int     PartyKey    = 0;

ITEM_t Items[MAX_ITEMS];
ITEM   PickItem;
ITEM   TargetItem;

ITEM    Inventory[MAX_INVENTORY];
ITEM    InventoryExt[MAX_INVENTORY_EXT];
ITEM    ShopInventory[MAX_SHOP_INVENTORY];
ITEM    g_PersonalShopInven[MAX_PERSONALSHOP_INVEN];
ITEM    g_PersonalShopBackup[MAX_PERSONALSHOP_INVEN];
bool    g_bEnablePersonalShop                    = false;
int     g_iPShopWndType                          = PSHOPWNDTYPE_NONE;
POINT   g_ptPersonalShop                         = {0, 0};
int     g_iPersonalShopMsgType                   = 0;
wchar_t g_szPersonalShopTitle[MAX_SHOPTITLE + 1] = {
    0,
};

CHARACTER g_PersonalShopSeller;
bool      g_bIsTooltipOn = false;

int   CheckSkill     = -1;
ITEM* CheckInventory = NULL;

bool  EquipmentSuccess = false;
bool  CheckShop;
int   CheckX;
int   CheckY;
ITEM* SrcInventory;
int   SrcInventoryIndex;
int   DstInventoryIndex;

int AllRepairGold   = 0;
int StorageGoldFlag = 0;

int ListCount     = 0;
int GuildListPage = 0;

int   g_bEventChipDialogEnable = EVENT_NONE;
int   g_shEventChipCount       = 0;
short g_shMutoNumber[3]        = {-1, -1, -1};

bool    g_bServerDivisionAccept = false;
wchar_t g_strGiftName[64];

bool RepairShop   = false;
int  RepairEnable = 0;
int  AskYesOrNo   = 0;

char OkYesOrNo = -1;

int     g_iKeyPadEnable    = 0;
WORD    g_wStoragePassword = 0;
short   g_nKeyPadMapping[10];
wchar_t g_lpszKeyPadInput[2][MAX_KEYPADINPUT + 1];

static const int DEFAULT_DEVILSQUARELEVEL[6][2]   = {{15, 130},  {131, 180}, {181, 230},
                                                     {231, 280}, {281, 330}, {331, 99999}};
static const int DARKCLASS_DEVILSQUARELEVEL[6][2] = {{15, 110},  {111, 160}, {161, 210},
                                                     {211, 260}, {261, 310}, {311, 99999}};
int              g_iDevilSquareLevel[6][2];


BYTE BuyItem[4];

static int iStateNum = 4;

// ※

static bool IsDivineArchangelWeaponModel(int modelType)
{
    return modelType == MODEL_DIVINE_STAFF_OF_ARCHANGEL || modelType == MODEL_DIVINE_STICK_OF_ARCHANGEL ||
           modelType == MODEL_DIVINE_SWORD_OF_ARCHANGEL || modelType == MODEL_DIVINE_CB_OF_ARCHANGEL ||
           modelType == MODEL_DIVINE_SCEPTER_OF_ARCHANGEL;
}

#ifdef _PVP_ADD_MOVE_SCROLL
extern CMurdererMove g_MurdererMove;
#endif  // _PVP_ADD_MOVE_SCROLL

int getLevelGeneration(int level, unsigned int* color)
{
    int lvl;
    if (level >= 300)
    {
        lvl    = 300;
        *color = (255 << 24) + (255 << 16) + (153 << 8) + (255);
    }
    else if (level >= 200)
    {
        lvl    = 200;
        *color = (255 << 24) + (255 << 16) + (230 << 8) + (210);
    }
    else if (level >= 100)
    {
        lvl    = 100;
        *color = (255 << 24) + (24 << 16) + (201 << 8) + (0);
    }
    else if (level >= 50)
    {
        lvl    = 50;
        *color = (255 << 24) + (0 << 16) + (150 << 8) + (255);
    }
    else
    {
        lvl    = 10;
        *color = (255 << 24) + (0 << 16) + (0 << 8) + (255);
    }
    return lvl;
}

wchar_t TextList[50][100];
int     TextListColor[50];
int     TextBold[50];
SIZE    Size[50];

static void ApplyLegacyInventoryRowColor(int i)
{
    g_pRenderText->SetTextColor(0xffffffff);

    switch (TextListColor[i])
    {
        case TEXT_COLOR_WHITE:
        case TEXT_COLOR_DARKRED:
        case TEXT_COLOR_DARKBLUE:
        case TEXT_COLOR_DARKYELLOW:
            glColor3f(1.f, 1.f, 1.f);
            break;
        case TEXT_COLOR_BLUE:
            glColor3f(0.5f, 0.7f, 1.f);
            break;
        case TEXT_COLOR_GRAY:
            glColor3f(0.4f, 0.4f, 0.4f);
            break;
        case TEXT_COLOR_GREEN_BLUE:
            glColor3f(1.f, 1.f, 1.f);
            break;
        case TEXT_COLOR_RED:
            glColor3f(1.f, 0.2f, 0.1f);
            break;
        case TEXT_COLOR_YELLOW:
            glColor3f(1.f, 0.8f, 0.1f);
            break;
        case TEXT_COLOR_GREEN:
            glColor3f(0.1f, 1.f, 0.5f);
            break;
        case TEXT_COLOR_PURPLE:
            glColor3f(1.f, 0.1f, 1.f);
            break;
    }
    if (TEXT_COLOR_DARKRED == TextListColor[i])
    {
        g_pRenderText->SetBgColor(160, 0, 0, 255);
    }
    else if (TEXT_COLOR_DARKBLUE == TextListColor[i])
    {
        g_pRenderText->SetBgColor(0, 0, 160, 255);
    }
    else if (TEXT_COLOR_DARKYELLOW == TextListColor[i])
    {
        g_pRenderText->SetBgColor(160, 102, 0, 255);
    }
    else if (TEXT_COLOR_GREEN_BLUE == TextListColor[i])
    {
        g_pRenderText->SetTextColor(0, 255, 0, 255);
        g_pRenderText->SetBgColor(60, 60, 200, 255);
    }
    else
    {
        g_pRenderText->SetBgColor(0, 0, 0, 0);
    }
}

int RenderTextList(int sx, int sy, int TextNum, int Tab, int iSort = RT3_SORT_CENTER)
{
    TextNum       = std::clamp(TextNum, 0, static_cast<int>(std::size(TextList)));
    int TextWidth = 0;
    float fsy       = sy;
    for (int i = 0; i < TextNum; i++)
    {
        if (TextBold[i])
        {
            g_pRenderText->SetFont(g_hFontBold);
        }
        else
        {
            g_pRenderText->SetFont(g_hFont);
        }

        MuGameTextExtent(g_pRenderText->GetFontDC(), TextList[i], lstrlen(TextList[i]), &Size[i]);

        if (TextWidth < Size[i].cx)
        {
            TextWidth = Size[i].cx;
        }
    }

    if (Tab == 0)
    {
        sx -= (TextWidth + Tab) * REFERENCE_WIDTH / WindowWidth / 2;
    }

    for (int i = 0; i < TextNum; i++)
    {
        ApplyLegacyInventoryRowColor(i);

        if (TextBold[i])
        {
            g_pRenderText->SetFont(g_hFontBold);
        }
        else
        {
            g_pRenderText->SetFont(g_hFont);
        }
        SIZE TextSize;
        g_pRenderText->RenderText(sx, fsy, TextList[i], TextWidth + Tab, 0, iSort, &TextSize);
        fsy += TextSize.cy;
    }
    return TextWidth + Tab;
}

namespace
{
const auto& TooltipRows(int count, int width)
{
    using namespace UI::Items::Tooltip;
    static thread_local WrappedRows wrapped;
    std::array<SourceRow, std::size(TextList)> source{};
    int n = 0;
    for (; n < count && TextList[n][0] != L'\0'; ++n)
        source[n] = {TextList[n], TextListColor[n], TextBold[n] != 0};
    g_pRenderText->SetFont(g_hFont);
    const int body = MuSelectedLabelFont(g_pRenderText->GetFontDC()).height;
    g_pRenderText->SetFont(g_hFontBold);
    const int heading = MuSelectedLabelFont(g_pRenderText->GetFontDC()).height;
    return wrapped.Get({source.data(), static_cast<std::size_t>(n)}, width, body, heading, mu::pixel::Revision());

}
}

static void MeasureTooltipCells(const wchar_t* text, SIZE& TextSize, std::array<int, 4>& maxColWidthPx,
                                int& numTableCols)
{
    TextSize = {0, 0};
    const wchar_t* start  = text;
    int            colIdx = 0;
    while (*start != L'\0' && colIdx < 4)
    {
        const wchar_t* tabPos = wcschr(start, L'\t');
        const int      len    = tabPos ? static_cast<int>(tabPos - start) : lstrlen(start);
        SIZE           cellSz = {0, 0};
        if (len > 0)
        {
            MuGameTextExtent(g_pRenderText->GetFontDC(), start, len, &cellSz);
        }
        else
        {
            MuGameTextExtent(g_pRenderText->GetFontDC(), L" ", 1, &cellSz);
            cellSz.cx = 0;
        }
        if (maxColWidthPx[colIdx] < cellSz.cx)
            maxColWidthPx[colIdx] = cellSz.cx;
        if (TextSize.cy < cellSz.cy)
            TextSize.cy = cellSz.cy;
        ++colIdx;
        if (!tabPos)
            break;
        start = tabPos + 1;
    }
    if (numTableCols < colIdx)
        numTableCols = colIdx;
}

static void MeasureTooltipRows(const auto& rows, int& TextNum, std::vector<float>& lineHeights,
                               float& fWidth, float& fHeight, int& numTableCols, std::array<int, 4>& maxColWidthPx)
{
    SIZE TextSize{};
    for (int i = 0; i < TextNum; ++i)
    {
        if (rows[i].text.c_str()[0] == '\0')
        {
            TextNum = i;
            break;
        }

        g_pRenderText->SetFont(rows[i].bold ? g_hFontBold : g_hFont);
        if (wcschr(rows[i].text.c_str(), L'\t') != nullptr)
        {
            MeasureTooltipCells(rows[i].text.c_str(), TextSize, maxColWidthPx, numTableCols);
        }
        else
        {
            const wchar_t* rowText = rows[i].text.c_str();
            const int rowLength = lstrlen(rowText);
            MuGameTextExtent(g_pRenderText->GetFontDC(), rowText, rowLength, &TextSize);
            if (fWidth < TextSize.cx)
                fWidth = TextSize.cx;
        }

        constexpr float lineSpacing    = 1.1f;
        const float     heightFraction = rows[i].text.c_str()[0] == L'\n' ? 0.5f : 1.f;
        lineHeights[i]                 = TextSize.cy / g_fScreenRate_y * heightFraction * lineSpacing;
        fHeight += lineHeights[i];
    }
}

static bool ApplyTooltipRowColors(int color)
{
    g_pRenderText->SetTextColor(0xffffffff);
    switch (color)
    {
        case TEXT_COLOR_WHITE:
        case TEXT_COLOR_DARKRED:
        case TEXT_COLOR_DARKBLUE:
        case TEXT_COLOR_DARKYELLOW:
            glColor3f(1.f, 1.f, 1.f);
            break;
        case TEXT_COLOR_BLUE:
            glColor3f(0.5f, 0.7f, 1.f);
            break;
        case TEXT_COLOR_GRAY:
            glColor3f(0.4f, 0.4f, 0.4f);
            break;
        case TEXT_COLOR_GREEN_BLUE:
            glColor3f(1.f, 1.f, 1.f);
            break;
        case TEXT_COLOR_RED:
            glColor3f(1.f, 0.2f, 0.1f);
            break;
        case TEXT_COLOR_YELLOW:
            glColor3f(1.f, 0.8f, 0.1f);
            break;
        case TEXT_COLOR_GREEN:
            glColor3f(0.1f, 1.f, 0.5f);
            break;
        case TEXT_COLOR_PURPLE:
            glColor3f(1.f, 0.1f, 1.f);
            break;
        case TEXT_COLOR_REDPURPLE:
            glColor3f(0.8f, 0.5f, 0.8f);
            break;
        case TEXT_COLOR_VIOLET:
            glColor3f(0.7f, 0.4f, 1.0f);
            break;
        case TEXT_COLOR_ORANGE:
            glColor3f(0.9f, 0.42f, 0.04f);
            break;
    }
    bool hasRowBg = false;
    if (TEXT_COLOR_DARKRED == color)
    {
        g_pRenderText->SetBgColor(160, 0, 0, 255);
        hasRowBg = true;
    }
    else if (TEXT_COLOR_DARKBLUE == color)
    {
        g_pRenderText->SetBgColor(0, 0, 160, 255);
        hasRowBg = true;
    }
    else if (TEXT_COLOR_DARKYELLOW == color)
    {
        g_pRenderText->SetBgColor(160, 102, 0, 255);
        hasRowBg = true;
    }
    else if (TEXT_COLOR_GREEN_BLUE == color)
    {
        g_pRenderText->SetBgColor(60, 60, 200, 255);
        g_pRenderText->SetTextColor(0, 255, 0, 255);
        hasRowBg = true;
    }
    else
    {
        g_pRenderText->SetBgColor(0);
    }
    return hasRowBg;
}

static void DrawTooltipTableCells(const wchar_t* start, float colX, float fsy, int numTableCols,
                                  const std::array<float, 4>& colWidthVirt, float colGapVirt, float lineHeight)
{
    SIZE TextSize{};
    int            colIdx = 0;
    while (*start != L'\0' && colIdx < numTableCols)
    {
        const wchar_t* tabPos = wcschr(start, L'\t');
        const int      len    = tabPos ? static_cast<int>(tabPos - start) : lstrlen(start);
        wchar_t        cellBuf[128]{};
        if (len > 0)
        {
            wcsncpy_s(cellBuf, start, std::min<size_t>(len, std::size(cellBuf) - 1));
            const float cellHeight = std::max(1.f, lineHeight);
            g_pRenderText->RenderText(colX, fsy, cellBuf, colWidthVirt[colIdx], cellHeight,
                                      RT3_SORT_CENTER_FIT, &TextSize);
        }
        colX += colWidthVirt[colIdx] + colGapVirt;
        ++colIdx;
        if (!tabPos)
            break;
        start = tabPos + 1;
    }
}

static void DrawTooltipTableRow(const wchar_t* text, float fsx, float fsy, float fWidth, bool hasRowBg,
                                int numTableCols, const std::array<int, 4>& maxColWidthPx, float lineHeight)
{
    SIZE TextSize{};
    if (hasRowBg)
    {
        g_pRenderText->RenderText(fsx, fsy, L" ", (fWidth - 2), 0, RT3_SORT_LEFT, &TextSize);
        g_pRenderText->SetBgColor(0);
    }
    const float                  colGapVirt     = 14.0f;
    float                        totalTableVirt = (numTableCols - 1) * colGapVirt;
    std::array<float, 4>  colWidthVirt{};
    for (int c = 0; c < numTableCols; ++c)
    {
        colWidthVirt[c] = maxColWidthPx[c] / g_fScreenRate_x;
        totalTableVirt += colWidthVirt[c];
    }
    const float available = fWidth - 2.f;
    const float gaps = (numTableCols - 1) * colGapVirt;
    const float availableContentWidth = std::max(1.f, available - gaps);
    const float unscaledContentWidth = std::max(1.f, totalTableVirt - gaps);
    const float ratio = std::min(1.f, availableContentWidth / unscaledContentWidth);
    for (int c = 0; c < numTableCols; ++c) colWidthVirt[c] *= ratio;
    totalTableVirt = gaps + (totalTableVirt - gaps) * ratio;
    float colX = fsx + (available - totalTableVirt) * .5f;
    DrawTooltipTableCells(text, colX, fsy, numTableCols, colWidthVirt, colGapVirt, lineHeight);
}

static void DrawTooltipRows(const auto& rows, int TextNum, const std::vector<float>& lineHeights,
                            float fsx, float fsy, float fWidth, float verticalFit, int iSort,
                            int numTableCols, const std::array<int, 4>& maxColWidthPx)
{
    for (int i = 0; i < TextNum; i++)
    {
        if (rows[i].bold)
        {
            g_pRenderText->SetFont(g_hFontBold);
        }
        else
        {
            g_pRenderText->SetFont(g_hFont);
        }

        if (rows[i].text.c_str()[0] == 0x0a || (rows[i].text.c_str()[0] == ' ' && rows[i].text.c_str()[1] == 0x00))
        {
            fsy += lineHeights[i];
            continue;
        }
        else
        {
            const bool hasRowBg = ApplyTooltipRowColors(rows[i].color);
            SIZE TextSize;
            if (wcschr(rows[i].text.c_str(), L'\t') != nullptr && numTableCols > 1)
            {
                DrawTooltipTableRow(rows[i].text.c_str(), fsx, fsy, fWidth, hasRowBg,
                                    numTableCols, maxColWidthPx, lineHeights[i]);
            }
            else
            {
                int align = iSort;
                if (!(verticalFit >= 1.f))
                    align = iSort == RT3_SORT_LEFT ? RT3_SORT_LEFT_FIT : RT3_SORT_CENTER_FIT;
                g_pRenderText->RenderText(fsx, fsy, rows[i].text.c_str(), fWidth - 2,
                                          std::max(1.f, lineHeights[i]), align, &TextSize);
            }
        }
        fsy += lineHeights[i];
    }
}

static void DrawTooltipBackdrop(int iPos_x, float fsy, float fWidth, float fHeight)
{
    glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    RenderColor((float)iPos_x - 1, fsy - 1, (float)fWidth + 1, (float)1);
    RenderColor((float)iPos_x - 1, fsy - 1, (float)1, (float)fHeight + 1);
    RenderColor((float)iPos_x - 1 + fWidth + 1, (float)fsy - 1, (float)1, (float)fHeight + 1);
    RenderColor((float)iPos_x - 1, fsy - 1 + fHeight + 1, (float)fWidth + 2, (float)1);

    glColor4f(0.0f, 0.0f, 0.0f, 0.8f);
    RenderColor((float)iPos_x, fsy, (float)fWidth, (float)fHeight);
    EnableTexture2D();
}

void RenderTipTextList(const int sx, const int sy, int TextNum, int Tab, int iSort, int iRenderPoint, BOOL bUseBG)
{
    TextNum                                         = std::clamp(TextNum, 0, static_cast<int>(std::size(TextList)));
    constexpr float readableWidth = 280.f; // authored units, not stretched wide-screen units
    const float uniform = std::min(g_fScreenRate_x, g_fScreenRate_y);
    const int budget = std::max(1, int(std::min((REFERENCE_WIDTH - 16.f) * g_fScreenRate_x,
                                    Tab > 0 ? Tab * 2.f : readableWidth * uniform)));
    const auto& rows = TooltipRows(TextNum, budget);
    TextNum = static_cast<int>(rows.size());
    static thread_local std::vector<float> lineHeights;
    lineHeights.resize(rows.size());
    float                                  fWidth       = 0;
    float                                  fHeight      = 0;
    constexpr int                          kMaxCols     = 4;
    int                                    numTableCols = 0;
    std::array<int, kMaxCols>              maxColWidthPx{};

    MeasureTooltipRows(rows, TextNum, lineHeights, fWidth, fHeight, numTableCols, maxColWidthPx);

    const int colGapPx = static_cast<int>(14.0f * g_fScreenRate_x);
    if (numTableCols > 1)
    {
        int tableRowPx = (numTableCols - 1) * colGapPx;
        for (int c = 0; c < numTableCols; ++c)
            tableRowPx += maxColWidthPx[c];
        if (fWidth < tableRowPx)
            fWidth = static_cast<float>(tableRowPx);
    }

    EnableAlphaTest();
    fWidth /= g_fScreenRate_x;
    if (Tab > 0)
        fWidth = Tab / g_fScreenRate_x * 2;
    fWidth = std::clamp(fWidth + 10.f, 10.f, float(REFERENCE_WIDTH - 6));
    // Extremely long lists use each line's native fit role; the panel itself never
    // leaves the drawable area, even when anchored against the bottom/right edge.
    const float verticalFit = std::min(1.f, float(REFERENCE_HEIGHT - 6) / std::max(1.f, fHeight));
    if (verticalFit < 1.f)
    {
        fHeight *= verticalFit;
        for (auto& height : lineHeights) height *= verticalFit;
    }
    int iPos_x = sx - fWidth / 2;
    if (iPos_x < 2)
        iPos_x = 2;
    if (iPos_x + fWidth > (int)WindowWidth / g_fScreenRate_x - 2)
    {
        iPos_x = ((int)WindowWidth) / g_fScreenRate_x - fWidth - 2;
    }

    float fsx = iPos_x + 1;
    float fsy = 0.f;

    switch (iRenderPoint)
    {
        case STRP_BOTTOMCENTER: {
            fsy = sy - fHeight;
        }
        break;
        default: {
            fsy = sy;
        }
        break;
    }

    fsy = std::clamp(fsy, 2.f, std::max(2.f, REFERENCE_HEIGHT - fHeight - 3.f));
    if (bUseBG == TRUE && TextNum > 0)
        DrawTooltipBackdrop(iPos_x, fsy, fWidth, fHeight);

    DrawTooltipRows(rows, TextNum, lineHeights, fsx, fsy, fWidth, verticalFit, iSort, numTableCols, maxColWidthPx);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    DisableAlphaBlend();
}

void SendRequestUse(int Index, int Target, bool addPoints, bool manual)
{
    const auto feedback = [manual](Core::Haptics::HapticEvent cue) {
        if (MU_PLATFORM_DESKTOP && manual)
            Core::Input::GamepadService::Instance().PublishHaptic(cue, static_cast<double>(SDL_GetTicks()));
    };
    if (!IsCanUseItem())
    {
        feedback(Core::Haptics::HapticEvent::OperationFailed);
        g_pSystemLogBox->AddText(I18N::Game::YouCannotUseYourItemsWhileUsingTheVaultOrWhileTrading,
                                 SEASON3B::TYPE_ERROR_MESSAGE);
        return;
    }
    if (EnableUse > 0)
    {
        return;
    }

    EnableUse = 10;
    SocketClient->ToGameServer()->SendConsumeItemRequest(Index, Target,
                                                         addPoints ? FruitUsage::AddPoints : FruitUsage::RemovePoints);
    feedback(Core::Haptics::HapticEvent::ItemUseRequested); // intent, not a server success
    g_ConsoleDebug->Write(MCD_SEND, L"0x26 [SendRequestUse(%d)]", Index);
}

bool SendRequestEquipmentItem(STORAGE_TYPE iSrcType, int iSrcIndex, ITEM* pItem, STORAGE_TYPE iDstType, int iDstIndex)
{
    if (EquipmentItem || NULL == pItem)
        return false;

    EquipmentItem = true;

    BYTE splitType;
    if (pItem->option_380)
    {
        splitType = ((BYTE)(pItem->Type >> 5) & 240) | 0x08;
    }
    else
        splitType = ((BYTE)(pItem->Type >> 5) & 240);

    if (pItem->bPeriodItem == true)
    {
        splitType |= 0x02;
    }

    if (pItem->bExpiredPeriod == true)
    {
        splitType |= 0x04;
    }

    BYTE spareBits;
    if (g_SocketItemMgr.IsSocketItem(pItem))
    {
        spareBits = pItem->SocketSeedSetOption;
    }
    else
    {
        spareBits = (((BYTE)pItem->Jewel_Of_Harmony_Option) << 4) + ((BYTE)pItem->Jewel_Of_Harmony_OptionLevel);
    }

    SocketClient->ToGameServer()->SendItemMoveRequestExtended(static_cast<ItemStorageKind>(iSrcType), iSrcIndex,
                                                              static_cast<ItemStorageKind>(iDstType), iDstIndex);

    g_ConsoleDebug->Write(MCD_SEND, L"0x24 [SendRequestEquipmentItem(%d %d %d %d %d %d %d)]", iSrcIndex, iDstIndex,
                          iSrcType, iDstType, (pItem->Type & 0x1FFF), (BYTE)(pItem->Level), (BYTE)(pItem->Durability));

    return true;
}

bool IsCanUseItem()
{
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE) || g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_TRADE))
    {
        return false;
    }
    else
    {
        return true;
    }
}

bool IsCanTrade()
{
    if (g_pUIManager->IsOpen(INTERFACE_PERSONALSHOPSALE) || g_pUIManager->IsOpen(INTERFACE_PERSONALSHOPPURCHASE))
    {
        return false;
    }
    return true;
}

int TextNum = 0;
int SkipNum = 0;

bool IsRequireClassRenderItem(const short sType)
{
    if (sType == ITEM_WEAPON_OF_ARCHANGEL || sType == ITEM_ARMOR_OF_GUARDSMAN || sType == ITEM_WING + 26 ||
        (sType >= ITEM_PACKED_JEWEL_OF_BLESS && sType <= ITEM_PACKED_JEWEL_OF_SOUL) ||
        (sType >= ITEM_HELPER + 43 && sType <= ITEM_HELPER + 45) || sType == ITEM_TRANSFORMATION_RING ||
        (sType >= ITEM_ELITE_TRANSFER_SKELETON_RING && sType <= ITEM_GAME_MASTER_TRANSFORMATION_RING) ||
        sType == ITEM_HORN_OF_FENRIR || sType == ITEM_JEWEL_OF_CHAOS || sType == ITEM_RED_RIBBON_BOX ||
        sType == ITEM_GREEN_RIBBON_BOX || sType == ITEM_BLUE_RIBBON_BOX)
    {
        return false;
    }

    if ((sType >= ITEM_HELPER + 43 && sType <= ITEM_HELPER + 45) ||
        (sType >= ITEM_HELPER + 46 && sType <= ITEM_HELPER + 48) ||
        (sType >= ITEM_HELPER + 125 && sType <= ITEM_HELPER + 127) || (sType == ITEM_POTION + 54) ||
        (sType >= ITEM_POTION + 58 && sType <= ITEM_POTION + 62) || (sType == ITEM_POTION + 53) ||
        (sType >= ITEM_POTION + 70 && sType <= ITEM_POTION + 71) ||
        (sType >= ITEM_POTION + 72 && sType <= ITEM_POTION + 77) ||
        (sType >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN && sType <= ITEM_TYPE_CHARM_MIXWING + EWS_END) ||
        (sType == ITEM_HELPER + 59) || (sType >= ITEM_HELPER + 54 && sType <= ITEM_HELPER + 58) ||
        (sType >= ITEM_POTION + 78 && sType <= ITEM_POTION + 82) || (sType == ITEM_HELPER + 60) ||
        (sType == ITEM_HELPER + 61) || (sType == ITEM_POTION + 91) || (sType == ITEM_POTION + 94) ||
        (sType >= ITEM_POTION + 92 && sType <= ITEM_POTION + 93) || (sType == ITEM_POTION + 95) ||
        (sType >= ITEM_HELPER + 62 && sType <= ITEM_HELPER + 63) ||
        (sType >= ITEM_POTION + 97 && sType <= ITEM_POTION + 98) || (sType == ITEM_POTION + 96) ||
        (sType == ITEM_DEMON || sType == ITEM_SPIRIT_OF_GUARDIAN) || (sType == ITEM_PET_RUDOLF) ||
        (sType == ITEM_SNOWMAN_TRANSFORMATION_RING) || (sType == ITEM_PANDA_TRANSFORMATION_RING) ||
        (sType == ITEM_SKELETON_TRANSFORMATION_RING) || (sType == ITEM_HELPER + 69) || (sType == ITEM_HELPER + 70) ||
        (sType == ITEM_HELPER + 71 || sType == ITEM_HELPER + 72 || sType == ITEM_HELPER + 73 ||
         sType == ITEM_HELPER + 74 || sType == ITEM_HELPER + 75) ||
        (sType == ITEM_PET_PANDA) || (sType == ITEM_PET_UNICORN) || sType == ITEM_HELPER + 81 ||
        sType == ITEM_HELPER + 82 || sType == ITEM_HELPER + 93 || sType == ITEM_HELPER + 94 ||
        sType == ITEM_HELPER + 121 || (sType >= ITEM_POTION + 145 && sType <= ITEM_POTION + 150)
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || g_pMyInventory->IsInvenItem(sType)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (sType == ITEM_POTION + 133))
    {
        return false;
    }

    return true;
}

static const wchar_t* RequiredClassLabel(int family, int step)
{
    switch (family)
    {
        case CLASS_WIZARD:
            if (step == 1) return I18N::Game::DarkWizard;
            if (step == 2) return I18N::Game::SoulMaster;
            if (step == 3) return I18N::Game::GrandMaster;
            return nullptr;
        case CLASS_KNIGHT:
            if (step == 1) return I18N::Game::DarkKnight;
            if (step == 2) return I18N::Game::BladeKnight;
            if (step == 3) return I18N::Game::BladeMaster;
            return nullptr;
        case CLASS_ELF:
            if (step == 1) return I18N::Game::Elf;
            if (step == 2) return I18N::Game::MuseElf;
            if (step == 3) return I18N::Game::HighElf;
            return nullptr;
        case CLASS_DARK:
            if (step == 1) return I18N::Game::MagicGladiator;
            if (step == 3) return I18N::Game::DualMaster;
            return nullptr;
        case CLASS_DARK_LORD:
            if (step == 1) return I18N::Game::DarkLord;
            if (step == 3) return I18N::Game::LordEmperor;
            return nullptr;
        case CLASS_SUMMONER:
            if (step == 1) return I18N::Game::Summoner;
            if (step == 2) return I18N::Game::BloodySummoner;
            if (step == 3) return I18N::Game::DimensionMaster;
            return nullptr;
        case CLASS_RAGEFIGHTER:
            if (step == 1) return I18N::Game::RageFighter;
            if (step == 3) return I18N::Game::FistMaster;
            return nullptr;
        default: return nullptr;
    }
}

static bool HasClassRequirementRow(int family)
{
    switch (family)
    {
        case CLASS_WIZARD:
        case CLASS_KNIGHT:
        case CLASS_ELF:
        case CLASS_DARK:
        case CLASS_DARK_LORD:
        case CLASS_SUMMONER:
        case CLASS_RAGEFIGHTER:
            return true;
        default: return false;
    }
}

void RequireClass(ITEM_ATTRIBUTE* pItem, const ITEM* instance)
{
    if (pItem == NULL || TextNum < 0 || TextNum + 3 >= static_cast<int>(std::size(TextList)))
        return;
    const bool quoted = instance && instance->hasSoloQuote;
    const auto requirement = [&](int family) -> int {
        return quoted ? Network::SoloSheet::MinimumClassStep(instance->soloQuote[10], instance->soloQuote[11], family)
                      : pItem->RequireClass[family];
    };

    BYTE byFirstClass = gCharacterManager.GetBaseClass(Hero->Class);
    BYTE byStepClass  = gCharacterManager.GetStepClass(Hero->Class);

    int iTextColor = 0;

    TextListColor[TextNum + 2] = TextListColor[TextNum + 3] = TEXT_COLOR_WHITE;
    mu_swprintf(TextList[TextNum], L"\n");
    TextNum++;
    SkipNum++;

    int iCount = 0;
    for (int i = 0; i < MAX_CLASS; ++i)
    {
        if (requirement(i) == 1)
        {
            iCount++;
        }
    }
    if (iCount == MAX_CLASS)
        return;

    for (int i = 0; i < MAX_CLASS; ++i)
    {
        if (TextNum >= static_cast<int>(std::size(TextList)))
            break;

        const int byRequireClass = requirement(i);

        if (byRequireClass == 0)
            continue;

        if (i == byFirstClass && (quoted ? instance->soloQuote[9] != 0 : byRequireClass <= byStepClass))
        {
            iTextColor = TEXT_COLOR_WHITE;
        }
        else
        {
            iTextColor = TEXT_COLOR_DARKRED;
        }

        if (HasClassRequirementRow(i))
        {
            if (const auto* label = RequiredClassLabel(i, byRequireClass))
            {
                mu_swprintf(TextList[TextNum], I18N::Game::CanBeEquippedByS, label);
                TextListColor[TextNum] = iTextColor;
            }
            TextBold[TextNum] = false;
            ++TextNum;
        }
    }
}

const int iMaxLevel      = 15;
const int iMaxColumn     = 17;
int       g_iCurrentItem = -1;
int       g_iItemInfo[iMaxLevel + 1][iMaxColumn];

void RenderHelpLine(int iColumnType, const wchar_t* pPrintStyle, int& TabSpace, const wchar_t* pGapText, int Pos_y,
                    int iType)
{
    int iCurrMaxLevel = iMaxLevel;

    if (iType == 5)
        iCurrMaxLevel = 0;

    for (int Level = 0; Level <= iCurrMaxLevel; ++Level)
    {
        mu_swprintf(TextList[TextNum], pPrintStyle, g_iItemInfo[Level][iColumnType]);
        if (g_iItemInfo[Level][_COLUMN_TYPE_CAN_EQUIP] == TRUE)
        {
            TextListColor[Level] = TEXT_COLOR_WHITE;
        }
        else
        {
            TextListColor[Level] = TEXT_COLOR_RED;
        }
        TextBold[Level] = false;
        ++TextNum;
    }

    SIZE TextSize;
    RenderTipTextList(TabSpace, Pos_y, TextNum, 0, RT3_SORT_CENTER, FALSE);

    if (pGapText == NULL)
    {
        MuGameTextExtent(g_pRenderText->GetFontDC(), TextList[TextNum - 1], lstrlen(TextList[TextNum - 1]),
                             &TextSize);
    }
    else
    {
        MuGameTextExtent(g_pRenderText->GetFontDC(), pGapText, wcslen(pGapText), &TextSize);
    }
    TabSpace += int(TextSize.cx / g_fScreenRate_x);
    if (iType == 6)
    {
        TabSpace += 5;
    }
    TextNum -= iCurrMaxLevel + 1;
}

void RenderHelpCategory(int iColumnType, int Pos_x, int Pos_y)
{
    const wchar_t* pText = NULL;

    switch (iColumnType)
    {
        case _COLUMN_TYPE_LEVEL:
            pText = I18N::Game::LV;
            break;
        case _COLUMN_TYPE_ATTMIN:
        case _COLUMN_TYPE_ATTMAX:
            pText = I18N::Game::ATKDmg;
            break;
        case _COLUMN_TYPE_MAGIC:
            pText = I18N::Game::WIZDmg;
            break;
        case _COLUMN_TYPE_CURSE:
            pText = I18N::Game::Curse;
            break;
        case _COLUMN_TYPE_PET_ATTACK:
            pText = I18N::Game::Attack;
            break;
        case _COLUMN_TYPE_DEFENCE:
            pText = I18N::Game::DEF;
            break;
        case _COLUMN_TYPE_DEFRATE:
            pText = I18N::Game::DEFRate;
            break;
        case _COLUMN_TYPE_REQSTR:
            pText = I18N::Game::STR;
            break;
        case _COLUMN_TYPE_REQDEX:
            pText = I18N::Game::AGI;
            break;
        case _COLUMN_TYPE_REQENG:
            pText = I18N::Game::ENG;
            break;
        case _COLUMN_TYPE_REQCHA:
            pText = I18N::Game::Command;
            break;
        case _COLUMN_TYPE_REQVIT:
            pText = I18N::Game::STA;
            break;
        case _COLUMN_TYPE_REQNLV:
            pText = I18N::Game::ReqLV;
            break;
        default:
            break;
    }
    mu_swprintf(TextList[TextNum], pText);
    TextListColor[TextNum] = TEXT_COLOR_BLUE;
    TextNum++;
    RenderTipTextList(Pos_x, Pos_y, TextNum, 0, RT3_SORT_RIGHT, FALSE);
    TextNum = 0;
}

static int ItemHelpLevelBonus(int level)
{
    const int base = std::min(9, level) * 3;
    if (level < 10 || level > 15) return base;
    return base + level - 6;
}

static int ItemHelpEnergyRequirement(const ITEM_ATTRIBUTE* p, int level)
{
    if (!p->RequireEnergy) return 0;
    if (ItemHelp >= ITEM_BOOK_OF_SAHAMUTT && ItemHelp <= ITEM_STAFF + 29)
        return 20 + p->RequireEnergy * (p->Level + level) * 3 / 100;
    if (p->RequireLevel > 0 && ItemHelp >= ITEM_ETC && ItemHelp < ITEM_ETC + MAX_ITEM_INDEX)
        return 20 + p->RequireEnergy * p->RequireLevel * 4 / 100;
    return 20 + p->RequireEnergy * (p->Level + level * 3) * 4 / 100;
}

static int ItemHelpPhysicalRequirement(int requirement, int baseLevel, int itemLevel)
{
    if (!requirement) return 0;
    return 20 + requirement * (baseLevel + itemLevel * 3) * 3 / 100;
}

static void FillHelpCombatColumns(int Level, const ITEM_ATTRIBUTE* p)
{
    int DamageMin        = p->DamageMin;
    int DamageMax        = p->DamageMax;
    int Defense          = p->Defense;
    int Magic            = p->MagicPower;
    int Blocking         = p->SuccessfulBlocking;
    if (DamageMin > 0)
    {
        DamageMin += ItemHelpLevelBonus(Level);
    }
    if (DamageMax > 0)
    {
        DamageMax += ItemHelpLevelBonus(Level);
    }

    if (Magic > 0)
    {
        Magic += ItemHelpLevelBonus(Level);
        Magic /= 2;

        if (IsCepterItem(ItemHelp) == false)
        {
            Magic += Level * 2;
        }
    }

    if (Defense > 0)
    {
        if (ItemHelp >= ITEM_SHIELD && ItemHelp < ITEM_SHIELD + MAX_ITEM_INDEX)
        {
            Defense += Level;
        }
        else
        {
            Defense += ItemHelpLevelBonus(Level);
        }
    }
    if (Blocking > 0)
    {
        Blocking += ItemHelpLevelBonus(Level);
    }
    g_iItemInfo[Level][_COLUMN_TYPE_LEVEL]  = Level;
    g_iItemInfo[Level][_COLUMN_TYPE_ATTMIN] = DamageMin;
    g_iItemInfo[Level][_COLUMN_TYPE_ATTMAX] = DamageMax;

    if (ItemHelp >= ITEM_BOOK_OF_SAHAMUTT && ItemHelp <= ITEM_STAFF + 29)
    {
        g_iItemInfo[Level][_COLUMN_TYPE_CURSE] = Magic;
    }
    else
    {
        g_iItemInfo[Level][_COLUMN_TYPE_MAGIC] = Magic;
    }

    g_iItemInfo[Level][_COLUMN_TYPE_PET_ATTACK] = Magic;
    g_iItemInfo[Level][_COLUMN_TYPE_DEFENCE]    = Defense;
    g_iItemInfo[Level][_COLUMN_TYPE_DEFRATE]    = Blocking;
    if (IsCepterItem(ItemHelp) == true)
    {
        g_iItemInfo[Level][_COLUMN_TYPE_MAGIC] = 0;
    }
    else
    {
        g_iItemInfo[Level][_COLUMN_TYPE_PET_ATTACK] = 0;
    }
}

static void FillHelpRequirementColumns(int Level, const ITEM_ATTRIBUTE* p)
{
    const int RequireLevel = p->RequireLevel;
    const int RequireStrength = ItemHelpPhysicalRequirement(p->RequireStrength, p->Level, Level);
    const int RequireDexterity = ItemHelpPhysicalRequirement(p->RequireDexterity, p->Level, Level);
    const int RequireVitality = ItemHelpPhysicalRequirement(p->RequireVitality, p->Level, Level);
    const int RequireCharisma = ItemHelpPhysicalRequirement(p->RequireCharisma, p->Level, Level);
    const int RequireEnergy = ItemHelpEnergyRequirement(p, Level);
    g_iItemInfo[Level][_COLUMN_TYPE_REQSTR]     = RequireStrength;
    g_iItemInfo[Level][_COLUMN_TYPE_REQDEX]     = RequireDexterity;
    g_iItemInfo[Level][_COLUMN_TYPE_REQENG]     = RequireEnergy;
    g_iItemInfo[Level][_COLUMN_TYPE_REQCHA]     = RequireCharisma;
    g_iItemInfo[Level][_COLUMN_TYPE_REQVIT]     = RequireVitality;
    g_iItemInfo[Level][_COLUMN_TYPE_REQNLV]     = RequireLevel;
    WORD Strength, Dexterity, Energy, Vitality, Charisma;

    Strength  = CharacterAttribute->Strength + CharacterAttribute->AddStrength;
    Dexterity = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
    Energy    = CharacterAttribute->Energy + CharacterAttribute->AddEnergy;
    Vitality  = CharacterAttribute->Vitality + CharacterAttribute->AddVitality;
    Charisma  = CharacterAttribute->Charisma + CharacterAttribute->AddCharisma;

    if (RequireStrength <= Strength && RequireDexterity <= Dexterity && RequireEnergy <= Energy &&
        RequireVitality <= Vitality && RequireCharisma <= Charisma && RequireLevel <= CharacterAttribute->Level)
        g_iItemInfo[Level][_COLUMN_TYPE_CAN_EQUIP] = TRUE;
    else
        g_iItemInfo[Level][_COLUMN_TYPE_CAN_EQUIP] = FALSE;
}

void ComputeItemInfo(int iHelpItem)
{
    if (g_iCurrentItem == iHelpItem)
        return;
    else
        g_iCurrentItem = iHelpItem;

    ITEM_ATTRIBUTE* p = &ItemAttribute[ItemHelp];

    for (int Level = 0; Level <= iMaxLevel; Level++)
    {
        FillHelpCombatColumns(Level, p);
        FillHelpRequirementColumns(Level, p);
    }
}

int InventoryStartX;
int InventoryStartY;
int ShopInventoryStartX;
int ShopInventoryStartY;
int TradeInventoryStartX;
int TradeInventoryStartY;
int CharacterInfoStartX;
int CharacterInfoStartY;
int GuildStartX;
int GuildStartY;
int GuildListStartX;
int GuildListStartY;
int SommonTable[] = {2, 7, 14, 8, 9, 41};

wchar_t ChaosEventName[][100] = {
    L"히돼?고향 여행권", L"펜티엄4 컴퓨터", L"디지탈카메라",
    L"로지텍 무선 마우스+키보드 세트",
    L"256M 램",          L"6개?잡지 구독권",     L"문화상품권(만원)", L"뮤 머그컵",
    L"뮤 T셔츠",         L"뮤 10시간 무료이용권"};

WORD CalcMaxDurability(const ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    WORD maxDurability = p->Durability;

    if (ip->Type >= ITEM_STAFF && ip->Type < ITEM_STAFF + MAX_ITEM_INDEX)
    {
        maxDurability = p->MagicDur;
    }
    for (int i = 0; i < Level; i++)
    {
        if (ip->Type >= ITEM_SCROLL_OF_BLOOD)
        {
            break;
        }
        else if (i >= 14)
        {
            maxDurability = (maxDurability + 8 >= 255 ? 255 : maxDurability + 8);
        }
        else if (i >= 13)  // 14
        {
            maxDurability = (maxDurability + 7 >= 255 ? 255 : maxDurability + 7);
        }
        else if (i >= 12)  // 13
        {
            maxDurability += 6;
        }
        else if (i >= 11)  // 12
        {
            maxDurability += 5;
        }
        else if (i >= 10)  // 11
        {
            maxDurability += 4;
        }
        else if (i >= 9)  // 10
        {
            maxDurability += 3;
        }
        else if (i >= 4)  // 5~9
        {
            maxDurability += 2;
        }
        else  // 1~4
        {
            maxDurability++;
        }
    }

    if (ip->Type == ITEM_DARK_HORSE_ITEM || ip->Type == ITEM_DARK_RAVEN_ITEM)
    {
        maxDurability = 255;
    }

    if (ip->AncientDiscriminator > 0)
    {
        maxDurability += 20;
    }
    else if (ip->ExcellentFlags > 0 && (ip->Type < ITEM_WINGS_OF_SPIRITS || ip->Type > ITEM_WINGS_OF_DARKNESS) &&
             !IsDivineArchangelWeaponItem(ip->Type) && ip->Type != ITEM_CAPE_OF_LORD &&
             (ip->Type < ITEM_WING_OF_STORM || ip->Type > ITEM_CAPE_OF_EMPEROR) &&
             (ip->Type < ITEM_WINGS_OF_DESPAIR || ip->Type > ITEM_WING_OF_DIMENSION) &&
             !(ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
    {
        maxDurability += 15;
    }

    if (Check_LuckyItem(ip->Type))
    {
        maxDurability = 255;
    }

    return maxDurability;
}

static bool FormatQuestRelicName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && iType <= ITEM_SOUL_SHARD_OF_WIZARD)
    {
        if (iType == ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR)
        {
            switch (iLevel)
            {
                case 0:
                    mu_swprintf(Text, L"%ls", p->Name);
                    break;
                case 1:
                    mu_swprintf(Text, L"%ls", I18N::Game::RingOfHonor);
                    break;
            }
        }
        else if (iType == ITEM_BROKEN_SWORD_DARK_STONE)
        {
            switch (iLevel)
            {
                case 0:
                    mu_swprintf(Text, L"%ls", p->Name);
                    break;
                case 1:
                    mu_swprintf(Text, L"%ls", I18N::Game::DarkStone);
                    break;
            }
        }
        else
        {
            mu_swprintf(Text, L"%ls", p->Name);
        }
        return true;
    }
    if (iType == ITEM_POTION + 12)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", I18N::Game::Zen);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::Heart);
                break;
            case 2:
                if (p->Durability >= 0 && p->Durability < 10)
                    mu_swprintf(Text, L"%ls", ChaosEventName[p->Durability]);
                break;
        }
        return true;
    }
    return false;
}

static bool FormatLuckyBoxName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType == ITEM_BOX_OF_LUCK)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::StarOfSacredBirth);
                break;
            case 2:
                mu_swprintf(Text, L"%ls", I18N::Game::Firecracker);
                break;
            case 3:
                mu_swprintf(Text, L"%ls", I18N::Game::HeartOfLove);
                break;
            case 5:
                mu_swprintf(Text, L"%ls", I18N::Game::SilverMedal);
                break;
            case 6:
                mu_swprintf(Text, L"%ls", I18N::Game::GoldMedal);
                break;
            case 7:
                mu_swprintf(Text, L"%ls", I18N::Game::BoxOfHeaven);
                break;
                break;
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
                mu_swprintf(Text, L"%ls +%d", I18N::Game::BoxOfKundun, iLevel - 7);
                break;
            case 13:
                mu_swprintf(Text, I18N::Game::HeartOfDarkLord);
                break;
            case 14:
                mu_swprintf(Text, I18N::Game::BlueLuckyPouch);
                break;
                break;

            case 15:
                mu_swprintf(Text, I18N::Game::RedLuckyPouch);
                break;
                break;
        }
        return true;
    }
    return false;
}

static bool FormatGrowthIngredientName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType == ITEM_FRUITS)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::ENG, p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::STA, p->Name);
                break;
            case 2:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::AGI, p->Name);
                break;
            case 3:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::STR, p->Name);
                break;
            case 4:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::Command, p->Name);
                break;
        }
        return true;
    }
    if (iType == ITEM_LOCHS_FEATHER)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::CrestOfMonarch);
                break;
        }
        return true;
    }
    if (iType == ITEM_SPIRIT)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::DarkHorse, p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls %ls", I18N::Game::DarkRaven, p->Name);
                break;
        }
        return true;
    }
    return false;
}

static bool FormatPotionOrRingName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType == ITEM_POTION + 21)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::Stone);
                break;
            case 2:
                mu_swprintf(Text, L"%ls", I18N::Game::StoneOfFriendship);
                break;
            case 3:
                mu_swprintf(Text, L"%ls", I18N::Game::SignOfLord);
                break;
        }
        return true;
    }
    if (iType == ITEM_WEAPON_OF_ARCHANGEL)
    {
        mu_swprintf(Text, L"%ls", I18N::Game::AbsoluteWeaponOfArchangel);
        return true;
    }
    if (iType == ITEM_WIZARDS_RING)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::RingOfWarrior);
                break;
            case 2:
                mu_swprintf(Text, L"%ls", I18N::Game::RingOfWarrior);
                break;
            case 3:
                mu_swprintf(Text, L"%ls", I18N::Game::RingOfGlory);
                break;
        }
        return true;
    }
    if (iType == ITEM_ALE)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::OliveOfLove);
                break;
        }
        return true;
    }
    return false;
}

static bool FormatEventGiftName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType == ITEM_ORB_OF_SUMMONING)
    {
        if (iLevel >= 0 && (30 + iLevel) < MAX_SKILLS)
            mu_swprintf(Text, L"%ls %ls", SkillAttribute[30 + iLevel].Name, I18N::Game::Jewel);
        return true;
    }
    if (iType == ITEM_RED_RIBBON_BOX)
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType == ITEM_GREEN_RIBBON_BOX)
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType == ITEM_BLUE_RIBBON_BOX)
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType == ITEM_SCROLL_OF_FIRE_SCREAM)
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType >= ITEM_PUMPKIN_OF_LUCK && iType <= ITEM_JACK_OLANTERN_DRINK)
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType == ITEM_PINK_CHOCOLATE_BOX)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::LilacCandyBox);
                break;
        }
        return true;
    }
    return false;
}

static bool FormatChocolateOrTransformationName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType == ITEM_RED_CHOCOLATE_BOX)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::OrangeCandyBox);
                break;
        }
        return true;
    }
    if (iType == ITEM_BLUE_CHOCOLATE_BOX)
    {
        switch (iLevel)
        {
            case 0:
                mu_swprintf(Text, L"%ls", p->Name);
                break;
            case 1:
                mu_swprintf(Text, L"%ls", I18N::Game::NavyCandyBox);
                break;
        }
        return true;
    }
    if (iType == ITEM_TRANSFORMATION_RING)
    {
        for (int i = 0; i < MAX_MONSTER; i++)
        {
            if (iLevel >= 0 && static_cast<std::size_t>(iLevel) < std::size(SommonTable) &&
                SommonTable[iLevel] == MonsterScript[i].Type)
            {
                mu_swprintf(Text, L"%ls %ls", MonsterScript[i].Name, I18N::Game::TransformationRing);
            }
        }
        return true;
    }
    return false;
}

static bool FormatEnhancedWingOrGemName(int iType, int iLevel, ITEM_ATTRIBUTE* p, wchar_t* Text)
{
    if (iType >= ITEM_WINGS_OF_SPIRITS && iType <= ITEM_WINGS_OF_DARKNESS)
    {
        if (iLevel == 0)
            mu_swprintf(Text, L"%ls", p->Name);
        else
            mu_swprintf(Text, L"%ls +%d", p->Name, iLevel);
        return true;
    }
    if ((iType >= ITEM_WING_OF_STORM && iType <= ITEM_CAPE_OF_EMPEROR) ||
                 (iType >= ITEM_WINGS_OF_DESPAIR && iType <= ITEM_WING_OF_DIMENSION) ||
             (iType == ITEM_CAPE_OF_OVERRULE))
    {
        if (iLevel == 0)
            mu_swprintf(Text, L"%ls", p->Name);
        else
            mu_swprintf(Text, L"%ls +%d", p->Name, iLevel);
        return true;
    }
    if (IsDivineArchangelWeaponItem(iType))
    {
        if (iLevel == 0)
            mu_swprintf(Text, L"%ls", p->Name);
        else
            mu_swprintf(Text, L"%ls +%d", p->Name, iLevel);
        return true;
    }
    if (COMGEM::NOGEM != COMGEM::Check_Jewel_Com(iType))
    {
        mu_swprintf(Text, L"%ls +%d", p->Name, iLevel + 1);
        return true;
    }
    if (iType == INDEX_COMPILED_CELE)
    {
        mu_swprintf(Text, L"%ls +%d", I18N::Game::JewelOfBless, iLevel + 1);
        return true;
    }
    if (iType == INDEX_COMPILED_SOUL)
    {
        mu_swprintf(Text, L"%ls +%d", I18N::Game::JewelOfSoul, iLevel + 1);
        return true;
    }
    if ((iType >= ITEM_SEED_FIRE && iType <= ITEM_SEED_EARTH) ||
                 (iType >= ITEM_SPHERE_MONO && iType <= ITEM_SPHERE_5) ||
                 (iType >= ITEM_SEED_SPHERE_FIRE_1 && iType <= ITEM_SEED_SPHERE_EARTH_5))
    {
        mu_swprintf(Text, L"%ls", p->Name);
        return true;
    }
    if (iType == ITEM_SIEGE_POTION)
    {
        int iTextIndex = 0;
        iTextIndex     = (iLevel == 0) ? 1413 : 1414;
        mu_swprintf(Text, L"%ls", I18N::Game::Lookup(iTextIndex));
        return true;
    }
    return false;
}

void GetItemName(int iType, int iLevel, wchar_t* Text)
{
    if (iType < 0 || iType >= MAX_ITEM)
    {
        Text[0] = L'\0';
        return;
    }
    ITEM_ATTRIBUTE* p = &ItemAttribute[iType];

    if (FormatQuestRelicName(iType, iLevel, p, Text))
        return;
    if (FormatLuckyBoxName(iType, iLevel, p, Text))
        return;
    if (FormatGrowthIngredientName(iType, iLevel, p, Text))
        return;
    if (FormatPotionOrRingName(iType, iLevel, p, Text))
        return;
    if (FormatEventGiftName(iType, iLevel, p, Text))
        return;
    if (FormatChocolateOrTransformationName(iType, iLevel, p, Text))
        return;
    if (FormatEnhancedWingOrGemName(iType, iLevel, p, Text))
        return;
    if (iLevel == 0)
        mu_swprintf(Text, L"%ls", p->Name);
    else
        mu_swprintf(Text, L"%ls +%d", p->Name, iLevel);
}

static const wchar_t* ItemManaOptionLabel(WORD option)
{
    switch (option)
    {
        case AT_SKILL_BLOCKING: return I18N::Game::DefendSkillManaD;
        case AT_SKILL_FALLING_SLASH:
        case AT_SKILL_FALLING_SLASH_STR: return I18N::Game::FallingSlashSkillManaD;
        case AT_SKILL_LUNGE:
        case AT_SKILL_LUNGE_STR: return I18N::Game::LungeSkillManaD;
        case AT_SKILL_UPPERCUT: return I18N::Game::UppercutSkillManaD;
        case AT_SKILL_CYCLONE:
        case AT_SKILL_CYCLONE_STR:
        case AT_SKILL_CYCLONE_STR_MG: return I18N::Game::CycloneCuttingSkillManaD;
        case AT_SKILL_SLASH:
        case AT_SKILL_SLASH_STR: return I18N::Game::SlashingSkillManaD;
        case AT_SKILL_TRIPLE_SHOT:
        case AT_SKILL_TRIPLE_SHOT_STR:
        case AT_SKILL_TRIPLE_SHOT_MASTERY: return I18N::Game::TripleShotSkillManaD;
        case AT_SKILL_BLAST_CROSSBOW4: return I18N::Game::_4ShotSkillManaD;
        case AT_SKILL_MULTI_SHOT: return I18N::Game::_4ShotSkillManaD;
        case AT_SKILL_RECOVER: return I18N::Game::_4ShotSkillManaD;
        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR: return I18N::Game::PowerSlashSkillManaD;
        case AT_SKILL_RIDER: return I18N::Game::RaidSkillManaD;
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR: return I18N::Game::ForceWaveSkillManaD;
        case AT_SKILL_EARTHSHAKE:
        case AT_SKILL_EARTHSHAKE_STR:
        case AT_SKILL_EARTHSHAKE_MASTERY: return I18N::Game::EarthShakeSkillManaD;
        case AT_SKILL_PLASMA_STORM_FENRIR: return I18N::Game::PlasmaStormSkillManaD;
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY: return I18N::Game::KillingBlowManaD;
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY: return I18N::Game::BeastUppercutManaD;
        default: return nullptr;
    }
}

static const wchar_t* ItemValueOptionLabel(WORD option)
{
    switch (option)
    {
        case AT_IMPROVE_DAMAGE: return I18N::Game::AdditionalDmgD;
        case AT_IMPROVE_MAGIC: return I18N::Game::AdditionalWizardryDmgD;
        case AT_IMPROVE_CURSE: return I18N::Game::AdditionalCurseSpellD;
        case AT_IMPROVE_BLOCKING: return I18N::Game::AdditionalDefenseRateD;
        case AT_IMPROVE_DEFENSE: return I18N::Game::AdditionalDefenseD;
        case AT_IMPROVE_DAMAGE_PERCENT: return I18N::Game::IncreaseDamageD;
        case AT_IMPROVE_MAGIC_PERCENT: return I18N::Game::IncreaseWizardryDmgD;
        case AT_IMPROVE_ATTACK_SPEED: return I18N::Game::IncreaseAttackingWizardrySpeedD;
        case AT_SET_OPTION_IMPROVE_DEFENCE: return I18N::Game::IncreaseDefensiveSkillD;
        case AT_SET_OPTION_IMPROVE_CHARISMA: return I18N::Game::IncreaseCommandD;
        case AT_SET_OPTION_IMPROVE_DAMAGE: return I18N::Game::IncreaseDOfDamage;
        case AT_IMPROVE_HP_MAX: return I18N::Game::HPDIncreased;
        case AT_IMPROVE_MP_MAX: return I18N::Game::ManaDIncreased;
        case AT_ONE_PERCENT_DAMAGE: return I18N::Game::IgnorOpponentSDefensivePowerByD;
        case AT_IMPROVE_AG_MAX: return I18N::Game::MaxAGDIncreased;
        case AT_DAMAGE_ABSORB: return I18N::Game::AbsorbDAdditionalDamage;
        case AT_SET_OPTION_IMPROVE_STRENGTH: return I18N::Game::IncreaseStrengthD;
        case AT_SET_OPTION_IMPROVE_DEXTERITY: return I18N::Game::IncreaseAgilityD;
        case AT_SET_OPTION_IMPROVE_VITALITY: return I18N::Game::IncreaseStaminaD;
        case AT_SET_OPTION_IMPROVE_ENERGY: return I18N::Game::IncreaseEnergyD;
        case AT_IMPROVE_MAX_MANA: return I18N::Game::MaxManaIncreasedByD;
        case AT_IMPROVE_MAX_AG: return I18N::Game::MaxAGIncreasedByD;
        case AT_DAMAGE_REFLECTION: return I18N::Game::ReturnSTheEnemySAttackPowerInD;
        case AT_RECOVER_FULL_LIFE: return I18N::Game::CompleteRecoveryOfLifeInDRate;
        case AT_RECOVER_FULL_MANA: return I18N::Game::CompleteRecoverOfManaInDRate;
        case AT_SKILL_SUMMON_EXPLOSION: return I18N::Game::ExplosionSkillManaD;
        case AT_SKILL_SUMMON_REQUIEM: return I18N::Game::RequiemManaD;
        case AT_SKILL_SUMMON_POLLUTION: return I18N::Game::PollutionSkillManaD;
        default: return nullptr;
    }
}

static const wchar_t* ItemPlainOptionLabel(WORD option)
{
    switch (option)
    {
        case AT_LUCK: return I18N::Game::LuckSuccessRateOfJewelOfSoul25;
        case AT_IMPROVE_LIFE: return I18N::Game::IncreaseMaxHP4;
        case AT_IMPROVE_MANA: return I18N::Game::IncreaseMaxMana4;
        case AT_DECREASE_DAMAGE: return I18N::Game::DamageDecrease4;
        case AT_REFLECTION_DAMAGE: return I18N::Game::ReflectDamage5;
        case AT_IMPROVE_BLOCKING_PERCENT: return I18N::Game::DefenseSuccessRate10;
        case AT_IMPROVE_GAIN_GOLD: return I18N::Game::IncreasesAcquisitionRateOfZenAfterHuntingMonsters30;
        case AT_EXCELLENT_DAMAGE: return I18N::Game::ExcellentDamageRate10;
        case AT_IMPROVE_DAMAGE_LEVEL: return I18N::Game::IncreaseDamageLevel20;
        case AT_IMPROVE_MAGIC_LEVEL: return I18N::Game::IncreaseWizardryDmgLevel20;
        case AT_IMPROVE_GAIN_LIFE: return I18N::Game::IncreasesAcquisitionRateOfLifeAfterHuntingMonstersLife8;
        case AT_IMPROVE_GAIN_MANA: return I18N::Game::IncreasesAcquisitionRateOfManaAfterHuntingMonstersMana8;
        case AT_IMPROVE_EVADE: return I18N::Game::Parrying10Increased;
        default: return nullptr;
    }
}

void GetSpecialOptionText(int Type, wchar_t* Text, WORD Option, BYTE Value, int iMana)
{
    if (const auto* label = ItemManaOptionLabel(Option))
    {
        gSkillManager.GetSkillInformation(Option, 1, NULL, &iMana, NULL);
        mu_swprintf(Text, label, iMana);
        return;
    }
    if (const auto* label = ItemValueOptionLabel(Option))
    {
        mu_swprintf(Text, label, Value);
        return;
    }
    if (const auto* label = ItemPlainOptionLabel(Option))
    {
        mu_swprintf(Text, label);
        return;
    }
    switch (Option)
    {
        case AT_LIFE_REGENERATION:
            if (!(ITEM_LOCHS_FEATHER <= Type && Type <= ITEM_INVISIBILITY_CLOAK))
                        {
                            mu_swprintf(Text, I18N::Game::AutomaticHPRecoveryD, Value);
                        }
                        break;
        case AT_SKILL_FORCE:
            //
                        gSkillManager.GetSkillInformation(Option, 1, NULL, &iMana, NULL);
                        mu_swprintf(Text, I18N::Game::LongSpearSkillManaD, iMana);
                        break;
    }
}


static bool ExcludesRepairTooltip(ITEM* ip)
{
    if (IsRepairBan(ip) == true) return true;
    if (ip->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN && ip->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END) return true;
    if (ip->Type == ITEM_HELPER + 107) return true;
    if (ip->Type == ITEM_HELPER + 104) return true;
    if (ip->Type == ITEM_HELPER + 105) return true;
    if (ip->Type == ITEM_HELPER + 103) return true;
    if (ip->Type == ITEM_POTION + 133) return true;
    if (ip->Type == MODEL_HELPER + 109) return true;
    if (ip->Type == MODEL_HELPER + 110) return true;
    if (ip->Type == MODEL_HELPER + 111) return true;
    if (ip->Type == MODEL_HELPER + 112) return true;
    if (ip->Type == MODEL_HELPER + 113) return true;
    if (ip->Type == MODEL_HELPER + 114) return true;
    if (ip->Type == MODEL_HELPER + 115) return true;
    if (ip->Type == MODEL_POTION + 112) return true;
    if (ip->Type == MODEL_POTION + 113) return true;
    if (ip->Type == ITEM_POTION + 120) return true;
    if (ip->Type == ITEM_POTION + 121) return true;
    if (ip->Type == ITEM_POTION + 122) return true;
    if (ITEM_POTION + 123 == ip->Type) return true;
    if (ITEM_POTION + 124 == ip->Type) return true;
    if (ITEM_POTION + 134 <= ip->Type && ip->Type <= ITEM_POTION + 139) return true;
    if (ITEM_WING + 130 <= ip->Type && ip->Type <= ITEM_WING + 135) return true;
    if (ITEM_POTION + 114 <= ip->Type && ip->Type <= ITEM_POTION + 119) return true;
    if (ITEM_POTION + 126 <= ip->Type && ip->Type <= ITEM_POTION + 129) return true;
    if (ITEM_POTION + 130 <= ip->Type && ip->Type <= ITEM_POTION + 132) return true;
    if (ITEM_HELPER + 121 == ip->Type) return true;
    return false;
}

static int RepairItemNameColor(ITEM* ip, int Level)
{
    int Color;
    if (ip->Type == ITEM_JEWEL_OF_BLESS || ip->Type == ITEM_JEWEL_OF_SOUL || ip->Type == ITEM_JEWEL_OF_CHAOS)
    {
        Color = TEXT_COLOR_YELLOW;
    }
    else if (COMGEM::isCompiledGem(ip))
    {
        Color = TEXT_COLOR_YELLOW;
    }
    else if (IsDivineArchangelWeaponItem(ip->Type))
    {
        Color = TEXT_COLOR_PURPLE;
    }
    else if (ip->Type == ITEM_DEVILS_EYE || ip->Type == ITEM_DEVILS_KEY || ip->Type == ITEM_DEVILS_INVITATION)
    {
        Color = TEXT_COLOR_YELLOW;
    }
    else if (ip->SpecialNum > 0 && ip->ExcellentFlags > 0)
    {
        Color = TEXT_COLOR_GREEN;
    }
    else if (Level >= 7)
    {
        Color = TEXT_COLOR_YELLOW;
    }
    else
    {
        if (ip->SpecialNum > 0)
        {
            Color = TEXT_COLOR_BLUE;
        }
        else
        {
            Color = TEXT_COLOR_WHITE;
        }
    }

    if ((ip->Type >= ITEM_WINGS_OF_SPIRITS && ip->Type <= ITEM_WINGS_OF_DARKNESS) || ip->Type >= ITEM_CAPE_OF_LORD ||
        (ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_CAPE_OF_EMPEROR) ||
        (ip->Type >= ITEM_WINGS_OF_DESPAIR && ip->Type <= ITEM_WING_OF_DIMENSION) ||
        (ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
    {
        if (Level >= 7)
        {
            Color = TEXT_COLOR_YELLOW;
        }
        else
        {
            if (ip->SpecialNum > 0)
            {
                Color = TEXT_COLOR_BLUE;
            }
            else
            {
                Color = TEXT_COLOR_WHITE;
            }
        }
    }
    return Color;
}

static void WriteRepairTransformationName(int Level)
{
    for (int i = 0; i < MAX_MONSTER; i++)
    {
        if (SommonTable[Level] == MonsterScript[i].Type)
        {
            mu_swprintf(TextList[TextNum], L"%ls %ls", MonsterScript[i].Name, I18N::Game::TransformationRing);
            break;
        }
    }
}

static void FormatRepairItemName(ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type == ITEM_ORB_OF_SUMMONING)
    {
        const wchar_t* skillName =
            (SkillAttribute != nullptr && 30 + Level >= 0 && IsValidateSkillIdx(30 + Level))
                ? SkillAttribute[30 + Level].Name
                : p->Name;
        mu_swprintf(TextList[TextNum], L"%ls %ls", skillName, I18N::Game::Jewel);
    }
    else if (ip->Type == ITEM_TRANSFORMATION_RING)
    {
        if (Level >= 0 && Level < static_cast<int>(std::size(SommonTable)))
        {
            WriteRepairTransformationName(Level);
        }
    }
    else if ((ip->Type == ITEM_DARK_HORSE_ITEM) || (ip->Type == ITEM_DARK_RAVEN_ITEM))
    {
        mu_swprintf(TextList[TextNum], L"%ls", p->Name);
    }
    else if ((ip->Type >= ITEM_WINGS_OF_SPIRITS && ip->Type <= ITEM_WINGS_OF_DARKNESS) ||
             ip->Type >= ITEM_CAPE_OF_LORD || (ip->Type >= ITEM_WING_OF_STORM && ip->Type <= ITEM_CAPE_OF_EMPEROR) ||
             (ip->Type >= ITEM_WINGS_OF_DESPAIR && ip->Type <= ITEM_WING_OF_DIMENSION) ||
             (ip->Type >= ITEM_CAPE_OF_FIGHTER && ip->Type <= ITEM_CAPE_OF_OVERRULE))
    {
        if (Level == 0)
            mu_swprintf(TextList[TextNum], L"%ls", p->Name);
        else
            mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
    }
    else
    {
        if (ip->ExcellentFlags > 0)
        {
            if (Level == 0)
                mu_swprintf(TextList[TextNum], L"%ls %ls", I18N::Game::Excellent, p->Name);
            else
                mu_swprintf(TextList[TextNum], L"%ls %ls +%d", I18N::Game::Excellent, p->Name, Level);
        }
        else
        {
            if (Level == 0)
                mu_swprintf(TextList[TextNum], L"%ls", p->Name);
            else
                mu_swprintf(TextList[TextNum], L"%ls +%d", p->Name, Level);
        }
    }
}

static void DrawRepairTooltip(int sx, int sy, ITEM* ip, ITEM_ATTRIBUTE* p, int Level)
{
    if (ip->Type < ITEM_POTION)
    {
        if (ip->bPeriodItem == false)
        {
            int maxDurability = CalcMaxDurability(ip, p, Level);

            mu_swprintf(TextList[TextNum], I18N::Game::DurabilityDD, ip->Durability, maxDurability);

            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
        }
    }

    mu_swprintf(TextList[TextNum], L"\n");
    TextNum++;
    SkipNum++;

    SIZE TextSize = {0, 0};

    MuGameTextExtent(g_pRenderText->GetFontDC(), TextList[0], 1, &TextSize);

    int Height = ((TextNum - SkipNum) * TextSize.cy + SkipNum * TextSize.cy / 2) * REFERENCE_HEIGHT / WindowHeight;
    if (sy - Height >= 0)
        sy -= Height;
    else
        sy += p->Height * INVENTORY_SCALE;

    RenderTipTextList(sx, sy, TextNum, 0);
}

void RenderRepairInfo(int sx, int sy, ITEM* ip, bool Sell)
{
    if (ExcludesRepairTooltip(ip)) return;

    ITEM_ATTRIBUTE* p = &ItemAttribute[ip->Type];
    TextNum           = 0;
    SkipNum           = 0;
    for (int i = 0; i < 30; i++)
    {
        TextList[i][0] = 0;
    }

    int Level = ip->Level;
    int Color;

    Color = RepairItemNameColor(ip, Level);

    if (ip->Type < ITEM_POTION)
    {
        int maxDurability;

        mu_swprintf(TextList[TextNum], L"\n");
        TextNum++;
        SkipNum++;

        wchar_t Text[100];

        maxDurability = CalcMaxDurability(ip, p, Level);
        if (ip->Durability < maxDurability)
        {
            RepairEnable = 2;

            int iGold = ItemValue(ip, 2);
            if (iGold == -1)
                return;
            ConvertRepairGold(iGold, ip->Durability, maxDurability, ip->Type, Text);
            mu_swprintf(TextList[TextNum], I18N::Game::RepairingCostS, Text);

            TextListColor[TextNum] = Color;
        }
        else
        {
            RepairEnable = 1;
            mu_swprintf(TextList[TextNum], I18N::Game::RepairingCostS, L"0");
            TextListColor[TextNum] = Color;
        }
        TextBold[TextNum] = true;
        TextNum++;

        //        RepairEnable = 1;
    }
    mu_swprintf(TextList[TextNum], L"\n");
    TextNum++;
    SkipNum++;

    FormatRepairItemName(ip, p, Level);
    TextListColor[TextNum] = Color;
    TextBold[TextNum]      = true;
    TextNum++;
    mu_swprintf(TextList[TextNum], L"\n");
    TextNum++;
    SkipNum++;

    DrawRepairTooltip(sx, sy, ip, p, Level);
}

static void SelectEquipmentDamageHand(ITEM* r, int& AttackDamageMin, int& AttackDamageMax)
{
    if (gCharacterManager.GetEquipedBowType() == BOWTYPE_CROSSBOW)
    {
        AttackDamageMin = CharacterAttribute->AttackDamageMinRight;
        AttackDamageMax = CharacterAttribute->AttackDamageMaxRight;
    }
    else if (gCharacterManager.GetEquipedBowType() == BOWTYPE_BOW)
    {
        AttackDamageMin = CharacterAttribute->AttackDamageMinLeft;
        AttackDamageMax = CharacterAttribute->AttackDamageMaxLeft;
    }
    else if (r->Type == -1)
    {
        AttackDamageMin = CharacterAttribute->AttackDamageMinLeft;
        AttackDamageMax = CharacterAttribute->AttackDamageMaxLeft;
    }
    else if (r->Type >= ITEM_STAFF && r->Type < ITEM_SHIELD)
    {
        AttackDamageMin = CharacterAttribute->AttackDamageMinLeft;
        AttackDamageMax = CharacterAttribute->AttackDamageMaxLeft;
    }
    else
    {
        AttackDamageMin = CharacterAttribute->AttackDamageMinRight;
        AttackDamageMax = CharacterAttribute->AttackDamageMaxRight;
    }
}

bool GetAttackDamage(int* iMinDamage, int* iMaxDamage)
{
    int AttackDamageMin;
    int AttackDamageMax;

    ITEM* r = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT];
    ITEM* l = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];
    if (PickItem.Number > 0 && SrcInventory == Inventory)
    {
        switch (SrcInventoryIndex)
        {
            case EQUIPMENT_WEAPON_RIGHT:
                r = &PickItem;
                break;
            case EQUIPMENT_WEAPON_LEFT:
                l = &PickItem;
                break;
        }
    }
    SelectEquipmentDamageHand(r, AttackDamageMin, AttackDamageMax);

    bool Alpha = false;
    if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_KNIGHT ||
        gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK)
    {
        if (l->Type >= ITEM_SWORD && l->Type < ITEM_STAFF + MAX_ITEM_INDEX && r->Type >= ITEM_SWORD &&
            r->Type < ITEM_STAFF + MAX_ITEM_INDEX)
        {
            Alpha           = true;
            AttackDamageMin = ((CharacterAttribute->AttackDamageMinRight * 55) / 100 +
                               (CharacterAttribute->AttackDamageMinLeft * 55) / 100);
            AttackDamageMax = ((CharacterAttribute->AttackDamageMaxRight * 55) / 100 +
                               (CharacterAttribute->AttackDamageMaxLeft * 55) / 100);
        }
    }
    else if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_ELF)
    {
        if ((r->Type >= ITEM_BOW && r->Type < ITEM_BOW + MAX_ITEM_INDEX) &&
            (l->Type >= ITEM_BOW && l->Type < ITEM_BOW + MAX_ITEM_INDEX))
        {
            if ((l->Type == ITEM_BOLT && l->Level >= 1) || (r->Type == ITEM_ARROWS && r->Level >= 1))
            {
                Alpha = true;
            }
        }
    }
    else if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER)
    {
        if (l->Type >= ITEM_SWORD && l->Type < ITEM_MACE + MAX_ITEM_INDEX && r->Type >= ITEM_SWORD &&
            r->Type < ITEM_MACE + MAX_ITEM_INDEX)
        {
            Alpha = true;
            AttackDamageMin =
                ((CharacterAttribute->AttackDamageMinRight + CharacterAttribute->AttackDamageMinLeft) * 60 / 100);
            AttackDamageMax =
                ((CharacterAttribute->AttackDamageMaxRight + CharacterAttribute->AttackDamageMaxLeft) * 65 / 100);
        }
    }

    if (CharacterAttribute->Ability & ABILITY_PLUS_DAMAGE)
    {
        AttackDamageMin += 15;
        AttackDamageMax += 15;
    }

    *iMinDamage = AttackDamageMin;
    *iMaxDamage = AttackDamageMax;

    return Alpha;
}

void SetTextColor(float r, float g, float b)
{
    glColor3f(r, g, b);
    g_pRenderText->SetTextColor(r * 255, g * 255, b * 255, 255);
}

void SetYellowTextColor()
{
    SetTextColor(1.f, 0.8f, 0.1f);
}

void SetGrayTextColor()
{
    SetTextColor(0.7f, 0.7f, 0.7f);
}

void SetOrangeTextColor()
{
    SetTextColor(0.9f, 0.53f, 0.13f);
}

void SetJewelTextColor()
{
    g_pRenderText->SetFont(g_hFontBold);
    SetYellowTextColor();
}

std::unordered_set<int> boldTextItems = {
    MODEL_JEWEL_OF_BLESS,    MODEL_JEWEL_OF_SOUL,      MODEL_JEWEL_OF_LIFE,       MODEL_JEWEL_OF_CHAOS,
    MODEL_JEWEL_OF_CREATION, MODEL_JEWEL_OF_GUARDIAN,  MODEL_LOCHS_FEATHER,       MODEL_GEMSTONE,
    MODEL_JEWEL_OF_HARMONY,  MODEL_LOWER_REFINE_STONE, MODEL_HIGHER_REFINE_STONE, MODEL_COMPILED_CELE,
    MODEL_COMPILED_SOUL,     MODEL_DEVILS_EYE,         MODEL_DEVILS_KEY,          MODEL_DEVILS_INVITATION,
};

std::unordered_set<int> whiteTextItems = {
    MODEL_SCROLL_OF_CHAOTIC_DISEIER,
    MODEL_SCROLL_OF_FIRE_SCREAM,
};

std::unordered_set<int> yellowTextItems = {

    MODEL_ZEN,
    MODEL_JEWEL_OF_BLESS,
    MODEL_JEWEL_OF_SOUL,
    MODEL_JEWEL_OF_LIFE,
    MODEL_JEWEL_OF_CHAOS,
    MODEL_JEWEL_OF_CREATION,
    MODEL_JEWEL_OF_GUARDIAN,
    MODEL_LOCHS_FEATHER,
    MODEL_GEMSTONE,
    MODEL_JEWEL_OF_HARMONY,
    MODEL_LOWER_REFINE_STONE,
    MODEL_HIGHER_REFINE_STONE,
    MODEL_COMPILED_CELE,
    MODEL_COMPILED_SOUL,
    MODEL_DEVILS_EYE,
    MODEL_DEVILS_KEY,
    MODEL_DEVILS_INVITATION,
    MODEL_BOX_OF_LUCK,
    MODEL_FRUITS,
    MODEL_SPIRIT,
    MODEL_EVENT + 16,
    MODEL_EVENT + 5,
    MODEL_OLD_SCROLL,
    MODEL_ILLUSION_SORCERER_COVENANT,
    MODEL_SCROLL_OF_BLOOD,
    MODEL_POTION + 64,
    MODEL_EVENT + 11,
    MODEL_EVENT + 12,
    MODEL_EVENT + 13,
    MODEL_EVENT + 14,
    MODEL_EVENT + 15,
    MODEL_SUSPICIOUS_SCRAP_OF_PAPER,
    MODEL_GAIONS_ORDER,
    MODEL_FIRST_SECROMICON_FRAGMENT,
    MODEL_SECOND_SECROMICON_FRAGMENT,
    MODEL_THIRD_SECROMICON_FRAGMENT,
    MODEL_FOURTH_SECROMICON_FRAGMENT,
    MODEL_FIFTH_SECROMICON_FRAGMENT,
    MODEL_SIXTH_SECROMICON_FRAGMENT,
    MODEL_COMPLETE_SECROMICON,
    MODEL_POTION + 100,
    MODEL_POTION + 111,
    MODEL_POTION + 112,
    MODEL_POTION + 113,
    MODEL_POTION + 120,
    MODEL_POTION + 121,
    MODEL_POTION + 122,
    MODEL_POTION + 123,
    MODEL_POTION + 124,
    MODEL_POTION + 134,
    MODEL_POTION + 135,
    MODEL_POTION + 136,
    MODEL_POTION + 137,
    MODEL_POTION + 138,
    MODEL_POTION + 139,
    MODEL_POTION + 114,
    MODEL_POTION + 115,
    MODEL_POTION + 116,
    MODEL_POTION + 117,
    MODEL_POTION + 118,
    MODEL_POTION + 119,
    MODEL_POTION + 126,
    MODEL_POTION + 127,
    MODEL_POTION + 128,
    MODEL_POTION + 129,
    MODEL_POTION + 130,
    MODEL_POTION + 131,
    MODEL_POTION + 132,
    MODEL_HELPER + 91,
    MODEL_HELPER + 97,
    MODEL_HELPER + 98,
    MODEL_HELPER + 99,
    MODEL_HELPER + 109,
    MODEL_HELPER + 110,
    MODEL_HELPER + 111,
    MODEL_HELPER + 112,
    MODEL_HELPER + 113,
    MODEL_HELPER + 114,
    MODEL_HELPER + 115,
    MODEL_HELPER + 121,
    MODEL_WING + 25,
    MODEL_LOST_MAP,
    MODEL_SYMBOL_OF_KUNDUN,
};

std::unordered_set<int> orangeTextItems = {
    MODEL_CHERRY_BLOSSOM_PLAYBOX,
    MODEL_CHERRY_BLOSSOM_WINE,
    MODEL_CHERRY_BLOSSOM_RICE_CAKE,
    MODEL_CHERRY_BLOSSOM_FLOWER_PETAL,
    MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH,
    MODEL_DEMON,
    MODEL_SPIRIT_OF_GUARDIAN,
    MODEL_PET_RUDOLF,
    MODEL_PET_PANDA,
    MODEL_PET_UNICORN,
    MODEL_PET_SKELETON,
    MODEL_SNOWMAN_TRANSFORMATION_RING,
    MODEL_PANDA_TRANSFORMATION_RING,
    MODEL_SKELETON_TRANSFORMATION_RING,
    MODEL_PUMPKIN_OF_LUCK,
    MODEL_JACK_OLANTERN_BLESSINGS,
    MODEL_JACK_OLANTERN_WRATH,
    MODEL_JACK_OLANTERN_CRY,
    MODEL_JACK_OLANTERN_FOOD,
    MODEL_JACK_OLANTERN_DRINK,
    MODEL_HELPER + 43,
    MODEL_HELPER + 44,
    MODEL_HELPER + 45,
    MODEL_HELPER + 46,
    MODEL_HELPER + 47,
    MODEL_HELPER + 48,
    MODEL_HELPER + 54,
    MODEL_HELPER + 55,
    MODEL_HELPER + 56,
    MODEL_HELPER + 57,
    MODEL_HELPER + 58,
    MODEL_HELPER + 59,
    MODEL_HELPER + 60,
    MODEL_HELPER + 61,
    MODEL_HELPER + 62,
    MODEL_HELPER + 63,
    MODEL_HELPER + 116,
    MODEL_HELPER + 125,
    MODEL_HELPER + 126,
    MODEL_HELPER + 127,
    MODEL_HELPER + 128,
    MODEL_HELPER + 129,
    MODEL_HELPER + 130,
    MODEL_HELPER + 131,
    MODEL_HELPER + 132,
    MODEL_HELPER + 133,
    MODEL_HELPER + 134,
    MODEL_POTION + 53,
    MODEL_POTION + 54,
    MODEL_POTION + 58,
    MODEL_POTION + 59,
    MODEL_POTION + 60,
    MODEL_POTION + 61,
    MODEL_POTION + 62,
    MODEL_POTION + 70,
    MODEL_POTION + 71,
    MODEL_POTION + 72,
    MODEL_POTION + 73,
    MODEL_POTION + 74,
    MODEL_POTION + 75,
    MODEL_POTION + 76,
    MODEL_POTION + 77,
    MODEL_POTION + 78,
    MODEL_POTION + 79,
    MODEL_POTION + 80,
    MODEL_POTION + 81,
    MODEL_POTION + 82,
    MODEL_POTION + 83,
    MODEL_POTION + 88,
    MODEL_POTION + 89,
    MODEL_POTION + 91,
    MODEL_POTION + 92,
    MODEL_POTION + 93,
    MODEL_POTION + 94,
    MODEL_POTION + 95,
    MODEL_POTION + 96,
    MODEL_POTION + 97,
    MODEL_POTION + 98,
    MODEL_POTION + 141,
    MODEL_POTION + 142,
    MODEL_POTION + 143,
    MODEL_POTION + 144,
    MODEL_POTION + 145,
    MODEL_POTION + 146,
    MODEL_POTION + 147,
    MODEL_POTION + 148,
    MODEL_POTION + 149,
    MODEL_POTION + 150,
    MODEL_WING + 130,
    MODEL_WING + 131,
    MODEL_WING + 132,
    MODEL_WING + 133,
    MODEL_WING + 134,
    MODEL_WING + 135,
};

namespace
{
constexpr size_t GROUND_ITEM_LABEL_CACHE_MAX_ENTRIES = 1500;
constexpr DWORD  GROUND_ITEM_LABEL_CACHE_MAX_IDLE_MS = 10 * 1000;

int g_groundItemLabelBuildBudgetRemaining = 0;

struct GroundItemLabelDescriptor
{
    wchar_t Name[80]{};
    HFONT   Font      = g_hFont;
    DWORD   TextColor = 0xFFFFFFFF;
    DWORD   BgColor   = 0xFF000000;
};

struct GroundItemLabelCacheKey
{
    std::uint32_t FontRevision = 0;
    int  Type                 = -1;
    int  Level                = 0;
    BYTE ExcellentFlags       = 0;
    BYTE AncientDiscriminator = 0;
    BYTE FeatureFlags         = 0;

    bool operator==(const GroundItemLabelCacheKey& other) const
    {
        return FontRevision == other.FontRevision && Type == other.Type && Level == other.Level &&
               ExcellentFlags == other.ExcellentFlags && AncientDiscriminator == other.AncientDiscriminator &&
               FeatureFlags == other.FeatureFlags;
    }
};

struct GroundItemLabelCacheKeyHasher
{
    size_t operator()(const GroundItemLabelCacheKey& key) const
    {
        size_t seed = std::hash<int>{}(key.Type);
        seed ^= key.FontRevision + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        seed ^= std::hash<int>{}(key.Level) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        seed ^= std::hash<unsigned int>{}(static_cast<unsigned int>(key.ExcellentFlags)) + 0x9e3779b9 + (seed << 6) +
                (seed >> 2);
        seed ^= std::hash<unsigned int>{}(static_cast<unsigned int>(key.AncientDiscriminator)) + 0x9e3779b9 +
                (seed << 6) + (seed >> 2);
        seed ^= std::hash<unsigned int>{}(static_cast<unsigned int>(key.FeatureFlags)) + 0x9e3779b9 + (seed << 6) +
                (seed >> 2);
        return seed;
    }
};

struct GroundItemLabelCacheEntry
{
    GLuint TextureId     = 0;
    int    TextWidth     = 0;
    int    TextHeight    = 0;
    int    TextureWidth  = 0;
    int    TextureHeight = 0;
    DWORD  BgColor       = 0;
    DWORD  LastUsedTick  = 0;
};

std::unordered_map<GroundItemLabelCacheKey, GroundItemLabelCacheEntry, GroundItemLabelCacheKeyHasher>
    g_groundItemLabelCache;

DWORD MakeRgba(BYTE red, BYTE green, BYTE blue, BYTE alpha = 255)
{
    return red + (green << 8) + (blue << 16) + (alpha << 24);
}

void SetDescriptorTextColor(GroundItemLabelDescriptor& descriptor, float red, float green, float blue)
{
    descriptor.TextColor = MakeRgba(static_cast<BYTE>(red * 255.f), static_cast<BYTE>(green * 255.f),
                                    static_cast<BYTE>(blue * 255.f), 255);
}

void SetDescriptorYellowTextColor(GroundItemLabelDescriptor& descriptor)
{
    SetDescriptorTextColor(descriptor, 1.f, 0.8f, 0.1f);
}

void SetDescriptorGrayTextColor(GroundItemLabelDescriptor& descriptor)
{
    SetDescriptorTextColor(descriptor, 0.7f, 0.7f, 0.7f);
}

void SetDescriptorOrangeTextColor(GroundItemLabelDescriptor& descriptor)
{
    SetDescriptorTextColor(descriptor, 0.9f, 0.53f, 0.13f);
}

template <size_t BufferSize, typename... Args>
void FormatGroundItemLabelText(wchar_t (&buffer)[BufferSize], const wchar_t* format, Args... args)
{
    _snwprintf_s(buffer, BufferSize, _TRUNCATE, format, args...);
}

template <size_t BufferSize> void CopyGroundItemLabelText(wchar_t (&buffer)[BufferSize], const wchar_t* value)
{
    FormatGroundItemLabelText(buffer, L"%ls", value != nullptr ? value : L"");
}

template <size_t BufferSize, typename... Args>
void AppendGroundItemLabelText(wchar_t (&buffer)[BufferSize], const wchar_t* format, Args... args)
{
    const size_t currentLength = wcslen(buffer);
    if (currentLength >= BufferSize - 1)
    {
        return;
    }

    _snwprintf_s(buffer + currentLength, BufferSize - currentLength, _TRUNCATE, format, args...);
}

GroundItemLabelCacheKey BuildGroundItemLabelCacheKey(OBJECT* o, ITEM* ip)
{
    GroundItemLabelCacheKey key;
    key.FontRevision = mu::pixel::Revision();
    key.Type                 = o->Type;
    key.Level                = ip->Level;
    key.ExcellentFlags       = static_cast<BYTE>(ip->ExcellentFlags);
    key.AncientDiscriminator = static_cast<BYTE>(ip->AncientDiscriminator);
    key.FeatureFlags         = 0;
    if (ip->HasSkill)
    {
        key.FeatureFlags |= 1;
    }
    if (ip->HasLuck)
    {
        key.FeatureFlags |= 2;
    }
    if (ip->OptionLevel > 0)
    {
        key.FeatureFlags |= 4;
    }
    return key;
}

int GetNextPowerOfTwo(int value)
{
    int result = 1;
    while (result < value)
    {
        result <<= 1;
    }

    return result;
}

void DeleteGroundItemLabelTexture(GLuint textureId)
{
    if (textureId != 0)
    {
        // DXP-12: RHI::DestroyTexture invalidates BindState's texture cache internally.
        RHI::DestroyTexture(RHI::TextureHandle{textureId});
    }
}

void PruneGroundItemLabelCache(DWORD currentTick)
{
    for (auto cacheEntryIterator = g_groundItemLabelCache.begin(); cacheEntryIterator != g_groundItemLabelCache.end();)
    {
        if (currentTick - cacheEntryIterator->second.LastUsedTick > GROUND_ITEM_LABEL_CACHE_MAX_IDLE_MS)
        {
            DeleteGroundItemLabelTexture(cacheEntryIterator->second.TextureId);
            cacheEntryIterator = g_groundItemLabelCache.erase(cacheEntryIterator);
        }
        else
        {
            ++cacheEntryIterator;
        }
    }

    if (g_groundItemLabelCache.size() > GROUND_ITEM_LABEL_CACHE_MAX_ENTRIES)
    {
        const size_t entryCountToEvict = g_groundItemLabelCache.size() - GROUND_ITEM_LABEL_CACHE_MAX_ENTRIES;
        std::vector<decltype(g_groundItemLabelCache.begin())> cacheEntryIterators;
        cacheEntryIterators.reserve(g_groundItemLabelCache.size());

        for (auto cacheEntryIterator = g_groundItemLabelCache.begin();
             cacheEntryIterator != g_groundItemLabelCache.end(); ++cacheEntryIterator)
        {
            cacheEntryIterators.push_back(cacheEntryIterator);
        }

        std::nth_element(
            cacheEntryIterators.begin(), cacheEntryIterators.begin() + entryCountToEvict, cacheEntryIterators.end(),
            [](const auto& left, const auto& right) { return left->second.LastUsedTick < right->second.LastUsedTick; });

        for (size_t i = 0; i < entryCountToEvict; ++i)
        {
            DeleteGroundItemLabelTexture(cacheEntryIterators[i]->second.TextureId);
            g_groundItemLabelCache.erase(cacheEntryIterators[i]);
        }
    }
}

static bool LabelGroundOrbAndGem(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_ORB_OF_SUMMONING)
    {
        SetDescriptorGrayTextColor(descriptor);
        FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", SkillAttribute[30 + ItemLevel].Name, I18N::Game::Jewel);
        return true;
    }
    if (COMGEM::NOGEM != COMGEM::Check_Jewel_Com(o->Type, true))
    {
        int iJewelItemIndex = COMGEM::GetJewelIndex(COMGEM::Check_Jewel_Com(o->Type, true), COMGEM::eGEM_NAME);
        descriptor.Font     = g_hFontBold;
        SetDescriptorYellowTextColor(descriptor);
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::Lookup(iJewelItemIndex));
        return true;
    }
    if (o->Type == MODEL_COMPILED_CELE)
    {
        CopyGroundItemLabelText(descriptor.Name,
                                ItemAttribute[static_cast<int>(MODEL_JEWEL_OF_BLESS) - MODEL_ITEM].Name);
        return true;
    }
    if (o->Type == MODEL_COMPILED_SOUL)
    {
        CopyGroundItemLabelText(descriptor.Name,
                                ItemAttribute[static_cast<int>(MODEL_JEWEL_OF_SOUL) - MODEL_ITEM].Name);
        return true;
    }
    if (o->Type == MODEL_BOX_OF_LUCK && ItemLevel == 7)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::BoxOfHeaven);
        return true;
    }
    if (o->Type == MODEL_POTION + 12)
    {
        switch (ItemLevel)
        {
            case 0:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::Zen);
                break;
            case 1:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::Heart);
                break;
            case 2:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::ChaosEventGiftCertificate);
                break;
        }
        return true;
    }
    return false;
}

static bool LabelGroundFruitOrSpirit(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_FRUITS)
    {
        switch (ItemLevel)
        {
            case 0:
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", I18N::Game::ENG,
                                          ItemAttribute[o->Type - MODEL_ITEM].Name);
                break;
            case 1:
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", I18N::Game::STA,
                                          ItemAttribute[o->Type - MODEL_ITEM].Name);
                break;
            case 2:
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", I18N::Game::AGI,
                                          ItemAttribute[o->Type - MODEL_ITEM].Name);
                break;
            case 3:
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", I18N::Game::STR,
                                          ItemAttribute[o->Type - MODEL_ITEM].Name);
                break;
            case 4:
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", I18N::Game::Command,
                                          ItemAttribute[o->Type - MODEL_ITEM].Name);
                break;
        }
        return true;
    }
    if (o->Type == MODEL_SPIRIT)
    {
        switch (ItemLevel)
        {
            case 0:
                FormatGroundItemLabelText(descriptor.Name, L"%ls of %ls", ItemAttribute[o->Type - MODEL_ITEM].Name,
                                          I18N::Game::DarkHorse);
                break;
            case 1:
                FormatGroundItemLabelText(descriptor.Name, L"%ls of %ls", ItemAttribute[o->Type - MODEL_ITEM].Name,
                                          I18N::Game::DarkRaven);
                break;
        }
        return true;
    }
    return false;
}

static bool LabelGroundEventMaterial(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_EVENT + 16)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::CrestOfMonarch);
        return true;
    }
    if (o->Type == MODEL_EVENT + 4)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::StarOfSacredBirth);
        return true;
    }
    if (o->Type == MODEL_EVENT + 5)
    {
        switch (ItemLevel)
        {
            case 14:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::BlueLuckyPouch);
                break;

            case 15:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::RedLuckyPouch);
                break;

            default:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::Firecracker);
                break;
        }
        return true;
    }
    if (o->Type == MODEL_EVENT + 6)
    {
        if (ItemLevel == 13)
        {
            SetDescriptorYellowTextColor(descriptor);
            CopyGroundItemLabelText(descriptor.Name, I18N::Game::HeartOfDarkLord);
        }
        else
        {
            CopyGroundItemLabelText(descriptor.Name, I18N::Game::HeartOfLove);
        }
        return true;
    }
    if (o->Type == MODEL_EVENT + 7)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::OliveOfLove);
        return true;
    }
    if (o->Type == MODEL_EVENT + 8)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::SilverMedal);
        return true;
    }
    if (o->Type == MODEL_EVENT + 9)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::GoldMedal);
        return true;
    }
    if (o->Type == MODEL_EVENT + 10)
    {
        FormatGroundItemLabelText(descriptor.Name, L"%ls +%d", I18N::Game::BoxOfKundun, ItemLevel - 7);
        return true;
    }
    return false;
}

static bool LabelGroundWrappedGift(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_RED_RIBBON_BOX)
    {
        SetDescriptorTextColor(descriptor, 1.f, 0.3f, 0.3f);
        return true;
    }
    if (o->Type == MODEL_GREEN_RIBBON_BOX)
    {
        SetDescriptorTextColor(descriptor, 0.3f, 1.0f, 0.3f);
        return true;
    }
    if (o->Type == MODEL_BLUE_RIBBON_BOX)
    {
        SetDescriptorTextColor(descriptor, 0.3f, 0.3f, 1.f);
        return true;
    }
    if (o->Type == MODEL_PINK_CHOCOLATE_BOX)
    {
        if (ItemLevel == 0)
        {
            SetDescriptorTextColor(descriptor, 1.f, 0.3f, 1.f);
        }
        else if (ItemLevel == 1)
        {
            SetDescriptorTextColor(descriptor, 1.f, 0.3f, 1.f);
            CopyGroundItemLabelText(descriptor.Name, I18N::Game::LilacCandyBox);
        }
        return true;
    }
    if (o->Type == MODEL_RED_CHOCOLATE_BOX)
    {
        if (ItemLevel == 0)
        {
            SetDescriptorTextColor(descriptor, 1.0f, 0.3f, 0.3f);
        }
        else if (ItemLevel == 1)
        {
            SetDescriptorTextColor(descriptor, 1.0f, 0.3f, 0.3f);
            CopyGroundItemLabelText(descriptor.Name, I18N::Game::OrangeCandyBox);
        }
        return true;
    }
    if (o->Type == MODEL_BLUE_CHOCOLATE_BOX)
    {
        if (ItemLevel == 0)
        {
            SetDescriptorTextColor(descriptor, 0.3f, 0.3f, 1.f);
        }
        else if (ItemLevel == 1)
        {
            SetDescriptorTextColor(descriptor, 0.3f, 0.3f, 1.f);
            CopyGroundItemLabelText(descriptor.Name, I18N::Game::NavyCandyBox);
        }
        return true;
    }
    return false;
}

static bool LabelGroundEventToken(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_EVENT + 21)
    {
        SetDescriptorTextColor(descriptor, 1.f, 0.3f, 1.f);
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::LilacCandyBox);
        return true;
    }
    if (o->Type == MODEL_EVENT + 22)
    {
        SetDescriptorTextColor(descriptor, 1.0f, 0.3f, 0.3f);
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::OrangeCandyBox);
        return true;
    }
    if (o->Type == MODEL_EVENT + 23)
    {
        SetDescriptorTextColor(descriptor, 0.3f, 0.3f, 1.f);
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::NavyCandyBox);
        return true;
    }
    if (o->Type == MODEL_EVENT + 11)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::Stone);
        return true;
    }
    if (o->Type == MODEL_EVENT + 12)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::RingOfHonor);
        return true;
    }
    if (o->Type == MODEL_EVENT + 13)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::DarkStone);
        return true;
    }
    if (o->Type == MODEL_EVENT + 14)
    {
        switch (ItemLevel)
        {
            case 2:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::RingOfWarrior);
                break;
            case 3:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::RingOfGlory);
                break;
            default:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::RingOfWarrior);
                break;
        }
        return true;
    }
    if (o->Type == MODEL_EVENT + 15)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::RingOfWizard);
        return true;
    }
    return false;
}

static bool LabelGroundRingOrSiegeItem(OBJECT* o, int ItemLevel, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_TRANSFORMATION_RING && static_cast<std::size_t>(ItemLevel) < std::size(SommonTable))
    {
        for (int i = 0; i < MAX_MONSTER; i++)
        {
            if (SommonTable[ItemLevel] == MonsterScript[i].Type)
            {
                FormatGroundItemLabelText(descriptor.Name, L"%ls %ls", MonsterScript[i].Name,
                                          I18N::Game::TransformationRing);
                break;
            }
        }
        return true;
    }
    if (o->Type == MODEL_POTION + 21 && ItemLevel == 3)
    {
        SetDescriptorYellowTextColor(descriptor);
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::SignOfLord);
        return true;
    }
    if (o->Type == MODEL_SIEGE_POTION)
    {
        switch (ItemLevel)
        {
            case 0:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::PotionOfBless);
                break;
            case 1:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::PotionOfSoul);
                break;
        }
        return true;
    }
    if (o->Type == MODEL_HELPER + 7)
    {
        switch (ItemLevel)
        {
            case 0:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::Archer);
                break;
            case 1:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::Spearman);
                break;
        }
        return true;
    }
    if (o->Type == MODEL_LIFE_STONE_ITEM)
    {
        switch (ItemLevel)
        {
            case 0:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::ScrollOfGuardian);
                break;
            case 1:
                CopyGroundItemLabelText(descriptor.Name, I18N::Game::PlaceLifeStone);
                break;
        }
        return true;
    }
    return false;
}

static bool LabelGroundSeedOrCharm(OBJECT* o, GroundItemLabelDescriptor& descriptor)
{
    if (o->Type == MODEL_EVENT + 18)
    {
        CopyGroundItemLabelText(descriptor.Name, I18N::Game::PlaceLifeStone);
        return true;
    }
    if ((o->Type >= MODEL_SEED_FIRE && o->Type <= MODEL_SEED_EARTH) ||
                 (o->Type >= MODEL_SPHERE_MONO && o->Type <= MODEL_SPHERE_5) ||
                 (o->Type >= MODEL_SEED_SPHERE_FIRE_1 && o->Type <= MODEL_SEED_SPHERE_EARTH_5))
    {
        SetDescriptorTextColor(descriptor, 0.7f, 0.4f, 1.0f);
        CopyGroundItemLabelText(descriptor.Name, ItemAttribute[o->Type - MODEL_ITEM].Name);
        return true;
    }
    if (o->Type == MODEL_HELPER + 66)
    {
        SetDescriptorTextColor(descriptor, 0.6f, 0.4f, 1.0f);
        return true;
    }
    if (o->Type >= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_BEGIN &&
                 o->Type <= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_END)
    {
        SetDescriptorOrangeTextColor(descriptor);
        return true;
    }
    if (o->Type >= MODEL_ITEM && o->Type < MODEL_ITEM + MAX_ITEM &&
                 (whiteTextItems.count(o->Type) > 0 || yellowTextItems.count(o->Type) > 0 ||
                  orangeTextItems.count(o->Type) > 0))
    {
        // Color was already set by Block 1 (white/yellow/orange). No override needed.
        return true;
    }
    return false;
}

static void ApplyGroundEquipmentTint(OBJECT* o, ITEM* ip, int ItemLevel, int ItemOption,
                                     GroundItemLabelDescriptor& descriptor)
{
    if (IsDivineArchangelWeaponModel(o->Type))
    {
        SetDescriptorTextColor(descriptor, 1.f, 0.1f, 1.f);
    }
    else if (g_SocketItemMgr.IsSocketItem(o))
    {
        SetDescriptorTextColor(descriptor, 0.7f, 0.4f, 1.0f);
    }
    else if ((ItemOption & 63) > 0 && (o->Type < MODEL_WINGS_OF_SPIRITS || o->Type > MODEL_WINGS_OF_DARKNESS) &&
             o->Type != MODEL_CAPE_OF_LORD && (o->Type < MODEL_WING_OF_STORM || o->Type > MODEL_CAPE_OF_EMPEROR) &&
             (o->Type < MODEL_WINGS_OF_DESPAIR || o->Type > MODEL_WING_OF_DIMENSION) &&
             !(o->Type >= MODEL_CAPE_OF_FIGHTER && o->Type <= MODEL_CAPE_OF_OVERRULE))
    {
        SetDescriptorTextColor(descriptor, 0.1f, 1.f, 0.5f);
    }
    else if (ItemLevel >= 7)
    {
        SetDescriptorYellowTextColor(descriptor);
    }
    else if (ip->HasSkill || ip->HasLuck || ip->OptionLevel > 0)
    {
        SetDescriptorTextColor(descriptor, 0.4f, 0.7f, 1.f);
    }
    else if (ItemLevel == 0)
    {
        SetDescriptorGrayTextColor(descriptor);
    }
    else if (ItemLevel < 3)
    {
        SetDescriptorTextColor(descriptor, 0.9f, 0.9f, 0.9f);
    }
    else if (ItemLevel < 5)
    {
        SetDescriptorTextColor(descriptor, 1.f, 0.5f, 0.2f);
    }
    else if (ItemLevel < 7)
    {
        SetDescriptorTextColor(descriptor, 0.4f, 0.7f, 1.f);
    }
}

static void AppendGroundEquipmentOptions(OBJECT* o, ITEM* ip, GroundItemLabelDescriptor& descriptor)
{
    wchar_t SetName[64]{};
    if (g_csItemOption.GetSetItemName(SetName, o->Type - MODEL_ITEM, ip->AncientDiscriminator))
    {
        SetDescriptorTextColor(descriptor, 0.f, 1.f, 0.f);
        descriptor.Font      = g_hFontBold;
        descriptor.TextColor = MakeRgba(0, 255, 0, 255);
        descriptor.BgColor   = MakeRgba(60, 60, 200, 255);

        wchar_t formattedName[_countof(descriptor.Name)]{};
        FormatGroundItemLabelText(formattedName, L"%ls%ls", SetName, descriptor.Name);
        CopyGroundItemLabelText(descriptor.Name, formattedName);
    }

    if (ip->HasSkill)
    {
        if (o->Type != MODEL_HORN_OF_DINORANT)
        {
            AppendGroundItemLabelText(descriptor.Name, L"%ls", I18N::Game::Skill);
        }
        else
        {
            AppendGroundItemLabelText(descriptor.Name, L"%ls", L" +");
            AppendGroundItemLabelText(descriptor.Name, L"%ls", I18N::Game::KnightSpecificSkill);
        }
    }
    if (ip->OptionLevel > 0)
    {
        AppendGroundItemLabelText(descriptor.Name, L"%ls", I18N::Game::Option);
    }
    if (ip->HasLuck)
    {
        AppendGroundItemLabelText(descriptor.Name, L"%ls", I18N::Game::Luck);
    }
}

void BuildGroundItemLabelDescriptor(OBJECT* o, ITEM* ip, GroundItemLabelDescriptor& descriptor)
{
    auto ItemLevel  = ip->Level;
    auto ItemOption = ip->ExcellentFlags;

    descriptor.Font      = g_hFont;
    descriptor.TextColor = MakeRgba(255, 255, 255, 255);
    descriptor.BgColor   = MakeRgba(0, 0, 0, 255);

    // Use the item name by default, only when o->Type is in MODEL_ITEM range
    // Items with special types (e.g. MODEL_EVENT + N) are handled by overrides below
    if (o->Type >= MODEL_ITEM && o->Type < MODEL_ITEM + MAX_ITEM)
    {
        if (o->Type == MODEL_ZEN)  // Zen
        {
            FormatGroundItemLabelText(descriptor.Name, L"%ls %d", ItemAttribute[o->Type - MODEL_ITEM].Name, ItemLevel);
        }
        else if (ItemLevel == 0)
        {
            CopyGroundItemLabelText(descriptor.Name, ItemAttribute[o->Type - MODEL_ITEM].Name);
        }
        else
        {
            FormatGroundItemLabelText(descriptor.Name, L"%ls +%d", ItemAttribute[o->Type - MODEL_ITEM].Name, ItemLevel);
        }
    }

    if (boldTextItems.count(o->Type) > 0)
    {
        descriptor.Font = g_hFontBold;
    }

    if (whiteTextItems.count(o->Type) > 0)
    {
        SetDescriptorTextColor(descriptor, 1.f, 1.f, 1.f);
    }
    else if (yellowTextItems.count(o->Type) > 0)
    {
        SetDescriptorYellowTextColor(descriptor);
    }
    else if (orangeTextItems.count(o->Type) > 0)
    {
        SetDescriptorOrangeTextColor(descriptor);
    }
    if (LabelGroundOrbAndGem(o, ItemLevel, descriptor))
        return;
    if (LabelGroundFruitOrSpirit(o, ItemLevel, descriptor))
        return;
    if (LabelGroundEventMaterial(o, ItemLevel, descriptor))
        return;
    if (LabelGroundWrappedGift(o, ItemLevel, descriptor))
        return;
    if (LabelGroundEventToken(o, ItemLevel, descriptor))
        return;
    if (LabelGroundRingOrSiegeItem(o, ItemLevel, descriptor))
        return;
    if (LabelGroundSeedOrCharm(o, descriptor))
        return;
    ApplyGroundEquipmentTint(o, ip, ItemLevel, ItemOption, descriptor);
    AppendGroundEquipmentOptions(o, ip, descriptor);
}

void ApplyGroundItemLabelDescriptor(const GroundItemLabelDescriptor& descriptor)
{
    g_pRenderText->SetFont(descriptor.Font);
    g_pRenderText->SetTextColor(descriptor.TextColor);
    g_pRenderText->SetBgColor(descriptor.BgColor);
}

static bool UploadGroundLabelTexture(SIZE textSize, int textureWidth, int textureHeight,
                                   const std::vector<DWORD>& textureBuffer, const GroundItemLabelDescriptor& descriptor,
                                   GroundItemLabelCacheEntry& cacheEntry)
{
    // DXP-12: textureBuffer is already RGBA8 (DWORD-packed pixelColor, alpha from font AA) --
    // no format conversion needed here, unlike GlobalBitmap.cpp's JPEG path.
    RHI::TextureDesc desc;
    desc.width       = textureWidth;
    desc.height      = textureHeight;
    desc.filter      = RHI::TexFilter::Nearest;
    desc.wrap        = RHI::TexWrap::Clamp;
    GLuint textureId = RHI::CreateTexture(desc, textureBuffer.data()).id;
    if (textureId == 0)
    {
        return false;
    }

    cacheEntry.TextureId     = textureId;
    cacheEntry.TextWidth     = textSize.cx;
    cacheEntry.TextHeight    = textSize.cy;
    cacheEntry.TextureWidth  = textureWidth;
    cacheEntry.TextureHeight = textureHeight;
    cacheEntry.BgColor       = descriptor.BgColor;
    return true;
}

bool CreateGroundItemLabelTexture(const GroundItemLabelDescriptor& descriptor, GroundItemLabelCacheEntry& cacheEntry)
{
    HDC   fontDc     = g_pRenderText->GetFontDC();
    BYTE* fontBuffer = g_pRenderText->GetFontBuffer();
    if (fontDc == nullptr || fontBuffer == nullptr || descriptor.Name[0] == L'\0')
    {
        return false;
    }

    g_pRenderText->SetFont(descriptor.Font);

    SIZE textSize{};
    MuGameTextExtent(fontDc, descriptor.Name, lstrlen(descriptor.Name), &textSize);
    if (textSize.cx <= 0 || textSize.cy <= 0)
    {
        return false;
    }

    // The CPU renderer clears its complete measured rectangle before painting.
    // Do not queue a separate GDI FillRect: it could flush after our direct DIB write.
    ::SetBkColor(fontDc, RGB(0, 0, 0));
    ::SetTextColor(fontDc, RGB(255, 255, 255));
    MuGameTextOut(fontDc, 0, 0, descriptor.Name, lstrlen(descriptor.Name));

    SIZE fontDcSize         = {static_cast<int>(640 * g_fScreenRate_x), static_cast<int>(480 * g_fScreenRate_y)};
    int  sourcePitch        = ((fontDcSize.cx * 24 + 31) & ~31) >> 3;
    int  sourceBufferLength = sourcePitch * fontDcSize.cy;

    int textureWidth  = GetNextPowerOfTwo(textSize.cx);
    int textureHeight = GetNextPowerOfTwo(textSize.cy);

    std::vector<DWORD> textureBuffer(static_cast<size_t>(textureWidth) * textureHeight, 0);
    for (int y = 0; y < textSize.cy; ++y)
    {
        int sourceIndex      = y * sourcePitch;
        int destinationIndex = y * textureWidth;
        for (int x = 0; x < textSize.cx; ++x)
        {
            if (sourceIndex + 2 >= sourceBufferLength)
            {
                return false;
            }

            DWORD pixelColor = 0;
            if (*(fontBuffer + sourceIndex) == 255)
            {
                pixelColor = descriptor.TextColor;
            }
            else if (*(fontBuffer + sourceIndex) != 0)
            {
                DWORD alpha = *(fontBuffer + sourceIndex);
                alpha += *(fontBuffer + sourceIndex + 1);
                alpha += *(fontBuffer + sourceIndex + 2);
                alpha /= 3;
                alpha <<= 24;
                alpha |= 0x00FFFFFF;
                pixelColor = descriptor.TextColor & alpha;
            }

            textureBuffer[destinationIndex] = pixelColor;
            sourceIndex += 3;
            destinationIndex += 1;
        }
    }

    return UploadGroundLabelTexture(textSize, textureWidth, textureHeight, textureBuffer, descriptor, cacheEntry);
}

void RenderGroundItemLabelTexture(OBJECT* o, const GroundItemLabelCacheEntry& cacheEntry)
{
    if (cacheEntry.TextureId == 0)
    {
        return;
    }

    // Match RenderText center behavior: subtract integer half-width to avoid half-pixel blur on odd widths.
    float renderX = static_cast<float>(o->ScreenX) * g_fScreenRate_x - static_cast<float>(cacheEntry.TextWidth / 2);
    float renderY = static_cast<float>(o->ScreenY - 15) * g_fScreenRate_y;

    if (cacheEntry.BgColor != 0)
    {
        EnableAlphaTest();
        glColor4ub(GetRed(cacheEntry.BgColor), GetGreen(cacheEntry.BgColor), GetBlue(cacheEntry.BgColor),
                   GetAlpha(cacheEntry.BgColor));
        RenderColor(renderX / g_fScreenRate_x, renderY / g_fScreenRate_y,
                    static_cast<float>(cacheEntry.TextWidth) / g_fScreenRate_x,
                    static_cast<float>(cacheEntry.TextHeight) / g_fScreenRate_y);
        EndRenderColor();
    }

    glColor4f(1.f, 1.f, 1.f, 1.f);
    float textureUWidth  = (cacheEntry.TextWidth + 0.01f) / static_cast<float>(cacheEntry.TextureWidth);
    float textureVHeight = (cacheEntry.TextHeight + 0.01f) / static_cast<float>(cacheEntry.TextureHeight);
    RenderBitmap(-static_cast<int>(cacheEntry.TextureId), renderX, renderY, static_cast<float>(cacheEntry.TextWidth),
                 static_cast<float>(cacheEntry.TextHeight), 0.f, 0.f, textureUWidth, textureVHeight, false, false);
}

bool RenderGroundItemLabelCached(OBJECT* o, ITEM* ip)
{
    GroundItemLabelCacheKey cacheKey    = BuildGroundItemLabelCacheKey(o, ip);
    DWORD                   currentTick = timeGetTime();

    auto cacheIterator = g_groundItemLabelCache.find(cacheKey);
    if (cacheIterator != g_groundItemLabelCache.end())
    {
        cacheIterator->second.LastUsedTick = currentTick;
        RenderGroundItemLabelTexture(o, cacheIterator->second);
        return true;
    }

    if (g_groundItemLabelBuildBudgetRemaining <= 0)
    {
        return false;
    }

    --g_groundItemLabelBuildBudgetRemaining;

    GroundItemLabelDescriptor descriptor;
    BuildGroundItemLabelDescriptor(o, ip, descriptor);

    GroundItemLabelCacheEntry cacheEntry;
    if (!CreateGroundItemLabelTexture(descriptor, cacheEntry))
    {
        return false;
    }

    cacheEntry.LastUsedTick = currentTick;

    auto insertResult = g_groundItemLabelCache.emplace(cacheKey, cacheEntry);
    if (!insertResult.second)
    {
        DeleteGroundItemLabelTexture(cacheEntry.TextureId);
    }

    PruneGroundItemLabelCache(currentTick);

    auto insertedIterator = g_groundItemLabelCache.find(cacheKey);
    if (insertedIterator != g_groundItemLabelCache.end())
    {
        RenderGroundItemLabelTexture(o, insertedIterator->second);
        return true;
    }

    return false;
}
}

void ClearGroundItemLabelCache()
{
    WorldObject::ClearLabelTextureCache(g_groundItemLabelCache, DeleteGroundItemLabelTexture);
}

void SetGroundItemLabelBuildBudget(int buildBudget)
{
    g_groundItemLabelBuildBudgetRemaining = buildBudget > 0 ? buildBudget : 0;

    constexpr DWORD pruneIntervalMs = 250;
    static DWORD    lastPruneTick   = 0;
    DWORD           currentTick     = timeGetTime();

    if (!g_groundItemLabelCache.empty() && (g_groundItemLabelCache.size() > GROUND_ITEM_LABEL_CACHE_MAX_ENTRIES ||
                                            lastPruneTick == 0 || currentTick - lastPruneTick >= pruneIntervalMs))
    {
        PruneGroundItemLabelCache(currentTick);
        lastPruneTick = currentTick;
    }
}

void RenderItemName(int i, OBJECT* o, ITEM* ip, bool Sort)
{
    (void)i;

    if (!Sort)
    {
        GroundItemLabelDescriptor descriptor;
        BuildGroundItemLabelDescriptor(o, ip, descriptor);
        ApplyGroundItemLabelDescriptor(descriptor);
        g_pRenderText->RenderText(MouseX, MouseY - 15, descriptor.Name, 0, 0, RT3_WRITE_CENTER);
    }
    else
    {
        RenderGroundItemLabelCached(o, ip);
    }

    g_pRenderText->SetTextColor(255, 230, 200, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 255);
}

int GetScreenWidth()
{
    int iWidth = 0;

    // TODO: Refactor this. Wouldn't it be easier to just count how many windows are open? ;)

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY) &&
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY_EXT) &&
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MYSHOP_INVENTORY))
    {
        iWidth = REFERENCE_WIDTH - (190 * 3);
    }
    else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY) &&
             (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCSHOP) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_STORAGE_EXT) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MIXINVENTORY) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_TRADE) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MYSHOP_INVENTORY) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY_EXT) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYCOIN_REGISTRATION) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND)))
    {
        iWidth = REFERENCE_WIDTH - (190 * 2);
    }
    else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER) &&
             (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MYQUEST) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC)))
    {
        iWidth = REFERENCE_WIDTH - (190 * 2);
    }
    else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER) &&
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_PET))
    {
        iWidth = REFERENCE_WIDTH - (190 * 2);
    }
    else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_REFINERY))
    {
        iWidth = REFERENCE_WIDTH - (190 * 2);
    }
    else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INVENTORY) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_PARTY) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCGUILDMASTER) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GUILDINFO) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GUARDSMAN) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_SENATUS) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GATEKEEPER) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MYQUEST) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_SERVERDIVISION) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_COMMAND) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPCQUEST) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GATESWITCH) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CATAPULT) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_DEVILSQUARE) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_BLOODCASTLE) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GOLD_BOWMAN) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GOLD_BOWMAN_LENA) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_DUELWATCH) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_EMPIREGUARDIAN_NPC) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_DOPPELGANGER_NPC) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_UNITEDMARKETPLACE_NPC_JULIA) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_GENSRANKING) ||
             g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MUHELPER))
    {
        iWidth = REFERENCE_WIDTH - 190;
    }
    else
    {
        iWidth = REFERENCE_WIDTH;
    }

    return iWidth;
}

void ClearInventory()
{
    for (int i = 0; i < MAX_EQUIPMENT; i++)
    {
        CharacterMachine->Equipment[i].Type   = -1;
        CharacterMachine->Equipment[i].Number = 0;
    }
    for (int i = 0; i < MAX_INVENTORY; i++)
    {
        Inventory[i].Type   = -1;
        Inventory[i].Number = 0;
    }
    for (int i = 0; i < MAX_INVENTORY_EXT; i++)
    {
        InventoryExt[i].Type   = -1;
        InventoryExt[i].Number = 0;
    }
    for (int i = 0; i < MAX_SHOP_INVENTORY; i++)
    {
        ShopInventory[i].Type   = -1;
        ShopInventory[i].Number = 0;
    }

    COMGEM::Init();
}

void SetItemColor(int index, ITEM* Inv, int color)
{
    if (Inv == nullptr || index < 0 || index >= MAX_TRADE_INVENTORY || Inv[index].Type < 0 ||
        Inv[index].Type >= MAX_ITEM)
    {
        return;
    }

    int Width  = ItemAttribute[Inv[index].Type].Width;
    int Height = ItemAttribute[Inv[index].Type].Height;

    for (int k = Inv[index].y; k < Inv[index].y + Height; k++)
    {
        if (k < 0 || k >= ROW_TRADE_INVENTORY)
            continue;
        for (int l = Inv[index].x; l < Inv[index].x + Width; l++)
        {
            if (l < 0 || l >= COLUMN_TRADE_INVENTORY)
                continue;
            int Number        = k * COLUMN_TRADE_INVENTORY + l;
            Inv[Number].Color = color;
        }
    }
}

static int CompareInventoryValue(int left, int right)
{
    if (left < right) return -1;
    if (left > right) return 1;
    return 0;
}

struct InventoryImprovement
{
    int present{};
    int value{};
};

static InventoryImprovement LastInventoryImprovement(const ITEM& item)
{
    InventoryImprovement result{};
    for (int i = 0; i < item.SpecialNum; ++i)
    {
        switch (item.Special[i])
        {
            case AT_IMPROVE_DAMAGE:
            case AT_IMPROVE_MAGIC:
            case AT_IMPROVE_CURSE:
            case AT_IMPROVE_BLOCKING:
            case AT_IMPROVE_DEFENSE:
                result = {1, item.SpecialValue[i]};
                break;
        }
    }
    return result;
}

int CompareItem(ITEM item1, ITEM item2)
{
    if (item1.Type != item2.Type) return 2;
    if (item1.Class != item2.Class) return 0;
    if (const int level = CompareInventoryValue(item1.Level, item2.Level)) return level;
    if (const int skill = CompareInventoryValue(bool(item1.HasSkill), bool(item2.HasSkill))) return skill;
    if (const int excellent = CompareInventoryValue(item1.ExcellentFlags, item2.ExcellentFlags)) return excellent;
    if (const int count = CompareInventoryValue(item1.SpecialNum, item2.SpecialNum)) return count;
    const auto left = LastInventoryImprovement(item1);
    const auto right = LastInventoryImprovement(item2);
    if (left.present < right.present || left.value < right.value) return -1;
    if (left.present > right.present || left.value > right.value) return 1;
    return CompareInventoryValue(item1.Durability, item2.Durability);
}

bool       EquipmentItem = false;
extern int BuyCost;

OBJECT ObjectSelect;


void InventoryColor(ITEM* p)
{
    switch (p->Color)
    {
        case 0:
            glColor3f(1.f, 1.f, 1.f);
            break;
        case 1:
            glColor3f(0.8f, 0.8f, 0.8f);
            break;
        case 2:
            glColor3f(0.6f, 0.7f, 1.f);
            break;
        case 3:
            glColor3f(1.f, 0.2f, 0.1f);
            break;
        case 4:
            glColor3f(0.5f, 1.f, 0.6f);
            break;
        case 5:
            glColor4f(0.8f, 0.7f, 0.f, 1.f);
            break;
        case 6:
            glColor4f(0.8f, 0.5f, 0.f, 1.f);
            break;
        case 7:
            glColor4f(0.8f, 0.3f, 0.3f, 1.f);
            break;
        case 8:
            glColor4f(1.0f, 0.f, 0.f, 1.f);
            break;
        case 99:
            glColor3f(1.f, 0.2f, 0.1f);
            break;
    }
}

static void DrawEquipmentSlotBox(int startX, int startY, int slot, int bitmap, float x, float y,
                                float width, float height, float textureSpan)
{
    InventoryColor(&CharacterMachine->Equipment[slot]);
    RenderBitmap(BITMAP_INVENTORY + bitmap, startX + x, startY + y, width, height,
                 0.f, 0.f, width / textureSpan, height / textureSpan);
}

void RenderEqiupmentBox()
{
    int   StartX = InventoryStartX;
    int   StartY = InventoryStartY;

    EnableAlphaTest();

    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_HELPER, 15, 15.f, 46.f, 40.f, 40.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_WING, 14, 115.f, 46.f, 60.f, 40.f, 64.f);
    if (gCharacterManager.GetBaseClass(CharacterAttribute->Class) != CLASS_DARK)
        DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_HELM, 3, 75.f, 46.f, 40.f, 40.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_ARMOR, 4, 75.f, 89.f, 40.f, 60.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_PANTS, 5, 75.f, 152.f, 40.f, 40.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_WEAPON_RIGHT, 6, 15.f, 89.f, 40.f, 60.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_WEAPON_LEFT, 16, 134.f, 89.f, 40.f, 60.f, 64.f);
    if (gCharacterManager.GetBaseClass(CharacterAttribute->Class) != CLASS_RAGEFIGHTER)
        DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_GLOVES, 7, 15.f, 152.f, 40.f, 40.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_BOOTS, 8, 134.f, 152.f, 40.f, 40.f, 64.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_AMULET, 9, 55.f, 89.f, 20.f, 20.f, 32.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_RING_RIGHT, 10, 55.f, 152.f, 20.f, 20.f, 32.f);
    DrawEquipmentSlotBox(StartX, StartY, EQUIPMENT_RING_LEFT, 10, 115.f, 152.f, 20.f, 20.f, 32.f);
}

void RenderEqiupmentPart3D(int Index, float sx, float sy, float Width, float Height)
{
    ITEM* p = &CharacterMachine->Equipment[Index];
    if (p->Type != -1)
    {
        if (p->Number > 0)
            RenderItem3D(sx, sy, Width, Height, p->Type, p->Level, p->ExcellentFlags, p->AncientDiscriminator, false);
    }
}

static void DrawEquipmentSlotThumbnail(int slot, float x, float y, float width, float height)
{
    InventoryColor(&CharacterMachine->Equipment[slot]);
    RenderEqiupmentPart3D(slot, x, y, width, height);
}

void RenderEqiupment3D()
{
    int   StartX = InventoryStartX;
    int   StartY = InventoryStartY;
    DrawEquipmentSlotThumbnail(EQUIPMENT_HELPER, StartX + 15.f, StartY + 46.f, 40.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_WING, StartX + 115.f, StartY + 46.f, 60.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_HELM, StartX + 75.f, StartY + 46.f, 40.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_ARMOR, StartX + 75.f, StartY + 89.f - 10, 40.f, 60.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_PANTS, StartX + 75.f, StartY + 152.f, 40.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_WEAPON_RIGHT, StartX + 15.f, StartY + 89.f, 40.f, 60.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_WEAPON_LEFT, StartX + 134.f, StartY + 89.f, 40.f, 60.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_GLOVES, StartX + 15.f, StartY + 152.f, 40.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_BOOTS, StartX + 134.f, StartY + 152.f, 40.f, 40.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_AMULET, StartX + 55.f, StartY + 89.f, 20.f, 20.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_RING_RIGHT, StartX + 55.f, StartY + 152.f, 20.f, 20.f);
    DrawEquipmentSlotThumbnail(EQUIPMENT_RING_LEFT, StartX + 115.f, StartY + 152.f, 20.f, 20.f);
}

bool CheckEmptyInventory(ITEM* Inv, int InvWidth, int InvHeight)
{
    bool Empty = true;
    for (int y = 0; y < InvHeight; y++)
    {
        for (int x = 0; x < InvWidth; x++)
        {
            int   Index = y * InvWidth + x;
            ITEM* p     = &Inv[Index];
            if (p->Type != -1 && p->Number > 0)
            {
                Empty = false;
            }
        }
    }
    return Empty;
}

void InitPartyList()
{
    PartyNumber = 0;
    PartyKey    = 0;
}

void MoveServerDivisionInventory()
{
    if (!g_pUIManager->IsOpen(INTERFACE_SERVERDIVISION))
        return;
    int x = REFERENCE_WIDTH - 190;
    int y = 0;
    int Width, Height;

    if (MouseX >= (int)(x) && MouseX < (int)(x + 190) && MouseY >= (int)(y) && MouseY < (int)(y + 256 + 177))
    {
        MouseOnWindow = true;
    }

    Width  = 16;
    Height = 16;
    x      = InventoryStartX + 25;
    y      = 240;
    if (MouseX >= x && MouseX < x + Width && MouseY >= y && MouseY < y + Height && MouseLButtonPush)
    {
        g_bServerDivisionAccept ^= true;

        MouseLButtonPush = false;
        MouseLButton     = false;
    }

    if (g_bServerDivisionAccept)
    {
        Width  = 120;
        Height = 24;
        x      = (float)InventoryStartX + 35;
        y      = 320;
        if (MouseX >= x && MouseX < x + Width && MouseY >= y && MouseY < y + Height && MouseLButtonPush)
        {
            MouseLButtonPush = false;
            MouseLButton     = false;
            AskYesOrNo       = 4;
            OkYesOrNo        = -1;

            ShowCheckBox(1, 448, MESSAGE_CHECK);
        }
    }

    Width  = 120;
    Height = 24;
    x      = (float)InventoryStartX + 35;
    y      = 350;
    if (MouseX >= x && MouseX < x + Width && MouseY >= y && MouseY < y + Height && MouseLButtonPush)
    {
        MouseLButtonPush   = false;
        MouseLButton       = false;
        MouseUpdateTime    = 0;
        MouseUpdateTimeMax = 6;

        SocketClient->ToGameServer()->SendCloseNpcRequest();
        g_pUIManager->CloseAll();
    }

    Width  = 24;
    Height = 24;
    x      = InventoryStartX + 25;
    y      = InventoryStartY + 395;
    if (MouseX >= x && MouseX < x + Width && MouseY >= y && MouseY < y + Height)
    {
        if (MouseLButtonPush)
        {
            MouseLButtonPush   = false;
            MouseUpdateTime    = 0;
            MouseUpdateTimeMax = 6;

            g_bEventChipDialogEnable = EVENT_NONE;

            SocketClient->ToGameServer()->SendCloseNpcRequest();
            g_pUIManager->CloseAll();
        }
    }
}

void HideKeyPad(void)
{
    g_iKeyPadEnable = 0;
}

int CheckMouseOnKeyPad(void)
{
    int Width, Height, WindowX, WindowY;
    Width   = 213;
    Height  = 2 * 5 + 6 * 40;
    WindowX = (REFERENCE_WIDTH - Width) / 2;
    WindowY = 60 + 40;  //60 220

    int iButtonTop = 50;

    for (int i = 0; i < 11; ++i)
    {
        int xButton = i % 5;
        int yButton = i / 5;

        int xLeft = WindowX + 10 + xButton * 40;
        int yTop  = WindowY + iButtonTop + yButton * 40;
        if (xLeft <= MouseX && MouseX < xLeft + 32 && yTop <= MouseY && MouseY < yTop + 32)
        {
            return (i);
        }
    }
    // Ok, Cancel ( 11 - 12)
    int yTop = WindowY + iButtonTop + 2 * 40 + 5;

    for (int i = 0; i < 2; ++i)
    {
        int xLeft = WindowX + 52 + i * 78;
        if (xLeft <= MouseX && MouseX < xLeft + 70 && yTop <= MouseY && MouseY < yTop + 21)
        {
            return (11 + i);
        }
    }

    return (-1);
}

bool g_bPadPushed = false;

static void OpenReadyPersonalShop()
{
    MouseLButtonPush = false;
    if (!IsExistUndecidedPrice() && wcslen(g_szPersonalShopTitle) > 0)
    {
        if (g_bEnablePersonalShop)
        {
            SocketClient->ToGameServer()->SendPlayerShopOpen(g_szPersonalShopTitle);
            g_pUIManager->Close(INTERFACE_INVENTORY);
        }
        else
        {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPersonalshopCreateMsgBoxLayout));
        }
    }
    else
    {
        g_pSystemLogBox->AddText(I18N::Game::ThereSNoStoreNameOrItemPrice, SEASON3B::TYPE_ERROR_MESSAGE);
    }
}

void MovePersonalShop()
{
    if ((g_pUIManager->IsOpen(INTERFACE_PERSONALSHOPSALE) || g_pUIManager->IsOpen(INTERFACE_PERSONALSHOPPURCHASE)) &&
        g_iPShopWndType == PSHOPWNDTYPE_SALE)
    {
        if (g_iPersonalShopMsgType == 1)
        {
            if (OkYesOrNo == 1)
            {
                g_iPersonalShopMsgType = 0;
                OkYesOrNo              = -1;
            }
            else if (OkYesOrNo == 2)
            {
                g_iPersonalShopMsgType = 0;
                OkYesOrNo              = -1;
            }
        }
        g_ptPersonalShop.x = REFERENCE_WIDTH - 190 * 2;
        g_ptPersonalShop.y = 0;

        int Width = 56, Height = 24;
        int ButtonX = g_ptPersonalShop.x + 30, ButtonY = g_ptPersonalShop.y + 396;
        if (MouseX >= ButtonX && MouseX < ButtonX + Width && MouseY >= ButtonY && MouseY < ButtonY + Height &&
            MouseLButtonPush)
        {
            OpenReadyPersonalShop();
        }

        ButtonX = g_ptPersonalShop.x + 105;
        if (MouseX >= ButtonX && MouseX < ButtonX + Width && MouseY >= ButtonY && MouseY < ButtonY + Height &&
            MouseLButtonPush)
        {
            MouseLButtonPush = false;
            if (g_bEnablePersonalShop)
            {
                SocketClient->ToGameServer()->SendPlayerShopClose();
            }
        }

        Width   = 150;
        ButtonX = g_ptPersonalShop.x + 20;
        ButtonY = g_ptPersonalShop.y + 65;
        if (MouseX >= ButtonX && MouseX < ButtonX + Width && MouseY >= ButtonY && MouseY < ButtonY + Height &&
            MouseLButtonPush)
        {
            OpenPersonalShopMsgWnd(1);
        }
    }
}

void ClosePersonalShop()
{
    if (g_iPShopWndType == PSHOPWNDTYPE_PURCHASE)
    {
        memcpy(g_PersonalShopInven, g_PersonalShopBackup, sizeof(ITEM) * MAX_PERSONALSHOP_INVEN);
        if (IsShopInViewport(Hero))
        {
            std::wstring title{};
            GetShopTitle(Hero, title);
            wcsncpy(g_szPersonalShopTitle, title.c_str(), MAX_SHOPTITLE);
        }
        else
        {
            g_szPersonalShopTitle[0] = '\0';
        }
        if (g_PersonalShopSeller.Key)
        {
            SocketClient->ToGameServer()->SendPlayerShopCloseOther(g_PersonalShopSeller.Key, g_PersonalShopSeller.ID);
        }
    }

    g_PersonalShopSeller.Initialize();

    g_iPShopWndType = PSHOPWNDTYPE_NONE;
}
void ClearPersonalShop()
{
    g_bEnablePersonalShop    = false;
    g_iPShopWndType          = PSHOPWNDTYPE_NONE;
    g_iPersonalShopMsgType   = 0;
    g_szPersonalShopTitle[0] = '\0';

    RemoveAllShopTitle();
}

bool IsExistUndecidedPrice()
{
    bool bResult = true;

    auto inventoryCtrl = g_pMyShopInventory->GetInventoryCtrl();
    for (int i = 0; i < MAX_PERSONALSHOP_INVEN; ++i)
    {
        int   iPrice = 0;
        ITEM* pItem  = inventoryCtrl->GetItem(i);
        if (pItem)
        {
            bResult    = false;
            int iIndex = inventoryCtrl->GetIndexByItem(pItem);
            if (GetPersonalItemPrice(iIndex, iPrice, g_IsPurchaseShop) == false)
            {
                return true;
            }

            if (iPrice <= 0)
            {
                return true;
            }
        }
        else
        {
            continue;
        }
    }

    return bResult;
}

void OpenPersonalShopMsgWnd(int iMsgType)
{
    if (iMsgType == 1)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPersonalShopNameMsgBoxLayout));
    }
    else if (iMsgType == 2)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CPersonalShopItemValueMsgBoxLayout));
    }
}
bool IsCorrectShopTitle(const wchar_t* szShopTitle)
{
    if (szShopTitle == nullptr)
        return false;
    int     j = 0;
    wchar_t TmpText[2048];
    for (int i = 0; i < (int)wcslen(szShopTitle) && j < 2047; ++i)
    {
        if (szShopTitle[i] != 32)
        {
            TmpText[j] = szShopTitle[i];
            j++;
        }
    }
    TmpText[j] = 0;

    for (int i = 0; i < AbuseFilterNumber; i++)
    {
        if (FindText(TmpText, AbuseFilter[i]))
        {
            return false;
        }
    }

    int len   = wcslen(szShopTitle);
    int count = 0;

    for (int i = 0; i < len; i++)
    {
        if (szShopTitle[i] == 0x20)
        {
            count++;
            if (i == 1 && count >= 2)
                return false;
        }
        else
        {
            count = 0;
        }
    }
    if (count >= 2)
        return false;
    return true;
}

extern DWORD g_dwActiveUIID;
extern DWORD g_dwMouseUseUIID;

void RenderInventoryInterface(int StartX, int StartY, int Flag)
{
    float x, y, Width, Height;
    Width  = 190.f;
    Height = 256.f;
    x      = (float)StartX;
    y      = (float)StartY;

    RenderBitmap(BITMAP_INVENTORY, x, y, Width, Height, 0.f, 0.f, Width / 256.f, Height / 256.f);

    Width  = 190.f;
    Height = 177.f;
    x      = (float)StartX;
    y      = (float)StartY + 256;
    RenderBitmap(BITMAP_INVENTORY + 1, x, y, Width, Height, 0.f, 0.f, Width / 256.f, Height / 256.f);

    if (Flag)
    {
        Width  = 190.f;
        Height = 10.f;
        x      = (float)StartX;
        y      = (float)StartY + 225;
        RenderBitmap(BITMAP_INVENTORY + 19, x, y, Width, Height, 0.f, 0.f, Width / 256.f, Height / 16.f);
    }
}

bool IsStrifeMap(int nMapIndex)
{
    bool bStrifeMap = false;

    if (!g_ServerListManager->IsNonPvP())
    {
        ENUM_WORLD aeStrife[1] = {WD_63PK_FIELD};
        int        i;
        for (i = 0; i < 1; ++i)
        {
            if (aeStrife[i] == nMapIndex)
            {
                bStrifeMap = true;
                break;
            }
        }
    }
    return bStrifeMap;
}

unsigned int MarkColor[16];

static void BuildOrganizationMarkPalette(unsigned alpha)
{
    constexpr unsigned rgb[] = {
        0x000000u, 0x000000u, 0x808080u, 0xFFFFFFu,
        0x0000FFu, 0x0080FFu, 0x00FFFFu, 0x00FF80u,
        0x00FF00u, 0x80FF00u, 0xFFFF00u, 0xFF8000u,
        0xFF0000u, 0xFF0080u, 0xFF00FFu, 0x8000FFu,
    };
    for (unsigned i = 0; i < std::size(rgb); ++i)
    {
        const unsigned opacity = i == 0 ? alpha : 255u;
        MarkColor[i] = (opacity << 24) | rgb[i];
    }
}

void CreateGuildMark(int nMarkIndex, bool blend)
{
    // Callers pass Hero->GuildMarkIndex straight through, which is -1 while the
    // hero has no guild (set on dissolve, and before GetGuildMarkIndex resolves
    // on create). Indexing GuildMark[-1] then reads its Mark[] from outside the
    // array and feeds garbage to the texture upload - undefined, and a crash on
    // Linux. Skip rendering when there is no valid mark.
    if (nMarkIndex < 0 || nMarkIndex >= MAX_MARKS)
        return;

    BITMAP_t* b = &Bitmaps[BITMAP_GUILD];
    int       Width, Height;
    Width        = (int)b->Width;
    Height       = (int)b->Height;
    BYTE* Buffer = b->Buffer;
    int   alpha  = 128;
    if (blend)
    {
        alpha = 0;
    }

    BuildOrganizationMarkPalette(alpha);
    BYTE* MarkBuffer = GuildMark[nMarkIndex].Mark;

    for (int i = 0; i < Height; i++)
    {
        for (int j = 0; j < Width; j++)
        {
            *((unsigned int*)(Buffer)) = MarkColor[MarkBuffer[0] & 0x0F];
            Buffer += 4;
            MarkBuffer++;
        }
    }

    // DXP-12: repaints an already-created, fixed-size texture in place -- RHI::UpdateTexture's
    // full-rect form is the sub-image equivalent of the old full glTexImage2D re-specify.
    RHI::UpdateTexture(RHI::TextureHandle{b->TextureNumber}, 0, 0, Width, Height, b->Buffer);
}

void CreateCastleMark(int Type, BYTE* buffer, bool blend)
{
    if (buffer == NULL)
        return;

    BITMAP_t* b = &Bitmaps[Type];

    int Width, Height;

    Width        = (int)b->Width;
    Height       = (int)b->Height;
    BYTE* Buffer = b->Buffer;

    int alpha = 128;
    if (blend)
    {
        alpha = 0;
    }

    BuildOrganizationMarkPalette(alpha);
    BYTE MarkBuffer[32 * 32];

    int offset = 0;

    for (int i = 0; i < 32; ++i)
    {
        for (int j = 0; j < 32; ++j)
        {
            offset                   = (j / 4) + ((i / 4) * 8);
            MarkBuffer[j + (i * 32)] = buffer[offset];
        }
    }

    offset      = 0;
    int offset2 = 0;

    for (int i = 0; i < Height; ++i)
    {
        for (int j = 0; j < Width; ++j)
        {
            if (j >= (Width / 2 - 16) && j < (Width / 2 + 16) && i >= (Height / 2 - 16) && i < (Height / 2 + 16))
            {
                *((unsigned int*)(Buffer + offset)) = MarkColor[MarkBuffer[offset2] & 0x0F];
                offset2++;
            }
            else if (j < 3 || j > (Width - 4) || i < 10 || i > (Height - 10))
            {
                *((unsigned int*)(Buffer + offset)) =
                    (255 << 24) + (0 << 16) + ((int)(50 + i / 100.f * 160) << 8) + (50 + i / 100.f * 255);
            }
            else
            {
                *((unsigned int*)(Buffer + offset)) = (255 << 24) + (i << 16) + (i << 8) + (i);
            }
            offset += 4;
        }
    }
    // DXP-12: same in-place repaint pattern as CreateGuildMark, see its comment.
    RHI::UpdateTexture(RHI::TextureHandle{b->TextureNumber}, 0, 0, Width, Height, b->Buffer);
}

void RenderGuildColor(float x, float y, int SizeX, int SizeY, int Index)
{
    RenderBitmap(BITMAP_INVENTORY + 18, x - 1, y - 1, (float)SizeX + 2, (float)SizeY + 2, 0.f, 0.f, SizeX / 32.f,
                 SizeY / 30.f);

    BITMAP_t* b = &Bitmaps[BITMAP_GUILD];

    int Width, Height;

    Width               = (int)b->Width;
    Height              = (int)b->Height;
    BYTE*        Buffer = b->Buffer;
    unsigned int Color  = MarkColor[(Index >= 0 && Index < 16) ? Index : 0];

    if (Index == 0)
    {
        for (int i = 0; i < Height; i++)
        {
            for (int j = 0; j < Width; j++)
            {
                *((unsigned int*)(Buffer)) = 255 << 24;
                Buffer += 4;
            }
        }
        Color  = (255 << 24) + (128 << 16) + (128 << 8) + (128);
        Buffer = b->Buffer;
        for (int i = 0; i < 8; i++)
        {
            *((unsigned int*)(Buffer)) = Color;
            Buffer += 8 * 4 + 4;
        }
        Buffer = b->Buffer + 7 * 4;
        for (int i = 0; i < 8; i++)
        {
            *((unsigned int*)(Buffer)) = Color;
            Buffer += 8 * 4 - 4;
        }
    }
    else
    {
        for (int i = 0; i < Height; i++)
        {
            for (int j = 0; j < Width; j++)
            {
                *((unsigned int*)(Buffer)) = Color;
                Buffer += 4;
            }
        }
    }

    // DXP-12: same in-place repaint pattern as CreateGuildMark, see its comment.
    RHI::UpdateTexture(RHI::TextureHandle{b->TextureNumber}, 0, 0, Width, Height, b->Buffer);
    RenderBitmap(BITMAP_GUILD, x, y, (float)SizeX, (float)SizeY);
}

void RenderGuildList(int StartX, int StartY)
{
    GuildListStartX = StartX;
    GuildListStartY = StartY;

    glColor3f(1.f, 1.f, 1.f);

    DisableAlphaBlend();
    float x, y, Width, Height;
    Width  = 190.f;
    Height = 256.f;
    x      = (float)StartX;
    y      = (float)StartY;
    RenderBitmap(BITMAP_INVENTORY, x, y, Width, Height, 0.f, 0.f, Width / 256.f, Height / 256.f);
    Width  = 190.f;
    Height = 177.f;
    x      = (float)StartX;
    y      = (float)StartY + 256;
    RenderBitmap(BITMAP_INVENTORY + 1, x, y, Width, Height, 0.f, 0.f, Width / 256.f, Height / 256.f);

    EnableAlphaTest();

    g_pRenderText->SetBgColor(20, 20, 20, 255);
    g_pRenderText->SetTextColor(220, 220, 220, 255);
    g_pRenderText->SetFont(g_hFontBold);

    wchar_t Text[100];
    if (Hero->GuildMarkIndex < 0 || Hero->GuildMarkIndex >= MAX_MARKS)
        mu_swprintf(Text, L"%ls", I18N::Game::Guild);
    else
        mu_swprintf(Text, L"%ls (Score:%d)", GuildMark[Hero->GuildMarkIndex].GuildName, GuildTotalScore);

    g_pRenderText->RenderText(StartX + 95 - 60, StartY + 12, Text, 120, 0, RT3_SORT_CENTER);

    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor(230, 230, 230, 255);
    g_pRenderText->SetFont(g_hFont);

    if (g_nGuildMemberCount == 0)
    {
        g_pRenderText->RenderText(StartX + 20, StartY + 50, I18N::Game::TypeGuildInFrontOf);
        g_pRenderText->RenderText(StartX + 20, StartY + 65, I18N::Game::TheGuildMasterYouWantToJoin);
        g_pRenderText->RenderText(StartX + 20, StartY + 80, I18N::Game::AndYouCanJoinTheGuild);
    }
    g_pRenderText->SetBgColor(0, 0, 0, 128);
    g_pRenderText->SetTextColor(100, 255, 200, 255);
    g_pRenderText->RenderText(StartX + (int)Width / 2, StartY + 44, g_GuildNotice[0], 0, 0, RT3_WRITE_CENTER);
    g_pRenderText->RenderText(StartX + (int)Width / 2, StartY + 58, g_GuildNotice[1], 0, 0, RT3_WRITE_CENTER);

    int yGuildStart = 72;
    int Number      = g_nGuildMemberCount;

    if (g_nGuildMemberCount >= MAX_GUILD_LINE)
        Number = MAX_GUILD_LINE;
}

//#define MAX_LENGTH_CMB	( 26)
#define NUM_LINE_CMB (7)

void RenderServerDivision()
{
    if (!g_pUIManager->IsOpen(INTERFACE_SERVERDIVISION))
        return;

    float Width, Height, x, y;

    glColor3f(1.f, 1.f, 1.f);
    EnableAlphaTest();

    InventoryStartX = REFERENCE_WIDTH - 190;
    InventoryStartY = 0;
    Width           = 213;
    Height          = 40;
    x               = (float)InventoryStartX;
    y               = (float)InventoryStartY;
    RenderInventoryInterface((int)x, (int)y, 1);

    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor(255, 230, 210, 255);

    g_pRenderText->SetFont(g_hFontBold);
    x = InventoryStartX + (190 / 2.f);
    y = 50;
    for (int i = 462; i < 470; ++i)
    {
        g_pRenderText->RenderText(x, y, I18N::Game::Lookup(i), 0, 0, RT3_WRITE_CENTER);
        y += 20;
    }

    g_pRenderText->SetFont(g_hFontBold);
    Width  = 16;
    Height = 16;
    x      = (float)InventoryStartX + 25;
    y      = 240;
    if (g_bServerDivisionAccept)
    {
        g_pRenderText->SetTextColor(212, 150, 0, 255);
        RenderBitmap(BITMAP_INVENTORY_BUTTON + 11, x, y, Width, Height, 0.f, 0.f, 24 / 32.f, 24 / 32.f);
    }
    else
    {
        g_pRenderText->SetTextColor(223, 191, 103, 255);
        RenderBitmap(BITMAP_INVENTORY_BUTTON + 10, x, y, Width, Height, 0.f, 0.f, 24 / 32.f, 24 / 32.f);
    }
    g_pRenderText->RenderText((int)(x + Width + 3), (int)(y + 5), I18N::Game::AgreeWithTheAboveAgreement);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 230, 210, 255);

    Width  = 120;
    Height = 24;
    x      = (float)InventoryStartX + 35;
    y      = 350;  //(Width/2.f); y = 231;
    RenderBitmap(BITMAP_INTERFACE + 10, (float)x, (float)y, (float)Width, (float)Height, 0.f, 0.f, 213.f / 256.f);
    g_pRenderText->RenderText((int)(x + (Width / 2)), (int)(y + 5), I18N::Game::Cancel, 0, 0, RT3_WRITE_CENTER);

    Width  = 120;
    Height = 24;
    x      = (float)InventoryStartX + 35;
    y      = 320;  //(Width/2.f); y = 231;
    if (g_bServerDivisionAccept)
        glColor3f(1.f, 1.f, 1.f);
    else
        glColor3f(0.5f, 0.5f, 0.5f);
    RenderBitmap(BITMAP_INTERFACE + 10, (float)x, (float)y, (float)Width, (float)Height, 0.f, 0.f, 213.f / 256.f);
    g_pRenderText->RenderText((int)(x + (Width / 2)), (int)(y + 5), I18N::Game::OK, 0, 0, RT3_WRITE_CENTER);

    glColor3f(1.f, 1.f, 1.f);
}

static BYTE TicketTier(int level, const auto& maximumLevels)
{
    if (level < 15 || level > 400)
        return 0;
    for (std::size_t tier = 0; tier < maximumLevels.size(); ++tier)
    {
        if (level <= maximumLevels[tier]) return static_cast<BYTE>(tier);
    }
    return 0;
}

BYTE CaculateFreeTicketLevel(int iType)
{
    int iChaLevel   = CharacterAttribute->Level;
    int iChaClass   = gCharacterManager.GetBaseClass(Hero->Class);
    int iChaExClass = gCharacterManager.IsSecondClass(Hero->Class);

    int iItemLevel = 0;

    if (iType == FREETICKET_TYPE_DEVILSQUARE)
    {
        constexpr std::array dark{110, 160, 210, 260, 310, 400};
        constexpr std::array standard{130, 180, 230, 280, 330, 400};
        return TicketTier(iChaLevel, iChaClass == CLASS_DARK ? dark : standard);
    }
    if (iType == FREETICKET_TYPE_BLOODCASTLE)
    {
        constexpr std::array dark{60, 110, 160, 210, 260, 310, 400};
        constexpr std::array standard{80, 130, 180, 230, 280, 330, 400};
        return TicketTier(iChaLevel, iChaClass == CLASS_DARK ? dark : standard);
    }

    if (iType == FREETICKET_TYPE_CURSEDTEMPLE)
    {
        if (g_pCursedTempleEnterWindow->CheckEnterLevel(iItemLevel))
        {
            return iItemLevel;
        }
    }
    else if (iType == FREETICKED_TYPE_CHAOSCASTLE)
    {
        if (g_pCursedTempleEnterWindow->CheckEnterLevel(iItemLevel))
        {
            return iItemLevel;
        }
    }

    return 0;
}
