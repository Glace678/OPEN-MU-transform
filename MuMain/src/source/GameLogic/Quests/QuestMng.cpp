//*****************************************************************************
// File: CQuestMng.cpp
//*****************************************************************************

#include "stdafx.h"
#include "QuestMng.h"
#include "I18N/All.h"

#include "Core/Platform/CrtDbg.h"

#include "UI/NewUI/NewUISystem.h"
#include "Core/Utilities/UsefulDef.h"

#define QM_NPCDIALOGUE_FILE   L"Data\\Local\\NPCDialogue.bmd"
#define QM_QUESTPROGRESS_FILE L"Data\\Local\\QuestProgress.bmd"

#define QM_QUESTWORDS_FILE \
    std::wstring(L"Data\\Local\\" + g_strSelectedML + L"\\QuestWords_" + g_strSelectedML + L".bmd").c_str()

CQuestMng g_QuestMng;

CQuestMng::CQuestMng()
{
    m_nNPCIndex = 0;
    m_szNPCName = nullptr;
}

CQuestMng::~CQuestMng() {}

void CQuestMng::LoadQuestScript()
{
    LoadNPCDialogueScript();
    LoadQuestProgressScript();
    LoadQuestWordsScript();
}

void CQuestMng::LoadNPCDialogueScript()
{
    FILE* fp = ::_wfopen(QM_NPCDIALOGUE_FILE, L"rb");
    if (fp == NULL)
    {
        wchar_t szMessage[256];
        mu_swprintf(szMessage, L"%ls file not found.\r\n", QM_NPCDIALOGUE_FILE);
        g_ErrorReport.Write(szMessage);
        ::MessageBox(g_hWnd, szMessage, NULL, MB_OK);
        ::PostMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    const int    nSize = sizeof(DWORD) + sizeof(SNPCDialogue);
    BYTE         abyBuffer[nSize];
    DWORD        dwIndex = 0;
    SNPCDialogue sNPCDialogue;

    while (0 != ::fread(abyBuffer, nSize, 1, fp))
    {
        ::BuxConvert(abyBuffer, nSize);

        ::memcpy(&dwIndex, abyBuffer, sizeof(DWORD));
        ::memcpy(&sNPCDialogue, abyBuffer + sizeof(DWORD), sizeof(SNPCDialogue));

        m_mapNPCDialogue.insert(std::make_pair(dwIndex, sNPCDialogue));
    }

    ::fclose(fp);
}

void CQuestMng::LoadQuestProgressScript()
{
    FILE* fp = ::_wfopen(QM_QUESTPROGRESS_FILE, L"rb");
    if (fp == NULL)
    {
        wchar_t szMessage[256];
        ::mu_swprintf(szMessage, L"%ls file not found.\r\n", QM_QUESTPROGRESS_FILE);
        g_ErrorReport.Write(szMessage);
        ::MessageBox(g_hWnd, szMessage, NULL, MB_OK);
        ::PostMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    const int      nSize = sizeof(DWORD) + sizeof(SQuestProgress);
    BYTE           abyBuffer[nSize];
    DWORD          dwIndex = 0;
    SQuestProgress sQuestProgress;

    while (0 != ::fread(abyBuffer, nSize, 1, fp))
    {
        ::BuxConvert(abyBuffer, nSize);

        ::memcpy(&dwIndex, abyBuffer, sizeof(DWORD));
        ::memcpy(&sQuestProgress, abyBuffer + sizeof(DWORD), sizeof(SQuestProgress));

        m_mapQuestProgress.insert(std::make_pair(dwIndex, sQuestProgress));
    }

    ::fclose(fp);
}

void CQuestMng::LoadQuestWordsScript()
{
    FILE* fp = ::_wfopen(QM_QUESTWORDS_FILE, L"rb");
    if (fp == NULL)
    {
        wchar_t szMessage[256];
        ::mu_swprintf(szMessage, L"%ls file not found.\r\n", QM_QUESTWORDS_FILE);
        g_ErrorReport.Write(szMessage);
        ::MessageBox(g_hWnd, szMessage, NULL, MB_OK);
        ::PostMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

#pragma pack(push, 1)
    struct SQuestWordsHeader
    {
        int   m_nIndex;
        short m_nWordsLen;
    };
#pragma pack(pop)

    int               nSize = sizeof(SQuestWordsHeader);
    SQuestWordsHeader sQuestWordsHeader;

    // Both buffers are reused for every record and must be cleared each time:
    // a short record following a longer one would otherwise keep the previous
    // record's tail bytes, and converting with a fixed 1024-byte source length
    // spliced that stale data onto the new string (invalid UTF-8 -> U+FFFD,
    // producing arbitrarily long strings that later overran UI stack buffers).
    char    rawWords[1024]{};
    wchar_t szWords[1024]{};

    while (0 != ::fread(&sQuestWordsHeader, nSize, 1, fp))
    {
        ::BuxConvert((BYTE*)&sQuestWordsHeader, nSize);

        const int nWordsLen = sQuestWordsHeader.m_nWordsLen;
        if (nWordsLen <= 0 || nWordsLen >= static_cast<int>(sizeof(rawWords)))
            break;

        ::memset(rawWords, 0, sizeof(rawWords));
        ::memset(szWords, 0, sizeof(szWords));

        if (1 != ::fread(rawWords, nWordsLen, 1, fp))
            break;

        ::BuxConvert((BYTE*)rawWords, nWordsLen);
        rawWords[nWordsLen] = '\0';
        // Convert exactly this record's bytes plus the explicit terminator,
        // never whatever stale bytes happen to follow in the reuse buffer.
        CMultiLanguage::ConvertFromUtf8(szWords, rawWords, nWordsLen + 1);
        szWords[1023] = L'\0';

        std::wstring strWords = szWords;
        m_mapQuestWords.insert(std::make_pair(sQuestWordsHeader.m_nIndex, strWords));
    }

    ::fclose(fp);
}

void CQuestMng::SetQuestRequestReward(const BYTE* pbyRequestRewardPacket)
{
    if (pbyRequestRewardPacket == nullptr)
        return;

    auto  pRequestRewardPacket = (LPPMSG_NPC_QUESTEXP_INFO)pbyRequestRewardPacket;
    DWORD dwQuestIndex         = pRequestRewardPacket->m_dwQuestIndex;
    int   i;

    const SQuestRequestReward* pOldRequestReward = GetRequestReward(dwQuestIndex);
    if (pOldRequestReward)
    {
        const int oldReqCount = std::min<int>(pOldRequestReward->m_byRequestCount, 5);
        for (i = 0; i < oldReqCount; ++i)
            g_pNewItemMng->DeleteItem(pOldRequestReward->m_aRequest[i].m_pItem);
        const int oldRewardCount = std::min<int>(
            static_cast<int>(pOldRequestReward->m_byGeneralRewardCount) +
                static_cast<int>(pOldRequestReward->m_byRandRewardCount),
            5);
        for (i = 0; i < oldRewardCount; ++i)
            g_pNewItemMng->DeleteItem(pOldRequestReward->m_aReward[i].m_pItem);
    }

    SQuestRequestReward sRequestReward;
    ::memset(&sRequestReward, 0, sizeof(SQuestRequestReward));

    auto pRequestPacket = (LPNPC_QUESTEXP_REQUEST_INFO)(pbyRequestRewardPacket + sizeof(PMSG_NPC_QUESTEXP_INFO));

    if (pRequestPacket->m_dwType == QUEST_REQUEST_NONE || pRequestRewardPacket->m_byRequestCount == 0)
    {
        sRequestReward.m_byRequestCount = 1;
    }
    else
    {
        sRequestReward.m_byRequestCount = std::min<BYTE>(pRequestRewardPacket->m_byRequestCount, 5);
        for (i = 0; i < sRequestReward.m_byRequestCount; ++i)
        {
            sRequestReward.m_aRequest[i].m_dwType  = pRequestPacket->m_dwType;
            sRequestReward.m_aRequest[i].m_wIndex  = pRequestPacket->m_wIndex;
            sRequestReward.m_aRequest[i].m_dwValue = pRequestPacket->m_dwValue;
#ifdef ASG_ADD_TIME_LIMIT_QUEST
            sRequestReward.m_aRequest[i].m_dwCurValue = pRequestPacket->m_dwCurValue;
#else   // ASG_ADD_TIME_LIMIT_QUEST
            sRequestReward.m_aRequest[i].m_wCurValue = pRequestPacket->m_wCurValue;
#endif  // ASG_ADD_TIME_LIMIT_QUEST
            if (pRequestPacket->m_dwType == QUEST_REQUEST_ITEM)
                sRequestReward.m_aRequest[i].m_pItem = g_pNewItemMng->CreateItemExtended(pRequestPacket->m_byItemInfo);
            ++pRequestPacket;
        }
    }

    auto pRewardPacket = (LPNPC_QUESTEXP_REWARD_INFO)(pbyRequestRewardPacket + sizeof(PMSG_NPC_QUESTEXP_INFO) +
                                                      sizeof(NPC_QUESTEXP_REQUEST_INFO) * 5);

    if (pRewardPacket->m_dwType == QUEST_REWARD_NONE || pRequestRewardPacket->m_byRewardCount == 0)
    {
        sRequestReward.m_byGeneralRewardCount = 1;
    }
    else
    {
        sRequestReward.m_byRandGiveCount = pRequestRewardPacket->m_byRandRewardCount;

        BYTE         byGeneralCount = 0;
        BYTE         byRandCount    = 0;
        SQuestReward aTempRandReward[5];
        ::memset(aTempRandReward, 0, sizeof(SQuestReward) * 5);

        const BYTE byRewardCount = std::min<BYTE>(pRequestRewardPacket->m_byRewardCount, 5);

        for (i = 0; i < byRewardCount; ++i)
        {
            if (QUEST_REWARD_TYPE(pRewardPacket->m_dwType & 0xFFE0) == QUEST_REWARD_RANDOM)
            {
                if (byRandCount < 5)
                {
                    aTempRandReward[byRandCount].m_dwType  = pRewardPacket->m_dwType & 0x1F;
                    aTempRandReward[byRandCount].m_wIndex  = pRewardPacket->m_wIndex;
                    aTempRandReward[byRandCount].m_dwValue = pRewardPacket->m_dwValue;
                    if (aTempRandReward[byRandCount].m_dwType == QUEST_REWARD_ITEM)
                        aTempRandReward[byRandCount].m_pItem =
                            g_pNewItemMng->CreateItemExtended(pRewardPacket->m_byItemInfo);
                    ++byRandCount;
                }
            }
            else
            {
                if (byGeneralCount < 5)
                {
                    sRequestReward.m_aReward[byGeneralCount].m_dwType  = pRewardPacket->m_dwType;
                    sRequestReward.m_aReward[byGeneralCount].m_wIndex  = pRewardPacket->m_wIndex;
                    sRequestReward.m_aReward[byGeneralCount].m_dwValue = pRewardPacket->m_dwValue;
                    if (pRewardPacket->m_dwType == QUEST_REWARD_ITEM)
                        sRequestReward.m_aReward[byGeneralCount].m_pItem =
                            g_pNewItemMng->CreateItemExtended(pRewardPacket->m_byItemInfo);
                    ++byGeneralCount;
                }
            }

            ++pRewardPacket;
        }

        sRequestReward.m_byGeneralRewardCount = byGeneralCount;
        BYTE byCopiedRandCount                = 0;
        for (i = 0; i < byRandCount; ++i)
        {
            if (byGeneralCount < 5)
            {
                sRequestReward.m_aReward[byGeneralCount++] = aTempRandReward[i];
                ++byCopiedRandCount;
            }
            else if (aTempRandReward[i].m_pItem != nullptr)
            {
                g_pNewItemMng->DeleteItem(aTempRandReward[i].m_pItem);
            }
        }
        sRequestReward.m_byRandRewardCount = byCopiedRandCount;
    }

    m_mapQuestRequestReward[dwQuestIndex] = sRequestReward;
}

const SQuestRequestReward* CQuestMng::GetRequestReward(DWORD dwQuestIndex)
{
    QuestRequestRewardMap::const_iterator iter = m_mapQuestRequestReward.find(dwQuestIndex);
    if (iter == m_mapQuestRequestReward.end())
        return NULL;

    return &(iter->second);
}

void CQuestMng::SetNPC(int nNPCIndex)
{
    m_nNPCIndex = nNPCIndex;
    m_szNPCName = getMonsterName(nNPCIndex);
}

int CQuestMng::GetNPCIndex()
{
    return m_nNPCIndex;
}

const wchar_t* CQuestMng::GetNPCName()
{
    return m_szNPCName;
}

void CQuestMng::SetCurQuestProgress(DWORD dwQuestIndex)
{
    AddCurQuestIndexList(dwQuestIndex);

    if (LOWORD(dwQuestIndex) == 0x00FF)
    {
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS))
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_QUEST_PROGRESS);
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC))
            g_pNewUISystem->Hide(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC);

        g_pSystemLogBox->AddText(I18N::Game::YouVeSuccessfullyCompletedTheQuest, SEASON3B::TYPE_ERROR_MESSAGE);

        return;
    }

    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
    {
        wchar_t szMessage[128];
        ::mu_swprintf(szMessage, L"Quest progress entry missing for index 0x%08X\r\n", dwQuestIndex);
        g_ErrorReport.Write(szMessage);
        return;
    }

    if (0 == iter->second.m_byUIType)
    {
        g_pQuestProgress->SetContents(dwQuestIndex);
        if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS))
            g_pNewUISystem->Show(SEASON3B::INTERFACE_QUEST_PROGRESS);
    }
    else
    {
        g_pQuestProgressByEtc->SetContents(dwQuestIndex);
        if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC))
            g_pNewUISystem->Show(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC);
    }
}

