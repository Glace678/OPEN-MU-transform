// Advance idle or falling actors, finish cloth lifetime and capture weapon blur trails.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "I18N/All.h"
#include "Audio/DSPlaySound.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCore.h"
#include "UI/Chat/Chat.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>
#include <algorithm>


static int   g_iOldPositionX    = 0;
static int   g_iOldPositionY    = 0;
static float g_fStopTime        = 0.f;

namespace
{
template<typename Cloth>
void DestroyObjectClothArray(Cloth* cloth, int count)
{
    for (int index = 0; index < count; ++index)
        cloth[index].Destroy();
    delete[] cloth;
}

void DestroyObjectCloth(OBJECT* object)
{
    if (object == nullptr || object->m_pCloth == nullptr)
        return;

    auto* cloth = static_cast<CPhysicsCloth*>(object->m_pCloth);
    if (auto* meshCloth = dynamic_cast<CPhysicsClothMesh*>(cloth))
        DestroyObjectClothArray(meshCloth, object->m_byNumCloth);
    else
        DestroyObjectClothArray(cloth, object->m_byNumCloth);

    object->m_pCloth = nullptr;
    object->m_byNumCloth = 0;
}

void DestroyPartCloth(PART_t& part)
{
    const int capacity = static_cast<int>(std::size(part.m_pCloth));
    const int clothCount = std::min<int>(part.m_byNumCloth, capacity);
    for (int index = 0; index < clothCount; ++index)
    {
        auto* cloth = static_cast<CPhysicsCloth*>(part.m_pCloth[index]);
        if (cloth == nullptr)
            continue;
        cloth->Destroy();
        delete cloth;
        part.m_pCloth[index] = nullptr;
    }
    part.m_byNumCloth = 0;
}
}

void DeleteCloth(CHARACTER* character, OBJECT* object, PART_t* extraPart)
{
    DestroyObjectCloth(object);

    if (character != nullptr)
    {
        for (int partIndex = 0; partIndex < MAX_BODYPART; ++partIndex)
            DestroyPartCloth(character->BodyPart[partIndex]);
    }
    if (extraPart != nullptr)
        DestroyPartCloth(*extraPart);
}

void FallingCharacter(CHARACTER* c, OBJECT* o)
{
    float  Matrix[3][4];
    vec3_t Position, p;

    Vector(0.f, 0.f, 0.f, Position);
    Vector(0.f, o->Direction[1], 0.f, p);
    AngleMatrix(o->m_vDownAngle, Matrix);
    VectorRotate(p, Matrix, Position);

    // Frame-normalized integration so Blood/Chaos Castle death knockback, fall
    // and spin take the same wall-clock time at any refresh rate -- mirrors
    // FallingMonster() above (raw per-frame constants made corpses spin ~6x
    // faster and plummet through the floor at 144fps).
    const float frameScale = FPS_ANIMATION_FACTOR;
    o->Direction[1] += Core::Time::ScaleLinearStep(o->Direction[0], frameScale);
    o->Gravity += Core::Time::ScaleLinearStep(o->Velocity, frameScale);
    o->Velocity -= Core::Time::ScaleLinearStep(o->Direction[2], frameScale);
    o->Angle[0] -= Core::Time::ScaleLinearStep(5.0f, frameScale);

    o->Position[0] = o->m_vDeadPosition[0] + Position[0];
    o->Position[1] = o->m_vDeadPosition[1] + Position[1];
    o->Position[2] = o->m_vDeadPosition[2] + o->Gravity;
}

