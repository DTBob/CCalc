#include "ScrollBar.h"

#include <algorithm>

namespace
{
    constexpr unsigned Colour = 0x4A4F59;
    constexpr unsigned HoveredColour = 0x8A909B;
    constexpr float SmallestThumb = 28.0f;
}

ScrollBar ScrollBar::at(const Canvas::Area& area, float total, float shown, float top)
{
    return { { area.right() - Width, area.y + 6.0f, Width, area.height - 12.0f }, total, shown, top };
}

Canvas::Area ScrollBar::thumb() const
{
    if (!isNeeded())
        return track;
    const float height = std::clamp(track.height * shown / total, std::min(SmallestThumb, track.height), track.height);
    const float part = std::clamp(top / (total - shown), 0.0f, 1.0f);
    return { track.x, track.y + (track.height - height) * part, track.width, height };
}

float ScrollBar::topFor(float thumbTop) const
{
    const float room = track.height - thumb().height;
    if (!isNeeded() || room <= 0.0f)
        return 0.0f;
    return std::clamp((thumbTop - track.y) / room, 0.0f, 1.0f) * (total - shown);
}

void ScrollBar::draw(Canvas& canvas, bool isHovered) const
{
    if (!isNeeded())
        return;
    const float width = isHovered ? 8.0f : 4.0f;
    const Canvas::Area place = thumb();
    canvas.fill({ place.right() - 6.0f - width, place.y, width, place.height }, isHovered ? HoveredColour : Colour, width / 2.0f);
}
