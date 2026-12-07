// Purpose: load models, textures and sounds for EmpireAndSceneAssets.
// Entry points: the map palette functions.
// Collaborators: WorldAssetManifest and the data loader.
// Invariant: legacy asset order and names are preserved.
#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/WorldAssetManifest.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Data/DataHandler/LoadData.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzTexture.h"

namespace World::Maps::Assets
{
namespace
{
void LoadEmpireAmbience()
{
    LoadWaveFile(SOUND_EMPIREGUARDIAN_WEATHER_RAIN,
                 L"Data\\Sound\\w69w70w71w72\\ImperialGuardianFort_out1.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_WEATHER_FOG, L"Data\\Sound\\w69w70w71w72\\ImperialGuardianFort_out2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_WEATHER_STORM,
                 L"Data\\Sound\\w69w70w71w72\\ImperialGuardianFort_out3.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_INDOOR_SOUND, L"Data\\Sound\\w69w70w71w72\\ImperialGuardianFort_in.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_BOSS_GAION_MONSTER_MOVE,
                 L"Data\\Sound\\w69w70w71w72\\GaionKalein_move.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_BOSS_GAION_MONSTER_RAGE,
                 L"Data\\Sound\\w69w70w71w72\\GaionKalein_rage.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_BOSS_GAION_MONSTER_DEATH,
                 L"Data\\Sound\\w69w70w71w72\\GrandWizard_death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01,
                 L"Data\\Sound\\w69w70w71w72\\Jelint_attack1.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK03,
                 L"Data\\Sound\\w69w70w71w72\\Jelint_attack3.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01, L"Data\\Sound\\w69w70w71w72\\Jelint_move01.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02, L"Data\\Sound\\w69w70w71w72\\Jelint_move02.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_RAGE, L"Data\\Sound\\w69w70w71w72\\Jelint_rage.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH, L"Data\\Sound\\w69w70w71w72\\Jelint_death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\Raymond_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_RAGE, L"Data\\Sound\\w69w70w71w72\\Raymond_rage.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_ERCANNE_MONSTER_ATTACK03,
                 L"Data\\Sound\\w69w70w71w72\\Ercanne_attack3.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\1Deasuler_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK03,
                 L"Data\\Sound\\w69w70w71w72\\1Deasuler_attack3.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_2CORP_VERMONT_MONSTER_ATTACK01,
                 L"Data\\Sound\\w69w70w71w72\\2Vermont_attack1.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_2CORP_VERMONT_MONSTER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\2Vermont_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_2CORP_VERMONT_MONSTER_DEATH,
                 L"Data\\Sound\\w69w70w71w72\\2Vermont_death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_3CORP_CATO_ATTACK02, L"Data\\Sound\\w69w70w71w72\\3Cato_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_3CORP_CATO_MOVE, L"Data\\Sound\\w69w70w71w72\\3Cato_move.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_4CORP_GALLIA_ATTACK02, L"Data\\Sound\\w69w70w71w72\\4Gallia_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_QUATERMASTER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\QuaterMaster_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01,
                 L"Data\\Sound\\w69w70w71w72\\CombatMaster_attack1.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\CombatMaster_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK03,
                 L"Data\\Sound\\w69w70w71w72\\CombatMaster_attack3.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_GRANDWIZARD_DEATH, L"Data\\Sound\\w69w70w71w72\\GrandWizard_death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_ASSASSINMASTER_DEATH,
                 L"Data\\Sound\\w69w70w71w72\\AssassinMaster_Death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_CAVALRYLEADER_ATTACK01,
                 L"Data\\Sound\\w69w70w71w72\\CavalryLeader_attack1.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_CAVALRYLEADER_ATTACK02,
                 L"Data\\Sound\\w69w70w71w72\\CavalryLeader_attack2.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_CAVALRYLEADER_MOVE01,
                 L"Data\\Sound\\w69w70w71w72\\CavalryLeader_move01.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_CAVALRYLEADER_MOVE02,
                 L"Data\\Sound\\w69w70w71w72\\CavalryLeader_move02.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02, L"Data\\Sound\\w69w70w71w72\\GrandWizard_death.wav");
    LoadWaveFile(SOUND_EMPIREGUARDIAN_PRIEST_STOP, L"Data\\Sound\\w69w70w71w72\\Priest_stay.wav");
}
}

void LoadEmpireGuardian()
{
    gLoadData.AccessModel(MODEL_PROJECTILE, L"Data\\Effect\\", L"choarms_06");
    gLoadData.OpenTexture(MODEL_PROJECTILE, L"Effect\\");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE01, L"Data\\Effect\\", L"piece01_01");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE02, L"Data\\Effect\\", L"piece01_02");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE03, L"Data\\Effect\\", L"piece01_03");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE04, L"Data\\Effect\\", L"piece01_04");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE05, L"Data\\Effect\\", L"piece01_05");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE06, L"Data\\Effect\\", L"piece01_06");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE07, L"Data\\Effect\\", L"piece01_07");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE08, L"Data\\Effect\\", L"piece01_08");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE09, L"Data\\Effect\\", L"newdoor_break_01");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE01, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE02, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE03, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE04, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE05, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE06, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE07, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE08, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE09, L"Effect\\");
    gLoadData.AccessModel(MODEL_STATUE_CRUSH_EFFECT_PIECE01, L"Data\\Effect\\", L"NpcGagoil_Crack01");
    gLoadData.AccessModel(MODEL_STATUE_CRUSH_EFFECT_PIECE02, L"Data\\Effect\\", L"NpcGagoil_Crack02");
    gLoadData.AccessModel(MODEL_STATUE_CRUSH_EFFECT_PIECE03, L"Data\\Effect\\", L"NpcGagoil_Crack03");
    gLoadData.AccessModel(MODEL_STATUE_CRUSH_EFFECT_PIECE04, L"Data\\Effect\\", L"NpcGagoil_Ruin");
    gLoadData.OpenTexture(MODEL_STATUE_CRUSH_EFFECT_PIECE01, L"Effect\\");
    gLoadData.OpenTexture(MODEL_STATUE_CRUSH_EFFECT_PIECE02, L"Effect\\");
    gLoadData.OpenTexture(MODEL_STATUE_CRUSH_EFFECT_PIECE03, L"Effect\\");
    gLoadData.OpenTexture(MODEL_STATUE_CRUSH_EFFECT_PIECE04, L"Effect\\");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE10, L"Data\\Effect\\", L"sojghmoon02");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE11, L"Data\\Effect\\", L"sojghmj01");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE12, L"Data\\Effect\\", L"sojghmj02");
    gLoadData.AccessModel(MODEL_DOOR_CRUSH_EFFECT_PIECE13, L"Data\\Effect\\", L"sojghmj03");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE10, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE11, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE12, L"Effect\\");
    gLoadData.OpenTexture(MODEL_DOOR_CRUSH_EFFECT_PIECE13, L"Effect\\");

    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\flare.jpg", BITMAP_FLARE, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\Map_Smoke1.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);

    LoadEmpireAmbience();
}

