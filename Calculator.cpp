#include "Calculator.h"
#include "Numerics.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <format>
#include <limits>
#include <numbers>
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
    constexpr int MaxDepth = 100;  // of programs running other programs
    constexpr std::size_t MaxStack = 100'000;

    // Something wrong with how a program runs, such as never finishing. Unlike other
    // errors, solve does not work around it.
    class ProgramError : public CalcError
    {
    public:
        using CalcError::CalcError;
    };

    bool isDigit(char c) { return c >= '0' && c <= '9'; }
    bool isLetter(char c) { return c >= 'a' && c <= 'z'; }
    bool isSpace(char c) { return c == ' ' || c == '\t'; }

    // The name of a register, from its place in the array of them.
    char registerName(std::size_t index) { return static_cast<char>(index < 10 ? '0' + index : 'a' + (index - 10)); }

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

    // As the argument of a command, they are A, B and so on. Typed letters are never capitals.
    const FinancialValue* financialValue(char argument)
    {
        const std::size_t index = argument - 'A';
        return argument >= 'A' && index < std::size(FinancialValues) ? &FinancialValues[index] : nullptr;
    }

    std::string argumentName(char argument)
    {
        const FinancialValue* const financial = financialValue(argument);
        return financial ? std::string(financial->longName) : std::string(1, argument);
    }

    bool isStartOfLongName(std::string_view word)
    {
        return std::ranges::any_of(FinancialValues, [&](const FinancialValue& financial) { return financial.longName.starts_with(word); });
    }

    // To 15 significant digits, which is as many as a double can be relied on for.
    std::string formatNumber(double value)
    {
        return std::format("{:.15g}", value);
    }

    // Without spaces, so that 3+4i stands out as one number among others.
    std::string formatNumber(Number value)
    {
        if (value.imag() == 0.0)
            return formatNumber(value.real());
        return std::format("{}{}{}i", formatNumber(value.real()), value.imag() < 0.0 ? "" : "+", formatNumber(value.imag()));
    }

    double requireReal(Number value)
    {
        if (value.imag() != 0.0)
            throw CalcError("does not work with complex numbers");
        return value.real();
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

    // Puts a variable back to what it was at the end of the block.
    class Restored
    {
    public:
        explicit Restored(int& variable) : variable_(variable), before_(variable) {}
        ~Restored() { variable_ = before_; }
        Restored(const Restored&) = delete;
        Restored& operator=(const Restored&) = delete;

    private:
        int& variable_;
        int before_;
    };
}

// One entry in the command table. To add a function, add a line to commands().
struct Calculator::Command
{
    // What must follow the name, as in "fix 2" and "sto a".
    enum class Argument { None, Digit, Register, Program };

    using Unary = double (*)(double x);
    using Binary = double (*)(double y, double x);  // x is level 1, y is level 2
    using Dependent = double (*)(const Calculator&, double x);  // depends on a setting or on stored data

    // Functions that also take complex numbers. One lambda with auto parameters can
    // serve as both. The real one gives NaN where the answer is complex.
    struct ComplexUnary
    {
        double (*real)(double x);
        Number (*complex)(Number x);

        template <typename Both>
            requires std::convertible_to<Both, double (*)(double)> && std::convertible_to<Both, Number (*)(Number)>
        constexpr ComplexUnary(Both both) : real(both), complex(both) {}
        constexpr ComplexUnary(double (*real)(double), Number (*complex)(Number)) : real(real), complex(complex) {}
    };
    struct ComplexBinary
    {
        double (*real)(double y, double x);
        Number (*complex)(Number y, Number x);

        template <typename Both>
            requires std::convertible_to<Both, double (*)(double, double)> && std::convertible_to<Both, Number (*)(Number, Number)>
        constexpr ComplexBinary(Both both) : real(both), complex(both) {}
    };
    struct Trigonometric
    {
        Dependent inAngleMode;
        ComplexUnary inRadians;  // for complex mode, as on the HP-15C
    };
    struct EachPart  // works on the real and imaginary parts separately
    {
        Dependent run;
    };
    struct ComplexEntry  // gives a complex number, and so turns on complex mode
    {
        std::size_t arity;
        Number (*run)(Number y, Number x);
    };

    struct Conversion  // turns levels 2 and 1 into two other values, or the parts of a complex number
    {
        std::pair<double, double> (*run)(const Calculator&, double y, double x);
        std::string_view level2;  // what the results are
        std::string_view level1;
        Number (*complex)(const Calculator&, Number x);
        std::string_view parts;  // what the real and imaginary parts of the result are
    };
    struct Action  // rearranges the stack, changes a setting or stores something
    {
        std::size_t arity;
        void (*run)(Calculator&);
    };
    struct Report  // gives one or more results, each with its own note
    {
        std::size_t arity;
        void (*run)(Calculator&, const std::string& origin);
    };
    struct ArgumentAction
    {
        Argument argument;
        std::size_t arity;
        void (*run)(Calculator&, char argument, const std::string& origin);
    };
    struct ProgramStart {};  // inside a program, a place to jump to
    struct ProgramEnd {};
    struct Jump {};
    struct Call {};   // runs a program
    struct Pause {};  // stops a program, or goes on with it from the prompt
    struct Test  // the program's next step runs only if this is true
    {
        Argument argument;
        std::size_t arity;
        bool (*isTrue)(Calculator&, char argument);
    };

    std::string_view group;
    std::string_view name;
    std::string_view alias;
    std::string_view help;
    std::variant<double, Unary, Binary, Dependent, ComplexUnary, ComplexBinary, Trigonometric, EachPart, ComplexEntry, Conversion, Action, Report, ArgumentAction, ProgramStart, ProgramEnd, Jump, Call, Pause, Test> operation;  // a double is a constant

    template <typename Kind>
    bool is() const { return std::holds_alternative<Kind>(operation); }

    std::size_t arity(bool complexMode) const
    {
        if (const auto* action = std::get_if<Action>(&operation))
            return action->arity;
        if (const auto* report = std::get_if<Report>(&operation))
            return report->arity;
        if (const auto* entry = std::get_if<ComplexEntry>(&operation))
            return entry->arity;
        if (const auto* action = std::get_if<ArgumentAction>(&operation))
            return action->arity;
        if (const auto* test = std::get_if<Test>(&operation))
            return test->arity;
        if (is<Conversion>())
            return complexMode ? 1 : 2;
        if (is<Binary>() || is<ComplexBinary>())
            return 2;
        return is<Unary>() || is<Dependent>() || is<ComplexUnary>() || is<Trigonometric>() || is<EachPart>() ? 1 : 0;
    }

