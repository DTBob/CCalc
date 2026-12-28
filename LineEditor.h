#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

// Reads lines from the console, colouring them and offering completions as the
// user types. It knows nothing about the calculator: the two callbacks do.
class LineEditor
{
public:
    struct Key;  // a key press, private to LineEditor.cpp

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

    using Highlighter = std::function<std::vector<Span>(const std::string& line)>;
    using Completer = std::function<Completion(const std::string& line, std::size_t cursor)>;

    // Says whether to accept the line at once, without waiting for Enter. Asked
    // whenever a character is typed at the end of the line.
    using Finisher = std::function<bool(const std::string& line)>;

    // The function keys type the given commands, starting with F1.
    LineEditor(Highlighter highlighter, Completer completer, Finisher finisher, std::vector<std::string> functionKeys);
    ~LineEditor();
    LineEditor(const LineEditor&) = delete;
    LineEditor& operator=(const LineEditor&) = delete;

    // True if input and output are both a console. ANSI colour codes then work for
    // as long as this object exists.
    bool interactive() const { return interactive_; }

    // Returns false when there is no more input, or the user pressed Ctrl+C.
    // Unless interactive, this simply reads the next line of input.
    bool readLine(const std::string& prompt, std::string& line);

private:
    enum class Result { Editing, Accepted, Cancelled };

    Result handleKey(const Key& key);
    Result typeCommand(const std::string& command);
    Result acceptIfFinished();
    void insert(char c);
    void erase(std::size_t position);
    void moveTo(std::size_t position);
    std::size_t wordLeft() const;
    std::size_t wordRight() const;
    void recall(std::size_t historyIndex);
    void complete(int step);
    void replaceWord(const std::string& text);
    void updateCompletion();
    void closeCompletion();
    void draw(const std::string& prompt, bool finished);

    Highlighter highlighter_;
    Completer completer_;
    Finisher finisher_;
    std::vector<std::string> functionKeys_;

    bool interactive_ = false;
    unsigned long outputMode_ = 0;  // the console's own setting, to put back

    std::string line_;
    std::size_t cursor_ = 0;
    std::size_t firstShown_ = 0;  // lines wider than the window scroll sideways

    Completion completion_;
    int selected_ = -1;       // index into completion_.options, or -1
    bool completing_ = false; // Tab has replaced the typed word with an option
    std::string typedWord_;   // what Tab replaced

    bool acceptedEarly_ = false;  // the last line did not wait for Enter

    std::vector<std::string> history_;
    std::size_t historyIndex_ = 0;  // history_.size() is the line being typed
    std::string draft_;             // that line, kept while browsing the history
};