void PushingCharacter(CHARACTER* c, OBJECT* o)
{
    if (c->StormTime > 0)
    {
        o->Angle[2] += c->StormTime * 10 * FPS_ANIMATION_FACTOR;
        c->StormTime -= FPS_ANIMATION_FACTOR;
    }
    if (c->JumpTime > 0)
    {
        float Speed = 0.2f;
        if (o->Type == MODEL_CRUST)
        {
            Speed = 0.07f;
        }
        if (gMapManager.InChaosCastle() == true)
        {
            o->Position[0] += (((float)c->TargetX) * TERRAIN_SCALE - o->Position[0]) * Speed * FPS_ANIMATION_FACTOR;
            o->Position[1] += (((float)c->TargetY) * TERRAIN_SCALE - o->Position[1]) * Speed * FPS_ANIMATION_FACTOR;
            c->JumpTime += FPS_ANIMATION_FACTOR;
            if (c->JumpTime > 15)
            {
                SetPlayerStop(c);

                o->Position[0] = c->TargetX * TERRAIN_SCALE;
                o->Position[1] = c->TargetY * TERRAIN_SCALE;

                c->PositionX = c->TargetX;
                c->PositionY = c->TargetY;

                c->JumpTime = 0;
            }
        }
        else
        {
            o->Position[0] +=
                (((float)c->TargetX + 0.5f) * TERRAIN_SCALE - o->Position[0]) * Speed * FPS_ANIMATION_FACTOR;
            o->Position[1] +=
                (((float)c->TargetY + 0.5f) * TERRAIN_SCALE - o->Position[1]) * Speed * FPS_ANIMATION_FACTOR;
            if (o->Type != MODEL_BALL)
                o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
            c->JumpTime += FPS_ANIMATION_FACTOR;
            if (c->JumpTime > 15)
            {
                c->PositionX   = c->TargetX;
                c->PositionY   = c->TargetY;
                o->Position[0] = ((float)c->TargetX + 0.5f) * TERRAIN_SCALE;
                o->Position[1] = ((float)c->TargetY + 0.5f) * TERRAIN_SCALE;
                if (o->Type != MODEL_BALL)
                    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);

                if (o->Type == MODEL_CRUST)
                    SetPlayerStop(c);

                c->JumpTime = 0;
            }
        }
    }
    if (o->Type == MODEL_BALL)
    {
        const float frameScale = FPS_ANIMATION_FACTOR;
        o->Position[2] += Core::Time::ScaleLinearStep(o->Gravity, frameScale);
        o->Gravity -= Core::Time::ScaleLinearStep(6.0f, frameScale);
        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 30.f;
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.4f;
        }
        VectorAddScaled(o->Angle, o->Direction, o->Angle, frameScale);
        VectorScale(o->Direction, Core::Time::ScaleRetention(0.8f, frameScale), o->Direction);
    }
}

void DeadCharacterBuff(OBJECT* o)
{
    g_CharacterUnRegisterBuff(o, eDeBuff_Stun);
    g_CharacterUnRegisterBuff(o, eBuff_Cloaking);
    g_CharacterUnRegisterBuff(o, eDeBuff_Harden);
    g_CharacterUnRegisterBuff(o, eDeBuff_Sleep);
}

namespace
{
void FadeCharacterCorpse(CHARACTER* c, OBJECT* o)
{
    if (o->Type == MODEL_BALI && gMapManager.WorldActive == WD_7ATLANSE)
    {
        c->Rot += 0.05f * FPS_ANIMATION_FACTOR;
    }
    else if (o->Type == MODEL_ILLUSION_OF_KUNDUN)
    {
        if (o->LifeTime >= 100)
            c->Rot += 0.01f * FPS_ANIMATION_FACTOR;
        else
            c->Rot += 0.02f * FPS_ANIMATION_FACTOR;
    }
    else
        c->Rot += 0.02f * FPS_ANIMATION_FACTOR;
    float RotTime = 1.f;
    if (c->Rot >= RotTime)
    {
        if (o->Type != MODEL_DREADFEAR)
        {
            o->Alpha = 1.f - (c->Rot - RotTime);
        }

        if (o->Alpha >= 0.01f)
            // Corpse sink during the death fade; scale by the frame factor so it
            // sinks the designed ~20 units over the 2s fade at any refresh rate
            // (unscaled it sank ~5x deeper at 144fps, through the floor).
            o->Position[2] -= 0.4f * FPS_ANIMATION_FACTOR;
        else if (c != Hero)
        {
            DeactivateCharacterSlot(c);
            c->m_byDieType    = 0;
            o->m_bActionStart = false;
            o->m_bySkillCount = 0;

            BoneManager::UnregisterBone(c);
        }
        DeleteCloth(c, o);
    }
}

void AnimateChaosCastleCorpse(CHARACTER* c, OBJECT* o)
{
    int startDeadTime = 25;
    if (o->m_bActionStart)
    {
        FallingCharacter(c, o);
        startDeadTime = 15;
    }
    if (c->Dead <= startDeadTime && c->Dead >= startDeadTime - 10 && (((int)c->Dead) % 2))
    {
        vec3_t Position;

        VectorCopy(o->Position, Position);

        Position[0] += rand() % 160 - 80.f;
        Position[1] += rand() % 160 - 80.f;
        Position[2] += rand() % 160 - 80.f + 50.f;
        CreateBomb(Position, true);
    }
}

void AnimateCorpseSkillKnockback(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (c->m_byDieType)
    {
        case AT_SKILL_NOVA:
        case AT_SKILL_COMBO:
            if (c->Dead < 15)
            {
                o->Direction[1] -= o->Velocity;
                o->Velocity += 1.f * FPS_ANIMATION_FACTOR;

                if (o->Direction[1] < 0)
                {
                    o->Direction[1] = 0.f;
                }

                MoveParticle(o, o->HeadAngle);
            }

            if (c->Dead <= 30 && c->m_byDieType == AT_SKILL_NOVA && rand_fps_check(1))
            {
                vec3_t Light, p, Position;
                Vector(0.3f, 0.3f, 1.f, Light);
                Vector(0.f, 0.f, 0.f, p);
                for (int i = 0; i < 10; i++)
                {
                    b->TransformPosition(o->BoneTransform[rand() % 32], p, Position, true);
                    CreateParticle(BITMAP_LIGHT, Position, o->Angle, Light, 5, 0.5f + (rand() % 100) / 50.f);
                }
            }
            break;
    }
}

void RenderUnderwaterDeathBubbles(OBJECT* o)
{
    if (SceneFlag == MAIN_SCENE &&
        (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) && rand_fps_check(1))
    {
        for (int i = 0; i < 4; i++)
        {
            vec3_t Position;
            Vector((float)(rand() % 128 - 64), (float)(rand() % 128 - 64), (float)(rand() % 256), Position);
            VectorAdd(Position, o->Position, Position);
            CreateParticle(BITMAP_BUBBLE, Position, o->Angle, o->Light);
        }
    }
}

}

