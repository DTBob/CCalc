#pragma once

#include "Finance.h"
#include "Graph.h"
#include "Matrix.h"

#include <array>
#include <bitset>
#include <chrono>
#include <complex>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Anything the user can get wrong: bad input, too few values, undefined results.
class CalcError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// The RPN engine, which follows the HP-15C and the HP-12C. It does no console I/O.
class Calculator
{
public:
    Calculator();

    struct Command;  // an entry in the command table; see Command.h

    using Number = std::complex<double>;  // the imaginary part of a real number is 0

    // What can be on the stack or in a register: a number, or one of the matrices A to E. As
    // on the HP-15C, that only says which matrix it is, and not what its elements are.
    class Value
    {
    public:
        Value() = default;
        Value(Number number) : number_(number) {}
        Value(double number) : number_(number) {}

        static Value ofMatrix(int index)
        {
            Value value;
            value.matrix_ = index;
            return value;
        }

        bool isMatrix() const { return matrix_ >= 0; }
        int matrix() const { return matrix_; }  // 0 for A
        const Number& number() const;           // throws CalcError if it is a matrix

        bool operator==(const Value&) const = default;

    private:
        Number number_;
        int matrix_ = -1;
    };

    enum class AngleMode { Degrees, Radians, Gradians };

    // Which of the two to follow where they differ. They share the stack and the
    // registers, but each has its own programs.
    enum class Model
    {
        Scientific,  // the HP-15C
        Financial    // the HP-12C
    };

    // What follows a command such as sto.
    struct Argument
    {
        enum class Kind
        {
            None,
            Number,     // 0 to 9, or 10 to 19 for .0 to .9
            Letter,     // from 0 for a; i is the index register
            Indirect,   // (i): the register whose number is in i
            Financial,  // n, i%, pv, pmt or fv
            Random,     // what rand gave last
            Sums,       // the sums of x and y
            Matrix,     // one of the matrices, from 0 for a
            MatrixSize, // its rows and columns; for this and Element, i is the matrix that is in i
            Element,    // the one in row y and column x
            Result,     // the matrix that results go to
            Line,       // of a program: where a gto of the HP-12C goes to
            Position    // the same for a gto that only moves there, and is never part of a program
        };

        Kind kind = Kind::None;
        int index = 0;

        explicit operator bool() const { return kind != Kind::None; }
        bool operator==(const Argument&) const = default;
    };

    struct Entry
    {
        Value value;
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
        Argument argument;                 // the 2 in "fix 2" or the a in "sto a"
        char key = '\0';                   // for a Number that is only one key of it; see Step
        std::string error;                 // why the line cannot run, if this token is the reason
    };

    // One line of a program: a command, a number, or one of the keys that type a number.
    struct Step
    {
        const Command* command = nullptr;
        Argument argument;
        double value = 0.0;
        char key = '\0';  // a digit, the point, or e for the key that starts an exponent
    };

    // What a program that is running needs from whoever shows the calculator.
    struct Listener
    {
        std::function<bool()> stopWanted;  // asked now and then
        std::function<bool()> pause;       // shows x for a moment; also returns whether to stop
    };

    struct Suggestion
    {
        std::string_view name;
        std::string_view help;
    };

    // Runs one line of input such as "200+" or "30 sin 2 *". In program mode it adds the
    // line to the program instead.
    //
    // Throws CalcError on failure. If the line cannot be understood, none of it
    // runs. If a command fails, the line stops there and that command's operands
    // stay on the stack. A program that fails leaves the stack as it was at that point.
    void evaluate(std::string_view line);

    // What pressing Enter after a line means: as on the HP calculators it ends a number
    // and copies it, and with nothing typed it copies x.
    std::string withEnter(const std::string& line) const;

    // Without this, programs do not pause, and they stop after a few seconds. Returns
    // the listener that this one takes the place of.
    Listener listen(Listener listener) { return std::exchange(listener_, std::move(listener)); }

    Model model() const { return model_; }
    void setModel(Model model);

    // The last element is x, the top of the stack.
    const std::vector<Entry>& stack() const { return state_.stack; }

    // X, Y, Z and T, as on the HP calculators, for levels 1 to 4. They have no more than
    // those, so the deeper ones are called 5, 6 and so on.
    static std::string levelName(std::size_t level);

    AngleMode angleMode() const { return angleMode_; }

    // In complex mode, -1 sqrt has an answer. Otherwise every number on the stack is real.
    bool complexMode() const { return state_.complexMode; }

    // The line where the last line of input left a program waiting for r/s, or 0.
    std::size_t stoppedAt() const;

    // The line of the program that sst has just run. What came after sst may have changed the
    // program, so this has the step as well.
    struct SteppedLine
    {
        std::size_t line;
        Step step;
    };
    const std::optional<SteppedLine>& steppedOver() const { return steppedOver_; }

