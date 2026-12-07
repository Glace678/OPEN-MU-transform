// 职责：按类型选择视觉动作族。
// 入口：Dispatch。
// 上游：特效驱动器。
// 下游：视觉族的单元实现。
// 不变量：未命中的分类不改变状态。
#include "stdafx.h"
#include "ModelBirth.h"
namespace EffectFamilies
{
namespace
{
using Entry                = std::pair<int, Outcome (ModelBirth::*)()>;
constexpr Entry unsorted[] = {
    {MODEL_DRAGON, &ModelBirth::OnModelDragon},
    {MODEL__SPEAR, &ModelBirth::OnModelSpear},
    {MODEL_SPEARSKILL, &ModelBirth::OnModelSpearskill},
    {MODEL_TAIL, &ModelBirth::OnModelTail},
    {MODEL_PIERCING, &ModelBirth::OnModelPiercing},
    {MODEL_PIERCING + 1, &ModelBirth::OnModelPiercing1},
    {MODEL_PIERCING2, &ModelBirth::OnModelPiercing2},
    {MODEL_PIER_PART, &ModelBirth::OnModelPierPart},
    {MODEL_ARROW_TANKER_HIT, &ModelBirth::OnModelArrowTankerHit},
    {MODEL_SKILL_JAVELIN, &ModelBirth::OnModelSkillJavelin},
    {MODEL_PROJECTILE, &ModelBirth::OnModelProjectile},
    {MODEL_ARROW_AUTOLOAD, &ModelBirth::OnModelArrowAutoload},
    {MODEL_INFINITY_ARROW, &ModelBirth::OnModelInfinityArrow},
    {MODEL_INFINITY_ARROW1, &ModelBirth::OnModelInfinityArrow1},
    {MODEL_INFINITY_ARROW2, &ModelBirth::OnModelInfinityArrow1},
    {MODEL_INFINITY_ARROW3, &ModelBirth::OnModelInfinityArrow1},
    {MODEL_IRON_RIDER_ARROW, &ModelBirth::OnModelIronRiderArrow},
    {MODEL_KENTAUROS_ARROW, &ModelBirth::OnModelKentaurosArrow},
    {MODEL_ARROWSRE06, &ModelBirth::OnModelArrowsre06},
    {MODEL_ARROW_BEST_CROSSBOW, &ModelBirth::OnModelArrowBestCrossbow},
    {MODEL_ARROW_DOUBLE, &ModelBirth::OnModelArrowDouble},
    {MODEL_ARROW_HOLY, &ModelBirth::OnModelArrowHoly},
    {MODEL_MULTI_SHOT1, &ModelBirth::OnModelMultiShot1},
    {MODEL_MULTI_SHOT2, &ModelBirth::OnModelMultiShot1},
    {MODEL_MULTI_SHOT3, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_STEEL, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_THUNDER, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_LASER, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_V, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_SAW, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_NATURE, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_WING, &ModelBirth::OnModelMultiShot1},
    {MODEL_LACEARROW, &ModelBirth::OnModelMultiShot1},
    {MODEL_DARK_SCREAM, &ModelBirth::OnModelMultiShot1},
    {MODEL_DARK_SCREAM_FIRE, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_SPARK, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_RING, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_TANKER, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_DARKSTINGER, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_GAMBLE, &ModelBirth::OnModelMultiShot1},
    {MODEL_ARROW_BOMB, &ModelBirth::OnModelArrowBomb},
    {BITMAP_SHOTGUN, &ModelBirth::OnBitmapShotgun},
    {MODEL_ARROW_DRILL, &ModelBirth::OnModelArrowDrill},
    {MODEL_ARROW_IMPACT, &ModelBirth::OnModelArrowImpact},
    {MODEL_SHIELD_CRASH, &ModelBirth::OnModelShieldCrash},
    {MODEL_SHIELD_CRASH2, &ModelBirth::OnModelShieldCrash2},
    {MODEL_MAYASTONE1, &ModelBirth::OnModelMayastone1},
    {MODEL_MAYASTONE2, &ModelBirth::OnModelMayastone1},
    {MODEL_MAYASTONE3, &ModelBirth::OnModelMayastone1},
    {MODEL_MAYASTONEFIRE, &ModelBirth::OnModelMayastonefire},
    {MODEL_WOOSISTONE, &ModelBirth::OnModelWoosistone},
    {MODEL_CURSEDTEMPLE_STATUE_PART1, &ModelBirth::OnModelCursedtempleStatuePart1},
    {MODEL_CURSEDTEMPLE_STATUE_PART2, &ModelBirth::OnModelCursedtempleStatuePart1},
    {MODEL_DUNGEON_STONE01, &ModelBirth::OnModelDungeonStone01},
    {MODEL_WARCRAFT, &ModelBirth::OnModelWarcraft},
    {MODEL_GATE, &ModelBirth::OnModelGate},
    {MODEL_GATE + 1, &ModelBirth::OnModelGate},
    {MODEL_STONE_COFFIN, &ModelBirth::OnModelStoneCoffin},
    {MODEL_STONE_COFFIN + 1, &ModelBirth::OnModelStoneCoffin},
    {MODEL_GROUND_STONE, &ModelBirth::OnModelGroundStone},
    {MODEL_GROUND_STONE2, &ModelBirth::OnModelGroundStone2},
    {MODEL_FLY_BIG_STONE1, &ModelBirth::OnModelFlyBigStone1},
    {MODEL_FLY_BIG_STONE2, &ModelBirth::OnModelFlyBigStone2},
    {MODEL_BIG_STONE_PART1, &ModelBirth::OnModelBigStonePart1},
    {MODEL_BIG_STONE_PART2, &ModelBirth::OnModelBigStonePart1},
    {MODEL_WALL_PART1, &ModelBirth::OnModelBigStonePart1},
    {MODEL_WALL_PART2, &ModelBirth::OnModelBigStonePart1},
    {MODEL_GOLEM_STONE, &ModelBirth::OnModelBigStonePart1},
    {MODEL_GATE_PART1, &ModelBirth::OnModelGatePart1},
    {MODEL_GATE_PART2, &ModelBirth::OnModelGatePart1},
    {MODEL_GATE_PART3, &ModelBirth::OnModelGatePart1},
    {MODEL_TOWER_GATE_PLANE, &ModelBirth::OnModelTowerGatePlane},
    {MODEL_STUN_STONE, &ModelBirth::OnModelStunStone},
    {MODEL_SKIN_SHELL, &ModelBirth::OnModelSkinShell},
    {MODEL_FALL_STONE_EFFECT, &ModelBirth::OnModelFallStoneEffect},
    {MODEL_KNIGHT_PLANCRACK_A, &ModelBirth::OnModelKnightPlancrackA},
    {MODEL_KNIGHT_PLANCRACK_B, &ModelBirth::OnModelKnightPlancrackB},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE01, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE02, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE03, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE04, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE05, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE06, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE07, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE08, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE09, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE11, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE12, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE13, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE01, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE02, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE03, &ModelBirth::OnModelDoorCrushEffectPiece01},
    {MODEL_STATUE_CRUSH_EFFECT_PIECE04, &ModelBirth::OnModelStatueCrushEffectPiece04},
    {MODEL_DOOR_CRUSH_EFFECT_PIECE10, &ModelBirth::OnModelStatueCrushEffectPiece04},
    {MODEL_DOOR_CRUSH_EFFECT, &ModelBirth::OnModelDoorCrushEffect},
    {MODEL_STATUE_CRUSH_EFFECT, &ModelBirth::OnModelStatueCrushEffect},
    {MODEL_VOLCANO_STONE, &ModelBirth::OnModelVolcanoStone},
    {MODEL_BLADE_SKILL, &ModelBirth::OnModelBladeSkill},
    {MODEL_SKILL_FURY_STRIKE, &ModelBirth::OnModelSkillFuryStrike},
    {MODEL_SKILL_FURY_STRIKE + 1, &ModelBirth::OnModelSkillFuryStrike1},
    {MODEL_SKILL_FURY_STRIKE + 2, &ModelBirth::OnModelSkillFuryStrike2},
    {MODEL_SKILL_FURY_STRIKE + 3, &ModelBirth::OnModelSkillFuryStrike3},
    {MODEL_SKILL_FURY_STRIKE + 4, &ModelBirth::OnModelSkillFuryStrike4},
    {MODEL_SKILL_FURY_STRIKE + 5, &ModelBirth::OnModelSkillFuryStrike5},
    {MODEL_SKILL_FURY_STRIKE + 6, &ModelBirth::OnModelSkillFuryStrike6},
    {MODEL_SKILL_FURY_STRIKE + 7, &ModelBirth::OnModelSkillFuryStrike7},
    {MODEL_SKILL_FURY_STRIKE + 8, &ModelBirth::OnModelSkillFuryStrike8},
    {MODEL_DARK_ELF_SKILL, &ModelBirth::OnModelDarkElfSkill},
    {MODEL_MAYAHANDSKILL, &ModelBirth::OnModelMayahandskill},
    {MODEL_CUNDUN_PART1, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART2, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART3, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART4, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART5, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART6, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART7, &ModelBirth::OnModelCundunPart1},
    {MODEL_CUNDUN_PART8, &ModelBirth::OnModelCundunPart1},
    {MODEL_ILLUSION_OF_KUNDUN, &ModelBirth::OnModelCundunPart1},
    {MODEL_DEASULER, &ModelBirth::OnModelDeasuler},
    {MODEL_DEATH_SPI_SKILL, &ModelBirth::OnModelDeathSpiSkill},
    {MODEL_CUNDUN_DRAGON_HEAD, &ModelBirth::OnModelCundunDragonHead},
    {MODEL_CUNDUN_PHOENIX, &ModelBirth::OnModelCundunPhoenix},
    {MODEL_CUNDUN_SKILL, &ModelBirth::OnModelCundunSkill},
    {MODEL_EFFECT_SAPITRES_ATTACK, &ModelBirth::OnModelEffectSapitresAttack},
    {MODEL_EFFECT_SAPITRES_ATTACK_1, &ModelBirth::OnModelEffectSapitresAttack1},
    {MODEL_EFFECT_SKURA_ITEM, &ModelBirth::OnModelEffectSkuraItem},
    {MODEL_BLOW_OF_DESTRUCTION, &ModelBirth::OnModelBlowOfDestruction},
    {MODEL_WARP3, &ModelBirth::OnModelWarp3},
    {MODEL_WARP6, &ModelBirth::OnModelWarp3},
    {MODEL_WARP2, &ModelBirth::OnModelWarp2},
    {MODEL_WARP, &ModelBirth::OnModelWarp2},
    {MODEL_WARP5, &ModelBirth::OnModelWarp2},
    {MODEL_WARP4, &ModelBirth::OnModelWarp2},
    {MODEL_GHOST, &ModelBirth::OnModelGhost},
    {MODEL_TREE_ATTACK, &ModelBirth::OnModelTreeAttack},
    {9, &ModelBirth::On9},
    {BITMAP_SKULL, &ModelBirth::OnBitmapSkull},
    {BITMAP_LIGHT, &ModelBirth::OnBitmapLight},
    {BITMAP_SHINY + 6, &ModelBirth::OnBitmapShiny6},
    {BITMAP_PIN_LIGHT, &ModelBirth::OnBitmapPinLight},
    {MODEL_STAFF_OF_DESTRUCTION, &ModelBirth::OnModelStaffOfDestruction},
    {MODEL_BOSS_ATTACK, &ModelBirth::OnModelBossAttack},
    {MODEL_BIG_METEO1, &ModelBirth::OnModelBigMeteo1},
    {MODEL_BIG_METEO2, &ModelBirth::OnModelBigMeteo1},
    {MODEL_BIG_METEO3, &ModelBirth::OnModelBigMeteo1},
    {MODEL_SAW, &ModelBirth::OnModelSaw},
    {MODEL_STORM, &ModelBirth::OnModelStorm},
    {MODEL_STORM2, &ModelBirth::OnModelStorm2},
    {MODEL_STORM3, &ModelBirth::OnModelStorm3},
    {MODEL_SNOW1, &ModelBirth::OnModelSnow1},
    {MODEL_SKULL, &ModelBirth::OnModelSkull},
    {MODEL_TOTEMGOLEM_PART1, &ModelBirth::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART2, &ModelBirth::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART3, &ModelBirth::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART4, &ModelBirth::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART5, &ModelBirth::OnModelTotemgolemPart1},
    {MODEL_TOTEMGOLEM_PART6, &ModelBirth::OnModelTotemgolemPart1},
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_L, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_L2, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_SHOULDER, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_R, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_ARM_R2, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_CONE_L, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_CONE_R, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_PELVIS, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STOMACH, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_NECK, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_L, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_L2, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_SHOULDER_L, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_SHOULDER_R, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R2, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_ARM_R3, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_1, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_2, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_3, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_4, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_5, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_CONE_6, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_PELVIS, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STOMACH, &ModelBirth::OnModelCondraArmL},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_NECK, &ModelBirth::OnModelCondraArmL},
#endif
    {MODEL_DOPPELGANGER_SLIME_CHIP, &ModelBirth::OnModelDoppelgangerSlimeChip},
    {MODEL_SHADOW_PAWN_ANKLE_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_ANKLE_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_BELT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_CHEST, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_HELMET, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_KNEE_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_KNEE_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_WRIST_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_PAWN_WRIST_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_ANKLE_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_ANKLE_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_BELT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_CHEST, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_HELMET, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_KNEE_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_KNEE_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_WRIST_LEFT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_KNIGHT_WRIST_RIGHT, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART1, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART2, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART3, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_ICE_GIANT_PART4, &ModelBirth::OnModelShadowPawnAnkleLeft},
    {MODEL_SHADOW_ROOK_ANKLE_LEFT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_ANKLE_RIGHT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_BELT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_CHEST, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_HELMET, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_KNEE_LEFT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_KNEE_RIGHT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_WRIST_LEFT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_SHADOW_ROOK_WRIST_RIGHT, &ModelBirth::OnModelShadowRookAnkleLeft},
    {MODEL_BONE1, &ModelBirth::OnModelBone1},
    {MODEL_BONE2, &ModelBirth::OnModelBone1},
    {MODEL_BIG_STONE1, &ModelBirth::OnModelBone1},
    {MODEL_BIG_STONE2, &ModelBirth::OnModelBone1},
    {MODEL_SNOW2, &ModelBirth::OnModelSnow2},
    {MODEL_SNOW3, &ModelBirth::OnModelSnow2},
    {MODEL_STONE1, &ModelBirth::OnModelSnow2},
    {MODEL_STONE2, &ModelBirth::OnModelSnow2},
    {MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD, &ModelBirth::OnModelPkfieldAssassinEffectGreenHead},
    {MODEL_PKFIELD_ASSASSIN_EFFECT_RED_HEAD, &ModelBirth::OnModelPkfieldAssassinEffectGreenHead},
    {MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_BODY, &ModelBirth::OnModelPkfieldAssassinEffectGreenBody},
    {MODEL_PKFIELD_ASSASSIN_EFFECT_RED_BODY, &ModelBirth::OnModelPkfieldAssassinEffectGreenBody},
    {MODEL_AIR_FORCE, &ModelBirth::OnModelAirForce},
    {BITMAP_TWLIGHT, &ModelBirth::OnBitmapTwlight},
    {MODEL_BATTLE_GUARD2, &ModelBirth::OnModelBattleGuard2},
    {BITMAP_CRATER, &ModelBirth::OnBitmapCrater},
    {BITMAP_JOINT_FORCE, &ModelBirth::OnBitmapJointForce},
    {MODEL_EFFECT_TRACE, &ModelBirth::OnModelEffectTrace},
    {MODEL_FEATHER, &ModelBirth::OnModelFeather},
    {MODEL_FEATHER_FOREIGN, &ModelBirth::OnModelFeatherForeign},
