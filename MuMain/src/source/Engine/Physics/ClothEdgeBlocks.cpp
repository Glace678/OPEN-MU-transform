// 职责：四边一组做独立距离、精确开方、弹簧力或松弛投影，再按旧顺序回写。
// 不变量：从不近似平方根，不跨边合并加法；严格约束依赖上一条边，不能并行。
#include "stdafx.h"
#include "PhysicsManager.h"

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define MU_CLOTH_SSE2 1
#endif

using mu::physics::ClothTopology;
using mu::physics::EdgeBlock;

void CPhysicsCloth::BuildTopology()
{
    m_topology = {};
    for (unsigned i = 0; i < m_pLink.size(); ++i)
    {
        const auto& link = m_pLink[i];
        const int a = link.m_nVertices[0], b = link.m_nVertices[1];
        const float rest = link.m_fDistance[1];
        if (link.m_byStyle & PLS_SPRING) ClothTopology::Append(m_topology.springs, a, b, rest);
        if (link.m_byStyle & PLS_LOOSEDISTANCE) ClothTopology::Append(m_topology.loose, a, b, rest);
        if ((link.m_byStyle & PLS_STRICTDISTANCE) && b >= m_iNumHor) m_topology.strict.push_back(i);
    }
}

#ifdef MU_CLOTH_SSE2
namespace
{
struct alignas(16) Triples { float axis[3][4]{}; };

template<bool spring>
int Distances(const EdgeBlock& block, Triples& delta, DWORD type)
{
    const auto x = _mm_load_ps(delta.axis[0]);
    const auto y = _mm_load_ps(delta.axis[1]);
    const auto z = _mm_load_ps(delta.axis[2]);
    const auto xy = _mm_add_ps(_mm_mul_ps(x, x), _mm_mul_ps(y, y));
    const auto squared = _mm_add_ps(xy, _mm_mul_ps(z, z));
    int mask = (1 << block.used) - 1;
    if constexpr (spring)
        mask &= _mm_movemask_ps(_mm_cmpgt_ps(squared, _mm_loadu_ps(block.cutoffSquared.data())));
    if (!mask) return 0;
    const auto distance = _mm_max_ps(_mm_set1_ps(0.001f), _mm_sqrt_ps(squared));
    const auto rest = _mm_loadu_ps(block.rest.data());
    const auto stretch = _mm_sub_ps(distance, rest);
    if constexpr (!spring)
    {
        const auto fraction = _mm_div_ps(_mm_mul_ps(stretch, _mm_set1_ps(0.5f)), distance);
        for (auto& axis : delta.axis) _mm_store_ps(axis, _mm_mul_ps(_mm_load_ps(axis), fraction));
        return mask;
    }

    const bool corrected = (type & PCT_OPT_CORRECTEDFORCE) != 0;
    const bool rubber = (type & PCT_MASK_ELASTIC) == PCT_RUBBER;
    const bool halloween = (type & PCT_MASK_ELASTIC_EXT) == PCT_ELASTIC_HALLOWEEN;
    for (auto& axis : delta.axis)
    {
        auto force = _mm_div_ps(_mm_mul_ps(stretch, _mm_load_ps(axis)), distance);
        if (corrected) force = _mm_mul_ps(force, _mm_mul_ps(rest, _mm_set1_ps(1.f / 32.f)));
        if (rubber) force = _mm_mul_ps(force, _mm_set1_ps(3.f));
        if (halloween) force = _mm_mul_ps(force, _mm_set1_ps(2.f));
        _mm_store_ps(axis, force);
    }
    return mask;
}
}

template<bool spring>
void CPhysicsCloth::SolveBlocks(const std::vector<EdgeBlock>& blocks)
{
    for (const auto& block : blocks)
    {
        Triples delta;
        for (int lane = 0; lane < 4; ++lane)
        {
            const auto* a = m_pVertices[block.from[lane]].m_vPos;
            const auto* b = m_pVertices[block.to[lane]].m_vPos;
            delta.axis[0][lane] = a[0] - b[0];
            delta.axis[1][lane] = a[1] - b[1];
            delta.axis[2][lane] = a[2] - b[2];
        }
        const int mask = Distances<spring>(block, delta, m_dwType);
        for (int lane = 0; lane < block.used; ++lane)
        {
            if (!(mask & (1 << lane))) continue;
            auto& a = m_pVertices[block.from[lane]];
            auto& b = m_pVertices[block.to[lane]];
            float* from = spring ? a.m_vForce : a.m_vOneTimeMove;
            float* to = spring ? b.m_vForce : b.m_vOneTimeMove;
            for (int axis = 0; axis < 3; ++axis)
            {
                from[axis] -= delta.axis[axis][lane];
                to[axis] += delta.axis[axis][lane];
            }
            if constexpr (!spring)
            {
                ++a.m_iCountOneTimeMove;
                ++b.m_iCountOneTimeMove;
            }
        }
    }
}
#endif

void CPhysicsCloth::SolveSprings()
{
#ifdef MU_CLOTH_SSE2
    SolveBlocks<true>(m_topology.springs);
#else
    for (const auto& link : m_pLink) ApplySpring(link);
#endif
}

void CPhysicsCloth::SolveLoose()
{
#ifdef MU_CLOTH_SSE2
    SolveBlocks<false>(m_topology.loose);
#else
    for (const auto& block : m_topology.loose)
        for (int lane = 0; lane < block.used; ++lane)
            m_pVertices[block.from[lane]].AddOneTimeMoveToKeepLength(&m_pVertices[block.to[lane]], block.rest[lane]);
#endif
}
