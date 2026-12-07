// Purpose: Format the character panel from prepared stat and equipment snapshots.
// Entry points: Character panel level table and physical, defense, and spell rows.
// Collaborators: Shared side-panel canvas and localized stat text.
// Invariant: Formatting is independent of the equipment and buff computations.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/Chat/Chat.h"
#include "UI/NewUI/Character/NewUICharacterInfoWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzCharacter.h"
#include "UI/Legacy/UIControls.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/SceneCore.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzInfomation.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "UI/Legacy/UIManager.h"
#include "Network/Server/ServerListManager.h"
#include "I18N/All.h"

using namespace SEASON3B;

using namespace UI::CharacterInfo;

void SEASON3B::CNewUICharacterInfoWindow::RenderTableTexts()
{
    wchar_t strLevel[128];
    wchar_t strExp[128];
    wchar_t strPoint[128];

    mu_swprintf(strLevel, I18N::Game::LevelUResetsU, CharacterAttribute->Level, CharacterAttribute->Resets);
    mu_swprintf(strExp, I18N::Game::EXPI64dI64d,
                static_cast<unsigned long long>(CharacterAttribute->Experience),
                static_cast<unsigned long long>(CharacterAttribute->NextExperience));

    if (CharacterAttribute->Level > 9)
    {
        int iMinus, iMaxMinus;
        if (CharacterAttribute->wMinusPoint == 0)
        {
            iMinus = 0;
        }
        else
        {
            iMinus = -CharacterAttribute->wMinusPoint;
        }

        iMaxMinus = -CharacterAttribute->wMaxMinusPoint;

        mu_swprintf(strPoint, L"%ls %d/%d | %ls %d/%d", I18N::Game::Create, CharacterAttribute->AddPoint,
                    CharacterAttribute->MaxAddPoint, I18N::Game::Decrease, iMinus, iMaxMinus);
    }
    else
    {
        mu_swprintf(strPoint, L"%ls %d/%d | %ls %d/%d", I18N::Game::Create, 0, 0, I18N::Game::Decrease, 0, 0);
    }

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetTextColor(230, 230, 0, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    Panel().Text(m_Pos.x + 18, m_Pos.y + 58, strLevel);

    if (CharacterAttribute->LevelUpPoint > 0)
    {
        wchar_t strLevelUpPoint[128];

        mu_swprintf(strLevelUpPoint, I18N::Game::PointD, CharacterAttribute->LevelUpPoint);
        g_pRenderText->SetFont(g_hFontBold);
        g_pRenderText->SetTextColor(255, 138, 0, 255);
        g_pRenderText->SetBgColor(0, 0, 0, 0);
        Panel().Text(m_Pos.x + 110, m_Pos.y + 58, strLevelUpPoint);
    }

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    Panel().Text(m_Pos.x + 18, m_Pos.y + 75, strExp);

    const int iAddPoint = StatPointProbability(CharacterAttribute->AddPoint, CharacterAttribute->MaxAddPoint);
    const int iMinusPoint = StatPointProbability(CharacterAttribute->wMinusPoint, CharacterAttribute->wMaxMinusPoint);

    wchar_t strPointProbability[128];
    mu_swprintf(strPointProbability, I18N::Game::DD1907, iAddPoint, iMinusPoint);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetTextColor(76, 197, 254, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    Panel().Text(m_Pos.x + 18, m_Pos.y + 88, strPointProbability);

    g_pRenderText->SetTextColor(76, 197, 254, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    Panel().Text(m_Pos.x + 18, m_Pos.y + 101, strPoint);
}

namespace
{
bool HasActiveHelper(int type)
{
    auto& helper = CharacterMachine->Equipment[EQUIPMENT_HELPER];
    return helper.Type == type && helper.Durability != 0 && IsRequireEquipItem(&helper) && !helper.bExpiredPeriod;
}

void SetSecondaryColor(bool boosted)
{
    if (boosted)
        g_pRenderText->SetTextColor(255, 0, 240, 255);
    else
        g_pRenderText->SetTextColor(255, 255, 255, 255);
}

template <std::size_t N>
void FormatDefense(wchar_t (&text)[N], const DefenseStats& defense)
{
    if (defense.block > 0)
    {
        const int bonus = defense.blockBonus + (defense.fullSet ? defense.block / 10 : 0);
        if (defense.fullSet || bonus)
            mu_swprintf(text, I18N::Game::DefenseRateDDD, defense.defense, defense.block, bonus);
        else
            mu_swprintf(text, I18N::Game::DefenseRateDD, defense.defense, defense.block);
    }
    else if (defense.fullSet)
        mu_swprintf(text, I18N::Game::DefenseDD, defense.defense, defense.setDefenseBonus);
    else
        mu_swprintf(text, I18N::Game::DefenseD, defense.defense);
}
}

void SEASON3B::CNewUICharacterInfoWindow::RenderPrimaryStat(
    int row, const wchar_t* label, int value, bool secretPotion, bool bonus)
{
    g_pRenderText->SetFont(g_hFontBold);
    if (secretPotion)
        g_pRenderText->SetTextColor(255, 120, 0, 255);
    else if (bonus)
        g_pRenderText->SetTextColor(100, 150, 255, 255);
    else
        g_pRenderText->SetTextColor(230, 230, 0, 255);
    wchar_t text[32];
    mu_swprintf(text, L"%d", value);
    g_pRenderText->SetBgColor(0);
    Panel().Text(m_Pos.x + 12, m_Pos.y + row + 6, label, 74, 0, RT3_SORT_CENTER);
    Panel().Text(m_Pos.x + 86, m_Pos.y + row + 6, text, 86, 0, RT3_SORT_CENTER);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderAttribute()
{
    const auto& solo = Network::SoloSheet::HeroStats();
    const int baseClass = gCharacterManager.GetBaseClass(Hero->Class);
    const int dexterity = solo.Resolve(2, CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity);
    const auto equipment = ReadEquipmentModifiers();

    const int strength = solo.Resolve(1, CharacterAttribute->Strength + CharacterAttribute->AddStrength);
    RenderPrimaryStat(HEIGHT_STRENGTH, I18N::Game::STR, strength,
                      g_isCharacterBuff((&Hero->Object), eBuff_SecretPotion1),
                      CharacterAttribute->AddStrength != 0);
    RenderAttackStats(ReadAttackStats(equipment, dexterity), equipment.pvpAttack380 + equipment.pvpAttackHarmony);

    RenderPrimaryStat(HEIGHT_DEXTERITY, I18N::Game::AGI, dexterity,
                      g_isCharacterBuff((&Hero->Object), eBuff_SecretPotion2),
                      CharacterAttribute->AddDexterity != 0);
    RenderDefenseStats(ReadDefenseStats(equipment, baseClass), baseClass, equipment);
    RenderVitalityStats(baseClass);
    RenderEnergyStats(baseClass, dexterity, equipment);

    if (baseClass == CLASS_DARK_LORD)
    {
        const int command = solo.Resolve(5, CharacterAttribute->Charisma + CharacterAttribute->AddCharisma);
        RenderPrimaryStat(HEIGHT_CHARISMA, I18N::Game::Command, command,
                          g_isCharacterBuff((&Hero->Object), eBuff_SecretPotion5),
                          CharacterAttribute->AddCharisma != 0);
    }
}

void SEASON3B::CNewUICharacterInfoWindow::RenderAttackStats(const AttackStats& attack, int pvpBonus)
{
    wchar_t text[256];
    const auto& solo = Network::SoloSheet::HeroStats();
    if (solo.Active())
        mu_swprintf(text, I18N::Game::DmgRateDDD, solo.Resolve(6, 0), solo.Resolve(7, 0), solo.Resolve(13, 0));
    else if (attack.rating > 0)
        mu_swprintf(text, I18N::Game::DmgRateDDD, attack.damage.minimum, attack.damage.maximum, attack.rating);
    else
        mu_swprintf(text, I18N::Game::DmgDD, attack.damage.minimum, attack.damage.maximum);

    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    if (attack.enhanced)
        g_pRenderText->SetTextColor(100, 150, 255, 255);
    else
        g_pRenderText->SetTextColor(255, 255, 255, 255);
    if (g_isCharacterBuff((&Hero->Object), eBuff_Hellowin2) ||
        g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll3) ||
        g_isCharacterBuff((&Hero->Object), eBuff_CherryBlossom_Petal))
        g_pRenderText->SetTextColor(255, 0, 240, 255);

    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_STRENGTH + 25, text);
    if (attack.pvpRating <= 0)
        return;
    if (pvpBonus != 0)
        mu_swprintf(text, I18N::Game::AttackRateDD, attack.pvpRating, pvpBonus);
    else
        mu_swprintf(text, I18N::Game::AttackRateD, attack.pvpRating);
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_STRENGTH + 38, text);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderDefenseStats(
    const DefenseStats& defense, int baseClass, const EquipmentModifiers& equipment)
{
    wchar_t text[256];
    const auto& solo = Network::SoloSheet::HeroStats();
    if (solo.Active())
        mu_swprintf(text, I18N::Game::DefenseRateDD, solo.Resolve(12, 0), solo.Resolve(14, 0));
    else
        FormatDefense(text, defense);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetBgColor(0);
    SetSecondaryColor(g_isCharacterBuff((&Hero->Object), eBuff_Hellowin3) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll2) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_Def_up_Ourforces));
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_DEXTERITY + 24, text);

    const bool magic = baseClass == CLASS_WIZARD || baseClass == CLASS_SUMMONER;
    const WORD speed = magic ? CharacterAttribute->MagicSpeed : CharacterAttribute->AttackSpeed;
    mu_swprintf(text, I18N::Game::AttackSpeedD, speed);
    SetSecondaryColor(g_isCharacterBuff((&Hero->Object), eBuff_Hellowin1) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll1) ||
                      HasActiveHelper(ITEM_DEMON) || HasActiveHelper(ITEM_PET_SKELETON));
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_DEXTERITY + 37, text);

    const int pvpRate = CharacterAttribute->SuccessfulBlockingPK + equipment.masterPvpDefense;
    if (equipment.pvpDefense380 != 0 || equipment.pvpDefenseHarmony != 0)
        mu_swprintf(text, I18N::Game::DefenseRateDD2110, pvpRate,
                    equipment.pvpDefense380 + equipment.pvpDefenseHarmony);
    else
        mu_swprintf(text, I18N::Game::DefenseRateD, pvpRate);
    SetSecondaryColor(false);
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_DEXTERITY + 50, text);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderVitalityStats(int baseClass)
{
    const bool secretPotion = g_isCharacterBuff((&Hero->Object), eBuff_SecretPotion3);
    const bool battleBonus = g_isCharacterBuff((&Hero->Object), eBuff_Hp_up_Ourforces);
    if (!secretPotion && battleBonus)
        CharacterMachine->CalculateAll();
    const auto& solo = Network::SoloSheet::HeroStats();
    const int vitality = solo.Resolve(3, CharacterAttribute->Vitality + CharacterAttribute->AddVitality);
    RenderPrimaryStat(HEIGHT_VITALITY, I18N::Game::STA, vitality, secretPotion,
                      battleBonus || CharacterAttribute->AddVitality != 0);

    wchar_t text[256];
    const auto maximum = gCharacterManager.IsMasterLevel(Hero->Class) ? Master_Level_Data.wMaxLife
                                                                    : CharacterAttribute->LifeMax;
    mu_swprintf(text, I18N::Game::HPDD, CharacterAttribute->Life, maximum);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetBgColor(0);
    SetSecondaryColor(g_isCharacterBuff((&Hero->Object), eBuff_Hellowin4) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll5) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_CherryBlossom_RiceCake) ||
                      HasActiveHelper(ITEM_SPIRIT_OF_GUARDIAN));
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_VITALITY + 24, text);
    if (baseClass != CLASS_RAGEFIGHTER)
        return;
    mu_swprintf(text, I18N::Game::MeleeDamageD, 50 + vitality / 10);
    Panel().Text(m_Pos.x + 20, m_Pos.y + HEIGHT_VITALITY + 37, text);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderSpellDamage(int y, const SpellDamage& spell, bool curse)
{
    wchar_t text[256];
    const auto& solo = Network::SoloSheet::HeroStats();
    if (curse)
    {
        if (solo.Active())
            mu_swprintf(text, I18N::Game::CurseSpellDD1694, solo.Resolve(10, 0), solo.Resolve(11, 0));
        else if (spell.showWeaponBonus)
            mu_swprintf(text, I18N::Game::CurseSpellDDD, spell.damage.minimum, spell.damage.maximum, spell.weaponBonus);
        else
            mu_swprintf(text, I18N::Game::CurseSpellDD1694, spell.damage.minimum, spell.damage.maximum);
    }
    else
    {
        if (solo.Active())
            mu_swprintf(text, I18N::Game::WizardryDmgDD216, solo.Resolve(8, 0), solo.Resolve(9, 0));
        else if (spell.showWeaponBonus)
            mu_swprintf(text, I18N::Game::WizardryDmgDDD, spell.damage.minimum, spell.damage.maximum,
                        spell.weaponBonus);
        else
            mu_swprintf(text, I18N::Game::WizardryDmgDD216, spell.damage.minimum, spell.damage.maximum);
        g_pRenderText->SetBgColor(0);
        SetSecondaryColor(g_isCharacterBuff((&Hero->Object), eBuff_Hellowin2) ||
                          g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll4) ||
                          g_isCharacterBuff((&Hero->Object), eBuff_CherryBlossom_Petal));
    }
    Panel().Text(m_Pos.x + 18, m_Pos.y + y, text);
}

