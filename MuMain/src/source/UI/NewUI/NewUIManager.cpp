#include "stdafx.h"
#include "UI/NewUI/NewUIManager.h"
#include "UI/Legacy/UIControls.h"  // CUITextInputBox::GetFocusedPortable (issue #447)

using namespace SEASON3B;

namespace
{
// Reuses m_scratchSnapshot on non-reentrant frames to avoid heap allocations;
// nested dispatch calls fall back to a local copy so outer iteration stays valid.
class DispatchSnapshotGuard
{
public:
    DispatchSnapshotGuard(int& dispatchDepth, std::vector<SEASON3B::CNewUIObj*>& scratchSnapshot,
                          const std::vector<SEASON3B::CNewUIObj*>& orderedSource)
        : m_dispatchDepth(dispatchDepth), m_activeSnapshot(nullptr)
    {
        if (m_dispatchDepth == 0)
        {
            scratchSnapshot.assign(orderedSource.begin(), orderedSource.end());
            m_activeSnapshot = &scratchSnapshot;
        }
        else
        {
            m_reentrantSnapshot.assign(orderedSource.begin(), orderedSource.end());
            m_activeSnapshot = &m_reentrantSnapshot;
        }
        ++m_dispatchDepth;
    }

    ~DispatchSnapshotGuard() { --m_dispatchDepth; }

    const std::vector<SEASON3B::CNewUIObj*>& Items() const { return *m_activeSnapshot; }

private:
    int&                                     m_dispatchDepth;
    std::vector<SEASON3B::CNewUIObj*>        m_reentrantSnapshot;
    const std::vector<SEASON3B::CNewUIObj*>* m_activeSnapshot;
};
}  // namespace

SEASON3B::CNewUIManager::CNewUIManager()
{
    m_orderDirty        = false;
    m_membershipVersion = 0;
    m_dispatchDepth     = 0;
    m_pActiveMouseUIObj = NULL;
    m_pActiveKeyUIObj   = NULL;
#ifdef PBG_MOD_STAMINA_UI
    m_nShowUICnt = 0;
#endif  //PBG_MOD_STAMINA_UI
}

SEASON3B::CNewUIManager::~CNewUIManager()
{
    RemoveAllUIObjs();
}

void SEASON3B::CNewUIManager::AddUIObj(DWORD dwKey, CNewUIObj* pUIObj)
{
    if (NULL == pUIObj)
        return;

    auto mi = m_mapUI.find(dwKey);
    if (mi == m_mapUI.end())
    {
        m_vecUI.push_back(pUIObj);
        m_mapUI.insert(type_map_uibase::value_type(dwKey, pUIObj));
        m_liveSet.insert(pUIObj);
        m_orderDirty = true;
        ++m_membershipVersion;
    }
}

void SEASON3B::CNewUIManager::RemoveUIObj(DWORD dwKey)
{
    auto mi = m_mapUI.find(dwKey);
    if (mi != m_mapUI.end())
    {
        CNewUIObj* pRemoved = (*mi).second;
        if (m_pActiveMouseUIObj == pRemoved)
            m_pActiveMouseUIObj = NULL;
        if (m_pActiveKeyUIObj == pRemoved)
            m_pActiveKeyUIObj = NULL;
        auto vi = std::find(m_vecUI.begin(), m_vecUI.end(), pRemoved);
        if (vi != m_vecUI.end())
        {
            vi = m_vecUI.erase(vi);
            if (std::find(vi, m_vecUI.end(), pRemoved) == m_vecUI.end())
            {
                m_liveSet.erase(pRemoved);
            }
            m_orderDirty = true;
            ++m_membershipVersion;
        }
        m_mapUI.erase(mi);
    }
}

void SEASON3B::CNewUIManager::RemoveUIObj(CNewUIObj* pUIObj)
{
    if (m_pActiveMouseUIObj == pUIObj)
        m_pActiveMouseUIObj = NULL;
    if (m_pActiveKeyUIObj == pUIObj)
        m_pActiveKeyUIObj = NULL;

    auto mi = m_mapUI.begin();
    for (; mi != m_mapUI.end(); mi++)
    {
        if ((*mi).second == pUIObj)
        {
            m_mapUI.erase(mi);
            break;
        }
    }

    auto vi = std::find(m_vecUI.begin(), m_vecUI.end(), pUIObj);
    if (vi != m_vecUI.end())
    {
        vi = m_vecUI.erase(vi);
        if (std::find(vi, m_vecUI.end(), pUIObj) == m_vecUI.end())
        {
            m_liveSet.erase(pUIObj);
        }
        m_orderDirty = true;
        ++m_membershipVersion;
    }
}

