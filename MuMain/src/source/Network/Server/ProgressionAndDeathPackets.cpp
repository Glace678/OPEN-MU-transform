// 职责：经验、升级、加点与死亡。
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

static constexpr int64_t kInt64Max = std::numeric_limits<int64_t>::max();
static constexpr int64_t kInt64Min = std::numeric_limits<int64_t>::min();

uint64_t GetNormalLowerBound(const WORD level)
{
    if (level <= 1)
    {
        return 0;
    }

    const uint64_t priorLevel      = static_cast<uint64_t>(level - 1);
    uint64_t       priorExperience = (9ull + priorLevel) * priorLevel * priorLevel * 10ull;

    if (priorLevel > 255ull)
    {
        const uint64_t levelOverN = priorLevel - 255ull;
        priorExperience += (9ull + levelOverN) * levelOverN * levelOverN * 1000ull;
    }

    return priorExperience;
}

static int64_t SaturatingMasterExperienceAdd(const int64_t left, const int64_t right)
{
    if (right > 0 && left > kInt64Max - right)
    {
        return kInt64Max;
    }

    if (right < 0 && left < kInt64Min - right)
    {
        return kInt64Min;
    }

    return left + right;
}

static int64_t SaturatingMasterExperienceSubtract(const int64_t left, const int64_t right)
{
    if (right == kInt64Min)
    {
        return kInt64Max;
    }

    return SaturatingMasterExperienceAdd(left, -right);
}

static uint64_t MasterExperienceMagnitude(int64_t value)
{
    if (value >= 0)
        return static_cast<uint64_t>(value);
    if (value == kInt64Min)
        return uint64_t{1} << 63;

    return static_cast<uint64_t>(-value);
}

static int64_t SaturatingMasterExperienceMultiply(const int64_t left, const int64_t right)
{
    if (left == 0 || right == 0)
    {
        return static_cast<int64_t>(0);
    }

    const bool     isNegativeResult = (left < 0) != (right < 0);
    const uint64_t resultLimit      = isNegativeResult ? (uint64_t{1} << 63) : static_cast<uint64_t>(kInt64Max);
    const uint64_t leftMagnitude    = MasterExperienceMagnitude(left);
    const uint64_t rightMagnitude   = MasterExperienceMagnitude(right);

    if (leftMagnitude > resultLimit / rightMagnitude)
    {
        return isNegativeResult ? kInt64Min : kInt64Max;
    }

    return left * right;
}

static int64_t SaturatingMasterExperienceDivide(const int64_t numerator, const int64_t denominator)
{
    if (denominator == 0)
    {
        return numerator >= 0 ? kInt64Max : kInt64Min;
    }

    if (numerator == kInt64Min && denominator == -1)
    {
        return kInt64Max;
    }

    return numerator / denominator;
}


static int64_t WeightedMasterCurve(int64_t level, int64_t multiplier)
{
    const auto levelOffset = SaturatingMasterExperienceAdd(9, level);
    const auto term = SaturatingMasterExperienceMultiply(levelOffset, level);
    const auto quadraticTerm = SaturatingMasterExperienceMultiply(term, level);
    return SaturatingMasterExperienceMultiply(quadraticTerm, multiplier);
}

int64_t GetMasterLowerBound(const short masterLevel)
{
    const auto totalLevel = SaturatingMasterExperienceAdd(masterLevel, 400);
    const auto overLevel = SaturatingMasterExperienceSubtract(totalLevel, 255);
    const auto baseTerm = WeightedMasterCurve(totalLevel, 10);
    const auto overLevelTerm = WeightedMasterCurve(overLevel, 1000);
    const auto combinedExperience = SaturatingMasterExperienceAdd(baseTerm, overLevelTerm);
    const auto numerator = SaturatingMasterExperienceSubtract(combinedExperience, 3892250000ll);
    return SaturatingMasterExperienceDivide(numerator, 2);
}

uint64_t ClampToInterval(const uint64_t value, const uint64_t lower, uint64_t upper)
{
    if (upper < lower)
    {
        upper = lower;
    }

    if (value < lower)
    {
        return lower;
    }

    if (value > upper)
    {
        return upper;
    }

    return value;
}

int64_t ClampToInterval(const int64_t value, const int64_t lower, int64_t upper)
{
    if (upper < lower)
    {
        upper = lower;
    }

    if (value < lower)
    {
        return lower;
    }

    if (value > upper)
    {
        return upper;
    }

    return value;
}

static uint64_t SaturatingAddToUpper(const uint64_t current, const uint64_t add, uint64_t upper)
{
    if (upper < current)
    {
        upper = current;
    }

    const uint64_t remaining = upper - current;
    if (add >= remaining)
    {
        return upper;
    }

    return current + add;
}

