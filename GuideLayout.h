#pragma once

#include "Canvas.h"
#include "Guide.h"

#include <cstddef>
#include <string>
#include <vector>

// The guide with its lines broken to fit a width, and everything in its place. The window
// shows a part of it, and on paper it goes over pages.
struct GuideLayout
{
    struct Look
    {
        unsigned title;
        unsigned text;
        unsigned quiet;  // for dots and examples
        unsigned code;
        unsigned link;
        unsigned line;
        unsigned example;  // the box behind it
        bool isForPaper;   // without colours, so what the user types is bold, and links do not show
    };
    static const Look Screen;
    static const Look Paper;

    static constexpr float LineHeight = 21.0f;

    // All places are measured from the top left corner of the guide.
    struct Piece
    {
        Canvas::Passage text;
        Canvas::Area area;
    };

    // A box, a line or a dot.
    struct Shape
    {
        Canvas::Area area;
        unsigned colour;
        float radius;
    };

    struct Chapter
    {
        std::wstring title;
        std::wstring anchor;
        int level;
        float top;
    };

    struct Link
    {
        std::size_t piece;
        std::size_t begin;
        std::size_t length;
        std::wstring target;
    };

    // What a page should not end in the middle of.
    struct Row
    {
        float top;
        float bottom;
        float firstLine;
        float lineHeight;
        bool staysWithNext;  // such as a heading, which should not be the last thing on a page
    };

    // From one height to another.
    struct Slice
    {
        float top;
        float bottom;
    };

    GuideLayout() = default;
    GuideLayout(const Guide& guide, const Canvas& canvas, float width, const Look& look);

    // Divides a slice into pages of no more than a height.
    std::vector<Slice> pages(const Slice& all, float height) const;

    // Draws what is in the slice, with the top left corner of the slice at a place. Rows
    // that are only partly in it are drawn as a whole, so the target has to clip them.
    template <typename Target>
    void draw(Target& target, const Slice& slice, const Canvas::Position& place) const
    {
        const float above = place.y - slice.top;
        const auto isIn = [&](const Canvas::Area& area) { return area.bottom() > slice.top && area.y < slice.bottom; };
        for (const Shape& shape : shapes)
        {
            if (isIn(shape.area))
                target.fill({ place.x + shape.area.x, above + shape.area.y, shape.area.width, shape.area.height }, shape.colour, shape.radius);
        }
        for (const Piece& piece : pieces)
        {
            if (isIn(piece.area))
                target.draw(piece.text, { place.x + piece.area.x, above + piece.area.y });
        }
    }

    std::vector<Piece> pieces;
    std::vector<Shape> shapes;
    std::vector<Chapter> chapters;
    std::vector<Link> links;
    std::vector<Row> rows;
    float height = 0.0f;

private:
    float addText(const Canvas& canvas, const Guide::Text& text, const Canvas::Area& area, float lineHeight, const Canvas::Style& style, const Look& look);
    float addExample(const Canvas& canvas, const Guide::Text& text, float top, float width, const Look& look);
    float addListing(const Canvas& canvas, const Guide::Text& text, float top, float width, const Look& look);
    float addTable(const Canvas& canvas, const Guide::Block& table, float top, float width, const Look& look);
};
