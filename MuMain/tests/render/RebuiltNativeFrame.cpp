// Optional full-HD evidence harness. All geometry, transforms, material decoding,
// draw submission, shaders and framebuffer readback below are MuMain production code.
#include "stdafx.h"
#include "Render/Core/GlobalUBO.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/RHI/RHI.h"
#include "Render/Shaders/BMDMeshShader.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <clocale>

namespace fs = std::filesystem;
namespace {
constexpr int W = 1920, H = 1080;
bool open(BMD& model, const fs::path& f) {
    const auto parent = f.parent_path().wstring() + L"/";
    return model.Open2(parent.c_str(),f.filename().wstring().c_str(),true);
}
int capture(int argc,char** argv) {
    if (argc<24) return 2;
    // argv: mode, mesh, rig, action, key, ppm, 16 column-major projection floats, texture per slot.
    const auto modelPath=fs::absolute(argv[2]), rigPath=fs::absolute(argv[3]);
    const int action=std::stoi(argv[4]), frame=std::stoi(argv[5]);
    const std::string mode=argv[1];
    if (mode!="stock" && mode!="overlay") return 2;
    g_HDRemaster = mode=="overlay";
    BMD model,rig;
    if (!open(model,modelPath)||!open(rig,rigPath)||action<0||action>=rig.NumActions||
        frame<0||frame>=rig.Actions[action].NumAnimationKeys||argc-23!=model.NumMeshs) return 3;
    float projection[16]{};
    for (unsigned i=0;i<16;++i) projection[i]=std::stof(argv[7+i]);
    for (int i=0;i<model.NumMeshs;++i) {
        if (std::string(argv[23+i])=="-") {model.IndexTexture[i]=BITMAP_HIDE;continue;}
        fs::path p=fs::absolute(argv[23+i]);auto ext=p.extension().string();
        for (auto& ch:ext) if (ch>='A'&&ch<='Z') ch=static_cast<char>(ch+32);
        if (ext!=".ozj"&&ext!=".ozt") return 4;
        p.replace_extension(ext==".ozj"?".jpg":".tga");
        if (!Bitmaps.LoadImage(1+i,p.wstring(),GL_LINEAR,GL_REPEAT)) return 4;
        model.IndexTexture[i]=1+i;
    }
    float palette[MAX_BONES][3][4]{};
    for (auto& m:palette) m[0][0]=m[1][1]=m[2][2]=1.f;
    vec3_t zero{};OBB_t bounds{};
    rig.Animation(palette,static_cast<float>(frame),static_cast<float>(frame),
                  static_cast<unsigned short>(action),zero,zero,false,false,nullptr,static_cast<short>(action),MAX_BONES);
    model.StreamMesh=-1;model.LightEnable=false;model.BoneHead=-1;model.BodyScale=1.f;
    model.BodyLight[0]=model.BodyLight[1]=model.BodyLight[2]=1.f;
    model.Transform(palette,zero,zero,&bounds,false);
    GlobalUBO::Instance().SetProj(projection);
    RHI::SetViewport(0,0,W,H);
    RHI::Clear(true,true,34.f/255,37.f/255,43.f/255,1);
    glEnable(GL_DEPTH_TEST);
    for (int i=0;i<model.NumMeshs;++i)
        model.RenderMesh(i,RENDER_TEXTURE,1.f,-1,1.f,0.f,0.f);
    IR::Flush();
    std::vector<unsigned char> rgb(W*H*3);
    if (!RHI::ReadColorFramebuffer(0,0,W,H,rgb.data())||glGetError()!=GL_NO_ERROR) return 5;
    std::ofstream out(argv[6],std::ios::binary);
    out<<"P6\n"<<W<<' '<<H<<"\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),static_cast<std::streamsize>(rgb.size()));
    for (int i=0;i<model.NumMeshs;++i)
        if (model.IndexTexture[i]!=BITMAP_HIDE) Bitmaps.UnloadImage(1+i,true);
    return out.good()?0:6;
}
}

int main(int argc,char** argv) {
    std::setlocale(LC_ALL,"");
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
    SDL_Window* w=SDL_CreateWindow("MuMain BMD proof",W,H,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    if (!w) return 1;
    const auto context=SDL_GL_CreateContext(w);
    if (!context||!SDL_GL_MakeCurrent(w,context)) return 1;
    InitRenderConfig();g_CoreProfile=true;
    if (!RHI::Init(nullptr,W,H)) return 1;
    GlobalUBO::Instance().Create();SceneUBO::Instance().Create();
    PassthroughShader::Instance().Create();BMDMeshShader::Instance().Create();IR::Create();
    int rc=7;
    try {rc=capture(argc,argv);} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';}
    IR::Destroy();BMDMeshShader::Instance().Destroy();PassthroughShader::Instance().Destroy();
    SceneUBO::Instance().Destroy();GlobalUBO::Instance().Destroy();RHI::Shutdown();
    SDL_GL_DestroyContext(context);SDL_DestroyWindow(w);SDL_Quit();return rc;
}
