// Purpose: Glyph Text Control behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/Widgets/PanelCanvas.h"
#include <cmath>
#include "Core/Platform/GameTextDC.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/KeyState.h"
#include "Core/Time/FrameTimerScheduler.h"
#include "Core/Text/TextBoxLayout.h"
#include "Core/Text/TextLineWrap.h"
#include "GameLogic/Items/CComGem.h"
#include "UIControls.h"
#include "UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/RHI/RHI.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Core/Utilities/ReadScript.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "UIManager.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"
#include <vector>


extern BYTE m_CrywolfState;
extern int g_iWidthEx;
extern int g_iChatInputType;
extern BOOL g_bUseWindowMode;
extern int DeleteGuildIndex;
extern bool ChatWindowEnable;
extern DWORD g_dwLastLetterID;
extern DWORD g_dwBKConv, g_dwBKSent;
extern BOOL g_bForceIMEConv, g_bForceIMESent;
extern BOOL g_bBKOpenState, g_bIMEBlock;
void SetLineColor(int iType, float fAlphaRate = 1.0f);
#define ARRAY_SIZE(pArray) (sizeof(pArray) / sizeof(pArray[0]))
#ifndef KJH_ADD_INGAMESHOP_UI_SYSTEM
const int UIMAX_TEXT_LINE = 150;
#endif

CUIRenderText::CUIRenderText()  = default;
CUIRenderText::~CUIRenderText() = default;

CUIRenderText* CUIRenderText::GetInstance()
{
    static CUIRenderText s_RenderText;
    return &s_RenderText;
}

bool CUIRenderText::Create(HDC hDC)
{
    if (m_pRenderText)
    {
        return true;
    }

    m_pRenderText = std::make_unique<CUIRenderTextOriginal>();
    if (!m_pRenderText->Create(hDC))
    {
        m_pRenderText.reset();
        return false;
    }
    return true;
}

void CUIRenderText::Release()
{
    m_pRenderText.reset();
}

HDC CUIRenderText::GetFontDC() const
{
    if (m_pRenderText)
        return m_pRenderText->GetFontDC();
    return nullptr;
}
BYTE* CUIRenderText::GetFontBuffer() const
{
    if (m_pRenderText)
        return m_pRenderText->GetFontBuffer();
    return nullptr;
}
DWORD CUIRenderText::GetTextColor() const
{
    if (m_pRenderText)
        return m_pRenderText->GetTextColor();
    return 0;
}
DWORD CUIRenderText::GetBgColor() const
{
    if (m_pRenderText)
        return m_pRenderText->GetBgColor();
    return 0;
}

void CUIRenderText::SetTextColor(BYTE byRed, BYTE byGreen, BYTE byBlue, BYTE byAlpha)
{
    if (m_pRenderText)
        m_pRenderText->SetTextColor(byRed, byGreen, byBlue, byAlpha);
}
void CUIRenderText::SetTextColor(DWORD dwColor)
{
    if (m_pRenderText)
        m_pRenderText->SetTextColor(dwColor);
}
void CUIRenderText::SetBgColor(BYTE byRed, BYTE byGreen, BYTE byBlue, BYTE byAlpha)
{
    if (m_pRenderText)
        m_pRenderText->SetBgColor(byRed, byGreen, byBlue, byAlpha);
}
void CUIRenderText::SetBgColor(DWORD dwColor)
{
    if (m_pRenderText)
        m_pRenderText->SetBgColor(dwColor);
}

void CUIRenderText::SetFont(HFONT hFont)
{
    if (m_pRenderText)
        m_pRenderText->SetFont(hFont);
}

void CUIRenderText::RenderText(int iPos_x, int iPos_y, const wchar_t* pszText, int iBoxWidth /* = 0 */,
                               int iBoxHeight /* = 0 */, int iSort /* = RT3_SORT_LEFT */,
                               OUT SIZE* lpTextSize /* = NULL */)
{
    if (m_pRenderText)
    {
        m_pRenderText->RenderText(iPos_x, iPos_y, pszText, iBoxWidth, iBoxHeight, iSort, lpTextSize);
    }
}
CUIRenderTextOriginal::CUIRenderTextOriginal()
{
    m_hFontDC     = nullptr;
    m_hBitmap     = nullptr;
    m_pFontBuffer = nullptr;
    m_dwTextColor = m_dwBackColor = 0;
}
CUIRenderTextOriginal::~CUIRenderTextOriginal()
{
    Release();
}

