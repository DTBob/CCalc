#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Draws boxes, lines and text in a window, with Direct2D and DirectWrite, which are parts
// of Windows. Everything is scaled by the number given to begin().
class Canvas
{
public:
    enum class Font { Text, Digits };  // every character of Digits is equally wide
    enum class Align { Left, Centre, Right };

    struct Area
    {
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;

        float right() const { return x + width; }
        float bottom() const { return y + height; }
        bool contains(float px, float py) const { return px >= x && px < right() && py >= y && py < bottom(); }
        Area inset(float dx, float dy) const { return { x + dx, y + dy, width - 2.0f * dx, height - 2.0f * dy }; }

        bool operator==(const Area&) const = default;
    };

    struct Position
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    struct Style
    {
        float size = 13.0f;
        unsigned colour = 0xFFFFFF;  // red, green and blue, with a byte for each
        Align align = Align::Left;
        Font font = Font::Text;
        float opacity = 1.0f;
        bool bold = false;
    };

    // A part of a text that looks different from the rest. Later parts can change earlier ones.
    struct Part
    {
        std::size_t begin = 0;
        std::size_t length = 0;
        std::optional<Font> font;
        std::optional<float> size;
        std::optional<unsigned> colour;
        bool bold = false;
        bool italic = false;
        bool underlined = false;
    };

    // Text over as many lines as it needs. To arrange it takes much longer than to draw it.
    class Passage;

    // Throws std::runtime_error if Windows cannot draw. So do the functions below.
    explicit Canvas(HWND window);

    // One that only arranges text, for a Printer to draw. Not every printer can use the
    // fonts of the window, so it has others.
    static Canvas forPaper();

    void resize();

    void begin(float scale, unsigned background);
    // Returns false if everything has to be drawn again.
    bool end();

    void fill(const Area& area, unsigned colour, float radius = 0.0f);
    void outline(const Area& area, unsigned colour, float radius, float thickness);

    // A line from point to point, with round corners. One point alone gives a dot.
    void line(std::span<const Position> points, unsigned colour, float thickness);
    void dot(const Position& centre, unsigned colour, float radius);

    // Text that is too long for the area ends in an ellipsis. It is centred vertically.
    void text(std::wstring_view text, const Area& area, const Style& style);
    // The same with the foot of the letters at area.y, to line up text of different sizes.
    void textOnBaseline(std::wstring_view text, const Area& area, const Style& style);
    float widthOf(std::wstring_view text, const Style& style) const;

    Passage arrange(std::wstring_view text, float width, float lineHeight, const Style& style, std::vector<Part> parts = {}) const;
    void draw(const Passage& passage, const Position& place);

    // What is drawn outside of the area does not show, until unclip().
    void clip(const Area& area);
    void unclip();

private:
    template <typename Interface>
    using ComPtr = Microsoft::WRL::ComPtr<Interface>;

    // Text and digits are in the first font of each pair that Windows has.
    struct Fonts
    {
        const wchar_t* text;
        const wchar_t* otherText;
        const wchar_t* digits;
        const wchar_t* otherDigits;
    };
    Canvas(HWND window, const Fonts& fonts);

    void createTarget();
    const wchar_t* chooseFont(const wchar_t* font, const wchar_t* otherFont) const;
    ComPtr<IDWriteTextFormat> createFormat(const wchar_t* font) const;
    ComPtr<IDWriteTextLayout> createLayout(std::wstring_view text, float width, const Style& style) const;
    ComPtr<IDWriteTextLayout> arrangeLine(std::wstring_view text, float width, const Style& style) const;
    void draw(IDWriteTextLayout* layout, float x, float y, const Style& style);
    ID2D1SolidColorBrush* brushFor(unsigned colour);

    HWND window_;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<ID2D1StrokeStyle> roundStroke_;
    ComPtr<IDWriteFactory> textFactory_;
    const wchar_t* textFont_ = nullptr;
    const wchar_t* digitsFont_ = nullptr;
    ComPtr<IDWriteTextFormat> textFormat_;
    ComPtr<IDWriteTextFormat> digitsFormat_;
    ComPtr<IDWriteInlineObject> ellipsis_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    std::map<unsigned, ComPtr<ID2D1SolidColorBrush>> partBrushes_;  // by their colours
};

class Canvas::Passage
{
public:
    float width() const { return width_; }  // of the longest line
    float height() const { return height_; }

    // The character at a place, measured from the top left corner.
    std::optional<std::size_t> characterAt(const Position& place) const;

    // Has something other than a canvas draw it, in the one colour that most of it has.
    void drawWith(IDWriteTextRenderer& renderer, const Position& place) const;
    unsigned colour() const { return style_.colour; }

private:
    friend class Canvas;

    ComPtr<IDWriteTextLayout> layout_;
    Style style_;
    std::vector<Part> parts_;
    float width_ = 0.0f;
    float height_ = 0.0f;
};