static int64_t SaturatingAddToUpper(const int64_t current, const int64_t add, int64_t upper)
{
    if (upper < current)
    {
        upper = current;
    }

    const int64_t remaining = upper - current;
    if (add >= remaining)
    {
        return upper;
    }

    return current + add;
}

BOOL ReceiveDieExp(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    (void)bEncrypted;
    auto  Data    = (LPPRECEIVE_DIE)ReceiveBuffer;
    int   Key     = ((int)(Data->KeyH) << 8) + Data->KeyL;
    DWORD Exp     = ((DWORD)(Data->ExpH) << 8) + Data->ExpL;
    int   Damage  = ((int)(Data->DamageH) << 8) + Data->DamageL;
    int   Success = (Key >> 15);
    Key &= 0x7FFF;

    int Index = FindCharacterIndex(Key);
    if (Index >= 0 && Index < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* c = &CharactersClient[Index];
        OBJECT*    o = &c->Object;
        vec3_t     Light;
        Vector(1.f, 0.6f, 0.f, Light);
        if (Success)
        {
            SetPlayerDie(c);
            CreatePoint(o->Position, Damage, Light);
        }
        else
        {
            Hero->AttackFlag      = ATTACK_DIE;
            Hero->Damage          = Damage;
            Hero->TargetCharacter = Index;
            CreatePoint(o->Position, Damage, Light);
        }
        c->Dead     = 1;
        c->Movement = false;
    }

    if (gCharacterManager.IsMasterExperienceActive(CharacterAttribute->Class, CharacterAttribute->Level) == true)
    {
        g_pMainFrame->SetPreExp_Wide(Master_Level_Data.lMasterLevel_Experince);
        g_pMainFrame->SetGetExp_Wide(Exp);

        const auto lowerBound = GetMasterLowerBound(Master_Level_Data.nMLevel);
        const auto upperBound = Master_Level_Data.lNext_MasterLevel_Experince;
        const auto currentExperience =
            ClampToInterval(Master_Level_Data.lMasterLevel_Experince, lowerBound, upperBound);
        const auto addedExperience               = static_cast<int64_t>(Exp);
        Master_Level_Data.lMasterLevel_Experince = ClampToInterval(
            SaturatingAddToUpper(currentExperience, addedExperience, upperBound), lowerBound, upperBound);
    }
    else
    {
        g_pMainFrame->SetPreExp(CharacterAttribute->Experience);
        g_pMainFrame->SetGetExp(Exp);

        const auto lowerBound          = GetNormalLowerBound(CharacterAttribute->Level);
        const auto upperBound          = CharacterAttribute->NextExperience;
        const auto currentExperience   = ClampToInterval(CharacterAttribute->Experience, lowerBound, upperBound);
        const auto addedExperience     = static_cast<uint64_t>(Exp);
        CharacterAttribute->Experience = ClampToInterval(
            SaturatingAddToUpper(currentExperience, addedExperience, upperBound), lowerBound, upperBound);
    }

    if (Exp > 0)
    {
        wchar_t Text[100]{};
        if (gCharacterManager.IsMasterExperienceActive(CharacterAttribute->Class, CharacterAttribute->Level) == true)
        {
            mu_swprintf_trunc(Text, I18N::Game::MasterEXPAchievementD, Exp);
        }
        else
            mu_swprintf_trunc(Text, I18N::Game::ObtainedDExp, Exp);
        g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }

#ifdef CONSOLE_DEBUG
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x16 [ReceiveDieExp : %d]", Exp);
#endif  // CONSOLE_DEBUG

    return (TRUE);
}

static void ApplyLastHitPreview(LPPRECEIVE_EXP_EXTENDED Data)
{
    const auto damageOfLastHit = Data->DamageOfLastHit;
    const auto killerId = Data->KillerObjectId;
    const auto killedId = Data->KilledObjectId;
    int Index = FindCharacterIndex(killedId);
    if (Index >= 0 && Index < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* killedObject = &CharactersClient[Index];
        OBJECT*    o            = &killedObject->Object;
        vec3_t     Light;
        Vector(1.f, 0.6f, 0.f, Light);
        if (Hero != nullptr && Hero->Key == killerId)
        {
            Hero->AttackFlag      = ATTACK_DIE;
            Hero->Damage          = damageOfLastHit;
            Hero->TargetCharacter = Index;
        }
        else
        {
            SetPlayerDie(killedObject);
        }

        if (damageOfLastHit > 0)
        {
            CreatePoint(o->Position, damageOfLastHit, Light);
        }

        killedObject->Dead     = 1;
        killedObject->Movement = false;
    }
}

