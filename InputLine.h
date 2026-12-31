#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// The line that is being typed, with its completions and the earlier lines. It neither
// reads the keyboard nor draws anything, so the console and the window can share it.
// It knows nothing about the calculator: the functions in Language do.
class InputLine
{
public:
    struct Key
    {
        unsigned code = 0;      // a virtual key code of Windows, or 0
        wchar_t character = 0;  // 0 if the key does not type anything
        bool ctrl = false;
        bool shift = false;
        bool alt = false;
    };

    // Part of the line to draw in a colour, given as an ANSI code such as 96.
    struct Span
    {
        std::size_t begin = 0;
        std::size_t length = 0;
        int colour = 0;
    };

    struct Option
    {
        std::string text;
        std::string help;
    };

    // Ways to finish the word that runs from begin to the cursor.
    struct Completion
    {
        std::size_t begin = 0;
        std::vector<Option> options;
    };

    struct Language
    {
        std::function<std::vector<Span>(const std::string& line)> highlight;
        std::function<Completion(const std::string& line, std::size_t cursor)> complete;

        // Says whether to accept the line at once, without waiting for Enter. Asked
        // whenever a character is typed at the end of the line.
        std::function<bool(const std::string& line)> isFinished;

        // What the function keys type, starting with F1.
        std::vector<std::string> functionKeys;
    };

    enum class Result { Editing, Accepted, Cancelled };

    explicit InputLine(Language language);

    const std::string& text() const { return line_; }
    std::size_t cursor() const { return cursor_; }
    std::vector<Span> highlights() const { return language_.highlight(line_); }

    const Completion& completion() const { return completion_; }
    int selected() const { return selected_; }  // index into completion().options, or -1

    // Accepted means that the line is ready, and Cancelled that Ctrl+C was pressed.
    Result handleKey(const Key& key);

    void moveTo(std::size_t position);

    // Types some text at the cursor, without running anything, however it ends.
    void paste(std::wstring_view text);

    // Puts another line in place of this one, with the cursor at the end.
    void replace(std::string line);

    // Offers completions without waiting for something to be typed.
    void updateCompletion();

    // Puts one of the options in the line.
    void choose(std::size_t option);

    // Starts a new line.
    void clear();

    // Takes the line, to run it, and starts a new one. Up will bring it back.
    std::string accept();

private:
    Result typeCommand(const std::string& command);
    Result acceptIfFinished();
    void insert(char c);
    void erase(std::size_t position);
    std::size_t wordLeft() const;
    std::size_t wordRight() const;
    void recall(std::size_t historyIndex);
    void complete(int step);
    void replaceWord(const std::string& text);
    void closeCompletion();

    Language language_;

    std::string line_;
    std::size_t cursor_ = 0;

    Completion completion_;
    int selected_ = -1;
    bool completing_ = false; // Tab has replaced the typed word with an option
    std::string typedWord_;   // what Tab replaced

    std::vector<std::string> history_;
    std::size_t historyIndex_ = 0;  // history_.size() is the line being typed
    std::string draft_;             // that line, kept while browsing the history
};
