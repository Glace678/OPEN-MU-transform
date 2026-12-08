// Purpose: map server monster/NPC types to client objects and legacy model presets.
// Entry points: CreateMonster and Setting_Monster.
// Dependencies: CreateCharacter, map-specific preset hooks and model availability.
// Invariant: retain monster IDs, fallbacks and map-hook order without altering random draws.
// Spawn coordinates are terrain tiles; visual offsets and model scales retain existing units.

#include "stdafx.h"
#include <array>
#include <optional>
#include "Engine/AI/ZzzAI.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Render/Models/BoneManager.h"
#include "Render/Models/ZzzBMD.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"

extern int HeroIndex;

namespace
{
bool IsForcedNpcMonsterType(EMonsterType type)
{
    const int rawType = static_cast<int>(type);
    switch (rawType)
    {
        case 367:
        case 371:
        case 375:
        case 376:
        case 377:
        case 379:
        case 380:
        case 381:
        case 382:
        case 383:
        case 384:
        case 385:
        case 406:
        case 407:
        case 408:
        case 414:
        case 415:
        case 416:
        case 417:
        case 450:
        case 452:
        case 453:
        case 464:
        case 465:
        case 467:
        case 468:
        case 469:
        case 470:
        case 471:
        case 472:
        case 473:
        case 474:
        case 475:
        case 478:
        case 479:
        case 492:
        case 522:
        case 540:
        case 541:
        case 542:
        case 543:
        case 544:
        case 545:
        case 546:
        case 547:
        case 577:
        case 578:
        case 579:
        case static_cast<int>(MONSTER_WANDERING_MERCHANT_ZYRO):
            return true;
        default:
            return false;
    }
}

int DetermineMonsterObjectKind(EMonsterType type)
{
    const int rawType = static_cast<int>(type);

    // Special hard overrides first.
    if (rawType == 451)
    {
        return KIND_TMP;
    }

    // Exception range that must stay monster even though values are > 200.
    if (rawType >= 480 && rawType <= 491)
    {
        return KIND_MONSTER;
    }

    // Explicit NPC overrides.
    if (rawType == 368 || rawType == 369 || rawType == 370 || IsForcedNpcMonsterType(type))
    {
        return KIND_NPC;
    }

    // Legacy fallback classifier.
    if (rawType == 200)
    {
        return KIND_MONSTER;
    }
    if (rawType >= 260)
    {
        return KIND_MONSTER;
    }
    if (rawType > 200)
    {
        return KIND_NPC;
    }
    if (rawType >= 150)
    {
        return KIND_MONSTER;
    }
    if (rawType > 110)
    {
        return KIND_MONSTER;
    }
    if (rawType >= 100)
    {
        return KIND_TRAP;
    }

    return KIND_MONSTER;
}
}

void Setting_Monster(CHARACTER* c, EMonsterType Type, int PositionX, int PositionY)
{
    OBJECT* o;

    int nCastle = BLOODCASTLE_NUM + (gMapManager.WorldActive - WD_11BLOODCASTLE_END);
    if (nCastle > 0 && nCastle <= BLOODCASTLE_NUM)
    {
        if (Type >= 84 && Type <= 143)
        {
            c->Level = 0;
            c->Object.Scale += int(nCastle / 3) * 0.05f;
        }
    }

    if (c != NULL)
    {
        o = &c->Object;
        for (int i = 0; i < MAX_MONSTER; i++)
        {
            if (Type == MonsterScript[i].Type)
            {
                wcscpy_s(c->ID, MAX_MONSTER_NAME + 1, MonsterScript[i].Name);
                break;
            }
        }

        c->MonsterIndex    = Type;
        c->Object.ExtState = 0;
        c->TargetCharacter = HeroIndex;
        o->Kind            = DetermineMonsterObjectKind(Type);
    }
}

namespace
{
// Earlier map hooks have precedence over later ones, including the generic map process.
CHARACTER* TryMapMonsterPreset(EMonsterType type, int tileX, int tileY, int key)
{
    if (auto* monster = g_CursedTemple->CreateCharacters(type, tileX, tileY, key))
        return monster;
    if (auto* monster = CreateHellasMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = battleCastle::CreateBattleCastleMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M31HuntingGround::CreateHuntingGroundMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M34CryingWolf2nd::CreateCryingWolf2ndMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M34CryWolf1st::CreateCryWolf1stMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M33Aida::CreateAidaMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M37Kanturu1st::CreateKanturu1stMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M38Kanturu2nd::Create_Kanturu2nd_Monster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = M39Kanturu3rd::CreateKanturu3rdMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = SEASON3A::CGM3rdChangeUp::Instance().CreateBalgasBarrackMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = g_NewYearsDayEvent->CreateMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = SEASON3B::GMNewTown::CreateNewTownMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = SEASON3C::GMSwampOfQuiet::CreateSwampOfQuietMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = g_09SummerEvent->CreateMonster(type, tileX, tileY, key))
        return monster;
    if (auto* monster = TheMapProcess().CreateMonster(type, tileX, tileY, key))
        return monster;
    return nullptr;
}

enum class LegacyAssetKind
{
    AlreadyLoaded,
    Npc,
    Monster
};

struct LegacyAsset
{
    LegacyAssetKind kind = LegacyAssetKind::AlreadyLoaded;
    int assetId = 0;
};

constexpr LegacyAsset NpcAsset(int assetId)
{
    return {LegacyAssetKind::Npc, assetId};
}

constexpr LegacyAsset MonsterAsset(EMonsterModelType assetId)
{
    return {LegacyAssetKind::Monster, static_cast<int>(assetId)};
}

struct LegacyAppearance
{
    const wchar_t* displayName = nullptr;
    std::optional<float> scale;
    std::optional<float> edgeScale;
};

struct LegacyModelPreset
{
    EMonsterType monsterType;
    LegacyAsset asset;
    int modelType;
    LegacyAppearance appearance;
};

// Entries without special behavior use the same asset setup and optional visual
// overrides. Complex transformations, combat units and map effects use the
// procedural fallback below; no preset here changes spawn selection.
constexpr LegacyModelPreset kLegacyModelPresets[] = {
    {MONSTER_GOLDEN_DERKON, MonsterAsset(MONSTER_MODEL_DRAGON), MODEL_DRAGON_,
        {.displayName = L"드래곤", .scale = 0.9f}},
    {MONSTER_GOLDEN_VEPAR, MonsterAsset(MONSTER_MODEL_VEPAR), MODEL_VEPAR, {.scale = 1.f}},
    {MONSTER_MOLT, MonsterAsset(MONSTER_MODEL_MOLT), MODEL_MOLT, {.scale = 1.4f}},
    {MONSTER_SEA_WORM, MonsterAsset(MONSTER_MODEL_SEA_WORM), MODEL_SEA_WORM, {.scale = 1.8f}},
    {MONSTER_VEPAR, MonsterAsset(MONSTER_MODEL_VEPAR), MODEL_VEPAR, {.scale = 1.f}},
    {MONSTER_BAHAMUT, MonsterAsset(MONSTER_MODEL_BAHAMUT), MODEL_BAHAMUT, {.scale = 0.6f}},
    {MONSTER_BALI, MonsterAsset(MONSTER_MODEL_BALI), MODEL_BALI, {.displayName = L"발리", .scale = 0.12f}},
    {MONSTER_GOLDEN_DRAGON, MonsterAsset(MONSTER_MODEL_DRAGON), MODEL_DRAGON_,
        {.displayName = L"드래곤", .scale = 0.9f}},
    {MONSTER_GOLDEN_BUDGE_DRAGON, MonsterAsset(MONSTER_MODEL_BUDGE_DRAGON), MODEL_BUDGE_DRAGON,
        {.displayName = L"황금버지드래곤", .scale = 0.7f}},
    {MONSTER_DEVIL, MonsterAsset(MONSTER_MODEL_DEVIL), MODEL_DEVIL, {.displayName = L"데빌", .scale = 1.1f}},
    {MONSTER_STONE_GOLEM, MonsterAsset(MONSTER_MODEL_STONE_GOLEM), MODEL_STONE_GOLEM, {.displayName = L"돌괴물"}},
    {MONSTER_FOREST_MONSTER, MonsterAsset(MONSTER_MODEL_FOREST_MONSTER), MODEL_FOREST_MONSTER,
        {.displayName = L"숲의괴물", .scale = 0.75f}},
    {MONSTER_CHAIN_SCORPION, MonsterAsset(MONSTER_MODEL_CHAIN_SCORPION), MODEL_CHAIN_SCORPION,
        {.displayName = L"고리전갈", .scale = 1.1f}},
    {MONSTER_WORM, MonsterAsset(MONSTER_MODEL_WORM), MODEL_WORM, {.displayName = L"웜"}},
    {MONSTER_ASSASSIN, MonsterAsset(MONSTER_MODEL_ASSASSIN), MODEL_ASSASSIN,
        {.displayName = L"암살자", .scale = 0.95f}},
    {MONSTER_ELITE_YETI, MonsterAsset(MONSTER_MODEL_ELITE_YETI), MODEL_ELITE_YETI,
        {.displayName = L"설인 대장", .scale = 1.4f}},
    {MONSTER_YETI, MonsterAsset(MONSTER_MODEL_YETI), MODEL_YETI, {.displayName = L"설인", .scale = 1.1f}},
    {MONSTER_SPIDER, MonsterAsset(MONSTER_MODEL_SPIDER), MODEL_SPIDER, {.displayName = L"거미", .scale = 0.4f}},
    {MONSTER_LARVA, MonsterAsset(MONSTER_MODEL_LARVA), MODEL_LARVA, {.displayName = L"유충", .scale = 0.6f}},
    {MONSTER_BUDGE_DRAGON, MonsterAsset(MONSTER_MODEL_BUDGE_DRAGON), MODEL_BUDGE_DRAGON,
        {.displayName = L"Unknown2", .scale = 0.5f}},
    {MONSTER_LANCE_TRAP, {}, 39, {}},
    {MONSTER_IRON_STICK_TRAP, {}, 40, {}},
    {MONSTER_FIRE_TRAP, {}, 51, {}},
    {MONSTER_METEORITE_TRAP, {}, 25, {}},
    {MONSTER_LASER_TRAP, {}, 51, {}},
    {MONSTER_THOMPSON_THE_MERCHANT, NpcAsset(MODEL_DEVIAS_TRADER), MODEL_DEVIAS_TRADER,
        {.displayName = L"데비추가상인"}},
    {MONSTER_CHARON, NpcAsset(MODEL_NPC_DEVILSQUARE), MODEL_NPC_DEVILSQUARE, {}},
    {MONSTER_ARENA_GUARD, NpcAsset(MODEL_TOURNAMENT), MODEL_TOURNAMENT, {}},
    {MONSTER_BAZ_THE_VAULT_KEEPER, NpcAsset(MODEL_STORAGE), MODEL_STORAGE, {}},
    {MONSTER_GUILD_MASTER, NpcAsset(MODEL_MASTER), MODEL_MASTER, {.displayName = L"마스터"}},
    {MONSTER_LAHAP, NpcAsset(MODEL_NPC_SERBIS), MODEL_NPC_SERBIS, {.displayName = L"세르비스"}},
    {MONSTER_EO_THE_CRAFTSMAN, NpcAsset(MODEL_ELF_MERCHANT), MODEL_ELF_MERCHANT, {.displayName = L"장인"}},
    {MONSTER_CAREN_THE_BARMAID, NpcAsset(MODEL_SNOW_MERCHANT), MODEL_SNOW_MERCHANT, {.displayName = L"술집마담"}},
    {MONSTER_IZABEL_THE_WIZARD, NpcAsset(MODEL_SNOW_WIZARD), MODEL_SNOW_WIZARD, {.displayName = L"마법사"}},
    {MONSTER_ZIENNA_THE_WEAPONS_MERCHANT, NpcAsset(MODEL_SNOW_SMITH), MODEL_SNOW_SMITH,
        {.displayName = L"무기상인"}},
    {MONSTER_HANZO_THE_BLACKSMITH, NpcAsset(MODEL_SMITH), MODEL_SMITH,
        {.displayName = L"대장장이 한스", .scale = 0.95f}},
    {MONSTER_PASI_THE_MAGE, NpcAsset(MODEL_SCIENTIST), MODEL_SCIENTIST, {.displayName = L"마법사 파시"}},
    {MONSTER_PRIEST_DEVIN, NpcAsset(MODEL_NPC_DEVIN), MODEL_NPC_DEVIN, {.displayName = L"사제데빈"}},
    {MONSTER_WEREWOLF_QUARREL, NpcAsset(MODEL_NPC_QUARREL), MODEL_NPC_QUARREL,
        {.displayName = L"웨어울프쿼렐", .scale = 1.9f}},
    {MONSTER_SEED_MASTER, NpcAsset(MODEL_SEED_MASTER), MODEL_SEED_MASTER,
        {.displayName = L"시드마스터", .scale = 1.1f, .edgeScale = 1.2f}},
    {MONSTER_SEED_RESEARCHER, NpcAsset(MODEL_SEED_INVESTIGATOR), MODEL_SEED_INVESTIGATOR,
        {.displayName = L"시드연구가", .scale = 0.9f, .edgeScale = 1.15f}},
    {MONSTER_DELGADO, NpcAsset(MODEL_NPC_SERBIS), MODEL_NPC_SERBIS, {.displayName = L"Unknown"}},
    {MONSTER_GATEKEEPER_TITUS, NpcAsset(MODEL_DUEL_NPC_TITUS), MODEL_DUEL_NPC_TITUS,
        {.displayName = L"Unknown", .scale = 1.1f, .edgeScale = 1.2f}},
    {MONSTER_GOLDEN_DEVIL, MonsterAsset(MONSTER_MODEL_DEVIL), MODEL_DEVIL, {.displayName = L"Unknown", .scale = 1.1f}},
    {MONSTER_LUGARD, NpcAsset(MODEL_DOPPELGANGER_NPC_LUGARD), MODEL_DOPPELGANGER_NPC_LUGARD,
        {.displayName = L"Unknown", .scale = 1.1f, .edgeScale = 1.2f}},
    {MONSTER_COMPENSATION_BOX, NpcAsset(MODEL_DOPPELGANGER_NPC_BOX), MODEL_DOPPELGANGER_NPC_BOX,
        {.displayName = L"Unknown", .scale = 2.3f, .edgeScale = 1.1f}},
    {MONSTER_GOLDEN_COMPENSATION_BOX, NpcAsset(MODEL_DOPPELGANGER_NPC_GOLDENBOX), MODEL_DOPPELGANGER_NPC_GOLDENBOX,
        {.displayName = L"Unknown", .scale = 3.3f, .edgeScale = 1.1f}},
    {MONSTER_GENS_DUPRIAN, NpcAsset(MODAL_GENS_NPC_DUPRIAN), MODAL_GENS_NPC_DUPRIAN,
        {.displayName = L"Unknown", .scale = 1.0f}},
    {MONSTER_GENS_VANERT, NpcAsset(MODAL_GENS_NPC_BARNERT), MODAL_GENS_NPC_BARNERT,
        {.displayName = L"Unknown", .scale = 1.0f}},
    {MONSTER_CHRISTINE_THE_GENERAL_GOODS_MERCHANT, NpcAsset(MODEL_UNITEDMARKETPLACE_CHRISTIN),
        MODEL_UNITEDMARKETPLACE_CHRISTIN,
        {.displayName = L"Unknown", .scale = 1.1f, .edgeScale = 1.2f}},
    {MONSTER_JEWELER_RAUL, NpcAsset(MODEL_UNITEDMARKETPLACE_RAUL), MODEL_UNITEDMARKETPLACE_RAUL,
        {.displayName = L"Unknown", .scale = 1.0f, .edgeScale = 1.15f}},
    {MONSTER_MARKET_UNION_MEMBER_JULIA, NpcAsset(MODEL_UNITEDMARKETPLACE_JULIA), MODEL_UNITEDMARKETPLACE_JULIA,
        {.displayName = L"Unknown", .scale = 1.0f, .edgeScale = 1.1f}},
    {MONSTER_MERCENARY_GUILD_FELICIA, NpcAsset(MODEL_TERSIA), MODEL_TERSIA,
        {.displayName = L"길드관리인 테르시아", .scale = 0.93f}},
    {MONSTER_LEINA_THE_GENERAL_GOODS_MERCHANT, NpcAsset(MODEL_KARUTAN_NPC_REINA), MODEL_KARUTAN_NPC_REINA,
        {.displayName = L"잡화상인 레이나", .scale = 1.1f, .edgeScale = 1.2f}},
    {MONSTER_WEAPONS_MERCHANT_BOLO, NpcAsset(MODEL_KARUTAN_NPC_VOLVO), MODEL_KARUTAN_NPC_VOLVO,
        {.displayName = L"무기상인 볼로", .scale = 0.9f}},
};

constexpr auto BuildLegacyModelIndex()
{
    std::array<std::uint16_t, MAX_MONSTER> presetByMonster{};
    for (std::uint16_t index = 0; index < std::size(kLegacyModelPresets); ++index)
    {
        const auto type = static_cast<std::size_t>(kLegacyModelPresets[index].monsterType);
        if (presetByMonster.at(type) != 0)
            throw "Duplicate monster appearance preset";
        presetByMonster[type] = index + 1;
    }
    return presetByMonster;
}

constexpr auto kLegacyModelIndex = BuildLegacyModelIndex();

CHARACTER* TrySimpleLegacyMonsterPreset(EMonsterType type, int tileX, int tileY, int key)
{
    const auto index = static_cast<std::size_t>(type);
    if (index >= kLegacyModelIndex.size() || kLegacyModelIndex[index] == 0)
        return nullptr;

    const auto& preset = kLegacyModelPresets[kLegacyModelIndex[index] - 1];
    if (preset.asset.kind == LegacyAssetKind::Npc)
        OpenNpc(preset.asset.assetId);
    else if (preset.asset.kind == LegacyAssetKind::Monster)
        OpenMonsterModel(static_cast<EMonsterModelType>(preset.asset.assetId));

    auto* monster = CreateCharacter(key, preset.modelType, tileX, tileY);
    if (preset.appearance.displayName != nullptr)
        wcscpy(monster->ID, preset.appearance.displayName);
    if (preset.appearance.scale)
        monster->Object.Scale = *preset.appearance.scale;
    if (preset.appearance.edgeScale)
        monster->Object.m_fEdgeScale = *preset.appearance.edgeScale;

    return monster;
}

CHARACTER* CreateGuardOrKalimaPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_GUARDSMAN:
            OpenNpc(MODEL_NPC_CLERK);  //
            c                      = CreateCharacter(Key, MODEL_NPC_CLERK, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            c->Object.Scale        = 1.f;
            c->Object.SubType      = rand() % 2 + 10;
            c->Weapon[0].Type      = -1;
            c->Weapon[1].Type      = -1;
            wcscpy(c->ID, L"Clerk");
            break;
#ifdef ADD_ELF_SUMMON
        case 276:
            OpenMonsterModel(MONSTER_MODEL_GOLDEN_TITAN);
            c                  = CreateCharacter(Key, MODEL_GOLDEN_TITAN, PositionX, PositionY);
            c->Object.Scale    = 1.45f;
            c->Weapon[0].Type  = MODEL_DARK_BREAKER;  //MODEL_SWORD+15;
            c->Weapon[0].Level = 5;
            break;
#endif  // ADD_ELF_SUMMON
        case MONSTER_GATE_TO_KALIMA_1:
        case MONSTER_GATE_TO_KALIMA_2:
        case MONSTER_GATE_TO_KALIMA_3:
        case MONSTER_GATE_TO_KALIMA_4:
        case MONSTER_GATE_TO_KALIMA_5:
        case MONSTER_GATE_TO_KALIMA_6:
        case MONSTER_GATE_TO_KALIMA_7:
            c                      = CreateCharacter(Key, MODEL_WARCRAFT, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            c->Weapon[0].Type      = -1;
            c->Weapon[0].Level     = 0;
            c->Object.Scale        = 1.f;
            c->HideShadow          = false;
            o                      = &c->Object;
            o->PriorAnimationFrame = 10.f;
            o->AnimationFrame      = 10;
            o->BlendMesh           = -1;
            wcscpy(c->ID, L"");
            break;
    }
    return c;
}

CHARACTER* CreateChaosCastlePreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_CHAOS_CASTLE_1:
        case MONSTER_CHAOS_CASTLE_3:
        case MONSTER_CHAOS_CASTLE_5:
        case MONSTER_CHAOS_CASTLE_7:
        case MONSTER_CHAOS_CASTLE_9:
        case MONSTER_CHAOS_CASTLE_11:
        case MONSTER_CHAOS_CASTLE_13: {
            OpenMonsterModel(MONSTER_MODEL_CHAOSCASTLE_KNIGHT);
            c               = CreateCharacter(Key, MODEL_CHAOS_CASTLE_KNIGHT, PositionX, PositionY);
            c->Object.Scale = 0.9f;

            c->Weapon[0].Type  = MODEL_SWORD_OF_DESTRUCTION;
            c->Weapon[0].Level = 0;
            c->Weapon[1].Type  = MODEL_SWORD_OF_DESTRUCTION;
            c->Weapon[1].Level = 0;
        }
        break;

