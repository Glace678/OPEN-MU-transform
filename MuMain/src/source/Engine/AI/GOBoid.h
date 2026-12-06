// 职责：为场景和界面提供生态群落与坐骑的稳定调用接口。
// 不变量：保留入口签名；模拟和渲染不共享可变位姿。
#ifndef __GOBOID_H__
#define __GOBOID_H__

#include "Engine/Object/ZzzObject.h"

bool CreateMountSub(int Type, vec3_t Position, OBJECT* Owner, OBJECT* o, int SubType = 0, int LinkBone = 0);
void CreateMount(int Type, vec3_t Position, OBJECT* Owner, int SubType = 0, int LinkBone = 0);
bool MoveMount(OBJECT* o, bool bForceRender = false);
void MoveMounts(void);
bool RenderMount(OBJECT* o, bool bForceRender = false);
void RenderMount(void);
void RenderDarkHorseSkill(OBJECT* o, BMD* b);
void RenderSkillEarthQuake(CHARACTER* c, OBJECT* o, BMD* b, int iMaxSkill = 30);
void DeleteMount(OBJECT* Owner);
bool IsMount(ITEM* pItem);

void MoveBoids(void);
void RenderBoids(bool bAfterCharacter = false);
void DeleteBoids(void);

void MoveFishs(void);
void RenderFishs(void);

#endif  // __GOBOID_H__
