#include "GuideView.h"

#include <algorithm>
#include <utility>

namespace
{
    using Align = Canvas::Align;
    using Area = Canvas::Area;
    using Chapter = GuideLayout::Chapter;

    constexpr unsigned Background = 0x131518;
    constexpr unsigned ButtonColour = 0x2B2E34;
    constexpr unsigned HoveredButton = 0x3A3E46;
    constexpr unsigned CurrentChapter = 0x2C3A5A;
    constexpr unsigned HoveredChapter = 0x24272C;
    constexpr unsigned Separator = 0x343840;
    constexpr unsigned White = 0xFFFFFF;
    constexpr unsigned QuietColour = 0xB9BDC4;

    constexpr float ChaptersWidth = 214.0f;
    constexpr float ChapterHeight = 21.0f;
    constexpr float HeaderHeight = 44.0f;
    constexpr float Edge = 14.0f;
    constexpr float WidestText = 760.0f;  // longer lines are hard to read

    // Where the author keeps the files that come with the README.
    constexpr wchar_t FilesAddress[] = L"https://github.com/DTBob/CCalc/blob/master/";

    struct ButtonLook
    {
        const wchar_t* label;
        float width;
    };
    constexpr ButtonLook Buttons[GuideView::ButtonCount] = { { L"Keys", 52.0f }, { L"Print", 52.0f }, { L"Back", 52.0f } };
}

void GuideView::arrange(const Canvas& canvas, const Area& area)
{
    if (area == area_)
        return;
    if (guide_.blocks.empty())
        guide_ = Guide::load();

    const Place before = place();
    const bool hasOtherWidth = area.width != area_.width;
    area_ = area;
    if (hasOtherWidth)
    {
        layout_ = GuideLayout(guide_, canvas, std::min(textArea().width - 2.0f * Edge - ScrollBar::Width, WidestText), GuideLayout::Screen);
        show(before);
    }
    scrollTo(Bar::Text, top_);
    scrollTo(Bar::Chapters, chaptersTop_);
}

void GuideView::draw(Canvas& canvas, const Area& area, const Hovered& hovered)
{
    arrange(canvas, area);
    canvas.fill(area, Background, 8.0f);
    for (const Button button : { Button::Keys, Button::Print, Button::Back })
    {
        if (button == Button::Back && !canGoBack())
            continue;
        const Area place = buttonArea(area, button);
        canvas.fill(place, hovered.button == button ? HoveredButton : ButtonColour, 5.0f);
        canvas.text(Buttons[static_cast<int>(button)].label, place, { .size = 12.5f, .colour = QuietColour, .align = Align::Centre });
    }

    const Area list = chaptersArea();
    const std::size_t current = currentChapter();
    canvas.clip(list);
    float y = list.y - chaptersTop_;
    for (const std::size_t chapter : listedChapters())
    {
        const Area row{ list.x, y, list.width - ScrollBar::Width, ChapterHeight };
        if (row.bottom() > list.y && row.y < list.bottom())
        {
            const bool isCurrent = chapter == current;
            if (isCurrent || hovered.chapter == static_cast<int>(chapter))
                canvas.fill(row, isCurrent ? CurrentChapter : HoveredChapter, 4.0f);
            const float indent = layout_.chapters[chapter].level > 2 ? 22.0f : 8.0f;
            canvas.text(layout_.chapters[chapter].title, { row.x + indent, row.y, row.width - indent - 4.0f, row.height },
                { .size = 12.5f, .colour = isCurrent ? White : QuietColour });
        }
        y += ChapterHeight;
    }
    canvas.unclip();

    const Area text = textArea();
    canvas.fill({ text.x, area.y + 8.0f, 1.0f, area.height - 16.0f }, Separator);
    canvas.clip(text);
    layout_.draw(canvas, { top_ - Edge, top_ + text.height }, { text.x + Edge, text.y });
    canvas.unclip();
    for (const Bar which : { Bar::Text, Bar::Chapters })
        bar(which).draw(canvas, hovered.bar == which);
}

Canvas::Area GuideView::buttonArea(const Area& area, Button button)
{
    float left = area.x + Edge;
    for (int i = 0; i < static_cast<int>(button); ++i)
        left += Buttons[i].width + 6.0f;
    return { left, area.y + 10.0f, Buttons[static_cast<int>(button)].width, 24.0f };
}

Canvas::Area GuideView::textArea() const
{
    return { area_.x + ChaptersWidth, area_.y, area_.width - ChaptersWidth, area_.height };
}

Canvas::Area GuideView::chaptersArea() const
{
    return { area_.x + 6.0f, area_.y + HeaderHeight, ChaptersWidth - 6.0f, area_.height - HeaderHeight - 6.0f };
}

std::optional<int> GuideView::chapterAt(float x, float y) const
{
    const Area list = chaptersArea();
    if (!list.contains(x, y))
        return std::nullopt;
    const std::vector<std::size_t> listed = listedChapters();
    const std::size_t row = static_cast<std::size_t>((y - list.y + chaptersTop_) / ChapterHeight);
    return row < listed.size() ? std::optional(static_cast<int>(listed[row])) : std::nullopt;
}

