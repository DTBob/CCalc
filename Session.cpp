#include "Session.h"

#include "Keypad.h"
#include "Version.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <utility>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
    // Handled here instead of by the calculator, and only when alone on a line.
    constexpr Calculator::Suggestion LineCommands[] = {
        { "help", "list the commands" },
        { "guide", "open the full guide, with examples" },
        { "about", "show the version and the licence" },
        { "version", "show the version and the licence" },
        { "mem", "show what is stored" },
        { "list", "show the lines of the program" },
        { "graph", "show the graph again" },
        { "ui", "open a window with keys" },
        { "quit", "leave the calculator" },
        { "exit", "leave the calculator" },
    };

    std::string toLower(std::string text)
    {
        std::ranges::transform(text, text.begin(),
            [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
        return text;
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

    std::vector<InputLine::Span> highlight(const Calculator& calculator, const std::string& line)
    {
        using Kind = Calculator::Token::Kind;

        const std::string whole = Session::normalize(line);
        bool startsLineCommand = false;
        for (const auto& command : LineCommands)
        {
            if (whole == command.name)
                return { { 0, line.size(), colourOf(Kind::Function) } };
            startsLineCommand |= command.name.starts_with(whole);
        }
        if (whole == "?")
            return { { 0, line.size(), colourOf(Kind::Function) } };

        std::vector<InputLine::Span> spans;
        for (const auto& token : calculator.tokenize(line))
        {
            const bool unfinished = token.kind == Kind::Invalid && startsLineCommand;
            spans.push_back({ token.begin, token.length, colourOf(unfinished ? Kind::Unfinished : token.kind) });
        }
        return spans;
    }

    // Offers the commands that start with the name just before the cursor.
    InputLine::Completion complete(const Calculator& calculator, const std::string& line, std::size_t cursor)
    {
        const std::string typed = toLower(line.substr(0, cursor));
        const auto tokens = calculator.tokenize(typed);
        if (tokens.empty() || tokens.back().begin + tokens.back().length != cursor)
            return {};
        if (cursor < line.size() && std::isalnum(static_cast<unsigned char>(line[cursor])))
            return {};  // in the middle of a name

        InputLine::Completion completion;
        completion.begin = tokens.back().begin;
        const std::string word = typed.substr(completion.begin);
        if (!std::isalpha(static_cast<unsigned char>(word.front())))
            return {};

        const auto offer = [&](const Calculator::Suggestion& suggestion)
        {
            completion.options.push_back({ std::string(suggestion.name), std::string(suggestion.help) });
        };
        std::ranges::for_each(Calculator::suggestions(word), offer);
        for (const auto& command : LineCommands)
        {
            if (Session::normalize(line) == word && command.name.starts_with(word))
                offer(command);
        }
        std::ranges::sort(completion.options, {}, &InputLine::Option::text);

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
    bool runsAtOnce(const Calculator& calculator, const std::string& line)
    {
        const std::string whole = Session::normalize(line);
        const bool isLineCommand = whole == "?" || std::ranges::find(LineCommands, whole, &Calculator::Suggestion::name) != std::end(LineCommands);
        return isLineCommand ? whole != "quit" && whole != "exit" : calculator.readyToRun(toLower(line));
    }

    // Dates start in the order that Windows uses for the user's region.
    bool regionPutsDayFirst()
    {
        DWORD order = 0;  // 0 is month, day, year; 1 is day, month, year; 2 is year, month, day
        const int read = GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IDATE | LOCALE_RETURN_NUMBER,
            reinterpret_cast<wchar_t*>(&order), sizeof(order) / sizeof(wchar_t));
        return read > 0 && order == 1;
    }
}

Session::Session()
    : saved_(calculator_.stored())
{
    calculator_.setDayFirst(regionPutsDayFirst());
}

InputLine::Language Session::language() const
{
    return {
        [this](const std::string& line) { return highlight(calculator_, line); },
        [this](const std::string& line, std::size_t cursor) { return complete(calculator_, line, cursor); },
        [this](const std::string& line) { return runsAtOnce(calculator_, line); },
        functionKeys()
    };
}

std::string Session::normalize(const std::string& line)
{
    constexpr const char* Blanks = " \t\r";
    const std::size_t first = line.find_first_not_of(Blanks);
    if (first == std::string::npos)
        return {};
    return toLower(line.substr(first, line.find_last_not_of(Blanks) - first + 1));
}

std::string Session::prompt() const
{
    std::string text = calculator_.model() == Calculator::Model::Financial ? "FIN " : "";
    if (calculator_.programMode())
        return text + "PRGM> ";
    switch (calculator_.angleMode())
    {
    case Calculator::AngleMode::Radians:  text += "RAD"; break;
    case Calculator::AngleMode::Gradians: text += "GRAD"; break;
    default:                              text += "DEG"; break;
    }
    if (calculator_.userMode())
        text += " USER";
    return text + (calculator_.complexMode() ? " COMPLEX> " : "> ");
}

std::string Session::programLine(std::size_t line) const
{
    return line == 0 ? calculator_.lineLabel(0) : programLine(line, calculator_.programLines()[line - 1]);
}

std::string Session::programLine(std::size_t line, const Calculator::Step& step) const
{
    return std::format("{}{:>9}   {}", calculator_.lineLabel(line, step), Keypad::keycodes(step, calculator_.model()), Calculator::stepName(step));
}

std::string Session::programText(std::size_t first, std::size_t last) const
{
    std::string text;
    for (std::size_t line = first; line <= last; ++line)
        text += std::format("{} {}\n", line == calculator_.programPosition() ? '>' : ' ', programLine(line));
    return text;
}

Session::Outcome Session::enter(const std::string& input)
{
    return run(calculator_.withEnter(normalize(input)));
}

Session::Outcome Session::run(const std::string& input)
{
    using Kind = Outcome::Kind;

    const std::string line = normalize(input);
    if (line == "quit" || line == "exit")
        return { Kind::Quit };
    if (line == "ui")
        return { Kind::OpenWindow };
    if (line == "guide")
        return { .kind = Kind::OpenWindow, .showsGuide = true };
    if (line == "help" || line == "?")
        return { Kind::Text, help() };
    if (line == "about" || line == "version")
        return { Kind::Text, about() };
    if (line == "mem")
    {
        const std::string stored = calculator_.memoryList();
        return { Kind::Text, stored.empty() ? "  (nothing stored)\n" : stored };
    }
    if (line == "list")
        return { Kind::Text, programText(0, calculator_.programLines().size()) };
    if (line == "graph")
    {
        if (!calculator_.graph())
            return { .kind = Kind::Text, .error = "there is no graph yet; plot draws one, as in -3 3 plot a" };
        return { .kind = Kind::Text, .showsGraph = true };
    }
    if (line.empty())
        return { Kind::Nothing };

    Outcome outcome{ Kind::Calculated };
    try
    {
        calculator_.evaluate(line);
    }
    catch (const CalcError& error)
    {
        outcome.error = error.what();
    }

    outcome.showsGraph = calculator_.drewGraph();
    for (const std::string& report : { calculator_.cashFlowReport(), calculator_.loanReport(), calculator_.programNote(), calculator_.matrixNote() })
    {
        if (!report.empty())
            outcome.notes.push_back(report);
    }
    if (const auto& stepped = calculator_.steppedOver())
        outcome.notes.push_back(programLine(stepped->line, stepped->step));
    if (const std::size_t stopped = calculator_.stoppedAt())
        outcome.notes.push_back(std::format("Stopped at line {}. Type r/s to go on.", calculator_.lineNumber(stopped)));
    if (calculator_.programMode())
    {
        // The lines that were just added, or else the one it is at.
        const std::size_t position = calculator_.programPosition();
        const std::size_t added = std::max<std::size_t>(calculator_.linesAdded(), 1);
        outcome.kind = Kind::Program;
        outcome.text = programText(position == 0 ? 0 : position + 1 - added, position);
    }
    return outcome;
}

std::vector<std::string> Session::restoreMemory()
{
    std::vector<std::string> warnings;
    try
    {
        const MemoryFile::Values values = memory_.read();
        for (const std::string& name : calculator_.restore(values))
            warnings.push_back(std::format("this saved item makes no sense and was left out: {} = {}", name, values.at(name)));
    }
    catch (const std::runtime_error& error)
    {
        warnings.push_back(error.what());
    }
    saved_ = calculator_.stored();
    return warnings;
}

bool Session::hasMemory() const
{
    return std::ranges::any_of(saved_, [](const auto& item) { return !item.second.empty(); });
}

std::string Session::saveMemory()
{
    const MemoryFile::Values current = calculator_.stored();
    if (current == saved_)
        return {};
    try
    {
        memory_.write(saved_, current);
        saved_ = current;
        saveFailed_ = false;
    }
    catch (const std::runtime_error& error)
    {
        if (!std::exchange(saveFailed_, true))  // say so once, but keep trying
            return error.what();
    }
    return {};
}

std::string Session::version()
{
    return "CCalc " CCALC_VERSION;
}

std::string Session::about()
{
    return
        "  " + version() + "\n"
        "  An RPN calculator for Windows that follows the HP-15C and HP-12C\n"
        "  " CCALC_COPYRIGHT ", MIT License\n"
        "\n"
        "  The newest version is at\n"
        "  https://github.com/DTBob/CCalc/releases/latest\n";
}

std::string Session::help()
{
    return
        "\n"
        "This is a summary. Type guide to read the full guide, with many more examples.\n"
        "\n"
        "Type a number and press Enter to put it on the stack. As on the HP calculators,\n"
        "Enter copies it, and the next number takes the place of the copy. A command\n"
        "runs as soon as it is complete, so 100 Enter 200+ gives 300. Press Space or\n"
        "Enter after a name that could be longer, such as sin (or sinh), and after a -\n"
        "that could start a negative number.\n"
        "\n"
        "Spaces are only needed between two numbers, and between a name and a number\n"
        "or name after it:  30sin   2 3 4*+   9 sqrt 2*\n"
        "The bottom of the stack is X, the last value. Above it are Y, Z and T, and then\n"
        "5, 6 and so on. Beside each value is the operation that gave it.\n"
        "\n"
        "Some commands need one more thing. n is a digit. p is a label: 0 to 9, .0 to\n"
        ".9, or a letter other than i. r is a register: 0 to 9, .0 to .9 or a letter, or\n"
        "(i) for the one whose number, 0 to 65, is in register i. m is a matrix, a to e.\n"
        "  fix 2   5 sto a   rcl a   7 sto .3\n"
        "3 4 i is the complex number 3 + 4i. In complex mode, -1 sqrt has an answer,\n"
        "and sin, cos and so on work in radians.\n"
        "This loan is for 30 years at 6% a year, so pmt gives the monthly payment:\n"
        "  30 years 6 apr 250000 pv 0 fv pmt\n"
        "n, i%, pv, pmt and fv store the number before them. Straight after another of\n"
        "these they work out their own value. Money you pay out is negative.\n"
        "\n"
        "This solves 3x + 2y = 16 and x - y = 2. The answers, 4 and 2, are in matrix c:\n"
        "  2 2 dim a matrix 1   3 stou a 2 stou a 1 stou a -1 stou a\n"
        "  2 1 dim b matrix 1   16 stou b 2 stou b\n"
        "  result c   rcl matrix b rcl matrix a /\n"
        "Once matrix a has a size, sto a and rcl a are for one element of it, in the row\n"
        "and column that registers 0 and 1 hold. After user, they also go on to the next\n"
        "one, as stou and rclu always do. + - * / inv and chs work with matrices too.\n"
        "  matrix 0   remove all matrices        matrix 1   go to the first element\n"
        "  matrix 2   complex x to its full form matrix 3   back from the full form\n"
        "  matrix 4   transpose x                matrix 5   y transposed, times x\n"
        "  matrix 6   result matrix - yx         matrix 7   row norm of x\n"
        "  matrix 8   Frobenius norm of x        matrix 9   determinant of x\n"
        "\n"
        "A program is a list of steps from lbl to rtn. It can be typed as one line. This\n"
        "one is x squared minus 2, and solve finds where it is 0:\n"
        "  lbl a sq 2 - rtn   3 gsb a   1 2 solve a\n"
        "The step after a test such as x<0? only runs if the test is true, and gto goes\n"
        "to a lbl. This one counts down from x and adds up:\n"
        "  lbl s sto i clx lbl b rcl i + dse i gto b rtn   10 gsb s\n"
        "A program stops at r/s, so that you can type a number. Then r/s goes on. After\n"
        "an error, it goes on with the next line.\n"
        "In program mode, which p/r turns on and off, every step you type becomes a line\n"
        "after the current one. sst and bst move by a line, gto -005 moves to line 005,\n"
        "and del deletes the current line. list shows all the lines.\n"
        "financial works like an HP-12C, with a program of its own: lines 01 to 99 and\n"
        "no labels. gto 07 jumps to line 07, and r/s runs it from the current line.\n"
        "scientific goes back to the programs with labels.\n"
        "Any key stops a program that is running.\n"
        "Registers, matrices and programs are still there the next time you start CCalc.\n"
        "\n"
        + Calculator::commandHelp() +
        "Other\n"
        "  Enter      runs the line, or copies x if the line is empty\n"
        "  Tab        finish the name being typed; again for the next one listed\n"
        "  Up, Down   go back to earlier lines\n"
        "  F1 to F9   run programs 1 to 9: F1 is short for gsb 1. F10 runs program 0.\n"
        "  mem        show the registers, matrices, programs and financial values\n"
        "  list       show the lines of the program\n"
        "  graph      show the graph again\n"
        "  ui         open a window with keys to click, like an HP-15C or HP-12C\n"
        "  guide      open the full guide, with examples, in the window\n"
        "  help, ?    this list\n"
        "  about      show the version and the licence; version does the same\n"
        "  quit, exit leave the calculator\n"
        "\n"
        "From a command prompt, ccalc 100 200 + prints 300 and exits. Put the\n"
        "expression in quotes if it uses characters special to your shell, such\n"
        "as ^ in cmd or * in bash:  ccalc \"2 10^\"\n"
        "ccalc ui opens the window without keeping the command prompt busy, and\n"
        "ccalc guide does the same with the guide in it. ccalc --version prints\n"
        "the version.\n"
        "\n";
}
