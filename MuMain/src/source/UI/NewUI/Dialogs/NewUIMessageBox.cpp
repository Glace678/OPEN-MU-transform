// NewUIMessageBoxWindow.cpp: implementation of the CNewUIMessageBoxWindow class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/NewUI/Dialogs/NewUIMessageBox.h"  // self
#include "UI/NewUI/NewUIManager.h"
#include "Core/Input/GamepadService.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Textures/ZzzOpenglUtil.h"

using namespace SEASON3B;

//////////////////////////////////////////////////////////////////////
// CNewUIMessageBoxBase
//////////////////////////////////////////////////////////////////////

SEASON3B::CNewUIMessageBoxBase::CNewUIMessageBoxBase()
{
    Release();
}

SEASON3B::CNewUIMessageBoxBase::~CNewUIMessageBoxBase()
{
    Release();
}

bool SEASON3B::CNewUIMessageBoxBase::Create(int x, int y, int width, int height, float fPriority /* = 3.f*/)
{
    SetPos(x, y);
    SetSize(width, height);
    m_fPriority     = fPriority;
    m_fOpacityAlpha = 0.5f;
    Vector(0.0f, 0.0f, 0.0f, m_vColor);
    return true;
}

UI::Dialogs::DialogRect SEASON3B::CNewUIMessageBoxBase::FrameRect() const
{
    if (m_centered)
        return UI::Dialogs::CenteredFrame(REFERENCE_WIDTH, REFERENCE_HEIGHT, m_Size.cx, m_Size.cy);
    return {static_cast<float>(m_Pos.x), static_cast<float>(m_Pos.y), static_cast<float>(m_Size.cx),
            static_cast<float>(m_Size.cy)};
}

bool SEASON3B::CNewUIMessageBoxBase::CreateCentered(int width, int height, float priority)
{
    // The host transforms these virtual axes independently on resize.
    const auto frame = UI::Dialogs::CenteredFrame(REFERENCE_WIDTH, REFERENCE_HEIGHT, width, height);
    if (!CNewUIMessageBoxBase::Create(int(frame.x), int(frame.y), width, height, priority))
        return false;
    m_centered = true;
    return true;
}

void SEASON3B::CNewUIMessageBoxBase::ResizeCentered(int width, int height)
{
    const auto f = UI::Dialogs::CenteredFrame(REFERENCE_WIDTH, REFERENCE_HEIGHT, width, height);
    CNewUIMessageBoxBase::SetPos(static_cast<int>(f.x), static_cast<int>(f.y));
    SetSize(width, height);
    m_centered = true;
}

void SEASON3B::CNewUIMessageBoxBase::Release()
{
    m_centered = false;
    m_Pos.x = m_Pos.y = 0;
    m_Size.cx = m_Size.cy = 0;
    m_fPriority           = 0.f;
    m_bCanMove            = false;

    RemoveAllCallbackFuncs();
}

void SEASON3B::CNewUIMessageBoxBase::SetPos(int x, int y)
{
    m_centered = false;
    m_Pos.x = x;
    m_Pos.y = y;
}

void SEASON3B::CNewUIMessageBoxBase::SetSize(int width, int height)
{
    m_Size.cx = width;
    m_Size.cy = height;
}

const POINT& SEASON3B::CNewUIMessageBoxBase::GetPos()
{
    return m_Pos;
}

const SIZE& SEASON3B::CNewUIMessageBoxBase::GetSize()
{
    return m_Size;
}

float SEASON3B::CNewUIMessageBoxBase::GetPriority() const
{
    return m_fPriority;  // #MG-24: return saved priority, not a hardcoded 8.f
}

void SEASON3B::CNewUIMessageBoxBase::SetCanMove(bool bCanMove)
{
    m_bCanMove = bCanMove;
}

bool SEASON3B::CNewUIMessageBoxBase::CanMove()
{
    return m_bCanMove;
}

void SEASON3B::CNewUIMessageBoxBase::AddCallbackFunc(EVENT_CALLBACK pFunc, DWORD dwEvent)
{
    auto mi = m_mapCallbacks.find(dwEvent);
    if (mi != m_mapCallbacks.end())
        m_mapCallbacks.erase(mi);
    m_mapCallbacks.insert(type_map_callback::value_type(dwEvent, pFunc));
}

void SEASON3B::CNewUIMessageBoxBase::RemoveCallbackFunc(DWORD dwEvent)
{
    auto mi = m_mapCallbacks.find(dwEvent);
    if (mi != m_mapCallbacks.end())
        m_mapCallbacks.erase(mi);
}

