// 职责：攻击、动作及战斗反馈。
// 契约：只在主线程消费已校验的消息，保持既有处理顺序。
#include "stdafx.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CastleSiegePackets.h"
#include "Network/Server/GuildPackets.h"
#include "Network/Server/PacketText.h"
#include "UI/Chat/Chat.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "UI/Chat/Whisper.h"
#include "Core/Input/ImeInput.h"
#include "Core/Input/GamepadService.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/HUD/ServerNoticeLocalization.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Network/Reconnect/ReconnectManager.h"
#include "Network/Login/LocalAutoLogin.h"
#include "Network/Login/LocalLoginCredentials.h"
#include "Network/Server/PacketBoundsGuards.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"

#include "GameLogic/Events/MatchEvent.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Network/Server/CSMapServer.h"
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"
#include "Core/Platform/PlatformDetect.h"
#include "Network/Server/SoloCashShopPackets.h"
#include "Network/Server/MerchantPricePackets.h"
#include "Network/Server/TravelQuoteCache.h"
#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/ChronicleReader.h"
#include "Network/Server/SoloItemSheet.h"
#include "Network/Server/ItemWireLayout.h"
#include "Network/Server/PacketDispatchPolicy.h"
#include "Data/GameConfig/GameConfig.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Commands/ChatCommandCatalog.h"
#include "UI/Legacy/UIMng.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Character/CSParts.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Items/MixMgr.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIGuardsMan.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include "Character/CharacterManager.h"

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
#include "GameShop/InGameShopSystem.h"
#include "GameShop/MsgBoxIGSCommon.h"
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#include "World/MapInfra/w_MapHeaders.h"

#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Combat/DuelMgr.h"

#include "GameLogic/Social/GambleSystem.h"
#include "GameLogic/Quests/QuestMng.h"
#include "Scenes/SceneCommon.h"
#ifdef PBG_ADD_SECRETBUFF
#include "FatigueTimeSystem.h"
#endif  //PBG_ADD_SECRETBUFF
#include <codecvt>
#include <cwchar>
#include <limits>

#include "ServerListManager.h"
#include "GameLogic/Social/MonkSystem.h"

#include "Dotnet/Connection.h"

#include "MUHelper/MuHelper.h"
#include "PacketDomainHandlers.h"

int AttackPlayer = 0;

void ReceiveDamage(const BYTE* ReceiveBuffer)
{
    auto Data   = (LPPRECEIVE_DAMAGE)ReceiveBuffer;
    int  Damage = ((int)(Data->DamageH) << 8) + Data->DamageL;
    if (CharacterAttribute->Life >= Damage)
        CharacterAttribute->Life -= Damage;
    else
        CharacterAttribute->Life = 0;

    int ShieldDamage = ((int)(Data->ShieldDamageH) << 8) + Data->ShieldDamageL;
    if (CharacterAttribute->Shield >= ShieldDamage)
        CharacterAttribute->Shield -= ShieldDamage;
    else
        CharacterAttribute->Shield = 0;

    if (Damage > 0 || ShieldDamage > 0)
        PublishHaptic(Core::Haptics::HapticEvent::Injured);
}

struct AttackHit
{
    int key;
    int damage;
    int shieldDamage;
    int damageType;
    bool success;
    bool hasDamage;
    bool repeatedly;
    bool endRepeatedly;
    bool doubleHit;
    bool comboHit;
};

static void ApplyReceivedHeroDamage(int damage, int shieldDamage)
{
    if (damage >= CharacterAttribute->Life)
        CharacterAttribute->Life = 0;
    else
        CharacterAttribute->Life -= damage;

    if (shieldDamage >= CharacterAttribute->Shield)
        CharacterAttribute->Shield = 0;
    else
        CharacterAttribute->Shield -= shieldDamage;
}

static void PlayReceivedMagicDefenseEffect(OBJECT* victim)
{
    if (!g_isCharacterBuff(victim, eBuff_WizDefense) || victim->Type != MODEL_PLAYER ||
        AttackPlayer < 0 || AttackPlayer >= MAX_CHARACTERS_CLIENT)
        return;

    const OBJECT& attacker = CharactersClient[AttackPlayer].Object;
    const float angle = CreateAngle2D(attacker.Position, victim->Position);
    if (fabs(angle - attacker.Angle[2]) < 10.f)
    {
        vec3_t effectAngle = {0.0f, 0.0f, angle + 180.f};
        CreateEffect(MODEL_MAGIC_CAPSULE2, victim->Position, effectAngle, victim->Light, 0, victim);
    }
}

