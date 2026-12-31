#pragma once

#include "Canvas.h"
#include "Guide.h"
#include "GuideLayout.h"
#include "Printer.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// The guide on paper, with the title, the chapter and the number of the page at the foot of
// every page.
class GuidePages
{
public:
    // All of it, or one chapter with its parts.
    GuidePages(const Guide& guide, const Canvas::Area& page, std::optional<std::size_t> chapter = {});

    std::size_t count() const { return pages_.size(); }

    // Prints the pages that the user wants, and returns how many that were. That is 0 if
    // the user has cancelled it, or if there are none.
    std::size_t print(Printer& printer) const;

private:
    void drawPage(Printer& printer, std::size_t page) const;
    std::wstring footer(const GuideLayout::Slice& slice) const;

    Canvas canvas_;
    Canvas::Area page_;
    GuideLayout layout_;
    std::vector<GuideLayout::Slice> pages_;
};