void SEASON3B::CNewUICharacterInfoWindow::RenderEnergyStats(
    int baseClass, int dexterity, const EquipmentModifiers& equipment)
{
    const int energy = Network::SoloSheet::HeroStats().Resolve(
        4, CharacterAttribute->Energy + CharacterAttribute->AddEnergy);
    RenderPrimaryStat(HEIGHT_ENERGY, I18N::Game::ENG, energy, g_isCharacterBuff((&Hero->Object), eBuff_SecretPotion4),
                      CharacterAttribute->AddEnergy != 0);
    wchar_t text[256];
    const auto maximum = gCharacterManager.IsMasterLevel(Hero->Class) ? Master_Level_Data.wMaxMana
                                                                    : CharacterAttribute->ManaMax;
    mu_swprintf(text, I18N::Game::ManaDD, CharacterAttribute->Mana, maximum);
    g_pRenderText->SetFont(g_hFont);
    g_pRenderText->SetBgColor(0);
    SetSecondaryColor(g_isCharacterBuff((&Hero->Object), eBuff_Hellowin5) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_EliteScroll6) ||
                      g_isCharacterBuff((&Hero->Object), eBuff_CherryBlossom_Liguor));

    int y = HEIGHT_ENERGY + 24;
    Panel().Text(m_Pos.x + 18, m_Pos.y + y, text);
    if (baseClass == CLASS_WIZARD || baseClass == CLASS_DARK || baseClass == CLASS_SUMMONER)
        RenderSpellDamage(y += 13, ReadWizardry(equipment), false);
    if (baseClass == CLASS_SUMMONER)
        RenderSpellDamage(y += 13, ReadCurse(), true);
    y += 13;
    if (baseClass == CLASS_KNIGHT || baseClass == CLASS_DARK || baseClass == CLASS_DARK_LORD)
    {
        int modifier = 0;
        if (baseClass == CLASS_KNIGHT)
            modifier = energy / 10;
        if (baseClass == CLASS_DARK_LORD)
            modifier = energy / 20;
        mu_swprintf(text, I18N::Game::SkillDamageD, 200 + modifier);
        Panel().Text(m_Pos.x + 20, m_Pos.y + y, text);
    }
    if (baseClass == CLASS_RAGEFIGHTER)
    {
        mu_swprintf(text, I18N::Game::DivineDamageRoarSlasherD, 50 + energy / 10);
        Panel().Text(m_Pos.x + 20, m_Pos.y + y, text);
        mu_swprintf(text, I18N::Game::AOEDamageDarkSideD, 100 + (dexterity / 8 + energy / 10));
        Panel().Text(m_Pos.x + 20, m_Pos.y + y + 13, text);
    }
}
