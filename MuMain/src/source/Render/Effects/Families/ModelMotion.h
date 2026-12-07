// 职责：显式传递同一个动作的上下文。
// 入口：Dispatch。
// 上游：生命周期和固定步时钟。
// 下游：各视觉族的动作单元。
// 不变量：临时向量与活动槽不逃逸本次动作。
#pragma once
#include "Outcome.h"
void        CheckTargetRange(OBJECT* o);
extern BYTE g_byUpperBoneLocation[7];
namespace EffectFamilies
{
struct ModelMotion
{
    OBJECT* o;
    int     iIndex;
    vec3_t& Light;
    vec3_t& Angle;
    int&    Index;
    vec3_t& p;
    vec3_t& Position;
    float (&Matrix)[3][4];
    float&  Height;
    float&  Luminosity;
    Outcome Dispatch();
    Outcome On9();
    Outcome OnBitmapShiny6();
    Outcome OnBitmapLight();
    Outcome OnModelBigMeteo1();
    Outcome OnModelSnow2();
    Outcome OnModelBone1();
    Outcome OnModelSnow1();
    Outcome OnModelTotemgolemPart1();
    Outcome OnModelShadowPawnAnkleLeft();
    Outcome OnModelFeatherForeign();
    Outcome OnBitmapJointForce();
    Outcome OnModelFeather();
    Outcome OnBitmapRingOfGradation();
    Outcome OnModelEffectUmbrellaDie();
    Outcome OnModelEffectUmbrellaGold();
    Outcome OnModelEffectEgGuardiandefenderAttack2();
    Outcome OnBitmapShiny4();
    Outcome OnModelSummonerEquipHeadLagul();
    Outcome OnBitmapFire1();
    Outcome OnModelEffectBrokenIce0();
    Outcome OnModelIce();
    void    FollowFrozenOwner();
    Outcome OnModelFire();
    Outcome OnModelStreamoficebreath();
    Outcome OnBitmapMagic1();
    Outcome OnModelSwellOfMagicpower();
    Outcome OnModelSwellOfMagicpowerBuffEff();
    Outcome OnModelStarShine();
    Outcome OnBitmapSpark2();
    Outcome OnBitmapSpark1();
    Outcome OnBitmapEnergy();
    Outcome OnModelLightningOrb();
    Outcome OnBitmapLightning1();
    Outcome OnBitmapJointThunder1();
    Outcome OnModelSkillFuryStrike1();
    Outcome OnModelSkillFuryStrike3();
    Outcome OnModelSkillFuryStrike2();
    Outcome OnModelSkillFuryStrike4();
    Outcome OnModelSkillFuryStrike6();
    Outcome OnModelSkillFuryStrike5();
    Outcome OnModelSkillFuryStrike7();
    Outcome OnModelSkillFuryStrike8();
    Outcome OnModelEffectSapitresAttack1();
    Outcome OnModelWoosistone();
    Outcome OnModelGate();
    Outcome OnModelStoneCoffin();
    Outcome OnModelPiercing1();
    Outcome OnModelArrowGamble();
    Outcome OnModelArrowsre06();
    Outcome HandleArrowsre06WhenSubTypeIs0();
    Outcome HandleArrowsre06WhenSubTypeIs1();
    Outcome HandleLightWhenSubTypeIs2();
    void    HandleBigMeteo1WhenTerrainWallIndexTWNOGROUNDNotTWNOGROUND();
    void    HandleEffectBrokenIce0WhenSubTypeIs0();
    void    HandleEffectBrokenIce0WhenSubTypeIs1();
    void    HandleEffectBrokenIce0WhenSubTypeIs2();
    void    HandleFireEachIBeforeMAXCHARACTERSCLIENT(auto& i);
    void    HandleFireOtherwiseSubTypeIs5();
    void    HandleFireWhenPosition2BeforeHeight(bool& success);
    void    HandleFireWhenSubTypeIs0OrSubTypeIs2OrSubTypeIs4OrSubTypeIs6OrSu();
    void    HandleFireWhenSubTypeIs4(auto& Height, auto& success);
    void    HandleFireWhenSuccess(auto& Height);
    void    HandleFireWhenWallNotTWNOGROUND(bool& success);
    void    HandleIceOtherwiseOwnerAfterCurrentActionNot2();
    void    HandleIceOtherwiseOwnerAfterTypeIsMODELPLAYER();
    void    HandleIceWhenAnimationFrameAtLeast5F();
    void    HandleIceWhenOwnerAfterCurrentActionAtLeastPLAYERWALKMALEAndOwn();
    void    HandleIceWhenOwnerAfterTypeIsMODELPLAYER();
    void    HandleIceWhenSubTypeIs1();
    void    HandleLightningOrbWhenSubTypeIs1(auto& fRot);
    void    HandleShiny6WhenPModelAfterBonesIBoneDummy(auto& iBone, auto& pModel, auto& vRelativePos, auto& vWorldPos);
    void    HandleShiny6WhenRandFpsCheck2(auto& vWorldPos);
    void    HandleTotemgolemPart1OtherwisePosition2Direction2AtMostHeight();
    void    HandleTotemgolemPart1OtherwiseSubTypeIs0();
    void    HandleTotemgolemPart1WhenPosition2Direction2AtMostHeight();
    void    HandleTotemgolemPart1WhenSubTypeIs0();
};
}
