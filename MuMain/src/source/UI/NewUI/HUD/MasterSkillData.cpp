// Purpose: Load platform-independent master skill records.
// Entry points: Master skill tree and tooltip loaders.
// Collaborators: Master level window and its configured skill records.
// Invariant: Keep the checked asset layout and checksum.
#include "stdafx.h"
#include "App/Platform/Windows/Winmain.h"
#include "Render/Textures/ZzzTexture.h"
#include "GameLogic/Items/CSItemOption.h"
#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/HUD/NewUIMasterLevel.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "GameLogic/Skills/SkillManager.h"

namespace
{
_MASTER_SKILLTREE_DATA m_stMasterSkillTreeData[MAX_MASTER_SKILL_DATA];
_MASTER_SKILL_TOOLTIP  m_stMasterSkillTooltip[MAX_MASTER_SKILL_DATA];
}

void SEASON3B::CNewUIMasterLevel::OpenMasterSkillTreeData(const wchar_t* path)
{
    memset(m_stMasterSkillTreeData, 0, sizeof(m_stMasterSkillTreeData));

    FILE* fp = _wfopen(path, L"rb");

    wchar_t Text[256];

    if (fp == nullptr)
    {
        mu_swprintf(Text, L"%ls - File not exist.", path);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    constexpr int Size = sizeof(_MASTER_SKILLTREE_DATA);

    auto  Buffer     = new BYTE[Size * MAX_MASTER_SKILL_DATA];
    DWORD dwCheckSum = 0;

    const bool readOk = (fread(Buffer, Size * MAX_MASTER_SKILL_DATA, 1, fp) == 1) &&
                        (fread(&dwCheckSum, sizeof(DWORD), 1u, fp) == 1);

    fclose(fp);

    if (!readOk || dwCheckSum != GenerateCheckSum2(Buffer, Size * MAX_MASTER_SKILL_DATA, 0x2BC1))
    {
        delete[] Buffer;
        swprintf_s(Text, L"%ls - File corrupted.", path);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    BYTE* pSeek = Buffer;

    for (int i = 0; i < MAX_MASTER_SKILL_DATA; i++)
    {
        BuxConvert(pSeek, Size);

        memcpy(&m_stMasterSkillTreeData[i], pSeek, Size);

        pSeek += Size;

        if (pSeek == nullptr)
        {
            break;
        }
    }

    delete[] Buffer;
}

void SEASON3B::CNewUIMasterLevel::OpenMasterSkillTooltip(const wchar_t* path)
{
    memset(m_stMasterSkillTooltip, 0, sizeof(m_stMasterSkillTooltip));

    FILE* fp = _wfopen(path, L"rb");

    if (fp == nullptr)
    {
        wchar_t Text[256];
        mu_swprintf(Text, L"%ls - File not exist.", path);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    constexpr int record_size = sizeof(_MASTER_SKILL_TOOLTIP_FILE);
    auto          file_buffer = new BYTE[record_size * MAX_MASTER_SKILL_DATA];
    DWORD         dwCheckSum  = 0;
    const bool    readOk      = (fread(file_buffer, record_size * MAX_MASTER_SKILL_DATA, 1, fp) == 1) &&
                                (fread(&dwCheckSum, sizeof(DWORD), 1u, fp) == 1);
    fclose(fp);

    if (!readOk)
    {
        delete[] file_buffer;
        wchar_t Text[256] = {};
        swprintf_s(Text, L"%ls - File corrupted.", path);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    BYTE* pSeek = file_buffer;

    for (int i = 0; i < MAX_MASTER_SKILL_DATA; i++)
    {
        BuxConvert(pSeek, record_size);

        _MASTER_SKILL_TOOLTIP_FILE current{};
        memcpy(&current, pSeek, record_size);

        const auto target   = &m_stMasterSkillTooltip[i];
        target->SkillNumber = static_cast<ActionSkillType>(current.SkillNumber);
        target->ClassCode   = static_cast<MASTER_SKILL_TREE_CLASS>(current.ClassCode);
        CMultiLanguage::ConvertFromUtf8(target->Info1, current.Info1, static_cast<int>(sizeof(current.Info1)));
        CMultiLanguage::ConvertFromUtf8(target->Info2, current.Info2, static_cast<int>(sizeof(current.Info2)));
        CMultiLanguage::ConvertFromUtf8(target->Info3, current.Info3, static_cast<int>(sizeof(current.Info3)));
        CMultiLanguage::ConvertFromUtf8(target->Info4, current.Info4, static_cast<int>(sizeof(current.Info4)));
        CMultiLanguage::ConvertFromUtf8(target->Info5, current.Info5, static_cast<int>(sizeof(current.Info5)));
        CMultiLanguage::ConvertFromUtf8(target->Info6, current.Info6, static_cast<int>(sizeof(current.Info6)));
        CMultiLanguage::ConvertFromUtf8(target->Info7, current.Info7, static_cast<int>(sizeof(current.Info7)));

        pSeek += record_size;

        if (pSeek == nullptr)
        {
            break;
        }
    }

    delete[] file_buffer;
}

void SEASON3B::CNewUIMasterLevel::SetMasterSkillTreeData()
{
    this->ClearSkillTreeData();

    for (int i = 0; i < MAX_MASTER_SKILL_DATA; i++)
    {
        if (m_stMasterSkillTreeData[i].Index == 0)
        {
            break;
        }

        if ((this->classCode & m_stMasterSkillTreeData[i].ClassCode) == 0)
        {
            continue;
        }

        if (!this->map_masterData
                 .insert(std::pair<BYTE, _MASTER_SKILLTREE_DATA>(m_stMasterSkillTreeData[i].Index,
                                                                 m_stMasterSkillTreeData[i]))
                 .second)
        {
            break;
        }
    }
}

void SEASON3B::CNewUIMasterLevel::SetMasterSkillToolTipData()
{
    this->ClearSkillTooltipData();

    for (int i = 0; i < MAX_MASTER_SKILL_DATA; i++)
    {
        if (m_stMasterSkillTooltip[i].SkillNumber == 0)
        {
            break;
        }

        if ((this->classCode & m_stMasterSkillTooltip[i].ClassCode) == 0)
        {
            continue;
        }

        if (!this->map_masterSkillToolTip
                 .insert(std::pair(m_stMasterSkillTooltip[i].SkillNumber, m_stMasterSkillTooltip[i]))
                 .second)
        {
            break;
        }
    }
}
