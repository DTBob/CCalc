#pragma once

#include <array>
#include <map>
#include <random>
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

// The RPN engine. It does no console I/O.
class Calculator
{
public:
    struct Command;  // an entry in the command table, private to Calculator.cpp

    enum class AngleMode { Degrees, Radians, Gradians };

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
        char argument = '\0';              // the 2 in "fix 2" or the a in "sto a"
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
    const std::vector<Entry>& stack() const { return state_.stack; }

    AngleMode angleMode() const { return angleMode_; }

    // How many points the statistics hold.
    std::size_t dataCount() const { return state_.data.size(); }

    // A value as the display setting shows it.
    std::string format(double value) const;

    // What is in the registers, the statistics and the programs, laid out for display.
    std::string memoryList() const;

    // The registers that are not 0 and the programs, to keep for another session.
    // Each has a name, such as "register a" or "program b".
    std::map<std::string, std::string> stored() const;

    // Puts back one item that stored() gave. Returns false if it makes no sense.
    bool restore(std::string_view name, std::string_view text);

    // Splits a line the way evaluate() reads it. Never throws CalcError.
    static std::vector<Token> tokenize(std::string_view line);

    // True if the line is valid and ends with a command that more typing could not
    // change. "200+" and "9 sqrt" are ready. "3 -" is not, as it could become "3 -5",
    // and nor is "30 sin", as it could become "30 sinh". A space after them settles it.
    // A program is ready when its rtn is typed.
    static bool readyToRun(std::string_view line);

    // The commands whose names start with prefix, in alphabetical order.
    static std::vector<Suggestion> suggestions(std::string_view prefix);

    // The list of commands, grouped and laid out in two columns.
    static std::string commandHelp();

private:
    struct Display
    {
        enum class Mode { Standard, Fixed, Scientific, Engineering };

        Mode mode = Mode::Standard;
        int places = 0;  // digits after the point
    };

    struct DataPoint
    {
        double x = 0.0;
        double y = 0.0;

        bool operator==(const DataPoint&) const = default;
    };

    // Everything that undo puts back.
    struct State
    {
        std::vector<Entry> stack;
        std::array<double, 36> registers{};  // 0 to 9, then a to z
        std::vector<DataPoint> data;
        bool paired = false;                 // the data has y values as well as x
        double lastX = 0.0;                  // level 1 before the last calculation

        bool operator==(const State&) const = default;
    };

    struct Program
    {
        std::vector<Token> steps;
        std::string text;
    };

    // Sums of squares about the means, for statistics.
    struct Spread
    {
        double meanX = 0.0;
        double meanY = 0.0;
        double xx = 0.0;
        double yy = 0.0;
        double xy = 0.0;
    };

    static std::span<const Command> commands();
    static const Command* find(std::string_view name);
    static void readArgument(std::string_view line, Token& token);
    static void checkPrograms(std::vector<Token>& tokens);

    void step(const Token& token);
    void run(const Token& token);
    void push(double value, std::string origin = {});
    double pop();

    double& storage(char name);
    void store(char name, double value);

    void addPoint(bool paired);
    void removePoint(bool paired);
    DataPoint popPoint(bool paired);
    Spread spread(std::size_t pointsNeeded, bool pairsNeeded) const;
    void pushMeans();
    void pushDeviations();
    void pushLine();
    double estimate(double x) const;
    double correlation() const;

    const Program& program(char name) const;
    void runProgram(char name);
    void callProgram(char name);
    double valueOfProgram(char name, double x);
    void solve(char name, const std::string& origin);
    void integrateProgram(char name, const std::string& origin);

    double quarterTurn() const;
    double sine(double angle) const;
    double cosine(double angle) const;
    double tangent(double angle) const;
    double fromRadians(double radians) const;
    double roundToDisplay(double value) const;

    State state_;
    State undo_;  // the state before the last line that changed it
    AngleMode angleMode_ = AngleMode::Degrees;
    Display display_;
    std::map<char, Program> programs_;
    std::mt19937_64 random_{ std::random_device{}() };

    int depth_ = 0;       // how many programs are running, one inside another
    long long steps_ = 0; // how many steps the current line has run
};
