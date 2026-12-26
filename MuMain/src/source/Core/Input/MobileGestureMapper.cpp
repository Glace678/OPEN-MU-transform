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

// Uncertain mixtures produce no event. Switching an established gesture needs stronger evidence.
constexpr float InitialSpanToCenter = 1.5f;
constexpr float SwitchToPinchRatio = 2.25f;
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
    {
        m_sequenceAllowsWorld = false;
        m_cancelCast = m_castHeld;
    }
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
    m_anchorX        = (first->x + second->x) * 0.5f;
    m_anchorY        = (first->y + second->y) * 0.5f;
    m_anchorDistance = Travel(second->x - first->x, second->y - first->y);
    m_motion = Motion::Undecided;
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
    m_threeStartX     = x / static_cast<float>(count);
    m_threeStartY     = y / static_cast<float>(count);
    m_mode            = Mode::Three;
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
        if (m_castHeld)
        {
            actions.push_back({MobileGestureActionType::CancelRightButton, m_castX, m_castY});
            m_castHeld   = false;
            m_cancelCast = false;
        }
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
        return HandleMove(*finger);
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
        m_capturedSequence     = m_captureNextContact;
        m_captureNextContact   = false;
        m_sequenceAllowsWorld  = m_worldGesturesEnabled && !m_capturedSequence;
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

MobileGestureActions MobileGestureMapper::HandleMove(Finger& finger)
{
    MobileGestureActions actions;
    if (m_mode == Mode::SingleLeft || m_mode == Mode::PendingCast || m_mode == Mode::Captured)
        actions.push_back({MobileGestureActionType::PointerMove, finger.x, finger.y});
    else if (m_mode == Mode::Multi && m_sequenceAllowsWorld)
    {
        const bool repeated = finger.movedInBatch;
        finger.movedInBatch = true;
        const bool paired = std::all_of(std::begin(m_fingers), std::end(m_fingers),
            [](const Finger& f) { return !f.active || f.movedInBatch; });
        // SDL can sample contacts far apart in time. One half-sample cannot classify a pan.
        // A second sample from the moving finger still allows a stationary-pivot pinch.
        if (paired || repeated)
        {
            AppendMultiGestureAction(actions);
            for (auto& f : m_fingers)
                f.movedInBatch = false;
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
        const bool worldTap = m_sequenceAllowsWorld && wasTap && IsActionRegion(finger.startX) && IsActionRegion(finger.x);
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
        else if (worldTap && !m_castHeld)
        {
            m_castHeld = true;
            m_cancelCast = false;
            m_castX = finger.x;
            m_castY = finger.y;
            actions.push_back({MobileGestureActionType::RightButtonDown, m_castX, m_castY});
        }
    }
    else if (m_mode == Mode::Multi && m_sequenceAllowsWorld)
        AppendMultiGestureAction(actions); // include the final (possibly coalesced) position
    else if (m_mode == Mode::Three && m_sequenceAllowsWorld)
        AppendThreeFingerAction(actions); // compare centroids only while the same three contacts exist

    finger.active = false;
    if (ActiveCount() == 0)
    {
        m_mode             = Mode::Idle;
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

    const float center = std::hypot(dx, dy), span = std::abs(pinch);
    const float pinchRatio = m_motion == Motion::Pan ? SwitchToPinchRatio :
                             m_motion == Motion::Pinch ? 1.f : InitialSpanToCenter;
    const float panRatio = m_motion == Motion::Pinch ? 1.5f : m_motion == Motion::Pan ? .65f : 1.f;
    if (span >= PinchStep && span >= center * pinchRatio)
    {
        m_motion = Motion::Pinch;
        actions.push_back(
            {pinch > 0 ? MobileGestureActionType::ZoomIn : MobileGestureActionType::ZoomOut, centerX, centerY});
        m_anchorDistance = distance;
        m_anchorX        = centerX;
        m_anchorY        = centerY;
    }
    else if (center < span * panRatio)
        return;
    else if (std::abs(dx) >= SwipeStep && std::abs(dx) > std::abs(dy))
    {
        m_motion = Motion::Pan;
        actions.push_back(
            {dx > 0 ? MobileGestureActionType::NextSkill : MobileGestureActionType::PreviousSkill, centerX, centerY});
        m_anchorX = centerX;
        m_anchorY = centerY;
        m_anchorDistance = distance;
    }
    else if (std::abs(dy) >= SwipeStep)
    {
        m_motion = Motion::Pan;
        actions.push_back(
            {dy < 0 ? MobileGestureActionType::ZoomIn : MobileGestureActionType::ZoomOut, centerX, centerY});
        m_anchorX = centerX;
        m_anchorY = centerY;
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

MobileGestureActions MobileGestureMapper::FinishInputFrame()
{
    MobileGestureActions actions;
    if (m_castHeld)
        actions.push_back({m_cancelCast ? MobileGestureActionType::CancelRightButton :
                                         MobileGestureActionType::RightButtonUp, m_castX, m_castY});
    m_castHeld = false;
    m_cancelCast = false;
    return actions;
}

MobileGestureActions MobileGestureMapper::CancelAll()
{
    m_cancelCast = m_castHeld;
    auto actions = FinishInputFrame();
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
    m_mode    = Mode::Idle;
    m_anchorX = m_anchorY = m_anchorDistance = 0.0f;
    m_threeStartX = m_threeStartY = 0.0f;
    m_motion = Motion::Undecided;
    m_castHeld = m_cancelCast = false;
    m_sequenceAllowsWorld         = false;
    m_captureNextContact          = false;
    m_capturedSequence            = false;
    m_lastRightTapAtMs            = 0;
}
}
