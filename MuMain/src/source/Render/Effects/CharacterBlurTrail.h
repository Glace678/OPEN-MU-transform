// Responsibility: Fixed-capacity O(1) circular ring buffer and pure segment iterator
//   for character weapon blur trails (g_blurs).
// Entry points: CharacterBlurTrail<Capacity>::Push, DecayShift, TrimTail, ForEachSegment.
// Collaborators: ZzzEffectBlurSpark.cpp (CreateBlur, MoveBlurs, RenderBlurs),
//   test_blur_trail_contract.cpp.
// Invariants:
//   - Logical index 0 is always the newest endpoint pair; active range is [0, Count()).
//   - Count() never exceeds Capacity - 1 (29 for MAX_BLUR_TAILS = 30), matching legacy cap.
//   - DecayShift() duplicates logical 0 into the new head and decrements Count() in O(1),
//     skipping duplication when Count() reaches 0.
#pragma once

#include <algorithm>
#include <array>

namespace Render::Effects
{
constexpr int kCharacterBlurTailCapacity = 30;

struct BlurSegment
{
    const float* startP1    = nullptr;
    const float* startP2    = nullptr;
    const float* endP2      = nullptr;
    const float* endP1      = nullptr;
    float        startTexU  = 0.f;
    float        endTexU    = 0.f;
    float        startLight = 1.f;
    float        endLight   = 1.f;
};

template <int Capacity = kCharacterBlurTailCapacity>
class CharacterBlurTrail
{
    static_assert(Capacity >= 2, "CharacterBlurTrail capacity must be at least 2");

public:
    static constexpr int kCapacity    = Capacity;
    static constexpr int kMaxEntries  = Capacity - 1;

    void Reset()
    {
        head_   = 0;
        number_ = 0;
    }

    int Count() const { return number_; }
    int Head() const { return head_; }

    int PhysicalIndex(int logicalIndex) const
    {
        const int slot = head_ + logicalIndex;
        return slot < Capacity ? slot : slot - Capacity;
    }

    const float* P1(int logicalIndex) const { return p1_[PhysicalIndex(logicalIndex)].data(); }
    const float* P2(int logicalIndex) const { return p2_[PhysicalIndex(logicalIndex)].data(); }

    void Push(const float p1[3], const float p2[3])
    {
        head_ = (head_ == 0) ? (Capacity - 1) : (head_ - 1);
        CopyPoint(p1, p1_[head_]);
        CopyPoint(p2, p2_[head_]);
        number_ = std::min<int>(number_ + 1, kMaxEntries);
    }

    // Matches legacy MoveBlurs decay (ZzzEffectBlurSpark.cpp): decrements Count() and
    // duplicates logical 0 into the new head so the tail retracts toward the weapon tip.
    void DecayShift()
    {
        if (number_ <= 1)
        {
            number_ = 0;
            return;
        }
        const int previousHead = head_;
        head_                  = (head_ == 0) ? (Capacity - 1) : (head_ - 1);
        p1_[head_]             = p1_[previousHead];
        p2_[head_]             = p2_[previousHead];
        --number_;
    }

    // Post-expiry tail drain: drops the oldest logical sample without shifting head.
    void TrimTail()
    {
        if (number_ > 0)
        {
            --number_;
        }
    }

    template <class EmitSegment>
    void ForEachSegment(bool fadeBySegment, EmitSegment&& emitSegment) const
    {
        if (number_ < 2)
        {
            return;
        }

        const float countFloat = static_cast<float>(number_);
        for (int segmentIndex = 0; segmentIndex < number_ - 1; ++segmentIndex)
        {
            const int   startSlot  = PhysicalIndex(segmentIndex);
            const int   endSlot    = PhysicalIndex(segmentIndex + 1);
            const float startLight = fadeBySegment ? static_cast<float>(number_ - segmentIndex) / countFloat : 1.f;
            const float endLight =
                fadeBySegment ? static_cast<float>(number_ - (segmentIndex + 1)) / countFloat : 1.f;

            emitSegment(BlurSegment{
                p1_[startSlot].data(),
                p2_[startSlot].data(),
                p2_[endSlot].data(),
                p1_[endSlot].data(),
                static_cast<float>(segmentIndex) / countFloat,
                static_cast<float>(segmentIndex + 1) / countFloat,
                startLight,
                endLight,
            });
        }
    }

private:
    static void CopyPoint(const float source[3], std::array<float, 3>& destination)
    {
        destination[0] = source[0];
        destination[1] = source[1];
        destination[2] = source[2];
    }

    std::array<std::array<float, 3>, Capacity> p1_{};
    std::array<std::array<float, 3>, Capacity> p2_{};
    int                                        head_   = 0;
    int                                        number_ = 0;
};
}  // namespace Render::Effects
