#pragma once

#include "Canvas.h"

// A scroll bar: how much there is, how much of it shows, and where that starts. These can be
// in any unit, such as lines.
struct ScrollBar
{
    static constexpr float Width = 20.0f;  // the bar is thinner, but this is where it can be clicked

    Canvas::Area track;
    float total = 0.0f;
    float shown = 0.0f;
    float top = 0.0f;

    // A bar along the right edge of an area.
    static ScrollBar at(const Canvas::Area& area, float total, float shown, float top);

    bool isNeeded() const { return total > shown; }

    // The part that moves.
    Canvas::Area thumb() const;

    // What top has to be for the thumb to start at this height. It stays within the limits.
    float topFor(float thumbTop) const;

    void draw(Canvas& canvas, bool isHovered) const;
};
