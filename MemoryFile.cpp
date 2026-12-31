#include "MemoryFile.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>

namespace
{
    std::filesystem::path environmentPath(const wchar_t* name)
    {
        std::wstring value(GetEnvironmentVariableW(name, nullptr, 0), L'\0');
        value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
        return value;
    }

    // Another program, such as a virus scanner, can be using the file for a moment.
    template <typename Attempt>
    bool retry(Attempt attempt)
    {
        for (int tries = 0; tries < 20; ++tries)
        {
            if (attempt())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }

    // Makes windows that save at the same moment take turns.
    class Turn
    {
    public:
        Turn() : mutex_(CreateMutexW(nullptr, FALSE, L"Local\\CCalc memory"))
        {
            if (mutex_)
                WaitForSingleObject(mutex_, 2000);
        }

        ~Turn()
        {
            if (!mutex_)
                return;
            ReleaseMutex(mutex_);
            CloseHandle(mutex_);
        }

        Turn(const Turn&) = delete;
        Turn& operator=(const Turn&) = delete;

    private:
        HANDLE mutex_;
    };

    std::string trim(std::string_view text)
    {
        constexpr const char* Blanks = " \t\r";
        const std::size_t first = text.find_first_not_of(Blanks);
        if (first == std::string_view::npos)
            return {};
        return std::string(text.substr(first, text.find_last_not_of(Blanks) - first + 1));
    }
}

MemoryFile::MemoryFile() : path_(environmentPath(L"CCALC_MEMORY"))
{
    if (!path_.empty())
        return;
    if (const std::filesystem::path folder = environmentPath(L"LOCALAPPDATA"); !folder.empty())
        path_ = folder / L"CCalc" / L"memory.txt";
}

MemoryFile::Values MemoryFile::read() const
{
    std::error_code error;
    if (path_.empty() || (!std::filesystem::exists(path_, error) && !error))
        return {};

    std::ifstream file;
    if (!retry([&] { file.clear(); file.open(path_); return file.is_open(); }))
        throw std::runtime_error("the file with the saved registers, matrices and programs cannot be read");

    Values values;
    std::string line;
    for (bool first = true; std::getline(file, line); first = false)
    {
        if (first && line.starts_with("\xEF\xBB\xBF"))  // some editors mark the file as UTF-8
            line.erase(0, 3);
        const std::string text = trim(line);
        if (text.empty() || text.starts_with('#'))
            continue;
        const std::size_t equals = text.find('=');
        values[trim(text.substr(0, equals))] = equals == std::string::npos ? "" : trim(text.substr(equals + 1));
    }
    if (file.bad())
        throw std::runtime_error("the file with the saved registers, matrices and programs cannot be read");
    return values;
}

void MemoryFile::write(const Values& before, const Values& after) const
{
    if (path_.empty())
        throw std::runtime_error("there is nowhere to save the registers, matrices and programs");

    const Turn turn;
    Values values = read();
    for (const auto& [name, value] : before)
    {
        if (!after.contains(name))
            values.erase(name);
    }
    for (const auto& [name, value] : after)
    {
        if (const auto old = before.find(name); old == before.end() || old->second != value)
            values[name] = value;
    }

    // The new file takes the place of the old one only once it is complete.
    std::error_code error;
    if (path_.has_parent_path())
        std::filesystem::create_directories(path_.parent_path(), error);
    std::filesystem::path unfinished = path_;
    unfinished += L".new";
    std::ofstream file(unfinished);
    file << "# CCalc keeps registers, matrices and programs here, and rewrites this file when they change.\n";
    for (const auto& [name, value] : values)
        file << name << " = " << value << '\n';
    file.close();

    if (!file || !retry([&] { std::filesystem::rename(unfinished, path_, error); return !error; }))
    {
        std::filesystem::remove(unfinished, error);
        throw std::runtime_error("the registers, matrices and programs could not be saved");
    }
}