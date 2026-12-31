#pragma once

#include "Calculator.h"
#include "Canvas.h"

#include <optional>
#include <string>

// The graph in the window. It says which part of the curves to show, and draws them with
// their axes and with the values at the place the user points at. It leaves it to the window
// to have the calculator work out the curves again.
class GraphView
{
public:
    // The small buttons above the graph.
    enum class Button { ZoomOut, ZoomIn, Reset, Close };
    static constexpr int ButtonCount = 4;

    // Starts with all of a graph that was just plotted.
    void show(const Graph& graph);

    void draw(Canvas& canvas, const Canvas::Area& area, const Calculator& calculator, std::optional<Button> hovered);
    static Canvas::Area buttonArea(const Canvas::Area& area, Button button);

    // What to show now. The curves have to be worked out again if they are for something else.
    const Range& across() const { return across_; }
    const Range& heights() const { return heights_; }
    bool isCurrent(const Graph& graph) const { return graph.across == across_ && graph.heights == heights_; }

    // The mouse is here, in the units of the area that was drawn last.
    void pointAt(float x, float y);
    void stopPointing() { pointed_.reset(); }

    // The x of the point that is marked, if any. It is a round number.
    std::optional<double> pointed() const { return pointed_; }

    // Marks another point, some steps to the right.
    void step(int steps);

    // Moves the curves along with the mouse.
    void drag(float byX, float byY);

    // Shows more, for a factor above 1, or less. The place that is marked stays where it is.
    void zoom(double factor);
    void reset();

private:
    // Puts these limits in place, unless they are too close together or too far apart.
    void change(const Range& across, const Range& heights);

    Range across_;
    Range heights_;
    Range firstAcross_;  // as it was plotted
    Range firstHeights_;
    Canvas::Area plot_;  // where the curves are
    std::optional<double> pointed_;
    double pointedHeight_ = 0.0;
};
