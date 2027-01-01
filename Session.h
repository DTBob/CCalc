#pragma once

#include "Calculator.h"
#include "InputLine.h"
#include "MemoryFile.h"

#include <string>
#include <vector>

// A calculator with what the console and the window have in common: the commands that
// only work alone on a line, and what is kept between sessions. It does no I/O apart
// from the memory file.
class Session
{
public:
    // What came of a line of input.
    struct Outcome
    {
        enum class Kind
        {
            Nothing,     // the line and the stack are both empty
            Calculated,  // the stack is worth showing again
            Program,     // in program mode, so that a line of the program is
            Text,        // help, about, mem or list
            OpenWindow,
            Quit
        };

        Kind kind = Kind::Nothing;
        std::string text;                // for Text and Program
        std::string error;               // why the calculation stopped, or empty
        std::vector<std::string> notes;  // more about the result, a line each
        bool showsGraph = false;         // the calculator has a graph to show with it
        bool showsGuide = false;         // in the window
    };

    Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    Calculator& calculator() { return calculator_; }
    const Calculator& calculator() const { return calculator_; }

    Outcome run(const std::string& input);

    // The same for a line that ended with the Enter key, which has a meaning of its own.
    Outcome enter(const std::string& input);

    // Such as "DEG> ".
    std::string prompt() const;

    // One line of the program with its keys, such as "001- 42,21,11   lbl a".
    std::string programLine(std::size_t line) const;

    // Puts back the registers, matrices and programs of earlier sessions. Returns any warnings.
    std::vector<std::string> restoreMemory();

    // Whether there was anything to put back.
    bool hasMemory() const;

    // Saves the registers, matrices and programs if they have changed, so that nothing is lost if
    // the window is closed. Returns a warning if that fails for the first time.
    std::string saveMemory();

    // The colours and completions for a line of input, and what F1 to F10 type. They
    // need this session for as long as they are in use.
    InputLine::Language language() const;

    // Trims the line and makes it lower case.
    static std::string normalize(const std::string& line);

    static std::string help();

    // Such as "CCalc 1.6.0".
    static std::string version();

    // The version, the licence and where to get a newer one.
    static std::string about();

private:
    std::string programLine(std::size_t line, const Calculator::Step& step) const;
    std::string programText(std::size_t first, std::size_t last) const;

    Calculator calculator_;
    MemoryFile memory_;
    MemoryFile::Values saved_;
    bool saveFailed_ = false;
};
