#include "Keypad.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <utility>
#include <vector>

namespace
{
    using Action = Keypad::Action;

    // Each key has its white, gold and blue face. They come in rows from the top left,
    // and ENTER, which is in both of the lower rows, is in the first of them. UNDO is
    // where the HP calculators have ON.
    constexpr Keypad::Key ScientificKeys[] = {
        { { L"\u221Ax", "sqrt" }, { L"A", "gsb a" }, { L"x\u00B2", "sq" } },
        { { L"e\u02E3", "exp" }, { L"B", "gsb b" }, { L"LN", "ln" } },
        { { L"10\u02E3", "alog" }, { L"C", "gsb c" }, { L"LOG", "log" } },
        { { L"y\u02E3", "^" }, { L"D", "gsb d" }, { L"%", "%" } },
        { { L"1/x", "inv" }, { L"E", "gsb e" }, { L"\u0394%", "delta%" } },
        { { L"CHS", Action::ChangeSign, "chs" }, { L"MATRIX", "matrix", "with 0 to 9: transpose, determinant and more. After STO or RCL: a whole matrix" }, { L"ABS", "abs" } },
        { { L"7", Action::Digit, "7" }, { L"FIX", "fix" }, { L"DEG", "deg" } },
        { { L"8", Action::Digit, "8" }, { L"SCI", "sci" }, { L"RAD", "rad" } },
        { { L"9", Action::Digit, "9" }, { L"ENG", "eng" }, { L"GRD", "grad" } },
        { { L"\u00F7", "/" }, { L"SOLVE", "solve" }, { L"x\u2264y", "x<=y?" } },

        { { L"SST", "sst" }, { L"LBL", "lbl" }, { L"BST", "bst" } },
        { { L"GTO", "gto", "go to a label. With CHS and the three digits of a line, only move there" }, { L"HYP", Action::Hyperbolic, "", "then SIN, COS or TAN: sinh, cosh or tanh" }, { L"HYP\u207B\u00B9", Action::InverseHyperbolic, "", "then SIN, COS or TAN: asinh, acosh or atanh" } },
        { { L"SIN", "sin" }, { L"DIM", "dim", "with A to E: make that matrix Y rows by X columns. After RCL: its size" }, { L"SIN\u207B\u00B9", "asin" } },
        { { L"COS", "cos" }, { L"(i)", Action::Indirect, "(i)", "after STO and the like: the register whose number is in I" }, { L"COS\u207B\u00B9", "acos" } },
        { { L"TAN", "tan" }, { L"I", "i", "y + xi: 3 ENTER 4 f I is 3 + 4i. After STO and the like: the register I" }, { L"TAN\u207B\u00B9", "atan" } },
        { { L"EEX", Action::Exponent, "eex", "times ten to the power, as in 2e5" }, { L"RESULT", "result", "with A to E: put the results of matrix arithmetic there" }, { L"\u03C0", "pi" } },
        { { L"4", Action::Digit, "4" }, { L"x\u2009\u2277", "x<>" }, { L"SF", "sf" } },
        { { L"5", Action::Digit, "5" }, { L"DSE", "dse" }, { L"CF", "cf" } },
        { { L"6", Action::Digit, "6" }, { L"ISG", "isg" }, { L"F?", "f?" } },
        { { L"\u00D7", "*" }, { L"\u222Bxy", "area" }, { L"x=0", "x=0?" } },

        { { L"R/S", "r/s" }, { L"PSE", "pse" }, { L"P/R", "p/r" } },
        { { L"GSB", "gsb" }, { L"\u03A3", "sumclear" }, { L"RTN", "rtn" } },
        { { L"R\u2193", "roll" }, { L"PRGM", "prgmclear", "delete the programs in program mode, or else go to line 000" }, { L"R\u2191", "unroll" } },
        { { L"x\u2009\u2277\u2009y", "swap" }, { L"REG", "regclear" }, { L"RND", "rnd" } },
        { { L"\u2190", Action::Backspace, "", "take back a character, or make x 0; in program mode, delete the line" }, { L"PREFIX", Action::CancelPrefix, "", "cancel f, g or an unfinished command, or else show all the digits of x" }, { L"CLx", Action::ClearX, "clx" } },
        { { L"ENTER", Action::Enter, "enter" }, { L"RAN#", "rand" }, { L"LSTx", "last" } },
        { { L"1", Action::Digit, "1" }, { L"\u2192R", "torect" }, { L"\u2192P", "topolar" } },
        { { L"2", Action::Digit, "2" }, { L"\u2192H.MS", "tohms" }, { L"\u2192H", "fromhms" } },
        { { L"3", Action::Digit, "3" }, { L"\u2192RAD", "torad" }, { L"\u2192DEG", "todeg" } },
        { { L"\u2212", "-" }, { L"Re\u2009\u2277\u2009Im", "re<>im" }, { L"TEST", "test" } },

        { { L"UNDO", Action::Undo, "undo", "undo the last line, or clear what is typed" }, {}, {} },
        { { L"f", Action::Gold, "", "then a key: its gold function" }, {}, {} },
        { { L"g", Action::Blue, "", "then a key: its blue function" }, {}, {} },
        { { L"STO", "sto" }, { L"FRAC", "frac" }, { L"INT", "int" } },
        { { L"RCL", "rcl" }, { L"USER", Action::Alone, "user", "A to E run programs without f, and STO and RCL go through a matrix" }, { L"MEM", Action::Alone, "mem", "show what is stored" } },
        { { L"0", Action::Digit, "0" }, { L"x!", "!" }, { L"x\u0304", "mean" } },
        { { L".", Action::Digit, "." }, { L"\u0177,r", "est" }, { L"s", "sdev" } },
        { { L"\u03A3+", "sum+" }, { L"L.R.", "linreg" }, { L"\u03A3\u2212", "sum-" } },
        { { L"+", "+" }, { L"Py,x", "perm" }, { L"Cy,x", "comb" } },
    };

