#include "Graph.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <limits>
#include <utility>

namespace
{
    constexpr double NotANumber = std::numeric_limits<double>::quiet_NaN();

    constexpr double MostSteps = 500.0;     // between the points of a curve, to start with
    constexpr int MaxHalvings = 5;          // of one of those steps, where the curve bends
    constexpr int EdgeHalvings = 45;        // to find where a function jumps or stops
    constexpr double Smallest = 1.0 / 800;  // detail worth showing, as a part of the height
    constexpr double Largest = 1e300;       // height to show, so that calculating with it stays possible

    // 1, 2 or 5 times a power of ten.
    class RoundStep
    {
    public:
        // The first of them that is not less than size.
        explicit RoundStep(double size) : exponent_(static_cast<int>(std::floor(std::log10(size))))
        {
            const double scaled = size / std::pow(10.0, exponent_) / (1.0 + 1e-9);
            digit_ = scaled <= 1.0 ? 1.0 : scaled <= 2.0 ? 2.0 : scaled <= 5.0 ? 5.0 : 10.0;
        }

        // Dividing gives exactly the number that typing 0.15 does, which multiplying by 0.05
        // would not.
        double times(double count) const
        {
            const double power = std::pow(10.0, std::abs(exponent_));
            return (exponent_ < 0 ? count * digit_ / power : count * digit_ * power) + 0.0;
        }

        double size() const { return times(1.0); }

    private:
        int exponent_;
        double digit_;
    };

    CurvePoint sample(const Function& f, double x)
    {
        return { x, f(x) };
    }

    CurvePoint between(const Function& f, const CurvePoint& a, const CurvePoint& b)
    {
        return sample(f, a.x + (b.x - a.x) / 2.0);
    }

    bool isGap(const CurvePoint& point)
    {
        return std::isnan(point.y);
    }

    // The highest value near one of the points, or the lowest with a sign of -1. Close to
    // a place where the curve goes towards infinity, that is a very large number.
    double climb(const Function& f, const std::vector<CurvePoint>& points, std::size_t top, double sign)
    {
        const auto heightAt = [&](double x)
        {
            const double y = sign * f(x);
            return std::isnan(y) ? -std::numeric_limits<double>::infinity() : y;
        };
        constexpr double Golden = 0.6180339887498949;
        double left = points[top == 0 ? top : top - 1].x;
        double right = points[std::min(top + 1, points.size() - 1)].x;
        double inner = right - Golden * (right - left);
        double outer = left + Golden * (right - left);
        double innerHeight = heightAt(inner);
        double outerHeight = heightAt(outer);
        double best = std::max({ sign * points[top].y, innerHeight, outerHeight });
        for (int i = 0; i < EdgeHalvings; ++i)
        {
            if (innerHeight >= outerHeight)
            {
                right = std::exchange(outer, inner);
                outerHeight = innerHeight;
                inner = right - Golden * (right - left);
                innerHeight = heightAt(inner);
            }
            else
            {
                left = std::exchange(inner, outer);
                innerHeight = outerHeight;
                outer = left + Golden * (right - left);
                outerHeight = heightAt(outer);
            }
            best = std::max({ best, innerHeight, outerHeight });
        }
        return best;
    }

    // Puts points in between two others where they are needed.
    class Refinement
    {
    public:
        Refinement(const Function& f, const Range& heights) : f_(f), heights_(heights), detail_(heights.size() * Smallest) {}

        std::vector<CurvePoint> run(const std::vector<CurvePoint>& points)
        {
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                if (i > 0)
                {
                    const double before = i > 1 ? bend(points[i - 2], points[i - 1], points[i]) : 0.0;
                    const double after = i + 1 < points.size() ? bend(points[i - 1], points[i], points[i + 1]) : 0.0;
                    // Half way between two points, a curve is away from the straight line by
                    // about an eighth of this.
                    if (isGap(points[i - 1]) != isGap(points[i]))
                        addEdge(points[i - 1], points[i]);
                    else if (std::max(before, after) / 8.0 > detail_ && isVisible(points[i - 1], points[i]))
                        halve(points[i - 1], points[i], MaxHalvings);
                }
                result_.push_back(points[i]);
            }
            return std::move(result_);
        }

    private:
        static double bend(const CurvePoint& a, const CurvePoint& b, const CurvePoint& c)
        {
            const double size = std::fabs((a.y - b.y) - (b.y - c.y));
            return std::isnan(size) ? 0.0 : size;
        }

