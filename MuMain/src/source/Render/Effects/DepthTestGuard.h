#pragma once

// Restores the entry depth-test state on scope exit after disabling depth testing.
// Entry: Render::Effects::ScopedDisableDepthTest in RenderPoints (ZzzEffectPoint.cpp).
// Collaborators: ZzzOpenglUtil DepthTestEnable, DisableDepthTest(), and EnableDepthTest().
// Invariant: Calls enableDepthTest on exit if and only if depth testing was enabled at entry.
namespace Render::Effects
{
template <typename DisableFn, typename EnableFn>
class ScopedDisableDepthTest
{
public:
    ScopedDisableDepthTest(bool depthTestWasEnabled, DisableFn disableDepthTest, EnableFn enableDepthTest)
        : m_restoreDepthTest(depthTestWasEnabled)
        , m_enableDepthTest(enableDepthTest)
    {
        disableDepthTest();
    }

    ~ScopedDisableDepthTest()
    {
        if (m_restoreDepthTest)
        {
            m_enableDepthTest();
        }
    }

    ScopedDisableDepthTest(const ScopedDisableDepthTest&) = delete;
    ScopedDisableDepthTest& operator=(const ScopedDisableDepthTest&) = delete;
    ScopedDisableDepthTest(ScopedDisableDepthTest&&) = delete;
    ScopedDisableDepthTest& operator=(ScopedDisableDepthTest&&) = delete;

private:
    bool m_restoreDepthTest;
    EnableFn m_enableDepthTest;
};
}  // namespace Render::Effects
