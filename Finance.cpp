#include "Finance.h"
#include "Calculator.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <string>
#include <vector>

namespace
{
    // Growth is ln(1 + interest / 100), which keeps small interest rates exact.
    double growthOf(double interest)
    {
        if (interest <= -100.0)
            throw CalcError("i% has to be more than -100");
        return std::log1p(interest / 100.0);
    }

    // 1 + q + q^2 and so on for that many terms, where q is e to the power x.
    double sumOfPowers(double x, double terms)
    {
        return x == 0.0 ? terms : std::expm1(terms * x) / std::expm1(x);
    }

    // What 1 grows to in the odd period before the first whole one.
    double oddPeriodFactor(const Loan& loan, double growth)
    {
        const double part = loan.n - std::trunc(loan.n);
        return loan.compoundOddPeriod ? std::exp(part * growth) : 1.0 + part * std::expm1(growth);
    }

    // What payments of 1 are worth when the first whole period starts.
    double valueOfPayments(const Loan& loan, double growth)
    {
        return (loan.payAtStart ? 1.0 : std::exp(-growth)) * sumOfPowers(-growth, std::trunc(loan.n));
    }

    // Interest rates that had to be searched for, or that come from the difference of two
    // nearly equal numbers, are only good to about 13 digits.
    double roundInterest(double interest)
    {
        return std::fabs(interest) < 1e-12 ? 0.0 : std::stod(std::format("{:.12e}", interest));
    }

    double findCrossing(const std::function<double(double)>& f, double from, double to)
    {
        const bool negative = f(from) < 0.0;
        for (;;)
        {
            const double middle = (from + to) / 2.0;
            if (middle == from || middle == to)
                return middle;
            ((f(middle) < 0.0) == negative ? from : to) = middle;
        }
    }

    // Finds the interest rates where the value of some cash flows is 0. f takes the growth
    // and gives that value at any time it likes, as only the sign matters. If several
    // rates fit, the answer is the lowest that is not negative, or else the nearest to 0.
    Answer findInterest(const std::function<double(double)>& f)
    {
        constexpr double Limit = 25.0;  // far beyond any real interest rate

        std::vector<double> found;
        const double start = f(0.0);
        if (start == 0.0)
            found.push_back(0.0);
        for (const double direction : { 1.0, -1.0 })
        {
            double from = 0.0;
            double valueFrom = start;
            for (double step = 1e-4; std::fabs(from) < Limit; step *= 1.03)
            {
                const double to = from + direction * step;
                const double valueTo = f(to);
                if (valueTo == 0.0)
                    found.push_back(to);
                else if (valueFrom != 0.0 && (valueFrom < 0.0) != (valueTo < 0.0))
                    found.push_back(findCrossing(f, from, to));
                from = to;
                valueFrom = valueTo;
            }
        }
        if (found.empty())
            throw CalcError("no interest rate fits these values");

        // Those from 0 up come first, then the negative ones, each nearest to 0 first.
        for (double& growth : found)
            growth = roundInterest(std::expm1(growth) * 100.0);
        Answer answer{ found.front(), {} };
        for (std::size_t other = 1; other < found.size(); ++other)
            answer.note += std::format("{}{:.6g}", other == 1 ? "also " : ", ", found[other]);
        return answer;
    }

    struct CouponPeriod
    {
        double coupons = 0.0;  // still to come
        double length = 0.0;   // of the period that is running, in days
        double elapsed = 0.0;
    };

    CouponPeriod couponPeriod(Date bought, Date matures)
    {
        if (matures <= bought)
            throw CalcError("the bond has to mature after the date it is bought");

        // Coupons are paid every 6 months, counting back from the end. If a month is too
        // short to have that day, it is the last day of the month.
        const std::chrono::year_month_day last(matures);
        const auto couponDate = [&](int number)
        {
            const std::chrono::year_month_day date = last - std::chrono::months(6 * number);
            return Date(date.ok() ? date : date.year() / date.month() / std::chrono::last);
        };
        int coupons = 1;
        while (couponDate(coupons) > bought)
            ++coupons;
        const Date previous = couponDate(coupons);
        return { static_cast<double>(coupons), daysBetween(previous, couponDate(coupons - 1)), daysBetween(previous, bought) };
    }

