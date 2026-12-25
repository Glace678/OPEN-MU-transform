// Test-only stub for MuEditorConsoleUI so CommonDataSaver.cpp compiles without
// ImGui or MuEditor/ sources while capturing editor log messages for assertions.
#pragma once

#ifdef _EDITOR

#include <string>
#include <vector>

class CMuEditorConsoleUI
{
public:
    static CMuEditorConsoleUI& GetInstance()
    {
        static CMuEditorConsoleUI instance;
        return instance;
    }

    void LogEditor(const std::string& message)
    {
        m_messages.push_back(message);
    }

    const std::vector<std::string>& Messages() const
    {
        return m_messages;
    }

    void ClearMessages()
    {
        m_messages.clear();
    }

private:
    std::vector<std::string> m_messages;
};

#define g_MuEditorConsoleUI CMuEditorConsoleUI::GetInstance()

#endif  // _EDITOR
