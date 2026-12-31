#include "GraphView.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>
#include <vector>

namespace
{
    using Align = Canvas::Align;
    using Area = Canvas::Area;
    using Button = GraphView::Button;
    using Position = Canvas::Position;
    using Style = Canvas::Style;

    constexpr unsigned Background = 0x131518;
    constexpr unsigned ButtonColour = 0x2B2E34;
    constexpr unsigned HoveredButton = 0x3A3E46;
    constexpr unsigned GridColour = 0x24272C;
    constexpr unsigned AxisColour = 0x565B65;
    constexpr unsigned PointerColour = 0x7C828D;
    constexpr unsigned TextColour = 0xECEDEF;
    constexpr unsigned LabelColour = 0xB9BDC4;

    // These can be told apart on this background, also with the usual kinds of colour
    // blindness, as long as they are used in this order.
    constexpr unsigned CurveColours[Graph::MaxCurves] = { 0x338CED, 0xE76624, 0x00A888, 0xD28E05, 0xE24D8B, 0x0AAC23 };

    constexpr float HeaderHeight = 40.0f;
    constexpr float FooterHeight = 26.0f;
    constexpr float Edge = 14.0f;

    struct ButtonLook
    {
        const wchar_t* label;
        float width;
    };
    constexpr ButtonLook Buttons[GraphView::ButtonCount] = { { L"\u2212", 28.0f }, { L"+", 28.0f }, { L"Reset", 52.0f }, { L"Keys", 52.0f } };

    std::wstring widen(const std::string& text)
    {
        return { text.begin(), text.end() };
    }

    // How far along a range a value is, from 0 to 1.
    double part(double value, const Range& range)
    {
        return (value - range.from) / range.size();
    }

    // What is written above the graph: the marked x if there is one, and something for each
    // curve after a short line in its colour.
    struct Header
    {
        static constexpr float LineWidth = 14.0f;
        static constexpr float LineGap = 6.0f;

        float size;  // also the room between them
        std::wstring x;
        std::vector<std::wstring> curves;

        float width(Canvas& canvas) const
        {
            float total = x.empty() ? 0.0f : canvas.widthOf(x, { .size = size }) + size;
            for (const std::wstring& curve : curves)
                total += LineWidth + LineGap + canvas.widthOf(curve, { .size = size }) + 1.0f + size;
            return total - size;
        }
    };

    // The point of a curve that is nearest to an x.
    const CurvePoint& pointNear(const Curve& curve, double x)
    {
        const auto after = std::ranges::lower_bound(curve.points, x, {}, &CurvePoint::x);
        if (after == curve.points.end())
            return curve.points.back();
        const bool isBefore = after != curve.points.begin() && x - std::prev(after)->x < after->x - x;
        return isBefore ? *std::prev(after) : *after;
    }
}

void GraphView::show(const Graph& graph)
{
    across_ = firstAcross_ = graph.across;
    heights_ = firstHeights_ = graph.heights;
    pointed_.reset();
}

Area GraphView::buttonArea(const Area& area, Button button)
{
    float right = area.right() - Edge;
    for (int i = ButtonCount - 1; i > static_cast<int>(button); --i)
        right -= Buttons[i].width + 6.0f;
    const float width = Buttons[static_cast<int>(button)].width;
    return { right - width, area.y + 8.0f, width, 24.0f };
}

