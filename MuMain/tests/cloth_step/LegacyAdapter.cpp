// 职责：在独立翻译单元实例化可选归档引擎，不复制或近似旧求解数学。
// 不变量：只在显式提供已检出的归档头和源文件时编译本适配层。
#include "stdafx.h"
#include <PhysicsManager.h>
#include "ClothFixture.h"

namespace
{
class LegacyProbe : public CPhysicsCloth
{
public:
    void Read(int index, float* out)
    {
        vec3_t pos;
        m_pVertices[index].GetPosition(&pos);
        std::copy_n(pos, 3, out);
        m_pVertices[index].ProbeVelocity(out + 3);
    }
};
}

void* NewLegacyCloth(OBJECT& owner, DWORD type)
{
    auto* legacy = new LegacyProbe;
    CPhysicsManager::s_fWind = 0.45f;
    if (ClothFixture::Attach(*legacy, owner, type)) return legacy;
    delete legacy;
    return nullptr;
}

void DeleteLegacyCloth(void* handle)
{
    auto* legacy = static_cast<LegacyProbe*>(handle);
    legacy->Destroy();
    delete legacy;
}

bool StepLegacyCloth(void* handle)
{
    return static_cast<LegacyProbe*>(handle)->Move2(ClothFixture::timeStep, ClothFixture::substeps) != FALSE;
}

void ReadLegacyCloth(void* handle, int index, float* out)
{
    static_cast<LegacyProbe*>(handle)->Read(index, out);
}