static void ReceiveAttackDamageCastle(CHARACTER* c, OBJECT* o, const AttackHit& hit)
{
    vec3_t Light;
    int    accumDamage = hit.shieldDamage + hit.damage;
    int    rstDamage   = -1;
    float  rstScale    = 0.8f;
    Vector(0.5f, 0.5f, 0.5f, Light);
    if (accumDamage > 0)
    {
        rstDamage = -2;
        if (accumDamage > 0 && accumDamage < 1000)
        {
            Vector(1.f, 0.f, 0.f, Light);
        }
        else if (accumDamage >= 1000 && accumDamage < 3000)
        {
            Vector(0.95f, 0.7f, 0.15f, Light);
        }
        else if (accumDamage >= 3000)
        {
            Vector(0.95f, 0.7f, 0.15f, Light);
            rstScale = 1.5f;
        }
    }
    else
    {
        if (hit.key == HeroKey)
        {
            Vector(1.f, 1.f, 1.f, Light);
        }
        else
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
        }
    }

    if (hit.success)
    {
        SetPlayerShock(c, hit.damage);
        Vector(1.f, 0.f, 0.f, Light);
        if (hit.key == HeroKey)
            ApplyReceivedHeroDamage(hit.damage, hit.shieldDamage);
    }
    else
    {
        if (hit.key == HeroKey)
        {
            ApplyReceivedHeroDamage(hit.damage, hit.shieldDamage);
            PlayReceivedMagicDefenseEffect(o);
#ifdef _PVP_ADD_MOVE_SCROLL
            if (Damage > 0)
                g_MurdererMove.CancelMove();
#endif  // _PVP_ADD_MOVE_SCROLL
        }
        else if (c->MonsterIndex != MONSTER_ILLUSION_OF_KUNDUN_7 && rand_fps_check(2))
        {
            SetPlayerShock(c, hit.damage);
        }

        if (hit.damageType == 4)
            Vector(1.f, 0.f, 1.f, Light);
    }

    CreatePoint(o->Position, rstDamage, Light, rstScale);
    c->Hit = hit.damage;
}

static float ChooseIncomingDamageColor(const AttackHit& hit, vec3_t Light)
{
    float scale = 15.f;
    if (hit.damage == 0)
    {
        if (hit.key == HeroKey)
        {
            Vector(1.f, 1.f, 1.f, Light);
        }
        else
        {
            Vector(0.5f, 0.5f, 0.5f, Light);
        }
    }
    else
    {
        switch (hit.damageType)
        {
            case 0:  //	DT_NONE
                if (hit.key == HeroKey)
                {
                    Vector(1.f, 0.f, 0.f, Light);
                }
                else
                {
                    Vector(1.f, 0.6f, 0.f, Light);
                }
                break;
            case 1:  //	DT_PERFECT
                scale = 50.f;
                Vector(0.0f, 1.f, 1.f, Light);
                break;
            case 2:  //	DT_EXCELLENT
                scale = 50.f;
                Vector(0.f, 1.f, 0.6f, Light);
                break;
            case 3:  //	DT_CRITICAL
                scale = 50.f;
                Vector(0.f, 0.6f, 1.f, Light);
                break;
            case 4:  //	DT_MIRROR
                Vector(1.f, 0.f, 1.f, Light);
                break;
            case 5:  //	DT_POSION
                Vector(0.f, 1.f, 0.f, Light);
                break;
            case 6:  //	DT_DOT
                Vector(0.7f, 0.4f, 1.0f, Light);
                break;
            default:
                Vector(1.f, 1.f, 1.f, Light);
                break;
        }

        if (hit.comboHit)
        {
            scale = 50.f;
        }
    }
    return scale;
}

static void DrawIncomingDamage(OBJECT* o, const AttackHit& hit, vec3_t Light, float scale)
{
    if (hit.repeatedly || hit.endRepeatedly)
    {
        g_CMonkSystem.SetRepeatedly(hit.damage, hit.damageType, hit.doubleHit, hit.endRepeatedly);
        if (hit.endRepeatedly)
        {
            g_CMonkSystem.RenderRepeatedly(hit.key, o);
        }
    }
    else if (hit.damage == 0)
        CreatePoint(o->Position, -1, Light);
    else
    {
        if (hit.comboHit)
        {
            vec3_t Position, Light2;
            VectorCopy(o->Position, Position);
            Vector(Light[0] - 0.4f, Light[1] - 0.4f, Light[2] - 0.4f, Light2);
            CreatePoint(Position, hit.damage, Light2, scale);
            Position[2] += 10.f;
            Vector(Light[0] - 0.2f, Light[1] - 0.2f, Light[2] - 0.2f, Light2);
            CreatePoint(Position, hit.damage, Light2, scale + 5.f);
            Position[2] += 10.f;
            CreatePoint(Position, hit.damage, Light, scale + 10.f);
        }
        else if (hit.doubleHit)  //  Double Damage
        {
            vec3_t Position, Light2;
            VectorCopy(o->Position, Position);
            Vector(Light[0] - 0.4f, Light[1] - 0.4f, Light[2] - 0.4f, Light2);
            CreatePoint(Position, hit.damage, Light2, scale);
            Position[2] += 10.f;
            Vector(Light[0] - 0.2f, Light[1] - 0.2f, Light[2] - 0.2f, Light2);
            CreatePoint(Position, hit.damage, Light2, scale + 5.f);
        }

        CreatePoint(o->Position, hit.damage, Light, scale);
    }
}

static void DrawIncomingShieldDamage(OBJECT* o, int shieldDamage)
{
    if (shieldDamage <= 0)
        return;

    vec3_t position;
    vec3_t light;
    Vector(0.8f, 1.f, 0.f, light);
    position[0] = o->Position[0];
    position[1] = o->Position[1];
    position[2] = o->Position[2] + 25.f;
    CreatePoint(position, shieldDamage, light);
}

