#include "StartupIdentityPrompt.h"

#include "StudioUserPreferences.h"

#include <algorithm>
#include <windowsx.h>
#include <string_view>
#include <utility>

namespace
{
    constexpr wchar_t IdentityPromptClassName[] = L"RenegadeStartupIdentityPrompt";
    constexpr std::wstring_view PromptText = L"Welcome developer, what is your name?";
    constexpr auto TypewriterInterval = std::chrono::milliseconds(32);
    constexpr auto CursorBlinkInterval = std::chrono::milliseconds(500);

    COLORREF ErrorTextColor() noexcept { return RGB(205, 92, 92); }
}

namespace renegade::studio
{
    StartupIdentityPrompt::~StartupIdentityPrompt()
    {
        Shutdown();
    }

    bool StartupIdentityPrompt::EnsureWindowClass() noexcept
    {
        static const bool registered = []() {
            WNDCLASSEXW windowClass = {};
            windowClass.cbSize = sizeof(windowClass);
            windowClass.lpfnWndProc = StartupIdentityPrompt::WindowProc;
            windowClass.hInstance = GetModuleHandleW(nullptr);
            windowClass.hCursor = LoadCursor(nullptr, IDC_IBEAM);
            windowClass.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            windowClass.lpszClassName = IdentityPromptClassName;

            if (RegisterClassExW(&windowClass) != 0)
                return true;
            return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }();
        return registered;
    }

    bool StartupIdentityPrompt::Start(const HWND parentWindow)
    {
        Shutdown();
        if (parentWindow == nullptr || !IsWindow(parentWindow) || !EnsureWindowClass())
            return false;

        parentWindow_ = parentWindow;
        RECT client = {};
        if (!GetClientRect(parentWindow_, &client))
            return false;

        window_ = CreateWindowExW(
            0,
            IdentityPromptClassName,
            L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            0,
            0,
            std::max<LONG>(1, client.right - client.left),
            std::max<LONG>(1, client.bottom - client.top),
            parentWindow_,
            nullptr,
            GetModuleHandleW(nullptr),
            this);
        if (window_ == nullptr)
        {
            parentWindow_ = nullptr;
            return false;
        }

        continueHovered_ = continuePressed_ = false;
        continueRect_ = {};
        identity_.clear();
        lastError_.clear();
        cursorIndex_ = 0;
        promptVisibleCharacters_ = 0;
        active_ = true;
        completed_ = false;
        cursorVisible_ = true;
        startedAt_ = std::chrono::steady_clock::now();
        lastCursorToggle_ = startedAt_;

        Resize();
        Focus();
        InvalidateRect(window_, nullptr, TRUE);
        UpdateWindow(window_);
        return true;
    }

    void StartupIdentityPrompt::Pump()
    {
        if (window_ == nullptr)
            return;

        if (!IsWindow(parentWindow_))
        {
            active_ = false;
            completed_ = false;
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        if (active_ && now - lastExternalIdentityCheck_ >= std::chrono::milliseconds(250))
        {
            lastExternalIdentityCheck_ = now;
            if (const auto chosen = StudioUserPreferences::LoadDeveloperIdentity())
            {
                identity_ = *chosen;
                cursorIndex_ = identity_.size();
                lastError_.clear(); completed_ = true; active_ = false;
                InvalidateRect(window_, nullptr, FALSE); UpdateWindow(window_);
                return;
            }
        }
        const auto elapsed = now - startedAt_;
        const auto typed = static_cast<std::size_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() /
            TypewriterInterval.count());
        const std::size_t nextVisible = std::max(promptVisibleCharacters_, std::min<std::size_t>(PromptText.size(), typed));

        bool redraw = nextVisible != promptVisibleCharacters_;
        promptVisibleCharacters_ = nextVisible;

        if (now - lastCursorToggle_ >= CursorBlinkInterval)
        {
            cursorVisible_ = !cursorVisible_;
            lastCursorToggle_ = now;
            redraw = true;
        }

        if (redraw)
            InvalidateRect(window_, nullptr, FALSE);
    }

