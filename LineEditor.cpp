#include "LineEditor.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <format>
#include <iostream>
#include <utility>

struct LineEditor::Key
{
    WORD code;
    wchar_t character;  // 0 if the key does not type anything
    bool ctrl;
    bool shift;
    bool alt;
};

namespace
{
    constexpr std::size_t MaxOptionsShown = 10;
    constexpr int DimColour = 90;
    constexpr wchar_t CtrlC = 3;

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
    bool readKey(LineEditor::Key& key)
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

    bool isBlank(char c) { return c == ' '; }
    bool isBlank(const std::string& text) { return text.find_first_not_of(' ') == std::string::npos; }
}

LineEditor::LineEditor(Highlighter highlighter, Completer completer, Finisher finisher, std::vector<std::string> functionKeys)
    : highlighter_(std::move(highlighter)), completer_(std::move(completer)), finisher_(std::move(finisher)),
      functionKeys_(std::move(functionKeys))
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
    line_.clear();
    cursor_ = 0;
    firstShown_ = 0;
    historyIndex_ = history_.size();
    closeCompletion();

    Result result = Result::Editing;
    while (result == Result::Editing)
    {
        draw(prompt, false);
        Key key;
        result = readKey(key) ? handleKey(key) : Result::Cancelled;
    }

    cursor_ = line_.size();
    draw(prompt, true);
    if (result == Result::Cancelled)
        return false;

    if (!isBlank(line_) && (history_.empty() || history_.back() != line_))
        history_.push_back(line_);
    line = line_;
    return true;
}

LineEditor::Result LineEditor::handleKey(const Key& key)
{
    if (key.character == CtrlC)
        return Result::Cancelled;

    // While Alt is down, the number pad is typing a character code.
    switch (key.alt ? 0 : key.code)
    {
    case VK_RETURN:
        // Pressing Enter out of habit after "200+" must not count as an empty line.
        if (std::exchange(acceptedEarly_, false) && isBlank(line_))
        {
            line_.clear();
            moveTo(0);
            return Result::Editing;
        }
        return Result::Accepted;
    case VK_TAB:
        complete(key.shift ? -1 : 1);
        return Result::Editing;
    case VK_ESCAPE:
        if (completing_)
        {
            replaceWord(typedWord_);
            closeCompletion();
        }
        else
        {
            line_.clear();
            moveTo(0);
        }
        return Result::Editing;
    case VK_BACK:
        if (cursor_ > 0)
            erase(--cursor_);
        return Result::Editing;
    case VK_DELETE:
        if (cursor_ < line_.size())
            erase(cursor_);
        return Result::Editing;
    case VK_LEFT:
        moveTo(key.ctrl ? wordLeft() : cursor_ - (cursor_ > 0));
        return Result::Editing;
    case VK_RIGHT:
        moveTo(key.ctrl ? wordRight() : std::min(cursor_ + 1, line_.size()));
        return Result::Editing;
    case VK_HOME:
        moveTo(0);
        return Result::Editing;
    case VK_END:
        moveTo(line_.size());
        return Result::Editing;
    case VK_UP:
        if (historyIndex_ > 0)
            recall(historyIndex_ - 1);
        return Result::Editing;
    case VK_DOWN:
        if (historyIndex_ < history_.size())
            recall(historyIndex_ + 1);
        return Result::Editing;
    }

    const bool plain = !key.alt && !key.ctrl && !key.shift;
    if (plain && key.code >= VK_F1 && key.code < VK_F1 + functionKeys_.size())
        return typeCommand(functionKeys_[key.code - VK_F1]);

    // Nothing outside ASCII means anything here. Keep a marker instead of dropping
    // it, so that pasting 5 and 3 around an unusual minus sign cannot become 53.
    if (key.character < L' ' || key.character == 127)
        return Result::Editing;
    insert(key.character < 127 ? static_cast<char>(key.character) : '?');
    return acceptIfFinished();
}

// Puts a command in the line at the cursor, with a space on either side if needed.
LineEditor::Result LineEditor::typeCommand(const std::string& command)
{
    std::string text = command;
    if (cursor_ > 0 && !isBlank(line_[cursor_ - 1]))
        text.insert(0, 1, ' ');
    if (cursor_ < line_.size() && !isBlank(line_[cursor_]))
        text += ' ';
    line_.insert(cursor_, text);
    cursor_ += text.size();
    updateCompletion();
    return acceptIfFinished();
}

// After typing at the end of the line, accepts it if it does not need Enter.
LineEditor::Result LineEditor::acceptIfFinished()
{
    if (cursor_ != line_.size() || !finisher_(line_))
        return Result::Editing;
    acceptedEarly_ = true;
    return Result::Accepted;
}

void LineEditor::insert(char c)
{
    line_.insert(cursor_, 1, c);
    ++cursor_;
    updateCompletion();
}

