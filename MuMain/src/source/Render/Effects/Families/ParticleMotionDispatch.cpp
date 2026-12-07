// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "ParticleMotion.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (ParticleMotion::*)()>;
constexpr Entry unsorted[] = {
    {BITMAP_EFFECT, &ParticleMotion::OnBitmapEffect},
    {BITMAP_FLOWER01, &ParticleMotion::OnBitmapFlower01},
    {BITMAP_FLOWER01 + 1, &ParticleMotion::OnBitmapFlower01},
    {BITMAP_FLOWER01 + 2, &ParticleMotion::OnBitmapFlower01},
    {BITMAP_BLUE_BLUR, &ParticleMotion::OnBitmapBlueBlur},
    {BITMAP_LIGHT + 2, &ParticleMotion::OnBitmapLight2},
    {BITMAP_BUBBLE, &ParticleMotion::OnBitmapBubble},
    {BITMAP_EXPLOTION_MONO, &ParticleMotion::OnBitmapExplotionMono},
    {BITMAP_EXPLOTION, &ParticleMotion::OnBitmapExplotionMono},
    {BITMAP_EXPLOTION + 1, &ParticleMotion::OnBitmapExplotion1},
    {BITMAP_LEAF_TOTEMGOLEM, &ParticleMotion::OnBitmapLeafTotemgolem},
    {BITMAP_CLUD64, &ParticleMotion::OnBitmapClud64},
    {BITMAP_LIGHT + 3, &ParticleMotion::OnBitmapLight3},
    {BITMAP_LIGHT + 1, &ParticleMotion::OnBitmapLight1},
    {BITMAP_BLOOD, &ParticleMotion::OnBitmapBlood},
    {BITMAP_BLOOD + 1, &ParticleMotion::OnBitmapBlood},
    {BITMAP_SHINY, &ParticleMotion::OnBitmapShiny},
    {BITMAP_SHINY + 1, &ParticleMotion::OnBitmapShiny1},
    {BITMAP_SHINY + 2, &ParticleMotion::OnBitmapShiny2},
    {BITMAP_SHINY + 4, &ParticleMotion::OnBitmapShiny4},
    {BITMAP_SHINY + 6, &ParticleMotion::OnBitmapShiny6},
    {BITMAP_PIN_LIGHT, &ParticleMotion::OnBitmapPinLight},
    {BITMAP_SNOW_EFFECT_1, &ParticleMotion::OnBitmapSnowEffect1},
    {BITMAP_SNOW_EFFECT_2, &ParticleMotion::OnBitmapSnowEffect1},
    {BITMAP_DS_EFFECT, &ParticleMotion::OnBitmapDsEffect},
    {BITMAP_LIGHT, &ParticleMotion::OnBitmapLight},
    {BITMAP_POUNDING_BALL, &ParticleMotion::OnBitmapPoundingBall},
    {BITMAP_HOLE, &ParticleMotion::OnBitmapHole},
    {BITMAP_PLUS, &ParticleMotion::OnBitmapPlus},
    {BITMAP_CURSEDTEMPLE_EFFECT_MASKER, &ParticleMotion::OnBitmapCursedtempleEffectMasker},
    {BITMAP_AG_ADDITION_EFFECT, &ParticleMotion::OnBitmapAgAdditionEffect},
    {BITMAP_FLARE_BLUE, &ParticleMotion::OnBitmapFlareBlue},
    {BITMAP_FLARE + 1, &ParticleMotion::OnBitmapFlare1},
    {BITMAP_FLARE, &ParticleMotion::OnBitmapFlare},
    {BITMAP_FLARE_RED, &ParticleMotion::OnBitmapFlareRed},
    {BITMAP_SPARK, &ParticleMotion::OnBitmapSpark},
    {BITMAP_SPARK + 1, &ParticleMotion::OnBitmapSpark1},
    {BITMAP_SPARK + 2, &ParticleMotion::OnBitmapSpark2},
    {BITMAP_SWORD_FORCE, &ParticleMotion::OnBitmapSwordForce},
    {BITMAP_SWORD_EFFECT_MONO, &ParticleMotion::OnBitmapSwordEffectMono},
    {BITMAP_GM_AURORA, &ParticleMotion::OnBitmapGmAurora},
    {BITMAP_MAGIC + 1, &ParticleMotion::OnBitmapMagic1},
    {BITMAP_RAIN_CIRCLE, &ParticleMotion::OnBitmapRainCircle},
    {BITMAP_RAIN_CIRCLE + 1, &ParticleMotion::OnBitmapRainCircle},
    {BITMAP_MAGIC, &ParticleMotion::OnBitmapMagic},
    {BITMAP_ORORA, &ParticleMotion::OnBitmapOrora},
    {BITMAP_SUMMON_SAHAMUTT_EXPLOSION, &ParticleMotion::OnBitmapSummonSahamuttExplosion},
    {BITMAP_FIRE_CURSEDLICH, &ParticleMotion::OnBitmapFireCursedlich},
    {BITMAP_FIRE_HIK2_MONO, &ParticleMotion::OnBitmapFireCursedlich},
    {BITMAP_FIRE, &ParticleMotion::OnBitmapFire},
    {BITMAP_FIRE + 2, &ParticleMotion::OnBitmapFire},
    {BITMAP_FIRE + 3, &ParticleMotion::OnBitmapFire},
    {BITMAP_FIRE + 1, &ParticleMotion::OnBitmapFire1},
    {BITMAP_FLAME, &ParticleMotion::OnBitmapFlame},
    {BITMAP_FIRE_RED, &ParticleMotion::OnBitmapFireRed},
    {BITMAP_FIRE_HIK1, &ParticleMotion::OnBitmapFireHik1},
    {BITMAP_FIRE_HIK1_MONO, &ParticleMotion::OnBitmapFireHik1},
    {BITMAP_FIRE_HIK3, &ParticleMotion::OnBitmapFireHik3},
    {BITMAP_FIRE_HIK3_MONO, &ParticleMotion::OnBitmapFireHik3},
    {BITMAP_TORCH_FIRE, &ParticleMotion::OnBitmapTorchFire},
    {BITMAP_TRUE_FIRE, &ParticleMotion::OnBitmapTrueFire},
    {BITMAP_TRUE_BLUE, &ParticleMotion::OnBitmapTrueFire},
    {BITMAP_SPOT_WATER, &ParticleMotion::OnBitmapSpotWater},
    {BITMAP_SMOKE, &ParticleMotion::OnBitmapSmoke},
    {BITMAP_SMOKE + 2, &ParticleMotion::OnBitmapSmoke2},
    {BITMAP_SMOKE + 3, &ParticleMotion::OnBitmapSmoke3},
    {BITMAP_SMOKELINE1, &ParticleMotion::OnBitmapSmokeline1},
    {BITMAP_SMOKELINE2, &ParticleMotion::OnBitmapSmokeline1},
    {BITMAP_SMOKELINE3, &ParticleMotion::OnBitmapSmokeline1},
    {BITMAP_SMOKE + 1, &ParticleMotion::OnBitmapSmoke1},
    {BITMAP_SMOKE + 4, &ParticleMotion::OnBitmapSmoke1},
    {BITMAP_GHOST_CLOUD1, &ParticleMotion::OnBitmapGhostCloud1},
    {BITMAP_GHOST_CLOUD2, &ParticleMotion::OnBitmapGhostCloud1},
    {BITMAP_CLOUD, &ParticleMotion::OnBitmapCloud},
    {BITMAP_ADV_SMOKE, &ParticleMotion::OnBitmapAdvSmoke},
    {BITMAP_ADV_SMOKE + 1, &ParticleMotion::OnBitmapAdvSmoke1},
    {BITMAP_WATERFALL_1, &ParticleMotion::OnBitmapWaterfall1},
    {BITMAP_WATERFALL_5, &ParticleMotion::OnBitmapWaterfall5},
    {BITMAP_WATERFALL_2, &ParticleMotion::OnBitmapWaterfall2},
    {BITMAP_WATERFALL_3, &ParticleMotion::OnBitmapWaterfall3},
    {BITMAP_WATERFALL_4, &ParticleMotion::OnBitmapWaterfall3},
    {BITMAP_RAKLION_CLOUDS, &ParticleMotion::OnBitmapRaklionClouds},
    {BITMAP_LIGHTNING + 1, &ParticleMotion::OnBitmapLightning1},
    {BITMAP_LIGHTNING, &ParticleMotion::OnBitmapLightning},
    {BITMAP_CHROME_ENERGY2, &ParticleMotion::OnBitmapChromeEnergy2},
    {BITMAP_ENERGY, &ParticleMotion::OnBitmapEnergy},
    {BITMAP_TWINTAIL_WATER, &ParticleMotion::OnBitmapTwintailWater},
    {BITMAP_LIGHTNING_MEGA1, &ParticleMotion::OnBitmapLightningMega1},
    {BITMAP_LIGHTNING_MEGA2, &ParticleMotion::OnBitmapLightningMega1},
    {BITMAP_LIGHTNING_MEGA3, &ParticleMotion::OnBitmapLightningMega1},
    {BITMAP_SHOCK_WAVE, &ParticleMotion::OnBitmapShockWave},
    {BITMAP_CHROME2, &ParticleMotion::OnBitmapChrome2},
    {BITMAP_CHERRYBLOSSOM_EVENT_PETAL, &ParticleMotion::OnBitmapCherryblossomEventPetal},
    {BITMAP_CHERRYBLOSSOM_EVENT_FLOWER, &ParticleMotion::OnBitmapCherryblossomEventFlower},
    {BITMAP_FIRECRACKER, &ParticleMotion::OnBitmapFirecracker},
    {BITMAP_SBUMB, &ParticleMotion::OnBitmapSbumb},
    {BITMAP_DAMAGE1, &ParticleMotion::OnBitmapDamage1},
    {BITMAP_DAMAGE2, &ParticleMotion::OnBitmapDamage2},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome ParticleMotion::Dispatch()
{
    const int kind  = o->Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
