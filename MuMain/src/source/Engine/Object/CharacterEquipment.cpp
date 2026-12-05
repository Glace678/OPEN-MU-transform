// Purpose: decode viewport equipment and update the character's displayed equipment.
// Entry points: ChangeCharacterExt, ReadEquipmentExtended and MakeElfHelper.
// Dependencies: packet-decoded equipment bytes, CharacterManager, models and attachments.
// Invariant: retain indices, masks, slot order and summon/attachment lifetimes.
// Packet offsets are bytes; rendered levels and model IDs are legacy catalog values.

#include "stdafx.h"
#include "Engine/AI/GOBoid.h"
#include "Character/CharacterManager.h"
#include "Character/CSParts.h"
#include "Engine/Object/ZzzCharacter.h"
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

    BYTE  Type    = 0;
    BYTE  ExtBit  = 0;
    short ExtType = 0;

    Type    = Equipment[0];
    ExtType = Equipment[11] & 0xF0;
    ExtType = (ExtType << 4) | Type;

    int ItemLevels  = ((int)Equipment[5] << 16) + ((int)Equipment[6] << 8) + ((int)Equipment[7]);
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

    Type = (Equipment[4] >> 2) & 3;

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

    if (pHelper == NULL)
    {
        DeleteMount(o);
        if (c->Helper.Type >= MODEL_ITEM)
            ThePetProcess().DeletePet(c, c->Helper.Type - MODEL_ITEM, true);
    }
    else
    {
        pHelper->Live = false;
    }
    Type = Equipment[4] & 3;
    if (Type == 3)
    {
        Type = Equipment[9] & 0x01;
        if (Type == 1)
        {
            c->Helper.Type = MODEL_HORN_OF_DINORANT;
            if (pHelper == NULL)
                CreateMount(MODEL_PEGASUS, o->Position, o);
            else
                CreateMountSub(MODEL_PEGASUS, o->Position, o, pHelper);
        }
        else
        {
            c->Helper.Type                 = -1;
            c->Helper.ExcellentFlags       = 0;
            c->Helper.AncientDiscriminator = 0;
        }
    }
    else
    {
        BYTE _temp = Equipment[15] & 0xE0;

        if (32 == _temp || 64 == _temp || 128 == _temp || 224 == _temp || 160 == _temp || 96 == _temp)
        {
            short _type = 0;
            switch (_temp)
            {
                case 32:
                    _type = 64;
                    break;
                case 64:
                    _type = 65;
                    break;
                case 128:
                    _type = 67;
                    break;
                case 224:
                    _type = 80;
                    break;
                case 160:
                    _type = 106;
                    break;
                case 96:
                    _type = 123;
                    break;
            }

            c->Helper.Type = MODEL_HELPER + _type;

            ThePetProcess().CreatePet(ITEM_HELPER + _type, c->Helper.Type, o->Position, c);
        }
        else
        {
            c->Helper.Type     = MODEL_HELPER + Type;
            int  HelperType    = 0;
            BOOL bCreateHelper = TRUE;
            switch (Type)
            {
                case 0:
                    HelperType = MODEL_HELPER;
                    break;
                case 2:
                    HelperType = MODEL_UNICON;
                    break;
                case 3:
                    HelperType = MODEL_PEGASUS;
                    break;
                default:
                    bCreateHelper = FALSE;
                    break;
            }
            if (bCreateHelper == TRUE)
            {
                if (pHelper == NULL)
                    CreateMount(HelperType, o->Position, o);
                else
                    CreateMountSub(HelperType, o->Position, o, pHelper);
            }
        }
    }

    Type = Equipment[11] & 0x01;
    if (Type == 1)
    {
        c->Helper.Type = MODEL_DARK_HORSE_ITEM;
        if (pHelper == NULL)
            CreateMount(MODEL_DARK_HORSE, o->Position, o);
        else
            CreateMountSub(MODEL_DARK_HORSE, o->Position, o, pHelper);
    }

    Type = Equipment[11] & 0x04;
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

    DeleteParts(c);
    Type = (Equipment[11] >> 1) & 0x01;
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

    if (c->Change)
        return;

    ExtType = (Equipment[2] >> 4) + ((Equipment[8] >> 7) & 1) * 16 + (Equipment[12] & 15) * 32;
    if (ExtType == 0x1FF)
    {
        c->BodyPart[BODYPART_HELM].Type                 = static_cast<int>(MODEL_BODY_HELM) + c->SkinIndex;
        c->BodyPart[BODYPART_HELM].Level                = 0;
        c->BodyPart[BODYPART_HELM].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_HELM].AncientDiscriminator = 0;
    }
    else
    {
        c->BodyPart[BODYPART_HELM].Type                 = MODEL_HELM + ExtType;
        c->BodyPart[BODYPART_HELM].Level                = LevelConvert((ItemLevels >> 6) & 7);
        c->BodyPart[BODYPART_HELM].ExcellentFlags       = (Equipment[9] & 128) / 128;
        c->BodyPart[BODYPART_HELM].AncientDiscriminator = (Equipment[10] & 128) / 128;
    }

    ExtType = (Equipment[2] & 15) + ((Equipment[8] >> 6) & 1) * 16 + ((Equipment[13] >> 4) & 15) * 32;
    if (ExtType == 0x1FF)
    {
        c->BodyPart[BODYPART_ARMOR].Type                 = static_cast<int>(MODEL_BODY_ARMOR) + c->SkinIndex;
        c->BodyPart[BODYPART_ARMOR].Level                = 0;
        c->BodyPart[BODYPART_ARMOR].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_ARMOR].AncientDiscriminator = 0;
    }
    else
    {
        c->BodyPart[BODYPART_ARMOR].Type                 = MODEL_ARMOR + ExtType;
        c->BodyPart[BODYPART_ARMOR].Level                = LevelConvert((ItemLevels >> 9) & 7);
        c->BodyPart[BODYPART_ARMOR].ExcellentFlags       = (Equipment[9] & 64) / 64;
        c->BodyPart[BODYPART_ARMOR].AncientDiscriminator = (Equipment[10] & 64) / 64;
    }

    ExtType = (Equipment[3] >> 4) + ((Equipment[8] >> 5) & 1) * 16 + (Equipment[13] & 15) * 32;
    if (ExtType == 0x1FF)
    {
        c->BodyPart[BODYPART_PANTS].Type                 = static_cast<int>(MODEL_BODY_PANTS) + c->SkinIndex;
        c->BodyPart[BODYPART_PANTS].Level                = 0;
        c->BodyPart[BODYPART_PANTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_PANTS].AncientDiscriminator = 0;
    }
    else
    {
        c->BodyPart[BODYPART_PANTS].Type                 = MODEL_PANTS + ExtType;
        c->BodyPart[BODYPART_PANTS].Level                = LevelConvert((ItemLevels >> 12) & 7);
        c->BodyPart[BODYPART_PANTS].ExcellentFlags       = (Equipment[9] & 32) / 32;
        c->BodyPart[BODYPART_PANTS].AncientDiscriminator = (Equipment[10] & 32) / 32;
    }

    ExtType = (Equipment[3] & 15) + ((Equipment[8] >> 4) & 1) * 16 + ((Equipment[14] >> 4) & 15) * 32;
    if (ExtType == 0x1FF)
    {
        c->BodyPart[BODYPART_GLOVES].Type                 = static_cast<int>(MODEL_BODY_GLOVES) + c->SkinIndex;
        c->BodyPart[BODYPART_GLOVES].Level                = 0;
        c->BodyPart[BODYPART_GLOVES].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_GLOVES].AncientDiscriminator = 0;
    }
    else
    {
        c->BodyPart[BODYPART_GLOVES].Type                 = MODEL_GLOVES + ExtType;
        c->BodyPart[BODYPART_GLOVES].Level                = LevelConvert((ItemLevels >> 15) & 7);
        c->BodyPart[BODYPART_GLOVES].ExcellentFlags       = (Equipment[9] & 16) / 16;
        c->BodyPart[BODYPART_GLOVES].AncientDiscriminator = (Equipment[10] & 16) / 16;
    }

    ExtType = (Equipment[4] >> 4) + ((Equipment[8] >> 3) & 1) * 16 + (Equipment[14] & 15) * 32;
    if (ExtType == 0x1FF)
    {
        c->BodyPart[BODYPART_BOOTS].Type                 = static_cast<int>(MODEL_BODY_BOOTS) + c->SkinIndex;
        c->BodyPart[BODYPART_BOOTS].Level                = 0;
        c->BodyPart[BODYPART_BOOTS].ExcellentFlags       = 0;
        c->BodyPart[BODYPART_BOOTS].AncientDiscriminator = 0;
    }
    else
    {
        c->BodyPart[BODYPART_BOOTS].Type                 = MODEL_BOOTS + ExtType;
        c->BodyPart[BODYPART_BOOTS].Level                = LevelConvert((ItemLevels >> 18) & 7);
        c->BodyPart[BODYPART_BOOTS].ExcellentFlags       = (Equipment[9] & 8) / 8;
        c->BodyPart[BODYPART_BOOTS].AncientDiscriminator = (Equipment[10] & 8) / 8;
    }

    c->ExtendState = Equipment[10] & 0x01;

    ChangeChaosCastleUnit(c);
    SetCharacterScale(c);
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

    OBJECT* o = &c->Object;
    if (o->Type != MODEL_PLAYER)
        return;

    c->ExtendState = (flags & 0x10) > 0;
    int offset     = 0;
    for (int i = 0; i < 2; i++)
    {
        c->Weapon[i].Type                 = -1;
        c->Weapon[i].ExcellentFlags       = 0;
        c->Weapon[i].AncientDiscriminator = 0;
        if (Equipment[offset] != 0xFF || Equipment[offset + 1] != 0xFF)
        {
            short number      = MAKEWORD(Equipment[offset + 1], Equipment[offset] & 0xF);
            BYTE  group       = (Equipment[offset] & 0xF0) >> 4;
            bool  isAncient   = Equipment[offset + 2] & 0x04;
            bool  isExcellent = Equipment[offset + 2] & 0x08;
            BYTE  glowLevel   = (Equipment[offset + 2] & 0xF0) >> 4;
            if (number >= MAX_ITEM_INDEX)
            {
                // not supported yet!
            }
            else if (group == ITEM_GROUP_HELPER && number == ITEM_NUMBER_DARK_SPIRIT)
            {
                PET_INFO* pPetInfo = (c == Hero && Hero != nullptr)
                                         ? giPetManager::GetPetInfo(&CharacterMachine->Equipment[i])
                                         : c->GetEquipedPetInfo(PET_TYPE_DARK_SPIRIT);
                giPetManager::CreatePetDarkSpirit(c);
                if (!gMapManager.InChaosCastle() && c->m_pPet != nullptr && pPetInfo != nullptr)
                    ((CSPetSystem*)c->m_pPet)->SetPetInfo(pPetInfo);
            }
            else
            {
                auto modelOffset                  = group * MAX_ITEM_INDEX + number;
                c->Weapon[i].Type                 = MODEL_ITEM + modelOffset;
                c->Weapon[i].Level                = LevelConvert(glowLevel);
                c->Weapon[i].ExcellentFlags       = isExcellent;
                c->Weapon[i].AncientDiscriminator = isAncient;
            }
        }

        offset += 3;
    }

    DeleteParts(c);
    if (c->Change)
    {
        // todo: is this the correct place to return?
        return;
    }

    short bodyParts[] = {0, MODEL_BODY_HELM, MODEL_BODY_ARMOR, MODEL_BODY_PANTS, MODEL_BODY_GLOVES, MODEL_BODY_BOOTS};
    for (int i = 1; i < MAX_BODYPART; i++)
    {
        c->BodyPart[i].Type                 = bodyParts[i] + c->SkinIndex;
        c->BodyPart[i].ExcellentFlags       = 0;
        c->BodyPart[i].AncientDiscriminator = 0;
        c->BodyPart[i].Level                = 0;

        if (Equipment[offset] != 0xFF || Equipment[offset + 1] != 0xFF)
        {
            short number      = MAKEWORD(Equipment[offset + 1], Equipment[offset] & 0xF);
            BYTE  group       = (Equipment[offset] & 0xF0) >> 4;
            BYTE  glowLevel   = (Equipment[offset + 2] & 0xF0) >> 4;
            bool  isAncient   = Equipment[offset + 2] & 0x04;
            bool  isExcellent = Equipment[offset + 2] & 0x08;

            if (number >= MAX_ITEM_INDEX)
            {
                // not supported
            }
            else
            {
                auto modelOffset                    = group * MAX_ITEM_INDEX + number;
                c->BodyPart[i].Type                 = MODEL_ITEM + modelOffset;
                c->BodyPart[i].Level                = LevelConvert(glowLevel);
                c->BodyPart[i].ExcellentFlags       = isExcellent;
                c->BodyPart[i].AncientDiscriminator = isAncient;
            }
        }

        offset += 3;
    }

    // Wings:
    {
        c->Wing.Type  = -1;
        c->Wing.Level = 0;

        if (Equipment[offset] != 0xFF || Equipment[offset + 1] != 0xFF)
        {
            short number = MAKEWORD(Equipment[offset + 1], Equipment[offset] & 0xF);
            BYTE  group  = (Equipment[offset] & 0xF0) >> 4;
            if (number >= MAX_ITEM_INDEX)
            {
                // not supported
            }
            else
            {
                auto modelOffset = group * MAX_ITEM_INDEX + number;
                c->Wing.Type     = MODEL_ITEM + modelOffset;
            }
        }

        offset += 2;
    }

    // Helper:
    const int oldHelperType = c->Helper.Type;
    int       HelperVariant = 0;
    {
        c->Helper.Type  = -1;
        c->Helper.Level = 0;

        if (Equipment[offset] != 0xFF || Equipment[offset + 1] != 0xFF)
        {
            short number     = Equipment[offset + 1] + ((Equipment[offset] & 0xF) << 8);
            short itemNumber = number & (MAX_ITEM_INDEX - 1);
            HelperVariant    = (Equipment[offset] & 0xE) >> 1;
            BYTE group       = (Equipment[offset] & 0xF0) >> 4;
            auto modelOffset = group * MAX_ITEM_INDEX + itemNumber;
            c->Helper.Type   = MODEL_ITEM + modelOffset;
        }

        // offset += 2;
    }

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

    c->EtcPart = 0;
    if ((flags & 0x20) > 0)
    {
        c->EtcPart = PARTS_LION;
    }

    ChangeChaosCastleUnit(c);
    SetCharacterScale(c);
}
