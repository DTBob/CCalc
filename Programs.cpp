// The programs of the calculator: the lines they consist of, and running them.

#include "Command.h"
#include "Numerics.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>

namespace
{
    using Argument = Calculator::Argument;
    using Command = Calculator::Command;
    using Step = Calculator::Step;

    constexpr std::size_t MaxDepth = 100;  // of programs running other programs
    constexpr std::size_t MaxScientificLines = 999;
    constexpr std::size_t MaxFinancialLines = 99;

    bool isPartOfNumber(const Step& step)
    {
        return step.key || isA<Command::ChangeSign>(step);
    }

    // Puts "-" in front of the number, or takes it away.
    void changeSign(std::string& number, std::size_t begin)
    {
        if (begin < number.size() && number[begin] == '-')
            number.erase(begin, 1);
        else
            number.insert(begin, 1, '-');
    }

    // Some of the lines as they could be typed at the prompt, such as "lbl a 2.5 * rtn".
    std::string readable(std::span<const Step> steps)
    {
        std::string text;
        for (std::size_t i = 0; i < steps.size(); ++i)
        {
            std::string word;
            if (steps[i].key)
            {
                // The keys of one number, whose sign can come after them.
                for (; i < steps.size() && isPartOfNumber(steps[i]); ++i)
                {
                    if (steps[i].key == 'e' && word.empty())
                        word = "1";
                    if (steps[i].key)
                        word += steps[i].key;
                    else
                        changeSign(word, word.find('e') == std::string::npos ? 0 : word.find('e') + 1);
                }
                --i;
                if (word.ends_with('e'))
                    word += '0';
            }
            else
            {
                word = Calculator::stepName(steps[i]);
            }
            text += (text.empty() ? "" : " ") + word;
        }
        return text;
    }
}

std::string_view Calculator::commandName(const Step& step)
{
    return step.command ? step.command->name : std::string_view();
}

std::string Calculator::stepName(const Step& step)
{
    if (step.key)
        return step.key == 'e' ? "eex" : std::string(1, step.key);
    if (!step.command)
        return std::format("{}", step.value);
    if (!step.argument)
        return std::string(step.command->name);
    return std::format("{} {}", step.command->name, argumentName(step.argument));
}

std::string Calculator::lineNumber(std::size_t line) const
{
    return model_ == Model::Financial ? std::format("{:02}", line) : std::format("{:03}", line);
}

std::string Calculator::lineLabel(std::size_t line) const
{
    return line == 0 ? lineNumber(0) + '-' : lineLabel(line, programLines()[line - 1]);
}

std::string Calculator::lineLabel(std::size_t line, const Step& step) const
{
    const bool advances = isA<Command::AdvancingAction>(step);
    return lineNumber(line) + (advances && model_ == Model::Scientific ? 'u' : '-');
}

void Calculator::ProgramMemory::replace(std::size_t begin, std::size_t end, std::span<const Step> with)
{
    Lines changed(lines->begin(), lines->begin() + begin);
    changed.insert(changed.end(), with.begin(), with.end());
    changed.insert(changed.end(), lines->begin() + end, lines->end());
    lines = std::make_shared<const Lines>(std::move(changed));
    failed = 0;

    bool lost = false;
    const auto move = [&](std::size_t& line)
    {
        if (line > end)
            line = line - (end - begin) + with.size();
        else if (line > begin)
            lost = true;
    };
    move(position);
    std::ranges::for_each(returns, move);
    if (lost)
    {
        position = 0;
        returns.clear();
    }
}

