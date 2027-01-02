#pragma once

struct ErrorReportStub
{
    void Write(const wchar_t*, ...) {}
};

extern ErrorReportStub g_ErrorReport;