    constexpr Keypad::Key FinancialKeys[] = {
        { { L"n", "n" }, { L"AMORT", "amort" }, { L"12\u00D7", "years" } },
        { { L"i", "i%" }, { L"INT", "dayint" }, { L"12\u00F7", "apr" } },
        { { L"PV", "pv" }, { L"NPV", "npv" }, { L"CF\u2080", "cf0" } },
        { { L"PMT", "pmt" }, { L"RND", "rnd" }, { L"CF\u2C7C", "cfj" } },
        { { L"FV", "fv" }, { L"IRR", "irr" }, { L"N\u2C7C", "nj" } },
        { { L"CHS", Action::ChangeSign, "chs" }, {}, { L"DATE", "date" } },
        { { L"7", Action::Digit, "7" }, { L"", "fix 7" }, { L"BEG", "beg" } },
        { { L"8", Action::Digit, "8" }, { L"", "fix 8" }, { L"END", "end" } },
        { { L"9", Action::Digit, "9" }, { L"", "fix 9" }, { L"MEM", Action::Alone, "mem", "show what is stored" } },
        { { L"\u00F7", "/" }, {}, {} },

        { { L"y\u02E3", "^" }, { L"PRICE", "price" }, { L"\u221Ax", "sqrt" } },
        { { L"1/x", "inv" }, { L"YTM", "ytm" }, { L"e\u02E3", "exp" } },
        { { L"%T", "total%" }, { L"SL", "sl" }, { L"LN", "ln" } },
        { { L"\u0394%", "delta%" }, { L"SOYD", "soyd" }, { L"FRAC", "frac" } },
        { { L"%", "%" }, { L"DB", "db" }, { L"INTG", "int" } },
        { { L"EEX", Action::Exponent, "eex", "times ten to the power, as in 2e5. After STO: simple or compound interest for a part period" }, {}, { L"\u0394DYS", "days" } },
        { { L"4", Action::Digit, "4" }, { L"", "fix 4" }, { L"D.MY", "dmy" } },
        { { L"5", Action::Digit, "5" }, { L"", "fix 5" }, { L"M.DY", "mdy" } },
        { { L"6", Action::Digit, "6" }, { L"", "fix 6" }, { L"x\u0304w", "wmean" } },
        { { L"\u00D7", "*" }, {}, {} },

        { { L"R/S", "r/s" }, { L"P/R", "p/r" }, { L"PSE", "pse" } },
        { { L"SST", "sst" }, { L"\u03A3", "sumclear" }, { L"BST", "bst" } },
        { { L"R\u2193", "roll" }, { L"PRGM", "prgmclear", "delete the program in program mode, or else go to line 00" }, { L"GTO", "gto", "go to a line: its two digits. With a point before them, only move there" } },
        { { L"x\u2009\u2277\u2009y", "swap" }, { L"FIN", "finclear" }, { L"x\u2264y", "x<=y?" } },
        { { L"CLx", Action::ClearX, "clx" }, { L"REG", "regclear", "clear the registers, n to FV, the cash flows and the stack" }, { L"x=0", "x=0?" } },
        { { L"ENTER", Action::Enter, "enter" }, { L"PREFIX", Action::CancelPrefix, "", "cancel f, g or an unfinished command, or else show all the digits of x" }, { L"LSTx", "last" } },
        { { L"1", Action::Digit, "1" }, { L"", "fix 1" }, { L"x\u0302,r", "estx" } },
        { { L"2", Action::Digit, "2" }, { L"", "fix 2" }, { L"\u0177,r", "est" } },
        { { L"3", Action::Digit, "3" }, { L"", "fix 3" }, { L"n!", "!" } },
        { { L"\u2212", "-" }, {}, {} },

        { { L"UNDO", Action::Undo, "undo", "undo the last line, or clear what is typed" }, {}, {} },
        { { L"f", Action::Gold, "", "then a key: its gold function, or a digit for that many decimal places" }, {}, {} },
        { { L"g", Action::Blue, "", "then a key: its blue function" }, {}, {} },
        { { L"STO", "sto" }, {}, {} },
        { { L"RCL", "rcl" }, {}, {} },
        { { L"0", Action::Digit, "0" }, { L"", "fix 0" }, { L"x\u0304", "mean" } },
        { { L".", Action::Digit, "." }, { L"", "sci 6" }, { L"s", "sdev" } },
        { { L"\u03A3+", "sum+" }, {}, { L"\u03A3\u2212", "sum-" } },
        { { L"+", "+" }, {}, {} },
    };

