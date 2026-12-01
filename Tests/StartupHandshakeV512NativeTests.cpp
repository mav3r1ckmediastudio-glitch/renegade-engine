#include "../Studio/src/StartupIdentityHandshake.h"
#include "../Studio/src/StartupIrisTransition.h"
#include "../Studio/src/StartupMediaFoundationPlayer.h"
#include "../Studio/src/StartupIdentityPrompt.h"
#include "../Studio/src/StartupInputRoute.h"
#include "../Studio/src/StudioUserPreferences.h"
#include "../Studio/src/StartupFrameActivity.h"

#include <chrono>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace renegade::studio;
using Clock = std::chrono::steady_clock;

namespace
{
    struct Results
    {
        unsigned passed = 0, failed = 0;
        bool Check(bool condition, const char* name)
        {
            condition ? ++passed : ++failed;
            std::cout << (condition ? "PASS " : "FAIL ") << name << std::endl;
            return condition;
        }
    };

    // Stop before using the preference service if isolation fails. Only remove
    // the exclusively created directory, and restore the caller's environment.
    class IsolatedPreferences final
    {
    public:
        ~IsolatedPreferences() { (void)Restore(); }
        bool Initialize()
        {
            const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
            if (size)
            {
                std::vector<wchar_t> value(size);
                const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", value.data(), size);
                if (!count || count >= size) return false;
                previous_ = std::wstring(value.data(), count);
            }
            else if (GetLastError() != ERROR_ENVVAR_NOT_FOUND) return false;
            std::error_code error;
            const auto temporary = std::filesystem::temp_directory_path(error);
            if (error) return false;
            root_ = temporary / (L"RenegadeStartupTest_" + std::to_wstring(GetCurrentProcessId()) +
                L"_" + std::to_wstring(Clock::now().time_since_epoch().count()));
            ownsRoot_ = std::filesystem::create_directory(root_, error);
            if (!ownsRoot_ || error) return false;
            overridden_ = SetEnvironmentVariableW(L"LOCALAPPDATA", root_.c_str()) != FALSE;
            return overridden_;
        }
        bool Restore() noexcept
        {
            bool restored = true;
            if (overridden_)
            {
                restored = SetEnvironmentVariableW(L"LOCALAPPDATA", previous_ ? previous_->c_str() : nullptr) != FALSE;
                if (restored) overridden_ = false;
            }
            if (ownsRoot_)
            {
                std::error_code error;
                std::filesystem::remove_all(root_, error);
                if (!error) ownsRoot_ = false;
                restored = restored && !error;
            }
            return restored;
        }
        const std::filesystem::path& Root() const noexcept { return root_; }
    private:
        std::optional<std::wstring> previous_;
        std::filesystem::path root_;
        bool overridden_ = false, ownsRoot_ = false;
    };