void SEASON3B::CNewUIMessageBoxBase::RemoveAllCallbackFuncs()
{
    m_mapCallbacks.clear();
}

EVENT_CALLBACK SEASON3B::CNewUIMessageBoxBase::GetCallbackFunc(DWORD dwEvent)
{
    auto mi = m_mapCallbacks.find(dwEvent);
    if (mi != m_mapCallbacks.end())
        return (*mi).second;
    return NULL;
}

void SEASON3B::CNewUIMessageBoxBase::SendEvent(CNewUIMessageBoxBase* pOwner, DWORD dwEvent)
{
    CNewUIMessageBoxMng::GetInstance()->SendEvent(pOwner, dwEvent);
}

void SEASON3B::CNewUIMessageBoxBase::SendEvent(CNewUIMessageBoxBase* pOwner, DWORD dwEvent,
                                               const leaf::xstreambuf& xParam)
{
    CNewUIMessageBoxMng::GetInstance()->SendEvent(pOwner, dwEvent, xParam);
}

void SEASON3B::CNewUIMessageBoxBase::RenderMsgBackColor(bool _bRender)
{
    float fWidth = (float)REFERENCE_WIDTH, fHeight = (float)REFERENCE_HEIGHT;
    float fPosX = 0.0f, fPosY = 0.0f;
    if (_bRender)
    {
        EnableAlphaTestRaw();
        glColor4f(m_vColor[0], m_vColor[1], m_vColor[2], m_fOpacityAlpha);
        RenderColor(fPosX, fPosY, fWidth, fHeight - 50.0f);

        EnableTexture2D();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        DisableBlend();
        EnableAlphaTestRaw();
    }
}

void SEASON3B::CNewUIMessageBoxBase::SetMsgBackOpacity(float _fAlpha)
{
    m_fOpacityAlpha = _fAlpha;
}

void SEASON3B::CNewUIMessageBoxBase::SetMsgBackColor(vec3_t _vColor)
{
    if (!_vColor)
    {
        Vector(0.0f, 0.0f, 0.0f, m_vColor);
    }
    else
    {
        VectorCopy(_vColor, m_vColor);
    }
}

SEASON3B::CNewUIMessageBoxMng::CNewUIMessageBoxMng() : m_pNewUIMng(NULL), m_pMsgBoxFactory(NULL) {}

SEASON3B::CNewUIMessageBoxMng::~CNewUIMessageBoxMng()
{
    Release();
}

bool SEASON3B::CNewUIMessageBoxMng::Create(CNewUIManager* pNewUIMng)
{
    if (NULL == pNewUIMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_MESSAGEBOX, this);

    m_pMsgBoxFactory = new CNewUIMessageBoxFactory;

    LoadImages();

    return true;
}