void DeadCharacter(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (c->Dead <= 0)
        return;

    DeadCharacterBuff(o);
    FadeCharacterCorpse(c, o);

    if (gMapManager.InBloodCastle() && o->m_bActionStart)
        FallingCharacter(c, o);
    else if (gMapManager.InChaosCastle())
        AnimateChaosCastleCorpse(c, o);
    else
        AnimateCorpseSkillKnockback(c, o, b);

    RenderUnderwaterDeathBubbles(o);
}

void CalcStopTime(void)
{
    if (gMapManager.InChaosCastle() == false)
        return;

    if ((Hero->PositionX) != g_iOldPositionX || (Hero->PositionY) != g_iOldPositionY)
    {
        g_iOldPositionX = (Hero->PositionX);
        g_iOldPositionY = (Hero->PositionY);

        g_fStopTime = WorldTime;
        return;
    }

    float fStopTime = ((WorldTime - g_fStopTime) / CLOCKS_PER_SEC);
    if (fStopTime >= 10)
    {
        int index = TERRAIN_INDEX_REPEAT(g_iOldPositionX, g_iOldPositionY);

        if ((TerrainWall[index] & TW_NOGROUND) == TW_NOGROUND)
        {
            SocketClient->ToGameServer()->SendChaosCastlePositionSet(g_iOldPositionX, g_iOldPositionY);
        }
        g_fStopTime = WorldTime;
    }
}

void HeroAttributeCalc(CHARACTER* c)
{
    if (c != Hero)
        return;

    if (CharacterAttribute->AbilityTime[0] > 0)
    {
        CharacterAttribute->AbilityTime[0] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[0] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_FAST_ATTACK_SPEED);
    }
    if (CharacterAttribute->AbilityTime[1] > 0)
    {
        CharacterAttribute->AbilityTime[1] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[1] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_PLUS_DAMAGE);
        CharacterMachine->CalculateDamage();
        CharacterMachine->CalculateMagicDamage();
        CharacterMachine->CalculateCurseDamage();
    }
    if (CharacterAttribute->AbilityTime[2] > 0)
    {
        CharacterAttribute->AbilityTime[2] -= FPS_ANIMATION_FACTOR;
    }
    if (CharacterAttribute->AbilityTime[2] <= 0)
    {
        CharacterAttribute->Ability &= (~ABILITY_FAST_ATTACK_SPEED2);
    }
}

void OnlyNpcChatProcess(CHARACTER* c, OBJECT* o)
{
    if (o->Kind == KIND_NPC && rand_fps_check(2))
    {
        switch (o->Type)
        {
            case MODEL_MERCHANT_GIRL:
                if (gMapManager.InBattleCastle() == false)
                {
                    UI::Chat::CreateChat(c->ID, I18N::Game::FeelTheUnusualForcesAroundTheFortressOfCrywolf, c);
                }
                break;
            case MODEL_ELF_WIZARD:
                UI::Chat::CreateChat(c->ID, I18N::Game::ThePowerOfTheWolfStatue, c);
                break;
            case MODEL_MASTER:
                UI::Chat::CreateChat(c->ID, I18N::Game::CrywolfIsAskingForYourHelpOnlyYouCanSaveThisContinent, c);
                break;
            case MODEL_PLAYER:
                if (c->MonsterIndex == MONSTER_ELF_SOLDIER)
                    UI::Chat::CreateChat(c->ID, I18N::Game::ILlBeYourStrengthForTheJourneyToBecomeAWarrior, c);
                break;
        }
    }
}

