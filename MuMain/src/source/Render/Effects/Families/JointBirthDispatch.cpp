// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "JointBirth.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (JointBirth::*)()>;
constexpr Entry unsorted[] = {
    {BITMAP_SCOLPION_TAIL, &JointBirth::OnBitmapScolpionTail},
    {BITMAP_PIERCING, &JointBirth::OnBitmapPiercing},
    {BITMAP_JOINT_ENERGY, &JointBirth::OnBitmapJointEnergy},
    {BITMAP_JOINT_HEALING, &JointBirth::OnBitmapJointHealing},
    {BITMAP_LIGHT, &JointBirth::OnBitmapLight},
    {BITMAP_PIN_LIGHT, &JointBirth::OnBitmapPinLight},
    {BITMAP_2LINE_GHOST, &JointBirth::OnBitmap2LineGhost},
    {BITMAP_FLASH, &JointBirth::OnBitmapFlash},
    {BITMAP_JOINT_SPIRIT, &JointBirth::OnBitmapJointSpirit},
    {BITMAP_JOINT_SPIRIT2, &JointBirth::OnBitmapJointSpirit},
    {BITMAP_JOINT_LASER, &JointBirth::OnBitmapJointLaser},
    {BITMAP_JOINT_SPARK, &JointBirth::OnBitmapJointSpark},
    {BITMAP_JOINT_LASER + 1, &JointBirth::OnBitmapJointLaser1},
    {BITMAP_BLUR + 1, &JointBirth::OnBitmapJointLaser1},
    {BITMAP_SPARK + 1, &JointBirth::OnBitmapSpark1},
    {BITMAP_SMOKE, &JointBirth::OnBitmapSmoke},
    {BITMAP_JOINT_FIRE, &JointBirth::OnBitmapJointFire},
    {BITMAP_LAVA, &JointBirth::OnBitmapLava},
    {MODEL_FENRIR_SKILL_THUNDER, &JointBirth::OnModelFenrirSkillThunder},
    {BITMAP_JOINT_THUNDER, &JointBirth::OnBitmapJointThunder},
    {BITMAP_JOINT_THUNDER + 1, &JointBirth::OnBitmapJointThunder1},
    {MODEL_SPEARSKILL, &JointBirth::OnModelSpearskill},
    {BITMAP_FLARE, &JointBirth::OnBitmapFlare},
    {BITMAP_FLARE_BLUE, &JointBirth::OnBitmapFlare},
    {BITMAP_FLARE + 1, &JointBirth::OnBitmapFlare1},
    {BITMAP_JOINT_FORCE, &JointBirth::OnBitmapJointForce},
    {BITMAP_FLARE_FORCE, &JointBirth::OnBitmapFlareForce},
    {BITMAP_FORCEPILLAR, &JointBirth::OnBitmapForcepillar},
    {BITMAP_DRAIN_LIFE_GHOST, &JointBirth::OnBitmapDrainLifeGhost},
    {BITMAP_SWORDEFF, &JointBirth::OnBitmapSwordeff},
    {BITMAP_GROUND_WIND, &JointBirth::OnBitmapGroundWind},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome JointBirth::Dispatch()
{
    const int kind  = Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
