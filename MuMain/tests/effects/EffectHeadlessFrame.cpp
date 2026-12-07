// 职责：在 Mesa 软件渲染器创建真实离屏上下文。
// 入口：OpenFrame 与 CloseFrame。
// 上游：原生无资产测试。
// 下游：真实客户端绘制与固定步入口。
// 不变量：业务状态与渲染缓存分开检查。
#include "EffectTestScene.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/BMDMeshShader.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include <SDL3/SDL.h>
#include <array>
#include <fstream>
#include <iostream>
#include <filesystem>
namespace FXFixture
{
namespace
{
SDL_Window*   window{};
SDL_GLContext context{};
bool          MakeWhiteTexture()
{
    const auto                    base = std::filesystem::absolute("effect-synthetic");
    std::array<unsigned char, 26> data{};
    data[6]  = 2;
    data[16] = data[18] = 1;
    data[20]            = 32;
    data[21]            = 8;
    std::fill(data.begin() + 22, data.end(), 255);
    {
        std::ofstream file(base.string() + ".OZT", std::ios::binary);
        file.write(reinterpret_cast<const char*>(data.data()), data.size());
        if (!file)
            return false;
    }
    for (int id : {4, static_cast<int>(BITMAP_FLARE), static_cast<int>(BITMAP_JOINT_SPARK)})
    {
        if (!Bitmaps.LoadImage(id, base.wstring() + L".tga", GL_NEAREST, GL_REPEAT))
            return false;
    }
    std::filesystem::remove(base.string() + ".OZT");
    return true;
}
}
bool OpenFrame()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    window = SDL_CreateWindow("effects proof", Width, Width, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window)
        return false;
    context = SDL_GL_CreateContext(window);
    if (!context || !SDL_GL_MakeCurrent(window, context))
        return false;
    InitRenderConfig();
    g_CoreProfile = true;
    if (!RHI::Init(nullptr, Width, Width))
        return false;
    GlobalUBO::Instance().Create();
    SceneUBO::Instance().Create();
    PassthroughShader::Instance().Create();
    BMDMeshShader::Instance().Create();
    IR::Create();
    const float projection[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.01f, 0, 0, 0, 0, 1};
    GlobalUBO::Instance().SetProj(projection);
    RHI::SetViewport(0, 0, Width, Width);
    std::cout << "renderer=" << glGetString(GL_RENDERER) << '\n';
    return MakeWhiteTexture();
}
void CloseFrame()
{
    IR::Destroy();
    BMDMeshShader::Instance().Destroy();
    PassthroughShader::Instance().Destroy();
    SceneUBO::Instance().Destroy();
    GlobalUBO::Instance().Destroy();
    RHI::Shutdown();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
}
