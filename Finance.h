#pragma once

#include <chrono>
#include <span>
#include <string>
#include <utility>

// The financial functions of the HP-12C. Interest rates are percentages. Money received
// is positive and money paid out is negative. All of these throw CalcError if there is
// no answer.

// Compound interest, for a loan or for savings.
struct Loan
{
    double n = 0.0;    // periods; a fraction is an odd period before the first whole one
    double i = 0.0;    // interest for each period
    double pv = 0.0;   // present value
    double pmt = 0.0;  // payment in each whole period
    double fv = 0.0;   // future value
    bool payAtStart = false;         // of each period, instead of at the end
    bool compoundOddPeriod = false;  // instead of simple interest

    bool operator==(const Loan&) const = default;
};

struct Answer
{
    double value = 0.0;
    std::string note;  // anything worth knowing about it, or empty
};

// Each works out one of the values from the others.
Answer solvePeriods(const Loan& loan);  // rounded to whole periods, as on the HP-12C
Answer solveInterest(const Loan& loan);
Answer solvePresentValue(const Loan& loan);
Answer solvePayment(const Loan& loan);
Answer solveFutureValue(const Loan& loan);

// An amount that comes one or more periods in a row.
struct CashFlow
{
    double amount = 0.0;
    double times = 1.0;

    bool operator==(const CashFlow&) const = default;
};

// The first cash flow is now, and the others follow one period apart.
double netPresentValue(std::span<const CashFlow> flows, double interest);
Answer internalRateOfReturn(std::span<const CashFlow> flows);

// Dates are typed as numbers: 7.042004 is 7 April 2004 if dayFirst, or else July 4.
using Date = std::chrono::sys_days;
Date readDate(double number, bool dayFirst);
double dateAsNumber(Date date, bool dayFirst);
std::string dateAsText(Date date);  // such as 7 Apr 2004
std::string dayOfWeek(Date date);
Date addDays(Date date, double days);
double daysBetween(Date from, Date to);
double daysBetween30(Date from, Date to);  // as if every month had 30 days

// Bonds that pay half of the coupon every 6 months, and 100 at the end.
struct BondPrice
{
    double price = 0.0;
    double accrued = 0.0;  // interest since the last coupon, which the buyer pays as well
};
BondPrice bondPrice(Date bought, Date matures, double coupon, double yield);
double bondYield(Date bought, Date matures, double coupon, double price);

// Depreciation in one year. The loan holds the cost in pv, what is left at the end in
// fv, the life in years in n and, for declining balance, the factor in i.
struct Depreciation
{
    double amount = 0.0;
    double remaining = 0.0;  // still to come after that year
};
Depreciation straightLine(const Loan& asset, double year);
Depreciation sumOfYears(const Loan& asset, double year);
Depreciation decliningBalance(const Loan& asset, double year);