static void ReceiveAttackDamage(CHARACTER* c, OBJECT* o, const AttackHit& hit)
{
    vec3_t light;
    if (hit.success)
    {
        SetPlayerShock(c, hit.damage);
        Vector(1.f, 0.f, 0.f, light);
        CreatePoint(o->Position, hit.damage, light);
        DrawIncomingShieldDamage(o, hit.shieldDamage);
        if (hit.key == HeroKey)
            ApplyReceivedHeroDamage(hit.damage, hit.shieldDamage);
    }
    else
    {
        if (hit.key == HeroKey)
        {
            ApplyReceivedHeroDamage(hit.damage, hit.shieldDamage);
            PlayReceivedMagicDefenseEffect(o);
        }
        else if (c->MonsterIndex != MONSTER_ILLUSION_OF_KUNDUN_7 && rand_fps_check(2))
        {
            SetPlayerShock(c, hit.damage);
        }

        const auto scale = ChooseIncomingDamageColor(hit, light);
        DrawIncomingDamage(o, hit, light, scale);
        DrawIncomingShieldDamage(o, hit.shieldDamage);
    }

    c->Hit = hit.damage;
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x15 [ReceiveAttackDamage(%d %d)]", AttackPlayer, hit.damage);
}

static void PublishDesktopHitFeedback(CHARACTER* target, OBJECT* object, const AttackHit& hit)
{
    // A summon packet can be relayed to its owner without crediting that owner for the attack.
    const bool outgoing = target->OwnerID[0] == 0 && (IsMonster(target) || object->Type == MODEL_PLAYER);
    auto* state = HeroCombatFeedback();
    if (!state)
        return;

    const bool actualDamage = hit.hasDamage;
    const bool localVictim = hit.key == HeroKey;
    const auto cue = Network::Server::HitFeedback(
        localVictim, outgoing, actualDamage, hit.damageType, hit.doubleHit || hit.comboHit);
    if (!cue)
        return;
    if (localVictim)
    {
        ControllerCue(*cue);
        return;
    }

    constexpr unsigned normalHitGrade = 0;
    constexpr unsigned criticalHitGrade = 1;
    constexpr unsigned heavyHitGrade = 2;
    unsigned grade = normalHitGrade;
    if (*cue == Cue::HeavyHit)
        grade = heavyHitGrade;
    else if (*cue == Cue::CriticalHit)
        grade = criticalHitGrade;

    const auto now = SDL_GetTicks();
    const auto confirmed = state->ConfirmedDamage(
        hit.key, actualDamage, grade, hit.repeatedly || hit.endRepeatedly, now, hit.endRepeatedly);
    if (confirmed.attributed)
    {
        PlayCombatPhrase(confirmed.phrase, now);
        return;
    }
    if (hit.repeatedly || hit.endRepeatedly)
        return; // A source-bearing continuation can still play.

    ControllerCue(*cue);
}

static void PublishMobileHitFeedback(const AttackHit& hit)
{
    // Touch-only builds retain their previous handset feedback profile.
    if (!hit.hasDamage)
        return;

    if (hit.key == HeroKey)
    {
        PublishHaptic(Core::Haptics::HapticEvent::Injured);
    }
    else if (AttackPlayer >= 0 && AttackPlayer < MAX_CHARACTERS_CLIENT && &CharactersClient[AttackPlayer] == Hero)
    {
        if (hit.comboHit || hit.doubleHit)
            PublishHaptic(Core::Haptics::HapticEvent::HeavyHit);
        else if (hit.damageType == 3)
            PublishHaptic(Core::Haptics::HapticEvent::CriticalHit);
        else
            PublishHaptic(Core::Haptics::HapticEvent::NormalHit);
    }
}

void ReceiveAttackDamageExtended(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PRECEIVE_ATTACK_EXTENDED)))
        return;
    auto Data = (LPPRECEIVE_ATTACK_EXTENDED)ReceiveBuffer;

    int Key     = Data->TargetId;
    int Success = (Key >> 15);
    Key &= 0x7FFF;

    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;

    auto Damage = Data->HealthDamage;
    // DamageType
    int  DamageType     = (Data->DamageType) & 0x0f;
    bool bRepeatedly    = (Data->DamageType >> 4) & 0x01;
    bool bEndRepeatedly = (Data->DamageType >> 5) & 0x01;
    bool bDoubleEnable  = (Data->DamageType >> 6) & 0x01;
    bool bComboEnable   = (Data->DamageType >> 7) & 0x01;
    auto ShieldDamage   = Data->ShieldDamage;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x15 [ReceiveAttackDamageExtended(%d %d)]", AttackPlayer, Damage);
    if (IsMonster(c))
    {
        MUHelper::g_MuHelper.AddTarget(Key, true);
    }

    if (Data->HealthStatus == 0xFF)
    {
        c->HealthStatus = -1;
    }
    else if (Data->HealthStatus == 0)
    {
        c->HealthStatus = 0;
    }
    else
    {
        c->HealthStatus = static_cast<float>(Data->HealthStatus) / 250.f;
    }

    if (Data->ShieldStatus == 0xFF)
    {
        c->ShieldStatus = -1;
    }
    else if (Data->ShieldStatus == 0)
    {
        c->ShieldStatus = 0;
    }
    else
    {
        c->ShieldStatus = static_cast<float>(Data->ShieldStatus) / 250.f;
    }

    // Feedback observes the unsigned wire magnitude. The legacy drawing routines consume signed values.
    const bool hasDamage = Damage != 0 || ShieldDamage != 0;
    const AttackHit hit{Key, static_cast<int>(Damage), static_cast<int>(ShieldDamage),
                        DamageType, Success != 0, hasDamage, bRepeatedly, bEndRepeatedly,
                        bDoubleEnable, bComboEnable};
    if (gMapManager.InChaosCastle())
        ReceiveAttackDamageCastle(c, o, hit);
    else
        ReceiveAttackDamage(c, o, hit);

    if constexpr (MU_PLATFORM_DESKTOP)
        PublishDesktopHitFeedback(c, o, hit);
    else
        PublishMobileHitFeedback(hit);
}

