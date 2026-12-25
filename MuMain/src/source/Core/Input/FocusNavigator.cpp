// 收集当前帧可聚焦节点，并按方向选择最近的合格目标。
// BeginFrame/EndFrame 夹住注册；身份是窗口 owner 加控件 id。
// 主方向/横向距离均源于控件中心，同分时沿用候选顺序。
// 水平滑块优先消费左右键，因此改变数值时不移动焦点。
// 注册期允许显式选择已注册节点；方向导航仍等待收集完成。
// 未找到上一帧身份，才按上一中心或指针位置恢复焦点。
#include "Core/Input/FocusNavigator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Core::Input
{
namespace
{
constexpr std::size_t NoIndex = std::numeric_limits<std::size_t>::max();

struct DirectionDistance
{
    float primary;
    float perpendicular;
    bool forward;
};

DirectionDistance ProjectDirection(FocusDirection direction, float dx, float dy)
{
    switch (direction)
    {
        case FocusDirection::Up:
            return {-dy, std::abs(dx), !(dy >= 0.0f)};
        case FocusDirection::Down:
            return {dy, std::abs(dx), !(dy <= 0.0f)};
        case FocusDirection::Left:
            return {-dx, std::abs(dy), !(dx >= 0.0f)};
        case FocusDirection::Right:
            return {dx, std::abs(dy), !(dx <= 0.0f)};
    }
    // Preserve the legacy switch's zero-distance fallback for an unrecognized enum.
    return {0.0f, 0.0f, true};
}

bool IsFiniteRect(float x, float y, float width, float height)
{
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(width) && std::isfinite(height) && width > 0.0f &&
           height > 0.0f;
}
}

void FocusRegistry::BeginFrame()
{
    m_hasPreviousCenter = false;
    if (m_hasCurrent)
    {
        const std::size_t current = FindByIdentity(m_currentOwner, m_currentId);
        if (current != NoIndex)
        {
            m_previousCenterX   = m_nodes[current].centerX;
            m_previousCenterY   = m_nodes[current].centerY;
            m_hasPreviousCenter = true;
        }
    }

    m_nodes.clear();
    m_collecting = true;
}

void FocusRegistry::EndFrame()
{
    EndFrame(std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN());
}

void FocusRegistry::EndFrame(float preferredX, float preferredY)
{
    m_collecting = false;

    if (m_nodes.empty())
    {
        m_hasCurrent        = false;
        m_currentOwner      = 0;
        m_currentId         = 0;
        m_hasPreviousCenter = false;
        ClearHorizontalAdjustment();
        return;
    }

    if (m_hasCurrent && FindByIdentity(m_currentOwner, m_currentId) != NoIndex)
    {
        m_hasPreviousCenter = false;
        return;
    }

    std::size_t fallback = 0;
    if (m_hasPreviousCenter)
    {
        fallback = FindNearest(m_previousCenterX, m_previousCenterY);
    }
    else if (std::isfinite(preferredX) && std::isfinite(preferredY))
    {
        fallback = FindNearest(preferredX, preferredY);
    }

    m_currentOwner      = m_nodes[fallback].owner;
    m_currentId         = m_nodes[fallback].id;
    m_hasCurrent        = true;
    m_hasPreviousCenter = false;
    if (m_currentOwner != m_adjustmentOwner || m_currentId != m_adjustmentId)
    {
        ClearHorizontalAdjustment();
    }
}

bool FocusRegistry::Register(const void* owner, std::uint32_t id, float x, float y, float width, float height,
                             bool enabled, bool horizontalAdjustment)
{
    if (!m_collecting || owner == nullptr || !enabled || !IsFiniteRect(x, y, width, height))
    {
        return false;
    }

    const auto ownerKey = reinterpret_cast<std::uintptr_t>(owner);
    FocusNode  node;
    node.owner   = ownerKey;
    node.id      = id;
    node.x       = x;
    node.y       = y;
    node.width   = width;
    node.height  = height;
    node.centerX = x + width * 0.5f;
    node.centerY = y + height * 0.5f;
    node.enabled = true;
    node.horizontalAdjustment = horizontalAdjustment;

    const std::size_t duplicate = FindByIdentity(ownerKey, id);
    if (duplicate != NoIndex)
    {
        m_nodes[duplicate] = node;
    }
    else
    {
        m_nodes.push_back(node);
    }
    return true;
}

bool FocusRegistry::Move(FocusDirection direction)
{
    if (m_collecting || m_nodes.empty())
        return false;

    std::size_t current = NoIndex;
    if (m_hasCurrent)
        current = FindByIdentity(m_currentOwner, m_currentId);
    if (current == NoIndex)
    {
        m_currentOwner = m_nodes.front().owner;
        m_currentId    = m_nodes.front().id;
        m_hasCurrent   = true;
        if (m_currentOwner != m_adjustmentOwner || m_currentId != m_adjustmentId)
        {
            ClearHorizontalAdjustment();
        }
        return true;
    }

    const FocusNode& source              = m_nodes[current];
    if (source.horizontalAdjustment && (direction == FocusDirection::Left || direction == FocusDirection::Right))
    {
        if (source.owner != m_adjustmentOwner || source.id != m_adjustmentId) m_adjustment = 0;
        m_adjustmentOwner = source.owner;
        m_adjustmentId = source.id;
        m_adjustment = (std::clamp)(m_adjustment + (direction == FocusDirection::Left ? -1 : 1), -24, 24);
        return false; // Focus did not move. The owning slider consumes the change.
    }
    std::size_t      best                = NoIndex;
    float            bestScore           = std::numeric_limits<float>::infinity();
    float            bestPrimaryDistance = std::numeric_limits<float>::infinity();

    for (std::size_t index = 0; index < m_nodes.size(); ++index)
    {
        if (index == current)
            continue;

        const FocusNode& candidate = m_nodes[index];
        const float      dx        = candidate.centerX - source.centerX;
        const float      dy        = candidate.centerY - source.centerY;

        const auto distance = ProjectDirection(direction, dx, dy);
        if (!distance.forward)
            continue;
        const float primary = distance.primary;
        const float perpendicular = distance.perpendicular;

        // Perpendicular displacement is weighted so a visually aligned
        // control wins over an equally distant diagonal control.
        const float score = primary * primary + 4.0f * perpendicular * perpendicular;
        if (score < bestScore || (score == bestScore && primary < bestPrimaryDistance))
        {
            best                = index;
            bestScore           = score;
            bestPrimaryDistance = primary;
        }
    }

    if (best == NoIndex)
        return false;

    m_currentOwner = m_nodes[best].owner;
    m_currentId    = m_nodes[best].id;
    m_hasCurrent   = true;
    if (m_currentOwner != m_adjustmentOwner || m_currentId != m_adjustmentId)
    {
        ClearHorizontalAdjustment();
    }
    return true;
}

bool FocusRegistry::SetCurrent(const void* owner, std::uint32_t id)
{
    if (owner == nullptr)
        return false;

    const auto ownerKey = reinterpret_cast<std::uintptr_t>(owner);
    if (FindByIdentity(ownerKey, id) == NoIndex)
        return false;

    m_currentOwner = ownerKey;
    m_currentId    = id;
    m_hasCurrent   = true;
    if (m_currentOwner != m_adjustmentOwner || m_currentId != m_adjustmentId)
    {
        ClearHorizontalAdjustment();
    }
    return true;
}

bool FocusRegistry::SelectNearest(float x, float y)
{
    if (m_collecting || m_nodes.empty() || !std::isfinite(x) || !std::isfinite(y))
    {
        return false;
    }

    const FocusNode& node = m_nodes[FindNearest(x, y)];
    m_currentOwner        = node.owner;
    m_currentId           = node.id;
    m_hasCurrent          = true;
    if (m_currentOwner != m_adjustmentOwner || m_currentId != m_adjustmentId)
    {
        ClearHorizontalAdjustment();
    }
    return true;
}

std::optional<FocusNode> FocusRegistry::Current() const
{
    if (!m_hasCurrent)
        return std::nullopt;

    const std::size_t current = FindByIdentity(m_currentOwner, m_currentId);
    if (current == NoIndex)
        return std::nullopt;
    return m_nodes[current];
}

int FocusRegistry::TakeHorizontalAdjustment(const void* owner, std::uint32_t slider)
{
    if (reinterpret_cast<std::uintptr_t>(owner) != m_adjustmentOwner || slider != m_adjustmentId) return 0;
    const int value = m_adjustment;
    m_adjustment = 0;
    return value;
}

void FocusRegistry::Clear()
{
    ClearHorizontalAdjustment();
    m_nodes.clear();
    m_currentOwner      = 0;
    m_currentId         = 0;
    m_hasCurrent        = false;
    m_hasPreviousCenter = false;
    m_collecting        = false;
}

void FocusRegistry::ClearHorizontalAdjustment()
{
    m_adjustmentOwner = 0;
    m_adjustmentId    = 0;
    m_adjustment      = 0;
}

bool FocusRegistry::SameIdentity(const FocusNode& node, std::uintptr_t owner, std::uint32_t id)
{
    return node.owner == owner && node.id == id;
}

std::size_t FocusRegistry::FindByIdentity(std::uintptr_t owner, std::uint32_t id) const
{
    const auto found = std::find_if(m_nodes.begin(), m_nodes.end(),
                                    [owner, id](const FocusNode& node) { return SameIdentity(node, owner, id); });
    return found == m_nodes.end() ? NoIndex : static_cast<std::size_t>(found - m_nodes.begin());
}

std::size_t FocusRegistry::FindNearest(float x, float y) const
{
    std::size_t best         = 0;
    float       bestDistance = std::numeric_limits<float>::infinity();
    for (std::size_t index = 0; index < m_nodes.size(); ++index)
    {
        const float dx       = m_nodes[index].centerX - x;
        const float dy       = m_nodes[index].centerY - y;
        const float distance = dx * dx + dy * dy;
        if (distance < bestDistance)
        {
            best         = index;
            bestDistance = distance;
        }
    }
    return best;
}

FocusNavigator& FocusNavigator::Instance()
{
    static FocusNavigator instance;
    return instance;
}
}