#ifdef PBG_ADD_CHARACTERSLOT
    {MODEL_SLOT_LOCK, &ModelBirth::OnModelSlotLock},
#endif
    {BITMAP_RING_OF_GRADATION, &ModelBirth::OnBitmapRingOfGradation},
    {MODEL_EFFECT_UMBRELLA_DIE, &ModelBirth::OnModelEffectUmbrellaDie},
    {MODEL_EFFECT_UMBRELLA_GOLD, &ModelBirth::OnModelEffectUmbrellaGold},
    {MODEL_EFFECT_EG_GUARDIANDEFENDER_ATTACK2, &ModelBirth::OnModelEffectEgGuardiandefenderAttack2},
    {BITMAP_SHINY + 4, &ModelBirth::OnBitmapShiny4},
    {MODEL_PHOENIX_SHOT, &ModelBirth::OnModelPhoenixShot},
    {MODEL_BUTTERFLY01, &ModelBirth::OnModelButterfly01},
    {MODEL_XMAS2008_SNOWMAN_HEAD, &ModelBirth::OnModelXmas2008SnowmanHead},
    {MODEL_XMAS2008_SNOWMAN_BODY, &ModelBirth::OnModelXmas2008SnowmanBody},
    {BITMAP_FIRECRACKERRISE, &ModelBirth::OnBitmapFirecrackerrise},
    {BITMAP_FIRECRACKER, &ModelBirth::OnBitmapFirecracker},
    {BITMAP_FIRECRACKER0001, &ModelBirth::OnBitmapFirecracker0001},
    {BITMAP_FIRECRACKER0002, &ModelBirth::OnBitmapFirecracker0002},
    {BITMAP_FIRECRACKER0003, &ModelBirth::OnBitmapFirecracker0003},
    {MODEL_HALLOWEEN_EX, &ModelBirth::OnModelHalloweenEx},
    {MODEL_HALLOWEEN_CANDY_BLUE, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_HALLOWEEN_CANDY_ORANGE, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_HALLOWEEN_CANDY_YELLOW, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_HALLOWEEN_CANDY_RED, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_HALLOWEEN_CANDY_HOBAK, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_HALLOWEEN_CANDY_STAR, &ModelBirth::OnModelHalloweenCandyBlue},
    {MODEL_XMAS_EVENT_BOX, &ModelBirth::OnModelXmasEventBox},
    {MODEL_XMAS_EVENT_CANDY, &ModelBirth::OnModelXmasEventBox},
    {MODEL_XMAS_EVENT_TREE, &ModelBirth::OnModelXmasEventBox},
    {MODEL_XMAS_EVENT_SOCKS, &ModelBirth::OnModelXmasEventBox},
    {MODEL_XMAS_EVENT_ICEHEART, &ModelBirth::OnModelXmasEventIceheart},
    {MODEL_NEWYEARSDAY_EVENT_BEKSULKI, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_CANDY, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_MONEY, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_GREEN, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_HOTPEPPER_RED, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_YUT, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_NEWYEARSDAY_EVENT_PIG, &ModelBirth::OnModelNewyearsdayEventBeksulki},
    {MODEL_MOONHARVEST_MOON, &ModelBirth::OnModelMoonharvestMoon},
    {MODEL_MOONHARVEST_GAM, &ModelBirth::OnModelMoonharvestGam},
    {MODEL_MOONHARVEST_SONGPUEN1, &ModelBirth::OnModelMoonharvestGam},
    {MODEL_MOONHARVEST_SONGPUEN2, &ModelBirth::OnModelMoonharvestGam},
    {BITMAP_EVENT_CLOUD, &ModelBirth::OnBitmapEventCloud},
    {BITMAP_FIRE_CURSEDLICH, &ModelBirth::OnBitmapFireCursedlich},
    {MODEL_SUMMONER_WRISTRING_EFFECT, &ModelBirth::OnModelSummonerWristringEffect},
    {MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT, &ModelBirth::OnModelSummonerEquipHeadSahamutt},
    {MODEL_SUMMONER_EQUIP_HEAD_NEIL, &ModelBirth::OnModelSummonerEquipHeadNeil},
    {MODEL_SUMMONER_EQUIP_HEAD_LAGUL, &ModelBirth::OnModelSummonerEquipHeadLagul},
    {MODEL_SUMMONER_CASTING_EFFECT1, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT11, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT111, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT2, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT22, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT222, &ModelBirth::OnModelSummonerCastingEffect1},
    {MODEL_SUMMONER_CASTING_EFFECT4, &ModelBirth::OnModelSummonerCastingEffect4},
    {MODEL_SUMMONER_SUMMON_SAHAMUTT, &ModelBirth::OnModelSummonerSummonSahamutt},
    {MODEL_SUMMONER_SUMMON_NEIL, &ModelBirth::OnModelSummonerSummonNeil},
    {MODEL_SUMMONER_SUMMON_LAGUL, &ModelBirth::OnModelSummonerSummonLagul},
    {MODEL_ALICE_DRAIN_LIFE, &ModelBirth::OnModelAliceDrainLife},
    {MODEL_ALICE_BUFFSKILL_EFFECT, &ModelBirth::OnModelAliceBuffskillEffect},
    {MODEL_ALICE_BUFFSKILL_EFFECT2, &ModelBirth::OnModelAliceBuffskillEffect2},
    {MODEL_SUMMON, &ModelBirth::OnModelSummon},
    {MODEL_SWELL_OF_MAGICPOWER, &ModelBirth::OnModelSwellOfMagicpower},
    {MODEL_SWELL_OF_MAGICPOWER_BUFF_EFF, &ModelBirth::OnModelSwellOfMagicpowerBuffEff},
    {BITMAP_MAGIC, &ModelBirth::OnBitmapMagic},
    {BITMAP_MAGIC + 1, &ModelBirth::OnBitmapMagic1},
    {BITMAP_MAGIC + 2, &ModelBirth::OnBitmapMagic1},
    {BITMAP_OUR_INFLUENCE_GROUND, &ModelBirth::OnBitmapOurInfluenceGround},
    {BITMAP_ENEMY_INFLUENCE_GROUND, &ModelBirth::OnBitmapOurInfluenceGround},
    {BITMAP_MAGIC_ZIN, &ModelBirth::OnBitmapMagicZin},
    {BITMAP_ORORA, &ModelBirth::OnBitmapOrora},
    {BITMAP_GATHERING, &ModelBirth::OnBitmapGathering},
    {MODEL_MAGIC_CIRCLE1, &ModelBirth::OnModelMagicCircle1},
    {MODEL_CHANGE_UP_EFF, &ModelBirth::OnModelChangeUpEff},
    {MODEL_CHANGE_UP_NASA, &ModelBirth::OnModelChangeUpNasa},
    {MODEL_CHANGE_UP_CYLINDER, &ModelBirth::OnModelChangeUpCylinder},
    {MODEL_MAGIC2, &ModelBirth::OnModelMagic2},
    {MODEL_CIRCLE, &ModelBirth::OnModelCircle},
    {MODEL_CIRCLE_LIGHT, &ModelBirth::OnModelCircleLight},
    {MODEL_SHINE, &ModelBirth::OnModelShine},
    {MODEL_AURORA, &ModelBirth::OnModelAurora},
    {MODEL_MANA_RUNE, &ModelBirth::OnModelManaRune},
    {MODEL_PROTECTGUILD, &ModelBirth::OnModelProtectguild},
    {MODEL_MOVE_TARGETPOSITION_EFFECT, &ModelBirth::OnModelMoveTargetpositionEffect},
    {BITMAP_TARGET_POSITION_EFFECT1, &ModelBirth::OnBitmapTargetPositionEffect1},
    {BITMAP_TARGET_POSITION_EFFECT2, &ModelBirth::OnBitmapTargetPositionEffect2},
    {MODEL_STAR_SHINE, &ModelBirth::OnModelStarShine},
    {MODEL_EFFECT_SD_AURA, &ModelBirth::OnModelEffectSdAura},
    {BITMAP_LIGHT_RED, &ModelBirth::OnBitmapLightRed},
    {MODEL_TARGETMON_EFFECT, &ModelBirth::OnModelTargetmonEffect},
    {BITMAP_ENERGY, &ModelBirth::OnBitmapEnergy},
    {MODEL_LIGHTNING_ORB, &ModelBirth::OnModelLightningOrb},
    {MODEL_CHAIN_LIGHTNING, &ModelBirth::OnModelChainLightning},
    {MODEL_LIGHTNING_SHOCK, &ModelBirth::OnModelLightningShock},
    {BITMAP_LIGHTNING + 1, &ModelBirth::OnBitmapLightning1},
    {BITMAP_JOINT_THUNDER, &ModelBirth::OnBitmapJointThunder},
    {BITMAP_SHOCK_WAVE, &ModelBirth::OnBitmapShockWave},
    {BITMAP_JOINT_THUNDER + 1, &ModelBirth::OnBitmapJointThunder1},
    {BITMAP_CHROME_ENERGY2, &ModelBirth::OnBitmapChromeEnergy2},
    {MODEL_FENRIR_THUNDER, &ModelBirth::OnModelFenrirThunder},
    {MODEL_FENRIR_FOOT_THUNDER, &ModelBirth::OnModelFenrirFootThunder},
    {MODEL_TWINTAIL_EFFECT, &ModelBirth::OnModelTwintailEffect},
    {MODEL_EFFECT_THUNDER_NAPIN_ATTACK_1, &ModelBirth::OnModelEffectThunderNapinAttack1},
    {MODEL_SHOCKWAVE01, &ModelBirth::OnModelShockwave01},
    {MODEL_SHOCKWAVE02, &ModelBirth::OnModelShockwave02},
    {MODEL_SHOCKWAVE_SPIN01, &ModelBirth::OnModelShockwaveSpin01},
    {MODEL_SHOCKWAVE_GROUND01, &ModelBirth::OnModelShockwaveGround01},
    {BITMAP_SPARK + 1, &ModelBirth::OnBitmapSpark1},
    {BITMAP_BOSS_LASER, &ModelBirth::OnBitmapBossLaser},
    {BITMAP_BOSS_LASER + 1, &ModelBirth::OnBitmapBossLaser},
    {BITMAP_BOSS_LASER + 2, &ModelBirth::OnBitmapBossLaser},
    {BITMAP_SPARK + 2, &ModelBirth::OnBitmapSpark2},
    {MODEL_WAVE, &ModelBirth::OnModelWave},
    {MODEL_SKILL_BLAST, &ModelBirth::OnModelSkillBlast},
    {MODEL_WAVE_FORCE, &ModelBirth::OnModelWaveForce},
    {MODEL_LASER, &ModelBirth::OnModelLaser},
    {MODEL_SKILL_WHEEL1, &ModelBirth::OnModelSkillWheel1},
    {MODEL_SKILL_WHEEL2, &ModelBirth::OnModelSkillWheel2},
    {BITMAP_SWORD_FORCE, &ModelBirth::OnBitmapSwordForce},
    {MODEL_COMBO, &ModelBirth::OnModelCombo},
    {MODEL_WAVES, &ModelBirth::OnModelWaves},
    {BITMAP_FLARE_FORCE, &ModelBirth::OnBitmapFlareForce},
    {BITMAP_FLARE, &ModelBirth::OnBitmapFlare},
    {MODEL_SWORD_FORCE, &ModelBirth::OnModelSwordForce},
    {BITMAP_SWORD_EFFECT_MONO, &ModelBirth::OnBitmapSwordEffectMono},
    {BITMAP_FIRE + 1, &ModelBirth::OnBitmapFire1},
    {BITMAP_FLAME, &ModelBirth::OnBitmapFlame},
    {MODEL_RAKLION_BOSS_CRACKEFFECT, &ModelBirth::OnModelRaklionBossCrackeffect},
    {MODEL_RAKLION_BOSS_MAGIC, &ModelBirth::OnModelRaklionBossMagic},
    {BITMAP_FIRE_HIK2_MONO, &ModelBirth::OnBitmapFireHik2Mono},
    {BITMAP_CLOUD, &ModelBirth::OnBitmapCloud},
    {MODEL_SKILL_INFERNO, &ModelBirth::OnModelSkillInferno},
    {MODEL_ICE, &ModelBirth::OnModelIce},
    {MODEL_WATER_WAVE, &ModelBirth::OnModelWaterWave},
    {MODEL_FIRE, &ModelBirth::OnModelFire},
    {MODEL_ICE_SMALL, &ModelBirth::OnModelIceSmall},
    {MODEL_METEO1, &ModelBirth::OnModelIceSmall},
    {MODEL_METEO2, &ModelBirth::OnModelIceSmall},
    {MODEL_EFFECT_SAPITRES_ATTACK_2, &ModelBirth::OnModelIceSmall},
    {MODEL_EFFECT_BROKEN_ICE0, &ModelBirth::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE1, &ModelBirth::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE2, &ModelBirth::OnModelEffectBrokenIce0},
    {MODEL_EFFECT_BROKEN_ICE3, &ModelBirth::OnModelEffectBrokenIce0},
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE1, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE2, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE3, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE4, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_CONDRA_STONE5, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE1, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE2, &ModelBirth::OnModelEffectBrokenIce0},
#endif
#ifdef ASG_ADD_KARUTAN_MONSTERS
    {MODEL_NARCONDRA_STONE3, &ModelBirth::OnModelEffectBrokenIce0},