void PlayerNpcStopAnimationSetting(CHARACTER* c, OBJECT* o)
{
    int action = rand() % 100;

    if (o->CurrentAction != PLAYER_STOP_MALE)
    {
        SetAction(&c->Object, PLAYER_STOP_MALE);
    }
    else
    {
        if (action < 80)
        {
            SetAction(&c->Object, PLAYER_STOP_MALE);
        }
        else if (action < 85)
        {
            SetAction(&c->Object, PLAYER_CLAP1);
        }
        else if (action < 90)
        {
            SetAction(&c->Object, PLAYER_CHEER1);
        }
        else if (action < 95)
        {
            SetAction(&c->Object, PLAYER_SEE1);
        }
        else if (action < 100)
        {
            SetAction(&c->Object, PLAYER_UNKNOWN1);
        }

        int TextIndex = 0;
        if (gMapManager.WorldActive == WD_2DEVIAS)
        {
            int iTextIndices[]  = {904, 905};
            int iNumTextIndices = 2;

            static int s_iTextIndex = iTextIndices[0];
            if (o->CurrentAction != o->PriorAction)
                s_iTextIndex = iTextIndices[rand() % iNumTextIndices];
            TextIndex = s_iTextIndex;
        }
        else if (gMapManager.WorldActive == WD_0LORENCIA)
        {
            int        iTextIndices[]  = {823};
            int        iNumTextIndices = 1;
            static int s_iTextIndex    = iTextIndices[0];
            if (o->CurrentAction != o->PriorAction)
                s_iTextIndex = iTextIndices[rand() % iNumTextIndices];
            TextIndex = s_iTextIndex;
        }

        wchar_t szText[512];
        mu_swprintf_s(szText, std::size(szText), L"%ls", I18N::Game::Lookup(TextIndex));
        UI::Chat::CreateChat(c->ID, szText, c);
    }
}

void PlayerStopAnimationSetting(CHARACTER* c, OBJECT* o)
{
    if (o->CurrentAction == PLAYER_DIE1 || o->CurrentAction == PLAYER_DIE2)
    {
        if (!c->Blood)
        {
            c->Blood = true;
            CreateBlood(o);
        }
        return;
    }

    if (o->CurrentAction < PLAYER_WALK_MALE ||
        (o->CurrentAction >= PLAYER_PROVOCATION && o->CurrentAction <= PLAYER_CHEERS) ||
        (o->CurrentAction >= PLAYER_IDLE1_DARKHORSE && o->CurrentAction <= PLAYER_IDLE2_DARKHORSE) ||
        ((o->CurrentAction >= PLAYER_SKILL_THRUST && o->CurrentAction <= PLAYER_RAGE_FENRIR_ATTACK_RIGHT) &&
         !(o->CurrentAction >= PLAYER_RAGE_FENRIR_RUN && o->CurrentAction <= PLAYER_RAGE_FENRIR_RUN_ONE_LEFT) &&
         !(o->CurrentAction >= PLAYER_RAGE_UNI_RUN && o->CurrentAction <= PLAYER_RAGE_UNI_STOP_ONE_RIGHT)) ||
        o->CurrentAction == PLAYER_STOP_RAGEFIGHTER ||
        (o->CurrentAction >= PLAYER_ATTACK_FIST && o->CurrentAction <= PLAYER_SHOCK &&
         o->CurrentAction != PLAYER_WALK_TWO_HAND_SWORD_TWO && o->CurrentAction != PLAYER_RUN_TWO_HAND_SWORD_TWO &&
         o->CurrentAction != PLAYER_FLY_RIDE && o->CurrentAction != PLAYER_FLY_RIDE_WEAPON &&
         o->CurrentAction != PLAYER_SKILL_HELL_BEGIN && o->CurrentAction != PLAYER_DARKLORD_WALK &&
         o->CurrentAction != PLAYER_RUN_RIDE_HORSE &&
         (o->CurrentAction < PLAYER_FENRIR_RUN || o->CurrentAction > PLAYER_FENRIR_RUN_ONE_LEFT_ELF) &&
         o->CurrentAction != PLAYER_RECOVER_SKILL))

        SetPlayerStop(c);

    if (o->CurrentAction == PLAYER_SKILL_HELL_BEGIN)
    {
        o->AnimationFrame = 0;
    }
}

