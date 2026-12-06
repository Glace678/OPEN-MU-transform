// 职责：实体视域、移动及装备外观。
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

static void UpdateRemoteCharacterMovement(CHARACTER* c, int Key)
{
    if (c->Appear == 0)
    {
        int iDefaultWall = TW_CHARACTER;

        if (gMapManager.WorldActive >= WD_65DOPPLEGANGER1 && gMapManager.WorldActive <= WD_68DOPPLEGANGER4 &&
            Key != HeroKey)
        {
            iDefaultWall = TW_NOMOVE;
        }

        if (PathFinding2(c->PositionX, c->PositionY, c->TargetX, c->TargetY, &c->Path, 0.0f, iDefaultWall))
        {
            c->Movement = true;
        }
        else
        {
            c->Movement = false;
            SetPlayerStop(c);
        }
    }
}

void ReceiveMoveCharacter(std::span<const BYTE> ReceiveBuffer)
{
    auto fixedSize = sizeof(PMOVE_CHARACTER);
    auto Data      = safe_cast<PMOVE_CHARACTER>(ReceiveBuffer.subspan(0, fixedSize));
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    auto pathNum = Data->PathMetadata & 0x0F;
    if (pathNum > MAX_PATH_FIND)
    {
        pathNum = MAX_PATH_FIND;
    }

    auto requiredSize = fixedSize + (pathNum + 1) / 2;
    if (ReceiveBuffer.size() < requiredSize)
    {
        assert(false);
        return;
    }

    int Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;

    if (c->Dead > 0 || !o->Live)
    {
        return;
    }

    if (IsMonster(c))
    {
        MUHelper::g_MuHelper.AddTarget(Key, false);
    }

    c->TargetX     = Data->TargetX;
    c->TargetY     = Data->TargetY;
    c->TargetAngle = Data->PathMetadata >> 4;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"ID : %ls | sX : %d | sY : %d | tX : %d | tY : %d", c->ID, Data->SourceX,
                          Data->SourceY, c->TargetX, c->TargetY);

    if (Key == HeroKey)
    {
        if (!c->Movement)
        {
            c->PositionX = Data->TargetX;
            c->PositionY = Data->TargetY;
        }
        return;
    }

    if (o->Type == MODEL_CRUST)
    {
        c->PositionX = Data->TargetX;
        c->PositionY = Data->TargetY;
        o->Angle[2]  = CreateAngle(o->Position[0], o->Position[1], c->PositionX * 100.f, c->PositionY * 100.f);
        SetPlayerWalk(c);
        c->JumpTime = 1;

        return;
    }

    UpdateRemoteCharacterMovement(c, Key);
}

void ReceiveMovePosition(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPRECEIVE_MOVE_POSITION)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;
    CHARACTER* c = &CharactersClient[Index];

    OBJECT* o = &c->Object;
    if (o->Type == MODEL_BALL)
    {
        o->Gravity      = 20.f;
        o->Direction[1] = (Data->PositionX - (c->PositionX)) * 400.f;
        o->Direction[0] = -(Data->PositionY - (c->PositionY)) * 400.f;
        PlayBuffer(SOUND_MENU01);
        CreateBomb(o->Position, false);
    }

    c->PositionX             = Data->PositionX;
    c->PositionY             = Data->PositionY;
    c->TargetX               = Data->PositionX;
    c->TargetY               = Data->PositionY;
    c->JumpTime              = 1;
    c->Movement              = false;
    c->Path.PathNum          = 0;
    c->Path.CurrentPath      = 0;
    c->Path.CurrentPathFloat = 0;
    SetPlayerStop(c);
}

extern int EnableEvent;

static void RefreshWorldAfterTeleport(LPPRECEIVE_TELEPORT_POSITION Data, OBJECT* o)
{
    ClearItems();
    ClearCharacters(HeroKey);
    RemoveAllShopTitleExceptHero();
    if (gMapManager.WorldActive != Data->Map)
    {
        int OldWorld = gMapManager.WorldActive;

        gMapManager.WorldActive = Data->Map;
        gMapManager.LoadWorld(gMapManager.WorldActive);

        if (gMapManager.WorldActive == WD_34CRYWOLF_1ST)
        {
            SocketClient->ToGameServer()->SendCrywolfInfoRequest();
        }

        if ((gMapManager.InChaosCastle(OldWorld) == true && OldWorld != gMapManager.WorldActive) ||
            gMapManager.InChaosCastle() == true)
        {
            PlayBuffer(SOUND_CHAOS_ENVIR, nullptr, true);

            g_pNewUISystem->Hide(SEASON3B::INTERFACE_FRIEND);

            SetCharacterClass(Hero);
            DeleteMount(&Hero->Object);
        }
        StopChaosCastleAmbienceOutsideEvent();

        StopEmpireGuardianAmbienceOutsideEvent();

        matchEvent::CreateEventMatch(gMapManager.WorldActive);

        UpdateMapEntryHeight(Hero, o);

        ShowMapWelcomeOutsideDoppelganger();
    }

    SocketClient->ToGameServer()->SendClientReadyAfterMapChange();

    g_dwLatestZoneMoving = GetTickCount();
    g_bWhileMovingZone   = FALSE;

    LoadingWorld = 30;

    MouseUpdateTime    = 0;
    MouseUpdateTimeMax = 6;

    HideInactiveEventOverlays();

    g_pNewUISystem->HideAll();

    CreatePetDarkSpirit_Now(Hero);
    CreateEffect(BITMAP_MAGIC + 2, o->Position, o->Angle, o->Light, 0, o);

    o->Alpha    = 0.f;
    EnableEvent = 0;  //USE_EVENT_ELDORADO

    ClearMapInteractionTargets();
}