void LineEditor::erase(std::size_t position)
{
    line_.erase(position, 1);
    updateCompletion();
}

void LineEditor::moveTo(std::size_t position)
{
    cursor_ = position;
    closeCompletion();
}

std::size_t LineEditor::wordLeft() const
{
    std::size_t position = cursor_;
    while (position > 0 && isBlank(line_[position - 1]))
        --position;
    while (position > 0 && !isBlank(line_[position - 1]))
        --position;
    return position;
}

std::size_t LineEditor::wordRight() const
{
    std::size_t position = cursor_;
    while (position < line_.size() && !isBlank(line_[position]))
        ++position;
    while (position < line_.size() && isBlank(line_[position]))
        ++position;
    return position;
}

void LineEditor::recall(std::size_t historyIndex)
{
    if (historyIndex_ == history_.size())
        draft_ = line_;
    historyIndex_ = historyIndex;
    line_ = historyIndex_ == history_.size() ? draft_ : history_[historyIndex_];
    moveTo(line_.size());
}

// Moves through the options, putting each into the line.
void LineEditor::complete(int step)
{
    if (completion_.options.empty())
        updateCompletion();
    if (completion_.options.empty())
    {
        // Cells pasted from a spreadsheet have tabs between them.
        if (step > 0)
            insert(' ');
        return;
    }

    if (!completing_)
    {
        completing_ = true;
        typedWord_ = line_.substr(completion_.begin, cursor_ - completion_.begin);
    }
    const int count = static_cast<int>(completion_.options.size());
    if (selected_ < 0)
        selected_ = step > 0 ? 0 : count - 1;
    else
        selected_ = (selected_ + step + count) % count;
    replaceWord(completion_.options[selected_].text);
}

void LineEditor::replaceWord(const std::string& text)
{
    line_.replace(completion_.begin, cursor_ - completion_.begin, text);
    cursor_ = completion_.begin + text.size();
}

void LineEditor::updateCompletion()
{
    closeCompletion();
    completion_ = completer_(line_, cursor_);

    // If the word is already one of the options, Tab moves on from there.
    const std::string word = line_.substr(completion_.begin, cursor_ - completion_.begin);
    const auto& options = completion_.options;
    const auto match = std::ranges::find(options, word, &Option::text);
    if (match != options.end())
        selected_ = static_cast<int>(match - options.begin());
}

void LineEditor::closeCompletion()
{
    completion_ = {};
    selected_ = -1;
    completing_ = false;
}

// Redraws the line, with the options below it. The cursor is always on the row of
// the line between calls, and movement is relative, so scrolling does no harm.
void LineEditor::draw(const std::string& prompt, bool finished)
{
    CONSOLE_SCREEN_BUFFER_INFO info{};
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
    const std::size_t columns = std::max(info.srWindow.Right - info.srWindow.Left + 1, 20);
    const std::size_t rows = std::max(info.srWindow.Bottom - info.srWindow.Top + 1, 1);

    // The last column stays free, because writing there would wrap.
    const std::size_t width = columns - prompt.size() - 1;
    const std::size_t lowest = cursor_ > width ? cursor_ - width : 0;
    const std::size_t highest = std::min(cursor_, line_.size() > width ? line_.size() - width : 0);
    firstShown_ = std::clamp(firstShown_, lowest, highest);
    const std::size_t lastShown = std::min(line_.size(), firstShown_ + width);

    std::vector<int> colours(line_.size(), 0);
    for (const Span& span : highlighter_(line_))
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
        text += line_[i];
    }
    text += "\x1b[0m\x1b[J";

    if (finished)
    {
        std::cout << text << "\n\x1b[?25h" << std::flush;
        return;
    }

    const auto& options = completion_.options;
    const std::size_t shown = std::min({ options.size(), MaxOptionsShown, rows - 1 });
    const std::size_t selected = selected_ < 0 ? 0 : selected_;
    const std::size_t first = selected < shown ? 0 : selected - shown + 1;
    std::size_t nameWidth = 0;
    for (const Option& option : options)
        nameWidth = std::max(nameWidth, option.text.size());

    for (std::size_t i = first; i < first + shown; ++i)
    {
        const std::string name = std::format("{:<{}}  ", options[i].text, nameWidth).substr(0, width);
        const std::string help = options[i].help.substr(0, width - name.size());
        const bool isSelected = static_cast<int>(i) == selected_;
        text += std::format("\n{:{}}\x1b[{}m{}", "", prompt.size(), isSelected ? 7 : 0, name);
        text += std::format("\x1b[{}m{}\x1b[0m", isSelected ? 7 : DimColour, help);
    }
    if (shown > 0)
        text += std::format("\x1b[{}A", shown);
    text += std::format("\r\x1b[{}C\x1b[?25h", prompt.size() + cursor_ - firstShown_);
    std::cout << text << std::flush;
}