    Argument argument() const
    {
        if (const auto* action = std::get_if<ArgumentAction>(&operation))
            return action->argument;
        if (const auto* test = std::get_if<Test>(&operation))
            return test->argument;
        return is<ProgramStart>() || is<Jump>() || is<Call>() ? Argument::Program : Argument::None;
    }
};

namespace
{
    template <typename Kind>
    bool isA(const Calculator::Token& token)
    {
        return token.command && token.command->is<Kind>();
    }

    // Finds the rtn that ends a program, given where its steps start. A rtn straight
    // after a test does not end it: it only returns early if the test is true.
    using TokenIterator = std::vector<Calculator::Token>::const_iterator;
    TokenIterator endOfProgram(TokenIterator first, TokenIterator last)
    {
        for (auto token = first; token != last; ++token)
        {
            if (isA<Calculator::Command::ProgramEnd>(*token)
                && (token == first || !isA<Calculator::Command::Test>(*(token - 1))))
                return token;
        }
        return last;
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
    using Test = Command::Test;
    using enum Command::Argument;

    static constexpr Command table[] = {
        { "Arithmetic", "+", "", "y + x", ComplexBinary{ [](auto y, auto x) { return y + x; } } },
        { "Arithmetic", "-", "", "y - x", ComplexBinary{ [](auto y, auto x) { return y - x; } } },
        { "Arithmetic", "*", "", "y * x", ComplexBinary{ [](auto y, auto x) { return y * x; } } },
        { "Arithmetic", "/", "", "y / x", ComplexBinary{ [](auto y, auto x) { return divide(y, x); } } },
        { "Arithmetic", "%", "", "x percent of y", [](double y, double x) { return y * x / 100.0; } },
        { "Arithmetic", "delta%", "d%", "percent change, y to x", [](double y, double x) { return divide(x - y, y) * 100.0; } },
        { "Arithmetic", "total%", "t%", "x as a percent of y", [](double y, double x) { return divide(x, y) * 100.0; } },
        { "Arithmetic", "mod", "", "remainder of y / x", [](double y, double x) { return modulo(y, x); } },
        { "Arithmetic", "chs", "neg", "change sign", ComplexUnary{ [](auto x) { return -x; } } },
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

        { "Angles and time", "deg", "", "work in degrees", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Degrees; } } },
        { "Angles and time", "rad", "", "work in radians", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Radians; } } },
        { "Angles and time", "todeg", "", "radians to degrees", [](double x) { return x * DegreesPerRadian; } },
        { "Angles and time", "torad", "", "degrees to radians", [](double x) { return x / DegreesPerRadian; } },
        { "Angles and time", "topolar", "", "y, x to angle, radius", Conversion{ [](const Calculator& c, double y, double x) { return std::pair(c.fromRadians(std::atan2(y, x)), std::hypot(x, y)); }, "angle", "radius", [](const Calculator& c, Number x) { return c.toPolar(x); }, "radius, angle" } },
        { "Angles and time", "torect", "", "angle, radius to y, x", Conversion{ [](const Calculator& c, double y, double x) { return std::pair(x * c.sine(y), x * c.cosine(y)); }, "y", "x", [](const Calculator& c, Number x) { return c.toRectangular(x); }, "x, y" } },
        { "Angles and time", "tohms", "", "hours to h.mmss", [](double x) { return toHoursMinutesSeconds(x); } },
        { "Angles and time", "fromhms", "", "h.mmss to hours", [](double x) { return fromHoursMinutesSeconds(x); } },
        { "Angles and time", "grad", "", "work in gradians", Action{ 0, [](Calculator& c) { c.angleMode_ = AngleMode::Gradians; } } },

        { "Rounding", "round", "", "nearest whole number", EachPart{ [](const Calculator&, double x) { return std::round(x); } } },
        { "Rounding", "floor", "", "round down", EachPart{ [](const Calculator&, double x) { return std::floor(x); } } },
        { "Rounding", "int", "", "whole part", EachPart{ [](const Calculator&, double x) { return std::trunc(x); } } },
        { "Rounding", "ceil", "", "round up", EachPart{ [](const Calculator&, double x) { return std::ceil(x); } } },
        { "Rounding", "frac", "", "fractional part", EachPart{ [](const Calculator&, double x) { return x - std::trunc(x); } } },
        { "Rounding", "rnd", "", "round to what is shown", EachPart{ [](const Calculator& c, double x) { return c.roundToDisplay(x); } } },

        { "Constants", "pi", "", "3.14159...", std::numbers::pi },
        { "Constants", "e", "", "2.71828...", std::numbers::e },

        { "Complex numbers", "i", "", "y + xi: 3 4 i is 3 + 4i", ComplexEntry{ 2, [](Number y, Number x) { return Number(requireReal(y), requireReal(x)); } } },
        { "Complex numbers", "re<>im", "", "exchange the two parts", ComplexEntry{ 1, [](Number, Number x) { return Number(x.imag(), x.real()); } } },
        { "Complex numbers", "re", "", "real part", ComplexUnary{ [](double x) { return x; }, [](Number x) { return Number(x.real()); } } },
        { "Complex numbers", "im", "", "imaginary part", ComplexUnary{ [](double) { return 0.0; }, [](Number x) { return Number(x.imag()); } } },
        { "Complex numbers", "conj", "", "change the sign of im", ComplexUnary{ [](double x) { return x; }, [](Number x) { return std::conj(x); } } },
        { "Complex numbers", "complex", "", "allow complex answers", Action{ 0, [](Calculator& c) { c.state_.complexMode = true; } } },
        { "Complex numbers", "real", "", "real numbers only", Action{ 0, [](Calculator& c) { c.leaveComplexMode(); } } },

        { "Stack", "dup", "", "copy level 1", Action{ 1, [](Calculator& c) { const Entry top = c.state_.stack.back(); c.push(top.value, top.origin); } } },
        { "Stack", "drop", "", "remove level 1", Action{ 1, [](Calculator& c) { c.pop(); } } },
        { "Stack", "swap", "", "exchange levels 1 and 2", Action{ 2, [](Calculator& c) { std::iter_swap(c.state_.stack.end() - 1, c.state_.stack.end() - 2); } } },
        { "Stack", "last", "lstx", "x of the last calculation", Action{ 0, [](Calculator& c) { c.push(c.state_.lastX, "last"); } } },
        { "Stack", "roll", "", "level 1 to the far end", Action{ 1, [](Calculator& c) { std::rotate(c.state_.stack.begin(), c.state_.stack.end() - 1, c.state_.stack.end()); } } },
        { "Stack", "unroll", "", "the far end to level 1", Action{ 1, [](Calculator& c) { std::rotate(c.state_.stack.begin(), c.state_.stack.begin() + 1, c.state_.stack.end()); } } },
        { "Stack", "clear", "clr", "empty the stack", Action{ 0, [](Calculator& c) { c.state_.stack.clear(); } } },
        { "Stack", "undo", "", "undo the last line", Action{ 0, [](Calculator& c)
        {
            c.reportLoan_ = c.state_.loan != c.undo_.loan;
            c.reportCashFlow_ = c.state_.cashFlows != c.undo_.cashFlows;
            c.reportWaiting_ = true;
            c.state_ = c.undo_;
        } } },

        { "Display", "fix", "", "n decimal places", WithArgument{ Digit, 0, [](Calculator& c, char n, const std::string&) { c.display_ = { Display::Mode::Fixed, n - '0' }; } } },
        { "Display", "sci", "", "scientific, n decimal places", WithArgument{ Digit, 0, [](Calculator& c, char n, const std::string&) { c.display_ = { Display::Mode::Scientific, n - '0' }; } } },
        { "Display", "eng", "", "exponent a multiple of 3", WithArgument{ Digit, 0, [](Calculator& c, char n, const std::string&) { c.display_ = { Display::Mode::Engineering, n - '0' }; } } },
        { "Display", "std", "all", "as many digits as needed", Action{ 0, [](Calculator& c) { c.display_ = {}; } } },

        { "Registers", "sto", "", "store x in r", WithArgument{ Register, 1, [](Calculator& c, char r, const std::string&) { c.store(r, c.state_.stack.back().value); } } },
        { "Registers", "rcl", "", "recall r", WithArgument{ Register, 0, [](Calculator& c, char r, const std::string& origin) { c.push(c.recall(r), origin); } } },
        { "Registers", "sto+", "", "add x to r", WithArgument{ Register, 1, [](Calculator& c, char r, const std::string&) { c.store(r, c.recall(r) + c.state_.stack.back().value); } } },
        { "Registers", "sto-", "", "subtract x from r", WithArgument{ Register, 1, [](Calculator& c, char r, const std::string&) { c.store(r, c.recall(r) - c.state_.stack.back().value); } } },
        { "Registers", "sto*", "", "multiply r by x", WithArgument{ Register, 1, [](Calculator& c, char r, const std::string&) { c.store(r, c.recall(r) * c.state_.stack.back().value); } } },
        { "Registers", "sto/", "", "divide r by x", WithArgument{ Register, 1, [](Calculator& c, char r, const std::string&) { c.store(r, divide(c.recall(r), c.state_.stack.back().value)); } } },
        { "Registers", "regclear", "", "set all registers to 0", Action{ 0, [](Calculator& c) { c.state_.registers = {}; } } },

        { "Statistics", "sum+", "", "add the pair y, x", Action{ 2, [](Calculator& c) { c.addPoint(true); } } },
        { "Statistics", "sum-", "", "remove the pair y, x", Action{ 2, [](Calculator& c) { c.removePoint(true); } } },
        { "Statistics", "sumx+", "", "add x alone", Action{ 1, [](Calculator& c) { c.addPoint(false); } } },
        { "Statistics", "sumx-", "", "remove x alone", Action{ 1, [](Calculator& c) { c.removePoint(false); } } },
        { "Statistics", "mean", "", "averages of y and x", Action{ 0, [](Calculator& c) { c.pushMeans(); } } },
        { "Statistics", "sdev", "", "sample standard deviations", Action{ 0, [](Calculator& c) { c.pushDeviations(); } } },
        { "Statistics", "linreg", "lr", "slope, intercept of line", Action{ 0, [](Calculator& c) { c.pushLine(); } } },
        { "Statistics", "est", "", "y on that line at x", [](const Calculator& c, double x) { return c.estimate(x); } },
        { "Statistics", "corr", "", "correlation, -1 to 1", Action{ 0, [](Calculator& c) { c.push(c.correlation(), "corr"); } } },
        { "Statistics", "sumclear", "", "remove all the data", Action{ 0, [](Calculator& c) { c.state_.data.clear(); } } },

        { "Probability", "comb", "", "ways to pick x out of y", [](double y, double x) { return combinations(y, x); } },
        { "Probability", "perm", "", "the same, if order matters", [](double y, double x) { return permutations(y, x); } },
        { "Probability", "rand", "", "random, from 0 up to 1", Action{ 0, [](Calculator& c) { c.push(static_cast<double>(c.random_() >> 11) * 0x1p-53, "rand"); } } },
        { "Probability", "seed", "", "restart rand from x", Action{ 1, [](Calculator& c) { c.random_.seed(std::bit_cast<std::uint64_t>(c.popReal())); } } },

        { "Loans and savings", "n", "nper", "number of payments", Action{ 0, [](Calculator& c) { c.storeOrSolve(0); } } },
        { "Loans and savings", "i%", "rate", "interest % per period", Action{ 0, [](Calculator& c) { c.storeOrSolve(1); } } },
        { "Loans and savings", "pv", "", "present value, or loan", Action{ 0, [](Calculator& c) { c.storeOrSolve(2); } } },
        { "Loans and savings", "pmt", "", "each payment", Action{ 0, [](Calculator& c) { c.storeOrSolve(3); } } },
        { "Loans and savings", "fv", "", "future value", Action{ 0, [](Calculator& c) { c.storeOrSolve(4); } } },
        { "Loans and savings", "finclear", "", "clear all of these", Action{ 0, [](Calculator& c) { c.clearFinancial(); } } },
        { "Loans and savings", "years", "", "store x years as months", Action{ 1, [](Calculator& c) { c.storeFinancial(&Loan::n, [](double x) { return x * 12.0; }); } } },
        { "Loans and savings", "apr", "", "store x% a year / 12", Action{ 1, [](Calculator& c) { c.storeFinancial(&Loan::i, [](double x) { return x / 12.0; }); } } },
        { "Loans and savings", "beg", "", "pay as each period starts", Action{ 0, [](Calculator& c) { c.setPayAtStart(true); } } },
        { "Loans and savings", "end", "", "pay as each period ends", Action{ 0, [](Calculator& c) { c.setPayAtStart(false); } } },
        { "Loans and savings", "amort", "", "split up x payments", Report{ 1, [](Calculator& c, const std::string& origin) { c.amortize(origin); } } },
        { "Loans and savings", "dayint", "", "simple interest, n days", Report{ 0, [](Calculator& c, const std::string& origin) { c.pushSimpleInterest(origin); } } },
        { "Loans and savings", "oddsimp", "", "simple for a part period", Action{ 0, [](Calculator& c) { c.setCompoundOddPeriod(false); } } },
        { "Loans and savings", "oddcomp", "", "compound for a part period", Action{ 0, [](Calculator& c) { c.setCompoundOddPeriod(true); } } },

        { "Cash flows", "cf0", "", "start a list with x", Action{ 1, [](Calculator& c) { c.addCashFlow(true); } } },
        { "Cash flows", "cfj", "", "add the next one", Action{ 1, [](Calculator& c) { c.addCashFlow(false); } } },
        { "Cash flows", "nj", "", "it comes x times in a row", Action{ 1, [](Calculator& c) { c.repeatCashFlow(); } } },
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
        { "Programs", "gsb", "run", "run program p", Command::Call{} },
        { "Programs", "solve", "", "where p gives 0, near y, x", WithArgument{ Program, 2, [](Calculator& c, char p, const std::string& origin) { c.solve(p, origin); } } },
        { "Programs", "area", "", "integral of p, y to x", WithArgument{ Program, 2, [](Calculator& c, char p, const std::string& origin) { c.integrateProgram(p, origin); } } },
        { "Programs", "r/s", "", "stop a program, or go on", Command::Pause{} },

        { "Tests and loops", "x=0?", "", "next step only if x = 0", Test{ None, 1, [](Calculator& c, char) { return c.isZero(); } } },
        { "Tests and loops", "x!=0?", "", "if x is not 0", Test{ None, 1, [](Calculator& c, char) { return !c.isZero(); } } },
        { "Tests and loops", "x<0?", "", "if x < 0", Test{ None, 1, [](Calculator& c, char) { return c.compareWithZero() < 0; } } },
        { "Tests and loops", "x<=0?", "", "if x <= 0", Test{ None, 1, [](Calculator& c, char) { return c.compareWithZero() <= 0; } } },
        { "Tests and loops", "x>0?", "", "if x > 0", Test{ None, 1, [](Calculator& c, char) { return c.compareWithZero() > 0; } } },
        { "Tests and loops", "x>=0?", "", "if x >= 0", Test{ None, 1, [](Calculator& c, char) { return c.compareWithZero() >= 0; } } },
        { "Tests and loops", "x=y?", "", "if x = y", Test{ None, 2, [](Calculator& c, char) { return c.isSameAsY(); } } },
        { "Tests and loops", "x!=y?", "", "if x is not y", Test{ None, 2, [](Calculator& c, char) { return !c.isSameAsY(); } } },
        { "Tests and loops", "x<y?", "", "if x < y", Test{ None, 2, [](Calculator& c, char) { return c.compareWithY() < 0; } } },
        { "Tests and loops", "x<=y?", "", "if x <= y", Test{ None, 2, [](Calculator& c, char) { return c.compareWithY() <= 0; } } },
        { "Tests and loops", "x>y?", "", "if x > y", Test{ None, 2, [](Calculator& c, char) { return c.compareWithY() > 0; } } },
        { "Tests and loops", "x>=y?", "", "if x >= y", Test{ None, 2, [](Calculator& c, char) { return c.compareWithY() >= 0; } } },
        { "Tests and loops", "dse", "", "count r down, skip at end", Test{ Register, 0, [](Calculator& c, char r) { return c.count(r, -1); } } },
        { "Tests and loops", "isg", "", "count r up, skip at end", Test{ Register, 0, [](Calculator& c, char r) { return c.count(r, 1); } } },
        { "Tests and loops", "gto", "", "go to lbl p", Command::Jump{} },
    };
    return table;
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

