// Purpose: refresh character equipment appearance from viewport bytes or local inventory.
// Entry points: ChangeCharacterExt, ReadEquipmentExtended and MakeElfHelper.
// Dependencies: packet-decoded equipment bytes, CharacterManager, models and attachments.
// Invariant: retain indices, masks, slot order and summon/attachment lifetimes.
// Packet offsets are bytes; rendered levels and model IDs are legacy catalog values.

#include "stdafx.h"
#include "Engine/AI/GOBoid.h"
#include "Character/CharacterManager.h"
#include "Character/CSParts.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/PlayerActionState.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Models/ZzzBMD.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/w_MapHeaders.h"

int LevelConvert(BYTE Level)
{
    switch (Level)
    {
        case 0:
            return 0;
            break;
        case 1:
            return 3;
            break;
        case 2:
            return 5;
            break;
        case 3:
            return 7;
            break;
        case 4:
            return 9;
            break;
        case 5:
            return 11;
            break;
        case 6:
            return 13;
            break;
        case 7:
            return 15;
            break;
    }
    return 0;
}

void MakeElfHelper(CHARACTER* c)
{
    OBJECT* o                          = &c->Object;
    c->Wing.Type                       = MODEL_WINGS_OF_SPIRITS;
    c->BodyPart[BODYPART_HELM].Type    = MODEL_RED_SPIRIT_HELM;
    c->BodyPart[BODYPART_ARMOR].Type   = MODEL_RED_SPRIT_ARMOR;
    c->BodyPart[BODYPART_PANTS].Type   = MODEL_RED_SPIRIT_PANTS;
    c->BodyPart[BODYPART_GLOVES].Type  = MODEL_RED_SPIRIT_GLOVES;
    c->BodyPart[BODYPART_BOOTS].Type   = MODEL_RED_SPIRIT_BOOTS;
    c->BodyPart[BODYPART_HELM].Level   = 13;
    c->BodyPart[BODYPART_ARMOR].Level  = 13;
    c->BodyPart[BODYPART_PANTS].Level  = 13;
    c->BodyPart[BODYPART_GLOVES].Level = 13;
    c->BodyPart[BODYPART_BOOTS].Level  = 13;

    o->Scale         = 1.f;
    o->CurrentAction = PLAYER_STOP_FLY;
    o->BoundingBoxMax[2] += 70.f;
}

namespace
{
void ApplyLegacyWeapons(CHARACTER* c, const BYTE* Equipment, int ItemLevels)
{
    BYTE  Type    = 0;
    short ExtType = 0;

    Type    = Equipment[0];
    ExtType = Equipment[11] & 0xF0;
    ExtType = (ExtType << 4) | Type;


    c->Wing.Level   = 0;
    c->Helper.Level = 0;
    if (ExtType == 0x0FFF)
    {
        c->Weapon[0].Type                 = -1;
        c->Weapon[0].ExcellentFlags       = 0;
        c->Weapon[0].AncientDiscriminator = 0;
    }
    else
    {
        c->Weapon[0].Type                 = MODEL_SWORD + ExtType;
        c->Weapon[0].Level                = LevelConvert((ItemLevels >> 0) & 7);
        c->Weapon[0].ExcellentFlags       = (Equipment[9] & 4) / 4;
        c->Weapon[0].AncientDiscriminator = (Equipment[10] & 4) / 4;
    }

    Type    = Equipment[1];
    ExtType = Equipment[12] & 240;
    ExtType = (ExtType << 4) | Type;

    if (ExtType == 0x0FFF)
    {
        c->Weapon[1].Type                 = -1;
        c->Weapon[1].ExcellentFlags       = 0;
        c->Weapon[1].AncientDiscriminator = 0;
    }
    else
    {
        if (gCharacterManager.GetBaseClass(c->Class) == CLASS_DARK_LORD &&
            (static_cast<int>(MODEL_LEGENDARY_STAFF) - MODEL_SWORD) == ExtType)
        {
            PET_INFO* pPetInfo = (c == Hero && Hero != nullptr)
                                     ? giPetManager::GetPetInfo(&CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT])
                                     : c->GetEquipedPetInfo(PET_TYPE_DARK_SPIRIT);
            giPetManager::CreatePetDarkSpirit(c);
            if (!gMapManager.InChaosCastle() && c->m_pPet != nullptr && pPetInfo != nullptr)
                ((CSPetSystem*)c->m_pPet)->SetPetInfo(pPetInfo);
        }
        else
        {
            c->Weapon[1].Type = MODEL_SWORD + ExtType;
        }

        c->Weapon[1].Level                = LevelConvert((ItemLevels >> 3) & 7);
        c->Weapon[1].ExcellentFlags       = (Equipment[9] & 2) / 2;
        c->Weapon[1].AncientDiscriminator = (Equipment[10] & 2) / 2;
    }
}

