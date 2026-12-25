#include "doctest.h"
#include "Engine/Object/AfterImageAndLabelCache.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace
{
struct FakeLabelCacheEntry
{
    uint32_t TextureId = 0;
};

struct FakeAction
{
    short NumAnimationKeys = 0;
};

struct FakeModel
{
    short       NumActions = 0;
    FakeAction* Actions    = nullptr;
};

struct FakeObject
{
    float Alpha            = 1.0f;
    float AnimationFrame   = 0.0f;
    float Position[3]      = {0.0f, 0.0f, 0.0f};
    float StartPosition[3] = {0.0f, 0.0f, 0.0f};
};

struct RecordedPass
{
    float                Alpha = 0.0f;
    float                Frame = 0.0f;
    std::array<float, 3> Position{};
};
}  // namespace

TEST_CASE("ClearLabelTextureCache destroys all non-zero handles, empties cache, and is idempotent")
{
    std::unordered_map<int, FakeLabelCacheEntry> cache;
    cache.emplace(1, FakeLabelCacheEntry{101});
    cache.emplace(2, FakeLabelCacheEntry{0});
    cache.emplace(3, FakeLabelCacheEntry{202});
    cache.emplace(4, FakeLabelCacheEntry{303});

    std::vector<uint32_t> destroyedHandles;
    auto                  destroyTexture = [&](uint32_t handle) { destroyedHandles.push_back(handle); };

    WorldObject::ClearLabelTextureCache(cache, destroyTexture);

    std::sort(destroyedHandles.begin(), destroyedHandles.end());
    CHECK(destroyedHandles == std::vector<uint32_t>{101, 202, 303});
    CHECK(cache.empty());

    WorldObject::ClearLabelTextureCache(cache, destroyTexture);
    CHECK(destroyedHandles.size() == 3);
    CHECK(cache.empty());
}

TEST_CASE("RenderObjectAfterImagePasses scales ghost alphas and restores caller alpha")
{
    for (float callerAlpha : {1.0f, 0.4f, 0.0f})
    {
        FakeObject object;
        object.Alpha          = callerAlpha;
        object.AnimationFrame = 3.0f;

        std::vector<RecordedPass> passes;
        WorldObject::RenderObjectAfterImagePasses(&object, [&]() {
            passes.push_back(RecordedPass{object.Alpha, object.AnimationFrame, {}});
        });

        REQUIRE(passes.size() == 3);
        CHECK(passes[0].Alpha == doctest::Approx(callerAlpha * 0.2f));
        CHECK(passes[0].Frame == doctest::Approx(1.6f));
        CHECK(passes[1].Alpha == doctest::Approx(callerAlpha * 0.6f));
        CHECK(passes[1].Frame == doctest::Approx(2.3f));
        CHECK(passes[2].Alpha == doctest::Approx(callerAlpha));
        CHECK(passes[2].Frame == doctest::Approx(3.0f));
        CHECK(object.Alpha == doctest::Approx(callerAlpha));
        CHECK(object.AnimationFrame == doctest::Approx(3.0f));
    }

    int nullCallCount = 0;
    WorldObject::RenderObjectAfterImagePasses<FakeObject>(nullptr, [&]() { ++nullCallCount; });
    CHECK(nullCallCount == 0);
}

