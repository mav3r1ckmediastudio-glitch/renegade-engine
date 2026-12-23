#pragma once
#include "renegade/bridge/ScreenPackLibrary.h"
#include <filesystem>
#include <array>
#include <map>
#include <WickedEngine.h>

namespace renegade::studio
{
    struct ScreenPackBrowser
    {
        using Rect=bridge::ScreenRect;
        using Scope=bridge::ScreenPackScope;
        inline static constexpr const char* Themes[]={
            "Default","Fantasy","Cyberpunk","Military","Unknown Signal Horror","Custom"};
        inline static constexpr const char* Groups[]={
            "Buttons","Panels & frames","Health & bars","Inventory","Icons",
            "Navigation","Input prompts","Loading","Decoration"};
        inline static constexpr const char* States[]={"normal","hover","pressed","selected","focus","disabled"};

        bool open=false, dragging=false, pending=false, reviewing=false, ready=false;
        int theme=1, group=0, state=0, page=0, pick=0, review=0, capacity=0;
        XMFLOAT4 press{};
        std::string message, project;
        std::vector<bridge::ScreenPackItem> items;
        std::map<int,std::vector<bridge::ScreenPackItem>> cached;
        std::vector<int> matching;
        std::map<std::string,wi::Resource> thumbnails;
        bridge::ScreenPackPlan plan,undo;
        std::function<void()> custom;

        struct Layout
        {
            float x,y,w,h,gx,gy,gw,side,cell,rh;
            int cols,rows,capacity;
            Layout(float width,float height)
            {
                w=std::min(1110.f,width-24);h=std::min(668.f,height-24);
                x=(width-w)*.5f;y=(height-h)*.5f;
                side=std::clamp(w*.25f,226.f,274.f);
                gx=x+174;gy=y+122;gw=w-200-side;
                cols=std::max(1,int(gw/136));rows=std::max(1,int((h-208)/103));
                cell=gw/cols;rh=(h-208)/rows;capacity=cols*rows;
            }
            Rect Tab(int i)const{return {x+18+i*(w-30)/6,y+53,(w-30)/6-6,40};}
            Rect Group(int i)const{return {x+15,gy+i*std::min(39.f,(h-198)/9),146,std::min(35.f,(h-198)/9-3)};}
            Rect Tile(int i)const{return {gx+(i%cols)*cell,gy+(i/cols)*rh,cell-8,rh-8};}
            Rect Page(int i)const{return {gx+gw-94+i*44,y+h-78,38,27};}
            Rect State(int i)const{return {x+w-side+10+i%3*(side-24)/3,gy+135+i/3*32,(side-24)/3-5,27};}
            Rect Action(int i)const{return {x+w-side+10,y+h-211+39*i,side-29,32};}
            Rect Close()const{return {x+w-54,y+10,36,30};}
            Rect Undo()const{return {x+16,y+h-79,146,28};}
        };
        void Close()
        {
            open=reviewing=ready=pending=dragging=false;
            thumbnails.clear();plan={};message.clear();cached.clear();items.clear();matching.clear();
        }
        int Pages(int n)const{return std::max(1,(int(matching.size())+n-1)/n);}
        void Filter(int category)
        {
            group=category;state=page=0;pick=-1;matching.clear();message.clear();
            for (int i=0;i<int(items.size());++i)
                if (items[i].category==Groups[group]) matching.push_back(i);
            if (!matching.empty()) pick=matching.front();
        }
        void Choose(int index)
        {
            if (!items.empty()) cached[theme]=std::move(items);
            theme=index;items.clear();thumbnails.clear();Filter(0);
            if (auto it=cached.find(index);it!=cached.end() && !it->second.empty())
            {
                items=std::move(it->second);
                Filter(0);
                return;
            }
            if (!index || index==5) return;
            auto root=std::filesystem::u8path(wi::helper::GetExecutablePath()).parent_path()/"Content/UI/GenrePacks";
            if (!bridge::ScreenPackLibrary::Scan(root.generic_u8string(),Themes[index],items,message)) return;
            Filter(0);
        }
        const bridge::ScreenPackItem* Current()const
        {
            return pick>=0 && pick<int(items.size())?&items[pick]:nullptr;
        }
        std::string Source(const bridge::ScreenPackItem& item,int variant=0)const
        {
            return item.files.at(item.art.Texture(States[variant]));
        }
        void Refresh(const Layout& l)
        {
            if (capacity && capacity!=l.capacity) page=page*capacity/l.capacity;
            capacity=l.capacity;
            page=std::min(page,Pages(l.capacity)-1);
            std::map<std::string,wi::Resource> visible;
            const auto request=[&](const std::string& source){
                auto old=thumbnails.find(source);
                visible.emplace(source,old==thumbnails.end()?wi::resourcemanager::Load(source):old->second);
            };
            for (int i=page*l.capacity;i<std::min(int(matching.size()),(page+1)*l.capacity);++i)
                request(Source(items[matching[i]]));
            if (const auto* item=Current())
            {
                request(Source(*item));
                if (item->art.button) for(int i=1;i<6;++i) request(Source(*item,i));
            }
            thumbnails.swap(visible);
        }
        const wi::graphics::Texture* Image(const bridge::ScreenPackItem& item,int variant=0)const
        {
            const auto it=thumbnails.find(Source(item,variant));
            return it!=thumbnails.end() && it->second.IsValid() && it->second.GetTexture().IsValid()
                ? &it->second.GetTexture() : nullptr;
        }
    };
}