// The line with a label. As on the HP-15C, the search goes down from a line to the end,
// and then on from the start.
std::size_t Calculator::find(const Argument& target, std::size_t from) const
{
    const Lines& lines = *memory().lines;
    Argument label = target;
    if (const Value& value = state_.registers[IndexRegister]; target == IndexArgument && value.isMatrix())
    {
        label = { Argument::Kind::Letter, value.matrix() };
    }
    else if (target == IndexArgument)
    {
        const int index = indexValue();
        if (index < 0)  // a line, and not a label
        {
            if (static_cast<std::size_t>(-index) > lines.size())
                throw CalcError(std::format("i holds {}, but there is no line {}", index, lineNumber(-index)));
            return static_cast<std::size_t>(-index);
        }
        if (index > 24)
            throw CalcError(std::format("i holds {}, but the labels go from 0 to 24, which is e", index));
        label = index < 20 ? Argument{ Argument::Kind::Number, index } : Argument{ Argument::Kind::Letter, index - 20 };
    }

    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const std::size_t line = (std::max<std::size_t>(from, 1) - 1 + i) % lines.size() + 1;
        if (isA<Command::ProgramStart>(lines[line - 1]) && lines[line - 1].argument == label)
            return line;
    }
    throw CalcError(std::format("there is no lbl {}", argumentName(label)));
}

// Keeps a program that was typed as one line. It takes the place of the one that starts
// with the same label, or else it goes to the end.
void Calculator::storeRoutine(std::span<const Step> steps)
{
    ProgramMemory& place = memory();
    const Lines& lines = *place.lines;
    const Argument label = steps.front().argument;
    const bool isEmpty = steps.size() == 1 || endsAt(steps, 1);

    std::size_t begin = 0;
    std::size_t end = 0;
    for (std::size_t line = 0; line < lines.size(); ++line)
    {
        if (!endsAt(lines, line) && line + 1 < lines.size())
            continue;
        begin = end;
        end = line + 1;
        if (lines[begin].argument == label && isA<Command::ProgramStart>(lines[begin]))
            break;
        begin = end;
    }
    if (isEmpty)
    {
        place.replace(begin, end, {});
        return;
    }

    Lines added(steps.begin(), steps.end());
    if (!endsAt(added, added.size() - 1))
        added.push_back({ find("rtn") });
    if (begin == lines.size() && begin > 0 && !endsAt(lines, begin - 1))
        added.insert(added.begin(), { find("rtn") });  // so that what was there does not run into it
    if (lines.size() - (end - begin) + added.size() > MaxScientificLines)
        throw CalcError(std::format("a program can have {} lines, and there is no room for this", MaxScientificLines));
    place.replace(begin, end, added);

    // A gto finds the nearest label below it, and that may not be the one that was meant.
    std::string doubles;
    for (const Step& step : added)
    {
        const auto isSame = [&](const Step& other) { return isA<Command::ProgramStart>(other) && other.argument == step.argument; };
        if (isA<Command::ProgramStart>(step) && std::ranges::count_if(*place.lines, isSame) > 1)
            doubles += (doubles.empty() ? "" : ", ") + argumentName(step.argument);
    }
    if (!doubles.empty())
        programNote_ = std::format("There is another lbl {}. gto and gsb go to the next one below them.", doubles);
}

// Adds lines after the current one. The HP-12C puts them in place of what is there.
void Calculator::addSteps(std::span<const Step> steps)
{
    ProgramMemory& place = memory();
    const std::size_t begin = programPosition();
    const std::size_t size = place.lines->size();
    const bool financial = model_ == Model::Financial;
    const std::size_t end = financial ? std::min(begin + steps.size(), size) : begin;
    const std::size_t most = financial ? MaxFinancialLines : MaxScientificLines;
    if (size - (end - begin) + steps.size() > most)
        throw CalcError(std::format("a program can have {} lines, and there is no room for this", most));
    place.replace(begin, end, steps);
    place.position = begin + steps.size();
    place.returns.clear();
    linesAdded_ = steps.size();
}