void SEASON3B::CNewUIMessageBoxMng::Release()
{
    UnloadImages();

    PopAllEvents();
    PopAllMessageBoxes();

    SafeDelete(m_pMsgBoxFactory);

    if (m_pNewUIMng)
    {
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

void SEASON3B::CNewUIMessageBoxMng::SynchronizePointerOwner()
{
    std::sort(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), ComparePriority);
    if (m_vecMsgBoxes.empty())
    {
        m_pointer.Reset();
        return;
    }
    const auto owner = m_vecMsgBoxes.front()->m_inputInstance;
    if (!m_pointer.IsOwner(owner))
        m_pointer.Bind(owner, MouseLButton, MouseRButton,
                       MouseLButtonPush || MouseLButtonPop || MouseRButtonPush || MouseRButtonPop);
}

void SEASON3B::CNewUIMessageBoxMng::RecordPointerButton(bool left, bool down, int x, int y)
{
    SynchronizePointerOwner();
    if (m_vecMsgBoxes.empty())
        return;
    auto*       message  = m_vecMsgBoxes.front();
    const bool inside = message->FrameRect().Contains(static_cast<float>(x), static_cast<float>(y));
    m_pointer.RecordButton(left, down, inside, x, y);
}

void SEASON3B::CNewUIMessageBoxMng::CancelPointerInput()
{
    ++m_pointerEpoch;
    m_pointer.Cancel();
}

void SEASON3B::CNewUIMessageBoxMng::SendPointerEvent(CNewUIMessageBoxBase* owner, DWORD event)
{
    auto* queued = new CNewUIEvent(owner, event);
    queued->SetPointerEpoch(m_pointerEpoch);
    int x = 0, y = 0;
    if (m_pointer.EventPosition(x, y))
        queued->SetPointerPosition(x, y);
    m_queueEvents.push(queued);
}

void SEASON3B::CNewUIMessageBoxMng::RecordControllerContact(CNewUIMessageBoxBase* owner)
{
    const auto& pointer = Core::Input::GamepadService::Instance().LastFrameState().pointer;
    // Raw pad state also feeds shortcuts and the on-screen keyboard. Only reuse a contact
    // after the host has forwarded that edge to the game; a captured A must not confirm the dialog.
    const bool press = pointer.leftPressed && MouseLButtonPush;
    const bool release = pointer.leftReleased && MouseLButtonPop;
    if (!press && !release)
        return;
    const auto target = m_actions.PreferredContact(owner);
    if (!target)
        return;
    const int x = static_cast<int>(target->x + target->width * .5f);
    const int y = static_cast<int>(target->y + target->height * .5f);
    if (press)
        m_pointer.RecordButton(true, true, true, x, y);
    if (release)
        m_pointer.RecordButton(true, false, true, x, y);
}

bool SEASON3B::CNewUIMessageBoxMng::UpdateMouseEvent()
{
    SynchronizePointerOwner();
    if (m_vecMsgBoxes.empty())
        return true;
    auto*      message = m_vecMsgBoxes.front();
    RecordControllerContact(message);
    const bool inside = message->FrameRect().Contains(MouseX, MouseY);
    using Event                  = UI::Dialogs::MessageBoxPointer::Event;
    const Event            event = m_pointer.Update(message->m_inputInstance, inside, MouseLButtonPush, MouseLButtonPop,
                                                    MouseRButtonPush, MouseRButtonPop);
    static constexpr DWORD EventIds[] = {MSGBOX_EVENT_NONE,
                                         MSGBOX_EVENT_MOUSE_HOVER,
                                         MSGBOX_EVENT_MOUSE_LBUTTON_DOWN,
                                         MSGBOX_EVENT_MOUSE_LBUTTON_UP,
                                         MSGBOX_EVENT_MOUSE_RBUTTON_DOWN,
                                         MSGBOX_EVENT_MOUSE_RBUTTON_UP};
    if (event != Event::None)
        SendPointerEvent(message, EventIds[static_cast<std::size_t>(event)]);
    const bool buttonEvent = event != Event::None && event != Event::Hover;
    return !buttonEvent && !m_pointer.CapturesPointer() && message->CanMove();
}

bool SEASON3B::CNewUIMessageBoxMng::UpdateKeyEvent()
{
    std::sort(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), ComparePriority);
    auto vi = m_vecMsgBoxes.begin();
    if (vi == m_vecMsgBoxes.end())
        return true;

    CNewUIMessageBoxBase* pCurMsgBox = (*vi);
    if (SEASON3B::IsPress(VK_ESCAPE))
    {
        const DWORD cancel = pCurMsgBox->GetCallbackFunc(MSGBOX_EVENT_PRESSKEY_ESC)
                                 ? MSGBOX_EVENT_PRESSKEY_ESC : MSGBOX_EVENT_USER_COMMON_CANCEL;
        if (pCurMsgBox->GetCallbackFunc(cancel))
            SendEvent(pCurMsgBox, cancel);
        else if (const auto r = m_actions.CancelContact(pCurMsgBox))
        {
            // Custom dialogs may bind their cancel skin to their native pointer dispatcher only.
            auto* event = new CNewUIEvent(pCurMsgBox, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
            event->SetPointerEpoch(m_pointerEpoch);
            event->SetPointerPosition(int(r->x + r->width / 2), int(r->y + r->height / 2));
            m_queueEvents.push(event);
        }
    }
    if (SEASON3B::IsPress(VK_RETURN))
    {
        SendEvent(pCurMsgBox, MSGBOX_EVENT_PRESSKEY_RETURN);
    }

    if (!IsEmpty())
    {
        return false;
    }

    return true;
}

CALLBACK_RESULT SEASON3B::CNewUIMessageBoxMng::InvokeEventCallback(CNewUIMessageBoxBase* owner, CNewUIEvent* event,
                                                                   EVENT_CALLBACK callback)
{
    struct RestorePosition
    {
        int x = MouseX;
        int y = MouseY;
        ~RestorePosition()
        {
            MouseX = x;
            MouseY = y;
        }
    } restore;
    if (event->HasPointerPosition())
    {
        MouseX = event->GetPointerX();
        MouseY = event->GetPointerY();
    }
    return callback(owner, event->GetParam());
}

bool SEASON3B::CNewUIMessageBoxMng::Update()
{
    //. Update
    std::sort(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), ComparePriority);
    auto vi = m_vecMsgBoxes.begin();
    if (vi == m_vecMsgBoxes.end())
    {
        return true;
    }
    CNewUIMessageBoxBase* pCurMsgBox = (*vi);
    const auto            instance   = pCurMsgBox->m_inputInstance;
    bool                  bResult    = pCurMsgBox->Update();

    //. Event Processing
    while (!m_queueEvents.empty())
    {
        CNewUIEvent* pEvent = m_queueEvents.front();
        if (pEvent->IsCancelledPointerEvent(m_pointerEpoch))
        {
            PopEvent();
            continue;
        }
        if (pEvent->MatchesOwner(pCurMsgBox))
        {
            //. function call
            EVENT_CALLBACK pCallback = pCurMsgBox->GetCallbackFunc(pEvent->GetEvent());
            if (pCallback)
            {
                CALLBACK_RESULT Result = InvokeEventCallback(pCurMsgBox, pEvent, pCallback);
                if (std::find(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), pCurMsgBox) == m_vecMsgBoxes.end() ||
                    pCurMsgBox->m_inputInstance != instance)
                {
                    PopAllEvents();
                    return bResult;
                }
                if (CALLBACK_BREAK == Result)
                {
                    PopEvent();
                    break;
                }
                if (CALLBACK_POP_ALL_EVENTS == Result)
                {
                    PopAllEvents();
                    break;
                }
            }
            if (pEvent->GetEvent() == MSGBOX_EVENT_DESTROY)
            {
                DeleteMessageBox(pCurMsgBox);
                PopAllEvents();
                break;
            }
        }
        PopEvent();
    }
    return bResult;
}