        case MONSTER_CHAOS_CASTLE_2:
        case MONSTER_CHAOS_CASTLE_4:
        case MONSTER_CHAOS_CASTLE_6:
        case MONSTER_CHAOS_CASTLE_8:
        case MONSTER_CHAOS_CASTLE_10:
        case MONSTER_CHAOS_CASTLE_12:
        case MONSTER_CHAOS_CASTLE_14: {
            int randType = 0;

            randType = rand() % 2;

            OpenMonsterModel(randType == 0 ? MONSTER_MODEL_CHAOSCASTLE_ELF : MONSTER_MODEL_CHAOSCASTLE_WIZARD);
            c               = CreateCharacter(Key, MODEL_CHAOS_CASTLE_ELF + randType, PositionX, PositionY);
            c->Object.Scale = 0.9f;

            c->Weapon[0].Type  = -1;
            c->Weapon[0].Level = 0;
            c->Weapon[1].Type  = -1;
            c->Weapon[1].Level = 0;

            if (randType == 0)
            {
                c->Weapon[0].Type  = MODEL_GREAT_REIGN_CROSSBOW;
                c->Weapon[0].Level = 0;
            }
            else
            {
                c->Weapon[0].Type  = MODEL_LEGENDARY_STAFF;
                c->Weapon[0].Level = 0;
            }
        }
        break;
        case MONSTER_MAGIC_SKELETON_1:
        case MONSTER_MAGIC_SKELETON_2:
        case MONSTER_MAGIC_SKELETON_3:
        case MONSTER_MAGIC_SKELETON_4:
        case MONSTER_MAGIC_SKELETON_5:
        case MONSTER_MAGIC_SKELETON_6:
        case MONSTER_MAGIC_SKELETON_7:
        case MONSTER_MAGIC_SKELETON_8:
            OpenMonsterModel(MONSTER_MODEL_MAGIC_SKELETON);
            c                  = CreateCharacter(Key, MODEL_MAGIC_SKELETON, PositionX, PositionY);
            c->Weapon[0].Type  = MODEL_STAFF;
            c->Weapon[0].Level = 11;
            c->Object.Scale    = 1.2f;
            wcscpy(c->ID, L"마법해골");
            break;
    }
    return c;
}

CHARACTER* CreateCastleStructurePreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_CASTLE_GATE:  // ???
            OpenMonsterModel(MONSTER_MODEL_CASTLE_GATE);
            c                      = CreateCharacter(Key, MODEL_CASTLE_GATE, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            c->Object.Scale        = 0.8f;
            c->Object.EnableShadow = false;
            wcscpy(c->ID, L"성문");
            break;
        case MONSTER_STATUE_OF_SAINT_1:
        case MONSTER_STATUE_OF_SAINT_2:
        case MONSTER_STATUE_OF_SAINT_3:
            OpenMonsterModel(MONSTER_MODEL_STATUE_OF_SAINT);
            c                      = CreateCharacter(Key, MODEL_STATUE_OF_SAINT, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            c->Object.Scale        = 0.8f;
            c->Object.EnableShadow = false;
            wcscpy(c->ID, L"성자의석관");
            break;
    }
    return c;
}

CHARACTER* CreateCastleSkeletonWarrior(EMonsterType, int PositionX, int PositionY, int Key)
{
    OpenMonsterModel(MONSTER_MODEL_ORC);
    auto* c               = CreateCharacter(Key, MODEL_ORC, PositionX, PositionY);
    c->Object.Scale = 1.1f;
    return c;
}

CHARACTER* CreateCastleSkeletonArcher(EMonsterType, int PositionX, int PositionY, int Key)
{
    OpenMonsterModel(MONSTER_MODEL_ORC_ARCHER);
    auto* c                  = CreateCharacter(Key, MODEL_ORC_ARCHER, PositionX, PositionY);
    c->Object.Scale    = 1.1f;
    c->Weapon[1].Type  = MODEL_BATTLE_BOW;
    c->Weapon[1].Level = 1;
    return c;
}

