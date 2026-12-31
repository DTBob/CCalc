#pragma once

#include "Canvas.h"
#include "Guide.h"
#include "GuideLayout.h"
#include "ScrollBar.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// The guide in the window: the README, with its chapters listed on the left.
class GuideView
{
public:
    // The small buttons above the chapters. Back is only there after a jump.
    enum class Button { Keys, Print, Back };
    static constexpr int ButtonCount = 3;

    enum class Bar { Text, Chapters };

    // What the mouse is on, if it is one of these.
    struct Hovered
    {
        std::optional<Button> button;
        std::optional<int> chapter;
        std::optional<Bar> bar;
    };

    // Makes it fit an area. The first time, this reads the guide.
    void arrange(const Canvas& canvas, const Canvas::Area& area);

    void draw(Canvas& canvas, const Canvas::Area& area, const Hovered& hovered);

    // Where things are in the area that it was arranged for.
    static Canvas::Area buttonArea(const Canvas::Area& area, Button button);
    std::optional<int> chapterAt(float x, float y) const;
    std::optional<int> linkAt(float x, float y) const;
    ScrollBar bar(Bar bar) const;

    void scrollTo(Bar bar, float top);
    void scrollBy(Bar bar, float distance);
    float pageHeight() const;

    bool canGoBack() const { return !visited_.empty(); }
    void goBack();
    void goToChapter(int chapter);

    // Goes to the place that a link is for. If that is on the web, it returns the address instead.
    std::optional<std::wstring> follow(int link);

    // For printing it.
    const Guide& guide() const { return guide_; }
    std::size_t openChapter() const;  // the one being read, without its parts

private:
    // A place in the text that stays the same when its lines are broken in other places.
    struct Place
    {
        std::size_t piece;  // the first one that shows
        float part;         // how much of it does not, or below 0, how far below the top it starts
    };

    Canvas::Area textArea() const;
    Canvas::Area chaptersArea() const;
    std::size_t currentChapter() const;
    std::vector<std::size_t> listedChapters() const;
    void showCurrentChapter();
    Place place() const;
    void show(const Place& place);
    void jumpTo(float top);

    Guide guide_;
    Canvas::Area area_;
    GuideLayout layout_;

    float top_ = 0.0f;          // how far the text is scrolled
    float chaptersTop_ = 0.0f;  // and the list of chapters
    std::vector<Place> visited_;  // where Back goes, starting with the last one
};