void GraphView::draw(Canvas& canvas, const Area& area, const Calculator& calculator, std::optional<Button> hovered)
{
    const Graph& graph = *calculator.graph();
    const bool isSingle = graph.curves.size() == 1;
    canvas.fill(area, Background, 8.0f);
    for (int i = 0; i < ButtonCount; ++i)
    {
        const Button button = static_cast<Button>(i);
        const Area place = buttonArea(area, button);
        canvas.fill(place, hovered == button ? HoveredButton : ButtonColour, 5.0f);
        canvas.text(Buttons[i].label, place, { .size = 12.5f, .colour = LabelColour, .align = Align::Centre });
    }

    // The labels decide how much room is left for the curves.
    const Style labelStyle{ .size = 12.0f, .colour = LabelColour };
    const float height = area.height - HeaderHeight - FooterHeight;
    const std::vector<double> rows = ticks(heights_, std::max(static_cast<int>(height / 44.0f), 2));
    float labelWidth = 0.0f;
    for (const double row : rows)
        labelWidth = std::max(labelWidth, canvas.widthOf(widen(tickLabel(row)), labelStyle));
    const float nameWidth = isSingle ? 0.0f : 26.0f;
    plot_ = { area.x + Edge + labelWidth + 8.0f, area.y + HeaderHeight, 0.0f, height };
    plot_.width = area.right() - Edge - nameWidth - plot_.x;

    const auto placeOf = [&](const CurvePoint& point)
    {
        return Position{ plot_.x + static_cast<float>(part(point.x, across_)) * plot_.width,
            plot_.bottom() - static_cast<float>(part(point.y, heights_)) * plot_.height };
    };

    // Lines at round numbers. Those at 0 stand out.
    for (const double row : rows)
    {
        const float y = placeOf({ across_.from, row }).y;
        canvas.fill({ plot_.x, std::round(y) - 0.5f, plot_.width, 1.0f }, row == 0.0 ? AxisColour : GridColour);
        canvas.text(widen(tickLabel(row)), { area.x + Edge, y - 8.0f, labelWidth + 1.0f, 16.0f }, { .size = 12.0f, .colour = LabelColour, .align = Align::Right });
    }
    std::vector<double> columns;
    for (int most = std::max(static_cast<int>(plot_.width / 70.0f), 1);; most /= 2)
    {
        columns = ticks(across_, most);
        float widest = 0.0f;
        for (const double column : columns)
            widest = std::max(widest, canvas.widthOf(widen(tickLabel(column)), labelStyle));
        if (most <= 1 || (widest + 16.0f) * columns.size() <= plot_.width)
            break;
    }
    for (const double column : columns)
    {
        const float x = placeOf({ column, heights_.from }).x;
        canvas.fill({ std::round(x) - 0.5f, plot_.y, 1.0f, plot_.height }, column == 0.0 ? AxisColour : GridColour);
        const std::wstring label = widen(tickLabel(column));
        const float width = canvas.widthOf(label, labelStyle) + 1.0f;
        const float left = std::clamp(x - width / 2.0f, area.x + 4.0f, area.right() - 4.0f - width);
        canvas.text(label, { left, plot_.bottom() + 4.0f, width, 16.0f }, labelStyle);
    }

    // A little more than what shows, so that the lines do not end inside.
    const Range moreHeights{ heights_.from - heights_.size() / 20.0, heights_.to + heights_.size() / 20.0 };
    canvas.clip({ plot_.x, plot_.y, plot_.width, plot_.height });
    std::vector<std::pair<float, std::size_t>> ends;
    for (std::size_t i = 0; i < graph.curves.size(); ++i)
    {
        std::vector<std::vector<CurvePoint>> parts = visibleParts(graph.curves[i], across_, moreHeights);
        for (const std::vector<CurvePoint>& points : parts)
        {
            std::vector<Position> line;
            for (const CurvePoint& point : points)
                line.push_back(placeOf(point));
            canvas.line(line, CurveColours[i], line.size() == 1 ? 4.0f : 2.0f);
        }
        if (parts.empty())
            continue;
        const Position end = placeOf(parts.back().back());
        if (end.x > plot_.right() - 2.0f && end.y >= plot_.y && end.y <= plot_.bottom())
            ends.push_back({ end.y, i });
    }

    const std::optional<double> x = pointed_;
    if (x)
    {
        const float place = placeOf({ *x, heights_.from }).x;
        canvas.fill({ std::round(place) - 0.5f, plot_.y, 1.0f, plot_.height }, PointerColour);
        for (std::size_t i = 0; i < graph.curves.size(); ++i)
        {
            const CurvePoint& point = pointNear(graph.curves[i], *x);
            if (std::isnan(point.y) || point.y < moreHeights.from || point.y > moreHeights.to)
                continue;
            canvas.dot(placeOf(point), Background, 6.0f);
            canvas.dot(placeOf(point), CurveColours[i], 4.0f);
        }
    }
    canvas.unclip();

    // The names stand where the curves end, as long as they do not cover each other.
    if (!isSingle)
    {
        std::ranges::sort(ends);
        float last = -100.0f;
        for (const auto& [y, curve] : ends)
        {
            if (y - last < 14.0f)
                continue;
            canvas.text(widen(graph.curves[curve].name), { plot_.right() + 5.0f, y - 8.0f, nameWidth, 16.0f }, labelStyle);
            last = y;
        }
    }

    // Above the graph are the names of the curves, and the values at the marked point. They
    // get smaller and have fewer digits if there is no room for them otherwise.
    const float right = buttonArea(area, Button::ZoomOut).x - 12.0f;
    const auto header = [&](float size, int digits)
    {
        std::vector<std::wstring> texts;
        for (const Curve& curve : graph.curves)
        {
            const double y = x ? pointNear(curve, *x).y : 0.0;
            std::string value = calculator.format(y);
            if (const std::string rounded = std::format("{:.{}g}", y, digits); !isSingle && rounded.size() < value.size())
                value = rounded;
            texts.push_back(widen(curve.name) + (!x ? L"" : std::isnan(y) ? L" is not defined" : L" = " + widen(value)));
        }
        return Header{ size, x ? L"x = " + widen(calculator.format(*x)) : L"", texts };
    };
    Header shown = header(14.0f, 6);
    if (shown.width(canvas) > right - area.x - Edge)
        shown = header(12.0f, 4);
    float left = area.x + Edge;
    const auto write = [&](const std::wstring& text, unsigned colour, float after)
    {
        const Style style{ .size = shown.size, .colour = colour };
        const float width = std::min(canvas.widthOf(text, style) + 1.0f, right - left);
        if (width > 0.0f)
            canvas.text(text, { left, area.y + 8.0f, width, 24.0f }, style);
        left += width + after;
    };
    if (x)
        write(shown.x, TextColour, shown.size);
    for (std::size_t i = 0; i < graph.curves.size(); ++i)
    {
        if (left + Header::LineWidth < right)
            canvas.fill({ left, area.y + 18.5f, Header::LineWidth, 3.0f }, CurveColours[i], 1.5f);
        left += Header::LineWidth + Header::LineGap;
        write(shown.curves[i], TextColour, shown.size);
    }
    if (isSingle && !x)
        write(widen(graph.curves.front().program), LabelColour, 0.0f);
}

