#pragma once
#include "HeightProfile.h"
#include "StudioButtonVisual.h"
#include "StudioTheme.h"
#include <cstdio>

namespace renegade::studio
{
    // The four numeric cells are horizontal scrub controls too. They allow
    // separate selection even when both ends of the plateau are a pixel apart.
    class InspectorProfile final : public wi::gui::Button
    {
        using Profile=ui::HeightProfile;
        int active_=-1;
        float anchor_=0;
        Profile start_{}, value_{};
        std::function<void(Profile)> commit_;
    public:
        void Init(const char* title, std::function<void(Profile)> commit)
        {
            Create(title);
            commit_=std::move(commit);
            SetTooltip("Drag a point or its value horizontally. Hold Shift for fine control. Escape cancels.");
            OnDragStart([this](const wi::gui::EventArgs& e)
            {
                if (!IsEnabled() || !IsVisible() || !value_.Valid()) return;
                const float x=e.clickPos.x-translation.x, y=e.clickPos.y-translation.y;
                int i=-1;
                if (y>=scale.y-25.f)
                    i=std::clamp(int(x*4/scale.x),0,3);
                else
                {
                    float best=15*15;
                    for (int j=0;j<4;++j)
                    {
                        const float dx=x-(9+(scale.x-18)*value_.points[j]);
                        const float dy=y-((j==0 || j==3) ? scale.y-33 : 29);
                        if (dx*dx+dy*dy<best) { i=j; best=dx*dx+dy*dy; }
                    }
                }
                active_=i;
                start_=value_;
                anchor_=e.clickPos.x;
            });
            OnDrag([this](const wi::gui::EventArgs& e)
            {
                if (active_<0) return;
                const float speed=wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ? .1f : 1.f;
                const float delta=(e.clickPos.x-anchor_)/std::max(1.f,scale.x-18)*speed;
                value_.Move(active_,value_.points[active_]+delta);
                anchor_=e.clickPos.x;
            });
            OnDragEnd([this](const wi::gui::EventArgs&)
            {
                if (active_<0) return;
                active_=-1;
                if (IsEnabled() && IsVisible() && value_.points!=start_.points) commit_(value_);
            });
        }
        void Cancel() { if (active_>=0) value_=start_; active_=-1; }
        void SetProfile(Profile p) { if (active_<0) value_=p; }
        void Update(const wi::Canvas& canvas, float dt) override
        {
            if (!IsVisible() || !IsEnabled() || wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE)) Cancel();
            wi::gui::Button::Update(canvas,dt);
        }
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible()) return;
            ApplyScissor(canvas,scissorRect,cmd);
            const float w=scale.x, h=scale.y, bottom=h-33, range=bottom-29;
            auto rect=[&](float x,float y,float width,float height,wi::Color c,float r=0.f)
            {
                if (width>0 && height>0) theme::ButtonRect(translation.x+x,translation.y+y,width,height,c,cmd,r);
            };
            auto text=[&](float x,float y,const std::string& s,wi::Color c)
            {
                wi::font::Params p(translation.x+x,translation.y+y,12,wi::font::WIFALIGN_LEFT,wi::font::WIFALIGN_CENTER,c);
                wi::font::Draw(s,p,cmd);
            };
            rect(0,0,w,h,theme::Idle,5);
            text(8,12,GetName(),theme::Text);
            if (!value_.Valid()) { text(8,45,"Custom profile outside range",theme::Muted); return; }
            for (int i=0;i<=4;i++) rect(9+i*(w-18)/4,25,1,bottom-24,theme::Control);
            for (int i=0;i<=2;i++) rect(9,29+range*i/2,w-18,1,theme::Control);
            const auto line=IsEnabled()?theme::Accent:theme::Border;
            float prev=bottom;
            for (int i=0;i<96;i++)
            {
                const float y=bottom-value_.Value((i+1)/96.f)*range;
                const float pitch=(w-18)/96;
                rect(9+i*pitch,y,pitch+.25f,bottom-y,IsEnabled()?theme::Selected:theme::Control);
                const float dy=y-prev;
                wi::image::Params segment(translation.x+9+i*pitch,translation.y+prev,
                    std::sqrt(pitch*pitch+dy*dy)+.5f,1.6f,line);
                segment.pivot={0,.5f};
                segment.rotation=std::atan2(dy,pitch);
                wi::image::Draw(nullptr,segment,cmd);
                prev=y;
            }
            for (int i=0;i<4;i++)
            {
                const float x=9+value_.points[i]*(w-18);
                const float y=(i==0 || i==3)?bottom:29;
                rect(x-4,y-4,8,8,line,4);
                rect(x-2,y-2,4,4,i==active_?theme::Text:theme::Idle,2);
                rect(2+i*w/4,h-23,w/4-4,21,i==active_?theme::Selected:theme::Panel,3);
                char number[16];
                std::snprintf(number,sizeof(number),"%.3f",value_.points[i]);
                text(6+i*w/4,h-12,number,i==active_?theme::AccentHover:theme::Text);
            }
        }
    };
}
