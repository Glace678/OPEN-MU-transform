// 职责：在原资源加载顺序内并行准备命名位图；调用方拥有渲染上下文。
// 不变量：失败位置之后的位图不会注册，报错仍在主线程。
#include "stdafx.h"
#include "Data/DataHandler/SceneTextureGroups.h"
#include "Render/Textures/ZzzTexture.h"
#include <initializer_list>

namespace
{
// Only consecutive, unconditional legacy loads may be grouped. Keep the error dialog
// at the first original failed slot; no later slot has been published at this point.
struct SceneBitmap
{
    const wchar_t* relativePath;
    GLuint index;
    GLuint filter = GL_NEAREST;
    GLuint wrap = GL_CLAMP_TO_EDGE;
};

void LoadSceneBitmapRun(std::initializer_list<SceneBitmap> assets)
{
    std::vector<BitmapLoadRequest> requests;
    requests.reserve(assets.size());
    for (const auto& asset : assets)
        requests.push_back({asset.index, std::wstring(L"Data\\") + asset.relativePath, asset.filter, asset.wrap});

    std::span<const BitmapLoadRequest> pending(requests);
    while (!pending.empty())
    {
        const auto failed = Bitmaps.LoadImages(pending);
        if (failed == pending.size())
            return;
        const auto message = L"LoadBitmap Failed: " + pending[failed].filename;
#ifdef FOR_WORK
        PopUpErrorCheckMsgBox(message.c_str());
#else
        PopUpErrorCheckMsgBox(message.c_str(), true);
#endif
        // The developer build can choose to skip a missing file. Resume only after that choice.
        pending = pending.subspan(failed + 1);
    }
}
}