// Adds what was typed in program mode. A number takes a line for each of its keys.
void Calculator::addTyped(std::string_view line, std::span<const Token> tokens)
{
    Lines steps;
    bool afterNumber = false;
    for (const Token& token : tokens)
    {
        if (token.command)
        {
            const Step step{ token.command, token.argument };
            steps.push_back(userMode() ? inUserMode(step, true) : step);
            if (token.command->is<Command::Exponent>())
                steps.back() = { .key = 'e' };
            afterNumber = afterNumber && isA<Command::ChangeSign>(token);
            continue;
        }

        if (afterNumber)  // on this line, as in 2 3
            steps.push_back({ find("enter") });
        afterNumber = true;
        if (token.key)
        {
            steps.push_back({ .key = token.key });
            continue;
        }
        const Step sign{ find("chs") };
        bool negative = false;
        for (const char c : line.substr(token.begin, token.length))
        {
            if (c == 'e' || c == 'E')
            {
                if (negative)
                    steps.push_back(sign);
                negative = false;
            }
            if (c == '-')
                negative = true;
            else if (c != '+')
                steps.push_back({ .key = c });
        }
        if (negative)
            steps.push_back(sign);
    }
    addSteps(steps);
}

void Calculator::deleteStep()
{
    if (model_ == Model::Financial)
        throw CalcError("the HP-12C has no such key; a new line takes the place of the next one");
    if (!programMode_)
        throw CalcError("only works in program mode, which p/r turns on");
    ProgramMemory& place = memory();
    const std::size_t line = programPosition();
    if (line == 0)
        return;
    place.replace(line - 1, line, {});
    place.position = line - 1;
    place.returns.clear();
}

// As on the HP calculators, this only deletes anything in program mode.
void Calculator::clearPrograms()
{
    if (programMode_)
        memory() = {};
    else
        returnToStart();
}

void Calculator::returnToStart()
{
    memory().position = 0;
    memory().failed = 0;
    memory().returns.clear();
}

void Calculator::setProgramMode(bool on)
{
    memory().position = programPosition();
    if (!on && programMode_ && model_ == Model::Financial)
        returnToStart();
    programMode_ = on;
}

void Calculator::setModel(Model model)
{
    if (model == model_)
        return;
    setProgramMode(false);
    model_ = model;
    // These were about the other program.
    stoppedAt_ = 0;
    steppedOver_.reset();
}

void Calculator::moveTo(const Argument& argument)
{
    ProgramMemory& place = memory();
    const bool isLine = argument.kind == Argument::Kind::Line || argument.kind == Argument::Kind::Position;
    const std::size_t line = isLine ? argument.index : find(argument, place.position);
    if (line > place.lines->size())
        throw CalcError(std::format("the program ends at line {}", lineNumber(place.lines->size())));
    place.position = line;
    place.failed = 0;
    place.returns.clear();
}

void Calculator::moveBack()
{
    const std::size_t line = programPosition();
    memory().position = line == 0 ? memory().lines->size() : line - 1;
    memory().failed = 0;
}

// Shows the next line in program mode, and otherwise runs one line.
void Calculator::stepForward()
{
    ProgramMemory& place = memory();
    if (place.lines->empty())
        throw CalcError("there is no program yet");
    place.failed = 0;
    if (programMode_)
    {
        const std::size_t line = programPosition();
        place.position = line == place.lines->size() ? 0 : line + 1;
        return;
    }
    // The end of the lines counts as line 0.
    const std::shared_ptr<const Lines> lines = place.lines;
    const auto remember = [&](std::size_t line)
    {
        if (line > 0 && line <= lines->size())
            steppedOver_ = { line, (*lines)[line - 1] };
    };
    const Restored stop(canStop_, true);
    const Restored asked(stopping_, false);
    try
    {
        runLines(place, true);
    }
    catch (const CalcError& error)
    {
        remember(place.position);
        place.failed = place.position;
        throw ProgramFailure(std::format("line {}: {}", lineNumber(place.position), error.what()));
    }
    remember(line_);
}

