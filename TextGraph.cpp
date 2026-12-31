#include "TextGraph.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string_view>

namespace
{
    constexpr int AxisColour = 90;  // these are ANSI codes
    constexpr int CurveColours[Graph::MaxCurves] = { 96, 93, 95, 92, 91, 94 };
    constexpr std::wstring_view PlainMarks = L"*ox#%@";  // to tell curves apart without colours

    std::wstring widen(const std::string& text)
    {
        return { text.begin(), text.end() };
    }

    // The characters of the curves, and how many dots each of them has room for.
    class Picture
    {
    public:
        Picture(int columns, int rows, TextStyle style, bool hasMarks)
            : columns_(columns), rows_(rows), style_(style), hasMarks_(hasMarks && style == TextStyle::Plain),
              dotsAcross_(style == TextStyle::Braille ? 2 : 1), dotsDown_(style == TextStyle::Braille ? 4 : hasMarks_ ? 1 : 2),
              cells_(static_cast<std::size_t>(columns) * rows)
        {
        }

        int columnOf(double x, const Range& across) const { return dotAcross(x, across) / dotsAcross_; }
        int rowOf(double y, const Range& heights) const { return dotDown(y, heights) / dotsDown_; }

        void drawAxes(const Graph& graph)
        {
            const auto hasZero = [](const Range& range) { return range.from <= 0.0 && range.to >= 0.0; };
            const bool isPlain = style_ == TextStyle::Plain;
            int zeroRow = hasZero(graph.heights) ? rowOf(0.0, graph.heights) : -1;
            int zeroColumn = hasZero(graph.across) ? columnOf(0.0, graph.across) : -1;
            // There is a line around the picture at the bottom and on the left already.
            zeroRow = zeroRow == rows_ - 1 ? -1 : zeroRow;
            zeroColumn = zeroColumn == 0 ? -1 : zeroColumn;
            for (int row = 0; row < rows_; ++row)
            {
                for (int column = 0; column < columns_; ++column)
                {
                    if (row == zeroRow && column == zeroColumn)
                        at(column, row).axis = isPlain ? L'+' : L'\u253C';
                    else if (row == zeroRow)
                        at(column, row).axis = isPlain ? L'-' : L'\u2500';
                    else if (column == zeroColumn)
                        at(column, row).axis = isPlain ? L'|' : L'\u2502';
                }
            }
        }

        void drawCurve(const Graph& graph, std::size_t curve)
        {
            for (const std::vector<CurvePoint>& part : visibleParts(graph.curves[curve], graph.across, graph.heights))
            {
                const auto draw = [&](double across, double down)
                {
                    const int x = static_cast<int>(std::lround(across));
                    const int y = static_cast<int>(std::lround(down));
                    Cell& cell = at(x / dotsAcross_, y / dotsDown_);
                    cell.dots |= 1u << (y % dotsDown_ * dotsAcross_ + x % dotsAcross_);
                    cell.curve = curve;
                };
                double x = placeAcross(part.front().x, graph.across);
                double y = placeDown(part.front().y, graph.heights);
                draw(x, y);
                for (const CurvePoint& point : part)
                {
                    const double nextX = placeAcross(point.x, graph.across);
                    const double nextY = placeDown(point.y, graph.heights);
                    const double count = std::ceil(std::max(std::fabs(nextX - x), std::fabs(nextY - y)));
                    for (double i = 1.0; i <= count; ++i)
                        draw(x + (nextX - x) * i / count, y + (nextY - y) * i / count);
                    x = nextX;
                    y = nextY;
                }
            }
        }

        std::wstring row(int row) const
        {
            std::wstring text;
            int colour = 0;
            for (int column = 0; column < columns_; ++column)
            {
                const Cell& cell = cells_[static_cast<std::size_t>(row) * columns_ + column];
                const int wanted = cell.dots != 0 ? CurveColours[cell.curve] : cell.axis != L' ' ? AxisColour : colour;
                if (wanted != colour && style_ != TextStyle::Plain)
                    text += std::format(L"\x1b[{}m", wanted);
                colour = wanted;
                text += cell.dots != 0 ? characterOf(cell) : cell.axis;
            }
            if (style_ == TextStyle::Plain)
                return text.substr(0, text.find_last_not_of(L' ') + 1);
            return text + L"\x1b[0m";
        }

    private:
        struct Cell
        {
            wchar_t axis = L' ';
            unsigned dots = 0;  // of the curve that was drawn last, a bit for each along the rows
            std::size_t curve = 0;
        };

        Cell& at(int column, int row) { return cells_[static_cast<std::size_t>(row) * columns_ + column]; }

