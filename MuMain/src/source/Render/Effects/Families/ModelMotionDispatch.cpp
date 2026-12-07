// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "ModelMotion.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (ModelMotion::*)()>;
constexpr Entry unsorted[] = {
    {9, &ModelMotion::On9},
    {BITMAP_SHINY + 6, &ModelMotion::OnBitmapShiny6},
    {BITMAP_LIGHT, &ModelMotion::OnBitmapLight},
    {MODEL_BIG_METEO1, &ModelMotion::OnModelBigMeteo1},
    {MODEL_BIG_METEO2, &ModelMotion::OnModelBigMeteo1},
    {MODEL_BIG_METEO3, &ModelMotion::OnModelBigMeteo1},
    {MODEL_SNOW2, &ModelMotion::OnModelSnow2},
    {MODEL_SNOW3, &ModelMotion::OnModelSnow2},
    {MODEL_STONE1, &ModelMotion::OnModelSnow2},
    {MODEL_STONE2, &ModelMotion::OnModelSnow2},
    {MODEL_BONE1, &ModelMotion::OnModelBone1},
    {MODEL_BONE2, &ModelMotion::OnModelBone1},
    {MODEL_BIG_STONE1, &ModelMotion::OnModelBone1},
    {MODEL_BIG_STONE2, &ModelMotion::OnModelBone1},
    {MODEL_SNOW1, &ModelMotion::OnModelSnow1},
    {MODEL_TOTEMGOLEM_PART1, &ModelMotion::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART2, &ModelMotion::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART3, &ModelMotion::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART4, &ModelMotion::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART5, &ModelMotion::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART6, &ModelMotion::OnModelTotemgolemPart1},
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_L, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_L2, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_SHOULDER, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_R, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_R2, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_CONE_L, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_CONE_R, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_PELVIS, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STOMACH, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_NECK, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_L, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_L2, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_SHOULDER_L, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_SHOULDER_R, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R2, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R3, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_1, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_2, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_3, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_4, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_5, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_6, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_PELVIS, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STOMACH, &ModelMotion::OnModelTotemgolemPart1},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_NECK, &ModelMotion::OnModelTotemgolemPart1},
#endif
    {MODEL_SHADOW_PAWN_ANKLE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_ANKLE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_BELT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_CHEST, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_HELMET, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_KNEE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_KNEE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_WRIST_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_WRIST_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_ANKLE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_ANKLE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_BELT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_CHEST, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_HELMET, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_KNEE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_KNEE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_WRIST_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_WRIST_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_ANKLE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_ANKLE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_BELT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_CHEST, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_HELMET, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_KNEE_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_KNEE_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_WRIST_LEFT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_WRIST_RIGHT, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART1, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART2, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART3, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART4, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART5, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART6, &ModelMotion::OnModelShadowPawnAnkleLeft},
    {MODEL_FEATHER_FOREIGN, &ModelMotion::OnModelFeatherForeign},
    {BITMAP_JOINT_FORCE, &ModelMotion::OnBitmapJointForce},
    {MODEL_FEATHER, &ModelMotion::OnModelFeather},
    {BITMAP_RING_OF_GRADATION, &ModelMotion::OnBitmapRingOfGradation},
    {MODEL_EFFECT_UMBRELLA_DIE, &ModelMotion::OnModelEffectUmbrellaDie},
    {MODEL_EFFECT_UMBRELLA_GOLD, &ModelMotion::OnModelEffectUmbrellaGold},
    {MODEL_EFFECT_EG_GUARDIANDEFENDER_ATTACK2, &ModelMotion::OnModelEffectEgGuardiandefenderAttack2},
    {BITMAP_SHINY + 4, &ModelMotion::OnBitmapShiny4},
    {MODEL_SUMMONER_EQUIP_HEAD_LAGUL, &ModelMotion::OnModelSummonerEquipHeadLagul},
    {BITMAP_FIRE + 1, &ModelMotion::OnBitmapFire1},
    {MODEL_EFFECT_BROKEN_ICE0, &ModelMotion::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE1, &ModelMotion::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE2, &ModelMotion::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE3, &ModelMotion::OnModelEffectBrokenIce0},
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE1, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE2, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE3, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE4, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE5, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE1, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE2, &ModelMotion::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE3, &ModelMotion::OnModelEffectBrokenIce0},
#endif
    {MODEL_ICE, &ModelMotion::OnModelIce},
    {MODEL_FIRE, &ModelMotion::OnModelFire},
    {MODEL_STREAMOFICEBREATH, &ModelMotion::OnModelStreamoficebreath},
    {BITMAP_MAGIC + 1, &ModelMotion::OnBitmapMagic1},
    {BITMAP_MAGIC + 2, &ModelMotion::OnBitmapMagic1},
    {MODEL_SWELL_OF_MAGICPOWER, &ModelMotion::OnModelSwellOfMagicpower},
    {MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, &ModelMotion::OnModelSwellOfMagicpowerBuffEff},
    {MODEL_STAR_SHINE, &ModelMotion::OnModelStarShine},
    {BITMAP_SPARK + 2, &ModelMotion::OnBitmapSpark2},
    {BITMAP_SPARK + 1, &ModelMotion::OnBitmapSpark1},
    {BITMAP_ENERGY, &ModelMotion::OnBitmapEnergy},
    {MODEL_LIGHTNING_ORB, &ModelMotion::OnModelLightningOrb},
    {BITMAP_LIGHTNING + 1, &ModelMotion::OnBitmapLightning1},
    {BITMAP_JOINT_THUNDER + 1, &ModelMotion::OnBitmapJointThunder1},
    {MODEL_SKILL_FURY_STRIKE + 1, &ModelMotion::OnModelSkillFuryStrike1},
    {MODEL_SKILL_FURY_STRIKE + 3, &ModelMotion::OnModelSkillFuryStrike3},
    {MODEL_SKILL_FURY_STRIKE + 2, &ModelMotion::OnModelSkillFuryStrike2},
    {MODEL_SKILL_FURY_STRIKE + 4, &ModelMotion::OnModelSkillFuryStrike4},
    {MODEL_SKILL_FURY_STRIKE + 6, &ModelMotion::OnModelSkillFuryStrike6},
    {MODEL_SKILL_FURY_STRIKE + 5, &ModelMotion::OnModelSkillFuryStrike5},
    {MODEL_SKILL_FURY_STRIKE + 7, &ModelMotion::OnModelSkillFuryStrike7},
    {MODEL_SKILL_FURY_STRIKE + 8, &ModelMotion::OnModelSkillFuryStrike8},
    {MODEL_EFFECT_SAPITRES_ATTACK_1, &ModelMotion::OnModelEffectSapitresAttack1},
    {MODEL_WOOSISTONE, &ModelMotion::OnModelWoosistone},
    {MODEL_GATE, &ModelMotion::OnModelGate},
    {MODEL_GATE + 1, &ModelMotion::OnModelGate},
    {MODEL_STONE_COFFIN, &ModelMotion::OnModelStoneCoffin},
    {MODEL_STONE_COFFIN + 1, &ModelMotion::OnModelStoneCoffin},
    {MODEL_PIERCING + 1, &ModelMotion::OnModelPiercing1},
    {MODEL_ARROW_GAMBLE, &ModelMotion::OnModelArrowGamble},
    {MODEL_ARROWSRE06, &ModelMotion::OnModelArrowsre06},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome ModelMotion::Dispatch()
{
    const int kind  = o->Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
