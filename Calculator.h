#pragma once

#include "Finance.h"

#include <array>
#include <chrono>
#include <complex>
#include <map>
#include <memory>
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

    using Number = std::complex<double>;  // the imaginary part of a real number is 0

    enum class AngleMode { Degrees, Radians, Gradians };

    struct Entry
    {
        Number value;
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
        char argument = '\0';              // the 2 in "fix 2" or the a in "sto a"; from A for a name such as pv
        std::string error;                 // why the line cannot run, if this token is the reason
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

    // In complex mode, -1 sqrt has an answer. Otherwise every number on the stack is real.
    bool complexMode() const { return state_.complexMode; }

    // The program that is waiting at a r/s, if the last line left it there, or '\0'.
    char waitingProgram() const { return reportWaiting_ && !state_.waiting.empty() ? state_.waiting.front().name : '\0'; }

    // How many points the statistics hold.
    std::size_t dataCount() const { return state_.data.size(); }

    // The financial values and the last cash flow, if the last line used them, as lines
    // of text. Otherwise it is empty.
    std::string financialReport() const;

    // Whether dates are typed with the day first, as in 7.042004 for 7 April.
    void setDayFirst(bool dayFirst) { dayFirst_ = dayFirst; }

    // A value as the display setting shows it, such as 3 or 3 + 4i.
    std::string format(Number value) const;

    // The same for a list, where all the real parts line up on the right.
    std::string formatInColumn(Number value) const;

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

    struct Program
    {
        std::vector<Token> steps;
        std::string text;
    };

    // A program that is running, and how far it has got. It keeps its steps even if the
    // user stores another program with the same name while it waits.
    struct Frame
    {
        std::shared_ptr<const Program> program;
        char name = '\0';
        std::size_t next = 0;  // index into program->steps

        bool operator==(const Frame&) const = default;
    };

    // Everything that undo puts back.
    struct State
    {
        std::vector<Entry> stack;
        std::array<Number, 36> registers{};  // 0 to 9, then a to z
        std::vector<DataPoint> data;
        bool paired = false;                 // the data has y values as well as x
        Number lastX;                        // level 1 before the last calculation
        bool complexMode = false;
        Loan loan;
        std::vector<CashFlow> cashFlows;     // the first is now
        bool solveNext = false;              // the last command was one such as pv, so the next one works out its value
        std::vector<Frame> waiting;          // stopped at a r/s; each ran the one after it

        bool operator==(const State&) const = default;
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

    // These return false if the token is a test that is not true, so that the
    // program has to skip its next step.
    bool step(const Token& token);
    bool run(const Token& token);
    void countStep();
    void push(Number value, std::string origin = {});
    Number pop();
    double popReal();

    // Work out a function that also takes complex numbers. Function is one of the kinds
    // of command in Calculator.cpp.
    template <typename Function, typename... Operands>
    Number apply(const Function& function, Operands... operands) const;
    void leaveComplexMode();

    Number& storage(char name);
    Number recall(char name);
    void store(char name, Number value);

    bool isZero() const;
    bool isSameAsY() const;
    int compareWithZero() const;
    int compareWithY() const;
    bool count(char name, int direction);

    void addPoint(bool paired);
    void removePoint(bool paired);
    DataPoint popPoint(bool paired);
    Spread spread(std::size_t pointsNeeded, bool pairsNeeded) const;
    void pushMeans();
    void pushDeviations();
    void pushLine();
    double estimate(double x) const;
    double correlation() const;

    void storeOrSolve(std::size_t index);
    void storeFinancial(double Loan::* value, double (*convert)(double x));
    void setPayAtStart(bool payAtStart);
    void setCompoundOddPeriod(bool compound);
    void clearFinancial();
    void amortize(const std::string& origin);
    void pushSimpleInterest(const std::string& origin);
    void addCashFlow(bool first);
    void repeatCashFlow();
    void pushNetPresentValue(const std::string& origin);
    void pushInternalRate(const std::string& origin);
    void pushBondPrice(const std::string& origin);
    void pushBondYield(const std::string& origin);
    void pushDepreciation(Depreciation (*method)(const Loan&, double), const std::string& origin);
    void pushDate(const std::string& origin);
    void pushDays(const std::string& origin);

    std::shared_ptr<const Program> program(char name) const;
    void runFrames(std::vector<Frame>& frames);
    void runAndMark(std::vector<Frame>& frames, const std::string& command);
    void callProgram(char name);
    void resumeProgram();
    double valueOfProgram(char name, double x);
    void solve(char name, const std::string& origin);
    void integrateProgram(char name, const std::string& origin);

    double quarterTurn() const;
    double sine(double angle) const;
    double cosine(double angle) const;
    double tangent(double angle) const;
    double fromRadians(double radians) const;
    Number toPolar(Number value) const;
    Number toRectangular(Number value) const;
    std::string formatPart(double value) const;
    std::string formatImaginary(Number value) const;
    std::string formatCashFlow(std::size_t index) const;
    double roundToDisplay(double value) const;

    State state_;
    State undo_;  // the state before the last line that changed it
    AngleMode angleMode_ = AngleMode::Degrees;
    Display display_;
    bool dayFirst_ = false;
    std::map<char, std::shared_ptr<const Program>> programs_;
    std::mt19937_64 random_{ std::random_device{}() };

    bool reportWaiting_ = false;
    bool reportLoan_ = false;
    bool reportCashFlow_ = false;
    int depth_ = 0;       // how many programs are running, one inside another
    long long steps_ = 0; // how many steps the current line has run
    std::chrono::steady_clock::time_point deadline_;  // when to give up on the line
};
