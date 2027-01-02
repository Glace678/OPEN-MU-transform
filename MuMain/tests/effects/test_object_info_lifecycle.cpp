// 职责：验证 CInterpolateContainer 边界插值与 OBJECT 对象池重置契约。
// 入口：独立 C++20 可执行程序 main，在 Linux 下启用 ASan/UBSan。
// 协作者：Engine/Object/w_ObjectInfo.h 与 w_ObjectInfo.cpp。
// 不变量：1.0f 命中末段；零跨度不除零且不产生 NaN；OBJECT 重置清理全部遗留状态。
#include "stdafx.h"
#include "Engine/Object/w_ObjectInfo.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>

extern "C" void VectorInterpolation_F(vec3_t& v_out, const vec3_t& v_1, const vec3_t& v_2, const float fArea,
                                      const float fCurrent)
{
    const float fWeight = fCurrent / fArea;
    LInterpolationF(v_out[0], v_1[0], v_2[0], fWeight);
    LInterpolationF(v_out[1], v_1[1], v_2[1], fWeight);
    LInterpolationF(v_out[2], v_1[2], v_2[2], fWeight);
}

Buff::Buff() = default;

Buff::~Buff()
{
    ClearBuff();
}

void Buff::ClearBuff()
{
    m_Buff.clear();
}

namespace
{
void Require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

bool Near(float actual, float expected, float eps = 1e-5f)
{
    return std::isfinite(actual) && std::fabs(actual - expected) <= eps;
}

bool NearVec3(const vec3_t& actual, float x, float y, float z)
{
    return Near(actual[0], x) && Near(actual[1], y) && Near(actual[2], z);
}

void TestDefaultFactorZeroInit()
{
    alignas(CInterpolateContainer::INTERPOLATE_FACTOR_F)
        std::array<std::uint8_t, sizeof(CInterpolateContainer::INTERPOLATE_FACTOR_F)> storage;
    storage.fill(0xAA);

    auto* factor = new (storage.data()) CInterpolateContainer::INTERPOLATE_FACTOR_F();
    Require(factor->fRateStart == 0.0f, "INTERPOLATE_FACTOR_F::fRateStart must default to 0.0f");
    Require(factor->fRateEnd == 0.0f, "INTERPOLATE_FACTOR_F::fRateEnd must default to 0.0f");
    Require(factor->fStart == 0.0f, "INTERPOLATE_FACTOR_F::fStart must default to 0.0f");
    Require(factor->fEnd == 0.0f, "INTERPOLATE_FACTOR_F::fEnd must default to 0.0f");
    factor->~INTERPOLATE_FACTOR_F();
}

void TestEmptyContainerNoOp()
{
    CInterpolateContainer container;
    vec3_t                vecOut   = {-999.0f, -888.0f, -777.0f};
    float                 floatOut = -999.0f;

    container.GetPosCurrent(vecOut, 0.5f);
    container.GetScaleCurrent(floatOut, 0.5f);

    Require(NearVec3(vecOut, -999.0f, -888.0f, -777.0f), "empty vec3 container must leave output untouched");
    Require(Near(floatOut, -999.0f), "empty float container must leave output untouched");
}

void TestSingleSegmentAndBoundaries()
{
    CInterpolateContainer container;
    vec3_t                startVec = {0.0f, 10.0f, 20.0f};
    vec3_t                endVec   = {100.0f, 110.0f, 120.0f};
    container.m_vecInterpolatesPos.emplace_back(0.0f, 1.0f, startVec, endVec);
    container.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.0f, 1.0f, 0.0f);

    vec3_t vecOut   = {-999.0f, -999.0f, -999.0f};
    float  floatOut = -999.0f;

    container.GetPosCurrent(vecOut, 0.0f);
    container.GetAlphaCurrent(floatOut, 0.0f);
    Require(NearVec3(vecOut, 0.0f, 10.0f, 20.0f), "rate 0.0f vec3 mismatch");
    Require(Near(floatOut, 1.0f), "rate 0.0f float mismatch");

    container.GetPosCurrent(vecOut, 0.5f);
    container.GetAlphaCurrent(floatOut, 0.5f);
    Require(NearVec3(vecOut, 50.0f, 60.0f, 70.0f), "rate 0.5f vec3 mismatch");
    Require(Near(floatOut, 0.5f), "rate 0.5f float mismatch");