struct PlayerEmoteMotion
{
    int wireAction;
    int regularAnimation;
    int femaleAnimation;
};

static constexpr PlayerEmoteMotion playerEmotes[] = {
    {AT_SIT1, PLAYER_SIT1, PLAYER_SIT_FEMALE1},
    {AT_POSE1, PLAYER_POSE1, PLAYER_POSE_FEMALE1},
    {AT_HEALING1, PLAYER_HEALING1, PLAYER_HEALING_FEMALE1},
    {AT_GREETING1, PLAYER_GREETING1, PLAYER_GREETING_FEMALE1},
    {AT_GOODBYE1, PLAYER_GOODBYE1, PLAYER_GOODBYE_FEMALE1},
    {AT_CLAP1, PLAYER_CLAP1, PLAYER_CLAP_FEMALE1},
    {AT_GESTURE1, PLAYER_GESTURE1, PLAYER_GESTURE_FEMALE1},
    {AT_DIRECTION1, PLAYER_DIRECTION1, PLAYER_DIRECTION_FEMALE1},
    {AT_UNKNOWN1, PLAYER_UNKNOWN1, PLAYER_UNKNOWN_FEMALE1},
    {AT_CRY1, PLAYER_CRY1, PLAYER_CRY_FEMALE1},
    {AT_AWKWARD1, PLAYER_AWKWARD1, PLAYER_AWKWARD_FEMALE1},
    {AT_SEE1, PLAYER_SEE1, PLAYER_SEE_FEMALE1},
    {AT_CHEER1, PLAYER_CHEER1, PLAYER_CHEER_FEMALE1},
    {AT_WIN1, PLAYER_WIN1, PLAYER_WIN_FEMALE1},
    {AT_SMILE1, PLAYER_SMILE1, PLAYER_SMILE_FEMALE1},
    {AT_SLEEP1, PLAYER_SLEEP1, PLAYER_SLEEP_FEMALE1},
    {AT_COLD1, PLAYER_COLD1, PLAYER_COLD_FEMALE1},
    {AT_AGAIN1, PLAYER_AGAIN1, PLAYER_AGAIN_FEMALE1},
};

static consteval auto BuildPlayerEmoteMotions()
{
    std::array<const PlayerEmoteMotion*, 256> motions{};
    for (const auto& motion : playerEmotes)
    {
        if (motion.wireAction < 0 || motion.wireAction >= motions.size() || motions[motion.wireAction])
            throw "invalid or duplicate player emote motion";
        motions[motion.wireAction] = &motion;
    }
    return motions;
}

static constexpr auto playerEmoteMotions = BuildPlayerEmoteMotions();

static bool TryApplyPlayerEmote(CHARACTER* character, BYTE wireAction)
{
    const auto* motion = playerEmoteMotions[wireAction];
    if (!motion)
        return false;

    const int animation = gCharacterManager.IsFemale(character->Class)
        ? motion->femaleAnimation : motion->regularAnimation;
    SetAction(&character->Object, animation);
    return true;
}

static bool TryApplySeasonalPlayerAction(CHARACTER* c, int wireAction)
{
    auto* o = &c->Object;
    switch (wireAction)
    {
        case AT_JACK1:
            SetAction(o, PLAYER_JACK_1);
            o->m_iAnimation = 0;
            return true;
        case AT_JACK2:
            SetAction(o, PLAYER_JACK_2);
            o->m_iAnimation = 0;
            return true;
        case AT_SANTA1_1:
        case AT_SANTA1_2:
        case AT_SANTA1_3: {
            SetAction(o, PLAYER_SANTA_1);
            int i = wireAction % AT_SANTA1_1;
            g_XmasEvent->CreateXmasEventEffect(c, o, i);
            o->m_iAnimation = 0;
            PlayBuffer(static_cast<ESound>(SOUND_XMAS_JUMP_SANTA + i));
        }
        return true;
        case AT_SANTA2_1:
        case AT_SANTA2_2:
        case AT_SANTA2_3: {
            SetAction(o, PLAYER_SANTA_2);
            int i = wireAction % AT_SANTA2_1;
            g_XmasEvent->CreateXmasEventEffect(c, o, i);
            o->m_iAnimation = 0;
            PlayBuffer(SOUND_XMAS_TURN);
        }
        return true;
        case AT_RAGEBUFF_1: {
            SetAction(o, PLAYER_SKILL_ATT_UP_OURFORCES);
            PlayBuffer(SOUND_RAGESKILL_BUFF_1);
        }
        return true;
        case AT_RAGEBUFF_2: {
            SetAction(o, PLAYER_SKILL_HP_UP_OURFORCES);
            PlayBuffer(SOUND_RAGESKILL_BUFF_2);
        }
        return true;
    }
    return false;
}

