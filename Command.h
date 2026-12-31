#pragma once

// What a command is, for the files that make up the calculator. Others use Calculator.h.

#include "Calculator.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

// Something wrong with how a program runs, such as never finishing. Unlike other
// errors, solve does not work around it.
class ProgramError : public CalcError
{
public:
    using CalcError::CalcError;
};

// The user has pressed a key during a step that cannot stop halfway, such as solve.
class StoppedByKey : public ProgramError
{
public:
    StoppedByKey() : ProgramError("stopped, because a key was pressed") {}
};

// An error in a program that was run from the prompt. The stack stays as it was then.
class ProgramFailure : public CalcError
{
public:
    using CalcError::CalcError;
};

// One entry in the command table. To add a function, add a line to commands().
struct Calculator::Command
{
    // What must follow the name, as in "fix 2" and "sto a".
    enum class Takes
    {
        Nothing,
        Digit,
        DigitOrIndex,    // or i, for what the index register holds
        Register,
        RegisterOrRandom,
        RegisterOrMore,  // or the random number, or the sums of the statistics
        Label,
        LabelOrIndex,
        LabelOrLine,
        MatrixName,      // a to e
        MatrixOrIndex,   // or i, for the matrix that is in the index register
        MatrixElement    // or (i), for the same matrix or for a register, as after sto
    };

    // Whether the next number that is typed or recalled takes the place of x.
    enum class Next
    {
        Lifts,
        Unchanged,
        Replaces,
        ReplacesReal,
        Set  // by the command itself
    };

    using Unary = double (*)(double x);
    using Binary = double (*)(double y, double x);
    using Dependent = double (*)(const Calculator&, double x);  // depends on a setting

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

    struct Conversion  // turns y and x into two other values, or the parts of a complex number
    {
        std::pair<double, double> (*run)(const Calculator&, double y, double x);
        std::string_view yMeans;  // what the results are
        std::string_view xMeans;
        Number (*complex)(const Calculator&, Number x);
        std::string_view parts;  // what the real and imaginary parts of the result are
    };
    struct ChangeSign {};  // also of a number that the keys of a program are typing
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
        Takes takes;
        std::size_t arity;
        void (*run)(Calculator&, const Argument& argument, const std::string& origin);
    };
    struct AdvancingAction  // goes on to the next element of a matrix, and returns false after the last
    {
        std::size_t arity;
        bool (*run)(Calculator&, const Argument& argument, const std::string& origin);
    };
    struct MatrixFunction {};  // matrix 0 to matrix 9
    struct ProgramStart {};
    struct ProgramEnd {};
    struct Jump {};
    struct Call {};   // runs a program
    struct Pause {};  // stops a program, or goes on with it from the prompt
    struct Solve {};  // also a test: a program skips its next line if there is no root
    struct Exponent {};  // a key that is part of a number
    struct Test  // the program's next line runs only if this is true
    {
        Takes takes;
        std::size_t arity;
        bool (*isTrue)(Calculator&, const Argument& argument);
    };
    struct NumberedTest {};  // short for one of those tests
    struct Manual  // cannot be part of a program
    {
        void (*run)(Calculator&);
    };

    std::string_view group;
    std::string_view name;
    std::string_view alias;
    std::string_view help;
    std::variant<double, Unary, Binary, Dependent, ComplexUnary, ComplexBinary, Trigonometric, EachPart, ComplexEntry, Conversion,
        ChangeSign, Action, Report, ArgumentAction, AdvancingAction, MatrixFunction, ProgramStart, ProgramEnd, Jump, Call, Pause, Solve,
        Exponent, Test, NumberedTest, Manual> operation;  // a double is a constant
    Next next = Next::Lifts;

    template <typename Kind>
    bool is() const { return std::holds_alternative<Kind>(operation); }

    std::size_t arity(bool complexMode, const Argument& argument) const
    {
        if (const auto* action = std::get_if<Action>(&operation))
            return action->arity;
        if (const auto* report = std::get_if<Report>(&operation))
            return report->arity;
        if (const auto* entry = std::get_if<ComplexEntry>(&operation))
            return entry->arity;
        if (const auto* action = std::get_if<ArgumentAction>(&operation))
            return action->arity + (argument.kind == Argument::Kind::Element ? 2 : 0);  // its row and column
        if (const auto* action = std::get_if<AdvancingAction>(&operation))
            return action->arity;
        if (is<MatrixFunction>())
            return argument.index < 2 ? 0 : argument.index == 5 || argument.index == 6 ? 2 : 1;
        if (const auto* test = std::get_if<Test>(&operation))
            return test->arity;
        if (is<Conversion>())
            return complexMode ? 1 : 2;
        if (is<Binary>() || is<ComplexBinary>() || is<Solve>())
            return 2;
        return is<Unary>() || is<Dependent>() || is<ComplexUnary>() || is<Trigonometric>() || is<EachPart>() || is<ChangeSign>() ? 1 : 0;
    }

    Takes takes() const
    {
        if (const auto* action = std::get_if<ArgumentAction>(&operation))
            return action->takes;
        if (const auto* test = std::get_if<Test>(&operation))
            return test->takes;
        if (is<AdvancingAction>())
            return Takes::MatrixElement;
        if (is<NumberedTest>() || is<MatrixFunction>())
            return Takes::Digit;
        if (is<ProgramStart>() || is<Solve>())
            return Takes::Label;
        if (is<Call>())
            return Takes::LabelOrIndex;
        return is<Jump>() ? Takes::LabelOrLine : Takes::Nothing;
    }
};

// Whether a step or a token is a command of some kind.
template <typename Kind, typename Item>
bool isA(const Item& item)
{
    return item.command && item.command->template is<Kind>();
}

// Whether a program ends at the one of its steps or tokens at an index. A rtn straight
// after a test only returns early if the test is true.
template <typename Items>
bool endsAt(const Items& items, std::size_t index)
{
    return isA<Calculator::Command::ProgramEnd>(items[index])
        && (index == 0 || !isA<Calculator::Command::Test>(items[index - 1]));
}

// Without spaces, so that 3+4i stands out as one number among others. A matrix is only
// its name.
std::string formatNumber(const Calculator::Value& value);

// The value of a number that is not complex. Throws CalcError if it is, or if it is a matrix.
double requireReal(const Calculator::Value& value);

// Such as .5 for register or label 15.
std::string argumentName(const Calculator::Argument& argument);

// A for matrix 0.
std::string matrixName(int matrix);

constexpr Calculator::Argument IndexArgument{ Calculator::Argument::Kind::Letter, 'i' - 'a' };

// Puts a variable back to what it was at the end of the block.
template <typename Value>
class Restored
{
public:
    explicit Restored(Value& variable) : variable_(variable), before_(variable) {}
    Restored(Value& variable, Value meanwhile) : Restored(variable) { variable = meanwhile; }
    ~Restored() { variable_ = before_; }
    Restored(const Restored&) = delete;
    Restored& operator=(const Restored&) = delete;

private:
    Value& variable_;
    Value before_;
};