const wchar_t* CQuestMng::GetWords(int nWordsIndex)
{
    QuestWordsMap::const_iterator iter = m_mapQuestWords.find(nWordsIndex);
    if (iter == m_mapQuestWords.end())
        return NULL;

    return iter->second.c_str();
}

const wchar_t* CQuestMng::GetNPCDlgNPCWords(DWORD dwDlgState)
{
    if (0 == m_nNPCIndex)
        return NULL;

    DWORD dwNPCDlgIndex = (DWORD)m_nNPCIndex * 0x10000 + dwDlgState;

    NPCDialogueMap::const_iterator iter = m_mapNPCDialogue.find(dwNPCDlgIndex);
    if (iter == m_mapNPCDialogue.end())
        return NULL;

    return GetWords(iter->second.m_nNPCWords);
}

const wchar_t* CQuestMng::GetNPCDlgAnswer(DWORD dwDlgState, int nAnswer)
{
    if (0 == m_nNPCIndex)
        return NULL;

    _ASSERT(0 <= nAnswer && nAnswer < QM_MAX_ND_ANSWER);
    if (nAnswer < 0 || nAnswer >= QM_MAX_ND_ANSWER)
        return NULL;

    DWORD dwNPCDlgIndex = (DWORD)m_nNPCIndex * 0x10000 + dwDlgState;

    NPCDialogueMap::const_iterator iter = m_mapNPCDialogue.find(dwNPCDlgIndex);
    if (iter == m_mapNPCDialogue.end())
        return NULL;

    DWORD nNowAnswer = iter->second.m_anAnswer[nAnswer * 2];
    if (0 == nNowAnswer)
        return NULL;

    return GetWords(nNowAnswer);
}

