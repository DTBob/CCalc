#include "Command.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <system_error>
#include <utility>
#include <variant>

namespace
{
    using Number = Calculator::Number;

    constexpr double DegreesPerRadian = 180.0 / std::numbers::pi;
    constexpr double NotANumber = std::numeric_limits<double>::quiet_NaN();

    // What programs are allowed, so that a mistake in one cannot hang the calculator.
#ifdef _DEBUG
    constexpr std::chrono::seconds MaxTime{ 20 };  // for one line; Debug builds are far slower
#else
    constexpr std::chrono::seconds MaxTime{ 5 };
#endif
    constexpr std::size_t MaxStack = 100'000;

    bool isDigit(char c) { return c >= '0' && c <= '9'; }
    bool isLetter(char c) { return c >= 'a' && c <= 'z'; }
    bool isSpace(char c) { return c == ' ' || c == '\t'; }
    bool isMatrixLetter(char c) { return c >= 'a' && c <= 'e'; }

    // Reads the number at the start of a text. One that is too close to 0 for a double is 0.
    std::from_chars_result readNumber(std::string_view text, double& value)
    {
        std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc::result_out_of_range)
            return result;
        const double nearest = std::strtod(std::string(text.data(), result.ptr).c_str(), nullptr);
        if (std::abs(nearest) < 1.0)
        {
            value = nearest + 0.0;  // not -0
            result.ec = {};
        }
        return result;
    }

    // What test 0 to test 9 are short for, as on the HP-15C.
    constexpr std::string_view NumberedTests[] = { "x!=0?", "x>0?", "x<0?", "x>=0?", "x<=0?", "x=y?", "x!=y?", "x>y?", "x<y?", "x>=y?" };

    // The values that n, i%, pv, pmt and fv store or work out.
    struct FinancialValue
    {
        std::string_view name;
        std::string_view longName;  // for sto and rcl, where n is an ordinary register
        double Loan::* value;
        Answer (*solve)(const Loan&);
    };
    constexpr FinancialValue FinancialValues[] = {
        { "n", "nper", &Loan::n, solvePeriods },
        { "i%", "rate", &Loan::i, solveInterest },
        { "pv", "pv", &Loan::pv, solvePresentValue },
        { "pmt", "pmt", &Loan::pmt, solvePayment },
        { "fv", "fv", &Loan::fv, solveFutureValue },
    };

    // To 15 significant digits, which is as many as a double can be relied on for.
    std::string formatNumber(double value)
    {
        return std::format("{:.15g}", value);
    }

    // A number in decimal, to 15 digits: d.dddd times 10 to the exponent. Rounding is
    // done on these digits because it then comes out as people expect. A double cannot
    // hold 1.005 exactly, but to 2 places it should still be 1.01.
    struct Decimal
    {
        bool negative = false;
        std::string digits;
        int exponent = 0;

        explicit Decimal(double value) : negative(value < 0.0)
        {
            const std::string text = std::format("{:.14e}", std::fabs(value));
            const std::size_t e = text.find('e');
            digits = text.substr(0, 1) + text.substr(2, e - 2);
            const char* const sign = text.data() + e + 1;
            std::from_chars(*sign == '+' ? sign + 1 : sign, text.data() + text.size(), exponent);
        }

        // Keeps the first count digits. Halves round away from zero.
        void round(int count)
        {
            if (count >= static_cast<int>(digits.size()))
                return;
            const bool up = count >= 0 && digits[count] >= '5';
            digits.resize(std::max(count, 0));
            if (!up)
                return;
            const std::size_t last = digits.find_last_not_of('9');
            std::fill(digits.begin() + (last == std::string::npos ? 0 : last + 1), digits.end(), '0');
            if (last != std::string::npos)
            {
                ++digits[last];
                return;
            }
            digits.insert(0, 1, '1');
            ++exponent;
        }

        bool isZero() const { return digits.find_first_not_of('0') == std::string::npos; }

        double value() const
        {
            if (isZero())
                return 0.0;
            const std::string text = std::format("{}.{}e{}", digits.substr(0, 1), digits.substr(1), exponent);
            double result = std::numeric_limits<double>::infinity();  // if rounding up goes too far
            std::from_chars(text.data(), text.data() + text.size(), result);
            return negative ? -result : result;
        }
    };

    // The first digits with a point after some of them, then an exponent.
    std::string formatExponent(const Decimal& number, std::size_t count, std::size_t beforePoint)
    {
        std::string text = number.digits.substr(0, count);
        text.resize(std::max(count, beforePoint), '0');
        if (text.size() > beforePoint)
            text.insert(beforePoint, 1, '.');
        return std::format("{}{}e{:+03}", number.negative ? "-" : "", text, number.exponent - static_cast<int>(beforePoint) + 1);
    }

    std::string formatScientific(double value, int places)
    {
        Decimal number(value);
        number.round(places + 1);
        return formatExponent(number, places + 1, 1);
    }

    // The exponent is a multiple of 3, as in 12.35e+03.
    std::string formatEngineering(double value, int places)
    {
        Decimal number(value);
        number.round(places + 1);
        return formatExponent(number, places + 1, (number.exponent % 3 + 3) % 3 + 1);
    }

    // Changes to an exponent if the number is too large to show in full, or so small
    // that only zeros would be left. Digits beyond the 15th are never shown.
    std::string formatFixed(double value, int places)
    {
        Decimal number(value);
        if (number.exponent > 14)
            return formatScientific(value, places);
        places = std::min(places, 14 - std::max(number.exponent, 0));
        number.round(number.exponent + 1 + places);
        if (value != 0.0 && number.isZero())
            return formatScientific(value, places);

        std::string text = number.exponent < 0 ? std::string(-number.exponent, '0') + number.digits : number.digits;
        const std::size_t whole = std::max(number.exponent, 0) + 1;
        text.resize(whole + places, '0');
        if (places > 0)
            text.insert(whole, 1, '.');
        return (number.negative ? "-" : "") + text;
    }

    double divide(double y, double x)
    {
        if (x == 0.0)
            throw CalcError("division by zero");
        return y / x;
    }

    Number divide(Number y, Number x)
    {
        if (x == 0.0)
            throw CalcError("division by zero");
        return x.imag() == 0.0 ? y / x.real() : y / x;
    }

    // The result takes the sign of x, so -7 3 mod is 2.
    double modulo(double y, double x)
    {
        if (x == 0.0)
            throw CalcError("division by zero");
        const double remainder = std::fmod(y, x);
        return remainder != 0.0 && (remainder < 0.0) != (x < 0.0) ? remainder + x : remainder;
    }

    // The x-th root of y. Odd roots of negative numbers are real; pow() would give NaN.
    double root(double y, double x)
    {
        const double exponent = divide(1.0, x);
        if (y < 0.0 && std::fabs(std::fmod(x, 2.0)) == 1.0)
            return -std::pow(-y, exponent);
        return std::pow(y, exponent);
    }

    double factorial(double x)
    {
        if (x != std::floor(x))
            return std::tgamma(x + 1.0);
        if (x < 0.0)
            return NotANumber;
        if (x > 170.0)
            return std::numeric_limits<double>::infinity();

        double result = 1.0;
        for (double i = 2.0; i <= x; ++i)
            result *= i;
        return result;
    }

    // Negative, 0 or positive as x is less than, equal to or greater than y. Values that
    // are the same to 15 digits count as equal, so that 0.1 0.2 + is equal to 0.3.
    int compare(double x, double y)
    {
        if (x == y || (std::fabs(x - y) < 1e-13 * std::fabs(x) && formatNumber(x) == formatNumber(y)))
            return 0;
        return x < y ? -1 : 1;
    }

    bool isSame(Number x, Number y)
    {
        return compare(x.real(), y.real()) == 0 && compare(x.imag(), y.imag()) == 0;
    }

    void requireCounts(double y, double x)
    {
        if (x < 0.0 || y < 0.0 || x != std::floor(x) || y != std::floor(y))
            throw CalcError("needs whole numbers that are not negative");
    }

    // p/r, scientific and financial change what the rest of a line means.
    struct Mode
    {
        Calculator::Model model;
        bool isProgramMode;

        void follow(const Calculator::Token& token)
        {
            const std::string_view name = token.command ? token.command->name : std::string_view();
            if (name == "p/r")
                isProgramMode = !isProgramMode;
            if (name != "scientific" && name != "financial")
                return;
            const Calculator::Model next = name == "financial" ? Calculator::Model::Financial : Calculator::Model::Scientific;
            isProgramMode = isProgramMode && next == model;
            model = next;
        }
    };

    // The names that the memory file has for the matrices, such as "matrix a".
    std::optional<int> readMatrixName(std::string_view text)
    {
        constexpr std::string_view Start = "matrix ";
        if (!text.starts_with(Start) || text.size() != Start.size() + 1 || !isMatrixLetter(text.back()))
            return std::nullopt;
        return text.back() - 'a';
    }

    // How many ways there are to pick x things out of y and put them in order.
    double permutations(double y, double x)
    {
        requireCounts(y, x);
        if (x > y)
            return 0.0;
        double result = 1.0;
        for (double i = 0.0; i < x && std::isfinite(result); ++i)
            result *= y - i;
        return result;
    }

    // The same when order does not matter.
    double combinations(double y, double x)
    {
        requireCounts(y, x);
        if (x > y)
            return 0.0;
        x = std::min(x, y - x);
        double result = 1.0;
        for (double i = 1.0; i <= x && std::isfinite(result); ++i)
        {
            const double factor = y - x + i;
            // Multiplying first keeps the result a whole number at every step.
            result = result < 1e290 ? result * factor / i : result * (factor / i);
        }
        return result;
    }

    // The fractional part of x (not negative) times scale, without the error left by
    // x not being exact: for 1.35 and 100 it is 35, not 35.000000000000009.
    double scaledFraction(double x, double scale)
    {
        const double raw = (x - std::floor(x)) * scale;
        const double uncertainty = 4.0 * (std::nextafter(x, std::numeric_limits<double>::infinity()) - x) * scale;
        const double places = std::max(std::floor(-std::log10(uncertainty)), 0.0);
        if (places > 22.0)
            return raw;
        const double power = std::pow(10.0, places);
        return std::round(raw * power) / power;
    }

    // 1.5 hours is 1.3, meaning 1 hour 30 minutes. The seconds follow: h.mmss.
    double toHoursMinutesSeconds(double x)
    {
        double hours = std::floor(std::fabs(x));
        double seconds = scaledFraction(std::fabs(x), 3600.0);
        if (seconds >= 3600.0)
        {
            ++hours;
            seconds = 0.0;
        }
        const double minutes = std::floor(seconds / 60.0);
        return std::copysign(hours + (minutes * 100.0 + (seconds - minutes * 60.0)) / 10000.0, x);
    }

    double fromHoursMinutesSeconds(double x)
    {
        const double digits = scaledFraction(std::fabs(x), 10000.0);  // mmss.s
        const double minutes = std::floor(digits / 100.0);
        const double seconds = minutes * 60.0 + (digits - minutes * 100.0);
        return std::copysign(std::floor(std::fabs(x)) + seconds / 3600.0, x);
    }

    // Sine of (angle + quarterTurns * quarter), where quarter is a quarter turn in the
    // units of the angle. Whole quarter turns are taken out before converting to
    // radians, so that 180 sin is exactly 0.
    double sineByQuarters(double angle, double quarter, int quarterTurns)
    {
        int quotient = 0;
        const double rest = std::remquo(std::fmod(angle, 4.0 * quarter), quarter, &quotient) / (2.0 * quarter / std::numbers::pi);
        switch ((quotient + quarterTurns) & 3)
        {
        case 0:  return std::sin(rest);
        case 1:  return std::cos(rest);
        case 2:  return -std::sin(rest);
        default: return -std::cos(rest);
        }
    }

    double squareRoot(double x)
    {
        return std::sqrt(x);
    }

    Number squareRoot(Number x)
    {
        if (x.real() != 0.0)
            return std::sqrt(x);
        // The library can give two parts that differ in the last digit.
        const double part = std::sqrt(std::fabs(x.imag()) / 2.0);
        return { part, std::copysign(part, x.imag()) };
    }

    double power(double y, double x)
    {
        return std::pow(y, x);
    }

    // y to the power x. If there are several answers, this is the principal one, which
    // for the cube root of -8 is 1 + 1.73i and not -2.
    Number power(Number y, Number x)
    {
        if (y == 0.0)
            return x.real() > 0.0 ? 0.0 : NotANumber;

        const double exponent = x.real();
        if (x.imag() != 0.0)
        {
            if (y.imag() != 0.0 || y.real() < 0.0)
                return std::exp(x * std::log(y));
            const double angle = x.imag() * std::log(y.real());
            return std::pow(y.real(), exponent) * Number(std::cos(angle), std::sin(angle));
        }

        // Multiplying is exact for whole numbers, so that i squared is -1.
        if (exponent == std::trunc(exponent) && std::fabs(exponent) <= 1000.0)
        {
            Number result = 1.0;
            Number factor = y;
            for (int left = static_cast<int>(std::fabs(exponent)); left > 0; left /= 2)
            {
                if (left % 2 == 1)
                    result *= factor;
                factor *= factor;
            }
            if (std::isfinite(result.real()) && std::isfinite(result.imag()) && result != 0.0)
                return exponent < 0.0 ? divide(1.0, result) : result;
        }
        if (exponent == 0.5)
            return squareRoot(y);

        const double size = std::pow(std::abs(y), exponent);
        if (y.real() != 0.0 && y.imag() != 0.0)
        {
            const double angle = std::arg(y) * exponent;
            return size * Number(std::cos(angle), std::sin(angle));
        }
        // From an axis, whole quarter turns lead exactly to an axis.
        const double degrees = (y.imag() == 0.0 ? 180.0 : std::copysign(90.0, y.imag())) * exponent;
        return size * Number(sineByQuarters(degrees, 90.0, 1), sineByQuarters(degrees, 90.0, 0));
    }

    Number root(Number y, Number x)
    {
        return power(y, divide(1.0, x));
    }

    double square(double x)
    {
        return x * x;
    }

    // The real part is x^2 - y^2, but that loses digits when the parts are nearly the same.
    Number square(Number x)
    {
        return { (x.real() - x.imag()) * (x.real() + x.imag()), 2.0 * x.real() * x.imag() };
    }

    // realLog is the same log for real numbers, which is more exact on either axis.
    Number logarithm(Number x, double (*realLog)(double), double base)
    {
        const Number natural = std::log(x);
        const bool onAxis = x.real() == 0.0 || x.imag() == 0.0;
        return { onAxis ? realLog(std::fabs(x.real() + x.imag())) : natural.real() / std::log(base), natural.imag() / std::log(base) };
    }

    // The inverse functions have a line in the complex plane where the answer jumps. On
    // it, these give the same answers as the HP-15C, so that the inverse sine of -2 is
    // minus that of 2. The library gives those from above the line, or to its right.
    bool isAboveOne(Number x) { return x.imag() == 0.0 && x.real() > 1.0; }
    bool isBelowMinusI(Number x) { return x.real() == 0.0 && x.imag() < -1.0; }
    Number inverseSine(Number x) { return isAboveOne(x) ? std::conj(std::asin(x)) : std::asin(x); }
    Number inverseCosine(Number x) { return isAboveOne(x) ? std::conj(std::acos(x)) : std::acos(x); }
    Number inverseTangent(Number x) { return isBelowMinusI(x) ? -std::conj(std::atan(x)) : std::atan(x); }
    Number inverseSinh(Number x) { return isBelowMinusI(x) ? -std::conj(std::asinh(x)) : std::asinh(x); }
    Number inverseTanh(Number x) { return isAboveOne(x) ? std::conj(std::atanh(x)) : std::atanh(x); }

}