static void ApplyNonEmotePlayerAction(CHARACTER* c, int wireAction, int Key, int Index)
{
    if (TryApplySeasonalPlayerAction(c, wireAction))
        return;

    auto* o = &c->Object;
    switch (wireAction)
    {
        case AT_STAND1:
        case AT_STAND2:
            SetPlayerStop(c);
            break;
        case AT_ATTACK1:
        case AT_ATTACK2:
            SetPlayerAttack(c);
            c->AttackTime            = 1;
            c->Object.AnimationFrame = 0;

            c->TargetCharacter = HeroIndex;
            if (IsMonster(c))
            {
                MUHelper::g_MuHelper.AddTarget(Key, true);
            }

            AttackPlayer = Index;
            break;
        case AT_SKILL_BLOCKING:
            SetAction(o, PLAYER_DEFENSE1);
            PlayBuffer(SOUND_SKILL_DEFENSE);
            break;
        case AT_RESPECT1:
            SetAction(o, PLAYER_RESPECT1);
            break;
        case AT_SALUTE1:
            SetAction(o, PLAYER_SALUTE1);
            break;
        case AT_RUSH1:
            SetAction(o, PLAYER_RUSH1);
            break;
        case AT_SCISSORS:
            SetAction(o, PLAYER_SCISSORS);
            break;
        case AT_ROCK:
            SetAction(o, PLAYER_ROCK);
            break;
        case AT_PAPER:
            SetAction(o, PLAYER_PAPER);
            break;
        case AT_HUSTLE:
            SetAction(o, PLAYER_HUSTLE);
            break;
        case AT_DAMAGE1:
            SetAction(&c->Object, MONSTER01_SHOCK);
            break;
        case AT_PROVOCATION:
            SetAction(o, PLAYER_PROVOCATION);
            break;
        case AT_LOOK_AROUND:
            SetAction(o, PLAYER_LOOK_AROUND);
            break;
        case AT_CHEERS:
            SetAction(o, PLAYER_CHEERS);
            break;
        default:
            SetAction(&c->Object, wireAction);
            break;
    }
}

void ReceiveAction(const BYTE* ReceiveBuffer, int Size)
{
    (void)Size;
    auto Data = (LPPRECEIVE_ACTION)ReceiveBuffer;
    int  Key  = ((int)(Data->KeyH) << 8) + Data->KeyL;

    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;

    int iTargetKey, iTargetIndex;

    iTargetKey   = ((int)(Data->TargetKeyH) << 8) + Data->TargetKeyL;
    iTargetIndex = FindCharacterIndex(iTargetKey);

    if (!c->SafeZone && c->Helper.Type == MODEL_DARK_HORSE_ITEM)
    {
        // on a Dark Horse, don't show

        return;
    }
    //if(c->Helper.Type == MODEL_HELPER+37) return;

    c->Object.Angle[2] = ((float)(Data->Angle) - 1.f) * 45.f;
    c->Movement        = false;

    c->Object.Position[0] = c->TargetX * TERRAIN_SCALE + TERRAIN_SCALE * 0.5f;
    c->Object.Position[1] = c->TargetY * TERRAIN_SCALE + TERRAIN_SCALE * 0.5f;
    if (!TryApplyPlayerEmote(c, Data->Action))
        ApplyNonEmotePlayerAction(c, Data->Action, Key, Index);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x18 [ReceiveAction(%d)]", Data->Angle);
}

static bool IsCastleRegimentBuff(eBuffState buff)
{
    return buff == eBuff_CastleRegimentDefense || buff == eBuff_CastleRegimentAttack1 ||
           buff == eBuff_CastleRegimentAttack2 || buff == eBuff_CastleRegimentAttack3;
}

static void RefreshExistingSkillBuff(OBJECT* object)
{
    const auto type = object->Type;
    const bool supportsContract =
        (type >= MODEL_CRYWOLF_ALTAR1 && type <= MODEL_CRYWOLF_ALTAR5) || type == MODEL_SMITH ||
        type == MODEL_NPC_SERBIS || type == MODEL_MERCHANT_MAN || type == MODEL_STORAGE || type == MODEL_NPC_BREEDER;
    if (!supportsContract)
        return;

    const bool ownContract = g_isCharacterBuff(object, eBuff_CrywolfHeroContracted);
    g_TokenCharacterBuff(object, eBuff_CrywolfHeroContracted);
    if (!ownContract)
        g_CharacterUnRegisterBuff(object, eBuff_CrywolfHeroContracted);
}

