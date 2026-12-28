// 职责：回归验证复用特效槽位字段重置与 OwnerLease 同步解绑。
// 入口：独立 C++20 回归测试 main。
// 上游：EffectSlotReset.h 与 OwnerLease.h。
// 下游：特效槽位复用的零值契约与所有者租约校验。
// 不变量：槽位复用前八项遗留字段必须清零，解绑所有者必须同步租约。
#include "Render/Effects/EffectSlotReset.h"
#include "Render/Effects/OwnerLease.h"
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

using Render::Effects::AttachmentKind;
using Render::Effects::OwnerLease;
using Render::Effects::OwnerStamp;
using Render::Effects::ResetReusedModelFields;

namespace
{
struct MockInterpolateContainer
{
    std::vector<int> m_vecInterpolatesAngle;
    std::vector<int> m_vecInterpolatesPos;
    std::vector<int> m_vecInterpolatesScale;
    std::vector<int> m_vecInterpolatesAlpha;

    void ClearContainer()
    {
        m_vecInterpolatesPos.clear();
        m_vecInterpolatesAngle.clear();
        m_vecInterpolatesScale.clear();
        m_vecInterpolatesAlpha.clear();
    }
};

struct MockEffectObject
{
    float                    HeadAngle[3]{12.f, -34.f, 56.f};
    unsigned short           PriorAction{9};
    bool                     ChromeEnable{true};
    bool                     ContrastEnable{true};
    float                    AlphaTarget{0.75f};
    float                    Timer{4.5f};
    std::uint8_t             ExtState{7};
    MockInterpolateContainer m_Interpolates{};
};

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void TestResetReusedModelFields()
{
    MockEffectObject slot{};
    slot.m_Interpolates.m_vecInterpolatesPos.push_back(1);
    slot.m_Interpolates.m_vecInterpolatesAngle.push_back(2);
    slot.m_Interpolates.m_vecInterpolatesScale.push_back(3);
    slot.m_Interpolates.m_vecInterpolatesAlpha.push_back(4);

    ResetReusedModelFields(slot);

    Check(slot.HeadAngle[0] == 0.f && slot.HeadAngle[1] == 0.f && slot.HeadAngle[2] == 0.f,
          "HeadAngle must be reset to zero");
    Check(slot.PriorAction == 0, "PriorAction must be reset to zero");
    Check(!slot.ChromeEnable, "ChromeEnable must be reset to false");
    Check(!slot.ContrastEnable, "ContrastEnable must be reset to false");
    Check(slot.AlphaTarget == 0.f, "AlphaTarget must be reset to zero");
    Check(slot.Timer == 0.f, "Timer must be reset to zero");
    Check(slot.ExtState == 0, "ExtState must be reset to zero");
    Check(slot.m_Interpolates.m_vecInterpolatesPos.empty(), "m_vecInterpolatesPos must be emptied");
    Check(slot.m_Interpolates.m_vecInterpolatesAngle.empty(), "m_vecInterpolatesAngle must be emptied");
    Check(slot.m_Interpolates.m_vecInterpolatesScale.empty(), "m_vecInterpolatesScale must be emptied");
    Check(slot.m_Interpolates.m_vecInterpolatesAlpha.empty(), "m_vecInterpolatesAlpha must be emptied");
}

void TestOwnerLeaseClearSync()
{
    int                   ownerStorage{};
    OBJECT*               owner = reinterpret_cast<OBJECT*>(&ownerStorage);
    constexpr std::uint64_t mapEpoch{1};
    const OwnerStamp      liveStamp{&ownerStorage, 42, AttachmentKind::Character, true};
    const OwnerStamp      nullStamp{nullptr, 0, AttachmentKind::None, false};

    OwnerLease lease{owner, mapEpoch, liveStamp};
    Check(lease.Accepts(owner, mapEpoch, liveStamp), "Initial lease must accept live owner");

    // Raw owner clearing (o->Owner = nullptr without SyncIdentity) leaves tracked stale.
    Check(!lease.Accepts(nullptr, mapEpoch, nullStamp),
          "Raw owner clearing without syncing must fail Accepts");

    // Syncing to nullptr (as BindEffectOwner(o, nullptr) does) accepts nullptr immediately.
    Check(lease.SyncIdentity(nullptr, mapEpoch, nullStamp),
          "SyncIdentity to nullptr must succeed");
    Check(lease.Accepts(nullptr, mapEpoch, nullStamp),
          "Accepts must pass immediately after syncing owner to nullptr");
}
}

int main()
{
    TestResetReusedModelFields();
    TestOwnerLeaseClearSync();
    std::cout << "effect_slot_reuse_reset=ok owner_lease_clear_sync=ok\n";
}
