#include "GuidePages.h"

#include <algorithm>
#include <stdexcept>

namespace
{
    constexpr float FooterHeight = 34.0f;
    constexpr float FooterLineHeight = 16.0f;
    constexpr float NumberWidth = 80.0f;
    constexpr Canvas::Style FooterStyle{ .size = 11.5f, .colour = 0x606060 };
}

GuidePages::GuidePages(const Guide& guide, const Canvas::Area& page, std::optional<std::size_t> chapter)
    : canvas_(Canvas::forPaper()), page_(page), layout_(guide, canvas_, page.width, GuideLayout::Paper)
{
    GuideLayout::Slice all{ 0.0f, layout_.height };
    if (chapter)
    {
        const auto first = layout_.chapters.begin() + *chapter;
        const auto next = std::find_if(first + 1, layout_.chapters.end(), [](const GuideLayout::Chapter& other) { return other.level <= 2; });
        all.top = first->top;
        if (next != layout_.chapters.end())
            all.bottom = next->top;
    }
    pages_ = layout_.pages(all, page.height - FooterHeight);
}

std::size_t GuidePages::print(Printer& printer) const
{
    std::vector<std::size_t> wanted;
    for (std::size_t page = 0; page < pages_.size(); ++page)
    {
        if (printer.wantsPage(page + 1))
            wanted.push_back(page);
    }
    if (wanted.empty() || !printer.begin(layout_.chapters.front().title))
        return 0;
    for (const std::size_t page : wanted)
    {
        printer.beginPage();
        drawPage(printer, page);
        printer.endPage();
    }
    printer.end();
    return wanted.size();
}

void GuidePages::drawPage(Printer& printer, std::size_t page) const
{
    const GuideLayout::Slice& slice = pages_[page];
    printer.clip({ page_.x, page_.y, page_.width, slice.bottom - slice.top });
    layout_.draw(printer, slice, { page_.x, page_.y });
    printer.unclip();

    const float top = page_.bottom() - FooterLineHeight;
    printer.fill({ page_.x, top - 6.0f, page_.width, 1.0f }, GuideLayout::Paper.line);
    printer.draw(canvas_.arrange(footer(slice), page_.width - NumberWidth, FooterLineHeight, FooterStyle), { page_.x, top });
    const Canvas::Passage number = canvas_.arrange(std::to_wstring(page + 1) + L" / " + std::to_wstring(pages_.size()), NumberWidth, FooterLineHeight, FooterStyle);
    printer.draw(number, { page_.right() - number.width(), top });
}

// The title, and the chapter that the page starts in, or that starts on it.
std::wstring GuidePages::footer(const GuideLayout::Slice& slice) const
{
    const std::wstring& title = layout_.chapters.front().title;
    const std::wstring* chapter = nullptr;
    for (const GuideLayout::Chapter& other : layout_.chapters)
    {
        if (other.level == 2 && (other.top <= slice.top || (!chapter && other.top < slice.bottom)))
            chapter = &other.title;
    }
    return chapter ? title + L"  -  " + *chapter : title;
}
