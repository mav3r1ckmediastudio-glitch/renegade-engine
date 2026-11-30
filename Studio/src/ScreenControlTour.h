#pragma once
#include <WickedEngine.h>
#include <algorithm>
#include <string>
#include <vector>

namespace renegade::studio
{
class ScreenControlTour
{
public:
    // A modal clips scrolling controls; a canvas tour may also spotlight a live region.
    struct Surface {
        const wi::gui::Window* modal = nullptr;
        XMFLOAT4 region{};
        bool cardBeside = false;
        Surface() = default;
        Surface(const wi::gui::Window& window) : modal(&window) {}
        Surface(XMFLOAT4 bounds) : region(bounds) {}
    };
    struct Step {
        const wi::gui::Widget* first;
        const wi::gui::Widget* last;
        const char* heading;
        const char* instruction;
        const char* detail;
        float extraRight = 0;
        bool footer = false;
    };
    void Start(std::vector<Step> steps) { steps_ = std::move(steps); index_ = 0; swallow_ = true; }
    size_t Index() const { return index_; }
    bool Last() const { return Active() && index_+1==steps_.size(); }
    void Stop() { steps_.clear(); }
    bool Active() const { return !steps_.empty(); }

    bool Consume(const wi::Canvas& canvas,const Surface& surface, bool allowNext = true)
    {
        if (!Active()) return false;
        const bool down = wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
        if (swallow_) {
            swallow_ = down;
            return true;
        }
        if (!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT)) return false;
        const auto mouse = wi::input::GetPointer();
        const auto layout = Layout(canvas,surface);
        if (layout.card.Contains(mouse.x,mouse.y)) {
            if (layout.exit.Contains(mouse.x,mouse.y)) Stop();
            else if (index_ && layout.back.Contains(mouse.x,mouse.y)) --index_;
            else if (allowNext && index_+1<steps_.size() && layout.next.Contains(mouse.x,mouse.y)) ++index_;
        } else if (layout.target.Contains(mouse.x,mouse.y)) return false;
        swallow_ = true;
        return true;
    }

    void Render(const wi::Canvas& canvas,const Surface& surface,wi::graphics::CommandList cmd, bool allowNext = true) const
    {
        if (!Active()) return;
        wi::graphics::Rect full{0,0,long(canvas.GetPhysicalWidth()),long(canvas.GetPhysicalHeight())};
        wi::graphics::GetDevice()->BindScissorRects(1,&full,cmd);
        const float w=float(canvas.GetLogicalWidth()), h=float(canvas.GetLogicalHeight());
        const auto layout=Layout(canvas,surface);
        const auto t=layout.target, c=layout.card;
        const wi::Color shade(20,21,23,205), orange(255,147,61,255), white(246,246,246,255);
        Rect({0,0,w,t.y},shade,cmd);
        Rect({0,t.y,t.x,t.h},shade,cmd);
        Rect({t.x+t.w,t.y,w-t.x-t.w,t.h},shade,cmd);
        Rect({0,t.y+t.h,w,h-t.y-t.h},shade,cmd);
        if (t.w>0 && t.h>0) {
            Rect({t.x,t.y,t.w,3},orange,cmd); Rect({t.x,t.y+t.h-3,t.w,3},orange,cmd);
            Rect({t.x,t.y,3,t.h},orange,cmd); Rect({t.x+t.w-3,t.y,3,t.h},orange,cmd);
        }
        Rect(c,wi::Color(29,31,35,255),cmd); Rect({c.x,c.y,c.w,3},orange,cmd);
        const auto& s=steps_[index_];
        Text((steps_.size()>1 ? std::to_string(index_+1)+" / "+std::to_string(steps_.size())+"   " : std::string{})+s.heading,c.x+14,c.y+10,18,orange,cmd);
        Text(s.instruction,c.x+14,c.y+40,15,white,cmd);
        Text(t.h>0 && t.w>0 ? s.detail : "Scroll the editor to reveal this control.",c.x+14,c.y+61,15,white,cmd);
        Button(layout.exit,"Exit guide",cmd);
        if(index_) Button(layout.back,"Back",cmd);
        if(index_+1<steps_.size()) Button(layout.next,"Next",cmd,allowNext);
    }
private:
    struct Box {
        float x,y,w,h;
        bool Contains(float px,float py) const {return px>=x && px<x+w && py>=y && py<y+h;}
    };
    struct Placement {Box target,card,exit,back,next;};
    Placement Layout(const wi::Canvas& canvas,const Surface& surface) const
    {
        const float w=float(canvas.GetLogicalWidth()), h=float(canvas.GetLogicalHeight());
        const auto& step=steps_[index_];
        Box t{surface.region.x,surface.region.y,surface.region.z,surface.region.w};
        if(step.first && step.last) {
            const auto a=step.first->GetPos(), b=step.last->GetPos();
            const auto as=step.first->GetSize(), bs=step.last->GetSize();
            const auto origin=surface.modal?surface.modal->GetPos():XMFLOAT2(0,0);
            const auto size=surface.modal?surface.modal->GetSize():XMFLOAT2(w,h);
            float left=std::clamp(std::min(a.x,b.x)-6,origin.x,origin.x+size.x);
            float right=std::clamp(std::max(a.x+as.x,b.x+bs.x)+6+step.extraRight,origin.x,origin.x+size.x);
            const float topLimit=origin.y+(!surface.modal||step.footer?0:38);
            const float bottomLimit=std::max(topLimit,origin.y+size.y-(!surface.modal||step.footer?0:76));
            float top=std::clamp(std::min(a.y,b.y)-5,topLimit,bottomLimit);
            float bottom=std::clamp(std::max(a.y+as.y,b.y+bs.y)+5,topLimit,bottomLimit);
            t={left,top,right-left,bottom-top};
        }
        const float cw=std::min(430.f,w-16), ch=126.f;
        float cy=t.y+t.h+10;
        if(cy+ch>h-8) cy=std::max(8.f,t.y-ch-10);
        Box c{std::clamp(t.x,8.f,std::max(8.f,w-cw-8)),cy,cw,ch};
        if (surface.cardBeside && t.x >= cw + 16.f) {
            c.x = t.x - cw - 8.f;
            c.y = std::clamp(t.y,8.f,std::max(8.f,h-ch-8.f));
        }
        return {t,c,{c.x+14,c.y+88,92,28},{c.x+c.w-158,c.y+88,66,28},{c.x+c.w-82,c.y+88,68,28}};
    }
    static void Rect(Box b,wi::Color col,wi::graphics::CommandList cmd) {
        if(b.w<=0 || b.h<=0) return;
        wi::image::Params p(b.x,b.y,b.w,b.h,col);p.blendFlag=wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr,p,cmd);
    }
    static void Text(const std::string& text,float x,float y,int size,wi::Color col,wi::graphics::CommandList cmd) {
        wi::font::Params p(x,y,size);p.color=col;wi::font::Draw(text,p,cmd);
    }
    static void Button(Box b,const char* name,wi::graphics::CommandList cmd,bool enabled=true) {
        Rect(b,wi::Color(69,72,76,255),cmd);Text(name,b.x+10,b.y+4,15,enabled ? wi::Color::White() : wi::Color(155,155,155,255),cmd);
    }
    std::vector<Step> steps_;
    size_t index_=0;
    bool swallow_=false;
};
}
