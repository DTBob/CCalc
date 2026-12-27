#pragma once

#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Anything the user can get wrong: bad input, too few values, undefined results.
class CalcError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// The RPN engine. It does no console I/O.
class Calculator
{
public:
    // Runs one line of input such as "200+" or "30 sin 2 *". Names are lower case.
    //
    // Throws CalcError on failure. If the line cannot be understood, none of it
    // runs. If a command fails, the line stops there and that command's operands
    // stay on the stack.
    void evaluate(std::string_view line);

    // The last element is level 1, the top of the stack.
    const std::vector<double>& stack() const { return stack_; }

    bool degrees() const { return degrees_; }

    // The list of commands, grouped and laid out in two columns.
    static std::string commandHelp();

private:
    struct Command;
    using Step = std::variant<double, const Command*>;

    static std::span<const Command> commands();
    static const Command* find(std::string_view name);
    static std::vector<Step> parse(std::string_view line);

    void run(const Command& command);
    void push(double value);
    double pop();

    double sine(double angle) const;
    double cosine(double angle) const;
    double tangent(double angle) const;
    double fromRadians(double radians) const;

    std::vector<double> stack_;
    std::vector<double> undo_;  // the stack before the last line that changed it
    bool degrees_ = true;
};