    vecOut[0] = -999.0f;
    floatOut  = -999.0f;
    container.GetPosCurrent(vecOut, 1.0f);
    container.GetAlphaCurrent(floatOut, 1.0f);
    Require(NearVec3(vecOut, 100.0f, 110.0f, 120.0f), "rate 1.0f must evaluate end vec3");
    Require(Near(floatOut, 0.0f), "rate 1.0f must evaluate end float");

    vecOut[0] = -555.0f;
    floatOut  = -555.0f;
    container.GetPosCurrent(vecOut, -0.1f);
    container.GetAlphaCurrent(floatOut, 1.1f);
    Require(Near(vecOut[0], -555.0f), "out-of-range vec3 must leave output untouched");
    Require(Near(floatOut, -555.0f), "out-of-range float must leave output untouched");

    container.GetPosCurrent(vecOut, std::numeric_limits<float>::quiet_NaN());
    container.GetAlphaCurrent(floatOut, std::numeric_limits<float>::quiet_NaN());
    Require(Near(vecOut[0], -555.0f), "NaN rate vec3 must leave output untouched");
    Require(Near(floatOut, -555.0f), "NaN rate float must leave output untouched");
}

void TestAdjacentSegmentsPreserveInteriorHalfOpen()
{
    CInterpolateContainer container;
    vec3_t                a0 = {0.0f, 0.0f, 0.0f};
    vec3_t                a1 = {10.0f, 10.0f, 10.0f};
    vec3_t                b0 = {50.0f, 50.0f, 50.0f};
    vec3_t                b1 = {100.0f, 100.0f, 100.0f};
    container.m_vecInterpolatesAngle.emplace_back(0.0f, 0.5f, a0, a1);
    container.m_vecInterpolatesAngle.emplace_back(0.5f, 1.0f, b0, b1);

    container.m_vecInterpolatesScale.emplace_back(0.0f, 0.5f, 1.0f, 2.0f);
    container.m_vecInterpolatesScale.emplace_back(0.5f, 1.0f, 10.0f, 20.0f);

    vec3_t vecOut   = {-1.0f, -1.0f, -1.0f};
    float  floatOut = -1.0f;

    container.GetAngleCurrent(vecOut, 0.5f);
    container.GetScaleCurrent(floatOut, 0.5f);
    Require(NearVec3(vecOut, 50.0f, 50.0f, 50.0f), "interior boundary 0.5f must match second vec3 segment");
    Require(Near(floatOut, 10.0f), "interior boundary 0.5f must match second float segment");

    container.GetAngleCurrent(vecOut, 1.0f);
    container.GetScaleCurrent(floatOut, 1.0f);
    Require(NearVec3(vecOut, 100.0f, 100.0f, 100.0f), "final boundary 1.0f must match last vec3 segment");
    Require(Near(floatOut, 20.0f), "final boundary 1.0f must match last float segment");
}

