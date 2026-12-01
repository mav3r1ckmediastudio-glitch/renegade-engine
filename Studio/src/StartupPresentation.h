#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <cstring>

namespace renegade::studio::startup
{
    inline double Ease(double t) noexcept
    {
        t=std::clamp(t,0.0,1.0);return t*t*(3.0-2.0*t);
    }
    inline RECT Fit(int w,int h,int sw=1920,int sh=1080) noexcept
    {
        const double scale=std::min(double(w)/sw,double(h)/sh);
        const int iw=std::max(1,int(sw*scale+.5)),ih=std::max(1,int(sh*scale+.5));
        return { (w-iw)/2,(h-ih)/2,(w-iw)/2+iw,(h-ih)/2+ih };
    }
    inline RECT Region(const RECT& r,double x,double y,double w,double h) noexcept
    {
        const double iw=r.right-r.left,ih=r.bottom-r.top;
        return {r.left+LONG(x*iw+.5),r.top+LONG(y*ih+.5),
            r.left+LONG((x+w)*iw+.5),r.top+LONG((y+h)*ih+.5)};
    }
    inline COLORREF Fade(COLORREF c,double a) noexcept
    {
        auto blend=[a](int x){return int(3+(x-3)*a+.5);};
        return RGB(blend(GetRValue(c)),blend(GetGValue(c)),blend(GetBValue(c)));
    }
    struct Surface final
    {
        HDC dc=nullptr; HBITMAP bitmap=nullptr; HGDIOBJ old=nullptr;
        std::uint32_t* pixels=nullptr; int w=0,h=0;
        Surface()=default; ~Surface(){Reset();}
        Surface(const Surface&)=delete; Surface& operator=(const Surface&)=delete;
        void Reset() noexcept
        {
            if(dc&&old)SelectObject(dc,old);
            if(bitmap)DeleteObject(bitmap);
            if(dc)DeleteDC(dc);
            dc=nullptr;bitmap=nullptr;old=nullptr;pixels=nullptr;w=h=0;
        }
        bool Ensure(int width,int height) noexcept
        {
            if(dc&&width==w&&height==h)return true;
            Reset();
            if(width<=0||height<=0)return false;
            dc=CreateCompatibleDC(nullptr);if(!dc)return false;
            BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
            info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            info.bmiHeader.biCompression=BI_RGB;
            void* data=nullptr;
            bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
            if(!bitmap||!data){Reset();return false;}
            old=SelectObject(dc,bitmap);pixels=static_cast<std::uint32_t*>(data);
            w=width;h=height;return true;
        }
        void CopyFrom(const Surface& src) noexcept
        {
            if(w==src.w&&h==src.h&&pixels&&src.pixels)
            {GdiFlush();std::memcpy(pixels,src.pixels,std::size_t(w)*h*4);}
        }
    };
    struct Plate final
    {
        HBITMAP bitmap=nullptr;int w=0,h=0;
        ~Plate(){Reset();}
        Plate()=default;Plate(const Plate&)=delete;Plate& operator=(const Plate&)=delete;
        void Reset() noexcept{if(bitmap)DeleteObject(bitmap);bitmap=nullptr;w=h=0;}
        bool Load(const std::wstring& path)
        {
            Reset();
            bitmap=static_cast<HBITMAP>(LoadImageW(nullptr,path.c_str(),IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION));
            BITMAP b{};
            if(!bitmap||GetObjectW(bitmap,sizeof(b),&b)!=sizeof(b)||b.bmWidth<=0||b.bmHeight<=0)
            {Reset();return false;}
            w=b.bmWidth;h=b.bmHeight;return true;
        }
        RECT Draw(Surface& target) const
        {
            const RECT fit=Fit(target.w,target.h,w?w:1920,h?h:1080);
            RECT full{0,0,target.w,target.h};FillRect(target.dc,&full,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            if(bitmap)
            {
                HDC source=CreateCompatibleDC(target.dc);
                if(source)
                {
                    auto old=SelectObject(source,bitmap);
                    SetStretchBltMode(target.dc,HALFTONE);SetBrushOrgEx(target.dc,0,0,nullptr);
                    StretchBlt(target.dc,fit.left,fit.top,fit.right-fit.left,fit.bottom-fit.top,source,0,0,w,h,SRCCOPY);
                    SelectObject(source,old);DeleteDC(source);
                }
            }
            GdiFlush();return fit;
        }
    };
    inline unsigned ScaleChannel(unsigned c,unsigned a){return (c*a+127)/255;}
    inline std::uint32_t Premultiply(std::uint32_t p,unsigned a)
    {
        return (a<<24)|(ScaleChannel((p>>16)&255,a)<<16)|(ScaleChannel((p>>8)&255,a)<<8)|ScaleChannel(p&255,a);
    }
    inline std::uint32_t Over(std::uint32_t fg,std::uint32_t bg)
    {
        const unsigned a=255-(fg>>24);
        return (((fg>>24)+ScaleChannel(bg>>24,a))<<24)
            |((((fg>>16)&255)+ScaleChannel((bg>>16)&255,a))<<16)
            |((((fg>>8)&255)+ScaleChannel((bg>>8)&255,a))<<8)
            |((fg&255)+ScaleChannel(bg&255,a));
    }
    // Feather only the bottom baked completion bar/text, not the collar or the HUD.
    inline void ClearBakedStatus(Surface& s,const RECT& fit,double amount)
    {
        if(amount<=0)return;
        GdiFlush();
        const double h=fit.bottom-fit.top;
        const RECT core=Region(fit,.369,.884,.262,.071);
        const int feather=std::max(2,int(h*.017));
        for(int y=std::max(0,int(core.top)-feather);y<std::min(s.h,int(core.bottom)+feather);++y)
        for(int x=std::max(0,int(core.left)-feather);x<std::min(s.w,int(core.right)+feather);++x)
        {
            const double d=std::max({0.0,double(core.left-x),double(x-core.right),double(core.top-y),double(y-core.bottom)});
            const unsigned a=unsigned(255*amount*(1-Ease(d/feather))+.5);
            auto& p=s.pixels[std::size_t(y)*s.w+x];
            p=Over(Premultiply(0x00010303,a),0xff000000u|(p&0xffffff));
        }
    }
    inline HFONT Font(int px,int weight,const wchar_t* name=L"Segoe UI")
    {
        return CreateFontW(-std::max(7,px),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,FF_DONTCARE,name);
    }
    inline void Text(HDC dc,RECT r,const std::wstring& value,int px,int weight,COLORREF color,const wchar_t* family=L"Segoe UI")
    {
        HFONT font=Font(px,weight,family);if(!font)return;
        HGDIOBJ old=SelectObject(dc,font);SIZE extent{};
        GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&extent);
        const int available=std::max(1,int(r.right-r.left)-6);
        if(extent.cx>available)
        {
            SelectObject(dc,old);DeleteObject(font);
            font=Font(std::max(7,int(double(px)*available/extent.cx)),weight,family);
            if(!font)return;old=SelectObject(dc,font);
        }
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
        DrawTextW(dc,value.c_str(),int(value.size()),&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        SelectObject(dc,old);DeleteObject(font);
    }
    inline RECT EnterButton(const RECT& fit)
    {
        return Region(fit,.422,.931,.156,.047);
    }
    inline void DrawWelcome(Surface& out,const RECT& fit,const std::wstring& name,double t,bool hover,bool down,bool enabled)
    {
        const int h=fit.bottom-fit.top;
        const double a=Ease(t);
        if(a<=0)return;
        ClearBakedStatus(out,fit,a);
        Text(out.dc,Region(fit,.295,.826,.41,.047),L"WELCOME, "+name,std::max(10,int(h*.041)),FW_SEMIBOLD,Fade(RGB(238,241,243),a));
        Text(out.dc,Region(fit,.30,.879,.40,.027),L"RENEGADE  //  IDENTITY ACCEPTED",std::max(8,int(h*.014)),FW_MEDIUM,Fade(RGB(161,226,182),a),L"Consolas");
        const RECT b=EnterButton(fit);
        HBRUSH brush=CreateSolidBrush(Fade(down?RGB(34,20,12):hover?RGB(73,43,24):RGB(40,27,18),a));
        HPEN pen=CreatePen(PS_SOLID,std::max(1,h/720),Fade(enabled?RGB(233,139,50):RGB(150,101,59),a));
        HGDIOBJ ob=SelectObject(out.dc,brush),op=SelectObject(out.dc,pen);
        RoundRect(out.dc,b.left,b.top,b.right,b.bottom,std::max(3,h/95),std::max(3,h/95));
        SelectObject(out.dc,op);SelectObject(out.dc,ob);DeleteObject(pen);DeleteObject(brush);
        Text(out.dc,b,L"ENTER HUB  \x2192",std::max(8,int(h*.018)),FW_BOLD,Fade(RGB(248,235,222),a));
        GdiFlush();
    }
    // Source matte is measured from V5.12's orthographic Blender camera:
    // diameter 5.92 / view width 12.8, centre y=.4375 of image height.
    inline constexpr double IrisRadiusX=5.92/12.8/2.0;
    inline constexpr double IrisCenterY=.4375;
    inline void CompositeIris(Surface& out,const Surface& source,const RECT& fit,double displacement,unsigned opacity)
    {
        if(!opacity)return;
        const double radius=(fit.right-fit.left)*IrisRadiusX;
        const double cx=(fit.left+fit.right)*.5,cy=fit.top+(fit.bottom-fit.top)*IrisCenterY;
        const int split=int(cx);
        const int top=std::max(0,int(std::floor(cy-radius-1))),bottom=std::min(source.h,int(std::ceil(cy+radius+1)));
        const int travel=int(displacement+.5);
        for(int y=top;y<bottom;++y)
        {
            const double dy=y+.5-cy;
            if(std::abs(dy)>radius+.5)continue;
            const double span=std::sqrt(std::max(0.0,(radius+.5)*(radius+.5)-dy*dy));
            const int x0=std::max(0,int(std::floor(cx-span))),x1=std::min(source.w,int(std::ceil(cx+span)));
            for(int x=x0;x<x1;++x)
            {
                const int dx=x+(x<split?-travel:travel);
                if(dx<0||dx>=out.w)continue;
                const double d=std::hypot(x+.5-cx,dy);
                const unsigned a=unsigned(opacity*std::clamp(radius+.5-d,0.0,1.0)+.5);
                if(!a)continue;
                const auto fg=Premultiply(source.pixels[std::size_t(y)*source.w+x],a);
                auto& bg=out.pixels[std::size_t(y)*out.w+dx];
                bg=Over(fg,bg);
            }
        }
    }