bool CUIRenderTextOriginal::Create(HDC hDC)
{
    BITMAPINFO bitmapInfo{};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = static_cast<LONG>(REFERENCE_WIDTH * g_fScreenRate_x);
    bitmapInfo.bmiHeader.biHeight = -static_cast<LONG>(REFERENCE_HEIGHT * g_fScreenRate_y);
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 24;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    m_fontBufferSize = {bitmapInfo.bmiHeader.biWidth, -bitmapInfo.bmiHeader.biHeight};
    m_hBitmap = CreateDIBSection(hDC, &bitmapInfo, DIB_RGB_COLORS, (void**)&m_pFontBuffer, nullptr, 0);
    m_hFontDC = CreateCompatibleDC(hDC);
    SelectObject(m_hFontDC, m_hBitmap);
    SelectObject(m_hFontDC, g_hFont);
    m_dwBackColor = 0;           //. Default Background Color;
    m_dwTextColor = 0xFFFFFFFF;  //. Default Text Color

    if (nullptr == m_hFontDC || nullptr == m_hBitmap)
    {
        Release();
        return false;
    }
    return true;
}
void CUIRenderTextOriginal::Release()
{
    if (m_hFontDC != nullptr)
    {
        DeleteDC(m_hFontDC);
        m_hFontDC = nullptr;
    }
    if (m_hBitmap != nullptr)
    {
        DeleteObject(m_hBitmap);
        m_hBitmap = nullptr;
    }
    m_pFontBuffer = nullptr;
    m_fontBufferSize = {};
}

HDC CUIRenderTextOriginal::GetFontDC() const
{
    return m_hFontDC;
}
BYTE* CUIRenderTextOriginal::GetFontBuffer() const
{
    return m_pFontBuffer;
}

DWORD CUIRenderTextOriginal::GetTextColor() const
{
    return m_dwTextColor;
}
DWORD CUIRenderTextOriginal::GetBgColor() const
{
    return m_dwBackColor;
}

void CUIRenderTextOriginal::SetTextColor(BYTE byRed, BYTE byGreen, BYTE byBlue, BYTE byAlpha)
{
    m_dwTextColor = (byRed) + (byGreen << 8) + (byBlue << 16) + (byAlpha << 24);
}
void CUIRenderTextOriginal::SetTextColor(DWORD dwColor)
{
    m_dwTextColor = dwColor;
}
void CUIRenderTextOriginal::SetBgColor(BYTE byRed, BYTE byGreen, BYTE byBlue, BYTE byAlpha)
{
    m_dwBackColor = (byRed) + (byGreen << 8) + (byBlue << 16) + (byAlpha << 24);
}
void CUIRenderTextOriginal::SetBgColor(DWORD dwColor)
{
    m_dwBackColor = dwColor;
}

namespace UI::Text { void SelectLegacyWrapFont(HFONT); }

void CUIRenderTextOriginal::SetFont(HFONT hFont)
{
    UI::Text::SelectLegacyWrapFont(hFont);
    SelectObject(m_hFontDC, hFont);
}

