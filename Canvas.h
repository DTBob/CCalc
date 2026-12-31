#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <span>
#include <string>
#include <string_view>

// Draws boxes, lines and single lines of text in a window, with Direct2D and DirectWrite,
// which are parts of Windows. Everything is scaled by the number given to begin().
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

    // Throws std::runtime_error if Windows cannot draw. So do the functions below.
    explicit Canvas(HWND window);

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

    // What is drawn outside of the area does not show, until unclip().
    void clip(const Area& area);
    void unclip();

private:
    template <typename Interface>
    using ComPtr = Microsoft::WRL::ComPtr<Interface>;

    void createTarget();
    ComPtr<IDWriteTextFormat> createFormat(const wchar_t* font, const wchar_t* otherFont) const;
    ComPtr<IDWriteTextLayout> arrange(std::wstring_view text, float width, const Style& style) const;
    void draw(IDWriteTextLayout* layout, float x, float y, const Style& style);

    HWND window_;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<ID2D1StrokeStyle> roundStroke_;
    ComPtr<IDWriteFactory> textFactory_;
    ComPtr<IDWriteTextFormat> textFormat_;
    ComPtr<IDWriteTextFormat> digitsFormat_;
    ComPtr<IDWriteInlineObject> ellipsis_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
};
