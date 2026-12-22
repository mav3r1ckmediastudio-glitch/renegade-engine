#pragma once

#include "RenegadeStudioChrome.h"
#include "StudioTheme.h"
#include <array>
#include <vector>

namespace renegade::studio
{
    // Keep settings in a single draft while switching between small groups.
    // Coordinates are local to the scrolling body of StudioModalWindow.
    class NavigationPages
    {
        struct Caption { std::string text; float x, y; bool heading; };
        std::vector<Caption> captions_;

    public:
        std::array<RenegadeButton, 3> tabs;
        int current = 0;

        void Begin(int page, const std::vector<wi::gui::Widget*>& controls,
            wi::gui::Widget& save, wi::gui::Widget& cancel)
        {
            current = page;
            captions_.clear();
            for (auto* w : controls)
                if (w != &save && w != &cancel) w->SetVisible(false);
            for (int i = 0; i < int(tabs.size()); ++i)
            {
                auto& tab = tabs[i];
                tab.SetVisible(true);
                tab.SetAccentOutlineStyle(i == current);
            }
        }

        void Place(wi::gui::Widget& widget, float x, float y, float width, float height = 32)
        {
            widget.SetPos({x,y});
            widget.SetSize({width,height});
            widget.SetVisible(true);
        }

        void Title(const std::string& text, float x, float y)
        {
            captions_.push_back({text, x, y, true});
        }

        void Hint(const std::string& text, float x, float y)
        {
            captions_.push_back({text, x, y, false});
        }

        void Field(wi::gui::Widget& widget, const char* label, float x, float y, float width)
        {
            Hint(label, x, y);
            Place(widget, x, y + 21, width, 30);
        }

        void Draw(const XMFLOAT2& origin, wi::graphics::CommandList cmd) const
        {
            const auto x = origin.x, y = origin.y;
            theme::ButtonRect(x + 20, y + 64, 460, 456, theme::Panel, cmd, 6);
            theme::ButtonRect(x + 494, y + 64, 480, 456, theme::Idle, cmd, 6);
            for (const auto& caption : captions_)
            {
                wi::font::Params text(x + caption.x, y + caption.y, caption.heading ? 15 : 13);
                text.color = caption.heading ? theme::Text : theme::Muted;
                text.bolden = caption.heading ? .20f : .08f;
                wi::font::Draw(caption.text, text, cmd);
            }
        }
    };
}