static void ApplyReceivedSkillBuff(CHARACTER* c, eBuffState buff)
{
    OBJECT* o = &c->Object;
    if (g_isCharacterBuff(o, buff))
    {
        RefreshExistingSkillBuff(o);
        return;
    }

    RegisterBuff(buff, o);
    if (IsCastleRegimentBuff(buff))
    {
        battleCastle::SettingBattleFormation(c, buff);
    }
    else if (buff == eBuff_GMEffect)
    {
        if (c->m_pParts)
            DeleteParts(c);
        c->EtcPart = PARTS_WEBZEN;
    }
    g_ConsoleDebug->Write(MCD_RECEIVE, L"RegisterBuff ID : %ls, Buff : %d", c->ID, static_cast<int>(buff));
}

static void RemoveReceivedSkillBuff(CHARACTER* c, eBuffState buff)
{
    UnRegisterBuff(buff, &c->Object);
    if (IsCastleRegimentBuff(buff))
    {
        battleCastle::DeleteBattleFormation(c, buff);
        g_ConsoleDebug->Write(MCD_RECEIVE, L"UnRegisterBuff ID : %ls, Buff : %d", c->ID, static_cast<int>(buff));
    }
    else if (buff == eBuff_GMEffect)
    {
        DeleteParts(c);
    }
}

void ReceiveSkillStatus(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPMSG_VIEWSKILLSTATE)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    auto* character = &CharactersClient[Index];
    const auto buff = static_cast<eBuffState>(Data->BuffIndex);
    if (buff == eBuffNone || buff >= eBuff_Count)
        return;

    if (Data->State == 1)
        ApplyReceivedSkillBuff(character, buff);
    else
        RemoveReceivedSkillBuff(character, buff);
}

struct FinishedSkillBuff
{
    ActionSkillType skill;
    eBuffState buff;
};

static constexpr FinishedSkillBuff finishedSkillBuffs[] = {
    {AT_SKILL_POISON, eDeBuff_Poison},
    {AT_SKILL_POISON_STR, eDeBuff_Poison},
    {AT_SKILL_ICE, eDeBuff_Freeze},
    {AT_SKILL_ICE_STR, eDeBuff_Freeze},
    {AT_SKILL_ICE_STR_MG, eDeBuff_Freeze},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, eDeBuff_BlowOfDestruction},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, eDeBuff_BlowOfDestruction},
    {AT_SKILL_ATTACK, eBuff_Attack},
    {AT_SKILL_ATTACK_STR, eBuff_Attack},
    {AT_SKILL_ATTACK_MASTERY, eBuff_Attack},
    {AT_SKILL_DEFENSE, eBuff_Defense},
    {AT_SKILL_DEFENSE_STR, eBuff_Defense},
    {AT_SKILL_DEFENSE_MASTERY, eBuff_Defense},
    {AT_SKILL_STUN, eDeBuff_Stun},
    {AT_SKILL_INVISIBLE, eBuff_Cloaking},
    {AT_SKILL_MANA, eBuff_AddMana},
    {AT_SKILL_BRAND_OF_SKILL, eBuff_AddSkill},
    {AT_SKILL_IMPROVE_AG, eBuff_AddAG},
    {AT_SKILL_ADD_CRITICAL, eBuff_AddCriticalDamage},
    {AT_SKILL_ADD_CRITICAL_STR1, eBuff_AddCriticalDamage},
    {AT_SKILL_ADD_CRITICAL_STR2, eBuff_AddCriticalDamage},
    {AT_SKILL_ADD_CRITICAL_STR3, eBuff_AddCriticalDamage},
    {AT_SKILL_SWELL_LIFE, eBuff_Life},
    {AT_SKILL_SWELL_LIFE_STR, eBuff_Life},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, eBuff_Life},
    {AT_SKILL_ICE_ARROW, eDeBuff_Harden},
    {AT_SKILL_ICE_ARROW_STR, eDeBuff_Harden},
    {AT_SKILL_FIRE_SLASH, eDeBuff_Defense},
    {AT_SKILL_FIRE_SLASH_STR, eDeBuff_Defense},
    {AT_SKILL_SOUL_BARRIER, eBuff_WizDefense},
    {AT_SKILL_SOUL_BARRIER_STR, eBuff_WizDefense},
    {AT_SKILL_SOUL_BARRIER_PROFICIENCY, eBuff_WizDefense},
    {AT_SKILL_DECAY, eDeBuff_Poison},
    {AT_SKILL_DECAY_STR, eDeBuff_Poison},
    {AT_SKILL_ICE_STORM, eDeBuff_Freeze},
    {AT_SKILL_MONSTER_MAGIC_DEF, eBuff_Defense},
    {AT_SKILL_MONSTER_PHY_DEF, eBuff_WizDefense},
    {AT_SKILL_ATT_UP_OURFORCES, eBuff_Att_up_Ourforces},
    {AT_SKILL_HP_UP_OURFORCES, eBuff_Hp_up_Ourforces},
    {AT_SKILL_HP_UP_OURFORCES_STR, eBuff_Hp_up_Ourforces},
    {AT_SKILL_DEF_UP_OURFORCES, eBuff_Def_up_Ourforces},
    {AT_SKILL_DEF_UP_OURFORCES_STR, eBuff_Def_up_Ourforces},
    {AT_SKILL_DEF_UP_OURFORCES_MASTERY, eBuff_Def_up_Ourforces},
    {AT_SKILL_ALICE_THORNS, eBuff_Thorns},
    {AT_SKILL_EXPANSION_OF_WIZARDRY, eBuff_SwellOfMagicPower},
    {AT_SKILL_EXPANSION_OF_WIZARDRY_STR, eBuff_SwellOfMagicPower},
    {AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY, eBuff_SwellOfMagicPower},
    {AT_SKILL_ALICE_BERSERKER, eBuff_Berserker},
    {AT_SKILL_ALICE_BERSERKER_STR, eBuff_Berserker},
};