namespace
{
void SelectIdleMonsterAction(CHARACTER* character, OBJECT* object)
{
    if (object->CurrentAction == MONSTER01_DIE)
    {
        if (!character->Blood)
        {
            character->Blood = true;
            CreateBlood(object);
        }
        return;
    }

    switch (object->CurrentAction)
    {
        case MONSTER01_STOP2:
        case MONSTER01_SHOCK:
        case MONSTER01_ATTACK1:
        case MONSTER01_ATTACK2:
        case MONSTER01_ATTACK3:
        case MONSTER01_ATTACK4:
        case MONSTER01_ATTACK5:
            SetAction(object, MONSTER01_STOP1);
            break;
    }

    if (object->CurrentAction != MONSTER01_APEAR)
        return;
    if (object->Type != MODEL_MAYA_HAND_LEFT && object->Type != MODEL_MAYA_HAND_RIGHT &&
        object->Type != MODEL_SELUPAN)
        return;

    // Selupan's appearance clip explicitly changes CurrentAction before SetAction.
    if (object->Type == MODEL_SELUPAN)
        object->CurrentAction = MONSTER01_STOP1;
    SetAction(object, MONSTER01_STOP1);
}

enum class IdleAlternateBlock
{
    Never,
    DuringFirstAlternate,
    DuringFirstOrSecondAlternate,
    DuringAnyAlternate
};

struct NpcIdleRule
{
    int modelType;
    int rollRange;
    int idleThreshold;
    int idleAction;
    int firstAlternate;
    int numberOfAlternates;
    IdleAlternateBlock blockAlternate = IdleAlternateBlock::Never;
};

// A blocked alternate still consumes the primary roll, matching the source animation cadence.
constexpr NpcIdleRule kNpcIdleRules[] = {
    {MODEL_SMITH,                       16, 12, 0, 1, 2},
    {MODEL_SCIENTIST,                   16, 12, 0, 1, 2},
    {MODEL_ELBELAND_SILVIA,              5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_ELBELAND_RHEA,                5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_NPC_DEVIN,                    5,  4, 0, 1, 1},
    {MODEL_SEED_MASTER,                  3,  2, 0, 1, 3, IdleAlternateBlock::DuringAnyAlternate},
    {MODEL_SEED_INVESTIGATOR,            3,  2, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODEL_LITTLESANTA,                  5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 1,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 2,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 3,              5,  2, 0, 2, 3},
    {MODEL_LITTLESANTA + 4,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 5,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 6,              5,  2, 1, 2, 3},
    {MODEL_LITTLESANTA + 7,              5,  2, 1, 2, 3},
    {MODEL_XMAS2008_SANTA_NPC,            3,  2, 0, 1, 2, IdleAlternateBlock::DuringFirstOrSecondAlternate},
    {MODEL_GAMBLE_NPC_MOSS,              5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
    {MODAL_GENS_NPC_DUPRIAN,             5,  4, 0, 1, 2},
    {MODAL_GENS_NPC_BARNERT,             5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_RAUL,       5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_JULIA,      5,  4, 0, 1, 2},
    {MODEL_UNITEDMARKETPLACE_CHRISTIN,   5,  3, 0, 1, 2},
    {MODEL_KARUTAN_NPC_REINA,            5,  3, 0, 1, 2},
    {MODEL_KARUTAN_NPC_VOLVO,            5,  4, 0, 1, 1},
    {MODEL_LUCKYITEM_NPC,                5,  4, 0, 1, 1, IdleAlternateBlock::DuringFirstAlternate},
};

constexpr auto BuildNpcIdleIndex()
{
    std::array<std::uint8_t, MAX_MODELS> index{};
    for (std::uint8_t slot = 0; slot < std::size(kNpcIdleRules); ++slot)
        index[kNpcIdleRules[slot].modelType] = slot + 1;
    return index;
}
constexpr auto kNpcIdleIndex = BuildNpcIdleIndex();

bool IsNpcAlternateBlocked(int currentAction, IdleAlternateBlock block)
{
    switch (block)
    {
        case IdleAlternateBlock::Never:
            return false;
        case IdleAlternateBlock::DuringFirstAlternate:
            return currentAction == 1;
        case IdleAlternateBlock::DuringFirstOrSecondAlternate:
            return currentAction == 1 || currentAction == 2;
        case IdleAlternateBlock::DuringAnyAlternate:
            return currentAction != 0;
    }
    return false;
}

void SelectIdleNpcAction(OBJECT* object)
{
    const int type = object->Type;
    if (type >= MODEL_FACE && type <= MODEL_FACE + 6)
        return;

    if (type == MODEL_WEDDING_NPC)
    {
        const bool showAlternate = (rand() % 16 < 4) && object->SubType == 0;
        const int action = showAlternate ? 1 : 0;
        SetAction(object, action);
        object->SubType = action;
        return;
    }

    if (type == MODEL_XMAS2008_SNOWMAN_NPC)
    {
        SetAction(object, 0);
        return;
    }

    const int index = type >= 0 && type < MAX_MODELS ? kNpcIdleIndex[type] : 0;
    if (index == 0)
    {
        SetAction(object, rand() % 2);
        return;
    }

    const auto& rule = kNpcIdleRules[index - 1];
    if (rand() % rule.rollRange < rule.idleThreshold ||
        IsNpcAlternateBlocked(object->CurrentAction, rule.blockAlternate))
    {
        SetAction(object, rule.idleAction);
        return;
    }

    int action = rule.firstAlternate;
    if (rule.numberOfAlternates > 1)
        action += rand() % rule.numberOfAlternates;
    SetAction(object, action);
}
}

void EtcStopAnimationSetting(CHARACTER* character, OBJECT* object)
{
    constexpr int kDungeonIronStickTrapModel = 40;

    if (object->Type == MODEL_WARCRAFT)
        object->CurrentAction = 1;
    else if (battleCastle::StopBattleCastleMonster(character, object))
        CharacterAnimation(character, object);
    else if (gMapManager.WorldActive == WD_1DUNGEON && object->Type == kDungeonIronStickTrapModel)
        SetAction(&character->Object, 0);
    else if (object->Type >= MODEL_MONSTER01 && object->Type < MODEL_MONSTER_END)
        SelectIdleMonsterAction(character, object);
    else
        SelectIdleNpcAction(object);
}

void AnimationCharacter(CHARACTER* c, OBJECT* o, BMD* b)
{
    bool bEventNpc = false;
    if (o->Kind == KIND_NPC && (gMapManager.WorldActive == WD_0LORENCIA || gMapManager.WorldActive == WD_2DEVIAS) &&
        o->Type == MODEL_PLAYER && (o->SubType >= MODEL_SKELETON1 && o->SubType <= MODEL_SKELETON3))
    {
        if (gMapManager.WorldActive == WD_0LORENCIA)
        {
            Vector(0.f, 0.f, 90.f, o->Angle);
        }
        else
        {
            Vector(0.f, 0.f, 0.f, o->Angle);
        }

        bEventNpc = true;
    }

    OnlyNpcChatProcess(c, o);

    bool Play = CharacterAnimation(c, o);

    if (!Play)
    {
        c->LongRangeAttack = -1;
        c->Foot[0]         = false;
        c->Foot[1]         = false;
        if (o->Type == MODEL_PLAYER)
        {
            if (bEventNpc)
            {
                PlayerNpcStopAnimationSetting(c, o);
            }
            else
            {
                PlayerStopAnimationSetting(c, o);
            }
        }
        else
        {
            EtcStopAnimationSetting(c, o);
        }
        if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
            PlayMonsterSound(o);

        if (o->Type == MODEL_WARCRAFT)
        {
            o->AnimationFrame = 8.f;
        }
    }

    switch (o->Type)
    {
        case MODEL_DEVIAS_TRADER:
            if (b->CurrentAnimationFrame == b->Actions[o->CurrentAction].NumAnimationKeys - 1)
            {
                if (rand_fps_check(32))
                    SetAction(o, 1);
                else
                    SetAction(o, 0);
            }
            break;
        case MODEL_RABBIT:
            if (o->CurrentAction <= 1 && b->CurrentAnimationFrame == b->Actions[o->CurrentAction].NumAnimationKeys - 1)
            {
                if (rand_fps_check(10))
                    SetAction(o, 1);
                else
                    SetAction(o, 0);
            }
            break;
    }
}

namespace
{
struct WeaponBlurStyle
{
    int firstHand;
    int secondHand;
    int modelType;
    int itemLevel;
    int shape = 0;
    int mapping = 0;
};

bool ApplySkillWeaponBlur(const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Type = style.modelType;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (o->CurrentAction == PLAYER_ATTACK_ONE_FLASH || o->CurrentAction == PLAYER_ATTACK_RUSH)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD1 || o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD2 ||
             o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD3 || o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD4)
    {
        // SWORD1 is Falling Slash: it was missing here, so a sword-wielder's Falling Slash
        // got no trail while Lunge/Uppercut/Cyclone (SWORD2/3/4) and Slash (SWORD5, below) did.
        BlurType = 1;
        if (Type == MODEL_LIGHTING_SWORD || Type == MODEL_DARK_REIGN_BLADE || Type == MODEL_RUNE_BLADE)
            BlurMapping = 1;
        else
            BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_STRIKE)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_UNI ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_DINO ||
             o->CurrentAction == PLAYER_SKILL_LIGHTNING_ORB_FENRIR)
    {
        BlurType    = 1;
        BlurMapping = 1;
    }
    else if (o->CurrentAction == PLAYER_SKILL_BLOW_OF_DESTRUCTION && o->AnimationFrame >= 2.f &&
             o->AnimationFrame <= 8.f)
    {
        BlurType    = 1;
        BlurMapping = 2;
    }
    else if (o->CurrentAction == PLAYER_ATTACK_SKILL_SWORD5)
    {
        BlurType = 1;
        if (Type == MODEL_CRYSTAL_SWORD)
            BlurMapping = 1;
        else
            BlurMapping = 2;
    }
    else
        return false;
    return true;
}