// Runs the lines from the position on. Returns true when they have come to an end, and
// false if they stopped before that, with the position where they can go on.
bool Calculator::runLines(ProgramMemory& place, bool single)
{
    const Restored depth(depth_, single ? depth_ : depth_ + 1);
    const std::shared_ptr<const Lines> kept = place.lines;
    const Lines& lines = *kept;
    do
    {
        place.position = std::max<std::size_t>(place.position, 1);
        line_ = place.position > lines.size() ? 0 : place.position;

        // The end of the lines counts as a rtn, or as gto 00 on the HP-12C.
        if (line_ == 0 || isA<Command::ProgramEnd>(lines[line_ - 1]))
        {
            countStep();
            state_.typed.clear();
            if (place.returns.empty())
            {
                place.position = 0;
                return true;
            }
            state_.lift = Lift::Lifted;
            place.position = place.returns.back();
            place.returns.pop_back();
            continue;
        }

        const Step& step = lines[line_ - 1];
        if (isA<Command::ProgramStart>(step))
        {
            state_.typed.clear();
            state_.lift = Lift::Lifted;
            ++place.position;
        }
        else if (isA<Command::Pause>(step))
        {
            state_.typed.clear();
            ++place.position;
            return false;
        }
        else if (isA<Command::Call>(step) || isA<Command::Jump>(step))
        {
            countStep();
            state_.typed.clear();
            state_.lift = Lift::Lifted;
            const bool isCall = isA<Command::Call>(step);
            if (isCall && place.returns.size() + depth_ >= MaxDepth)
                throw ProgramError("stopped, because too many programs were running inside each other");
            if (step.argument.kind == Argument::Kind::Line)
            {
                place.position = step.argument.index;
                if (place.position == 0)
                    return true;
                continue;
            }
            std::size_t target = 0;
            try
            {
                target = find(step.argument, line_ + 1);
            }
            catch (const CalcError& error)
            {
                throw CalcError(std::format("{}: {}", stepName(step), error.what()));
            }
            if (isCall)
                place.returns.push_back(line_ + 1);
            place.position = target;
        }
        else
        {
            // Stops before a step that may take long, such as solve, and not after it. But r/s
            // could not go on from the middle of a number.
            countStep();
            const bool isInNumber = !state_.typed.empty() && (step.key || isA<Command::ChangeSign>(step));
            if (stopping_ && !isInNumber)
                return false;
            bool skipsOne = false;
            try
            {
                skipsOne = !run(step);
            }
            catch (const StoppedByKey&)
            {
                if (!canStop_ || single)
                    throw;
                stopping_ = true;  // r/s does the whole step again
                return false;
            }
            place.position = std::min(line_ + (skipsOne ? 2 : 1), lines.size() + 1);
        }
    } while (!single && (!stopping_ || !state_.typed.empty()));
    return false;
}

// Runs a program from the prompt, from its position on. As on the HP-15C, that is the next
// line if the one it is at gave an error.
void Calculator::runFromPrompt(const std::string& command)
{
    ProgramMemory& place = memory();
    if (place.lines->empty())
        throw CalcError("there is no program yet");
    if (place.failed != 0)
        place.position = place.failed + 1;
    place.failed = 0;

    // Whatever the program leaves is marked with the values that it used.
    const std::vector<Entry> before = state_.stack;
    const auto mark = [&]
    {
        const auto [used, left] = std::ranges::mismatch(before, state_.stack);
        std::string origin;
        if (before.end() - used <= 3)
        {
            for (auto entry = used; entry != before.end(); ++entry)
                origin += formatNumber(entry->value) + ' ';
        }
        origin += command;
        for (auto entry = left; entry != state_.stack.end(); ++entry)
            entry->origin = origin;
    };

    const Restored stop(canStop_, true);
    const Restored asked(stopping_, false);
    stoppedAt_ = 0;  // an earlier command on the same line may have stopped
    bool ended = false;
    try
    {
        ended = runLines(place, false);
    }
    catch (const ProgramError&)
    {
        place.returns.clear();
        throw;
    }
    catch (const CalcError& error)
    {
        mark();
        place.failed = place.position;
        throw ProgramFailure(std::format("{}, line {}: {}", command, lineNumber(place.position), error.what()));
    }
    mark();
    if (!ended)
    {
        stoppedAt_ = line_ == 0 ? place.lines->size() : line_;  // the end counts as a line
        stoppedPosition_ = place.position;
    }
}