void SEASON3B::CNewUIMessageBoxMng::DrawControllerFocus(const CNewUIMessageBoxBase* owner) const
{
    if (!Core::Input::GamepadService::Instance().IsConnected())
        return;
    const auto r = m_actions.PreferredContact(owner);
    if (!r || r->width < 1.f || r->height < 1.f)
        return;
    glColor4f(1.f, .82f, .22f, 1.f);
    RenderColor(r->x, r->y, r->width, 1.f);
    RenderColor(r->x, r->y + r->height - 1.f, r->width, 1.f);
    RenderColor(r->x, r->y, 1.f, r->height);
    RenderColor(r->x + r->width - 1.f, r->y, 1.f, r->height);
    EndRenderColor();
    glColor4f(1.f, 1.f, 1.f, 1.f);
}

bool SEASON3B::CNewUIMessageBoxMng::Render()
{
    std::sort(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), ComparePriority);
    auto vi = m_vecMsgBoxes.begin();
    if (vi == m_vecMsgBoxes.end())
    {
        return true;
    }
    auto* modal = *vi;
    m_actions.Begin(modal);
    const bool rendered = modal->Render();
    m_actions.Finish(static_cast<float>(MouseX), static_cast<float>(MouseY));
    DrawControllerFocus(modal);
    return rendered;
}

float SEASON3B::CNewUIMessageBoxMng::GetLayerDepth()
{
    return 10.7f;
}

float SEASON3B::CNewUIMessageBoxMng::GetKeyEventOrder()
{
    return 10.f;
}

CNewUIMessageBoxMng* SEASON3B::CNewUIMessageBoxMng::GetInstance()
{
    static CNewUIMessageBoxMng s_Instance;
    return &s_Instance;
}

bool SEASON3B::CNewUIMessageBoxMng::ComparePriority(CNewUIMessageBoxBase* pObj1, CNewUIMessageBoxBase* pObj2)
{
    return pObj1->GetPriority() < pObj2->GetPriority();
}

void SEASON3B::CNewUIMessageBoxMng::DeleteMessageBox(const CNewUIMessageBoxBase* pObj)
{
    m_pointer.Reset();
    m_actions.Forget(pObj);
    if (m_pMsgBoxFactory)
        m_pMsgBoxFactory->DeleteMessageBox(pObj);
    auto vi = m_vecMsgBoxes.begin();
    for (; vi != m_vecMsgBoxes.end(); vi++)
    {
        if ((*vi) == pObj)
        {
            m_vecMsgBoxes.erase(vi);
            SynchronizePointerOwner();
            break;
        }
    }
}

void SEASON3B::CNewUIMessageBoxMng::PopMessageBox()
{
    m_pointer.Reset();
    if (m_vecMsgBoxes.empty() == false)
    {
        std::sort(m_vecMsgBoxes.begin(), m_vecMsgBoxes.end(), ComparePriority);
        auto vi = m_vecMsgBoxes.begin();
        m_actions.Forget(*vi);
        m_pMsgBoxFactory->DeleteMessageBox((*vi));
        m_vecMsgBoxes.erase(vi);
        SynchronizePointerOwner();
    }
}

