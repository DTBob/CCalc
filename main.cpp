#include "Calculator.h"
#include "LineEditor.h"
#include "MemoryFile.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
    constexpr std::size_t MaxLevelsShown = 10;

    // Handled here instead of by the calculator, and only when alone on a line.
    constexpr Calculator::Suggestion ConsoleCommands[] = {
        { "help", "list the commands" },
        { "mem", "show what is stored" },
        { "quit", "leave the calculator" },
        { "exit", "leave the calculator" },
    };

    std::string toLower(std::string text)
    {
        std::ranges::transform(text, text.begin(),
            [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
        return text;
    }

    // Trims the line and makes it lower case.
    std::string normalize(const std::string& line)
    {
        constexpr const char* Blanks = " \t\r";
        const std::size_t first = line.find_first_not_of(Blanks);
        if (first == std::string::npos)
            return {};
        return toLower(line.substr(first, line.find_last_not_of(Blanks) - first + 1));
    }

    // ANSI colour codes; 0 is the console's normal colour.
    int colourOf(Calculator::Token::Kind kind)
    {
        using Kind = Calculator::Token::Kind;
        switch (kind)
        {
        case Kind::Number:   return 96;  // cyan
        case Kind::Operator: return 95;  // magenta
        case Kind::Function: return 93;  // yellow
        case Kind::Constant: return 92;  // green
        case Kind::Invalid:  return 91;  // red
        default:             return 0;
        }
    }

    std::vector<LineEditor::Span> highlight(const std::string& line)
    {
        using Kind = Calculator::Token::Kind;

        const std::string whole = normalize(line);
        bool startsConsoleCommand = false;
        for (const auto& command : ConsoleCommands)
        {
            if (whole == command.name)
                return { { 0, line.size(), colourOf(Kind::Function) } };
            startsConsoleCommand |= command.name.starts_with(whole);
        }
        if (whole == "?")
            return { { 0, line.size(), colourOf(Kind::Function) } };

        std::vector<LineEditor::Span> spans;
        for (const auto& token : Calculator::tokenize(toLower(line)))
        {
            const bool unfinished = token.kind == Kind::Invalid && startsConsoleCommand;
            spans.push_back({ token.begin, token.length, colourOf(unfinished ? Kind::Unfinished : token.kind) });
        }
        return spans;
    }

    // Offers the commands that start with the name just before the cursor.
    LineEditor::Completion complete(const std::string& line, std::size_t cursor)
    {
        const std::string typed = toLower(line.substr(0, cursor));
        const auto tokens = Calculator::tokenize(typed);
        if (tokens.empty() || tokens.back().begin + tokens.back().length != cursor)
            return {};
        if (cursor < line.size() && std::isalnum(static_cast<unsigned char>(line[cursor])))
            return {};  // in the middle of a name

        LineEditor::Completion completion;
        completion.begin = tokens.back().begin;
        const std::string word = typed.substr(completion.begin);
        if (!std::isalpha(static_cast<unsigned char>(word.front())))
            return {};

        const auto offer = [&](const Calculator::Suggestion& suggestion)
        {
            completion.options.push_back({ std::string(suggestion.name), std::string(suggestion.help) });
        };
        std::ranges::for_each(Calculator::suggestions(word), offer);
        for (const auto& command : ConsoleCommands)
        {
            if (normalize(line) == word && command.name.starts_with(word))
                offer(command);
        }
        std::ranges::sort(completion.options, {}, &LineEditor::Option::text);

        if (completion.options.size() == 1 && completion.options.front().text == word)
            return {};  // nothing left to add
        return completion;
    }

    // What F1 to F10 type. They follow the order of the digits on the keyboard.
    std::vector<std::string> functionKeys()
    {
        std::vector<std::string> commands;
        for (const char program : std::string_view("1234567890"))
            commands.push_back(std::format("gsb {}", program));
        return commands;
    }

    // Runs a line without waiting for Enter once more typing could not change it.
    // quit and exit do wait, because leaving loses the stack.
    bool runsAtOnce(const std::string& line)
    {
        const std::string whole = normalize(line);
        return whole == "help" || whole == "?" || whole == "mem" || Calculator::readyToRun(toLower(line));
    }

    // Shows each value with the operation that gave it, if any.
    void printStack(const Calculator& calculator, bool useColour)
    {
        const auto& stack = calculator.stack();
        if (stack.empty())
        {
            std::cout << "  (empty)\n";
            return;
        }

        const std::size_t shown = std::min(stack.size(), MaxLevelsShown);
        if (shown < stack.size())
            std::cout << std::format("  ... {} more\n", stack.size() - shown);
        for (std::size_t level = shown; level > 0; --level)
        {
            const Calculator::Entry& entry = stack[stack.size() - level];
            std::cout << std::format("{:>4}: {}", level, calculator.formatInColumn(entry.value));
            if (!entry.origin.empty())
                std::cout << "   " << (useColour ? "\x1b[90m" : "") << entry.origin << (useColour ? "\x1b[0m" : "");
            std::cout << '\n';
        }
    }

    std::string promptFor(const Calculator& calculator)
    {
        std::string text;
        switch (calculator.angleMode())
        {
        case Calculator::AngleMode::Radians:  text = "RAD"; break;
        case Calculator::AngleMode::Gradians: text = "GRAD"; break;
        default:                              text = "DEG"; break;
        }
        return text + (calculator.complexMode() ? " COMPLEX> " : "> ");
    }

    void printHelp()
    {
        std::cout <<
            "\n"
            "Type a number and press Enter to put it on the stack. A command runs as soon\n"
            "as it is complete, so 100 Enter 200+ gives 300. Press Space or Enter after a\n"
            "name that could be longer, such as sin (or sinh), and after a - that could\n"
            "start a negative number.\n"
            "\n"
            "Spaces are only needed between two numbers, and between a name and a number\n"
            "or name after it:  30sin   2 3 4*+   9 sqrt 2*\n"
            "x is level 1 (the last value entered) and y is level 2. Beside each value on\n"
            "the stack is the operation that gave it.\n"
            "\n"
            "Some commands need one more character: n is a digit, and r and p are a digit\n"
            "or a letter.  fix 2   5 sto a   rcl a\n"
            "A program is a line of steps with a name. This one is x squared minus 2, and\n"
            "solve finds where it is 0:  lbl a sq 2 - rtn   1 2 solve a\n"
            "In a program, the step after a test such as x<0? is skipped if the test is\n"
            "false, and gto jumps to a lbl. This one counts down from x and adds up:\n"
            "  lbl s sto i drop 0 lbl b rcl i + dse i gto b rtn   10 gsb s\n"
            "A program stops at r/s so that you can type a number. Then r/s goes on:\n"
            "  lbl t 0 lbl b r/s + gto b rtn   gsb t   5 r/s   7 r/s\n"
            "3 4 i is the complex number 3 + 4i. In complex mode, -1 sqrt has an answer,\n"
            "and sin, cos and so on work in radians.\n"
            "This loan is for 30 years at 6% a year, so pmt gives the monthly payment:\n"
            "  30 years 6 apr 250000 pv 0 fv pmt\n"
            "n, i%, pv, pmt and fv store the number before them. Straight after another of\n"
            "these they work out their own value. Money you pay out is negative.\n"
            "Registers and programs are still there the next time you start CCalc.\n"
            "\n"
            << Calculator::commandHelp() <<
            "Other\n"
            "  Enter      on an empty line, copies level 1. The first Enter after a\n"
            "             command that ran by itself is ignored.\n"
            "  Tab        finish the name being typed; again for the next one listed\n"
            "  Up, Down   go back to earlier lines\n"
            "  F1 to F9   run programs 1 to 9: F1 is short for gsb 1. F10 runs program 0.\n"
            "  mem        show the registers, statistics, programs and financial values\n"
            "  help, ?    this list\n"
            "  quit, exit leave the calculator\n"
            "\n"
            "From a command prompt, ccalc 100 200 + prints 300 and exits. Put the\n"
            "expression in quotes if it uses characters special to your shell, such\n"
            "as ^ in cmd or * in bash:  ccalc \"2 10^\"\n"
            "\n";
    }

    // Puts back the registers and programs of earlier sessions.
    void restoreMemory(Calculator& calculator, const MemoryFile& memory)
    {
        try
        {
            for (const auto& [name, text] : memory.read())
            {
                if (!calculator.restore(name, text))
                    std::cerr << std::format("Warning: this saved item makes no sense and was left out: {} = {}\n", name, text);
            }
        }
        catch (const std::runtime_error& error)
        {
            std::cerr << "Warning: " << error.what() << '\n';
        }
    }

    // Saves the registers and programs whenever they change, so that nothing is lost
    // if the window is closed.
    class MemorySaver
    {
    public:
        MemorySaver(const Calculator& calculator, const MemoryFile& memory)
            : calculator_(calculator), memory_(memory), saved_(calculator.stored()) {}

        void saveChanges()
        {
            const MemoryFile::Values current = calculator_.stored();
            if (current == saved_)
                return;
            try
            {
                memory_.write(saved_, current);
                saved_ = current;
                failed_ = false;
            }
            catch (const std::runtime_error& error)
            {
                if (!failed_)  // say so once, but keep trying
                    std::cerr << "  Warning: " << error.what() << '\n';
                failed_ = true;
            }
        }

    private:
        const Calculator& calculator_;
        const MemoryFile& memory_;
        MemoryFile::Values saved_;
        bool failed_ = false;
    };

    // Dates start in the order that Windows uses for the user's region.
    bool regionPutsDayFirst()
    {
        DWORD order = 0;  // 0 is month, day, year; 1 is day, month, year; 2 is year, month, day
        const int read = GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IDATE | LOCALE_RETURN_NUMBER,
            reinterpret_cast<wchar_t*>(&order), sizeof(order) / sizeof(wchar_t));
        return read > 0 && order == 1;
    }

    // Evaluates the command-line arguments as one line and prints the values left
    // on the stack, one per line with level 1 last. Returns the exit code.
    int runArguments(int argc, char* argv[])
    {
        std::string arguments;
        for (int i = 1; i < argc; ++i)
        {
            arguments += argv[i];
            arguments += ' ';
        }

        const std::string line = normalize(arguments);
        if (line == "help" || line == "?" || line == "--help" || line == "-h" || line == "/?")
        {
            printHelp();
            return 0;
        }

        Calculator calculator;
        calculator.setDayFirst(regionPutsDayFirst());
        restoreMemory(calculator, MemoryFile());
        try
        {
            calculator.evaluate(line);
        }
        catch (const CalcError& error)
        {
            std::cerr << "Error: " << error.what() << '\n';
            return 1;
        }

        if (const char name = calculator.waitingProgram())
        {
            std::cerr << std::format("Error: program {} is still waiting for r/s\n", name);
            return 1;
        }

        for (const Calculator::Entry& entry : calculator.stack())
            std::cout << calculator.format(entry.value) << '\n';
        return 0;
    }
}