BOOL ReceiveTeleport(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();

    auto Data       = (LPPRECEIVE_TELEPORT_POSITION)ReceiveBuffer;
    if (gMapManager.WorldActive != Data->Map) Network::Chronicle::Journal().Reset();
    Hero->PositionX = Data->PositionX;
    Hero->PositionY = Data->PositionY;

    Hero->JumpTime = 0;

    OBJECT* o      = &Hero->Object;
    o->Position[0] = ((float)(Hero->PositionX) + 0.5f) * TERRAIN_SCALE;
    o->Position[1] = ((float)(Hero->PositionY) + 0.5f) * TERRAIN_SCALE;

    UpdateMapEntryHeight(Hero, o);

    CloseCursedTempleOnMapExit(Data->Map);

    int iEtcPart = Hero->EtcPart;

    o->Angle[2] = ((float)(Data->Angle) - 1.f) * 45.f;
    if (Data->Flag == 0)
    {
        CreateTeleportEnd(o);
    }
    else
    {
        RefreshWorldAfterTeleport(Data, o);
    }

    MUHelper::g_MuHelper.TriggerStop();

    Hero->Movement = false;
    SetPlayerStop(Hero);

    if (Data->Flag)
        g_pUIMapName->ShowMapName();  // rozy

    CreateMyGensInfluenceGroundEffect();

    if (gMapManager.InBattleCastle() && battleCastle::IsBattleCastleStart())
    {
        Hero->EtcPart = iEtcPart;
    }

    bool skillTeleport = false;
    if (auto* state = HeroCombatFeedback())
    {
        const auto now = SDL_GetTicks();
        const auto phrase = state->OwnTeleport(Data->PositionX, Data->PositionY, Data->Map, now);
        state->Reset();
        skillTeleport = phrase.count != 0;
        PlayCombatPhrase(phrase, now);
    }
    if (!skillTeleport)
        ControllerCue(Cue::Teleported);
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x1C [ReceiveTeleport(%d)]", Data->Flag);

    return (TRUE);
}

void ReceiveEquipment(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PRECEIVE_EQUIPMENT_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    int Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;
    ReadEquipmentExtended(Index, 0, Data->Equipment);
}

static void ApplyChangedArmorPart(CHARACTER* c, const PCHANGE_CHARACTER_EXTENDED* Data,
                                  int itemType, int bodyPart, int skinModel)
{
    auto& armor = c->BodyPart[bodyPart];
    if (Data->ItemGroup == 0xFF)
    {
        armor.Type = skinModel + c->SkinIndex;
        armor.Level = 0;
        armor.ExcellentFlags = 0;
        armor.AncientDiscriminator = 0;
        return;
    }
    armor.Type = MODEL_ITEM + itemType;
    armor.Level = Data->ItemLevel;
    armor.ExcellentFlags = Data->ExcellentFlags;
    armor.AncientDiscriminator = Data->AncientDiscriminator;
}

static void ApplyChangedHelperModel(CHARACTER* c, const PCHANGE_CHARACTER_EXTENDED* Data, int Type)
{
    auto* o = &c->Object;
    if (Data->ItemGroup == 0xFF)
    {
        c->Helper.Type = -1;
        DeleteMount(o);
        ThePetProcess().DeletePet(c, c->Helper.Type, true);
    }
    else
    {
        c->Helper.Type  = MODEL_ITEM + Type;
        c->Helper.Level = 0;
        switch (Type)
        {
            case ITEM_HELPER:
                CreateMount(MODEL_HELPER, o->Position, o);
                break;
            case ITEM_HORN_OF_UNIRIA:
                CreateMount(MODEL_UNICON, o->Position, o);
                break;
            case ITEM_HORN_OF_DINORANT:
                CreateMount(MODEL_PEGASUS, o->Position, o);
                break;
            case ITEM_DARK_HORSE_ITEM:
                CreateMount(MODEL_DARK_HORSE, o->Position, o);
                break;
            case ITEM_HORN_OF_FENRIR:
                c->Helper.ExcellentFlags = Data->ExcellentFlags;
                if (Data->ExcellentFlags == 0x01)
                {
                    CreateMount(MODEL_FENRIR_BLACK, o->Position, o);
                }
                else if (Data->ExcellentFlags == 0x02)
                {
                    CreateMount(MODEL_FENRIR_BLUE, o->Position, o);
                }
                else if (Data->ExcellentFlags == 0x04)
                {
                    CreateMount(MODEL_FENRIR_GOLD, o->Position, o);
                }
                else
                {
                    CreateMount(MODEL_FENRIR_RED, o->Position, o);
                }
                break;
            case ITEM_DEMON:
            case ITEM_SPIRIT_OF_GUARDIAN: {
                {
                    ThePetProcess().CreatePet(Type, c->Helper.Type, o->Position, c);
                }
            }
            break;
            case ITEM_PET_RUDOLF:
                ThePetProcess().CreatePet(Type, c->Helper.Type, o->Position, c);
                break;
            case ITEM_PET_PANDA:
                ThePetProcess().CreatePet(Type, c->Helper.Type, o->Position, c);
                break;
            case ITEM_PET_UNICORN:
                ThePetProcess().CreatePet(Type, c->Helper.Type, o->Position, c);
                break;
            case ITEM_PET_SKELETON:
                ThePetProcess().CreatePet(Type, c->Helper.Type, o->Position, c);
                break;
        }
    }
}