BOOL ReceiveDieExpLarge(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    (void)bEncrypted;
    auto Data = (LPPRECEIVE_EXP_EXTENDED)ReceiveBuffer;

    auto addedExperience = Data->AddedExperience;
    auto experienceType  = Data->ExperienceType;

    ApplyLastHitPreview(Data);

    switch (experienceType)
    {
        case eExperienceType_MaxLevelReached:
            // TODO: show message "You already reached maximum Level."
            g_pSystemLogBox->AddText(L"You already reached maximum Level.", SEASON3B::TYPE_SYSTEM_MESSAGE);
            return TRUE;
        case eExperienceType_MaxMasterLevelReached:
            // TODO: show message "You already reached maximum master Level."
            g_pSystemLogBox->AddText(L"You already reached maximum master Level.", SEASON3B::TYPE_SYSTEM_MESSAGE);
            return TRUE;
        case eExperienceType_MonsterLevelTooLowForMasterExperience:
            // TODO: You need to kill stronger monsters to gain master experience.
            g_pSystemLogBox->AddText(L"You need to kill stronger monsters to gain master experience.",
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);
            return TRUE;
    }

    if (addedExperience == 0)
    {
        return TRUE;
    }

    if (experienceType == eExperienceType_Master)
    {
        g_pMainFrame->SetPreExp_Wide(Master_Level_Data.lMasterLevel_Experince);
        g_pMainFrame->SetGetExp_Wide(addedExperience);

        const auto lowerBound = GetMasterLowerBound(Master_Level_Data.nMLevel);
        const auto upperBound = Master_Level_Data.lNext_MasterLevel_Experince;
        const auto currentExperience =
            ClampToInterval(Master_Level_Data.lMasterLevel_Experince, lowerBound, upperBound);
        Master_Level_Data.lMasterLevel_Experince =
            ClampToInterval(SaturatingAddToUpper(currentExperience, static_cast<int64_t>(addedExperience), upperBound),
                            lowerBound, upperBound);
    }
    else
    {
        g_pMainFrame->SetPreExp(CharacterAttribute->Experience);
        g_pMainFrame->SetGetExp(addedExperience);

        const auto lowerBound        = GetNormalLowerBound(CharacterAttribute->Level);
        const auto upperBound        = CharacterAttribute->NextExperience;
        const auto currentExperience = ClampToInterval(CharacterAttribute->Experience, lowerBound, upperBound);
        CharacterAttribute->Experience =
            ClampToInterval(SaturatingAddToUpper(currentExperience, static_cast<uint64_t>(addedExperience), upperBound),
                            lowerBound, upperBound);
    }

    if (addedExperience > 0)
    {
        wchar_t Text[100]{};

        if (experienceType == eExperienceType_Master)
        {
            mu_swprintf_trunc(Text, I18N::Game::MasterEXPAchievementD, addedExperience);
        }
        else
        {
            mu_swprintf_trunc(Text, I18N::Game::ObtainedDExp, addedExperience);
        }

        g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }

    return TRUE;
}

void FallingStartCharacter(CHARACTER* c, OBJECT* o)
{
    auto positionX = (BYTE)(o->Position[0] / TERRAIN_SCALE);
    auto positionY = (BYTE)(o->Position[1] / TERRAIN_SCALE);
    int  WallIndex = TERRAIN_INDEX_REPEAT(positionX, positionY);
    int  Wall      = TerrainWall[WallIndex] & TW_ACTION;

    o->m_bActionStart = false;

    if (gMapManager.InChaosCastle() == true && (TerrainWall[WallIndex] & TW_NOGROUND) == TW_NOGROUND)
    {
        c->StormTime      = 0;
        o->m_bActionStart = true;
        o->Gravity        = rand() % 10 + 10.f;
        o->Velocity -= rand() % 3 + 3.f;

        Vector(0.f, 0.f, 1.f, o->Direction);
        VectorCopy(o->Position, o->m_vDeadPosition);

        PlayBuffer(SOUND_CHAOS_FALLING);
    }
    else if (Wall == TW_ACTION)
    {
        c->StormTime      = 0;
        o->m_bActionStart = true;
        o->Gravity        = rand() % 10 + 10.f;
        o->Velocity       = rand() % 20 + 20.f;
        float angle       = rand() % 10 + 85.f;

        if ((TerrainWall[WallIndex + 1] & TW_NOGROUND) == TW_NOGROUND)
        {
            Vector(0.f, 0.f, -angle, o->m_vDownAngle);
        }
        else if ((TerrainWall[WallIndex - 1] & TW_NOGROUND) == TW_NOGROUND)
        {
            Vector(0.f, 0.f, angle, o->m_vDownAngle);
        }

        o->Angle[2] = o->m_vDownAngle[2];
        Vector(rand() % 6 + 8.f, -rand() % 2 + 13.f, 5.f, o->Direction);
        VectorCopy(o->Position, o->m_vDeadPosition);
    }

    if (c == Hero)
    {
        matchEvent::ClearMatchInfo();
    }
}

