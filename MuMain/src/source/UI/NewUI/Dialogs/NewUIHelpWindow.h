// NewUIHelpWindow.h: interface for the CNewUIHelpWindow class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(AFX_NEWUIHELPWINDOW_H__9A918DE0_7707_456C_9E5B_89503F1936D1__INCLUDED_)
#define AFX_NEWUIHELPWINDOW_H__9A918DE0_7707_456C_9E5B_89503F1936D1__INCLUDED_

#pragma once

#include "UI/NewUI/NewUIManager.h"
#include <string>
#include <vector>

namespace SEASON3B
{
class CNewUIHelpWindow : public CNewUIObj
{
public:
    CNewUIHelpWindow();
    virtual ~CNewUIHelpWindow();

    bool Create(CNewUIManager* pNewUIMng, int x, int y);
    void Release();

    void SetPos(int x, int y);

    bool UpdateMouseEvent();
    bool UpdateKeyEvent();
    bool Update();
    bool Render();

    float GetLayerDepth();     //. 7.1f
    float GetKeyEventOrder();  // 10.f;

    void OpenningProcess();
    void ClosingProcess();

    // Opens the onboarding sequence at the welcome page.
    void StartTutorial();

    void AutoUpdateIndex();
    void NextPage();
    void PreviousPage();

private:
    bool                      HandleGamepadInput();
    void                      Close();
    void                      RenderTutorialPage();
    void                      RenderReferencePage();
    const wchar_t*            m_cachedBody  = nullptr;
    HFONT                     m_cachedFont  = nullptr;
    int                       m_cachedWidth = 0;
    std::vector<std::wstring> m_tutorialLines;

    CNewUIManager* m_pNewUIMng;
    POINT          m_Pos;

    int  m_iIndex;
    int  m_card = 0;
    bool m_isOnboarding;
};
}

#endif  // !defined(AFX_NEWUIHELPWINDOW_H__9A918DE0_7707_456C_9E5B_89503F1936D1__INCLUDED_)
