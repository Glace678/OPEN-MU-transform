// Purpose: compare production opaque and after-character visits with an independent scalar map oracle.
// Entry points: Expected, ExpectedBounds and spatial equivalence.
// Collaborators: Real map pass dispatch and the 1,536-object fixture.
// Invariant: Compare ordered output including duplicate passes, not an unordered visibility set.

#include "doctest.h"
#include "WorldPassFixture.h"

namespace
{
bool InRange(float x, float y, float radius)
{
    const double reach = 25.0 - radius * 0.08;
    return std::abs(x - g_Camera.Position[0] * 0.01) <= reach
        && std::abs(y - g_Camera.Position[1] * 0.01) <= reach;
}

Box ExpectedBounds(const OBJECT& o)
{
    Box b;
    for (int k = 0; k < 3; ++k)
    {
        float shift = o.EnableBoneMatrix ? o.localBone[k] : o.Position[k];
        b.low[k] = o.BoundingBoxMin[k] + shift;
        b.high[k] = o.BoundingBoxMax[k] + shift;
    }
    return b;
}

bool Special(const OBJECT& o, int map, bool after)
{
    const int t = o.Type;
    if (map == 39)
        return after ? t == MODEL_STORM3 : t == 0 || t == MODEL_STORM2;
    if (map == 73 && !after)
    {
        const float limit = 3200;
        const bool landmark = (t >= 122 && t <= 124) || t == 126 || t == 127 || t == 129 || t == 159;
        const float distance = std::hypot(o.Position[0] - g_Camera.Position[0], o.Position[1] - g_Camera.Position[1]);
        return InRange(o.Position[0] * .01f, o.Position[1] * .01f, -500)
            && ((landmark && distance < limit * 2) || (t <= 160 && distance < limit));
    }
    if (map == 74 && !after)
        return t == 129 || t == 98;
    const bool town = map == 51;
    const bool listed = town ? (t == 4 || (t >= 5 && t <= 14) || t == 87 || t == 88 || t == 129)
                             : t == 16 || t == 67 || t == 68;
    const bool inIce = map == 57 || map == 58;
    bool selected = (map == 63 || map == 66) && listed;
    if (town)
        selected = after ? t == 89 : listed;
    if (inIce)
        selected = after ? t == 76 : t == 30 || t == 31;
    return selected && InRange(o.Position[0] * .01f, o.Position[1] * .01f, town ? -400 : -600);
}

bool Separate(int t, int map, bool after)
{
    if (map == 73)
        return !after;
    if (map == 74)
        return !after && (t == 129 || t == 98);
    if (map == 51)
        return after ? t == 89 : (t >= 5 && t <= 14) || t == 4 || t == 87 || t == 88 || t == 129;
    if (map == 57 || map == 58)
        return after ? t == 76 : t == 30 || t == 31 || t == 76;
    return (map == 63 || map == 66) && (t == 16 || t == 67 || t == 68);
}

bool Normal(const OBJECT& o, int map, bool after, int block)
{
    if ((after && !o.m_bRenderAfterCharacter) || Separate(o.Type, map, after))
        return false;
    if (map == 2 && o.Type == 100 && player.Level < (after ? 80 : 50))
        return false;
    if (g_Camera.TopViewEnable)
        return true;
    const float range = (map == 10 ? -10.0f : 0.0f) + o.CollisionRange;
    return InRange(float(block / 16 * 16 + 8), float(block % 16 * 16 + 8), -180.0f)
        && InRange(o.Position[0] * .01f, o.Position[1] * .01f, range);
}

void Append(std::vector<Draw>& result, int map, bool after, int block, bool special)
{
    for (int i = 0; i < WorldTest::PerBlock; ++i)
    {
        const auto& o = WorldTest::props[block * WorldTest::PerBlock + i];
        const bool accept = special ? Special(o, map, after) : Normal(o, map, after, block);
        if (o.Live && accept)
            result.push_back({o.id, after, ExpectedBounds(o)});
    }
}

std::vector<Draw> Expected(int map)
{
    std::vector<Draw> result;
    const bool after = map == 37 || map == 39 || map == 51 || map == 57 || map == 58 || map == 63 || map == 66;
    for (int pass = 0; pass < (after ? 2 : 1); ++pass)
    {
        for (int block = 0; block < 256; ++block)
        {
            Append(result, map, pass == 1, block, true);
            Append(result, map, pass == 1, block, false);
        }
    }
    return result;
}
void VerifyCamera(int camera, bool overhead, int map)
{
    CAPTURE(camera);
    CAPTURE(overhead);
    CAPTURE(map);
    WorldTest::ResetGrid(map, camera, overhead);
    const auto links = WorldTest::LinkIds();
    REQUIRE(links.size() == 1536);
    WorldTest::EvaluatePasses();
    CHECK(recorded == Expected(map));
    CHECK(links == WorldTest::LinkIds());
    for (int block = 0; block < 256; ++block)
        CHECK(ObjectBlock[block].Tail->id == (block + 1) * WorldTest::PerBlock - 1);
}
}

TEST_CASE("world objects - 16 by 16 spatial map culling ordering links and bounds match scalar oracle")
{
    for (int map : {0, 2, 10, 37, 39, 51, 57, 58, 63, 66, 73, 74})
        for (const int camera : {0, 5200, 12900, 24000})
        {
            VerifyCamera(camera, false, map);
            VerifyCamera(camera, true, map);
        }
}

TEST_CASE("world fixture culling includes the exact tile edge but not its adjacent outside float")
{
    const auto previous = g_Camera;
    g_Camera = {{12900.f, 13300.f, 30.f}, false};
    CHECK(TestFrustrum2D(72.f, 133.f, -400.f));
    CHECK(TestFrustrum2D(186.f, 133.f, -400.f));
    CHECK(TestFrustrum2D(129.f, 76.f, -400.f));
    CHECK(TestFrustrum2D(129.f, 190.f, -400.f));
    CHECK_FALSE(TestFrustrum2D(std::nextafter(72.f, 0.f), 133.f, -400.f));
    CHECK_FALSE(TestFrustrum2D(std::nextafter(186.f, 200.f), 133.f, -400.f));
    CHECK_FALSE(TestFrustrum2D(129.f, std::nextafter(76.f, 0.f), -400.f));
    CHECK_FALSE(TestFrustrum2D(129.f, std::nextafter(190.f, 200.f), -400.f));
    g_Camera = previous;
}
