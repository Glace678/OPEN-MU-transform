#include "Core/Input/MobileGestureMapper.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace Core::Input
{
namespace
{
constexpr std::uint64_t TapDurationMs     = 300;
constexpr std::uint64_t DoubleTapWindowMs = 330;
constexpr float         TapTravel         = 0.04f;
constexpr float         DoubleTapDistance = 0.065f;
constexpr float         SwipeStep         = 0.075f;
constexpr float         PinchStep         = 0.055f;
constexpr float         ThreeFingerSwipe  = 0.12f;
constexpr float         PinchDominance    = 1.35f;
constexpr float         PanAxisDominance  = 1.25f;
constexpr float         AxisBreakoutRatio = 1.50f;

// Finger-motion events arrive one finger at a time, even for a simultaneous pan.
constexpr std::uint64_t PairWindowMs = 28;
}

MobileGestureMapper::Finger* MobileGestureMapper::Find(std::int64_t fingerId)
{
    for (auto& finger : m_fingers)
    {
        if (finger.active && finger.id == fingerId)
            return &finger;
    }
    return nullptr;
}

const MobileGestureMapper::Finger* MobileGestureMapper::Find(std::int64_t fingerId) const
{
    for (const auto& finger : m_fingers)
    {
        if (finger.active && finger.id == fingerId)
            return &finger;
    }
    return nullptr;
}

MobileGestureMapper::Finger* MobileGestureMapper::FirstFree()
{
    for (auto& finger : m_fingers)
    {
        if (!finger.active)
            return &finger;
    }
    return nullptr;
}

std::size_t MobileGestureMapper::ActiveCount() const
{
    return static_cast<std::size_t>(
        std::count_if(std::begin(m_fingers), std::end(m_fingers), [](const Finger& finger) { return finger.active; }));
}

void MobileGestureMapper::SetViewportSize(unsigned width, unsigned height)
{
    const unsigned shortEdge = (std::min)(width, height);
    if (shortEdge == 0)
        return;
    m_scaleX = static_cast<float>(width) / shortEdge;
    m_scaleY = static_cast<float>(height) / shortEdge;
}

float MobileGestureMapper::Travel(float dx, float dy) const
{
    return std::hypot(dx * m_scaleX, dy * m_scaleY);
}

bool MobileGestureMapper::IsActionRegion(float x) const
{
    return m_leftHanded ? x <= 0.55f : x >= 0.45f;
}

void MobileGestureMapper::SetWorldGesturesEnabled(bool enabled)
{
    if (m_worldGesturesEnabled != enabled)
        m_lastRightTapAtMs = 0;
    m_worldGesturesEnabled = enabled;
    // UI ownership is sticky until all contacts lift. A second world finger
    // must not promote a HUD/menu press into a cast or viewport gesture.
    if (!enabled)
        m_sequenceAllowsWorld = false;
}

void MobileGestureMapper::CaptureNextContact()
{
    if (ActiveCount() != 0)
        return;
    m_captureNextContact = true;
    m_lastRightTapAtMs   = 0;
}

void MobileGestureMapper::ReleaseActiveButton(MobileGestureActions& actions, float x, float y)
{
    if (m_mode == Mode::SingleLeft)
        actions.push_back({MobileGestureActionType::LeftButtonUp, x, y});
}

void MobileGestureMapper::CancelActiveButton(MobileGestureActions& actions, float x, float y)
{
    if (m_mode == Mode::SingleLeft)
        actions.push_back({MobileGestureActionType::CancelLeftButton, x, y});
}

void MobileGestureMapper::StartMultiGesture()
{
    const Finger* first  = nullptr;
    const Finger* second = nullptr;
    for (const auto& finger : m_fingers)
    {
        if (!finger.active)
            continue;
        if (first == nullptr)
            first = &finger;
        else
        {
            second = &finger;
            break;
        }
    }
    if (first == nullptr || second == nullptr)
        return;
    m_anchorX          = (first->x + second->x) * 0.5f;
    m_anchorY          = (first->y + second->y) * 0.5f;
    m_anchorDistance   = Travel(second->x - first->x, second->y - first->y);
    m_multiAxis        = MultiAxis::None;
    m_multiBatchMoves  = 0;
    m_multiMovePending = false;
    for (auto& f : m_fingers)
        f.movedInBatch = false;
    m_mode = Mode::Multi;
}

void MobileGestureMapper::StartThreeFingerGesture()
{
    float x     = 0.0f;
    float y     = 0.0f;
    int   count = 0;
    for (const auto& finger : m_fingers)
    {
        if (!finger.active)
            continue;
        x += finger.x;
        y += finger.y;
        ++count;
    }
    if (count == 0)
        return;
    m_threeStartX = x / static_cast<float>(count);
    m_threeStartY = y / static_cast<float>(count);
    m_mode        = Mode::Three;
}

MobileGestureActions MobileGestureMapper::Handle(const TouchSample& sample)
{
    if (sample.phase == TouchPhase::Down)
        return HandleDown(sample);

    MobileGestureActions actions;
    Finger* finger = Find(sample.fingerId);
    if (finger == nullptr)
        return actions;
    if (sample.phase == TouchPhase::Cancel)
    {
        CancelActiveButton(actions, finger->x, finger->y);
        finger->active = false;
        m_lastRightTapAtMs = 0;
        if (ActiveCount() == 0)
            Reset();
        else
        {
            m_mode = Mode::Suppressed;
            m_sequenceAllowsWorld = false;
        }
        return actions;
    }

    finger->x = std::clamp(sample.x, 0.0f, 1.0f);
    finger->y = std::clamp(sample.y, 0.0f, 1.0f);

    if (Travel(finger->x - finger->startX, finger->y - finger->startY) > TapTravel)
        finger->leftTapSlop = true;

    if (sample.phase == TouchPhase::Move)
        return HandleMove(*finger, sample.timestampMs);
    if (sample.phase == TouchPhase::Up)
        return HandleUp(*finger, sample);
    return actions;
}

MobileGestureActions MobileGestureMapper::HandleDown(const TouchSample& sample)
{
    MobileGestureActions actions;
    if (Find(sample.fingerId) != nullptr)
        return actions;
    Finger* finger = FirstFree();
    if (finger == nullptr)
        return actions;
    const float x = std::clamp(sample.x, 0.0f, 1.0f);
    const float y = std::clamp(sample.y, 0.0f, 1.0f);
    *finger = {true, sample.fingerId, x, y, x, y, sample.timestampMs};

    const std::size_t count = ActiveCount();
    if (count == 1)
    {
        actions.push_back({MobileGestureActionType::PointerMove, x, y});
        m_capturedSequence    = m_captureNextContact;
        m_captureNextContact  = false;
        m_sequenceAllowsWorld = m_worldGesturesEnabled && !m_capturedSequence;
        if (m_capturedSequence)
        {
            m_mode = Mode::Captured;
            return actions;
        }
        const bool closeInTime = m_lastRightTapAtMs > 0 && sample.timestampMs >= m_lastRightTapAtMs &&
                                 sample.timestampMs - m_lastRightTapAtMs <= DoubleTapWindowMs;
        const bool closeInSpace = Travel(x - m_lastRightTapX, y - m_lastRightTapY) <= DoubleTapDistance;
        m_lastRightTapAtMs = 0; // Only the immediately preceding contact can be the first tap.
        if (m_sequenceAllowsWorld && IsActionRegion(x) && closeInTime && closeInSpace)
            m_mode = Mode::PendingCast;
        else
        {
            m_mode = Mode::SingleLeft;
            actions.push_back({MobileGestureActionType::LeftButtonDown, x, y});
        }
    }
    else
    {
        const Mode previous = m_mode;
        CancelActiveButton(actions, x, y);
        m_lastRightTapAtMs = 0;
        if (count == 2 && m_sequenceAllowsWorld &&
            (previous == Mode::SingleLeft || previous == Mode::PendingCast))
            StartMultiGesture();
        else if (count == 3 && m_sequenceAllowsWorld && previous == Mode::Multi)
            StartThreeFingerGesture();
        else
            m_mode = Mode::Suppressed;
    }
    return actions;
}

MobileGestureActions MobileGestureMapper::HandleMove(Finger& finger, std::uint64_t nowMs)
{
    MobileGestureActions actions;
    if (m_mode == Mode::SingleLeft || m_mode == Mode::PendingCast || m_mode == Mode::Captured)
        actions.push_back({MobileGestureActionType::PointerMove, finger.x, finger.y});
    else if (m_mode == Mode::Multi && m_sequenceAllowsWorld)
    {
        finger.movedInBatch = true;
        if (m_multiBatchMoves < 255)
            ++m_multiBatchMoves;
        if (!m_multiMovePending)
        {
            m_multiMoveSince   = nowMs;
            m_multiMovePending = true;
        }
        // Do not mistake the first half of a two-finger pan for a pinch.
        // A real pinch with one stationary finger advances once sustained across samples.
        const bool bothMoved = std::all_of(std::begin(m_fingers), std::end(m_fingers),
            [](const Finger& f) { return !f.active || f.movedInBatch; });
        const bool singleFingerSustained =
            m_multiBatchMoves >= 2 && nowMs >= m_multiMoveSince && nowMs - m_multiMoveSince >= PairWindowMs;
        if (bothMoved || singleFingerSustained)
        {
            AppendMultiGestureAction(actions);
            for (auto& f : m_fingers)
                f.movedInBatch = false;
            m_multiBatchMoves  = 0;
            m_multiMovePending = false;
        }
    }
    return actions;
}

MobileGestureActions MobileGestureMapper::HandleUp(Finger& finger, const TouchSample& sample)
{
    MobileGestureActions actions;
    if (m_mode == Mode::Captured || m_mode == Mode::SingleLeft || m_mode == Mode::PendingCast)
        actions.push_back({MobileGestureActionType::PointerMove, finger.x, finger.y});

    if (m_mode == Mode::SingleLeft || m_mode == Mode::PendingCast)
    {
        const bool wasTap = !finger.leftTapSlop && sample.timestampMs >= finger.downAtMs &&
                            sample.timestampMs - finger.downAtMs <= TapDurationMs;
        const bool worldTap =
            m_sequenceAllowsWorld && wasTap && IsActionRegion(finger.startX) && IsActionRegion(finger.x);
        if (m_mode == Mode::SingleLeft)
        {
            ReleaseActiveButton(actions, finger.x, finger.y);
            if (worldTap)
            {
                m_lastRightTapAtMs = sample.timestampMs;
                m_lastRightTapX    = finger.x;
                m_lastRightTapY    = finger.y;
            }
        }
        else if (worldTap)
        {
            // Only a completed second tap casts. The touch input latch keeps this
            // press visible for one simulated frame even when both edges are polled together.
            actions.push_back({MobileGestureActionType::RightButtonDown, finger.x, finger.y});
            actions.push_back({MobileGestureActionType::RightButtonUp, finger.x, finger.y});
        }
    }
    else if (m_mode == Mode::Multi && m_sequenceAllowsWorld)
    {
        const bool bothMoved = std::all_of(std::begin(m_fingers), std::end(m_fingers),
            [](const Finger& f) { return !f.active || f.movedInBatch; });
        if (!m_multiMovePending || bothMoved || m_multiAxis != MultiAxis::None)
            AppendMultiGestureAction(actions);
    }
    else if (m_mode == Mode::Three && m_sequenceAllowsWorld)
        AppendThreeFingerAction(actions); // compare centroids only while the same three contacts exist

    finger.active = false;
    if (ActiveCount() == 0)
    {
        m_mode             = Mode::Idle;
        m_multiAxis        = MultiAxis::None;
        m_capturedSequence = false;
    }
    else
        m_mode = Mode::Suppressed;
    return actions;
}

void MobileGestureMapper::AppendMultiGestureAction(MobileGestureActions& actions)
{
    const Finger* first  = nullptr;
    const Finger* second = nullptr;
    for (const auto& active : m_fingers)
    {
        if (!active.active)
            continue;
        if (first == nullptr)
            first = &active;
        else
        {
            second = &active;
            break;
        }
    }
    if (first == nullptr || second == nullptr)
        return;

    const float centerX  = (first->x + second->x) * 0.5f;
    const float centerY  = (first->y + second->y) * 0.5f;
    const float distance = Travel(second->x - first->x, second->y - first->y);
    const float pinch    = distance - m_anchorDistance;
    const float dx       = (centerX - m_anchorX) * m_scaleX;
    const float dy       = (centerY - m_anchorY) * m_scaleY;
    const float absPinch = std::abs(pinch);
    const float absDx    = std::abs(dx);
    const float absDy    = std::abs(dy);
    const float pan      = std::hypot(dx, dy);

    const bool pinchDominates =
        m_multiAxis == MultiAxis::Pinch ? pan <= absPinch * AxisBreakoutRatio : absPinch >= pan * PinchDominance;
    const bool canPinch = absPinch >= PinchStep && pinchDominates &&
                          (m_multiAxis == MultiAxis::None || m_multiAxis == MultiAxis::Pinch ||
                           absPinch > (std::max)(absDx, absDy) * AxisBreakoutRatio);
    const bool horizontalDominates = m_multiAxis == MultiAxis::HorizontalPan
                                         ? absDy <= absDx * AxisBreakoutRatio
                                         : (absDx >= absDy * PanAxisDominance && absDx > absPinch);
    const bool canHorizontal = absDx >= SwipeStep && horizontalDominates &&
                               (m_multiAxis != MultiAxis::VerticalPan || absDx > absDy * AxisBreakoutRatio) &&
                               (m_multiAxis != MultiAxis::Pinch || absDx > absPinch * AxisBreakoutRatio);
    const bool verticalDominates = m_multiAxis == MultiAxis::VerticalPan ? absDx <= absDy * AxisBreakoutRatio
                                                                         : absDy >= absDx * PanAxisDominance;
    const bool canVertical = absDy >= SwipeStep && verticalDominates &&
                             (m_multiAxis != MultiAxis::HorizontalPan || absDy > absDx * AxisBreakoutRatio) &&
                             (m_multiAxis != MultiAxis::Pinch || absDy > absPinch * AxisBreakoutRatio);

    if (canPinch)
    {
        m_multiAxis = MultiAxis::Pinch;
        actions.push_back(
            {pinch > 0 ? MobileGestureActionType::ZoomIn : MobileGestureActionType::ZoomOut, centerX, centerY});
        m_anchorDistance = distance;
        m_anchorX        = centerX;
        m_anchorY        = centerY;
    }
    else if (canHorizontal)
    {
        m_multiAxis = MultiAxis::HorizontalPan;
        actions.push_back(
            {dx > 0 ? MobileGestureActionType::NextSkill : MobileGestureActionType::PreviousSkill, centerX, centerY});
        m_anchorX        = centerX;
        m_anchorY        = centerY;
        m_anchorDistance = distance;
    }
    else if (canVertical)
    {
        m_multiAxis = MultiAxis::VerticalPan;
        actions.push_back(
            {dy < 0 ? MobileGestureActionType::ZoomIn : MobileGestureActionType::ZoomOut, centerX, centerY});
        m_anchorX        = centerX;
        m_anchorY        = centerY;
        m_anchorDistance = distance;
    }
}

void MobileGestureMapper::AppendThreeFingerAction(MobileGestureActions& actions)
{
    float x     = 0.0f;
    float y     = 0.0f;
    int   count = 0;
    for (const auto& active : m_fingers)
    {
        if (!active.active)
            continue;
        x += active.x;
        y += active.y;
        ++count;
    }
    if (count == 0)
        return;

    const float centerX = x / static_cast<float>(count);
    const float centerY = y / static_cast<float>(count);
    const float dy      = (centerY - m_threeStartY) * m_scaleY;
    const float dx      = (centerX - m_threeStartX) * m_scaleX;
    if (std::abs(dy) < ThreeFingerSwipe || std::abs(dy) <= std::abs(dx))
        return;

    actions.push_back(
        {dy < 0 ? MobileGestureActionType::OpenMap : MobileGestureActionType::OpenSettings, centerX, centerY});
}

MobileGestureActions MobileGestureMapper::CancelAll()
{
    MobileGestureActions actions;
    for (const auto& f : m_fingers)
        if (f.active)
        {
            CancelActiveButton(actions, f.x, f.y);
            break;
        }
    Reset();
    return actions;
}

void MobileGestureMapper::Reset()
{
    for (auto& finger : m_fingers)
        finger = {};
    m_mode                = Mode::Idle;
    m_multiAxis           = MultiAxis::None;
    m_anchorX             = m_anchorY = m_anchorDistance = 0.0f;
    m_threeStartX         = m_threeStartY = 0.0f;
    m_multiBatchMoves     = 0;
    m_multiMovePending    = false;
    m_sequenceAllowsWorld = false;
    m_captureNextContact  = false;
    m_capturedSequence    = false;
    m_lastRightTapAtMs    = 0;
}
}