// Something after it on the same line, such as gto or p/r, may have changed what r/s does.
std::size_t Calculator::stoppedAt() const
{
    return !programMode_ && memory().position == stoppedPosition_ ? stoppedAt_ : 0;
}

void Calculator::callProgram(const Argument& label)
{
    ProgramMemory& place = memory();
    place.position = find(label, place.position);
    place.failed = 0;
    place.returns.clear();
    runFromPrompt(std::format("gsb {}", argumentName(label)));
}

void Calculator::pause()
{
    if (!listener_.pause || depth_ == 0)
        return;
    if (listener_.pause())
    {
        if (!canStop_)
            throw StoppedByKey();
        stopping_ = true;
    }
}

// What a program gives for x. As on the HP-15C, the program finds x on several
// levels of the stack, so that it can use it more than once.
double Calculator::valueOfProgram(std::size_t line, double x)
{
    struct Restore
    {
        Calculator& calculator;
        std::vector<Entry> stack;
        Value lastX;
        Lift lift;
        bool complexMode;
        std::size_t line;

        ~Restore()
        {
            State& state = calculator.state_;
            state.stack = std::move(stack);
            state.lastX = lastX;
            state.lift = lift;
            state.complexMode = complexMode;
            state.typed.clear();
            calculator.line_ = line;
        }
    };

    const Restore restore{ *this, std::exchange(state_.stack, std::vector<Entry>(4, Entry{ x, {} })), state_.lastX, state_.lift, state_.complexMode, line_ };
    const Restored stop(canStop_, false);
    if (depth_ >= static_cast<int>(MaxDepth))
        throw ProgramError("stopped, because too many programs were running inside each other");
    state_.solveNext = false;
    state_.lift = Lift::Lifted;
    ProgramMemory place{ memory().lines, line, {} };
    if (!runLines(place, false))
        throw ProgramError("a program cannot stop at a r/s while solve, area or plot is running it");
    if (state_.stack.empty())
        throw CalcError("the program leaves nothing on the stack");
    const Number result = state_.stack.back().value.number();
    if (result.imag() != 0.0)
        throw CalcError("the program gives a complex number; end it with re or im to use one part");
    return result.real();
}

// Leaves x, the estimate next to it and the value there on the stack, as on the HP-15C.
// Returns false if x is not a root.
bool Calculator::solve(const Argument& label, const std::string& origin)
{
    const std::size_t line = find(label, memory().position);
    const double x = popReal();
    const double y = popReal();

    std::string failure;
    const RootSearch root = findRoot([&](double at)
    {
        try
        {
            return valueOfProgram(line, at);
        }
        catch (const ProgramError&)
        {
            throw;
        }
        catch (const CalcError& error)
        {
            if (at == x || at == y)  // one of the guesses, so worth explaining
                failure = std::format(" (at x = {}, {})", formatNumber(at), error.what());
            return std::numeric_limits<double>::quiet_NaN();
        }
    }, y, x);

    if (std::isnan(root.x) || (!root.found && !failure.empty()))
        throw CalcError("no root found" + failure);
    push(root.value, origin + " (value there)");
    push(root.previous, origin + " (nearest other x)");
    push(root.x, origin);
    state_.lastX = x;
    return root.found;
}

// The limits stay below the answer and its uncertainty, as on the HP-15C.
void Calculator::integrateProgram(const Argument& label, const std::string& origin)
{
    const std::size_t line = find(label, memory().position);
    const double to = requireReal(top());
    const double from = requireReal(state_.stack[state_.stack.size() - 2].value);

    const std::optional<Integral> integral = integrate([&](double at)
    {
        try
        {
            return valueOfProgram(line, at);
        }
        catch (const ProgramError&)
        {
            throw;
        }
        catch (const CalcError& error)
        {
            throw CalcError(std::format("at x = {}, {}", formatNumber(at), error.what()));
        }
    }, from, to);

    if (!integral)
        throw CalcError("cannot get an accurate answer between these limits");
    push(integral->uncertainty, origin + " (uncertainty)");
    push(integral->value, origin);
    state_.lastX = to;
}