    // How many lines it added to the program. They end at programPosition().
    std::size_t linesAdded() const { return linesAdded_; }

    // Anything worth knowing about a program that was typed in, or empty.
    const std::string& programNote() const { return programNote_; }

    // The element of a matrix that the last line stored, such as "A 1,2 = 5", or what it did
    // with USER mode. Otherwise it is empty.
    const std::string& matrixNote() const { return matrixNote_; }

    // In USER mode, sto a and rcl a go through the elements of matrix A one by one.
    bool userMode() const { return userMode_ && model_ == Model::Scientific; }

    // In program mode, what is typed becomes part of the program.
    bool programMode() const { return programMode_; }

    // The lines of the program, for this model. The first is line 1.
    std::span<const Step> programLines() const { return *memory().lines; }

    // The line that shows in program mode, or 0 before the first.
    std::size_t programPosition() const { return memory().position > memory().lines->size() ? 0 : memory().position; }

    // The number of a line as the calculator shows it: 005, or 05 on the HP-12C.
    std::string lineNumber(std::size_t line) const;

    // The same with a dash after it, or as on the HP-15C with a u if the line works as in
    // USER mode.
    std::string lineLabel(std::size_t line) const;
    std::string lineLabel(std::size_t line, const Step& step) const;

    // The step as it would be typed, such as "sto 5".
    static std::string stepName(const Step& step);
    static std::string_view commandName(const Step& step);  // empty for a number or a key

    struct NamedValue
    {
        std::string_view name;
        std::string text;  // as the display setting shows it
    };

    // What n, i%, pv, pmt and fv hold.
    std::vector<NamedValue> loanValues() const;
    bool paysAtStart() const { return state_.loan.payAtStart; }
    bool compoundOddPeriod() const { return state_.loan.compoundOddPeriod; }

    // Those values in one line of text, and the last cash flow. They are empty unless
    // the last line of input used them.
    std::string loanReport() const;
    std::string cashFlowReport() const;

    // The programs that were plotted last, or nothing before the first plot.
    const std::optional<Graph>& graph() const { return graph_; }

    // Whether the last line of input drew that graph.
    bool drewGraph() const { return drewGraph_; }

    // Draws the same programs again to show another part of them. It throws CalcError if a
    // program takes too long or the listener wants it to stop, and then the graph stays as
    // it was.
    void moveGraph(const Range& across, const Range& heights);

    // Whether dates are typed with the day first, as in 7.042004 for 7 April.
    bool dayFirst() const { return dayFirst_; }
    void setDayFirst(bool dayFirst) { dayFirst_ = dayFirst; }

    // How numbers are shown, such as "2 decimal places".
    std::string displaySetting() const;

    // A value as the display setting shows it, such as 3, 3 + 4i or "A  2 x 3" for a matrix.
    std::string format(const Value& value) const;

    // The same for a list, where all the real parts line up on the right.
    std::string formatInColumn(const Value& value) const;

    // With all its digits, whatever the display setting.
    static std::string formatFully(const Value& value);

    // What is in the registers, the matrices, the statistics and the programs, laid out for
    // display.
    std::string memoryList() const;

    // The elements of a matrix, laid out for display.
    std::string matrixText(int matrix) const;
    std::size_t matrixRows(int matrix) const { return state_.matrices[matrix].rows(); }

    // The registers that are not 0 and the programs, to keep for another session.
    // Each has a name, such as "register a" or "program 15c".
    std::map<std::string, std::string> stored() const;

    // Puts back what stored() gave, now or in an earlier version. Returns the names of
    // any items that make no sense.
    std::vector<std::string> restore(const std::map<std::string, std::string>& items);

    // Splits a line the way evaluate() reads it. Never throws CalcError.
    std::vector<Token> tokenize(std::string_view line) const;

    // True if the line is valid and ends with a command that more typing could not
    // change. "200+" and "9 sqrt" are ready. "3 -" is not, as it could become "3 -5",
    // and nor is "30 sin", as it could become "30 sinh". A space after them settles it.
    // A program is ready when its rtn is typed.
    bool readyToRun(std::string_view line) const;

    // True if the line starts a program and has not reached its rtn.
    bool endsInsideProgram(std::string_view line) const;

    // True if the line ends with a command such as sto, without what must follow it.
    bool needsArgument(std::string_view line) const;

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

    // What the statistics registers hold, in their order.
    struct Sums
    {
        double n = 0.0;
        double x = 0.0;
        double xx = 0.0;
        double y = 0.0;
        double yy = 0.0;
        double xy = 0.0;

        void add(const DataPoint& point, double sign);
        bool operator==(const Sums&) const = default;
    };

    using Lines = std::vector<Step>;

