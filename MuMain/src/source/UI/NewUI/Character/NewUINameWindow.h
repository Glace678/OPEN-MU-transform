// NewUINameWindow.h: interface for the CNewUINameWindow class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(AFX_NEWUINAMEWINDOW_H__76B140FF_46CB_4DB6_9DA2_5F84F294D212__INCLUDED_)
#define AFX_NEWUINAMEWINDOW_H__76B140FF_46CB_4DB6_9DA2_5F84F294D212__INCLUDED_

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "UI/NewUI/NewUIManager.h"

namespace SEASON3B
{
// item name
class CNewUINameWindow : public CNewUIObj
{
public:
    CNewUINameWindow();
    virtual ~CNewUINameWindow();

    bool Create(CNewUIManager* pNewUIMng, int x, int y);
    void Release();

    void SetPos(int x, int y);

    bool UpdateMouseEvent();
    bool UpdateKeyEvent();
    bool Update();
    bool Render();

    float GetLayerDepth();  // 1.0f

    void InvalidateRosterSnapshot();
    void RefreshRosterSnapshot(bool needPlayers, bool needMonsters);

    std::span<const std::uint16_t> LivePlayerSlots() const noexcept
    {
        return {m_aLivePlayerSlots.data(), m_uLivePlayerCount};
    }

    std::span<const std::uint16_t> VisibleMonsterSlots() const noexcept
    {
        return {m_aVisibleMonsterSlots.data(), m_uVisibleMonsterCount};
    }

    std::uint32_t RosterPassCount() const noexcept { return m_uRosterPassCount; }

private:
    void RenderName();

    CNewUIManager* m_pNewUIMng;  // UI manager
    POINT          m_Pos;        // window position

    bool m_bShowItemName;
    bool m_bShowMonsterHealthBar;

    std::array<std::uint16_t, MAX_CHARACTERS_CLIENT> m_aLivePlayerSlots{};
    std::array<std::uint16_t, MAX_CHARACTERS_CLIENT> m_aVisibleMonsterSlots{};
    std::size_t                                      m_uLivePlayerCount     = 0;
    std::size_t                                      m_uVisibleMonsterCount = 0;
    double                                           m_dSampledWorldTime    = -1.0;
    bool                                             m_bPlayersCollected    = false;
    bool                                             m_bMonstersCollected   = false;
    std::uint32_t                                    m_uRosterPassCount     = 0;

    void RenderMonsterHealthBars();
};
}

#endif  // !defined(AFX_NEWUINAMEWINDOW_H__76B140FF_46CB_4DB6_9DA2_5F84F294D212__INCLUDED_)