    // The clean plate supplies the moving metal; the personalized welcome is
    // a separate fading foreground. It must never become part of the iris matte.
    inline bool ComposeIrisTransition(Surface& out,const Surface& iris,
        const Surface& welcome,const RECT& fit,double elapsedMilliseconds)
    {
        if(&out==&iris||&out==&welcome||!iris.pixels||!welcome.pixels||
            iris.w!=welcome.w||iris.h!=welcome.h||!out.Ensure(iris.w,iris.h))return false;
        GdiFlush();
        const double plateFade=Ease((elapsedMilliseconds-45)/270);
        const double motion=Ease((elapsedMilliseconds-300)/865);
        const unsigned alpha=unsigned(255*(1-plateFade)+.5);
        const std::size_t count=std::size_t(out.w)*out.h;
        // Alpha 1 retains mouse ownership over the live Hub until completion.
        std::fill_n(out.pixels,count,0x01000000u);
        if(elapsedMilliseconds>45)
        {
            const double centre=(fit.left+fit.right)*.5;
            const double travel=(std::max(centre,out.w-centre)+2)*motion;
            const unsigned opacity=unsigned(255*(1-Ease((elapsedMilliseconds-1000)/175))+.5);
            CompositeIris(out,iris,fit,travel,opacity);
        }
        // Keeping the welcome above the metal also prevents the circular matte
        // from cutting away its upper text as soon as the background fades.
        if(alpha==255)
            for(std::size_t i=0;i<count;++i)out.pixels[i]=0xff000000u|(welcome.pixels[i]&0xffffffu);
        else if(alpha)
            for(std::size_t i=0;i<count;++i)
                out.pixels[i]=Over(Premultiply(welcome.pixels[i],alpha),out.pixels[i]);
        return true;
    }
}
