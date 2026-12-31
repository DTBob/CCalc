#include "GuideLayout.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    using Area = Canvas::Area;
    using Font = Canvas::Font;
    using Kind = Guide::Block::Kind;
    using Look = GuideLayout::Look;
    using Style = Canvas::Style;

    constexpr float TextSize = 14.0f;
    constexpr float CodeSize = 13.0f;
    constexpr float SmallestCode = 9.0f;
    constexpr float ItemIndent = 18.0f;
    constexpr float AnyWidth = 100000.0f;

    Style headingStyle(int level, const Look& look)
    {
        return { .size = level == 1 ? 24.0f : level == 2 ? 19.0f : 15.5f, .colour = look.title, .bold = true };
    }

    // The room above a block.
    float gapBefore(const Guide::Block& block, const Guide::Block& before)
    {
        if (block.kind == Kind::Heading)
            return block.level == 2 ? 30.0f : 20.0f;
        if (before.kind == Kind::Heading)
            return 8.0f;
        return block.kind == Kind::Item && before.kind == Kind::Item ? 4.0f : 12.0f;
    }

    std::vector<Canvas::Part> partsOf(const Guide::Text& text, const Look& look)
    {
        using PartKind = Guide::Part::Kind;
        std::vector<Canvas::Part> parts;
        for (const Guide::Part& part : text.parts)
        {
            Canvas::Part result{ part.begin, part.length };
            switch (part.kind)
            {
            case PartKind::Code:
                result.font = Font::Digits;
                result.size = CodeSize;
                result.colour = look.code;
                break;
            case PartKind::Emphasis:
                result.italic = true;
                break;
            case PartKind::Strong:
                result.bold = true;
                break;
            case PartKind::Link:
                result.colour = look.link;
                result.underlined = !look.isForPaper;
                break;
            case PartKind::Typed:
                result.colour = look.code;
                result.bold = look.isForPaper;
                break;
            }
            parts.push_back(result);
        }
        return parts;
    }

    // The size at which the longest line fits.
    float sizeToFit(const Canvas& canvas, const Guide::Text& text, float room)
    {
        const Style style{ .size = CodeSize, .font = Font::Digits };
        const float longest = canvas.arrange(text.text, AnyWidth, GuideLayout::LineHeight, style).width() + 1.0f;
        return std::max(std::min(1.0f, room / longest) * CodeSize, SmallestCode);
    }
}

const Look GuideLayout::Screen{ .title = 0xFFFFFF, .text = 0xD5D8DD, .quiet = 0xB9BDC4, .code = 0xF0D264, .link = 0x93C5FF, .line = 0x343840, .example = 0x202329, .isForPaper = false };
const Look GuideLayout::Paper{ .title = 0, .text = 0, .quiet = 0, .code = 0, .link = 0, .line = 0xB0B0B0, .example = 0xF0F0F0, .isForPaper = true };

// Puts all of it below each other.
GuideLayout::GuideLayout(const Guide& guide, const Canvas& canvas, float width, const Look& look)
{
    float y = 0.0f;
    const Guide::Block* before = nullptr;
    for (const Guide::Block& block : guide.blocks)
    {
        if (before)
            y += gapBefore(block, *before);
        before = &block;
        const float top = y;
        const Style style{ .size = TextSize, .colour = look.text };
        switch (block.kind)
        {
        case Kind::Heading:
        {
            const Style titleStyle = headingStyle(block.level, look);
            const float lineHeight = titleStyle.size * 1.4f;
            chapters.push_back({ block.text().text, Guide::anchorOf(block.text().text), block.level, y });
            y += addText(canvas, block.text(), { 0.0f, y, width }, lineHeight, titleStyle, look);
            if (block.level == 2)
            {
                shapes.push_back({ { 0.0f, y + 3.0f, width, 1.0f }, look.line, 0.0f });
                y += 4.0f;
            }
            rows.push_back({ top, y, top, lineHeight, true });
            break;
        }
        case Kind::Item:
            shapes.push_back({ { 5.0f, y + LineHeight / 2.0f - 1.5f, 5.0f, 5.0f }, look.quiet, 2.5f });
            y += addText(canvas, block.text(), { ItemIndent, y, width - ItemIndent }, LineHeight, style, look);
            rows.push_back({ top, y, top, LineHeight, false });
            break;
        case Kind::Code:
            y += addExample(canvas, block.text(), y, width, look);
            break;
        case Kind::Listing:
            y += addListing(canvas, block.text(), y, width, look);
            break;
        case Kind::Table:
            y += addTable(canvas, block, y, width, look);
            break;
        default:
            y += addText(canvas, block.text(), { 0.0f, y, width }, LineHeight, style, look);
            rows.push_back({ top, y, top, LineHeight, block.text().text.ends_with(L':') });
            break;
        }
    }
    height = y;
}

// Adds a text at the top of the area, and returns how high it is.
float GuideLayout::addText(const Canvas& canvas, const Guide::Text& text, const Area& area, float lineHeight, const Style& style, const Look& look)
{
    for (const Guide::Part& part : text.parts)
    {
        if (part.kind == Guide::Part::Kind::Link)
            links.push_back({ pieces.size(), part.begin, part.length, part.target });
    }
    Canvas::Passage passage = canvas.arrange(text.text, area.width, lineHeight, style, partsOf(text, look));
    const float textHeight = passage.height();
    pieces.push_back({ std::move(passage), { area.x, area.y, area.width, textHeight } });
    return textHeight;
}