int CQuestMng::GetNPCDlgAnswerResult(DWORD dwDlgState, int nAnswer)
{
    if (0 == m_nNPCIndex)
        return 0;

    _ASSERT(0 <= nAnswer && nAnswer < QM_MAX_ND_ANSWER);
    if (nAnswer < 0 || nAnswer >= QM_MAX_ND_ANSWER)
        return -1;

    DWORD dwNPCDlgIndex = (DWORD)m_nNPCIndex * 0x10000 + dwDlgState;

    NPCDialogueMap::const_iterator iter = m_mapNPCDialogue.find(dwNPCDlgIndex);
    if (iter == m_mapNPCDialogue.end())
        return -1;

    DWORD nNowAnswer = iter->second.m_anAnswer[nAnswer * 2];
    if (0 == nNowAnswer)
        return -1;

    return iter->second.m_anAnswer[nAnswer * 2 + 1];
}

const wchar_t* CQuestMng::GetNPCWords(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
        return NULL;

    return GetWords(iter->second.m_nNPCWords);
}

const wchar_t* CQuestMng::GetPlayerWords(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
        return NULL;

    return GetWords(iter->second.m_nPlayerWords);
}

const wchar_t* CQuestMng::GetAnswer(DWORD dwQuestIndex, int nAnswer)
{
    _ASSERT(0 <= nAnswer && nAnswer < QM_MAX_ANSWER);
    if (nAnswer < 0 || nAnswer >= QM_MAX_ANSWER)
        return NULL;

    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
        return NULL;

    DWORD nNowAnswer = iter->second.m_anAnswer[nAnswer];
    if (0 == nNowAnswer)
        return NULL;

    return GetWords(nNowAnswer);
}