// The program as a function that gives NaN where it cannot give a number. The first reason
// for that goes into failure.
Function Calculator::functionOf(const PlottedProgram& program, std::string& failure) const
{
    const auto calculator = std::make_shared<Calculator>(*program.calculator);
    calculator->listener_ = { listener_.stopWanted };  // a pse does not pause at every point
    calculator->steps_ = 0;
    calculator->deadline_ = deadline_;
    return [calculator, start = program.calculator, &failure, line = program.line](double x)
    {
        // Whatever the program did at the last point does not count for this one.
        calculator->state_ = start->state_;
        calculator->angleMode_ = start->angleMode_;
        calculator->display_ = start->display_;
        calculator->dayFirst_ = start->dayFirst_;
        calculator->userMode_ = start->userMode_;
        try
        {
            return calculator->valueOfProgram(line, x);
        }
        catch (const ProgramError&)
        {
            throw;
        }
        catch (const CalcError& error)
        {
            if (failure.empty())
                failure = std::format("at x = {}, {}", formatNumber(x), error.what());
            return std::numeric_limits<double>::quiet_NaN();
        }
    };
}

// Starts a graph with a program, or adds the program to the graph. The limits stay on the
// stack, as they do for area.
void Calculator::plot(const Argument& label, bool isNew)
{
    Graph graph;
    std::vector<PlottedProgram> programs;
    if (isNew)
    {
        const double to = requireReal(top());
        const double from = requireReal(state_.stack[state_.stack.size() - 2].value);
        graph.across = { std::min(from, to), std::max(from, to) };
        if (!isDrawable(graph.across))
            throw CalcError("y and x, the ends of the graph, are too close together or too far apart");
    }
    else
    {
        if (!graph_)
            throw CalcError("needs a graph to add to, from plot");
        if (graph_->curves.size() == Graph::MaxCurves)
            throw CalcError(std::format("a graph can have {} curves; plot starts a new one", Graph::MaxCurves));
        graph = *graph_;
        programs = plotted_;
    }

    const auto calculator = std::make_shared<Calculator>(*this);
    calculator->graph_.reset();
    calculator->plotted_.clear();
    calculator->state_.stack.clear();
    calculator->undo_ = {};
    PlottedProgram program{ find(label, memory().position), calculator };

    std::string failure;
    const Function f = functionOf(program, failure);
    Curve curve{ argumentName(label), {}, sampleCurve(f, graph.across) };
    const std::optional<Range> heights = heightsOf(f, curve.points);
    if (!heights)
        throw CalcError(std::format("there is nothing to draw from {} to {} ({})", formatNumber(graph.across.from), formatNumber(graph.across.to), failure));
    if (isNew)
        graph.heights = *heights;
    else if (!graph.hasOwnHeights)
        graph.heights = { std::min(graph.heights.from, heights->from), std::max(graph.heights.to, heights->to) };
    refineCurve(f, graph.heights, curve.points);

    // The same program can be there more than once, with other values in the registers.
    const std::string name = curve.name;
    const auto isTaken = [&](const Curve& other) { return other.name == curve.name; };
    for (int number = 2; std::ranges::any_of(graph.curves, isTaken); ++number)
        curve.name = std::format("{} ({})", name, number);
    const std::span<const Step> lines = programLines().subspan(program.line);
    std::size_t count = 0;
    while (count < lines.size() && !endsAt(lines, count))
        ++count;
    curve.program = readable(lines.first(count));

    graph.curves.push_back(std::move(curve));
    programs.push_back(std::move(program));
    graph_ = std::move(graph);
    plotted_ = std::move(programs);
    drewGraph_ = true;
}

void Calculator::moveGraph(const Range& across, const Range& heights)
{
    startClock();
    if (graph_ && isDrawable(across) && isDrawable(heights))
        drawCurves(across, heights);
}

