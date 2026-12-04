#include "Core/Platform/BundledFonts.h"
#include "GameFontPackageSize.h"  // generated from the tracked release manifest, not installed fonts
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <vector>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <jni.h>
#else
extern "C" const std::uint8_t mu_game_pixel_data[];
#endif

namespace mu::pixel
{
namespace
{
std::atomic<Region>        region{Region::Common};
std::atomic<std::uint32_t> revision{1};
struct Builtin
{
    Atlas atlas;
#if defined(_WIN32) || defined(__ANDROID__)
    std::vector<std::uint8_t> storage;
#endif
    Builtin()
    {
#if defined(_WIN32)
        storage.reserve(kPackBytes);
        auto module = GetModuleHandleW(nullptr);
        for (unsigned i = 0; i < kPackParts; ++i)
        {
            auto item = FindResourceW(module, MAKEINTRESOURCEW(42100 + i), MAKEINTRESOURCEW(10));
            if (!item)
                return;
            const auto n = SizeofResource(module, item);
            auto*      p = static_cast<const std::uint8_t*>(LockResource(LoadResource(module, item)));
            if (!p || !n || n > kPackBytes - storage.size())
                return;
            storage.insert(storage.end(), p, p + n);
        }
        if (storage.size() == kPackBytes)
            atlas.open(storage);
#elif defined(__ANDROID__)
        // Always use the signed APK, never a mutable game-data.zip, cwd or device font.
        auto* env      = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        auto  activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!env || !activity)
            return;
        jclass    clazz = env->GetObjectClass(activity);
        jmethodID getter =
            clazz ? env->GetMethodID(clazz, "getAssets", "()Landroid/content/res/AssetManager;") : nullptr;
        jobject javaAssets = getter ? env->CallObjectMethod(activity, getter) : nullptr;
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            javaAssets = nullptr;
        }
        auto* assets = javaAssets ? AAssetManager_fromJava(env, javaAssets) : nullptr;
        storage.reserve(kPackBytes);
        if (assets)
            for (unsigned i = 0; i < kPackParts; ++i)
            {
                char name[40];
                std::snprintf(name, sizeof(name), "mu-ui/mu-grid-%02u.muf", i);
                AAsset* item = AAssetManager_open(assets, name, AASSET_MODE_STREAMING);
                if (!item)
                    break;
                const auto n   = AAsset_getLength64(item);
                const auto old = storage.size();
                bool       ok  = n > 0 && static_cast<std::uint64_t>(n) <= kPackBytes - old;
                if (ok)
                {
                    storage.resize(old + static_cast<std::size_t>(n));
                    std::size_t count = old;
                    while (count < storage.size())
                    {
                        int got = AAsset_read(item, storage.data() + count, storage.size() - count);
                        if (got <= 0)
                        {
                            ok = false;
                            break;
                        }
                        count += static_cast<std::size_t>(got);
                    }
                }
                AAsset_close(item);
                if (!ok)
                {
                    storage.resize(old);
                    break;
                }
            }
        if (javaAssets)
            env->DeleteLocalRef(javaAssets);
        if (clazz)
            env->DeleteLocalRef(clazz);
        env->DeleteLocalRef(activity);
        if (storage.size() == kPackBytes)
            atlas.open(storage);
#else
        atlas.open({mu_game_pixel_data, kPackBytes});
#endif
    }
};
Builtin& package()
{
    static Builtin f;
    return f;
}
}
bool InitializePack()
{
    return package().atlas.valid();
}
const Atlas& GameAtlas()
{
    return package().atlas;
}
void SetRegion(Region value)
{
    region.store(value, std::memory_order_relaxed);
    revision.fetch_add(1, std::memory_order_relaxed);
}
std::uint32_t Revision()
{
    return revision.load(std::memory_order_relaxed);
}
Region ActiveRegion()
{
    return region.load(std::memory_order_relaxed);
}
}