const wchar_t* CQuestMng::GetSubject(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
        return NULL;

    return GetWords(iter->second.m_nSubject);
}

const wchar_t* CQuestMng::GetSummary(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    if (iter == m_mapQuestProgress.end())
        return NULL;

    return GetWords(iter->second.m_nSummary);
}

bool CQuestMng::IsRequestRewardQS(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    _ASSERT(iter != m_mapQuestProgress.end());
    if (iter == m_mapQuestProgress.end())
        return false;

    if (0 == iter->second.m_anAnswer[0])
        return true;
    else
        return false;
}

bool CQuestMng::GetRequestRewardText(SRequestRewardText* aDest, int nDestCount, DWORD dwQuestIndex)
{
    if (aDest == nullptr || nDestCount <= 0)
        return false;

    auto iterRR = m_mapQuestRequestReward.find(dwQuestIndex);
    if (iterRR == m_mapQuestRequestReward.end())
        return false;

    const SQuestRequestReward* pRequestReward = &iterRR->second;

    const int reqCount = std::min<int>(pRequestReward->m_byRequestCount, 5);
    const int genCount = std::min<int>(pRequestReward->m_byGeneralRewardCount, 5);
    const int totalRewardCount =
        std::min<int>(static_cast<int>(pRequestReward->m_byGeneralRewardCount) +
                          static_cast<int>(pRequestReward->m_byRandRewardCount),
                      5);

    if (reqCount + totalRewardCount + 3 > nDestCount)
        return false;

    ::memset(aDest, 0, sizeof(SRequestRewardText) * nDestCount);

    int  nLine            = 0;
    bool bRequestComplete = true;
    int  i;

    aDest[nLine].m_hFont   = g_hFontBold;
    aDest[nLine].m_dwColor = ARGB(255, 179, 230, 77);
    mu_swprintf_trunc(aDest[nLine++].m_szText, L"%ls", I18N::Game::Requirements);

    const SQuestRequest* pRequestInfo;
    for (i = 0; i < reqCount; ++i, ++nLine)
    {
        pRequestInfo = &pRequestReward->m_aRequest[i];

        aDest[nLine].m_hFont          = g_hFont;
        aDest[nLine].m_eRequestReward = RRC_REQUEST;
        aDest[nLine].m_dwType         = pRequestInfo->m_dwType;
        aDest[nLine].m_wIndex         = pRequestInfo->m_wIndex;
        aDest[nLine].m_pItem          = pRequestInfo->m_pItem;

        switch (pRequestInfo->m_dwType)
        {
            case QUEST_REQUEST_NONE:
                aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);
                mu_swprintf_trunc(aDest[nLine].m_szText, L"%ls", I18N::Game::None);
                break;

#ifdef ASG_ADD_TIME_LIMIT_QUEST
            case QUEST_REQUEST_MONSTER:
            case QUEST_REQUEST_ITEM:
            case QUEST_REQUEST_LEVEL:
            case QUEST_REQUEST_ZEN:
            case QUEST_REQUEST_PVP_POINT:
                if (pRequestInfo->m_dwCurValue < pRequestInfo->m_dwValue)
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                switch (pRequestInfo->m_dwType)
                {
                    case QUEST_REQUEST_MONSTER:
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"Mon.: %ls x %lu/%lu",
                                          ::getMonsterName(int(pRequestInfo->m_wIndex)),
                                          MIN(pRequestInfo->m_dwCurValue, pRequestInfo->m_dwValue),
                                          pRequestInfo->m_dwValue);
                        break;
                    case QUEST_REQUEST_ITEM: {
                        wchar_t szItemName[100] = {};
                        if (pRequestInfo->m_pItem != nullptr)
                        {
                            ::GetItemName((int)pRequestInfo->m_pItem->Type, pRequestInfo->m_pItem->Level, szItemName);
                        }
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"Item: %ls x %lu/%lu", szItemName,
                                          MIN(pRequestInfo->m_dwCurValue, pRequestInfo->m_dwValue),
                                          pRequestInfo->m_dwValue);
                    }
                    break;
                    case QUEST_REQUEST_LEVEL:
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"Level: %lu %ls", pRequestInfo->m_dwValue,
                                          I18N::Game::Minimum);
                        break;
                    case QUEST_REQUEST_ZEN:
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"Zen : %lu", pRequestInfo->m_dwValue);
                        break;
                    case QUEST_REQUEST_PVP_POINT:
                        mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::EnemyGensMemberXLuLu,
                                          MIN(pRequestInfo->m_dwCurValue, pRequestInfo->m_dwValue),
                                          pRequestInfo->m_dwValue);
                        break;
                }
                break;