std::vector<Calculator::Token> Calculator::tokenize(std::string_view line)
{
    using Kind = Token::Kind;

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
            const auto [end, error] = std::from_chars(begin, line.data() + line.size(), token.value);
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
                const std::string_view text = line.substr(pos);
                if (text == "." || text == "-.")
                    token.kind = Kind::Unfinished;
            }
            else
            {
                token.kind = Kind::Number;
            }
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
                if (command && command->argument() != Command::Argument::None)
                {
                    token.command = command;
                    token.length = letters;
                }
            }

            if (token.command)
            {
                const bool isConstant = token.command->is<double>();
                token.kind = isConstant ? Kind::Constant : isName ? Kind::Function : Kind::Operator;
                if (token.command->argument() != Command::Argument::None)
                    readArgument(line, token);
            }
            else
            {
                token.error = std::format("unknown command '{}' (type help for a list)", name);
                if (pos + token.length == line.size() && !suggestions(name).empty())
                    token.kind = Kind::Unfinished;
            }
        }

        pos += token.length;
        tokens.push_back(std::move(token));
    }

    checkPrograms(tokens);
    return tokens;
}

// Reads the digit or letter after a name such as fix or sto, and makes it part of the token.
void Calculator::readArgument(std::string_view line, Token& token)
{
    const auto at = [&](std::size_t i) { return i < line.size() ? line[i] : '\0'; };

    std::size_t begin = token.begin + token.length;
    while (isSpace(at(begin)))
        ++begin;
    std::size_t end = begin;
    while (isLetter(at(end)) || isDigit(at(end)) || at(end) == '.')
        ++end;

    const Command::Argument kind = token.command->argument();
    const std::string_view word = line.substr(begin, end - begin);
    if (kind == Command::Argument::Register)
    {
        const auto named = std::ranges::find(FinancialValues, word, &FinancialValue::longName);
        if (named != std::end(FinancialValues))
        {
            token.argument = static_cast<char>('A' + (named - FinancialValues));
            token.length = end - token.begin;
            return;
        }
    }

    const bool letterAllowed = kind != Command::Argument::Digit;
    if (end - begin == 1 && (isDigit(at(begin)) || (letterAllowed && isLetter(at(begin)))))
    {
        token.argument = at(begin);
        token.length = end - token.begin;
        return;
    }

    const std::string_view name = token.command->name;
    if (kind == Command::Argument::Digit)
        token.error = std::format("{} needs one digit after it, such as {} 2", name, name);
    else
        token.error = std::format("{} needs one digit or letter after it, such as {} a", name, name);

    const bool atEnd = begin == line.size();
    const bool startsLongName = kind == Command::Argument::Register && end == line.size() && isStartOfLongName(word);
    token.kind = atEnd || startsLongName ? Token::Kind::Unfinished : Token::Kind::Invalid;
    if (!atEnd)
        token.length = std::max(end, begin + 1) - token.begin;
}

