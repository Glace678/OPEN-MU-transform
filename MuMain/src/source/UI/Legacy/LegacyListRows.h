// Purpose: typed storage for the rows used by legacy lists.
// Collaborators: UIControls and the guild, shop, mail and whisper list owners.
// Invariant: these records preserve the legacy field order and array sizes.
#pragma once
typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t m_szID[MAX_USERNAME_SIZE + 1];
    wchar_t m_szText[MAX_TEXT_LENGTH + 1];
    int     m_iType;
    int     m_iColor;
    UINT    m_uiEmptyLines;
} WHISPER_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t m_szID[MAX_USERNAME_SIZE + 1];
    BYTE    m_Number;
    BYTE    m_Server;
    BYTE    m_GuildStatus;
} GUILDLIST_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t m_szPattern[MAX_ITEM_NAME + 1];
} FILTERLIST_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    DWORD   m_dwUIID;
    wchar_t m_szTitle[64];
    int     m_iStatus;
} WINDOWLIST_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    DWORD   m_dwLetterID;
    wchar_t m_szID[MAX_USERNAME_SIZE + 1];
    wchar_t m_szText[MAX_TEXT_LENGTH + 1];
    wchar_t m_szDate[16];
    wchar_t m_szTime[16];
    BOOL    m_bIsRead;
} LETTERLIST_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t m_szText[MAX_LETTERTEXT_LENGTH + 1];
} LETTER_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t m_szContent[60];
} GUILDLOG_TEXT;
typedef struct
{
    BOOL    m_bIsSelected;
    BYTE    GuildMark[64];
    wchar_t szName[MAX_GUILDNAME + 1];
    int     nMemberCount;
} UNIONGUILD_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t szName[MAX_GUILDNAME + 1];
    int     nCount;
    BYTE    byIsGiveUp;
    BYTE    bySeqNum;
} BCDECLAREGUILD_TEXT;

typedef struct tagMOVECOMMAND_TEXT
{
    BOOL    m_bIsSelected;
    BOOL    m_bCanMove;
    wchar_t szMainMapName[32];  //. Main map name
    wchar_t szSubMapName[32];   //. Substitute map name
    int     iReqLevel;          //. required level
    int     iReqZen;            //. required zen
    int     iGateNum;           //. Gate number
} MOVECOMMAND_TEXT;

typedef struct
{
    BOOL    m_bIsSelected;
    wchar_t szName[MAX_GUILDNAME + 1];
    BYTE    byJoinSide;
    BYTE    byGuildInvolved;
    int     iGuildScore;
} BCGUILD_TEXT;

typedef struct _UNMIX_TEXT
{
    BOOL m_bIsSelected;
    int  m_iInvenIdx;
    char m_cLevel;

    _UNMIX_TEXT() : m_bIsSelected(false), m_iInvenIdx(-1), m_cLevel(-1) {}
} UNMIX_TEXT;

typedef struct _SOCKETLIST_TEXT
{
    BOOL    m_bIsSelected;
    int     m_iSocketIndex;
    wchar_t m_szText[64 + 1];
} SOCKETLIST_TEXT;