    void checkCoupon(double coupon)
    {
        if (coupon < 0.0)
            throw CalcError("pmt, the coupon, cannot be negative");
    }

    // The price with the accrued interest.
    double fullPrice(const CouponPeriod& period, double coupon, double growth)
    {
        const double untilNext = 1.0 - period.elapsed / period.length;
        if (period.coupons == 1.0)  // simple interest
            return (100.0 + coupon / 2.0) / (1.0 + untilNext * std::expm1(growth));
        return 100.0 * std::exp(-growth * (period.coupons - 1.0 + untilNext))
            + coupon / 2.0 * std::exp(-growth * untilNext) * sumOfPowers(-growth, period.coupons);
    }

    void checkDepreciation(const Loan& asset, double year)
    {
        if (asset.n <= 0.0)
            throw CalcError("needs n, the life in years");
        if (asset.fv > asset.pv)
            throw CalcError("fv, the value at the end, is more than pv, the cost");
        const double last = std::ceil(asset.n);
        if (year < 1.0 || year > last || year != std::floor(year))
            throw CalcError(std::format("the year has to be a whole number from 1 to {}", last));
    }

    constexpr Date FirstDate = std::chrono::year(1582) / 10 / 15;  // of the modern calendar
    constexpr Date LastDate = std::chrono::year(9999) / 12 / 31;
}

Answer solvePeriods(const Loan& loan)
{
    const double growth = growthOf(loan.i);
    const double rate = loan.i / 100.0;
    const double payment = loan.payAtStart ? loan.pmt * (1.0 + rate) : loan.pmt;
    const double exact = rate == 0.0
        ? -(loan.pv + loan.fv) / loan.pmt
        : std::log1p(-rate * (loan.pv + loan.fv) / (payment + loan.pv * rate)) / growth;

    if (!std::isfinite(exact) || exact < 0.0)
    {
        const bool paysOff = loan.fv == 0.0 && loan.pv * loan.pmt < 0.0;
        throw CalcError(paysOff ? "the payments do not cover the interest"
                                : "no number of periods fits these values (money paid out is negative)");
    }

    // The last payment is smaller than the others, but it is still a payment.
    const double nearest = std::round(exact);
    if (std::fabs(exact - nearest) <= 1e-9 * std::max(exact, 1.0))
        return { nearest, {} };
    const bool down = exact - std::floor(exact) < 0.005;
    return { down ? std::floor(exact) : std::ceil(exact), std::format("rounded {} from {:.3f}", down ? "down" : "up", exact) };
}

Answer solveInterest(const Loan& loan)
{
    if (loan.n <= 0.0)
        throw CalcError("needs n, the number of periods");
    const double whole = std::trunc(loan.n);
    const double payment = whole == 0.0 ? 0.0 : loan.pmt;
    const auto [least, most] = std::minmax({ loan.pv, payment, loan.fv });
    if (least >= 0.0 || most <= 0.0)
        throw CalcError("pv, pmt and fv cannot all have the same sign (money paid out is negative)");

    // The value at the start for positive growth and at the end for negative growth, so
    // that it never gets too large.
    return findInterest([&](double growth)
    {
        if (growth >= 0.0)
            return loan.pv * oddPeriodFactor(loan, growth) + payment * valueOfPayments(loan, growth) + loan.fv * std::exp(-growth * whole);
        return loan.pv * oddPeriodFactor(loan, growth) * std::exp(growth * whole)
            + payment * (loan.payAtStart ? std::exp(growth) : 1.0) * sumOfPowers(growth, whole) + loan.fv;
    });
}

Answer solvePresentValue(const Loan& loan)
{
    const double growth = growthOf(loan.i);
    const double later = loan.pmt * valueOfPayments(loan, growth) + loan.fv * std::exp(-growth * std::trunc(loan.n));
    return { -later / oddPeriodFactor(loan, growth), {} };
}