const Number& Calculator::Value::number() const
{
    if (isMatrix())
        throw CalcError("does not work with a matrix");
    return number_;
}

std::string formatNumber(const Calculator::Value& value)
{
    if (value.isMatrix())
        return matrixName(value.matrix());
    const Number number = value.number();
    if (number.imag() == 0.0)
        return formatNumber(number.real());
    return std::format("{}{}{}i", formatNumber(number.real()), number.imag() < 0.0 ? "" : "+", formatNumber(number.imag()));
}

double requireReal(const Calculator::Value& value)
{
    const Number number = value.number();
    if (number.imag() != 0.0)
        throw CalcError("does not work with complex numbers");
    return number.real();
}

std::string matrixName(int matrix)
{
    return std::string(1, static_cast<char>('A' + matrix));
}

std::string argumentName(const Calculator::Argument& argument)
{
    using Kind = Calculator::Argument::Kind;
    const char letter = static_cast<char>('a' + argument.index);
    switch (argument.kind)
    {
    case Kind::Number:     return argument.index < 10 ? std::to_string(argument.index) : std::format(".{}", argument.index - 10);
    case Kind::Letter:     return std::string(1, letter);
    case Kind::Indirect:   return "(i)";
    case Kind::Financial:  return std::string(FinancialValues[argument.index].longName);
    case Kind::Random:     return "rand";
    case Kind::Sums:       return "sum+";
    case Kind::Matrix:     return std::format("matrix {}", letter);
    case Kind::MatrixSize: return std::format("dim {}", letter);
    case Kind::Element:    return letter == 'i' ? "yx (i)" : std::format("yx {}", letter);
    case Kind::Result:     return "result";
    case Kind::Line:       return std::format("{:02}", argument.index);
    case Kind::Position:   return std::format("-{:03}", argument.index);
    default:               return {};
    }
}