        bool isVisible(const CurvePoint& a, const CurvePoint& b) const
        {
            return std::min(a.y, b.y) <= heights_.to && std::max(a.y, b.y) >= heights_.from;
        }

        void halve(const CurvePoint& a, const CurvePoint& b, int left)
        {
            if (!isVisible(a, b))
                return;
            const CurvePoint middle = between(f_, a, b);
            if (isGap(middle))
            {
                addEdge(a, middle);
                result_.push_back(middle);
                addEdge(middle, b);
            }
            else if (std::fabs(middle.y - (a.y + (b.y - a.y) / 2.0)) <= detail_)
            {
                result_.push_back(middle);
            }
            else if (left == 0)
            {
                addSteepPart(a, b);
            }
            else
            {
                halve(a, middle, left - 1);
                result_.push_back(middle);
                halve(middle, b, left - 1);
            }
        }

        // Goes on halving to where the curve is steepest. If it is still as steep then, it
        // jumps from one value to another.
        void addSteepPart(CurvePoint a, CurvePoint b)
        {
            const double before = std::fabs(b.y - a.y);
            CurvePoint middle;
            for (int i = 0; i < EdgeHalvings; ++i)
            {
                middle = between(f_, a, b);
                if (isGap(middle))
                    break;
                (std::fabs(middle.y - a.y) > std::fabs(b.y - middle.y) ? b : a) = middle;
            }
            result_.push_back(a);
            if (isGap(middle) || std::fabs(b.y - a.y) > before / 2.0)
                result_.push_back({ a.x, NotANumber });  // after a, so that a is found first
            result_.push_back(b);
        }

        // Follows the curve up to where it stops, between a point and a gap.
        void addEdge(const CurvePoint& a, const CurvePoint& b)
        {
            CurvePoint inside = isGap(a) ? b : a;
            CurvePoint outside = isGap(a) ? a : b;
            const std::size_t start = result_.size();
            for (int i = 0; i < EdgeHalvings; ++i)
            {
                const CurvePoint middle = between(f_, inside, outside);
                if (isGap(middle))
                {
                    outside = middle;
                    continue;
                }
                inside = middle;
                result_.push_back(middle);
            }
            if (isGap(a))
                std::reverse(result_.begin() + start, result_.end());
        }

        const Function& f_;
        Range heights_;
        double detail_;
        std::vector<CurvePoint> result_;
    };

    // Shortens the line between two points to what is inside the limits. Returns false if
    // that is nothing.
    bool clip(CurvePoint& a, CurvePoint& b, const Range& across, const Range& heights)
    {
        const CurvePoint start = a;
        const double run = b.x - a.x;
        const double rise = b.y - a.y;
        double first = 0.0;
        double last = 1.0;
        const auto cut = [&](double speed, double room)  // keeps the part where speed * t <= room
        {
            if (speed == 0.0)
                return room >= 0.0;
            if (speed > 0.0)
                last = std::min(last, room / speed);
            else
                first = std::max(first, room / speed);
            return first <= last;
        };
        if (!cut(-run, a.x - across.from) || !cut(run, across.to - a.x) || !cut(-rise, a.y - heights.from) || !cut(rise, heights.to - a.y))
            return false;
        if (first > 0.0)
            a = { start.x + first * run, start.y + first * rise };
        if (last < 1.0)
            b = { start.x + last * run, start.y + last * rise };
        return true;
    }
}

bool isDrawable(const Range& range)
{
    const double size = range.size();
    return std::isfinite(size) && size >= 1e-10 * std::max(std::fabs(range.from), std::fabs(range.to)) && size >= 1e-280 && size <= 2.0 * Largest;
}

double nearestPointOfGraph(const Range& across, double x)
{
    const RoundStep step(across.size() / MostSteps);
    const double first = std::ceil(across.from / step.size());
    const double last = std::floor(across.to / step.size());
    const double nearest = step.times(std::max(std::min(std::round(x / step.size()), last), first));
    return std::clamp(nearest, across.from, across.to);  // it can be just outside after rounding
}

std::vector<CurvePoint> sampleCurve(const Function& f, const Range& across)
{
    const RoundStep step(across.size() / MostSteps);
    const double margin = step.size() / 1000.0;
    std::vector<CurvePoint> points{ sample(f, across.from) };
    for (double count = std::floor(across.from / step.size()); step.times(count) < across.to - margin; ++count)
    {
        if (step.times(count) > across.from + margin)
            points.push_back(sample(f, step.times(count)));
    }
    points.push_back(sample(f, across.to));
    return points;
}