#endif  // ASG_ADD_TIME_LIMIT_QUEST

#ifndef ASG_ADD_TIME_LIMIT_QUEST
            case QUEST_REQUEST_MONSTER:
                if ((DWORD)pRequestInfo->m_wCurValue < pRequestInfo->m_dwValue)
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                {
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);
                }

                {
                    auto text = getMonsterName(int(pRequestInfo->m_wIndex));
                    mu_swprintf_trunc(aDest[nLine].m_szText, L"Mon.: %ls x %lu/%lu", text,
                                      MIN((DWORD)pRequestInfo->m_wCurValue, pRequestInfo->m_dwValue),
                                      pRequestInfo->m_dwValue);
                }
                break;
#endif  // ASG_ADD_TIME_LIMIT_QUEST

            case QUEST_REQUEST_SKILL:
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                if (0 == pRequestInfo->m_dwCurValue)
#else   // ASG_ADD_TIME_LIMIT_QUEST
                if (0 == pRequestInfo->m_wCurValue)
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                {
                    const wchar_t* skillName =
                        (pRequestInfo->m_wIndex < MAX_SKILLS) ? SkillAttribute[pRequestInfo->m_wIndex].Name : L"";
                    mu_swprintf_trunc(aDest[nLine].m_szText, L"Skill: %ls", skillName);
                }
                break;

