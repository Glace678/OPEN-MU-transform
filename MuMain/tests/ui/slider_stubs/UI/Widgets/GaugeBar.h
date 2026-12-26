// Responsibility: Headless CGaugeBar double tracking gauge updates from CSlider.
#pragma once

#include <cstdint>
#include "Render/Sprites/Sprite.h"

class CGaugeBar
{
public:
    void Create(int, int, int, const RECT*, int, int, int) {}
    void SetPositionArt(float xArt, float yArt)
    {
        m_posXArt = xArt;
        m_posYArt = yArt;
    }
    void SetValue(std::uint32_t now, std::uint32_t total)
    {
        m_lastNow   = now;
        m_lastTotal = total;
    }
    void Show(bool show = true) { m_show = show; }
    void Render() {}

    std::uint32_t LastNow() const { return m_lastNow; }
    std::uint32_t LastTotal() const { return m_lastTotal; }

private:
    float         m_posXArt   = 0.0f;
    float         m_posYArt   = 0.0f;
    std::uint32_t m_lastNow   = 0;
    std::uint32_t m_lastTotal = 0;
    bool          m_show      = false;
};
