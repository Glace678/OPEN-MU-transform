// Application-wide legacy buff access; Core utilities do not own gameplay state.
#pragma once

#include "GameLogic/Buffs/w_BuffStateSystem.h"

extern BuffStateSystemPtr g_BuffSystem;

BuffScriptLoader& TheBuffInfo();

BuffStateSystem& TheBuffStateSystem();

BuffTimeControl& TheBuffTimeControl();

BuffStateValueControl& TheBuffStateValueControl();

//Character Buff
// Historical Webzen naming quirk: 8 callers in GMEmpireGuardian1..4.cpp rely on
// g_isNotCharacterBuff(o) returning o->m_BuffMap.isBuff() ("has any active buff").
// Do NOT invert this macro; parenthesize (o) for expression safety.
#define g_isNotCharacterBuff(o) ((o)->m_BuffMap.isBuff())

#define g_isCharacterBuff(o, bufftype) ((o)->m_BuffMap.isBuff(bufftype))

#define g_isCharacterBufflist(o, bufftypelist) ((o)->m_BuffMap.isBuff(bufftypelist))

#define g_TokenCharacterBuff(o, bufftype) ((o)->m_BuffMap.TokenBuff(bufftype))

#define g_CharacterBuffCount(o, bufftype) ((o)->m_BuffMap.GetBuffCount(bufftype))

#define g_CharacterBuffSize(o) ((o)->m_BuffMap.GetBuffSize())

#define g_CharacterBuff(o, iterindex) ((o)->m_BuffMap.GetBuff(iterindex))

#define g_CharacterRegisterBuff(o, bufftype) ((o)->m_BuffMap.RegisterBuff(bufftype))

#define g_CharacterRegisterBufflist(o, bufftypelist) ((o)->m_BuffMap.RegisterBuff(bufftypelist))

#define g_CharacterUnRegisterBuff(o, bufftype) ((o)->m_BuffMap.UnRegisterBuff(bufftype))

#define g_CharacterUnRegisterBuffList(o, bufftypelist) ((o)->m_BuffMap.UnRegisterBuff(bufftypelist))

#define g_CharacterCopyBuff(outObj, inObj) ((outObj)->m_BuffMap.m_Buff = (inObj)->m_BuffMap.m_Buff)

#define g_CharacterClearBuff(o) ((o)->m_BuffMap.ClearBuff())

//TheBuffInfo
#define g_BuffInfo(buff) TheBuffInfo().GetBuffinfo(buff)

#define g_IsBuffClass(buff) TheBuffInfo().IsBuffClass(buff)

//TheBuffTimeControl
#define g_RegisterBuffTime(bufftype, curbufftime) TheBuffTimeControl().RegisterBuffTime(bufftype, curbufftime)

#define g_UnRegisterBuffTime(bufftype) TheBuffTimeControl().UnRegisterBuffTime(bufftype)

#define g_BuffStringTime(bufftype, timeText) TheBuffTimeControl().GetBuffStringTime(bufftype, timeText)

#define g_StringTime(time, timeText, issecond) TheBuffTimeControl().GetStringTime(time, timeText, issecond)

//TheBuffStateValueControl
#define g_BuffStateValue(type) TheBuffStateValueControl().GetValue(type)

#define g_BuffToolTipString(outstr, type) TheBuffStateValueControl().GetBuffInfoString(outstr, type)

#define g_BuffStateValueString(outstr, type) TheBuffStateValueControl().GetBuffValueString(outstr, type)

#ifdef CSK_DEBUG_RENDER_BOUNDINGBOX
extern bool g_bRenderBoundingBox;
#endif  // CSK_DEBUG_RENDER_BOUNDINGBOX