int main(int argc, char* argv[])
{
    if (argc > 1)
        return runArguments(argc, argv);

    Calculator calculator;
    calculator.setDayFirst(regionPutsDayFirst());
    std::cout << "CCalc - RPN calculator. Type help for commands, quit to leave.\n";

    LineEditor editor(highlight, complete, runsAtOnce, functionKeys());
    const MemoryFile memory;
    restoreMemory(calculator, memory);
    MemorySaver saver(calculator, memory);
    if (editor.interactive() && !calculator.stored().empty())
        std::cout << "Your registers and programs from last time are here. Type mem to see them.\n";

    std::string input;
    while (editor.readLine(promptFor(calculator), input))
    {
        std::string line = normalize(input);
        if (line == "quit" || line == "exit")
            break;
        if (line == "help" || line == "?")
        {
            printHelp();
            continue;
        }
        if (line == "mem")
        {
            const std::string stored = calculator.memoryList();
            std::cout << (stored.empty() ? "  (nothing stored)\n" : stored);
            continue;
        }
        if (line.empty())
        {
            if (calculator.stack().empty())
                continue;
            line = "dup";
        }

        const std::size_t dataBefore = calculator.dataCount();
        try
        {
            calculator.evaluate(line);
        }
        catch (const CalcError& error)
        {
            std::cout << "  Error: " << error.what() << '\n';
        }
        if (const std::size_t count = calculator.dataCount(); count != dataBefore)
            std::cout << std::format("  {} data point{}\n", count, count == 1 ? "" : "s");
        std::cout << calculator.financialReport();
        if (const char name = calculator.waitingProgram())
            std::cout << std::format("  Program {} is waiting. Type r/s to go on.\n", name);
        printStack(calculator, editor.interactive());
        if (editor.interactive())
            saver.saveChanges();
    }
}