void CUIRenderTextOriginal::EnsureFontAtlasHeight(int neededHeightPx)
{
    BITMAP_t* b = Bitmaps.FindTexture(BITMAP_FONT);
    if (b == nullptr)
        return;

    constexpr int kAtlasWidth = 256;  // one RenderText column-section; matches WriteText pitch
    constexpr int kMinHeight  = 64;
    constexpr int kMaxHeight  = 1024;

    const int currentH = static_cast<int>(b->Height);
    int       needed   = neededHeightPx + 2;
    if (needed <= currentH)
        return;

    // Round the target height up to a 32px block; never shrink the atlas.
    int newH = ((needed + 31) / 32) * 32;
    if (newH < kMinHeight)
        newH = kMinHeight;
    if (newH > kMaxHeight)
        newH = kMaxHeight;
    if (newH <= currentH)
        return;

    const std::size_t newSize = static_cast<std::size_t>(kAtlasWidth) * newH * 4u;
    b->BufferStorage.resize(newSize, 0);
    b->Buffer = b->BufferStorage.data();

    RHI::TextureDesc desc;
    desc.width  = kAtlasWidth;
    desc.height = newH;
    desc.filter = RHI::TexFilter::Nearest;
    desc.wrap   = RHI::TexWrap::Clamp;
    const RHI::TextureHandle oldHandle{b->TextureNumber};
    b->TextureNumber = RHI::CreateTexture(desc, b->Buffer).id;
    RHI::DestroyTexture(oldHandle);

    b->Width      = static_cast<float>(kAtlasWidth);
    b->Height     = static_cast<float>(newH);
    b->Components = 4;
}

/// \brief Tint one slice from the shared CPU coverage surface.
bool CUIRenderTextOriginal::WriteText(int iOffset, int iWidth, int iHeight)
{
    const int LIMIT_WIDTH  = 256;
    BITMAP_t* pBitmapFont = Bitmaps.FindTexture(BITMAP_FONT);
    if (!m_pFontBuffer || !pBitmapFont || !pBitmapFont->Buffer ||
        iOffset < 0 || iWidth <= 0 || iWidth > LIMIT_WIDTH || iHeight <= 0)
        return false;

    if (m_fontBufferSize.cx <= 0 || iHeight > m_fontBufferSize.cy)
        return false;

    const std::size_t sourcePitch = (static_cast<std::size_t>(m_fontBufferSize.cx) * 3 + 3) & ~std::size_t{3};
    const std::size_t destinationPitch = LIMIT_WIDTH * 4;
    if (static_cast<std::size_t>(iOffset) + static_cast<std::size_t>(iWidth) * 3 > sourcePitch ||
        static_cast<std::size_t>(iHeight) * destinationPitch > pBitmapFont->BufferStorage.size())
        return false;

    for (int y = 0; y < iHeight; ++y)
    {
        std::size_t SrcIndex = y * sourcePitch + iOffset;
        std::size_t DstIndex = y * destinationPitch;
        for (int x = 0; x < iWidth; ++x)
        {
            // The source is a grayscale coverage mask, not a binary color key.
            const auto rgba = Core::Text::TintCoverage(m_dwTextColor, m_pFontBuffer[SrcIndex]);
            std::memcpy(pBitmapFont->Buffer + DstIndex, &rgba, sizeof(rgba));

            SrcIndex += 3;  // RBG
            DstIndex += 4;  // RGBA
        }
    }
    return true;
}

