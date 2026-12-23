// Included by RenegadeScreenEditorWorkspace.cpp alongside its canvas drawing helpers.
namespace renegade::studio
{
    void RenegadeScreenEditorWorkspace::OpenPacks()
    {
        if (!session_ || !session_->IsLoaded()) return;
        auto& p=packs_;
        if (p.project!=session_->ProjectId()) {p.project=session_->ProjectId();p.undo={};}
        p.Close();
        p.open=true;
        p.Choose(p.theme);
        p.Refresh({width_,height_});
    }

    void RenegadeScreenEditorWorkspace::AddPackItem(const XMFLOAT4* at)
    {
        auto& p=packs_;
        const auto* item=p.Current();
        if (!item || !p.Image(*item)) {p.message="Choose an available item.";return;}
        const auto& doc=session_->Document();
        const auto& size=p.Image(*item)->GetDesc();
        float w=float(size.width),h=float(size.height);
        const float fit=std::min({1.f,doc.designWidth/w,doc.designHeight/h});
        w*=fit;h*=fit;
        float cx=doc.designWidth*.5f,cy=doc.designHeight*.5f;
        if (at)
        {
            auto view=PreviewViewport();
            if (!Contains(PreviewBounds(),*at) || !Contains(view,*at) || Contains(MinimapBounds(),*at))
            {p.message="Release over the design canvas to add this item.";return;}
            cx=(at->x-view.x)*doc.designWidth/view.width;
            cy=(at->y-view.y)*doc.designHeight/view.height;
        }
        bridge::ScreenRect rect{std::clamp(cx-w*.5f,0.f,std::max(0.f,doc.designWidth-w)),
            std::clamp(cy-h*.5f,0.f,std::max(0.f,doc.designHeight-h)),w,h};
        if (at && gridSnapEnabled_ && !wi::input::Down(wi::input::KEYBOARD_BUTTON_ALT) &&
            !wi::input::Down(wi::input::KEYBOARD_BUTTON_ALTGR))
            rect=SnapScreenGridRect(rect,ScreenGridGesture::Move,float(gridSpacing_),doc.designWidth,doc.designHeight);
        bridge::StableId id;
        if (!bridge::ScreenPackLibrary::Add(gridProjectRoot_,*session_,*item,rect,id,p.message)) return;
        const auto name=item->name;
        p.Close();
        SelectWidget(id);
        RefreshAfterMutation(name+" added. Drag to move or resize.");
    }

    void RenegadeScreenEditorWorkspace::PreviewPack(bridge::ScreenPackScope scope)
    {
        auto& p=packs_;
        if (scope==bridge::ScreenPackScope::Project && !SavePendingBeforeNavigation())
        {p.message="Save pending edits before previewing a project theme.";return;}
        if (!bridge::ScreenPackLibrary::Preview(gridProjectRoot_,*session_,p.Current(),scope,
                selectedWidgetId_,p.plan,p.message,&p.items)) return;
        p.reviewing=true;p.ready=false;p.review=0;
        if (documentChanged_) documentChanged_();
    }