static consteval auto BuildFinishedSkillBuffs()
{
    std::array<eBuffState, MAX_SKILLS> buffs{};
    buffs.fill(eBuffNone);
    for (const auto& pairing : finishedSkillBuffs)
    {
        if (pairing.skill < 0 || pairing.skill >= buffs.size() || buffs[pairing.skill] != eBuffNone)
            throw "invalid or duplicate finished skill";
        buffs[pairing.skill] = pairing.buff;
    }
    return buffs;
}

static constexpr auto finishedBuffBySkill = BuildFinishedSkillBuffs();

void ReceiveMagicFinish(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPHEADER_DEFAULT_VALUE_KEY)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    if (Key == HeroKey && (Data->Value == AT_SKILL_NOVA || Data->Value == AT_SKILL_NOVA_BEGIN))
        if (auto* state = HeroCombatFeedback())
            state->EndNova();
    OBJECT* o = &CharactersClient[Index].Object;

    const auto skill = static_cast<ActionSkillType>(Data->Value);
    if (skill == AT_SKILL_MONSTER_MAGIC_DEF || skill == AT_SKILL_MONSTER_PHY_DEF)
        SetActionDestroy_Def(o);

    if (skill < finishedBuffBySkill.size())
    {
        const auto buff = finishedBuffBySkill[skill];
        if (buff != eBuffNone)
            UnRegisterBuff(buff, o);
    }
}

void SetPlayerBow(CHARACTER* c)
{
    OBJECT* o = &c->Object;

    if (o->Type != MODEL_PLAYER || gCharacterManager.GetBaseClass(c->Class) != CLASS_ELF || c->SafeZone)
        return;

    SetAttackSpeed();

    switch (gCharacterManager.GetEquipedBowType(c))
    {
        case BOWTYPE_BOW: {
            if (c->Helper.Type == MODEL_HORN_OF_FENRIR)
            {
                SetAction(&c->Object, PLAYER_FENRIR_ATTACK_BOW);
            }
            else if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA) || (c->Helper.Type == MODEL_HORN_OF_DINORANT))
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW);
            }
            else if (c->Wing.Type != -1)
            {
                SetAction(&c->Object, PLAYER_ATTACK_FLY_BOW);
            }
            else
            {
                SetAction(&c->Object, PLAYER_ATTACK_BOW);
            }
        }
        break;
        case BOWTYPE_CROSSBOW: {
            if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
            {
                SetAction(&c->Object, PLAYER_FENRIR_ATTACK_CROSSBOW);
            }
            else if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA) || (c->Helper.Type == MODEL_HORN_OF_DINORANT))
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW);
            }
            else if (c->Wing.Type != -1)
            {
                SetAction(&c->Object, PLAYER_ATTACK_FLY_CROSSBOW);
            }
            else
            {
                SetAction(&c->Object, PLAYER_ATTACK_CROSSBOW);
            }
        }
        break;
    }
}

void SetPlayerHighBow(CHARACTER* c)
{
    switch (gCharacterManager.GetEquipedBowType(c))
    {
        case BOWTYPE_BOW: {
            if (c->Helper.Type == MODEL_HORN_OF_FENRIR)
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW_UP);
            }
            else if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA) || (c->Helper.Type == MODEL_HORN_OF_DINORANT))
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_BOW_UP);
            }
            else if (c->Wing.Type != -1)
            {
                SetAction(&c->Object, PLAYER_ATTACK_FLY_BOW_UP);
            }
            else
            {
                SetAction(&c->Object, PLAYER_ATTACK_BOW_UP);
            }
        }
        break;
        case BOWTYPE_CROSSBOW: {
            if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW_UP);
            }
            else if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA) || (c->Helper.Type == MODEL_HORN_OF_DINORANT))
            {
                SetAction(&c->Object, PLAYER_ATTACK_RIDE_CROSSBOW_UP);
            }
            else if (c->Wing.Type != -1)
            {
                SetAction(&c->Object, PLAYER_ATTACK_FLY_CROSSBOW_UP);
            }
            else
            {
                SetAction(&c->Object, PLAYER_ATTACK_CROSSBOW_UP);
            }
        }
        break;
    }
}