void SEASON3B::CNewUIManager::RemoveAllUIObjs()
{
    ResetActiveUIObj();
#if defined(_DEBUG)

    {
        unsigned int uiUIManageCNT = m_mapUI.size();

        type_map_uibase::iterator mi = m_mapUI.begin();
        for (; mi != m_mapUI.end(); ++mi)
        {
            DWORD      dwKey  = (*mi).first;
            CNewUIObj* pUIObj = (*mi).second;
            if (pUIObj != NULL)
            {
                __TraceF(TEXT("UIKEY(%d) : mapUI \n"), uiUIManageCNT, dwKey);
            }
        }

        type_vector_uibase::iterator vi = m_vecUI.begin();
        for (; vi < m_vecUI.end(); ++vi)
        {
            CNewUIObj* pUIObj = (*vi);
            if (pUIObj != NULL)
            {
                __TraceF(TEXT("vecUI \n"), uiUIManageCNT);
            }
        }
    }

#endif  // defined(_DEBUG)
    m_vecUI.clear();
    m_mapUI.clear();
    m_liveSet.clear();
    m_layerOrderAsc.clear();
    m_layerOrderDesc.clear();
    m_keyOrderDesc.clear();
    m_orderDirty = false;
    ++m_membershipVersion;
}

void SEASON3B::CNewUIManager::MarkOrderDirty()
{
    m_orderDirty = true;
}

void SEASON3B::CNewUIManager::EnsureOrderCache()
{
    if (!m_orderDirty)
    {
        return;
    }

    m_layerOrderAsc.assign(m_vecUI.begin(), m_vecUI.end());
    std::sort(m_layerOrderAsc.begin(), m_layerOrderAsc.end(), CompareLayerDepth);

    m_layerOrderDesc.assign(m_vecUI.begin(), m_vecUI.end());
    std::sort(m_layerOrderDesc.begin(), m_layerOrderDesc.end(), CompareLayerDepthReverse);

    m_keyOrderDesc.assign(m_vecUI.begin(), m_vecUI.end());
    std::sort(m_keyOrderDesc.begin(), m_keyOrderDesc.end(), CompareKeyEventOrder);

    m_orderDirty = false;
}

bool SEASON3B::CNewUIManager::IsLiveUIObj(CNewUIObj* pUIObj, std::uint64_t snapshotVersion) const
{
    if (pUIObj == NULL)
    {
        return false;
    }
    if (m_membershipVersion == snapshotVersion)
    {
        return true;
    }
    return m_liveSet.count(pUIObj) != 0;
}

CNewUIObj* SEASON3B::CNewUIManager::FindUIObj(DWORD dwKey)
{
    auto mi = m_mapUI.find(dwKey);
    if (mi != m_mapUI.end())
        return (*mi).second;
    return NULL;
}

bool SEASON3B::CNewUIManager::UpdateMouseEvent()
{
    m_pActiveMouseUIObj = NULL;

    EnsureOrderCache();
    const std::uint64_t   snapshotVersion = m_membershipVersion;
    DispatchSnapshotGuard snapshot(m_dispatchDepth, m_scratchSnapshot, m_layerOrderDesc);

    for (CNewUIObj* obj_backup : snapshot.Items())
    {
        if (!IsLiveUIObj(obj_backup, snapshotVersion))
            continue;

        if (!obj_backup->IsVisible())
            continue;

        if (obj_backup->UpdateMouseEvent() == false)
        {
            if (IsLiveUIObj(obj_backup, snapshotVersion))
                m_pActiveMouseUIObj = obj_backup;
            return false;
        }
    }

    return true;
}

bool SEASON3B::CNewUIManager::UpdateKeyEvent()
{
    m_pActiveKeyUIObj = NULL;
    EnsureOrderCache();
    const std::uint64_t   snapshotVersion = m_membershipVersion;
    DispatchSnapshotGuard snapshot(m_dispatchDepth, m_scratchSnapshot, m_keyOrderDesc);

    // Portable text fields (issue #447) don't take Win32 focus, so GetFocus()
    // can't tell which widget owns the keyboard. When a field is focused, use
    // its stable identity (matches the owning widget's GetRelatedWnd(), which it
    // set to the same handle); otherwise fall back to the window focus. This
    // keeps game hotkeys from firing while the player is typing.
    CUITextInputBox* pFocusedField = CUITextInputBox::GetFocusedPortable();
    const HWND       hFocus        = pFocusedField ? reinterpret_cast<HWND>(pFocusedField) : GetFocus();

    for (CNewUIObj* pUIObj : snapshot.Items())
    {
        if (!IsLiveUIObj(pUIObj, snapshotVersion))
            continue;

        HWND hRelatedWnd = pUIObj->GetRelatedWnd();
        if (NULL == hRelatedWnd)
        {
            hRelatedWnd = g_hWnd;
        }

        if (!pUIObj->IsEnabled() || hFocus != hRelatedWnd)
            continue;

        if (false == pUIObj->UpdateKeyEvent())
        {
            if (IsLiveUIObj(pUIObj, snapshotVersion))
                m_pActiveKeyUIObj = pUIObj;
            return false;  //. stop calling UpdateKeyEvent functions
        }
    }
    return true;
}