void ApplyLegacyWings(CHARACTER* c, const BYTE* Equipment)
{
    BYTE Type = (Equipment[4] >> 2) & 3;

    //신규캐릭터 추가로 인한 날개 인덱스 확장 구조변경
    if (Type == 1)  //1차 날개
    {
        Type = Equipment[8] & 0x07;
        switch (Type)
        {
            case 4:
                c->Wing.Type = MODEL_WING_OF_CURSE;
                break;
            default:
                c->Wing.Type = MODEL_WING + Type - 1;
                break;
        }
    }
    else if (Type == 2)  //2차 날개
    {
        Type = Equipment[8] & 0x07;
        switch (Type)
        {
            case 5:
                c->Wing.Type = MODEL_CAPE_OF_LORD;
                break;
            case 6:
                c->Wing.Type = MODEL_WINGS_OF_DESPAIR;
                break;
            case 7:
                c->Wing.Type = MODEL_CAPE_OF_FIGHTER;
                break;
            default:
                c->Wing.Type = MODEL_WINGS_OF_SATAN + Type;
                break;
        }
    }
    else if (Type == 3)  //3차 날개
    {
        Type = Equipment[8] & 0x07;
        switch (Type)
        {
            case 0:  //작은날개
            {
                Type         = (Equipment[16] >> 5);
                c->Wing.Type = MODEL_SEED_SPHERE_EARTH_5 + Type;
            }
            break;
            case 6:
                c->Wing.Type = MODEL_WING_OF_DIMENSION;
                break;
            case 7:
                c->Wing.Type = MODEL_CAPE_OF_OVERRULE;
                break;
            default:
                c->Wing.Type = MODEL_SCROLL_OF_FIRE_SCREAM + Type;
                break;
        }
    }
    else
    {
        c->Wing.Type                 = -1;
        c->Wing.ExcellentFlags       = 0;
        c->Wing.AncientDiscriminator = 0;
    }
}

void AttachMountForAppearance(int modelType, OBJECT& characterObject, OBJECT* previewHelper)
{
    if (previewHelper == nullptr)
        CreateMount(modelType, characterObject.Position, &characterObject);
    else
        CreateMountSub(modelType, characterObject.Position, &characterObject, previewHelper);
}

int LegacyPetItemNumber(BYTE petBits)
{
    switch (petBits)
    {
        case 32:  return 64;
        case 64:  return 65;
        case 128: return 67;
        case 224: return 80;
        case 160: return 106;
        case 96:  return 123;
    }
    return -1;
}