void SEASON3B::CNewUIMessageBoxMng::PopAllMessageBoxes()
{
    m_pointer.Reset();
    for (auto* message : m_vecMsgBoxes)
        m_actions.Forget(message);
    if (m_pMsgBoxFactory)
        m_pMsgBoxFactory->DeleteAllMessageBoxes();
    m_vecMsgBoxes.clear();
}

bool SEASON3B::CNewUIMessageBoxMng::IsEmpty()
{
    return m_vecMsgBoxes.empty();
}

void SEASON3B::CNewUIMessageBoxMng::SendEvent(CNewUIMessageBoxBase* pOwner, DWORD dwEvent)
{
    auto* pEvent = new CNewUIEvent(pOwner, dwEvent);
    m_queueEvents.push(pEvent);
}

void SEASON3B::CNewUIMessageBoxMng::SendEvent(CNewUIMessageBoxBase* pOwner, DWORD dwEvent,
                                              const leaf::xstreambuf& xParam)
{
    auto* pEvent = new CNewUIEvent(pOwner, dwEvent, xParam);
    m_queueEvents.push(pEvent);
}

void SEASON3B::CNewUIMessageBoxMng::PopEvent()
{
    if (!m_queueEvents.empty())
    {
        delete m_queueEvents.front();
        m_queueEvents.pop();
    }
}

void SEASON3B::CNewUIMessageBoxMng::PopAllEvents()
{
    while (!m_queueEvents.empty())
    {
        delete m_queueEvents.front();
        m_queueEvents.pop();
    }
}

void SEASON3B::CNewUIMessageBoxMng::LoadImages()
{
    LoadBitmap(L"Interface\\newui_msgbox_top.tga", IMAGE_MSGBOX_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_msgbox_middle.tga", IMAGE_MSGBOX_MIDDLE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_msgbox_bottom.tga", IMAGE_MSGBOX_BOTTOM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_MSGBOX_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_Message_Line.tga", IMAGE_MSGBOX_LINE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_Message_03.tga", IMAGE_MSGBOX_TOP_TITLEBAR, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_separate_line.jpg", IMAGE_MSGBOX_SEPARATE_LINE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_button_ok.tga", IMAGE_MSGBOX_BTN_OK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_button_cancel.tga", IMAGE_MSGBOX_BTN_CANCEL, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_button_close.tga", IMAGE_MSGBOX_BTN_CLOSE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_btn_empty.tga", IMAGE_MSGBOX_BTN_EMPTY, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_btn_empty_small.tga", IMAGE_MSGBOX_BTN_EMPTY_SMALL, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_btn_empty_big.tga", IMAGE_MSGBOX_BTN_EMPTY_BIG, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_btn_empty_very_small.tga", IMAGE_MSGBOX_BTN_EMPTY_VERY_SMALL, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_Bar_switch01.jpg", IMAGE_MSGBOX_PROGRESS_BG, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_Bar_switch02.jpg", IMAGE_MSGBOX_PROGRESS_BAR, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_DuelWindow.tga", IMAGE_MSGBOX_DUEL_BACK, GL_LINEAR);
}

void SEASON3B::CNewUIMessageBoxMng::UnloadImages()
{
    DeleteBitmap(IMAGE_MSGBOX_DUEL_BACK);

    DeleteBitmap(IMAGE_MSGBOX_PROGRESS_BAR);
    DeleteBitmap(IMAGE_MSGBOX_PROGRESS_BG);

    DeleteBitmap(IMAGE_MSGBOX_TOP);
    DeleteBitmap(IMAGE_MSGBOX_MIDDLE);
    DeleteBitmap(IMAGE_MSGBOX_BOTTOM);
    DeleteBitmap(IMAGE_MSGBOX_BACK);
    DeleteBitmap(IMAGE_MSGBOX_LINE);
    DeleteBitmap(IMAGE_MSGBOX_TOP_TITLEBAR);
    DeleteBitmap(IMAGE_MSGBOX_SEPARATE_LINE);

    DeleteBitmap(IMAGE_MSGBOX_BTN_OK);
    DeleteBitmap(IMAGE_MSGBOX_BTN_CANCEL);
    DeleteBitmap(IMAGE_MSGBOX_BTN_CLOSE);
    DeleteBitmap(IMAGE_MSGBOX_BTN_EMPTY);
    DeleteBitmap(IMAGE_MSGBOX_BTN_EMPTY_SMALL);
    DeleteBitmap(IMAGE_MSGBOX_BTN_EMPTY_BIG);
    DeleteBitmap(IMAGE_MSGBOX_BTN_EMPTY_VERY_SMALL);
}