bool SEASON3B::CNewUIManager::Update()
{
    EnsureOrderCache();
    const std::uint64_t   snapshotVersion = m_membershipVersion;
    DispatchSnapshotGuard snapshot(m_dispatchDepth, m_scratchSnapshot, m_layerOrderAsc);

    for (CNewUIObj* pUIObj : snapshot.Items())
    {
        if (!IsLiveUIObj(pUIObj, snapshotVersion))
            continue;

        if (!pUIObj->IsEnabled())
            continue;

        if (false == pUIObj->Update())
        {
            return false;  //. stop calling Update functions
        }
    }

    return true;
}

bool SEASON3B::CNewUIManager::Render()
{
    EnsureOrderCache();
    const std::uint64_t   snapshotVersion = m_membershipVersion;
    DispatchSnapshotGuard snapshot(m_dispatchDepth, m_scratchSnapshot, m_layerOrderAsc);

    for (CNewUIObj* pUIObj : snapshot.Items())
    {
        if (!IsLiveUIObj(pUIObj, snapshotVersion))
            continue;

        if (pUIObj->IsVisible())
        {
            pUIObj->Render();
        }
    }

    return true;
}

CNewUIObj* SEASON3B::CNewUIManager::GetActiveMouseUIObj()
{
    return m_pActiveMouseUIObj;
}

CNewUIObj* SEASON3B::CNewUIManager::GetActiveKeyUIObj()
{
    return m_pActiveKeyUIObj;
}

void SEASON3B::CNewUIManager::ResetActiveUIObj()
{
    m_pActiveMouseUIObj = NULL;
    m_pActiveKeyUIObj   = NULL;
}

bool SEASON3B::CNewUIManager::IsInterfaceVisible(DWORD dwKey)
{
    CNewUIObj* pObj = FindUIObj(dwKey);
    if (NULL == pObj)
    {
        return false;
    }
    return pObj->IsVisible();
}

bool SEASON3B::CNewUIManager::IsInterfaceEnabled(DWORD dwKey)
{
    CNewUIObj* pObj = FindUIObj(dwKey);
    if (NULL == pObj)
        return false;
    return pObj->IsEnabled();
}

void SEASON3B::CNewUIManager::ShowInterface(DWORD dwKey, bool bShow /* = true*/)
{
    CNewUIObj* pObj = FindUIObj(dwKey);
    if (NULL != pObj)
        pObj->Show(bShow);
}

void SEASON3B::CNewUIManager::EnableInterface(DWORD dwKey, bool bEnable /* = true*/)
{
    CNewUIObj* pObj = FindUIObj(dwKey);
    if (NULL != pObj)
        pObj->Enable(bEnable);
}

void SEASON3B::CNewUIManager::ShowAllInterfaces(bool bShow /* = true*/)
{
    auto mi = m_mapUI.begin();
    for (; mi != m_mapUI.end(); mi++)
    {
        if ((*mi).second)
            (*mi).second->Show(bShow);
    }
}

void SEASON3B::CNewUIManager::EnableAllInterfaces(bool bEnable /* = true*/)
{
    auto mi = m_mapUI.begin();
    for (; mi != m_mapUI.end(); mi++)
    {
        if ((*mi).second)
            (*mi).second->Enable(bEnable);
    }
}

bool SEASON3B::CNewUIManager::CompareLayerDepth(INewUIBase* pObj1, INewUIBase* pObj2)
{
    return pObj1->GetLayerDepth() < pObj2->GetLayerDepth();
}

bool SEASON3B::CNewUIManager::CompareLayerDepthReverse(INewUIBase* pObj1, INewUIBase* pObj2)
{
    return pObj1->GetLayerDepth() > pObj2->GetLayerDepth();
}

bool SEASON3B::CNewUIManager::CompareKeyEventOrder(INewUIBase* pObj1, INewUIBase* pObj2)
{
    return pObj1->GetKeyEventOrder() > pObj2->GetKeyEventOrder();
}

#ifdef PBG_MOD_STAMINA_UI
int SEASON3B::CNewUIManager::GetShowUICnt()
{
    int m_nShowUICnt = 0;
    // How many of certain interfaces are open
    for (int i = INTERFACE_PARTY; i < INTERFACE_CHARACTER + 1; ++i)
    {
        if (IsInterfaceVisible(i))
            m_nShowUICnt++;
    }
    return m_nShowUICnt;
}
#endif  //PBG_MOD_STAMINA_UI