void ApplyLegacyCompanion(CHARACTER* character, const BYTE* equipment, OBJECT* previewHelper)
{
    auto& object = character->Object;
    if (previewHelper == nullptr)
    {
        DeleteMount(&object);
        if (character->Helper.Type >= MODEL_ITEM)
            ThePetProcess().DeletePet(character, character->Helper.Type - MODEL_ITEM, true);
    }
    else
    {
        previewHelper->Live = false;
    }

    constexpr BYTE kStandardHelperMask = 0x03;
    constexpr BYTE kNoStandardHelper = 0x03;
    constexpr BYTE kDinorantBit = 0x01;
    constexpr BYTE kSpecialPetMask = 0xE0;
    const BYTE helperBits = equipment[4] & kStandardHelperMask;
    if (helperBits == kNoStandardHelper)
    {
        if (equipment[9] & kDinorantBit)
        {
            character->Helper.Type = MODEL_HORN_OF_DINORANT;
            AttachMountForAppearance(MODEL_PEGASUS, object, previewHelper);
        }
        else
        {
            character->Helper.Type = -1;
            character->Helper.ExcellentFlags = 0;
            character->Helper.AncientDiscriminator = 0;
        }
        return;
    }

    const BYTE specialPetBits = equipment[15] & kSpecialPetMask;
    const int petItemNumber = LegacyPetItemNumber(specialPetBits);
    if (petItemNumber >= 0)
    {
        character->Helper.Type = MODEL_HELPER + petItemNumber;
        ThePetProcess().CreatePet(ITEM_HELPER + petItemNumber, character->Helper.Type, object.Position, character);
        return;
    }

    character->Helper.Type = MODEL_HELPER + helperBits;
    if (helperBits == 0)
        AttachMountForAppearance(MODEL_HELPER, object, previewHelper);
    else if (helperBits == 2)
        AttachMountForAppearance(MODEL_UNICON, object, previewHelper);
}

void ApplyLegacyDarkHorse(CHARACTER* c, const BYTE* Equipment, OBJECT* pHelper)
{
    auto* o = &c->Object;
    const BYTE Type = Equipment[11] & 0x01;
    if (Type == 1)
    {
        c->Helper.Type = MODEL_DARK_HORSE_ITEM;
        if (pHelper == NULL)
            CreateMount(MODEL_DARK_HORSE, o->Position, o);
        else
            CreateMountSub(MODEL_DARK_HORSE, o->Position, o, pHelper);
    }
}

void ApplyLegacyFenrir(CHARACTER* c, const BYTE* Equipment, OBJECT* pHelper)
{
    auto* o = &c->Object;
    BYTE Type = Equipment[11] & 0x04;
    if (Type == 4)
    {
        c->Helper.Type = MODEL_HORN_OF_FENRIR;

        Type = Equipment[15] & 3;

        int iFenrirType = Equipment[16] & 1;
        if (iFenrirType == 1)
        {
            Type = 0x04;
        }

        c->Helper.ExcellentFlags = Type;
        if (Type == 0x01)
        {
            if (pHelper == NULL)
                CreateMount(MODEL_FENRIR_BLACK, o->Position, o);
            else
                CreateMountSub(MODEL_FENRIR_BLACK, o->Position, o, pHelper);
        }
        else if (Type == 0x02)
        {
            if (pHelper == NULL)
                CreateMount(MODEL_FENRIR_BLUE, o->Position, o);
            else
                CreateMountSub(MODEL_FENRIR_BLUE, o->Position, o, pHelper);
        }
        else if (Type == 0x04)
        {
            if (pHelper == NULL)
                CreateMount(MODEL_FENRIR_GOLD, o->Position, o);
            else
                CreateMountSub(MODEL_FENRIR_GOLD, o->Position, o, pHelper);
        }
        else
        {
            if (pHelper == NULL)
                CreateMount(MODEL_FENRIR_RED, o->Position, o);
            else
                CreateMountSub(MODEL_FENRIR_RED, o->Position, o, pHelper);
        }
    }
}

void ApplyLegacyAdditionalParts(CHARACTER* c, const BYTE* Equipment)
{
    DeleteParts(c);
    const BYTE Type = (Equipment[11] >> 1) & 0x01;
    if (Type == 1)
    {
        if (c->EtcPart <= 0 || c->EtcPart > 3)
        {
            c->EtcPart = PARTS_LION;
        }
    }
    else
    {
        if (c->EtcPart <= 0 || c->EtcPart > 3)
        {
            c->EtcPart = 0;
        }
    }
}

struct LegacyArmorField
{
    int bodyPart;
    int unequippedModel;
    int equippedModelBase;
    int lowIndexByte;
    int lowIndexShift;
    int highBitShift;
    int upperIndexByte;
    int upperIndexShift;
    int levelShift;
    int featureMask;
};