CHARACTER* CreateCastleDarkSkullSoldier(EMonsterType, int PositionX, int PositionY, int Key)
{
    OpenMonsterModel(MONSTER_MODEL_DARK_SKULL_SOLDIER);
    auto* c                  = CreateCharacter(Key, MODEL_DARK_SKULL_SOLDIER, PositionX, PositionY);
    c->Weapon[0].Type  = MODEL_CRESCENT_AXE;
    c->Weapon[0].Level = 0;
    c->Weapon[1].Type  = MODEL_CRESCENT_AXE;
    c->Weapon[1].Level = 0;
    c->Object.Scale    = 1.0f;
    wcscpy(c->ID, L"흑해골전사");
    return c;
}

CHARACTER* CreateCastleOgre(EMonsterType, int PositionX, int PositionY, int Key)
{
    OpenMonsterModel(MONSTER_MODEL_GIANT_OGRE);
    auto* c               = CreateCharacter(Key, MODEL_GIANT_OGRE, PositionX, PositionY);
    c->Object.Scale = 0.8f;
    wcscpy(c->ID, L"자이언트오우거");
    return c;
}

CHARACTER* CreateCastleRedSkeletonKnight(EMonsterType, int PositionX, int PositionY, int Key)
{
    OpenMonsterModel(MONSTER_MODEL_RED_SKELETON_KNIGHT);
    auto* c                 = CreateCharacter(Key, MODEL_RED_SKELETON_KNIGHT, PositionX, PositionY);
    c->Weapon[0].Type = MODEL_CHAOS_DRAGON_AXE;

    if (!int((7 + (gMapManager.WorldActive - WD_11BLOODCASTLE_END)) / 3))
        c->Weapon[0].Level = 8;
    else
        c->Weapon[0].Level = 0;

    c->Object.Scale = 1.19f;
    wcscpy(c->ID, L"붉은해골기사");
    return c;
}

CHARACTER* CreateEarlyGoldenInvasionPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_GOLDEN_GOBLIN:
            OpenMonsterModel(MONSTER_MODEL_GOBLIN);
            c                  = CreateCharacter(Key, MODEL_GOBLIN, PositionX, PositionY);
            c->Weapon[0].Type  = MODEL_AXE;
            c->Weapon[0].Level = 9;
            c->Object.Scale    = 0.8f;
            wcscpy(c->ID, L"고블린");
            break;
        case MONSTER_GOLDEN_LIZARD_KING:
            OpenMonsterModel(MONSTER_MODEL_LIZARD);
            c                           = CreateCharacter(Key, MODEL_LIZARD, PositionX, PositionY);
            c->Object.Scale             = 1.4f;
            c->Weapon[0].Type           = MODEL_CHAOS_LIGHTNING_STAFF;
            c->Weapon[0].ExcellentFlags = 63;
            break;
        case MONSTER_GOLDEN_TANTALLOS:  //??
            OpenMonsterModel(MONSTER_MODEL_TANTALLOS);
            c                           = CreateCharacter(Key, MODEL_TANTALLOS, PositionX, PositionY);
            c->Object.BlendMesh         = 2;
            c->Object.BlendMeshLight    = 1.f;
            o                           = &c->Object;
            c->Object.Scale             = 1.8f;
            c->Weapon[0].Type           = MODEL_SWORD_OF_DESTRUCTION;
            c->Weapon[0].ExcellentFlags = 63;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_GOLDEN_WHEEL:
            OpenMonsterModel(MONSTER_MODEL_GOLDEN_WHEEL);
            c                           = CreateCharacter(Key, MODEL_GOLDEN_WHEEL, PositionX, PositionY);
            c->Object.Scale             = 1.4f;
            c->Weapon[0].Type           = MODEL_AQUAGOLD_CROSSBOW;
            c->Weapon[0].ExcellentFlags = 63;

            o = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
    }
    return c;
}

CHARACTER* CreateIcarusPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_ALQUAMOS:
            OpenMonsterModel(MONSTER_MODEL_ALQUAMOS);
            c                   = CreateCharacter(Key, MODEL_ALQUAMOS, PositionX, PositionY);
            c->Object.Scale     = 1.f;
            c->Object.BlendMesh = 0;
            break;
        case MONSTER_QUEEN_RAINER:
            OpenMonsterModel(MONSTER_MODEL_QUEEN_RAINER);
            c                         = CreateCharacter(Key, MODEL_QUEEN_RAINER, PositionX, PositionY);
            c->Object.Scale           = 1.3f;
            c->Object.BlendMesh       = -2;
            c->Object.BlendMeshLight  = 1.f;
            c->Object.m_bRenderShadow = false;
            break;
        case MONSTER_OMEGA_WING:
        case MONSTER_MEGA_CRUST:
        case MONSTER_ALPHA_CRUST:
            OpenMonsterModel(MONSTER_MODEL_CRUST);
            c = CreateCharacter(Key, MODEL_CRUST, PositionX, PositionY);
            if (MONSTER_MEGA_CRUST == Type)
            {
                c->Object.Scale    = 1.1f;
                c->Weapon[0].Type  = MODEL_THUNDER_BLADE;
                c->Weapon[0].Level = 5;
                c->Weapon[1].Type  = MODEL_LEGENDARY_SHIELD;
                c->Weapon[1].Level = 0;
            }
            else
            {
                c->Object.Scale    = 1.3f;
                c->Weapon[0].Type  = MODEL_THUNDER_BLADE;
                c->Weapon[0].Level = 9;
                c->Weapon[1].Type  = MODEL_LEGENDARY_SHIELD;
                c->Weapon[1].Level = 9;
            }
            c->Object.BlendMesh      = 1;
            c->Object.BlendMeshLight = 1.f;

            break;

        case MONSTER_PHANTOM_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_PHANTOM_KNIGHT);
            c                  = CreateCharacter(Key, MODEL_PHANTOM_KNIGHT, PositionX, PositionY);
            c->Object.Scale    = 1.45f;
            c->Weapon[0].Type  = MODEL_DARK_BREAKER;  //MODEL_SWORD+15;
            c->Weapon[0].Level = 5;
            break;
    }
    return c;
}

CHARACTER* CreateIcarusBossPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_DRAKAN:
        case MONSTER_GREAT_DRAKAN:
            OpenMonsterModel(MONSTER_MODEL_DRAKAN);
            c                      = CreateCharacter(Key, MODEL_DRAKAN, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            if (Type == MONSTER_GREAT_DRAKAN)
            {
                c->Object.Scale = 1.0f;
            }
            else
            {
                c->Object.Scale = 0.8f;
            }
            Models[c->Object.Type].Meshs[0].NoneBlendMesh = true;
            Models[c->Object.Type].Meshs[1].NoneBlendMesh = false;
            Models[c->Object.Type].Meshs[2].NoneBlendMesh = false;
            Models[c->Object.Type].Meshs[3].NoneBlendMesh = true;
            Models[c->Object.Type].Meshs[4].NoneBlendMesh = true;
            break;
        case MONSTER_DARK_PHOENIX: {
            OpenMonsterModel(MONSTER_MODEL_DARK_PHOENIX_SHIELD);
            OpenMonsterModel(MONSTER_MODEL_DARK_PHOENIX);
            c                      = CreateCharacter(Key, MODEL_DARK_PHEONIX_SHIELD, PositionX, PositionY);
            c->NotRotateOnMagicHit = true;
            c->Object.Scale        = 1.0f;
            Models[MODEL_DARK_PHEONIX_SHIELD].StreamMesh = 0;
        }
        break;
    }
    return c;
}

CHARACTER* CreateOrcVariantPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_ORC_ARCHER:
            OpenMonsterModel(MONSTER_MODEL_ORC_ARCHER);
            c                  = CreateCharacter(Key, MODEL_ORC_ARCHER, PositionX, PositionY);
            c->Object.Scale    = 1.2f;
            c->Weapon[1].Type  = MODEL_BATTLE_BOW;
            c->Weapon[1].Level = 3;
            o                  = &c->Object;
            o->HiddenMesh      = 1;
            break;
        case MONSTER_ORC_ARCHER_OF_DOOM:
            OpenMonsterModel(MONSTER_MODEL_ORC_ARCHER);
            c                  = CreateCharacter(Key, MODEL_ORC_ARCHER, PositionX, PositionY);
            c->Object.Scale    = 1.2f;
            c->Weapon[1].Type  = MODEL_BATTLE_BOW;
            c->Weapon[1].Level = 5;
            o                  = &c->Object;
            o->HiddenMesh      = 1;
            break;
        case MONSTER_ELITE_ORC:
            OpenMonsterModel(MONSTER_MODEL_ORC);
            c               = CreateCharacter(Key, MODEL_ORC, PositionX, PositionY);
            c->Object.Scale = 1.3f;
            o               = &c->Object;
            o->HiddenMesh   = 2;
            break;
        case MONSTER_ORC_SOLDIER_OF_DOOM:
            OpenMonsterModel(MONSTER_MODEL_ORC);
            c               = CreateCharacter(Key, MODEL_ORC, PositionX, PositionY);
            c->Object.Scale = 1.3f;
            o               = &c->Object;
            o->HiddenMesh   = 2;
            break;
    }
    return c;
}

CHARACTER* CreateInvasionSorcererPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_CURSED_KING:
        case MONSTER_WHITE_WIZARD:
            OpenMonsterModel(MONSTER_MODEL_CURSED_KING);
            c               = CreateCharacter(Key, MODEL_CURSED_KING, PositionX, PositionY);
            c->Object.Scale = 1.7f;
            break;
        case MONSTER_EVIL_GOBLIN:
            OpenMonsterModel(MONSTER_MODEL_EVIL_GOBLIN);
            c               = CreateCharacter(Key, MODEL_EVIL_GOBLIN, PositionX, PositionY);
            c->Object.Scale = 0.9f;
            wcscpy(c->ID, L"저주받은 고블린");
            break;
        case MONSTER_CURSED_SANTA:
            OpenMonsterModel(MONSTER_MODEL_CURSED_SANTA);
            c               = CreateCharacter(Key, MODEL_CURSED_SANTA, PositionX, PositionY);
            c->Object.Scale = 1.7f;
            wcscpy(c->ID, L"저주받은 산타");
            break;
    }
    return c;
}

CHARACTER* CreateTarkanSoldierPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_MUTANT_HERO:
        case MONSTER_MUTANT:
            OpenMonsterModel(MONSTER_MODEL_MUTANT);
            c               = CreateCharacter(Key, MODEL_MUTANT, PositionX, PositionY);
            c->Object.Scale = 1.5f;
            o               = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_DEATH_BEAM_KNIGHT:
        case MONSTER_BEAM_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_BEAM_KNIGHT);
            c = CreateCharacter(Key, MODEL_BEAM_KNIGHT, PositionX, PositionY);
            if (Type == MONSTER_DEATH_BEAM_KNIGHT)
            {
                c->Object.Scale          = 1.9f;
                c->Object.BlendMesh      = -2;
                c->Object.BlendMeshLight = 1.f;
            }
            else
            {
                c->Object.Scale = 1.5f;
            }
            o = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_BLOODY_WOLF:
            OpenMonsterModel(MONSTER_MODEL_BLOODY_WOLF);
            c               = CreateCharacter(Key, MODEL_BLOODY_WOLF, PositionX, PositionY);
            c->Object.Scale = 2.2f;
            o               = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
    }
    return c;
}

CHARACTER* CreateTarkanHeavyPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_TANTALLOS:
        case MONSTER_ZAIKAN:
            OpenMonsterModel(MONSTER_MODEL_TANTALLOS);
            c                        = CreateCharacter(Key, MODEL_TANTALLOS, PositionX, PositionY);
            c->Object.BlendMesh      = 2;
            c->Object.BlendMeshLight = 1.f;
            o                        = &c->Object;
            if (Type == MONSTER_TANTALLOS)
            {
                c->Object.Scale   = 1.8f;
                c->Weapon[0].Type = MODEL_SWORD_OF_DESTRUCTION;
            }
            else
            {
                c->Object.Scale   = 2.1f;
                o->SubType        = 1;
                c->Weapon[0].Type = MODEL_STAFF_OF_DESTRUCTION;
            }
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_IRON_WHEEL:
            OpenMonsterModel(MONSTER_MODEL_GOLDEN_WHEEL);
            c                 = CreateCharacter(Key, MODEL_GOLDEN_WHEEL, PositionX, PositionY);
            c->Object.Scale   = 1.4f;
            c->Weapon[0].Type = MODEL_AQUAGOLD_CROSSBOW;

            o = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_SILVER_VALKYRIE:
            OpenMonsterModel(MONSTER_MODEL_VALKYRIE);
            c                 = CreateCharacter(Key, MODEL_VALKYRIE, PositionX, PositionY);
            c->Object.Scale   = 1.4f;
            c->Weapon[0].Type = MODEL_BLUEWING_CROSSBOW;
            break;
    }
    return c;
}