static void ApplyDeathAnimation(CHARACTER* c, OBJECT* o, WORD SkillType, LPPHEADER_DEFAULT_DIE Data)
{
    if (gMapManager.InBloodCastle() == true)
    {
        FallingStartCharacter(c, o);
    }
    else if (gMapManager.InChaosCastle() == true)
    {
        FallingStartCharacter(c, o);
    }
    else
    {
        if (c == Hero && g_PortalMgr.IsPortalUsable())
        {
            g_PortalMgr.SaveRevivePosition();
        }

        o->m_bActionStart = false;

        switch (SkillType)
        {
            case AT_SKILL_NOVA:
            case AT_SKILL_COMBO:
                o->m_bActionStart = true;
                c->StormTime      = 0;
                o->Velocity       = (rand() % 5 + 10.f) * 0.1f;
                o->m_bySkillCount = 0;

                Vector(0.f, rand() % 15 + 40.f, 0.f, o->Direction);
                VectorCopy(o->Position, o->m_vDeadPosition);
                break;
        }

        if (SkillType == AT_SKILL_NOVA || SkillType == AT_SKILL_COMBO)
        {
            int TKey   = ((int)(Data->TKeyH) << 8) + Data->TKeyL;
            int TIndex = FindCharacterIndex(TKey);
            if (TIndex >= 0 && TIndex < MAX_CHARACTERS_CLIENT)
            {
                CHARACTER* tc = &CharactersClient[TIndex];
                OBJECT*    to = &tc->Object;

                o->Angle[2] = CreateAngle2D(o->Position, to->Position);

                VectorCopy(o->Angle, o->HeadAngle);
            }
        }
    }
}

void ReceiveDie(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PHEADER_DEFAULT_DIE)))
        return;
    auto Data = (LPPHEADER_DEFAULT_DIE)ReceiveBuffer;

    int Key = ((int)(Data->KeyH) << 8) + Data->KeyL;

    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    CHARACTER* c = &CharactersClient[Index];
    OBJECT*    o = &c->Object;
    c->Dead      = 1;
    c->Movement  = false;

    WORD SkillType = ((int)(Data->MagicH) << 8) + Data->MagicL;

    c->m_byDieType = SkillType;

    ApplyDeathAnimation(c, o, SkillType, Data);

    if (c == Hero)
    {
        MUHelper::g_MuHelper.TriggerStop();
        if (auto* state = HeroCombatFeedback())
            state->Reset();
        PublishHaptic(Cue::Died);
    }
    else if (Hero != nullptr)
    {
        const int killerKey = (static_cast<int>(Data->TKeyH) << 8) | Data->TKeyL;
        if (const auto cue = Network::Server::KillFeedback(false, killerKey == HeroKey, IsMonster(c),
                                                           IsBossCueMonster(c->MonsterIndex)))
            ControllerCue(*cue);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x17 [ReceiveDie(%d)]", Key);
}

void ReceiveLevelUp(const BYTE* ReceiveBuffer, int Size)
{
    const auto oldLevel = CharacterAttribute->Level;
    if (Size >= sizeof(PRECEIVE_LEVEL_UP_EXTENDED))
    {
        auto Data                        = (LPPRECEIVE_LEVEL_UP_EXTENDED)ReceiveBuffer;
        CharacterAttribute->Level        = Data->Level;
        CharacterAttribute->LevelUpPoint = Data->LevelUpPoint;
        CharacterAttribute->LifeMax      = Data->MaxLife;
        CharacterAttribute->ManaMax      = Data->MaxMana;
        CharacterAttribute->Life         = Data->MaxLife;
        CharacterAttribute->Mana         = Data->MaxMana;

        // Character level changed, invalidate skill requirements cache
        gSkillManager.InvalidateSkillAttributeRequirementsCache();
        CharacterAttribute->ShieldMax      = Data->MaxShield;
        CharacterAttribute->SkillManaMax   = Data->SkillManaMax;
        CharacterAttribute->AddPoint       = Data->AddPoint;
        CharacterAttribute->MaxAddPoint    = Data->MaxAddPoint;
        CharacterAttribute->wMinusPoint    = Data->wMinusPoint;
        CharacterAttribute->wMaxMinusPoint = Data->wMaxMinusPoint;
    }
    else
    {
        auto Data                        = (LPPRECEIVE_LEVEL_UP)ReceiveBuffer;
        CharacterAttribute->Level        = Data->Level;
        CharacterAttribute->LevelUpPoint = Data->LevelUpPoint;
        CharacterAttribute->LifeMax      = Data->MaxLife;
        CharacterAttribute->ManaMax      = Data->MaxMana;
        CharacterAttribute->Life         = Data->MaxLife;
        CharacterAttribute->Mana         = Data->MaxMana;

        // Character level changed, invalidate skill requirements cache
        gSkillManager.InvalidateSkillAttributeRequirementsCache();
        CharacterAttribute->ShieldMax      = Data->MaxShield;
        CharacterAttribute->SkillManaMax   = Data->SkillManaMax;
        CharacterAttribute->AddPoint       = Data->AddPoint;
        CharacterAttribute->MaxAddPoint    = Data->MaxAddPoint;
        CharacterAttribute->wMinusPoint    = Data->wMinusPoint;
        CharacterAttribute->wMaxMinusPoint = Data->wMaxMinusPoint;
    }

    if (CharacterAttribute->Level > oldLevel)
        ControllerCue(Cue::LevelUp);
    CharacterMachine->CalculateNextExperince();

    OBJECT* o = &Hero->Object;

    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 45, o, 80, 2);
        for (int i = 0; i < 19; ++i)
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 46, o, 80, 2);
        }
    }
    else
    {
        for (int i = 0; i < 15; ++i)
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
        }
        CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);
    }
    PlayBuffer(SOUND_LEVEL_UP);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x05 [ReceiveLevelUp]");
}