BOOL ReceiveMonsterSkill(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted)
{
    (void)Size;
    (void)bEncrypted;
    auto Data = (LPPRECEIVE_MONSTERSKILL)ReceiveBuffer;

    int SourceKey = Data->SourceKey;
    int TargetKey = Data->TargetKey;
    int Success   = (TargetKey >> 15);
    TargetKey &= 0x7FFF;

    WORD SkillNumber = ((WORD)(Data->MagicH) << 8) + Data->MagicL;

    int Index       = FindCharacterIndex(SourceKey);
    int TargetIndex = FindCharacterIndex(TargetKey);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT || TargetIndex < 0 || TargetIndex >= MAX_CHARACTERS_CLIENT)
        return (TRUE);
    AttackPlayer = Index;

    CHARACTER* sc = &CharactersClient[Index];
    CHARACTER* tc = &CharactersClient[TargetIndex];
    OBJECT*    so = &sc->Object;
    OBJECT*    to = &tc->Object;

    sc->MonsterSkill = SkillNumber;

    sc->SkillSuccess    = (Success != 0);
    sc->TargetCharacter = TargetIndex;

    if (SkillNumber > ATMON_SKILL_BIGIN && SkillNumber < ATMON_SKILL_END)
    {
        sc->Object.Angle[2] = CreateAngle2D(so->Position, to->Position);
        SetPlayerAttack(sc);
        so->AnimationFrame = 0;
        sc->AttackTime     = 1;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x69 [ReceiveMonsterSkill(Skill : %d | SKey : %d |TKey : %d)]", SkillNumber,
                          SourceKey, TargetKey);

    return (TRUE);
}

BOOL ReceiveStraightAttack(const BYTE* ReceiveBuffer, int Size, BOOL bEncrypted)
{
    if (Size < static_cast<int>(sizeof(PRECEIVE_STRAIGHTATTACK)))
        return TRUE;
    auto Data      = (LPPRECEIVE_STRAIGHTATTACK)ReceiveBuffer;
    int  SourceKey = ((int)(Data->SourceKeyH) << 8) + Data->SourceKeyL;
    int  TargetKey = ((int)(Data->TargetKeyH) << 8) + Data->TargetKeyL;
    int  Success   = (TargetKey >> 15);

    WORD AttackNumber = ((WORD)(Data->AttackH) << 8) + Data->AttackL;

    TargetKey &= 0x7FFF;
    int Index = FindCharacterIndex(SourceKey);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return (TRUE);
    }

    int        TargetIndex    = FindCharacterIndex(TargetKey);
    const bool hasValidTarget = (TargetIndex >= 0 && TargetIndex < MAX_CHARACTERS_CLIENT);
    if (!hasValidTarget && AttackNumber != AT_SKILL_DARKSIDE && AttackNumber != AT_SKILL_DARKSIDE_STR)
        return (TRUE);

    ConfirmLocalSkill(SourceKey, AttackNumber, hasValidTarget ? TargetKey : -1, Cue::SkillCast);
    AttackPlayer  = Index;
    CHARACTER* sc = &CharactersClient[Index];
    CHARACTER* tc = hasValidTarget ? &CharactersClient[TargetIndex] : nullptr;
    OBJECT*    so = &sc->Object;
    OBJECT*    to = tc ? &tc->Object : nullptr;

    if (sc != Hero && to != nullptr && to->Visible)
        so->Angle[2] = CreateAngle2D(so->Position, to->Position);

    sc->TargetCharacter = hasValidTarget ? TargetIndex : -1;

    sc->SkillSuccess = (Success != 0);
    sc->Skill        = AttackNumber;

    so->m_sTargetIndex = hasValidTarget ? static_cast<short>(TargetIndex) : -1;

    if (g_CMonkSystem.IsRageHalfwaySkillAni(AttackNumber))
    {
        auto isBeastUppercut = AttackNumber == AT_SKILL_BEAST_UPPERCUT || AttackNumber == AT_SKILL_BEAST_UPPERCUT_STR ||
                               AttackNumber == AT_SKILL_BEAST_UPPERCUT_MASTERY;
        if (sc != Hero && isBeastUppercut)
        {
            g_CMonkSystem.SetRageSkillAni(AttackNumber, so);
            g_CMonkSystem.RageCreateEffect(so, AttackNumber);
        }
        else if (!isBeastUppercut)
        {
            g_CMonkSystem.SetRageSkillAni(AttackNumber, so);
        }
        sc->AttackTime = 1;
    }

    switch (AttackNumber)
    {
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR: {
            if (sc != Hero)
                g_CMonkSystem.RageCreateEffect(so, AttackNumber);

            g_CMonkSystem.SetRageSkillAni(AttackNumber, so);
            sc->AttackTime = 1;
        }
        break;
    }

    return (TRUE);
}

void ReceiveDarkside(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_DARKSIDE_INDEX)ReceiveBuffer;

    auto skill = static_cast<ActionSkillType>(Data->MagicNumber);
    if (skill == AT_SKILL_DARKSIDE || skill == AT_SKILL_DARKSIDE_STR)
    {
        g_CMonkSystem.InitDarksideTarget();
        g_CMonkSystem.SetDarksideTargetIndex(Data->TargerIndex, skill);
    }
}