// The legacy viewport packet spreads each nine-bit armor index over three bytes.
// Table order must match the rendered body slots and the level-bit order.
constexpr LegacyArmorField kLegacyArmorFields[] = {
    {BODYPART_HELM,   MODEL_BODY_HELM,   MODEL_HELM,   2, 4, 7, 12, 0,  6, 128},
    {BODYPART_ARMOR,  MODEL_BODY_ARMOR,  MODEL_ARMOR,  2, 0, 6, 13, 4,  9,  64},
    {BODYPART_PANTS,  MODEL_BODY_PANTS,  MODEL_PANTS,  3, 4, 5, 13, 0, 12,  32},
    {BODYPART_GLOVES, MODEL_BODY_GLOVES, MODEL_GLOVES, 3, 0, 4, 14, 4, 15,  16},
    {BODYPART_BOOTS,  MODEL_BODY_BOOTS,  MODEL_BOOTS,  4, 4, 3, 14, 0, 18,   8},
};

void ApplyLegacyArmor(CHARACTER* character, const BYTE* equipment, int packedLevels)
{
    constexpr int kEmptyArmorIndex = 0x1FF;
    constexpr int kExcellentFlagsByte = 9;
    constexpr int kAncientFlagsByte = 10;
    constexpr int kArmorIndexMiddleBitByte = 8;

    for (const auto& field : kLegacyArmorFields)
    {
        auto& part = character->BodyPart[field.bodyPart];
        const int lowBits = (equipment[field.lowIndexByte] >> field.lowIndexShift) & 15;
        const int middleBit = (equipment[kArmorIndexMiddleBitByte] >> field.highBitShift) & 1;
        const int upperBits = (equipment[field.upperIndexByte] >> field.upperIndexShift) & 15;
        const int itemIndex = lowBits + middleBit * 16 + upperBits * 32;

        if (itemIndex == kEmptyArmorIndex)
        {
            part.Type = field.unequippedModel + character->SkinIndex;
            part.Level = 0;
            part.ExcellentFlags = 0;
            part.AncientDiscriminator = 0;
            continue;
        }

        const int wireLevel = (packedLevels >> field.levelShift) & 7;
        part.Type = field.equippedModelBase + itemIndex;
        part.Level = LevelConvert(wireLevel);
        part.ExcellentFlags = (equipment[kExcellentFlagsByte] & field.featureMask) / field.featureMask;
        part.AncientDiscriminator = (equipment[kAncientFlagsByte] & field.featureMask) / field.featureMask;
    }
}
}

void ChangeCharacterExt(int Key, BYTE* Equipment, CHARACTER* pCharacter, OBJECT* pHelper)
{
    if (Equipment == NULL)
        return;

    CHARACTER* c;
    if (pCharacter == NULL)
    {
        if (Key < 0 || Key >= MAX_CHARACTERS_CLIENT)
            return;
        c = &CharactersClient[Key];
    }
    else
        c = pCharacter;

    OBJECT* o = &c->Object;
    if (o->Type != MODEL_PLAYER)
        return;

    int ItemLevels  = ((int)Equipment[5] << 16) + ((int)Equipment[6] << 8) + ((int)Equipment[7]);
    ApplyLegacyWeapons(c, Equipment, ItemLevels);
    ApplyLegacyWings(c, Equipment);

    ApplyLegacyCompanion(c, Equipment, pHelper);
    ApplyLegacyDarkHorse(c, Equipment, pHelper);
    ApplyLegacyFenrir(c, Equipment, pHelper);

    ApplyLegacyAdditionalParts(c, Equipment);
    if (c->Change)
        return;

    ApplyLegacyArmor(c, Equipment, ItemLevels);
    c->ExtendState = Equipment[10] & 0x01;

    ChangeChaosCastleUnit(c);
    SetCharacterScale(c);
}

