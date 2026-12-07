// 职责：公开飘带动作共享的历史接口。
// 入口：At、BirthLifetime 与 TrackJointSprite。
// 上游：分族的关节动作。
// 下游：环形历史与发射记录。
// 不变量：不存在以裸槽指针保存的跨帧命令。
#pragma once
using JointQuad = vec3_t[4];
bool IsValidJointPosition(const vec3_t pos);
void UpdateJointTargetPosition(JOINT* o, vec3_t OBJECT::* eye);
namespace RibbonRuntime
{
constexpr float AttachedLifetime = 1.0e9f;
void            DrawJointRibbon(JOINT* o, float scrollPhase);
JointQuad&      At(JOINT* joint, int age);
double          JointTimeMs();
float           BirthLifetime(JOINT* joint);
bool            CopyJointTargetTransform(JOINT* joint);
void            MoveAttachedJointTrail(JOINT* joint, bool rotate);
void            TrackJointLight(float x, float y, vec3_t light, int range, vec3_t* buffer);
void            TrackJointSprite(int type, vec3_t pos, float scale, vec3_t light, OBJECT* owner, float rotation = 0.f,
                                 int subtype = 0);
}
