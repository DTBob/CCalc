#include "Calculator.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <system_error>
#include <utility>
#include <variant>

namespace
{
    constexpr double DegreesPerRadian = 180.0 / std::numbers::pi;

    bool isDigit(char c) { return c >= '0' && c <= '9'; }
    bool isLetter(char c) { return c >= 'a' && c <= 'z'; }
    bool isSpace(char c) { return c == ' ' || c == '\t'; }

    double divide(double y, double x)
    {
        if (x == 0.0)
            throw CalcError("division by zero");
        return y / x;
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
            return std::numeric_limits<double>::quiet_NaN();
        if (x > 170.0)
            return std::numeric_limits<double>::infinity();

        double result = 1.0;
        for (double i = 2.0; i <= x; ++i)
            result *= i;
        return result;
    }

    // Sine of (degrees + quarterTurns * 90). Whole quarter turns are taken out
    // before converting to radians, so that 180 sin is exactly 0.
    double sineOfDegrees(double degrees, int quarterTurns)
    {
        int quotient = 0;
        const double rest = std::remquo(std::fmod(degrees, 360.0), 90.0, &quotient) / DegreesPerRadian;
        switch ((quotient + quarterTurns) & 3)
        {
        case 0:  return std::sin(rest);
        case 1:  return std::cos(rest);
        case 2:  return -std::sin(rest);
        default: return -std::cos(rest);
        }
    }
}

std::string formatNumber(double value)
{
    return std::format("{:.15g}", value);
}

// One entry in the command table. To add a function, add a line to commands().
struct Calculator::Command
{
    using Unary = double (*)(double x);
    using Binary = double (*)(double y, double x);  // x is level 1, y is level 2
    using Trigonometric = double (*)(const Calculator&, double x);  // depends on deg or rad
    struct Action  // rearranges the stack or changes a setting
    {
        std::size_t arity;
        void (*run)(Calculator&);
    };

    std::string_view group;
    std::string_view name;
    std::string_view alias;
    std::string_view help;
    std::variant<double, Unary, Binary, Trigonometric, Action> operation;  // a double is a constant

    std::size_t arity() const
    {
        if (const auto* action = std::get_if<Action>(&operation))
            return action->arity;
        return std::holds_alternative<double>(operation) ? 0 : std::holds_alternative<Binary>(operation) ? 2 : 1;
    }
};