void ReceiveAddPoint(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_ADD_POINT)ReceiveBuffer;
    if (Data->Result >> 4)
    {
        CharacterAttribute->LevelUpPoint--;
        switch (Data->Result & 0xf)
        {
            case 0:
                CharacterAttribute->Strength++;
                break;
            case 1:
                CharacterAttribute->Dexterity++;
                break;
            case 2:
                CharacterAttribute->Vitality++;
                CharacterAttribute->LifeMax = Data->Max;
                break;
            case 3:
                CharacterAttribute->Energy++;
                CharacterAttribute->ManaMax = Data->Max;
                break;
            case 4:
                CharacterAttribute->Charisma++;
                break;
        }
        CharacterAttribute->SkillManaMax = Data->SkillManaMax;
        CharacterAttribute->ShieldMax    = Data->ShieldMax;
    }
    CharacterMachine->CalculateAll();
}

void ReceiveAddPointExtended(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_ADD_POINT_EXTENDED)ReceiveBuffer;
    if (Data->AddedAmount == 0)
    {
        return;
    }

    CharacterAttribute->LevelUpPoint -= Data->AddedAmount;
    switch (Data->StatType)
    {
        case 0:
            CharacterAttribute->Strength += Data->AddedAmount;
            break;
        case 1:
            CharacterAttribute->Dexterity += Data->AddedAmount;
            break;
        case 2:
            CharacterAttribute->Vitality += Data->AddedAmount;
            break;
        case 3:
            CharacterAttribute->Energy += Data->AddedAmount;
            break;
        case 4:
            CharacterAttribute->Charisma += Data->AddedAmount;
            break;
    }

    CharacterAttribute->LifeMax      = Data->MaxHealth;
    CharacterAttribute->ManaMax      = Data->MaxMana;
    CharacterAttribute->SkillManaMax = Data->SkillManaMax;
    CharacterAttribute->ShieldMax    = Data->ShieldMax;

    CharacterMachine->CalculateAll();
}

void ReceiveSetPointsExtended(const BYTE* ReceiveBuffer)
{
    auto Data                     = (LPPRECEIVE_SET_POINTS_EXTENDED)ReceiveBuffer;
    CharacterAttribute->Strength  = Data->Strength;
    CharacterAttribute->Dexterity = Data->Dexterity;
    CharacterAttribute->Vitality  = Data->Vitality;
    CharacterAttribute->Energy    = Data->Energy;
    CharacterAttribute->Charisma  = Data->Charisma;

    CharacterMachine->CalculateAll();

    // Character stats changed, invalidate skill requirements cache
    // it is called in `CalculatedAll` already, but for future changes and understandability also kept here because it does not have a huge impact.
    gSkillManager.InvalidateSkillAttributeRequirementsCache();
}

void ReceiveStatsExtended(std::span<const BYTE> packet)
{
    // Failure is shorter than a full stats refresh (9 or 12 bytes). Do
    // not read health, shield or speed from the refresh struct here.
    if (Network::Server::IsItemUseFailure(packet))
    {
        EnableUse = 0;
        ControllerCue(Cue::OperationFailed);
        return;
    }

    if (packet.size() < sizeof(PRECEIVE_STATS_EXTENDED))
        return;

    const auto* Data = reinterpret_cast<const PRECEIVE_STATS_EXTENDED*>(packet.data());
    switch (Data->Index)
    {
        case 0xff:
            CharacterAttribute->Life        = Data->Life;
            CharacterAttribute->Shield      = Data->Shield;
            CharacterAttribute->Mana        = Data->Mana;
            CharacterAttribute->SkillMana   = Data->BP;
            CharacterAttribute->AttackSpeed = Data->AttackSpeed;
            CharacterAttribute->MagicSpeed  = Data->MagicSpeed;
            break;
        case 0xfe:
            CharacterAttribute->LifeMax      = Data->Life;
            CharacterAttribute->ShieldMax    = Data->Shield;
            CharacterAttribute->ManaMax      = Data->Mana;
            CharacterAttribute->SkillManaMax = Data->BP;
            if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
            {
                Master_Level_Data.wMaxLife   = Data->Life;
                Master_Level_Data.wMaxShield = Data->Shield;
                Master_Level_Data.wMaxMana   = Data->Mana;
                Master_Level_Data.wMaxBP     = Data->BP;
            }

            break;
        case 0xfd:
            ControllerCue(Cue::OperationFailed); // legacy padded stats response
            EnableUse = 0;
            break;
        default:
            // todo: is that ever used?
            if (ITEM* pItem = g_pMyInventory->FindItem(Data->Index))
            {
                if (pItem->Durability > 0)
                    pItem->Durability--;
                if (pItem->Durability <= 0)
                    g_pMyInventory->DeleteItem(Data->Index);
            }

            break;
    }
}