namespace
{
constexpr int kExtendedSlotBytes = 3;
constexpr int kExtendedWingBytes = 2;
constexpr int kWeaponSlots = 2;
constexpr int kExtendedBodyStart = kWeaponSlots * kExtendedSlotBytes;
constexpr int kExtendedWingStart = kExtendedBodyStart + (MAX_BODYPART - 1) * kExtendedSlotBytes;
constexpr int kExtendedHelperStart = kExtendedWingStart + kExtendedWingBytes;

bool IsEmptyExtendedSlot(const BYTE* slot)
{
    return slot[0] == 0xFF && slot[1] == 0xFF;
}

int GetExtendedItemNumber(const BYTE* slot)
{
    return MAKEWORD(slot[1], slot[0] & 0x0F);
}

int GetExtendedItemGroup(const BYTE* slot)
{
    return (slot[0] & 0xF0) >> 4;
}

void ApplyExtendedItemModel(PART_t& part, int group, int number, BYTE appearance)
{
    const int modelOffset = group * MAX_ITEM_INDEX + number;
    const BYTE glowLevel = (appearance & 0xF0) >> 4;
    const bool isAncient = (appearance & 0x04) != 0;
    const bool isExcellent = (appearance & 0x08) != 0;

    part.Type = MODEL_ITEM + modelOffset;
    part.Level = LevelConvert(glowLevel);
    part.ExcellentFlags = isExcellent;
    part.AncientDiscriminator = isAncient;
}

void ApplyExtendedWeapons(CHARACTER* character, const BYTE* equipment)
{
    for (int index = 0; index < kWeaponSlots; ++index)
    {
        auto& part = character->Weapon[index];
        part.Type = -1;
        part.ExcellentFlags = 0;
        part.AncientDiscriminator = 0;

        const BYTE* slot = equipment + index * kExtendedSlotBytes;
        if (IsEmptyExtendedSlot(slot))
            continue;
        const int number = GetExtendedItemNumber(slot);
        if (number >= MAX_ITEM_INDEX)
            continue;

        const int group = GetExtendedItemGroup(slot);
        const bool isDarkSpirit = group == ITEM_GROUP_HELPER && number == ITEM_NUMBER_DARK_SPIRIT;
        if (isDarkSpirit)
        {
            PET_INFO* petInfo = character == Hero && Hero != nullptr
                                    ? giPetManager::GetPetInfo(&CharacterMachine->Equipment[index])
                                    : character->GetEquipedPetInfo(PET_TYPE_DARK_SPIRIT);
            giPetManager::CreatePetDarkSpirit(character);
            if (!gMapManager.InChaosCastle() && character->m_pPet != nullptr && petInfo != nullptr)
                static_cast<CSPetSystem*>(character->m_pPet)->SetPetInfo(petInfo);
            continue;
        }

        ApplyExtendedItemModel(part, group, number, slot[2]);
    }
}

void ApplyExtendedArmor(CHARACTER* character, const BYTE* equipment)
{
    constexpr short kDefaultBodyModels[] = {
        0, MODEL_BODY_HELM, MODEL_BODY_ARMOR, MODEL_BODY_PANTS, MODEL_BODY_GLOVES, MODEL_BODY_BOOTS
    };
    for (int index = 1; index < MAX_BODYPART; ++index)
    {
        auto& part = character->BodyPart[index];
        part.Type = kDefaultBodyModels[index] + character->SkinIndex;
        part.ExcellentFlags = 0;
        part.AncientDiscriminator = 0;
        part.Level = 0;

        const BYTE* slot = equipment + kExtendedBodyStart + (index - 1) * kExtendedSlotBytes;
        if (IsEmptyExtendedSlot(slot))
            continue;
        const int number = GetExtendedItemNumber(slot);
        if (number < MAX_ITEM_INDEX)
            ApplyExtendedItemModel(part, GetExtendedItemGroup(slot), number, slot[2]);
    }
}

void ApplyExtendedWing(CHARACTER* character, const BYTE* slot)
{
    character->Wing.Type = -1;
    character->Wing.Level = 0;
    if (IsEmptyExtendedSlot(slot))
        return;

    const int number = GetExtendedItemNumber(slot);
    if (number >= MAX_ITEM_INDEX)
        return;
    const int group = GetExtendedItemGroup(slot);
    const int modelOffset = group * MAX_ITEM_INDEX + number;
    character->Wing.Type = MODEL_ITEM + modelOffset;
}

int ApplyExtendedHelperModel(CHARACTER* character, const BYTE* slot)
{
    character->Helper.Type = -1;
    character->Helper.Level = 0;
    if (IsEmptyExtendedSlot(slot))
        return 0;

    const int number = GetExtendedItemNumber(slot);
    const int itemNumber = number & (MAX_ITEM_INDEX - 1);
    const int helperVariant = (slot[0] & 0x0E) >> 1;
    const int group = GetExtendedItemGroup(slot);
    const int modelOffset = group * MAX_ITEM_INDEX + itemNumber;
    character->Helper.Type = MODEL_ITEM + modelOffset;
    return helperVariant;
}

void ClearPreviousExtendedHelper(CHARACTER* c, int oldHelperType, OBJECT* pHelper)
{
    auto* o = &c->Object;
    if (pHelper == nullptr)
    {
        DeleteMount(o);
        if (oldHelperType >= MODEL_ITEM)
            ThePetProcess().DeletePet(c, oldHelperType - MODEL_ITEM, true);
    }
    else
    {
        pHelper->Live = false;
    }
}

void AttachExtendedHelper(CHARACTER* c, int HelperVariant, OBJECT* pHelper)
{
    auto* o = &c->Object;
    switch (c->Helper.Type)
    {
        case MODEL_GUARDIAN_ANGEL:
        case MODEL_HORN_OF_UNIRIA:
        case MODEL_HORN_OF_DINORANT: {
            int modelType = 0;
            switch (c->Helper.Type)
            {
                case MODEL_GUARDIAN_ANGEL:
                    modelType = MODEL_HELPER;
                    break;
                case MODEL_HORN_OF_UNIRIA:
                    modelType = MODEL_UNICON;
                    break;
                case MODEL_HORN_OF_DINORANT:
                    modelType = MODEL_PEGASUS;
                    break;
            }

            if (pHelper == NULL)
                CreateMount(modelType, o->Position, o);
            else
                CreateMountSub(modelType, o->Position, o, pHelper);
            break;
        }
        case MODEL_DEMON:
        case MODEL_SPIRIT_OF_GUARDIAN:
        case MODEL_PET_RUDOLF:
        case MODEL_PET_PANDA:
        case MODEL_PET_UNICORN:
        case MODEL_PET_SKELETON:
            ThePetProcess().CreatePet(c->Helper.Type - MODEL_ITEM, c->Helper.Type, o->Position, c);
            break;
        case MODEL_DARK_HORSE_ITEM:
            if (pHelper == NULL)
                CreateMount(MODEL_DARK_HORSE, o->Position, o);
            else
                CreateMountSub(MODEL_DARK_HORSE, o->Position, o, pHelper);
            break;
        case MODEL_HORN_OF_FENRIR:
            int type = MODEL_FENRIR_RED;
            switch (HelperVariant)
            {
                case 1:
                    type = MODEL_FENRIR_BLACK;
                    break;
                case 2:
                    type = MODEL_FENRIR_BLUE;
                    break;
                case 3:
                    type = MODEL_FENRIR_GOLD;
                    break;
            }
            if (pHelper == NULL)
                CreateMount(type, o->Position, o);
            else
                CreateMountSub(type, o->Position, o, pHelper);
            break;
    }
}
}

