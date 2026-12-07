// Purpose: own a modal action button, its texture and its hit/focus bounds.
// Entry points: SetInfo binds one rectangle, Render publishes it, IsMouseIn checks it.
// Collaborators: the modal manager, skin renderer and legacy mouse dispatcher.
#pragma once
#include "UI/NewUI/Dialogs/NewUIMessageBox.h"
namespace SEASON3B
{
static constexpr float MSGBOX_BTN_WIDTH        = 54.0f;
static constexpr float MSGBOX_BTN_HEIGHT       = 30.0f;
static constexpr float MSGBOX_BTN_BOTTOM_BLANK = 20.0f;

static constexpr float MSGBOX_BTN_EMPTY_SMALL_WIDTH = 64.0f;
static constexpr float MSGBOX_BTN_EMPTY_WIDTH       = 108.0f;
static constexpr float MSGBOX_BTN_EMPTY_BIG_WIDTH   = 180.0f;
static constexpr float MSGBOX_BTN_EMPTY_HEIGHT      = 29.0f;

class CNewUIMessageBoxButton
{
public:
    enum EVENT_STATE
    {
        EVENT_NONE = 0,
        EVENT_BTN_HOVER,
        EVENT_BTN_DOWN,
    };

    enum BTN_SIZE_TYPE
    {
        MSGBOX_BTN_CUSTOM = 0,
        MSGBOX_BTN_SIZE_OK,
        MSGBOX_BTN_SIZE_EMPTY,
        MSGBOX_BTN_SIZE_EMPTY_SMALL,
        MSGBOX_BTN_SIZE_EMPTY_BIG,
    };

    CNewUIMessageBoxButton();
    ~CNewUIMessageBoxButton();

    bool IsMouseIn();
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    void SetInfo(DWORD dwTexType, float x, float y, float width, float height, DWORD dwSizeType = MSGBOX_BTN_CUSTOM,
                 bool bClickEffect = false);
    void MoveTextPos(int iX, int iY);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    void SetInfo(DWORD dwTexType, float x, float y, float width, float height, DWORD dwSizeType = MSGBOX_BTN_SIZE_OK);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM
    void SetText(const wchar_t* strText);
    void AddBlank(int iAddLine);

    void SetCancelAction() { m_cancel = true; }
    void SetEnable(bool bEnable) { m_bEnable = bEnable; }

    void SetPos(float x, float y)
    {
        m_bounds.x = std::floor(x);
        m_bounds.y = std::floor(y);
    }
    void PublishDrawnBounds() const
    {
        g_MessageBox->RegisterDrawnControl(m_bounds, m_bEnable, m_cancel);
    }
    float GetPosX() { return m_bounds.x; }
    float GetPosY() { return m_bounds.y; }
    float GetWidth() { return m_bounds.width; }
    float GetHeight() { return m_bounds.height; }

    void        ClearEventState() { m_EventState = EVENT_NONE; }
    EVENT_STATE GetEventState() { return m_EventState; }

    virtual void Update();
    virtual void Render();

private:
    void RenderLabel();
    void RenderImageQuad();
    bool m_bEnable;
    bool m_cancel{};

    DWORD m_dwTexType;
    DWORD m_dwSizeType;

    std::wstring m_strText;
    UI::Dialogs::DialogRect m_bounds{};
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    float m_fButtonWidth;
    float m_fButtonHeight;
    int   m_iMoveTextPosX;
    int   m_iMoveTextPosY;
    bool  m_bClickEffect;
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    EVENT_STATE m_EventState;
};
}