#ifndef ASG_ADD_TIME_LIMIT_QUEST
            case QUEST_REQUEST_ITEM: {
                if ((DWORD)pRequestInfo->m_wCurValue < pRequestInfo->m_dwValue)
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                wchar_t szItemName[100] = {};
                if (pRequestInfo->m_pItem != nullptr)
                {
                    ::GetItemName((int)pRequestInfo->m_pItem->Type, pRequestInfo->m_pItem->Level, szItemName);
                }
                mu_swprintf_trunc(aDest[nLine].m_szText, L"Item: %ls x %lu/%lu", szItemName,
                                  MIN((DWORD)pRequestInfo->m_wCurValue, pRequestInfo->m_dwValue),
                                  pRequestInfo->m_dwValue);
            }
            break;

            case QUEST_REQUEST_LEVEL:
                if ((DWORD)pRequestInfo->m_wCurValue < pRequestInfo->m_dwValue)
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                mu_swprintf_trunc(aDest[nLine].m_szText, L"Level: %lu %ls", pRequestInfo->m_dwValue,
                                  I18N::Game::Minimum);
                break;
#endif  // ASG_ADD_TIME_LIMIT_QUEST

            case QUEST_REQUEST_TUTORIAL:
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_dwCurValue == 1)
#else   // ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_wCurValue == 1)
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);
                else
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }

                switch (dwQuestIndex)
                {
                    case 0x10009:
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"%ls", I18N::Game::OpenCharacterStatsCWindow);
                        break;
                    case 0x1000F:
                        mu_swprintf_trunc(aDest[nLine].m_szText, L"%ls", I18N::Game::OpenInventoryIVWindow);
                        break;
                }
                break;

            case QUEST_REQUEST_BUFF: {
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_dwCurValue == 0)
#else   // ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_wCurValue == 0)
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                const BuffInfo buffinfo = g_BuffInfo((eBuffState)pRequestInfo->m_wIndex);
                mu_swprintf_trunc(aDest[nLine].m_szText, L"Bonus: %ls", buffinfo.s_BuffName);
            }
            break;

            case QUEST_REQUEST_EVENT_MAP_MON_KILL:
            case QUEST_REQUEST_EVENT_MAP_BLOOD_GATE:
            case QUEST_REQUEST_EVENT_MAP_USER_KILL:
            case QUEST_REQUEST_EVENT_MAP_DEVIL_POINT: {
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_dwCurValue < pRequestInfo->m_dwValue)
#else   // ASG_ADD_TIME_LIMIT_QUEST
                if ((DWORD)pRequestInfo->m_wCurValue < pRequestInfo->m_dwValue)
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                int nTextIndex = 0;
                switch (pRequestInfo->m_dwType)
                {
                    case QUEST_REQUEST_EVENT_MAP_MON_KILL:
                        nTextIndex = 3074;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_BLOOD_GATE:
                        nTextIndex = 3077;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_USER_KILL:
                        nTextIndex = 3075;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_DEVIL_POINT:
                        nTextIndex = 3079;
                        break;
                }
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                DWORD curValue = MIN(pRequestInfo->m_dwCurValue, pRequestInfo->m_dwValue);
#else   // ASG_ADD_TIME_LIMIT_QUEST
                DWORD curValue = MIN((DWORD)pRequestInfo->m_wCurValue, pRequestInfo->m_dwValue);
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::Lookup(nTextIndex), pRequestInfo->m_wIndex,
                                  curValue, pRequestInfo->m_dwValue);
            }
            break;

            case QUEST_REQUEST_EVENT_MAP_CLEAR_BLOOD:
            case QUEST_REQUEST_EVENT_MAP_CLEAR_CHAOS:
            case QUEST_REQUEST_EVENT_MAP_CLEAR_DEVIL:
            case QUEST_REQUEST_EVENT_MAP_CLEAR_ILLUSION: {
#ifdef ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_dwCurValue == 0)
#else   // ASG_ADD_TIME_LIMIT_QUEST
                if (pRequestInfo->m_wCurValue == 0)
#endif  // ASG_ADD_TIME_LIMIT_QUEST
                {
                    aDest[nLine].m_dwColor = ARGB(255, 255, 30, 30);
                    bRequestComplete       = false;
                }
                else
                    aDest[nLine].m_dwColor = ARGB(255, 223, 191, 103);

                int nTextIndex = 0;
                switch (pRequestInfo->m_dwType)
                {
                    case QUEST_REQUEST_EVENT_MAP_CLEAR_BLOOD:
                        nTextIndex = 3078;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_CLEAR_CHAOS:
                        nTextIndex = 3076;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_CLEAR_DEVIL:
                        nTextIndex = 3080;
                        break;
                    case QUEST_REQUEST_EVENT_MAP_CLEAR_ILLUSION:
                        nTextIndex = 3081;
                        break;
                }
                mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::Lookup(nTextIndex), pRequestInfo->m_wIndex);
            }
            break;
        }
        aDest[nLine].m_szText[QM_MAX_REQUEST_REWARD_TEXT_LEN - 1] = 0;
    }

    int                 rewardLimit = 0;
    const SQuestReward* pRewardInfo;
    i = 0;
    int j;
    for (j = 0; j < 2; ++j)
    {
        if (0 == j && genCount > 0)
            mu_swprintf_trunc(aDest[nLine].m_szText, L"%ls", I18N::Game::Reward);
        else if (1 == j && totalRewardCount > genCount)
            mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::RandomRewardLuDifferentKinds,
                              pRequestReward->m_byRandGiveCount);
        else
            continue;
        aDest[nLine].m_hFont     = g_hFontBold;
        aDest[nLine++].m_dwColor = ARGB(255, 179, 230, 77);

        rewardLimit = (0 == j) ? genCount : totalRewardCount;
        for (; i < rewardLimit; ++i, ++nLine)
        {
            pRewardInfo = &pRequestReward->m_aReward[i];

            aDest[nLine].m_hFont          = g_hFont;
            aDest[nLine].m_dwColor        = 0 == j ? ARGB(255, 223, 191, 103) : ARGB(255, 103, 103, 223);
            aDest[nLine].m_eRequestReward = RRC_REWARD;
            aDest[nLine].m_dwType         = pRewardInfo->m_dwType;
            aDest[nLine].m_wIndex         = pRewardInfo->m_wIndex;
            aDest[nLine].m_pItem          = pRewardInfo->m_pItem;

            switch (pRewardInfo->m_dwType)
            {
                case QUEST_REWARD_NONE:
                    mu_swprintf_trunc(aDest[nLine].m_szText, L"%ls", I18N::Game::None);
                    break;

                case QUEST_REWARD_EXP:
                    mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::QuestRewardExp,
                                      static_cast<unsigned long>(pRewardInfo->m_dwValue));
                    break;

                case QUEST_REWARD_ZEN:
                    mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::QuestRewardZen,
                                      static_cast<unsigned long>(pRewardInfo->m_dwValue));
                    break;

                case QUEST_REWARD_ITEM: {
                    wchar_t szItemName[100] = {};
                    if (pRewardInfo->m_pItem != nullptr)
                    {
                        ::GetItemName((int)pRewardInfo->m_pItem->Type, pRewardInfo->m_pItem->Level, szItemName);
                    }
                    mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::QuestRewardItem, szItemName,
                                      static_cast<unsigned long>(pRewardInfo->m_dwValue));
                }
                break;

                case QUEST_REWARD_BUFF: {
                    const BuffInfo buffinfo = g_BuffInfo((eBuffState)pRewardInfo->m_wIndex);
                    mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::QuestRewardBuff, buffinfo.s_BuffName,
                                      static_cast<unsigned long>(pRewardInfo->m_dwValue), I18N::Game::Minute);
                }
                break;

