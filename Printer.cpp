#include "Printer.h"

#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace
{
    template <typename Interface>
    using ComPtr = Microsoft::WRL::ComPtr<Interface>;

    constexpr float UnitsPerInch = 106.0f;  // text of 14 units is 9.5 points high
    constexpr float Margin = 0.7f;          // in inches
    constexpr DWORD LastPage = 9999;        // how many there are depends on the paper

    void check(bool worked)
    {
        if (!worked)
            throw std::runtime_error("Windows could not print this");
    }

    int rounded(float value)
    {
        return static_cast<int>(std::lround(value));
    }

    COLORREF colourOf(unsigned colour)
    {
        return RGB(colour >> 16 & 0xFF, colour >> 8 & 0xFF, colour & 0xFF);
    }

    // DirectWrite says which letters go where, and this has Windows print them. They stay
    // letters, so in a PDF they can be searched and copied.
    class TextPrinter : public IDWriteTextRenderer
    {
    public:
        TextPrinter(HDC context, float scaleX, float scaleY)
            : context_(context), scaleX_(scaleX), scaleY_(scaleY)
        {
            check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory_.GetAddressOf()))));
            check(SUCCEEDED(factory_->GetGdiInterop(fonts_.GetAddressOf())));
        }
        TextPrinter(const TextPrinter&) = delete;
        TextPrinter& operator=(const TextPrinter&) = delete;

        HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION* description, IUnknown*) override
        {
            LOGFONTW look{};
            if (const HRESULT result = fonts_->ConvertFontFaceToLOGFONT(run->fontFace, &look); FAILED(result))
                return result;
            look.lfHeight = -rounded(run->fontEmSize * scaleY_);
            const HFONT font = CreateFontIndirectW(&look);
            if (!font)
                return E_FAIL;

            // Every letter goes to the dot nearest to its place, so that the rounding does not add up.
            std::vector<INT> advances;
            float place = x * scaleX_;
            int dot = rounded(place);
            for (UINT32 i = 0; i < run->glyphCount; ++i)
            {
                place += run->glyphAdvances[i] * scaleX_;
                advances.push_back(rounded(place) - dot);
                dot = rounded(place);
            }

            bool isLetterByLetter = description->stringLength == run->glyphCount;
            for (UINT32 i = 0; isLetterByLetter && i < run->glyphCount; ++i)
                isLetterByLetter = description->clusterMap[i] == i;
            const auto* const letters = isLetterByLetter ? description->string : reinterpret_cast<const wchar_t*>(run->glyphIndices);

            const HGDIOBJ before = SelectObject(context_, font);
            const BOOL printed = ExtTextOutW(context_, rounded(x * scaleX_), rounded(y * scaleY_), isLetterByLetter ? 0 : ETO_GLYPH_INDEX,
                nullptr, letters, run->glyphCount, advances.data());
            SelectObject(context_, before);
            DeleteObject(font);
            return printed ? S_OK : E_FAIL;
        }

        // Nothing on paper has these.
        HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

        HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* isDisabled) override
        {
            *isDisabled = TRUE;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* transform) override
        {
            *transform = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* pixels) override
        {
            *pixels = 1.0f;
            return S_OK;
        }

        // It is only used while draw() runs, so nothing has to count who needs it.
        ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
        ULONG STDMETHODCALLTYPE Release() override { return 1; }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override
        {
            const bool isKnown = id == __uuidof(IUnknown) || id == __uuidof(IDWritePixelSnapping) || id == __uuidof(IDWriteTextRenderer);
            *object = isKnown ? this : nullptr;
            return isKnown ? S_OK : E_NOINTERFACE;
        }

    private:
        HDC context_;
        float scaleX_;
        float scaleY_;
        ComPtr<IDWriteFactory> factory_;
        ComPtr<IDWriteGdiInterop> fonts_;
    };
}

std::optional<Printer> Printer::choose(HWND owner, bool offersSelection)
{
    PRINTPAGERANGE ranges[20]{};
    PRINTDLGEXW dialog{ sizeof(dialog) };
    dialog.hwndOwner = owner;
    dialog.Flags = PD_RETURNDC | PD_USEDEVMODECOPIESANDCOLLATE | PD_HIDEPRINTTOFILE | PD_NOCURRENTPAGE | (offersSelection ? 0 : PD_NOSELECTION);
    dialog.nMaxPageRanges = static_cast<DWORD>(std::size(ranges));
    dialog.lpPageRanges = ranges;
    dialog.nMinPage = 1;
    dialog.nMaxPage = LastPage;
    dialog.nCopies = 1;
    dialog.nStartPage = START_PAGE_GENERAL;
    const HRESULT result = PrintDlgExW(&dialog);

    std::optional<Printer> printer = dialog.hDC ? std::optional(Printer(dialog.hDC)) : std::nullopt;
    std::wstring name;
    if (dialog.hDevNames)
    {
        if (const auto* const names = static_cast<const DEVNAMES*>(GlobalLock(dialog.hDevNames)))
            name = reinterpret_cast<const wchar_t*>(names) + names->wDeviceOffset;
        GlobalUnlock(dialog.hDevNames);
        GlobalFree(dialog.hDevNames);
    }
    if (dialog.hDevMode)
        GlobalFree(dialog.hDevMode);
    if (FAILED(result))
        throw std::runtime_error("Windows could not show its print dialog");
    if (dialog.dwResultAction != PD_RESULT_PRINT)
        return std::nullopt;
    check(printer.has_value());

    printer->name_ = std::move(name);
    if (dialog.Flags & PD_SELECTION)
    {
        printer->extent_ = Extent::Selection;
    }
    else if (dialog.Flags & PD_PAGENUMS)
    {
        printer->extent_ = Extent::Pages;
        for (DWORD i = 0; i < dialog.nPageRanges; ++i)
            printer->ranges_.push_back({ std::min(ranges[i].nFromPage, ranges[i].nToPage), std::max(ranges[i].nFromPage, ranges[i].nToPage) });
    }
    return printer;
}