CHARACTER* CreateAtlansPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_GREAT_BAHAMUT:
            OpenMonsterModel(MONSTER_MODEL_BAHAMUT);
            c               = CreateCharacter(Key, MODEL_BAHAMUT, PositionX, PositionY);
            c->Object.Scale = 1.f;
            c->Level        = 1;
            break;
        case MONSTER_HYDRA:
            OpenMonsterModel(MONSTER_MODEL_HYDRA);
            c                        = CreateCharacter(Key, MODEL_HYDRA, PositionX, PositionY);
            c->Object.Scale          = 1.f;
            c->Object.BlendMesh      = 5;
            c->Object.BlendMeshLight = 0.f;
            break;
        case MONSTER_LIZARD_KING:
            OpenMonsterModel(MONSTER_MODEL_LIZARD);
            c                 = CreateCharacter(Key, MODEL_LIZARD, PositionX, PositionY);
            c->Object.Scale   = 1.4f;
            c->Weapon[0].Type = MODEL_STAFF_OF_RESURRECTION;
            break;
        case MONSTER_VALKYRIE:
            OpenMonsterModel(MONSTER_MODEL_VALKYRIE);
            c                        = CreateCharacter(Key, MODEL_VALKYRIE, PositionX, PositionY);
            c->Object.Scale          = 1.1f;
            c->Weapon[0].Type        = MODEL_BLUEWING_CROSSBOW;
            c->Object.BlendMesh      = 0;
            c->Object.BlendMeshLight = 1.f;
            break;
    }
    return c;
}

CHARACTER* CreateDungeonDemonPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_RED_DRAGON:
            OpenMonsterModel(MONSTER_MODEL_DRAGON);
            c = CreateCharacter(Key, MODEL_DRAGON_, PositionX, PositionY);
            wcscpy(c->ID, L"쿤둔");
            c->Object.Scale = 1.3f;
            Vector(200.f, 150.f, 280.f, c->Object.BoundingBoxMax);
            break;
        case MONSTER_DEATH_COW:
            OpenMonsterModel(MONSTER_MODEL_DEATH_COW);
            c = CreateCharacter(Key, MODEL_DEATH_COW, PositionX, PositionY);
            wcscpy(c->ID, L"데쓰 카우");
            c->Weapon[0].Type = MODEL_GREAT_HAMMER;

            c->Object.Scale = 1.1f;

            break;
        case MONSTER_DEATH_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_DEATH_KNIGHT);
            c = CreateCharacter(Key, MODEL_DEATH_KNIGHT, PositionX, PositionY);
            wcscpy(c->ID, L"데쓰 나이트");
            c->Weapon[0].Type = MODEL_GIANT_SWORD;
            c->Weapon[0].Type = MODEL_LIGHTING_SWORD;

            c->Object.Scale = 1.3f;

            break;
        case MONSTER_POISON_SHADOW:
            OpenMonsterModel(MONSTER_MODEL_SHADOW);
            c = CreateCharacter(Key, MODEL_SHADOW, PositionX, PositionY);
            wcscpy(c->ID, L"포이즌 쉐도우");
            c->Object.Scale = 1.2f;
            c->Level        = 1;
            break;
        case MONSTER_BALROG:
        case MONSTER_METAL_BALROG:  //발록2
            OpenMonsterModel(MONSTER_MODEL_BALROG);
            c = CreateCharacter(Key, MODEL_BALROG, PositionX, PositionY);
            wcscpy(c->ID, L"발록");
            c->Weapon[0].Type  = MODEL_BILL_OF_BALROG;
            c->Weapon[0].Level = 9;
            c->Object.Scale    = 1.6f;
            break;
        case MONSTER_SHADOW:
            OpenMonsterModel(MONSTER_MODEL_SHADOW);
            c = CreateCharacter(Key, MODEL_SHADOW, PositionX, PositionY);
            wcscpy(c->ID, L"쉐도우");
            c->Object.Scale = 1.2f;
            break;
            /*OpenMonsterModel(MONSTER_MODEL_GIANT);
        c = CreateCharacter(Key,MODEL_MONSTER01+7,PositionX,PositionY);
        wcscpy(c->ID,"블러드 고스트");
        c->Object.AlphaTarget = 0.4f;
        c->MoveSpeed = 15;
        c->Blood = true;
        c->Object.Scale = 1.1f;
        c->Level = 2;*/
        case MONSTER_DEATH_GORGON:
            OpenMonsterModel(MONSTER_MODEL_GORGON);
            c = CreateCharacter(Key, MODEL_GORGON, PositionX, PositionY);
            wcscpy(c->ID, L"데쓰 고르곤");
            c->Object.Scale          = 1.3f;
            c->Weapon[0].Type        = MODEL_CRESCENT_AXE;
            c->Weapon[1].Type        = MODEL_CRESCENT_AXE;
            c->Object.BlendMesh      = 1;
            c->Object.BlendMeshLight = 1.f;
            c->Level                 = 2;
            break;
    }
    return c;
}

CHARACTER* CreateLostTowerAndNoriaPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    int Level;
    switch (Type)
    {
        case MONSTER_CURSED_WIZARD:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"저주받은 법사");
            c->BodyPart[BODYPART_HELM].Type    = MODEL_LEGENDARY_HELM;
            c->BodyPart[BODYPART_ARMOR].Type   = MODEL_LEGENDARY_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type   = MODEL_LEGENDARY_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type  = MODEL_LEGENDARY_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type   = MODEL_LEGENDARY_BOOTS;
            c->Weapon[0].Type                  = MODEL_LEGENDARY_STAFF;
            c->Weapon[1].Type                  = MODEL_LEGENDARY_SHIELD;
            Level                              = 9;
            c->BodyPart[BODYPART_HELM].Level   = Level;
            c->BodyPart[BODYPART_ARMOR].Level  = Level;
            c->BodyPart[BODYPART_PANTS].Level  = Level;
            c->BodyPart[BODYPART_GLOVES].Level = Level;
            c->BodyPart[BODYPART_BOOTS].Level  = Level;


            c->PK = PVP_MURDERER2;
            SetCharacterScale(c);
            if (gMapManager.InDevilSquare() == true)
            {
                c->Object.Scale = 1.0f;
            }
            break;
        case MONSTER_ELITE_GOBLIN:
            OpenMonsterModel(MONSTER_MODEL_GOBLIN);
            c                 = CreateCharacter(Key, MODEL_GOBLIN, PositionX, PositionY);
            c->Weapon[0].Type = MODEL_MORNING_STAR;
            c->Weapon[1].Type = MODEL_HORN_SHIELD;
            c->Object.Scale   = 1.2f;
            c->Level          = 1;
            wcscpy(c->ID, L"고블린 대장");
            break;
        case MONSTER_AGON:
            OpenMonsterModel(MONSTER_MODEL_AGON);
            c = CreateCharacter(Key, MODEL_AGON, PositionX, PositionY);
            wcscpy(c->ID, L"아곤");
            c->Object.Scale   = 1.3f;
            c->Weapon[0].Type = MODEL_SERPENT_SWORD;
            c->Weapon[1].Type = MODEL_SERPENT_SWORD;
            break;
        case MONSTER_HUNTER:
            OpenMonsterModel(MONSTER_MODEL_HUNTER);
            c = CreateCharacter(Key, MODEL_HUNTER, PositionX, PositionY);
            wcscpy(c->ID, L"헌터");
            c->Weapon[0].Type = MODEL_ARQUEBUS;
            c->Object.Scale   = 0.95f;
            break;
        case MONSTER_BEETLE_MONSTER:
            OpenMonsterModel(MONSTER_MODEL_BEETLE_MONSTER);
            c                 = CreateCharacter(Key, MODEL_BEETLE_MONSTER, PositionX, PositionY);
            c->Weapon[0].Type = MODEL__SPEAR;
            c->Object.Scale   = 0.8f;
            wcscpy(c->ID, L"풍뎅이괴물");
            c->Object.BlendMesh = 1;
            break;
        case MONSTER_GOBLIN:
            OpenMonsterModel(MONSTER_MODEL_GOBLIN);
            c                 = CreateCharacter(Key, MODEL_GOBLIN, PositionX, PositionY);
            c->Weapon[0].Type = MODEL_AXE;
            c->Object.Scale   = 0.8f;
            wcscpy(c->ID, L"고블린");
            break;
    }
    return c;
}

CHARACTER* CreateDeviasPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_ICE_QUEEN:
            OpenMonsterModel(MONSTER_MODEL_ICE_QUEEN);
            c                        = CreateCharacter(Key, MODEL_ICE_QUEEN, PositionX, PositionY);
            c->Weapon[0].Type        = MODEL_ANGELIC_STAFF;
            c->Object.BlendMesh      = 2;
            c->Object.BlendMeshLight = 1.f;
            c->Object.Scale          = 1.1f;
            c->Object.LightEnable    = false;
            c->Level                 = 3;
            wcscpy(c->ID, L"아이스퀸");
            break;
        case MONSTER_HOMMERD:
            OpenMonsterModel(MONSTER_MODEL_HOMMERD);
            c                 = CreateCharacter(Key, MODEL_HOMMERD, PositionX, PositionY);
            c->Weapon[0].Type = MODEL_LARKAN_AXE;
            c->Weapon[1].Type = MODEL_BIG_ROUND_SHIELD;
            c->Object.Scale   = 1.15f;
            wcscpy(c->ID, L"호머드");
            break;
        case MONSTER_ICE_MONSTER:
            OpenMonsterModel(MONSTER_MODEL_ICE_MONSTER);
            c                        = CreateCharacter(Key, MODEL_ICE_MONSTER, PositionX, PositionY);
            c->Object.BlendMesh      = 0;
            c->Object.BlendMeshLight = 1.f;
            wcscpy(c->ID, L"얼음괴물");
            break;
        case MONSTER_GORGON:
            OpenMonsterModel(MONSTER_MODEL_GORGON);
            c = CreateCharacter(Key, MODEL_GORGON, PositionX, PositionY);
            wcscpy(c->ID, L"고르곤");
            c->Object.Scale          = 1.5f;
            c->Weapon[0].Type        = MODEL_GORGON_STAFF;
            c->Object.BlendMesh      = 1;
            c->Object.BlendMeshLight = 1.f;
            break;
        case MONSTER_CYCLOPS:
            OpenMonsterModel(MONSTER_MODEL_CYCLOPS);
            c = CreateCharacter(Key, MODEL_CYCLOPS, PositionX, PositionY);
            wcscpy(c->ID, L"싸이크롭스");
            c->Weapon[0].Type = MODEL_CRESCENT_AXE;


            break;
    }
    return c;
}

CHARACTER* CreateBullFallback(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_BULL_FIGHTER:
        case MONSTER_ELITE_BULL_FIGHTER:
        case MONSTER_POISON_BULL:
        default:
            OpenMonsterModel(MONSTER_MODEL_BULL_FIGHTER);
            c = CreateCharacter(Key, MODEL_BULL_FIGHTER, PositionX, PositionY);
            if (Type == MONSTER_BULL_FIGHTER)
            {
                c->Object.HiddenMesh = 0;
                wcscpy(c->ID, L"소뿔전사");
                c->Object.Scale   = 0.8f;
                c->Weapon[0].Type = MODEL_NIKKEA_AXE;
            }
            else if (Type == MONSTER_ELITE_BULL_FIGHTER)
            {
                c->Weapon[0].Type = MODEL_BERDYSH;
                wcscpy(c->ID, L"소뿔전사 대장");
                c->Object.Scale = 1.15f;
                c->Level        = 1;
            }
            else if (Type == MONSTER_POISON_BULL)
            {
                c->Weapon[0].Type = MODEL_GREAT_SCYTHE;
                wcscpy(c->ID, L"포이즌 소뿔전사");
                c->Object.Scale = 1.f;
                c->Level        = 2;

                g_CharacterRegisterBuff((&c->Object), eDeBuff_Poison);
            }
            break;
    }
    return c;
}

CHARACTER* CreateDungeonCreaturePreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_GHOST:
            OpenMonsterModel(MONSTER_MODEL_GHOST);
            c = CreateCharacter(Key, MODEL_GHOST_MONSTER, PositionX, PositionY);
            wcscpy(c->ID, L"고스트");
            c->Object.AlphaTarget = 0.4f;
            c->MoveSpeed          = 15;
            c->Blood              = true;
            break;
        case MONSTER_HELL_SPIDER:
            OpenMonsterModel(MONSTER_MODEL_HELL_SPIDER);
            c = CreateCharacter(Key, MODEL_HELL_SPIDER, PositionX, PositionY);
            wcscpy(c->ID, L"헬스파이더");
            c->Weapon[0].Type = MODEL_SERPENT_STAFF;
            c->Object.Scale   = 1.1f;
            break;
        case MONSTER_HOUND:
        case MONSTER_HELL_HOUND:
            OpenMonsterModel(MONSTER_MODEL_HOUND);
            c = CreateCharacter(Key, MODEL_HOUND, PositionX, PositionY);
            if (Type == MONSTER_HOUND)
            {
                c->Object.HiddenMesh = 0;
                wcscpy(c->ID, L"하운드");
                c->Object.Scale   = 0.85f;
                c->Weapon[0].Type = MODEL_SWORD_OF_ASSASSIN;
            }
            if (Type == MONSTER_HELL_HOUND)
            {
                c->Object.HiddenMesh = 1;
                c->Weapon[0].Type    = MODEL_FALCHION;
                c->Weapon[1].Type    = MODEL_PLATE_SHIELD;
                wcscpy(c->ID, L"헬하운드");
                c->Object.Scale = 1.1f;
                c->Level        = 1;
            }
            break;
    }
    return c;
}

CHARACTER* CreateArmoredCreaturePreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_DARK_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_DARK_KNIGHT);
            c = CreateCharacter(Key, MODEL_DARK_KNIGHT, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown10");
            c->Object.Scale   = 0.8f;
            c->Level          = 1;
            c->Weapon[0].Type = MODEL_DOUBLE_BLADE;
            break;
        case MONSTER_LICH:
        case MONSTER_THUNDER_LICH:
            OpenMonsterModel(MONSTER_MODEL_LICH);
            c = CreateCharacter(Key, MODEL_LICH, PositionX, PositionY);
            if (Type == MONSTER_LICH)
            {
                wcscpy(c->ID, L"리치");
                c->Weapon[0].Type = MODEL_SERPENT_STAFF;
                c->Object.Scale   = 0.85f;
            }
            else
            {
                wcscpy(c->ID, L"썬더 리치");
                c->Weapon[0].Type = MODEL_THUNDER_STAFF;
                c->Level          = 1;
                c->Object.Scale   = 1.1f;
            }
            break;
        case MONSTER_GIANT:
            OpenMonsterModel(MONSTER_MODEL_GIANT);
            c = CreateCharacter(Key, MODEL_GIANT, PositionX, PositionY);
            wcscpy(c->ID, L"자이언트");
            c->Weapon[0].Type = MODEL_DOUBLE_AXE;
            c->Weapon[1].Type = MODEL_DOUBLE_AXE;
            c->Object.Scale   = 1.6f;
            break;
    }
    return c;
}

CHARACTER* CreateSkeletonVariantPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_SKELETON_WARRIOR:
        case MONSTER_DEATH_KING:
        case MONSTER_DEATH_BONE:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"해골전사");
            c->Object.SubType = MODEL_SKELETON1;
            c->Blood          = true;
            if (Type == 14)
            {
                c->Object.Scale   = 0.95f;
                c->Weapon[0].Type = MODEL_GLADIUS;
                c->Weapon[1].Type = MODEL_BUCKLER;
            }
            else if (Type == 56)
            {
                c->Object.Scale   = 0.8f;
                c->Weapon[0].Type = MODEL_GREAT_SCYTHE;
            }
            else
            {
                c->Level          = 1;
                c->Object.Scale   = 1.4f;
                c->Weapon[0].Type = MODEL_BILL_OF_BALROG;
            }
            break;
        case MONSTER_SKELETON_ARCHER:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"해골궁수");
            c->Object.Scale   = 1.1f;
            c->Weapon[1].Type = MODEL_ELVEN_BOW;
            c->Object.SubType = MODEL_SKELETON2;
            c->Level          = 1;
            c->Blood          = true;
            break;
        case MONSTER_ELITE_SKELETON:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"해골전사 대장");
            c->Object.Scale   = 1.2f;
            c->Weapon[0].Type = MODEL_TOMAHAWK;
            c->Weapon[1].Type = MODEL_SKULL_SHIELD;
            c->Object.SubType = MODEL_SKELETON3;
            c->Level          = 1;
            c->Blood          = true;
            break;
        case MONSTER_ELITE_SKILL_SOLDIER:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"엘리트 해골전사");
            c->Object.Scale   = 0.95f;
            c->Object.SubType = MODEL_SKELETON_PCBANG;
            break;
    }
    return c;
}

CHARACTER* CreateHolidayOrAdminPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_JACK_OLANTERN:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"잭 오랜턴");
            c->Object.Scale   = 0.95f;
            c->Object.SubType = MODEL_HALLOWEEN;
            break;
        case MONSTER_SANTA:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"크리스마스 걸");
            c->Object.Scale   = 0.85f;
            c->Object.SubType = MODEL_XMAS_EVENT_CHANGE_GIRL;
            break;
        case MONSTER_GAMEMASTER:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"GameMaster");
            c->Object.Scale   = 1.0f;
            c->Object.SubType = MODEL_GM_CHARACTER;
            break;
    }
    return c;
}

CHARACTER* CreateGoldenSoldierOrArenaPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_GOLDEN_TITAN:
            OpenMonsterModel(MONSTER_MODEL_TITAN);
            c = CreateCharacter(Key, MODEL_TITAN, PositionX, PositionY);
            wcscpy(c->ID, L"타이탄");
            c->Object.Scale          = 1.8f;
            c->Object.BlendMesh      = 2;
            c->Object.BlendMeshLight = 1.f;
            o                        = &c->Object;
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 2, o, 30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 3, o, 30.f);
            break;
        case MONSTER_GOLDEN_SOLDIER:
        case MONSTER_SOLDIER:
            OpenMonsterModel(MONSTER_MODEL_SOLDIER);
            c = CreateCharacter(Key, MODEL_SOLDIER, PositionX, PositionY);
            wcscpy(c->ID, L"솔져");
            c->Weapon[1].Type = MODEL_AQUAGOLD_CROSSBOW;
            if (Type == 54)
                c->Object.Scale = 1.1f;
            else
                c->Object.Scale = 1.3f;
            break;
        case MONSTER_SOCCERBALL:
            c            = CreateCharacter(Key, MODEL_BALL, PositionX, PositionY);
            o            = &c->Object;
            o->BlendMesh = 2;
            o->Scale     = 1.8f;
            c->Level     = 1;
            break;
    }
    return c;
}

CHARACTER* CreateTrainerAndVendorPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_PET_TRAINER:
            OpenNpc(MODEL_NPC_BREEDER);
            c = CreateCharacter(Key, MODEL_NPC_BREEDER, PositionX, PositionY);
            wcscpy(c->ID, L"조련사 NPC");
            break;

#ifdef _PVP_MURDERER_HERO_ITEM
        case 227:
            OpenNpc(MODEL_MASTER);
            c = CreateCharacter(Key, MODEL_MASTER, PositionX, PositionY);
            wcscpy(c->ID, L"살인마상점");
            break;

        case 228:
            OpenNpc(MODEL_HERO_SHOP);
            c = CreateCharacter(Key, MODEL_HERO_SHOP, PositionX, PositionY);
            wcscpy(c->ID, L"영웅상점");
            break;
#endif  // _PVP_MURDERER_HERO_ITEM
    }
    return c;
}

CHARACTER* CreateVeteranNpcPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_MARLON:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"말론");
            c->BodyPart[BODYPART_HELM].Type    = MODEL_PLATE_HELM;
            c->BodyPart[BODYPART_HELM].Level   = 7;
            c->BodyPart[BODYPART_ARMOR].Type   = MODEL_PLATE_ARMOR;
            c->BodyPart[BODYPART_ARMOR].Level  = 7;
            c->BodyPart[BODYPART_PANTS].Type   = MODEL_PLATE_PANTS;
            c->BodyPart[BODYPART_PANTS].Level  = 7;
            c->BodyPart[BODYPART_GLOVES].Type  = MODEL_PLATE_GLOVES;
            c->BodyPart[BODYPART_GLOVES].Level = 7;
            c->BodyPart[BODYPART_BOOTS].Type   = MODEL_PLATE_BOOTS;
            c->BodyPart[BODYPART_BOOTS].Level  = 7;
            c->Weapon[0].Type                  = MODEL_BERDYSH;
            c->Weapon[0].Level                 = 8;
            c->Weapon[1].Type                  = -1;
            SetCharacterScale(c);
            c->Object.m_bpcroom = false;
            break;
        case MONSTER_ALEX:
            OpenNpc(MODEL_MERCHANT_MAN);
            c = CreateCharacter(Key, MODEL_MERCHANT_MAN, PositionX, PositionY);
            wcscpy(c->ID, L"로랜추가상인");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_MERCHANT_MAN_HEAD;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_MERCHANT_MAN_UPPER + 1;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_MERCHANT_MAN_GLOVES + 1;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_MERCHANT_MAN_BOOTS;
            break;
        case MONSTER_ARCHANGEL:
            OpenNpc(MODEL_NPC_ARCHANGEL);
            c        = CreateCharacter(Key, MODEL_NPC_ARCHANGEL, PositionX, PositionY);
            o        = &c->Object;
            o->Scale = 1.f;
            o->Kind  = KIND_NPC;
            break;
        case MONSTER_MESSENGER_OF_ARCH:
            OpenNpc(MODEL_NPC_ARCHANGEL_MESSENGER);
            c        = CreateCharacter(Key, MODEL_NPC_ARCHANGEL_MESSENGER, PositionX, PositionY);
            o        = &c->Object;
            o->Scale = 1.f;
            o->Kind  = KIND_NPC;
            break;

        case MONSTER_GOBLIN_GATE:
            OpenMonsterModel(MONSTER_MODEL_GOBLIN);
            c                  = CreateCharacter(Key, MODEL_GOBLIN, PositionX, PositionY);
            c->Weapon[0].Type  = MODEL_STAFF;
            c->Weapon[0].Level = 4;
            c->Object.Scale    = 1.5f;
            c->Object.Kind     = KIND_NPC;
            SetAction(&c->Object, 0);
            break;
    }
    return c;
}

CHARACTER* CreateQuestNpcPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_SEVINA_THE_PRIESTESS:
            OpenNpc(MODEL_NPC_SEVINA);
            c        = CreateCharacter(Key, MODEL_NPC_SEVINA, PositionX, PositionY);
            o        = &c->Object;
            o->Scale = 1.f;
            o->Kind  = KIND_NPC;
            break;

        case MONSTER_GOLDEN_ARCHER:
            OpenNpc(MODEL_PLAYER);
            c          = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            o          = &c->Object;
            o->SubType = MODEL_SKELETON2;
            o->Scale   = 1.0f;
            o->Kind    = KIND_NPC;
            c->Level   = 8;
            break;
        case MONSTER_OSBOURNE:
            OpenNpc(MODEL_REFINERY_NPC);
            c = CreateCharacter(Key, MODEL_REFINERY_NPC, PositionX, PositionY);
            o = &c->Object;
            break;
        case MONSTER_JERRIDON:  //환원
            OpenNpc(MODEL_RECOVERY_NPC);
            c = CreateCharacter(Key, MODEL_RECOVERY_NPC, PositionX, PositionY);
            o = &c->Object;
            break;
        case MONSTER_CHAOS_GOBLIN:
            OpenNpc(MODEL_MIX_NPC);
            c            = CreateCharacter(Key, MODEL_MIX_NPC, PositionX, PositionY);
            o            = &c->Object;
            o->BlendMesh = 1;
            break;
        case MONSTER_ELF_SOLDIER:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            MakeElfHelper(c);
            wcscpy(c->ID, L"페이아");
            o = &c->Object;
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 42, o, 15.f);
            break;
        case MONSTER_ELF_LALA:
            OpenNpc(MODEL_ELF_WIZARD);
            c = CreateCharacter(Key, MODEL_ELF_WIZARD, PositionX, PositionY);
            wcscpy(c->ID, L"라라 요정");
            o              = &c->Object;
            o->BlendMesh   = 1;
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 140.f;
            break;
    }
    return c;
}

