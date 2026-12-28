#include "stdafx.h"
#include "SceneUBO.h"
#include "Render/Core/ImmediateRenderer.h"  // OMU-16: flush pending IR batches before fog changes
#include <cstring>
#include <cassert>

SceneUBO& SceneUBO::Instance()
{
    static SceneUBO instance;
    return instance;
}

SceneUBO::~SceneUBO()
{
    Destroy();
}

void SceneUBO::Create()
{
    if (m_UBOHandle.IsValid())
        return;

    m_Uploaded  = false;
    m_UBOHandle = RHI::CreateUniformBlock(sizeof(m_Data), 1);  // Binding point 1
    Upload();
}

void SceneUBO::Destroy()
{
    if (m_UBOHandle.IsValid())
    {
        RHI::DestroyUniformBlock(m_UBOHandle);
        m_UBOHandle = {};
    }
    m_Uploaded = false;
}

void SceneUBO::Bind()
{
    // No-op since DXP-14: RHI::CreateUniformBlock binds the block to its slot once, at
    // creation (both GL's glBindBufferBase and D3D11's VSSetConstantBuffers/
    // PSSetConstantBuffers persist across draws) -- kept as a public method since callers
    // may still invoke it defensively, but there is no per-call rebind work left to do.
}

void SceneUBO::SetFog(float start, float end, const float color[3], bool enabled)
{
    auto next    = m_Data;
    next.fogStart = start;
    next.fogEnd   = end;
    if (color)
    {
        next.fogColor[0] = color[0];
        next.fogColor[1] = color[1];
        next.fogColor[2] = color[2];
        next.fogColor[3] = 1.0f;
    }
    next.fogEnabled = enabled ? 1.0f : 0.0f;

    if (m_Uploaded && std::memcmp(&next, &m_Data, sizeof(m_Data)) == 0)
        return;

    m_Data = next;
    Upload();
}

void SceneUBO::SetFogEnabled(bool enabled)
{
    const float newEnabled = enabled ? 1.0f : 0.0f;
    if (m_Uploaded && std::memcmp(&newEnabled, &m_Data.fogEnabled, sizeof(newEnabled)) == 0)
        return;

    m_Data.fogEnabled = newEnabled;
    Upload();
}

void SceneUBO::Upload()
{
    // OMU-16: fog parameters live in binding 1 outside IR's state key, so flush any queued IR
    // batch before updating the UBO (same invariant as GlobalUBO::Upload).
    IR::Flush(IR::FlushCause::Uniform);

    if (!m_UBOHandle.IsValid())
        return;
    RHI::UpdateUniformBlock(m_UBOHandle, &m_Data, sizeof(m_Data));
    m_Uploaded = true;
}