Printer::Printer(HDC context)
    : context_(context), scaleX_(GetDeviceCaps(context, LOGPIXELSX) / UnitsPerInch), scaleY_(GetDeviceCaps(context, LOGPIXELSY) / UnitsPerInch)
{
}

Printer::Printer(Printer&& other) noexcept
    : context_(std::exchange(other.context_, nullptr)), name_(std::move(other.name_)), extent_(other.extent_), ranges_(std::move(other.ranges_)),
      scaleX_(other.scaleX_), scaleY_(other.scaleY_), isPrinting_(std::exchange(other.isPrinting_, false))
{
}

Printer::~Printer()
{
    if (isPrinting_)  // something went wrong
        AbortDoc(context_);
    if (context_)
        DeleteDC(context_);
}

bool Printer::wantsPage(std::size_t page) const
{
    return extent_ != Extent::Pages || std::ranges::any_of(ranges_, [&](const PageRange& range) { return page >= range.first && page <= range.last; });
}

// The dots start at the first place that the printer can reach.
Canvas::Area Printer::page() const
{
    const auto units = [&](int width, float scale) { return GetDeviceCaps(context_, width) / scale; };
    const float left = units(PHYSICALOFFSETX, scaleX_);
    const float top = units(PHYSICALOFFSETY, scaleY_);
    const float width = units(HORZRES, scaleX_);
    const float height = units(VERTRES, scaleY_);
    const float right = units(PHYSICALWIDTH, scaleX_) - left - width;
    const float bottom = units(PHYSICALHEIGHT, scaleY_) - top - height;
    const auto inside = [](float edge) { return std::max(Margin * UnitsPerInch - edge, 0.0f); };
    return { inside(left), inside(top), width - inside(left) - inside(right), height - inside(top) - inside(bottom) };
}

bool Printer::begin(const std::wstring& title)
{
    DOCINFOW document{ sizeof(document) };
    document.lpszDocName = title.c_str();
    if (StartDocW(context_, &document) > 0)
    {
        isPrinting_ = true;
        return true;
    }
    const DWORD error = GetLastError();
    check(error == ERROR_CANCELLED || error == ERROR_PRINT_CANCELLED);
    return false;
}

void Printer::beginPage()
{
    check(StartPage(context_) > 0);
    SetBkMode(context_, TRANSPARENT);
    SetTextAlign(context_, TA_BASELINE | TA_LEFT);
}

void Printer::endPage()
{
    check(EndPage(context_) > 0);
}

void Printer::end()
{
    check(EndDoc(context_) > 0);
    isPrinting_ = false;
}

RECT Printer::pixels(const Canvas::Area& area) const
{
    return { rounded(area.x * scaleX_), rounded(area.y * scaleY_), rounded(area.right() * scaleX_), rounded(area.bottom() * scaleY_) };
}

void Printer::fill(const Canvas::Area& area, unsigned colour, float radius)
{
    const RECT box = pixels(area);
    SelectObject(context_, GetStockObject(DC_BRUSH));
    SelectObject(context_, GetStockObject(NULL_PEN));
    SetDCBrushColor(context_, colourOf(colour));
    // Without a pen, it leaves out the last row and column.
    RoundRect(context_, box.left, box.top, box.right + 1, box.bottom + 1, rounded(2.0f * radius * scaleX_), rounded(2.0f * radius * scaleY_));
}

void Printer::draw(const Canvas::Passage& passage, const Canvas::Position& place)
{
    SetTextColor(context_, colourOf(passage.colour()));
    TextPrinter text(context_, scaleX_, scaleY_);
    passage.drawWith(text, place);
}

void Printer::clip(const Canvas::Area& area)
{
    const RECT box = pixels(area);
    SaveDC(context_);
    IntersectClipRect(context_, box.left, box.top, box.right, box.bottom);
}

void Printer::unclip()
{
    RestoreDC(context_, -1);
}