TEST_CASE("RenderCharacterAfterImagePasses scales alpha, interpolates position, and restores state")
{
    for (float callerAlpha : {1.0f, 0.4f, 0.0f})
    {
        FakeObject object;
        object.Alpha            = callerAlpha;
        object.AnimationFrame   = 4.0f;
        object.StartPosition[0] = 10.0f;
        object.StartPosition[1] = 20.0f;
        object.StartPosition[2] = 30.0f;
        object.Position[0]      = 30.0f;
        object.Position[1]      = 60.0f;
        object.Position[2]      = 70.0f;

        std::vector<RecordedPass> passes;
        WorldObject::RenderCharacterAfterImagePasses(&object, 8, 2.0f, 1.0f, [&]() {
            passes.push_back(RecordedPass{
                object.Alpha,
                object.AnimationFrame,
                {object.Position[0], object.Position[1], object.Position[2]},
            });
        });

        REQUIRE(passes.size() == 3);
        CHECK(passes[0].Alpha == doctest::Approx(callerAlpha * 0.3f));
        CHECK(passes[0].Frame == doctest::Approx(2.0f));
        CHECK(passes[0].Position[0] == doctest::Approx(15.0f));
        CHECK(passes[0].Position[1] == doctest::Approx(30.0f));
        CHECK(passes[0].Position[2] == doctest::Approx(40.0f));

        CHECK(passes[1].Alpha == doctest::Approx(callerAlpha * 0.5f));
        CHECK(passes[1].Frame == doctest::Approx(3.0f));
        CHECK(passes[1].Position[0] == doctest::Approx(17.5f));
        CHECK(passes[1].Position[1] == doctest::Approx(35.0f));
        CHECK(passes[1].Position[2] == doctest::Approx(45.0f));

        CHECK(passes[2].Alpha == doctest::Approx(callerAlpha));
        CHECK(passes[2].Frame == doctest::Approx(4.0f));
        CHECK(passes[2].Position[0] == doctest::Approx(30.0f));
        CHECK(passes[2].Position[1] == doctest::Approx(60.0f));
        CHECK(passes[2].Position[2] == doctest::Approx(70.0f));

        CHECK(object.Alpha == doctest::Approx(callerAlpha));
        CHECK(object.AnimationFrame == doctest::Approx(4.0f));
        CHECK(object.Position[0] == doctest::Approx(30.0f));
        CHECK(object.Position[1] == doctest::Approx(60.0f));
        CHECK(object.Position[2] == doctest::Approx(70.0f));
    }
}

TEST_CASE("TryGetAnimationKeyCount and RenderCharacterAfterImagePasses guard invalid action metadata")
{
    FakeAction validActions[2] = {FakeAction{0}, FakeAction{12}};
    FakeModel  models[2]       = {
        FakeModel{2, nullptr},
        FakeModel{2, validActions},
    };

    CHECK(WorldObject::TryGetAnimationKeyCount<FakeModel>(nullptr, 2, 1, 1) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, -1, 1) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 2, 1) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 0, 0) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 1, -1) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 1, 2) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 1, 0) == 0);
    CHECK(WorldObject::TryGetAnimationKeyCount(models, 2, 1, 1) == 12);

    FakeObject object;
    object.Alpha            = 0.4f;
    object.AnimationFrame   = 5.0f;
    object.Position[0]      = 12.0f;
    object.Position[1]      = 24.0f;
    object.Position[2]      = 36.0f;
    object.StartPosition[0] = 0.0f;
    object.StartPosition[1] = 0.0f;
    object.StartPosition[2] = 0.0f;

    const int invalidKeyCounts[] = {
        WorldObject::TryGetAnimationKeyCount(models, 2, 0, 0),
        WorldObject::TryGetAnimationKeyCount(models, 2, 1, 2),
        WorldObject::TryGetAnimationKeyCount(models, 2, 1, 0),
        -4,
    };

    for (int keyCount : invalidKeyCounts)
    {
        std::vector<RecordedPass> passes;
        WorldObject::RenderCharacterAfterImagePasses(&object, keyCount, 1.5f, 0.5f, [&]() {
            passes.push_back(RecordedPass{
                object.Alpha,
                object.AnimationFrame,
                {object.Position[0], object.Position[1], object.Position[2]},
            });
        });

        REQUIRE(passes.size() == 1);
        CHECK(passes[0].Alpha == doctest::Approx(0.4f));
        CHECK(passes[0].Frame == doctest::Approx(5.0f));
        CHECK(passes[0].Position[0] == doctest::Approx(12.0f));
        CHECK(passes[0].Position[1] == doctest::Approx(24.0f));
        CHECK(passes[0].Position[2] == doctest::Approx(36.0f));
    }
}
