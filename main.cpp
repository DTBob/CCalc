#include "Calculator.h"

#include <algorithm>
#include <format>
#include <iostream>
#include <string>

namespace
{
    constexpr std::size_t MaxLevelsShown = 10;

    // Trims the line and makes it lower case.
    std::string normalize(const std::string& line)
    {
        constexpr const char* Blanks = " \t\r";
        const std::size_t first = line.find_first_not_of(Blanks);
        if (first == std::string::npos)
            return {};

        std::string result = line.substr(first, line.find_last_not_of(Blanks) - first + 1);
        std::ranges::transform(result, result.begin(),
            [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
        return result;
    }

    void printStack(const Calculator& calculator)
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
            std::cout << std::format("{:>4}: {:>22.15g}\n", level, stack[stack.size() - level]);
    }

    void printHelp()
    {
        std::cout <<
            "\n"
            "Type numbers and commands, then press Enter. Spaces are only needed to\n"
            "separate two numbers or two names:  100 200+   30sin   2 3 4*+\n"
            "x is level 1 (the last value entered) and y is level 2.\n"
            "\n"
            << Calculator::commandHelp() <<
            "Other\n"
            "  Enter      on an empty line, copies level 1\n"
            "  help, ?    this list\n"
            "  quit, exit leave the calculator\n"
            "\n"
            "From a command prompt, ccalc 100 200 + prints 300 and exits. Put the\n"
            "expression in quotes if it uses characters special to your shell, such\n"
            "as ^ in cmd or * in bash:  ccalc \"2 10^\"\n"
            "\n";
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
        try
        {
            calculator.evaluate(line);
        }
        catch (const CalcError& error)
        {
            std::cerr << "Error: " << error.what() << '\n';
            return 1;
        }

        for (const double value : calculator.stack())
            std::cout << std::format("{:.15g}\n", value);
        return 0;
    }
}

int main(int argc, char* argv[])
{
    if (argc > 1)
        return runArguments(argc, argv);

    Calculator calculator;
    std::cout << "CCalc - RPN calculator. Type help for commands, quit to leave.\n";

    std::string input;
    while (std::cout << (calculator.degrees() ? "DEG> " : "RAD> ") << std::flush && std::getline(std::cin, input))
    {
        std::string line = normalize(input);
        if (line == "quit" || line == "exit")
            break;
        if (line == "help" || line == "?")
        {
            printHelp();
            continue;
        }
        if (line.empty())
        {
            if (calculator.stack().empty())
                continue;
            line = "dup";
        }

        try
        {
            calculator.evaluate(line);
        }
        catch (const CalcError& error)
        {
            std::cout << "  Error: " << error.what() << '\n';
        }
        printStack(calculator);
    }
}