#endif
    {MODEL_CLOUD, &ModelBirth::OnModelCloud},
    {BITMAP_BLIZZARD, &ModelBirth::OnBitmapBlizzard},
    {MODEL_BLIZZARD, &ModelBirth::OnModelBlizzard},
    {MODEL_NIGHTWATER_01, &ModelBirth::OnModelNightwater01},
    {MODEL_EFFECT_FLAME_STRIKE, &ModelBirth::OnModelEffectFlameStrike},
    {MODEL_STREAMOFICEBREATH, &ModelBirth::OnModelStreamoficebreath},
    {MODEL_1_STREAMBREATHFIRE, &ModelBirth::OnModel1Streambreathfire},
    {MODEL_LAVAGIANT_FOOTPRINT_R, &ModelBirth::OnModelLavagiantFootprintR},
    {MODEL_LAVAGIANT_FOOTPRINT_V, &ModelBirth::OnModelLavagiantFootprintR},
    {MODEL_EFFECT_FIRE_HIK3_MONO, &ModelBirth::OnModelEffectFireHik3Mono},
    {BITMAP_WATERFALL_4, &ModelBirth::OnBitmapWaterfall4},
    {BITMAP_LAVA, &ModelBirth::OnBitmapLava},
    {MODEL_VOLCANO_OF_MONK, &ModelBirth::OnModelVolcanoOfMonk},
    {MODEL_DARKLORD_SKILL, &ModelBirth::OnModelDarklordSkill},
    {BITMAP_DAMAGE_01_MONO, &ModelBirth::OnBitmapDamage01Mono},
    {MODEL_FENRIR_SKILL_DAMAGE, &ModelBirth::OnModelFenrirSkillDamage},
    {MODEL_WOLF_HEAD_EFFECT, &ModelBirth::OnModelWolfHeadEffect},
    {BITMAP_SBUMB, &ModelBirth::OnBitmapSbumb},
    {MODEL_DOWN_ATTACK_DUMMY_L, &ModelBirth::OnModelDownAttackDummyL},
    {MODEL_DOWN_ATTACK_DUMMY_R, &ModelBirth::OnModelDownAttackDummyL},
    {BITMAP_DAMAGE1, &ModelBirth::OnBitmapDamage1},
    {MODEL_WINDFOCE, &ModelBirth::OnModelWindfoce},
    {MODEL_WINDFOCE_MIRROR, &ModelBirth::OnModelWindfoceMirror},
    {MODEL_WOLF_HEAD_EFFECT2, &ModelBirth::OnModelWolfHeadEffect2},
    {MODEL_DRAGON_KICK_DUMMY, &ModelBirth::OnModelDragonKickDummy},
    {MODEL_DRAGON_LOWER_DUMMY, &ModelBirth::OnModelDragonLowerDummy},
    {MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE, &ModelBirth::OnModelSwordright01EmpireguardianBossGaion},
    {MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION, &ModelBirth::OnModelEmpireguardianBlowOfDestruction},
};
constexpr auto BuildIndex()
{
    auto result = std::to_array(unsorted);
    std::sort(result.begin(), result.end(), [](const Entry& lhs, const Entry& rhs) { return lhs.first < rhs.first; });
    return result;
}
constexpr auto entries = BuildIndex();
}
Outcome ModelBirth::Dispatch()
{
    const int kind  = Type;
    auto      match = std::lower_bound(entries.begin(), entries.end(), kind,
                                       [](const Entry& item, int value) { return item.first < value; });
    if (match == entries.end() || match->first != kind)
        return Outcome::Done;
    return (this->*match->second)();
}
}