void Calculator::drawCurves(const Range& across, const Range& heights)
{
    Graph graph = *graph_;
    graph.across = across;
    graph.heights = heights;
    graph.hasOwnHeights = true;
    std::string failure;
    for (std::size_t i = 0; i < graph.curves.size(); ++i)
    {
        const Function f = functionOf(plotted_[i], failure);
        graph.curves[i].points = sampleCurve(f, across);
        refineCurve(f, heights, graph.curves[i].points);
    }
    graph_ = std::move(graph);
}

void Calculator::setGraphHeights()
{
    if (!graph_)
        throw CalcError("needs a graph first, from plot");
    const double to = popReal();
    const double from = popReal();
    const Range heights{ std::min(from, to), std::max(from, to) };
    if (!isDrawable(heights))
        throw CalcError("y and x, the heights to show, are too close together or too far apart");
    drawCurves(graph_->across, heights);
    drewGraph_ = true;
}

// For mem: each program on a line of its own.
std::string Calculator::programList() const
{
    std::string text;
    const Lines& lines = *state_.scientific.lines;
    if (!lines.empty())
        text += "Programs\n";
    for (std::size_t begin = 0, end = 0; begin < lines.size(); begin = end)
    {
        for (end = begin + 1; end < lines.size() && !endsAt(lines, end - 1);)
            ++end;
        text += std::format("  {}\n", readable(std::span(lines).subspan(begin, end - begin)));
    }
    if (!state_.financial.lines->empty())
        text += std::format("Financial program\n  {}\n", readable(*state_.financial.lines));
    return text;
}

// With every line on its own, for the file that keeps them. A quote marks a key of a number.
std::string Calculator::programText(const Lines& lines)
{
    std::string text;
    for (const Step& step : lines)
    {
        if (!text.empty())
            text += ' ';
        text += step.key ? std::format("'{}", step.key) : stepName(step);
    }
    return text;
}

// Returns false if the text is not a program. It can be empty. In CCalc 1.3 and earlier, i
// could be a label, and the programs together could have more lines than there is room for now.
bool Calculator::readProgram(std::string_view text, Model model, Lines& lines)
{
    for (const Token& token : split(text, model, false))
    {
        const bool hasOldLabel = token.command && token.command->takes() == Command::Takes::Label
            && text.substr(token.begin, token.length).ends_with(" i");
        const bool isManual = isA<Command::Manual>(token) || isA<Command::Exponent>(token) || token.argument.kind == Argument::Kind::Position;
        if ((!token.error.empty() && !hasOldLabel) || isManual)
            return false;
        lines.push_back({ token.command, hasOldLabel ? IndexArgument : token.argument, token.value, token.key });
    }
    return model == Model::Scientific || lines.size() <= MaxFinancialLines;
}