void ReceivePK(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPRECEIVE_PK)ReceiveBuffer;
    int  Key   = ((int)(Data->KeyH) << 8) + Data->KeyL;
    int  Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }
    CHARACTER* c = &CharactersClient[Index];
    c->PK        = Data->PK;

#ifdef PK_ATTACK_TESTSERVER_LOG
    PrintPKLog(c);
#endif  // PK_ATTACK_TESTSERVER_LOG

    if (c->PK >= PVP_MURDERER2)
        c->Level = 1;
    else
        c->Level = 0;

    wchar_t message[256]{};
    CopyWideTrunc(message, c->ID);
    AppendWideTrunc(message, L" : ");
    switch (Data->PK)
    {
        case 1:
        case 2: {
            AppendWideTrunc(message, I18N::Game::Hero);
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
        break;
        case 3: {
            AppendWideTrunc(message, I18N::Game::Commoner);
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        break;
        case 4: {
            AppendWideTrunc(message, I18N::Game::OutlawWarning);
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
        break;
        case 5: {
            wchar_t szTemp[100]{};
            mu_swprintf_trunc(szTemp, L"%ls %d%ls", I18N::Game::_1stStageOutlaw, 1, I18N::Game::_2ndStageOutlaw);
            AppendWideTrunc(message, szTemp);
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        break;
        case 6: {
            wchar_t szTemp[100]{};
            mu_swprintf_trunc(szTemp, L"%ls %d%ls", I18N::Game::_1stStageOutlaw, 2, I18N::Game::_2ndStageOutlaw);
            AppendWideTrunc(message, szTemp);
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_ERROR_MESSAGE);
        }
        break;
    }
}

void Receive_Master_LevelUp(const BYTE* ReceiveBuffer, int Size)
{
    auto Data                         = (LPPMSG_MASTERLEVEL_UP)ReceiveBuffer;
    if (Data->nMLevel > Master_Level_Data.nMLevel)
        ControllerCue(Cue::LevelUp);
    Master_Level_Data.nMLevel         = Data->nMLevel;
    Master_Level_Data.nAddMPoint      = Data->nAddMPoint;
    Master_Level_Data.nMLevelUpMPoint = Data->nMLevelUpMPoint;
    //	Master_Level_Data.nTotalMPoint		= Data->nTotalMPoint;
    Master_Level_Data.nMaxPoint = Data->nMaxPoint;

    if (Size >= sizeof(PMSG_MASTERLEVEL_UP_EXTENDED))
    {
        auto ExtData                 = (LPPMSG_MASTERLEVEL_UP_EXTENDED)ReceiveBuffer;
        Master_Level_Data.wMaxLife   = ExtData->wMaxLife;
        Master_Level_Data.wMaxMana   = ExtData->wMaxMana;
        Master_Level_Data.wMaxShield = ExtData->wMaxShield;
        Master_Level_Data.wMaxBP     = ExtData->wMaxBP;
    }
    else
    {
        Master_Level_Data.wMaxLife   = Data->wMaxLife;
        Master_Level_Data.wMaxMana   = Data->wMaxMana;
        Master_Level_Data.wMaxShield = Data->wMaxShield;
        Master_Level_Data.wMaxBP     = Data->wMaxBP;
    }

    wchar_t szText[256] = {};
    DWORD   iExp        = Master_Level_Data.lNext_MasterLevel_Experince - Master_Level_Data.lMasterLevel_Experince;
    if (iExp > 0)
    {
        mu_swprintf(szText, I18N::Game::MasterEXPAchievementD, iExp);
        g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }

    CharacterMachine->CalulateMasterLevelNextExperience();

    OBJECT* o = &Hero->Object;

    if (gCharacterManager.IsMasterLevel(Hero->Class) == true)
    {
        CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 45, o, 80, 2);
        for (int i = 0; i < 19; ++i)
        {
            CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 46, o, 80, 2);
        }
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x51 [Receive_Master_LevelUp]");
}

void Receive_Master_Level_Exp(const BYTE* ReceiveBuffer, int Size)
{
    auto Data                                = (LPPMSG_MASTERLEVEL_INFO)ReceiveBuffer;
    Master_Level_Data.nMLevel                = Data->nMLevel;
    Master_Level_Data.lMasterLevel_Experince = 0x0000000000000000;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp1;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp2;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp3;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp4;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp5;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp6;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp7;
    Master_Level_Data.lMasterLevel_Experince <<= 8;
    Master_Level_Data.lMasterLevel_Experince |= Data->btMExp8;
    Master_Level_Data.lNext_MasterLevel_Experince = 0x0000000000000000;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp1;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp2;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp3;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp4;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp5;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp6;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp7;
    Master_Level_Data.lNext_MasterLevel_Experince <<= 8;
    Master_Level_Data.lNext_MasterLevel_Experince |= Data->btMNextExp8;
    Master_Level_Data.nMLevelUpMPoint = Data->nMLPoint;

    if (Size >= sizeof(PMSG_MASTERLEVEL_INFO_EXTENDED))
    {
        auto ExtData                 = (LPPMSG_MASTERLEVEL_INFO_EXTENDED)ReceiveBuffer;
        Master_Level_Data.wMaxLife   = ExtData->wMaxLife;
        Master_Level_Data.wMaxMana   = ExtData->wMaxMana;
        Master_Level_Data.wMaxShield = ExtData->wMaxShield;
        Master_Level_Data.wMaxBP     = ExtData->wMaxSkillMana;
    }
    else
    {
        Master_Level_Data.wMaxLife   = Data->wMaxLife;
        Master_Level_Data.wMaxMana   = Data->wMaxMana;
        Master_Level_Data.wMaxShield = Data->wMaxShield;
        Master_Level_Data.wMaxBP     = Data->wMaxSkillMana;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x50 [Receive_Master_Level_Exp]");
}

static void RemoveUpgradedBaseSkill(ActionSkillType newSkill)
{
    if (auto search = SKILL_REPLACEMENTS.find(newSkill); search != SKILL_REPLACEMENTS.end())
    {
        const auto replacedSkill = search->second;
        for (auto& i : CharacterAttribute->Skill)
        {
            if (i == replacedSkill)
            {
                i = AT_SKILL_UNDEFINED;
                break;
            }
        }
    }
}

static void AddMasterSkillToFreeSlot(ActionSkillType skill, BYTE level)
{
    for (int slot = 0; slot < MAX_MAGIC; ++slot)
    {
        if (CharacterAttribute->Skill[slot] != AT_SKILL_UNDEFINED)
            continue;

        CharacterAttribute->Skill[slot] = skill;
        CharacterAttribute->SkillLevel[slot] = level;
        return;
    }
}

void Receive_Master_LevelGetSkill(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_MASTERLEVEL_SKILL)ReceiveBuffer;

    if (Data->Result == 1 && Data->SkillNumber > -1)
    {
        const auto newSkill = (ActionSkillType)Data->SkillNumber;
        RemoveUpgradedBaseSkill(newSkill);

        bool isSkillUpdated = false;

        for (int i = 0; i < MAX_SKILLS; ++i)
        {
            if (CharacterAttribute->Skill[i] == Data->SkillNumber)
            {
                CharacterAttribute->SkillLevel[i] = Data->SkillLevel;
                isSkillUpdated                    = true;
                break;
            }
        }

        if (!isSkillUpdated)
        {
            // then we need to add it to the next free index
            AddMasterSkillToFreeSlot(newSkill, Data->SkillLevel);
        }

        auto interface = CNewUISystem::GetInstance()->GetUI_NewMasterLevelInterface();

        interface->SkillUpgrade(Data->SkillIndex, Data->SkillLevel, Data->DisplayValue, Data->DisplayValueOfNextLevel);
    }
    Master_Level_Data.nMLevelUpMPoint = Data->MasterLevelUpPoints;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x52 [Receive_Master_LevelGetSkill]");
}

bool ApplyEnvironmentServerCommand(LPPRECEIVE_SERVER_COMMAND Data)
{
    switch (Data->Cmd1)
    {
        case 2:
            PlayBuffer(SOUND_MEDAL);
            return true;
        case 0: {
            vec3_t Position, Angle, Light;
            Position[0] = (float)(Data->Cmd2 + 0.5f) * TERRAIN_SCALE;
            Position[1] = (float)(Data->Cmd3 + 0.5f) * TERRAIN_SCALE;
            Position[2] = RequestTerrainHeight(Position[0], Position[1]);
            ZeroMemory(Angle, sizeof(Angle));
            Light[0] = Light[1] = Light[2] = 1.0f;
            CreateEffect(BITMAP_FIRECRACKER0001, Position, Angle, Light, 0);
        }
        return true;
        case 1:
            if (Data->Cmd2 >= 20)
            {
                SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(830 + Data->Cmd2 - 20));
            }
            else
            {
                SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(650 + Data->Cmd2));
            }
            return true;

        case 3:
            SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(710 + Data->Cmd2));
            return true;
        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(725 + Data->Cmd2));
            return true;
        case 5: {
            SEASON3B::CDialogMsgBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDialogMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Dialog::Lookup(Data->Cmd2));
            }
        }
        return true;

        case 6:
            SEASON3B::CreateOkMessageBox(I18N::Game::DissolveOrLeaveYourGuild);
            return true;
        case 13:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouCanNowStandAloneWithoutMySupport);
            return true;
    }
    return false;
}

