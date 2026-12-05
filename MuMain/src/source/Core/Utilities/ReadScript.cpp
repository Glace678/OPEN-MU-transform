// 职责：为历史 SMD/配置加载器读取数字、名称和标点。
// 入口：GetToken；SMDFile 由调用者打开和关闭。
// 上游：模型导入、物品脚本和地图配置。
// 下游：ReadScript.cpp 实现字符扫描。
// 不变量：历史调用点的缓冲和读取游标互不共享，保留原截断及推回行为。
#include "ReadScript.h"

#include <cctype>
#include <cstdlib>

namespace Core::Script
{
namespace
{
int ReadFirstCharacter(std::FILE* file)
{
    int character;
    do
    {
        character = std::fgetc(file);
        if (character == EOF)
            return EOF;
        if (character != '/')
            continue;

        const int next = std::fgetc(file);
        if (next != '/')
        {
            if (next != EOF)
                std::ungetc(next, file);
            return character;
        }

        while ((character = std::fgetc(file)) != '\n' && character != EOF)
        {
        }
        if (character == EOF)
            return EOF;
    } while (std::isspace(character));
    return character;
}

bool IsNumberCharacter(int character)
{
    return character == '.' || std::isdigit(character) || character == '-';
}

float ReadNumber(std::FILE* file, int firstCharacter)
{
    constexpr std::size_t numberTextCapacity = 100;
    char text[numberTextCapacity];
    std::ungetc(firstCharacter, file);
    auto* out = text;
    const auto* const end = text + sizeof(text) - 1;
    int character;
    while (out < end && (character = std::getc(file)) != EOF && IsNumberCharacter(character))
        *out++ = static_cast<char>(character);
    *out = '\0';

    // As in the legacy parser, the first separator after a number is consumed.
    if (out == end)
    {
        while ((character = std::getc(file)) != EOF && IsNumberCharacter(character))
        {
        }
    }
    return static_cast<float>(std::atof(text));
}

void ReadQuoted(std::FILE* file, char (&text)[256])
{
    auto* out = text;
    const auto* const end = text + sizeof(text) - 1;
    int character = '"';
    while (out < end && (character = std::getc(file)) != EOF && character != '"')
        *out++ = static_cast<char>(character);

    if (out == end && character != '"')
    {
        while ((character = std::getc(file)) != EOF && character != '"')
        {
        }
    }
    if (character != '"')
        std::ungetc(character, file);
    *out = '\0';
}

bool IsIdentifierCharacter(int character)
{
    return character == '.' || character == '_' || std::isalnum(character);
}

void ReadIdentifier(std::FILE* file, int firstCharacter, char (&text)[256])
{
    auto* out = text;
    const auto* const end = text + sizeof(text) - 1;
    *out++ = static_cast<char>(firstCharacter);
    int character = firstCharacter;
    while (out < end && (character = std::getc(file)) != EOF && IsIdentifierCharacter(character))
        *out++ = static_cast<char>(character);

    if (out == end)
    {
        while ((character = std::getc(file)) != EOF && IsIdentifierCharacter(character))
        {
        }
    }
    std::ungetc(character, file);
    *out = '\0';
}
}

SMDToken ReadToken(std::FILE* file, float& number, char (&text)[256], SMDToken& token)
{
    text[0] = '\0';
    const int character = ReadFirstCharacter(file);
    switch (character)
    {
        case EOF:
            return END;
        case '#':
            return token = COMMAND;
        case ';':
            return token = SEMICOLON;
        case ',':
            return token = COMMA;
        case '{':
            return token = LBRACKET;
        case '}':
            return token = RBRACKET;
        case '"':
            ReadQuoted(file, text);
            return token = NAME;
        default:
            break;
    }
    if (IsNumberCharacter(character))
    {
        number = ReadNumber(file, character);
        return token = NUMBER;
    }
    if (std::isalpha(character))
    {
        ReadIdentifier(file, character, text);
        return token = NAME;
    }
    return token = SMD_ERROR;
}
} // namespace Core::Script