    // The programs of one model, and how far the one that runs has got.
    struct ProgramMemory
    {
        std::shared_ptr<const Lines> lines = std::make_shared<const Lines>();
        std::size_t position = 0;          // the line to run next, or 0 before the first
        std::size_t failed = 0;            // the same line if it has given an error, so that r/s goes on after it
        std::vector<std::size_t> returns;  // the lines that the callers go on from

        // Puts other lines in place of those from begin up to end, counting from 0. If
        // the position was in there, it goes back to 0.
        void replace(std::size_t begin, std::size_t end, std::span<const Step> with);
    };

    // What happens to x when the next one is typed or recalled.
    enum class Lift
    {
        Lifted,       // it moves to y
        Replaced,     // the new one takes its place, as after enter
        RealReplaced  // the same, but it keeps its imaginary part, as after clx
    };

    // Registers 0 to 65, where 10 to 19 are called .0 to .9, and then a to z.
    static constexpr int NumberedRegisters = 66;
    static constexpr int IndexRegister = NumberedRegisters + ('i' - 'a');

    static constexpr int MatrixCount = 5;  // A to E

    // Everything that undo puts back.
    struct State
    {
        std::vector<Entry> stack;
        Lift lift = Lift::Lifted;
        std::string typed;                   // by the keys of a program that have run so far
        std::array<Value, NumberedRegisters + 26> registers{};
        std::array<Matrix, MatrixCount> matrices;
        int resultMatrix = 0;                // where the results of matrix arithmetic go
        int firstSum = 0;                    // the register with the count, or 0 if it depends on the model
        bool singles = false;                // the statistics are for x alone
        std::vector<DataPoint> data;         // gives more exact answers than the sums, as long as they
        Sums dataSums;                       // are still the same as the registers
        Value lastX;                         // x before the last calculation
        bool complexMode = false;            // this is flag 8 as well
        std::bitset<10> flags;
        Loan loan;
        std::vector<CashFlow> cashFlows;     // the first is now
        bool solveNext = false;              // the last command was one such as pv, so the next one works out its value
        ProgramMemory scientific;
        ProgramMemory financial;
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

    static std::string registerName(int index);

    static std::span<const Command> commands();
    static const Command* find(std::string_view name);
    static std::vector<Token> split(std::string_view text, Model model, bool programMode);

    // Such as pv in "sto pv".
    struct LongArgument
    {
        std::string_view name;
        Argument argument;
    };
    static std::vector<LongArgument> longArguments(const Command& command);
    static void readArgument(std::string_view line, Model model, Token& token);
    void checkPrograms(std::vector<Token>& tokens) const;
    static bool sameApartFromPosition(const State& a, const State& b);

    // These return false if the step is a test that is not true, so that the
    // program has to skip its next line.
    bool run(const Step& step);
    bool runCommand(const Step& step);
    void typeKey(char key);
    void typeSign();
    void setTyped();
    void startClock();
    void countStep();
    void push(Value value, std::string origin = {});
    Value popValue();
    Number pop() { return popValue().number(); }
    double popReal();
    Value& top() { return state_.stack.back().value; }
    void clearX();

    // Work out a function that also takes complex numbers. Function is one of the kinds
    // of command in Calculator.cpp.
    template <typename Function, typename... Operands>
    Number apply(const Function& function, Operands... operands) const;
    void leaveComplexMode();

    int indexValue() const;
    int digitOf(const Argument& argument) const;
    int flagNumber(const Argument& argument) const;
    Value& storage(const Argument& argument);
    Value recall(const Argument& argument);
    void pushRecalled(const Argument& argument, const std::string& origin);
    void store(const Argument& argument, const Value& value);
    void storeX(const Argument& argument);
    void combine(const Argument& argument, Number (*operation)(Number, Number), const std::string& origin);
    void exchange(const Argument& argument);
    void clearRegisters();
    bool flag(int number) const { return number == 8 ? state_.complexMode : state_.flags[number]; }
    void setFlag(int number, bool set);

    double randomNumber() const { return static_cast<double>(seed_) / 1e10; }
    void setSeed(double value);
    void pushRandom();

    bool isZero() const;
    bool isSameAsY() const;
    int compareWithZero() const;
    int compareWithY() const;
    bool count(const Argument& argument, int direction);

    int firstSum() const;
    Sums sums() const;
    void setSums(const Sums& sums);
    void clearSums();
    void changePoint(bool paired, bool add, const std::string& origin);
    Spread spread(double pointsNeeded) const;
    void pushMeans(const std::string& origin);
    void pushWeightedMean(const std::string& origin);
    void pushDeviations(const std::string& origin);
    void pushLine(const std::string& origin);
    void pushEstimate(bool ofY, const std::string& origin);
    double correlation() const;

    void storeOrSolve(std::size_t index);
    void storeFinancial(double Loan::* value, double x);
    void storeConverted(double Loan::* value, double converted, const std::string& origin);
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

