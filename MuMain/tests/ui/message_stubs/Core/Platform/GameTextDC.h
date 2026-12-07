// Fixed host font measurements for tests concerned only with clickable geometry.
#pragma once
#include <cwchar>
inline bool MuGameTextExtent(HDC, const wchar_t*, int n, SIZE* value)
{
    value->cx = n * 8;
    value->cy = 12;
    return true;
}
