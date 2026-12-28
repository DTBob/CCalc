#pragma once

#include <filesystem>
#include <map>
#include <string>

// Keeps named values in a small text file, so that they outlast the program. It
// knows nothing about the calculator.
class MemoryFile
{
public:
    using Values = std::map<std::string, std::string>;

    // Uses the file that the environment variable CCALC_MEMORY names. If there is
    // none, it is CCalc\memory.txt in the user's local application data folder.
    MemoryFile();

    // Empty if there is no file yet. Throws std::runtime_error if it cannot be read.
    Values read() const;

    // Saves only what differs between before and after. Everything else in the file
    // stays, as another window may have put it there. Throws std::runtime_error on
    // failure, leaving the file as it was.
    void write(const Values& before, const Values& after) const;

private:
    std::filesystem::path path_;
};