CHARACTER* CreateGuardAndTravelingVendorPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_CROSSBOW_GUARD:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"경비병");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_PLATE_HELM;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_PLATE_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type  = MODEL_PLATE_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_PLATE_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_PLATE_BOOTS;
            c->Weapon[0].Type                 = MODEL_LIGHT_CROSSBOW;
            c->Weapon[1].Type                 = MODEL_BOLT;
            SetCharacterScale(c);
            break;
        case MONSTER_WANDERING_MERCHANT_MARTIN:
            OpenNpc(MODEL_MERCHANT_MAN);
            c = CreateCharacter(Key, MODEL_MERCHANT_MAN, PositionX, PositionY);
            wcscpy(c->ID, L"떠돌이 상인");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_MERCHANT_MAN_HEAD + 1;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_MERCHANT_MAN_UPPER + 1;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_MERCHANT_MAN_GLOVES + 1;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_MERCHANT_MAN_BOOTS + 1;
            break;
        case MONSTER_BERDYSH_GUARD:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"경비병");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_PLATE_HELM;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_PLATE_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type  = MODEL_PLATE_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_PLATE_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_PLATE_BOOTS;
            c->Weapon[0].Type                 = MODEL_BERDYSH;
            SetCharacterScale(c);
            break;
        case MONSTER_WANDERING_MERCHANT_HAROLD:
            OpenNpc(MODEL_MERCHANT_MAN);
            c = CreateCharacter(Key, MODEL_MERCHANT_MAN, PositionX, PositionY);
            wcscpy(c->ID, L"떠돌이 상인");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_MERCHANT_MAN_HEAD;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_MERCHANT_MAN_UPPER;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_MERCHANT_MAN_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_MERCHANT_MAN_BOOTS;
            break;
        case MONSTER_WANDERING_MERCHANT_ZYRO:
            OpenNpc(MODEL_GAMBLE_NPC_MOSS);
            c = CreateCharacter(Key, MODEL_GAMBLE_NPC_MOSS, PositionX, PositionY);
            wcscpy(c->ID, L"떠돌이 상인");
            c->Object.LifeTime     = 100;
            c->Object.Scale        = 0.8f;
            c->Object.m_fEdgeScale = 1.1f;
            for (int i = 0; i < 6; i++)
            {
                Models[MODEL_GAMBLE_NPC_MOSS].Actions[i].PlaySpeed = 0.33f;
            }
            break;
    }
    return c;
}

CHARACTER* CreateTownMerchantPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_POTION_GIRL_AMY:
            OpenNpc(MODEL_MERCHANT_GIRL);
            c = CreateCharacter(Key, MODEL_MERCHANT_GIRL, PositionX, PositionY);
            wcscpy(c->ID, L"물약파는 소녀");
            c->BodyPart[BODYPART_HELM].Type  = MODEL_MERCHANT_GIRL_HEAD;
            c->BodyPart[BODYPART_ARMOR].Type = MODEL_MERCHANT_GIRL_UPPER;
            c->BodyPart[BODYPART_PANTS].Type = MODEL_MERCHANT_GIRL_LOWER;
            break;
        case MONSTER_LUMEN_THE_BARMAID:
            OpenNpc(MODEL_MERCHANT_FEMALE);
            c = CreateCharacter(Key, MODEL_MERCHANT_FEMALE, PositionX, PositionY);
            wcscpy(c->ID, L"술집마담 리아먼");
            c->BodyPart[BODYPART_HELM].Type  = MODEL_MERCHANT_FEMALE_HEAD + 1;
            c->BodyPart[BODYPART_ARMOR].Type = MODEL_MERCHANT_FEMALE_UPPER + 1;
            c->BodyPart[BODYPART_PANTS].Type = MODEL_MERCHANT_FEMALE_LOWER + 1;
            c->BodyPart[BODYPART_BOOTS].Type = MODEL_MERCHANT_FEMALE_BOOTS + 1;
            break;
    }
    return c;
}

CHARACTER* CreateCrywolfAltarPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_WOLF_STATUS:
            OpenNpc(MODEL_CRYWOLF_STATUE);
            c = CreateCharacter(Key, MODEL_CRYWOLF_STATUE, PositionX, PositionY);
            wcscpy(c->ID, L"석상");
            DeactivateCharacterSlot(c);
            break;
        case MONSTER_WOLF_ALTAR1:
            OpenNpc(MODEL_CRYWOLF_ALTAR1);
            c = CreateCharacter(Key, MODEL_CRYWOLF_ALTAR1, PositionX, PositionY);
            wcscpy(c->ID, L"제단1");
            c->Object.Position[2] -= 10.0f;
            c->Object.HiddenMesh   = -2;
            c->Object.Visible      = false;
            c->Object.EnableShadow = false;
            break;
        case MONSTER_WOLF_ALTAR2:
            OpenNpc(MODEL_CRYWOLF_ALTAR2);
            c = CreateCharacter(Key, MODEL_CRYWOLF_ALTAR2, PositionX, PositionY);
            wcscpy(c->ID, L"제단2");
            c->Object.HiddenMesh = -2;
            c->Object.Position[2] -= 10.0f;
            c->Object.Visible      = false;
            c->Object.EnableShadow = false;
            break;
        case MONSTER_WOLF_ALTAR3:
            OpenNpc(MODEL_CRYWOLF_ALTAR3);
            c = CreateCharacter(Key, MODEL_CRYWOLF_ALTAR3, PositionX, PositionY);
            wcscpy(c->ID, L"제단3");
            c->Object.HiddenMesh = -2;
            c->Object.Position[2] -= 10.0f;
            c->Object.Visible      = false;
            c->Object.EnableShadow = false;
            break;
        case MONSTER_WOLF_ALTAR4:
            OpenNpc(MODEL_CRYWOLF_ALTAR4);
            c = CreateCharacter(Key, MODEL_CRYWOLF_ALTAR4, PositionX, PositionY);
            wcscpy(c->ID, L"제단4");
            c->Object.HiddenMesh = -2;
            c->Object.Position[2] -= 10.0f;
            c->Object.Visible      = false;
            c->Object.EnableShadow = false;
            break;
        case MONSTER_WOLF_ALTAR5:
            OpenNpc(MODEL_CRYWOLF_ALTAR5);
            c = CreateCharacter(Key, MODEL_CRYWOLF_ALTAR5, PositionX, PositionY);
            wcscpy(c->ID, L"제단5");
            c->Object.HiddenMesh = -2;
            c->Object.Position[2] -= 10.0f;
            c->Object.Visible      = false;
            c->Object.EnableShadow = false;
            break;
    }
    return c;
}

CHARACTER* CreateSeasonalHelperPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_ELPHIS:
            OpenNpc(MODEL_SMELTING_NPC);
            c = CreateCharacter(Key, MODEL_SMELTING_NPC, PositionX + 1, PositionY - 1);
            wcscpy(c->ID, L"제련의탑NPC");
            c->Object.Scale           = 2.5f;
            c->Object.EnableShadow    = false;
            c->Object.m_bRenderShadow = false;
            break;
        case MONSTER_FIREWORKS_GIRL:
            OpenNpc(MODEL_WEDDING_NPC);
            c = CreateCharacter(Key, MODEL_WEDDING_NPC, PositionX, PositionY);
            wcscpy(c->ID, L"WeddingNPC");
            c->Object.Scale           = 1.1f;
            c->Object.EnableShadow    = false;
            c->Object.m_bRenderShadow = false;
            break;
        case MONSTER_LUKE_THE_HELPER:
        case MONSTER_LEO_THE_HELPER:
        case MONSTER_HELPER_ELLEN:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"HelperName");
            c->BodyPart[BODYPART_HELM].Type   = MODEL_PLATE_HELM;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_PLATE_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type  = MODEL_PLATE_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_PLATE_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_PLATE_BOOTS;
            c->Weapon[0].Type                 = -1;
            SetCharacterScale(c);
            c->Object.m_bpcroom = true;
            break;
        case MONSTER_ORACLE_LAYLA:
            OpenNpc(MODEL_KALIMA_SHOP);
            c = CreateCharacter(Key, MODEL_KALIMA_SHOP, PositionX, PositionY);
            c->Object.Position[2] += 140.0f;
            wcscpy(c->ID, L"KalimaShop");
            break;
    }
    return c;
}

CHARACTER* CreateEventRewardNpcPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_CHAOS_CARD_MASTER: {
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            wcscpy(c->ID, L"ChaosCard");
            c->BodyPart[BODYPART_HELM].Type    = MODEL_VENOM_MIST_HELM;
            c->BodyPart[BODYPART_ARMOR].Type   = MODEL_VENOM_MIST_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type   = MODEL_VENOM_MIST_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type  = MODEL_VENOM_MIST_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type   = MODEL_VENOM_MIST_BOOTS;
            c->Wing.Type                       = MODEL_WINGS_OF_HEAVEN;
            int iLevel                         = 9;
            c->BodyPart[BODYPART_HELM].Level   = iLevel;
            c->BodyPart[BODYPART_ARMOR].Level  = iLevel;
            c->BodyPart[BODYPART_PANTS].Level  = iLevel;
            c->BodyPart[BODYPART_GLOVES].Level = iLevel;
            c->BodyPart[BODYPART_BOOTS].Level  = iLevel;
            c->Weapon[0].Type                  = -1;
            SetCharacterScale(c);
            c->Object.SubType = Type;
        }
        break;
        case MONSTER_PAMELA_THE_SUPPLIER: {
            OpenNpc(MODEL_BC_NPC1);
            c = CreateCharacter(Key, MODEL_BC_NPC1, PositionX, PositionY);
            wcscpy(c->ID, L"공성 NPC");
            c->Object.Scale    = 1.0f;
            c->Object.Angle[2] = 0.f;
            CreateObject(MODEL_BC_BOX, c->Object.Position, c->Object.Angle);
        }
        break;
        case MONSTER_ANGELA_THE_SUPPLIER: {
            OpenNpc(MODEL_BC_NPC2);
            c = CreateCharacter(Key, MODEL_BC_NPC2, PositionX, PositionY);
            wcscpy(c->ID, L"공성 NPC");
            c->Object.Scale    = 1.0f;
            c->Object.Angle[2] = 90.f;
            CreateObject(MODEL_BC_BOX, c->Object.Position, c->Object.Angle);
        }
        break;
        case MONSTER_GATEKEEPER:
            OpenNpc(MODEL_NPC_CASTEL_GATE);
            c = CreateCharacter(Key, MODEL_NPC_CASTEL_GATE, PositionX, PositionY, 90.f);
            wcscpy(c->ID, L"성문");
            o                         = &c->Object;
            o->Position[2]            = RequestTerrainHeight(o->Position[0], o->Position[1]) + 240.f;
            c->Object.Scale           = 1.2f;
            c->Object.m_fEdgeScale    = 1.1f;
            c->Object.EnableShadow    = false;
            c->Object.m_bRenderShadow = false;
            break;
    }
    return c;
}

CHARACTER* CreateSpringEventPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    OBJECT* o;
    switch (Type)
    {
        case MONSTER_LUNAR_RABBIT: {
            OpenMonsterModel(MONSTER_MODEL_LUNAR_RABBIT);
            c = CreateCharacter(Key, MODEL_LUNAR_RABBIT, PositionX, PositionY);
            wcscpy(c->ID, L"달토끼");
            c->Object.Scale        = 0.8f;
            c->Weapon[0].Type      = -1;
            c->Weapon[1].Type      = -1;
            c->Object.SubType      = rand() % 3;
            c->Object.m_iAnimation = 0;

            BoneManager::RegisterBone(c, L"Rabbit_1", 3);   // Bip01 Spine
            BoneManager::RegisterBone(c, L"Rabbit_2", 16);  // Bip01 Head
            BoneManager::RegisterBone(c, L"Rabbit_3", 15);  // Bip01 Neck1
            BoneManager::RegisterBone(c, L"Rabbit_4", 2);   // Bip01 Pelvis
        }

        break;
        case MONSTER_CHERRY_BLOSSOM_SPIRIT: {
            OpenNpc(MODEL_NPC_CHERRYBLOSSOM);
            c                      = CreateCharacter(Key, MODEL_NPC_CHERRYBLOSSOM, PositionX, PositionY);
            c->Object.Scale        = 0.65f;
            c->Object.m_fEdgeScale = 1.08f;
            o                      = &c->Object;
            o->Position[2]         = RequestTerrainHeight(o->Position[0], o->Position[1]) + 170.f;
            wcscpy(c->ID, L"벚꽃의정령");
        }
        break;
        case MONSTER_CHERRY_BLOSSOM_TREE: {
            OpenNpc(MODEL_NPC_CHERRYBLOSSOMTREE);
            c                         = CreateCharacter(Key, MODEL_NPC_CHERRYBLOSSOMTREE, PositionX, PositionY);
            c->Object.Scale           = 1.0f;
            c->Object.m_fEdgeScale    = 0.0f;
            c->Object.m_bRenderShadow = false;
            wcscpy(c->ID, L"벚꽃나무");
        }
        break;
    }
    return c;
}

CHARACTER* CreateLuckyAndResetNpcPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_DAVID:
            OpenNpc(MODEL_LUCKYITEM_NPC);
            c = CreateCharacter(Key, MODEL_LUCKYITEM_NPC, PositionX, PositionY);
            wcscpy(c->ID, L"Lucky Item NPC");
            c->Object.Scale                                  = 0.95f;
            c->Object.m_fEdgeScale                           = 1.2f;
            Models[MODEL_LUCKYITEM_NPC].Actions[0].PlaySpeed = 0.45f;
            Models[MODEL_LUCKYITEM_NPC].Actions[1].PlaySpeed = 0.5f;



            break;
        case MONSTER_REINIT_HELPER: {
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);

            wcscpy(c->ID, L"초기화 도우미");

            c->BodyPart[BODYPART_HELM].Type   = MODEL_PLATE_HELM;
            c->BodyPart[BODYPART_ARMOR].Type  = MODEL_PLATE_ARMOR;
            c->BodyPart[BODYPART_PANTS].Type  = MODEL_PLATE_PANTS;
            c->BodyPart[BODYPART_GLOVES].Type = MODEL_PLATE_GLOVES;
            c->BodyPart[BODYPART_BOOTS].Type  = MODEL_PLATE_BOOTS;

            c->Object.m_fEdgeScale = 1.15f;
            c->Weapon[0].Type      = MODEL_LIGHT_CROSSBOW;
            c->Weapon[1].Type      = MODEL_BOLT;
            SetCharacterScale(c);
        }
        break;
    }
    return c;
}

CHARACTER* CreateTransformationPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_TRANSFORMED_SNOWMAN:
            OpenNpc(MODEL_XMAS2008_SNOWMAN);
            c = CreateCharacter(Key, MODEL_XMAS2008_SNOWMAN, PositionX, PositionY);
            ::wcscpy(c->ID, L"Unknown");
            c->Object.LifeTime = 100;
            c->Object.Scale    = 1.3f;
            break;
#ifdef PJH_ADD_PANDA_CHANGERING
        case MONSTER_TRANSFORMED_PANDA:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"Unknown");
            c->Object.SubType = MODEL_PANDA;
            break;
#endif  //PJH_ADD_PANDA_CHANGERING
        case MONSTER_TRANSFORMED_SKELETON:
            c = CreateCharacter(Key, MODEL_PLAYER, PositionX, PositionY);
            ::wcscpy(c->ID, L"Unknown");
            c->Object.SubType = MODEL_SKELETON_CHANGED;
            break;
    }
    return c;
}

CHARACTER* CreateLittleSantaPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_LITTLE_SANTA_YELLOW:
        case MONSTER_LITTLE_SANTA_GREEN:
        case MONSTER_LITTLE_SANTA_RED:
        case MONSTER_LITTLE_SANTA_BLUE:
        case MONSTER_LITTLE_SANTA_WHITE:
        case MONSTER_LITTLE_SANTA_BLACK:
        case MONSTER_LITTLE_SANTA_ORANGE:
        case MONSTER_LITTLE_SANTA_PINK: {
            int _Model_NpcIndex = MODEL_LITTLESANTA + (Type - 468);

            OpenNpc(_Model_NpcIndex);
            c = CreateCharacter(Key, _Model_NpcIndex, PositionX, PositionY);

            c->Object.Scale = 0.43f;

            for (int i = 0; i < 5; i++)
            {
                if (i < 2 || i == 4)
                {
                    //xmassanta_stand_1~2 || xmassanta_idle3
                    Models[_Model_NpcIndex].Actions[i].PlaySpeed = 0.4f;
                }
                else  // if(i >= 2 && i < 4)
                {
                    //xmassanta_idle1~2
                    Models[_Model_NpcIndex].Actions[i].PlaySpeed = 0.5f;
                }
            }
            wcscpy(c->ID, L"little santa");
        }
        break;
    }
    return c;
}

CHARACTER* CreateMerchantAndGoldenRabbitPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_MOSS_THE_MERCHANT: {
            OpenNpc(MODEL_GAMBLE_NPC_MOSS);
            c = CreateCharacter(Key, MODEL_GAMBLE_NPC_MOSS, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.LifeTime     = 100;
            c->Object.Scale        = 0.8f;
            c->Object.m_fEdgeScale = 1.1f;

            for (int i = 0; i < 6; i++)
            {
                Models[MODEL_GAMBLE_NPC_MOSS].Actions[i].PlaySpeed = 0.33f;
            }
        }
        break;
        case MONSTER_GOLDEN_RABBIT:
            OpenMonsterModel(MONSTER_MODEL_RABBIT);
            c = CreateCharacter(Key, MODEL_RABBIT, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.Scale   = 1.0f * 0.95f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            break;
    }
    return c;
}

CHARACTER* CreateGoldenCombatPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_GOLDEN_DARK_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_DARK_KNIGHT);
            c = CreateCharacter(Key, MODEL_DARK_KNIGHT, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.Scale   = 0.8f;
            c->Level          = 1;
            c->Weapon[0].Type = MODEL_DOUBLE_BLADE;
            break;
            break;
        case MONSTER_GOLDEN_STONE_GOLEM:
            OpenMonsterModel(MONSTER_MODEL_GOLDEN_STONE_GOLEM);
            c                 = CreateCharacter(Key, MODEL_GOLDEN_STONE_GOLEM, PositionX, PositionY);
            c->Object.Scale   = 1.35f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            BoneManager::RegisterBone(c, L"Monster101_L_Arm", 12);
            BoneManager::RegisterBone(c, L"Monster101_R_Arm", 20);
            BoneManager::RegisterBone(c, L"Monster101_Head", 6);
            break;
        case MONSTER_GOLDEN_CRUST:
            OpenMonsterModel(MONSTER_MODEL_CRUST);
            c                        = CreateCharacter(Key, MODEL_CRUST, PositionX, PositionY);
            c->Object.Scale          = 1.1f;
            c->Weapon[0].Type        = MODEL_THUNDER_BLADE;
            c->Weapon[0].Level       = 5;
            c->Weapon[1].Type        = MODEL_LEGENDARY_SHIELD;
            c->Weapon[1].Level       = 0;
            c->Object.BlendMesh      = 1;
            c->Object.BlendMeshLight = 1.f;
            break;
        case MONSTER_GOLDEN_SATYROS:
            OpenMonsterModel(MONSTER_MODEL_SATYROS);
            c                 = CreateCharacter(Key, MODEL_SATYROS, PositionX, PositionY);
            c->Object.Scale   = 1.3f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            wcscpy(c->ID, L"Unknown");
            break;
    }
    return c;
}

CHARACTER* CreateGoldenBossPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_GOLDEN_TWIN_TAIL:
            OpenMonsterModel(MONSTER_MODEL_TWIN_TAIL);
            c                  = CreateCharacter(Key, MODEL_TWIN_TAIL, PositionX, PositionY);
            c->Object.Scale    = 1.3f;
            c->Object.Angle[0] = 0.0f;
            c->Object.Gravity  = 0.0f;
            c->Object.Distance = (float)(rand() % 20) / 10.0f;
            c->Weapon[0].Type  = -1;
            c->Weapon[1].Type  = -1;
            BoneManager::RegisterBone(c, L"Twintail_Hair24", 16);
            BoneManager::RegisterBone(c, L"Twintail_Hair32", 24);
            break;
        case MONSTER_GOLDEN_IRON_KNIGHT:
            OpenMonsterModel(MONSTER_MODEL_IRON_KNIGHT);
            c = CreateCharacter(Key, MODEL_IRON_KNIGHT, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.Scale   = 1.5f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            break;
        case MONSTER_GOLDEN_NAPIN:
            OpenMonsterModel(MONSTER_MODEL_NAPIN);
            c = CreateCharacter(Key, MODEL_NAPIN, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.Scale   = 0.95f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            break;
        case MONSTER_GOLDEN_GREAT_DRAGON:
            OpenMonsterModel(MONSTER_MODEL_DRAGON);
            c = CreateCharacter(Key, MODEL_DRAGON_, PositionX, PositionY);
            wcscpy(c->ID, L"Unknown");
            c->Object.Scale   = 0.88f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            break;
    }
    return c;
}

CHARACTER* CreateVeinaPreset(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = nullptr;
    switch (Type)
    {
        case MONSTER_PRIESTESS_VEINA:
            OpenNpc(MODEL_BENA);
            c = CreateCharacter(Key, MODEL_BENA, PositionX, PositionY);
            wcscpy(c->ID, L"신녀 베이나");
            c->Object.Position[2] += 145.0f;
            break;
    }
    return c;
}

using LegacyMonsterFactory = CHARACTER* (*)(EMonsterType, int, int, int);

struct LegacyFactoryRoute
{
    int monsterType;
    LegacyMonsterFactory create;
};