    void RenegadeScreenEditorWorkspace::UpdatePacks(const XMFLOAT4& point,bool click,bool held,bool esc)
    {
        using Scope=bridge::ScreenPackScope;
        auto& p=packs_;
        const ScreenPackBrowser::Layout l(width_,height_);
        if (l.capacity!=p.capacity && !p.reviewing) p.Refresh(l);
        auto hit=[&](bridge::ScreenRect box){return click && Contains(box,point);};
        if (p.reviewing)
        {
            if (esc || hit({width_-250,15,102,34}))
            {
                p.reviewing=p.ready=false;p.plan={};p.message.clear();
                if (documentChanged_) documentChanged_();
                return;
            }
            if (p.plan.changes.size()>1)
            {
                for (int i=0;i<2;++i) if (hit({width_-345+i*40,15,35,34}))
                {
                    p.review=(p.review+(i?1:-1)+int(p.plan.changes.size()))%int(p.plan.changes.size());
                    p.ready=false;p.message.clear();
                    if (documentChanged_) documentChanged_();
                    return;
                }
            }
            if (hit({width_-138,15,120,34}) && p.ready)
            {
                if (!bridge::ScreenPackLibrary::Apply(*session_,p.plan,p.message)) return;
                if (p.plan.scope==Scope::Project)
                {
                    p.undo=std::move(p.plan);
                    timeline_.Reset(session_->UndoCount(),session_->RedoCount(),session_->HistoryMutation());
                }
                p.Close();
                RefreshAfterMutation("Theme applied. Screen actions and layout preserved.");
            }
            return;
        }
        if (esc || hit(l.Close()))
        {
            if (p.dragging) {p.dragging=p.pending=false;return;}
            p.Close();return;
        }
        if (p.pending)
        {
            if (std::abs(p.press.x-point.x)+std::abs(p.press.y-point.y)>6) p.dragging=true;
            if (!held)
            {
                const bool drop=p.dragging;
                p.pending=p.dragging=false;
                if (drop) AddPackItem(&point);
            }
            return;
        }
        for (int i=0;i<6;++i) if (hit(l.Tab(i)))
        {
            p.Choose(i);p.Refresh(l);return;
        }
        if (!p.undo.changes.empty() && hit(l.Undo()))
        {
            if (!bridge::ScreenPackLibrary::UndoProject(*session_,p.undo,p.message)) return;
            p.undo={};p.Close();
            timeline_.Reset(session_->UndoCount(),session_->RedoCount(),session_->HistoryMutation());
            RefreshAfterMutation("Previous project appearance restored.");return;
        }
        if (p.theme==5)
        {
            if (hit(l.Action(3)) && p.custom) {p.Close();p.custom();}
            return;
        }
        if (p.theme!=0)
        {
            for (int i=0;i<9;++i) if (hit(l.Group(i)))
            {p.Filter(i);p.Refresh(l);return;}
            const int step=(point.z<0 || hit(l.Page(1)))?1:(point.z>0 || hit(l.Page(0)))?-1:0;
            if (step)
            {
                p.page=std::clamp(p.page+step,0,p.Pages(l.capacity)-1);
                p.Refresh(l);return;
            }
            for (int i=0;i<l.capacity && p.page*l.capacity+i<int(p.matching.size());++i)
                if (hit(l.Tile(i)))
                {
                    p.pick=p.matching[p.page*l.capacity+i];p.state=0;p.press=point;p.pending=true;
                    p.message.clear();p.Refresh(l);return;
                }
            if (!p.Current()) return;
            if (p.Current()->art.button) for (int i=0;i<6;++i)
                if (hit(l.State(i))) {p.state=i;return;}
            if (hit(l.Action(0))) {AddPackItem(nullptr);return;}
        }
        if (hit(l.Action(1))) PreviewPack(Scope::Selection);
        else if (!p.theme || (p.Current() && p.Current()->art.button))
        {
            if (hit(l.Action(2))) PreviewPack(Scope::Screen);
            if (hit(l.Action(3))) PreviewPack(Scope::Project);
        }
    }

