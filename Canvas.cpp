#include "Canvas.h"

#include <d2d1helper.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace
{
    constexpr float AnyWidth = 100000.0f;

    void check(HRESULT result)
    {
        if (FAILED(result))
            throw std::runtime_error("Windows could not draw the window");
    }

    D2D1_RECT_F rectangle(const Canvas::Area& area)
    {
        return { area.x, area.y, area.right(), area.bottom() };
    }

    DWRITE_TEXT_RANGE rangeOf(const Canvas::Part& part)
    {
        return { static_cast<UINT32>(part.begin), static_cast<UINT32>(part.length) };
    }

    D2D1_SIZE_U clientSize(HWND window)
    {
        RECT client{};
        GetClientRect(window, &client);
        return { static_cast<UINT32>(client.right), static_cast<UINT32>(client.bottom) };
    }
}

Canvas::Canvas(HWND window)
    : Canvas(window, { L"Segoe UI Variable Text", L"Segoe UI", L"Cascadia Mono", L"Consolas" })
{
}

Canvas Canvas::forPaper()
{
    return Canvas(nullptr, { L"Segoe UI", L"Arial", L"Consolas", L"Courier New" });
}

Canvas::Canvas(HWND window, const Fonts& fonts)
    : window_(window)
{
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()));
    const auto round = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    check(factory_->CreateStrokeStyle(round, nullptr, 0, roundStroke_.GetAddressOf()));
    check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(textFactory_.GetAddressOf())));
    textFont_ = chooseFont(fonts.text, fonts.otherText);
    digitsFont_ = chooseFont(fonts.digits, fonts.otherDigits);
    textFormat_ = createFormat(textFont_);
    digitsFormat_ = createFormat(digitsFont_);
    check(textFactory_->CreateEllipsisTrimmingSign(textFormat_.Get(), ellipsis_.GetAddressOf()));
}

// Returns the other font if this version of Windows does not have the first one.
const wchar_t* Canvas::chooseFont(const wchar_t* font, const wchar_t* otherFont) const
{
    ComPtr<IDWriteFontCollection> fonts;
    check(textFactory_->GetSystemFontCollection(fonts.GetAddressOf()));
    UINT32 index = 0;
    BOOL exists = FALSE;
    check(fonts->FindFamilyName(font, &index, &exists));
    return exists ? font : otherFont;
}

Canvas::ComPtr<IDWriteTextFormat> Canvas::createFormat(const wchar_t* font) const
{
    ComPtr<IDWriteTextFormat> format;
    check(textFactory_->CreateTextFormat(font, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"en-us", format.GetAddressOf()));
    check(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    return format;
}

void Canvas::createTarget()
{
    // At 96 dots per inch a unit is a pixel. begin() does the scaling instead.
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f);
    check(factory_->CreateHwndRenderTarget(properties, D2D1::HwndRenderTargetProperties(window_, clientSize(window_)),
        target_.ReleaseAndGetAddressOf()));
    check(target_->CreateSolidColorBrush(D2D1::ColorF(0), brush_.ReleaseAndGetAddressOf()));
    partBrushes_.clear();  // they only work with the target they were made for
}

ID2D1SolidColorBrush* Canvas::brushFor(unsigned colour)
{
    ComPtr<ID2D1SolidColorBrush>& brush = partBrushes_[colour];
    if (!brush)
        check(target_->CreateSolidColorBrush(D2D1::ColorF(colour), brush.GetAddressOf()));
    return brush.Get();
}

void Canvas::resize()
{
    if (target_ && FAILED(target_->Resize(clientSize(window_))))
        target_.Reset();
}

void Canvas::begin(float scale, unsigned background)
{
    if (!target_)
        createTarget();
    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
    target_->Clear(D2D1::ColorF(background));
}

bool Canvas::end()
{
    const HRESULT result = target_->EndDraw();
    if (result == D2DERR_RECREATE_TARGET)
    {
        // The graphics driver has restarted, for example.
        target_.Reset();
        return false;
    }
    check(result);
    return true;
}

void Canvas::fill(const Area& area, unsigned colour, float radius)
{
    brush_->SetColor(D2D1::ColorF(colour));
    target_->FillRoundedRectangle(D2D1::RoundedRect(rectangle(area), radius, radius), brush_.Get());
}

void Canvas::outline(const Area& area, unsigned colour, float radius, float thickness)
{
    brush_->SetColor(D2D1::ColorF(colour));
    const Area middle = area.inset(thickness / 2.0f, thickness / 2.0f);
    target_->DrawRoundedRectangle(D2D1::RoundedRect(rectangle(middle), radius, radius), brush_.Get(), thickness);
}

void Canvas::line(std::span<const Position> points, unsigned colour, float thickness)
{
    if (points.size() == 1)
        dot(points.front(), colour, thickness / 2.0f);
    if (points.size() < 2)
        return;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    check(factory_->CreatePathGeometry(path.GetAddressOf()));
    check(path->Open(sink.GetAddressOf()));
    sink->BeginFigure({ points.front().x, points.front().y }, D2D1_FIGURE_BEGIN_HOLLOW);
    for (const Position& point : points.subspan(1))
        sink->AddLine({ point.x, point.y });
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    check(sink->Close());
    brush_->SetColor(D2D1::ColorF(colour));
    target_->DrawGeometry(path.Get(), brush_.Get(), thickness, roundStroke_.Get());
}