        // In dots from the left and from the top.
        double placeAcross(double x, const Range& across) const { return (x - across.from) / across.size() * (columns_ * dotsAcross_ - 1); }
        double placeDown(double y, const Range& heights) const { return (heights.to - y) / heights.size() * (rows_ * dotsDown_ - 1); }
        int dotAcross(double x, const Range& across) const { return static_cast<int>(std::lround(placeAcross(x, across))); }
        int dotDown(double y, const Range& heights) const { return static_cast<int>(std::lround(placeDown(y, heights))); }

        wchar_t characterOf(const Cell& cell) const
        {
            if (hasMarks_)
                return PlainMarks[cell.curve];
            if (style_ == TextStyle::Plain)
                return L" '.:"[cell.dots];
            if (style_ == TextStyle::Blocks)
                return L" \u2580\u2584\u2588"[cell.dots];
            // In braille, the lowest two dots came later, and so their bits are the last ones.
            constexpr unsigned Bits[] = { 0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x40, 0x80 };
            unsigned bits = 0;
            for (int dot = 0; dot < 8; ++dot)
                bits |= (cell.dots >> dot & 1) * Bits[dot];
            return static_cast<wchar_t>(0x2800 + bits);
        }

        int columns_;
        int rows_;
        TextStyle style_;
        bool hasMarks_;
        int dotsAcross_;
        int dotsDown_;
        std::vector<Cell> cells_;
    };
}

std::wstring textGraph(const Graph& graph, int columns, int rows, TextStyle style)
{
    const bool isPlain = style == TextStyle::Plain;
    const std::wstring axisColour = isPlain ? L"" : std::format(L"\x1b[{}m", AxisColour);
    const std::wstring normalColour = isPlain ? L"" : L"\x1b[0m";

    // The labels on the left, at the rows where their heights are.
    const std::vector<double> heights = ticks(graph.heights, std::max(rows / 4, 2));
    std::size_t labelWidth = 0;
    for (const double height : heights)
        labelWidth = std::max(labelWidth, tickLabel(height).size());
    const int left = static_cast<int>(labelWidth) + 4;
    const int width = std::max(columns - left, 10);

    Picture picture(width, rows, style, graph.curves.size() > 1);
    picture.drawAxes(graph);
    for (std::size_t curve = 0; curve < graph.curves.size(); ++curve)
        picture.drawCurve(graph, curve);

    std::wstring text;
    if (graph.curves.size() > 1)
    {
        text += std::wstring(left, L' ');
        for (std::size_t curve = 0; curve < graph.curves.size(); ++curve)
        {
            if (isPlain)
                text += PlainMarks[curve];
            else
                text += std::format(L"\x1b[{}m\u2580\u2580{}", CurveColours[curve], normalColour);
            text += L' ' + widen(graph.curves[curve].name) + (curve + 1 < graph.curves.size() ? L"   " : L"\n");
        }
    }
    for (int row = 0; row < rows; ++row)
    {
        const auto label = std::ranges::find_if(heights, [&](double height) { return picture.rowOf(height, graph.heights) == row; });
        const bool hasLabel = label != heights.end();
        text += std::format(L"  {:>{}} ", hasLabel ? widen(tickLabel(*label)) : L"", labelWidth);
        text += axisColour + (isPlain ? (hasLabel ? L'+' : L'|') : hasLabel ? L'\u2524' : L'\u2502');
        text += normalColour + picture.row(row) + L'\n';
    }

    // The labels below, as many as there is room for.
    std::vector<double> places;
    std::wstring labels;
    for (int most = width / 8; labels.empty() && most > 0; most = most * 2 / 3)
    {
        places = ticks(graph.across, most);
        for (const double place : places)
        {
            const std::wstring label = widen(tickLabel(place));
            const std::size_t size = label.size();
            const std::size_t middle = left + picture.columnOf(place, graph.across);
            const std::size_t begin = std::min(middle - std::min(size / 2, middle), left + width - std::min<std::size_t>(size, width));
            if (!labels.empty() && begin < labels.size() + 2)
            {
                labels.clear();
                break;
            }
            labels += std::wstring(begin - labels.size(), L' ') + label;
        }
    }
    std::wstring axis(width, isPlain ? L'-' : L'\u2500');
    for (const double place : places)
        axis[picture.columnOf(place, graph.across)] = isPlain ? L'+' : L'\u252C';
    text += std::wstring(left - 1, L' ') + axisColour + (isPlain ? L'+' : L'\u2514') + axis + normalColour + L'\n';
    return text + labels + L'\n';
}
