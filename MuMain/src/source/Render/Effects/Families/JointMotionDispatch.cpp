// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "JointMotion.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (JointMotion::*)()>;
constexpr Entry unsorted[] = {
    {BITMAP_JOINT_LASER, &JointMotion::OnBitmapJointLaser},
    {BITMAP_JOINT_SPARK, &JointMotion::OnBitmapJointSpark},
    {BITMAP_SPARK + 1, &JointMotion::OnBitmapSpark1},
    {BITMAP_SCOLPION_TAIL, &JointMotion::OnBitmapScolpionTail},
    {BITMAP_PIERCING, &JointMotion::OnBitmapPiercing},
    {BITMAP_JOINT_ENERGY, &JointMotion::OnBitmapJointEnergy},
    {BITMAP_JOINT_HEALING, &JointMotion::OnBitmapJointHealing},
    {BITMAP_LIGHT, &JointMotion::OnBitmapLight},
    {BITMAP_PIN_LIGHT, &JointMotion::OnBitmapPinLight},
    {BITMAP_2LINE_GHOST, &JointMotion::OnBitmap2LineGhost},
    {BITMAP_BLUR + 1, &JointMotion::OnBitmapBlur1},
    {BITMAP_JOINT_LASER + 1, &JointMotion::OnBitmapBlur1},
    {BITMAP_FLASH, &JointMotion::OnBitmapFlash},
    {BITMAP_JOINT_SPIRIT, &JointMotion::OnBitmapJointSpirit},
    {BITMAP_JOINT_SPIRIT2, &JointMotion::OnBitmapJointSpirit},
    {BITMAP_JOINT_FIRE, &JointMotion::OnBitmapJointFire},
    {BITMAP_SMOKE, &JointMotion::OnBitmapSmoke},
    {BITMAP_LAVA, &JointMotion::OnBitmapLava},
    {MODEL_SPEARSKILL, &JointMotion::OnModelSpearskill},
    {MODEL_FENRIR_SKILL_THUNDER, &JointMotion::OnModelFenrirSkillThunder},
    {BITMAP_JOINT_THUNDER, &JointMotion::OnBitmapJointThunder},
    {BITMAP_JOINT_THUNDER + 1, &JointMotion::OnBitmapJointThunder1},
    {BITMAP_FLARE, &JointMotion::OnBitmapFlare},
    {BITMAP_FLARE_BLUE, &JointMotion::OnBitmapFlare},
    {BITMAP_FLARE + 1, &JointMotion::OnBitmapFlare1},
    {BITMAP_JOINT_FORCE, &JointMotion::OnBitmapJointForce},
    {BITMAP_FLARE_FORCE, &JointMotion::OnBitmapFlareForce},
    {BITMAP_FORCEPILLAR, &JointMotion::OnBitmapForcepillar},
    {BITMAP_DRAIN_LIFE_GHOST, &JointMotion::OnBitmapDrainLifeGhost},
    {BITMAP_SWORDEFF, &JointMotion::OnBitmapSwordeff},
    {BITMAP_GROUND_WIND, &JointMotion::OnBitmapGroundWind},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome JointMotion::Dispatch()
{
    const int kind  = o->Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