#ifdef ASG_ADD_GENS_SYSTEM
                case QUEST_REWARD_CONTRIBUTE:
                    mu_swprintf_trunc(aDest[nLine].m_szText, I18N::Game::ContributionLu, pRewardInfo->m_dwValue);
                    break;
#endif  // ASG_ADD_GENS_SYSTEM
            }
            aDest[nLine].m_szText[QM_MAX_REQUEST_REWARD_TEXT_LEN - 1] = 0;
        }
    }
    return bRequestComplete;
}

void CQuestMng::SetEPRequestRewardState(DWORD dwQuestIndex, bool ProgressState)
{
    m_mapEPRequestRewardState[HIWORD(dwQuestIndex)] = ProgressState;
}

bool CQuestMng::IsEPRequestRewardState(DWORD dwQuestIndex)
{
    WORD wEP = HIWORD(dwQuestIndex);

    std::map<WORD, bool>::const_iterator iter = m_mapEPRequestRewardState.find(wEP);
    if (iter == m_mapEPRequestRewardState.end())
        return false;

    return iter->second;
}

bool CQuestMng::IsQuestByEtc(DWORD dwQuestIndex)
{
    QuestProgressMap::const_iterator iter = m_mapQuestProgress.find(dwQuestIndex);
    _ASSERT(iter != m_mapQuestProgress.end());
    if (iter == m_mapQuestProgress.end())
        return false;

    if (iter->second.m_byUIType == 1)
        return true;
    else
        return false;
}

