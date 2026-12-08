#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Core::Input
{
enum class TouchPhase
{
    Down,
    Move,
    Up,
    Cancel,
};

struct TouchSample
{
    std::int64_t  fingerId{};
    TouchPhase    phase{TouchPhase::Move};
    float         x{};
    float         y{};
    std::uint64_t timestampMs{};
};

enum class MobileGestureActionType
{
    PointerMove,
    LeftButtonDown,
    LeftButtonUp,
    RightButtonDown,
    RightButtonUp,
    CancelLeftButton,
    CancelRightButton,
    PreviousSkill,
    NextSkill,
    ZoomIn,
    ZoomOut,
    OpenMap,
    OpenSettings,
};

struct MobileGestureAction
{
    MobileGestureActionType type{MobileGestureActionType::PointerMove};
    float                   x{};
    float                   y{};
};

class MobileGestureActions
{
public:
    using const_iterator = const MobileGestureAction*;

    void push_back(const MobileGestureAction& action)
    {
        if (m_size >= Capacity)
            return;
        m_actions[m_size++] = action;
    }
    bool                       empty() const { return m_size == 0; }
    std::size_t                size() const { return m_size; }
    const MobileGestureAction& front() const { return m_actions.front(); }
    const_iterator             begin() const { return m_actions.data(); }
    const_iterator             end() const { return m_actions.data() + m_size; }

private:
    static constexpr std::size_t              Capacity = 3;
    std::array<MobileGestureAction, Capacity> m_actions{};
    std::size_t                               m_size{};
};

class MobileGestureMapper
{
public:
    MobileGestureActions Handle(const TouchSample& sample);
    void                 SetLeftHanded(bool leftHanded) { m_leftHanded = leftHanded; }
    void                 SetViewportSize(unsigned width, unsigned height);
    void                 SetWorldGesturesEnabled(bool enabled);
    void                 CaptureNextContact();
    bool                 HasActiveContacts() const { return ActiveCount() != 0; }
    MobileGestureActions CancelAll();
    void                 Reset();

private:
    struct Finger;
    enum class Mode;
    enum class MultiAxis : std::uint8_t;

    Finger*              Find(std::int64_t fingerId);
    const Finger*        Find(std::int64_t fingerId) const;
    std::size_t          ActiveCount() const;
    void                 StartMultiGesture();
    void                 StartThreeFingerGesture();
    MobileGestureActions HandleDown(const TouchSample& sample);
    MobileGestureActions HandleMove(Finger& finger, std::uint64_t nowMs);
    MobileGestureActions HandleUp(Finger& finger, const TouchSample& sample);
    void                 AppendMultiGestureAction(MobileGestureActions& actions);
    void                 AppendThreeFingerAction(MobileGestureActions& actions);
    void                 ReleaseActiveButton(MobileGestureActions& actions, float x, float y);
    void                 CancelActiveButton(MobileGestureActions& actions, float x, float y);
    float                Travel(float dx, float dy) const;
    bool                 IsActionRegion(float x) const;

    static constexpr std::size_t MaxFingers = 10;
    Finger*                      FirstFree();

    struct Finger
    {
        bool          active{};
        std::int64_t  id{};
        float         startX{};
        float         startY{};
        float         x{};
        float         y{};
        std::uint64_t downAtMs{};
        bool          leftTapSlop{};
        bool          movedInBatch{};
    };

    enum class Mode
    {
        Idle,
        SingleLeft,
        PendingCast,
        Captured,
        Multi,
        Three,
        Suppressed,
    };

    enum class MultiAxis : std::uint8_t
    {
        None,
        Pinch,
        HorizontalPan,
        VerticalPan,
    };

    Finger        m_fingers[MaxFingers]{};
    Mode          m_mode{Mode::Idle};
    MultiAxis     m_multiAxis{MultiAxis::None};
    float         m_anchorX{};
    float         m_anchorY{};
    float         m_anchorDistance{};
    float         m_threeStartX{};
    float         m_threeStartY{};
    float         m_scaleX{1.f};
    float         m_scaleY{1.f};
    std::uint64_t m_multiMoveSince{};
    std::uint8_t  m_multiBatchMoves{};
    bool          m_multiMovePending{};
    std::uint64_t m_lastRightTapAtMs{};
    float         m_lastRightTapX{};
    float         m_lastRightTapY{};
    bool          m_leftHanded{};
    bool          m_worldGesturesEnabled{true};
    bool          m_sequenceAllowsWorld{};
    bool          m_captureNextContact{};
    bool          m_capturedSequence{};
};
}
