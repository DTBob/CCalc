#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The README, taken apart so that the window can show it. It is written in Markdown, and
// this knows only what the README uses of that.
struct Guide
{
    // Something about a part of a text.
    struct Part
    {
        enum class Kind
        {
            Code,
            Emphasis,
            Strong,
            Link,
            Typed  // what the user types in an example, after the prompt
        };

        Kind kind;
        std::size_t begin;
        std::size_t length;
        std::wstring target;  // of a link: a web address, a file, or # and the anchor of a heading
    };

    // Where parts overlap, the outer one comes after those in it.
    struct Text
    {
        std::wstring text;
        std::vector<Part> parts;
    };

    struct Block
    {
        // A listing is code that is not an example, but the text itself.
        enum class Kind { Heading, Paragraph, Item, Code, Listing, Table };

        Kind kind;
        int level = 0;  // of a heading, with 1 for the title
        std::vector<std::vector<Text>> rows;  // of a table, with its headings first; the others have just one text

        const Text& text() const { return rows.front().front(); }
    };

    std::vector<Block> blocks;

    // The one that is part of the program.
    static Guide load();
    static Guide parse(std::wstring_view markdown);

    // Makes a guide of other text, such as the list of commands. It keeps its lines, and
    // the names of the groups in it stand out.
    static Guide ofLines(const std::wstring& title, std::span<const std::wstring> lines);

    // What links call a heading: "The window" is the-window.
    static std::wstring anchorOf(std::wstring_view heading);
};