namespace SceneTextures
{
void LoadHairGroup()
{
    LoadSceneBitmapRun({
        {L"Player\\hair_r.jpg", BITMAP_HAIR},
        {L"Player\\Robe01.jpg", BITMAP_ROBE},
        {L"Player\\Robe02.jpg", BITMAP_ROBE + 1},
        {L"Player\\Robe03.tga", BITMAP_ROBE + 2},
        {L"Player\\DarklordRobe.tga", BITMAP_ROBE + 7},
        {L"Item\\msword03.tga", BITMAP_ROBE + 8},
        {L"Item\\dl_redwings02.tga", BITMAP_ROBE + 9},
        {L"Item\\dl_redwings03.tga", BITMAP_ROBE + 10}
    });
}

void LoadPackageboxBlueGroup()
{
    LoadSceneBitmapRun({
        {L"Item\\InGameShop\\membership_item_blue.jpg", BITMAP_PACKAGEBOX_BLUE, GL_LINEAR, GL_REPEAT},
        {L"Item\\InGameShop\\membership_item_gold.jpg", BITMAP_PACKAGEBOX_GOLD, GL_LINEAR, GL_REPEAT},
        {L"Item\\InGameShop\\membership_item_green.jpg", BITMAP_PACKAGEBOX_GREEN, GL_LINEAR, GL_REPEAT},
        {L"Item\\InGameShop\\membership_item_pouple.jpg", BITMAP_PACKAGEBOX_PUPLE, GL_LINEAR, GL_REPEAT},
        {L"Item\\InGameShop\\membership_item_red.jpg", BITMAP_PACKAGEBOX_RED, GL_LINEAR, GL_REPEAT},
        {L"Item\\InGameShop\\membership_item_sky.jpg", BITMAP_PACKAGEBOX_SKY, GL_LINEAR, GL_REPEAT}
    });
}

void LoadBugbearRGroup()
{
    LoadSceneBitmapRun({
        {L"Effect\\Bugbear_R.jpg", BITMAP_BUGBEAR_R, GL_LINEAR, GL_REPEAT},
        {L"Effect\\pk_mon02_fire.jpg", BITMAP_PKMON01, GL_LINEAR, GL_REPEAT},
        {L"Effect\\pk_mon03_red.jpg", BITMAP_PKMON02, GL_LINEAR, GL_REPEAT},
        {L"Effect\\pk_mon02_green.jpg", BITMAP_PKMON03, GL_LINEAR, GL_REPEAT},
        {L"Effect\\pk_mon03_green.jpg", BITMAP_PKMON04, GL_LINEAR, GL_REPEAT},
        {L"Effect\\lavagiantAa_e.jpg", BITMAP_PKMON05, GL_LINEAR, GL_REPEAT},
        {L"Effect\\lavagiantBa_e.jpg", BITMAP_PKMON06, GL_LINEAR, GL_REPEAT},
        {L"Effect\\eff_magma_red.jpg", BITMAP_LAVAGIANT_FOOTPRINT_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\eff_magma_violet.jpg", BITMAP_LAVAGIANT_FOOTPRINT_V, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\raymond_sword_R.jpg", BITMAP_RAYMOND_SWORD, GL_LINEAR, GL_REPEAT},
        {L"Effect\\mist01.jpg", BITMAP_AG_ADDITION_EFFECT, GL_LINEAR, GL_REPEAT}
    });
}

void LoadForcepillarGroup()
{
    LoadSceneBitmapRun({
        {L"Effect\\force_Pillar.jpg", BITMAP_FORCEPILLAR, GL_LINEAR, GL_REPEAT},
        {L"Effect\\!SwordEff.jpg", BITMAP_SWORDEFF, GL_LINEAR, GL_REPEAT},
        {L"Effect\\Damage1.jpg", BITMAP_DAMAGE1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\ground_wind.jpg", BITMAP_GROUND_WIND, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Kwave2.jpg", BITMAP_KWAVE2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Damage2.jpg", BITMAP_DAMAGE2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\volcano_core.jpg", BITMAP_VOLCANO_CORE, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadSkillInterfaceGroup()
{
    LoadSceneBitmapRun({
        {L"Interface\\command.jpg", BITMAP_SKILL_INTERFACE + 2},
        {L"Interface\\Item_Back01.jpg", BITMAP_INVENTORY},
        {L"Interface\\Item_Money.jpg", BITMAP_INVENTORY + 11},
        {L"Interface\\Item_box.jpg", BITMAP_INVENTORY + 17},
        {L"Interface\\InventoryBox2.jpg", BITMAP_INVENTORY + 18},
        {L"Interface\\Trading_line.jpg", BITMAP_INVENTORY + 19},
        {L"Interface\\exit_01.jpg", BITMAP_INVENTORY_BUTTON},
        {L"Interface\\exit_02.jpg", BITMAP_INVENTORY_BUTTON + 1},
        {L"Interface\\accept_box01.jpg", BITMAP_INVENTORY_BUTTON + 10},
        {L"Interface\\accept_box02.jpg", BITMAP_INVENTORY_BUTTON + 11},
        {L"Interface\\mix_button1.jpg", BITMAP_INVENTORY_BUTTON + 12},
        {L"Interface\\mix_button2.jpg", BITMAP_INVENTORY_BUTTON + 13},
        {L"Interface\\lock_01.jpg", BITMAP_INVENTORY_BUTTON + 14},
        {L"Interface\\lock_02.jpg", BITMAP_INVENTORY_BUTTON + 15},
        {L"Interface\\lock_03.jpg", BITMAP_INVENTORY_BUTTON + 16},
        {L"Interface\\lock_04.jpg", BITMAP_INVENTORY_BUTTON + 17},
        {L"Interface\\guild.tga", BITMAP_GUILD}
    });
}

void LoadLogInGroup()
{
    LoadSceneBitmapRun({
        {L"Interface\\cha_bt.tga", BITMAP_LOG_IN},
        {L"Interface\\server_b2_all.tga", BITMAP_LOG_IN + 1},
        {L"Interface\\server_b2_loding.jpg", BITMAP_LOG_IN + 2},
        {L"Interface\\server_deco_all.tga", BITMAP_LOG_IN + 3},
        {L"Interface\\server_menu_b_all.tga", BITMAP_LOG_IN + 4},
        {L"Interface\\server_credit_b_all.tga", BITMAP_LOG_IN + 5},
        {L"Interface\\deco.tga", BITMAP_LOG_IN + 6},
        {L"Interface\\login_back.tga", BITMAP_LOG_IN + 7},
        {L"Interface\\login_me.tga", BITMAP_LOG_IN + 8},
        {L"Interface\\server_ex03.tga", BITMAP_LOG_IN + 11, GL_NEAREST, GL_REPEAT},
        {L"Interface\\server_ex01.tga", BITMAP_LOG_IN + 12},
        {L"Interface\\server_ex02.jpg", BITMAP_LOG_IN + 13, GL_NEAREST, GL_REPEAT},
        {L"Interface\\cr_mu_lo.tga", BITMAP_LOG_IN + 14, GL_LINEAR}
    });
}

void LoadLogIn1Group()
{
    LoadSceneBitmapRun({
        {L"Interface\\cha_id.tga", BITMAP_LOG_IN},
        {L"Interface\\cha_bt.tga", BITMAP_LOG_IN + 1},
        {L"Interface\\deco.tga", BITMAP_LOG_IN + 2},
        {L"Interface\\b_create.tga", BITMAP_LOG_IN + 3},
        {L"Interface\\server_menu_b_all.tga", BITMAP_LOG_IN + 4},
        {L"Interface\\b_connect.tga", BITMAP_LOG_IN + 5},
        {L"Interface\\b_delete.tga", BITMAP_LOG_IN + 6},
        {L"Interface\\character_ex.tga", BITMAP_LOG_IN + 7},
        {L"Interface\\server_ex03.tga", BITMAP_LOG_IN + 11, GL_NEAREST, GL_REPEAT},
        {L"Interface\\server_ex01.tga", BITMAP_LOG_IN + 12},
        {L"Interface\\server_ex02.jpg", BITMAP_LOG_IN + 13, GL_NEAREST, GL_REPEAT},
        {L"Effect\\Impack03.jpg", BITMAP_EXT_LOG_IN + 2},
        {L"Logo\\chasellight.jpg", BITMAP_EFFECT}
    });
}

void LoadCursorGroup()
{
    LoadSceneBitmapRun({
        {L"Interface\\Cursor.tga", BITMAP_CURSOR, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorPush.tga", BITMAP_CURSOR + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorAttack.tga", BITMAP_CURSOR + 2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorGet.tga", BITMAP_CURSOR + 3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorTalk.tga", BITMAP_CURSOR + 4, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorRepair.tga", BITMAP_CURSOR + 5, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorLeanAgainst.tga", BITMAP_CURSOR + 6, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorSitDown.tga", BITMAP_CURSOR + 7, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorDontMove.tga", BITMAP_CURSOR + 8, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadInterfaceGroup()
{
    LoadSceneBitmapRun({
        {L"Interface\\ok.jpg", BITMAP_INTERFACE + 11},
        {L"Interface\\ok2.jpg", BITMAP_INTERFACE + 12},
        {L"Interface\\cancel.jpg", BITMAP_INTERFACE + 13},
        {L"Interface\\cancel2.jpg", BITMAP_INTERFACE + 14},
        {L"Interface\\win_titlebar.jpg", BITMAP_INTERFACE_EX + 8},
        {L"Interface\\win_button.tga", BITMAP_INTERFACE_EX + 9},
        {L"Interface\\win_size.jpg", BITMAP_INTERFACE_EX + 10},
        {L"Interface\\win_resize.tga", BITMAP_INTERFACE_EX + 11},
        {L"Interface\\win_scrollbar.jpg", BITMAP_INTERFACE_EX + 12},
        {L"Interface\\win_check.tga", BITMAP_INTERFACE_EX + 13},
        {L"Interface\\win_mail.tga", BITMAP_INTERFACE_EX + 14},
        {L"Interface\\win_mark.tga", BITMAP_INTERFACE_EX + 15},
        {L"Interface\\win_letter.jpg", BITMAP_INTERFACE_EX + 16},
        {L"Interface\\win_man.jpg", BITMAP_INTERFACE_EX + 17},
        {L"Interface\\win_push.jpg", BITMAP_INTERFACE_EX + 18},
        {L"Interface\\win_question.tga", BITMAP_INTERFACE_EX + 20},
        {L"Local\\Webzenlogo.jpg", BITMAP_INTERFACE_EX + 22}
    });
}

void LoadInterfaceExGroup()
{
    LoadSceneBitmapRun({
        {L"Interface\\CursorID.tga", BITMAP_INTERFACE_EX + 29},
        {L"Interface\\bar.jpg", BITMAP_INTERFACE + 23},
        {L"Interface\\back1.jpg", BITMAP_INTERFACE + 24},
        {L"Interface\\back2.jpg", BITMAP_INTERFACE + 25},
        {L"Interface\\back3.jpg", BITMAP_INTERFACE + 26}
    });
}

void LoadTrueBlueGroup()
{
    LoadSceneBitmapRun({
        {L"Effect\\fantaB.jpg", BITMAP_TRUE_BLUE, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\JointSpirit02.jpg", BITMAP_JOINT_SPIRIT2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Piercing.jpg", BITMAP_PIERCING, GL_LINEAR, GL_REPEAT},
        {L"Monster\\iui06.jpg", BITMAP_ROBE + 6},
        {L"Effect\\Magic_b.jpg", BITMAP_MAGIC_EMBLEM},
        {L"Player\\dark3chima3.tga", BITMAP_DARKLOAD_SKIRT_3RD, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Player\\kaa.tga", BITMAP_DARK_LOAD_SKIRT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\ShockWave.jpg", BITMAP_SHOCK_WAVE, GL_LINEAR},
        {L"Effect\\Flame01.jpg", BITMAP_FLAME, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\flare01.jpg", BITMAP_LIGHT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Magic_Ground1.jpg", BITMAP_MAGIC, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Magic_Ground2.jpg", BITMAP_MAGIC + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Magic_Circle1.jpg", BITMAP_MAGIC + 2, GL_LINEAR}
    });
}

void LoadSparkGroup()
{
    LoadSceneBitmapRun({
        {L"Effect\\Spark02.jpg", BITMAP_SPARK, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Spark03.jpg", BITMAP_SPARK + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\smoke01.jpg", BITMAP_SMOKE, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\smoke02.tga", BITMAP_SMOKE + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\smoke05.tga", BITMAP_SMOKE + 4, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\blood01.tga", BITMAP_BLOOD, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\blood.tga", BITMAP_BLOOD + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Explotion01.jpg", BITMAP_EXPLOTION, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Skill\\twlighthik01.jpg", BITMAP_TWLIGHT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Skill\\2line_gost.jpg", BITMAP_2LINE_GHOST, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\damage01mono.jpg", BITMAP_DAMAGE_01_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\SwordEff_mono.jpg", BITMAP_SWORD_EFFECT_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\flamestani.jpg", BITMAP_FLAMESTANI, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadSpark2Group()
{
    LoadSceneBitmapRun({
        {L"Effect\\Spark.jpg", BITMAP_SPARK + 2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\firehik02.jpg", BITMAP_FIRE_CURSEDLICH, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\totemgolem_leaf.tga", BITMAP_LEAF_TOTEMGOLEM, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\empact01.jpg", BITMAP_SUMMON_IMPACT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\loungexflow.jpg", BITMAP_SUMMON_SAHAMUTT_EXPLOSION, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\gostmark01.jpg", BITMAP_DRAIN_LIFE_GHOST, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\mzine_typer2.jpg", BITMAP_MAGIC_ZIN, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\shiny05.jpg", BITMAP_SHINY + 6, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\hikorora.jpg", BITMAP_ORORA, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\lightmarks.jpg", BITMAP_LIGHT_MARKS, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\cursorpin01.jpg", BITMAP_TARGET_POSITION_EFFECT1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\cursorpin02.jpg", BITMAP_TARGET_POSITION_EFFECT2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\smokelines01.jpg", BITMAP_SMOKELINE1, GL_LINEAR, GL_REPEAT},
        {L"Effect\\smokelines02.jpg", BITMAP_SMOKELINE2, GL_LINEAR, GL_REPEAT},
        {L"Effect\\smokelines03.jpg", BITMAP_SMOKELINE3, GL_LINEAR, GL_REPEAT},
        {L"Effect\\lighting_mega01.jpg", BITMAP_LIGHTNING_MEGA1, GL_LINEAR, GL_REPEAT},
        {L"Effect\\lighting_mega02.jpg", BITMAP_LIGHTNING_MEGA2, GL_LINEAR, GL_REPEAT},
        {L"Effect\\lighting_mega03.jpg", BITMAP_LIGHTNING_MEGA3, GL_LINEAR, GL_REPEAT},
        {L"Effect\\firehik01.jpg", BITMAP_FIRE_HIK1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\firehik03.jpg", BITMAP_FIRE_HIK3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\firehik_mono01.jpg", BITMAP_FIRE_HIK1_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\firehik_mono02.jpg", BITMAP_FIRE_HIK2_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\firehik_mono03.jpg", BITMAP_FIRE_HIK3_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\clouds3.jpg", BITMAP_RAKLION_CLOUDS, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\icenightlight.jpg", BITMAP_IRONKNIGHT_BODY_BRIGHT, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadGmHair1Group()
{
    LoadSceneBitmapRun({
        {L"Skill\\younghtest1.tga", BITMAP_GM_HAIR_1},
        {L"Skill\\younghtest3.tga", BITMAP_GM_HAIR_3},
        {L"Skill\\gmmzine.jpg", BITMAP_GM_AURORA, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\explotion01mono.jpg", BITMAP_EXPLOTION_MONO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\Success_kantru.tga", BITMAP_KANTURU_SUCCESS, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\Failure_kantru.tga", BITMAP_KANTURU_FAILED, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\MonsterCount.tga", BITMAP_KANTURU_COUNTER, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Clud64.jpg", BITMAP_CLUD64, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Skill\\SwordEff.jpg", BITMAP_BLUE_BLUR, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Impack03.jpg", BITMAP_IMPACT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\ScolTail.jpg", BITMAP_SCOLPION_TAIL, GL_LINEAR},
        {L"Effect\\FireSnuff.jpg", BITMAP_FIRE_SNUFF, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\coll.jpg", BITMAP_SPOT_WATER, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\BowE.jpg", BITMAP_DS_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Shockwave.jpg", BITMAP_DS_SHOCK, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\DinoE.jpg", BITMAP_EXPLOTION + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Shiny01.jpg", BITMAP_SHINY, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Shiny02.jpg", BITMAP_SHINY + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Shiny03.jpg", BITMAP_SHINY + 2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\eye01.jpg", BITMAP_SHINY + 3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\ring.jpg", BITMAP_SHINY + 4, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\shiny04.jpg", BITMAP_SHINY + 5, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Chrome01.jpg", BITMAP_CHROME, GL_LINEAR, GL_REPEAT},
        {L"Effect\\blur01.jpg", BITMAP_BLUR, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\bab2.jpg", BITMAP_CHROME + 1, GL_LINEAR, GL_REPEAT},
        {L"Effect\\motion_blur.jpg", BITMAP_BLUR + 1, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\motion_blur_r.jpg", BITMAP_BLUR + 2, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\motion_mono.jpg", BITMAP_BLUR + 3, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\motion_blur_r3.jpg", BITMAP_BLUR + 6, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\gra.jpg", BITMAP_BLUR + 7, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\spinmark01.jpg", BITMAP_BLUR + 8, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\flamestani.jpg", BITMAP_BLUR + 9, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\sword_blur.jpg", BITMAP_BLUR + 10, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\joint_sword_red.jpg", BITMAP_BLUR + 11, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\motion_blur_r2.jpg", BITMAP_BLUR + 12, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\motion_blur_r3.jpg", BITMAP_BLUR + 13, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\blur02.jpg", BITMAP_BLUR2, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\lightning2.jpg", BITMAP_LIGHTNING + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Thunder01.jpg", BITMAP_ENERGY, GL_LINEAR, GL_REPEAT},
        {L"Effect\\Spark01.jpg", BITMAP_JOINT_SPARK, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\JointThunder01.jpg", BITMAP_JOINT_THUNDER, GL_LINEAR, GL_REPEAT},
        {L"Effect\\JointSpirit01.jpg", BITMAP_JOINT_SPIRIT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\JointLaser01.jpg", BITMAP_JOINT_ENERGY, GL_LINEAR},
        {L"Effect\\JointEnergy01.jpg", BITMAP_JOINT_HEALING, GL_LINEAR},
        {L"Effect\\JointLaser02.jpg", BITMAP_JOINT_LASER + 1, GL_LINEAR, GL_REPEAT},
        {L"Monster\\iui03.jpg", BITMAP_JANUSEXT, GL_LINEAR, GL_REPEAT},
        {L"Monster\\magic_H.tga", BITMAP_PHO_R_HAIR, GL_LINEAR, GL_REPEAT},
        {L"Item\\t_lower_14m.tga", BITMAP_PANTS_G_SOUL, GL_LINEAR, GL_REPEAT},
        {L"Skill\\Skull.jpg", BITMAP_SKULL, GL_NEAREST},
        {L"Effect\\motion_blur_r2.jpg", BITMAP_JOINT_FORCE, GL_LINEAR, GL_REPEAT},
        {L"Effect\\Fire04.jpg", BITMAP_FIRECRACKER, GL_LINEAR},
        {L"Effect\\Flare.jpg", BITMAP_FLARE, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadChrome2Group()
{
    LoadSceneBitmapRun({
        {L"Effect\\Chrome02.jpg", BITMAP_CHROME2, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\Chrome03.jpg", BITMAP_CHROME3, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\Chrome06.jpg", BITMAP_CHROME6, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\Chrome07.jpg", BITMAP_CHROME7, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\energy01.jpg", BITMAP_CHROME_ENERGY, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\energy02.jpg", BITMAP_CHROME_ENERGY2, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadFirecracker0001Group()
{
    LoadSceneBitmapRun({
        {L"Effect\\firecracker0001.jpg", BITMAP_FIRECRACKER0001, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0002.jpg", BITMAP_FIRECRACKER0002, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0003.jpg", BITMAP_FIRECRACKER0003, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0004.jpg", BITMAP_FIRECRACKER0004, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0005.jpg", BITMAP_FIRECRACKER0005, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0006.jpg", BITMAP_FIRECRACKER0006, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\firecracker0007.jpg", BITMAP_FIRECRACKER0007, GL_NEAREST, GL_CLAMP_TO_EDGE},
        {L"Effect\\shiny05.jpg", BITMAP_SHINY + 5, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadBluechromeGroup()
{
    LoadSceneBitmapRun({
        {L"Item\\nfm03.jpg", BITMAP_BLUECHROME, GL_NEAREST, GL_REPEAT},
        {L"Effect\\flareBlue.jpg", BITMAP_FLARE_BLUE, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\NSkill.jpg", BITMAP_FLARE_FORCE, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Flare02.jpg", BITMAP_FLARE + 1, GL_LINEAR, GL_REPEAT},
        {L"Monster\\King11.jpg", BITMAP_WHITE_WIZARD, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\Kni000.jpg", BITMAP_DEST_ORC_WAR0, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\Kni011.jpg", BITMAP_DEST_ORC_WAR1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\Kni022.jpg", BITMAP_DEST_ORC_WAR2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Skill\\pinkWave.jpg", BITMAP_PINK_WAVE, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\flareRed.jpg", BITMAP_FLARE_RED, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Fire05.jpg", BITMAP_FIRE + 3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Hole.jpg", BITMAP_HOLE, GL_LINEAR, GL_REPEAT}
    });
}

void LoadWaterfall1Group()
{
    LoadSceneBitmapRun({
        {L"Effect\\WATERFALL1.jpg", BITMAP_WATERFALL_1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\WATERFALL2.jpg", BITMAP_WATERFALL_2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\WATERFALL3.jpg", BITMAP_WATERFALL_3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\WATERFALL4.jpg", BITMAP_WATERFALL_4, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\WATERFALL5.jpg", BITMAP_WATERFALL_5, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadInterfaceEx34Group()
{
    LoadSceneBitmapRun({
        {L"Interface\\BattleSkill.tga", BITMAP_INTERFACE_EX + 34},
        {L"Effect\\Flashing.jpg", BITMAP_FLASH, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\senatusmap.jpg", BITMAP_INTERFACE_EX + 35},
        {L"Interface\\gate_button2.jpg", BITMAP_INTERFACE_EX + 36},
        {L"Interface\\gate_button1.jpg", BITMAP_INTERFACE_EX + 37},
        {L"Interface\\suho_button2.jpg", BITMAP_INTERFACE_EX + 38},
        {L"Interface\\suho_button1.jpg", BITMAP_INTERFACE_EX + 39},
        {L"Interface\\DoorCL.jpg", BITMAP_INTERFACE_EX + 40},
        {L"Interface\\DoorOP.jpg", BITMAP_INTERFACE_EX + 41}
    });
}

void LoadInterfaceMapGroup()
{
    LoadSceneBitmapRun({
        {L"Object31\\Flag.tga", BITMAP_INTERFACE_MAP + 0, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\CursorAttack2.tga", BITMAP_CURSOR2},
        {L"Effect\\Cratered.tga", BITMAP_CRATER},
        {L"Effect\\FormationMark.tga", BITMAP_FORMATION_MARK},
        {L"Effect\\Plus.tga", BITMAP_PLUS},
        {L"Effect\\eff_lighting.jpg", BITMAP_FENRIR_THUNDER},
        {L"Effect\\eff_lightinga01.jpg", BITMAP_FENRIR_FOOT_THUNDER1},
        {L"Effect\\eff_lightinga02.jpg", BITMAP_FENRIR_FOOT_THUNDER2},
        {L"Effect\\eff_lightinga03.jpg", BITMAP_FENRIR_FOOT_THUNDER3},
        {L"Effect\\eff_lightinga04.jpg", BITMAP_FENRIR_FOOT_THUNDER4},
        {L"Effect\\eff_lightinga05.jpg", BITMAP_FENRIR_FOOT_THUNDER5},
        {L"Interface\\Progress_Back.jpg", BITMAP_INTERFACE_EX + 42},
        {L"Interface\\Progress.jpg", BITMAP_INTERFACE_EX + 43},
        {L"Effect\\Inferno.jpg", BITMAP_INFERNO, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Lava.jpg", BITMAP_LAVA, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\frame.tga", BITMAP_INTERFACE_MAP + 3},
        {L"Interface\\i_attack.tga", BITMAP_INTERFACE_MAP + 4},
        {L"Interface\\i_defense.tga", BITMAP_INTERFACE_MAP + 5},
        {L"Interface\\i_wait.tga", BITMAP_INTERFACE_MAP + 6},
        {L"Interface\\b_command01.jpg", BITMAP_INTERFACE_MAP + 8},
        {L"Interface\\b_command02.jpg", BITMAP_INTERFACE_MAP + 9},
        {L"Interface\\b_group02.jpg", BITMAP_INTERFACE_MAP + 10},
        {L"Interface\\b_zoomout01.jpg", BITMAP_INTERFACE_MAP + 11},
        {L"Interface\\hourglass.tga", BITMAP_INTERFACE_MAP + 7},
        {L"Interface\\dot.tga", BITMAP_INTERFACE_EX + 44},
        {L"Object9\\Impack03.jpg", BITMAP_LIGHT + 1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\buserbody_r.jpg", BITMAP_BERSERK_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\busersword_r.jpg", BITMAP_BERSERK_WP_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadBladehunterEffectGroup()
{
    LoadSceneBitmapRun({
        {L"Monster\\bladeeff2_r.jpg", BITMAP_BLADEHUNTER_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\illumi_R.jpg", BITMAP_TWINTAIL_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\prsona_R.jpg", BITMAP_PRSONA_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\prsonass_R.jpg", BITMAP_PRSONA_EFFECT2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"effect\\water.jpg", BITMAP_TWINTAIL_WATER, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\cra_04.jpg", BITMAP_LIGHT + 2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\Impack01.jpg", BITMAP_LIGHT + 3, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\message_ok_b_all.tga", BITMAP_BUTTON},
        {L"Interface\\loding_cancel_b_all.tga", BITMAP_BUTTON + 1},
        {L"Interface\\message_close_b_all.tga", BITMAP_BUTTON + 2},
        {L"Interface\\message_back.tga", BITMAP_MESSAGE_WIN},
        {L"Interface\\delete_secret_number.tga", BITMAP_MSG_WIN_INPUT},
        {L"Interface\\op1_stone.jpg", BITMAP_SYS_WIN, GL_NEAREST, GL_REPEAT},
        {L"Interface\\op1_back1.tga", BITMAP_SYS_WIN + 1},
        {L"Interface\\op1_back2.tga", BITMAP_SYS_WIN + 2},
        {L"Interface\\op1_back3.jpg", BITMAP_SYS_WIN + 3, GL_NEAREST, GL_REPEAT},
        {L"Interface\\op1_back4.jpg", BITMAP_SYS_WIN + 4, GL_NEAREST, GL_REPEAT},
        {L"Interface\\op1_b_all.tga", BITMAP_TEXT_BTN},
        {L"Interface\\op2_back1.tga", BITMAP_OPTION_WIN},
        {L"Interface\\op2_ch.tga", BITMAP_CHECK_BTN},
        {L"Interface\\op2_volume3.tga", BITMAP_SLIDER},
        {L"Interface\\op2_volume2.jpg", BITMAP_SLIDER + 1, GL_NEAREST, GL_REPEAT},
        {L"Interface\\op2_volume1.tga", BITMAP_SLIDER + 2},
        {L"Effect\\clouds2.jpg", BITMAP_EVENT_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Effect\\pin_lights.jpg", BITMAP_PIN_LIGHT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\deasuler_cloth.tga", BITMAP_DEASULER_CLOTH, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadLuckyCharmEffect53Group()
{
    LoadSceneBitmapRun({
        {L"Item\\partCharge1\\bujuck01alpa.jpg", BITMAP_LUCKY_CHARM_EFFECT53, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge1\\expensiveitem01_R.jpg", BITMAP_RAREITEM1_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge1\\expensiveitem02a_R.jpg", BITMAP_RAREITEM2_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge1\\expensiveitem02b_R.jpg", BITMAP_RAREITEM3_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge1\\expensiveitem03a_R.jpg", BITMAP_RAREITEM4_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge1\\expensiveitem03b_R.jpg", BITMAP_RAREITEM5_R, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadKanturu2NdEffect1Group()
{
    LoadSceneBitmapRun({
        {L"Object39\\k_effect_01.JPG", BITMAP_KANTURU_2ND_EFFECT1, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\deathbeamstone_R.jpg", BITMAP_ITEM_EFFECT_DBSTONE_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\hellhorn_R.jpg", BITMAP_ITEM_EFFECT_HELLHORN_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\phoenixfeather_R.tga", BITMAP_ITEM_EFFECT_PFEATHER_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\Deye_R.jpg", BITMAP_ITEM_EFFECT_DEYE_R, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\wing3chaking2.jpg", BITMAP_ITEM_NIGHT_3RDWING_R, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadCursedtempleNpcMeshEffectGroup()
{
    LoadSceneBitmapRun({
        {L"NPC\\lumi.jpg", BITMAP_CURSEDTEMPLE_NPC_MESH_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"item\\songko2_R.jpg", BITMAP_CURSEDTEMPLE_HOLYITEM_MESH_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"skill\\unitedsoldier_wing.tga", BITMAP_CURSEDTEMPLE_ALLIED_PHYSICSCLOTH},
        {L"skill\\illusionistcloth.tga", BITMAP_CURSEDTEMPLE_ILLUSION_PHYSICSCLOTH},
        {L"effect\\masker.jpg", BITMAP_CURSEDTEMPLE_EFFECT_MASKER, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"effect\\wind01.jpg", BITMAP_CURSEDTEMPLE_EFFECT_WIND, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Interface\\menu01_new2_SD.jpg", BITMAP_INTERFACE_EX + 46}
    });
}

void LoadRareitem7Group()
{
    LoadSceneBitmapRun({
        {L"Item\\partCharge8\\rareitem_ticket_7_body.jpg", BITMAP_RAREITEM7, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge8\\rareitem_ticket_8_body.jpg", BITMAP_RAREITEM8, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge8\\rareitem_ticket_9_body.jpg", BITMAP_RAREITEM9, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge8\\rareitem_ticket_10_body.jpg", BITMAP_RAREITEM10, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge8\\rareitem_ticket_11_body.jpg", BITMAP_RAREITEM11, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Item\\partCharge8\\rareitem_ticket_12_body.jpg", BITMAP_RAREITEM12, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

void LoadBoneScorpionSkinEffectGroup()
{
    LoadSceneBitmapRun({
        {L"Monster\\BoneSE.jpg", BITMAP_BONE_SCORPION_SKIN_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\KryptaBall2.jpg", BITMAP_KRYPTA_BALL_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\bora_golem_effect.jpg", BITMAP_CONDRA_SKIN_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\bora_golem2_effect.jpg", BITMAP_CONDRA_SKIN_EFFECT2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\king_golem01_effect.jpg", BITMAP_NARCONDRA_SKIN_EFFECT, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\king_golem02_effect.jpg", BITMAP_NARCONDRA_SKIN_EFFECT2, GL_LINEAR, GL_CLAMP_TO_EDGE},
        {L"Monster\\king_golem03_effect.jpg", BITMAP_NARCONDRA_SKIN_EFFECT3, GL_LINEAR, GL_CLAMP_TO_EDGE}
    });
}

}