void GraphView::pointAt(float x, float y)
{
    if (plot_.width <= 0.0f || plot_.height <= 0.0f)
        return;
    const double place = std::clamp((x - plot_.x) / plot_.width, 0.0f, 1.0f);
    pointed_ = nearestPointOfGraph(across_, across_.from + place * across_.size());
    pointedHeight_ = heights_.from + std::clamp((plot_.bottom() - y) / plot_.height, 0.0f, 1.0f) * heights_.size();
}

void GraphView::step(int steps)
{
    const double middle = across_.from + across_.size() / 2.0;
    // Two points next to each other can be less than a dot apart, so this moves by more.
    const double size = across_.size() / 200.0;
    pointed_ = nearestPointOfGraph(across_, pointed_ ? *pointed_ + steps * size : middle);
    pointedHeight_ = heights_.from + heights_.size() / 2.0;
}

void GraphView::drag(float byX, float byY)
{
    const double x = -byX / std::max(plot_.width, 1.0f) * across_.size();
    const double y = byY / std::max(plot_.height, 1.0f) * heights_.size();
    change({ across_.from + x, across_.to + x }, { heights_.from + y, heights_.to + y });
}

void GraphView::zoom(double factor)
{
    const auto around = [&](const Range& range, double centre)
    {
        return Range{ centre - (centre - range.from) * factor, centre + (range.to - centre) * factor };
    };
    const double x = pointed_.value_or(across_.from + across_.size() / 2.0);
    const double y = pointed_ ? pointedHeight_ : heights_.from + heights_.size() / 2.0;
    change(around(across_, x), around(heights_, y));
}

void GraphView::reset()
{
    across_ = firstAcross_;
    heights_ = firstHeights_;
    pointed_.reset();
}

void GraphView::change(const Range& across, const Range& heights)
{
    if (!isDrawable(across) || !isDrawable(heights))
        return;
    across_ = across;
    heights_ = heights;
}
