// 职责：验证 CNewUIManager 缓存派发顺序、零稳态堆分配与中途修改/重入安全性。
// 入口：MuMain/tests/ui/NewUIManagerDispatchTests.cpp（通过 mu_add_test 注册）。
// 协作者：SEASON3B::CNewUIManager（直接编译真实实现）与 newui_manager_stubs 最小替身。
// 不变量：82 窗口四遍派发顺序与按深度/按键序排序一致；稳态每帧零堆分配；中途移除或重入不产生悬空访问。

#include "stdafx.h"
#include <doctest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <vector>

#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/NewUIManager.h"

HWND g_hWnd = nullptr;

namespace
{
std::atomic<bool>          g_trackAllocs{false};
std::atomic<std::uint64_t> g_allocCount{0};

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void FreeTrackedMemory(void* ptr) noexcept
{
    std::free(ptr);
}
}  // namespace

void* operator new(std::size_t size)
{
    if (g_trackAllocs.load(std::memory_order_relaxed))
    {
        g_allocCount.fetch_add(1, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (ptr == nullptr)
    {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept
{
    FreeTrackedMemory(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    FreeTrackedMemory(ptr);
}

namespace
{
using SEASON3B::CNewUIManager;
using SEASON3B::CNewUIObj;

struct DispatchRecord
{
    int passKind;
    int windowId;
};

constexpr int kPassMouse  = 1;
constexpr int kPassKey    = 2;
constexpr int kPassUpdate = 3;
constexpr int kPassRender = 4;

class TestWindow final : public CNewUIObj
{
public:
    TestWindow(int id, float layerDepth, float keyOrder, std::vector<DispatchRecord>* log)
        : m_id(id), m_layerDepth(layerDepth), m_keyOrder(keyOrder), m_log(log)
    {
    }

    int  Id() const { return m_id; }
    void SetDynamicLayerDepth(float depth) { m_layerDepth = depth; }
    void SetDynamicKeyOrder(float order) { m_keyOrder = order; }

    std::function<bool(TestWindow&)> onMouse;
    std::function<bool(TestWindow&)> onKey;
    std::function<bool(TestWindow&)> onUpdate;
    std::function<bool(TestWindow&)> onRender;

    bool UpdateMouseEvent() override
    {
        if (m_log != nullptr)
        {
            m_log->push_back({kPassMouse, m_id});
        }
        return onMouse ? onMouse(*this) : true;
    }

    bool UpdateKeyEvent() override
    {
        if (m_log != nullptr)
        {
            m_log->push_back({kPassKey, m_id});
        }
        return onKey ? onKey(*this) : true;
    }

    bool Update() override
    {
        if (m_log != nullptr)
        {
            m_log->push_back({kPassUpdate, m_id});
        }
        return onUpdate ? onUpdate(*this) : true;
    }

    bool Render() override
    {
        if (m_log != nullptr)
        {
            m_log->push_back({kPassRender, m_id});
        }
        return onRender ? onRender(*this) : true;
    }

    float GetLayerDepth() override { return m_layerDepth; }
    float GetKeyEventOrder() override { return m_keyOrder; }

private:
    int                          m_id;
    float                        m_layerDepth;
    float                        m_keyOrder;
    std::vector<DispatchRecord>* m_log;
};

struct PortableFocusScope
{
    CUITextInputBox focusTarget;
    HWND            focusHandle;

    PortableFocusScope() : focusHandle(reinterpret_cast<HWND>(&focusTarget))
    {
        CUITextInputBox::s_focusedPortable = &focusTarget;
    }

    ~PortableFocusScope() { CUITextInputBox::s_focusedPortable = nullptr; }
};

struct AllocTrackerScope
{
    AllocTrackerScope()
    {
        g_allocCount.store(0, std::memory_order_relaxed);
        g_trackAllocs.store(true, std::memory_order_relaxed);
    }

    ~AllocTrackerScope() { g_trackAllocs.store(false, std::memory_order_relaxed); }

    std::uint64_t Count() const { return g_allocCount.load(std::memory_order_relaxed); }
};
}  // namespace

TEST_CASE("CNewUIManager preserves exact dispatch order across 82 windows and allocates zero in steady state")
{
    constexpr int      kWindowCount = 82;
    PortableFocusScope focusScope;
    CNewUIManager      manager;

    std::vector<DispatchRecord>              log;
    log.reserve(kWindowCount * 4);
    std::vector<std::unique_ptr<TestWindow>> windows;
    windows.reserve(kWindowCount);

    for (int i = 0; i < kWindowCount; ++i)
    {
        const float layerDepth = static_cast<float>((i * 37) % kWindowCount) + 0.5f;
        const float keyOrder   = static_cast<float>((i * 53) % kWindowCount) + 0.25f;
        auto        window     = std::make_unique<TestWindow>(i, layerDepth, keyOrder, &log);
        window->SetRelatedWnd(focusScope.focusHandle);
        manager.AddUIObj(static_cast<DWORD>(i + 1), window.get());
        windows.push_back(std::move(window));
    }

    // Warm up the cached orders and reusable snapshot buffer.
    REQUIRE(manager.UpdateMouseEvent());
    REQUIRE(manager.UpdateKeyEvent());
    REQUIRE(manager.Update());
    REQUIRE(manager.Render());

    // Measure steady-state dispatch allocations and record one full frame.
    log.clear();
    std::uint64_t steadyStateAllocs = 0;
    {
        AllocTrackerScope tracker;
        for (int frame = 0; frame < 5; ++frame)
        {
            log.clear();
            REQUIRE(manager.UpdateMouseEvent());
            REQUIRE(manager.UpdateKeyEvent());
            REQUIRE(manager.Update());
            REQUIRE(manager.Render());
        }
        steadyStateAllocs = tracker.Count();
    }

    CHECK(steadyStateAllocs == 0);
    REQUIRE(log.size() == static_cast<std::size_t>(kWindowCount * 4));

    auto verifyStrictOrder = [&](int offset, int expectedPass, bool ascending, bool byKeyOrder) {
        for (int i = 0; i < kWindowCount; ++i)
        {
            const auto& rec = log[static_cast<std::size_t>(offset + i)];
            CHECK(rec.passKind == expectedPass);
            if (i == 0)
            {
                continue;
            }
            auto&       prevWin = *windows[static_cast<std::size_t>(log[static_cast<std::size_t>(offset + i - 1)].windowId)];
            auto&       currWin = *windows[static_cast<std::size_t>(rec.windowId)];
            const float prevVal = byKeyOrder ? prevWin.GetKeyEventOrder() : prevWin.GetLayerDepth();
            const float currVal = byKeyOrder ? currWin.GetKeyEventOrder() : currWin.GetLayerDepth();
            if (ascending)
            {
                CHECK(prevVal < currVal);
            }
            else
            {
                CHECK(prevVal > currVal);
            }
        }
    };

    verifyStrictOrder(0 * kWindowCount, kPassMouse, false, false);
    verifyStrictOrder(1 * kWindowCount, kPassKey, false, true);
    verifyStrictOrder(2 * kWindowCount, kPassUpdate, true, false);
    verifyStrictOrder(3 * kWindowCount, kPassRender, true, false);
}

TEST_CASE("CNewUIManager handles mid-pass RemoveUIObj, self-removal, and RemoveAllUIObjs safely")
{
    PortableFocusScope          focusScope;
    CNewUIManager               manager;
    std::vector<DispatchRecord> log;

    TestWindow low(1, 1.0f, 1.0f, &log);
    TestWindow mid(2, 2.0f, 2.0f, &log);
    TestWindow high(3, 3.0f, 3.0f, &log);
    low.SetRelatedWnd(focusScope.focusHandle);
    mid.SetRelatedWnd(focusScope.focusHandle);
    high.SetRelatedWnd(focusScope.focusHandle);

    manager.AddUIObj(1, &low);
    manager.AddUIObj(2, &mid);
    manager.AddUIObj(3, &high);

    // High window removes mid during UpdateMouseEvent; mid must be skipped.
    high.onMouse = [&](TestWindow&) {
        manager.RemoveUIObj(&mid);
        return true;
    };
    REQUIRE(manager.UpdateMouseEvent());
    REQUIRE(log.size() == 2);
    CHECK(log[0].windowId == 3);
    CHECK(log[1].windowId == 1);

    // Self-removal with false return must NOT leave dangling active object pointer.
    log.clear();
    high.onMouse = [&](TestWindow& self) {
        manager.RemoveUIObj(&self);
        return false;
    };
    CHECK_FALSE(manager.UpdateMouseEvent());
    CHECK(manager.GetActiveMouseUIObj() == nullptr);

    // Re-add and verify key self-removal does not set active key object.
    manager.AddUIObj(2, &mid);
    manager.AddUIObj(3, &high);
    high.onKey = [&](TestWindow&) {
        manager.RemoveUIObj(static_cast<DWORD>(3));
        return false;
    };
    CHECK_FALSE(manager.UpdateKeyEvent());
    CHECK(manager.GetActiveKeyUIObj() == nullptr);

    // Mid-pass RemoveAllUIObjs during Update must safely skip all remaining windows.
    log.clear();
    low.onUpdate = [&](TestWindow&) {
        manager.RemoveAllUIObjs();
        return true;
    };
    REQUIRE(manager.Update());
    REQUIRE(log.size() == 1);
    CHECK(log[0].windowId == 1);
}

TEST_CASE("CNewUIManager supports nested re-entrant dispatch and MarkOrderDirty")
{
    PortableFocusScope          focusScope;
    CNewUIManager               manager;
    std::vector<DispatchRecord> log;

    TestWindow first(1, 1.0f, 1.0f, &log);
    TestWindow second(2, 5.0f, 5.0f, &log);
    first.SetRelatedWnd(focusScope.focusHandle);
    second.SetRelatedWnd(focusScope.focusHandle);

    manager.AddUIObj(1, &first);
    manager.AddUIObj(2, &second);

    // Nested Render() inside UpdateMouseEvent() must not clobber outer snapshot.
    second.onMouse = [&](TestWindow&) {
        REQUIRE(manager.Render());
        return true;
    };
    REQUIRE(manager.UpdateMouseEvent());
    REQUIRE(log.size() == 4);
    CHECK(log[0].passKind == kPassMouse);
    CHECK(log[0].windowId == 2);
    CHECK(log[1].passKind == kPassRender);
    CHECK(log[1].windowId == 1);
    CHECK(log[2].passKind == kPassRender);
    CHECK(log[2].windowId == 2);
    CHECK(log[3].passKind == kPassMouse);
    CHECK(log[3].windowId == 1);

    // Dynamic depth/key mutation becomes visible once MarkOrderDirty() is called.
    second.onMouse = nullptr;
    first.SetDynamicLayerDepth(10.0f);
    first.SetDynamicKeyOrder(10.0f);
    manager.MarkOrderDirty();

    log.clear();
    REQUIRE(manager.Render());
    REQUIRE(manager.UpdateKeyEvent());
    REQUIRE(log.size() == 4);
    CHECK(log[0].windowId == 2);
    CHECK(log[1].windowId == 1);
    CHECK(log[2].windowId == 1);
    CHECK(log[3].windowId == 2);
}
