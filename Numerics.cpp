#include "Numerics.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace
{
    constexpr double Epsilon = std::numeric_limits<double>::epsilon();

    double roundToDigits(double value, int digits)
    {
        const std::string text = std::format("{:.{}e}", value, std::max(digits, 1) - 1);
        std::from_chars(text.data(), text.data() + text.size(), value);
        return value;
    }

    struct Point
    {
        double x;
        double y;
    };

    Point sample(const Function& f, double x)
    {
        return { x, std::isfinite(x) ? f(x) : std::numeric_limits<double>::quiet_NaN() };
    }

    // False if f is undefined at either point.
    bool crosses(const Point& a, const Point& b)
    {
        return (a.y < 0.0 && b.y > 0.0) || (a.y > 0.0 && b.y < 0.0);
    }

    // True if f is far closer to 0 at this point than a little to either side. That
    // is not so where f jumps past 0, or only fades towards it.
    bool reachesZero(const Function& f, const Point& point, double width)
    {
        const double step = 1e-4 * std::max(std::fabs(point.x), std::min(width, 1.0));
        const double beside = std::fmax(std::fabs(sample(f, point.x - step).y), std::fabs(sample(f, point.x + step).y));
        return beside >= std::numeric_limits<double>::min() && std::fabs(point.y) <= 1e-3 * beside;
    }

    // Closes in on a change of sign between a and b, by Brent's method.
    std::optional<double> refine(const Function& f, Point a, Point b)
    {
        constexpr int MaxSteps = 2000;
        const double width = std::fabs(b.x - a.x);

        // b is the best point so far, a the one before it, and c is across the root.
        Point c = a;
        double step = b.x - a.x;
        double previousStep = step;
        for (int i = 0; i < MaxSteps && b.y != 0.0; ++i)
        {
            if (!crosses(b, c))
            {
                c = a;
                step = previousStep = b.x - a.x;
            }
            if (std::fabs(c.y) < std::fabs(b.y))
            {
                a = b;
                b = c;
                c = a;
            }

            const double tolerance = Epsilon * std::fabs(b.x) + std::numeric_limits<double>::denorm_min();
            const double toMiddle = (c.x - b.x) / 2.0;
            if (std::fabs(toMiddle) <= tolerance)
                break;

            // Try a curve through the known points, but halve the interval instead
            // if that does not get closer fast enough.
            double p = toMiddle;
            double q = 1.0;
            bool interpolated = false;
            if (std::fabs(previousStep) >= tolerance && std::fabs(a.y) > std::fabs(b.y))
            {
                const double s = b.y / a.y;
                if (a.x == c.x)
                {
                    p = 2.0 * toMiddle * s;
                    q = 1.0 - s;
                }
                else
                {
                    const double r = a.y / c.y;
                    const double t = b.y / c.y;
                    p = s * (2.0 * toMiddle * r * (r - t) - (b.x - a.x) * (t - 1.0));
                    q = (r - 1.0) * (t - 1.0) * (s - 1.0);
                }
                if (p > 0.0)
                    q = -q;
                p = std::fabs(p);
                interpolated = 2.0 * p < std::min(3.0 * toMiddle * q - std::fabs(tolerance * q), std::fabs(previousStep * q));
            }
            previousStep = interpolated ? step : toMiddle;
            step = interpolated ? p / q : toMiddle;

            a = b;
            b = sample(f, b.x + (std::fabs(step) > tolerance ? step : std::copysign(tolerance, toMiddle)));
            if (std::isnan(b.y))
                return std::nullopt;
        }
        if (b.y == 0.0 || reachesZero(f, b, width))
            return b.x;
        return std::nullopt;
    }

    // Prefers a rounder number, such as 1 to 1.00000000074, if f is as close to 0 there.
    double tidy(const Function& f, double root)
    {
        const double size = std::fabs(f(root));
        if (std::fabs(root) < 1e-9 && std::fabs(f(0.0)) <= size)
            return 0.0;
        for (const int digits : { 6, 9, 12 })
        {
            const double rounder = roundToDigits(root, digits);
            if (std::fabs(f(rounder)) <= size)
                return rounder;
        }
        return root;
    }

    std::optional<double> search(const Function& f, const Point& first, const Point& second)
    {
        const double width = std::fabs(second.x - first.x);

        for (const Point& guess : { first, second })
        {
            if (guess.y == 0.0)
                return guess.x;
        }
        if (crosses(first, second))
        {
            if (const auto root = refine(f, first, second))
                return root;
        }

        // Between the guesses, in case f crosses 0 there and comes back.
        constexpr int Parts = 32;
        Point left = first;
        for (int i = 1; i <= Parts; ++i)
        {
            const Point right = i == Parts ? second : sample(f, first.x + (second.x - first.x) * i / Parts);
            if (right.y == 0.0)
                return right.x;
            if (crosses(left, right))
            {
                if (const auto root = refine(f, left, right))
                    return root;
            }
            left = right;
        }

        // Follow the slope. This also finds roots that f touches without crossing.
        if (!std::isnan(first.y) && !std::isnan(second.y))
        {
            Point p = first;
            Point q = second;
            if (std::fabs(p.y) < std::fabs(q.y))
                std::swap(p, q);
            Point best = q;
            for (int i = 0; i < 100; ++i)
            {
                const double run = q.x - p.x;
                const double limit = 10.0 * std::fabs(run);
                double step = q.y == p.y ? run : std::clamp(-q.y * run / (q.y - p.y), -limit, limit);
                Point next = sample(f, q.x + step);
                for (int halvings = 0; std::isnan(next.y) && halvings < 60; ++halvings)
                    next = sample(f, q.x + (step /= 2.0));
                if (std::isnan(next.y) || next.x == q.x)
                    break;
                if (crosses(q, next))
                {
                    if (const auto root = refine(f, q, next))
                        return root;
                }
                if (std::fabs(next.y) < std::fabs(best.y))
                    best = next;
                p = std::exchange(q, next);
            }
            if (reachesZero(f, best, width))
                return best.x;
        }

        // Go further and further out on both sides.
        Point ends[] = { first.x < second.x ? first : second, first.x < second.x ? second : first };
        double step = width;
        for (int i = 0; i < 200; ++i)
        {
            step *= 1.6;
            for (Point& end : ends)
            {
                if (std::isnan(end.y))
                    continue;  // f stops being defined on this side
                const Point next = sample(f, &end == ends ? end.x - step : end.x + step);
                if (crosses(end, next))
                {
                    if (const auto root = refine(f, end, next))
                        return root;
                }
                if (next.y == 0.0 && reachesZero(f, next, width))
                    return next.x;
                end = next;
            }
        }
        return std::nullopt;
    }

    // Part of an integral.
    struct Piece
    {
        double from;
        double to;
        double value;
        double size;   // the integral of |f|
        double error;  // an estimate, usually too large
    };

    // Samples f at 15 points inside the interval (Gauss-Kronrod).
    Piece measure(const Function& f, double from, double to)
    {
        static constexpr double Nodes[] = {
            0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
            0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
            0.586087235467691130294144691693013, 0.405845151377397166906606412076961,
            0.207784955007898467600689403773245, 0.0 };
        static constexpr double Weights[] = {
            0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
            0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
            0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
            0.204432940075298892414161999234649, 0.209482141084727828012999174891714 };
        // For every second node. The two answers differ by about the error.
        static constexpr double CoarseWeights[] = {
            0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
            0.381830050505118944950369775488975, 0.417959183673469387755102040816327 };

        const double middle = from + (to - from) / 2.0;
        const double half = (to - from) / 2.0;
        double samples[15];
        double fine = 0.0;
        double coarse = 0.0;
        double size = 0.0;
        for (int i = 0; i < 15; ++i)
        {
            const int node = i < 8 ? i : 14 - i;
            samples[i] = f(i < 8 ? middle - half * Nodes[node] : middle + half * Nodes[node]);
            fine += Weights[node] * samples[i];
            size += Weights[node] * std::fabs(samples[i]);
            if (node % 2 == 1)
                coarse += CoarseWeights[node / 2] * samples[i];
        }

        double variation = 0.0;
        for (int i = 0; i < 15; ++i)
            variation += Weights[i < 8 ? i : 14 - i] * std::fabs(samples[i] - fine / 2.0);

        double error = std::fabs(fine - coarse);
        if (error != 0.0 && variation != 0.0)
            error = variation * std::min(1.0, std::pow(200.0 * error / variation, 1.5));
        return { from, to, fine * half, size * std::fabs(half), error * std::fabs(half) };
    }
}

