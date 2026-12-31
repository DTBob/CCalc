#include "Guide.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
    using Block = Guide::Block;
    using Part = Guide::Part;
    using Text = Guide::Text;

    constexpr std::size_t None = std::wstring_view::npos;

    std::wstring_view trim(std::wstring_view text)
    {
        const std::size_t first = text.find_first_not_of(L' ');
        return first == None ? std::wstring_view() : text.substr(first, text.find_last_not_of(L' ') - first + 1);
    }

    // Adds text without the marks for code, links and emphasis.
    void append(Text& result, std::wstring_view markdown)
    {
        const auto add = [&](Part::Kind kind, std::wstring_view inner, std::wstring_view target = {})
        {
            const std::size_t begin = result.text.size();
            if (kind == Part::Kind::Code)
                result.text += inner;
            else
                append(result, inner);
            result.parts.push_back({ kind, begin, result.text.size() - begin, std::wstring(target) });
        };

        for (std::size_t i = 0; i < markdown.size();)
        {
            const std::size_t end = markdown[i] == L'`' || markdown[i] == L'*' ? markdown.find(markdown[i], i + 1) : None;
            if (end != None)
            {
                add(markdown[i] == L'`' ? Part::Kind::Code : Part::Kind::Emphasis, markdown.substr(i + 1, end - i - 1));
                i = end + 1;
                continue;
            }
            if (markdown[i] == L'[')
            {
                const std::size_t middle = markdown.find(L"](", i);
                const std::size_t close = middle == None ? None : markdown.find(L')', middle);
                if (close != None)
                {
                    add(Part::Kind::Link, markdown.substr(i + 1, middle - i - 1), markdown.substr(middle + 2, close - middle - 2));
                    i = close + 1;
                    continue;
                }
            }
            result.text += markdown[i++];
        }
    }

    Text textOf(std::wstring_view markdown)
    {
        Text result;
        append(result, trim(markdown));
        return result;
    }

    std::vector<Text> cellsOf(std::wstring_view row)
    {
        std::vector<Text> cells;
        for (std::size_t begin = 1; begin < row.size();)
        {
            const std::size_t end = std::min(row.find(L'|', begin), row.size());
            cells.push_back(textOf(row.substr(begin, end - begin)));
            begin = end + 1;
        }
        return cells;
    }

    // The line of an example. What follows a prompt such as "DEG>" is what the user types. The
    // prompt of a command line is just ">", but in a list of steps that marks the current one.
    void appendExample(Text& result, std::wstring_view line)
    {
        const std::size_t begin = result.text.size() + (result.text.empty() ? 0 : 1);
        if (begin > 0)
            result.text += L'\n';
        result.text += line;
        const std::size_t prompt = line.find(L"> ");
        const auto isOfPrompt = [](wchar_t c) { return c == L' ' || (c >= L'A' && c <= L'Z'); };
        if (prompt == None || !std::ranges::all_of(line.substr(0, prompt), isOfPrompt))
            return;
        const std::wstring_view typed = line.substr(prompt + 2);
        const bool isStep = prompt == 0 && !typed.empty() && typed.front() >= L'0' && typed.front() <= L'9';
        if (!isStep)
            result.parts.push_back({ Part::Kind::Typed, begin + prompt + 2, typed.size(), {} });
    }
}

Guide Guide::load()
{
    const HRSRC place = FindResourceW(nullptr, MAKEINTRESOURCEW(2), RT_RCDATA);
    const HGLOBAL loaded = place ? LoadResource(nullptr, place) : nullptr;
    const auto* const bytes = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
    if (!bytes)
        throw std::runtime_error("the guide is missing from the program");

    const int size = static_cast<int>(SizeofResource(nullptr, place));
    std::wstring markdown(MultiByteToWideChar(CP_UTF8, 0, bytes, size, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, bytes, size, markdown.data(), static_cast<int>(markdown.size()));
    return parse(markdown);
}

Guide Guide::parse(std::wstring_view markdown)
{
    if (markdown.starts_with(L'\uFEFF'))
        markdown.remove_prefix(1);

    Guide guide;
    std::wstring paragraph;  // its lines so far
    const auto endParagraph = [&]
    {
        if (!paragraph.empty())
            guide.blocks.push_back({ Block::Kind::Paragraph, 0, { { textOf(paragraph) } } });
        paragraph.clear();
    };

    bool inCode = false;
    bool inTable = false;
    while (!markdown.empty())
    {
        const std::size_t end = std::min(markdown.find(L'\n'), markdown.size());
        std::wstring_view line = markdown.substr(0, end);
        markdown.remove_prefix(std::min(end + 1, markdown.size()));
        if (line.ends_with(L'\r'))
            line.remove_suffix(1);

        if (line.starts_with(L"```"))
        {
            endParagraph();
            inCode = !inCode;
            if (inCode)
                guide.blocks.push_back({ Block::Kind::Code, 0, { { Text() } } });
            continue;
        }
        if (inCode)
        {
            appendExample(guide.blocks.back().rows.front().front(), line);
            continue;
        }

        if (!line.starts_with(L'|'))
            inTable = false;
        const std::size_t level = std::min(line.find_first_not_of(L'#'), line.size());
        if (level > 0 && level < line.size() && line[level] == L' ')
        {
            endParagraph();
            guide.blocks.push_back({ Block::Kind::Heading, static_cast<int>(level), { { textOf(line.substr(level)) } } });
        }
        else if (line.starts_with(L"- "))
        {
            endParagraph();
            guide.blocks.push_back({ Block::Kind::Item, 0, { { textOf(line.substr(2)) } } });
        }
        else if (line.starts_with(L'|'))
        {
            endParagraph();
            if (!std::exchange(inTable, true))
                guide.blocks.push_back({ Block::Kind::Table });
            if (line.find_first_not_of(L"|- ") != None)  // not the line below the headings
                guide.blocks.back().rows.push_back(cellsOf(line));
        }
        else if (line.empty())
        {
            endParagraph();
        }
        else
        {
            paragraph += (paragraph.empty() ? L"" : L" ") + std::wstring(line);
        }
    }
    endParagraph();
    return guide;
}

Guide Guide::ofLines(const std::wstring& title, std::span<const std::wstring> lines)
{
    constexpr std::size_t LongestName = 30;
    const auto isIndented = [&](std::size_t i) { return i < lines.size() && lines[i].starts_with(L"  "); };

    Guide guide;
    guide.blocks.push_back({ Block::Kind::Heading, 1, { { { title, {} } } } });
    bool startsBlock = true;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const std::wstring& line = lines[i];
        if (line.empty())
        {
            startsBlock = true;
            continue;
        }
        const bool isName = !isIndented(i) && isIndented(i + 1) && line.size() <= LongestName && !line.ends_with(L':');
        if (startsBlock || isName)
            guide.blocks.push_back({ Block::Kind::Listing, 0, { { Text() } } });
        Text& text = guide.blocks.back().rows.front().front();
        if (!startsBlock && !isName)
            text.text += L'\n';
        if (isName)
            text.parts.push_back({ Part::Kind::Strong, 0, line.size(), {} });
        text.text += line;
        startsBlock = false;
    }
    return guide;
}

std::wstring Guide::anchorOf(std::wstring_view heading)
{
    std::wstring anchor;
    for (const wchar_t c : heading)
    {
        if (c >= L'A' && c <= L'Z')
            anchor += static_cast<wchar_t>(c - L'A' + L'a');
        else if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-')
            anchor += c;
        else if (c == L' ')
            anchor += L'-';
    }
    return anchor;
}