void CQuestMng::SetQuestIndexByEtcList(DWORD* adwSrcQuestIndex, int nIndexCount)
{
    m_listQuestIndexByEtc.clear();

    if (NULL == adwSrcQuestIndex)
        return;

    int i;
    for (i = 0; i < nIndexCount; ++i)
        m_listQuestIndexByEtc.push_back(adwSrcQuestIndex[i]);
}

bool CQuestMng::IsQuestIndexByEtcListEmpty()
{
    return m_listQuestIndexByEtc.empty();
}

void CQuestMng::SendQuestIndexByEtcSelection()
{
    if (IsQuestIndexByEtcListEmpty() || SocketClient == nullptr)
        return;

    auto       iter        = m_listQuestIndexByEtc.begin();
    const auto questNumber = static_cast<uint16_t>(LOWORD(*iter));
    const auto questGroup  = static_cast<uint16_t>(HIWORD(*iter));
    SocketClient->ToGameServer()->SendQuestSelectRequest(questNumber, questGroup, 0);
}

void CQuestMng::DelQuestIndexByEtcList(DWORD dwQuestIndex)
{
    if (0x0000 == LOWORD(dwQuestIndex))
        return;

    DWordList::iterator iter;
    for (iter = m_listQuestIndexByEtc.begin(); iter != m_listQuestIndexByEtc.end(); advance(iter, 1))
    {
        if (HIWORD(*iter) == HIWORD(dwQuestIndex))
        {
            m_listQuestIndexByEtc.erase(iter);
            break;
        }
    }
}

void CQuestMng::SetCurQuestIndexList(DWORD* adwCurQuestIndex, int nIndexCount)
{
    m_listCurQuestIndex.clear();

    if (adwCurQuestIndex != NULL)
    {
        int i;
        for (i = 0; i < nIndexCount; ++i)
            if (GetSubject(adwCurQuestIndex[i]) != NULL)
                m_listCurQuestIndex.push_back(adwCurQuestIndex[i]);
    }

    if (g_pMyQuestInfoWindow != nullptr)
        g_pMyQuestInfoWindow->SetCurQuestList(&m_listCurQuestIndex);
}

void CQuestMng::AddCurQuestIndexList(DWORD dwQuestIndex)
{
    WORD wEP       = HIWORD(dwQuestIndex);
    WORD wQS       = LOWORD(dwQuestIndex);
    bool bNotFound = true;

    DWordList::iterator iter;
    for (iter = m_listCurQuestIndex.begin(); iter != m_listCurQuestIndex.end(); advance(iter, 1))
    {
        if (wEP == HIWORD(*iter))
        {
            if (wQS != 0x0000 && wQS != 0x00ff)
                m_listCurQuestIndex.insert(iter, dwQuestIndex);

            m_listCurQuestIndex.erase(iter);

            bNotFound = false;
            break;
        }
    }

    if (bNotFound)
    {
        if (wQS != 0x0000 && wQS != 0x00ff)
            m_listCurQuestIndex.push_back(dwQuestIndex);
    }

    m_listCurQuestIndex.sort();

    g_pMyQuestInfoWindow->SetCurQuestList(&m_listCurQuestIndex);
}

void CQuestMng::RemoveCurQuestIndexList(DWORD dwQuestIndex)
{
    WORD wEP = HIWORD(dwQuestIndex);

    DWordList::iterator iter;
    for (iter = m_listCurQuestIndex.begin(); iter != m_listCurQuestIndex.end(); advance(iter, 1))
    {
        if (wEP == HIWORD(*iter))
        {
            m_listCurQuestIndex.erase(iter);
            break;
        }
    }

    g_pMyQuestInfoWindow->SetCurQuestList(&m_listCurQuestIndex);
}

bool CQuestMng::IsIndexInCurQuestIndexList(DWORD dwQuestIndex)
{
    DWordList::iterator iter;
    for (iter = m_listCurQuestIndex.begin(); iter != m_listCurQuestIndex.end(); advance(iter, 1))
    {
        if (*iter == dwQuestIndex)
            return true;
    }

    return false;
}