std::optional<int> GuideView::linkAt(float x, float y) const
{
    const Area text = textArea();
    if (!text.contains(x, y))
        return std::nullopt;
    x -= text.x + Edge;
    y -= text.y + Edge - top_;
    for (std::size_t i = 0; i < layout_.links.size(); ++i)
    {
        const GuideLayout::Link& link = layout_.links[i];
        const GuideLayout::Piece& piece = layout_.pieces[link.piece];
        if (!piece.area.contains(x, y))
            continue;
        const std::optional<std::size_t> character = piece.text.characterAt({ x - piece.area.x, y - piece.area.y });
        if (character && *character >= link.begin && *character < link.begin + link.length)
            return static_cast<int>(i);
    }
    return std::nullopt;
}

ScrollBar GuideView::bar(Bar bar) const
{
    if (bar == Bar::Chapters)
        return ScrollBar::at(chaptersArea(), listedChapters().size() * ChapterHeight, chaptersArea().height, chaptersTop_);
    // There is room below the end, so that the last chapter can start at the top as well.
    const float lastChapter = layout_.chapters.empty() ? 0.0f : layout_.chapters.back().top;
    const float total = std::max(layout_.height + 2.0f * Edge, lastChapter + area_.height);
    return ScrollBar::at(textArea(), total, area_.height, top_);
}

void GuideView::scrollTo(Bar which, float top)
{
    const ScrollBar limits = bar(which);
    const float allowed = std::clamp(top, 0.0f, std::max(limits.total - limits.shown, 0.0f));
    if (which == Bar::Chapters)
    {
        chaptersTop_ = allowed;
        return;
    }
    const std::size_t before = currentChapter();
    top_ = allowed;
    if (currentChapter() != before)
        showCurrentChapter();
}

void GuideView::scrollBy(Bar which, float distance)
{
    scrollTo(which, (which == Bar::Text ? top_ : chaptersTop_) + distance);
}

// The last lines of a page are the first ones of the next.
float GuideView::pageHeight() const
{
    return std::max(area_.height - 2.0f * GuideLayout::LineHeight, GuideLayout::LineHeight);
}

// The one at the top of the text.
std::size_t GuideView::currentChapter() const
{
    const auto after = std::ranges::upper_bound(layout_.chapters, top_ + GuideLayout::LineHeight, {}, &Chapter::top);
    return std::max<std::ptrdiff_t>(after - layout_.chapters.begin(), 1) - 1;
}

std::size_t GuideView::openChapter() const
{
    std::size_t chapter = currentChapter();
    while (chapter > 0 && layout_.chapters[chapter].level > 2)
        --chapter;
    return chapter;
}

// The parts of a chapter are only listed while the text is in that chapter.
std::vector<std::size_t> GuideView::listedChapters() const
{
    const auto isPart = [&](std::size_t i) { return layout_.chapters[i].level > 2; };
    const std::size_t open = openChapter();
    std::vector<std::size_t> listed;
    std::size_t chapter = 0;
    for (std::size_t i = 0; i < layout_.chapters.size(); ++i)
    {
        if (!isPart(i))
            chapter = i;
        if (!isPart(i) || chapter == open)
            listed.push_back(i);
    }
    return listed;
}

void GuideView::showCurrentChapter()
{
    const std::vector<std::size_t> listed = listedChapters();
    const auto row = std::ranges::find(listed, currentChapter());
    const float rowTop = (row - listed.begin()) * ChapterHeight;
    const float room = std::max(chaptersArea().height - 3.0f * ChapterHeight, 0.0f);  // with some of what comes after it
    scrollTo(Bar::Chapters, std::clamp(chaptersTop_, std::max(rowTop - room, 0.0f), std::max(rowTop - ChapterHeight, 0.0f)));
}

GuideView::Place GuideView::place() const
{
    if (layout_.pieces.empty())
        return {};
    const auto shows = [&](const GuideLayout::Piece& piece) { return piece.area.bottom() > top_; };
    const auto piece = std::min(std::ranges::find_if(layout_.pieces, shows), layout_.pieces.end() - 1);
    const float down = top_ - piece->area.y;
    return { static_cast<std::size_t>(piece - layout_.pieces.begin()), down < 0.0f ? down : down / piece->area.height };
}

void GuideView::show(const Place& place)
{
    const Area& area = layout_.pieces[place.piece].area;
    scrollTo(Bar::Text, area.y + (place.part < 0.0f ? place.part : place.part * area.height));
    showCurrentChapter();
}

void GuideView::goBack()
{
    if (!canGoBack())
        return;
    show(visited_.back());
    visited_.pop_back();
}

void GuideView::jumpTo(float top)
{
    const Place before = place();
    const float topBefore = top_;
    scrollTo(Bar::Text, top);
    if (top_ != topBefore)
        visited_.push_back(before);
}

void GuideView::goToChapter(int chapter)
{
    jumpTo(layout_.chapters[chapter].top);
}

std::optional<std::wstring> GuideView::follow(int link)
{
    const std::wstring& target = layout_.links[link].target;
    if (!target.starts_with(L'#'))
        return target.starts_with(L"https://") ? target : FilesAddress + target;
    const auto chapter = std::ranges::find(layout_.chapters, target.substr(1), &Chapter::anchor);
    if (chapter != layout_.chapters.end())
        jumpTo(chapter->top);
    return std::nullopt;
}
