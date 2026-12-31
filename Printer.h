#pragma once

#include "Canvas.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Prints text and boxes with the printer that the user chooses. One unit of the pages is a
// bit smaller than on the screen. All of this throws std::runtime_error if it does not work.
class Printer
{
public:
    enum class Extent { All, Selection, Pages };

    // Shows the print dialog of Windows. Returns nothing if the user cancels it.
    static std::optional<Printer> choose(HWND owner, bool offersSelection);

    Printer(Printer&& other) noexcept;
    Printer& operator=(Printer&&) = delete;
    ~Printer();

    const std::wstring& name() const { return name_; }
    Extent extent() const { return extent_; }
    bool wantsPage(std::size_t page) const;  // the first is page 1

    // Where things can go on a page, which leaves a margin.
    Canvas::Area page() const;

    // Returns false if the user cancels it after all, such as when Windows asks for the name of a file.
    bool begin(const std::wstring& title);
    void beginPage();
    void endPage();
    void end();

    void fill(const Canvas::Area& area, unsigned colour, float radius = 0.0f);
    void draw(const Canvas::Passage& passage, const Canvas::Position& place);
    void clip(const Canvas::Area& area);
    void unclip();

private:
    struct PageRange
    {
        std::size_t first;
        std::size_t last;
    };

    explicit Printer(HDC context);
    RECT pixels(const Canvas::Area& area) const;

    HDC context_;
    std::wstring name_;
    Extent extent_ = Extent::All;
    std::vector<PageRange> ranges_;
    float scaleX_;  // from units to the dots of the printer
    float scaleY_;
    bool isPrinting_ = false;
};
