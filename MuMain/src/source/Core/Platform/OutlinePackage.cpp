#include "Core/Platform/OutlinePackage.h"
#include "OutlinePackageSize.h"
#include <array>
#include <cstdio>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <jni.h>
#else
extern "C" {
extern const std::uint8_t mu_outline_0[], mu_outline_1[], mu_outline_2[], mu_outline_3[];
}
#endif

namespace Core::Text
{
namespace
{
#if defined(_WIN32) || defined(__ANDROID__)
using Buffer = std::vector<std::uint8_t>;
#ifdef _WIN32
Buffer load(unsigned index)
{
    const auto info = OutlinePackages[index];
    Buffer     out;
    out.reserve(info.bytes);
    const auto         module        = GetModuleHandleW(nullptr);
    constexpr unsigned firstResource = 42200, slots = 128;
    for (unsigned i = 0; i < info.parts; ++i)
    {
        const auto resource =
            FindResourceW(module, MAKEINTRESOURCEW(firstResource + slots * index + i), MAKEINTRESOURCEW(10));
        if (!resource)
            return {};
        const auto  n = SizeofResource(module, resource);
        const auto* p = static_cast<const std::uint8_t*>(LockResource(LoadResource(module, resource)));
        if (!p || !n || n > info.bytes - out.size())
            return {};
        out.insert(out.end(), p, p + n);
    }
    if (out.size() != info.bytes)
        return {};
    return out;
}
#else
Buffer readAssets(AAssetManager* manager, unsigned index)
{
    const auto info = OutlinePackages[index];
    Buffer     out;
    out.reserve(info.bytes);
    for (unsigned i = 0; manager && i < info.parts; ++i)
    {
        char path[64];
        std::snprintf(path, sizeof(path), "mu-ui/%s-%02u.ufp", info.name, i);
        auto* asset = AAssetManager_open(manager, path, AASSET_MODE_STREAMING);
        if (!asset)
            return {};
        const auto n   = AAsset_getLength64(asset);
        auto       pos = out.size();
        bool       ok  = n > 0 && static_cast<std::uint64_t>(n) <= info.bytes - pos;
        if (ok)
        {
            out.resize(pos + static_cast<std::size_t>(n));
            while (pos < out.size())
            {
                const int got = AAsset_read(asset, out.data() + pos, out.size() - pos);
                if (got <= 0)
                {
                    ok = false;
                    break;
                }
                pos += static_cast<std::size_t>(got);
            }
        }
        AAsset_close(asset);
        if (!ok)
            return {};
    }
    if (out.size() != info.bytes)
        return {};
    return out;
}
Buffer load(unsigned index)
{
    auto* env      = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto  activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity)
        return {};
    auto    type   = env->GetObjectClass(activity);
    auto    getter = type ? env->GetMethodID(type, "getAssets", "()Landroid/content/res/AssetManager;") : nullptr;
    jobject assets = getter ? env->CallObjectMethod(activity, getter) : nullptr;
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        assets = nullptr;
    }
    Buffer result = assets ? readAssets(AAssetManager_fromJava(env, assets), index) : Buffer{};
    if (assets)
        env->DeleteLocalRef(assets);
    if (type)
        env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return result;
}
#endif
template <unsigned Index> std::span<const std::uint8_t> bytes()
{
    static const auto storage = load(Index);
    return storage;
}
#endif
}

std::span<const std::uint8_t> OutlineBytes(OutlineFile file)
{
#if defined(_WIN32) || defined(__ANDROID__)
    switch (file)
    {
        case OutlineFile::CjkRegular:
            return bytes<0>();
        case OutlineFile::CjkBold:
            return bytes<1>();
        case OutlineFile::LatinRegular:
            return bytes<2>();
        case OutlineFile::LatinBold:
            return bytes<3>();
    }
    return {};
#else
    constexpr std::array data = {mu_outline_0, mu_outline_1, mu_outline_2, mu_outline_3};
    const auto           i    = static_cast<unsigned>(file);
    return {data[i], OutlinePackages[i].bytes};
#endif
}
}