void Canvas::dot(const Position& centre, unsigned colour, float radius)
{
    brush_->SetColor(D2D1::ColorF(colour));
    target_->FillEllipse(D2D1::Ellipse({ centre.x, centre.y }, radius, radius), brush_.Get());
}

Canvas::ComPtr<IDWriteTextLayout> Canvas::createLayout(std::wstring_view text, float width, const Style& style) const
{
    IDWriteTextFormat* const format = (style.font == Font::Digits ? digitsFormat_ : textFormat_).Get();
    const UINT32 length = static_cast<UINT32>(text.size());
    ComPtr<IDWriteTextLayout> layout;
    check(textFactory_->CreateTextLayout(text.data(), length, format, std::max(width, 0.0f), 0.0f, layout.GetAddressOf()));

    const DWRITE_TEXT_RANGE all{ 0, length };
    check(layout->SetFontSize(style.size, all));
    if (style.bold)
        check(layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all));
    return layout;
}

Canvas::ComPtr<IDWriteTextLayout> Canvas::arrangeLine(std::wstring_view text, float width, const Style& style) const
{
    const auto layout = createLayout(text, width, style);
    check(layout->SetTextAlignment(style.align == Align::Left ? DWRITE_TEXT_ALIGNMENT_LEADING
        : style.align == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER));
    const DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
    check(layout->SetTrimming(&trimming, ellipsis_.Get()));
    return layout;
}

void Canvas::draw(IDWriteTextLayout* layout, float x, float y, const Style& style)
{
    brush_->SetColor(D2D1::ColorF(style.colour, style.opacity));
    target_->DrawTextLayout({ x, y }, layout, brush_.Get());
}

void Canvas::text(std::wstring_view text, const Area& area, const Style& style)
{
    const auto layout = arrangeLine(text, area.width, style);
    DWRITE_TEXT_METRICS metrics{};
    check(layout->GetMetrics(&metrics));
    draw(layout.Get(), area.x, area.y + (area.height - metrics.height) / 2.0f, style);
}

void Canvas::textOnBaseline(std::wstring_view text, const Area& area, const Style& style)
{
    const auto layout = arrangeLine(text, area.width, style);
    DWRITE_LINE_METRICS line{};
    UINT32 lines = 0;
    check(layout->GetLineMetrics(&line, 1, &lines));
    draw(layout.Get(), area.x, area.y - line.baseline, style);
}

float Canvas::widthOf(std::wstring_view text, const Style& style) const
{
    DWRITE_TEXT_METRICS metrics{};
    check(arrangeLine(text, AnyWidth, style)->GetMetrics(&metrics));
    return metrics.widthIncludingTrailingWhitespace;
}

Canvas::Passage Canvas::arrange(std::wstring_view text, float width, float lineHeight, const Style& style, std::vector<Part> parts) const
{
    Passage passage;
    passage.layout_ = createLayout(text, width, style);
    passage.style_ = style;
    passage.parts_ = std::move(parts);

    IDWriteTextLayout* const layout = passage.layout_.Get();
    check(layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP));
    // Without this, lines with another font in them would be higher than the rest.
    check(layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.75f));
    for (const Part& part : passage.parts_)
    {
        const DWRITE_TEXT_RANGE range = rangeOf(part);
        if (part.font)
            check(layout->SetFontFamilyName(*part.font == Font::Digits ? digitsFont_ : textFont_, range));
        if (part.size)
            check(layout->SetFontSize(*part.size, range));
        if (part.bold)
            check(layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range));
        if (part.italic)
            check(layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range));
        if (part.underlined)
            check(layout->SetUnderline(TRUE, range));
    }

    DWRITE_TEXT_METRICS metrics{};
    check(layout->GetMetrics(&metrics));
    passage.width_ = metrics.width;
    passage.height_ = metrics.height;
    return passage;
}

void Canvas::draw(const Passage& passage, const Position& place)
{
    for (const Part& part : passage.parts_)
    {
        if (part.colour)
            check(passage.layout_->SetDrawingEffect(brushFor(*part.colour), rangeOf(part)));
    }
    draw(passage.layout_.Get(), place.x, place.y, passage.style_);
}

std::optional<std::size_t> Canvas::Passage::characterAt(const Position& place) const
{
    BOOL isAfterMiddle = FALSE;
    BOOL isInside = FALSE;
    DWRITE_HIT_TEST_METRICS found{};
    check(layout_->HitTestPoint(place.x, place.y, &isAfterMiddle, &isInside, &found));
    return isInside ? std::optional<std::size_t>(found.textPosition) : std::nullopt;
}

void Canvas::Passage::drawWith(IDWriteTextRenderer& renderer, const Position& place) const
{
    check(layout_->Draw(nullptr, &renderer, place.x, place.y));
}

void Canvas::clip(const Area& area)
{
    target_->PushAxisAlignedClip(rectangle(area), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
}

void Canvas::unclip()
{
    target_->PopAxisAlignedClip();
}
