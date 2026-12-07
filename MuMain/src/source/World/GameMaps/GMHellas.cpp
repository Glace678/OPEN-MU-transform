#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"
#include "World/GameMaps/HellasRuntime.h"

using hellas::detail::runtime;

hellas::detail::HellasRuntime hellas::detail::runtime;

void ResetHellasRuntimeState()
{
    runtime = {};
}
bool CreateWaterTerrain(int mapIndex)
{
    if (gMapManager.InHellas(mapIndex))
    {
        DeleteWaterTerrain();

        runtime.water = std::make_unique<CSWaterTerrain>(mapIndex);

        return true;
    }
    else
    {
        DeleteWaterTerrain();
    }

    return false;
}

bool IsWaterTerrain(void)
{
    if (runtime.water)
    {
        return true;
    }
    return false;
}

void AddWaterWave(int x, int y, int range, int height)
{
    if (runtime.water)
    {
        int WaveX = (x * 2);
        int WaveY = (y * 2);
        runtime.water->addSineWave(WaveX, WaveY, range, range, height);
    }
}

void MoveWaterTerrain(void)
{
    if (runtime.water)
    {
        runtime.water->Update();
    }
}

bool RenderWaterTerrain(void)
{
    if (runtime.water)
    {
        runtime.water->Render();
        return true;
    }
    return false;
}

void DeleteWaterTerrain(void)
{
    runtime.water.reset();
}

float GetWaterTerrain(float x, float y)
{
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (runtime.water)
    {
        return runtime.water->GetWaterTerrain(x, y);
    }
    return 0.f;
}

void RenderWaterTerrain(int Texture, float xf, float yf, float SizeX, float SizeY, vec3_t Light, float Rotation,
                        float Alpha, float Height)
{
    if (runtime.water)
    {
        runtime.water->RenderWaterAlphaBitmap(Texture, xf, yf, SizeX, SizeY, Light, Rotation, Alpha, Height);
    }
}

void SettingHellasColor()
{
    SetClearColor(0.f, 0.f, 0.f, 1.f);
}
void AddObjectDescription(wchar_t* Text, vec3_t position)
{
    ObjectDescript QD = {};

    wcsncpy_s(QD.m_strName, _countof(QD.m_strName), Text ? Text : L"", _TRUNCATE);
    VectorCopy(position, QD.m_vPos);

    runtime.descriptions.push(QD);
}

void RenderObjectDescription()
{
    glColor3f(1.f, 1.f, 1.f);
    while (!runtime.descriptions.empty())
    {
        ObjectDescript QD = runtime.descriptions.front();

        int    x, y;
        vec3_t Position;
        Vector(QD.m_vPos[0], QD.m_vPos[1], QD.m_vPos[2] + 370.f, Position);
        CameraProjection::WorldToScreen(g_Camera, Position, &x, &y);

        if (x >= 0 && y >= 0)
        {
            g_pRenderText->SetFont(g_hFontBold);
            g_pRenderText->SetTextColor(255, 230, 200, 255);
            g_pRenderText->SetBgColor(100, 0, 0, 255);
            g_pRenderText->RenderText(x, y, QD.m_strName, 0, 0, RT3_WRITE_CENTER);
        }

        runtime.descriptions.pop();
    }
}

const float AmbientSoundInterval = 4000.0f;  // every 4 seconds.

const float KundunSoundInterval = 2000.0f;  // every 2 seconds.
