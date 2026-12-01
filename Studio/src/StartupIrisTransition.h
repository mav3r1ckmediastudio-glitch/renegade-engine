#pragma once
#include "StartupPresentation.h"
#include <chrono>

namespace renegade::studio
{
    // One per-pixel-alpha compositing surface, clipped to the Studio client.
    // The real Project Hub renders underneath; no browser or Hub screenshot.
    class StartupIrisTransition final
    {
        using Clock=std::chrono::steady_clock;
    public:
        StartupIrisTransition()=default;
        ~StartupIrisTransition(){Shutdown();}
        StartupIrisTransition(const StartupIrisTransition&)=delete;
        StartupIrisTransition& operator=(const StartupIrisTransition&)=delete;
        [[nodiscard]] bool Start(HWND parent,const std::wstring& path,const std::wstring& name=L"")
        {
            Shutdown();
            if(!IsWindow(parent)||!plate_.Load(path)||!Register())return false;
            parent_=parent;name_=name;
            window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,ClassName,L"",WS_POPUP,
                0,0,1,1,parent_,nullptr,GetModuleHandleW(nullptr),this);
            if(!window_){Shutdown();return false;}
            start_=Clock::now();active_=true;completed_=false;
            if(!Present(0)){Shutdown();return false;}
            if(IsWindowVisible(window_))
                SetWindowPos(window_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            return true;
        }
        void Pump()
        {
            if(!active_)return;
            if(!IsWindow(parent_)){Cancel();return;}
            const auto now=Clock::now();
            if(now-lastPresent_<std::chrono::milliseconds(15))return;
            const double ms=std::chrono::duration<double,std::milli>(now-start_).count();
            if(ms>=1180){Finish();return;}
            if(!Present(ms))Cancel();
        }
        void Resize()
        {
            if(!active_)return;
            const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start_).count();
            if(!Present(ms))Cancel();
        }
        void Shutdown()
        {
            active_=false;completed_=false;
            if(window_)DestroyWindow(window_);
            window_=parent_=nullptr;plate_.Reset();iris_.Reset();base_.Reset();frame_.Reset();name_.clear();fit_={};
        }
        [[nodiscard]] bool IsActive() const noexcept{return active_;}
        [[nodiscard]] bool IsCompleted() const noexcept{return completed_;}
        [[nodiscard]] bool HasBackgroundBitmap() const noexcept{return plate_.bitmap!=nullptr;}
    private:
        static constexpr wchar_t ClassName[]=L"RenegadeStartupIrisTransitionV512";
        static bool Register()
        {
            static const bool ready=[]{
                WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=GetModuleHandleW(nullptr);
                wc.lpfnWndProc=Proc;wc.lpszClassName=ClassName;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
                return RegisterClassExW(&wc)!=0||GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
            }();return ready;
        }
        static LRESULT CALLBACK Proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
        {
            auto self=reinterpret_cast<StartupIrisTransition*>(GetWindowLongPtrW(w,GWLP_USERDATA));
            if(msg==WM_NCCREATE)
            {
                self=static_cast<StartupIrisTransition*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
                SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            }
            if(msg==WM_NCDESTROY&&self)
            {
                self->window_=self->parent_=nullptr;
                self->active_=self->completed_=false;
                SetWindowLongPtrW(w,GWLP_USERDATA,0);
            }
            switch(msg)
            {
            case WM_MOUSEACTIVATE:return MA_NOACTIVATEANDEAT;
            case WM_NCHITTEST:return HTCLIENT;
            case WM_ERASEBKGND:return 1;
            case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_RBUTTONDOWN:case WM_RBUTTONUP:
            case WM_MOUSEMOVE:case WM_MOUSEWHEEL:return 0;
            default:return DefWindowProcW(w,msg,wp,lp);
            }
        }
        void Finish()
        {
            active_=false;completed_=true;if(window_)ShowWindow(window_,SW_HIDE);
        }
        void Cancel()
        {
            active_=false;completed_=false;if(window_)ShowWindow(window_,SW_HIDE);
        }
        bool Present(double ms)
        {
            lastPresent_=Clock::now();
            RECT c{};POINT origin{};
            if(!GetClientRect(parent_,&c)||!ClientToScreen(parent_,&origin))return false;
            if(IsIconic(parent_)||c.right<=0||c.bottom<=0){ShowWindow(window_,SW_HIDE);return true;}
            const int w=c.right,h=c.bottom;
            if(w!=base_.w||h!=base_.h)
            {
                if(!iris_.Ensure(w,h)||!base_.Ensure(w,h))return false;
                fit_=plate_.Draw(iris_);
                base_.CopyFrom(iris_);
                if(!name_.empty())startup::DrawWelcome(base_,fit_,name_,1,false,false,true);
                else startup::ClearBakedStatus(base_,fit_,1);
                GdiFlush();
            }
            if(!startup::ComposeIrisTransition(frame_,iris_,base_,fit_,ms))return false;
            SIZE size{w,h};POINT src{};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
            const BOOL ok=UpdateLayeredWindow(window_,nullptr,&origin,&size,frame_.dc,&src,0,&blend,ULW_ALPHA);
            if(ok&&!IsWindowVisible(window_))ShowWindow(window_,SW_SHOWNOACTIVATE);
            return ok!=FALSE;
        }
        HWND parent_=nullptr,window_=nullptr;
        startup::Plate plate_;
        startup::Surface iris_,base_,frame_;
        std::wstring name_;RECT fit_{};
        bool active_=false,completed_=false;
        Clock::time_point start_{},lastPresent_{};
    };
}
