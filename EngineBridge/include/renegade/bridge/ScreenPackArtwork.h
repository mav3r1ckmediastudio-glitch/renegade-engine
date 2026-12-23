#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <string>

namespace renegade::bridge
{
    // A portable family keeps regular PNG paths in the existing screen format.
    // The last directory records the four logical borders in left/top/right/bottom
    // order. Prefixes can change when the portable UI library remaps a project.
    struct ScreenPackArtwork
    {
        std::array<int,4> edges{};
        std::string folder;
        bool button = false;
        bool IsSliced() const { return edges != std::array<int,4>{}; }
        std::string Texture(const std::string& state, bool hd=false) const
        {
            return folder + state + (hd ? "@2x.png" : ".png");
        }
        static bool Parse(const std::string& path, ScreenPackArtwork& out)
        {
            if (path.find("/UI/") == std::string::npos ||
                path.find("/GenreUI/v1/") == std::string::npos) return false;
            const auto last = path.rfind('/');
            const auto first = path.rfind('/',last-1);
            if (first==std::string::npos || last-first<9 || path[first+2]!='-') return false;
            const auto kind = path[first+1];
            if (kind!='b' && kind!='i') return false;
            ScreenPackArtwork next;
            const char* at = path.data()+first+3;
            const char* end = path.data()+last;
            for (int i=0;i<4;++i)
            {
                if (at>=end) return false;
                const auto result=std::from_chars(at,end,next.edges[i]);
                if (result.ec!=std::errc{} || next.edges[i]<0 || next.edges[i]>8192) return false;
                at=result.ptr;
                if (i==3 ? at!=end : (at>=end || *at++!='-')) return false;
            }
            next.button=kind=='b';
            next.folder=path.substr(0,last+1);
            const auto file=path.substr(last+1);
            if (file!="normal.png" && !(next.button && (file=="hover.png" ||
                file=="pressed.png" || file=="disabled.png" || file=="focus.png"))) return false;
            out=std::move(next);
            return true;
        }
        static std::string High(const std::string& png)
        {
            return png.substr(0,png.size()-4)+"@2x.png";
        }
    };

    // Collapse the centre first on tiny controls. Opposite corners never overlap.
    inline std::array<float,4> ScreenSliceAxis(float extent,float start,float finish)
    {
        const float fit = start+finish>extent ? extent/(start+finish) : 1.0f;
        return {0.0f,start*fit,std::max(start*fit,extent-finish*fit),extent};
    }
}