std::span<const Calculator::Command> Calculator::commands()
{
    using Action = Command::Action;

    static constexpr Command table[] = {
        { "Arithmetic", "+", "", "y + x", [](double y, double x) { return y + x; } },
        { "Arithmetic", "-", "", "y - x", [](double y, double x) { return y - x; } },
        { "Arithmetic", "*", "", "y * x", [](double y, double x) { return y * x; } },
        { "Arithmetic", "/", "", "y / x", [](double y, double x) { return divide(y, x); } },
        { "Arithmetic", "%", "", "x percent of y", [](double y, double x) { return y * x / 100.0; } },
        { "Arithmetic", "mod", "", "remainder of y / x", [](double y, double x) { return modulo(y, x); } },
        { "Arithmetic", "chs", "neg", "change sign", [](double x) { return -x; } },
        { "Arithmetic", "inv", "", "1 / x", [](double x) { return divide(1.0, x); } },
        { "Arithmetic", "abs", "", "absolute value", [](double x) { return std::fabs(x); } },
        { "Arithmetic", "!", "fact", "factorial", [](double x) { return factorial(x); } },

        { "Powers and logs", "^", "pow", "y to the power x", [](double y, double x) { return std::pow(y, x); } },
        { "Powers and logs", "root", "", "x-th root of y", [](double y, double x) { return root(y, x); } },
        { "Powers and logs", "sq", "", "x squared", [](double x) { return x * x; } },
        { "Powers and logs", "sqrt", "", "square root", [](double x) { return std::sqrt(x); } },
        { "Powers and logs", "cbrt", "", "cube root", [](double x) { return std::cbrt(x); } },
        { "Powers and logs", "exp", "", "e to the power x", [](double x) { return std::exp(x); } },
        { "Powers and logs", "alog", "", "10 to the power x", [](double x) { return std::pow(10.0, x); } },
        { "Powers and logs", "ln", "", "natural log", [](double x) { return std::log(x); } },
        { "Powers and logs", "log", "log10", "log base 10", [](double x) { return std::log10(x); } },
        { "Powers and logs", "log2", "", "log base 2", [](double x) { return std::log2(x); } },

        { "Trigonometry", "sin", "", "sine", [](const Calculator& c, double x) { return c.sine(x); } },
        { "Trigonometry", "asin", "", "inverse sine", [](const Calculator& c, double x) { return c.fromRadians(std::asin(x)); } },
        { "Trigonometry", "cos", "", "cosine", [](const Calculator& c, double x) { return c.cosine(x); } },
        { "Trigonometry", "acos", "", "inverse cosine", [](const Calculator& c, double x) { return c.fromRadians(std::acos(x)); } },
        { "Trigonometry", "tan", "", "tangent", [](const Calculator& c, double x) { return c.tangent(x); } },
        { "Trigonometry", "atan", "", "inverse tangent", [](const Calculator& c, double x) { return c.fromRadians(std::atan(x)); } },
        { "Trigonometry", "sinh", "", "hyperbolic sine", [](double x) { return std::sinh(x); } },
        { "Trigonometry", "asinh", "", "inverse of sinh", [](double x) { return std::asinh(x); } },
        { "Trigonometry", "cosh", "", "hyperbolic cosine", [](double x) { return std::cosh(x); } },
        { "Trigonometry", "acosh", "", "inverse of cosh", [](double x) { return std::acosh(x); } },
        { "Trigonometry", "tanh", "", "hyperbolic tangent", [](double x) { return std::tanh(x); } },
        { "Trigonometry", "atanh", "", "inverse of tanh", [](double x) { return std::atanh(x); } },

        { "Angles", "deg", "", "work in degrees", Action{ 0, [](Calculator& c) { c.degrees_ = true; } } },
        { "Angles", "rad", "", "work in radians", Action{ 0, [](Calculator& c) { c.degrees_ = false; } } },
        { "Angles", "todeg", "", "radians to degrees", [](double x) { return x * DegreesPerRadian; } },
        { "Angles", "torad", "", "degrees to radians", [](double x) { return x / DegreesPerRadian; } },

        { "Rounding", "round", "", "nearest whole number", [](double x) { return std::round(x); } },
        { "Rounding", "floor", "", "round down", [](double x) { return std::floor(x); } },
        { "Rounding", "int", "", "whole part", [](double x) { return std::trunc(x); } },
        { "Rounding", "ceil", "", "round up", [](double x) { return std::ceil(x); } },
        { "Rounding", "frac", "", "fractional part", [](double x) { return x - std::trunc(x); } },

        { "Constants", "pi", "", "3.14159...", std::numbers::pi },
        { "Constants", "e", "", "2.71828...", std::numbers::e },

        { "Stack", "dup", "", "copy level 1", Action{ 1, [](Calculator& c) { c.stack_.push_back(c.stack_.back()); } } },
        { "Stack", "drop", "", "remove level 1", Action{ 1, [](Calculator& c) { c.pop(); } } },
        { "Stack", "swap", "", "exchange levels 1 and 2", Action{ 2, [](Calculator& c) { std::iter_swap(c.stack_.end() - 1, c.stack_.end() - 2); } } },
        { "Stack", "roll", "", "move level 1 to the far end", Action{ 1, [](Calculator& c) { std::rotate(c.stack_.begin(), c.stack_.end() - 1, c.stack_.end()); } } },
        { "Stack", "clear", "clr", "empty the stack", Action{ 0, [](Calculator& c) { c.stack_.clear(); } } },
        { "Stack", "undo", "", "undo the last line", Action{ 0, [](Calculator& c) { c.stack_ = c.undo_; } } },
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
            token.length = 1;
            while (isName && (isLetter(at(pos + token.length)) || isDigit(at(pos + token.length))))
                ++token.length;

            const std::string_view name = line.substr(pos, token.length);
            token.command = find(name);
            if (token.command)
            {
                const bool isConstant = std::holds_alternative<double>(token.command->operation);
                token.kind = isConstant ? Kind::Constant : isName ? Kind::Function : Kind::Operator;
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
    return tokens;
}

bool Calculator::readyToRun(std::string_view line)
{
    const std::vector<Token> tokens = tokenize(line);
    if (tokens.empty() || !std::ranges::all_of(tokens, &std::string::empty, &Token::error))
        return false;

    const Token& last = tokens.back();
    if (!last.command)
        return false;
    if (last.begin + last.length < line.size())
        return true;  // followed by a space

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

    const std::vector<Entry> before = stack_;
    const auto rememberForUndo = [&]
    {
        if (stack_ != before)
            undo_ = before;
    };

    try
    {
        for (const Token& token : tokens)
        {
            if (token.command)
                run(*token.command);
            else
                push(token.value);
        }
    }
    catch (const CalcError&)
    {
        rememberForUndo();
        throw;
    }
    rememberForUndo();
}

void Calculator::run(const Command& command)
{
    const std::size_t needed = command.arity();
    if (stack_.size() < needed)
        throw CalcError(std::format("{}: needs {} value{} on the stack", command.name, needed, needed == 1 ? "" : "s"));

    // The operands and the command, in the order they would be typed.
    std::string origin;
    for (std::size_t i = stack_.size() - needed; i < stack_.size(); ++i)
        origin += formatNumber(stack_[i].value) + ' ';
    origin += command.name;

    const std::vector<Entry> before = stack_;
    try
    {
        if (const auto* constant = std::get_if<double>(&command.operation))
        {
            push(*constant, origin);
        }
        else if (const auto* unary = std::get_if<Command::Unary>(&command.operation))
        {
            push((*unary)(pop()), origin);
        }
        else if (const auto* binary = std::get_if<Command::Binary>(&command.operation))
        {
            const double x = pop();
            const double y = pop();
            push((*binary)(y, x), origin);
        }
        else if (const auto* trigonometric = std::get_if<Command::Trigonometric>(&command.operation))
        {
            push((*trigonometric)(*this, pop()), origin);
        }
        else
        {
            std::get<Command::Action>(command.operation).run(*this);
        }
    }
    catch (const CalcError& error)
    {
        stack_ = before;
        throw CalcError(std::format("{}: {}", command.name, error.what()));
    }
}

// Only finite values ever reach the stack.
void Calculator::push(double value, std::string origin)
{
    if (std::isnan(value))
        throw CalcError("not defined for this value");
    if (std::isinf(value))
        throw CalcError("result is infinite or too large");
    if (value == 0.0)
        value = 0.0;  // turns -0 into 0
    stack_.push_back({ value, std::move(origin) });
}

double Calculator::pop()
{
    const double value = stack_.back().value;
    stack_.pop_back();
    return value;
}

double Calculator::sine(double angle) const
{
    return degrees_ ? sineOfDegrees(angle, 0) : std::sin(angle);
}

double Calculator::cosine(double angle) const
{
    return degrees_ ? sineOfDegrees(angle, 1) : std::cos(angle);
}

double Calculator::tangent(double angle) const
{
    if (!degrees_)
        return std::tan(angle);
    const double cosineOfAngle = cosine(angle);
    return cosineOfAngle == 0.0 ? std::numeric_limits<double>::quiet_NaN() : sine(angle) / cosineOfAngle;
}

double Calculator::fromRadians(double radians) const
{
    return degrees_ ? radians * DegreesPerRadian : radians;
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

        const std::string names = command.alias.empty()
            ? std::string(command.name)
            : std::format("{}, {}", command.name, command.alias);
        text += leftColumn
            ? std::format("  {:<11}{:<26}", names, command.help)
            : std::format("{:<11}{}\n", names, command.help);
        leftColumn = !leftColumn;
    }
    if (!leftColumn)
        text += '\n';
    return text;
}
