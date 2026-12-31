#pragma once

#include "InputLine.h"

#include <cstddef>
#include <string>

// Reads lines from the console, colouring them and showing completions as the user types.
class LineEditor
{
public:
    explicit LineEditor(InputLine& input);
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
    void draw(const std::string& prompt, bool finished);

    InputLine& input_;
    bool interactive_ = false;
    unsigned long outputMode_ = 0;  // the console's own setting, to put back
    std::size_t firstShown_ = 0;    // lines wider than the window scroll sideways
};
