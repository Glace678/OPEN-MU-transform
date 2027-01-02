#pragma once

class CErrorReport
{
public:
    void Write(const wchar_t*, ...) {}
};

inline CErrorReport g_ErrorReport;