bool ApplyBattleServerCommand(LPPRECEIVE_SERVER_COMMAND Data)
{
    switch (Data->Cmd1)
    {
        case 14: {
            switch (Data->Cmd2)
            {
                case 0:
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CWhiteAngelEventLayout));
                    break;

                case 1:
                    SEASON3B::CreateOkMessageBox(I18N::Game::ThisIsNotAEventPrize);
                    break;

                case 2:
                    SEASON3B::CreateOkMessageBox(I18N::Game::ItemHasAlreadyGiven);
                    break;

                case 3:
                    SEASON3B::CreateOkMessageBox(I18N::Game::FailedToGetAnItemPleaseTryAgain);
                    break;

                case 4:
                    //ShowCustomMessageBox(I18N::Game::CongratulationsYouHaveSuccessfully);
                    break;

                case 5:
                    SEASON3B::CreateOkMessageBox(I18N::Game::FailedToGetAnItemPleaseTryAgain);
                    break;
            }
        }
        return true;
        case 15: {
            switch (Data->Cmd2)
            {
                case 0:
                    SEASON3B::CreateOkMessageBox(I18N::Game::ItemHasAlreadyGiven);
                    break;
                case 1:
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CHarvestEventLayout));
                    break;
                case 2:
                    SEASON3B::CreateOkMessageBox(I18N::Game::FailedToGetAnItemPleaseTryAgain);
                    break;
            }
        }
        return true;
        case 16: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;

            switch (Data->Cmd2)
            {
                case 0:
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSantaTownSantaMsgBoxLayout), &pMsgBox);
                    if (pMsgBox != nullptr)
                    {
                        pMsgBox->AddMsg(I18N::Game::WelcomeToSantaSVillageHere);
                    }
                    break;
                case 1:
                    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSantaTownSantaMsgBoxLayout), &pMsgBox);
                    if (pMsgBox != nullptr)
                    {
                        pMsgBox->AddMsg(I18N::Game::WelcomeToSantaSVillagePleaseComeClaimYourGift);
                    }
                    break;
                case 2:
                    SEASON3B::CreateOkMessageBox(I18N::Game::YouCanClickOnlyOnce);
                    break;
                case 3:
                    SEASON3B::CreateOkMessageBox(I18N::Game::FailedToGetAnItemPleaseTryAgain);
                    break;
            }
        }
        return true;
    }
    return false;
}

