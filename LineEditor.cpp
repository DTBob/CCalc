#include "LineEditor.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <format>
#include <iostream>

namespace
{
    constexpr std::size_t MaxOptionsShown = 10;
    constexpr int DimColour = 90;

    // Makes Ctrl+C arrive as a key, so that readLine() can tidy the screen first.
    class RawInput
    {
    public:
        RawInput()
        {
            GetConsoleMode(input_, &mode_);
            SetConsoleMode(input_, mode_ & ~(ENABLE_PROCESSED_INPUT | ENABLE_VIRTUAL_TERMINAL_INPUT));
        }

        ~RawInput() { SetConsoleMode(input_, mode_); }

        RawInput(const RawInput&) = delete;
        RawInput& operator=(const RawInput&) = delete;

    private:
        HANDLE input_ = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode_ = 0;
    };

    // Waits for the next key press. Returns false if the console has gone.
    bool readKey(InputLine::Key& key)
    {
        INPUT_RECORD record;
        DWORD count = 0;
        while (ReadConsoleInputW(GetStdHandle(STD_INPUT_HANDLE), &record, 1, &count))
        {
            if (record.EventType != KEY_EVENT)
                continue;
            const KEY_EVENT_RECORD& event = record.Event.KeyEvent;
            // Characters that are not on the keyboard arrive as Alt being released.
            const bool altCode = !event.bKeyDown && event.wVirtualKeyCode == VK_MENU && event.uChar.UnicodeChar;
            if (!event.bKeyDown && !altCode)
                continue;

            const DWORD state = event.dwControlKeyState;
            key.code = event.wVirtualKeyCode;
            key.character = event.uChar.UnicodeChar;
            key.ctrl = (state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            key.shift = (state & SHIFT_PRESSED) != 0;
            key.alt = (state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
            return true;
        }
        return false;
    }
}

LineEditor::LineEditor(InputLine& input)
    : input_(input)
{
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD inputMode = 0;
    // The last step fails on versions of Windows whose console has no ANSI codes.
    interactive_ = GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &inputMode)
        && GetConsoleMode(output, &outputMode_)
        && SetConsoleMode(output, outputMode_ | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

LineEditor::~LineEditor()
{
    if (interactive_)
        SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), outputMode_);
}

bool LineEditor::readLine(const std::string& prompt, std::string& line)
{
    if (!interactive_)
    {
        std::cout << prompt << std::flush;
        return static_cast<bool>(std::getline(std::cin, line));
    }

    const RawInput rawInput;
    input_.clear();
    firstShown_ = 0;

    using Result = InputLine::Result;
    Result result = Result::Editing;
    while (result == Result::Editing)
    {
        draw(prompt, false);
        InputLine::Key key;
        result = readKey(key) ? input_.handleKey(key) : Result::Cancelled;
    }

    input_.moveTo(input_.text().size());
    draw(prompt, true);
    if (result == Result::Cancelled)
        return false;
    line = input_.accept();
    return true;
}

// Redraws the line, with the options below it. The cursor is always on the row of
// the line between calls, and movement is relative, so scrolling does no harm.
void LineEditor::draw(const std::string& prompt, bool finished)
{
    const std::string& line = input_.text();
    const std::size_t cursor = input_.cursor();

    CONSOLE_SCREEN_BUFFER_INFO info{};
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
    const std::size_t columns = std::max(info.srWindow.Right - info.srWindow.Left + 1, 20);
    const std::size_t rows = std::max(info.srWindow.Bottom - info.srWindow.Top + 1, 1);

    // The last column stays free, because writing there would wrap.
    const std::size_t width = columns - prompt.size() - 1;
    const std::size_t lowest = cursor > width ? cursor - width : 0;
    const std::size_t highest = std::min(cursor, line.size() > width ? line.size() - width : 0);
    firstShown_ = std::clamp(firstShown_, lowest, highest);
    const std::size_t lastShown = std::min(line.size(), firstShown_ + width);

    std::vector<int> colours(line.size(), 0);
    for (const InputLine::Span& span : input_.highlights())
        std::fill_n(colours.begin() + span.begin, span.length, span.colour);

    std::string text = "\x1b[?25l\r" + prompt;
    int colour = 0;
    for (std::size_t i = firstShown_; i < lastShown; ++i)
    {
        if (colours[i] != colour)
        {
            colour = colours[i];
            text += std::format("\x1b[{}m", colour);
        }
        text += line[i];
    }
    text += "\x1b[0m\x1b[J";

    if (finished)
    {
        std::cout << text << "\n\x1b[?25h" << std::flush;
        return;
    }

    const auto& options = input_.completion().options;
    const std::size_t shown = std::min({ options.size(), MaxOptionsShown, rows - 1 });
    const std::size_t selected = input_.selected() < 0 ? 0 : input_.selected();
    const std::size_t first = selected < shown ? 0 : selected - shown + 1;
    std::size_t nameWidth = 0;
    for (const InputLine::Option& option : options)
        nameWidth = std::max(nameWidth, option.text.size());

    for (std::size_t i = first; i < first + shown; ++i)
    {
        const std::string name = std::format("{:<{}}  ", options[i].text, nameWidth).substr(0, width);
        const std::string help = options[i].help.substr(0, width - name.size());
        const bool isSelected = static_cast<int>(i) == input_.selected();
        text += std::format("\n{:{}}\x1b[{}m{}", "", prompt.size(), isSelected ? 7 : 0, name);
        text += std::format("\x1b[{}m{}\x1b[0m", isSelected ? 7 : DimColour, help);
    }
    if (shown > 0)
        text += std::format("\x1b[{}A", shown);
    text += std::format("\r\x1b[{}C\x1b[?25h", prompt.size() + cursor - firstShown_);
    std::cout << text << std::flush;
}