    void StartupIdentityPrompt::Resize()
    {
        if (window_ == nullptr || parentWindow_ == nullptr)
            return;

        RECT client = {};
        if (!GetClientRect(parentWindow_, &client))
            return;

        SetWindowPos(
            window_,
            HWND_TOP,
            0,
            0,
            std::max<LONG>(1, client.right - client.left),
            std::max<LONG>(1, client.bottom - client.top),
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    void StartupIdentityPrompt::Focus()
    {
        if (window_ != nullptr && active_)
            SetFocus(window_);
    }

    void StartupIdentityPrompt::Shutdown()
    {
        active_ = false;
        if (window_ != nullptr)
        {
            DestroyWindow(window_);
            window_ = nullptr;
        }
        frame_.Reset();
        continueRect_ = {};
        continueHovered_ = continuePressed_ = false;
        parentWindow_ = nullptr;
    }

    bool StartupIdentityPrompt::PromptFinishedTyping() const noexcept
    {
        return promptVisibleCharacters_ >= PromptText.size();
    }

    void StartupIdentityPrompt::HandleCharacter(const wchar_t character)
    {
        if (!active_)
            return;
        // A user who starts typing need not wait for the animation.
        if (!PromptFinishedTyping())
            promptVisibleCharacters_ = PromptText.size();

        if (character == L'\b')
        {
            if (cursorIndex_ > 0 && !identity_.empty())
            {
                identity_.erase(cursorIndex_ - 1, 1);
                --cursorIndex_;
                lastError_.clear();
            }
        }
        else if (character == L'\r' || character == L'\n')
        {
            TryConfirm();
            return;
        }
        else if (character >= 0x20 && character != 0x7F)
        {
            if (identity_.size() < StudioUserPreferences::MaxDeveloperIdentityCharacters)
            {
                identity_.insert(identity_.begin() + static_cast<std::ptrdiff_t>(cursorIndex_), character);
                ++cursorIndex_;
                lastError_.clear();
            }
            else
            {
                lastError_ = L"IDENTITY MUST BE 32 CHARACTERS OR FEWER";
            }
        }

        cursorVisible_ = true;
        lastCursorToggle_ = std::chrono::steady_clock::now();
        InvalidateRect(window_, nullptr, FALSE);
    }

    void StartupIdentityPrompt::HandleKeyDown(const WPARAM key)
    {
        if (!active_ || !PromptFinishedTyping())
            return;

        switch (key)
        {
        case VK_DELETE:
            if (cursorIndex_ < identity_.size())
            {
                identity_.erase(cursorIndex_, 1);
                lastError_.clear();
            }
            break;
        case VK_LEFT:
            if (cursorIndex_ > 0)
                --cursorIndex_;
            break;
        case VK_RIGHT:
            if (cursorIndex_ < identity_.size())
                ++cursorIndex_;
            break;
        case VK_HOME:
            cursorIndex_ = 0;
            break;
        case VK_END:
            cursorIndex_ = identity_.size();
            break;
        default:
            return;
        }

        cursorVisible_ = true;
        lastCursorToggle_ = std::chrono::steady_clock::now();
        InvalidateRect(window_, nullptr, FALSE);
    }

    void StartupIdentityPrompt::TryConfirm()
    {
        if (!active_ || !PromptFinishedTyping())
            return;
        std::wstring normalized;
        if (!StudioUserPreferences::NormalizeDeveloperIdentity(identity_, normalized))
        {
            if (identity_.size() > StudioUserPreferences::MaxDeveloperIdentityCharacters)
                lastError_ = L"IDENTITY MUST BE 32 CHARACTERS OR FEWER";
            else
                lastError_ = L"IDENTITY REQUIRED";
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }

        if (!StudioUserPreferences::SaveDeveloperIdentity(normalized))
        {
            lastError_ = L"UNABLE TO SAVE USER PREFERENCES";
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }

        identity_ = std::move(normalized);
        cursorIndex_ = identity_.size();
        lastError_.clear();
        completed_ = true;
        active_ = false;
        InvalidateRect(window_, nullptr, FALSE);
        UpdateWindow(window_);
    }

    void StartupIdentityPrompt::Paint()
    {
        if (!window_) return;
        PAINTSTRUCT ps{};
        HDC target = BeginPaint(window_, &ps);
        if (!target) return;
        RECT c{}; GetClientRect(window_, &c);
        const int w=std::max(1,int(c.right)), h=std::max(1,int(c.bottom));
        if (!frame_.Ensure(w,h))
        {
            FillRect(target,&c,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(window_,&ps);return;
        }
        HDC dc=frame_.dc;
        HBRUSH background=CreateSolidBrush(RGB(3,5,6));
        FillRect(dc,&c,background);DeleteObject(background);
        const RECT fit=startup::Fit(w,h);
        const int ih=fit.bottom-fit.top;
        const RECT title=startup::Region(fit,.18,.33,.64,.045);
        const RECT question=startup::Region(fit,.18,.397,.64,.072);
        auto leftText=[&](RECT r,const std::wstring& text,int size,COLORREF color)
        {
            HFONT font=startup::Font(size,FW_NORMAL,L"Cascadia Mono");
            if(!font)return;
            auto old=SelectObject(dc,font);SIZE ext{};
            GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&ext);
            if(ext.cx>r.right-r.left)
            {
                SelectObject(dc,old);DeleteObject(font);
                font=startup::Font(std::max(8,int(double(size)*(r.right-r.left)/ext.cx)),FW_NORMAL,L"Cascadia Mono");
                if(!font)return;old=SelectObject(dc,font);
            }
            SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
            DrawTextW(dc,text.c_str(),int(text.size()),&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            SelectObject(dc,old);DeleteObject(font);
        };
        leftText(title,L"RENEGADE // FIRST LAUNCH",std::max(9,int(ih*.018)),RGB(137,151,158));
        leftText(question,std::wstring(PromptText.substr(0,promptVisibleCharacters_)),std::max(12,int(ih*.039)),RGB(236,240,242));
        if(PromptFinishedTyping())
        {
            const RECT input=startup::Region(fit,.18,.49,.47,.068);
            continueRect_=startup::Region(fit,.67,.49,.15,.063);
            const int fs=std::max(10,int(ih*.035));
            std::wstring text=L"> "+identity_;
            if(cursorVisible_&&active_)text.insert(std::min(text.size(),cursorIndex_+2),L"|");
            leftText(input,text,fs,RGB(244,243,240));
            HPEN line=CreatePen(PS_SOLID,std::max(1,ih/700),RGB(232,139,54));
            auto op=SelectObject(dc,line);
            MoveToEx(dc,input.left,input.bottom,nullptr);LineTo(dc,continueRect_.right,input.bottom);
            SelectObject(dc,op);DeleteObject(line);
            const COLORREF border=continueHovered_?RGB(255,175,98):RGB(220,133,54);
            HBRUSH bg=CreateSolidBrush(continuePressed_?RGB(34,20,12):continueHovered_?RGB(73,43,24):RGB(40,27,18));
            HPEN pen=CreatePen(PS_SOLID,std::max(1,ih/720),border);
            auto ob=SelectObject(dc,bg);op=SelectObject(dc,pen);
            RoundRect(dc,continueRect_.left,continueRect_.top,continueRect_.right,continueRect_.bottom,std::max(3,ih/95),std::max(3,ih/95));
            SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(pen);DeleteObject(bg);
            startup::Text(dc,continueRect_,L"CONTINUE  \x21B5",std::max(9,int(ih*.019)),FW_BOLD,RGB(247,230,212));
            const std::wstring hint=lastError_.empty()?L"Enter your developer name / 32 characters maximum":lastError_;
            leftText(startup::Region(fit,.18,.575,.64,.043),hint,std::max(8,int(ih*.016)),lastError_.empty()?RGB(137,151,158):ErrorTextColor());
        }
        else continueRect_={};
        BitBlt(target,0,0,w,h,dc,0,0,SRCCOPY);
        EndPaint(window_,&ps);
    }

    LRESULT CALLBACK StartupIdentityPrompt::WindowProc(
        const HWND window,
        const UINT message,
        const WPARAM wParam,
        const LPARAM lParam)
    {
        StartupIdentityPrompt* self = reinterpret_cast<StartupIdentityPrompt*>(
            GetWindowLongPtrW(window, GWLP_USERDATA));

        if (message == WM_NCCREATE)
        {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            self = static_cast<StartupIdentityPrompt*>(create->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }

        if (self != nullptr)
        {
            switch (message)
            {
            case WM_PAINT:
                self->Paint();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_CHAR:
                self->HandleCharacter(static_cast<wchar_t>(wParam));
                return 0;
            case WM_KEYDOWN:
                self->HandleKeyDown(wParam);
                return 0;
            case WM_GETDLGCODE:
                return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTARROWS;
            case WM_MOUSEMOVE:
            {
                POINT p{GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam)};
                const bool hover=self->active_&&PtInRect(&self->continueRect_,p);
                if(hover!=self->continueHovered_)
                {self->continueHovered_=hover;InvalidateRect(window,nullptr,FALSE);}
                TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,window,0};TrackMouseEvent(&t);
                return 0;
            }
            case WM_MOUSELEAVE:
                self->continueHovered_=false;InvalidateRect(window,nullptr,FALSE);return 0;
            case WM_SETCURSOR:
                SetCursor(LoadCursorW(nullptr,self->continueHovered_?IDC_HAND:IDC_IBEAM));return TRUE;
            case WM_LBUTTONDOWN:
            {
                self->Focus();
                POINT p{GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam)};
                self->continuePressed_=self->active_&&PtInRect(&self->continueRect_,p);
                if(self->continuePressed_)SetCapture(window);
                InvalidateRect(window,nullptr,FALSE);return 0;
            }
            case WM_LBUTTONUP:
            {
                POINT p{GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam)};
                const bool confirm=self->continuePressed_&&PtInRect(&self->continueRect_,p);
                self->continuePressed_=false;if(GetCapture()==window)ReleaseCapture();
                if(confirm)self->TryConfirm();else InvalidateRect(window,nullptr,FALSE);
                return 0;
            }
            case WM_CAPTURECHANGED:
            case WM_CANCELMODE:
                self->continuePressed_=false;InvalidateRect(window,nullptr,FALSE);return 0;
            case WM_NCDESTROY:
                SetWindowLongPtrW(window, GWLP_USERDATA, 0);
                if (self->window_ == window)
                {
                    self->window_ = nullptr;
                    self->active_ = false;
                    self->completed_ = false;
                    self->continueHovered_ = false;
                    self->continuePressed_ = false;
                }
                return DefWindowProcW(window, message, wParam, lParam);
            default:
                break;
            }
        }

        return DefWindowProcW(window, message, wParam, lParam);
    }
}