void ApplyOrdinaryWeaponBlur(const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Type = style.modelType;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (Type >= MODEL_SWORD && Type < MODEL_SWORD + MAX_ITEM_INDEX)
    {
        if ((o->CurrentAction >= PLAYER_ATTACK_SWORD_RIGHT1 &&
             o->CurrentAction <= PLAYER_ATTACK_TWO_HAND_SWORD3) ||
            o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO)
        {
            BlurType = 1;
            if (Type == MODEL_DARK_BREAKER)
            {
                BlurMapping = 6;
            }
            else if (o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD3 ||
                     o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO)
            {
                if (Type == MODEL_SWORD_DANCER)
                    BlurMapping = 2;
                else
                    BlurMapping = 1;
            }
        }
    }
    else if (Type == MODEL_TOMAHAWK || Type >= MODEL_BATTLE_AXE && Type < MODEL_MACE + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 && o->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5)
        {
            BlurType    = 1;
            BlurMapping = 2;
        }
    }
    else if (Type >= MODEL_SPEAR && Type < MODEL_SPEAR + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= PLAYER_ATTACK_SPEAR1 && o->CurrentAction <= PLAYER_ATTACK_SCYTHE3)
        {
            BlurType = 3;
            if (Type == MODEL_DRAGON_SPEAR)
            {
                BlurType    = 1;
                BlurMapping = 0;
            }
            else if (o->CurrentAction == PLAYER_ATTACK_SCYTHE3)
                BlurMapping = 1;
        }
    }
}