    // The matrices are in MatrixCommands.cpp.
    struct Element
    {
        int matrix;
        std::size_t row;  // these count from 0
        std::size_t column;
    };
    static int matrixIn(const Value& value);
    int matrixOf(const Argument& argument) const;
    std::optional<int> matrixInUse(const Argument& argument) const;
    const Matrix& sizedMatrix(int matrix) const;
    std::string describeMatrix(int matrix) const;
    std::string describeMatrices(int first, int second) const;
    Element element(int matrix, const Value& row, const Value& column, std::string_view source, std::string_view advice) const;
    Element currentElement(int matrix) const;
    Element popElement(const Argument& argument);
    double elementAt(const Element& element) const;
    void setElement(const Element& element, const Value& value);
    bool goToNextElement(const Element& element);
    bool storeAndAdvance(const Argument& argument);
    bool recallAndAdvance(const Argument& argument, const std::string& origin);
    Step inUserMode(Step step, bool isRecorded) const;
    void setUserMode(bool on);
    void setMatrixSize(const Argument& argument);
    void copyToMatrix(int matrix, const Value& value);
    std::size_t matrixArity(const Command& command) const;
    void calculateWithMatrices(std::string_view name, const std::string& origin);
    void changeMatrix(Matrix (*change)(const Matrix&), const std::string& origin);
    void multiplyMatrices(bool transposeY, const std::string& origin);
    void subtractProduct(const std::string& origin);
    void divideMatrices(const std::string& origin);
    void combineElements(char operation, const std::string& origin);
    void pushInverse(double factor, std::size_t operands, const std::string& origin);
    void pushDeterminant(const std::string& origin);
    bool runMatrixFunction(int number, const std::string& origin);
    int resultApartFrom(int x, int y) const;
    void finishMatrix(Matrix result, std::size_t operands, const std::string& origin);
    static std::string storedMatrix(const Matrix& matrix);
    static bool readMatrix(std::string_view text, Matrix& matrix);

    // The programs are in Programs.cpp.
    ProgramMemory& memory() { return model_ == Model::Financial ? state_.financial : state_.scientific; }
    const ProgramMemory& memory() const { return model_ == Model::Financial ? state_.financial : state_.scientific; }
    std::size_t find(const Argument& target, std::size_t from) const;
    void storeRoutine(std::span<const Step> steps);
    void addSteps(std::span<const Step> steps);
    void addTyped(std::string_view line, std::span<const Token> tokens);
    void deleteStep();
    void clearPrograms();
    void setProgramMode(bool on);
    void moveTo(const Argument& argument);
    void moveBack();
    void stepForward();
    void returnToStart();

    bool runLines(ProgramMemory& place, bool single);
    void runFromPrompt(const std::string& command);
    void callProgram(const Argument& label);
    void pause();
    double valueOfProgram(std::size_t line, double x);
    bool solve(const Argument& label, const std::string& origin);
    void integrateProgram(const Argument& label, const std::string& origin);

    // A program in the graph, with a calculator that has the registers and the settings as they
    // were. It starts with those at every point, on a copy, so it always gives the same curve.
    struct PlottedProgram
    {
        std::size_t line;
        std::shared_ptr<const Calculator> calculator;
    };
    Function functionOf(const PlottedProgram& program, std::string& failure) const;
    void plot(const Argument& label, bool isNew);
    void drawCurves(const Range& across, const Range& heights);
    void setGraphHeights();
    std::string programList() const;
    static std::string programText(const Lines& lines);
    static bool readProgram(std::string_view text, Model model, Lines& lines);
    static Lines convertPrograms(const std::map<char, Lines>& programs);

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
    Model model_ = Model::Scientific;
    AngleMode angleMode_ = AngleMode::Degrees;
    Display display_;
    bool dayFirst_ = false;
    bool programMode_ = false;
    bool userMode_ = false;
    std::uint64_t seed_;  // the ten digits of the last random number
    std::optional<Graph> graph_;
    std::vector<PlottedProgram> plotted_;  // the programs of its curves
    Listener listener_;

    // About the last line of input.
    bool reportLoan_ = false;
    bool reportCashFlow_ = false;
    std::size_t stoppedAt_ = 0;
    std::size_t stoppedPosition_ = 0;  // where r/s goes on from there
    std::optional<SteppedLine> steppedOver_;
    std::size_t linesAdded_ = 0;
    std::string programNote_;
    std::string matrixNote_;
    bool drewGraph_ = false;

    std::size_t line_ = 0;    // the line of a program that ran last
    int depth_ = 0;           // how many programs are running, one inside another
    bool canStop_ = false;    // the one that is running can go on later
    bool stopping_ = false;   // and has been asked to stop
    long long steps_ = 0;     // how many steps the current line has run
    std::chrono::steady_clock::time_point deadline_;  // when to give up on the line
};