static void ApplyChangedWingModel(CHARACTER* c, const PCHANGE_CHARACTER_EXTENDED* Data, int Type)
{
    auto* o = &c->Object;
    if (Data->ItemGroup == 0xFF)
    {
        if (c->Wing.Type == MODEL_WING_OF_RUIN || c->Wing.Type == MODEL_CAPE_OF_LORD ||
            c->Wing.Type == MODEL_WING + 130 || c->Wing.Type == MODEL_CAPE_OF_FIGHTER ||
            c->Wing.Type == MODEL_CAPE_OF_OVERRULE || c->Wing.Type == MODEL_WING + 135 ||
            c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
        {
            DeleteCloth(c, o);
        }
        c->Wing.Type = -1;
    }
    else
    {
        c->Wing.Type  = MODEL_ITEM + Type;
        c->Wing.Level = 0;
        if (c->Wing.Type == MODEL_WING_OF_RUIN || c->Wing.Type == MODEL_CAPE_OF_LORD ||
            c->Wing.Type == MODEL_WING + 130 || c->Wing.Type == MODEL_CAPE_OF_FIGHTER ||
            c->Wing.Type == MODEL_CAPE_OF_OVERRULE || c->Wing.Type == MODEL_WING + 135 ||
            c->Wing.Type == MODEL_CAPE_OF_EMPEROR)
        {
            DeleteCloth(c, o);
        }
    }
}

static void ApplyReceivedEquipmentAppearance(CHARACTER* c, const PCHANGE_CHARACTER_EXTENDED* Data, int Type)
{
    switch (Data->ItemSlot)
    {
        case 0:
            if (Data->ItemGroup == 0xFF)
            {
                c->Weapon[0].Type           = -1;
                c->Weapon[0].ExcellentFlags = 0;
            }
            else
            {
                c->Weapon[0].Type           = MODEL_ITEM + Type;
                c->Weapon[0].Level          = Data->ItemLevel;
                c->Weapon[0].ExcellentFlags = Data->ExcellentFlags;
            }
            break;
        case 1:
            if (Data->ItemGroup == 0xFF)
            {
                c->Weapon[1].Type           = -1;
                c->Weapon[1].ExcellentFlags = 0;
                DeletePet(c);
            }
            else
            {
                c->Weapon[1].Type           = MODEL_ITEM + Type;
                c->Weapon[1].Level          = Data->ItemLevel;
                c->Weapon[1].ExcellentFlags = Data->ExcellentFlags;
                CreatePetDarkSpirit_Now(c);
                g_SummonSystem.RemoveEquipEffects(c);
            }
            break;
        case 2:
            ApplyChangedArmorPart(c, Data, Type, BODYPART_HELM, MODEL_BODY_HELM);
            break;
        case 3:
            ApplyChangedArmorPart(c, Data, Type, BODYPART_ARMOR, MODEL_BODY_ARMOR);
            break;
        case 4:
            ApplyChangedArmorPart(c, Data, Type, BODYPART_PANTS, MODEL_BODY_PANTS);
            break;
        case 5:
            ApplyChangedArmorPart(c, Data, Type, BODYPART_GLOVES, MODEL_BODY_GLOVES);
            break;
        case 6:
            ApplyChangedArmorPart(c, Data, Type, BODYPART_BOOTS, MODEL_BODY_BOOTS);
            break;
        case 7:
            ApplyChangedWingModel(c, Data, Type);
            break;
        case 8:
            ApplyChangedHelperModel(c, Data, Type);
            break;
    }
}

void ReceiveChangePlayer(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PCHANGE_CHARACTER_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    int Key   = Data->Key;
    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
        return;

    CHARACTER* c = &CharactersClient[Index];

    int Type = ((Data->ItemGroup & 0xF) * MAX_ITEM_INDEX) | Data->ItemNumber;

    g_ConsoleDebug->Write(
        MCD_RECEIVE,
        L"0x25 ReceiveChangePlayer Key(0x%04X) Item Slot(0x%02X) Group(0x%02X) Number(0x%04X) Level(0x%02X)", Data->Key,
        Data->ItemSlot, Data->ItemGroup, Data->ItemNumber, Data->ItemLevel);

    ApplyReceivedEquipmentAppearance(c, Data, Type);

    c->ExtendState = Data->IsAncientSetComplete > 0;

    ChangeChaosCastleUnit(c);

    SetCharacterScale(c);
}



static void ApplyPlayerViewportPose(CHARACTER* c, BYTE flags)
{
    auto* o = &c->Object;
    switch (flags & 0x07)
    {
        case 1:
            CreateTeleportEnd(o);

            break;
        case 2:
            if (!gCharacterManager.IsFemale(c->Class))
                SetAction(o, PLAYER_SIT1);
            else
                SetAction(o, PLAYER_SIT_FEMALE1);
            break;
        case 3:
            if (!gCharacterManager.IsFemale(c->Class))
                SetAction(o, PLAYER_POSE1);
            else
                SetAction(o, PLAYER_POSE_FEMALE1);
            break;
        case 4:
            if (!gCharacterManager.IsFemale(c->Class))
                SetAction(o, PLAYER_HEALING1);
            else
                SetAction(o, PLAYER_HEALING_FEMALE1);
            break;
    }
}

static void ApplyPlayerViewportBuffs(CHARACTER* character, std::span<const BYTE> buffs)
{
    auto* object = &character->Object;
    for (const auto wireBuff : buffs)
    {
        const auto buff = static_cast<eBuffState>(wireBuff);
        RegisterBuff(buff, object);
        battleCastle::SettingBattleFormation(character, buff);
        g_ConsoleDebug->Write(MCD_RECEIVE, L"ID : %ls, Buff : %d", character->ID, static_cast<int>(buff));
    }
}

static void ApplyPlayerViewportArrival(CHARACTER* c, OBJECT* o, int CreateFlag, const PCREATE_CHARACTER_EXTENDED* Data)
{
    if (CreateFlag)
    {
        c->Object.Position[0] = ((c->PositionX) + 0.5f) * TERRAIN_SCALE;
        c->Object.Position[1] = ((c->PositionY) + 0.5f) * TERRAIN_SCALE;
        CreateEffect(BITMAP_MAGIC + 2, o->Position, o->Angle, o->Light, 0, o);
        c->Object.Alpha = 0.f;
    }
    else if (PathFinding2(c->PositionX, c->PositionY, Data->TargetX, Data->TargetY, &c->Path))
    {
        c->Movement = true;
    }

    if (gMapManager.InHellas())
    {
        CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 8, o, 20.f);
    }
}