    constexpr std::size_t EnterColumn = 5;

    using Argument = Calculator::Argument;
    using Token = Calculator::Token;

    std::string withSpace(std::string line)
    {
        if (!line.empty() && line.back() != ' ')
            line += ' ';
        return line;
    }

    std::string withoutBlanksAfter(const std::string& line)
    {
        return line.substr(0, line.find_last_not_of(' ') + 1);
    }

    // The row and the column of a key. The tenth column is 0, and a digit is only itself.
    std::string keycode(std::size_t key, const Keypad::Key& keys)
    {
        const std::string_view command = keys.white.command;
        if (keys.white.action == Action::Digit && command != ".")
            return ' ' + std::string(command);
        const Keypad::Place place = Keypad::placeOf(key);
        return std::format("{}{}", place.row + 1, (place.column + 1) % 10);
    }

    // The keys to press for one of the faces, or nothing if none has that command.
    std::vector<std::string> keycodesOf(std::string_view command, Keypad::Page page)
    {
        const auto keys = Keypad::keys(page);
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            const std::string code = keycode(i, keys[i]);
            if (keys[i].white.command == command)
                return { code };
            if (keys[i].gold.command == command)
                return { "42", code };
            if (keys[i].blue.command == command)
                return { "43", code };
        }
        return {};
    }

    std::vector<std::string> keycodesOf(const Argument& argument, Keypad::Page page)
    {
        using Kind = Argument::Kind;
        constexpr int IndexLetter = 'i' - 'a';
        const std::string name = argument.kind == Kind::Line ? std::format("{:02}", argument.index) : std::to_string(argument.index % 10);
        const std::string letterKey = argument.index == IndexLetter ? "25" : std::to_string(11 + argument.index);
        switch (argument.kind)
        {
        case Kind::None:
            return {};
        case Kind::Number:
            if (argument.index < 10)
                return { ' ' + name };
            return page == Keypad::Page::Financial ? std::vector<std::string>{ "48", ' ' + name } : std::vector{ '.' + name };
        case Kind::Letter:
            if (page == Keypad::Page::Scientific && (argument.index < 5 || argument.index == IndexLetter))
                return { letterKey };
            return { std::string{ ' ', static_cast<char>('a' + argument.index) } };
        case Kind::Indirect:   return { "24" };
        case Kind::Financial:  return { std::to_string(11 + argument.index) };
        case Kind::Random:     return { "36" };
        case Kind::Sums:       return { "49" };
        case Kind::Matrix:     return { "16", letterKey };
        case Kind::MatrixSize: return { "23", letterKey };
        case Kind::Element:    return { "43", argument.index == IndexLetter ? "24" : letterKey };
        case Kind::Result:     return { "26" };
        default:               return { name };
        }
    }

    // The HP-12C has no keys for these.
    bool isOnlyScientific(const Argument& argument)
    {
        using enum Argument::Kind;
        constexpr Argument::Kind Kinds[] = { Indirect, Random, Sums, Matrix, MatrixSize, Element, Result };
        return std::ranges::find(Kinds, argument.kind) != std::end(Kinds);
    }
}