void ReadEquipmentExtended(int Key, BYTE flags, BYTE* Equipment, CHARACTER* pCharacter, OBJECT* pHelper)
{
    if (Equipment == nullptr)
        return;

    CHARACTER* c;
    if (pCharacter == NULL)
    {
        if (Key < 0 || Key >= MAX_CHARACTERS_CLIENT)
            return;
        c = &CharactersClient[Key];
    }
    else
        c = pCharacter;

    if (c->Object.Type != MODEL_PLAYER)
        return;

    c->ExtendState = (flags & 0x10) > 0;
    ApplyExtendedWeapons(c, Equipment);

    DeleteParts(c);
    if (c->Change)
        return;

    ApplyExtendedArmor(c, Equipment);
    ApplyExtendedWing(c, Equipment + kExtendedWingStart);

    const int oldHelperType = c->Helper.Type;
    const int helperVariant = ApplyExtendedHelperModel(c, Equipment + kExtendedHelperStart);
    ClearPreviousExtendedHelper(c, oldHelperType, pHelper);
    AttachExtendedHelper(c, helperVariant, pHelper);

    c->EtcPart = 0;
    if ((flags & 0x20) > 0)
    {
        c->EtcPart = PARTS_LION;
    }

    ChangeChaosCastleUnit(c);
    SetCharacterScale(c);
}

