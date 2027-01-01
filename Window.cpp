#include "Window.h"

#include "Calculator.h"
#include "Canvas.h"
#include "GraphView.h"
#include "Guide.h"
#include "GuideLayout.h"
#include "GuidePages.h"
#include "GuideView.h"
#include "InputLine.h"
#include "Keypad.h"
#include "Printer.h"
#include "ScrollBar.h"
#include "Session.h"

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <format>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    using Align = Canvas::Align;
    using Area = Canvas::Area;
    using Font = Canvas::Font;
    using Shift = Keypad::Shift;
    using Style = Canvas::Style;

    // The size the window is drawn at when nothing is scaled. In a larger window
    // everything grows, and room that is left over goes to wider keys or more levels.
    constexpr float DesignWidth = 960.0f;
    constexpr float DesignHeight = 642.0f;
    constexpr float SmallestScale = 0.6f;

    constexpr float Margin = 20.0f;
    constexpr float Gap = 8.0f;
    constexpr float KeyHeight = 60.0f;
    constexpr float LabelHeight = 18.0f;    // of the gold labels, which are above the keys
    constexpr float BracketHeight = 13.0f;  // of the word CLEAR between the rows
    constexpr float LevelHeight = 25.0f;
    constexpr float FirstLevelHeight = 44.0f;
    constexpr float InputHeight = 42.0f;
    constexpr float OptionHeight = 28.0f;
    constexpr float HelpLineHeight = 19.0f;
    constexpr float HelpPadding = 10.0f;     // above and below it
    constexpr float MatrixRowHeight = 18.0f;
    constexpr float SmallestMatrixText = 11.0f;
    constexpr int MaxOptionsShown = 12;

    constexpr unsigned Background = 0x202226;
    constexpr unsigned DisplayBackground = 0x131518;
    constexpr unsigned PopupBackground = 0x2B2E34;
    constexpr unsigned PopupBorder = 0x4A4F59;
    constexpr unsigned SelectedOption = 0x3D5FA8;
    constexpr unsigned SelectedPage = 0x3D5FA8;
    constexpr unsigned OtherPage = 0x2B2E34;
    constexpr unsigned CurrentLine = 0x2C3A5A;
    constexpr unsigned Separator = 0x343840;
    constexpr unsigned KeyColour = 0x33363D;
    constexpr unsigned DigitColour = 0x4B505B;
    constexpr unsigned GoldKey = 0xE3AC3E;
    constexpr unsigned BlueKey = 0x7DB9FF;
    constexpr unsigned DarkInk = 0x17181A;
    constexpr unsigned White = 0xFFFFFF;
    constexpr unsigned TextColour = 0xECEDEF;
    constexpr unsigned MessageColour = 0xD5D8DD;
    constexpr unsigned ErrorColour = 0xFF9A90;
    constexpr unsigned QuietColour = 0xB9BDC4;
    constexpr unsigned NoteColour = 0x9DA2AA;
    constexpr unsigned HintColour = 0xA3A8B0;
    constexpr unsigned GoldLabel = 0xEDBB55;
    constexpr unsigned BlueLabel = 0x93C5FF;
    constexpr unsigned NameColour = 0xF0D264;

    constexpr UINT_PTR CaretTimer = 1;
    constexpr UINT_PTR TipTimer = 2;
    constexpr UINT TipDelay = 600;
    constexpr UINT_PTR GraphTimer = 3;
    constexpr UINT GraphDelay = 10;
    constexpr std::chrono::seconds LongestGraphUpdate{ 10 };

    constexpr wchar_t ClassName[] = L"CCalc";

    // The small buttons next to the pages, for what the HP calculators have no keys for.
    struct Button
    {
        const wchar_t* label;
        const char* command;
        float width;
    };
    constexpr Button Buttons[] = { { L"All digits", "std", 78.0f }, { L"Help", "help", 48.0f }, { L"Guide", "guide", 52.0f },
        { L"Graph", "graph", 54.0f }, { L"Plot", "plot", 46.0f }, { L"About", "about", 54.0f } };

    constexpr Canvas::Style HelpStyle{ .size = 14.0f, .colour = MessageColour, .font = Font::Digits };

    std::wstring widen(std::string_view text)
    {
        std::wstring result;
        for (const char c : text)
            result += static_cast<unsigned char>(c);
        return result;
    }

    std::string narrow(std::wstring_view text)
    {
        std::string result;
        for (const wchar_t c : text)
            result += c < 256 ? static_cast<char>(c) : '?';
        return result;
    }

    // For the text that a command shows over the keys.
    std::wstring helpTitleOf(std::string_view command)
    {
        const std::string name = Session::normalize(std::string(command));
        if (name == "mem")
            return L"CCalc memory";
        if (name == "list")
            return L"CCalc program";
        if (name == "about" || name == "version")
            return L"About CCalc";
        return name == "help" || name == "?" ? L"CCalc commands" : L"";
    }

    // What some parts of Windows need for as long as they are in use.
    class ComLibrary
    {
    public:
        ComLibrary() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)) {}
        ~ComLibrary()
        {
            if (SUCCEEDED(result_))
                CoUninitialize();
        }
        ComLibrary(const ComLibrary&) = delete;
        ComLibrary& operator=(const ComLibrary&) = delete;

    private:
        HRESULT result_;
    };

    // The colours of the console, by their ANSI codes, made to suit the dark background.
    unsigned colourOf(int code)
    {
        switch (code)
        {
        case 96: return 0x6FD6E8;
        case 95: return 0xE79BE7;
        case 93: return NameColour;
        case 92: return 0x8FD98F;
        case 91: return 0xFF8A80;
        default: return TextColour;
        }
    }

    unsigned brighter(unsigned colour)
    {
        unsigned result = 0;
        for (const int shift : { 16, 8, 0 })
            result |= std::min((colour >> shift & 0xFF) * 118 / 100, 0xFFu) << shift;
        return result;
    }

    // The console has no use for these, so they are only loaded for the window. Doing it
    // here first makes sure that they come from Windows, and not from files with the same
    // names next to the program.
    void loadLibraries()
    {
        bool found = true;
        for (const wchar_t* name : { L"user32.dll", L"dwmapi.dll", L"d2d1.dll", L"dwrite.dll", L"ole32.dll", L"shell32.dll" })
            found = found && LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!found || !GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"))
            throw std::runtime_error("this version of Windows cannot show the window");
    }

    class Window
    {
    public:
        Window(Session& session, InputLine& input, const std::string& message, bool startsWithGuide);
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        // Returns when the window is closed.
        void run();

    private:
        void open();

        // Something that can be clicked.
        struct Target
        {
            enum class Kind
            {
                None, Page, Button, Input, Option, ScrollBar, HelpText, HelpLink, HelpPrint, Graph, GraphButton,
                Guide, GuideButton, Chapter, Link, Key
            };

            Kind kind = Kind::None;
            int index = 0;

            bool operator==(const Target&) const = default;
        };

        // What takes the place of the keys. Help goes over all of them.
        enum class Panel { Keys, Graph, Guide };

        enum class Bar { Options, Help, Guide, Chapters };

        // Where everything is, in units of the design.
        struct Layout
        {
            float scale = 1.0f;
            float width = DesignWidth;
            float height = DesignHeight;
            int levels = 0;
            Area display;
            Area input;     // the row with the prompt
            float keysTop = 0.0f;
            float keyWidth = 0.0f;
        };

        static LRESULT CALLBACK procedure(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);
        LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
        void sizeToScreen();
        void redraw() const { InvalidateRect(handle_, nullptr, FALSE); }

        Layout layout() const;
        Area pageArea(int page) const;
        bool hasButton(int button) const;
        Area buttonArea(int button) const;
        Area keyArea(const Layout& layout, std::size_t key) const;
        Area optionsArea(const Layout& layout) const;
        Area lowerArea(const Layout& layout) const;
        int optionsShown() const;
        int helpLines(const Layout& layout) const;
        Area helpPrintArea(const Layout& layout) const;
        std::optional<Area> helpLinkArea(const Layout& layout, int line) const;
        ScrollBar scrollBar(const Layout& layout, Bar bar) const;
        Target targetAt(const Layout& layout, float x, float y) const;
        const std::vector<Calculator::Entry>& shownStack() const;

        void paint();
        void drawTop(const Layout& layout);
        void drawStack(const Layout& layout);
        std::vector<std::wstring> matrixRows(const Layout& layout) const;
        Style matrixStyle(const Layout& layout, const std::vector<std::wstring>& rows) const;
        void drawProgram(const Layout& layout);
        void drawInput(const Layout& layout);
        void drawFinancialValues(const Layout& layout);
        void drawKeys(const Layout& layout);
        void drawKey(const Area& area, const Keypad::Key& key, Target target);
        void drawBracket(const Layout& layout);
        void drawOptions(const Layout& layout);
        void drawScrollBar(const Layout& layout, Bar bar);
        void drawHelp(const Layout& layout);
        void drawGuide(const Layout& layout);
        void drawTip(const Layout& layout);

        void mouseMoved(float x, float y);
        void mousePressed(float x, float y);
        void mouseReleased();
        void mouseWheel(float notches);
        void pointAgain();
        void dragScrollBar(float y);
        void activate(Target target);
        bool keyPressed(unsigned code);
        void edit(const InputLine::Key& key);
        void afterEditing();
        void runLine(const std::string& line);
        void startRunning();
        void stopRunning();
        bool look();
        bool stopWanted();
        bool pause();
        void press(const Keypad::Key& key);
        void undo();
        void copy();
        void paste();
        void scrollHelp(int lines);
        void closeHelp();
        void print();
        void showGraph(bool isNew);
        void graphMoved();
        void updateGraph();
        void showGuide();
        void openAddress(const std::wstring& address);
        void showKeys();
        void restartCaret();

        Session& session_;
        InputLine& input_;
        Keypad keypad_;
        HWND handle_ = nullptr;
        std::optional<Canvas> canvas_;
        std::exception_ptr failure_;  // what closed the window, if the user did not

        std::string message_;
        bool isError_ = false;
        std::vector<std::wstring> help_;  // the answer to help, about, mem or list, over the keys; empty if closed
        std::wstring helpTitle_;          // of its pages when it is printed
        int helpTop_ = 0;                 // the first line of it that shows
        int firstOption_ = 0;             // the first completion that shows

        // Unlike help, the graph and the guide stay there while the user types.
        Panel panel_ = Panel::Keys;
        GuideView guideView_;
        bool startsWithGuide_;

        // When the graph moves, the curves move along, and the timer has them worked out again.
        GraphView graphView_;
        bool graphTimerSet_ = false;
        bool updatingGraph_ = false;
        Canvas::Position dragFrom_;
        bool dragging_ = false;

        // While a program runs, the window shows the stack as it was before that, or at
        // the last pause.
        Calculator::Listener listenerBefore_;
        bool running_ = false;
        bool stopAsked_ = false;  // with a key or a click
        bool closeWanted_ = false;
        std::vector<Calculator::Entry> stackToShow_;
        Clock::time_point started_;
        Clock::time_point lastLook_;

        Target hovered_;
        Target pressed_;
        Canvas::Position mouse_{ -1.0f, -1.0f };  // in pixels
        float grabbedAt_ = 0.0f;   // how far down the thumb of a scroll bar
        float linesToTurn_ = 0.0f;  // of the wheel, if it has turned by less than a line
        bool showTip_ = false;
        bool caretVisible_ = true;
        float inputLeft_ = 0.0f;    // where the typed text starts
        float inputScroll_ = 0.0f;  // how much of it is off to the left
        float digitWidth_ = 1.0f;   // of a typed character
    };

    Window::Window(Session& session, InputLine& input, const std::string& message, bool startsWithGuide)
        : session_(session), input_(input), keypad_(session.calculator()), message_(message), isError_(!message.empty()),
          startsWithGuide_(startsWithGuide)
    {
        input_.clear();
        listenerBefore_ = session_.calculator().listen({ [this] { return stopWanted(); }, [this] { return pause(); } });
    }

    Window::~Window()
    {
        session_.calculator().listen(listenerBefore_);
        if (handle_)
            DestroyWindow(handle_);
        UnregisterClassW(ClassName, GetModuleHandleW(nullptr));
    }

    void Window::open()
    {
        const HINSTANCE program = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass{ sizeof(windowClass) };
        windowClass.lpfnWndProc = procedure;
        windowClass.hInstance = program;
        windowClass.hIcon = LoadIconW(program, MAKEINTRESOURCEW(1));
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = ClassName;
        RegisterClassExW(&windowClass);

        CreateWindowExW(0, ClassName, L"CCalc", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
            CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, program, this);
        if (!handle_)
            throw std::runtime_error("Windows could not open the window");
        canvas_.emplace(handle_);

        // Older versions of Windows 10 know neither of these, and leave the title bar light.
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(handle_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        const COLORREF titleColour = RGB(0x2B, 0x2D, 0x32);
        DwmSetWindowAttribute(handle_, DWMWA_CAPTION_COLOR, &titleColour, sizeof(titleColour));
        sizeToScreen();
        if (startsWithGuide_)
        {
            const std::string warning = message_;
            showGuide();
            if (!warning.empty())
                message_ = warning;
        }
        ShowWindow(handle_, SW_SHOWNORMAL);
        SetForegroundWindow(handle_);
    }

    void Window::run()
    {
        open();
        MSG message{};
        while (handle_ && GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (failure_)
            std::rethrow_exception(failure_);
    }

    // Puts the window in the middle of its screen, smaller than usual if it would not fit.
    void Window::sizeToScreen()
    {
        MONITORINFO monitor{ sizeof(monitor) };
        GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& screen = monitor.rcWork;
        const UINT dpi = GetDpiForWindow(handle_);
        RECT frame{};
        AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        const int frameWidth = frame.right - frame.left;
        const int frameHeight = frame.bottom - frame.top;

        const float scale = std::min({ dpi / 96.0f, (screen.right - screen.left - frameWidth) / DesignWidth,
            (screen.bottom - screen.top - frameHeight) / DesignHeight });
        const int width = static_cast<int>(std::lround(DesignWidth * scale)) + frameWidth;
        const int height = static_cast<int>(std::lround(DesignHeight * scale)) + frameHeight;
        SetWindowPos(handle_, nullptr, (screen.left + screen.right - width) / 2, (screen.top + screen.bottom - height) / 2,
            width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    LRESULT CALLBACK Window::procedure(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto* const created = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->handle_ = handle;
            SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* const window = reinterpret_cast<Window*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (!window)
            return DefWindowProcW(handle, message, wParam, lParam);
        try
        {
            return window->handleMessage(message, wParam, lParam);
        }
        catch (...)
        {
            // Exceptions must not pass through Windows. run() throws it again.
            window->failure_ = std::current_exception();
            if (window->handle_)
                DestroyWindow(window->handle_);
            return 0;
        }
    }

    LRESULT Window::handleMessage(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_PAINT:
        {
            PAINTSTRUCT area{};
            BeginPaint(handle_, &area);
            paint();
            EndPaint(handle_, &area);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (canvas_)
                canvas_->resize();
            redraw();
            return 0;
        case WM_GETMINMAXINFO:
        {
            const float scale = SmallestScale * GetDpiForWindow(handle_) / 96.0f;
            RECT smallest{ 0, 0, std::lround(DesignWidth * scale), std::lround(DesignHeight * scale) };
            AdjustWindowRectExForDpi(&smallest, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(handle_));
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = { smallest.right - smallest.left, smallest.bottom - smallest.top };
            return 0;
        }
        case WM_DPICHANGED:
        {
            const RECT& wanted = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(handle_, nullptr, wanted.left, wanted.top, wanted.right - wanted.left, wanted.bottom - wanted.top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SETFOCUS:
            restartCaret();
            return 0;
        case WM_KILLFOCUS:
            KillTimer(handle_, CaretTimer);
            caretVisible_ = false;
            redraw();
            return 0;
        case WM_TIMER:
            if (wParam == GraphTimer)
            {
                if (!running_)
                    updateGraph();
                return 0;
            }
            if (wParam == CaretTimer)
                caretVisible_ = !caretVisible_;
            if (wParam == TipTimer)
            {
                KillTimer(handle_, TipTimer);
                showTip_ = true;
            }
            redraw();
            return 0;
        case WM_MOUSEMOVE:
            mouseMoved(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            return 0;
        case WM_MOUSELEAVE:
            // Dragging these goes on outside.
            if (pressed_.kind != Target::Kind::Graph && pressed_.kind != Target::Kind::ScrollBar)
                mouseMoved(-1.0f, -1.0f);
            return 0;
        case WM_LBUTTONDOWN:
            if (running_)
                stopAsked_ = true;
            else
                mousePressed(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            return 0;
        case WM_LBUTTONUP:
            mouseMoved(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            mouseReleased();
            return 0;
        case WM_CAPTURECHANGED:
            pressed_ = {};
            dragging_ = false;
            redraw();
            return 0;
        case WM_MOUSEWHEEL:
            mouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA);
            return 0;
        case WM_SETCURSOR:
        {
            const LPCWSTR cursor = hovered_.kind == Target::Kind::Input ? IDC_IBEAM : hovered_.kind == Target::Kind::Graph ? IDC_CROSS
                : hovered_.kind == Target::Kind::Link || hovered_.kind == Target::Kind::HelpLink ? IDC_HAND : nullptr;
            if (LOWORD(lParam) == HTCLIENT && cursor)
            {
                SetCursor(LoadCursorW(nullptr, cursor));
                return TRUE;
            }
            break;
        }
        case WM_SYSKEYDOWN:
            // F10 is a key like any other here. It would open the menu, which this window does not have.
            if (wParam != VK_F10)
                break;
            [[fallthrough]];
        case WM_KEYDOWN:
            if (running_)
            {
                stopAsked_ = stopAsked_ || (wParam != VK_SHIFT && wParam != VK_CONTROL);
                return 0;
            }
            if (keyPressed(static_cast<unsigned>(wParam)))
                return 0;
            break;
        case WM_SYSCOMMAND:
            // So would pressing Alt alone. Alt+Space still works.
            if ((wParam & 0xFFF0) == SC_KEYMENU && lParam == 0)
                return 0;
            break;
        case WM_CLOSE:
            if (running_)
            {
                closeWanted_ = true;  // as soon as the program has stopped
                return 0;
            }
            break;
        case WM_CHAR:
            // Enter, Tab and the like have been handled as keys.
            if (wParam >= L' ' && wParam != 127 && !running_)
            {
                closeHelp();
                edit({ .character = static_cast<wchar_t>(wParam) });
            }
            return 0;
        case WM_NCDESTROY:
            // This is the last message. run() may need another one to notice.
            handle_ = nullptr;
            PostThreadMessageW(GetCurrentThreadId(), WM_NULL, 0, 0);
            return 0;
        }
        return DefWindowProcW(handle_, message, wParam, lParam);
    }

    Window::Layout Window::layout() const
    {
        RECT client{};
        GetClientRect(handle_, &client);
        Layout layout;
        layout.scale = std::max(std::min(client.right / DesignWidth, client.bottom / DesignHeight), 0.01f);
        layout.width = client.right / layout.scale;
        layout.height = client.bottom / layout.scale;

        const bool financial = keypad_.page() == Keypad::Page::Financial;
        // In a tall window there are more levels, unless the guide can use the room.
        const float extra = panel_ == Panel::Guide ? 0.0f : std::max(layout.height - DesignHeight, 0.0f);
        const int extraLevels = static_cast<int>(extra / LevelHeight);
        layout.levels = (financial ? 3 : 5) + extraLevels;
        layout.display = { Margin, 52.0f, layout.width - 2.0f * Margin, 0.0f };
        layout.display.height = 10.0f + extra - extraLevels * LevelHeight + (layout.levels - 1) * LevelHeight
            + FirstLevelHeight + 9.0f + InputHeight;
        layout.input = { layout.display.x + 18.0f, layout.display.bottom() - InputHeight, layout.display.width - 36.0f, InputHeight };

        const float keysHeight = 4.0f * (LabelHeight + KeyHeight) + 4.0f * Gap + BracketHeight;
        layout.keysTop = layout.height - Margin - keysHeight;
        layout.keyWidth = (layout.width - 2.0f * Margin - (Keypad::Columns - 1) * Gap) / Keypad::Columns;
        return layout;
    }

    Area Window::pageArea(int page) const
    {
        return { Margin + page * 104.0f, 10.0f, 98.0f, 32.0f };
    }

    // Plot, for a new graph, needs programs with labels.
    bool Window::hasButton(int button) const
    {
        return keypad_.page() != Keypad::Page::Financial || std::string_view(Buttons[button].command) != "plot";
    }

    Area Window::buttonArea(int button) const
    {
        float left = pageArea(1).right() + Margin;
        for (int i = 0; i < button; ++i)
            left += hasButton(i) ? Buttons[i].width + 6.0f : 0.0f;
        return { left, 13.0f, Buttons[button].width, 26.0f };
    }

    // The key itself. Its gold label is above that.
    Area Window::keyArea(const Layout& layout, std::size_t key) const
    {
        const Keypad::Place place = Keypad::placeOf(key);
        const float rowHeight = LabelHeight + KeyHeight + Gap;
        const auto rowTop = [&](int row) { return layout.keysTop + row * rowHeight + (row >= 2 ? BracketHeight + Gap : 0.0f); };
        const float top = rowTop(place.row) + LabelHeight;
        const float bottom = rowTop(place.row + place.rows - 1) + LabelHeight + KeyHeight;
        return { Margin + place.column * (layout.keyWidth + Gap), top, layout.keyWidth, bottom - top };
    }

    int Window::optionsShown() const
    {
        return std::min(static_cast<int>(input_.completion().options.size()), MaxOptionsShown);
    }

    Area Window::optionsArea(const Layout& layout) const
    {
        return { layout.display.x + 40.0f, layout.display.bottom(), 420.0f, optionsShown() * OptionHeight + 8.0f };
    }

    // Where the keys are, or something else instead.
    Area Window::lowerArea(const Layout& layout) const
    {
        const float top = layout.display.bottom() + Gap;
        return { Margin, top, layout.width - 2.0f * Margin, layout.height - Margin - top };
    }

    // How many lines of help there is room for.
    int Window::helpLines(const Layout& layout) const
    {
        return std::max(static_cast<int>((lowerArea(layout).height - 2.0f * HelpPadding) / HelpLineHeight), 1);
    }

    Area Window::helpPrintArea(const Layout& layout) const
    {
        constexpr float Width = 52.0f;
        const Area area = lowerArea(layout);
        return { area.right() - ScrollBar::Width - Gap - Width, area.y + 10.0f, Width, 24.0f };
    }

    // The web address on a line of the help, if there is one.
    std::optional<Area> Window::helpLinkArea(const Layout& layout, int line) const
    {
        const std::size_t begin = help_[line].find(L"https://");
        if (begin == std::wstring::npos)
            return std::nullopt;
        const Area inner = lowerArea(layout).inset(18.0f, HelpPadding);
        const float character = canvas_->widthOf(L"0", HelpStyle);
        return Area{ inner.x + begin * character, inner.y + (line - helpTop_) * HelpLineHeight,
            (help_[line].size() - begin) * character, HelpLineHeight };
    }

    ScrollBar Window::scrollBar(const Layout& layout, Bar bar) const
    {
        const auto inLines = [](const Area& area, std::size_t total, int shown, int top)
        {
            return ScrollBar::at(area, static_cast<float>(total), static_cast<float>(shown), static_cast<float>(top));
        };
        switch (bar)
        {
        case Bar::Options: return inLines(optionsArea(layout), input_.completion().options.size(), optionsShown(), firstOption_);
        case Bar::Help:    return inLines(lowerArea(layout), help_.size(), helpLines(layout), helpTop_);
        case Bar::Guide:   return guideView_.bar(GuideView::Bar::Text);
        default:           return guideView_.bar(GuideView::Bar::Chapters);
        }
    }

    Window::Target Window::targetAt(const Layout& layout, float x, float y) const
    {
        using Kind = Target::Kind;
        const auto isOn = [&](Bar bar)
        {
            const ScrollBar place = scrollBar(layout, bar);
            return place.isNeeded() && place.track.contains(x, y);
        };
        const auto on = [](Bar bar) { return Target{ Kind::ScrollBar, static_cast<int>(bar) }; };

        for (const int page : { 0, 1 })
        {
            if (pageArea(page).contains(x, y))
                return { Kind::Page, page };
        }
        for (int button = 0; button < static_cast<int>(std::size(Buttons)); ++button)
        {
            if (hasButton(button) && buttonArea(button).contains(x, y))
                return { Kind::Button, button };
        }
        if (layout.input.contains(x, y))
            return { Kind::Input };
        if (const Area area = optionsArea(layout); optionsShown() > 0 && area.contains(x, y))
        {
            if (isOn(Bar::Options))
                return on(Bar::Options);
            const int row = std::clamp(static_cast<int>((y - area.y - 4.0f) / OptionHeight), 0, optionsShown() - 1);
            return { Kind::Option, firstOption_ + row };
        }
        const Area area = lowerArea(layout);
        if (!help_.empty())
        {
            if (isOn(Bar::Help))
                return on(Bar::Help);
            if (helpPrintArea(layout).contains(x, y))
                return { Kind::HelpPrint };
            for (int line = helpTop_; line < std::min(helpTop_ + helpLines(layout), static_cast<int>(help_.size())); ++line)
            {
                if (const std::optional<Area> link = helpLinkArea(layout, line); link && link->contains(x, y))
                    return { Kind::HelpLink, line };
            }
            return { area.contains(x, y) ? Kind::HelpText : Kind::None };
        }
        if (panel_ == Panel::Guide)
        {
            for (const Bar bar : { Bar::Guide, Bar::Chapters })
            {
                if (isOn(bar))
                    return on(bar);
            }
            for (int button = 0; button < GuideView::ButtonCount; ++button)
            {
                const bool isThere = static_cast<GuideView::Button>(button) != GuideView::Button::Back || guideView_.canGoBack();
                if (isThere && GuideView::buttonArea(area, static_cast<GuideView::Button>(button)).contains(x, y))
                    return { Kind::GuideButton, button };
            }
            if (const std::optional<int> chapter = guideView_.chapterAt(x, y))
                return { Kind::Chapter, *chapter };
            if (const std::optional<int> link = guideView_.linkAt(x, y))
                return { Kind::Link, *link };
            return { area.contains(x, y) ? Kind::Guide : Kind::None };
        }
        if (panel_ == Panel::Graph)
        {
            for (int button = 0; button < GraphView::ButtonCount; ++button)
            {
                if (GraphView::buttonArea(area, static_cast<GraphView::Button>(button)).contains(x, y))
                    return { Kind::GraphButton, button };
            }
            return { area.contains(x, y) ? Kind::Graph : Kind::None };
        }
        for (std::size_t key = 0; key < Keypad::keys(keypad_.page()).size(); ++key)
        {
            if (keyArea(layout, key).contains(x, y))
                return { Kind::Key, static_cast<int>(key) };
        }
        return {};
    }

    void Window::paint()
    {
        RECT client{};
        GetClientRect(handle_, &client);
        if (!canvas_ || client.right == 0 || client.bottom == 0)
            return;

        const Layout area = layout();
        canvas_->begin(area.scale, Background);
        drawTop(area);
        canvas_->fill(area.display, DisplayBackground, 8.0f);
        if (session_.calculator().programMode())
            drawProgram(area);
        else
            drawStack(area);
        drawInput(area);
        if (!help_.empty())
        {
            drawHelp(area);
        }
        else if (panel_ == Panel::Guide)
        {
            drawGuide(area);
        }
        else if (panel_ == Panel::Graph)
        {
            const bool isOverButton = hovered_.kind == Target::Kind::GraphButton;
            const auto button = isOverButton ? std::optional(static_cast<GraphView::Button>(hovered_.index)) : std::nullopt;
            graphView_.draw(*canvas_, lowerArea(area), session_.calculator(), button);
        }
        else
        {
            if (keypad_.page() == Keypad::Page::Financial)
                drawFinancialValues(area);
            drawBracket(area);
            drawKeys(area);
        }
        drawOptions(area);
        drawTip(area);
        if (!canvas_->end())
            redraw();
    }

    void Window::drawTop(const Layout& layout)
    {
        const bool financial = keypad_.page() == Keypad::Page::Financial;
        for (const int page : { 0, 1 })
        {
            const Target target{ Target::Kind::Page, page };
            const unsigned colour = (page == 1) == financial ? SelectedPage : OtherPage;
            canvas_->fill(pageArea(page), hovered_ == target ? brighter(colour) : colour, 6.0f);
            canvas_->text(page == 1 ? L"Financial" : L"Scientific", pageArea(page), { .size = 14.0f, .align = Align::Centre });
        }

        for (int button = 0; button < static_cast<int>(std::size(Buttons)); ++button)
        {
            if (!hasButton(button))
                continue;
            const bool isHovered = hovered_ == Target{ Target::Kind::Button, button };
            canvas_->fill(buttonArea(button), isHovered ? brighter(OtherPage) : OtherPage, 5.0f);
            canvas_->text(Buttons[button].label, buttonArea(button), { .size = 12.5f, .colour = QuietColour, .align = Align::Centre });
        }

        const Calculator& calculator = session_.calculator();
        std::wstring settings = (keypad_.user() ? L"USER   " : L"") + widen(calculator.displaySetting());
        if (financial)
            settings += calculator.dayFirst() ? L"   Dates as dd.mmyyyy" : L"   Dates as mm.ddyyyy";
        const float left = buttonArea(static_cast<int>(std::size(Buttons)) - 1).right() + Margin;
        canvas_->text(settings, { left, 10.0f, layout.width - Margin - left, 32.0f }, { .colour = QuietColour, .align = Align::Right });
    }

    // The lines of the program around the one that is shown, each with its keys.
    void Window::drawProgram(const Layout& layout)
    {
        const Calculator& calculator = session_.calculator();
        const auto lines = calculator.programLines();
        const int position = static_cast<int>(calculator.programPosition());
        const float bottom = layout.input.y - 5.0f;
        const float rowHeight = (bottom - layout.display.y - 5.0f) / layout.levels;
        const Style codes{ .size = 17.0f, .colour = TextColour, .font = Font::Digits };
        const float digit = canvas_->widthOf(L"0", codes);
        const float codesLeft = layout.input.x + 5.0f * digit;
        const float nameLeft = codesLeft + 12.0f * digit;
        const float helpLeft = nameLeft + 10.0f * digit;
        for (int row = 0; row < layout.levels; ++row)
        {
            const int line = position - (layout.levels - 2) + row;
            if (line < 0 || line > static_cast<int>(lines.size()))
                continue;
            const Area area{ layout.input.x, bottom - (layout.levels - row) * rowHeight, layout.input.width, rowHeight };
            if (line == position)
                canvas_->fill({ area.x - 8.0f, area.y, area.width + 16.0f, area.height }, CurrentLine, 5.0f);
            Style style = codes;
            style.colour = line == position ? White : QuietColour;
            canvas_->text(widen(calculator.lineLabel(line)), area, style);
            if (line == 0)
            {
                const wchar_t* const text = lines.empty() ? L"Press keys to write a program. P/R leaves program mode."
                    : L"The start of the program";
                canvas_->text(text, { codesLeft + 12.0f, area.y, area.width - 5.0f * digit - 12.0f, area.height }, { .size = 14.0f, .colour = NoteColour });
                continue;
            }

            const Calculator::Step& step = lines[line - 1];
            const std::string name = Calculator::stepName(step);
            style.align = Align::Right;
            canvas_->text(widen(Keypad::keycodes(step, keypad_.page())), { codesLeft, area.y, 9.0f * digit, area.height }, style);
            style.align = Align::Left;
            style.colour = line == position ? NameColour : TextColour;
            canvas_->text(widen(name), { nameLeft, area.y, helpLeft - nameLeft, area.height }, style);
            if (step.command)
                canvas_->text(widen(Keypad::describe({ L"", name })), { helpLeft, area.y, area.right() - helpLeft, area.height }, { .size = 14.0f, .colour = NoteColour });
        }
    }

    const std::vector<Calculator::Entry>& Window::shownStack() const
    {
        return running_ ? stackToShow_ : session_.calculator().stack();
    }

    // The elements of the matrix in x, or nothing if they do not fit beside the stack.
    std::vector<std::wstring> Window::matrixRows(const Layout& layout) const
    {
        const Calculator& calculator = session_.calculator();
        const std::vector<Calculator::Entry>& stack = shownStack();
        const auto room = static_cast<std::size_t>((layout.input.y - layout.display.y - 25.0f) / MatrixRowHeight);
        if (stack.empty() || !stack.back().value.isMatrix() || calculator.matrixRows(stack.back().value.matrix()) > room)
            return {};

        std::vector<std::wstring> rows;
        std::wistringstream text(widen(calculator.matrixText(stack.back().value.matrix())));
        for (std::wstring row; std::getline(text, row);)
            rows.push_back(row);
        if (rows.size() > room || matrixStyle(layout, rows).size < SmallestMatrixText)
            rows.clear();
        return rows;
    }

    // Longer rows are smaller, to leave room for the notes.
    Style Window::matrixStyle(const Layout& layout, const std::vector<std::wstring>& rows) const
    {
        Style style{ .size = 14.0f, .colour = TextColour, .font = Font::Digits };
        const float room = layout.input.width / 3.0f;
        if (const float width = rows.empty() ? 0.0f : canvas_->widthOf(rows.front(), style); width > room)
            style.size *= room / width;
        return style;
    }

    void Window::drawStack(const Layout& layout)
    {
        const Calculator& calculator = session_.calculator();
        const std::vector<Calculator::Entry>& stack = shownStack();
        const float valueLeft = layout.input.x + 38.0f;
        const float valueWidth = (layout.input.right() - valueLeft - 16.0f) / 2.15f;
        const float noteLeft = valueLeft + valueWidth + 16.0f;
        float noteRight = layout.input.right();
        if (const std::vector<std::wstring> rows = matrixRows(layout); !rows.empty())
        {
            const Style style = matrixStyle(layout, rows);
            const float width = canvas_->widthOf(rows.front(), style) + 1.0f;
            Area area{ noteRight - width, layout.input.y - 9.0f - rows.size() * MatrixRowHeight, width, MatrixRowHeight };
            for (const std::wstring& row : rows)
            {
                canvas_->text(row, area, style);
                area.y += MatrixRowHeight;
            }
            noteRight -= width;
        }
        float top = layout.input.y - 9.0f - FirstLevelHeight - (layout.levels - 1) * LevelHeight;
        for (int level = layout.levels; level >= 1; --level)
        {
            const bool isFirst = level == 1;
            const float baseline = top + (isFirst ? 33.0f : 18.0f);
            top += isFirst ? FirstLevelHeight : LevelHeight;
            canvas_->textOnBaseline(widen(Calculator::levelName(level)), { layout.input.x, baseline, 30.0f }, { .colour = NoteColour });
            if (static_cast<std::size_t>(level) > stack.size())
                continue;

            const Calculator::Entry& entry = stack[stack.size() - level];
            const std::wstring value = widen(calculator.format(entry.value));
            Style style{ .size = isFirst ? 30.0f : 17.0f, .colour = TextColour, .align = Align::Right, .font = Font::Digits };
            if (const float width = canvas_->widthOf(value, style); width > valueWidth)
                style.size = std::max(style.size * valueWidth / width, 10.0f) * 0.99f;
            canvas_->textOnBaseline(value, { valueLeft, baseline, valueWidth }, style);
            canvas_->textOnBaseline(widen(entry.origin), { noteLeft, baseline, noteRight - noteLeft },
                { .size = 14.0f, .colour = NoteColour, .font = Font::Digits });
        }

        if (stack.size() > static_cast<std::size_t>(layout.levels))
        {
            const std::wstring more = std::format(L"{} more", stack.size() - layout.levels);
            canvas_->text(more, { layout.input.x, layout.display.y + 4.0f, layout.input.width, 16.0f },
                { .size = 12.0f, .colour = NoteColour, .align = Align::Right });
        }
    }

    void Window::drawInput(const Layout& layout)
    {
        const Area& row = layout.input;
        canvas_->fill({ row.x, row.y - 1.0f, row.width, 1.0f }, Separator);

        std::string prompt = session_.prompt();
        prompt.pop_back();
        const Style typed{ .size = 17.0f, .colour = QuietColour, .font = Font::Digits };
        digitWidth_ = canvas_->widthOf(L"0", typed);
        canvas_->text(widen(prompt), row, typed);
        inputLeft_ = row.x + prompt.size() * digitWidth_ + 10.0f;

        // The message on the right leaves at least some room for typing.
        const std::string& line = input_.text();
        std::string hint = message_.empty() ? keypad_.hint(input_) : message_;
        if (const Calculator& calculator = session_.calculator(); hint.empty() && line.empty() && !calculator.programMode())
        {
            const std::vector<Calculator::Entry>& stack = shownStack();
            if (!stack.empty() && stack.back().value.isMatrix() && calculator.matrixRows(stack.back().value.matrix()) > 0 && matrixRows(layout).empty())
                hint = "MEM shows the elements";
        }
        const Style messageStyle{ .colour = !message_.empty() && isError_ ? ErrorColour : MessageColour, .align = Align::Right };
        const float room = row.right() - inputLeft_;
        const float messageWidth = std::min(canvas_->widthOf(widen(hint), messageStyle) + 1.0f, line.empty() ? room - 14.0f : room * 0.6f);
        if (!hint.empty())
            canvas_->text(widen(hint), { row.right() - messageWidth, row.y, messageWidth, row.height }, messageStyle);

        const Area area{ inputLeft_, row.y, room - (hint.empty() ? 0.0f : messageWidth + 14.0f), row.height };
        const float caret = input_.cursor() * digitWidth_;
        const float longest = std::max(line.size() * digitWidth_ + 2.0f - area.width, 0.0f);
        inputScroll_ = std::clamp(inputScroll_, std::max(caret + 2.0f - area.width, 0.0f), std::max(caret, 0.0f));
        inputScroll_ = std::min(inputScroll_, longest);

        canvas_->clip(area);
        if (line.empty() && hint.empty())
            canvas_->text(L"Type here, or use the keys", area, { .size = 17.0f, .colour = HintColour, .font = Font::Digits });
        // Only what can be seen, as a line that was pasted can be very long.
        const std::size_t firstShown = static_cast<std::size_t>(inputScroll_ / digitWidth_);
        const std::size_t lastShown = firstShown + static_cast<std::size_t>(std::max(area.width, 0.0f) / digitWidth_) + 2;
        for (const InputLine::Span& span : input_.highlights())
        {
            const std::size_t begin = std::max(span.begin, firstShown);
            const std::size_t end = std::min(span.begin + span.length, lastShown);
            if (begin >= end)
                continue;
            const Area place{ inputLeft_ - inputScroll_ + begin * digitWidth_, row.y, (end - begin + 1) * digitWidth_, row.height };
            canvas_->text(widen(line.substr(begin, end - begin)), place, { .size = 17.0f, .colour = colourOf(span.colour), .font = Font::Digits });
        }
        if (caretVisible_)
            canvas_->fill({ inputLeft_ - inputScroll_ + caret, row.y + 10.0f, 1.5f, row.height - 20.0f }, White);
        canvas_->unclip();
    }

    // What n, i%, pv, pmt and fv hold, just above their keys.
    void Window::drawFinancialValues(const Layout& layout)
    {
        const Calculator& calculator = session_.calculator();
        const std::vector<Calculator::NamedValue> values = calculator.loanValues();
        const float top = layout.display.bottom() + Gap;
        Area area{ Margin, top, layout.keyWidth, 44.0f };
        for (const Calculator::NamedValue& value : values)
        {
            canvas_->fill(area, DisplayBackground, 6.0f);
            canvas_->text(widen(value.name), { area.x, top + 4.0f, area.width, 16.0f }, { .size = 12.0f, .colour = QuietColour, .align = Align::Centre });
            Style style{ .colour = TextColour, .align = Align::Centre, .font = Font::Digits };
            const std::wstring text = widen(value.text);
            if (const float width = canvas_->widthOf(text, style), room = area.width - 6.0f; width > room)
                style.size = std::max(style.size * room / width, 8.0f) * 0.99f;
            canvas_->text(text, { area.x + 3.0f, top + 20.0f, area.width - 6.0f, 20.0f }, style);
            area.x += area.width + Gap;
        }
        const wchar_t* const when = calculator.paysAtStart() ? L"Payments at the start of each period" : L"Payments at the end of each period";
        canvas_->text(when, { area.x + 10.0f, top, layout.width - Margin - area.x - 10.0f, 44.0f }, { .colour = QuietColour });
    }

    // The word CLEAR over the gold labels that clear something.
    void Window::drawBracket(const Layout& layout)
    {
        const int columns = keypad_.page() == Keypad::Page::Financial ? 5 : 4;
        const float left = Margin + layout.keyWidth + Gap;
        const float right = left + columns * (layout.keyWidth + Gap) - Gap;
        const float top = layout.keysTop + 2.0f * (LabelHeight + KeyHeight + Gap);
        const float middle = (left + right) / 2.0f;
        const float half = 28.0f;
        canvas_->text(L"CLEAR", { middle - half, top, 2.0f * half, BracketHeight }, { .size = 11.0f, .colour = GoldLabel, .align = Align::Centre });
        const float line = top + BracketHeight / 2.0f - 2.0f;
        canvas_->fill({ left, line, middle - half - left, 1.0f }, GoldLabel);
        canvas_->fill({ left, line, 1.0f, 5.0f }, GoldLabel);
        canvas_->fill({ middle + half, line, right - middle - half, 1.0f }, GoldLabel);
        canvas_->fill({ right - 1.0f, line, 1.0f, 5.0f }, GoldLabel);
    }

    void Window::drawKeys(const Layout& layout)
    {
        const auto keys = Keypad::keys(keypad_.page());
        for (std::size_t i = 0; i < keys.size(); ++i)
            drawKey(keyArea(layout, i), keys[i], { Target::Kind::Key, static_cast<int>(i) });
    }

    void Window::drawKey(const Area& area, const Keypad::Key& key, Target target)
    {
        using Action = Keypad::Action;
        const Action action = key.white.action;
        const bool isShift = action == Action::Gold || action == Action::Blue;
        const Shift shift = keypad_.shift();

        // After f or g, the labels that apply stand out.
        const auto label = [&](unsigned colour, Shift own)
        {
            const float opacity = shift != Shift::None && shift != own ? 0.35f : 1.0f;
            return Style{ .size = 12.5f, .colour = colour, .align = Align::Centre, .opacity = opacity, .bold = shift == own };
        };
        canvas_->text(key.gold.label, { area.x - Gap / 2.0f, area.y - LabelHeight, area.width + Gap, LabelHeight - 1.0f }, label(GoldLabel, Shift::Gold));

        unsigned colour = action == Action::Digit || action == Action::Enter ? DigitColour
            : action == Action::Gold ? GoldKey : action == Action::Blue ? BlueKey : KeyColour;
        const bool isDown = pressed_ == target && hovered_ == target;
        if (hovered_ == target && !isDown)
            colour = brighter(colour);
        Area face = area;
        if (isDown)
            face.y += 1.0f;
        canvas_->fill(face, colour, 6.0f);
        if ((action == Action::Gold && shift == Shift::Gold) || (action == Action::Blue && shift == Shift::Blue))
            canvas_->outline(face, White, 6.0f, 2.0f);

        Style white{ .size = 17.0f, .colour = isShift ? DarkInk : White, .align = Align::Centre };
        white.opacity = shift != Shift::None && !isShift ? 0.4f : 1.0f;
        const Area middle{ face.x, face.y + 4.0f, face.width, face.height - 25.0f };
        if (action == Action::Enter)
        {
            // ENTER is written downwards, as on the HP calculators.
            constexpr float LetterHeight = 20.0f;
            const std::wstring_view letters = key.white.label;
            float top = middle.y + (middle.height - letters.size() * LetterHeight) / 2.0f;
            for (std::size_t i = 0; i < letters.size(); ++i, top += LetterHeight)
                canvas_->text(letters.substr(i, 1), { middle.x, top, middle.width, LetterHeight }, white);
        }
        else
        {
            canvas_->text(key.white.label, middle, white);
        }
        canvas_->text(key.blue.label, { face.x, face.bottom() - 21.0f, face.width, 16.0f }, label(BlueLabel, Shift::Blue));
    }

    // The completions, below the line.
    void Window::drawOptions(const Layout& layout)
    {
        const int shown = optionsShown();
        if (shown == 0)
            return;
        const Area area = optionsArea(layout);
        canvas_->fill(area, PopupBackground, 6.0f);
        canvas_->outline(area, PopupBorder, 6.0f, 1.0f);

        const auto& options = input_.completion().options;
        const int count = static_cast<int>(options.size());
        for (int i = firstOption_; i < std::min(firstOption_ + shown, count); ++i)
        {
            const Area row{ area.x + 4.0f, area.y + 4.0f + (i - firstOption_) * OptionHeight, area.width - 8.0f, OptionHeight };
            if (i == input_.selected())
                canvas_->fill(row, SelectedOption, 4.0f);
            else if (hovered_ == Target{ Target::Kind::Option, i })
                canvas_->fill(row, brighter(brighter(PopupBackground)), 4.0f);
            canvas_->text(widen(options[i].text), { row.x + 10.0f, row.y, 90.0f, row.height }, { .size = 14.0f, .colour = NameColour, .font = Font::Digits });
            canvas_->text(widen(options[i].help), { row.x + 108.0f, row.y, row.width - 122.0f, row.height }, { .size = 14.0f, .colour = MessageColour, .font = Font::Digits });
        }
        drawScrollBar(layout, Bar::Options);
    }

    void Window::drawScrollBar(const Layout& layout, Bar bar)
    {
        scrollBar(layout, bar).draw(*canvas_, hovered_ == Target{ Target::Kind::ScrollBar, static_cast<int>(bar) });
    }

    void Window::drawHelp(const Layout& layout)
    {
        const Area area = lowerArea(layout);
        canvas_->fill(area, DisplayBackground, 8.0f);
        const Area inner = area.inset(18.0f, HelpPadding);
        const int count = static_cast<int>(help_.size());
        const int shown = helpLines(layout);
        helpTop_ = std::clamp(helpTop_, 0, std::max(count - shown, 0));
        for (int i = helpTop_; i < std::min(helpTop_ + shown, count); ++i)
        {
            const std::optional<Area> link = helpLinkArea(layout, i);
            Style style = HelpStyle;
            if (link)
                style.colour = hovered_ == Target{ Target::Kind::HelpLink, i } ? brighter(BlueLabel) : BlueLabel;
            canvas_->text(help_[i], { inner.x, inner.y + (i - helpTop_) * HelpLineHeight, inner.width, HelpLineHeight }, style);
            if (link)
                canvas_->fill({ link->x, link->bottom() - 2.0f, link->width, 1.0f }, style.colour);
        }
        const bool isHovered = hovered_.kind == Target::Kind::HelpPrint;
        canvas_->fill(helpPrintArea(layout), isHovered ? brighter(OtherPage) : OtherPage, 5.0f);
        canvas_->text(L"Print", helpPrintArea(layout), { .size = 12.5f, .colour = QuietColour, .align = Align::Centre });
        drawScrollBar(layout, Bar::Help);
    }

    void Window::drawGuide(const Layout& layout)
    {
        GuideView::Hovered hovered;
        switch (hovered_.kind)
        {
        case Target::Kind::GuideButton: hovered.button = static_cast<GuideView::Button>(hovered_.index); break;
        case Target::Kind::Chapter:     hovered.chapter = hovered_.index; break;
        case Target::Kind::ScrollBar:
            if (hovered_.index == static_cast<int>(Bar::Guide))
                hovered.bar = GuideView::Bar::Text;
            else if (hovered_.index == static_cast<int>(Bar::Chapters))
                hovered.bar = GuideView::Bar::Chapters;
            break;
        default:
            break;
        }
        guideView_.draw(*canvas_, lowerArea(layout), hovered);
    }

    // What the key under the mouse does, after a moment.
    void Window::drawTip(const Layout& layout)
    {
        if (!showTip_ || hovered_.kind != Target::Kind::Key || panel_ != Panel::Keys || !help_.empty() || optionsShown() > 0)
            return;

        struct Line
        {
            std::wstring name;
            std::wstring help;
            unsigned colour;
        };
        const Keypad::Key& key = Keypad::keys(keypad_.page())[hovered_.index];
        std::vector<Line> lines;
        const auto add = [&](const Keypad::Face& face, unsigned colour)
        {
            if (face.action != Keypad::Action::None && face.action != Keypad::Action::Digit)
                lines.push_back({ face.command.empty() ? face.label : widen(face.command), widen(Keypad::describe(face)), colour });
        };
        add(key.white, White);
        add(key.gold, GoldLabel);
        add(key.blue, BlueLabel);
        if (lines.empty())
            return;

        const Style style{ .colour = MessageColour };
        float nameWidth = 0.0f;
        float helpWidth = 0.0f;
        for (const Line& line : lines)
        {
            nameWidth = std::max(nameWidth, canvas_->widthOf(line.name, style) + 1.0f);
            helpWidth = std::max(helpWidth, canvas_->widthOf(line.help, style) + 1.0f);
        }
        constexpr float LineHeight = 20.0f;
        const Area keyPlace = keyArea(layout, hovered_.index);
        Area tip{ keyPlace.x, keyPlace.bottom() + 6.0f, nameWidth + helpWidth + 32.0f, lines.size() * LineHeight + 10.0f };
        if (tip.bottom() > layout.height - 4.0f)
            tip.y = keyPlace.y - LabelHeight - 4.0f - tip.height;
        tip.x = std::max(std::min(tip.x, layout.width - 4.0f - tip.width), 4.0f);
        canvas_->fill(tip, PopupBackground, 6.0f);
        canvas_->outline(tip, PopupBorder, 6.0f, 1.0f);
        float top = tip.y + 5.0f;
        for (const Line& line : lines)
        {
            canvas_->text(line.name, { tip.x + 10.0f, top, nameWidth, LineHeight }, { .colour = line.colour });
            canvas_->text(line.help, { tip.x + 22.0f + nameWidth, top, helpWidth, LineHeight }, style);
            top += LineHeight;
        }
    }

    void Window::mouseMoved(float x, float y)
    {
        const Layout area = layout();
        const Canvas::Position place{ x / area.scale, y / area.scale };
        mouse_ = { x, y };
        if (pressed_.kind == Target::Kind::ScrollBar)
        {
            dragScrollBar(place.y);
            return;
        }
        if (pressed_.kind == Target::Kind::Graph)
        {
            constexpr float SmallestDrag = 4.0f;  // anything less is a click
            const float byX = place.x - dragFrom_.x;
            const float byY = place.y - dragFrom_.y;
            if (!dragging_ && std::hypot(byX, byY) < SmallestDrag)
                return;
            dragging_ = true;
            dragFrom_ = place;
            graphView_.drag(byX, byY);
            graphMoved();
            return;
        }

        const Target target = targetAt(area, place.x, place.y);
        if (target.kind == Target::Kind::Graph)
            graphView_.pointAt(place.x, place.y);
        else if (hovered_.kind == Target::Kind::Graph)
            graphView_.stopPointing();
        if (target == hovered_ && target.kind != Target::Kind::Graph)
            return;
        hovered_ = target;
        showTip_ = false;
        KillTimer(handle_, TipTimer);
        if (target.kind == Target::Kind::Key)
            SetTimer(handle_, TipTimer, TipDelay, nullptr);

        TRACKMOUSEEVENT leaving{ sizeof(leaving), TME_LEAVE, handle_ };
        TrackMouseEvent(&leaving);
        redraw();
    }

    void Window::mousePressed(float x, float y)
    {
        mouseMoved(x, y);
        KillTimer(handle_, TipTimer);
        showTip_ = false;
        SetCapture(handle_);
        pressed_ = hovered_;
        const float scale = layout().scale;
        dragFrom_ = { x / scale, y / scale };
        dragging_ = false;
        if (pressed_.kind == Target::Kind::ScrollBar)
        {
            // Beside the thumb, a click brings the middle of it there.
            const Area thumb = scrollBar(layout(), static_cast<Bar>(pressed_.index)).thumb();
            const bool isOnThumb = thumb.contains(dragFrom_.x, dragFrom_.y);
            grabbedAt_ = isOnThumb ? dragFrom_.y - thumb.y : thumb.height / 2.0f;
            dragScrollBar(dragFrom_.y);
        }
        if (pressed_.kind == Target::Kind::Input)
        {
            const float column = (x / layout().scale - inputLeft_ + inputScroll_) / digitWidth_;
            input_.moveTo(std::min(static_cast<std::size_t>(std::max(column + 0.5f, 0.0f)), input_.text().size()));
            restartCaret();
        }
        redraw();
    }

    void Window::mouseReleased()
    {
        const Target target = pressed_;
        const bool wasDragged = dragging_;
        ReleaseCapture();
        pressed_ = {};
        if (target == hovered_ && !wasDragged && !running_)
            activate(target);
        // Something else may be under the mouse now.
        POINT mouse{};
        GetCursorPos(&mouse);
        ScreenToClient(handle_, &mouse);
        if (target.kind != Target::Kind::Key)
            mouseMoved(static_cast<float>(mouse.x), static_cast<float>(mouse.y));
        redraw();
    }

    void Window::mouseWheel(float notches)
    {
        constexpr float LinesPerNotch = 3.0f;
        constexpr float ZoomPerNotch = 0.8f;
        const auto wholeLines = [&]
        {
            // A touchpad turns it by much less than a notch at a time.
            linesToTurn_ += notches * LinesPerNotch;
            const int lines = static_cast<int>(linesToTurn_);
            linesToTurn_ -= lines;
            return lines;
        };
        if (const int hidden = static_cast<int>(input_.completion().options.size()) - optionsShown(); hidden > 0)
        {
            firstOption_ = std::clamp(firstOption_ - wholeLines(), 0, hidden);
        }
        else if (!help_.empty())
        {
            scrollHelp(-wholeLines());
        }
        else if (panel_ == Panel::Graph)
        {
            graphView_.zoom(std::pow(ZoomPerNotch, notches));
            graphMoved();
        }
        else if (panel_ == Panel::Guide)
        {
            const bool isOnChapters = hovered_.kind == Target::Kind::Chapter || hovered_ == Target{ Target::Kind::ScrollBar, static_cast<int>(Bar::Chapters) };
            guideView_.scrollBy(isOnChapters ? GuideView::Bar::Chapters : GuideView::Bar::Text, -notches * LinesPerNotch * GuideLayout::LineHeight);
        }
        pointAgain();
        redraw();
    }

    // After scrolling there is something else under the mouse.
    void Window::pointAgain()
    {
        if (pressed_.kind == Target::Kind::None && hovered_.kind != Target::Kind::Graph)
            mouseMoved(mouse_.x, mouse_.y);
    }

    void Window::dragScrollBar(float y)
    {
        const Bar bar = static_cast<Bar>(pressed_.index);
        const float top = scrollBar(layout(), bar).topFor(y - grabbedAt_);
        switch (bar)
        {
        case Bar::Options:  firstOption_ = static_cast<int>(std::lround(top)); break;
        case Bar::Help:     helpTop_ = static_cast<int>(std::lround(top)); break;
        case Bar::Guide:    guideView_.scrollTo(GuideView::Bar::Text, top); break;
        case Bar::Chapters: guideView_.scrollTo(GuideView::Bar::Chapters, top); break;
        }
        redraw();
    }

    void Window::activate(Target target)
    {
        switch (target.kind)
        {
        case Target::Kind::Page:
            closeHelp();
            showKeys();
            keypad_.cancelShift();
            runLine(target.index == 1 ? "financial" : "scientific");
            break;
        case Target::Kind::Button:
        {
            const std::string_view command = Buttons[target.index].command;
            const bool isOpen = !help_.empty();
            const bool closesItself = isOpen && helpTitle_ == helpTitleOf(command);
            keypad_.cancelShift();
            if (command != "std")
                closeHelp();
            if (command == "plot")
            {
                showKeys();  // the letter of the program is on them
                press({ { Buttons[target.index].label, command }, {}, {} });
            }
            else if (!isOpen && ((command == "graph" && panel_ == Panel::Graph) || (command == "guide" && panel_ == Panel::Guide)))
            {
                showKeys();
            }
            else if (!closesItself)
            {
                runLine(std::string(command));
            }
            break;
        }
        case Target::Kind::Graph:
            if (const std::optional<double> x = graphView_.pointed())
            {
                runLine(std::format("{}", *x));
                if (message_.empty() && panel_ == Panel::Graph)
                    message_ = std::format("{} is in X. With another point in Y, solve and area can use the two.", session_.calculator().format(*x));
            }
            break;
        case Target::Kind::GraphButton:
            switch (static_cast<GraphView::Button>(target.index))
            {
            case GraphView::Button::ZoomOut: graphView_.zoom(1.5); break;
            case GraphView::Button::ZoomIn:  graphView_.zoom(1.0 / 1.5); break;
            case GraphView::Button::Reset:   graphView_.reset(); break;
            case GraphView::Button::Close:   showKeys(); break;
            }
            graphMoved();
            break;
        case Target::Kind::GuideButton:
            switch (static_cast<GuideView::Button>(target.index))
            {
            case GuideView::Button::Keys:  showKeys(); break;
            case GuideView::Button::Print: print(); break;
            case GuideView::Button::Back:  guideView_.goBack(); break;
            }
            break;
        case Target::Kind::Chapter:
            guideView_.goToChapter(target.index);
            break;
        case Target::Kind::Link:
            if (const std::optional<std::wstring> address = guideView_.follow(target.index))
                openAddress(*address);
            break;
        case Target::Kind::HelpText:
            closeHelp();
            break;
        case Target::Kind::HelpLink:
            openAddress(help_[target.index].substr(help_[target.index].find(L"https://")));
            break;
        case Target::Kind::HelpPrint:
            print();
            break;
        case Target::Kind::Option:
            message_.clear();
            if (const std::optional<std::string> line = keypad_.choose(target.index, input_))
                runLine(*line);
            afterEditing();
            break;
        case Target::Kind::Key:
            press(Keypad::keys(keypad_.page())[target.index]);
            break;
        default:
            break;
        }
    }

    // Returns false if the key means nothing here. Characters arrive on their own.
    bool Window::keyPressed(unsigned code)
    {
        const bool alt = GetKeyState(VK_MENU) < 0;
        const bool ctrl = GetKeyState(VK_CONTROL) < 0;
        const bool shift = GetKeyState(VK_SHIFT) < 0;
        if (ctrl && !alt)  // with Alt they are AltGr, which types other characters
        {
            switch (code)
            {
            case 'C':
                copy();
                return true;
            case 'V':
                paste();
                return true;
            case 'Z':
                undo();
                return true;
            case 'P':
                if (help_.empty() && panel_ != Panel::Guide)
                    break;
                print();
                redraw();
                return true;
            case VK_TAB:
                activate({ Target::Kind::Page, keypad_.page() == Keypad::Page::Scientific ? 1 : 0 });
                redraw();
                return true;
            }
        }

        // With nothing typed, these are for the graph.
        if (panel_ == Panel::Graph && help_.empty() && input_.text().empty())
        {
            const int steps = ctrl ? 10 : 1;
            switch (code)
            {
            case VK_LEFT:   graphView_.step(-steps); redraw(); return true;
            case VK_RIGHT:  graphView_.step(steps); redraw(); return true;
            case VK_PRIOR:  graphView_.zoom(1.0 / 1.5); graphMoved(); return true;
            case VK_NEXT:   graphView_.zoom(1.5); graphMoved(); return true;
            case VK_HOME:   graphView_.reset(); graphMoved(); return true;
            case VK_ESCAPE: showKeys(); redraw(); return true;
            }
        }

        // And these for the guide.
        if (panel_ == Panel::Guide && help_.empty() && input_.text().empty())
        {
            const auto scroll = [&](float distance) { guideView_.scrollBy(GuideView::Bar::Text, distance); };
            const float all = guideView_.bar(GuideView::Bar::Text).total;
            bool isForGuide = true;
            switch (code)
            {
            case VK_UP:     scroll(-2.0f * GuideLayout::LineHeight); break;
            case VK_DOWN:   scroll(2.0f * GuideLayout::LineHeight); break;
            case VK_PRIOR:  scroll(-guideView_.pageHeight()); break;
            case VK_NEXT:   scroll(guideView_.pageHeight()); break;
            case VK_HOME:   scroll(-all); break;
            case VK_END:    scroll(all); break;
            case VK_ESCAPE: showKeys(); break;
            default:        isForGuide = false; break;
            }
            if (isForGuide)
            {
                pointAgain();
                redraw();
                return true;
            }
        }

        if (!help_.empty())
        {
            const int page = helpLines(layout()) - 1;
            const int all = static_cast<int>(help_.size());
            switch (code)
            {
            case VK_UP:    scrollHelp(-1); return true;
            case VK_DOWN:  scrollHelp(1); return true;
            case VK_PRIOR: scrollHelp(-page); return true;
            case VK_NEXT:  scrollHelp(page); return true;
            case VK_HOME:  scrollHelp(-all); return true;
            case VK_END:   scrollHelp(all); return true;
            case VK_ESCAPE:
            case VK_RETURN:
                closeHelp();
                redraw();
                return true;
            }
        }

        // With nothing typed, these are SST, BST and the key that deletes a line.
        if (session_.calculator().programMode() && input_.text().empty() && (code == VK_UP || code == VK_DOWN || code == VK_BACK))
        {
            closeHelp();
            keypad_.cancelShift();
            runLine(code == VK_UP ? "bst" : code == VK_DOWN ? "sst" : "del");
            redraw();
            return true;
        }

        switch (code)
        {
        case VK_RETURN:
            keypad_.finishNumber(input_);
            break;
        case VK_ESCAPE:
            if (keypad_.cancelShift())
            {
                redraw();
                return true;  // and keep what has been typed
            }
            break;
        case VK_TAB: case VK_BACK: case VK_DELETE:
        case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END: case VK_UP: case VK_DOWN:
            break;
        default:
            if (code < VK_F1 || code > VK_F10)
                return false;
        }
        closeHelp();
        edit({ .code = code, .ctrl = ctrl, .shift = shift, .alt = alt });
        return true;
    }

    void Window::edit(const InputLine::Key& key)
    {
        const std::string before = input_.text();
        keypad_.cancelShift();
        if (input_.handleKey(key) == InputLine::Result::Accepted)
            runLine(session_.calculator().withEnter(input_.accept()));
        else if (input_.text() != before)
            message_.clear();
        afterEditing();
    }

    void Window::press(const Keypad::Key& key)
    {
        message_.clear();
        isError_ = false;
        if (const std::optional<std::string> line = keypad_.press(key, input_))
            runLine(*line);
        else
            message_ = keypad_.message();
        afterEditing();
    }

    // Shows the completions from the top, or from where the selected one is.
    void Window::afterEditing()
    {
        firstOption_ = std::max(input_.selected() - MaxOptionsShown + 1, 0);
        restartCaret();
        redraw();
    }

    void Window::restartCaret()
    {
        caretVisible_ = GetFocus() == handle_;
        if (const UINT time = GetCaretBlinkTime(); caretVisible_ && time != INFINITE)
            SetTimer(handle_, CaretTimer, time, nullptr);
        redraw();
    }

    // Handles what has arrived for the window while a program is running. Returns whether
    // the user wants to stop it, with any key or click, or by closing the window.
    bool Window::look()
    {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE))
        {
            const UINT kind = message.message;
            const bool isKey = kind == WM_KEYDOWN || (kind == WM_SYSKEYDOWN && message.wParam == VK_F10);
            if (updatingGraph_ && (isKey || kind == WM_LBUTTONDOWN || kind == WM_LBUTTONUP))
            {
                // This goes first. It stays in the queue, and then the graph is updated after all.
                graphMoved();
                return true;
            }
            if (!PeekMessageW(&message, nullptr, kind, kind, PM_REMOVE))
                break;
            DispatchMessageW(&message);
        }
        if (updatingGraph_ && (graphTimerSet_ || Clock::now() - started_ > LongestGraphUpdate))
            return true;
        return std::exchange(stopAsked_, false) || closeWanted_;
    }

    bool Window::stopWanted()
    {
        const Clock::time_point now = Clock::now();
        if (now - lastLook_ < 30ms)
            return false;
        lastLook_ = now;
        if (message_.empty() && now - started_ > 500ms)
        {
            message_ = updatingGraph_ ? "Drawing the curves." : "Running. Press any key to stop.";
            redraw();
        }
        return look();
    }

    bool Window::pause()
    {
        stackToShow_ = session_.calculator().stack();
        redraw();
        for (const Clock::time_point end = Clock::now() + 1s; Clock::now() < end;)
        {
            if (look())
                return true;
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        }
        return false;
    }

    void Window::startRunning()
    {
        message_.clear();
        isError_ = false;
        stackToShow_ = session_.calculator().stack();
        started_ = Clock::now();
        stopAsked_ = false;
        running_ = true;
    }

    void Window::stopRunning()
    {
        running_ = false;
        message_.clear();
        if (std::exchange(closeWanted_, false))
            PostMessageW(handle_, WM_CLOSE, 0, 0);
    }

    void Window::runLine(const std::string& line)
    {
        startRunning();
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        const Session::Outcome outcome = session_.run(line);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        stopRunning();

        const auto say = [&](const std::string& text) { message_ += (message_.empty() ? "" : "   ") + text; };
        switch (outcome.kind)
        {
        case Session::Outcome::Kind::Quit:
            PostMessageW(handle_, WM_CLOSE, 0, 0);
            return;
        case Session::Outcome::Kind::OpenWindow:
            if (outcome.showsGuide)
                showGuide();
            else
                say("The window is open already.");
            return;
        case Session::Outcome::Kind::Text:
        {
            if (outcome.showsGraph)
            {
                showGraph(false);
                return;
            }
            if (!outcome.error.empty())
            {
                isError_ = true;
                say(outcome.error);
                return;
            }
            const std::wstring text = widen(outcome.text);
            help_.clear();
            helpTitle_ = helpTitleOf(line);
            helpTop_ = 0;
            for (std::size_t begin = text.starts_with(L'\n'); begin < text.size();)
            {
                const std::size_t end = std::min(text.find(L'\n', begin), text.size());
                help_.push_back(text.substr(begin, end - begin));
                begin = end + 1;
            }
            say("Press Esc or click to go back to the keys.");
            return;
        }
        case Session::Outcome::Kind::Program:
            if (panel_ == Panel::Graph)
                showKeys();
            break;
        default:
            break;
        }

        if (outcome.showsGraph)
            showGraph(true);
        if (!outcome.error.empty())
        {
            isError_ = true;
            message_.clear();
            say(outcome.error);
        }
        for (const std::string& note : outcome.notes)
        {
            // The financial page shows these all the time.
            if (keypad_.page() != Keypad::Page::Financial || note != session_.calculator().loanReport())
                say(note);
        }
        if (const std::string warning = session_.saveMemory(); !warning.empty())
        {
            isError_ = true;
            say(warning);
        }
    }

    void Window::undo()
    {
        for (const Keypad::Key& key : Keypad::keys(keypad_.page()))
        {
            if (key.white.action != Keypad::Action::Undo)
                continue;
            closeHelp();
            keypad_.cancelShift();
            press(key);
        }
    }

    // Copies what is being typed, or else x as it is shown.
    void Window::copy()
    {
        const Calculator& calculator = session_.calculator();
        std::string text = input_.text();
        if (text.empty() && !calculator.stack().empty())
            text = calculator.format(calculator.stack().back().value);
        if (text.empty() || !OpenClipboard(handle_))
            return;

        EmptyClipboard();
        const std::wstring wide = widen(text);
        const std::size_t size = (wide.size() + 1) * sizeof(wchar_t);
        if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size))
        {
            CopyMemory(GlobalLock(memory), wide.c_str(), size);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory))
                GlobalFree(memory);
        }
        CloseClipboard();
        message_ = "Copied " + text;
        isError_ = false;
        redraw();
    }

    void Window::paste()
    {
        if (!OpenClipboard(handle_))
            return;
        std::wstring text;
        if (const HANDLE memory = GetClipboardData(CF_UNICODETEXT))
        {
            if (const auto* const characters = static_cast<const wchar_t*>(GlobalLock(memory)))
            {
                text.assign(characters, wcsnlen(characters, GlobalSize(memory) / sizeof(wchar_t)));
                GlobalUnlock(memory);
            }
        }
        CloseClipboard();
        closeHelp();
        message_.clear();
        keypad_.cancelShift();
        input_.paste(text);
        afterEditing();
    }

    void Window::scrollHelp(int lines)
    {
        const int last = std::max(static_cast<int>(help_.size()) - helpLines(layout()), 0);
        helpTop_ = std::clamp(helpTop_ + lines, 0, last);
        redraw();
    }

    void Window::closeHelp()
    {
        if (help_.empty())
            return;
        help_.clear();
        message_.clear();  // it says how to close the help
    }

    // Prints the help if it is open, and otherwise the guide.
    void Window::print()
    {
        const bool isHelp = !help_.empty();
        isError_ = false;
        message_ = isHelp ? "" : "In the print dialog, Selection is the chapter that you are reading.";
        redraw();
        try
        {
            const ComLibrary com;
            std::optional<Printer> printer = Printer::choose(handle_, !isHelp);
            message_ = "Nothing was printed.";
            if (!printer)
                return;
            SetCursor(LoadCursorW(nullptr, IDC_WAIT));
            const bool isChapter = printer->extent() == Printer::Extent::Selection;
            const GuidePages pages(isHelp ? Guide::ofLines(helpTitle_, help_) : guideView_.guide(), printer->page(),
                isChapter ? std::optional(guideView_.openChapter()) : std::nullopt);
            const std::size_t printed = pages.print(*printer);
            if (printed > 0)
                message_ = std::format("{} page{} went to {}.", printed, printed == 1 ? "" : "s", narrow(printer->name()));
            else if (printer->extent() == Printer::Extent::Pages)
                message_ += std::format(" There are {} pages.", pages.count());
        }
        catch (const std::runtime_error& error)
        {
            isError_ = true;
            message_ = error.what() + std::string(".");
        }
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }

    // After graph it is as the user left it, and otherwise as it was plotted.
    void Window::showGraph(bool isNew)
    {
        const Graph& graph = *session_.calculator().graph();
        if (isNew || !graphView_.isCurrent(graph))
            graphView_.show(graph);
        panel_ = Panel::Graph;
        closeHelp();
        message_ = "Click a point to put its x on the stack. Drag to move, turn the wheel to zoom.";
    }

    // It starts where the user left it.
    void Window::showGuide()
    {
        panel_ = Panel::Guide;
        graphView_.stopPointing();
        closeHelp();
        guideView_.arrange(*canvas_, lowerArea(layout()));
        message_ = "You can type here to try the examples. Esc goes back to the keys.";
    }

    // Opens a page of the web in the user's browser.
    void Window::openAddress(const std::wstring& address)
    {
        const ComLibrary com;
        const HINSTANCE result = ShellExecuteW(handle_, L"open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        isError_ = reinterpret_cast<INT_PTR>(result) <= 32;
        message_ = isError_ ? "Windows could not open that page." : "That page opens in your browser.";
    }

    void Window::showKeys()
    {
        if (panel_ == Panel::Keys)
            return;
        panel_ = Panel::Keys;
        graphView_.stopPointing();
        message_.clear();
    }

    void Window::graphMoved()
    {
        if (!std::exchange(graphTimerSet_, true))
            SetTimer(handle_, GraphTimer, GraphDelay, nullptr);
        redraw();
    }

    // Works out the curves for what the graph shows now.
    void Window::updateGraph()
    {
        KillTimer(handle_, GraphTimer);
        graphTimerSet_ = false;
        Calculator& calculator = session_.calculator();
        if (panel_ != Panel::Graph || graphView_.isCurrent(*calculator.graph()))
            return;

        const std::string message = message_;
        const bool isError = isError_;
        startRunning();
        lastLook_ = started_;  // it is usually too quick for anyone to want to stop it
        updatingGraph_ = true;
        std::string problem;
        try
        {
            calculator.moveGraph(graphView_.across(), graphView_.heights());
        }
        catch (const CalcError&)
        {
            if (!graphTimerSet_)
                problem = "The curves take too long here, so this shows only part of them. Reset goes back.";
        }
        updatingGraph_ = false;
        stopRunning();
        message_ = problem.empty() ? message : problem;
        isError_ = isError || !problem.empty();
        redraw();
    }
}

void showWindow(Session& session, InputLine& input, bool startsWithGuide, const std::string& message)
{
    loadLibraries();
    // Windows would otherwise enlarge the window itself on some screens, which blurs it.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Window(session, input, message, startsWithGuide).run();
}

void startWindowAlone(bool startsWithGuide)
{
    loadLibraries();  // to find out here, where there is a console to say so

    std::wstring path(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    while (length == path.size())
    {
        path.resize(path.size() * 2);
        length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    }
    path.resize(length);

    std::wstring commandLine = L'"' + path + (startsWithGuide ? L"\" guide" : L"\" ui");
    STARTUPINFOW startup{ sizeof(startup) };
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS,
        nullptr, nullptr, &startup, &process))
        throw std::runtime_error("could not start CCalc once more for the window");
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}