std::span<const Keypad::Key> Keypad::keys(Page page)
{
    if (page == Page::Financial)
        return FinancialKeys;
    return ScientificKeys;
}

Keypad::Place Keypad::placeOf(std::size_t key)
{
    constexpr std::size_t LastRow = Columns * (Rows - 1);
    if (key >= LastRow + EnterColumn)
        ++key;  // the lower half of ENTER is there
    const bool isEnter = key == LastRow - Columns + EnterColumn;
    return { static_cast<int>(key % Columns), static_cast<int>(key / Columns), isEnter ? 2 : 1 };
}

std::string Keypad::describe(const Face& face)
{
    if (!face.help.empty())
        return std::string(face.help);

    const std::string_view name = face.command.substr(0, face.command.find(' '));
    for (const Calculator::Suggestion& suggestion : Calculator::suggestions(name))
    {
        if (suggestion.name != name)
            continue;
        // In "fix 2", the 2 is what the help calls n.
        std::string help(suggestion.help);
        if (name.size() == face.command.size())
            return help;
        const std::string_view argument = face.command.substr(name.size() + 1);
        if (name == "gto" && argument.size() == 2 && !argument.starts_with('.'))
            return std::format("go to line {}", argument);
        const std::string padded = ' ' + help + ' ';
        for (const std::string_view placeholder : { " n ", " p ", " r " })
        {
            if (const std::size_t found = padded.find(placeholder); found != std::string::npos)
                return help.replace(found, 1, argument);
        }
        return help;
    }
    return {};
}

