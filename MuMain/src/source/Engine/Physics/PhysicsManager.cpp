// 职责：推进全局风场并管理挂载布料列表；晚到的布料读取同刻风样本。
// 不变量：只操作自身布料或当前模型提交槽；不得覆盖其他实例的模拟状态。
#include "stdafx.h"
#include "PhysicsManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "World/MapInfra/MapManager.h"

float  CPhysicsManager::s_fWind = 0.0f;
vec3_t CPhysicsManager::s_vWind = {0.0f, 0.0f, 0.0f};

namespace
{
using Tick = mu::physics::FixedStep::Tick;
struct Weather { Tick tick{}; float wind{}; bool valid{}; };
std::array<Weather, mu::physics::FixedStep::maxCatchUp + 1> history{};
}

float CPhysicsManager::WindAt(Tick tick)
{
    const auto& sample = history[tick % history.size()];
    return sample.valid && sample.tick == tick ? sample.wind : s_fWind;
}

CPhysicsManager::CPhysicsManager()
{
    Clear();
}

CPhysicsManager::~CPhysicsManager()
{
    RemoveAll();
}

void CPhysicsManager::Clear()
{
    m_clock.reset();
    m_world = -1;
    m_random = 1;
}

void CPhysicsManager::Move(float time)
{
    if (!std::isfinite(WorldTime) || WorldTime < 0.) return;
    if (m_world != gMapManager.WorldActive || WorldTime < m_lastMs)
    {
        m_world = gMapManager.WorldActive;
        m_lastMs = WorldTime;
        m_clock.align(WorldTime * 0.001);
        m_random = 1u + static_cast<unsigned>(m_world);
        history.fill({});
    }
    m_clock.advance((WorldTime - m_lastMs) * 0.001, [&](Tick tick) {
        m_random = m_random * 1664525u + 1013904223u;
        const float variation = (static_cast<int>((m_random >> 8) % 200u) - 100) * 0.001f;
        s_fWind = (std::clamp)(s_fWind + variation, -0.2f, 1.f);
        history[tick % history.size()] = {tick, s_fWind, true};
    });
    m_lastMs = WorldTime;
    // 场景传入 0.025 * 渲染帧比例。固定刻仅保留冻结信号，不能再次乘帧比例。
    for (auto* node = m_lstCloth.FindHead(); node; node = m_lstCloth.GetNext(node))
        node->GetData()->Move(time > 0.f ? 0.025f : 0.f);
}
void CPhysicsManager::Render(void)
{
    CNode<CPhysicsCloth*>* pNode = m_lstCloth.FindHead();
    for (; pNode; pNode = m_lstCloth.GetNext(pNode))
    {
        pNode->GetData()->Render();
    }
}

void CPhysicsManager::Add(CPhysicsCloth* pCloth)
{
    m_lstCloth.AddTail(pCloth);
}

void CPhysicsManager::Remove(OBJECT* oOwner)
{
    CNode<CPhysicsCloth*>* pNode = m_lstCloth.FindHead();
    for (; pNode; pNode = m_lstCloth.GetNext(pNode))
    {
        if (oOwner == pNode->GetData()->GetOwner())
        {
            pNode->GetData()->Destroy();
            delete pNode->GetData();
            m_lstCloth.RemoveNode(pNode);
            break;
        }
    }
}

void CPhysicsManager::RemoveAll(void)
{
    CNode<CPhysicsCloth*>* pNode = m_lstCloth.FindHead();
    for (; pNode; pNode = m_lstCloth.GetNext(pNode))
    {
        pNode->GetData()->Destroy();
        delete pNode->GetData();
    }
    m_lstCloth.RemoveAll();
}