RootSearch findRoot(const Function& f, double first, double second)
{
    std::vector<Point> tried;
    const Function watched = [&](double x)
    {
        const double y = f(x);
        if (std::isfinite(y))
            tried.push_back({ x, y });
        return y;
    };
    if (first == second)
        second = first == 0.0 ? 0.01 : first * 1.01;
    const auto root = search(watched, sample(watched, first), sample(watched, second));

    RootSearch result;
    if (root)
    {
        result.found = true;
        result.x = tidy(watched, *root);
        result.value = f(result.x);
    }
    else if (const auto best = std::ranges::min_element(tried, {}, [](const Point& point) { return std::fabs(point.y); }); best != tried.end())
    {
        result.x = best->x;
        result.value = best->y;
    }

    // The nearest of the others, which shows how close the search has come.
    result.previous = result.x;
    for (const Point& point : tried)
    {
        const double distance = std::fabs(point.x - result.x);
        if (distance != 0.0 && (result.previous == result.x || distance < std::fabs(result.previous - result.x)))
            result.previous = point.x;
    }
    return result;
}

std::optional<Integral> integrate(const Function& f, double from, double to)
{
    constexpr int FirstPieces = 8;
    constexpr std::size_t MaxPieces = 4000;
    if (from == to)
        return Integral{};

    std::vector<Piece> pieces;
    for (int i = 0; i < FirstPieces; ++i)
    {
        const double width = (to - from) / FirstPieces;
        pieces.push_back(measure(f, from + width * i, i + 1 == FirstPieces ? to : from + width * (i + 1)));
    }

    double total = 0.0;
    double size = 0.0;
    double error = 0.0;
    while (true)
    {
        total = size = error = 0.0;
        Piece* worst = nullptr;
        for (Piece& piece : pieces)
        {
            total += piece.value;
            size += piece.size;
            error += piece.error;
            // Too narrow to split again: the points inside would run into the ends.
            const double furthest = std::max(std::fabs(piece.from), std::fabs(piece.to));
            const bool tooNarrow = std::fabs(piece.to - piece.from) < std::max(1000.0 * Epsilon * furthest, 1e-280);
            if (!tooNarrow && (!worst || piece.error > worst->error))
                worst = &piece;
        }
        if (!std::isfinite(total) || error <= 1e-15 * size || !worst || pieces.size() >= MaxPieces)
            break;

        // Split the piece that is least certain.
        const double middle = worst->from + (worst->to - worst->from) / 2.0;
        const Piece right = measure(f, middle, worst->to);
        *worst = measure(f, worst->from, middle);
        pieces.push_back(right);
    }

    if (!std::isfinite(total) || !(error <= 1e-6 * size))
        return std::nullopt;
    const double uncertainty = roundToDigits(std::max(error, 1e-15 * size), 2);
    if (std::fabs(total) <= std::max(error, 1e-15 * size))
        return Integral{ 0.0, uncertainty };  // no more than rounding error
    if (error > 1e-14 * std::fabs(total))
        total = roundToDigits(total, static_cast<int>(std::ceil(std::log10(std::fabs(total))) - std::ceil(std::log10(error))));
    return Integral{ total, uncertainty };
}