std::string Keypad::keycodes(const Calculator::Step& step, Page page)
{
    std::string_view name = Calculator::commandName(step);
    if (name == "stou" || name == "rclu")  // the same keys, but in USER mode
        name.remove_suffix(1);
    if (page == Page::Financial && isOnlyScientific(step.argument))
        return {};
    const std::string whole = Calculator::stepName(step);
    std::vector<std::string> codes;
    if (step.key || name != "gsb")  // the keys A to E have a gsb, but a program holds GSB A
        codes = keycodesOf(whole, page);

    if (codes.empty() && !name.empty())
    {
        constexpr std::string_view Tests[] = { "x!=0?", "x>0?", "x<0?", "x>=0?", "x<=0?", "x=y?", "x!=y?", "x>y?", "x<y?", "x>=y?" };
        const auto test = std::ranges::find(Tests, name);
        const bool isInverse = name.starts_with('a');
        const std::string_view plain = name.substr(isInverse ? 1 : 0);
        const bool isArithmetic = name.size() == 4 && (name.starts_with("sto") || name.starts_with("rcl"));
        if (page == Page::Scientific && test != std::end(Tests))
            codes = { "43", "30", std::format(" {}", test - Tests) };
        else if (page == Page::Scientific && (plain == "sinh" || plain == "cosh" || plain == "tanh"))
            codes = { isInverse ? "43" : "42", "22", keycodesOf(plain.substr(0, 3), page).front() };
        else if (isArithmetic)
            codes = { keycodesOf(name.substr(0, 3), page).front(), keycodesOf(name.substr(3), page).front() };
        else
            codes = keycodesOf(name, page);
        if (!codes.empty())
            std::ranges::move(keycodesOf(step.argument, page), std::back_inserter(codes));
    }

    // Commas only come where the HP calculators have them.
    std::string text;
    for (std::size_t i = 0; i < codes.size(); ++i)
    {
        const bool hasComma = codes.size() > 2 && (page == Page::Scientific || (name == "gto" && i == 1));
        text += (i == 0 ? "" : hasComma ? "," : " ") + codes[i];
    }
    return text;
}

bool Keypad::cancelShift()
{
    const Shift shift = std::exchange(shift_, Shift::None);
    const Hyperbolic hyperbolic = std::exchange(hyperbolic_, Hyperbolic::None);
    return shift != Shift::None || hyperbolic != Hyperbolic::None;
}

// The last word of the line, unless there is a space after it.
std::optional<Token> Keypad::wordBeingTyped(const std::string& line) const
{
    const std::vector<Token> tokens = calculator_.tokenize(line);
    if (tokens.empty() || tokens.back().begin + tokens.back().length != line.size())
        return std::nullopt;
    return tokens.back();
}

// Where the number that is being typed starts, or npos.
std::size_t Keypad::numberBeingTyped(const std::string& line) const
{
    const std::optional<Token> word = wordBeingTyped(line);
    if (!word)
        return std::string::npos;
    const std::string text = line.substr(word->begin);
    const bool isNumber = word->kind == Token::Kind::Number || text == "." || text == "-.";
    return isNumber ? word->begin : std::string::npos;
}

// The line without its last command.
std::string Keypad::withoutLastWord(const std::string& line) const
{
    const std::vector<Token> tokens = calculator_.tokenize(line);
    return tokens.empty() ? std::string() : line.substr(0, tokens.back().begin);
}

// Goes on with a line that ends with a command such as sto, if the face is something that
// can follow it: a digit, a letter, a financial value, or + to make sto+.
std::optional<std::string> Keypad::withArgument(const std::string& line, const Face& face) const
{
    std::string_view word = face.command;
    if (face.action == Action::ChangeSign)
        word = "-";  // for GTO CHS and a line
    else if (face.action != Action::Digit && face.action != Action::Command && face.action != Action::Indirect)
        return std::nullopt;
    if (word.starts_with("gsb "))
        word.remove_prefix(4);
    else if (word == "n")
        word = "nper";
    else if (word == "i%")
        word = "rate";

    // Some of it may be there already, such as the point of .5.
    const std::string trimmed = withoutBlanksAfter(line);
    const bool hasStarted = trimmed.ends_with('.') || (trimmed.size() > 1 && trimmed.rfind(' ') != std::string::npos
        && trimmed.find_first_not_of("-.0123456789", trimmed.rfind(' ') + 1) == std::string::npos);
    const std::string longer = (hasStarted ? trimmed : withSpace(trimmed)) + std::string(word);
    const Token before = calculator_.tokenize(line).back();
    const Token last = calculator_.tokenize(longer).back();
    const bool isTest = last.command != before.command;  // test 9 is short for one of the others
    const bool isValid = last.argument || last.kind == Token::Kind::Unfinished || isTest;
    if (last.command && isValid && last.begin == before.begin && last.begin + last.length == longer.size())
        return longer;

    const std::string joined = trimmed + std::string(face.command);
    const std::string name = joined.substr(before.begin);
    const auto isName = [&](const Calculator::Suggestion& suggestion) { return suggestion.name == name; };
    if (face.action == Action::Command && std::ranges::any_of(Calculator::suggestions(name), isName))
        return joined;
    return std::nullopt;
}

