#include "InputLine.h"
#include "LineEditor.h"
#include "Session.h"
#include "TextGraph.h"
#include "Window.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t MaxLevelsShown = 10;
    constexpr int MaxRowsShown = 20;  // of a matrix

    // Of a graph. In a console it is smaller or larger, to suit the size of that.
    constexpr int GraphColumns = 72;
    constexpr int GraphRows = 18;

    // Lets the user stop a program that is running, and shows x where the program pauses.
    class ProgramWatcher
    {
    public:
        ProgramWatcher(Calculator& calculator, bool interactive) : calculator_(calculator), interactive_(interactive)
        {
            Calculator::Listener listener;
            listener.pause = [this] { return pause(); };
            if (interactive_)
                listener.stopWanted = [this] { return stopWanted(); };
            before_ = calculator_.listen(listener);
        }

        ~ProgramWatcher() { calculator_.listen(before_); }

        ProgramWatcher(const ProgramWatcher&) = delete;
        ProgramWatcher& operator=(const ProgramWatcher&) = delete;

        // Keys that were pressed before the line runs do not stop it.
        void start()
        {
            started_ = Clock::now();
            keysBefore_ = interactive_ ? keysWaiting() : 0;
        }

        void finish()
        {
            if (std::exchange(saysRunning_, false))
                std::cout << "\r\x1b[K";
        }

    private:
        static std::size_t keysWaiting()
        {
            const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
            DWORD count = 0;
            if (!GetNumberOfConsoleInputEvents(input, &count) || count == 0)
                return 0;
            std::vector<INPUT_RECORD> records(count);
            PeekConsoleInputW(input, records.data(), count, &count);
            return std::count_if(records.begin(), records.begin() + count, [](const INPUT_RECORD& record)
            {
                if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown)
                    return false;
                const WORD key = record.Event.KeyEvent.wVirtualKeyCode;
                return key != VK_SHIFT && key != VK_CONTROL && key != VK_MENU && key != VK_CAPITAL;
            });
        }

        // The key that stops a program does nothing else.
        bool keyPressed() const
        {
            if (keysWaiting() <= keysBefore_)
                return false;
            FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE));
            return true;
        }

        bool stopWanted()
        {
            const Clock::time_point now = Clock::now();
            if (now - lastLook_ < 30ms)
                return false;
            lastLook_ = now;
            if (!saysRunning_ && now - started_ > 500ms)
            {
                std::cout << "  Running. Press any key to stop." << std::flush;
                saysRunning_ = true;
            }
            return keyPressed();
        }

        bool pause()
        {
            finish();
            if (!calculator_.stack().empty())
                std::cout << "  " << calculator_.format(calculator_.stack().back().value) << std::endl;
            for (const Clock::time_point end = Clock::now() + 1s; interactive_ && Clock::now() < end; Sleep(20))
            {
                if (keyPressed())
                    return true;
            }
            started_ = Clock::now();
            return false;
        }

        Calculator& calculator_;
        Calculator::Listener before_;
        bool interactive_;
        bool saysRunning_ = false;
        std::size_t keysBefore_ = 0;
        Clock::time_point started_;
        Clock::time_point lastLook_;
    };

    // Shows each value with the operation that gave it, if any, and all of a matrix in x.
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
            std::cout << std::format("{:>4}: {}", Calculator::levelName(level), calculator.formatInColumn(entry.value));
            if (!entry.origin.empty())
                std::cout << "   " << (useColour ? "\x1b[90m" : "") << entry.origin << (useColour ? "\x1b[0m" : "");
            std::cout << '\n';
        }
        if (const Calculator::Value& x = stack.back().value; x.isMatrix())
        {
            const std::string elements = calculator.matrixText(x.matrix());
            const bool isShort = std::ranges::count(elements, '\n') <= MaxRowsShown;
            std::cout << (isShort ? elements : "      mem shows its elements\n");
        }
    }

    // Terminals such as Windows Terminal find characters in other fonts if their own does
    // not have them. The older console of Windows, which has a window of its own, does not.
    bool canShowBraille()
    {
        wchar_t name[32] = L"";
        GetClassNameW(GetConsoleWindow(), name, static_cast<int>(std::size(name)));
        return std::wstring_view(name) == L"PseudoConsoleWindow";
    }

    void printGraph(const Graph& graph, bool isConsole)
    {
        if (!isConsole)
        {
            const std::wstring text = textGraph(graph, GraphColumns, GraphRows, TextStyle::Plain);
            std::string plain;
            std::ranges::transform(text, std::back_inserter(plain), [](wchar_t c) { return static_cast<char>(c); });
            std::cout << plain;
            return;
        }

        // The last column stays free, because writing there could wrap, and some rows do too, for
        // the labels and the stack.
        const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
        CONSOLE_SCREEN_BUFFER_INFO info{};
        GetConsoleScreenBufferInfo(output, &info);
        const int columns = std::clamp(info.srWindow.Right - info.srWindow.Left, 30, 100);
        const int rows = std::clamp(info.srWindow.Bottom - info.srWindow.Top - 8, 6, 24);
        const std::wstring text = textGraph(graph, columns, rows, canShowBraille() ? TextStyle::Braille : TextStyle::Blocks);
        std::cout << std::flush;
        DWORD written = 0;
        WriteConsoleW(output, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    }

    void printOutcome(const Session::Outcome& outcome, const Calculator& calculator, bool useColour)
    {
        using Kind = Session::Outcome::Kind;
        if (outcome.showsGraph)
            printGraph(*calculator.graph(), useColour);
        if (!outcome.error.empty())
            std::cout << "  Error: " << outcome.error << '\n';
        for (const std::string& note : outcome.notes)
            std::cout << "  " << note << '\n';
        std::cout << outcome.text;
        if (outcome.kind == Kind::Calculated || outcome.kind == Kind::OpenWindow)
            printStack(calculator, useColour);
    }

    void printWarnings(const std::vector<std::string>& warnings)
    {
        for (const std::string& warning : warnings)
            std::cerr << "Warning: " << warning << '\n';
    }

    // Lets the user carry on in the window, with the same stack, until it is closed.
    void openWindow(Session& session, InputLine& input, bool startsWithGuide)
    {
        std::cout << "  Opening the window. Close it to go on here." << std::endl;
        try
        {
            showWindow(session, input, startsWithGuide);
        }
        catch (const std::runtime_error& error)
        {
            std::cout << "  Error: " << error.what() << '\n';
        }
    }

    // CCalc ui, or CCalc guide. A program that the console waits for would keep it busy for as long as
    // the window is open, so another one without a console shows the window.
    int runWindow(bool startsWithGuide)
    {
        try
        {
            if (GetConsoleCP() != 0)
            {
                startWindowAlone(startsWithGuide);
                return 0;
            }

            Session session;
            InputLine input(session.language());
            std::string warnings;
            for (const std::string& warning : session.restoreMemory())
                warnings += (warnings.empty() ? "" : "   ") + warning;
            showWindow(session, input, startsWithGuide, warnings);
            return 0;
        }
        catch (const std::runtime_error& error)
        {
            std::cerr << "Error: " << error.what() << '\n';
            return 1;
        }
    }

    // Evaluates the command-line arguments as one line and prints the values left
    // on the stack, one per line with x last, or the rows of a matrix. If the line drew a
    // graph, that comes first. Returns the exit code.
    int runArguments(int argc, char* argv[])
    {
        std::string arguments;
        for (int i = 1; i < argc; ++i)
        {
            arguments += argv[i];
            arguments += ' ';
        }

        const std::string line = Session::normalize(arguments);
        if (line == "help" || line == "?" || line == "--help" || line == "-h" || line == "/?")
        {
            std::cout << Session::help();
            return 0;
        }
        if (line == "about" || line == "version")
        {
            std::cout << Session::about();
            return 0;
        }
        if (line == "--version" || line == "-v")
        {
            std::cout << Session::version() << '\n';
            return 0;
        }
        if (line == "ui" || line == "guide")
            return runWindow(line == "guide");

        Session session;
        printWarnings(session.restoreMemory());
        Calculator& calculator = session.calculator();
        try
        {
            calculator.evaluate(line);
        }
        catch (const CalcError& error)
        {
            std::cerr << "Error: " << error.what() << '\n';
            return 1;
        }

        if (const std::size_t stopped = calculator.stoppedAt())
        {
            std::cerr << std::format("Error: the program is still waiting for r/s, at line {}\n", calculator.lineNumber(stopped));
            return 1;
        }

        if (calculator.drewGraph())
            printGraph(*calculator.graph(), false);
        for (const Calculator::Entry& entry : calculator.stack())
        {
            if (entry.value.isMatrix())
                std::cout << calculator.matrixText(entry.value.matrix());
            else
                std::cout << calculator.format(entry.value) << '\n';
        }
        return 0;
    }
}

int main(int argc, char* argv[])
{
    if (argc > 1)
        return runArguments(argc, argv);

    std::cout << Session::version() << " - RPN calculator. Type help for commands, quit to leave.\n";

    Session session;
    InputLine input(session.language());
    LineEditor editor(input);
    printWarnings(session.restoreMemory());
    const Calculator& calculator = session.calculator();
    if (editor.interactive() && session.hasMemory())
        std::cout << "Your registers, matrices and programs from last time are here. Type mem to see them.\n";

    ProgramWatcher watcher(session.calculator(), editor.interactive());
    std::string line;
    while (editor.readLine(session.prompt(), line))
    {
        watcher.start();
        const Session::Outcome outcome = session.enter(line);
        watcher.finish();
        if (outcome.kind == Session::Outcome::Kind::Quit)
            break;
        if (outcome.kind == Session::Outcome::Kind::OpenWindow)
            openWindow(session, input, outcome.showsGuide);
        printOutcome(outcome, calculator, editor.interactive());
        if (editor.interactive())
        {
            if (const std::string warning = session.saveMemory(); !warning.empty())
                std::cerr << "  Warning: " << warning << '\n';
        }
    }
}