void LoadLoginSceneLights()
{
    LoadBitmap(L"Logo\\MU-logo.tga", BITMAP_LOG_IN + 16, GL_LINEAR);
    LoadBitmap(L"Logo\\MU-logo_g.jpg", BITMAP_LOG_IN + 17, GL_LINEAR);
}

void LoadLegacyLoginScene()
{
    vec3_t Ang{};
    vec3_t Pos{};
    gLoadData.AccessModel(MODEL_DRAGON, L"Data\\Object56\\", L"Dragon");
    gLoadData.OpenTexture(MODEL_DRAGON, L"Object56\\");

    Vector(0.f, 0.f, 0.f, Ang);
    Vector(0.f, 0.f, 0.f, Pos);
    Pos[0] = 56 * TERRAIN_SCALE;
    Pos[1] = 230 * TERRAIN_SCALE;
    CreateObject(MODEL_DRAGON, Pos, Ang);
}

#ifdef ASG_ADD_KARUTAN_MONSTERS
void LoadKarutan()
{
    LoadBitmap(L"Object9\\sand02.jpg", BITMAP_CHROME + 3, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);

    gLoadData.AccessModel(MODEL_CONDRA_ARM_L, L"Data\\Monster\\", L"condra_7_arm_left");
    gLoadData.OpenTexture(MODEL_CONDRA_ARM_L, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_ARM_L2, L"Data\\Monster\\", L"condra_7_arm_left_2");
    gLoadData.OpenTexture(MODEL_CONDRA_ARM_L2, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_SHOULDER, L"Data\\Monster\\", L"condra_7_shoulder_right");
    gLoadData.OpenTexture(MODEL_CONDRA_SHOULDER, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_ARM_R, L"Data\\Monster\\", L"condra_7_arm_right");
    gLoadData.OpenTexture(MODEL_CONDRA_ARM_R, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_ARM_R2, L"Data\\Monster\\", L"condra_7_arm_right_2");
    gLoadData.OpenTexture(MODEL_CONDRA_ARM_R2, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_CONE_L, L"Data\\Monster\\", L"condra_7_cone_left");
    gLoadData.OpenTexture(MODEL_CONDRA_CONE_L, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_CONE_R, L"Data\\Monster\\", L"condra_7_cone_right");
    gLoadData.OpenTexture(MODEL_CONDRA_CONE_R, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_PELVIS, L"Data\\Monster\\", L"condra_7_pelvis");
    gLoadData.OpenTexture(MODEL_CONDRA_PELVIS, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_STOMACH, L"Data\\Monster\\", L"condra_7_stomach");
    gLoadData.OpenTexture(MODEL_CONDRA_STOMACH, L"Monster\\");
    gLoadData.AccessModel(MODEL_CONDRA_NECK, L"Data\\Monster\\", L"condra_7_neck");
    gLoadData.OpenTexture(MODEL_CONDRA_NECK, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_ARM_L, L"Data\\Monster\\", L"nar_condra_7_arm_left");
    gLoadData.OpenTexture(MODEL_NARCONDRA_ARM_L, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_ARM_L2, L"Data\\Monster\\", L"nar_condra_7_arm_left_2");
    gLoadData.OpenTexture(MODEL_NARCONDRA_ARM_L2, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_SHOULDER_L, L"Data\\Monster\\", L"nar_condra_7_shoulder_left");
    gLoadData.OpenTexture(MODEL_NARCONDRA_SHOULDER_L, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_SHOULDER_R, L"Data\\Monster\\", L"nar_condra_7_shoulder_right");
    gLoadData.OpenTexture(MODEL_NARCONDRA_SHOULDER_R, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_ARM_R, L"Data\\Monster\\", L"nar_condra_7_arm_right");
    gLoadData.OpenTexture(MODEL_NARCONDRA_ARM_R, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_ARM_R2, L"Data\\Monster\\", L"nar_condra_7_arm_right_2");
    gLoadData.OpenTexture(MODEL_NARCONDRA_ARM_R2, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_ARM_R3, L"Data\\Monster\\", L"nar_condra_7_arm_right_3");
    gLoadData.OpenTexture(MODEL_NARCONDRA_ARM_R3, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_1, L"Data\\Monster\\", L"nar_condra_7_cone_1");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_1, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_2, L"Data\\Monster\\", L"nar_condra_7_cone_2");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_2, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_3, L"Data\\Monster\\", L"nar_condra_7_cone_3");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_3, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_4, L"Data\\Monster\\", L"nar_condra_7_cone_4");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_4, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_5, L"Data\\Monster\\", L"nar_condra_7_cone_5");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_5, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_CONE_6, L"Data\\Monster\\", L"nar_condra_7_cone_6");
    gLoadData.OpenTexture(MODEL_NARCONDRA_CONE_6, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_PELVIS, L"Data\\Monster\\", L"nar_condra_7_pelvis");
    gLoadData.OpenTexture(MODEL_NARCONDRA_PELVIS, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_STOMACH, L"Data\\Monster\\", L"nar_condra_7_stomach");
    gLoadData.OpenTexture(MODEL_NARCONDRA_STOMACH, L"Monster\\");
    gLoadData.AccessModel(MODEL_NARCONDRA_NECK, L"Data\\Monster\\", L"nar_condra_7_neck");
    gLoadData.OpenTexture(MODEL_NARCONDRA_NECK, L"Monster\\");

    LoadWaveFile(SOUND_KARUTAN_DESERT_ENV, L"Data\\Sound\\Karutan\\Karutan_desert_env.wav", 1);
    LoadWaveFile(SOUND_KARUTAN_INSECT_ENV, L"Data\\Sound\\Karutan\\Karutan_insect_env.wav", 1);
    LoadWaveFile(SOUND_KARUTAN_KARDAMAHAL_ENV, L"Data\\Sound\\Karutan\\Kardamahal_entrance_env.wav", 1);
}

#endif
}