std::optional<std::string> Keypad::press(const Key& key, InputLine& input)
{
    const Shift shift = std::exchange(shift_, Shift::None);
    const Hyperbolic hyperbolic = std::exchange(hyperbolic_, Hyperbolic::None);
    message_.clear();

    // f and g do the same after each other, and pressing one again cancels it.
    if (key.white.action == Action::Gold || key.white.action == Action::Blue)
    {
        const Shift wanted = key.white.action == Action::Gold ? Shift::Gold : Shift::Blue;
        shift_ = shift == wanted ? Shift::None : wanted;
        return std::nullopt;
    }

    const bool isLetter = key.gold.command.starts_with("gsb ");
    const bool swaps = isLetter && user() && shift != Shift::Blue;
    const Face& face = swaps == (shift == Shift::Gold) && shift != Shift::Blue ? key.white : shift == Shift::Blue ? key.blue : key.gold;
    if (calculator_.needsArgument(input.text()))
    {
        std::optional<std::string> line = withArgument(input.text(), face);
        if (!line && shift == Shift::None)
            line = withArgument(input.text(), key.gold);  // the letters need no f here, as on the HP-15C
        if (!line && shift == Shift::Blue && (isLetter || key.gold.action == Action::Indirect))
        {
            // g is for the element of the matrix in row y and column x.
            const std::string element = "yx " + std::string(key.gold.command.substr(isLetter ? 4 : 0));
            line = withArgument(input.text(), { L"", element });
        }
        if (line)
            return finish(*line, input);
        if (page() == Page::Financial && face.action == Action::Exponent && withoutBlanksAfter(input.text()).ends_with("sto"))
        {
            input.replace(withoutLastWord(input.text()));
            return type(calculator_.compoundOddPeriod() ? "oddsimp" : "oddcomp", input);
        }
        if (face.action == Action::Digit || face.action == Action::Enter)
            return std::nullopt;
    }

    switch (face.action)
    {
    case Action::Alone:
        input.moveTo(input.cursor());  // closes the completions
        return std::string(face.command);
    case Action::Digit:
        return pressDigit(face, input);
    case Action::Enter:
        return pressEnter(input);
    case Action::ChangeSign:
        return changeSign(input);
    case Action::Exponent:
        return startExponent(input);
    case Action::Backspace:
        return erase(false, input);
    case Action::ClearX:
        return erase(true, input);
    case Action::Undo:
        if (input.text().empty())
            return type(face.command, input);
        input.clear();
        return std::nullopt;
    case Action::CancelPrefix:
        cancelPrefix(input);
        return std::nullopt;
    case Action::Hyperbolic:
        hyperbolic_ = Hyperbolic::Plain;
        return std::nullopt;
    case Action::InverseHyperbolic:
        hyperbolic_ = Hyperbolic::Inverse;
        return std::nullopt;
    case Action::Indirect:
        message_ = "(i) goes after STO, RCL and the like: the register whose number is in I";
        return std::nullopt;
    case Action::Command:
        break;
    default:
        return std::nullopt;
    }

    const bool hasHyperbolic = face.command == "sin" || face.command == "cos" || face.command == "tan";
    if (hyperbolic != Hyperbolic::None && hasHyperbolic)
        return type(std::format("{}{}h", hyperbolic == Hyperbolic::Inverse ? "a" : "", face.command), input);
    return type(face.command, input);
}

