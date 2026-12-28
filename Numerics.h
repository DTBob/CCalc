#pragma once

#include <functional>
#include <optional>

using Function = std::function<double(double)>;

// Looks for an x where f(x) is 0, starting from two guesses. The root need not lie
// between them. f returns NaN where it is not defined. Returns nothing if there is
// no root to be found, including where f only jumps past 0, as 1/x does.
std::optional<double> findRoot(const Function& f, double first, double second);

// The integral of f. The ends themselves are never sampled, so f need not be
// defined there. The result is rounded to the digits that can be trusted. Returns
// nothing if that is fewer than about six.
std::optional<double> integrate(const Function& f, double from, double to);