// Marks anything out of place in or around a program.
void Calculator::checkPrograms(std::vector<Token>& tokens)
{
    std::string labels;  // of the program being read, starting with its own name
    const Token* previous = nullptr;
    for (Token& token : tokens)
    {
        const bool afterTest = previous && previous->error.empty() && isA<Command::Test>(*previous);
        previous = &token;
        if (!token.command || !token.error.empty())
            continue;

        const bool inProgram = !labels.empty();
        if (isA<Command::ProgramStart>(token))
        {
            if (labels.find(token.argument) != std::string::npos)
                token.error = std::format("lbl {}: this program already has a lbl {}", token.argument, token.argument);
            labels += token.argument;
        }
        else if (isA<Command::ProgramEnd>(token))
        {
            if (!inProgram)
                token.error = "rtn: only ends a program that starts with lbl";
            if (!afterTest)
                labels.clear();
        }
        else if (isA<Command::Test>(token) || isA<Command::Jump>(token))
        {
            if (!inProgram)
                token.error = std::format("{}: only works inside a program", token.command->name);
        }
        else if (inProgram && token.command->name == "undo")
        {
            token.error = "undo: cannot be part of a program";
        }
        if (!token.error.empty())
            token.kind = Token::Kind::Invalid;
    }

    if (tokens.empty() || !tokens.back().error.empty())
        return;
    Token& last = tokens.back();
    if (isA<Command::ProgramStart>(last) && labels.size() == 1)
    {
        last.kind = Token::Kind::Unfinished;
        last.error = std::format("lbl {} needs its steps on the same line, such as lbl {} sq 2 - rtn", last.argument, last.argument);
    }
    else if (isA<Command::Test>(last))
    {
        // It keeps its kind, as the name itself is right.
        last.error = std::format("{} needs a step after it, to run if it is true", last.command->name);
    }
}