std::optional<std::string> Keypad::choose(std::size_t option, InputLine& input) const
{
    input.choose(option);
    if (input.cursor() != input.text().size())
        return std::nullopt;
    const std::string line = input.text();
    return finish(line, input);
}

// Types a command after what is in the line already.
std::optional<std::string> Keypad::type(std::string_view command, InputLine& input) const
{
    std::string line = withoutExponent(input.text());
    if (calculator_.needsArgument(line))
        line = withoutLastWord(line);
    return finish(withSpace(line) + std::string(command), input);
}

// Runs the line, unless it needs something more. That is so inside a program that is
// typed as one line.
std::optional<std::string> Keypad::finish(const std::string& line, InputLine& input) const
{
    if (calculator_.needsArgument(line) || calculator_.endsInsideProgram(line))
    {
        const char last = line.back();
        input.replace(last == '.' || last == '-' || (last >= '0' && last <= '9' && calculator_.needsArgument(line)) ? line : withSpace(line));
        return std::nullopt;
    }
    input.replace(line);
    return input.accept();
}

std::optional<std::string> Keypad::pressDigit(const Face& face, InputLine& input) const
{
    const std::string& line = input.text();
    if (calculator_.programMode() && line.empty())
        return std::string(face.command);  // a line of the program

    const char digit = face.command.front();
    if (input.cursor() == line.size())
    {
        const std::size_t number = numberBeingTyped(line);
        const bool hasPoint = number != std::string::npos && line.find_first_of(".e", number) != std::string::npos;
        if (digit == '.' && (hasPoint || (!line.empty() && line == exponentLine_)))
            return std::nullopt;

        // A digit after "fix 2" is not part of it.
        const std::optional<Token> word = wordBeingTyped(line);
        if (word && word->argument)
            input.replace(withSpace(line));
    }
    if (input.handleKey({ .character = static_cast<wchar_t>(digit) }) == InputLine::Result::Accepted)
        return input.accept();
    return std::nullopt;
}

std::optional<std::string> Keypad::pressEnter(InputLine& input) const
{
    finishNumber(input);
    const std::string line = input.text();
    if (!calculator_.endsInsideProgram(line))
        return calculator_.withEnter(input.accept());

    // In a program it ends a number, or else it is a step of its own.
    if (numberBeingTyped(line) != std::string::npos)
        input.replace(withSpace(line));
    else
        input.replace(withSpace(line) + "enter ");
    return std::nullopt;
}

// Changes the sign of the number that is being typed, or of its exponent if it has one.
std::optional<std::string> Keypad::changeSign(InputLine& input)
{
    std::string line = input.text();
    const bool startsExponent = !line.empty() && line == exponentLine_;
    const std::size_t number = numberBeingTyped(line);
    if (!startsExponent && number == std::string::npos)
        return type("chs", input);

    const std::size_t exponent = startsExponent ? line.rfind('e') : line.find('e', number);
    std::size_t sign = exponent == std::string::npos ? number : exponent + 1;
    if (sign < line.size() && line[sign] == '-')
    {
        line.erase(sign, 1);
    }
    else
    {
        if (sign < line.size() && line[sign] == '+')
            line.erase(sign, 1);
        // Straight after a command, as in "+5", a minus sign would subtract.
        if (sign == number && number > 0 && line[number - 1] != ' ')
            line.insert(sign++, 1, ' ');
        line.insert(sign, 1, '-');
    }
    if (startsExponent)
        exponentLine_ = line;
    input.replace(line);
    return std::nullopt;
}

std::optional<std::string> Keypad::startExponent(InputLine& input)
{
    std::string line = input.text();
    if (calculator_.programMode() && line.empty())
        return "eex";
    const std::size_t number = numberBeingTyped(line);
    const bool isNew = number == std::string::npos;
    if ((!line.empty() && line == exponentLine_) || (!isNew && line.find('e', number) != std::string::npos))
        return std::nullopt;
    if (calculator_.needsArgument(line))
        line = withoutLastWord(line);
    if (isNew)
        line = withSpace(line) + '1';
    exponentLine_ = line + 'e';
    input.replace(exponentLine_);
    return std::nullopt;
}

