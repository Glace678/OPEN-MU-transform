#include "stdafx.h"
#include "CTimCheck.h"

static CTimeCheck CTime;

CTimeCheck::CTimeCheck() {}

CTimeCheck::~CTimeCheck() {}

int CTimeCheck::CheckIndex(int index)
{
    for (int i = 0; i < (int)stl_Time.size(); i++)
    {
        if (stl_Time[i].iIndex == index)
            return i;
    }

    TimeCheck T;

    T.iIndex      = index;
    T.iBackupTime = 0;
    T.bTimeCheck  = true;

    stl_Time.push_back(T);

    return stl_Time.size() - 1;
}

bool CTimeCheck::GetTimeCheck(int index, int DelayTime)
{
    const int    slotIndex   = CheckIndex(index);
    TimeCheck&   entry       = stl_Time[slotIndex];
    const double presentTime = WorldTime;

    if (entry.bTimeCheck)
    {
        entry.iBackupTime = presentTime;
        entry.bTimeCheck  = false;
    }

    if (DelayTime <= 0)
    {
        entry.iBackupTime = presentTime;
        return true;
    }

    if (presentTime < entry.iBackupTime)
    {
        entry.iBackupTime = presentTime;
        return false;
    }

    const double delayMs   = static_cast<double>(DelayTime);
    const double elapsedMs = presentTime - entry.iBackupTime;
    if (elapsedMs >= delayMs)
    {
        // Preserve cadence for ordinary frame jitter, but snap after long pauses to avoid burst-firing.
        if (elapsedMs < delayMs * 2.0)
        {
            entry.iBackupTime += delayMs;
        }
        else
        {
            entry.iBackupTime = presentTime;
        }
        return true;
    }

    return false;
}

void CTimeCheck::DeleteTimeIndex(int index)
{
    for (int i = 0; i < (int)stl_Time.size(); i++)
    {
        if (stl_Time[i].iIndex == index)
        {
            stl_Time.erase(stl_Time.begin() + i);
            break;
        }
    }
}