bool Calculator::readyToRun(std::string_view line)
{
    const std::vector<Token> tokens = tokenize(line);
    if (tokens.empty() || !std::ranges::all_of(tokens, &std::string::empty, &Token::error))
        return false;

    for (auto token = tokens.begin(); token != tokens.end(); ++token)
    {
        if (!isA<Command::ProgramStart>(*token))
            continue;
        token = endOfProgram(token + 1, tokens.end());
        if (token == tokens.end())
            return false;
    }

    const Token& last = tokens.back();
    if (!last.command)
        return false;
    if (last.begin + last.length < line.size())
        return true;  // followed by a space
    if (last.command->argument() == Command::Argument::Register && isStartOfLongName({ &last.argument, 1 }))
        return false;  // "sto p" could become "sto pv"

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

void Calculator::evaluate(std::string_view line)
{
    const std::vector<Token> tokens = tokenize(line);
    for (const Token& token : tokens)
    {
        if (!token.error.empty())
            throw CalcError(token.error);
    }

    const State before = state_;
    const auto rememberForUndo = [&]
    {
        if (state_ != before)
            undo_ = before;
    };

    reportWaiting_ = false;
    reportLoan_ = false;
    reportCashFlow_ = false;
    steps_ = 0;
    deadline_ = std::chrono::steady_clock::now() + MaxTime;
    try
    {
        for (auto token = tokens.begin(); token != tokens.end(); ++token)
        {
            if (!isA<Command::ProgramStart>(*token))
            {
                step(*token);
                continue;
            }

            // Keep the steps up to rtn, or up to the end of the line, for later.
            const auto first = token + 1;
            const auto last = endOfProgram(first, tokens.end());
            if (first == last)
                programs_.erase(token->argument);
            else
                programs_[token->argument] = std::make_shared<const Program>(std::vector<Token>(first, last), std::string(line.substr(first->begin, (last - 1)->begin + (last - 1)->length - first->begin)));
            if (last == tokens.end())
                break;
            token = last;
        }
    }
    catch (const CalcError&)
    {
        rememberForUndo();
        throw;
    }
    rememberForUndo();
}

bool Calculator::step(const Token& token)
{
    countStep();
    if (token.command)
        return run(token);
    push(token.value);
    return true;
}

void Calculator::countStep()
{
    // Looking at the clock takes longer than many steps do, so only now and then.
    if (++steps_ % 64 == 0 && std::chrono::steady_clock::now() > deadline_)
        throw ProgramError(std::format("stopped after {} seconds, in case this would never end", MaxTime.count()));
}

bool Calculator::run(const Token& token)
{
    const Command& command = *token.command;
    const auto name = [&]
    {
        return token.argument ? std::format("{} {}", command.name, argumentName(token.argument)) : std::string(command.name);
    };

    std::vector<Entry>& stack = state_.stack;
    const std::size_t needed = command.arity(state_.complexMode);
    if (stack.size() < needed)
    {
        const bool perhapsInterest = command.name == "i";  // as it is on the HP-12C
        throw CalcError(std::format("{}: needs {} value{} on the stack{}", name(), needed, needed == 1 ? "" : "s", perhapsInterest ? " (for the interest rate, type i%)" : ""));
    }
    if (needed > 0)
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

    // An error puts back what was on the stack. If it is inside a program, whatever
    // ran the program does that.
    std::vector<Entry> before;
    const bool modeBefore = state_.complexMode;
    if (depth_ == 0)
        before = stack;
    const auto putBack = [&]
    {
        if (depth_ > 0)
            return;
        stack = before;
        state_.complexMode = modeBefore;
    };

    try
    {
        if (const auto* test = std::get_if<Command::Test>(&command.operation))
            return test->isTrue(*this, token.argument);

        if (const auto* constant = std::get_if<double>(&command.operation))
        {
            push(*constant, origin);
        }
        else if (const auto* action = std::get_if<Command::Action>(&command.operation))
        {
            action->run(*this);
        }
        else if (const auto* report = std::get_if<Command::Report>(&command.operation))
        {
            const Number x = needed > 0 ? stack.back().value : state_.lastX;
            report->run(*this, origin);
            state_.lastX = x;
        }
        else if (const auto* withArgument = std::get_if<Command::ArgumentAction>(&command.operation))
        {
            withArgument->run(*this, token.argument, origin);
        }
        else if (command.is<Command::Call>())
        {
            callProgram(token.argument);
        }
        else if (command.is<Command::Pause>())
        {
            resumeProgram();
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
                    const double result = trigonometric->inAngleMode(*this, x.real());
                    if (std::isnan(result))
                        apply(trigonometric->inRadians, x);  // complains if the answer is complex
                    push(result, origin);
                }
            }
            else if (const auto* eachPart = std::get_if<Command::EachPart>(&command.operation))
            {
                push({ eachPart->run(*this, x.real()), eachPart->run(*this, x.imag()) }, origin);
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
                    const auto [level2, level1] = conversion.run(*this, popReal(), x.real());
                    push(level2, std::format("{} ({})", origin, conversion.level2));
                    push(level1, std::format("{} ({})", origin, conversion.level1));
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
    catch (const CalcError& error)
    {
        putBack();
        throw CalcError(std::format("{}: {}", name(), error.what()));
    }
    return true;
}

// Only finite values ever reach the stack. A complex one turns on complex mode.
void Calculator::push(Number value, std::string origin)
{
    if (std::isinf(value.real()) || std::isinf(value.imag()))
        throw CalcError("result is infinite or too large");
    if (std::isnan(value.real()) || std::isnan(value.imag()))
        throw CalcError("not defined for this value");
    if (depth_ > 0 && state_.stack.size() >= MaxStack)
        throw ProgramError(std::format("stopped, because the program has put {} values on the stack", MaxStack));
    if (value.imag() != 0.0)
        state_.complexMode = true;
    state_.solveNext = false;
    // Adding 0 turns -0 into 0.
    state_.stack.push_back({ { value.real() + 0.0, value.imag() + 0.0 }, std::move(origin) });
}

Calculator::Number Calculator::pop()
{
    const Number value = state_.stack.back().value;
    state_.stack.pop_back();
    return value;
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
    state_.lastX = state_.lastX.real();
    for (Entry& entry : state_.stack)
    {
        if (entry.value.imag() != 0.0)
            entry = { entry.value.real(), formatNumber(entry.value) + " real" };
    }
}

Calculator::Number& Calculator::storage(char name)
{
    return state_.registers[isDigit(name) ? name - '0' : name - 'a' + 10];
}

Calculator::Number Calculator::recall(char name)
{
    const FinancialValue* const financial = financialValue(name);
    return financial ? Number(state_.loan.*financial->value) : storage(name);
}

void Calculator::store(char name, Number value)
{
    if (!std::isfinite(value.real()) || !std::isfinite(value.imag()))
        throw CalcError("result is infinite or too large");
    if (const FinancialValue* const financial = financialValue(name))
    {
        state_.loan.*financial->value = requireReal(value);
        reportLoan_ = true;
        return;
    }
    storage(name) = value;
}

bool Calculator::isZero() const
{
    return isSame(state_.stack.back().value, 0.0);
}

bool Calculator::isSameAsY() const
{
    return isSame(state_.stack.back().value, state_.stack[state_.stack.size() - 2].value);
}

int Calculator::compareWithZero() const
{
    return compare(requireReal(state_.stack.back().value), 0.0);
}

int Calculator::compareWithY() const
{
    return compare(requireReal(state_.stack.back().value), requireReal(state_.stack[state_.stack.size() - 2].value));
}

// Moves a loop counter on by one step, up or down, and returns whether the loop goes
// on. As on the HP-15C, the register holds nnnnn.xxxyy: the count, the count to end at
// and the size of the step, where 00 means 1. So 10 counts down to 0 in steps of 1.
bool Calculator::count(char name, int direction)
{
    const double value = requireReal(recall(name));
    const double control = std::floor(scaledFraction(std::fabs(value), 100000.0));  // xxxyy
    const double end = std::floor(control / 100.0);
    const double size = control - end * 100.0;
    const double next = std::trunc(value) + direction * (size == 0.0 ? 1.0 : size);
    store(name, next < 0.0 ? next - control / 100000.0 : next + control / 100000.0);
    return direction > 0 ? next <= end : next > end;
}

Calculator::DataPoint Calculator::popPoint(bool paired)
{
    if (!state_.data.empty() && state_.paired != paired)
    {
        throw CalcError(state_.paired ? "the data so far is pairs; use sum+ and sum-, or sumclear to start again"
                                      : "the data so far is single values; use sumx+ and sumx-, or sumclear to start again");
    }
    const double x = popReal();
    return { x, paired ? popReal() : 0.0 };
}

void Calculator::addPoint(bool paired)
{
    state_.data.push_back(popPoint(paired));
    state_.paired = paired;
    state_.lastX = state_.data.back().x;
}

void Calculator::removePoint(bool paired)
{
    const DataPoint point = popPoint(paired);
    const auto found = std::ranges::find(state_.data, point);
    if (found == state_.data.end())
        throw CalcError("not in the data");
    state_.data.erase(found);
    state_.lastX = point.x;
}

Calculator::Spread Calculator::spread(std::size_t pointsNeeded, bool pairsNeeded) const
{
    const auto& data = state_.data;
    if (pairsNeeded && !data.empty() && !state_.paired)
        throw CalcError("needs pairs of values, added with sum+");
    if (data.size() < pointsNeeded)
        throw CalcError(std::format("needs at least {} data point{}", pointsNeeded, pointsNeeded == 1 ? "" : "s"));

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

void Calculator::pushMeans()
{
    const Spread s = spread(1, false);
    if (state_.paired)
        push(s.meanY, "mean (y)");
    push(s.meanX, state_.paired ? "mean (x)" : "mean");
}

void Calculator::pushDeviations()
{
    const Spread s = spread(2, false);
    const double freedom = static_cast<double>(state_.data.size()) - 1.0;
    if (state_.paired)
        push(std::sqrt(s.yy / freedom), "sdev (y)");
    push(std::sqrt(s.xx / freedom), state_.paired ? "sdev (x)" : "sdev");
}

void Calculator::pushLine()
{
    const Spread s = spread(2, true);
    if (s.xx == 0.0)
        throw CalcError("all the x values are the same");
    const double slope = s.xy / s.xx;
    push(slope, "linreg (slope)");
    push(s.meanY - slope * s.meanX, "linreg (intercept)");
}

double Calculator::estimate(double x) const
{
    const Spread s = spread(2, true);
    if (s.xx == 0.0)
        throw CalcError("all the x values are the same");
    return s.meanY + s.xy / s.xx * (x - s.meanX);
}

double Calculator::correlation() const
{
    const Spread s = spread(2, true);
    if (s.xx == 0.0 || s.yy == 0.0)
        throw CalcError(std::format("all the {} values are the same", s.xx == 0.0 ? "x" : "y"));
    return std::clamp(s.xy / (std::sqrt(s.xx) * std::sqrt(s.yy)), -1.0, 1.0);
}

// What n, i%, pv, pmt and fv do. As on the HP-12C, such a command stores the number
// before it. Straight after another of them it works out its value instead, and also if
// there is no number to store.
void Calculator::storeOrSolve(std::size_t index)
{
    const FinancialValue& financial = FinancialValues[index];
    if (!state_.solveNext && !state_.stack.empty())
    {
        storeFinancial(financial.value, [](double x) { return x; });
        return;
    }
    const Answer answer = financial.solve(state_.loan);
    push(answer.value, answer.note.empty() ? std::string(financial.name) : std::format("{} ({})", financial.name, answer.note));
    state_.loan.*financial.value = answer.value;
    state_.solveNext = true;
    reportLoan_ = true;
}

void Calculator::storeFinancial(double Loan::* value, double (*convert)(double x))
{
    const double x = popReal();
    const double converted = convert(x);
    if (!std::isfinite(converted))
        throw CalcError("result is infinite or too large");
    state_.loan.*value = converted;
    state_.lastX = x;
    state_.solveNext = true;
    reportLoan_ = true;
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
    const double amount = popReal();
    if (first)
        state_.cashFlows.clear();
    else if (state_.cashFlows.empty())
        state_.cashFlows.push_back({});  // nothing is paid now
    state_.cashFlows.push_back({ amount });
    state_.lastX = amount;
    reportCashFlow_ = true;
}

void Calculator::repeatCashFlow()
{
    const double times = popReal();
    if (state_.cashFlows.empty())
        throw CalcError("needs a cash flow first, from cf0 or cfj");
    if (times < 1.0 || times != std::floor(times))
        throw CalcError("needs a whole number of times");
    state_.cashFlows.back().times = times;
    state_.lastX = times;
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

std::string Calculator::financialReport() const
{
    std::string text;
    if (reportCashFlow_ && !state_.cashFlows.empty())
        text += std::format("  cash flow {}\n", formatCashFlow(state_.cashFlows.size() - 1));
    if (reportLoan_)
    {
        for (const FinancialValue& financial : FinancialValues)
            text += std::format("  {} {}", financial.name, format(state_.loan.*financial.value));
        text += state_.loan.payAtStart ? "  beg\n" : "\n";
    }
    return text;
}

// Such as 3: 10000, 5 times.
std::string Calculator::formatCashFlow(std::size_t index) const
{
    const CashFlow& flow = state_.cashFlows[index];
    const std::string times = flow.times == 1.0 ? "" : std::format(", {} times", formatNumber(flow.times));
    return std::format("{}: {}{}", index, format(flow.amount), times);
}

std::shared_ptr<const Calculator::Program> Calculator::program(char name) const
{
    const auto found = programs_.find(name);
    if (found == programs_.end())
        throw CalcError("there is no such program");
    return found->second;
}

// Runs the last of the programs, then goes on with the one that ran it, and so on. It
// returns when none are left, or at a r/s, with the programs ready to go on from there.
void Calculator::runFrames(std::vector<Frame>& frames)
{
    const Restored depth(depth_);
    const auto deeper = [&](std::size_t programs)
    {
        depth_ += static_cast<int>(programs);
        if (depth_ > MaxDepth)
            throw ProgramError("stopped, because too many programs were running inside each other");
    };
    deeper(frames.size());

    try
    {
        while (!frames.empty())
        {
            Frame& frame = frames.back();
            const std::vector<Token>& steps = frame.program->steps;
            if (frame.next >= steps.size() || isA<Command::ProgramEnd>(steps[frame.next]))
            {
                frames.pop_back();
                --depth_;
                continue;
            }

            const Token& token = steps[frame.next++];
            if (isA<Command::ProgramStart>(token))
                continue;
            if (isA<Command::Pause>(token))
                return;

            if (isA<Command::Call>(token))
            {
                countStep();
                if (!programs_.contains(token.argument))
                    throw CalcError(std::format("gsb {}: there is no such program", token.argument));
                deeper(1);
                frames.push_back({ program(token.argument), token.argument });
            }
            else if (isA<Command::Jump>(token))
            {
                // To a label in this program, or else to the start of the program with that name.
                countStep();
                const char target = token.argument;
                const auto label = std::ranges::find_if(steps, [&](const Token& other)
                {
                    return isA<Command::ProgramStart>(other) && other.argument == target;
                });
                if (label == steps.end() && !programs_.contains(target))
                    throw CalcError(std::format("gto {}: there is no such label or program", target));
                if (label != steps.end())
                    frame.next = label - steps.begin() + 1;
                else
                    frame = { program(target), frame.name };
            }
            else if (!step(token))
            {
                ++frame.next;
            }
        }
    }
    catch (const ProgramError&)
    {
        throw;
    }
    catch (const CalcError& error)
    {
        if (frames.size() < 2)
            throw;
        throw CalcError(std::format("gsb {}: {}", frames.back().name, error.what()));
    }
}

// Starts a program from the prompt.
void Calculator::callProgram(char name)
{
    std::vector<Frame> frames{ { program(name), name } };
    runAndMark(frames, std::format("gsb {}", name));
    if (!frames.empty())
        state_.waiting = std::move(frames);
}

// Goes on with the program that is waiting. If it fails, it still waits where it was.
void Calculator::resumeProgram()
{
    if (state_.waiting.empty())
        throw CalcError("no program is waiting");
    reportWaiting_ = true;  // in case it fails
    std::vector<Frame> frames = state_.waiting;
    runAndMark(frames, "r/s");
    state_.waiting = std::move(frames);
}

void Calculator::runAndMark(std::vector<Frame>& frames, const std::string& command)
{
    const std::vector<Entry> before = state_.stack;
    runFrames(frames);
    reportWaiting_ = !frames.empty();

    // Whatever the program left is marked with the values that it used.
    const auto [used, left] = std::ranges::mismatch(before, state_.stack);
    std::string origin;
    if (before.end() - used <= 3)
    {
        for (auto entry = used; entry != before.end(); ++entry)
            origin += formatNumber(entry->value) + ' ';
    }
    origin += command;
    for (auto entry = left; entry != state_.stack.end(); ++entry)
        entry->origin = origin;
}

// What a program gives for x. As on the HP-15C, the program finds x on several
// levels of the stack, so that it can use it more than once.
double Calculator::valueOfProgram(char name, double x)
{
    struct Restore
    {
        Calculator& calculator;
        std::vector<Entry> stack;
        Number lastX;
        bool complexMode;

        ~Restore()
        {
            calculator.state_.stack = std::move(stack);
            calculator.state_.lastX = lastX;
            calculator.state_.complexMode = complexMode;
        }
    };

    const Restore restore{ *this, std::exchange(state_.stack, std::vector<Entry>(4, Entry{ x, {} })), state_.lastX, state_.complexMode };
    state_.solveNext = false;
    std::vector<Frame> frames{ { program(name), name } };
    runFrames(frames);
    if (!frames.empty())
        throw ProgramError("a program cannot stop at a r/s while solve or area is running it");
    if (state_.stack.empty())
        throw CalcError("the program leaves nothing on the stack");
    if (state_.stack.back().value.imag() != 0.0)
        throw CalcError("the program gives a complex number; end it with re or im to use one part");
    return state_.stack.back().value.real();
}

void Calculator::solve(char name, const std::string& origin)
{
    program(name);  // complain now if there is none
    const double x = popReal();
    const double y = popReal();

    std::string failure;
    const auto root = findRoot([&](double at)
    {
        try
        {
            return valueOfProgram(name, at);
        }
        catch (const ProgramError&)
        {
            throw;
        }
        catch (const CalcError& error)
        {
            if (at == x || at == y)  // one of the guesses, so worth explaining
                failure = std::format(" (at x = {}, {})", formatNumber(at), error.what());
            return NotANumber;
        }
    }, y, x);

    if (!root)
        throw CalcError("no root found" + failure);
    push(*root, origin);
    state_.lastX = x;
}

void Calculator::integrateProgram(char name, const std::string& origin)
{
    program(name);
    const double x = popReal();
    const double y = popReal();

    const auto integral = integrate([&](double at)
    {
        try
        {
            return valueOfProgram(name, at);
        }
        catch (const ProgramError&)
        {
            throw;
        }
        catch (const CalcError& error)
        {
            throw CalcError(std::format("at x = {}, {}", formatNumber(at), error.what()));
        }
    }, y, x);

    if (!integral)
        throw CalcError("cannot get an accurate answer between these limits");
    push(*integral, origin);
    state_.lastX = x;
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

std::string Calculator::format(Number value) const
{
    return formatPart(value.real()) + formatImaginary(value);
}

std::string Calculator::formatInColumn(Number value) const
{
    return std::format("{:>22}{}", formatPart(value.real()), formatImaginary(value));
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
    for (std::size_t i = 0; i < state_.registers.size(); ++i)
    {
        if (state_.registers[i] == 0.0)
            continue;
        if (text.empty())
            text += "Registers\n";
        text += std::format("{:>4}: {}\n", registerName(i), formatInColumn(state_.registers[i]));
    }

    if (!state_.data.empty())
    {
        DataPoint sum;
        DataPoint squares;
        double products = 0.0;
        for (const auto& [x, y] : state_.data)
        {
            sum = { sum.x + x, sum.y + y };
            squares = { squares.x + x * x, squares.y + y * y };
            products += x * y;
        }

        text += "Statistics\n";
        const auto line = [&](std::string_view name, const std::string& value)
        {
            text += std::format("  {:<11}{:>15}\n", name, value);
        };
        line(state_.paired ? "pairs" : "values", std::to_string(state_.data.size()));
        line("sum x", format(sum.x));
        line("sum x^2", format(squares.x));
        if (state_.paired)
        {
            line("sum y", format(sum.y));
            line("sum y^2", format(squares.y));
            line("sum xy", format(products));
        }
    }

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

    if (!programs_.empty())
        text += "Programs\n";
    for (const auto& [name, stored] : programs_)
        text += std::format("  lbl {} {} rtn\n", name, stored->text);
    return text;
}

std::map<std::string, std::string> Calculator::stored() const
{
    std::map<std::string, std::string> items;
    for (std::size_t i = 0; i < state_.registers.size(); ++i)
    {
        const Number value = state_.registers[i];
        if (value == 0.0)
            continue;
        // With every digit, and as it would be typed: 3 or 3 4 i.
        std::string& text = items[std::format("register {}", registerName(i))];
        text = std::format("{}", value.real());
        if (value.imag() != 0.0)
            text += std::format(" {} i", value.imag());
    }
    for (const auto& [name, stored] : programs_)
        items[std::format("program {}", name)] = stored->text;
    return items;
}

bool Calculator::restore(std::string_view name, std::string_view text)
{
    const char letter = name.empty() ? '\0' : name.back();
    if (!isDigit(letter) && !isLetter(letter))
        return false;

    if (name == std::format("register {}", letter))
    {
        const std::vector<Token> tokens = tokenize(text);
        const auto isNumber = [](const Token& token) { return token.kind == Token::Kind::Number; };
        const bool isComplex = tokens.size() == 3 && tokens[2].command == find("i");
        if ((tokens.size() != 1 && !isComplex) || !isNumber(tokens[0]) || (isComplex && !isNumber(tokens[1])))
            return false;
        storage(letter) = { tokens[0].value, isComplex ? tokens[1].value : 0.0 };
        undo_.registers = state_.registers;  // so that undo does not take it away
        return true;
    }

    if (name == std::format("program {}", letter))
    {
        const std::vector<Token> tokens = tokenize(std::format("lbl {} {} rtn", letter, text));
        if (tokens.size() < 3 || !std::ranges::all_of(tokens, &std::string::empty, &Token::error)
            || endOfProgram(tokens.begin() + 1, tokens.end()) != tokens.end() - 1)
            return false;
        programs_[letter] = std::make_shared<const Program>(std::vector<Token>(tokens.begin() + 1, tokens.end() - 1), std::string(text));
        return true;
    }
    return false;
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
        switch (command.argument())
        {
        case Command::Argument::Digit:    names += " n"; break;
        case Command::Argument::Register: names += " r"; break;
        case Command::Argument::Program:  names += " p"; break;
        default: break;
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