    void RenegadeScreenEditorWorkspace::DrawPacks(wi::graphics::CommandList cmd)const
    {
        using Box=bridge::ScreenRect;
        const auto& p=packs_;
        const auto mouse=wi::input::GetPointer();
        const ScreenPackBrowser::Layout l(width_,height_);
        const auto shorten=[](std::string label,float space){
            const size_t limit=size_t(std::max(4.f,space/7.3f));
            if (label.size()>limit) label=label.substr(0,limit-3)+"...";
            return label;
        };
        auto button=[&](Box area,const std::string& text,bool active=false,bool enabled=true)
        {
            const bool hot=enabled && Contains(area,mouse);
            Rect(area.x,area.y,area.width,area.height,hot?wi::Color(62,63,70):Raised,cmd);
            Outline(area.x,area.y,area.width,area.height,(active||hot)?Cyan:Border,1,cmd);
            const int size=std::clamp(int((area.width-10)/(.56f*std::max<size_t>(text.size(),1))),9,13);
            wi::font::Params params(area.x+area.width*.5f,area.y+area.height*.5f,size,
                wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,!enabled?Muted:active?Cyan:Text,wi::Color::Transparent());
            params.bolden=.1f;
            wi::font::Draw(text,params,cmd);
        };
        auto image=[&](const bridge::ScreenPackItem& item,Box area,int state)
        {
            const auto* tex=p.Image(item,state);
            if (!tex) return;
            const auto& desc=tex->GetDesc();
            const auto fit=bridge::FitScreenImage(area,float(desc.width),float(desc.height),bridge::ScreenImageFit::Contain);
            wi::image::Params params(fit.x,fit.y,fit.width,fit.height,wi::Color::White());
            params.blendFlag=wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(tex,params,cmd);
        };
        const auto* current=p.Current();
        if (p.dragging && current)
        {
            const auto v=PreviewBounds();
            Outline(v.x,v.y,v.width,v.height,Cyan,2,cmd);
            image(*current,{mouse.x-70,mouse.y-38,140,76},0);
            Rect(0,0,width_,52,Background,cmd);
            Label("Drop on the canvas     /     Alt bypasses grid snapping     /     Esc cancels",24,16,15,Text,cmd);
            return;
        }
        if (p.reviewing)
        {
            const auto& doc=p.plan.changes[p.review].preview;
            const auto total=std::to_string(p.plan.changes.size());
            const auto title=std::filesystem::u8path(doc.envelope.pathHint).stem().generic_u8string();
            Rect(0,0,width_,64,Background,cmd);
            Label("THEME PREVIEW    /    "+std::string(p.Themes[p.theme])+"    /    "+shorten(title,width_-770),18,9,15,Text,cmd);
            Label(shorten(p.message.empty()?std::to_string(p.review+1)+" of "+total+" screens     /     "+
                std::to_string(p.plan.controls)+" controls in total     /     Review before applying":p.message,width_-390),
                18,35,13,p.message.empty()?Muted:Cyan,cmd);
            if (p.plan.changes.size()>1)
            {
                button({width_-345,15,35,34},"<");
                button({width_-305,15,35,34},">");
            }
            button({width_-250,15,102,34},"Back");
            button({width_-138,15,120,34},p.plan.scope==bridge::ScreenPackScope::Project?"Apply to project":"Apply",true,p.ready);
            return;
        }
        Rect(0,0,width_,height_,wi::Color(0,0,0,163),cmd);
        Rect(l.x,l.y,l.w,l.h,Surface,cmd);
        Outline(l.x,l.y,l.w,l.h,Border,1,cmd);
        Label("Themes & elements",l.x+18,l.y+13,20,Text,cmd);
        button(l.Close(),"X");
        for (int i=0;i<6;++i) button(l.Tab(i),p.Themes[i],i==p.theme);
        const float rx=l.x+l.w-l.side+11;
        const auto bottom=l.y+l.h;
        Rect(l.x+16,l.y+106,l.w-32,1,Border,cmd);
        if (p.theme==0 || p.theme==5)
        {
            Label(p.theme?"Custom theme":"Default appearance",l.x+26,l.gy+18,18,Text,cmd);
            Label(p.theme?"Choose another project screen as the source of your styles.":
                "Restore the built-in style on themed buttons and toggles.",l.x+26,l.gy+60,14,Muted,cmd);
            Label(p.theme?"Choose which colours, fonts, images and animations to inherit.":
                "Keep text, actions, layout and custom artwork.",l.x+26,l.gy+86,14,Muted,cmd);
            if (p.theme) button(l.Action(3),"Choose project theme",true);
        }
        else
        {
            for (int i=0;i<9;++i) button(l.Group(i),p.Groups[i],p.group==i);
            for (int i=0;i<l.capacity && p.page*l.capacity+i<int(p.matching.size());++i)
            {
                const int id=p.matching[p.page*l.capacity+i];
                const auto& entry=p.items[id];
                auto area=l.Tile(i);
                const bool hot=Contains(area,mouse);
                Rect(area.x,area.y,area.width,area.height,hot?Raised:Background,cmd);
                Outline(area.x,area.y,area.width,area.height,id==p.pick||hot?Cyan:Border,1,cmd);
                image(entry,{area.x+10,area.y+11,area.width-20,area.height-46},
                    hot && entry.art.button && id==p.pick?1:0);
                Label(shorten(entry.name,area.width-16),area.x+9,area.y+area.height-26,12,id==p.pick?Cyan:Text,cmd);
            }
            Label(std::to_string(p.matching.size())+" items    /    "+std::to_string(p.page+1)+" of "+
                std::to_string(p.Pages(l.capacity)),l.gx,bottom-72,12,Muted,cmd);
            button(l.Page(0),"<",false,p.page>0);
            button(l.Page(1),">",false,p.page+1<p.Pages(l.capacity));
            Rect(rx-13,l.gy,1,l.h-176,Border,cmd);
            if (current)
            {
                Label(shorten(current->name,l.side-27),rx,l.gy,15,Text,cmd);
                Box demo{rx,l.gy+29,l.side-30,94};
                Rect(demo.x,demo.y,demo.width,demo.height,Background,cmd);
                const int state=current->art.button && Contains(demo,mouse)?
                    (wi::input::Down(wi::input::MOUSE_BUTTON_LEFT)?2:1):p.state;
                image(*current,{rx+9,demo.y+8,demo.width-18,demo.height-16},state);
                if (current->art.button)
                {
                    for (int i=0;i<6;++i) button(l.State(i),p.States[i],state==i);
                    if (l.h>562) Label("Includes hover and click sounds",rx,l.gy+210,12,Muted,cmd);
                    if (l.h>586) Label("1x and 2x artwork   /   Nine-slice",rx,l.gy+232,12,Muted,cmd);
                }
                else
                    Label(current->art.IsSliced()?"Resizable frame   /   Nine-slice":"Image   /   Automatic resolution",rx,l.gy+140,12,Muted,cmd);
                button(l.Action(0),current->art.button?"Add button":"Add image",true);
            }
        }
        if (!p.theme || current)
        {
            button(l.Action(1),"Preview on selection");
            if (!current || current->art.button)
            {
                button(l.Action(2),"Preview on this screen");
                button(l.Action(3),"Preview across project");
            }
        }
        if (!p.undo.changes.empty()) button(l.Undo(),"Undo project theme");
        Rect(l.x+16,bottom-42,l.w-32,1,Border,cmd);
        const auto hint=p.theme==5?"Open the theme settings to customise how this screen inherits its style.":
            p.theme==0?"Restores buttons and toggles. Placed images stay on the canvas.":
            "Drag to the canvas or preview a theme. Matching pack images follow the theme. Custom art stays in place.";
        Label(shorten(p.message.empty()?hint:p.message,
            l.w-50),l.x+18,bottom-31,13,p.message.empty()?Muted:Cyan,cmd);
    }
}
