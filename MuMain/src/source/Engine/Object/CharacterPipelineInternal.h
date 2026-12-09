#pragma once

// Cross-unit character operations which are not general client API.
// The legacy ABI lives in ZzzCharacter.h; these entries connect the update and visual stages.
#include "Engine/Object/ZzzCharacter.h"

extern float g_fBoneSave[10][3][4];
extern int g_iLimitAttackTime;
extern vec3_t BossHeadPosition;
void RegisterBuff(eBuffState buff, OBJECT* object, int bufftime = 0);
void UnRegisterBuff(eBuffState buff, OBJECT* object);

extern int CurrentSkill;
BOOL PlayMonsterSound(OBJECT* object);
void PlayWalkSound();
void CalcAddPosition(OBJECT* object, float x, float y, float z, vec3_t position);
void CalcStopTime();
void HeroAttributeCalc(CHARACTER* character);
void PushingCharacter(CHARACTER* character, OBJECT* object);
void DeadCharacter(CHARACTER* character, OBJECT* object, BMD* model);
void AnimationCharacter(CHARACTER* character, OBJECT* object, BMD* model);
void CreateWeaponBlur(CHARACTER* character, OBJECT* object, BMD* model);
void AttackEffect(CHARACTER* character);
void MoveMonsterClient(CHARACTER* character, OBJECT* object);
void MoveCharacter(CHARACTER* character, OBJECT* object);
void MoveCharacterVisual(CHARACTER* character, OBJECT* object);
void RenderBrightEffect(BMD* model, int bitmap, int link, float scale, vec3_t light, OBJECT* object);
void RenderEye(OBJECT* object, int left, int right, float size = 1.f);

namespace Engine::Characters::Actions
{
void SetNonPlayerBasicAttack(CHARACTER* character, OBJECT* object);
void PlayBasicAttackSound(CHARACTER* character, OBJECT* object);
}

void StepLinkObjectVisuals(float x, float y, float z, CHARACTER* character, PART_t* part, int modelType,
                           int level, int option1, bool link, bool translate, bool rightHandItem = true);
void StepGradeObjectVisuals(CHARACTER* character);