// An example keeps its lines, so if they are too long for the box it gets smaller letters.
float GuideLayout::addExample(const Canvas& canvas, const Guide::Text& text, float top, float width, const Look& look)
{
    constexpr float Padding = 10.0f;
    const float room = width - 2.0f * Padding;
    const Style style{ .size = sizeToFit(canvas, text, room), .colour = look.quiet, .font = Font::Digits };
    const float lineHeight = style.size * 1.45f;

    const std::size_t shape = shapes.size();
    shapes.push_back({ {}, look.example, 6.0f });
    const float boxHeight = addText(canvas, text, { Padding, top + Padding, room }, lineHeight, style, look) + 2.0f * Padding;
    shapes[shape].area = { 0.0f, top, width, boxHeight };
    rows.push_back({ top, top + boxHeight, top + Padding, lineHeight, false });
    return boxHeight;
}

// The same without a box.
float GuideLayout::addListing(const Canvas& canvas, const Guide::Text& text, float top, float width, const Look& look)
{
    const Style style{ .size = sizeToFit(canvas, text, width), .colour = look.text, .font = Font::Digits };
    const float lineHeight = style.size * 1.3f;
    const float listingHeight = addText(canvas, text, { 0.0f, top, width }, lineHeight, style, look);
    rows.push_back({ top, top + listingHeight, top, lineHeight, false });
    return listingHeight;
}

float GuideLayout::addTable(const Canvas& canvas, const Guide::Block& table, float top, float width, const Look& look)
{
    constexpr float Gap = 20.0f;
    constexpr float Padding = 4.0f;
    const Style style{ .size = TextSize, .colour = look.text };
    Style titleStyle = style;
    titleStyle.colour = look.title;
    titleStyle.bold = true;

    // Every column is as wide as it needs to be, up to its share of the room, and the last one gets the rest.
    const std::size_t columns = table.rows.front().size();
    std::vector<float> lefts{ 0.0f };
    for (std::size_t column = 0; column + 1 < columns; ++column)
    {
        float widest = 0.0f;
        for (const std::vector<Guide::Text>& row : table.rows)
        {
            if (column < row.size())
                widest = std::max(widest, canvas.arrange(row[column].text, AnyWidth, LineHeight, titleStyle, partsOf(row[column], look)).width() + 1.0f);
        }
        const float share = (width - lefts.back()) / (columns - column);
        lefts.push_back(lefts.back() + std::min(widest + Gap, share));
    }
    lefts.push_back(width + Gap);

    float y = top;
    for (const std::vector<Guide::Text>& row : table.rows)
    {
        const bool isTitle = &row == &table.rows.front();
        const float rowTop = y;
        float rowHeight = LineHeight;
        for (std::size_t column = 0; column < std::min(columns, row.size()); ++column)
        {
            const Area cell{ lefts[column], y + Padding, lefts[column + 1] - lefts[column] - Gap };
            rowHeight = std::max(rowHeight, addText(canvas, row[column], cell, LineHeight, isTitle ? titleStyle : style, look));
        }
        y += rowHeight + 2.0f * Padding;
        shapes.push_back({ { 0.0f, y - 1.0f, width, 1.0f }, look.line, 0.0f });
        rows.push_back({ rowTop, y, rowTop + Padding, LineHeight, isTitle });
    }
    return y - top;
}

std::vector<GuideLayout::Slice> GuideLayout::pages(const Slice& all, float pageHeight) const
{
    std::vector<Slice> result;
    const std::size_t last = std::ranges::lower_bound(rows, all.bottom, {}, &Row::top) - rows.begin();
    std::size_t row = std::ranges::lower_bound(rows, all.top, {}, &Row::top) - rows.begin();
    float top = all.top;
    while (row < last)
    {
        std::size_t next = row;
        while (next < last && rows[next].bottom - top <= pageHeight)
            ++next;
        std::size_t end = next;
        while (next < last && end > row && rows[end - 1].staysWithNext)
            --end;

        // If the page can end nowhere, the next row is cut between two of its lines.
        float lines = 0.0f;
        if (end == row)
        {
            lines = std::floor((top + pageHeight - rows[next].firstLine) / rows[next].lineHeight + 0.001f);
            if (next == row)
                lines = std::max(lines, std::round((top - rows[next].firstLine) / rows[next].lineHeight) + 1.0f);
            else if (lines < 1.0f)
                end = next;
        }
        if (end > row)
        {
            result.push_back({ top, rows[end - 1].bottom });
            row = end;
            top = row < last ? rows[row].top : top;
            continue;
        }
        const Row& cut = rows[next];
        const float bottom = cut.firstLine + lines * cut.lineHeight;
        result.push_back({ top, bottom });
        row = next;
        top = bottom;
        if (cut.bottom - top < cut.lineHeight - 0.1f && ++row < last)  // only the edge of the box is left
            top = rows[row].top;
    }
    return result;
}