    struct HostFocus final
    {
        unsigned gained = 0;
        bool active = false;
    };
    LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto focus = reinterpret_cast<HostFocus*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            focus = static_cast<HostFocus*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(focus));
        }
        if (focus && message == WM_SETFOCUS) { ++focus->gained; focus->active = true; }
        if (focus && message == WM_KILLFOCUS) focus->active = false;
        if (message == WM_NCDESTROY)
        {
            if (focus) focus->active = false;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        }
        if (message == WM_PAINT)
        {
            PAINTSTRUCT paint{}; HDC dc = BeginPaint(window, &paint);
            RECT client{}; GetClientRect(window, &client);
            HBRUSH brush = CreateSolidBrush(RGB(28, 36, 44));
            FillRect(dc, &client, brush); DeleteObject(brush);
            EndPaint(window, &paint); return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    class Host final
    {
    public:
        Host()
        {
            static constexpr wchar_t name[] = L"RenegadeV512NativeTestHost";
            WNDCLASSW wc{}; wc.lpfnWndProc = HostProc;
            wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = name;
            if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;
            window = CreateWindowExW(WS_EX_TOOLWINDOW, name, L"Renegade startup component test",
                WS_OVERLAPPEDWINDOW, 80, 80, 1000, 700, nullptr, nullptr, wc.hInstance, &focus);
            if (window) { ShowWindow(window, SW_SHOWNOACTIVATE); UpdateWindow(window); }
        }
        ~Host() { Destroy(); }
        void Destroy() { if (window) DestroyWindow(window); window = nullptr; }
        HostFocus focus;
        HWND window = nullptr;
    };

    struct Lookup { HWND owner; const wchar_t* name; HWND result = nullptr; };
    BOOL CALLBACK FindOwned(HWND window, LPARAM parameter)
    {
        auto& lookup = *reinterpret_cast<Lookup*>(parameter);
        wchar_t name[128]{};
        if (GetWindow(window, GW_OWNER) == lookup.owner && GetClassNameW(window, name, 128) &&
            std::wcscmp(name, lookup.name) == 0)
        { lookup.result = window; return FALSE; }
        return TRUE;
    }
    HWND OwnedWindow(HWND owner, const wchar_t* name)
    {
        Lookup lookup{owner, name};
        EnumThreadWindows(GetCurrentThreadId(), FindOwned, reinterpret_cast<LPARAM>(&lookup));
        return lookup.result;
    }
    template<typename Route> void DispatchMessages(Route&& route)
    {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            if (!route(message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    void DispatchMessages() { DispatchMessages([](const MSG&) { return false; }); }
    template<typename Predicate, typename Pump>
    bool Until(Predicate&& predicate, Pump&& pump, std::chrono::milliseconds timeout)
    {
        const auto deadline = Clock::now() + timeout;
        do
        {
            DispatchMessages(); pump();
            if (predicate()) return true;
            Sleep(2);
        } while (Clock::now() < deadline);
        return false;
    }
    RECT FittedClient(HWND parent)
    { RECT client{}; GetClientRect(parent, &client); return startup::Fit(client.right, client.bottom); }
    LPARAM Center(const RECT& bounds)
    { return MAKELPARAM((bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2); }
    void Click(HWND window, LPARAM position)
    { SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, position); SendMessageW(window, WM_LBUTTONUP, 0, position); }
    bool WaitReady(StartupIdentityHandshake& welcome)
    { return Until([&] { return welcome.IsInputReady(); }, [&] { welcome.Pump(); }, std::chrono::seconds(3)); }

    void TestComposition(Results& results)
    {
        const auto fit = startup::Fit(640, 480);
        results.Check(fit.left == 0 && fit.right == 640 && fit.top > 0 && fit.bottom < 480,
            "4:3 viewport preserves cinematic aspect ratio");
        const auto button = startup::EnterButton(fit);
        results.Check(button.top > fit.top && button.bottom < fit.bottom &&
            button.left >= fit.left && button.right <= fit.right, "Enter Hub stays inside the fitted plate");
        startup::Surface clean, welcomeA, welcomeB, frameA, frameB;
        if (!results.Check(clean.Ensure(640, 360) && welcomeA.Ensure(640, 360) && welcomeB.Ensure(640, 360),
            "composition surfaces allocate")) return;
        for (int y = 0; y < clean.h; ++y)
            for (int x = 0; x < clean.w; ++x)
                clean.pixels[std::size_t(y) * clean.w + x] =
                    0xff000000u | (unsigned(y % 128) << 8) | unsigned(x % 128);
        welcomeA.CopyFrom(clean); welcomeB.CopyFrom(clean);
        const RECT image{0, 0, clean.w, clean.h};
        startup::DrawWelcome(welcomeA, image, L"Maverick", 1.0, false, false, true);
        startup::DrawWelcome(welcomeB, image, L"Another Developer", 1.0, false, false, true);
        if (!results.Check(startup::ComposeIrisTransition(frameA, clean, welcomeA, image, 0.0),
            "transition renders its first opaque frame")) return;
        GdiFlush(); bool exactWelcome = true;
        for (std::size_t p = 0; p < std::size_t(clean.w) * clean.h; ++p)
            exactWelcome &= frameA.pixels[p] == (0xff000000u | (welcomeA.pixels[p] & 0xffffffu));
        results.Check(exactWelcome, "first iris frame exactly preserves accepted welcome");
        const bool composed = startup::ComposeIrisTransition(frameA, clean, welcomeA, image, 400.0) &&
            startup::ComposeIrisTransition(frameB, clean, welcomeB, image, 400.0);
        results.Check(composed && std::memcmp(frameA.pixels, frameB.pixels,
            std::size_t(clean.w) * clean.h * sizeof(std::uint32_t)) == 0,
            "moving iris contains no captured developer-name text after welcome fades");
        startup::Surface empty;
        results.Check(!startup::ComposeIrisTransition(frameA, empty, welcomeA, image, 0.0),
            "invalid transition source fails without reading pixels");
    }

    void TestCoveredFrames(Results& results)
    {
        bool alwaysActive = false;
        unsigned frames = 0;
        bool populated = false;
        const auto renderInactiveHost = [&]
        {
            if (!alwaysActive) return;
            ++frames; populated = true;
        };
        renderInactiveHost();
        results.Check(frames == 0, "inactive normal rendering remains paused");
        startup::RunCoveredFrame(alwaysActive, renderInactiveHost);
        results.Check(frames == 1 && populated && !alwaysActive,
            "covered startup renders an inactive host and restores its activity policy");
        populated = false; // A final native-window bind replaces the backbuffers.
        startup::RunCoveredFrame(alwaysActive, renderInactiveHost);
        results.Check(frames == 2 && populated && !alwaysActive,
            "final rebind receives a Hub frame before inactive policy resumes");
        renderInactiveHost();
        results.Check(frames == 2, "startup override does not keep background rendering active");
        alwaysActive = true;
        startup::RunCoveredFrame(alwaysActive, renderInactiveHost);
        results.Check(frames == 3 && alwaysActive, "startup preserves an existing always-active policy");
        alwaysActive = false;
        bool propagated = false;
        try { startup::RunCoveredFrame(alwaysActive, [] { throw 17; }); }
        catch (int value) { propagated = value == 17; }
        results.Check(propagated && !alwaysActive, "startup restores activity when frame submission throws");
    }

    void TestPrompt(Results& results, HWND parent)
    {
        if (!results.Check(!StudioUserPreferences::LoadDeveloperIdentity(), "test preference profile starts empty")) return;
        StartupIdentityPrompt prompt;
        if (!results.Check(prompt.Start(parent), "first-run native prompt opens")) return;
        const HWND input = FindWindowExW(parent, nullptr, L"RenegadeStartupIdentityPrompt", nullptr);
        if (!results.Check(input != nullptr, "prompt belongs to this test host")) return;
        SendMessageW(input, WM_CHAR, L'\r', 0);
        results.Check(prompt.IsActive() && !prompt.IsCompleted() && !prompt.LastError().empty(),
            "empty identity cannot continue");
        for (wchar_t c : std::wstring(L"  Zo\u00eb Developer  ")) SendMessageW(input, WM_CHAR, c, 0);
        prompt.Pump(); DispatchMessages(); UpdateWindow(input);
        results.Check(!prompt.IsCompleted(), "typing and pumping do not accept an unsaved identity");
        const LPARAM position = Center(startup::Region(FittedClient(parent), .67, .49, .15, .063));
        SendMessageW(input, WM_LBUTTONUP, 0, position);
        results.Check(!prompt.IsCompleted(), "Continue rejects release without press");
        SendMessageW(input, WM_LBUTTONDOWN, MK_LBUTTON, position);
        SendMessageW(input, WM_LBUTTONUP, 0, MAKELPARAM(-8, -8));
        results.Check(!prompt.IsCompleted(), "dragging outside Continue cancels acceptance");
        Click(input, position);
        results.Check(prompt.IsCompleted() && prompt.Identity() == L"Zo\u00eb Developer",
            "Continue accepts and normalizes a Unicode developer name");
        results.Check(StudioUserPreferences::LoadDeveloperIdentity() == std::optional<std::wstring>(L"Zo\u00eb Developer"),
            "saved identity reopens through the real preference service");
        prompt.Shutdown();
        const HWND focusBeforeRestore = GetFocus();
        const HWND foreground = GetForegroundWindow();
        RestoreStartupKeyboardFocus(parent);
        results.Check(foreground && GetAncestor(foreground, GA_ROOTOWNER) == parent
            ? GetFocus() == parent : GetFocus() == focusBeforeRestore,
            "focus returns to Studio only while its owner is foreground");
        results.Check(StudioUserPreferences::ClearDeveloperIdentity(), "isolated identity can be cleared");
    }

    void TestWelcome(Results& results, HWND parent, const std::wstring& bitmap)
    {
        StartupIdentityHandshake welcome;
        if (!results.Check(welcome.Start(parent, bitmap, L"Long Developer Identity Test 123"), "native welcome opens")) return;
        results.Check(welcome.HasBackgroundBitmap(), "welcome loads supplied final frame");
        const HWND window = OwnedWindow(parent, L"RenegadeStartupIdentityHandshakeV512");
        if (!results.Check(window != nullptr, "welcome popup belongs to this host")) return;
        results.Check(!welcome.IsInputReady() && !welcome.ActivateByKeyboard(), "early Enter cannot bypass welcome reveal");
        if (!results.Check(WaitReady(welcome), "welcome becomes ready for explicit input")) return;
        const LPARAM position = Center(startup::EnterButton(FittedClient(parent)));
        SendMessageW(window, WM_LBUTTONUP, 0, position);
        results.Check(!welcome.IsCompleted(), "Enter Hub rejects release without press");
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
        SendMessageW(window, WM_LBUTTONUP, 0, position);
        results.Check(!welcome.IsCompleted(), "outside press cannot become Enter Hub acceptance");
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, position);
        SendMessageW(window, WM_CANCELMODE, 0, 0);
        SendMessageW(window, WM_LBUTTONUP, 0, position);
        results.Check(!welcome.IsCompleted(), "cancelled capture cannot accept Enter Hub");
        SetWindowPos(parent, nullptr, 120, 120, 850, 720, SWP_NOZORDER | SWP_NOACTIVATE);
        welcome.Resize(); DispatchMessages(); UpdateWindow(window);
        Click(window, Center(startup::EnterButton(FittedClient(parent))));
        results.Check(welcome.IsCompleted() && !welcome.IsInputReady(), "resized button accepts once");
        results.Check(!welcome.ActivateByKeyboard(), "completed welcome rejects duplicate acceptance");
        StartupIrisTransition iris;
        if (!results.Check(iris.Start(parent, bitmap, L"Long Developer Identity Test 123"), "native iris transition opens")) return;
        const HWND layer = OwnedWindow(parent, L"RenegadeStartupIrisTransitionV512");
        results.Check(layer && IsWindowVisible(layer), "transition exists before welcome is released");
        welcome.Shutdown();
        const bool ended = Until([&] { return !iris.IsActive(); }, [&] { iris.Pump(); }, std::chrono::seconds(5));
        results.Check(ended && iris.IsCompleted(), "transition completes with elapsed time");
        results.Check(!IsWindowVisible(layer), "completed transition removes cover");
        iris.Shutdown();
        results.Check(!OwnedWindow(parent, L"RenegadeStartupIrisTransitionV512"), "transition window is destroyed");
    }

    void TestKeyboardRouting(Results& results, HWND parent, const std::wstring& missingBitmap)
    {
        StartupIdentityHandshake welcome;
        if (!results.Check(welcome.Start(parent, missingBitmap, L"Fallback"), "missing bitmap opens interactive welcome")) return;
        results.Check(!welcome.HasBackgroundBitmap(), "missing bitmap is reported as fallback");
        const HWND child = CreateWindowExW(0, L"STATIC", L"Input route test", WS_CHILD,
            0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!results.Check(child != nullptr, "child-targeted keyboard fixture opens")) return;
        auto route = [&](const MSG& message) { return RouteStartupHandshakeInput(message, welcome); };
        PostMessageW(child, WM_KEYDOWN, VK_RETURN, 0); DispatchMessages(route);
        results.Check(!welcome.IsCompleted(), "queued early child Enter cannot accept welcome");
        if (results.Check(WaitReady(welcome), "fallback becomes ready without media"))
        {
            PostMessageW(child, WM_KEYDOWN, VK_RETURN, static_cast<LPARAM>(1ULL << 30));
            PostMessageW(child, WM_KEYDOWN, VK_ESCAPE, 0); DispatchMessages(route);
            results.Check(!welcome.IsCompleted(), "queued held Enter and Escape do not accept welcome");
            PostMessageW(child, WM_KEYDOWN, VK_RETURN, 0); DispatchMessages(route);
            results.Check(welcome.IsCompleted(), "fresh queued Enter reaches welcome from a child target");
        }
        DestroyWindow(child);
        StartupIrisTransition iris;
        results.Check(!iris.Start(parent, missingBitmap), "missing transition bitmap fails open");
        StartupMediaFoundationPlayer missing;
        results.Check(!missing.Start(parent, missingBitmap + L".mp4", false) && !missing.RequestSkip(),
            "missing movie is failure rather than successful skip");
        MSG repeat{}; repeat.hwnd = parent; repeat.message = WM_KEYDOWN;
        repeat.wParam = VK_ESCAPE; repeat.lParam = static_cast<LPARAM>(1ULL << 30);
        results.Check(RouteStartupMediaInput(repeat, missing) && !missing.IsSkipped(),
            "media router consumes repeat Escape without changing failure to skip");
    }

    void TestOwnerDestruction(Results& results, const std::wstring& bitmap)
    {
        {
            Host host; StartupIdentityPrompt prompt;
            if (results.Check(host.window && prompt.Start(host.window), "owner-close prompt fixture opens"))
            {
                MSG quit{}; quit.message = WM_QUIT;
                results.Check(!StartupWindowIsAlive(quit, host.window), "queued quit blocks rendering even while the HWND is still valid");
                const HWND destroyedOwner = host.window;
                host.Destroy(); prompt.Pump();
                MSG closed{}; closed.message = WM_CLOSE;
                results.Check(!StartupWindowIsAlive(closed, destroyedOwner), "destroyed owner blocks rendering before WM_QUIT is dequeued");
                results.Check(!prompt.IsActive() && !prompt.IsCompleted(), "destroyed prompt owner cancels identity entry");
                prompt.Shutdown();
            }
        }
        {
            Host host; StartupIdentityHandshake welcome;
            if (results.Check(host.window && welcome.Start(host.window, bitmap, L"Owner close"), "owner-close welcome fixture opens"))
            {
                host.Destroy(); welcome.Pump();
                results.Check(!welcome.IsActive() && !welcome.IsCompleted(), "destroyed welcome owner is cancellation, not Enter Hub");
                welcome.Shutdown();
            }
        }
        {
            Host host; StartupIrisTransition iris;
            if (results.Check(host.window && iris.Start(host.window, bitmap, L"Owner close"), "owner-close transition fixture opens"))
            {
                host.Destroy(); iris.Pump();
                results.Check(!iris.IsActive() && !iris.IsCompleted(), "destroyed transition owner cancels without completion");
                iris.Shutdown();
            }
        }
    }

    void TestMinimizedWelcome(Results& results, const std::wstring& bitmap)
    {
        Host host;
        if (!results.Check(host.window != nullptr, "minimized welcome fixture opens")) return;
        ShowWindow(host.window, SW_MINIMIZE);
        DispatchMessages();
        if (!results.Check(IsIconic(host.window) != FALSE, "welcome owner is minimized")) return;
        StartupIdentityHandshake welcome;
        if (!results.Check(welcome.Start(host.window, bitmap, L"Minimized"), "welcome can start with minimized owner")) return;
        const HWND window = OwnedWindow(host.window, L"RenegadeStartupIdentityHandshakeV512");
        results.Check(window && !IsWindowVisible(window), "minimized owner does not expose a stray welcome popup");
        ShowWindow(host.window, SW_RESTORE);
        welcome.Resize(); DispatchMessages();
        RECT client{}, bounds{}; POINT origin{};
        GetClientRect(host.window, &client); ClientToScreen(host.window, &origin); GetWindowRect(window, &bounds);
        results.Check(IsWindowVisible(window) && bounds.left == origin.x && bounds.top == origin.y &&
            bounds.right - bounds.left == client.right && bounds.bottom - bounds.top == client.bottom,
            "restoring owner reveals welcome fitted to its full client");
    }

    void TestWelcomeActivation(Results& results, const std::wstring& bitmap)
    {
        // Explicit interactive mode only: hosted CI need not have foreground
        // permission. A missing interactive fixture fails this mode, never skips.
        Host owner, rival;
        if (!results.Check(owner.window && rival.window, "interactive activation fixtures open")) return;
        const auto activate = [](Host& host)
        {
            (void)SetForegroundWindow(host.window);
            if (GetForegroundWindow() == host.window)
            {
                (void)SetActiveWindow(host.window);
                (void)SetFocus(host.window);
            }
            DispatchMessages();
            const auto focused = [&]
            { return GetForegroundWindow() == host.window && GetFocus() == host.window && host.focus.active; };
            if (focused()) return true;

            // A tool-launched process may lack foreground permission. Establish
            // this fixture with one genuine click, strictly inside our own host.
            POINT previousCursor{}, target{}; RECT client{};
            if (!GetCursorPos(&previousCursor) || !GetClientRect(host.window, &client) ||
                client.right <= client.left || client.bottom <= client.top ||
                (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) return false;
            target = {(client.left + client.right) / 2, (client.top + client.bottom) / 2};
            if (!ClientToScreen(host.window, &target) ||
                !SetWindowPos(host.window, HWND_TOPMOST, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW)) return false;
            bool activated = false, cursorMoved = false;
            if (GetAncestor(WindowFromPoint(target), GA_ROOT) == host.window)
            {
                cursorMoved = SetCursorPos(target.x, target.y) != FALSE;
                if (cursorMoved && GetAncestor(WindowFromPoint(target), GA_ROOT) == host.window)
                {
                    INPUT click[2]{};
                    click[0].type = click[1].type = INPUT_MOUSE;
                    click[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                    click[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
                    const UINT inserted = SendInput(2, click, sizeof(INPUT));
                    if (inserted == 1) (void)SendInput(1, &click[1], sizeof(INPUT));
                    if (inserted == 2)
                        activated = Until(focused, [] {}, std::chrono::seconds(2));
                }
            }
            if (cursorMoved) (void)SetCursorPos(previousCursor.x, previousCursor.y);
            (void)SetWindowPos(host.window, HWND_NOTOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            DispatchMessages();
            return activated && focused();
        };
        if (!results.Check(activate(rival), "interactive fixture establishes a different foreground owner")) return;
        StartupIdentityHandshake welcome;
        if (!results.Check(welcome.Start(owner.window, bitmap, L"Activation"), "inactive-owner welcome opens")) return;
        const HWND window = OwnedWindow(owner.window, L"RenegadeStartupIdentityHandshakeV512");
        if (!results.Check(window && WaitReady(welcome), "inactive-owner welcome becomes ready")) return;
        results.Check(GetForegroundWindow() == rival.window && GetFocus() == rival.window && !owner.focus.active,
            "passive welcome pumping preserves the other window's focus");
        const unsigned mouseFocusBefore = owner.focus.gained;
        Click(window, Center(startup::EnterButton(FittedClient(owner.window))));
        results.Check(welcome.IsCompleted(), "inactive-owner Enter Hub click completes acceptance");
        results.Check(GetForegroundWindow() == owner.window && GetFocus() == owner.window &&
            owner.focus.active && owner.focus.gained > mouseFocusBefore,
            "Enter Hub click focuses its owner before iris rendering without another click");

        StartupIrisTransition iris;
        if (!results.Check(iris.Start(owner.window, bitmap, L"Activation"), "activation-check iris opens")) return;
        welcome.Shutdown();
        if (!results.Check(activate(rival), "interactive fixture switches away during the iris")) return;
        const unsigned irisFocusBefore = owner.focus.gained;
        const bool ended = Until([&] { return !iris.IsActive(); }, [&] { iris.Pump(); }, std::chrono::seconds(5));
        results.Check(ended && iris.IsCompleted(), "iris finishes while another window is foreground");
        iris.Shutdown();
        RestoreStartupKeyboardFocus(owner.window);
        results.Check(GetForegroundWindow() == rival.window && GetFocus() == rival.window &&
            !owner.focus.active && owner.focus.gained == irisFocusBefore,
            "iris completion and passive restore do not steal focus after switching away");

        if (!results.Check(activate(owner), "keyboard activation fixture establishes its foreground owner")) return;
        StartupIdentityHandshake keyboardWelcome;
        if (!results.Check(keyboardWelcome.Start(owner.window, bitmap, L"Keyboard") && WaitReady(keyboardWelcome),
            "keyboard activation welcome becomes ready")) return;
        const HWND child = CreateWindowExW(0, L"EDIT", L"Child input", WS_CHILD | WS_VISIBLE,
            4, 4, 180, 24, owner.window, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!results.Check(child != nullptr, "keyboard activation child opens")) return;
        (void)SetFocus(child); DispatchMessages();
        if (results.Check(GetForegroundWindow() == owner.window && GetFocus() == child && !owner.focus.active,
            "keyboard fixture gives genuine focus to the owner's child"))
        {
            const unsigned keyFocusBefore = owner.focus.gained;
            PostMessageW(child, WM_KEYDOWN, VK_RETURN, 0);
            DispatchMessages([&](const MSG& message) { return RouteStartupHandshakeInput(message, keyboardWelcome); });
            results.Check(keyboardWelcome.IsCompleted(), "fresh child Enter completes welcome acceptance");
            results.Check(GetForegroundWindow() == owner.window && GetFocus() == owner.window &&
                owner.focus.active && owner.focus.gained > keyFocusBefore,
                "fresh child Enter restores owner focus before iris rendering");
        }
        DestroyWindow(child);
    }

    HWND WaitForSkip(StartupMediaFoundationPlayer& media, HWND parent)
    {
        HWND button = nullptr;
        Until([&] {
            button = OwnedWindow(parent, L"RenegadeStartupVideoSkipV512");
            return (button && IsWindowVisible(button)) || !media.IsActive();
        }, [&] { media.Pump(); }, std::chrono::seconds(10));
        return button && IsWindowVisible(button) ? button : nullptr;
    }
    void TestMedia(Results& results, HWND parent, const std::filesystem::path& assets)
    {
        // This explicit mode needs real native audio/video presentation.
        // Missing capability is a failure here, never a false playback PASS.
        for (const wchar_t* name : {L"renegade_logo_reveal_v2.mp4", L"renegade_identity_handshake_v1.mp4"})
        {
            StartupMediaFoundationPlayer media;
            const bool logo = std::wcscmp(name, L"renegade_logo_reveal_v2.mp4") == 0;
            if (!results.Check(media.Start(parent, (assets / name).wstring(), logo), "media skip fixture starts"))
            { std::cerr << media.FailureReason() << '\n'; continue; }
            const HWND button = WaitForSkip(media, parent);
            if (!results.Check(button != nullptr, "playing media presents its owned Skip button"))
            { std::cerr << media.FailureReason() << '\n'; continue; }
            SendMessageW(button, WM_LBUTTONUP, 0, MAKELPARAM(8, 8));
            results.Check(!media.IsSkipped(), "release alone cannot skip media");
            SendMessageW(button, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
            SendMessageW(button, WM_LBUTTONUP, 0, MAKELPARAM(-8, -8));
            results.Check(!media.IsSkipped(), "dragging outside Skip cancels gesture");
            Click(button, MAKELPARAM(8, 8));
            results.Check(media.IsSkipped() && !media.IsActive() && !media.IsFinished() && !media.HasFailed(),
                "button skip differs from natural completion and failure");
            results.Check(!media.RequestSkip(), "duplicate media skip is rejected");
            media.Shutdown(logo);
            results.Check(!OwnedWindow(parent, L"RenegadeStartupVideoSkipV512"), "media teardown removes Skip button");
            media.ReleaseFadeOverlay();
        }
        const auto movie = (assets / L"renegade_identity_handshake_v1.mp4").wstring();
        StartupMediaFoundationPlayer early;
        if (results.Check(early.Start(parent, movie, false), "early skip fixture starts"))
        {
            MSG key{}; key.hwnd = parent; key.message = WM_KEYDOWN; key.wParam = VK_ESCAPE;
            key.lParam = static_cast<LPARAM>(1ULL << 30);
            results.Check(RouteStartupMediaInput(key, early) && !early.IsSkipped(), "held Escape cannot skip a newly entered movie");
            key.lParam = 0;
            results.Check(RouteStartupMediaInput(key, early) && early.IsSkipped(), "fresh Escape skips before decoder is ready");
        }
        early.Shutdown(false);
        StartupMediaFoundationPlayer natural;
        const bool started = natural.Start(parent, movie, false);
        const bool ended = started && Until([&] { return !natural.IsActive(); }, [&] { natural.Pump(); }, std::chrono::seconds(25));
        results.Check(ended && natural.IsFinished() && !natural.IsSkipped() && !natural.HasFailed(), "real Media Foundation playback completes naturally");
        if (natural.HasFailed()) std::cerr << natural.FailureReason() << '\n';
    }
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2 || argc > 3 || (argc == 3 && std::wcscmp(argv[2], L"--media") != 0))
    {
        std::cerr << "Usage: RenegadeStartupHandshakeTests <startup-asset-directory> [--media]\n";
        return 2;
    }
    Results results;
    try
    {
        IsolatedPreferences preferences;
        if (!results.Check(preferences.Initialize(), "preference environment isolated before any preference access")) return 2;
        const std::filesystem::path assets = argv[1];
        const auto bitmap = (assets / L"renegade_identity_handshake_final.bmp").wstring();
        const auto missing = (preferences.Root() / L"missing-startup.bmp").wstring();
        Host host;
        if (!results.Check(host.window != nullptr, "native component host opens")) return 2;
        TestComposition(results);
        TestCoveredFrames(results);
        TestPrompt(results, host.window);
        TestWelcome(results, host.window, bitmap);
        TestKeyboardRouting(results, host.window, missing);
        TestOwnerDestruction(results, bitmap);
        TestMinimizedWelcome(results, bitmap);
        if (argc == 3)
        {
            TestWelcomeActivation(results, bitmap);
            TestMedia(results, host.window, assets);
        }
        else std::cout << "NOT_RUN foreground activation and real audio/video playback (use --media on an interactive playback-capable desktop)\n";
        results.Check(preferences.Restore(), "original preference environment restored and test data removed");
    }
    catch (const std::exception& error)
    { results.Check(false, "native test raised an unexpected exception"); std::cerr << error.what() << '\n'; }
    std::cout << "Startup component checks: " << results.passed << " passed, " << results.failed << " failed\n";
    std::cout << (results.failed ? "NATIVE_STARTUP_V512_TESTS_FAILED" : "NATIVE_STARTUP_V512_TESTS_PASSED") << std::endl;
    return results.failed ? 1 : 0;
}
