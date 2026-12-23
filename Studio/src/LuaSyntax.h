#pragma once
#include <cwctype>
#include <string_view>

namespace renegade::studio::lua_source
{
    enum class Token { Keyword, Value, Comment, String, Function };

    // Offsets are UTF-16 code units, including a single CR for each Rich Edit
    // paragraph. This scanner is for colour only. The bridge checks actual Lua.
    template<class Emit>
    void Scan(std::wstring_view text, Emit emit)
    {
        constexpr std::wstring_view words[] = {
            L"and",L"break",L"do",L"else",L"elseif",L"end",L"for",L"function",L"goto",
            L"if",L"in",L"local",L"not",L"or",L"repeat",L"return",L"then",L"until",L"while"
        };
        const auto at = [&](size_t i) { return i < text.size() ? text[i] : L'\0'; };
        size_t pos = 0;
        const auto longBlock = [&]() {
            if (at(pos) != L'[') return false;
            size_t end = pos + 1;
            while (at(end) == L'=') ++end;
            if (at(end) != L'[') return false;
            const auto equals = text.substr(pos + 1, end-pos-1);
            pos = end + 1;
            while ((pos = text.find(L']', pos)) != text.npos)
            {
                ++pos;
                if (text.substr(pos, equals.size()) == equals && at(pos+equals.size()) == L']')
                {
                    pos += equals.size() + 1;
                    return true;
                }
            }
            pos = text.size();
            return true;
        };
        while (pos < text.size())
        {
            const size_t start = pos;
            const auto c = text[pos];
            if (c == L'-' && at(pos+1) == L'-')
            {
                pos += 2;
                if (!longBlock())
                    while (pos < text.size() && text[pos] != L'\r' && text[pos] != L'\n') ++pos;
                emit(start, pos, Token::Comment);
            }
            else if (c == L'\'' || c == L'"')
            {
                ++pos;
                while (pos < text.size() && text[pos] != L'\r' && text[pos] != L'\n')
                {
                    const auto ch = text[pos++];
                    if (ch == c) break;
                    if (ch == L'\\' && pos < text.size()) ++pos;
                }
                emit(start, pos, Token::String);
            }
            else if (longBlock()) emit(start, pos, Token::String);
            else if (std::iswalnum(c) || c == L'_')
            {
                ++pos;
                while (std::iswalnum(at(pos)) || at(pos) == L'_') ++pos;
                const auto name = text.substr(start, pos-start);
                if (std::iswdigit(c) || name == L"true" || name == L"false" || name == L"nil")
                    emit(start, pos, Token::Value);
                else
                {
                    bool keyword = false;
                    for (const auto word : words) if (word == name) { keyword = true; break; }
                    if (keyword) emit(start, pos, Token::Keyword);
                    else if (at(pos) == L'(') emit(start, pos, Token::Function);
                }
            }
            else ++pos;
        }
    }
}
