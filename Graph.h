#pragma once

#include "Numerics.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// From one number up to a larger one.
struct Range
{
    double from = 0.0;
    double to = 0.0;

    double size() const { return to - from; }
    bool operator==(const Range&) const = default;
};

struct CurvePoint
{
    double x = 0.0;
    double y = 0.0;  // NaN where the curve has a gap
};

struct Curve
{
    std::string name;                // the label of the program, such as a
    std::string program;             // its steps, such as "sq 2 -"
    std::vector<CurvePoint> points;  // from left to right
};

// The curves of one or more functions. How to draw it is up to the console or the window.
struct Graph
{
    static constexpr std::size_t MaxCurves = 6;

    Range across;
    Range heights;
    bool hasOwnHeights = false;  // they were chosen, and so another curve does not change them
    std::vector<Curve> curves;
};

// False if the two ends are the same, or too close together or too far apart to work with.
bool isDrawable(const Range& range);

// The round number nearest to x among those where the curves of a graph have a point.
double nearestPointOfGraph(const Range& across, double x);

// Up to about 500 points of the curve of f. They are at round numbers, so that it is clear
// whether f is defined at 0, 1 and so on. f returns NaN where it is not defined.
std::vector<CurvePoint> sampleCurve(const Function& f, const Range& across);

// The heights that show all of a curve. Where it goes on towards infinity, as 1/x does at 0,
// they only show the start of that. Returns nothing if the curve has no points.
std::optional<Range> heightsOf(const Function& f, const std::vector<CurvePoint>& points);

// Adds points where the curve bends, and gaps where it jumps.
void refineCurve(const Function& f, const Range& heights, std::vector<CurvePoint>& points);

// What shows of a curve between these limits. Each part is a line without gaps.
std::vector<std::vector<CurvePoint>> visibleParts(const Curve& curve, const Range& across, const Range& heights);

// Round numbers to mark along an axis.
std::vector<double> ticks(const Range& range, int most);
std::string tickLabel(double value);
