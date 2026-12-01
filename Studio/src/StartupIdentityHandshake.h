#pragma once
#include "StartupPresentation.h"
#include <windowsx.h>
#include <chrono>
#include <utility>

namespace renegade::studio
{
    class StartupIdentityHandshake final
    {
        using Clock=std::chrono::steady_clock;
    public:
        StartupIdentityHandshake()=default;
        ~StartupIdentityHandshake(){Shutdown();}
        StartupIdentityHandshake(const StartupIdentityHandshake&)=delete;
        StartupIdentityHandshake& operator=(const StartupIdentityHandshake&)=delete;

        [[nodiscard]] bool Start(HWND parent,const std::wstring& path,std::wstring name)
        {
            Shutdown();
            if(!IsWindow(parent)||name.empty()||!Register())return false;
            parent_=parent;identity_=std::move(name);(void)plate_.Load(path);
            window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,ClassName,L"",WS_POPUP,
                0,0,1,1,parent_,nullptr,GetModuleHandleW(nullptr),this);
            if(!window_){Shutdown();return false;}
            start_=Clock::now();active_=true;completed_=false;
            Resize();
            InvalidateRect(window_,nullptr,FALSE);UpdateWindow(window_);
            return true;
        }
        void Pump()
        {
            if(!active_||!window_)return;
            if(!IsWindow(parent_))
            {
                active_=false;completed_=false;enabled_=hover_=pressed_=false;
                return;
            }
            Resize();
            const auto now=Clock::now();
            if(!enabled_&&now-start_>=std::chrono::milliseconds(360)&&!completed_)
            {
                enabled_=true;InvalidateRect(window_,nullptr,FALSE);
            }
            if(now-start_<std::chrono::milliseconds(420)&&now-lastPaint_>=std::chrono::milliseconds(15))
                InvalidateRect(window_,nullptr,FALSE);
        }
        void Resize()
        {
            if(!window_||!parent_)return;
            RECT c{};POINT p{};
            if(!GetClientRect(parent_,&c)||!ClientToScreen(parent_,&p))return;
            if(IsIconic(parent_)||c.right<=0||c.bottom<=0){ShowWindow(window_,SW_HIDE);return;}
            RECT r{};GetWindowRect(window_,&r);
            if(r.left!=p.x||r.top!=p.y||r.right-r.left!=c.right||r.bottom-r.top!=c.bottom||!IsWindowVisible(window_))
            {
                SetWindowPos(window_,HWND_TOP,p.x,p.y,c.right,c.bottom,SWP_NOACTIVATE|SWP_SHOWWINDOW);
                InvalidateRect(window_,nullptr,FALSE);
            }
        }
        void BeginHandoff()
        {
            completed_=true;enabled_=false;pressed_=hover_=false;
            // Keep the last welcome frame opaque; the iris transition takes over.
        }
        [[nodiscard]] bool ActivateByKeyboard()
        {
            if(!active_||!enabled_||completed_)return false;
            Accept();return true;
        }
        void Shutdown()
        {
            active_=false;enabled_=hover_=pressed_=false;
            if(window_&&GetCapture()==window_)ReleaseCapture();
            if(window_)DestroyWindow(window_);
            window_=parent_=nullptr;plate_.Reset();base_.Reset();frame_.Reset();identity_.clear();
            button_={};fit_={};completed_=false;
        }
        [[nodiscard]] bool IsActive() const noexcept{return active_;}
        [[nodiscard]] bool IsCompleted() const noexcept{return completed_;}
        [[nodiscard]] bool IsInputReady() const noexcept{return active_&&enabled_&&!completed_;}
        [[nodiscard]] bool HasBackgroundBitmap() const noexcept{return plate_.bitmap!=nullptr;}
    private:
        static constexpr wchar_t ClassName[]=L"RenegadeStartupIdentityHandshakeV512";
        static bool Register()
        {
            static const bool ready=[]{
                WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=GetModuleHandleW(nullptr);
                wc.lpfnWndProc=Proc;wc.lpszClassName=ClassName;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
                return RegisterClassExW(&wc)!=0||GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
            }();return ready;
        }
        void Accept()
        {
            if(completed_||!enabled_)return;
            completed_=true;enabled_=false;pressed_=hover_=false;
            if(GetCapture()==window_)ReleaseCapture();
            // Enter Hub is an explicit user activation of Studio. The welcome
            // itself deliberately does not activate on mouse-down; without
            // focusing its owner here Wicked can skip every Hub render while
            // the independent GDI iris opens over an untouched swapchain.
            // Passive playback, resize and teardown must not do this.
            if(IsWindow(parent_)&&IsWindowVisible(parent_)&&!IsIconic(parent_))
            {
                (void)SetForegroundWindow(parent_);
                const HWND foreground=GetForegroundWindow();
                if(foreground&&GetAncestor(foreground,GA_ROOTOWNER)==parent_)
                {
                    (void)SetActiveWindow(parent_);
                    (void)SetFocus(parent_);
                }
            }
            // Do not replace the accepted screen with a black handoff.
            InvalidateRect(window_,nullptr,FALSE);UpdateWindow(window_);
        }
        static LRESULT CALLBACK Proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
        {
            auto self=reinterpret_cast<StartupIdentityHandshake*>(GetWindowLongPtrW(w,GWLP_USERDATA));
            if(msg==WM_NCCREATE)
            {
                self=static_cast<StartupIdentityHandshake*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
                SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            }
            if(!self)return DefWindowProcW(w,msg,wp,lp);
            switch(msg)
            {
            case WM_PAINT:self->Paint();return 0;
            case WM_ERASEBKGND:return 1;
            case WM_NCHITTEST:return HTCLIENT;
            case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
            case WM_MOUSEMOVE:
            {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                bool hover=self->enabled_&&PtInRect(&self->button_,p);
                if(hover!=self->hover_){self->hover_=hover;InvalidateRect(w,&self->button_,FALSE);}
                TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);return 0;
            }
            case WM_MOUSELEAVE:self->hover_=false;InvalidateRect(w,&self->button_,FALSE);return 0;
            case WM_LBUTTONDOWN:
            {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                self->pressed_=self->enabled_&&PtInRect(&self->button_,p);
                if(self->pressed_)SetCapture(w);
                InvalidateRect(w,&self->button_,FALSE);return 0;
            }
            case WM_LBUTTONUP:
            {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                const bool activate=self->pressed_&&self->enabled_&&PtInRect(&self->button_,p);
                self->pressed_=false;if(GetCapture()==w)ReleaseCapture();
                if(activate)self->Accept();else InvalidateRect(w,&self->button_,FALSE);
                return 0;
            }
            case WM_CAPTURECHANGED:case WM_CANCELMODE:self->pressed_=false;InvalidateRect(w,&self->button_,FALSE);return 0;
            case WM_SETCURSOR:
                SetCursor(LoadCursorW(nullptr,self->hover_&&self->enabled_?IDC_HAND:IDC_ARROW));return TRUE;
            case WM_KEYDOWN:
                if(wp==VK_RETURN&&!(lp&(1LL<<30))){(void)self->ActivateByKeyboard();return 0;}
                break;
            case WM_NCDESTROY:
                SetWindowLongPtrW(w,GWLP_USERDATA,0);
                if(self->window_==w)
                {
                    self->window_=nullptr;
                    self->active_=self->completed_=self->enabled_=false;
                    self->hover_=self->pressed_=false;
                }
                return DefWindowProcW(w,msg,wp,lp);
            default:break;
            }
            return DefWindowProcW(w,msg,wp,lp);
        }
        void Paint()
        {
            PAINTSTRUCT ps{};HDC dc=BeginPaint(window_,&ps);if(!dc)return;
            RECT c{};GetClientRect(window_,&c);
            const int w=std::max(1,int(c.right)),h=std::max(1,int(c.bottom));
            if(base_.w!=w||base_.h!=h)
            {
                if(base_.Ensure(w,h))fit_=plate_.Draw(base_);
            }
            if(base_.pixels&&frame_.Ensure(w,h))
            {
                frame_.CopyFrom(base_);button_=startup::EnterButton(fit_);
                lastPaint_=Clock::now();
                const double t=completed_?1.0:std::chrono::duration<double,std::milli>(lastPaint_-start_).count()/360.0;
                startup::DrawWelcome(frame_,fit_,identity_,t,hover_,pressed_,enabled_||completed_);
                BitBlt(dc,0,0,w,h,frame_.dc,0,0,SRCCOPY);
            }
            else FillRect(dc,&c,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(window_,&ps);
        }
        HWND parent_=nullptr,window_=nullptr;
        startup::Plate plate_;
        startup::Surface base_,frame_;
        RECT button_{},fit_{};
        std::wstring identity_;
        bool active_=false,completed_=false,enabled_=false,hover_=false,pressed_=false;
        Clock::time_point start_{},lastPaint_{};
    };
}