// Takes back what was typed last. If that is nothing, makes x 0, or deletes the line in
// program mode.
std::optional<std::string> Keypad::erase(bool wholeNumber, InputLine& input) const
{
    const std::string line = input.text();
    if (line.empty())
        return type(calculator_.programMode() && !wholeNumber ? "del" : "clx", input);

    const std::string trimmed = withoutBlanksAfter(line);
    if (calculator_.needsArgument(line))
    {
        input.replace(withoutLastWord(line));
    }
    else if (wholeNumber && (line == exponentLine_ || numberBeingTyped(trimmed) != std::string::npos))
    {
        const bool isStep = calculator_.programMode() || calculator_.endsInsideProgram(line);
        input.replace(withoutLastWord(withoutExponent(line)));
        if (!isStep)
            return type("0 clx", input);  // on the HP calculators, the number was in x already
    }
    else if (trimmed.size() == line.size())
        input.handleKey({ .code = VK_BACK });
    else if (numberBeingTyped(trimmed) != std::string::npos)
        input.replace(trimmed);
    else
        input.replace(withoutLastWord(line));
    return std::nullopt;
}

// With nothing to cancel, shows all the digits of x, as the HP calculators do.
void Keypad::cancelPrefix(InputLine& input)
{
    if (calculator_.needsArgument(input.text()))
        input.replace(withoutLastWord(input.text()));
    else if (!calculator_.stack().empty())
        message_ = "All the digits of x: " + Calculator::formatFully(calculator_.stack().back().value);
}

std::string Keypad::withoutExponent(const std::string& line) const
{
    return !line.empty() && line == exponentLine_ ? line.substr(0, line.rfind('e')) : line;
}

void Keypad::finishNumber(InputLine& input) const
{
    if (const std::string line = withoutExponent(input.text()); line != input.text())
        input.replace(line);
}

std::string Keypad::hint(const InputLine& input) const
{
    if (shift_ == Shift::Gold)
        return "f: now press a key for its gold function";
    if (shift_ == Shift::Blue)
        return "g: now press a key for its blue function";
    if (hyperbolic_ != Hyperbolic::None)
        return std::format("{}: now press SIN, COS or TAN", hyperbolic_ == Hyperbolic::Plain ? "HYP" : "Inverse HYP");

    const std::string& line = input.text();
    if (!calculator_.needsArgument(line))
        return {};
    const Token command = calculator_.tokenize(line).back();
    const std::string trimmed = withoutBlanksAfter(line);
    const std::string name = trimmed.substr(command.begin);
    if (name == "test")
        return "test: 0 x!=0, 1 x>0, 2 x<0, 3 x>=0, 4 x<=0, 5 x=y, 6 x!=y, 7 x>y, 8 x<y, 9 x>=y";
    if (name == "matrix")
        return "matrix: 0 all to 0 x 0, 1 first element, 4 transpose, 7 8 norms, 9 determinant";
    if (name.starts_with("gto") && (page() == Page::Financial || name.find('-') != std::string::npos))
        return std::format("gto: now the {} digits of a line", page() == Page::Financial ? "two" : "three");
    if (trimmed.ends_with('.'))
        return name.substr(0, name.find(' ')) + ": now a digit";
    const auto takes = [&](const char* argument) { return bool(calculator_.tokenize(withSpace(line) + argument).back().argument); };
    if (page() == Page::Financial && takes("pv"))
        return name + ": now a digit, or n, i, PV, PMT or FV";
    if (takes("(i)"))
        return name + ": now a digit, A to E, I or (i)";
    if (takes("a"))
        return name + (takes("0") ? ": now a digit, or A to E" : takes("i") ? ": now A to E or I" : ": now A to E");
    return name + ": now a digit";
}