std::span<const Calculator::Command> Calculator::commands()
{
    using ComplexUnary = Command::ComplexUnary;
    using ComplexBinary = Command::ComplexBinary;
    using Trigonometric = Command::Trigonometric;
    using EachPart = Command::EachPart;
    using ComplexEntry = Command::ComplexEntry;
    using Action = Command::Action;
    using Conversion = Command::Conversion;
    using Report = Command::Report;
    using WithArgument = Command::ArgumentAction;
    using Advancing = Command::AdvancingAction;
    using Test = Command::Test;
    using Manual = Command::Manual;
    using enum Command::Takes;
    using enum Command::Next;
    using Origin = const std::string&;
    using Arg = const Argument&;

    static constexpr Command table[] = {
        { "Arithmetic", "+", "", "y + x", ComplexBinary{ [](auto y, auto x) { return y + x; } } },
        { "Arithmetic", "-", "", "y - x", ComplexBinary{ [](auto y, auto x) { return y - x; } } },
        { "Arithmetic", "*", "", "y * x", ComplexBinary{ [](auto y, auto x) { return y * x; } } },
        { "Arithmetic", "/", "", "y / x", ComplexBinary{ [](auto y, auto x) { return divide(y, x); } } },
        { "Arithmetic", "%", "", "x percent of y; y stays", Report{ 2, [](Calculator& c, Origin origin) { const double x = c.popReal(); c.push(requireReal(c.top()) * x / 100.0, origin); } } },
        { "Arithmetic", "delta%", "d%", "% change, y to x; y stays", Report{ 2, [](Calculator& c, Origin origin) { const double x = c.popReal(); const double y = requireReal(c.top()); c.push(divide(x - y, y) * 100.0, origin); } } },
        { "Arithmetic", "total%", "t%", "x as a % of y; y stays", Report{ 2, [](Calculator& c, Origin origin) { const double x = c.popReal(); c.push(divide(x, requireReal(c.top())) * 100.0, origin); } } },
        { "Arithmetic", "mod", "", "remainder of y / x", [](double y, double x) { return modulo(y, x); } },
        { "Arithmetic", "chs", "neg", "change sign", Command::ChangeSign{} },
        { "Arithmetic", "inv", "", "1 / x", ComplexUnary{ [](auto x) { return divide(decltype(x)(1.0), x); } } },
        { "Arithmetic", "abs", "", "absolute value", ComplexUnary{ [](double x) { return std::fabs(x); }, [](Number x) { return Number(std::abs(x)); } } },
        { "Arithmetic", "!", "fact", "factorial", [](double x) { return factorial(x); } },

        { "Powers and logs", "^", "pow", "y to the power x", ComplexBinary{ [](auto y, auto x) { return power(y, x); } } },
        { "Powers and logs", "root", "", "x-th root of y", ComplexBinary{ [](auto y, auto x) { return root(y, x); } } },
        { "Powers and logs", "sq", "", "x squared", ComplexUnary{ [](auto x) { return square(x); } } },
        { "Powers and logs", "sqrt", "", "square root", ComplexUnary{ [](auto x) { return squareRoot(x); } } },
        { "Powers and logs", "cbrt", "", "cube root", ComplexUnary{ [](double x) { return std::cbrt(x); }, [](Number x) { return root(x, 3.0); } } },
        { "Powers and logs", "exp", "", "e to the power x", ComplexUnary{ [](auto x) { return std::exp(x); } } },
        { "Powers and logs", "alog", "", "10 to the power x", ComplexUnary{ [](auto x) { return power(decltype(x)(10.0), x); } } },
        { "Powers and logs", "ln", "", "natural log", ComplexUnary{ [](auto x) { return std::log(x); } } },
        { "Powers and logs", "log", "log10", "log base 10", ComplexUnary{ [](double x) { return std::log10(x); }, [](Number x) { return logarithm(x, std::log10, 10.0); } } },
        { "Powers and logs", "log2", "", "log base 2", ComplexUnary{ [](double x) { return std::log2(x); }, [](Number x) { return logarithm(x, std::log2, 2.0); } } },

        { "Trigonometry", "sin", "", "sine", Trigonometric{ [](const Calculator& c, double x) { return c.sine(x); }, [](auto x) { return std::sin(x); } } },
        { "Trigonometry", "asin", "", "inverse sine", Trigonometric{ [](const Calculator& c, double x) { return c.fromRadians(std::asin(x)); }, { [](double x) { return std::asin(x); }, inverseSine } } },
        { "Trigonometry", "cos", "", "cosine", Trigonometric{ [](const Calculator& c, double x) { return c.cosine(x); }, [](auto x) { return std::cos(x); } } },
        { "Trigonometry", "acos", "", "inverse cosine", Trigonometric{ [](const Calculator& c, double x) { return c.fromRadians(std::acos(x)); }, { [](double x) { return std::acos(x); }, inverseCosine } } },
        { "Trigonometry", "tan", "", "tangent", Trigonometric{ [](const Calculator& c, double x) { return c.tangent(x); }, [](auto x) { return std::tan(x); } } },
        { "Trigonometry", "atan", "", "inverse tangent", Trigonometric{ [](const Calculator& c, double x) { return c.fromRadians(std::atan(x)); }, { [](double x) { return std::atan(x); }, inverseTangent } } },
        { "Trigonometry", "sinh", "", "hyperbolic sine", ComplexUnary{ [](auto x) { return std::sinh(x); } } },
        { "Trigonometry", "asinh", "", "inverse of sinh", ComplexUnary{ [](double x) { return std::asinh(x); }, inverseSinh } },
        { "Trigonometry", "cosh", "", "hyperbolic cosine", ComplexUnary{ [](auto x) { return std::cosh(x); } } },
        { "Trigonometry", "acosh", "", "inverse of cosh", ComplexUnary{ [](auto x) { return std::acosh(x); } } },
        { "Trigonometry", "tanh", "", "hyperbolic tangent", ComplexUnary{ [](auto x) { return std::tanh(x); } } },
        { "Trigonometry", "atanh", "", "inverse of tanh", ComplexUnary{ [](double x) { return std::atanh(x); }, inverseTanh } },

        { "Angles and time", "deg", "", "work in degrees", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Degrees; } }, Unchanged },
        { "Angles and time", "rad", "", "work in radians", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Radians; } }, Unchanged },
        { "Angles and time", "todeg", "", "radians to degrees", [](double x) { return x * DegreesPerRadian; } },
        { "Angles and time", "torad", "", "degrees to radians", [](double x) { return x / DegreesPerRadian; } },
        { "Angles and time", "topolar", "", "y, x to angle, radius", Conversion{ [](const Calculator& c, double y, double x) { return std::pair(c.fromRadians(std::atan2(y, x)), std::hypot(x, y)); }, "angle", "radius", [](const Calculator& c, Number x) { return c.toPolar(x); }, "radius, angle" } },
        { "Angles and time", "torect", "", "angle, radius to y, x", Conversion{ [](const Calculator& c, double y, double x) { return std::pair(x * c.sine(y), x * c.cosine(y)); }, "y", "x", [](const Calculator& c, Number x) { return c.toRectangular(x); }, "x, y" } },
        { "Angles and time", "tohms", "", "hours to h.mmss", [](double x) { return toHoursMinutesSeconds(x); } },
        { "Angles and time", "fromhms", "", "h.mmss to hours", [](double x) { return fromHoursMinutesSeconds(x); } },
        { "Angles and time", "grad", "", "work in gradians", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Gradians; } }, Unchanged },

        { "Rounding", "round", "", "nearest whole number", EachPart{ [](const Calculator&, double x) { return std::round(x); } } },
        { "Rounding", "floor", "", "round down", EachPart{ [](const Calculator&, double x) { return std::floor(x); } } },
        { "Rounding", "int", "", "whole part", EachPart{ [](const Calculator&, double x) { return std::trunc(x); } } },
        { "Rounding", "ceil", "", "round up", EachPart{ [](const Calculator&, double x) { return std::ceil(x); } } },
        { "Rounding", "frac", "", "fractional part", EachPart{ [](const Calculator&, double x) { return x - std::trunc(x); } } },
        { "Rounding", "rnd", "", "round to what is shown", EachPart{ [](const Calculator& c, double x) { return c.roundToDisplay(x); } } },

        { "Constants", "pi", "", "3.14159...", std::numbers::pi },
        { "Constants", "e", "", "2.71828...", std::numbers::e },

        { "Complex numbers", "i", "", "y + xi: 3 4 i is 3 + 4i", ComplexEntry{ 2, [](Number y, Number x) { return Number(y.real(), x.real()); } } },
        { "Complex numbers", "re<>im", "", "exchange the two parts", ComplexEntry{ 1, [](Number, Number x) { return Number(x.imag(), x.real()); } } },
        { "Complex numbers", "re", "", "real part", ComplexUnary{ [](double x) { return x; }, [](Number x) { return Number(x.real()); } } },
        { "Complex numbers", "im", "", "imaginary part", ComplexUnary{ [](double) { return 0.0; }, [](Number x) { return Number(x.imag()); } } },
        { "Complex numbers", "conj", "", "change the sign of im", ComplexUnary{ [](double x) { return x; }, [](Number x) { return std::conj(x); } } },
        { "Complex numbers", "complex", "", "allow complex answers", Action{ 0, [](Calculator& c) { c.state_.complexMode = true; } } },
        { "Complex numbers", "real", "", "real numbers only", Action{ 0, [](Calculator& c) { c.leaveComplexMode(); } } },

        { "Stack", "enter", "", "copy x, to type over it", Action{ 1, [](Calculator& c) { const Entry top = c.state_.stack.back(); c.push(top.value, top.origin); } }, Replaces },
        { "Stack", "clx", "", "make x 0, to type another", Action{ 0, [](Calculator& c) { c.clearX(); } }, ReplacesReal },
        { "Stack", "dup", "", "copy x", Action{ 1, [](Calculator& c) { const Entry top = c.state_.stack.back(); c.push(top.value, top.origin); } } },
        { "Stack", "drop", "", "remove x", Action{ 1, [](Calculator& c) { c.popValue(); } } },
        { "Stack", "swap", "x<>y", "exchange x and y", Action{ 2, [](Calculator& c) { std::iter_swap(c.state_.stack.end() - 1, c.state_.stack.end() - 2); } } },
        { "Stack", "last", "lstx", "x of the last calculation", Action{ 0, [](Calculator& c) { c.push(c.state_.lastX, "last"); } } },
        { "Stack", "roll", "", "move x to the far end", Action{ 1, [](Calculator& c) { std::rotate(c.state_.stack.begin(), c.state_.stack.end() - 1, c.state_.stack.end()); } } },
        { "Stack", "unroll", "", "move the far end to x", Action{ 1, [](Calculator& c) { std::rotate(c.state_.stack.begin(), c.state_.stack.begin() + 1, c.state_.stack.end()); } } },
        { "Stack", "clear", "clr", "empty the stack", Action{ 0, [](Calculator& c) { c.state_.stack.clear(); } } },
        { "Stack", "undo", "", "undo the last line", Manual{ [](Calculator& c)
        {
            c.reportLoan_ = c.state_.loan != c.undo_.loan;
            c.reportCashFlow_ = c.state_.cashFlows != c.undo_.cashFlows;
            c.state_ = c.undo_;
        } }, Set },

        { "Display", "fix", "", "n decimal places", WithArgument{ DigitOrIndex, 0, [](Calculator& c, Arg n, Origin) { c.display_ = { Display::Mode::Fixed, std::clamp(c.digitOf(n), 0, 9) }; } }, Unchanged },
        { "Display", "sci", "", "scientific, n decimal places", WithArgument{ DigitOrIndex, 0, [](Calculator& c, Arg n, Origin) { c.display_ = { Display::Mode::Scientific, std::clamp(c.digitOf(n), 0, 9) }; } }, Unchanged },
        { "Display", "eng", "", "exponent a multiple of 3", WithArgument{ DigitOrIndex, 0, [](Calculator& c, Arg n, Origin) { c.display_ = { Display::Mode::Engineering, std::clamp(c.digitOf(n), 0, 9) }; } }, Unchanged },
        { "Display", "std", "all", "as many digits as needed", Action{ 0, [](Calculator& c) { c.display_ = {}; } }, Unchanged },

        { "Registers", "sto", "", "store x in r", WithArgument{ RegisterOrRandom, 1, [](Calculator& c, Arg r, Origin) { c.storeX(r); } } },
        { "Registers", "rcl", "", "recall r", WithArgument{ RegisterOrMore, 0, [](Calculator& c, Arg r, Origin origin) { c.pushRecalled(r, origin); } } },
        { "Registers", "sto+", "", "add x to r", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin) { c.store(r, c.recall(r).number() + c.top().number()); } } },
        { "Registers", "sto-", "", "subtract x from r", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin) { c.store(r, c.recall(r).number() - c.top().number()); } } },
        { "Registers", "sto*", "", "multiply r by x", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin) { c.store(r, c.recall(r).number() * c.top().number()); } } },
        { "Registers", "sto/", "", "divide r by x", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin) { c.store(r, divide(c.recall(r).number(), c.top().number())); } } },
        { "Registers", "rcl+", "", "add r to x", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin origin) { c.combine(r, [](Number x, Number y) { return x + y; }, origin); } } },
        { "Registers", "rcl-", "", "subtract r from x", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin origin) { c.combine(r, [](Number x, Number y) { return x - y; }, origin); } } },
        { "Registers", "rcl*", "", "multiply x by r", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin origin) { c.combine(r, [](Number x, Number y) { return x * y; }, origin); } } },
        { "Registers", "rcl/", "", "divide x by r", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin origin) { c.combine(r, [](Number x, Number y) { return divide(x, y); }, origin); } } },
        { "Registers", "x<>", "", "exchange x and r", WithArgument{ Register, 1, [](Calculator& c, Arg r, Origin) { c.exchange(r); } } },
        { "Registers", "regclear", "", "set all registers to 0", Action{ 0, [](Calculator& c) { c.clearRegisters(); } }, Unchanged },

        { "Matrices", "dim", "", "size: y rows, x columns", WithArgument{ MatrixOrIndex, 2, [](Calculator& c, Arg m, Origin) { c.setMatrixSize(m); } } },
        { "Matrices", "result", "", "put matrix results in m", WithArgument{ MatrixName, 0, [](Calculator& c, Arg m, Origin) { c.state_.resultMatrix = m.index; } } },
        { "Matrices", "matrix", "", "function n, listed above", Command::MatrixFunction{} },
        { "Matrices", "user", "", "USER mode on or off", Manual{ [](Calculator& c) { c.setUserMode(!c.userMode_); } }, Unchanged },
        { "Matrices", "stou", "", "store x in next element", Advancing{ 1, [](Calculator& c, Arg m, Origin) { return c.storeAndAdvance(m); } } },
        { "Matrices", "rclu", "", "recall next element", Advancing{ 0, [](Calculator& c, Arg m, Origin origin) { return c.recallAndAdvance(m, origin); } } },

        { "Statistics", "sum+", "", "add the pair y, x", Report{ 1, [](Calculator& c, Origin origin) { c.changePoint(true, true, origin); } }, Replaces },
        { "Statistics", "sum-", "", "remove the pair y, x", Report{ 1, [](Calculator& c, Origin origin) { c.changePoint(true, false, origin); } }, Replaces },
        { "Statistics", "sumx+", "", "add x alone", Report{ 1, [](Calculator& c, Origin origin) { c.changePoint(false, true, origin); } }, Replaces },
        { "Statistics", "sumx-", "", "remove x alone", Report{ 1, [](Calculator& c, Origin origin) { c.changePoint(false, false, origin); } }, Replaces },
        { "Statistics", "mean", "", "averages of y and x", Report{ 0, [](Calculator& c, Origin origin) { c.pushMeans(origin); } } },
        { "Statistics", "wmean", "", "mean of y, weighted by x", Report{ 0, [](Calculator& c, Origin origin) { c.pushWeightedMean(origin); } } },
        { "Statistics", "sdev", "", "sample standard deviations", Report{ 0, [](Calculator& c, Origin origin) { c.pushDeviations(origin); } } },
        { "Statistics", "linreg", "lr", "slope, intercept of line", Report{ 0, [](Calculator& c, Origin origin) { c.pushLine(origin); } } },
        { "Statistics", "est", "", "y on that line at x, and r", Report{ 1, [](Calculator& c, Origin origin) { c.pushEstimate(true, origin); } } },
        { "Statistics", "estx", "", "x on that line at y, and r", Report{ 1, [](Calculator& c, Origin origin) { c.pushEstimate(false, origin); } } },
        { "Statistics", "corr", "", "correlation r, -1 to 1", Report{ 0, [](Calculator& c, Origin origin) { c.push(c.correlation(), origin); } } },
        { "Statistics", "sumclear", "", "clear the sums, the stack", Action{ 0, [](Calculator& c) { c.clearSums(); c.state_.stack.clear(); } }, Unchanged },

        { "Probability", "comb", "", "ways to pick x out of y", [](double y, double x) { return combinations(y, x); } },
        { "Probability", "perm", "", "as comb, if order matters", [](double y, double x) { return permutations(y, x); } },
        { "Probability", "rand", "", "random, from 0 up to 1", Action{ 0, [](Calculator& c) { c.pushRandom(); } } },
        { "Probability", "seed", "", "restart rand from x", Action{ 1, [](Calculator& c) { c.setSeed(c.popReal()); } } },

        { "Loans and savings", "n", "nper", "number of payments", Action{ 0, [](Calculator& c) { c.storeOrSolve(0); } } },
        { "Loans and savings", "i%", "rate", "interest % per period", Action{ 0, [](Calculator& c) { c.storeOrSolve(1); } } },
        { "Loans and savings", "pv", "", "present value, or loan", Action{ 0, [](Calculator& c) { c.storeOrSolve(2); } } },
        { "Loans and savings", "pmt", "", "each payment", Action{ 0, [](Calculator& c) { c.storeOrSolve(3); } } },
        { "Loans and savings", "fv", "", "future value", Action{ 0, [](Calculator& c) { c.storeOrSolve(4); } } },
        { "Loans and savings", "finclear", "", "clear n to fv, cash flows", Action{ 0, [](Calculator& c) { c.clearFinancial(); } } },
        { "Loans and savings", "years", "", "store x years as months", Report{ 1, [](Calculator& c, Origin origin) { c.storeConverted(&Loan::n, c.popReal() * 12.0, origin); } } },
        { "Loans and savings", "apr", "", "store x% a year / 12", Report{ 1, [](Calculator& c, Origin origin) { c.storeConverted(&Loan::i, c.popReal() / 12.0, origin); } } },
        { "Loans and savings", "beg", "", "pay as each period starts", Action{ 0, [](Calculator& c) { c.setPayAtStart(true); } } },
        { "Loans and savings", "end", "", "pay as each period ends", Action{ 0, [](Calculator& c) { c.setPayAtStart(false); } } },
        { "Loans and savings", "amort", "", "split up x payments", Report{ 1, [](Calculator& c, const std::string& origin) { c.amortize(origin); } } },
        { "Loans and savings", "dayint", "", "simple interest, n days", Report{ 0, [](Calculator& c, const std::string& origin) { c.pushSimpleInterest(origin); } } },
        { "Loans and savings", "oddsimp", "", "simple for a part period", Action{ 0, [](Calculator& c) { c.setCompoundOddPeriod(false); } } },
        { "Loans and savings", "oddcomp", "", "compound for a part period", Action{ 0, [](Calculator& c) { c.setCompoundOddPeriod(true); } } },

        { "Cash flows", "cf0", "", "start cash flows with x", Action{ 1, [](Calculator& c) { c.addCashFlow(true); } } },
        { "Cash flows", "cfj", "", "add the next cash flow", Action{ 1, [](Calculator& c) { c.addCashFlow(false); } } },
        { "Cash flows", "nj", "", "last flow comes x times", Action{ 1, [](Calculator& c) { c.repeatCashFlow(); } } },
        { "Cash flows", "npv", "", "net present value at i%", Report{ 0, [](Calculator& c, const std::string& origin) { c.pushNetPresentValue(origin); } } },
        { "Cash flows", "irr", "", "i% that makes npv 0", Report{ 0, [](Calculator& c, const std::string& origin) { c.pushInternalRate(origin); } } },

        { "Bonds and depreciation", "price", "", "of a bond, date y to x", Report{ 2, [](Calculator& c, const std::string& origin) { c.pushBondPrice(origin); } } },
        { "Bonds and depreciation", "ytm", "", "yield of a bond, y to x", Report{ 2, [](Calculator& c, const std::string& origin) { c.pushBondYield(origin); } } },
        { "Bonds and depreciation", "sl", "", "straight line, year x", Report{ 1, [](Calculator& c, const std::string& origin) { c.pushDepreciation(straightLine, origin); } } },
        { "Bonds and depreciation", "soyd", "", "sum of the years, year x", Report{ 1, [](Calculator& c, const std::string& origin) { c.pushDepreciation(sumOfYears, origin); } } },
        { "Bonds and depreciation", "db", "", "declining balance, year x", Report{ 1, [](Calculator& c, const std::string& origin) { c.pushDepreciation(decliningBalance, origin); } } },

        { "Dates", "date", "", "x days after the date y", Report{ 2, [](Calculator& c, const std::string& origin) { c.pushDate(origin); } } },
        { "Dates", "days", "", "from the date y to x", Report{ 2, [](Calculator& c, const std::string& origin) { c.pushDays(origin); } } },
        { "Dates", "dmy", "", "type dates as dd.mmyyyy", Action{ 0, [](Calculator& c) { c.dayFirst_ = true; } } },
        { "Dates", "mdy", "", "type dates as mm.ddyyyy", Action{ 0, [](Calculator& c) { c.dayFirst_ = false; } } },

        { "Programs", "lbl", "", "start of program p", Command::ProgramStart{} },
        { "Programs", "rtn", "", "end of the program", Command::ProgramEnd{} },
        { "Programs", "gsb", "run", "run program p", Command::Call{}, Set },
        { "Programs", "r/s", "", "stop a program, or go on", Command::Pause{}, Set },
        { "Programs", "pse", "", "show x for a second", Action{ 0, [](Calculator& c) { c.pause(); } }, Unchanged },
        { "Programs", "solve", "", "where p gives 0, near y, x", Command::Solve{} },
        { "Programs", "area", "", "integral of p, y to x", WithArgument{ Label, 2, [](Calculator& c, Arg p, Origin origin) { c.integrateProgram(p, origin); } } },

        { "Graphs", "plot", "", "graph of p, from y to x", WithArgument{ Label, 2, [](Calculator& c, Arg p, Origin) { c.plot(p, true); } } },
        { "Graphs", "plot+", "", "add p to the graph", WithArgument{ Label, 0, [](Calculator& c, Arg p, Origin) { c.plot(p, false); } } },
        { "Graphs", "yrange", "", "graph only heights y to x", Action{ 2, [](Calculator& c) { c.setGraphHeights(); } } },

        { "Program lines", "p/r", "", "program mode on or off", Manual{ [](Calculator& c) { c.setProgramMode(!c.programMode_); } }, Unchanged },
        { "Program lines", "sst", "", "run or show the next line", Manual{ [](Calculator& c) { c.stepForward(); } }, Set },
        { "Program lines", "bst", "", "back one line", Manual{ [](Calculator& c) { c.moveBack(); } }, Unchanged },
        { "Program lines", "del", "", "delete the line", Manual{ [](Calculator& c) { c.deleteStep(); } }, Unchanged },
        { "Program lines", "prgmclear", "", "delete every line", Manual{ [](Calculator& c) { c.clearPrograms(); } }, Unchanged },
        { "Program lines", "eex", "", "the exponent key", Command::Exponent{} },
        { "Program lines", "scientific", "", "HP-15C programs", Manual{ [](Calculator& c) { c.setModel(Model::Scientific); } }, Unchanged },
        { "Program lines", "financial", "", "HP-12C programs", Manual{ [](Calculator& c) { c.setModel(Model::Financial); } }, Unchanged },

        { "Tests and loops", "x=0?", "", "next line only if x = 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return c.isZero(); } } },
        { "Tests and loops", "x!=0?", "", "if x is not 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return !c.isZero(); } } },
        { "Tests and loops", "x<0?", "", "if x < 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return c.compareWithZero() < 0; } } },
        { "Tests and loops", "x<=0?", "", "if x <= 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return c.compareWithZero() <= 0; } } },
        { "Tests and loops", "x>0?", "", "if x > 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return c.compareWithZero() > 0; } } },
        { "Tests and loops", "x>=0?", "", "if x >= 0", Test{ Nothing, 1, [](Calculator& c, Arg) { return c.compareWithZero() >= 0; } } },
        { "Tests and loops", "x=y?", "", "if x = y", Test{ Nothing, 2, [](Calculator& c, Arg) { return c.isSameAsY(); } } },
        { "Tests and loops", "x!=y?", "", "if x is not y", Test{ Nothing, 2, [](Calculator& c, Arg) { return !c.isSameAsY(); } } },
        { "Tests and loops", "x<y?", "", "if x < y", Test{ Nothing, 2, [](Calculator& c, Arg) { return c.compareWithY() < 0; } } },
        { "Tests and loops", "x<=y?", "", "if x <= y", Test{ Nothing, 2, [](Calculator& c, Arg) { return c.compareWithY() <= 0; } } },
        { "Tests and loops", "x>y?", "", "if x > y", Test{ Nothing, 2, [](Calculator& c, Arg) { return c.compareWithY() > 0; } } },
        { "Tests and loops", "x>=y?", "", "if x >= y", Test{ Nothing, 2, [](Calculator& c, Arg) { return c.compareWithY() >= 0; } } },
        { "Tests and loops", "test", "", "test n of the HP-15C", Command::NumberedTest{} },
        { "Tests and loops", "f?", "", "if flag n is set", Test{ DigitOrIndex, 0, [](Calculator& c, Arg n) { return c.flag(c.flagNumber(n)); } } },
        { "Tests and loops", "sf", "", "set flag n", WithArgument{ DigitOrIndex, 0, [](Calculator& c, Arg n, Origin) { c.setFlag(c.flagNumber(n), true); } } },
        { "Tests and loops", "cf", "", "clear flag n", WithArgument{ DigitOrIndex, 0, [](Calculator& c, Arg n, Origin) { c.setFlag(c.flagNumber(n), false); } } },
        { "Tests and loops", "dse", "", "count r down, skip at end", Test{ Register, 0, [](Calculator& c, Arg r) { return c.count(r, -1); } } },
        { "Tests and loops", "isg", "", "count r up, skip at end", Test{ Register, 0, [](Calculator& c, Arg r) { return c.count(r, 1); } } },
        { "Tests and loops", "gto", "", "go to lbl p", Command::Jump{}, Unchanged },
    };
    return table;
}

Calculator::Calculator()
{
    std::random_device random;
    seed_ = (static_cast<std::uint64_t>(random()) << 32 | random()) % 10'000'000'000;
}

const Calculator::Command* Calculator::find(std::string_view name)
{
    for (const Command& command : commands())
    {
        if (command.name == name || command.alias == name)
            return &command;
    }
    return nullptr;
}

std::vector<Calculator::Token> Calculator::tokenize(std::string_view line) const
{
    std::vector<Token> tokens = split(line, model_, programMode_);
    checkPrograms(tokens);
    return tokens;
}

// Without checking whether the tokens make sense together. Capitals mean the same.
std::vector<Calculator::Token> Calculator::split(std::string_view text, Model model, bool programMode)
{
    using Kind = Token::Kind;

    std::string lowerCase(text);
    std::ranges::transform(lowerCase, lowerCase.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    const std::string_view line = lowerCase;
    std::vector<Token> tokens;
    std::size_t pos = 0;

    const auto at = [&](std::size_t i) { return i < line.size() ? line[i] : '\0'; };
    const auto startsNumber = [&](std::size_t i) { return isDigit(at(i)) || at(i) == '.'; };

    // The length of a name with symbols in it, such as sto+, r/s or x<=y?, or 0. The
    // start of one at the end of the line counts too, so that it can be finished, and
    // so does anything that looks like a test.
    const auto symbolName = [&](std::size_t i)
    {
        const std::string_view rest = line.substr(i);
        std::size_t length = 0;
        for (const Command& command : commands())
        {
            for (const std::string_view name : { command.name, command.alias })
            {
                const bool hasSymbol = !std::ranges::all_of(name, [](char c) { return isLetter(c) || isDigit(c); });
                if (hasSymbol && (rest.starts_with(name) || name.starts_with(rest)))
                    length = std::max(length, std::min(name.size(), rest.size()));
            }
        }
        if (length == 0 && rest.starts_with('x') && rest.find_first_of("<>=!") == 1)
            length = std::min(rest.find_first_of(" \t"), rest.size());
        return length;
    };

    Mode mode{ model, programMode };
    while (pos < line.size())
    {
        if (isSpace(line[pos]))
        {
            ++pos;
            continue;
        }

        Token token;
        token.begin = pos;

        // A minus sign belongs to the number after it only at the start of a word:
        // "-5" and "3 -5" are negative numbers, but "3-" and "3-5" subtract.
        const bool startsWord = pos == 0 || isSpace(line[pos - 1]);
        if (startsNumber(pos) || (startsWord && line[pos] == '-' && startsNumber(pos + 1)))
        {
            const char* const begin = line.data() + pos;
            const auto [end, error] = readNumber(line.substr(pos), token.value);
            token.length = end - begin;

            if (error == std::errc::result_out_of_range)
            {
                token.error = std::format("number out of range: {}", line.substr(pos, token.length));
            }
            else if (error != std::errc() || startsNumber(pos + token.length))  // "." or "1.2.3"
            {
                token.length = std::max<std::size_t>(token.length, 1);
                while (startsNumber(pos + token.length))
                    ++token.length;
                token.error = "badly formed number";
                const std::string_view rest = line.substr(pos);
                if (rest == "." || rest == "-.")
                    token.kind = Kind::Unfinished;
                if (mode.isProgramMode && rest.find_last_not_of(" \t") == 0 && rest.front() == '.')  // a line of its own
                {
                    token.kind = Kind::Number;
                    token.key = '.';
                    token.error.clear();
                }
            }
            else
            {
                token.kind = Kind::Number;
            }
        }
        else if (line[pos] == '\'' && (startsNumber(pos + 1) || at(pos + 1) == 'e'))
        {
            // How a saved program holds the keys that type a number.
            token.kind = Kind::Number;
            token.key = line[pos + 1];
            token.length = 2;
        }
        else
        {
            const bool isName = isLetter(line[pos]);
            std::size_t letters = 1;
            while (isName && isLetter(at(pos + letters)))
                ++letters;
            token.length = letters;
            while (isName && (isLetter(at(pos + token.length)) || isDigit(at(pos + token.length))))
                ++token.length;

            if (isName)
                token.length = std::max(token.length, symbolName(pos));

            const std::string_view name = line.substr(pos, token.length);
            token.command = find(name);
            if (!token.command && letters < name.size())
            {
                // The space in "fix 2" and "sto 1" can be left out.
                const Command* const command = find(name.substr(0, letters));
                if (command && command->takes() != Command::Takes::Nothing)
                {
                    token.command = command;
                    token.length = letters;
                }
            }

            if (token.command)
            {
                const bool isConstant = token.command->is<double>();
                token.kind = isConstant ? Kind::Constant : isName ? Kind::Function : Kind::Operator;
                if (token.command->takes() != Command::Takes::Nothing)
                    readArgument(line, mode.model, token);
                if (token.command->is<Command::NumberedTest>() && token.argument)
                {
                    token.command = find(NumberedTests[token.argument.index]);
                    token.argument = {};
                }
            }
            else
            {
                token.error = std::format("unknown command '{}' (type help for a list)", name);
                if (pos + token.length == line.size() && !suggestions(name).empty())
                    token.kind = Kind::Unfinished;
            }
        }

        pos += token.length;
        mode.follow(token);
        tokens.push_back(std::move(token));
    }
    return tokens;
}

// What can follow a command that uses a register, other than a digit or a letter. Those that
// are for a matrix also need the name of one, which the argument does not have yet.
std::vector<Calculator::LongArgument> Calculator::longArguments(const Command& command)
{
    using Kind = Argument::Kind;
    using enum Command::Takes;
    const Command::Takes takes = command.takes();
    std::vector<LongArgument> arguments;
    if (takes != Register && takes != RegisterOrRandom && takes != RegisterOrMore)
        return arguments;

    for (std::size_t i = 0; i < std::size(FinancialValues); ++i)
        arguments.push_back({ FinancialValues[i].longName, { Kind::Financial, static_cast<int>(i) } });
    if (takes == Register)
        return arguments;
    for (const auto& [name, kind] : { std::pair("rand", Kind::Random), std::pair("matrix", Kind::Matrix), std::pair("yx", Kind::Element), std::pair("result", Kind::Result) })
        arguments.push_back({ name, { kind } });
    if (takes == RegisterOrMore)
    {
        arguments.push_back({ "sum+", { Kind::Sums } });
        arguments.push_back({ "dim", { Kind::MatrixSize } });
    }
    return arguments;
}

// Reads what follows a name such as fix or sto, and makes it part of the token.
void Calculator::readArgument(std::string_view line, Model model, Token& token)
{
    using Kind = Argument::Kind;
    using enum Command::Takes;

    std::size_t begin = token.begin + token.length;
    while (begin < line.size() && isSpace(line[begin]))
        ++begin;
    const std::string_view rest = line.substr(begin);
    const Command::Takes takes = token.command->takes();
    const std::string_view name = token.command->name;
    const bool isRegister = takes == Register || takes == RegisterOrRandom || takes == RegisterOrMore;
    const bool isMatrix = takes == MatrixName || takes == MatrixOrIndex || takes == MatrixElement;
    const bool wantsLine = takes == LabelOrLine && model == Model::Financial;

    const auto accept = [&](Argument argument, std::size_t length)
    {
        token.argument = argument;
        token.length = begin + length - token.begin;
    };

    // Longer names come first, as "pv" is not register p.
    std::vector<LongArgument> names = longArguments(*token.command);
    if (isRegister || takes == MatrixElement)
        names.push_back({ "(i)", { Kind::Indirect } });
    bool startsLongName = false;
    for (const auto& [longName, argument] : names)
    {
        const bool wordGoesOn = rest.size() > longName.size() && isLetter(longName.back()) && (isLetter(rest[longName.size()]) || isDigit(rest[longName.size()]));
        startsLongName |= !rest.empty() && longName.starts_with(rest);
        if (!rest.starts_with(longName) || wordGoesOn)
            continue;
        const bool needsMatrix = argument.kind == Kind::Matrix || argument.kind == Kind::MatrixSize || argument.kind == Kind::Element;
        if (!needsMatrix)
            return accept(argument, longName.size());

        const std::size_t next = std::min(rest.find_first_not_of(" \t", longName.size()), rest.size());
        const std::string_view matrix = rest.substr(next);
        const std::string_view index = argument.kind == Kind::Element ? "(i)" : argument.kind == Kind::MatrixSize ? "i" : "";
        const bool isIndex = !index.empty() && matrix.starts_with(index);
        const std::size_t length = isIndex ? index.size() : 1;
        const bool isWord = matrix.size() <= length || matrix[length - 1] == ')' || (!isLetter(matrix[length]) && !isDigit(matrix[length]));
        if (isWord && (isIndex || (!matrix.empty() && isMatrixLetter(matrix.front()))))
            return accept({ argument.kind, isIndex ? IndexArgument.index : matrix.front() - 'a' }, next + length);
        token.error = std::format("{} {} needs a letter from a to e after it, such as {} {} a", name, longName, name, longName);
        token.kind = index.starts_with(matrix) || matrix.empty() ? Token::Kind::Unfinished : Token::Kind::Invalid;
        token.length = begin + next + std::min(matrix.size(), matrix.find_first_of(" \t")) - token.begin;
        return;
    }

    std::size_t length = 0;
    while (length < rest.size() && (isLetter(rest[length]) || isDigit(rest[length]) || rest[length] == '.'))
        ++length;
    const std::string_view word = rest.substr(0, length);
    const auto allDigits = [](std::string_view text) { return std::ranges::all_of(text, isDigit); };
    const auto number = [](std::string_view digits)
    {
        int value = 0;
        std::from_chars(digits.data(), digits.data() + digits.size(), value);
        return value;
    };

    bool startsLine = false;
    if (wantsLine)
    {
        // gto 05 is part of a program, and gto .05 only moves there.
        const bool moves = word.starts_with('.');
        const std::string_view digits = word.substr(moves ? 1 : 0);
        if (digits.size() == 2 && allDigits(digits))
            return accept({ moves ? Kind::Position : Kind::Line, number(digits) }, length);
        startsLine = digits.size() < 2 && allDigits(digits);
    }
    else if (takes == LabelOrLine && rest.starts_with('-'))
    {
        length = 1;
        while (length < rest.size() && isDigit(rest[length]))
            ++length;
        if (length == 4)
            return accept({ Kind::Position, number(rest.substr(1, 3)) }, length);
        startsLine = length < 4;
    }
    else if (isMatrix)
    {
        const bool isIndex = takes == MatrixOrIndex && word == "i";
        if (word.size() == 1 && (isIndex || isMatrixLetter(word.front())))
            return accept({ Kind::Letter, word.front() - 'a' }, length);
    }
    else if (word.size() == 1 && isDigit(word.front()))
    {
        return accept({ Kind::Number, word.front() - '0' }, length);
    }
    else if (takes != Digit && takes != DigitOrIndex && word.size() == 2 && word.front() == '.' && isDigit(word.back()))
    {
        return accept({ Kind::Number, 10 + word.back() - '0' }, length);
    }
    else if (word.size() == 1 && isLetter(word.front()))
    {
        const Argument letter{ Kind::Letter, word.front() - 'a' };
        const bool isIndex = letter == IndexArgument;
        if (isIndex ? takes != Digit && takes != Label : takes != Digit && takes != DigitOrIndex)
            return accept(letter, length);
    }

    if (wantsLine)
        token.error = std::format("{} needs the two digits of a line after it, such as {} 05", name, name);
    else if (takes == LabelOrLine && rest.starts_with('-'))
        token.error = std::format("{} - needs the three digits of a line after it, such as {} -005", name, name);
    else if (takes == Digit || takes == DigitOrIndex)
        token.error = std::format("{} needs one digit after it, such as {} 2", name, name);
    else if (isMatrix)
        token.error = std::format("{} needs a letter from a to e after it, such as {} a", name, name);
    else if (takes == Label && word == "i")
        token.error = std::format("{}: i cannot be a label, because it is the index register", name);
    else
        token.error = std::format("{} needs one digit or letter after it, such as {} a", name, name);

    const bool startsPoint = word == "." && takes != Digit && takes != DigitOrIndex && !isMatrix;
    const bool atEnd = length == rest.size() && (startsLine || startsPoint);
    token.kind = rest.empty() || atEnd || startsLongName ? Token::Kind::Unfinished : Token::Kind::Invalid;
    if (!rest.empty())
        token.length = begin + std::max<std::size_t>(startsLongName ? rest.size() : length, 1) - token.begin;
}

// Marks anything out of place in or around a program.
void Calculator::checkPrograms(std::vector<Token>& tokens) const
{
    std::vector<Argument> labels;  // of the program being read
    bool inProgram = false;
    Mode next{ model_, programMode_ };
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        Token& token = tokens[i];
        if (!token.command || !token.error.empty())
            continue;

        const Mode mode = next;
        next.follow(token);
        const std::string_view name = token.command->name;
        const bool usesLabel = token.command->takes() == Command::Takes::Label || isA<Command::Call>(token);
        if (usesLabel && mode.model == Model::Financial)
        {
            token.error = std::format("{}: only for the programs with labels, which are those of scientific", name);
        }
        else if (isA<Command::Exponent>(token) && !mode.isProgramMode)
        {
            token.error = "eex: only in program mode; elsewhere, type 2e5 for 2 times 10 to the 5";
        }
        else if (mode.isProgramMode)
        {
            continue;
        }
        else if (isA<Command::ProgramStart>(token))
        {
            if (std::ranges::find(labels, token.argument) != labels.end())
                token.error = std::format("lbl {}: this program already has a lbl {}", argumentName(token.argument), argumentName(token.argument));
            labels.push_back(token.argument);
            inProgram = true;
        }
        else if (inProgram && endsAt(tokens, i))
        {
            labels.clear();
            inProgram = false;
        }
        else if (isA<Command::Test>(token) && !inProgram)
        {
            token.error = std::format("{}: only works inside a program", name);
        }
        else if (inProgram && (isA<Command::Manual>(token) || token.argument.kind == Argument::Kind::Position))
        {
            token.error = std::format("{}: cannot be part of a program", name);
        }
        if (!token.error.empty())
            token.kind = Token::Kind::Invalid;
    }

    if (tokens.empty() || !tokens.back().error.empty() || next.isProgramMode)
        return;
    Token& last = tokens.back();
    if (isA<Command::ProgramStart>(last) && labels.size() == 1)
    {
        last.kind = Token::Kind::Unfinished;
        last.error = std::format("lbl {} needs its steps on the same line, such as lbl {} sq 2 - rtn", argumentName(last.argument), argumentName(last.argument));
    }
    else if (isA<Command::Test>(last))
    {
        // It keeps its kind, as the name itself is right.
        last.error = std::format("{} needs a step after it, to run if it is true", last.command->name);
    }
}

bool Calculator::endsInsideProgram(std::string_view line) const
{
    const std::vector<Token> tokens = tokenize(line);
    Mode mode{ model_, programMode_ };
    bool inProgram = false;
    for (std::size_t i = 0; i < tokens.size(); ++i)
    {
        inProgram = inProgram ? !endsAt(tokens, i) : !mode.isProgramMode && isA<Command::ProgramStart>(tokens[i]);
        mode.follow(tokens[i]);
    }
    return inProgram;
}

bool Calculator::needsArgument(std::string_view line) const
{
    const std::vector<Token> tokens = tokenize(line);
    return !tokens.empty() && tokens.back().kind == Token::Kind::Unfinished && tokens.back().command && !tokens.back().argument;
}

bool Calculator::readyToRun(std::string_view line) const
{
    const std::vector<Token> tokens = tokenize(line);
    if (tokens.empty() || !std::ranges::all_of(tokens, &std::string::empty, &Token::error) || endsInsideProgram(line))
        return false;

    const Token& last = tokens.back();
    if (!last.command)
        return false;
    if (last.begin + last.length < line.size())
        return true;  // followed by a space
    if (last.argument.kind == Argument::Kind::Letter)
    {
        // "sto p" could become "sto pv", and "rcl s" could become "rcl sum+".
        const char letter = static_cast<char>('a' + last.argument.index);
        if (std::ranges::any_of(longArguments(*last.command), [&](const LongArgument& longer) { return longer.name.front() == letter; }))
            return false;
    }

    const std::string_view name = line.substr(last.begin);
    if (isLetter(name.front()))
    {
        return std::ranges::none_of(commands(), [&](const Command& command)
        {
            return (command.name.starts_with(name) && command.name != name)
                || (command.alias.starts_with(name) && command.alias != name);
        });
    }

    // A digit after "-" can make a negative number, and after "2e-" or "2e+" an
    // exponent. Otherwise it is simply one more token.
    return tokenize(std::string(line) + '0').size() == tokens.size() + 1;
}

std::string Calculator::withEnter(const std::string& line) const
{
    if (endsInsideProgram(line))
        return line;
    const std::vector<Token> tokens = tokenize(line);
    if (tokens.empty())
        return state_.stack.empty() && !programMode_ ? line : "enter";
    // A point alone is only a key, to go into a number that is in the program already.
    return tokens.back().kind == Token::Kind::Number && !tokens.back().key ? line + " enter" : line;
}

std::vector<Calculator::Suggestion> Calculator::suggestions(std::string_view prefix)
{
    std::vector<Suggestion> result;
    for (const Command& command : commands())
    {
        if (command.name.starts_with(prefix))
            result.push_back({ command.name, command.help });
        else if (command.alias.starts_with(prefix))
            result.push_back({ command.alias, command.help });
    }
    std::ranges::sort(result, {}, &Suggestion::name);
    return result;
}

bool Calculator::sameApartFromPosition(const State& a, const State& b)
{
    return a.stack == b.stack && a.registers == b.registers && a.data == b.data && a.lastX == b.lastX && a.complexMode == b.complexMode
        && a.matrices == b.matrices && a.resultMatrix == b.resultMatrix
        && a.flags == b.flags && a.loan == b.loan && a.cashFlows == b.cashFlows && a.solveNext == b.solveNext
        && a.scientific.lines == b.scientific.lines && a.financial.lines == b.financial.lines;
}

void Calculator::evaluate(std::string_view line)
{
    reportLoan_ = false;
    reportCashFlow_ = false;
    stoppedAt_ = 0;
    steppedOver_.reset();
    linesAdded_ = 0;
    programNote_.clear();
    matrixNote_.clear();
    drewGraph_ = false;
    startClock();

    const std::vector<Token> tokens = tokenize(line);
    for (const Token& token : tokens)
    {
        if (!token.error.empty())
            throw CalcError(token.error);
    }

    const State before = state_;
    const auto rememberForUndo = [&]
    {
        if (!sameApartFromPosition(state_, before))
            undo_ = before;
    };

    const auto stepOf = [&](const Token& token, bool isRecorded)
    {
        const Step step{ token.command, token.argument, token.value, token.key };
        return userMode() ? inUserMode(step, isRecorded) : step;
    };
    const auto goesInProgram = [&](const Token& token)
    {
        return programMode_ && !isA<Command::Manual>(token) && token.argument.kind != Argument::Kind::Position;
    };
    try
    {
        for (std::size_t i = 0; i < tokens.size();)
        {
            std::size_t end = i + 1;
            linesAdded_ = 0;  // anything after them may have moved to another line
            if (goesInProgram(tokens[i]))
            {
                while (end < tokens.size() && goesInProgram(tokens[end]))
                    ++end;
                addTyped(line, std::span(tokens).subspan(i, end - i));
            }
            else if (isA<Command::ProgramStart>(tokens[i]))
            {
                // Keep the steps up to rtn, or up to the end of the line, for later.
                while (end < tokens.size() && !endsAt(tokens, end - 1))
                    ++end;
                Lines steps;
                for (std::size_t j = i; j < end; ++j)
                    steps.push_back(stepOf(tokens[j], true));
                storeRoutine(steps);
            }
            else if (const Step step = stepOf(tokens[i], false); !run(step))
            {
                // Only a few commands can say no here. Solve has left what it found on the stack.
                if (isA<Command::Solve>(step))
                    throw CalcError(std::format("{}: no root found; x is where it came closest to 0, and z is its value there", stepName(step)));
                if (isA<Command::MatrixFunction>(step))
                    throw CalcError(std::format("{}: x is not a matrix", stepName(step)));
            }
            i = end;
        }
    }
    catch (const CalcError&)
    {
        rememberForUndo();
        throw;
    }
    rememberForUndo();
}

void Calculator::startClock()
{
    steps_ = 0;
    deadline_ = std::chrono::steady_clock::now() + MaxTime;
}

void Calculator::countStep()
{
    // Looking at the clock takes longer than many steps do, so only now and then.
    if (++steps_ % 64 != 0)
        return;
    if (!listener_.stopWanted)
    {
        if (std::chrono::steady_clock::now() > deadline_)
            throw ProgramError(std::format("stopped after {} seconds, in case this would never end", MaxTime.count()));
    }
    else if (listener_.stopWanted())
    {
        if (!canStop_)
            throw StoppedByKey();
        stopping_ = true;
    }
}

// Returns false if the step is a test that is not true.
bool Calculator::run(const Step& step)
{
    if (step.key)
    {
        typeKey(step.key);
        return true;
    }
    if (step.command && step.command->is<Command::ChangeSign>() && !state_.typed.empty())
    {
        typeSign();
        return true;
    }
    if (!isA<Command::Manual>(step))
        state_.typed.clear();
    if (step.command)
        return runCommand(step);
    push(step.value);
    return true;
}

// Adds a key to the number that a program is typing, and shows it in x.
void Calculator::typeKey(char key)
{
    std::string& typed = state_.typed;
    const bool isNew = typed.empty();
    const bool hasExponent = typed.find('e') != std::string::npos;
    if (key == 'e' ? hasExponent : key == '.' && (hasExponent || typed.find('.') != std::string::npos))
        return;
    if (isNew)
        push(0.0);
    if (isNew && key == 'e')
        typed = '1';
    typed += key;
    setTyped();
}

// The sign belongs to the exponent, once that has been started.
void Calculator::typeSign()
{
    std::string& typed = state_.typed;
    const std::size_t exponent = typed.find('e');
    const std::size_t sign = exponent == std::string::npos ? 0 : exponent + 1;
    if (sign < typed.size() && typed[sign] == '-')
        typed.erase(sign, 1);
    else
        typed.insert(sign, 1, '-');
    setTyped();
}

void Calculator::setTyped()
{
    const std::string& typed = state_.typed;
    const std::string text = typed.substr(0, typed.find_last_of("0123456789.") + 1);
    double value = 0.0;  // which is what a point alone means
    if (readNumber(text, value).ec == std::errc::result_out_of_range)
    {
        state_.typed.clear();
        throw CalcError(std::format("number out of range: {}", text));
    }
    top() = Number(value + 0.0, top().number().imag());
}

bool Calculator::runCommand(const Step& step)
{
    const Command& command = *step.command;
    const auto name = [&] { return stepName(step); };

    std::vector<Entry>& stack = state_.stack;
    const std::size_t withMatrix = matrixArity(command);
    const std::size_t needed = withMatrix > 0 ? withMatrix : command.arity(state_.complexMode, step.argument);
    if (stack.size() < needed)
    {
        const bool perhapsInterest = command.name == "i";  // as it is on the HP-12C
        throw CalcError(std::format("{}: needs {} value{} on the stack{}", name(), needed, needed == 1 ? "" : "s", perhapsInterest ? " (for the interest rate, type i%)" : ""));
    }
    // Dropping the number that a command such as pv has stored is not a new number to store.
    if (needed > 0 && command.name != "drop")
        state_.solveNext = false;

    // The operands and the command, in the order they would be typed. Not needed
    // inside a program, where nobody sees them.
    std::string origin;
    if (depth_ == 0)
    {
        for (std::size_t i = stack.size() - needed; i < stack.size(); ++i)
            origin += formatNumber(stack[i].value) + ' ';
        origin += name();
    }

    // An error puts back what was on the stack. In a program, which can take a great many
    // steps, only the operands are kept for that, as a step that fails changes nothing else.
    const std::size_t kept = depth_ == 0 ? 0 : stack.size() - needed;
    const std::vector<Entry> before(stack.begin() + kept, stack.end());
    const bool hasMatrix = depth_ == 0 && std::ranges::any_of(before, [](const Entry& entry) { return entry.value.isMatrix(); });
    const std::array<Matrix, MatrixCount> matricesBefore = hasMatrix ? state_.matrices : std::array<Matrix, MatrixCount>{};
    const bool modeBefore = state_.complexMode;
    const Lift liftBefore = state_.lift;
    const auto putBack = [&]
    {
        stack.resize(kept);
        stack.insert(stack.end(), before.begin(), before.end());
        state_.complexMode = modeBefore;
        state_.lift = liftBefore;
    };

    // A command that takes its operands off the stack leaves nothing to write over.
    if (needed > 0 || command.is<Command::Call>())
        state_.lift = Lift::Lifted;

    bool result = true;
    try
    {
        if (withMatrix > 0)
        {
            calculateWithMatrices(command.name, origin);
        }
        else if (const auto* test = std::get_if<Command::Test>(&command.operation))
        {
            result = test->isTrue(*this, step.argument);
        }
        else if (const auto* constant = std::get_if<double>(&command.operation))
        {
            push(*constant, origin);
        }
        else if (const auto* action = std::get_if<Command::Action>(&command.operation))
        {
            action->run(*this);
        }
        else if (const auto* report = std::get_if<Command::Report>(&command.operation))
        {
            const Value x = needed > 0 ? stack.back().value : state_.lastX;
            report->run(*this, origin);
            state_.lastX = x;
        }
        else if (const auto* withArgument = std::get_if<Command::ArgumentAction>(&command.operation))
        {
            withArgument->run(*this, step.argument, origin);
        }
        else if (const auto* advancing = std::get_if<Command::AdvancingAction>(&command.operation))
        {
            result = advancing->run(*this, step.argument, origin);
        }
        else if (command.is<Command::MatrixFunction>())
        {
            result = runMatrixFunction(step.argument.index, origin);
        }
        else if (const auto* manual = std::get_if<Command::Manual>(&command.operation))
        {
            manual->run(*this);
        }
        else if (command.is<Command::Solve>())
        {
            result = solve(step.argument, origin);
        }
        else if (command.is<Command::Call>())
        {
            callProgram(step.argument);
        }
        else if (command.is<Command::Pause>())
        {
            runFromPrompt(name());
        }
        else if (command.is<Command::Jump>())
        {
            moveTo(step.argument);
        }
        else if (command.is<Command::ProgramEnd>())
        {
            returnToStart();
        }
        else if (command.is<Command::ChangeSign>())
        {
            const Number x = pop();
            push(Number(-x.real(), x.imag()), origin);  // only the real part, as on the HP-15C
        }
        else
        {
            const Number x = pop();
            if (const auto* unary = std::get_if<Command::Unary>(&command.operation))
            {
                push((*unary)(requireReal(x)), origin);
            }
            else if (const auto* dependent = std::get_if<Command::Dependent>(&command.operation))
            {
                push((*dependent)(*this, requireReal(x)), origin);
            }
            else if (const auto* binary = std::get_if<Command::Binary>(&command.operation))
            {
                push((*binary)(popReal(), requireReal(x)), origin);
            }
            else if (const auto* complexUnary = std::get_if<Command::ComplexUnary>(&command.operation))
            {
                push(apply(*complexUnary, x), origin);
            }
            else if (const auto* complexBinary = std::get_if<Command::ComplexBinary>(&command.operation))
            {
                push(apply(*complexBinary, pop(), x), origin);
            }
            else if (const auto* trigonometric = std::get_if<Command::Trigonometric>(&command.operation))
            {
                if (state_.complexMode)
                {
                    const bool worthSaying = depth_ == 0 && angleMode_ != AngleMode::Radians;
                    push(apply(trigonometric->inRadians, x), origin + (worthSaying ? " (radians)" : ""));
                }
                else
                {
                    const double answer = trigonometric->inAngleMode(*this, x.real());
                    if (std::isnan(answer))
                        apply(trigonometric->inRadians, x);  // complains if the answer is complex
                    push(answer, origin);
                }
            }
            else if (const auto* eachPart = std::get_if<Command::EachPart>(&command.operation))
            {
                push(Number(eachPart->run(*this, x.real()), eachPart->run(*this, x.imag())), origin);
            }
            else if (const auto* entry = std::get_if<Command::ComplexEntry>(&command.operation))
            {
                push(entry->run(needed == 2 ? pop() : Number(), x), origin);
                state_.complexMode = true;
            }
            else
            {
                const auto& conversion = std::get<Command::Conversion>(command.operation);
                if (state_.complexMode)
                {
                    push(conversion.complex(*this, x), std::format("{} ({})", origin, conversion.parts));
                }
                else
                {
                    const auto [y, newX] = conversion.run(*this, popReal(), x.real());
                    push(y, std::format("{} ({})", origin, conversion.yMeans));
                    push(newX, std::format("{} ({})", origin, conversion.xMeans));
                }
            }
            state_.lastX = x;
        }
    }
    catch (const ProgramError&)
    {
        putBack();
        throw;
    }
    catch (const ProgramFailure&)
    {
        throw;
    }
    catch (const CalcError& error)
    {
        putBack();
        throw CalcError(std::format("{}: {}", name(), error.what()));
    }

    switch (command.next)
    {
    case Command::Next::Lifts:        state_.lift = Lift::Lifted; break;
    case Command::Next::Unchanged:    state_.lift = liftBefore; break;
    case Command::Next::Replaces:     state_.lift = Lift::Replaced; break;
    case Command::Next::ReplacesReal: state_.lift = Lift::RealReplaced; break;
    default: break;
    }

    // What a matrix on the stack came from is no longer true if this has changed the matrix.
    for (std::size_t i = 0; hasMatrix && i < std::min(before.size(), stack.size()); ++i)
    {
        const Value& value = stack[i].value;
        if (stack[i] == before[i] && value.isMatrix() && state_.matrices[value.matrix()] != matricesBefore[value.matrix()])
            stack[i].origin.clear();
    }
    return result;
}

// Only finite values ever reach the stack. A complex one turns on complex mode.
void Calculator::push(Value value, std::string origin)
{
    Number number = value.isMatrix() ? Number() : value.number();
    if (std::isinf(number.real()) || std::isinf(number.imag()))
        throw CalcError("result is infinite or too large");
    if (std::isnan(number.real()) || std::isnan(number.imag()))
        throw CalcError("not defined for this value");
    if (depth_ > 0 && state_.stack.size() >= MaxStack)
        throw ProgramError(std::format("stopped, because the program has put {} values on the stack", MaxStack));
    if (number.imag() != 0.0)
        state_.complexMode = true;
    state_.solveNext = false;
    if (state_.lift != Lift::Lifted && !state_.stack.empty())
    {
        if (state_.lift == Lift::RealReplaced && number.imag() == 0.0 && !top().isMatrix())
            number.imag(top().number().imag());
        state_.stack.pop_back();
    }
    state_.lift = Lift::Lifted;
    if (!value.isMatrix())
        value = Number(number.real() + 0.0, number.imag() + 0.0);  // adding 0 turns -0 into 0
    state_.stack.push_back({ value, std::move(origin) });
}

Calculator::Value Calculator::popValue()
{
    const Value value = state_.stack.back().value;
    state_.stack.pop_back();
    return value;
}

// Keeps the imaginary part, as the HP-15C does.
void Calculator::clearX()
{
    if (!state_.stack.empty())
        state_.stack.back() = { Number(0.0, top().isMatrix() ? 0.0 : top().number().imag()), {} };
}

double Calculator::popReal()
{
    return requireReal(pop());
}

// Real numbers give a real answer if there is one, so that they give the same answers
// in and out of complex mode.
template <typename Function, typename... Operands>
Calculator::Number Calculator::apply(const Function& function, Operands... operands) const
{
    if (((operands.imag() == 0.0) && ...))
    {
        const double result = function.real(operands.real()...);
        if (!std::isnan(result))
            return result;
        if (!state_.complexMode)
            throw CalcError("the answer is a complex number (type complex to allow that)");
    }
    return function.complex(operands...);
}

// Drops the imaginary parts, as the HP-15C does when it leaves complex mode.
void Calculator::leaveComplexMode()
{
    state_.complexMode = false;
    if (!state_.lastX.isMatrix())
        state_.lastX = state_.lastX.number().real();
    for (Entry& entry : state_.stack)
    {
        if (!entry.value.isMatrix() && entry.value.number().imag() != 0.0)
            entry = { entry.value.number().real(), formatNumber(entry.value) + " real" };
    }
}

// What the index register holds, as a whole number.
int Calculator::indexValue() const
{
    const Value& index = state_.registers[IndexRegister];
    if (index.isMatrix())
        throw CalcError(std::format("i holds the matrix {}, and not a number", matrixName(index.matrix())));
    return static_cast<int>(std::clamp(index.number().real(), -1e6, 1e6));
}

int Calculator::digitOf(const Argument& argument) const
{
    return argument == IndexArgument ? indexValue() : argument.index;
}

int Calculator::flagNumber(const Argument& argument) const
{
    const int number = digitOf(argument);
    if (number < 0 || number > 9)
        throw CalcError(std::format("i holds {}, but the flags go from 0 to 9", number));
    return number;
}

void Calculator::setFlag(int number, bool set)
{
    state_.flags[number] = set && number != 8;
    if (number == 8 && set)
        state_.complexMode = true;
    else if (number == 8)
        leaveComplexMode();
}

Calculator::Value& Calculator::storage(const Argument& argument)
{
    if (argument.kind == Argument::Kind::Letter)
        return state_.registers[NumberedRegisters + argument.index];
    if (argument.kind != Argument::Kind::Indirect)
        return state_.registers[argument.index];
    const int index = std::abs(indexValue());
    if (index >= NumberedRegisters)
        throw CalcError(std::format("i holds {}, but the registers go from 0 to {}", index, NumberedRegisters - 1));
    return state_.registers[index];
}

// The registers a to e give way to the matrices of the same name, once those have a size.
Calculator::Value Calculator::recall(const Argument& argument)
{
    using Kind = Argument::Kind;
    switch (argument.kind)
    {
    case Kind::Financial: return state_.loan.*FinancialValues[argument.index].value;
    case Kind::Random:    return randomNumber();
    case Kind::Matrix:    return Value::ofMatrix(argument.index);
    case Kind::Result:    return Value::ofMatrix(state_.resultMatrix);
    default: break;
    }
    if (const std::optional<int> matrix = matrixInUse(argument))
        return elementAt(currentElement(*matrix));
    return storage(argument);
}

void Calculator::pushRecalled(const Argument& argument, const std::string& origin)
{
    using Kind = Argument::Kind;
    if (argument.kind == Kind::Sums)
    {
        const Sums s = sums();
        push(s.y, origin + " (y)");
        push(s.x, origin + " (x)");
    }
    else if (argument.kind == Kind::MatrixSize)
    {
        const Matrix& matrix = state_.matrices[matrixOf(argument)];
        push(static_cast<double>(matrix.rows()), origin + " (rows)");
        push(static_cast<double>(matrix.columns()), origin + " (columns)");
    }
    else if (argument.kind == Kind::Element)
    {
        const Element element = popElement(argument);
        push(elementAt(element), origin);
    }
    else if (const std::optional<int> matrix = matrixInUse(argument))
    {
        const Element element = currentElement(*matrix);
        push(elementAt(element), std::format("{} ({},{})", origin, element.row + 1, element.column + 1));
    }
    else
    {
        push(recall(argument), origin);
    }
}

void Calculator::storeX(const Argument& argument)
{
    if (argument.kind != Argument::Kind::Element)
    {
        store(argument, top());
        return;
    }
    const Element element = popElement(argument);
    setElement(element, top());
}

void Calculator::store(const Argument& argument, const Value& value)
{
    using Kind = Argument::Kind;
    if (!value.isMatrix() && (!std::isfinite(value.number().real()) || !std::isfinite(value.number().imag())))
        throw CalcError("result is infinite or too large");
    if (argument.kind == Kind::Financial)
    {
        state_.loan.*FinancialValues[argument.index].value = requireReal(value);
        reportLoan_ = true;
    }
    else if (argument.kind == Kind::Random)
    {
        setSeed(requireReal(value));
    }
    else if (argument.kind == Kind::Matrix)
    {
        copyToMatrix(argument.index, value);
    }
    else if (argument.kind == Kind::Result)
    {
        state_.resultMatrix = matrixIn(value);
    }
    else if (const std::optional<int> matrix = matrixInUse(argument))
    {
        setElement(currentElement(*matrix), value);
    }
    else
    {
        storage(argument) = value;
    }
}

// Recall arithmetic: changes x by what a register holds.
void Calculator::combine(const Argument& argument, Number (*operation)(Number, Number), const std::string& origin)
{
    const Number x = pop();
    push(operation(x, recall(argument).number()), origin);
    state_.lastX = x;
}

void Calculator::exchange(const Argument& argument)
{
    const Value x = top();
    const Value stored = recall(argument);
    store(argument, x);
    popValue();
    push(stored, std::format("x<> {}", argumentName(argument)));
}

// On the HP-12C this clears everything but the programs.
void Calculator::clearRegisters()
{
    clearSums();
    state_.registers = {};
    if (model_ == Model::Scientific)
        return;
    clearFinancial();
    state_.stack.clear();
    state_.lastX = 0.0;
}

// Gives the same random numbers as the HP-15C, which has ten digits.
void Calculator::pushRandom()
{
    seed_ = (1'574'352'261 * seed_ + 1'017'980'433) % 10'000'000'000;
    push(randomNumber(), "rand");
}

void Calculator::setSeed(double value)
{
    const Decimal number(value);
    if (value < 0.0 || value >= 1.0)  // only its digits count
        value = std::fabs(number.value()) / std::pow(10.0, number.exponent + 1);
    seed_ = static_cast<std::uint64_t>(std::llround(value * 1e10)) % 10'000'000'000;
}

// A matrix is never 0, and it is only the same as itself, whatever its elements are.
bool Calculator::isZero() const
{
    const Value& x = state_.stack.back().value;
    return !x.isMatrix() && isSame(x.number(), 0.0);
}

bool Calculator::isSameAsY() const
{
    const Value& x = state_.stack.back().value;
    const Value& y = state_.stack[state_.stack.size() - 2].value;
    return x.isMatrix() || y.isMatrix() ? x == y : isSame(x.number(), y.number());
}

// Which is larger depends only on the real parts, as on the HP-15C.
int Calculator::compareWithZero() const
{
    return compare(state_.stack.back().value.number().real(), 0.0);
}

int Calculator::compareWithY() const
{
    return compare(state_.stack.back().value.number().real(), state_.stack[state_.stack.size() - 2].value.number().real());
}

// Moves a loop counter on by one step, up or down, and returns whether the loop goes
// on. As on the HP-15C, the register holds nnnnn.xxxyy: the count, the count to end at
// and the size of the step, where 00 means 1. So 10 counts down to 0 in steps of 1.
bool Calculator::count(const Argument& argument, int direction)
{
    const double value = requireReal(recall(argument));
    const double control = std::floor(scaledFraction(std::fabs(value), 100000.0));  // xxxyy
    const double end = std::floor(control / 100.0);
    const double size = control - end * 100.0;
    const double next = std::trunc(value) + direction * (size == 0.0 ? 1.0 : size);
    store(argument, next < 0.0 ? next - control / 100000.0 : next + control / 100000.0);
    return direction > 0 ? next <= end : next > end;
}

void Calculator::Sums::add(const DataPoint& point, double sign)
{
    n += sign;
    x += sign * point.x;
    xx += sign * point.x * point.x;
    y += sign * point.y;
    yy += sign * point.y * point.y;
    xy += sign * point.x * point.y;
}

// The sums of the statistics are in six registers, as on the HP calculators: from 2 on
// the HP-15C and from 1 on the HP-12C. They stay where the first point put them.
int Calculator::firstSum() const
{
    if (state_.firstSum != 0)
        return state_.firstSum;
    return model_ == Model::Financial ? 1 : 2;
}

Calculator::Sums Calculator::sums() const
{
    const auto at = [&](int index) { return requireReal(state_.registers[firstSum() + index]); };
    return { at(0), at(1), at(2), at(3), at(4), at(5) };
}

void Calculator::setSums(const Sums& sums)
{
    const double values[] = { sums.n, sums.x, sums.xx, sums.y, sums.yy, sums.xy };
    if (!std::ranges::all_of(values, [](double value) { return std::isfinite(value); }))
        throw CalcError("result is infinite or too large");
    std::ranges::copy(values, state_.registers.begin() + firstSum());
}

void Calculator::clearSums()
{
    setSums({});
    state_.data.clear();
    state_.dataSums = {};
    state_.firstSum = 0;
    state_.singles = false;
}

// Adds the point x, y to the statistics or takes it away again. y stays, and the number
// of points takes the place of x.
void Calculator::changePoint(bool paired, bool add, const std::string& origin)
{
    const double x = popReal();
    paired = paired && !state_.stack.empty();
    const DataPoint point{ x, paired ? requireReal(top()) : 0.0 };

    if (sums() == Sums{})
        clearSums();
    Sums total = sums();
    if (total == Sums{} && !paired)
        state_.singles = true;
    else if (paired)
        state_.singles = false;
    const bool knowsData = total == state_.dataSums;
    total.add(point, add ? 1.0 : -1.0);
    if (knowsData && add)
    {
        state_.data.push_back(point);
        state_.dataSums = total;
    }
    else if (const auto found = std::ranges::find(state_.data, point); knowsData && found != state_.data.end())
    {
        state_.data.erase(found);
        total = {};
        for (const DataPoint& other : state_.data)
            total.add(other, 1.0);
        state_.dataSums = total;
    }
    state_.firstSum = firstSum();
    setSums(total);
    push(total.n, origin + " (number of points)");
}

Calculator::Spread Calculator::spread(double pointsNeeded) const
{
    const Sums total = sums();
    if (total.n < pointsNeeded)
        throw CalcError(std::format("needs at least {} data point{}", pointsNeeded, pointsNeeded == 1.0 ? "" : "s"));

    const auto& data = state_.data;
    if (data.empty() || total != state_.dataSums)
    {
        // The sums come from an earlier session, or something else changed them. What is
        // left of numbers that are nearly the same is only rounding error.
        const auto difference = [&](double products, double a, double b, double size)
        {
            const double result = products - a * b / total.n;
            return std::fabs(result) <= 1e-14 * size ? 0.0 : result;
        };
        const double xx = std::max(difference(total.xx, total.x, total.x, total.xx), 0.0);
        const double yy = std::max(difference(total.yy, total.y, total.y, total.yy), 0.0);
        return { total.x / total.n, total.y / total.n, xx, yy, difference(total.xy, total.x, total.y, std::sqrt(total.xx * total.yy)) };
    }

    // Working from the first point keeps the answers exact if all the values are the same.
    const DataPoint& origin = data.front();
    const double count = static_cast<double>(data.size());
    double sumX = 0.0;
    double sumY = 0.0;
    for (const DataPoint& point : data)
    {
        sumX += point.x - origin.x;
        sumY += point.y - origin.y;
    }

    Spread result{ origin.x + sumX / count, origin.y + sumY / count };
    for (const DataPoint& point : data)
    {
        const double x = point.x - origin.x - sumX / count;
        const double y = point.y - origin.y - sumY / count;
        result.xx += x * x;
        result.yy += y * y;
        result.xy += x * y;
    }
    return result;
}

void Calculator::pushMeans(const std::string& origin)
{
    const Spread s = spread(1.0);
    if (!state_.singles)
        push(s.meanY, origin + " (y)");
    push(s.meanX, state_.singles ? origin : origin + " (x)");
}

void Calculator::pushWeightedMean(const std::string& origin)
{
    const Sums total = sums();
    if (total.x == 0.0)
        throw CalcError("needs data whose x values, the weights, do not add up to 0");
    push(total.xy / total.x, origin);
}

void Calculator::pushDeviations(const std::string& origin)
{
    const Spread s = spread(2.0);
    const double freedom = sums().n - 1.0;
    if (!state_.singles)
        push(std::sqrt(s.yy / freedom), origin + " (y)");
    push(std::sqrt(s.xx / freedom), state_.singles ? origin : origin + " (x)");
}

void Calculator::pushLine(const std::string& origin)
{
    const Spread s = spread(2.0);
    if (s.xx == 0.0)
        throw CalcError("all the x values are the same");
    const double slope = s.xy / s.xx;
    push(slope, origin + " (slope)");
    push(s.meanY - slope * s.meanX, origin + " (intercept)");
}

// The y that belongs to an x on that line, or the other way round, with r above it.
void Calculator::pushEstimate(bool ofY, const std::string& origin)
{
    const double from = popReal();
    const double r = correlation();
    const Spread s = spread(2.0);
    const double result = ofY ? s.meanY + s.xy / s.xx * (from - s.meanX) : s.meanX + divide((from - s.meanY) * s.xx, s.xy);
    push(r, origin + " (r)");
    push(result, origin);
}

double Calculator::correlation() const
{
    const Spread s = spread(2.0);
    if (s.xx == 0.0 || s.yy == 0.0)
        throw CalcError(std::format("all the {} values are the same", s.xx == 0.0 ? "x" : "y"));
    return std::clamp(s.xy / (std::sqrt(s.xx) * std::sqrt(s.yy)), -1.0, 1.0);
}

// What n, i%, pv, pmt and fv do. As on the HP-12C, such a command stores the number
// before it, which also stays on the stack. Straight after another of them it works out
// its value instead, and also if there is no number to store.
void Calculator::storeOrSolve(std::size_t index)
{
    const FinancialValue& financial = FinancialValues[index];
    if (!state_.solveNext && !state_.stack.empty())
    {
        storeFinancial(financial.value, requireReal(top()));
        return;
    }
    const Answer answer = financial.solve(state_.loan);
    push(answer.value, answer.note.empty() ? std::string(financial.name) : std::format("{} ({})", financial.name, answer.note));
    state_.loan.*financial.value = answer.value;
    state_.solveNext = true;
    reportLoan_ = true;
}

void Calculator::storeFinancial(double Loan::* value, double x)
{
    if (!std::isfinite(x))
        throw CalcError("result is infinite or too large");
    state_.loan.*value = x;
    state_.solveNext = true;
    reportLoan_ = true;
}

void Calculator::storeConverted(double Loan::* value, double converted, const std::string& origin)
{
    push(converted, origin);
    storeFinancial(value, converted);
}

void Calculator::setPayAtStart(bool payAtStart)
{
    state_.loan.payAtStart = payAtStart;
    reportLoan_ = true;
}

void Calculator::setCompoundOddPeriod(bool compound)
{
    state_.loan.compoundOddPeriod = compound;
    reportLoan_ = true;
}

// Keeps the settings, as the HP-12C does.
void Calculator::clearFinancial()
{
    for (const FinancialValue& financial : FinancialValues)
        state_.loan.*financial.value = 0.0;
    state_.cashFlows.clear();
    state_.solveNext = false;
    reportLoan_ = true;
}

// Makes x payments. As lenders do, it rounds the interest in each of them, to what the
// display setting shows.
void Calculator::amortize(const std::string& origin)
{
    const double count = popReal();
    if (count < 1.0 || count != std::floor(count))
        throw CalcError("needs a whole number of payments");
    Loan loan = state_.loan;
    if (loan.pmt == 0.0)
        throw CalcError("needs pmt, the payment");
    if (loan.pv * loan.pmt > 0.0)
        throw CalcError("pv and pmt cannot have the same sign (money paid out is negative)");

    // Adding up amounts in whole cents can leave a tiny error, which this takes out.
    const auto tidy = [&](double amount) { return display_.mode == Display::Mode::Fixed ? roundToDisplay(amount) : amount; };
    const bool tidyLoan = tidy(loan.pv) == loan.pv;

    double interest = 0.0;
    double principal = 0.0;
    const Restored stop(canStop_, false);  // a program cannot go on from the middle of this
    for (double payment = 0.0; payment < count; ++payment)
    {
        countStep();
        const bool noInterestYet = loan.payAtStart && loan.n == 0.0;
        const double part = noInterestYet ? 0.0 : std::copysign(roundToDisplay(loan.pv * loan.i / 100.0), loan.pmt);
        const double rest = roundToDisplay(loan.pmt - part);
        interest += part;
        principal += rest;
        loan.pv = tidyLoan ? tidy(loan.pv + rest) : loan.pv + rest;
        ++loan.n;
    }
    push(tidy(principal), origin + " (principal)");
    push(tidy(interest), origin + " (interest)");
    state_.loan = loan;
    reportLoan_ = true;
}

// The principal is between the results, so that + gives the total, as on the HP-12C.
void Calculator::pushSimpleInterest(const std::string& origin)
{
    const Loan& loan = state_.loan;
    const double perYear = -loan.pv * loan.i / 100.0 * loan.n;
    push(perYear / 365.0, origin + " (365-day year)");
    push(-loan.pv, origin + " (principal)");
    push(perYear / 360.0, origin + " (360-day year)");
}

void Calculator::addCashFlow(bool first)
{
    const double amount = requireReal(top());
    if (first)
        state_.cashFlows.clear();
    else if (state_.cashFlows.empty())
        state_.cashFlows.push_back({});  // nothing is paid now
    state_.cashFlows.push_back({ amount });
    reportCashFlow_ = true;
}

void Calculator::repeatCashFlow()
{
    const double times = requireReal(top());
    if (state_.cashFlows.empty())
        throw CalcError("needs a cash flow first, from cf0 or cfj");
    if (times < 1.0 || times != std::floor(times))
        throw CalcError("needs a whole number of times");
    state_.cashFlows.back().times = times;
    reportCashFlow_ = true;
}

void Calculator::pushNetPresentValue(const std::string& origin)
{
    const double value = netPresentValue(state_.cashFlows, state_.loan.i);
    push(value, origin);
    state_.loan.pv = value;
    reportLoan_ = true;
}

void Calculator::pushInternalRate(const std::string& origin)
{
    const Answer rate = internalRateOfReturn(state_.cashFlows);
    push(rate.value, rate.note.empty() ? origin : std::format("{} ({})", origin, rate.note));
    state_.loan.i = rate.value;
    reportLoan_ = true;
}

void Calculator::pushBondPrice(const std::string& origin)
{
    const Date matures = readDate(popReal(), dayFirst_);
    const Date bought = readDate(popReal(), dayFirst_);
    const BondPrice bond = bondPrice(bought, matures, state_.loan.pmt, state_.loan.i);
    push(bond.accrued, origin + " (interest due)");
    push(bond.price, origin);
    state_.loan.pv = bond.price;
    reportLoan_ = true;
}

void Calculator::pushBondYield(const std::string& origin)
{
    const Date matures = readDate(popReal(), dayFirst_);
    const Date bought = readDate(popReal(), dayFirst_);
    const double yield = bondYield(bought, matures, state_.loan.pmt, state_.loan.pv);
    push(yield, origin);
    state_.loan.i = yield;
    reportLoan_ = true;
}

void Calculator::pushDepreciation(Depreciation (*method)(const Loan&, double), const std::string& origin)
{
    const Depreciation result = method(state_.loan, popReal());
    push(result.remaining, origin + " (still to come)");
    push(result.amount, origin);
}

void Calculator::pushDate(const std::string& origin)
{
    const double days = popReal();
    const Date date = addDays(readDate(popReal(), dayFirst_), days);
    push(dateAsNumber(date, dayFirst_), std::format("{} ({} {})", origin, dayOfWeek(date), dateAsText(date)));
}

void Calculator::pushDays(const std::string& origin)
{
    const Date to = readDate(popReal(), dayFirst_);
    const Date from = readDate(popReal(), dayFirst_);
    push(daysBetween30(from, to), origin + " (30-day months)");
    push(daysBetween(from, to), std::format("{} ({} to {})", origin, dateAsText(from), dateAsText(to)));
}

std::vector<Calculator::NamedValue> Calculator::loanValues() const
{
    std::vector<NamedValue> values;
    for (const FinancialValue& financial : FinancialValues)
        values.push_back({ financial.name, format(state_.loan.*financial.value) });
    return values;
}

std::string Calculator::loanReport() const
{
    std::string text;
    if (!reportLoan_)
        return text;
    for (const NamedValue& value : loanValues())
        text += std::format("{}{} {}", text.empty() ? "" : "  ", value.name, value.text);
    return text + (state_.loan.payAtStart ? "  beg" : "");
}

std::string Calculator::cashFlowReport() const
{
    if (!reportCashFlow_ || state_.cashFlows.empty())
        return {};
    return "cash flow " + formatCashFlow(state_.cashFlows.size() - 1);
}

std::string Calculator::displaySetting() const
{
    if (display_.mode == Display::Mode::Standard)
        return "All digits";
    const std::string places = std::format("{} decimal place{}", display_.places, display_.places == 1 ? "" : "s");
    switch (display_.mode)
    {
    case Display::Mode::Scientific:  return "Scientific, " + places;
    case Display::Mode::Engineering: return "Engineering, " + places;
    default:                         return places;
    }
}

// Such as 3: 10000, 5 times.
std::string Calculator::formatCashFlow(std::size_t index) const
{
    const CashFlow& flow = state_.cashFlows[index];
    const std::string times = flow.times == 1.0 ? "" : std::format(", {} times", formatNumber(flow.times));
    return std::format("{}: {}{}", index, format(flow.amount), times);
}

double Calculator::quarterTurn() const
{
    return angleMode_ == AngleMode::Gradians ? 100.0 : 90.0;
}

double Calculator::sine(double angle) const
{
    return angleMode_ == AngleMode::Radians ? std::sin(angle) : sineByQuarters(angle, quarterTurn(), 0);
}

double Calculator::cosine(double angle) const
{
    return angleMode_ == AngleMode::Radians ? std::cos(angle) : sineByQuarters(angle, quarterTurn(), 1);
}

double Calculator::tangent(double angle) const
{
    if (angleMode_ == AngleMode::Radians)
        return std::tan(angle);
    const double cosineOfAngle = cosine(angle);
    return cosineOfAngle == 0.0 ? NotANumber : sine(angle) / cosineOfAngle;
}

double Calculator::fromRadians(double radians) const
{
    return angleMode_ == AngleMode::Radians ? radians : radians * (2.0 * quarterTurn() / std::numbers::pi);
}

// The radius as the real part and the angle as the imaginary part.
Calculator::Number Calculator::toPolar(Number value) const
{
    return { std::abs(value), fromRadians(std::arg(value)) };
}

Calculator::Number Calculator::toRectangular(Number value) const
{
    return value.real() * Number(cosine(value.imag()), sine(value.imag()));
}

std::string Calculator::format(const Value& value) const
{
    if (!value.isMatrix())
        return formatPart(value.number().real()) + formatImaginary(value.number());
    const Matrix& matrix = state_.matrices[value.matrix()];
    return std::format("{}{} {} x {}", matrixName(value.matrix()), matrix.isDecomposed() ? "--" : " ", matrix.rows(), matrix.columns());
}

std::string Calculator::formatFully(const Value& value)
{
    return formatNumber(value);
}

std::string Calculator::levelName(std::size_t level)
{
    constexpr std::string_view Names = "XYZT";
    return level <= Names.size() ? std::string(1, Names[level - 1]) : std::to_string(level);
}

std::string Calculator::formatInColumn(const Value& value) const
{
    if (value.isMatrix())
        return std::format("{:>22}", format(value));
    return std::format("{:>22}{}", formatPart(value.number().real()), formatImaginary(value.number()));
}

std::string Calculator::formatImaginary(Number value) const
{
    if (value.imag() == 0.0)
        return {};
    return std::format(" {} {}i", value.imag() < 0.0 ? '-' : '+', formatPart(std::fabs(value.imag())));
}

std::string Calculator::formatPart(double value) const
{
    switch (display_.mode)
    {
    case Display::Mode::Fixed:       return formatFixed(value, display_.places);
    case Display::Mode::Scientific:  return formatScientific(value, display_.places);
    case Display::Mode::Engineering: return formatEngineering(value, display_.places);
    default:                         return formatNumber(value);
    }
}

double Calculator::roundToDisplay(double value) const
{
    Decimal number(value);
    if (display_.mode != Display::Mode::Standard)
        number.round((display_.mode == Display::Mode::Fixed ? number.exponent : 0) + 1 + display_.places);
    return number.value();
}

std::string Calculator::memoryList() const
{
    std::string text;
    for (int i = 0; i < static_cast<int>(state_.registers.size()); ++i)
    {
        if (state_.registers[i] == 0.0)
            continue;
        if (text.empty())
            text += "Registers\n";
        text += std::format("{:>4}: {}\n", registerName(i), formatInColumn(state_.registers[i]));
    }

    std::string matrices;
    for (int matrix = 0; matrix < MatrixCount; ++matrix)
    {
        if (!state_.matrices[matrix].isEmpty())
            matrices += std::format("  {}\n{}", format(Value::ofMatrix(matrix)), matrixText(matrix));
    }
    if (state_.resultMatrix != 0)
        matrices += std::format("  Results go to {}\n", matrixName(state_.resultMatrix));
    if (!matrices.empty())
        text += "Matrices\n" + matrices;

    // Something else may have been stored in the registers of the sums.
    const auto isReal = [](const Value& value) { return !value.isMatrix() && value.number().imag() == 0.0; };
    if (state_.firstSum != 0 && std::ranges::all_of(std::span(state_.registers).subspan(state_.firstSum, 6), isReal))
    {
        const Sums total = sums();
        text += std::format("Statistics, in registers {} to {}\n", state_.firstSum, state_.firstSum + 5);
        const auto line = [&](std::string_view name, double value)
        {
            text += std::format("  {:<11}{:>15}\n", name, format(value));
        };
        line("points", total.n);
        line("sum x", total.x);
        line("sum x^2", total.xx);
        if (!state_.singles)
        {
            line("sum y", total.y);
            line("sum y^2", total.yy);
            line("sum xy", total.xy);
        }
    }

    std::string flags;
    for (int i = 0; i < 10; ++i)
        flags += flag(i) ? std::format(" {}", i) : "";
    if (!flags.empty())
        text += "Flags that are set\n " + flags + '\n';

    if (state_.loan != Loan{})
    {
        text += "Loans and savings\n";
        for (const FinancialValue& financial : FinancialValues)
            text += std::format("{:>5}: {:>21}\n", financial.name, format(state_.loan.*financial.value));
        if (state_.loan.payAtStart)
            text += "  payments at the start of each period (beg)\n";
        if (state_.loan.compoundOddPeriod)
            text += "  compound interest for a part period (oddcomp)\n";
    }
    if (!state_.cashFlows.empty())
        text += "Cash flows\n";
    for (std::size_t i = 0; i < state_.cashFlows.size(); ++i)
        text += std::format("  {}\n", formatCashFlow(i));

    return text + programList();
}

std::string Calculator::registerName(int index)
{
    if (index >= NumberedRegisters)
        return argumentName({ Argument::Kind::Letter, index - NumberedRegisters });
    return index < 20 ? argumentName({ Argument::Kind::Number, index }) : std::to_string(index);
}

std::map<std::string, std::string> Calculator::stored() const
{
    std::map<std::string, std::string> items;
    for (int i = 0; i < static_cast<int>(state_.registers.size()); ++i)
    {
        const Value& value = state_.registers[i];
        if (value == 0.0)
            continue;
        // With every digit, and as it would be typed: 3 or 3 4 i.
        std::string& text = items["register " + registerName(i)];
        if (value.isMatrix())
        {
            text = argumentName({ Argument::Kind::Matrix, value.matrix() });
            continue;
        }
        text = std::format("{}", value.number().real());
        if (value.number().imag() != 0.0)
            text += std::format(" {} i", value.number().imag());
    }
    for (int matrix = 0; matrix < MatrixCount; ++matrix)
    {
        if (!state_.matrices[matrix].isEmpty())
            items[argumentName({ Argument::Kind::Matrix, matrix })] = storedMatrix(state_.matrices[matrix]);
    }
    if (state_.resultMatrix != 0)
        items["result matrix"] = argumentName({ Argument::Kind::Letter, state_.resultMatrix });
    items["program 15c"] = programText(*state_.scientific.lines);
    items["program 12c"] = programText(*state_.financial.lines);
    return items;
}

std::vector<std::string> Calculator::restore(const std::map<std::string, std::string>& items)
{
    std::vector<std::string> unknown;
    std::map<char, Lines> oldPrograms;
    const auto readRegister = [&](std::string_view name, std::string_view text)
    {
        int index = 0;
        while (index < static_cast<int>(state_.registers.size()) && registerName(index) != name)
            ++index;
        if (index == static_cast<int>(state_.registers.size()))
            return false;
        if (const std::optional<int> matrix = readMatrixName(text))
        {
            state_.registers[index] = Value::ofMatrix(*matrix);
            return true;
        }
        const std::vector<Token> tokens = split(text, Model::Scientific, false);
        const auto isNumber = [](const Token& token) { return token.kind == Token::Kind::Number; };
        const bool isComplex = tokens.size() == 3 && tokens[2].command == find("i");
        if ((tokens.size() != 1 && !isComplex) || !isNumber(tokens[0]) || (isComplex && !isNumber(tokens[1])))
            return false;
        state_.registers[index] = Number(tokens[0].value, isComplex ? tokens[1].value : 0.0);
        return true;
    };
    const auto readLines = [&](std::string_view text, Model model, ProgramMemory& memory)
    {
        Lines lines;
        if (!readProgram(text, model, lines))
            return false;
        memory = { std::make_shared<const Lines>(std::move(lines)) };
        return true;
    };

    for (const auto& [item, text] : items)
    {
        const std::string_view name = item;
        constexpr std::string_view RegisterItem = "register ";
        constexpr std::string_view ProgramItem = "program ";
        bool understood = false;
        if (name.starts_with(RegisterItem))
            understood = readRegister(name.substr(RegisterItem.size()), text);
        else if (const std::optional<int> matrix = readMatrixName(name))
            understood = readMatrix(text, state_.matrices[*matrix]);
        else if (name == "result matrix" && text.size() == 1 && isMatrixLetter(text.front()))
        {
            state_.resultMatrix = text.front() - 'a';
            understood = true;
        }
        else if (name == "program 15c")
            understood = readLines(text, Model::Scientific, state_.scientific);
        else if (name == "program 12c")
            understood = readLines(text, Model::Financial, state_.financial);
        else if (name.starts_with(ProgramItem) && name.size() == ProgramItem.size() + 1 && (isLetter(name.back()) || isDigit(name.back())))
        {
            // From CCalc 1.3 or earlier.
            Lines lines;
            understood = readProgram(text, Model::Scientific, lines);
            if (understood)
                oldPrograms[name.back()] = std::move(lines);
        }
        if (!understood)
            unknown.push_back(item);
    }
    if (!items.contains("program 15c") && !oldPrograms.empty())
        state_.scientific = { std::make_shared<const Lines>(convertPrograms(oldPrograms)) };
    undo_ = state_;  // so that undo does not take it away
    return unknown;
}

std::string Calculator::commandHelp()
{
    std::string text;
    std::string_view group;
    bool leftColumn = true;

    for (const Command& command : commands())
    {
        if (command.group != group)
        {
            if (!leftColumn)
                text += '\n';
            group = command.group;
            text += std::format("{}\n", group);
            leftColumn = true;
        }

        std::string names(command.name);
        if (!command.alias.empty())
            names += std::format(", {}", command.alias);
        using enum Command::Takes;
        switch (command.takes())
        {
        case Nothing: break;
        case Digit: case DigitOrIndex: names += " n"; break;
        case Register: case RegisterOrRandom: case RegisterOrMore: names += " r"; break;
        case MatrixName: case MatrixOrIndex: case MatrixElement: names += " m"; break;
        default: names += " p"; break;
        }
        text += leftColumn
            ? std::format("  {:<11}{:<27}", names, command.help)
            : std::format("{:<11}{}\n", names, command.help);
        leftColumn = !leftColumn;
    }
    if (!leftColumn)
        text += '\n';
    return text;
}