/// \brief Binds the previously created texture bitmap to the opengl texture.
void CUIRenderTextOriginal::UploadAtlasRegion(int uploadWidth, int uploadHeight)
{
    auto* b = &Bitmaps[BITMAP_FONT];
    if (uploadWidth > 0 && uploadHeight > 0)
    {
        if (uploadWidth == static_cast<int>(b->Width))
        {
            // DXP-12: font atlas is already RGBA8 (BuildFontBitmap's RGB->RGBA expansion),
            // straight sub-rect repaint -- no format conversion needed.
            RHI::UpdateTexture(RHI::TextureHandle{b->TextureNumber}, 0, 0, uploadWidth, uploadHeight, b->Buffer);
        }
        else
        {
            const size_t tightRowSize  = static_cast<size_t>(uploadWidth) * 4;
            const size_t sourceRowSize = static_cast<size_t>(b->Width) * 4;
            m_tightUploadBuffer.resize(tightRowSize * uploadHeight);

            for (int row = 0; row < uploadHeight; ++row)
            {
                memcpy(m_tightUploadBuffer.data() + tightRowSize * row, b->Buffer + sourceRowSize * row,
                       tightRowSize);
            }

            RHI::UpdateTexture(RHI::TextureHandle{b->TextureNumber}, 0, 0, uploadWidth, uploadHeight,
                               m_tightUploadBuffer.data());
        }
    }
}
void CUIRenderTextOriginal::UploadText(float sx, float sy, int Width, int Height, float scale)
{
    if (scale <= 0.f)
        return;
    BITMAP_t* b            = &Bitmaps[BITMAP_FONT];
    int       uploadWidth  = Width;
    int       uploadHeight = Height;
    if (uploadWidth > static_cast<int>(b->Width))
    {
        uploadWidth = static_cast<int>(b->Width);
    }
    if (uploadHeight > static_cast<int>(b->Height))
    {
        uploadHeight = static_cast<int>(b->Height);
    }

    float visibleWidth  = static_cast<float>(Width);
    float visibleHeight = static_cast<float>(Height);
    float TextureU = 0.f, TextureV = 0.f;
    if (sx < 0)
    {
        TextureU = (-sx / scale) / b->Width;
        visibleWidth += sx / scale;
        sx = 0.f;
    }
    if (sx + visibleWidth * scale > WindowWidth)
    {
        visibleWidth = (WindowWidth - sx) / scale;
    }
    if (sy < 0)
    {
        TextureV = (-sy / scale) / b->Height;
        visibleHeight += sy / scale;
        sy = 0.f;
    }
    if (sy + visibleHeight * scale > WindowHeight)
    {
        visibleHeight = (WindowHeight - sy) / scale;
    }
    if (visibleWidth > 0 && visibleHeight > 0)
    {
        UploadAtlasRegion(uploadWidth, uploadHeight);

        float TextureUWidth  = visibleWidth / b->Width;
        float TextureVHeight = visibleHeight / b->Height;
        // DXP-16 fix: the glyph atlas is mostly-transparent (background pixels are alpha=0,
        // only the glyph strokes themselves are opaque) and RELIES on alpha blending to show
        // through to whatever is underneath (panel art, other text). RenderBitmap itself never
        // sets a blend mode -- it draws with whatever's currently active. Setting it here,
        // immediately before this specific draw, survives whatever earlier UI code (buttons,
        // checkboxes, etc.) left the blend state as -- a default set once at the top of
        // BeginBitmap() didn't survive that gauntlet (confirmed: had zero effect on the
        // reported flicker), so pin it right at the point of use instead.
        EnableAlphaBlend3();  // straight alpha, without the sprite cutout threshold
        RenderBitmap(BITMAP_FONT, sx, sy, visibleWidth * scale, visibleHeight * scale, TextureU, TextureV,
                     TextureUWidth, TextureVHeight, false, false);
    }
}

