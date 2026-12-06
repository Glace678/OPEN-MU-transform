// 职责：连接生态模拟、坐骑动作和显示位姿，不暴露给场景外调用者。
// 不变量：固定步长语义仅在主线程内同步生效，显示位姿不能反馈到模拟。
#pragma once

#include "GOBoid.h"
#include <array>
#include <cstdint>

extern int EnableEvent;

namespace mu::boid
{
enum class Population { Flock, Fish, Mounts, Preview };
enum class DustSource { Fenrir, Horse, Pegasus };

int SimRandom();
std::array<std::uint64_t, 3> RandomDrawCounts();
bool SimChance(int interval);

void TickFlock();
void ResetFlockWorld();
void TickFish();
void DrawEventLight();
bool StepMount(OBJECT* object, bool force);
void InvalidateMountPose(const OBJECT* object);
bool RiderAttached(const OBJECT* mount);
void AlignMountedBody(OBJECT* mount);
void UpdateMountAction(OBJECT* mount, OBJECT* owner, BMD* model, bool force);
void EmitMountDust(OBJECT* mount, OBJECT* owner, DustSource source);
void EmitFenrirFeet(OBJECT* mount, OBJECT* owner, BMD* model);
void EmitHorseFeet(OBJECT* mount, OBJECT* owner, BMD* model);
void EmitHorseBreath(OBJECT* mount, OBJECT* owner, BMD* model);
void EmitHorseAttack(OBJECT* mount, BMD* model);
void EmitHorseExtState(OBJECT* mount, OBJECT* owner);
void EmitHelperSparks(OBJECT* mount, OBJECT* owner);

int CreateDragon(OBJECT* object, int slot);
int CreateAtlanseFish(OBJECT* object);
void MoveBird(OBJECT* object);
void MoveBat(OBJECT* object);
void MoveButterFly(OBJECT* object);
void MoveHeavenBug(OBJECT* object, int slot);
void MoveEagle(OBJECT* object);
void MoveTornado(OBJECT* object);
void MoveBoidGroup(OBJECT* object, int slot);

class DisplayPose
{
public:
    DisplayPose(OBJECT& object, Population population);
    ~DisplayPose();
    DisplayPose(const DisplayPose&) = delete;
    DisplayPose& operator=(const DisplayPose&) = delete;

private:
    OBJECT& object_;
    vec3_t position_, angle_;
    float animation_;
};
}