void ReceiveCreatePlayerViewportExtended(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PCREATE_CHARACTER_EXTENDED>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    WORD Key        = Data->Key;
    int  CreateFlag = (Key >> 15);
    Key &= 0x7FFF;

    CHARACTER* c = CreateCharacter(Key, MODEL_PLAYER, Data->PositionX, Data->PositionY, 0);
    if (c == nullptr)
    {
        return;
    }
    memset(c->ID, 0, sizeof c->ID);
    CMultiLanguage::ConvertFromUtf8(c->ID, Data->ID, MAX_USERNAME_SIZE);
    OBJECT* o = &c->Object;

    c->Class           = gCharacterManager.ChangeServerClassTypeToClientClassType(Data->Class);
    c->SkinIndex       = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin            = 0;
    c->AttackSpeed     = Data->AttackSpeed;
    c->MagicSpeed      = Data->MagicSpeed;
    c->PK              = Data->RotationAndHeroState & 0xf;
    c->Object.Angle[2] = ((float)(Data->RotationAndHeroState >> 4) - 1.f) * 45.f;
    o->Kind            = KIND_PLAYER;
    o->Type            = MODEL_PLAYER;
    c->PositionX       = Data->PositionX;
    c->PositionY       = Data->PositionY;
    c->TargetX         = Data->TargetX;
    c->TargetY         = Data->TargetY;
    ApplyPlayerViewportPose(c, Data->Flags);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"(RCPV)ID : %ls | sX : %d | sY : %d | tX : %d | tY : %d", c->ID, c->PositionX,
                          c->PositionY, c->TargetX, c->TargetY);

    ApplyPlayerViewportArrival(c, o, CreateFlag, Data);

    int Index = FindCharacterIndex(Key);
    if (Index >= 0 && Index < MAX_CHARACTERS_CLIENT)
    {
        ReadEquipmentExtended(Index, Data->Flags, Data->Equipment);
    }

    if (Data->s_BuffCount > 0 && ReceiveBuffer.size() > sizeof(PCREATE_CHARACTER_EXTENDED))
    {
        const size_t availableBuffs = ReceiveBuffer.size() - sizeof(PCREATE_CHARACTER_EXTENDED);
        const size_t buffCount      = std::min<size_t>(Data->s_BuffCount, availableBuffs);
        auto         buffs          = ReceiveBuffer.subspan(sizeof(PCREATE_CHARACTER_EXTENDED), buffCount);

        ApplyPlayerViewportBuffs(c, buffs);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x12 [ReceiveCreatePlayerViewportExtended]");
}

static void SetTransformedViewportMotionAndEquipment(
    const PCREATE_TRANSFORM_EXTENDED* Data2, CHARACTER* c, WORD Key, int CreateFlag)
{
    auto* o = &c->Object;
    c->PositionX       = Data2->PositionX;
    c->PositionY       = Data2->PositionY;
    c->TargetX         = Data2->PositionX;
    c->TargetY         = Data2->PositionY;
    c->Object.Angle[2] = ((float)(Data2->Path >> 4) - 1.f) * 45.f;

    if (CreateFlag)
    {
        c->Object.Position[0] = ((c->PositionX) + 0.5f) * TERRAIN_SCALE;
        c->Object.Position[1] = ((c->PositionY) + 0.5f) * TERRAIN_SCALE;
        c->Object.Alpha       = 0.f;
        CreateEffect(MODEL_MAGIC_CIRCLE1, o->Position, o->Angle, o->Light, 0, o);
        CreateParticle(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light, 2, 1.f, o);
    }
    else if (PathFinding2((c->PositionX), (c->PositionY), Data2->TargetX, Data2->TargetY, &c->Path))
    {
        c->Movement = true;
    }

    memset(c->ID, 0, sizeof(c->ID));
    CMultiLanguage::ConvertFromUtf8(c->ID, Data2->ID, MAX_USERNAME_SIZE);

    int extIndex = FindCharacterIndex(Key);
    if (extIndex >= 0 && extIndex < MAX_CHARACTERS_CLIENT)
    {
        ChangeCharacterExt(extIndex, const_cast<BYTE*>(Data2->Equipment));
    }
}

