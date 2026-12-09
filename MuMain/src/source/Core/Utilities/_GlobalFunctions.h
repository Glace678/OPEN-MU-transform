#ifndef _GLOBAL_FUNCTIONS_H
#define _GLOBAL_FUNCTIONS_H

#include "Core/Platform/WinCompat.h"

inline DWORD RGBA(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    return static_cast<DWORD>(r) | (static_cast<DWORD>(g) << 8) | (static_cast<DWORD>(b) << 16) |
           (static_cast<DWORD>(a) << 24);
}
inline unsigned char GetAlpha(unsigned long rgba)
{
    return ((rgba) >> 24);
}
inline unsigned char GetRed(unsigned long rgba)
{
    return ((rgba) & 0xff);
}
inline unsigned char GetGreen(unsigned long rgba)
{
    return (((rgba) >> 8) & 0xff);
}
inline unsigned char GetBlue(unsigned long rgba)
{
    return (((rgba) >> 16) & 0xff);
}

inline void __TraceF(const TCHAR* pFmt, ...)
{
#ifdef _DEBUG
    //TCHAR	szMsg[4096];
    //va_list	pArgList;
    //va_start(pArgList, pFmt);
    //_vsntprintf(szMsg, sizeof(szMsg) / sizeof(TCHAR), pFmt, pArgList);
    //va_end(pArgList);
    //OutputDebugString(szMsg);
#endif  // _DEBUG
}

#endif  // _GLOBAL_FUNCTIONS_H
