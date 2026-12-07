// Purpose: Private declarations for Crywolf encounter and interface state.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Crywolf encounter state, visuals and legacy client entry points.
// Invariant: map behavior stays scoped to its owning world.

#pragma once

extern bool LogOut;
extern bool    View_Bal;
extern char    Suc_Or_Fail;
extern char    View_Suc_Or_Fail;
extern float   Deco_Insert;
extern char    Message_Box;
extern wchar_t Box_String[2][200];
extern int     Dark_elf_Num;
extern int     Button_Down;
extern int     BackUp_Key;
extern int     Val_Hp;
extern int     m_iHour, m_iMinute;
extern DWORD   m_dwSyncTime;
extern int     Delay;
extern int     Add_Num;
extern bool    Dark_Elf_Check;
extern int     iNextNotice;

extern BYTE       Rank;
extern int        Exp;
extern BYTE       Ranking[5];
extern CLASS_TYPE HeroClass[5];
extern int        HeroScore[5];
extern wchar_t    HeroName[5][MAX_USERNAME_SIZE + 1];

extern int  BackUpMin;
extern bool TimeStart;
extern int  Delay_Add_inter;
extern bool View_End_Result;
extern int  nPastTick;
extern int  BackUpTick;

extern BYTE m_OccupationState;
extern BYTE m_CrywolfState;
extern int  m_StatueHP;