Answer solvePayment(const Loan& loan)
{
    const double growth = growthOf(loan.i);
    if (std::trunc(loan.n) == 0.0)
        throw CalcError("needs n, the number of payments");
    const double others = loan.pv * oddPeriodFactor(loan, growth) + loan.fv * std::exp(-growth * std::trunc(loan.n));
    return { -others / valueOfPayments(loan, growth), {} };
}

Answer solveFutureValue(const Loan& loan)
{
    const double growth = growthOf(loan.i);
    const double atStart = loan.pv * oddPeriodFactor(loan, growth) + loan.pmt * valueOfPayments(loan, growth);
    return { -atStart * std::exp(growth * std::trunc(loan.n)), {} };
}

double netPresentValue(std::span<const CashFlow> flows, double interest)
{
    if (flows.empty())
        throw CalcError("there are no cash flows; start with cf0");
    const double growth = growthOf(interest);
    double total = 0.0;
    double time = 0.0;
    for (const CashFlow& flow : flows)
    {
        total += flow.amount * std::exp(-growth * time) * sumOfPowers(-growth, flow.times);
        time += flow.times;
    }
    return total;
}

Answer internalRateOfReturn(std::span<const CashFlow> flows)
{
    // Zeros at either end make no difference to the rate.
    while (!flows.empty() && flows.front().amount == 0.0)
        flows = flows.subspan(1);
    while (!flows.empty() && flows.back().amount == 0.0)
        flows = flows.first(flows.size() - 1);

    const auto isPositive = [](const CashFlow& flow) { return flow.amount > 0.0; };
    const auto isNegative = [](const CashFlow& flow) { return flow.amount < 0.0; };
    if (!std::ranges::any_of(flows, isPositive) || !std::ranges::any_of(flows, isNegative))
        throw CalcError("needs cash flows both in and out (money paid out is negative)");

    // As in solveInterest, the value at the start or at the end. Going through them from
    // that end, the powers are never more than 1.
    return findInterest([&](double growth)
    {
        double total = 0.0;
        double time = 0.0;
        const auto add = [&](const CashFlow& flow)
        {
            total += flow.amount * std::exp(-std::fabs(growth) * time) * sumOfPowers(-std::fabs(growth), flow.times);
            time += flow.times;
        };
        if (growth >= 0.0)
            std::for_each(flows.begin(), flows.end(), add);
        else
            std::for_each(flows.rbegin(), flows.rend(), add);
        return total;
    });
}

