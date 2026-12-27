#pragma once

#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Anything the user can get wrong: bad input, too few values, undefined results.
class CalcError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Every number is shown this way, to 15 significant digits.
std::string formatNumber(double value);

// The RPN engine. It does no console I/O.
class Calculator
{
public:
    struct Command;  // an entry in the command table, private to Calculator.cpp

    struct Entry
    {
        double value = 0.0;
        std::string origin;  // what gave the value, such as "100 200 +"; empty if it was typed in

        bool operator==(const Entry&) const = default;
    };

    // One number or command in a line of input.
    struct Token
    {
        enum class Kind
        {
            Number,
            Operator,    // a command written as a symbol, such as +
            Function,    // a command written as a name, such as sin
            Constant,
            Unfinished,  // not valid yet, but more typing could make it so
            Invalid
        };

        Kind kind = Kind::Invalid;
        std::size_t begin = 0;
        std::size_t length = 0;
        double value = 0.0;                // for a Number
        const Command* command = nullptr;  // for an Operator, Function or Constant
        std::string error;                 // for Unfinished and Invalid
    };

    struct Suggestion
    {
        std::string_view name;
        std::string_view help;
    };

    // Runs one line of input such as "200+" or "30 sin 2 *". Names are lower case.
    //
    // Throws CalcError on failure. If the line cannot be understood, none of it
    // runs. If a command fails, the line stops there and that command's operands
    // stay on the stack.
    void evaluate(std::string_view line);

    // The last element is level 1, the top of the stack.
    const std::vector<Entry>& stack() const { return stack_; }

    bool degrees() const { return degrees_; }

    // Splits a line the way evaluate() reads it. Never throws CalcError.
    static std::vector<Token> tokenize(std::string_view line);

    // True if the line is valid and ends with a command that more typing could not
    // change. "200+" and "9 sqrt" are ready. "3 -" is not, as it could become "3 -5",
    // and nor is "30 sin", as it could become "30 sinh". A space after them settles it.
    static bool readyToRun(std::string_view line);

    // The commands whose names start with prefix, in alphabetical order.
    static std::vector<Suggestion> suggestions(std::string_view prefix);

    // The list of commands, grouped and laid out in two columns.
    static std::string commandHelp();

private:
    static std::span<const Command> commands();
    static const Command* find(std::string_view name);

    void run(const Command& command);
    void push(double value, std::string origin = {});
    double pop();

    double sine(double angle) const;
    double cosine(double angle) const;
    double tangent(double angle) const;
    double fromRadians(double radians) const;

    std::vector<Entry> stack_;
    std::vector<Entry> undo_;  // the stack before the last line that changed it
    bool degrees_ = true;
};