void ApplyMonsterWeaponBlur(const CHARACTER* c, const OBJECT* o, WeaponBlurStyle& style)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& Type = style.modelType;
    auto& Level = style.itemLevel;
    auto& BlurType = style.shape;
    auto& BlurMapping = style.mapping;
    if (c->MonsterIndex == MONSTER_MEGA_CRUST || c->MonsterIndex == MONSTER_ALPHA_CRUST ||
        c->MonsterIndex == MONSTER_OMEGA_WING)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            BlurType    = 1;
            BlurMapping = 6;
        }
    }
    else if (o->Type == MODEL_AEGIS)
    {
        if (o->CurrentAction == MONSTER01_ATTACK1)
        {
            BlurType    = 5;
            BlurMapping = 2;
            Hand        = 0;
            Hand2       = 1;
        }
    }
    else if (o->Type == MODEL_DEATH_CENTURION)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            BlurType    = 4;
            BlurMapping = 0;
            Level       = 99;
        }
    }
    else if (o->Type == MODEL_SHRIKER)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
        {
            if (o->SubType == 9)
            {
                BlurType    = 1;
                BlurMapping = 2;
            }
            else
            {
                BlurType    = 1;
                BlurMapping = 0;
                Level       = 99;
                Type        = 0;
            }
        }
    }
    else if (Type >= MODEL_SWORD && Type < MODEL_SWORD + MAX_ITEM_INDEX)
    {
        if (o->CurrentAction >= MONSTER01_ATTACK1 && o->CurrentAction <= MONSTER01_ATTACK2)
            BlurType = 1;
    }
}

void GetWeaponBlurEndpoints(int BlurType, vec3_t Pos1, vec3_t Pos2)
{
    switch (BlurType)
    {
        case 1:
            Vector(0.f, -20.f, 0.f, Pos1);
            break;
        case 2:
            Vector(0.f, -80.f, 0.f, Pos1);
            break;
        case 3:
            Vector(0.f, -100.f, 0.f, Pos1);
            break;
    }
    Vector(0.f, -120.f, 0.f, Pos2);

    if (BlurType == 4)
    {
        Vector(0.f, 0.f, 0.f, Pos1);
        Vector(0.f, -200.f, 0.f, Pos2);
    }
    else if (BlurType == 5)
    {
        Vector(0.f, 0.f, 0.f, Pos1);
        Vector(0.f, -20.f, 0.f, Pos2);
    }
}

void GetWeaponBlurColor(const WeaponBlurStyle& style, vec3_t Light)
{
    auto& Type = style.modelType;
    auto& Level = style.itemLevel;
    auto& BlurMapping = style.mapping;
    if (Type == MODEL_DOUBLE_BLADE || Type == MODEL_CHAOS_DRAGON_AXE || Type == MODEL_BILL_OF_BALROG)
    {
        Vector(1.f, 0.2f, 0.2f, Light);
    }
    else if (Level == 99)
    {
        Vector(0.3f, 0.2f, 1.f, Light);
    }
    else if (BlurMapping == 0)
    {
        if (Level >= 7)
        {
            Vector(1.f, 0.6f, 0.2f, Light);
        }
        else if (Level >= 5)
        {
            Vector(0.2f, 0.4f, 1.f, Light);
        }
        else if (Level >= 3)
        {
            Vector(1.f, 0.2f, 0.2f, Light);
        }
        else
        {
            Vector(0.8f, 0.8f, 0.8f, Light);
        }
    }
    else
    {
        Vector(1.f, 1.f, 1.f, Light);
    }
}

void RenderInterpolatedWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b, const WeaponBlurStyle& style,
                                  vec3_t Pos1, vec3_t Pos2, vec3_t Light)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& BlurMapping = style.mapping;
    vec3_t p, p2;
    constexpr float inter = 10.f;
    // The trail spans backward over one animation slice and lays its points along it.
    // Scaling that slice by FPS_ANIMATION_FACTOR (REFERENCE_FPS / FPS) collapses it at
    // high frame rates - the points pile onto a single weapon position and the streak
    // disappears. Span a fixed PlaySpeed slice so the trail renders the same at any FPS.
    const float playSpeed           = b->Actions[b->CurrentAction].PlaySpeed;
    float       animationFrame      = o->AnimationFrame - playSpeed;
    const float priorAnimationFrame = o->PriorAnimationFrame;
    const float animationSpeed      = playSpeed / inter;
    for (int i = 0; i < (int)(inter); ++i)
    {
        b->Animation(BoneTransform, animationFrame, priorAnimationFrame, o->PriorAction, o->Angle,
                     o->HeadAngle);

        b->TransformPosition(BoneTransform[c->Weapon[Hand].LinkBone], Pos1, p, false);
        b->TransformPosition(BoneTransform[c->Weapon[Hand2].LinkBone], Pos2, p2, false);

        if (o->Type == MODEL_AEGIS && i % 2)
        {
            // Ambient per-frame flame emitter during a swing: fps-gate it so
            // the fire-trail density stays constant over real time (raw
            // CreateParticle here piled up ~2.4x/6x more flames at 60/144fps).
            CreateParticleFpsChecked(BITMAP_FIRE + 3, p2, o->Angle, Light, 12);
        }

        if (c->Weapon[0].Type != -1 || c->Weapon[1].Type != -1)
            CreateBlur(c, p, p2, Light, BlurMapping, true);

        animationFrame += animationSpeed;
    }
}

void RenderWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b, const WeaponBlurStyle& style)
{
    auto& Hand = style.firstHand;
    auto& Hand2 = style.secondHand;
    auto& Type = style.modelType;
    auto& BlurMapping = style.mapping;
    vec3_t Pos1, Pos2, Light;
    vec3_t p, p2;
    GetWeaponBlurEndpoints(style.shape, Pos1, Pos2);
    GetWeaponBlurColor(style, Light);

    if ((o->Type != MODEL_PLAYER || Type == MODEL_KATACHE || Type == MODEL_GLADIUS ||
         Type == MODEL_SWORD_OF_SALAMANDER || Type == MODEL_LEGENDARY_SWORD || Type == MODEL_SERPENT_SPEAR) &&
        o->Type != MODEL_AEGIS && o->Type != MODEL_DEATH_CENTURION && o->Type != MODEL_SHRIKER)
    {
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Pos1, p, true);
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand2].LinkBone], Pos2, p2, true);
        CreateBlur(c, p, p2, Light, BlurMapping);
    }
    else if (g_CMonkSystem.IsSwordformGloves(Type))
    {
        g_CMonkSystem.MoveBlurEffect(c, o, b);
    }
    else
    {
        RenderInterpolatedWeaponBlur(c, o, b, style, Pos1, Pos2, Light);
    }
}

void RenderMapSpecificWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    M31HuntingGround::MoveHuntingGroundBlurEffect(c, o, b);
    M34CryingWolf2nd::MoveCryingWolf2ndBlurEffect(c, o, b);
    M34CryWolf1st::MoveCryWolf1stBlurEffect(c, o, b);
    M33Aida::MoveAidaBlurEffect(c, o, b);
    M37Kanturu1st::MoveKanturu1stBlurEffect(c, o, b);
    M38Kanturu2nd::Move_Kanturu2nd_BlurEffect(c, o, b);
    M39Kanturu3rd::MoveKanturu3rdBlurEffect(c, o, b);
    SEASON3A::CGM3rdChangeUp::Instance().MoveBalgasBarrackBlurEffect(c, o, b);
    g_CursedTemple->MoveBlurEffect(c, o, b);
    SEASON3B::GMNewTown::MoveBlurEffect(c, o, b);
    SEASON3C::GMSwampOfQuiet::MoveBlurEffect(c, o, b);

    TheMapProcess().MoveBlurEffect(c, o, b);
}

}

void CreateWeaponBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (!(object->AnimationFrame >= 3.f || object->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO))
    {
        VectorCopy(object->Position, object->StartPosition);
        return;
    }

    const bool isPlayer = object->Type == MODEL_PLAYER;
    const bool usesLeftHand = isPlayer && (object->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 ||
                                           object->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2);
    const int hand = usesLeftHand ? 1 : 0;
    const auto& weapon = character->Weapon[hand];
    WeaponBlurStyle style{hand, hand, weapon.Type, weapon.Level};
    if (isPlayer)
    {
        if (!ApplySkillWeaponBlur(object, style))
            ApplyOrdinaryWeaponBlur(object, style);
    }
    else
    {
        ApplyMonsterWeaponBlur(character, object, style);
    }

    if (style.shape > 0)
        RenderWeaponBlur(character, object, model, style);
    RenderMapSpecificWeaponBlur(character, object, model);
}
