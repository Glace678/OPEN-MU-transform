// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "ParticleBirth.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (ParticleBirth::*)()>;
constexpr Entry unsorted[] = {
    {BITMAP_EFFECT, &ParticleBirth::OnBitmapEffect},
    {BITMAP_FLOWER01, &ParticleBirth::OnBitmapFlower01},
    {BITMAP_FLOWER01 + 1, &ParticleBirth::OnBitmapFlower01},
    {BITMAP_FLOWER01 + 2, &ParticleBirth::OnBitmapFlower01},
    {BITMAP_BUBBLE, &ParticleBirth::OnBitmapBubble},
    {BITMAP_LEAF_TOTEMGOLEM, &ParticleBirth::OnBitmapLeafTotemgolem},
    {BITMAP_LIGHT + 2, &ParticleBirth::OnBitmapLight2},
    {BITMAP_BLUE_BLUR, &ParticleBirth::OnBitmapBlueBlur},
    {BITMAP_CLUD64, &ParticleBirth::OnBitmapClud64},
    {BITMAP_LIGHT + 3, &ParticleBirth::OnBitmapLight3},
    {BITMAP_LIGHT + 1, &ParticleBirth::OnBitmapLight1},
    {BITMAP_EXPLOTION_MONO, &ParticleBirth::OnBitmapExplotionMono},
    {BITMAP_EXPLOTION, &ParticleBirth::OnBitmapExplotionMono},
    {BITMAP_EXPLOTION + 1, &ParticleBirth::OnBitmapExplotion1},
    {BITMAP_SHINY, &ParticleBirth::OnBitmapShiny},
    {BITMAP_SHINY + 1, &ParticleBirth::OnBitmapShiny1},
    {BITMAP_SHINY + 2, &ParticleBirth::OnBitmapShiny2},
    {BITMAP_SHINY + 4, &ParticleBirth::OnBitmapShiny4},
    {BITMAP_SHINY + 6, &ParticleBirth::OnBitmapShiny6},
    {BITMAP_PIN_LIGHT, &ParticleBirth::OnBitmapPinLight},
    {BITMAP_SNOW_EFFECT_1, &ParticleBirth::OnBitmapSnowEffect1},
    {BITMAP_SNOW_EFFECT_2, &ParticleBirth::OnBitmapSnowEffect1},
    {BITMAP_DS_EFFECT, &ParticleBirth::OnBitmapDsEffect},
    {BITMAP_BLOOD, &ParticleBirth::OnBitmapBlood},
    {BITMAP_BLOOD + 1, &ParticleBirth::OnBitmapBlood},
    {BITMAP_LIGHT, &ParticleBirth::OnBitmapLight},
    {BITMAP_POUNDING_BALL, &ParticleBirth::OnBitmapPoundingBall},
    {BITMAP_HOLE, &ParticleBirth::OnBitmapHole},
    {BITMAP_PLUS, &ParticleBirth::OnBitmapPlus},
    {BITMAP_CURSEDTEMPLE_EFFECT_MASKER, &ParticleBirth::OnBitmapCursedtempleEffectMasker},
    {BITMAP_AG_ADDITION_EFFECT, &ParticleBirth::OnBitmapAgAdditionEffect},
    {BITMAP_FLARE_BLUE, &ParticleBirth::OnBitmapFlareBlue},
    {BITMAP_FLARE + 1, &ParticleBirth::OnBitmapFlare1},
    {BITMAP_FLARE, &ParticleBirth::OnBitmapFlare},
    {BITMAP_SPARK, &ParticleBirth::OnBitmapSpark},
    {BITMAP_SPARK + 1, &ParticleBirth::OnBitmapSpark1},
    {BITMAP_SPARK + 2, &ParticleBirth::OnBitmapSpark2},
    {BITMAP_FLARE_RED, &ParticleBirth::OnBitmapFlareRed},
    {BITMAP_SWORD_FORCE, &ParticleBirth::OnBitmapSwordForce},
    {BITMAP_SWORD_EFFECT_MONO, &ParticleBirth::OnBitmapSwordEffectMono},
    {BITMAP_LIGHTNING + 1, &ParticleBirth::OnBitmapLightning1},
    {BITMAP_LIGHTNING, &ParticleBirth::OnBitmapLightning},
    {BITMAP_CHROME_ENERGY2, &ParticleBirth::OnBitmapChromeEnergy2},
    {BITMAP_ENERGY, &ParticleBirth::OnBitmapEnergy},
    {BITMAP_TWINTAIL_WATER, &ParticleBirth::OnBitmapTwintailWater},
    {BITMAP_LIGHTNING_MEGA1, &ParticleBirth::OnBitmapLightningMega1},
    {BITMAP_LIGHTNING_MEGA2, &ParticleBirth::OnBitmapLightningMega1},
    {BITMAP_LIGHTNING_MEGA3, &ParticleBirth::OnBitmapLightningMega1},
    {BITMAP_SHOCK_WAVE, &ParticleBirth::OnBitmapShockWave},
    {BITMAP_CHROME2, &ParticleBirth::OnBitmapChrome2},
    {BITMAP_FIRE_CURSEDLICH, &ParticleBirth::OnBitmapFireCursedlich},
    {BITMAP_FIRE_HIK2_MONO, &ParticleBirth::OnBitmapFireCursedlich},
    {BITMAP_SUMMON_SAHAMUTT_EXPLOSION, &ParticleBirth::OnBitmapSummonSahamuttExplosion},
    {BITMAP_FIRE, &ParticleBirth::OnBitmapFire},
    {BITMAP_FIRE + 2, &ParticleBirth::OnBitmapFire},
    {BITMAP_FIRE + 3, &ParticleBirth::OnBitmapFire},
    {BITMAP_FIRE + 1, &ParticleBirth::OnBitmapFire1},
    {BITMAP_FLAME, &ParticleBirth::OnBitmapFlame},
    {BITMAP_FIRE_RED, &ParticleBirth::OnBitmapFireRed},
    {BITMAP_SMOKE, &ParticleBirth::OnBitmapSmoke},
    {BITMAP_SMOKE + 1, &ParticleBirth::OnBitmapSmoke1},
    {BITMAP_SMOKE + 4, &ParticleBirth::OnBitmapSmoke1},
    {BITMAP_SMOKE + 2, &ParticleBirth::OnBitmapSmoke2},
    {BITMAP_SMOKE + 3, &ParticleBirth::OnBitmapSmoke3},
    {BITMAP_SMOKELINE1, &ParticleBirth::OnBitmapSmokeline1},
    {BITMAP_SMOKELINE2, &ParticleBirth::OnBitmapSmokeline1},
    {BITMAP_SMOKELINE3, &ParticleBirth::OnBitmapSmokeline1},
    {BITMAP_FIRE_HIK1, &ParticleBirth::OnBitmapFireHik1},
    {BITMAP_FIRE_HIK1_MONO, &ParticleBirth::OnBitmapFireHik1},
    {BITMAP_FIRE_HIK3, &ParticleBirth::OnBitmapFireHik3},
    {BITMAP_FIRE_HIK3_MONO, &ParticleBirth::OnBitmapFireHik3},
    {BITMAP_SPOT_WATER, &ParticleBirth::OnBitmapSpotWater},
    {BITMAP_CLOUD, &ParticleBirth::OnBitmapCloud},
    {BITMAP_TORCH_FIRE, &ParticleBirth::OnBitmapTorchFire},
    {BITMAP_GHOST_CLOUD1, &ParticleBirth::OnBitmapGhostCloud1},
    {BITMAP_GHOST_CLOUD2, &ParticleBirth::OnBitmapGhostCloud1},
    {BITMAP_ADV_SMOKE, &ParticleBirth::OnBitmapAdvSmoke},
    {BITMAP_ADV_SMOKE + 1, &ParticleBirth::OnBitmapAdvSmoke1},
    {BITMAP_TRUE_FIRE, &ParticleBirth::OnBitmapTrueFire},
    {BITMAP_TRUE_BLUE, &ParticleBirth::OnBitmapTrueFire},
    {BITMAP_WATERFALL_1, &ParticleBirth::OnBitmapWaterfall1},
    {BITMAP_WATERFALL_5, &ParticleBirth::OnBitmapWaterfall5},
    {BITMAP_WATERFALL_2, &ParticleBirth::OnBitmapWaterfall2},
    {BITMAP_WATERFALL_3, &ParticleBirth::OnBitmapWaterfall3},
    {BITMAP_WATERFALL_4, &ParticleBirth::OnBitmapWaterfall3},
    {BITMAP_RAKLION_CLOUDS, &ParticleBirth::OnBitmapRaklionClouds},
    {BITMAP_RAIN_CIRCLE, &ParticleBirth::OnBitmapRainCircle},
    {BITMAP_RAIN_CIRCLE + 1, &ParticleBirth::OnBitmapRainCircle},
    {BITMAP_MAGIC, &ParticleBirth::OnBitmapMagic},
    {BITMAP_MAGIC + 1, &ParticleBirth::OnBitmapMagic1},
    {BITMAP_ORORA, &ParticleBirth::OnBitmapOrora},
    {BITMAP_GM_AURORA, &ParticleBirth::OnBitmapGmAurora},
    {BITMAP_CHERRYBLOSSOM_EVENT_PETAL, &ParticleBirth::OnBitmapCherryblossomEventPetal},
    {BITMAP_CHERRYBLOSSOM_EVENT_FLOWER, &ParticleBirth::OnBitmapCherryblossomEventFlower},
    {BITMAP_FIRECRACKER, &ParticleBirth::OnBitmapFirecracker},
    {BITMAP_SBUMB, &ParticleBirth::OnBitmapSbumb},
    {BITMAP_DAMAGE1, &ParticleBirth::OnBitmapDamage1},
    {BITMAP_DAMAGE2, &ParticleBirth::OnBitmapDamage2},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome ParticleBirth::Dispatch()
{
    const int kind  = o->Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
