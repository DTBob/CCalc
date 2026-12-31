#include "InputLine.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <utility>

namespace
{
    constexpr wchar_t CtrlC = 3;

    bool isBlank(char c) { return c == ' '; }
    bool isBlank(const std::string& text) { return text.find_first_not_of(' ') == std::string::npos; }

    // Nothing outside ASCII means anything here. Keep a marker instead of dropping
    // it, so that pasting 5 and 3 around an unusual minus sign cannot become 53.
    char toAscii(wchar_t character) { return character < 127 ? static_cast<char>(character) : '?'; }
}

InputLine::InputLine(Language language)
    : language_(std::move(language))
{
}

void InputLine::clear()
{
    line_.clear();
    historyIndex_ = history_.size();
    moveTo(0);
}

std::string InputLine::accept()
{
    if (!isBlank(line_) && (history_.empty() || history_.back() != line_))
        history_.push_back(line_);
    std::string line = std::move(line_);
    clear();
    return line;
}

void InputLine::replace(std::string line)
{
    line_ = std::move(line);
    moveTo(line_.size());
}

void InputLine::choose(std::size_t option)
{
    replaceWord(completion_.options[option].text);
    closeCompletion();
}

InputLine::Result InputLine::handleKey(const Key& key)
{
    if (key.character == CtrlC)
        return Result::Cancelled;

    // While Alt is down, the number pad is typing a character code.
    switch (key.alt ? 0 : key.code)
    {
    case VK_RETURN:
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
    if (plain && key.code >= VK_F1 && key.code < VK_F1 + language_.functionKeys.size())
        return typeCommand(language_.functionKeys[key.code - VK_F1]);

    if (key.character < L' ' || key.character == 127)
        return Result::Editing;
    insert(toAscii(key.character));
    return acceptIfFinished();
}

void InputLine::paste(std::wstring_view text)
{
    // A copied cell of a spreadsheet ends with a new line.
    text = text.substr(0, text.find_last_not_of(L" \t\r\n") + 1);
    std::string typed(text.size(), ' ');
    std::ranges::transform(text, typed.begin(), [](wchar_t character) { return character < L' ' ? ' ' : toAscii(character); });
    line_.insert(cursor_, typed);
    moveTo(cursor_ + typed.size());
}

// Puts a command in the line at the cursor, with a space on either side if needed.
InputLine::Result InputLine::typeCommand(const std::string& command)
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
InputLine::Result InputLine::acceptIfFinished()
{
    return cursor_ == line_.size() && language_.isFinished(line_) ? Result::Accepted : Result::Editing;
}

void InputLine::insert(char c)
{
    line_.insert(cursor_, 1, c);
    ++cursor_;
    updateCompletion();
}

void InputLine::erase(std::size_t position)
{
    line_.erase(position, 1);
    updateCompletion();
}

void InputLine::moveTo(std::size_t position)
{
    cursor_ = position;
    closeCompletion();
}

std::size_t InputLine::wordLeft() const
{
    std::size_t position = cursor_;
    while (position > 0 && isBlank(line_[position - 1]))
        --position;
    while (position > 0 && !isBlank(line_[position - 1]))
        --position;
    return position;
}

std::size_t InputLine::wordRight() const
{
    std::size_t position = cursor_;
    while (position < line_.size() && !isBlank(line_[position]))
        ++position;
    while (position < line_.size() && isBlank(line_[position]))
        ++position;
    return position;
}

void InputLine::recall(std::size_t historyIndex)
{
    if (historyIndex_ == history_.size())
        draft_ = line_;
    historyIndex_ = historyIndex;
    line_ = historyIndex_ == history_.size() ? draft_ : history_[historyIndex_];
    moveTo(line_.size());
}

// Moves through the options, putting each into the line.
void InputLine::complete(int step)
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

void InputLine::replaceWord(const std::string& text)
{
    line_.replace(completion_.begin, cursor_ - completion_.begin, text);
    cursor_ = completion_.begin + text.size();
}

void InputLine::updateCompletion()
{
    closeCompletion();
    completion_ = language_.complete(line_, cursor_);

    // If the word is already one of the options, Tab moves on from there.
    const std::string word = line_.substr(completion_.begin, cursor_ - completion_.begin);
    const auto& options = completion_.options;
    const auto match = std::ranges::find(options, word, &Option::text);
    if (match != options.end())
        selected_ = static_cast<int>(match - options.begin());
}

void InputLine::closeCompletion()
{
    completion_ = {};
    selected_ = -1;
    completing_ = false;
}