namespace
{
int ItemAppearanceModel(const ITEM& item)
{
    return item.Type == -1 ? -1 : item.Type + MODEL_ITEM;
}

void ApplyLocalWeaponAppearance(PART_t& part, const ITEM& item)
{
    part.Type = ItemAppearanceModel(item);
    part.Level = item.Level;
    part.ExcellentFlags = item.ExcellentFlags;
    part.AncientDiscriminator = item.AncientDiscriminator;
}

struct LocalArmorSlot
{
    int equippedItem;
    int bodyPart;
    int baseSkinModel;
};

constexpr LocalArmorSlot kLocalArmorSlots[] = {
    {EQUIPMENT_HELM,   BODYPART_HELM,   MODEL_BODY_HELM},
    {EQUIPMENT_ARMOR,  BODYPART_ARMOR,  MODEL_BODY_ARMOR},
    {EQUIPMENT_PANTS,  BODYPART_PANTS,  MODEL_BODY_PANTS},
    {EQUIPMENT_GLOVES, BODYPART_GLOVES, MODEL_BODY_GLOVES},
    {EQUIPMENT_BOOTS,  BODYPART_BOOTS,  MODEL_BODY_BOOTS},
};

void ApplyLocalArmorAppearance(CHARACTER* character, const ITEM* equipment)
{
    for (const auto& slot : kLocalArmorSlots)
    {
        const auto& item = equipment[slot.equippedItem];
        auto& part = character->BodyPart[slot.bodyPart];
        if (item.Type == -1)
        {
            part.Type = slot.baseSkinModel + character->SkinIndex;
            part.Level = 0;
            part.ExcellentFlags = 0;
            part.AncientDiscriminator = 0;
        }
        else
        {
            ApplyLocalWeaponAppearance(part, item);
        }
    }
}

bool CanRefreshClassIdlePose(const OBJECT& object)
{
    const bool isChaosCastle = gMapManager.InChaosCastle();
    const bool isPosing = Engine::Object::IsSitOrPoseAction(object.CurrentAction);
    const bool isAttacking = Engine::Object::IsAttackAction(object.CurrentAction);
    return !isChaosCastle && !isPosing && !isAttacking;
}
}

void SetCharacterClass(CHARACTER* character)
{
    if (character->Object.Type != MODEL_PLAYER)
        return;

    const ITEM* equipment = CharacterMachine->Equipment;
    ApplyLocalWeaponAppearance(character->Weapon[0], equipment[EQUIPMENT_WEAPON_RIGHT]);
    ApplyLocalWeaponAppearance(character->Weapon[1], equipment[EQUIPMENT_WEAPON_LEFT]);

    const auto& wing = equipment[EQUIPMENT_WING];
    character->Wing.Type = ItemAppearanceModel(wing);
    character->Wing.Level = wing.Level;

    const auto& helper = equipment[EQUIPMENT_HELPER];
    character->Helper.Type = ItemAppearanceModel(helper);
    character->Helper.Level = helper.Level;

    if (CanRefreshClassIdlePose(character->Object))
        SetPlayerStop(character);

    ApplyLocalArmorAppearance(character, equipment);
    ChangeChaosCastleUnit(character);
    SetCharacterScale(character);
    if (character == Hero)
        CheckFullSet(Hero);

    CharacterMachine->CalculateAll();
}
