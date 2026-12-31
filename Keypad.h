#pragma once

#include "Calculator.h"
#include "InputLine.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

// The keys of the window, in the places they have on the HP-15C and the HP-12C. A key only
// types commands into the line of input, so it can do nothing that typing cannot. This
// does not draw anything, and it does not run the commands either.
class Keypad
{
public:
    using Page = Calculator::Model;
    enum class Shift { None, Gold, Blue };

    enum class Action
    {
        None,
        Command,           // type the command, and run the line if it is complete
        Alone,             // run the command by itself, whatever has been typed
        Digit,             // or the decimal point
        Enter,
        ChangeSign,
        Exponent,
        Backspace,
        ClearX,
        Undo,
        Gold,
        Blue,
        CancelPrefix,
        Hyperbolic,        // applies to the SIN, COS or TAN that comes next
        InverseHyperbolic,
        Indirect           // (i), which only follows commands such as sto
    };

    // One of the up to three things that a key does.
    struct Face
    {
        constexpr Face() = default;
        constexpr Face(const wchar_t* label, std::string_view command, std::string_view help = {})
            : label(label), command(command), help(help), action(Action::Command) {}
        constexpr Face(const wchar_t* label, Action action, std::string_view command, std::string_view help = {})
            : label(label), command(command), help(help), action(action) {}

        const wchar_t* label = L"";
        std::string_view command;
        std::string_view help;  // empty if the command itself has help
        Action action = Action::None;
    };

    struct Key
    {
        Face white;
        Face gold;
        Face blue;
    };

    static constexpr int Columns = 10;
    static constexpr int Rows = 4;

    // Where a key is, counting from 0. ENTER is two rows high.
    struct Place
    {
        int column = 0;
        int row = 0;
        int rows = 1;
    };

    explicit Keypad(const Calculator& calculator) : calculator_(calculator) {}

    static std::span<const Key> keys(Page page);
    static Place placeOf(std::size_t key);

    // What a face does, such as "square root".
    static std::string describe(const Face& face);

    // The keys of one line of a program, by their rows and columns, as the HP calculators
    // show them: 42,21,11 is f LBL A. Commands without a key show their names.
    static std::string keycodes(const Calculator::Step& step, Page page);

    // The page follows the calculator, where either can be chosen by typing as well.
    Page page() const { return calculator_.model(); }

    Shift shift() const { return shift_; }

    // Whether the keys A to E work without f.
    bool user() const { return calculator_.userMode(); }

    // Forgets f, g or HYP. Returns false if none of them had been pressed.
    bool cancelShift();

    // Returns the line to run, which can be empty, or nothing if there is more to come.
    std::optional<std::string> press(const Key& key, InputLine& input);

    // Something to say about the last key, or empty.
    const std::string& message() const { return message_; }

    // Puts one of the completions in the line, as if there were a key for it.
    std::optional<std::string> choose(std::size_t option, InputLine& input) const;

    // Takes away an exponent that was started with EEX but has no digits.
    void finishNumber(InputLine& input) const;

    // What to press next, or empty if that could be anything.
    std::string hint(const InputLine& input) const;

private:
    enum class Hyperbolic { None, Plain, Inverse };

    std::optional<std::string> withArgument(const std::string& line, const Face& face) const;
    std::optional<std::string> pressDigit(const Face& face, InputLine& input) const;
    std::optional<std::string> pressEnter(InputLine& input) const;
    std::optional<std::string> changeSign(InputLine& input);
    std::optional<std::string> startExponent(InputLine& input);
    std::optional<std::string> erase(bool wholeNumber, InputLine& input) const;
    void cancelPrefix(InputLine& input);
    std::optional<std::string> type(std::string_view command, InputLine& input) const;
    std::optional<std::string> finish(const std::string& line, InputLine& input) const;

    std::optional<Calculator::Token> wordBeingTyped(const std::string& line) const;
    std::size_t numberBeingTyped(const std::string& line) const;
    std::string withoutLastWord(const std::string& line) const;
    std::string withoutExponent(const std::string& line) const;

    const Calculator& calculator_;
    Shift shift_ = Shift::None;
    Hyperbolic hyperbolic_ = Hyperbolic::None;
    std::string message_;
    std::string exponentLine_;  // the line after EEX, to tell 2e from 2 and the constant e
};