void TestZeroSpanGuards()
{
    CInterpolateContainer singleZero;
    vec3_t                vStart = {1.0f, 2.0f, 3.0f};
    vec3_t                vEnd   = {7.0f, 8.0f, 9.0f};
    singleZero.m_vecInterpolatesPos.emplace_back(0.5f, 0.5f, vStart, vEnd);
    singleZero.m_vecInterpolatesAlpha.emplace_back(0.5f, 0.5f, 0.25f, 0.75f);

    vec3_t vecOut   = {-1.0f, -1.0f, -1.0f};
    float  floatOut = -1.0f;
    singleZero.GetPosCurrent(vecOut, 0.5f);
    singleZero.GetAlphaCurrent(floatOut, 0.5f);
    Require(NearVec3(vecOut, 7.0f, 8.0f, 9.0f), "single zero-span vec3 must return v3End");
    Require(Near(floatOut, 0.75f), "single zero-span float must return fEnd");

    CInterpolateContainer leadingZero;
    vec3_t                vNextEnd = {30.0f, 40.0f, 50.0f};
    leadingZero.m_vecInterpolatesPos.emplace_back(0.0f, 0.0f, vStart, vEnd);
    leadingZero.m_vecInterpolatesPos.emplace_back(0.0f, 1.0f, vEnd, vNextEnd);
    leadingZero.m_vecInterpolatesScale.emplace_back(0.0f, 0.0f, 1.0f, 2.0f);
    leadingZero.m_vecInterpolatesScale.emplace_back(0.0f, 1.0f, 2.0f, 4.0f);

    leadingZero.GetPosCurrent(vecOut, 0.0f);
    leadingZero.GetScaleCurrent(floatOut, 0.0f);
    Require(NearVec3(vecOut, 7.0f, 8.0f, 9.0f), "leading zero-span should fall through to [0.0, 1.0]");
    Require(Near(floatOut, 2.0f), "leading zero-span float should fall through to [0.0, 1.0]");

    CInterpolateContainer trailingZero;
    trailingZero.m_vecInterpolatesPos.emplace_back(0.0f, 1.0f, vStart, vEnd);
    trailingZero.m_vecInterpolatesPos.emplace_back(1.0f, 1.0f, vEnd, vNextEnd);
    trailingZero.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.0f, 0.25f, 0.75f);
    trailingZero.m_vecInterpolatesAlpha.emplace_back(1.0f, 1.0f, 0.75f, 1.0f);

    trailingZero.GetPosCurrent(vecOut, 1.0f);
    trailingZero.GetAlphaCurrent(floatOut, 1.0f);
    Require(NearVec3(vecOut, 30.0f, 40.0f, 50.0f), "trailing zero-span vec3 at 1.0f must return v3End");
    Require(Near(floatOut, 1.0f), "trailing zero-span float at 1.0f must return fEnd");
}

void DirtyObjectState(OBJECT& obj)
{
    vec3_t a = {1.0f, 2.0f, 3.0f};
    vec3_t b = {4.0f, 5.0f, 6.0f};
    obj.LastHorseWaveEffect = 4242.5f;
    obj.m_BuffMap.m_Buff[eBuffTestA] = 1;
    obj.m_BuffMap.m_Buff[eBuffTestB] = 2;
    obj.m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.0f, 1.0f, a, b);
    obj.m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, 1.0f, a, b);
    obj.m_Interpolates.m_vecInterpolatesScale.emplace_back(0.0f, 1.0f, 1.0f, 2.0f);
    obj.m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.0f, 1.0f, 0.0f);
}

void RequireCleanContainers(const OBJECT& obj, const char* phase)
{
    Require(obj.m_BuffMap.m_Buff.empty(), phase);
    Require(obj.m_Interpolates.m_vecInterpolatesAngle.empty(), phase);
    Require(obj.m_Interpolates.m_vecInterpolatesPos.empty(), phase);
    Require(obj.m_Interpolates.m_vecInterpolatesScale.empty(), phase);
    Require(obj.m_Interpolates.m_vecInterpolatesAlpha.empty(), phase);
}

void TestPooledObjectResetAndDestroy()
{
    OBJECT obj;
    Require(obj.LastHorseWaveEffect == 0.0f, "constructed OBJECT must zero LastHorseWaveEffect");
    RequireCleanContainers(obj, "constructed OBJECT must start with empty containers");

    DirtyObjectState(obj);
    obj.Destroy();
    RequireCleanContainers(obj, "OBJECT::Destroy must clear buff map and interpolates");

    DirtyObjectState(obj);
    obj.Initialize();
    Require(obj.LastHorseWaveEffect == 0.0f, "OBJECT::Initialize must reset LastHorseWaveEffect");
    RequireCleanContainers(obj, "OBJECT::Initialize must clear buff map and interpolates");

    obj.Destroy();
    obj.Initialize();
    obj.Destroy();
    Require(obj.LastHorseWaveEffect == 0.0f, "repeated Destroy/Initialize must keep LastHorseWaveEffect zero");
    RequireCleanContainers(obj, "repeated Destroy/Initialize must be idempotent");
}
}  // namespace

int main()
{
    TestDefaultFactorZeroInit();
    TestEmptyContainerNoOp();
    TestSingleSegmentAndBoundaries();
    TestAdjacentSegmentsPreserveInteriorHalfOpen();
    TestZeroSpanGuards();
    TestPooledObjectResetAndDestroy();
    std::cout << "test_object_info_lifecycle: PASS\n";
    return 0;
}