/// \brief Align a measured native pixel run and transfer its grayscale coverage to the framebuffer.
void CUIRenderTextOriginal::RenderText(int iPos_x, int iPos_y, const wchar_t* pszText, int iBoxWidth /* = 0 */,
                                       int iBoxHeight /* = 0 */, int iSort /* = RT3_SORT_LEFT */,
                                       OUT SIZE* lpTextSize /* = NULL */)
{
    if (pszText == nullptr || (pszText[0] == '\0' && iBoxWidth == 0))
        return;
    if (wcslen(pszText) <= 0 && iBoxWidth == 0)
        return;

    const std::wstring_view label(pszText);
    auto font = MuSelectedLabelFont(m_hFontDC);
    const auto measured = label.empty() ? std::wstring_view(L"0") : label;
    SIZE RealTextSize{Core::Text::MeasureLabel(measured, font), font.height};

    MU_POINTF RealBoxPos        = {(float)iPos_x * g_fScreenRate_x, (float)iPos_y * g_fScreenRate_y};
    SIZEF     RealBoxSize       = {(float)iBoxWidth * g_fScreenRate_x, (float)iBoxHeight * g_fScreenRate_y};
    SIZE      RealRenderingSize = {RealTextSize.cx, RealTextSize.cy};

    if (RealBoxSize.cx == 0)
        RealBoxSize.cx = RealTextSize.cx;
    if (RealBoxSize.cy == 0)
        RealBoxSize.cy = RealTextSize.cy;

    float iTab        = 0;
    int   iClipMove   = 0;
    float textOffsetY = 0.f;

    if (iSort == RT3_SORT_CENTER_FIT || iSort == RT3_SORT_LEFT_FIT)
    {
        if (RealTextSize.cx > RealBoxSize.cx || RealTextSize.cy > RealBoxSize.cy)
        {
            font = Core::Text::FitLabel(measured, font, int(RealBoxSize.cx), int(RealBoxSize.cy));
            RealTextSize = {Core::Text::MeasureLabel(measured, font), font.height};
        }
        RealRenderingSize = {std::min<LONG>(RealTextSize.cx, LONG(RealBoxSize.cx)), font.height};
        iTab = iSort == RT3_SORT_LEFT_FIT ? 0.f : (RealBoxSize.cx - RealRenderingSize.cx) * .5f;
        textOffsetY = (RealBoxSize.cy - font.height) * .5f;
    }
    else
    {
        const bool center = iSort == RT3_SORT_CENTER || iSort == RT3_WRITE_CENTER;
        const bool right = iSort == RT3_SORT_RIGHT || iSort == RT3_WRITE_RIGHT_TO_LEFT;
        const bool left = iSort == RT3_SORT_LEFT || iSort == RT3_SORT_LEFT_CLIP;
        if (center || right || left)
        {
            const float delta = RealBoxSize.cx - RealRenderingSize.cx;
            const float factor = center ? .5f : 1.f;
            if (delta < 0 && (center || right || iSort == RT3_SORT_LEFT_CLIP))
                iClipMove = static_cast<int>(-delta * factor);
            if (delta > 0 && (center || right))
                iTab = delta * factor;
            RealRenderingSize.cx = (std::min)(RealRenderingSize.cx, LONG(RealBoxSize.cx));
        }
        if (iSort == RT3_WRITE_RIGHT_TO_LEFT)
            RealBoxPos.x -= RealBoxSize.cx;
        if (iSort == RT3_WRITE_CENTER)
            RealBoxPos.x -= RealBoxSize.cx * .5f;
    }

    if (m_dwBackColor != 0)
    {
        EnableAlphaTest();
        glColor4ub(GetRed(m_dwBackColor), GetGreen(m_dwBackColor), GetBlue(m_dwBackColor), GetAlpha(m_dwBackColor));
        RenderColor(RealBoxPos.x / g_fScreenRate_x, RealBoxPos.y / g_fScreenRate_y, RealBoxSize.cx / g_fScreenRate_x,
                    RealBoxSize.cy / g_fScreenRate_y);
        EndRenderColor();
    }

    EnsureFontAtlasHeight(font.height);
    RenderTextSections(label, std::round(RealBoxPos.x + iTab), std::round(RealBoxPos.y + textOffsetY),
                       RealRenderingSize.cx, font, iClipMove);

    if (lpTextSize)
    {
        lpTextSize->cx = RealRenderingSize.cx / g_fScreenRate_x;
        lpTextSize->cy = RealRenderingSize.cy / g_fScreenRate_y;
    }
}

void CUIRenderTextOriginal::RenderTextSections(std::wstring_view text, float x, float y, int width,
                                               Core::Text::LabelFont font, int clipPixels)
{
    constexpr int sectionWidth = 256;
    if (text.empty() || text.front() == L'\n' || width <= 0)
        return; // A spacer paints only the background, never the previous scratch-buffer contents.
    ::SetBkColor(m_hFontDC, RGB(0, 0, 0));
    ::SetTextColor(m_hFontDC, RGB(255, 255, 255));
    const bool sliced = std::int64_t(width) + clipPixels > m_fontBufferSize.cx;
    if (!sliced && !MuGameTextOutAt(m_hFontDC, 0, 0, text, font)) return;
    for (int offset = 0; offset < width; offset += sectionWidth)
    {
        const int currentWidth = std::min(sectionWidth, width - offset);
        const int start = offset + clipPixels;
        if (sliced && !MuGameTextOutAt(m_hFontDC, -start, 0, text, font)) continue;
        if (WriteText(sliced ? 0 : start * 3, currentWidth, font.height))
            UploadText(x + offset, y, currentWidth, font.height);
    }
}