static bool ApplyTransformedViewportEntry(const PCREATE_TRANSFORM_EXTENDED* Data2, std::span<const BYTE> buffSpan)
{
    WORD Key        = ((WORD)(Data2->KeyH) << 8) + Data2->KeyL;
    int  CreateFlag = (Key >> 15);
    Key &= 0x7FFF;

    wchar_t characterName[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(characterName, Data2->ID, MAX_USERNAME_SIZE);

    int iIndex = FindCharacterIndex(Key);

    short sBackUpGuildMarkIndex        = -1;
    BYTE  byBackUpGuildStatus          = 0;
    BYTE  byBackUpGuildType            = 0;
    BYTE  byBackUpGuildRelationShip    = 0;
    BYTE  byBackUpGuildMasterKillCount = 0;
    BYTE  byEtcPart                    = 0;
    BYTE  byBackupCtlcode              = 0;

    if (iIndex >= 0 && iIndex < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* pCha              = &CharactersClient[iIndex];
        sBackUpGuildMarkIndex        = pCha->GuildMarkIndex;
        byBackUpGuildStatus          = pCha->GuildStatus;
        byBackUpGuildType            = pCha->GuildType;
        byBackUpGuildRelationShip    = pCha->GuildRelationShip;
        byBackUpGuildMasterKillCount = pCha->GuildMasterKillCount;
        byEtcPart                    = pCha->EtcPart;
        byBackupCtlcode              = pCha->CtlCode;
    }

    if (FindText(characterName, L"webzen"))
        return true;

    auto Class = gCharacterManager.ChangeServerClassTypeToClientClassType(Data2->Class);

    auto Type = (EMonsterType)(((WORD)(Data2->TypeH) << 8) + Data2->TypeL);

    CHARACTER* c = CreateMonster(Type, Data2->PositionX, Data2->PositionY, Key);
    if (c == nullptr)
        return false;
    OBJECT* o = &c->Object;

    if (c->MonsterIndex == MONSTER_GIANT)
    {
        o->Scale = 0.8f;
    }

    if (Type == MONSTER_JACK_OLANTERN)
    {
        DeleteCloth(c, o);
    }

    if (Type == MONSTER_MU_ALLIES || Type == MONSTER_ILLUSION_SORCERER)
    {
        DeleteCloth(c, o);
    }

    DeleteCloth(c, o);

    c->GuildMarkIndex       = sBackUpGuildMarkIndex;
    c->GuildStatus          = byBackUpGuildStatus;
    c->GuildType            = byBackUpGuildType;
    c->GuildRelationShip    = byBackUpGuildRelationShip;
    c->GuildMasterKillCount = byBackUpGuildMasterKillCount;
    c->EtcPart              = byEtcPart;
    c->CtlCode              = byBackupCtlcode;
    c->Class                = Class;
    c->SkinIndex            = gCharacterManager.GetSkinModelIndex(c->Class);
    c->PK                   = Data2->Path & 0xf;
    o->Kind                 = KIND_PLAYER;
    c->Change               = true;


    ApplyPlayerViewportBuffs(c, buffSpan);

    SetTransformedViewportMotionAndEquipment(Data2, c, Key, CreateFlag);
    return true;
}

void ReceiveCreateTransformViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer, "ReceiveCreateTransformViewport");
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    int          Offset        = sizeof(PWHEADER_DEFAULT_WORD);
    const size_t baseEntrySize = offsetof(PCREATE_TRANSFORM_EXTENDED, s_BuffEffectState);

    for (int i = 0; i < Data->Value; i++)
    {
        if (Offset < 0 || static_cast<size_t>(Offset) + baseEntrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto*  Data2     = reinterpret_cast<const PCREATE_TRANSFORM_EXTENDED*>(ReceiveBuffer.data() + Offset);
        const size_t buffCount = Data2->s_BuffCount;
        const size_t entrySize = baseEntrySize + buffCount;
        if (static_cast<size_t>(Offset) + entrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto buffSpan = ReceiveBuffer.subspan(static_cast<size_t>(Offset) + baseEntrySize, buffCount);
        if (!ApplyTransformedViewportEntry(Data2, buffSpan))
            break;

        Offset += static_cast<int>(entrySize);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x45 [ReceiveCreateTransformViewport(%d)]", Data->Value);
}

static void AppearCrywolfMonster(CHARACTER* c)
{
    if (g_Direction.m_CMVP.m_iCryWolfState == CRYWOLF_STATE_READY)
        c->Object.Alpha = 1.0f;
    else
    {
        c->Object.Alpha = 0.f;

        vec3_t vPos;
        Vector(c->Object.Position[0] + 20.0f, c->Object.Position[1] + 20.0f, c->Object.Position[2], vPos);

        CreateJoint(BITMAP_JOINT_THUNDER + 1, vPos, vPos, c->Object.Angle, 7, nullptr, 60.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, vPos, vPos, c->Object.Angle, 7, nullptr, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, vPos, vPos, c->Object.Angle, 7, nullptr, 50.f + rand() % 10);
        CreateJoint(BITMAP_JOINT_THUNDER + 1, vPos, vPos, c->Object.Angle, 7, nullptr, 60.f + rand() % 10);

        CreateParticle(BITMAP_SMOKE + 4, c->Object.Position, c->Object.Angle, c->Object.Light, 1, 5.0f);
        CreateParticle(BITMAP_SMOKE + 4, c->Object.Position, c->Object.Angle, c->Object.Light, 1, 5.0f);
        CreateParticle(BITMAP_SMOKE + 4, c->Object.Position, c->Object.Angle, c->Object.Light, 1, 5.0f);

        Vector(c->Object.Position[0], c->Object.Position[1], c->Object.Position[2] + 120.0f, vPos);
        CreateJoint(BITMAP_JOINT_THUNDER, c->Object.Position, vPos, c->Object.Angle, 17);
        CreateJoint(BITMAP_JOINT_THUNDER, c->Object.Position, vPos, c->Object.Angle, 17);
        CreateJoint(BITMAP_JOINT_THUNDER, c->Object.Position, vPos, c->Object.Angle, 17);
        CreateJoint(BITMAP_JOINT_THUNDER, c->Object.Position, vPos, c->Object.Angle, 17);
    }
}

void AppearMonster(CHARACTER* c)
{
    OBJECT* o = &c->Object;
    switch (c->MonsterIndex)
    {
        case MONSTER_GOLDEN_DRAGON:
            SetAction(o, MONSTER01_STOP2);
            o->PriorAction  = MONSTER01_STOP2;
            c->Object.Alpha = 1.f;
            PlayBuffer(SOUND_MONSTER_BULLATTACK1);
            break;
        case MONSTER_ASSASSIN:
            SetAction(o, MONSTER01_STOP2);
            o->PriorAction  = MONSTER01_STOP2;
            c->Object.Alpha = 1.f;
            PlayBuffer(SOUND_ASSASSIN);
            break;
        case MONSTER_GOLDEN_TITAN:
        case MONSTER_GOLDEN_SOLDIER:
            c->Appear = 60;
            SetAction(o, MONSTER01_STOP2);
            o->PriorAction  = MONSTER01_STOP2;
            c->Object.Alpha = 1.f;
            //PlayBuffer(SOUND_ASSASSIN);
            break;
        case MONSTER_CHIEF_SKELETON_ARCHER_1:
        case MONSTER_CHIEF_SKELETON_ARCHER_2:
        case MONSTER_CHIEF_SKELETON_ARCHER_3:
        case MONSTER_CHIEF_SKELETON_ARCHER_4:
        case MONSTER_CHIEF_SKELETON_ARCHER_5:
        case MONSTER_CHIEF_SKELETON_ARCHER_6:
            PlayBuffer(SOUND_MONSTER_ORCCAPATTACK1);
            break;
        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF:
        case MONSTER_SORAM:
        case MONSTER_BALRAM:
        case MONSTER_DEATH_SPIRIT: {
            AppearCrywolfMonster(c);
        }
        break;
        case MONSTER_MAYA_HAND_LEFT:
        case MONSTER_MAYA_HAND_RIGHT: {
            SetAction(o, MONSTER01_APEAR);
            c->Object.Alpha = 0.f;
        }
        break;
        default:
            if (o->Type == MODEL_PLAYER)
            {
                SetAction(o, PLAYER_COME_UP);
                o->PriorAction  = PLAYER_COME_UP;
                c->Object.Alpha = 1.f;
            }
            else
            {
                c->Object.Alpha = 0.f;
            }
            break;
    }
}

static void SetMonsterViewportFacing(CHARACTER* c, BYTE path)
{
    auto* o = &c->Object;
    float fAngle = 45.0f;
    if (o->Type == MODEL_BALLISTA)
    {
        if (c->PositionY == 90)
            fAngle = 0.0f;
        if (c->PositionX == 62)
            fAngle = -135.0f;
        if (c->PositionX == 183)
            fAngle = 90.0f;
    }
    else if (o->Type == MODEL_KANTURU2ND_ENTER_NPC)
    {
        o->m_fEdgeScale = 1.0f;
        fAngle          = 90.f;
    }

    c->Object.Angle[2] = ((float)(path >> 4) - 1.f) * fAngle;

    if (o->Type >= MODEL_LITTLESANTA + 1 && o->Type <= MODEL_LITTLESANTA + 4)
    {
        c->Object.Angle[2] = 90.f;
    }
    else if (o->Type >= MODEL_LITTLESANTA + 6 && o->Type <= MODEL_LITTLESANTA + 7)
    {
        c->Object.Angle[2] = 90.f;
    }
    else if (o->Type == MODEL_XMAS2008_SANTA_NPC)
    {
        c->Object.Angle[2] = 20.f;
    }
    else if (o->Type == MODEL_UNITEDMARKETPLACE_JULIA)
    {

        c->Object.Angle[2] = 49.0f;

    }
}

static void ApplyMonsterViewportMotion(
    const PCREATE_MONSTER* Data2, CHARACTER* c, WORD Key, int CreateFlag, int TeleportFlag)
{
    auto* o = &c->Object;
    if (gMapManager.InBattleCastle() && c->MonsterIndex == MONSTER_CASTLE_GATE1)
    {
        if (g_isCharacterBuff((&c->Object), eBuff_CastleGateIsOpen))
        {
            SetAction(&c->Object, 1);
            battleCastle::SetCastleGate_Attribute(Data2->PositionX, Data2->PositionY, 0);
        }
        else
        {
            SetAction(&c->Object, 0);
            battleCastle::SetCastleGate_Attribute(Data2->PositionX, Data2->PositionY, 1);
        }
    }
    if (CreateFlag)
    {
        AppearMonster(c);
    }
    else if (gMapManager.WorldActive == WD_39KANTURU_3RD && o->Type == MODEL_DARK_SKULL_SOLDIER_5 && TeleportFlag)
    {
        vec3_t Light;
        Vector(1.0f, 1.0f, 1.0f, Light);
        o->AlphaTarget = 1.f;
        CreateEffect(BITMAP_SPARK + 1, o->Position, o->Angle, Light);
        CreateEffect(BITMAP_SPARK + 1, o->Position, o->Angle, Light);
        PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_TELE);
    }

    int iDefaultWall = TW_CHARACTER;

    if (gMapManager.WorldActive >= WD_65DOPPLEGANGER1 && gMapManager.WorldActive <= WD_68DOPPLEGANGER4 &&
        Key != HeroKey)
    {
        iDefaultWall = TW_NOMOVE;
    }

    if (PathFinding2(c->PositionX, c->PositionY, Data2->TargetX, Data2->TargetY, &c->Path, 0.0f, iDefaultWall))
    {
        c->Movement = true;
    }
    else
    {
        c->Movement = false;
    }
}

static bool ApplyMonsterViewportEntry(const PCREATE_MONSTER* Data2, std::span<const BYTE> buffSpan)
{
    WORD Key = ((WORD)(Data2->KeyH) << 8) + Data2->KeyL;

    BYTE bMyMob      = (Data2->TypeH) & 0x80;
    BYTE byBuildTime = (Data2->TypeH & 0x70) >> 4;
    auto Type        = (EMonsterType)(((WORD)(Data2->TypeH & 0x03) << 8) + Data2->TypeL);

    int CreateFlag   = (Key >> 15);
    int TeleportFlag = (Data2->KeyH & 0x40) >> 6;

    Key &= 0x7FFF;
    CHARACTER* c = CreateMonster(Type, Data2->PositionX, Data2->PositionY, Key);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x13 [ReceiveCreateMonsterViewport(Type : %d | Key : %d)]", Type, Key);

    if (c == nullptr)
        return false;

    OBJECT* o = &c->Object;
    if (IsMonster(c))
    {
        MUHelper::g_MuHelper.AddTarget(Key, false);
    }


    for (size_t j = 0; j < buffSpan.size(); ++j)
    {
        RegisterBuff(static_cast<eBuffState>(buffSpan[j]), o);

        g_ConsoleDebug->Write(MCD_RECEIVE, L"ID : %ls, Buff : %d", c->ID, static_cast<int>(buffSpan[j]));
    }

    SetMonsterViewportFacing(c, Data2->Path);

    c->PositionX = Data2->PositionX;
    c->PositionY = Data2->PositionY;
    c->TargetX   = Data2->PositionX;
    c->TargetY   = Data2->PositionY;

    c->m_byFriend    = bMyMob;
    o->m_byBuildTime = byBuildTime;

    ApplyMonsterViewportMotion(Data2, c, Key, CreateFlag, TeleportFlag);
    return true;
}

void ReceiveCreateMonsterViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer, "ReceiveCreateMonsterViewport");
    if (Data == nullptr)
    {
        return;
    }

    int          Offset        = sizeof(PWHEADER_DEFAULT_WORD);
    const size_t baseEntrySize = offsetof(PCREATE_MONSTER, s_BuffEffectState);
    for (int i = 0; i < Data->Value; i++)
    {
        if (Offset < 0 || static_cast<size_t>(Offset) + baseEntrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto*  Data2     = reinterpret_cast<const PCREATE_MONSTER*>(ReceiveBuffer.data() + Offset);
        const size_t buffCount = Data2->s_BuffCount;
        const size_t entrySize = baseEntrySize + buffCount;
        if (static_cast<size_t>(Offset) + entrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto buffSpan = ReceiveBuffer.subspan(static_cast<size_t>(Offset) + baseEntrySize, buffCount);
        if (!ApplyMonsterViewportEntry(Data2, buffSpan))
            break;

        Offset += static_cast<int>(entrySize);
    }
}

static void ApplySummonedViewportMotion(
    const PCREATE_SUMMON* Data2, CHARACTER* c, EMonsterType Type, int CreateFlag)
{
    auto* o = &c->Object;
    if (CreateFlag)
    {
        AppearMonster(c);
        CreateEffect(MODEL_MAGIC_CIRCLE1, o->Position, o->Angle, o->Light, 0, o);
        CreateParticle(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light, 2, 1.f, o);
        if (Type >= 152 && Type <= 158)
        {
            o->PriorAnimationFrame = 0.f;
            o->AnimationFrame      = 0.f;
            PlayBuffer(SOUND_CHAOS_FALLING_STONE);
        }
    }
    else if (PathFinding2(c->PositionX, c->PositionY, Data2->TargetX, Data2->TargetY, &c->Path))
    {
        c->Movement = true;
    }
}

static bool ApplySummonedViewportEntry(const PCREATE_SUMMON* Data2, std::span<const BYTE> buffSpan)
{
    WORD Key        = ((WORD)(Data2->KeyH) << 8) + Data2->KeyL;
    auto Type       = (EMonsterType)(((WORD)(Data2->TypeH) << 8) + Data2->TypeL);
    int  CreateFlag = (Key >> 15);
    Key &= 0x7FFF;

    CHARACTER* c;

    if (Type >= MONSTER_GATE_TO_KALIMA_1 && Type <= MONSTER_GATE_TO_KALIMA_7)
    {
        c = CreateHellGate(const_cast<char*>(Data2->ID), Key, Type, Data2->PositionX, Data2->PositionY, CreateFlag);
    }
    else
    {
        c = CreateMonster(Type, Data2->PositionX, Data2->PositionY, Key);
    }

    if (c == nullptr)
        return false;

    OBJECT* o = &c->Object;


    for (size_t j = 0; j < buffSpan.size(); ++j)
    {
        RegisterBuff(static_cast<eBuffState>(buffSpan[j]), o);
    }

    c->Object.Angle[2] = ((float)(Data2->Path >> 4) - 1.f) * 45.f;
    c->PositionX       = Data2->PositionX;
    c->PositionY       = Data2->PositionY;
    c->TargetX         = Data2->PositionX;
    c->TargetY         = Data2->PositionY;
    o->Kind            = KIND_PLAYER;
    c->PK              = Data2->Path & 0xf;

    if (c->PK >= PVP_MURDERER2)
        c->Level = 1;

    if (Type < 152 || Type > 158)
    {
        wchar_t Temp[MAX_USERNAME_SIZE + 1]{};
        AppendWideTrunc(c->ID, I18N::Game::Of);
        CMultiLanguage::ConvertFromUtf8(Temp, Data2->ID, MAX_USERNAME_SIZE);
        AppendWideTrunc(c->ID, Temp);

        memset(c->OwnerID, 0, sizeof(c->OwnerID));
        CMultiLanguage::ConvertFromUtf8(c->OwnerID, Data2->ID, MAX_USERNAME_SIZE);
    }

    ApplySummonedViewportMotion(Data2, c, Type, CreateFlag);
    return true;
}

void ReceiveCreateSummonViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer, "ReceiveCreateSummonViewport");
    if (Data == nullptr)
    {
        return;
    }

    int          Offset        = sizeof(PWHEADER_DEFAULT_WORD);
    const size_t baseEntrySize = offsetof(PCREATE_SUMMON, s_BuffEffectState);
    for (int i = 0; i < Data->Value; i++)
    {
        if (Offset < 0 || static_cast<size_t>(Offset) + baseEntrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto*  Data2     = reinterpret_cast<const PCREATE_SUMMON*>(ReceiveBuffer.data() + Offset);
        const size_t buffCount = Data2->s_BuffCount;
        const size_t entrySize = baseEntrySize + buffCount;
        if (static_cast<size_t>(Offset) + entrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto buffSpan = ReceiveBuffer.subspan(static_cast<size_t>(Offset) + baseEntrySize, buffCount);
        if (!ApplySummonedViewportEntry(Data2, buffSpan))
            break;

        Offset += static_cast<int>(entrySize);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x1F [ReceiveCreateSummonViewport(%d)]", Data->Value);
}

void ReceiveDeleteCharacterViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PHEADER_DEFAULT>(ReceiveBuffer, "ReceiveDeleteCharacterViewport");
    if (Data == nullptr)
    {
        return;
    }

    int Offset = sizeof(PHEADER_DEFAULT);
    for (int i = 0; i < Data->Value; i++)
    {
        if (Offset < 0 || static_cast<size_t>(Offset) + sizeof(PDELETE_CHARACTER) > ReceiveBuffer.size())
        {
            break;
        }
        const auto* Data2 = reinterpret_cast<const PDELETE_CHARACTER*>(ReceiveBuffer.data() + Offset);

        if (Switch_Info != nullptr)
        {
            WORD Key = ((WORD)(Data2->KeyH) << 8) + Data2->KeyL;
            if (Key == FirstCrownSwitchNumber)
            {
                Switch_Info[0].Reset();
            }
            else
            {
                Switch_Info[1].Reset();
            }
        }

        int Key        = ((int)(Data2->KeyH) << 8) + Data2->KeyL;
        int DeleteFlag = (Key >> 15);
        (void)DeleteFlag;

        Key &= 0x7FFF;

        int iIndex = g_pPurchaseShopInventory->GetShopCharacterIndex();
        if (iIndex >= 0 && iIndex < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pCha = &CharactersClient[iIndex];
            if (pCha && pCha->Key == Key)
            {
                g_pNewUISystem->Hide(SEASON3B::INTERFACE_PURCHASESHOP_INVENTORY);
            }
        }

        iIndex = FindCharacterIndex(Key);
        if (iIndex >= 0 && iIndex < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pCha     = &CharactersClient[iIndex];
            int        buffSize = g_CharacterBuffSize((&pCha->Object));

            for (int k = buffSize - 1; k >= 0; --k)
            {
                UnRegisterBuff(g_CharacterBuff((&pCha->Object), k), &pCha->Object);
            }
        }

        DeleteCharacter(Key);
        CHARACTER* pPlayer = FindCharacterTagShopTitle(Key);
        if (pPlayer)
        {
            RemoveShopTitle(pPlayer);
        }

        Offset += sizeof(PDELETE_CHARACTER);
    }
}
