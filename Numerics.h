#pragma once

#include <functional>
#include <limits>
#include <optional>

using Function = std::function<double(double)>;

struct RootSearch
{
    bool found = false;
    double x = std::numeric_limits<double>::quiet_NaN();  // the root, or else where f came closest to 0
    double previous = std::numeric_limits<double>::quiet_NaN();  // the nearest other x that was tried
    double value = std::numeric_limits<double>::quiet_NaN();  // f(x)
};

// Looks for an x where f(x) is 0, starting from two guesses. The root need not lie
// between them. f returns NaN where it is not defined. There is no root where f only
// jumps past 0, as 1/x does.
RootSearch findRoot(const Function& f, double first, double second);

struct Integral
{
    double value = 0.0;        // rounded to the digits that can be trusted
    double uncertainty = 0.0;  // an estimate, usually too large
};

// The integral of f. The ends themselves are never sampled, so f need not be
// defined there. Returns nothing if fewer than about six digits can be trusted.
std::optional<Integral> integrate(const Function& f, double from, double to);