// Direct indexing selects exactly one procedural group, without running a
// linear trial of every specialized spawn routine on the viewport hot path.
constexpr LegacyFactoryRoute kLegacyFactoryRoutes[] = {
    {MONSTER_GUARDSMAN, CreateGuardOrKalimaPreset},
#ifdef ADD_ELF_SUMMON
    {276, CreateGuardOrKalimaPreset},
#endif  // ADD_ELF_SUMMON
    {MONSTER_GATE_TO_KALIMA_1, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_2, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_3, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_4, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_5, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_6, CreateGuardOrKalimaPreset},
    {MONSTER_GATE_TO_KALIMA_7, CreateGuardOrKalimaPreset},
    {MONSTER_CHAOS_CASTLE_1, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_3, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_5, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_7, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_9, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_11, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_13, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_2, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_4, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_6, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_8, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_10, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_12, CreateChaosCastlePreset},
    {MONSTER_CHAOS_CASTLE_14, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_1, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_2, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_3, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_4, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_5, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_6, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_7, CreateChaosCastlePreset},
    {MONSTER_MAGIC_SKELETON_8, CreateChaosCastlePreset},
    {MONSTER_CASTLE_GATE, CreateCastleStructurePreset},
    {MONSTER_STATUE_OF_SAINT_1, CreateCastleStructurePreset},
    {MONSTER_STATUE_OF_SAINT_2, CreateCastleStructurePreset},
    {MONSTER_STATUE_OF_SAINT_3, CreateCastleStructurePreset},
    {MONSTER_CHIEF_SKELETON_WARRIOR_1, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_2, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_3, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_4, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_5, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_6, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_7, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_WARRIOR_8, CreateCastleSkeletonWarrior},
    {MONSTER_CHIEF_SKELETON_ARCHER_1, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_2, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_3, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_4, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_5, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_6, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_7, CreateCastleSkeletonArcher},
    {MONSTER_CHIEF_SKELETON_ARCHER_8, CreateCastleSkeletonArcher},
    {MONSTER_DARK_SKULL_SOLDIER_1, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_2, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_3, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_4, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_5, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_6, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_7, CreateCastleDarkSkullSoldier},
    {MONSTER_DARK_SKULL_SOLDIER_8, CreateCastleDarkSkullSoldier},
    {MONSTER_GIANT_OGRE_1, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_2, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_3, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_4, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_5, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_6, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_7, CreateCastleOgre},
    {MONSTER_GIANT_OGRE_8, CreateCastleOgre},
    {MONSTER_RED_SKELETON_KNIGHT_1, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_2, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_3, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_4, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_5, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_6, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_7, CreateCastleRedSkeletonKnight},
    {MONSTER_RED_SKELETON_KNIGHT_8, CreateCastleRedSkeletonKnight},
    {MONSTER_GOLDEN_GOBLIN, CreateEarlyGoldenInvasionPreset},
    {MONSTER_GOLDEN_LIZARD_KING, CreateEarlyGoldenInvasionPreset},
    {MONSTER_GOLDEN_TANTALLOS, CreateEarlyGoldenInvasionPreset},
    {MONSTER_GOLDEN_WHEEL, CreateEarlyGoldenInvasionPreset},
    {MONSTER_ALQUAMOS, CreateIcarusPreset},
    {MONSTER_QUEEN_RAINER, CreateIcarusPreset},
    {MONSTER_OMEGA_WING, CreateIcarusPreset},
    {MONSTER_MEGA_CRUST, CreateIcarusPreset},
    {MONSTER_ALPHA_CRUST, CreateIcarusPreset},
    {MONSTER_PHANTOM_KNIGHT, CreateIcarusPreset},
    {MONSTER_DRAKAN, CreateIcarusBossPreset},
    {MONSTER_GREAT_DRAKAN, CreateIcarusBossPreset},
    {MONSTER_DARK_PHOENIX, CreateIcarusBossPreset},
    {MONSTER_ORC_ARCHER, CreateOrcVariantPreset},
    {MONSTER_ORC_ARCHER_OF_DOOM, CreateOrcVariantPreset},
    {MONSTER_ELITE_ORC, CreateOrcVariantPreset},
    {MONSTER_ORC_SOLDIER_OF_DOOM, CreateOrcVariantPreset},
    {MONSTER_CURSED_KING, CreateInvasionSorcererPreset},
    {MONSTER_WHITE_WIZARD, CreateInvasionSorcererPreset},
    {MONSTER_EVIL_GOBLIN, CreateInvasionSorcererPreset},
    {MONSTER_CURSED_SANTA, CreateInvasionSorcererPreset},
    {MONSTER_MUTANT_HERO, CreateTarkanSoldierPreset},
    {MONSTER_MUTANT, CreateTarkanSoldierPreset},
    {MONSTER_DEATH_BEAM_KNIGHT, CreateTarkanSoldierPreset},
    {MONSTER_BEAM_KNIGHT, CreateTarkanSoldierPreset},
    {MONSTER_BLOODY_WOLF, CreateTarkanSoldierPreset},
    {MONSTER_TANTALLOS, CreateTarkanHeavyPreset},
    {MONSTER_ZAIKAN, CreateTarkanHeavyPreset},
    {MONSTER_IRON_WHEEL, CreateTarkanHeavyPreset},
    {MONSTER_SILVER_VALKYRIE, CreateTarkanHeavyPreset},
    {MONSTER_GREAT_BAHAMUT, CreateAtlansPreset},
    {MONSTER_HYDRA, CreateAtlansPreset},
    {MONSTER_LIZARD_KING, CreateAtlansPreset},
    {MONSTER_VALKYRIE, CreateAtlansPreset},
    {MONSTER_RED_DRAGON, CreateDungeonDemonPreset},
    {MONSTER_DEATH_COW, CreateDungeonDemonPreset},
    {MONSTER_DEATH_KNIGHT, CreateDungeonDemonPreset},
    {MONSTER_POISON_SHADOW, CreateDungeonDemonPreset},
    {MONSTER_BALROG, CreateDungeonDemonPreset},
    {MONSTER_METAL_BALROG, CreateDungeonDemonPreset},
    {MONSTER_SHADOW, CreateDungeonDemonPreset},
    {MONSTER_DEATH_GORGON, CreateDungeonDemonPreset},
    {MONSTER_CURSED_WIZARD, CreateLostTowerAndNoriaPreset},
    {MONSTER_ELITE_GOBLIN, CreateLostTowerAndNoriaPreset},
    {MONSTER_AGON, CreateLostTowerAndNoriaPreset},
    {MONSTER_HUNTER, CreateLostTowerAndNoriaPreset},
    {MONSTER_BEETLE_MONSTER, CreateLostTowerAndNoriaPreset},
    {MONSTER_GOBLIN, CreateLostTowerAndNoriaPreset},
    {MONSTER_ICE_QUEEN, CreateDeviasPreset},
    {MONSTER_HOMMERD, CreateDeviasPreset},
    {MONSTER_ICE_MONSTER, CreateDeviasPreset},
    {MONSTER_GORGON, CreateDeviasPreset},
    {MONSTER_CYCLOPS, CreateDeviasPreset},
    {MONSTER_GHOST, CreateDungeonCreaturePreset},
    {MONSTER_HELL_SPIDER, CreateDungeonCreaturePreset},
    {MONSTER_HOUND, CreateDungeonCreaturePreset},
    {MONSTER_HELL_HOUND, CreateDungeonCreaturePreset},
    {MONSTER_DARK_KNIGHT, CreateArmoredCreaturePreset},
    {MONSTER_LICH, CreateArmoredCreaturePreset},
    {MONSTER_THUNDER_LICH, CreateArmoredCreaturePreset},
    {MONSTER_GIANT, CreateArmoredCreaturePreset},
    {MONSTER_SKELETON_WARRIOR, CreateSkeletonVariantPreset},
    {MONSTER_DEATH_KING, CreateSkeletonVariantPreset},
    {MONSTER_DEATH_BONE, CreateSkeletonVariantPreset},
    {MONSTER_SKELETON_ARCHER, CreateSkeletonVariantPreset},
    {MONSTER_ELITE_SKELETON, CreateSkeletonVariantPreset},
    {MONSTER_ELITE_SKILL_SOLDIER, CreateSkeletonVariantPreset},
    {MONSTER_JACK_OLANTERN, CreateHolidayOrAdminPreset},
    {MONSTER_SANTA, CreateHolidayOrAdminPreset},
    {MONSTER_GAMEMASTER, CreateHolidayOrAdminPreset},
    {MONSTER_GOLDEN_TITAN, CreateGoldenSoldierOrArenaPreset},
    {MONSTER_GOLDEN_SOLDIER, CreateGoldenSoldierOrArenaPreset},
    {MONSTER_SOLDIER, CreateGoldenSoldierOrArenaPreset},
    {MONSTER_SOCCERBALL, CreateGoldenSoldierOrArenaPreset},
    {MONSTER_PET_TRAINER, CreateTrainerAndVendorPreset},
#ifdef _PVP_MURDERER_HERO_ITEM
    {227, CreateTrainerAndVendorPreset},
    {228, CreateTrainerAndVendorPreset},
#endif  // _PVP_MURDERER_HERO_ITEM
    {MONSTER_MARLON, CreateVeteranNpcPreset},
    {MONSTER_ALEX, CreateVeteranNpcPreset},
    {MONSTER_ARCHANGEL, CreateVeteranNpcPreset},
    {MONSTER_MESSENGER_OF_ARCH, CreateVeteranNpcPreset},
    {MONSTER_GOBLIN_GATE, CreateVeteranNpcPreset},
    {MONSTER_SEVINA_THE_PRIESTESS, CreateQuestNpcPreset},
    {MONSTER_GOLDEN_ARCHER, CreateQuestNpcPreset},
    {MONSTER_OSBOURNE, CreateQuestNpcPreset},
    {MONSTER_JERRIDON, CreateQuestNpcPreset},
    {MONSTER_CHAOS_GOBLIN, CreateQuestNpcPreset},
    {MONSTER_ELF_SOLDIER, CreateQuestNpcPreset},
    {MONSTER_ELF_LALA, CreateQuestNpcPreset},
    {MONSTER_CROSSBOW_GUARD, CreateGuardAndTravelingVendorPreset},
    {MONSTER_WANDERING_MERCHANT_MARTIN, CreateGuardAndTravelingVendorPreset},
    {MONSTER_BERDYSH_GUARD, CreateGuardAndTravelingVendorPreset},
    {MONSTER_WANDERING_MERCHANT_HAROLD, CreateGuardAndTravelingVendorPreset},
    {MONSTER_WANDERING_MERCHANT_ZYRO, CreateGuardAndTravelingVendorPreset},
    {MONSTER_POTION_GIRL_AMY, CreateTownMerchantPreset},
    {MONSTER_LUMEN_THE_BARMAID, CreateTownMerchantPreset},
    {MONSTER_WOLF_STATUS, CreateCrywolfAltarPreset},
    {MONSTER_WOLF_ALTAR1, CreateCrywolfAltarPreset},
    {MONSTER_WOLF_ALTAR2, CreateCrywolfAltarPreset},
    {MONSTER_WOLF_ALTAR3, CreateCrywolfAltarPreset},
    {MONSTER_WOLF_ALTAR4, CreateCrywolfAltarPreset},
    {MONSTER_WOLF_ALTAR5, CreateCrywolfAltarPreset},
    {MONSTER_ELPHIS, CreateSeasonalHelperPreset},
    {MONSTER_FIREWORKS_GIRL, CreateSeasonalHelperPreset},
    {MONSTER_LUKE_THE_HELPER, CreateSeasonalHelperPreset},
    {MONSTER_LEO_THE_HELPER, CreateSeasonalHelperPreset},
    {MONSTER_HELPER_ELLEN, CreateSeasonalHelperPreset},
    {MONSTER_ORACLE_LAYLA, CreateSeasonalHelperPreset},
    {MONSTER_CHAOS_CARD_MASTER, CreateEventRewardNpcPreset},
    {MONSTER_PAMELA_THE_SUPPLIER, CreateEventRewardNpcPreset},
    {MONSTER_ANGELA_THE_SUPPLIER, CreateEventRewardNpcPreset},
    {MONSTER_GATEKEEPER, CreateEventRewardNpcPreset},
    {MONSTER_LUNAR_RABBIT, CreateSpringEventPreset},
    {MONSTER_CHERRY_BLOSSOM_SPIRIT, CreateSpringEventPreset},
    {MONSTER_CHERRY_BLOSSOM_TREE, CreateSpringEventPreset},
    {MONSTER_DAVID, CreateLuckyAndResetNpcPreset},
    {MONSTER_REINIT_HELPER, CreateLuckyAndResetNpcPreset},
    {MONSTER_TRANSFORMED_SNOWMAN, CreateTransformationPreset},
#ifdef PJH_ADD_PANDA_CHANGERING
    {MONSTER_TRANSFORMED_PANDA, CreateTransformationPreset},
#endif  //PJH_ADD_PANDA_CHANGERING
    {MONSTER_TRANSFORMED_SKELETON, CreateTransformationPreset},
    {MONSTER_LITTLE_SANTA_YELLOW, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_GREEN, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_RED, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_BLUE, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_WHITE, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_BLACK, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_ORANGE, CreateLittleSantaPreset},
    {MONSTER_LITTLE_SANTA_PINK, CreateLittleSantaPreset},
    {MONSTER_MOSS_THE_MERCHANT, CreateMerchantAndGoldenRabbitPreset},
    {MONSTER_GOLDEN_RABBIT, CreateMerchantAndGoldenRabbitPreset},
    {MONSTER_GOLDEN_DARK_KNIGHT, CreateGoldenCombatPreset},
    {MONSTER_GOLDEN_STONE_GOLEM, CreateGoldenCombatPreset},
    {MONSTER_GOLDEN_CRUST, CreateGoldenCombatPreset},
    {MONSTER_GOLDEN_SATYROS, CreateGoldenCombatPreset},
    {MONSTER_GOLDEN_TWIN_TAIL, CreateGoldenBossPreset},
    {MONSTER_GOLDEN_IRON_KNIGHT, CreateGoldenBossPreset},
    {MONSTER_GOLDEN_NAPIN, CreateGoldenBossPreset},
    {MONSTER_GOLDEN_GREAT_DRAGON, CreateGoldenBossPreset},
    {MONSTER_PRIESTESS_VEINA, CreateVeinaPreset},
};

constexpr auto BuildLegacyFactoryIndex()
{
    std::array<LegacyMonsterFactory, MAX_MONSTER> factoryByType{};
    for (const auto& route : kLegacyFactoryRoutes)
    {
        const auto type = static_cast<std::size_t>(route.monsterType);
        if (factoryByType.at(type) != nullptr || kLegacyModelIndex[type] != 0)
            throw "Duplicate monster appearance preset";
        factoryByType[type] = route.create;
    }
    return factoryByType;
}

constexpr auto kLegacyFactoryIndex = BuildLegacyFactoryIndex();

CHARACTER* CreateLegacyMonsterPreset(EMonsterType type, int tileX, int tileY, int key)
{
    const auto index = static_cast<std::size_t>(type);
    if (index < kLegacyFactoryIndex.size())
    {
        const auto factory = kLegacyFactoryIndex[index];
        if (factory != nullptr)
            return factory(type, tileX, tileY, key);
    }
    return CreateBullFallback(type, tileX, tileY, key);
}

}

CHARACTER* CreateMonster(EMonsterType type, int tileX, int tileY, int key)
{
    auto* monster = TryMapMonsterPreset(type, tileX, tileY, key);
    if (monster == nullptr)
        monster = TrySimpleLegacyMonsterPreset(type, tileX, tileY, key);
    if (monster == nullptr)
        monster = CreateLegacyMonsterPreset(type, tileX, tileY, key);

    Setting_Monster(monster, type, tileX, tileY);
    return monster;
}