// Makes one list of the programs that CCalc 1.3 and earlier saved, without their first lbl
// and last rtn. Each had labels of its own, but now they share them, and some commands
// leave more on the stack than they did.
Calculator::Lines Calculator::convertPrograms(const std::map<char, Lines>& programs)
{
    using Kind = Argument::Kind;
    const auto labelOf = [](char name) { return name <= '9' ? Argument{ Kind::Number, name - '0' } : Argument{ Kind::Letter, name - 'a' }; };

    std::vector<Argument> used;
    const auto isUsed = [&](const Argument& label) { return label == IndexArgument || std::ranges::find(used, label) != used.end(); };
    const auto unusedLabel = [&]
    {
        for (int i = 10; i < 20; ++i)
        {
            if (!isUsed({ Kind::Number, i }))
                return Argument{ Kind::Number, i };
        }
        for (int i = 25; i > 0; --i)
        {
            if (!isUsed({ Kind::Letter, i }))
                return Argument{ Kind::Letter, i };
        }
        return Argument{ Kind::Number, 0 };
    };

    std::vector<std::pair<Argument, Argument>> names;  // of the programs, before and after
    for (const auto& [name, lines] : programs)
        used.push_back(labelOf(name));
    for (const auto& [name, lines] : programs)
    {
        const Argument label = labelOf(name);
        names.push_back({ label, label == IndexArgument ? unusedLabel() : label });
        used.push_back(names.back().second);
    }

    // How many levels to take from under x, and then how many from the top. Commands such as
    // pv only took a number if there was a new one, and otherwise worked out their value.
    struct Change
    {
        std::string_view name;
        int below;
        int above;
        bool onlyNew = false;
    };
    constexpr Change Changes[] = { { "%", 1, 0 }, { "delta%", 1, 0 }, { "total%", 1, 0 }, { "est", 1, 0 }, { "solve", 2, 0 }, { "area", 3, 0 },
        { "sum+", 0, 2 }, { "sum-", 0, 2 }, { "sumx+", 0, 1 }, { "sumx-", 0, 1 }, { "years", 0, 1 }, { "apr", 0, 1 },
        { "cf0", 0, 1 }, { "cfj", 0, 1 }, { "nj", 0, 1 },
        { "n", 0, 1, true }, { "i%", 0, 1, true }, { "pv", 0, 1, true }, { "pmt", 0, 1, true }, { "fv", 0, 1, true } };
    const auto changeOf = [&](const Step& step) { return std::ranges::find(Changes, commandName(step), &Change::name); };
    const auto givesNumber = [&](const Step& step)
    {
        if (!step.command || commandName(step) == "rcl")
            return true;
        const auto change = changeOf(step);
        return step.command->arity(false, step.argument) > 0 && commandName(step) != "drop" && (change == std::end(Changes) || change->above == 0);
    };

    Lines result;
    for (const auto& [name, lines] : programs)
    {
        const auto replaced = [](const std::vector<std::pair<Argument, Argument>>& list, const Argument& label) -> std::optional<Argument>
        {
            const auto found = std::ranges::find(list, label, &std::pair<Argument, Argument>::first);
            return found == list.end() ? std::nullopt : std::optional(found->second);
        };
        std::vector<std::pair<Argument, Argument>> labels;  // inside this program
        for (const Step& step : lines)
        {
            if (!isA<Command::ProgramStart>(step))
                continue;
            labels.push_back({ step.argument, isUsed(step.argument) ? unusedLabel() : step.argument });
            used.push_back(labels.back().second);
        }

        result.push_back({ find("lbl"), *replaced(names, labelOf(name)) });
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            Step step = lines[i];
            if (isA<Command::ProgramStart>(step) || isA<Command::Jump>(step))
                step.argument = replaced(labels, step.argument).value_or(step.argument);
            if (isA<Command::Jump>(step) && !replaced(labels, lines[i].argument))
                step.argument = replaced(names, lines[i].argument).value_or(step.argument);
            if (isA<Command::Call>(step) || isA<Command::Solve>(step) || commandName(step) == "area")
                step.argument = replaced(names, step.argument).value_or(step.argument);
            const bool skipped = i > 0 && isA<Command::Test>(lines[i - 1]);  // a test skips only one line
            if (commandName(step) == "sumclear" && !skipped)
            {
                // It clears the stack as well now, so store 0 in the registers of the sums instead.
                result.push_back({ .value = 0.0 });
                for (int sum = 2; sum <= 7; ++sum)
                    result.push_back({ find("sto"), { Kind::Number, sum } });
                result.push_back({ find("drop") });
                continue;
            }
            result.push_back(step);

            const auto change = changeOf(step);
            if (change == std::end(Changes) || skipped)
                continue;
            const auto stepsBefore = std::views::reverse(std::span(lines).first(i));
            const auto last = std::ranges::find_if_not(stepsBefore, isA<Command::ProgramStart, Step>);
            if (change->onlyNew && (last == stepsBefore.end() || !givesNumber(*last)))
                continue;
            for (int count = 0; count < change->below; ++count)
            {
                result.push_back({ find("swap") });
                result.push_back({ find("drop") });
            }
            for (int count = 0; count < change->above; ++count)
                result.push_back({ find("drop") });
        }
        result.push_back({ find("rtn") });
    }
    return result;
}