bool ApplyNpcEventServerCommand(LPPRECEIVE_SERVER_COMMAND Data)
{
    switch (Data->Cmd1)
    {
        case 17:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CSantaTownLeaveMsgBoxLayout));
            return true;
        case 47:
        case 48:
        case 49:
            SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(1823 + Data->Cmd1 - 47));
            return true;
        case 55: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::DevilSquare);
            SEASON3B::CreateOkMessageBox(strText);
        }
        return true;
        case 56: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::BloodCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        return true;
        case 57: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::ChaosCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        return true;
        case 58: {
            WORD Key = ((WORD)(Data->Cmd2) << 8) + Data->Cmd3;
            Key &= 0x7FFF;
            int Index = FindCharacterIndex(Key);
            if (Index >= 0 && Index != MAX_CHARACTERS_CLIENT)
            {
                OBJECT* to = &CharactersClient[Index].Object;
                if (to != nullptr)
                {
                    CreateEffect(MODEL_EFFECT_SKURA_ITEM, to->Position, to->Angle, to->Light, 0, to);
                    PlayBuffer(SOUND_CHERRYBLOSSOM_EFFECT0, to);
                }
            }
        }
        return true;
        case 59: {
            vec3_t Position, Angle, Light;
            Position[0] = (float)(Data->Cmd2 + 0.5f) * TERRAIN_SCALE;
            Position[1] = (float)(Data->Cmd3 + 0.5f) * TERRAIN_SCALE;
            Position[2] = RequestTerrainHeight(Position[0], Position[1]);
            ZeroMemory(Angle, sizeof(Angle));
            Light[0] = Light[1] = Light[2] = 1.0f;
            CreateEffect(BITMAP_FIRECRACKER0001, Position, Angle, Light, 1);
        }
        return true;
        case 60:
            g_PortalMgr.ResetRevivePosition();
            return true;
        case 61:
            g_PortalMgr.ResetPortalPosition();
            return true;
    }
    return false;
}