std::optional<Range> heightsOf(const Function& f, const std::vector<CurvePoint>& points)
{
    std::vector<double> values;
    for (const CurvePoint& point : points)
    {
        if (!isGap(point))
            values.push_back(point.y);
    }
    if (values.empty())
        return std::nullopt;

    // Nearly all of the curve is between these two.
    std::ranges::sort(values);
    const std::size_t few = values.size() / 20;
    const Range most{ values[few], values[values.size() - 1 - few] };

    const auto limit = [&](double sign)
    {
        std::size_t top = 0;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            if (!isGap(points[i]) && (isGap(points[top]) || sign * points[i].y > sign * points[top].y))
                top = i;
        }
        const double found = sign * points[top].y;
        const double usual = sign * (sign > 0.0 ? most.to : most.from);
        const double peak = climb(f, points, top, sign);
        const bool isEndless = peak - usual > 3.0 * most.size() && peak - usual > 2.0 * (found - usual);
        return std::clamp(sign * (isEndless ? usual + most.size() : peak), -Largest, Largest);
    };
    Range heights{ limit(-1.0), limit(1.0) };

    // A straight line across, apart from rounding errors, goes in the middle.
    const double size = std::max(std::fabs(heights.from), std::fabs(heights.to));
    const bool isFlat = heights.size() <= 1e-9 * size || size < 1e-280;
    const double margin = !isFlat ? heights.size() * 0.04 : size < 1e-280 ? 1.0 : size / 2.0;
    return Range{ heights.from - margin, heights.to + margin };
}

void refineCurve(const Function& f, const Range& heights, std::vector<CurvePoint>& points)
{
    points = Refinement(f, heights).run(points);
}

std::vector<std::vector<CurvePoint>> visibleParts(const Curve& curve, const Range& across, const Range& heights)
{
    std::vector<std::vector<CurvePoint>> parts;
    bool goesOn = false;
    const auto isInside = [&](const CurvePoint& point)
    {
        return point.x >= across.from && point.x <= across.to && point.y >= heights.from && point.y <= heights.to;
    };
    const std::vector<CurvePoint>& points = curve.points;
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const bool startsGap = i + 1 == points.size() || isGap(points[i + 1]);
        if (isGap(points[i]) || startsGap)
        {
            // A point with a gap on both sides is a part of its own.
            if (!isGap(points[i]) && !goesOn && isInside(points[i]))
                parts.push_back({ points[i] });
            goesOn = false;
            continue;
        }
        // Within these limits, the difference between two heights is a number too.
        const auto withinReach = [](CurvePoint point)
        {
            point.y = std::clamp(point.y, -10.0 * Largest, 10.0 * Largest);
            return point;
        };
        CurvePoint a = withinReach(points[i]);
        CurvePoint b = withinReach(points[i + 1]);
        if (!clip(a, b, across, heights))
        {
            goesOn = false;
            continue;
        }
        if (!goesOn)
            parts.push_back({ a });
        parts.back().push_back(b);
        goesOn = b.x == points[i + 1].x && b.y == points[i + 1].y;
    }
    return parts;
}

std::vector<double> ticks(const Range& range, int most)
{
    const double smallest = range.size() / std::max(most, 1);
    std::vector<double> values;
    const auto mark = [&](const auto& valueAt, double step)
    {
        const double margin = 1e-9;
        for (double count = std::ceil(range.from / step - margin); count <= range.to / step + margin; ++count)
            values.push_back(valueAt(count) + 0.0);
    };

    // From 0 to 360, say, these are most likely angles in degrees. More than two turns are not.
    constexpr double Angles[] = { 15.0, 30.0, 45.0, 90.0, 180.0, 360.0 };
    const auto angle = std::ranges::find_if(Angles, [&](double size) { return size >= smallest; });
    if (std::fmod(range.from, 90.0) == 0.0 && std::fmod(range.to, 90.0) == 0.0 && range.size() <= 720.0 && angle != std::end(Angles))
    {
        mark([&](double count) { return count * *angle; }, *angle);
        return values;
    }
    const RoundStep step(smallest);
    mark([&](double count) { return step.times(count); }, step.size());
    return values;
}

std::string tickLabel(double value)
{
    return std::format("{:.12g}", value);
}