Date readDate(double number, bool dayFirst)
{
    const double digits = std::round(number * 1e6);  // ddmmyyyy or mmddyyyy
    if (number > 0.0 && number < 100.0 && std::fabs(number * 1e6 - digits) < 1e-3)
    {
        const int value = static_cast<int>(digits);
        const unsigned first = value / 1'000'000;
        const unsigned second = value / 10'000 % 100;
        const std::chrono::year_month_day date(std::chrono::year(value % 10'000),
            std::chrono::month(dayFirst ? second : first), std::chrono::day(dayFirst ? first : second));
        if (date.ok())
        {
            if (Date(date) < FirstDate)
                throw CalcError("dates start on " + dateAsText(FirstDate));
            return date;
        }
    }
    throw CalcError(std::format("{:.15g} is not a date in the form {} (type {} to change that)", number,
        dayFirst ? "dd.mmyyyy" : "mm.ddyyyy", dayFirst ? "mdy" : "dmy"));
}

double dateAsNumber(Date date, bool dayFirst)
{
    const std::chrono::year_month_day parts(date);
    const int day = static_cast<int>(static_cast<unsigned>(parts.day()));
    const int month = static_cast<int>(static_cast<unsigned>(parts.month()));
    const int first = dayFirst ? day : month;
    const int second = dayFirst ? month : day;
    return (first * 1'000'000 + second * 10'000 + static_cast<int>(parts.year())) / 1e6;
}

std::string dateAsText(Date date)
{
    constexpr const char* Months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const std::chrono::year_month_day parts(date);
    return std::format("{} {} {}", static_cast<unsigned>(parts.day()), Months[static_cast<unsigned>(parts.month()) - 1], static_cast<int>(parts.year()));
}

std::string dayOfWeek(Date date)
{
    constexpr const char* Days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    return Days[std::chrono::weekday(date).c_encoding()];
}

Date addDays(Date date, double days)
{
    if (days != std::floor(days))
        throw CalcError("needs a whole number of days");
    if (days < daysBetween(date, FirstDate) || days > daysBetween(date, LastDate))
        throw CalcError(std::format("dates go from {} to {}", dateAsText(FirstDate), dateAsText(LastDate)));
    return date + std::chrono::days(static_cast<int>(days));
}

double daysBetween(Date from, Date to)
{
    return static_cast<double>((to - from).count());
}

double daysBetween30(Date from, Date to)
{
    const std::chrono::year_month_day first(from);
    const std::chrono::year_month_day second(to);
    const int firstDay = std::min(static_cast<int>(static_cast<unsigned>(first.day())), 30);
    int secondDay = static_cast<int>(static_cast<unsigned>(second.day()));
    if (firstDay == 30)
        secondDay = std::min(secondDay, 30);
    const auto months = (second.year() / second.month() - first.year() / first.month()).count();
    return static_cast<double>(months * 30 + secondDay - firstDay);
}

BondPrice bondPrice(Date bought, Date matures, double coupon, double yield)
{
    checkCoupon(coupon);
    if (yield <= -200.0)
        throw CalcError("i%, the yield, has to be more than -200");
    const CouponPeriod period = couponPeriod(bought, matures);
    const double accrued = coupon / 2.0 * period.elapsed / period.length;
    return { fullPrice(period, coupon, growthOf(yield / 2.0)) - accrued, accrued };
}

double bondYield(Date bought, Date matures, double coupon, double price)
{
    checkCoupon(coupon);
    if (price <= 0.0)
        throw CalcError("needs pv, the price, to be more than 0");
    const CouponPeriod period = couponPeriod(bought, matures);
    const double paid = price + coupon / 2.0 * period.elapsed / period.length;
    if (period.coupons == 1.0)
        return roundInterest(((100.0 + coupon / 2.0) / paid - 1.0) / (1.0 - period.elapsed / period.length) * 200.0);
    return 2.0 * findInterest([&](double growth) { return fullPrice(period, coupon, growth) - paid; }).value;
}

Depreciation straightLine(const Loan& asset, double year)
{
    checkDepreciation(asset, year);
    const double each = (asset.pv - asset.fv) / asset.n;
    // The last year is a short one if the life is not a whole number.
    return { each * std::min(asset.n - (year - 1.0), 1.0), each * std::max(asset.n - year, 0.0) };
}

Depreciation sumOfYears(const Loan& asset, double year)
{
    checkDepreciation(asset, year);
    const auto sum = [](double years)
    {
        const double whole = std::floor(years);
        return years <= 0.0 ? 0.0 : (whole + 1.0) * (whole + 2.0 * (years - whole)) / 2.0;
    };
    const double total = asset.pv - asset.fv;
    return { total * (asset.n - year + 1.0) / sum(asset.n), total * sum(asset.n - year) / sum(asset.n) };
}

Depreciation decliningBalance(const Loan& asset, double year)
{
    checkDepreciation(asset, year);
    if (asset.i <= 0.0)
        throw CalcError("needs i%, the factor, such as 200 for double declining balance");
    const double rate = std::min(asset.i / (100.0 * asset.n), 1.0);
    // It stops when only the value at the end is left.
    const double before = std::max(asset.pv * std::pow(1.0 - rate, year - 1.0), asset.fv) - asset.fv;
    const double amount = std::min((before + asset.fv) * rate, before);
    return { amount, before - amount };
}
