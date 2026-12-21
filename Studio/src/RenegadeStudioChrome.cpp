#include "RenegadeStudioChrome.h"
#include "StudioMaterialGallery.h"
#include "StudioButtonVisual.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <utility>

namespace
{
    constexpr std::array<int,6> popupItemCounts = {5,9,17,4,1,4};
    constexpr float TopBarHeight = 64.0f;
    constexpr float SceneTabsHeight = 34.0f;
    constexpr float BottomTabsHeight = 32.0f;
    struct DrawerTab { int id; const char* title; const char* icon; float width; };
    constexpr DrawerTab DrawerTabs[] = {
        {0, "Asset Browser", "assets", 124.f}, {4, "Materials", "render", 102.f},
        {1, "Console", "note", 83.f}, {2, "Output", "layers", 76.f},
        {3, "Diagnostics", "validate", 112.f}
    };
    constexpr float TabWidth(const DrawerTab& tab, float available)
    {
        return available >= 536.f ? tab.width : available >= 423.f ? tab.width - 22.f :
            std::max(1.f, (available - 34.f) / 5.f);
    }
    constexpr float StatusBarHeight = 28.0f;
    constexpr float PanelHeaderHeight = 43.0f;
    constexpr float HierarchyRowHeight = 28.0f;
    constexpr float AssetFolderRowHeight = 24.0f;
    constexpr float AssetCardWidth = 148.0f;
    constexpr float AssetCardHeight = 112.0f;
    constexpr float AssetCardGap = 10.0f;

    // The secondary size also drives the status text width estimate.
    constexpr int SceneChromeSmallTextSize = 12;
    constexpr int SceneChromeStandardTextSize = 13;
    constexpr int SceneHierarchyEntityTextSize = 14;

    std::size_t HierarchyRowCapacity(const float height) noexcept
    {
        const float searchY = TopBarHeight + PanelHeaderHeight + 10.0f;
        const float rowsTop = searchY + 42.0f;
        const float rowsBottom = height - StatusBarHeight - 8.0f;
        return static_cast<std::size_t>(std::max(
            1.0f,
            std::floor((rowsBottom - rowsTop) / HierarchyRowHeight)));
    }

    float HierarchyIndent(float width, int depth) noexcept
    {
        // Keep a useful name and disclosure target even on deeply nested assets.
        return std::min(14.f + std::max(0, depth) * 16.f, width - 136.f);
    }

    using HierarchyCategory =
        renegade::studio::RenegadeStudioChrome::HierarchyCategory;

    constexpr std::array<HierarchyCategory, 9> HierarchyCategoryOrder = {
        HierarchyCategory::Lights,
        HierarchyCategory::Models,
        HierarchyCategory::Characters,
        HierarchyCategory::Cameras,
        HierarchyCategory::Terrain,
        HierarchyCategory::Effects,
        HierarchyCategory::Audio,
        HierarchyCategory::Zones,
        HierarchyCategory::Other,
    };

    struct CategoryPresentation { const char* label; const char* icon; };

    constexpr CategoryPresentation CategoryStyle(HierarchyCategory category) noexcept
    {
        switch (category)
        {
        case HierarchyCategory::Lights: return {"Lights", "lighting"};
        case HierarchyCategory::Models: return {"Models", "scene"};
        case HierarchyCategory::Characters: return {"Characters", "characters"};
        case HierarchyCategory::Cameras: return {"Cameras", "camera"};
        case HierarchyCategory::Terrain: return {"Terrain", "terrain"};
        case HierarchyCategory::Effects: return {"Effects", "particles"};
        case HierarchyCategory::Audio: return {"Audio", "audio"};
        case HierarchyCategory::Zones: return {"Zones", "layers"};
        default: return {"Scene objects", "prefabs"};
        }
    }

    constexpr wi::Color Surface0 = renegade::studio::theme::Canvas;
    constexpr wi::Color Surface2 = renegade::studio::theme::Panel;
    constexpr wi::Color Border = renegade::studio::theme::Border;
    constexpr wi::Color BorderSoft = wi::Color(46, 46, 52, 255);
    constexpr wi::Color Text = wi::Color(214, 214, 214, 255);
    constexpr wi::Color TextStrong = wi::Color(244, 244, 244, 255);
    constexpr wi::Color TextSecondary = wi::Color(226, 226, 226, 255);
    constexpr wi::Color Muted = wi::Color(163, 164, 174, 255);
    constexpr wi::Color Forge = renegade::studio::theme::Accent;
    constexpr wi::Color HoverEdge = wi::Color(72, 78, 82, 255);
    constexpr wi::Color Success = wi::Color(76, 195, 138, 255);

    void DrawRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    // The Studio font does not contain the right-pointing triangle.
    void DrawDisclosure(float cx, float cy, bool open, wi::Color colour,
                        wi::graphics::CommandList cmd)
    {
        for (float sign : {-1.f, 1.f})
        {
            wi::image::Params arm;
            arm.pos = {cx + (open ? sign * 1.75f : 0.f),
                       cy + (open ? 0.f : sign * 1.75f), 0.f};
            arm.pivot = {0.5f, 0.5f};
            arm.siz = {6.f, 1.5f};
            arm.rotation = -sign * XM_PIDIV4;
            arm.color = colour;
            wi::image::Draw(nullptr, arm, cmd);
        }
    }

    void DrawText(
        const std::string& text,
        const float x,
        const float y,
        const int size,
        const wi::Color color,
        const wi::graphics::CommandList cmd,
        const float tracking = 0.0f,
        const float bolden = 0.12f)
    {
        wi::font::Params params(
            x,
            y,
            size,
            wi::font::WIFALIGN_LEFT,
            wi::font::WIFALIGN_TOP,
            color,
            wi::Color::Transparent());
        params.spacingX = tracking;
        params.bolden = bolden * 0.35f;
        wi::font::Draw(text, params, cmd);
    }

    std::string ElideText(
        const std::string& value,
        const float availableWidth,
        const int textSize)
    {
        const float approximateGlyphWidth =
            std::max(1.0f, static_cast<float>(textSize) * 0.68f);
        const std::size_t capacity = static_cast<std::size_t>(
            std::max(0.0f, std::floor(availableWidth / approximateGlyphWidth)));
        if (value.size() <= capacity)
            return value;
        const auto utf8Prefix = [&](std::size_t bytes)
        {
            bytes = std::min(bytes, value.size());
            while (bytes > 0 && bytes < value.size() &&
                (static_cast<unsigned char>(value[bytes]) & 0xc0u) == 0x80u)
            {
                --bytes;
            }
            return value.substr(0, bytes);
        };
        if (capacity <= 3)
            return utf8Prefix(capacity);
        return utf8Prefix(capacity - 3) + "...";
    }

    void DrawBorderedRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const wi::Color fill,
        const wi::Color border,
        const wi::graphics::CommandList cmd)
    {
        DrawRect(x, y, width, height, border, cmd);
        DrawRect(x + 1.0f, y + 1.0f, width - 2.0f, height - 2.0f, fill, cmd);
    }

    void DrawRoundedRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const float radius,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        params.enableCornerRounding();
        for (auto& corner : params.corners_rounding)
        {
            corner.radius = radius;
            corner.segments = 8;
        }
        wi::image::Draw(nullptr, params, cmd);
    }

    void DrawDiamond(
        const float x,
        const float y,
        const float size,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        wi::image::Params params;
        params.pos = XMFLOAT3(x, y, 0.0f);
        params.siz = XMFLOAT2(size, size);
        params.pivot = XMFLOAT2(0.5f, 0.5f);
        params.rotation = XM_PIDIV4;
        params.color = color;
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    std::string Ellipsize(std::string value, const std::size_t maximum)
    {
        if (value.size() <= maximum)
        {
            return value;
        }
        if (maximum <= 3)
        {
            return value.substr(0, maximum);
        }
        value.resize(maximum - 3);
        value += "...";
        return value;
    }

    std::vector<std::string> WrapTextLines(
        const std::string& value,
        const std::size_t maximumCharacters)
    {
        std::vector<std::string> lines;
        if (value.empty())
        {
            return lines;
        }

        const std::size_t limit = std::max<std::size_t>(1, maximumCharacters);
        std::size_t begin = 0;
        while (begin < value.size())
        {
            const std::size_t remaining = value.size() - begin;
            if (remaining <= limit)
            {
                lines.push_back(value.substr(begin));
                break;
            }

            const std::size_t hardEnd = begin + limit;
            std::size_t breakAt = value.rfind(' ', hardEnd);
            if (breakAt == std::string::npos || breakAt < begin)
            {
                breakAt = hardEnd;
            }
            lines.push_back(value.substr(begin, breakAt - begin));
            begin = breakAt;
            while (begin < value.size() && value[begin] == ' ')
            {
                ++begin;
            }
        }
        return lines;
    }

    std::size_t StatusTextCapacity(const float width) noexcept
    {
        // The FPS/ownership group starts at width - 402. Leave a 12 px gutter
        // before that divider and derive a conservative character budget for
        // the primary status text. The complete status string remains stored
        // and is also available in the Output drawer; only the single-line
        // footer summary is ellipsized.
        constexpr float StatusTextX = 105.0f;
        constexpr float RightGroupOffset = 402.0f;
        constexpr float SafetyGutter = 12.0f;
        constexpr float ApproximateGlyphWidth = SceneChromeSmallTextSize * 0.72f;
        const float available = std::max(
            24.0f,
            width - RightGroupOffset - SafetyGutter - StatusTextX);
        return std::max<std::size_t>(
            3,
            static_cast<std::size_t>(
                std::floor(available / ApproximateGlyphWidth)));
    }

    bool IsAssetDescendant(
        const std::string& path,
        const std::string& parent)
    {
        return path.size() > parent.size() &&
            path.compare(0, parent.size(), parent) == 0 &&
            path[parent.size()] == '/';
    }
}

namespace renegade::studio
{
    bool RenegadeTextInputField::HasPendingReplacement(const std::string& saved) const
    {
        if (!clearOnEntry_ || state != wi::gui::ACTIVE) return false;
        const std::string draft = font_input.GetTextA();
        return draft.find_first_not_of(" \t\r\n") != std::string::npos && draft != saved;
    }

    bool RenegadeTextInputField::CommitReplacement(const bool cancel)
    {
        if (!clearOnEntry_ || state != wi::gui::ACTIVE) return false;
        const std::string draft = cancel ? std::string{} : GetCurrentInputValue();
        SetValue(draft);
        font_input.SetText("");
        Deactivate();
        if (onInput) { wi::gui::EventArgs args; args.sValue = draft; onInput(args); }
        if (!cancel && !draft.empty() && onInputAccepted)
        { wi::gui::EventArgs args; args.sValue = draft; onInputAccepted(args); }
        return true;
    }

    void RenegadeTextInputField::Update(const wi::Canvas& canvas, const float dt)
    {
        if (!clearOnEntry_) { wi::gui::TextInputField::Update(canvas, dt); return; }
        const bool active = GetState() == wi::gui::ACTIVE;
        const auto pointer = wi::input::GetPointer();
        const bool pressed = wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
        const bool inside = pointer.x >= translation.x && pointer.x < translation.x + scale.x &&
            pointer.y >= translation.y && pointer.y < translation.y + scale.y;
        // Capture the live draft before Wicked's outside-click/cancel path clears its shared buffer.
        if (active && dt > 0 && (wi::input::Press(wi::input::KEYBOARD_BUTTON_ENTER) ||
            wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE) || (pressed && !inside)))
        {
            CommitReplacement(wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE));
        }
        wi::gui::TextInputField::Update(canvas, dt);
        if (!active && GetState() == wi::gui::ACTIVE)
        {
            SetValue("");
            SetAsActive(false); // resets native caret to zero against the empty buffer
            if (onInput) { wi::gui::EventArgs args; args.sValue = ""; onInput(args); }
        }
    }

    void RenegadeTextInputField::SetPlaceholder(std::string placeholder)
    {
        placeholder_ = std::move(placeholder);
    }

    void RenegadeTextInputField::SetRenderTextSize(const int size) noexcept
    {
        renderTextSize_ = std::clamp(size, 8, 18);
    }

    void RenegadeTextInputField::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }
        const wi::Color edge = state == wi::gui::ACTIVE
            ? Forge
            : state == wi::gui::FOCUS ? HoverEdge : Border;
        DrawBorderedRect(
            translation.x,
            translation.y,
            scale.x,
            scale.y,
            wi::Color(16, 16, 19, 255),
            IsEnabled() ? edge : BorderSoft,
            cmd);
        ApplyScissor(canvas, scissorRect, cmd);
        const std::string description = GetDescription();
        const std::string value = state == wi::gui::ACTIVE
            ? font_input.GetTextA()
            : font.GetTextA();
        if (!description.empty())
        {
            DrawText(
                description,
                translation.x + 8.0f,
                translation.y + std::max(4.0f,
                    (scale.y - static_cast<float>(renderTextSize_)) * 0.5f),
                renderTextSize_,
                TextStrong,
                cmd,
                0.2f,
                0.16f);
        }
        const float valueX = translation.x + 8.0f +
            (description.empty() ? 0.0f :
                static_cast<float>(description.size()) *
                    static_cast<float>(renderTextSize_) * 0.65f + 5.0f);
        if (!value.empty())
        {
            DrawText(
                value,
                valueX,
                translation.y + std::max(4.0f,
                    (scale.y - static_cast<float>(renderTextSize_)) * 0.5f),
                renderTextSize_,
                TextStrong,
                cmd,
                0.15f,
                0.14f);
        }
        if (clearOnEntry_ && state == wi::gui::ACTIVE)
        {
            const float caretX = std::min(translation.x + scale.x - 4.0f,
                valueX + wi::font::TextWidth(value, wi::font::Params(0, 0, renderTextSize_)));
            DrawBorderedRect(caretX, translation.y + 5.0f, 1.0f, scale.y - 10.0f,
                TextStrong, TextStrong, cmd);
        }
        else if (value.empty() && state != wi::gui::ACTIVE && !placeholder_.empty())
        {
            DrawText(
                placeholder_,
                valueX,
                translation.y + std::max(4.0f,
                    (scale.y - static_cast<float>(renderTextSize_)) * 0.5f),
                renderTextSize_,
                TextSecondary,
                cmd,
                0.35f,
                0.14f);
        }
    }

    void RenegadeButton::SetRenderTextSize(const int size) noexcept
    {
        renderTextSize_ = std::clamp(size, 8, 18);
    }

    void RenegadeButton::Update(const wi::Canvas& canvas,float dt)
    {
        ReleaseButton::Update(canvas,dt);
        if(!icon_.empty()) {
            const XMFLOAT4 b{translation.x,translation.y,scale.x,scale.y};
            auto title=icons::Title(icon_);
            auto tooltip=GetTooltip();
            if(tooltip.rfind(title,0)!=0) tooltip=title+" — "+tooltip;
            iconTooltip_.Update(tooltip,b,dt,IsVisible()&&!force_disable&&icons::Contains(b,wi::input::GetPointer()));
        }
    }
    void RenegadeButton::RenderTooltip(const wi::Canvas& canvas,wi::graphics::CommandList cmd) const
    {
        if(icon_.empty()) wi::gui::Button::RenderTooltip(canvas,cmd);
        else iconTooltip_.Render(canvas,cmd);
    }
    void RenegadeButton::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible()) return;
        ApplyScissor(canvas, scissorRect, cmd);
        const bool enabled=IsEnabled();
        ui::ButtonVisual visual{enabled, enabled && state==wi::gui::FOCUS,
            enabled && (state==wi::gui::ACTIVE || state==wi::gui::DEACTIVATING),
            primaryStyle_, accentOutlineStyle_};
        if (dynamic_cast<const SceneInspectorButton*>(this) && icon_.empty())
        {
            const auto text=GetText();
            const float x=translation.x, y=translation.y, w=scale.x, h=scale.y;
            if (text.rfind("+  ",0)==0 || text.rfind("-  ",0)==0 ||
                text.rfind(u8"\u25BC ",0)==0 || text.rfind(u8"\u25B6 ",0)==0)
            {
                const bool expanded=text[0]=='-' || text.rfind(u8"\u25BC ",0)==0;
                const auto marker=expanded?theme::Accent:theme::Muted;
                theme::ButtonRect(x,y,w,h,visual.hovered?theme::Focus:expanded?theme::Control:theme::Idle,cmd,4);
                if (expanded) theme::ButtonRect(x,y+4,3,h-8,theme::Accent,cmd,1);
                const float mid=y+h*.5f;
                for (int i=0;i<5;++i)
                {
                    const float k=float(i);
                    if (expanded) { DrawRect(x+11+k,mid-2+k,2,2,marker,cmd); DrawRect(x+19-k,mid-2+k,2,2,marker,cmd); }
                    else { DrawRect(x+13+k,mid-5+k,2,2,marker,cmd); DrawRect(x+13+k,mid+3-k,2,2,marker,cmd); }
                }
                const auto first=text.find_first_not_of(' ',text.find(' '));
                const auto title=first==std::string::npos?std::string{}:text.substr(first);
                DrawText(ElideText(title,w-32,12),x+28,mid-7,12,enabled?theme::Text:theme::Muted,cmd,.15f,.55f);
                return;
            }
            theme::DrawButton(x,y,w,h,text,visual,renderTextSize_,cmd);
            return;
        }
        if(!icon_.empty()) {
            icons::Button({0,icon_,{translation.x,translation.y,scale.x,scale.y},enabled,iconSelected_},
                visual.hovered,visual.pressed,false,cmd);
        } else theme::DrawButton(translation.x,translation.y,scale.x,scale.y,GetText(),
            visual,renderTextSize_,cmd);
    }

    void RenegadeCheckBox::SetRenderTextSize(const int size) noexcept
    {
        renderTextSize_ = std::clamp(size, 8, 18);
    }

    void RenegadeCheckBox::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }
        if (dynamic_cast<const SceneInspectorCheckBox*>(this))
        {
            ApplyScissor(canvas,scissorRect,cmd);
            const float x=translation.x,y=translation.y+.5f*scale.y;
            const auto edge=IsEnabled()?(checked || state==wi::gui::FOCUS?theme::Accent:theme::Border):theme::DisabledText;
            theme::ButtonRect(x+1,y-8,16,16,edge,cmd,4);
            theme::ButtonRect(x+2,y-7,14,14,checked?theme::Selected:theme::Idle,cmd,3);
            if (checked)
            {
                for (int i=0;i<4;i++) DrawRect(x+4+i,y-1+i,2,2,edge,cmd);
                for (int i=0;i<7;i++) DrawRect(x+7+i,y+2-i,2,2,edge,cmd);
            }
            DrawText(GetName(),x+23,y-7,scale.x>160?12:11,IsEnabled()?theme::Text:theme::DisabledText,cmd);
            return;
        }
        const float box = std::min(18.0f, scale.y - 4.0f);
        DrawBorderedRect(
            translation.x,
            translation.y + (scale.y - box) * 0.5f,
            box,
            box,
            wi::Color(6, 10, 12, 255),
            state == wi::gui::FOCUS ? HoverEdge : Border,
            cmd);
        if (checked)
        {
            DrawRect(
                translation.x + 4.0f,
                translation.y + (scale.y - box) * 0.5f + 4.0f,
                box - 8.0f,
                box - 8.0f,
                Forge,
                cmd);
        }
        DrawText(
            GetName(),
            translation.x + box + 9.0f,
            translation.y + std::max(4.0f,
                (scale.y - static_cast<float>(renderTextSize_)) * 0.5f - 1.0f),
            renderTextSize_,
            IsEnabled() ? TextStrong : Muted,
            cmd,
            0.25f,
            0.16f);
    }

    void RenegadeComboBox::SetRenderTextSize(const int size) noexcept
    {
        renderTextSize_ = std::clamp(size, 8, 18);
    }

    void RenegadeComboBox::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }
        const bool open = state == wi::gui::ACTIVE;
        const bool dock=dynamic_cast<const SceneInspectorComboBox*>(this) ||
            dynamic_cast<const CreatorAssetComboBox*>(this);
        // A closed Wicked combo reserves an extra arrow area beyond its scissor.
        DrawBorderedRect(
            translation.x,
            translation.y,
            scale.x,
            scale.y,
            dock ? theme::Idle : wi::Color(6, 10, 12, 255),
            open || state == wi::gui::FOCUS ? Forge : Border,
            cmd);
        const std::string value = selected >= 0 &&
            selected < static_cast<int>(items.size())
            ? items[static_cast<std::size_t>(selected)].name
            : "SELECT...";
        DrawText(
            ElideText(value, scale.x - (dock?31.f:42.f), renderTextSize_),
            translation.x + 10.0f,
            translation.y + std::max(4.0f,
                (scale.y - static_cast<float>(renderTextSize_)) * 0.5f),
            renderTextSize_,
            dock && !IsEnabled() ? theme::DisabledText : TextStrong,
            cmd,
            0.35f,
            0.16f);
        DrawText(
            open ? "▲" : "▼",
            translation.x + scale.x - 21.0f,
            translation.y + std::max(4.0f,
                (scale.y - static_cast<float>(renderTextSize_)) * 0.5f),
            std::max(9, renderTextSize_ - 1),
            open ? Forge : Muted,
            cmd);
        if (!open)
        {
            return;
        }

        // Popups are not regular scroll content: clipping them to their
        // inspector's scroll area hides choices that extend below a group.
        // Wicked's ComboBox hit testing already allows the popup outside its
        // parent. Match that hit region in our native renderer without
        // changing the pinned engine or the closed control's clipping.
        wi::graphics::Rect popupScissor = {};
        popupScissor.right = static_cast<int32_t>(canvas.GetLogicalWidth());
        popupScissor.bottom = static_cast<int32_t>(canvas.GetLogicalHeight());
        ApplyScissor(canvas, popupScissor, cmd, false);

        // Wicked's ComboBox interaction code owns a fixed 20 px item hitbox
        // plus its 20 px filter row. Render against those exact native
        // coordinates rather than stretching visible rows to this widget's
        // taller closed-control height. This keeps what the creator sees and
        // what the pointer can actually select in perfect agreement.
        constexpr float NativeDropItemHeight = 20.0f;
        const float dropWidth = fixed_drop_width > 0.0f
            ? fixed_drop_width
            : std::max(1.0f, scale.x - 1.0f - scale.y);
        const float dropX = GetDropX(canvas);
        const float dropOffset = GetDropOffset(canvas);
        // The ComboBox owns a real native TextInputField here. Rendering a
        // painted substitute hid its caret and typed text even though input
        // events reached it. Let Wicked render the actual field so focus,
        // caret, selection and filtering remain aligned with hit testing.
        filter.Render(canvas, cmd);
        // TextInputField restores its own (filter-sized) scissor before it
        // returns. Restore the full popup region before issuing menu rows,
        // otherwise every item beneath the Filter row is clipped away.
        ApplyScissor(canvas, popupScissor, cmd, false);

        int visibleItems = 0;
        for (int index = firstItemVisible;
            index < static_cast<int>(items.size()) &&
            visibleItems < maxVisibleItemCount;
            ++index)
        {
            if (!filterText.empty())
            {
                std::string upperName = items[static_cast<std::size_t>(index)].name;
                std::transform(
                    upperName.begin(), upperName.end(), upperName.begin(),
                    [](const unsigned char character)
                    {
                        return static_cast<char>(std::toupper(character));
                    });
                if (upperName.find(filterText) == std::string::npos)
                {
                    continue;
                }
            }
            ++visibleItems;
            const float y = translation.y + GetItemOffset(canvas, index);
            DrawBorderedRect(
                dropX,
                y,
                dropWidth,
                NativeDropItemHeight,
                index == hovered ? Surface2 : Surface0,
                index == hovered ? HoverEdge : BorderSoft,
                cmd);
            DrawText(
                ElideText(
                    items[static_cast<std::size_t>(index)].name,
                    dropWidth - 16.0f,
                    renderTextSize_),
                dropX + 8.0f,
                y + std::max(3.0f,
                    (NativeDropItemHeight -
                        static_cast<float>(renderTextSize_)) * 0.5f),
                renderTextSize_,
                index == hovered ? TextStrong : TextSecondary,
                cmd,
                0.2f,
                0.16f);
        }
        // Do not let the popup's full-canvas scissor affect later widgets.
        ApplyScissor(canvas, parent != nullptr ? parent->scissorRect : scissorRect,
            cmd, false);
    }

    void RenegadeSlider::Create(
        const float minimum,
        const float maximum,
        const float defaultValue,
        const float steps,
        const std::string& name,
        std::string label)
    {
        Slider::Create(
            minimum,
            maximum,
            defaultValue,
            steps,
            name);
        label_ = std::move(label);
        SetShadowRadius(0.0f);
        valueInputField.SetShadowRadius(0.0f);
        Slider::OnSlide([this](const wi::gui::EventArgs& args)
        {
            const bool mouseDrag =
                wi::input::Down(wi::input::MOUSE_BUTTON_LEFT) &&
                valueInputField.GetState() != wi::gui::ACTIVE;
            if (!dragging_ && dragStarted_)
            {
                dragStarted_(valueBeforeUpdate_);
            }
            dragging_ = mouseDrag;
            if (valuePreview_)
            {
                valuePreview_(args.fValue);
            }
            if (!mouseDrag && valueCommitted_)
            {
                valueCommitted_(args.fValue);
            }
        });
    }

    void RenegadeSlider::SetRenderTextSizes(
        const int labelSize,
        const int valueSize) noexcept
    {
        labelTextSize_ = std::clamp(labelSize, 8, 18);
        valueTextSize_ = std::clamp(valueSize, 8, 18);
    }

    void RenegadeSlider::OnDragStarted(
        std::function<void(float)> callback)
    {
        dragStarted_ = std::move(callback);
    }

    void RenegadeSlider::OnValuePreview(
        std::function<void(float)> callback)
    {
        valuePreview_ = std::move(callback);
    }

    void RenegadeSlider::OnValueCommitted(
        std::function<void(float)> callback)
    {
        valueCommitted_ = std::move(callback);
    }

    void RenegadeSlider::Update(
        const wi::Canvas& canvas,
        const float dt)
    {
        valueBeforeUpdate_ = value;
        Slider::Update(canvas, dt);
        if (dragging_ && !wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
        {
            dragging_ = false;
            if (valueCommitted_)
            {
                valueCommitted_(value);
            }
        }
    }

    void RenegadeSlider::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }

        ApplyScissor(canvas, scissorRect, cmd);
        const XMFLOAT2 inputPos = valueInputField.GetPos();
        const XMFLOAT2 inputSize = valueInputField.GetSize();
        const bool dock=dynamic_cast<const SceneInspectorSlider*>(this)!=nullptr;
        const float trackX = translation.x + 3.0f;
        const float trackWidth = std::max(
            24.0f,
            inputPos.x - trackX - 9.0f);
        // Every continuous Studio control uses the same compact two-line
        // treatment: an unobstructed label above a short rail, with the
        // editable numeric field kept in its own right-hand column. This is
        // deliberately contained inside the widget's normal 28/34px row so
        // absolute-layout inspectors cannot overlap their following row.
        const float trackY = translation.y + scale.y - 9.0f;
        const float normalized = end > start
            ? std::clamp((value - start) / (end - start), 0.0f, 1.0f)
            : 0.0f;

        DrawText(
            dock ? ElideText(label_,trackWidth+4.f,labelTextSize_) : label_,
            translation.x + 3.0f,
            translation.y + 3.0f,
            labelTextSize_,
            TextStrong,
            cmd,
            0.2f,
            0.18f);
        DrawRoundedRect(
            trackX,
            trackY,
            trackWidth,
            4.0f,
            2.0f,
            dock ? theme::Border : BorderSoft,
            cmd);
        DrawRoundedRect(
            trackX,
            trackY,
            trackWidth * normalized,
            4.0f,
            2.0f,
            dock && !IsEnabled() ? theme::DisabledText : Forge,
            cmd);
        const float knobX = trackX + trackWidth * normalized;
        const float knobY = trackY + 2.0f;
        if (dock)
        {
            theme::ButtonRect(knobX-5,knobY-5,10,10,IsEnabled()?theme::Text:theme::DisabledText,cmd,5);
            if (state==wi::gui::ACTIVE)
                theme::ButtonRect(knobX-2,knobY-2,4,4,theme::Accent,cmd,2);
        }
        else
        {
            DrawDiamond(knobX + 1.0f, knobY + 1.0f, 9.0f,
                wi::Color(0, 0, 0, 100), cmd);
            DrawDiamond(knobX, knobY, 8.0f,
                state == wi::gui::ACTIVE ? TextStrong : TextSecondary, cmd);
            DrawDiamond(knobX, knobY, 5.0f, Forge, cmd);
            DrawDiamond(knobX, knobY, 2.0f, TextStrong, cmd);
        }

        const wi::Color inputBorder =
            valueInputField.GetState() == wi::gui::ACTIVE
                ? Forge
                : valueInputField.GetState() == wi::gui::FOCUS
                    ? HoverEdge
                    : Border;
        DrawBorderedRect(
            inputPos.x,
            inputPos.y,
            inputSize.x,
            inputSize.y,
            dock ? theme::Idle : wi::Color(6, 10, 12, 255),
            inputBorder,
            cmd);
        // The active native field owns the live editing buffer, caret and selection.
        // GetText() contains only the previously committed value.
        if (valueInputField.GetState() == wi::gui::ACTIVE)
        {
            valueInputField.Render(canvas, cmd);
            return;
        }
        DrawText(
            valueInputField.GetText(),
            inputPos.x + 7.0f,
            inputPos.y + std::max(4.0f,
                (inputSize.y - static_cast<float>(valueTextSize_)) * 0.5f - 1.0f),
            valueTextSize_,
            TextStrong,
            cmd,
            0.0f,
            0.18f);
    }

    void RenegadeAnimationClipTable::SetRows(std::vector<Row> rows, std::size_t selected)
    {
        rows_ = std::move(rows);
        selected_ = selected;
        if (selected_ < first_) first_ = selected_;
        if (selected_ >= first_ + 6) first_ = selected_ - 5;
    }
    void RenegadeAnimationClipTable::OnSelected(std::function<void(std::size_t)> callback)
    {
        selectedCallback_ = std::move(callback);
    }
    void RenegadeAnimationClipTable::Update(const wi::Canvas& canvas, float dt)
    {
        Widget::Update(canvas, dt);
        hovered_ = 1000000;
        if (!IsVisible() || !IsEnabled()) return;
        const auto pointer = wi::input::GetPointer();
        if (pointer.x < translation.x || pointer.x >= translation.x + scale.x ||
            pointer.y < translation.y || pointer.y >= translation.y + scale.y) return;
        const float localY = pointer.y - translation.y;
        if (localY < 27.0f) return;
        if (localY >= scale.y - 24.0f)
        {
            if (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) && !rows_.empty())
                first_ = first_ + 6 < rows_.size() ? first_ + 6 : 0;
            return;
        }
        const std::size_t index = first_ + static_cast<std::size_t>((localY - 27.0f) / 32.0f);
        if (index >= rows_.size() || index >= first_ + 6) return;
        hovered_ = index;
        if (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
        {
            selected_ = index;
            if (selectedCallback_) selectedCallback_(rows_[index].recipeIndex);
        }
    }

    void RenegadeAnimationClipTable::Render(const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible()) return;
        ApplyScissor(canvas, scissorRect, cmd);
        DrawBorderedRect(translation.x, translation.y, scale.x, scale.y,
            Surface0, Border, cmd);
        DrawText("CLIP NAME", translation.x + 12.0f,
            translation.y + 8.0f, 11, TextSecondary, cmd);
        DrawText("SOURCE", translation.x + scale.x * 0.48f,
            translation.y + 8.0f, 11, TextSecondary, cmd);
        DrawText("DURATION", translation.x + scale.x - 74.0f,
            translation.y + 8.0f, 10, TextSecondary, cmd);
        for (std::size_t i = first_; i < rows_.size() && i < first_ + 6; ++i)
        {
            const float y = translation.y + 27.0f + (i - first_) * 32.0f;
            DrawBorderedRect(translation.x + 3.0f, y, scale.x - 6.0f, 30.0f,
                i == selected_ ? wi::Color(50, 34, 26, 255) : Surface0,
                i == selected_ ? Forge : i == hovered_ ? HoverEdge : BorderSoft, cmd);
            if (i == selected_)
                DrawRect(translation.x + 4.0f, y + 2.0f,
                    2.0f, 26.0f, wi::Color(255, 140, 77, 255), cmd);
            const auto& row = rows_[i];
            const std::size_t nameChars = static_cast<std::size_t>(
                std::max(8.0f, (scale.x * 0.45f - 22.0f) / 7.0f));
            DrawText(Ellipsize(row.name.empty() ? "Untitled clip" : row.name, nameChars),
                translation.x + 12.0f, y + 8.0f, 12, TextStrong, cmd);
            const std::size_t sourceChars = static_cast<std::size_t>(
                std::max(6.0f, (scale.x * 0.34f - 18.0f) / 7.0f));
            DrawText(Ellipsize(row.source, sourceChars),
                translation.x + scale.x * 0.48f, y + 8.0f, 11, TextSecondary, cmd);
            char duration[32];
            std::snprintf(duration, sizeof(duration), "%.2fs",
                std::max(0.0f, row.end - row.start));
            DrawText(duration, translation.x + scale.x - 73.0f,
                y + 8.0f, 11, TextSecondary, cmd);

        }
        DrawText(rows_.empty() ? "NO CLIPS // LOAD AN ANIMATION FILE" :
            rows_.size() > 6 ? "NEXT PAGE / BACK TO FIRST" : "SELECT A CLIP TO PREVIEW", translation.x + 8.0f,
            translation.y + scale.y - 19.0f, 9, TextSecondary, cmd);
    }

    void RenegadeTextureMapList::ClearSlots()
    {
        resources_ = {};
        paths_ = {};
    }

    void RenegadeTextureMapList::SetSlot(
        const std::size_t index,
        const wi::Resource& resource,
        std::string path)
    {
        if (index < resources_.size())
        {
            resources_[index] = resource;
            paths_[index] = std::move(path);
        }
    }

    void RenegadeTextureMapList::SetSelectedSlot(
        const std::size_t index)
    {
        selectedSlot_ = std::min(index, resources_.size() - 1);
    }

    void RenegadeTextureMapList::OnSlotSelected(
        std::function<void(std::size_t)> callback)
    {
        slotSelected_ = std::move(callback);
    }

    void RenegadeTextureMapList::OnBrowseRequested(
        std::function<void(std::size_t)> callback)
    {
        browseRequested_ = std::move(callback);
    }

    void RenegadeTextureMapList::OnRemoveRequested(std::function<void(std::size_t)> callback)
    {
        removeRequested_ = std::move(callback);
    }

    void RenegadeTextureMapList::Update(
        const wi::Canvas& canvas,
        const float dt)
    {
        Widget::Update(canvas, dt);
        hoveredSlot_ = SlotCount;
        if (!IsVisible() || !IsEnabled())
        {
            return;
        }
        const XMFLOAT4 pointer = wi::input::GetPointer();
        if (pointer.x < translation.x || pointer.x >= translation.x + scale.x ||
            pointer.y < translation.y || pointer.y >= translation.y + scale.y)
        {
            return;
        }
        constexpr std::size_t columns = 2;
        constexpr std::size_t rows = (SlotCount + columns - 1) / columns;
        const float cellWidth = scale.x / static_cast<float>(columns);
        const float cellHeight = scale.y / static_cast<float>(rows);
        const std::size_t column = std::min(columns - 1, static_cast<std::size_t>((pointer.x - translation.x) / cellWidth));
        const std::size_t row = std::min(rows - 1, static_cast<std::size_t>((pointer.y - translation.y) / cellHeight));
        const std::size_t index = row * columns + column;
        if (index >= SlotCount) return;
        hoveredSlot_ = index;
        SetTooltip(paths_[index].empty() ? std::string("No texture assigned") : paths_[index]);
        if (!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT)) return;
        selectedSlot_ = index;
        if (slotSelected_) slotSelected_(index);
        const float localX = pointer.x - translation.x - static_cast<float>(column) * cellWidth;
        const float localY = pointer.y - translation.y - static_cast<float>(row) * cellHeight;
        if (localY >= cellHeight - 30.0f && localX >= cellWidth * 0.5f && removeRequested_) removeRequested_(index);
        else if (localY >= cellHeight - 30.0f && browseRequested_) browseRequested_(index);
    }

    void RenegadeTextureMapList::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }
        ApplyScissor(canvas, scissorRect, cmd);

        constexpr std::array<const char*, SlotCount> labels = {
            "BASE COLOR", "NORMAL", "SURFACE", "ROUGHNESS", "METALNESS", "AO", "EMISSIVE"};
        constexpr std::size_t columns = 2;
        constexpr std::size_t rows = (SlotCount + columns - 1) / columns;
        const float cellWidth = scale.x / static_cast<float>(columns);
        const float cellHeight = scale.y / static_cast<float>(rows);
        for (std::size_t index = 0; index < SlotCount; ++index)
        {
            const float x = translation.x + static_cast<float>(index % columns) * cellWidth;
            const float y = translation.y + static_cast<float>(index / columns) * cellHeight;
            const float w = cellWidth - 5.0f;
            const float h = cellHeight - 5.0f;
            DrawBorderedRect(x, y, w, h, Surface0,
                index == selectedSlot_ ? Forge : index == hoveredSlot_ ? HoverEdge : Border, cmd);
            const auto& resource = resources_[index];
            if (resource.IsValid() && resource.GetTexture().IsValid())
            {
                const float side = std::min(w - 8.0f, h - 51.0f);
                wi::image::Params image(x + (w - side) * 0.5f, y + 4.0f, side, side);
                image.blendFlag = wi::enums::BLENDMODE_ALPHA;
                image.sampleFlag = wi::image::SAMPLEMODE_CLAMP;
                wi::image::Draw(&resource.GetTexture(), image, cmd);
            }
            else DrawText("+ ADD TEXTURE", x + 10.0f, y + 42.0f, 12, Muted, cmd);
            DrawText(labels[index], x + 7.0f, y + h - 43.0f, 12,
                index == selectedSlot_ ? TextStrong : TextSecondary, cmd);
            DrawText("REPLACE", x + 7.0f, y + h - 19.0f, 11, Forge, cmd);
            DrawText("REMOVE", x + w * 0.5f + 5.0f, y + h - 19.0f, 11, TextSecondary, cmd);
        }
    }

    void RenegadeStudioChrome::Create()
    {
        SetName("Renegade-owned Studio chrome");
        icons::Load();
        brandLockup_ = wi::resourcemanager::Load(
            "Content/ui/renegade-engine-fractured-crest-logo.png");
        // Wait for the real canvas before choosing first-run widths.
        SetPos(XMFLOAT2(0.f, 0.f));
        SetSize(XMFLOAT2(width_, height_));
        ResetDisclosureState();
        SetShadowRadius(0.0f);
    }

    void RenegadeStudioChrome::SetLayout(
        const float width,
        const float height)
    {
        width_ = std::max(1.0f, width);
        height_ = std::max(1.0f, height);
        if (!layoutInitialized_)
        {
            const auto panels = ui::DefaultScenePanels(width_);
            hierarchyWidth_ = panels.hierarchy;
            inspectorWidth_ = panels.inspector;
        }
        SetPanelSizes(hierarchyWidth_, inspectorWidth_, drawerHeight_);
        SetPos(XMFLOAT2(0.0f, 0.0f));
        SetSize(XMFLOAT2(width_, height_));
    }

    void RenegadeStudioChrome::SetAssistantDockWidth(
        const float width) noexcept
    {
        assistantDockWidth_ = std::max(0.0f, width);
        if (layoutInitialized_)
            SetPanelSizes(hierarchyWidth_, inspectorWidth_, drawerHeight_);
    }

    void RenegadeStudioChrome::SetHierarchyRows(
        std::vector<HierarchyRow> rows)
    {
        hierarchyRows_ = std::move(rows);
        // Category totals describe the full inventory even during a search.
        hierarchyCategoryCounts_.fill(0);
        for (const auto& row : hierarchyRows_)
        {
            const auto i = static_cast<std::size_t>(row.category);
            if (row.logicalAsset && i < hierarchyCategoryCounts_.size())
                ++hierarchyCategoryCounts_[i];
        }
        ResetHierarchyDisclosureToSelection();
        const auto selected = std::find_if(
            hierarchyRows_.begin(),
            hierarchyRows_.end(),
            [](const HierarchyRow& row)
            {
                return row.selected;
            });
        lastHierarchySelection_ = selected != hierarchyRows_.end()
            ? selected->entity
            : 0;
        SetHierarchyFilter(hierarchyFilter_);
    }

    void RenegadeStudioChrome::ResetHierarchyDisclosureToSelection()
    {
        collapsedHierarchyCategories_.fill(true);
        collapsedHierarchyEntities_.clear();
        initializedHierarchyDisclosureEntities_.clear();

        for (std::size_t index = 0; index + 1 < hierarchyRows_.size(); ++index)
        {
            const auto& row = hierarchyRows_[index];
            const auto& next = hierarchyRows_[index + 1];
            if (row.entity != 0 && row.category == next.category &&
                next.depth > row.depth)
            {
                collapsedHierarchyEntities_.insert(row.entity);
            }
        }

        for(std::size_t selectedIndex=0;selectedIndex<hierarchyRows_.size();++selectedIndex) {
            const auto& selected=hierarchyRows_[selectedIndex];if(!selected.selected)continue;
            collapsedHierarchyCategories_[static_cast<std::size_t>(selected.category)]=false;
            collapsedHierarchyEntities_.erase(selected.entity);
            int ancestorDepth=selected.depth;
            for(std::size_t index=selectedIndex;index-- >0 && ancestorDepth>0;) {
                const auto& ancestor=hierarchyRows_[index];
                if(ancestor.category==selected.category && ancestor.depth<ancestorDepth) {
                    collapsedHierarchyEntities_.erase(ancestor.entity);ancestorDepth=ancestor.depth;
                }
            }
        }
    }

    void RenegadeStudioChrome::ResetAssetFolderDisclosureToSelection()
    {
        collapsedAssetFolders_.clear();
        for (std::size_t index = 0; index + 1 < assetBrowserFolders_.size(); ++index)
        {
            const auto& folder = assetBrowserFolders_[index];
            const auto& next = assetBrowserFolders_[index + 1];
            if (next.depth > folder.depth)
                collapsedAssetFolders_.insert(folder.relativePath);
        }

        const auto selected = std::find_if(
            assetBrowserFolders_.begin(),
            assetBrowserFolders_.end(),
            [](const AssetFolderRow& folder)
            {
                return folder.selected;
            });
        if (selected != assetBrowserFolders_.end())
        {
            for (auto item = collapsedAssetFolders_.begin();
                item != collapsedAssetFolders_.end();)
            {
                if (*item == selected->relativePath ||
                    IsAssetDescendant(selected->relativePath, *item))
                {
                    item = collapsedAssetFolders_.erase(item);
                }
                else
                {
                    ++item;
                }
            }
        }
        RebuildVisibleAssetFolders();
    }

    void RenegadeStudioChrome::ResetDisclosureState()
    {
        activeMenu_ = -1;
        activeViewportMenu_ = -1;
        menuGesture_.Cancel();
        ResetHierarchyDisclosureToSelection();
        SetHierarchyFilter(hierarchyFilter_);
        ResetAssetFolderDisclosureToSelection();
    }

    bool RenegadeStudioChrome::HierarchyRowHasChildren(
        const std::size_t rowIndex) const noexcept
    {
        if (rowIndex + 1 >= hierarchyRows_.size())
        {
            return false;
        }
        const auto& row = hierarchyRows_[rowIndex];
        const auto& next = hierarchyRows_[rowIndex + 1];
        return row.category == next.category && next.depth > row.depth;
    }

    void RenegadeStudioChrome::SetAssetBrowserData(
        std::vector<AssetFolderRow> folders,
        std::vector<AssetCard> assets,
        std::string currentPath)
    {
        assetBrowserFolders_ = std::move(folders);
        assetBrowserAssets_ = std::move(assets);
        assetBrowserCurrentPath_ = std::move(currentPath);
        assetBrowserSelectedPath_.clear();
        assetBrowserFolderScrollRow_ = 0;
        assetBrowserAssetScrollRow_ = 0;

        ResetAssetFolderDisclosureToSelection();
    }

    void RenegadeStudioChrome::SetAssetBrowserSelectedPath(
        std::string relativePath)
    {
        assetBrowserSelectedPath_ = std::move(relativePath);
    }

    void RenegadeStudioChrome::SetSceneName(std::string sceneName)
    {
        sceneName_ = std::move(sceneName);
    }

    void RenegadeStudioChrome::SetSceneDirty(const bool dirty) noexcept
    {
        sceneDirty_ = dirty;
    }

    void RenegadeStudioChrome::SetStatusText(std::string statusText)
    {
        statusText_ = std::move(statusText);
    }

    void RenegadeStudioChrome::SetDiagnosticText(std::string diagnosticText)
    {
        diagnosticText_ = std::move(diagnosticText);
    }

    void RenegadeStudioChrome::SetSelectionName(std::string selectionName)
    {
        selectionName_ = std::move(selectionName);
    }

    void RenegadeStudioChrome::SetActiveTool(const int toolIndex) noexcept
    {
        activeTool_ = toolIndex;
    }

    void RenegadeStudioChrome::SetGridVisible(const bool visible) noexcept
    {
        gridVisible_ = visible;
    }

    void RenegadeStudioChrome::SetEnvironmentWorkspaceActive(
        const bool active) noexcept
    {
        environmentWorkspaceActive_ = active;
        if (active)
        {
            terrainWorkspaceActive_ = false;
            renderWorkspaceActive_ = false;
        }
    }

    void RenegadeStudioChrome::SetTerrainWorkspaceActive(
        const bool active, const bool vegetation) noexcept
    {
        vegetationWorkspace_ = active && vegetation;
        terrainWorkspaceActive_ = active;
        if (active)
        {
            environmentWorkspaceActive_ = false;
            renderWorkspaceActive_ = false;
        }
    }

    void RenegadeStudioChrome::SetRenderWorkspaceActive(
        const bool active) noexcept
    {
        renderWorkspaceActive_ = active;
        if (active)
        {
            environmentWorkspaceActive_ = false;
            terrainWorkspaceActive_ = false;
        }
    }

    void RenegadeStudioChrome::SetTestLevelState(
        const TestLevelState state) noexcept
    {
        testLevelState_ = state;
    }

    void RenegadeStudioChrome::ResetTransientPointerState() noexcept
    {
        resizingPanel_ = 0;
        hoveredSplitter_ = 0;
        activeMenu_ = -1;
        activeViewportMenu_ = -1;
        menuGesture_.Cancel();
        toolbarInteraction_.CancelPointer();
        pointerConsumed_ = false;
        hierarchyScrollbarDragging_ = false;
        materialPress_ = wi::ecs::INVALID_ENTITY;
        assetBrowserDragCandidate_ = false;
        assetBrowserDragging_ = false;
        assetBrowserDragPath_.clear();
    }

    void RenegadeStudioChrome::SetPanelSizes(
        const float hierarchyWidth,
        const float inspectorWidth,
        const float drawerHeight) noexcept
    {
        // Saved preferences may arrive before the first ResizeLayout.
        layoutInitialized_ = true;
        const float availableWidth = std::max(760.0f, width_ - assistantDockWidth_);
        const float maximumHierarchy = std::max(
            220.0f,
            std::min(480.0f, availableWidth - 760.0f));
        hierarchyWidth_ = std::clamp(
            hierarchyWidth,
            220.0f,
            maximumHierarchy);
        const float maximumInspector = std::max(
            280.0f,
            std::min(
                520.0f,
                availableWidth - hierarchyWidth_ - 420.0f));
        inspectorWidth_ = std::clamp(
            inspectorWidth,
            280.0f,
            maximumInspector);
        // Keep enough vertical room for the browser toolbar plus one complete
        // thumbnail card. A shorter drawer looked open but clipped every card,
        // which made successfully imported assets appear to be missing.
        constexpr float MinimumDrawerHeight = 200.0f;
        const float maximumDrawer = std::max(
            MinimumDrawerHeight,
            height_ - TopBarHeight - SceneTabsHeight -
                BottomTabsHeight - StatusBarHeight - 180.0f);
        drawerHeight_ = std::clamp(
            drawerHeight,
            MinimumDrawerHeight,
            std::min(480.0f, maximumDrawer));
    }

    void RenegadeStudioChrome::SetActiveBottomTab(
        const int tab,
        const bool notify)
    {
        const int next = std::clamp(tab, -1, 4);
        if (next != activeBottomTab_)
        {
            activeBottomTab_ = next;
            if (next == 4 && !materialGallery_)
                materialGallery_ = std::make_shared<StudioMaterialGallery>();
            ResetDisclosureState();
        }
        if (notify && drawerChanged_)
        {
            drawerChanged_(activeBottomTab_);
        }
    }

    void RenegadeStudioChrome::SetHierarchyFilter(std::string filter)
    {
        std::transform(
            filter.begin(),
            filter.end(),
            filter.begin(),
            [](const unsigned char character)
            {
                return static_cast<char>(std::tolower(character));
            });
        const bool filterChanged = filter != hierarchyFilter_;
        hierarchyFilter_ = std::move(filter);
        visibleHierarchyRows_.clear();
        for (const auto category : HierarchyCategoryOrder)
        {
            std::vector<std::size_t> matchingRows;
            for (std::size_t index = 0; index < hierarchyRows_.size(); ++index)
            {
                if (hierarchyRows_[index].category != category)
                {
                    continue;
                }
                std::string name = hierarchyRows_[index].name;
                std::transform(
                    name.begin(),
                    name.end(),
                    name.begin(),
                    [](const unsigned char character)
                    {
                        return static_cast<char>(std::tolower(character));
                    });
                if (hierarchyFilter_.empty() ||
                    name.find(hierarchyFilter_) != std::string::npos)
                {
                    matchingRows.push_back(index);
                }
            }
            if (matchingRows.empty() && (category != HierarchyCategory::Zones || !hierarchyFilter_.empty()))
            {
                continue;
            }

            visibleHierarchyRows_.push_back({true, category, 0});
            const auto categoryIndex = static_cast<std::size_t>(category);
            if (!hierarchyFilter_.empty() ||
                !collapsedHierarchyCategories_[categoryIndex])
            {
                int hiddenBelowDepth = -1;
                for (const auto rowIndex : matchingRows)
                {
                    const auto& row = hierarchyRows_[rowIndex];
                    if (hierarchyFilter_.empty() && hiddenBelowDepth >= 0)
                    {
                        if (row.depth > hiddenBelowDepth)
                        {
                            continue;
                        }
                        hiddenBelowDepth = -1;
                    }

                    visibleHierarchyRows_.push_back(
                        {false, category, rowIndex});
                    if (hierarchyFilter_.empty() &&
                        HierarchyRowHasChildren(rowIndex) &&
                        collapsedHierarchyEntities_.count(row.entity) != 0)
                    {
                        hiddenBelowDepth = row.depth;
                    }
                }
            }
        }

        const std::size_t capacity = HierarchyRowCapacity(height_);
        const std::size_t maximumScroll = visibleHierarchyRows_.size() > capacity
            ? visibleHierarchyRows_.size() - capacity
            : 0;
        hierarchyScrollRow_ = filterChanged
            ? 0
            : std::min(hierarchyScrollRow_, maximumScroll);

        // A newly created or viewport-selected entity must be revealed even
        // when its alphabetic position is below the first screenful.
        const auto selected = std::find_if(
            visibleHierarchyRows_.begin(),
            visibleHierarchyRows_.end(),
            [this](const VisibleHierarchyItem& item)
            {
                return !item.header &&
                    hierarchyRows_[item.rowIndex].selected;
            });
        if (selected != visibleHierarchyRows_.end())
        {
            const std::size_t selectedRow = static_cast<std::size_t>(
                std::distance(visibleHierarchyRows_.begin(), selected));
            if (selectedRow < hierarchyScrollRow_)
            {
                hierarchyScrollRow_ = selectedRow;
            }
            else if (selectedRow >= hierarchyScrollRow_ + capacity)
            {
                hierarchyScrollRow_ = selectedRow - capacity + 1;
            }
        }
    }

    void RenegadeStudioChrome::RebuildVisibleAssetFolders()
    {
        visibleAssetFolderRows_.clear();
        for (std::size_t index = 0;
            index < assetBrowserFolders_.size();
            ++index)
        {
            const auto& folder = assetBrowserFolders_[index];
            bool hidden = false;
            for (const auto& collapsed : collapsedAssetFolders_)
            {
                if (IsAssetDescendant(folder.relativePath, collapsed))
                {
                    hidden = true;
                    break;
                }
            }
            if (!hidden)
            {
                visibleAssetFolderRows_.push_back(index);
            }
        }
        assetBrowserFolderScrollRow_ = std::min(
            assetBrowserFolderScrollRow_,
            visibleAssetFolderRows_.empty()
                ? std::size_t(0)
                : visibleAssetFolderRows_.size() - 1);
    }

    void RenegadeStudioChrome::OnHierarchySelected(
        std::function<void(std::uint64_t, bool)> callback)
    {
        hierarchySelected_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnToolSelected(
        std::function<void(int)> callback)
    {
        toolSelected_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnAction(
        std::function<void(Action)> callback)
    {
        action_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnDrawerChanged(
        std::function<void(int)> callback)
    {
        drawerChanged_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnAssetBrowserFolderSelected(
        std::function<void(const std::string&)> callback)
    {
        assetBrowserFolderSelected_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnAssetBrowserItemSelected(
        std::function<void(const std::string&)> callback)
    {
        assetBrowserItemSelected_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnAssetBrowserItemDropped(
        std::function<void(const std::string&, float, float)> callback)
    {
        assetBrowserItemDropped_ = std::move(callback);
    }

    void RenegadeStudioChrome::OnLayoutChanged(
        std::function<void(float, float, float, bool)> callback)
    {
        layoutChanged_ = std::move(callback);
    }

    XMFLOAT4 RenegadeStudioChrome::ViewportBounds() const noexcept
    {
        return XMFLOAT4(
            hierarchyWidth_,
            TopBarHeight + SceneTabsHeight,
            width_ - inspectorWidth_ - assistantDockWidth_,
            height_ - BottomTabsHeight - StatusBarHeight -
                (activeBottomTab_ >= 0 ? drawerHeight_ : 0.0f));
    }

    float RenegadeStudioChrome::HierarchyWidth() const noexcept
    {
        return hierarchyWidth_;
    }

    float RenegadeStudioChrome::InspectorWidth() const noexcept
    {
        return inspectorWidth_;
    }

    float RenegadeStudioChrome::DrawerHeight() const noexcept
    {
        return drawerHeight_;
    }

    void RenegadeStudioChrome::DrawMaterialGhost(wi::ecs::Entity id, float x, float y,
        wi::graphics::CommandList cmd) const
    {
        auto* session = bridge::StudioSession::Current();
        if (!session || !materialGallery_ || !materialGallery_->pipeline.IsValid()) return;
        const auto* m = session->Scenes().GetScene().materials.GetComponent(id);
        if (m) materialGallery_->Sphere(*m,x,y,46.f,width_,height_,cmd);
    }

    bool RenegadeStudioChrome::ConsumedPointerThisFrame() const noexcept
    {
        return pointerConsumed_;
    }

    std::vector<icons::Control> RenegadeStudioChrome::ToolbarControls() const
    {
        std::vector<icons::Control> c;
        const char* tools[]={"select","move","rotate","scale"};
        const bool compact = ui::CompactSceneTools(width_);
        const float side=compact?28.f:32.f, step=side+4.f;
        for(int i=0;i<4;++i)c.push_back({i,tools[i],{compact?588.f+i*step:600.f+i*step,16,side,side},true,activeTool_==i,i==1?"Move / Translate (W)":i==2?"Rotate (E)":i==3?"Scale (R)":"Select"});
        if(!compact) {
        c.push_back({4,"undo",{756,16,32,32},true,false,"Undo (Ctrl+Z)"});
        c.push_back({5,"redo",{792,16,32,32},true,false,"Redo (Ctrl+Y)"});
        c.push_back({6,"save",{828,16,32,32},true,false,"Save (Ctrl+S)"});
        }
        const float start=width_-268.f;
        const float playWidth = ui::TestGameWidth(width_);
        c.push_back({7,testLevelState_==TestLevelState::Running?"stop":"play",
            {start - 12.f - playWidth,16,playWidth,32},testLevelState_!=TestLevelState::Starting,false,
            testLevelState_==TestLevelState::Starting?"Starting Test Game":testLevelState_==TestLevelState::Running?"Stop Test Game":"Test Game"});
        const char* modes[]={"scene","environment","terrain","vegetation","render","physics"};
        const bool active[]={IsSceneWorkspaceActive()&&!physicsWorkspaceActive_,environmentWorkspaceActive_,terrainWorkspaceActive_ && !vegetationWorkspace_,terrainWorkspaceActive_ && vegetationWorkspace_,renderWorkspaceActive_,physicsWorkspaceActive_};
        for(int i=0;i<6;++i)c.push_back({8+i,modes[i],{start+i*36.f,16,32,32},true,active[i]});
        c.push_back({14,"link",{start+216.f,16,32,32},testLevelState_==TestLevelState::Idle,false,"Weapon Editor"});
        return c;
    }

    void RenegadeStudioChrome::Update(
        const wi::Canvas& canvas,
        const float dt)
    {
        Widget::Update(canvas, dt);
        if (dt > 0.0f)
        {
            fpsSampleTime_ += dt;
            ++fpsSampleFrames_;
            if (fpsSampleTime_ >= 0.25f)
            {
                displayedFps_ = static_cast<float>(fpsSampleFrames_) /
                    fpsSampleTime_;
                fpsSampleTime_ = 0.0f;
                fpsSampleFrames_ = 0;
            }
        }
        materialPress_ = wi::ecs::INVALID_ENTITY;
        pointerConsumed_ = false;
        const int toolbarCommand=toolbarInteraction_.Update(ToolbarControls(),dt,IsEnabled()&&IsVisible()&&!HasOpenMenuPopup());
        if(toolbarInteraction_.Consumed()) {
            pointerConsumed_=true;
            if(toolbarCommand>=0) {
                if(toolbarCommand<4) {if(toolSelected_)toolSelected_(toolbarCommand);}
                else if(action_) {
                    const Action actions[]={Action::Undo,Action::Redo,Action::Save,
                        testLevelState_==TestLevelState::Running?Action::TestLevelStop:Action::TestLevelPlay,
                        Action::SceneWorkspace,Action::EnvironmentWorkspace,Action::TerrainWorkspace,Action::VegetationWorkspace,
                        Action::RenderWorkspace,Action::PhysicsWorkspace,Action::OpenWeaponEditor};
                    action_(actions[toolbarCommand-4]);
                }
            }
            return;
        }
        if(menuGesture_.Target()>=0)
        {
            pointerConsumed_=true;
            if (!IsEnabled() || dt <= 0 || wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE))
            {
                menuGesture_.Cancel();activeMenu_=-1;activeViewportMenu_=-1;Deactivate();return;
            }
            if(wi::input::Release(wi::input::MOUSE_BUTTON_LEFT))
            {
                const int action=menuGesture_.Release(HitMenuItem(wi::input::GetPointer()));
                activeMenu_=-1;activeViewportMenu_=-1;
                Deactivate();
                if(action>=0)InvokeMenuItem(action/32,action%32);
            }
            else if(!wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
            { menuGesture_.Cancel(); activeMenu_=-1; activeViewportMenu_=-1; Deactivate(); }
            return;
        }
        if(activeMenu_>=0 && wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) &&
            wi::input::GetPointer().y>=TopBarHeight &&
            HitMenuItem(wi::input::GetPointer())<0)
        {
            // Dismissal owns the complete click, including hierarchy/canvas input.
            activeMenu_=-1;activeViewportMenu_=-1;
            pointerConsumed_=true;Deactivate();return;
        }
        // A popup owns its item press before splitters or hierarchy tracks below it.
        if (HasOpenMenuPopup() && wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
        {
            const int item=HitMenuItem(wi::input::GetPointer());
            if(item>=0 && !(item/32==5 && item%32<2))
            {
                menuGesture_.Begin(item);
                pointerConsumed_=true;
                return;
            }
        }
        const XMFLOAT4 layoutPointer = wi::input::GetPointer();
        const float inspectorEdge = width_ - inspectorWidth_ - assistantDockWidth_;
        const float bottomTabsEdge =
            height_ - BottomTabsHeight - StatusBarHeight;
        const float drawerEdge = bottomTabsEdge - drawerHeight_;
        hoveredSplitter_ = 0;
        if (layoutPointer.y >= TopBarHeight &&
            layoutPointer.y < height_ - StatusBarHeight)
        {
            if (std::abs(layoutPointer.x - hierarchyWidth_) <= 4.0f)
            {
                hoveredSplitter_ = 1;
            }
            else if (std::abs(layoutPointer.x - inspectorEdge) <= 4.0f)
            {
                hoveredSplitter_ = 2;
            }
        }
        if (activeBottomTab_ >= 0 &&
            layoutPointer.x > hierarchyWidth_ &&
            layoutPointer.x < inspectorEdge &&
            std::abs(layoutPointer.y - drawerEdge) <= 4.0f)
        {
            hoveredSplitter_ = 3;
        }

        if (resizingPanel_ != 0)
        {
            const int activeSplitter = resizingPanel_;
            if (wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
            {
                if (resizingPanel_ == 1)
                {
                    SetPanelSizes(
                        layoutPointer.x,
                        inspectorWidth_,
                        drawerHeight_);
                }
                else if (resizingPanel_ == 2)
                {
                    SetPanelSizes(
                        hierarchyWidth_,
                        width_ - assistantDockWidth_ - layoutPointer.x,
                        drawerHeight_);
                }
                else
                {
                    SetPanelSizes(
                        hierarchyWidth_,
                        inspectorWidth_,
                        bottomTabsEdge - layoutPointer.y);
                }
                if (layoutChanged_)
                {
                    layoutChanged_(
                        hierarchyWidth_,
                        inspectorWidth_,
                        drawerHeight_,
                        false);
                }
            }
            else
            {
                if (layoutChanged_)
                {
                    layoutChanged_(
                        hierarchyWidth_,
                        inspectorWidth_,
                        drawerHeight_,
                        true);
                }
                resizingPanel_ = 0;
            }
            wi::input::SetCursor(
                activeSplitter == 3
                    ? wi::input::CURSOR_RESIZE_NS
                    : wi::input::CURSOR_RESIZE_EW);
            pointerConsumed_ = true;
            hitBox = wi::primitive::Hitbox2D(
                XMFLOAT2(-1.0f, -1.0f),
                XMFLOAT2(0.0f, 0.0f));
            return;
        }
        if (hoveredSplitter_ != 0)
        {
            wi::input::SetCursor(
                hoveredSplitter_ == 3
                    ? wi::input::CURSOR_RESIZE_NS
                    : wi::input::CURSOR_RESIZE_EW);
            if (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
            {
                resizingPanel_ = hoveredSplitter_;
                pointerConsumed_ = true;
                hitBox = wi::primitive::Hitbox2D(
                    XMFLOAT2(-1.0f, -1.0f),
                    XMFLOAT2(0.0f, 0.0f));
                return;
            }
        }

        const float hierarchySearchY =
            TopBarHeight + PanelHeaderHeight + 10.0f;
        const float hierarchyRowsTop = hierarchySearchY + 42.0f;
        const float hierarchyRowsBottom = height_ - StatusBarHeight - 8.0f;
        const std::size_t hierarchyCapacity = HierarchyRowCapacity(height_);
        const std::size_t hierarchyMaximumScroll =
            visibleHierarchyRows_.size() > hierarchyCapacity
                ? visibleHierarchyRows_.size() - hierarchyCapacity
                : 0;

        // The visual hierarchy thumb is intentionally narrow, but its drag hit
        // target is wider. It stays clear of the panel-resize splitter and owns
        // the pointer for the complete LMB gesture so row selection cannot fire
        // underneath a scrollbar drag.
        if (hierarchyMaximumScroll > 0)
        {
            const float trackHeight = hierarchyRowsBottom - hierarchyRowsTop;
            const float thumbHeight = std::max(
                24.0f,
                trackHeight * static_cast<float>(hierarchyCapacity) /
                    static_cast<float>(visibleHierarchyRows_.size()));
            const float thumbY = hierarchyRowsTop +
                (trackHeight - thumbHeight) *
                    static_cast<float>(hierarchyScrollRow_) /
                    static_cast<float>(hierarchyMaximumScroll);
            constexpr float scrollbarHitWidth = 10.0f;
            const float scrollbarHitLeft = hierarchyWidth_ - 16.0f;
            const float scrollbarHitRight =
                scrollbarHitLeft + scrollbarHitWidth;

            if (hierarchyScrollbarDragging_)
            {
                if (wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
                {
                    const float travel = std::max(1.0f,
                        trackHeight - thumbHeight);
                    const float localY = std::clamp(
                        layoutPointer.y - hierarchyScrollbarDragOffsetY_ -
                            hierarchyRowsTop,
                        0.0f,
                        travel);
                    hierarchyScrollRow_ = std::min(
                        hierarchyMaximumScroll,
                        static_cast<std::size_t>(std::lround(
                            localY / travel *
                            static_cast<float>(hierarchyMaximumScroll))));
                    wi::input::SetCursor(wi::input::CURSOR_HAND);
                    pointerConsumed_ = true;
                    hitBox = wi::primitive::Hitbox2D(
                        XMFLOAT2(-1.0f, -1.0f),
                        XMFLOAT2(0.0f, 0.0f));
                    return;
                }
                hierarchyScrollbarDragging_ = false;
                pointerConsumed_ = true;
                hitBox = wi::primitive::Hitbox2D(
                    XMFLOAT2(-1.0f, -1.0f),
                    XMFLOAT2(0.0f, 0.0f));
                return;
            }

            if (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) &&
                layoutPointer.x >= scrollbarHitLeft &&
                layoutPointer.x < scrollbarHitRight &&
                layoutPointer.y >= thumbY &&
                layoutPointer.y < thumbY + thumbHeight)
            {
                hierarchyScrollbarDragging_ = true;
                hierarchyScrollbarDragOffsetY_ = layoutPointer.y - thumbY;
                wi::input::SetCursor(wi::input::CURSOR_HAND);
                pointerConsumed_ = true;
                hitBox = wi::primitive::Hitbox2D(
                    XMFLOAT2(-1.0f, -1.0f),
                    XMFLOAT2(0.0f, 0.0f));
                return;
            }
        }
        else
        {
            hierarchyScrollbarDragging_ = false;
        }

        if (layoutPointer.x >= 8.0f &&
            layoutPointer.x < hierarchyWidth_ - 8.0f &&
            layoutPointer.y >= hierarchyRowsTop &&
            layoutPointer.y < hierarchyRowsBottom &&
            std::abs(layoutPointer.z) > 0.1f)
        {
            if (layoutPointer.z > 0.0f)
            {
                hierarchyScrollRow_ = hierarchyScrollRow_ > 0
                    ? hierarchyScrollRow_ - 1
                    : 0;
            }
            else
            {
                hierarchyScrollRow_ = std::min(
                    hierarchyScrollRow_ + 1,
                    hierarchyMaximumScroll);
            }
            pointerConsumed_ = true;
        }

        if (activeBottomTab_ == 4 && materialGallery_ && !resizingPanel_ && !HasOpenMenuPopup())
        {
            materialPress_ = materialGallery_->Update(hierarchyWidth_, drawerEdge, inspectorEdge-hierarchyWidth_,
                drawerHeight_, layoutPointer, wi::input::Press(wi::input::MOUSE_BUTTON_LEFT));
            if (layoutPointer.y >= drawerEdge && layoutPointer.y < bottomTabsEdge &&
                layoutPointer.x >= hierarchyWidth_ && layoutPointer.x < inspectorEdge)
                pointerConsumed_ = true;
        }
        if (activeBottomTab_ == 0) UpdateTextureSamples();
        if (activeBottomTab_ == 0 && std::abs(layoutPointer.z) > 0.1f)
        {
            const float drawerTop = bottomTabsEdge - drawerHeight_;
            const float bodyTop = drawerTop + 79.0f;
            const float bodyBottom = bottomTabsEdge - 6.0f;
            const float browserWidth = inspectorEdge - hierarchyWidth_;
            const float folderPaneWidth = AssetBrowserFoldersVisible()
                ? std::clamp(browserWidth * 0.28f, 190.0f, 270.0f)
                : 28.0f;
            if (layoutPointer.y >= bodyTop &&
                layoutPointer.y < bodyBottom &&
                layoutPointer.x >= hierarchyWidth_ &&
                layoutPointer.x < inspectorEdge)
            {
                const bool up = layoutPointer.z > 0.0f;
                if (AssetBrowserFoldersVisible() &&
                    layoutPointer.x < hierarchyWidth_ + folderPaneWidth)
                {
                    const std::size_t capacity = static_cast<std::size_t>(
                        std::max(
                            1.0f,
                            std::floor(
                                (bodyBottom - bodyTop) /
                                AssetFolderRowHeight)));
                    const std::size_t maximum =
                        visibleAssetFolderRows_.size() > capacity
                            ? visibleAssetFolderRows_.size() - capacity
                            : 0;
                    assetBrowserFolderScrollRow_ = up
                        ? (assetBrowserFolderScrollRow_ > 0
                            ? assetBrowserFolderScrollRow_ - 1
                            : 0)
                        : std::min(
                            assetBrowserFolderScrollRow_ + 1,
                            maximum);
                }
                else
                {
                    const float gridX =
                        hierarchyWidth_ + folderPaneWidth + 12.0f;
                    const float gridWidth = inspectorEdge - gridX - 12.0f;
                    const int columns = std::max(
                        1,
                        static_cast<int>(
                            (gridWidth + AssetCardGap) /
                            (AssetCardWidth + AssetCardGap)));
                    const std::size_t rowCount =
                        (assetBrowserAssets_.size() +
                            static_cast<std::size_t>(columns) - 1) /
                        static_cast<std::size_t>(columns);
                    const std::size_t visibleRows =
                        static_cast<std::size_t>(std::max(
                            1.0f,
                            std::floor(
                                (bodyBottom - bodyTop) /
                                (AssetCardHeight + AssetCardGap))));
                    const std::size_t maximum =
                        rowCount > visibleRows
                            ? rowCount - visibleRows
                            : 0;
                    assetBrowserAssetScrollRow_ = up
                        ? (assetBrowserAssetScrollRow_ > 0
                            ? assetBrowserAssetScrollRow_ - 1
                            : 0)
                        : std::min(
                            assetBrowserAssetScrollRow_ + 1,
                            maximum);
                }
                pointerConsumed_ = true;
            }
        }

        if (assetBrowserDragCandidate_)
        {
            const XMFLOAT4 dragPointer = wi::input::GetPointer();
            if (wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
            {
                const float dx = dragPointer.x - assetBrowserDragStart_.x;
                const float dy = dragPointer.y - assetBrowserDragStart_.y;
                if (!assetBrowserDragging_ && dx * dx + dy * dy >= 36.0f)
                    assetBrowserDragging_ = true;
                if (assetBrowserDragging_)
                {
                    wi::input::SetCursor(wi::input::CURSOR_HAND);
                    pointerConsumed_ = true;
                }
            }
            else if (wi::input::Release(wi::input::MOUSE_BUTTON_LEFT))
            {
                const bool dropped = assetBrowserDragging_;
                const std::string path = assetBrowserDragPath_;
                assetBrowserDragCandidate_ = false;
                assetBrowserDragging_ = false;
                assetBrowserDragPath_.clear();
                if (dropped && assetBrowserItemDropped_)
                    assetBrowserItemDropped_(
                        path, dragPointer.x, dragPointer.y);
                pointerConsumed_ = dropped;
            }
            else
            {
                assetBrowserDragCandidate_ = false;
                assetBrowserDragging_ = false;
                assetBrowserDragPath_.clear();
            }
        }
        if (wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE))
        {
            activeMenu_ = -1;
            activeViewportMenu_ = -1;
            if (activeBottomTab_ >= 0)
            {
                SetActiveBottomTab(-1, true);
            }
        }
        if (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
        {
            const XMFLOAT4 pointer = wi::input::GetPointer();
            const float x = pointer.x;
            const float y = pointer.y;
            const float viewportTop = TopBarHeight + SceneTabsHeight;
            const float inspectorX = width_ - inspectorWidth_ - assistantDockWidth_;
            const float bottomTabsTop =
                height_ - BottomTabsHeight - StatusBarHeight;
            const float drawerTop = bottomTabsTop - drawerHeight_;
            bool consumed = false;
            bool drawerTabInteraction = false;

            constexpr std::array<const char*, 6> menus = {
                "File", "Edit", "Add", "View", "Build", "Window"};
            std::array<float, 6> menuPositions = {};
            float menuX = 222.0f;
            for (std::size_t index = 0; index < menus.size(); ++index)
            {
                menuPositions[index] = menuX;
                const float menuWidth =
                    std::string(menus[index]).size() * 8.0f + 25.0f;
                if (x >= menuX - 8.0f && x < menuX + menuWidth - 8.0f &&
                    y >= 0.0f && y < TopBarHeight)
                {
                    activeMenu_ = activeMenu_ == static_cast<int>(index)
                        ? -1
                        : static_cast<int>(index);
                    activeViewportMenu_ = -1;
                    consumed = true;
                }
                menuX += menuWidth;
            }

            if (!consumed && activeMenu_ >= 0)
            {
                constexpr float popupWidth = 226.0f;
                constexpr float itemHeight = 30.0f;
                const float popupX = menuPositions[activeMenu_] - 8.0f;
                const int item = static_cast<int>(
                    (y - TopBarHeight) / itemHeight);
                const bool inPopup = x >= popupX &&
                    x < popupX + popupWidth && y >= TopBarHeight &&
                    y < TopBarHeight +
                        popupItemCounts[activeMenu_] * itemHeight;
                if (inPopup)
                {
                    if (!(activeMenu_==5 && item<2))
                    {
                        menuGesture_.Begin(activeMenu_*32+item);
                    }
                    pointerConsumed_ = true;
                    return;
                }
            }

            float chipX = hierarchyWidth_ + 12.0f;
            constexpr std::array<const char*, 3> chips = {
                "Perspective", "Lit", "Show"};
            for (int index = 0; index < 3; ++index)
            {
                const float chipWidth =
                    std::string(chips[index]).size() * 7.5f + 24.0f;
                if (x >= chipX && x < chipX + chipWidth &&
                    y >= viewportTop + 10.0f && y < viewportTop + 38.0f)
                {
                    activeViewportMenu_ = activeViewportMenu_ == index
                        ? -1
                        : index;
                    activeMenu_ = -1;
                    consumed = true;
                }
                chipX += chipWidth + 6.0f;
            }
            if (!consumed && activeViewportMenu_ == 2)
            {
                const int item = HitMenuItem(wi::input::GetPointer());
                if (item >= 0)
                {
                    // Use the same hold/release/cancel ownership as main menus.
                    menuGesture_.Begin(item);
                }
                else
                {
                    activeViewportMenu_ = -1;
                }
                pointerConsumed_ = true;
                return;
            }

            const float searchY = TopBarHeight + PanelHeaderHeight + 10.0f;
            const float rowsTop = searchY + 42.0f;
            const float rowsBottom = height_ - StatusBarHeight - 8.0f;
            if (x >= 8.0f && x < hierarchyWidth_ - 8.0f &&
                y >= rowsTop && y < rowsBottom)
            {
                const auto visibleIndex = hierarchyScrollRow_ +
                    static_cast<std::size_t>(
                        (y - rowsTop) / HierarchyRowHeight);
                if (visibleIndex < visibleHierarchyRows_.size())
                {
                    const auto item = visibleHierarchyRows_[visibleIndex];
                    if (item.header && item.category == HierarchyCategory::Zones &&
                        x >= hierarchyWidth_ - 72 && x < hierarchyWidth_ - 40)
                    {
                        if (action_) action_(Action::CreateZone);
                        pointerConsumed_ = true;
                        return;
                    }
                    if (item.header)
                    {
                        const auto categoryIndex =
                            static_cast<std::size_t>(item.category);
                        const bool opening =
                            collapsedHierarchyCategories_[categoryIndex];
                        collapsedHierarchyCategories_.fill(true);
                        if (opening)
                            collapsedHierarchyCategories_[categoryIndex] = false;
                        SetHierarchyFilter(hierarchyFilter_);
                    }
                    else
                    {
                        const auto& row = hierarchyRows_[item.rowIndex];
                        // Disclosure is owned by the chevron hit area only. A
                        // row click selects; it must never also collapse or
                        // expand the object being selected.
                        const float disclosureRight = HierarchyIndent(hierarchyWidth_, row.depth) + 15.f;
                        if (HierarchyRowHasChildren(item.rowIndex) &&
                            x < disclosureRight)
                        {
                            const bool opening =
                                collapsedHierarchyEntities_.count(row.entity) != 0;
                            if (opening)
                            {
                                ResetHierarchyDisclosureToSelection();
                                collapsedHierarchyCategories_.fill(true);
                                collapsedHierarchyCategories_[
                                    static_cast<std::size_t>(row.category)] = false;
                                collapsedHierarchyEntities_.erase(row.entity);
                                int ancestorDepth = row.depth;
                                for (std::size_t index = item.rowIndex;
                                    index-- > 0 && ancestorDepth > 0;)
                                {
                                    const auto& ancestor = hierarchyRows_[index];
                                    if (ancestor.category == row.category &&
                                        ancestor.depth < ancestorDepth)
                                    {
                                        collapsedHierarchyEntities_.erase(ancestor.entity);
                                        ancestorDepth = ancestor.depth;
                                    }
                                }
                            }
                            else if (!row.selected)
                            {
                                collapsedHierarchyEntities_.insert(row.entity);
                            }
                            SetHierarchyFilter(hierarchyFilter_);
                        }
                        if (hierarchySelected_)
                        {
                            hierarchySelected_(row.entity,
                                x >= disclosureRight && wi::input::IsDoubleClicked());
                        }
                    }
                    consumed = true;
                }
            }

            if (x >= hierarchyWidth_ &&
                x < inspectorX &&
                y >= bottomTabsTop && y < bottomTabsTop + BottomTabsHeight)
            {
                if (x >= inspectorX - 34.0f)
                {
                    SetActiveBottomTab(
                        activeBottomTab_ >= 0 ? -1 : 0,
                        true);
                    consumed = true;
                    drawerTabInteraction = true;
                }
                float tabX = hierarchyWidth_;
                for (const auto& tab : DrawerTabs)
                {
                    if (drawerTabInteraction) break;
                    const float tabWidth = TabWidth(tab, inspectorX - hierarchyWidth_);
                    const int index = tab.id;
                    if (x >= tabX && x < tabX + tabWidth)
                    {
                        SetActiveBottomTab(
                            activeBottomTab_ == index ? -1 : index,
                            true);
                        activeMenu_ = -1;
                        activeViewportMenu_ = -1;
                        consumed = true;
                        drawerTabInteraction = true;
                        break;
                    }
                    tabX += tabWidth;
                }
            }

            if (activeBottomTab_ >= 0 &&
                x >= inspectorX - 38.0f && x < inspectorX - 8.0f &&
                y >= drawerTop + 7.0f && y < drawerTop + 35.0f)
            {
                SetActiveBottomTab(-1, true);
                consumed = true;
                drawerTabInteraction = true;
            }

            if (!consumed && activeBottomTab_ == 0 &&
                x >= hierarchyWidth_ && x < inspectorX &&
                y >= drawerTop + 43.0f && y < bottomTabsTop)
            {
                const float browserWidth = inspectorX - hierarchyWidth_;
                const float folderPaneWidth = AssetBrowserFoldersVisible()
                    ? std::clamp(browserWidth * 0.28f, 190.0f, 270.0f)
                    : 28.0f;
                const float bodyTop = drawerTop + 79.0f;
                const float bodyBottom = bottomTabsTop - 6.0f;

                if (!PickingTexture() && x >= hierarchyWidth_ + 13.0f &&
                    x < hierarchyWidth_ + 35.0f &&
                    y >= drawerTop + 47.0f && y < drawerTop + 70.0f)
                {
                    assetBrowserFoldersVisible_ =
                        !assetBrowserFoldersVisible_;
                    consumed = true;
                }
                else if (AssetBrowserFoldersVisible() &&
                    x < hierarchyWidth_ + folderPaneWidth &&
                    y >= bodyTop && y < bodyBottom)
                {
                    const std::size_t visibleIndex =
                        assetBrowserFolderScrollRow_ +
                        static_cast<std::size_t>(
                            (y - bodyTop) / AssetFolderRowHeight);
                    if (visibleIndex < visibleAssetFolderRows_.size())
                    {
                        const std::size_t folderIndex =
                            visibleAssetFolderRows_[visibleIndex];
                        const auto& folder =
                            assetBrowserFolders_[folderIndex];
                        const float arrowEdge =
                            hierarchyWidth_ + 18.0f +
                            std::max(0, folder.depth) * 14.0f;
                        if (x < arrowEdge + 15.0f)
                        {
                            const bool opening = collapsedAssetFolders_.count(
                                folder.relativePath) != 0;
                            if (opening)
                            {
                                collapsedAssetFolders_.clear();
                                for (std::size_t index = 0;
                                    index + 1 < assetBrowserFolders_.size(); ++index)
                                {
                                    const auto& candidate = assetBrowserFolders_[index];
                                    const auto& next = assetBrowserFolders_[index + 1];
                                    if (next.depth > candidate.depth)
                                        collapsedAssetFolders_.insert(candidate.relativePath);
                                }
                                for (auto item = collapsedAssetFolders_.begin();
                                    item != collapsedAssetFolders_.end();)
                                {
                                    if (*item == folder.relativePath ||
                                        IsAssetDescendant(folder.relativePath, *item))
                                    {
                                        item = collapsedAssetFolders_.erase(item);
                                    }
                                    else
                                    {
                                        ++item;
                                    }
                                }
                            }
                            else
                            {
                                collapsedAssetFolders_.insert(folder.relativePath);
                            }
                            RebuildVisibleAssetFolders();
                        }
                        else if (assetBrowserFolderSelected_)
                        {
                            assetBrowserFolderSelected_(
                                folder.relativePath);
                        }
                        consumed = true;
                    }
                }
                else if (y >= bodyTop && y < bodyBottom)
                {
                    const float gridX =
                        hierarchyWidth_ + folderPaneWidth + 12.0f;
                    const float gridWidth = inspectorX - gridX - 12.0f;
                    const int columns = std::max(
                        1,
                        static_cast<int>(
                            (gridWidth + AssetCardGap) /
                            (AssetCardWidth + AssetCardGap)));
                    if (x >= gridX)
                    {
                        const int column = static_cast<int>(
                            (x - gridX) /
                            (AssetCardWidth + AssetCardGap));
                        const int visibleRow = static_cast<int>(
                            (y - bodyTop) /
                            (AssetCardHeight + AssetCardGap));
                        if (column >= 0 && column < columns &&
                            visibleRow >= 0)
                        {
                            const std::size_t assetIndex =
                                (assetBrowserAssetScrollRow_ +
                                    static_cast<std::size_t>(visibleRow)) *
                                    static_cast<std::size_t>(columns) +
                                static_cast<std::size_t>(column);
                            if (assetIndex < assetBrowserAssets_.size())
                            {
                                const auto& asset =
                                    assetBrowserAssets_[assetIndex];
                                assetBrowserSelectedPath_ =
                                    asset.relativePath;
                                if (!asset.directory)
                                {
                                    assetBrowserDragCandidate_ = true;
                                    assetBrowserDragging_ = false;
                                    assetBrowserDragPath_ = asset.relativePath;
                                    assetBrowserDragStart_ = XMFLOAT2(x, y);
                                }
                                if (asset.directory &&
                                    assetBrowserFolderSelected_)
                                {
                                    assetBrowserFolderSelected_(
                                        asset.relativePath);
                                }
                                else if (assetBrowserItemSelected_)
                                {
                                    assetBrowserItemSelected_(
                                        asset.relativePath);
                                }
                                consumed = true;
                            }
                        }
                    }
                }
            }

            const bool insideDrawer = activeBottomTab_ >= 0 &&
                x >= hierarchyWidth_ && x < inspectorX &&
                y >= drawerTop && y < bottomTabsTop;
            if (!insideDrawer && !drawerTabInteraction &&
                activeBottomTab_ >= 0)
            {
                SetActiveBottomTab(-1, true);
            }
            if (!consumed)
            {
                activeMenu_ = -1;
                activeViewportMenu_ = -1;
            }
            pointerConsumed_ = consumed || drawerTabInteraction ||
                insideDrawer;
        }
        state=HasOpenMenuPopup()?wi::gui::FOCUS:wi::gui::IDLE;
        hitBox = wi::primitive::Hitbox2D(
            XMFLOAT2(-1.0f, -1.0f),
            XMFLOAT2(0.0f, 0.0f));
    }

    void RenegadeStudioChrome::RenderAssetBrowser(
        const float drawerTop,
        const float inspectorX,
        const wi::graphics::CommandList cmd) const
    {
        const float browserWidth = inspectorX - hierarchyWidth_;
        const float toolbarY = drawerTop + 46.0f;
        const float bodyTop = drawerTop + 79.0f;
        const float bodyBottom =
            height_ - BottomTabsHeight - StatusBarHeight - 6.0f;
        const float folderPaneWidth = AssetBrowserFoldersVisible()
            ? std::clamp(browserWidth * 0.28f, 190.0f, 270.0f)
            : 28.0f;

        if (!PickingTexture())
        {
            DrawBorderedRect(hierarchyWidth_ + 13.f, toolbarY, 22.f, 23.f, Surface2, Border, cmd);
            DrawText(assetBrowserFoldersVisible_ ? "<" : ">", hierarchyWidth_ + 20.f,
                toolbarY + 7.f, 9, TextStrong, cmd);
        }

        const float statusWidth = 82.0f;
        const float searchWidth = std::clamp(
            browserWidth * 0.22f,
            150.0f,
            260.0f);
        const float searchX =
            inspectorX - searchWidth - statusWidth - 26.0f;
        DrawBorderedRect(
            hierarchyWidth_ + 45.0f,
            toolbarY,
            std::max(120.0f, searchX - hierarchyWidth_ - 55.0f),
            23.0f,
            wi::Color(6, 10, 12, 255),
            Border,
            cmd);
        DrawText(
            Ellipsize(assetBrowserCurrentPath_, 64),
            hierarchyWidth_ + 55.0f,
            toolbarY + 7.0f,
            9,
            TextSecondary,
            cmd,
            0.2f,
            0.16f);

        DrawBorderedRect(
            searchX,
            toolbarY,
            searchWidth,
            23.0f,
            wi::Color(6, 10, 12, 255),
            Border,
            cmd);
        DrawText(
            "SEARCH // NEXT SLICE",
            searchX + 9.0f,
            toolbarY + 7.0f,
            9,
            Muted,
            cmd,
            0.2f,
            0.12f);

        DrawBorderedRect(
            inspectorX - statusWidth - 13.0f,
            toolbarY,
            statusWidth,
            23.0f,
            Surface2,
            Border,
            cmd);
        DrawText(
            "LOCAL CONTENT",
            inspectorX - statusWidth - 7.0f,
            toolbarY + 7.0f,
            8,
            TextSecondary,
            cmd,
            0.2f,
            0.16f);

        if (AssetBrowserFoldersVisible())
        {
            DrawRect(
                hierarchyWidth_,
                bodyTop,
                folderPaneWidth,
                bodyBottom - bodyTop,
                wi::Color(6, 10, 12, 245),
                cmd);
            DrawRect(
                hierarchyWidth_ + folderPaneWidth - 1.0f,
                bodyTop,
                1.0f,
                bodyBottom - bodyTop,
                Border,
                cmd);

            const std::size_t capacity =
                static_cast<std::size_t>(std::max(
                    1.0f,
                    std::floor(
                        (bodyBottom - bodyTop) /
                        AssetFolderRowHeight)));
            const std::size_t end = std::min(
                visibleAssetFolderRows_.size(),
                assetBrowserFolderScrollRow_ + capacity);
            for (std::size_t visible = assetBrowserFolderScrollRow_;
                visible < end;
                ++visible)
            {
                const auto& folder = assetBrowserFolders_[
                    visibleAssetFolderRows_[visible]];
                const float y = bodyTop +
                    static_cast<float>(
                        visible - assetBrowserFolderScrollRow_) *
                        AssetFolderRowHeight;
                if (folder.selected)
                {
                    DrawRect(
                        hierarchyWidth_ + 5.0f,
                        y,
                        folderPaneWidth - 10.0f,
                        AssetFolderRowHeight,
                        wi::Color(67, 28, 13, 145),
                        cmd);
                    DrawRect(
                        hierarchyWidth_ + 5.0f,
                        y,
                        2.0f,
                        AssetFolderRowHeight,
                        Forge,
                        cmd);
                }

                const float indent =
                    hierarchyWidth_ + 14.0f +
                    std::max(0, folder.depth) * 14.0f;
                const bool collapsed =
                    collapsedAssetFolders_.count(
                        folder.relativePath) != 0;
                DrawText(
                    collapsed ? ">" : "v",
                    indent,
                    y + 7.0f,
                    8,
                    collapsed ? Muted : Forge,
                    cmd);
                DrawText(
                    Ellipsize(folder.name, 26),
                    indent + 17.0f,
                    y + 6.0f,
                    9,
                    folder.selected ? TextStrong : TextSecondary,
                    cmd,
                    0.1f,
                    0.15f);
            }
        }

        const float gridX =
            hierarchyWidth_ + folderPaneWidth + 12.0f;
        const float gridWidth = inspectorX - gridX - 12.0f;
        const int columns = std::max(
            1,
            static_cast<int>(
                (gridWidth + AssetCardGap) /
                (AssetCardWidth + AssetCardGap)));

        if (assetBrowserAssets_.empty())
        {
            DrawText(
                PickingTexture() ? "No matching textures. Choose Import..." : "THIS FOLDER IS EMPTY",
                gridX + 6.0f,
                bodyTop + 10.0f,
                10,
                Muted,
                cmd,
                0.8f,
                0.14f);
            return;
        }

        const std::size_t first =
            assetBrowserAssetScrollRow_ *
            static_cast<std::size_t>(columns);
        for (std::size_t index = first;
            index < assetBrowserAssets_.size();
            ++index)
        {
            const std::size_t local = index - first;
            const int row = static_cast<int>(
                local / static_cast<std::size_t>(columns));
            const int column = static_cast<int>(
                local % static_cast<std::size_t>(columns));
            const float x = gridX +
                column * (AssetCardWidth + AssetCardGap);
            const float y = bodyTop +
                row * (AssetCardHeight + AssetCardGap);
            if (y + AssetCardHeight > bodyBottom)
            {
                break;
            }

            const auto& asset = assetBrowserAssets_[index];
            const bool selected =
                asset.relativePath == assetBrowserSelectedPath_;
            DrawBorderedRect(
                x,
                y,
                AssetCardWidth,
                AssetCardHeight,
                selected
                    ? theme::Selected
                    : Surface2,
                selected ? Forge : Border,
                cmd);
            DrawRect(
                x + 7.0f,
                y + 7.0f,
                AssetCardWidth - 14.0f,
                68.0f,
                theme::Idle,
                cmd);
            if (asset.thumbnail.IsValid())
            {
                wi::image::Params thumbnailParams(
                    x + 7.0f,
                    y + 7.0f,
                    AssetCardWidth - 14.0f,
                    68.0f);
                thumbnailParams.blendFlag = wi::enums::BLENDMODE_OPAQUE;
                wi::image::Draw(
                    &asset.thumbnail.GetTexture(),
                    thumbnailParams,
                    cmd);
            }
            if (!asset.thumbnail.IsValid())
            {
                DrawText(
                    asset.directory ? "DIR" : asset.typeLabel=="PREFAB" ? "PREFAB" : "FILE",
                    x + 12.0f,
                    y + 15.0f,
                    8,
                    asset.directory ? TextStrong : Forge,
                    cmd,
                    0.4f,
                    0.16f);
            }
            DrawText(
                ElideText(asset.name, AssetCardWidth - 16, 12),
                x + 8.0f,
                y + 79.0f,
                12,
                selected ? TextStrong : TextSecondary,
                cmd,
                0.1f,
                0.16f);
            DrawText(
                ElideText(asset.typeLabel, AssetCardWidth - 16, 10),
                x + 8.0f,
                y + 97.0f,
                7,
                Muted,
                cmd,
                0.2f,
                0.12f);
        }
    }

    void RenegadeStudioChrome::Render(
        const wi::Canvas&,
        const wi::graphics::CommandList cmd) const
    {
        if (!IsVisible())
        {
            return;
        }

        const float viewportTop = TopBarHeight + SceneTabsHeight;
        const float inspectorX = width_ - inspectorWidth_ - assistantDockWidth_;
        const float bottomTabsTop =
            height_ - BottomTabsHeight - StatusBarHeight;
        const float viewportBottom = bottomTabsTop -
            (activeBottomTab_ >= 0 ? drawerHeight_ : 0.0f);
        const float statusTop = height_ - StatusBarHeight;

        // App frame and low-noise industrial shell:
        DrawRect(0.0f, 0.0f, width_, TopBarHeight, Surface0, cmd);
        DrawRect(
            0.0f,
            TopBarHeight - 1.0f,
            width_,
            1.0f,
            Border,
            cmd);
        // Owner-supplied transparent fractured-crest lockup. Preserve its
        // aspect ratio and alpha; the logo never inherits additive UI glow.
        if (brandLockup_.IsValid())
        {
            const auto desc = brandLockup_.GetTexture().GetDesc();
            constexpr float maxWidth = 168.0f;
            constexpr float maxHeight = 52.0f;
            float drawWidth = maxWidth;
            float drawHeight = maxHeight;
            if (desc.width > 0 && desc.height > 0)
            {
                const float aspect =
                    static_cast<float>(desc.width) /
                    static_cast<float>(desc.height);
                drawWidth = drawHeight * aspect;
                if (drawWidth > maxWidth)
                {
                    drawWidth = maxWidth;
                    drawHeight = drawWidth / aspect;
                }
            }
            wi::image::Params logo(
                (204.0f - drawWidth) * 0.5f,
                (TopBarHeight - drawHeight) * 0.5f,
                drawWidth,
                drawHeight);
            logo.blendFlag = wi::enums::BLENDMODE_ALPHA;
            logo.sampleFlag = wi::image::SAMPLEMODE_CLAMP;
            wi::image::Draw(&brandLockup_.GetTexture(), logo, cmd);
        }
        DrawRect(204.0f, 0.0f, 1.0f, TopBarHeight, BorderSoft, cmd);

        // Menus are deliberately quiet. Ember is reserved for active state.
        constexpr std::array<const char*, 6> menus = {
            "File", "Edit", "Add", "View", "Build", "Window"};
        float menuX = 222.0f;
        int menuIndex = 0;
        for (const char* menu : menus)
        {
            const bool active = activeMenu_ == menuIndex;
            DrawText(
                menu,
                menuX,
                25.0f,
                SceneChromeStandardTextSize,
                active ? TextStrong : TextSecondary,
                cmd,
                0.55f,
                0.16f);
            if (active)
            {
                DrawRect(
                    menuX - 8.0f,
                    TopBarHeight - 2.0f,
                    std::string(menu).size() * 8.0f + 17.0f,
                    2.0f,
                    Forge,
                    cmd);
            }
            menuX += std::string(menu).size() * 8.0f + 25.0f;
            ++menuIndex;
        }
        DrawRect(menuX, 0.0f, 1.0f, TopBarHeight, BorderSoft, cmd);

        const auto pointer = wi::input::GetPointer();
        for (const auto& c : ToolbarControls())
        {
            const auto& b = c.bounds;
            const bool hover = icons::Contains(b, pointer) && !HasOpenMenuPopup();
            const bool held = toolbarInteraction_.Held(c.command);
            const bool focus = toolbarInteraction_.Focused(c.command);
            if (c.command != 7 || b.z <= 32.f)
            {
                icons::Button(c, hover, held, focus, cmd);
                continue;
            }
            // The entire labelled control shares the icon's gesture and tooltip.
            const ui::ButtonVisual play{c.enabled, hover, held, true, false};
            const float down = play.Depression();
            const auto face = !c.enabled ? theme::Disabled : held ? theme::Active :
                hover ? theme::Focus : theme::Selected;
            const auto edge = !c.enabled ? Border : focus ? TextStrong : Forge;
            theme::ButtonRect(b.x, b.y, b.z, b.w, edge, cmd, 6);
            theme::ButtonRect(b.x + 1, b.y + 1 + down, b.z - 2, b.w - 2 - down, face, cmd, 5);
            const int size = c.enabled ? SceneChromeStandardTextSize : SceneChromeSmallTextSize;
            const float labelWidth = wi::font::TextWidth(c.title, wi::font::Params(0, 0, size));
            const float x = b.x + (b.z - labelWidth - 24.f) * .5f;
            icons::Draw(c.icon, x, b.y + 7.f + down, 18.f, c.enabled ? theme::AccentHover : Muted, cmd);
            DrawText(c.title, x + 24.f, b.y + 9.f + down, size, c.enabled ? TextStrong : Muted, cmd);
        }

        // Left hierarchy panel:
        DrawRect(
            0.0f,
            TopBarHeight,
            hierarchyWidth_,
            height_ - TopBarHeight - StatusBarHeight,
            Surface0,
            cmd);
        DrawRect(
            hierarchyWidth_ - 1.0f,
            TopBarHeight,
            1.0f,
            height_ - TopBarHeight - StatusBarHeight,
            Border,
            cmd);
        DrawRect(
            0.0f,
            TopBarHeight,
            hierarchyWidth_,
            PanelHeaderHeight,
            Surface2,
            cmd);
        DrawRect(
            0.0f,
            TopBarHeight + PanelHeaderHeight - 1.0f,
            hierarchyWidth_,
            1.0f,
            BorderSoft,
            cmd);
        DrawRoundedRect(12.f, TopBarHeight + 14.f, 3.f, 15.f, 1.5f, Forge, cmd);
        DrawText("Scene hierarchy", 24.f, TopBarHeight + 13.f,
            SceneHierarchyEntityTextSize, TextStrong, cmd);

        // The actual search field owns its text, placeholder and focus.
        const float searchY = TopBarHeight + PanelHeaderHeight + 10.0f;
        icons::Draw("search", 11.f, searchY + 7.f, 17.f, Muted, cmd);

        const float rowsTop = searchY + 42.0f;
        const float rowsBottom = statusTop - 8.0f;
        std::size_t displayIndex = 0;
        for (std::size_t visibleIndex = hierarchyScrollRow_;
             visibleIndex < visibleHierarchyRows_.size();
             ++visibleIndex, ++displayIndex)
        {
            const float rowY =
                rowsTop + displayIndex * HierarchyRowHeight;
            if (rowY + HierarchyRowHeight > rowsBottom)
            {
                break;
            }
            const auto& item = visibleHierarchyRows_[visibleIndex];
            if (item.header)
            {
                const auto categoryIndex =
                    static_cast<std::size_t>(item.category);
                const bool expanded = !hierarchyFilter_.empty() ||
                    !collapsedHierarchyCategories_[categoryIndex];
                const auto itemCount = hierarchyCategoryCounts_[categoryIndex];
                const auto style = CategoryStyle(item.category);
                const bool hover = pointer.x >= 8 && pointer.x < hierarchyWidth_ - 8 &&
                    pointer.y >= rowY && pointer.y < rowY + HierarchyRowHeight && !HasOpenMenuPopup();
                if (expanded || hover)
                    DrawRoundedRect(8.f, rowY + 1.f, hierarchyWidth_ - 16.f,
                        HierarchyRowHeight - 2.f, 4.f, hover ? theme::Focus : Surface2, cmd);
                DrawDisclosure(19.f, rowY + 14.f, expanded, expanded ? Forge : Muted, cmd);
                icons::Draw(style.icon, 31.f, rowY + 6.f, 16.f, expanded ? theme::AccentHover : Forge, cmd);
                DrawText(style.label, 55.f, rowY + 7.f, SceneChromeStandardTextSize,
                    expanded ? TextStrong : TextSecondary, cmd);
                if (item.category == HierarchyCategory::Zones)
                    DrawText("+", hierarchyWidth_ - 60, rowY + 7, SceneChromeStandardTextSize, Forge, cmd);
                DrawText(
                    std::to_string(itemCount),
                    hierarchyWidth_ - 35.0f,
                    rowY + 7.0f,
                    SceneChromeSmallTextSize,
                    Muted,
                    cmd);
                continue;
            }

            const auto& row = hierarchyRows_[item.rowIndex];
            if (row.selected)
            {
                DrawRect(
                    8.0f,
                    rowY,
                    hierarchyWidth_ - 16.0f,
                    HierarchyRowHeight,
                    theme::Selected,
                    cmd);
                DrawRect(
                    8.0f,
                    rowY,
                    2.0f,
                    HierarchyRowHeight,
                    Forge,
                    cmd);
            }
            const float indent = HierarchyIndent(hierarchyWidth_, row.depth);
            const bool hasChildren = HierarchyRowHasChildren(item.rowIndex);
            const bool collapsed = hasChildren &&
                collapsedHierarchyEntities_.count(row.entity) != 0;
            const float hierarchyNameX = indent + 36.f;
            if (hasChildren)
                DrawDisclosure(indent + 6.f, rowY + 14.f, !collapsed, Muted, cmd);
            icons::Draw(hasChildren ? "assets" : CategoryStyle(row.category).icon,
                indent + 15.f, rowY + 6.f, 16.f, row.selected ? theme::AccentHover : Muted, cmd);
            DrawText(
                ElideText(row.name, hierarchyWidth_ - hierarchyNameX - 16.f,
                    SceneHierarchyEntityTextSize),
                hierarchyNameX,
                rowY + 6.0f,
                SceneHierarchyEntityTextSize,
                row.selected ? TextStrong : TextSecondary,
                cmd);
        }

        const std::size_t capacity = HierarchyRowCapacity(height_);
        if (visibleHierarchyRows_.size() > capacity)
        {
            const float trackX = hierarchyWidth_ - 10.0f;
            const float trackHeight = rowsBottom - rowsTop;
            const float thumbHeight = std::max(
                24.0f,
                trackHeight * static_cast<float>(capacity) /
                    static_cast<float>(visibleHierarchyRows_.size()));
            const std::size_t maximumScroll =
                visibleHierarchyRows_.size() - capacity;
            const float thumbY = rowsTop +
                (trackHeight - thumbHeight) *
                    static_cast<float>(hierarchyScrollRow_) /
                    static_cast<float>(maximumScroll);
            DrawRect(trackX, rowsTop, 3.0f, trackHeight, BorderSoft, cmd);
            DrawRect(trackX, thumbY, 3.0f, thumbHeight, Forge, cmd);
        }

        // Scene tab strip and viewport framing:
        DrawRect(
            hierarchyWidth_,
            TopBarHeight,
            inspectorX - hierarchyWidth_,
            SceneTabsHeight,
            wi::Color(8, 12, 15, 255),
            cmd);
        DrawRect(
            hierarchyWidth_,
            viewportTop - 1.0f,
            inspectorX - hierarchyWidth_,
            1.0f,
            Border,
            cmd);
        DrawRect(
            hierarchyWidth_,
            TopBarHeight,
            230.0f,
            SceneTabsHeight,
            Surface2,
            cmd);
        DrawRect(
            hierarchyWidth_,
            TopBarHeight,
            230.0f,
            2.0f,
            Forge,
            cmd);
        DrawText(
            ElideText(sceneName_, 128.f, SceneChromeStandardTextSize) +
                ".WISCENE" + (sceneDirty_ ? " *" : ""),
            hierarchyWidth_ + 14.0f,
            TopBarHeight + 12.0f,
            SceneChromeStandardTextSize,
            Text,
            cmd,
            0.55f);
        DrawText(
            "×",
            hierarchyWidth_ + 211.0f,
            TopBarHeight + 10.0f,
            SceneChromeStandardTextSize,
            Muted,
            cmd);
        DrawRect(
            hierarchyWidth_,
            viewportTop,
            1.0f,
            viewportBottom - viewportTop,
            Border,
            cmd);
        DrawRect(
            hierarchyWidth_,
            viewportTop,
            inspectorX - hierarchyWidth_,
            1.0f,
            BorderSoft,
            cmd);

        // Viewport overlays are chrome, not scene content.
        float chipX = hierarchyWidth_ + 12.0f;
        int chipIndex = 0;
        for (const char* chip : {"Perspective", "Lit", "Show"})
        {
            const float chipWidth = std::string(chip).size() * 7.5f + 24.0f;
            DrawBorderedRect(
                chipX,
                viewportTop + 10.0f,
                chipWidth,
                28.0f,
                wi::Color(22, 22, 25, 235),
                (activeViewportMenu_ == chipIndex || (chipIndex == 2 && viewportViewMode_ != 0)) ? Forge : Border,
                cmd);
            DrawText(
                chip,
                chipX + 10.0f,
                viewportTop + 18.0f,
                SceneChromeSmallTextSize,
                TextSecondary,
                cmd,
                0.65f,
                0.16f);
            chipX += chipWidth + 6.0f;
            ++chipIndex;
        }
        if (!selectionName_.empty())
        {
            const float tagY = viewportBottom - 39.0f;
            DrawRect(
                hierarchyWidth_ + 14.0f,
                tagY,
                2.0f,
                25.0f,
                Forge,
                cmd);
            DrawRect(
                hierarchyWidth_ + 16.0f,
                tagY,
                230.0f,
                25.0f,
                wi::Color(4, 7, 9, 180),
                cmd);
            DrawText(
                "SELECTED: " + selectionName_,
                hierarchyWidth_ + 25.0f,
                tagY + 7.0f,
                SceneChromeSmallTextSize,
                TextSecondary,
                cmd,
                1.0f);
        }

        if (activeBottomTab_ >= 0)
        {
            const float drawerTop = bottomTabsTop - drawerHeight_;
            DrawRect(
                hierarchyWidth_, drawerTop,
                inspectorX - hierarchyWidth_, drawerHeight_,
                theme::Panel, cmd);
            DrawRect(
                hierarchyWidth_, drawerTop,
                inspectorX - hierarchyWidth_, 1.0f, Border, cmd);
            constexpr std::array<const char*, 5> drawerTitles = {
                "PROJECT ASSETS", "CONSOLE", "BUILD OUTPUT", "DIAGNOSTICS", "Scene materials"};
            DrawText(
                activeBottomTab_ == 0 && PickingTexture()
                    ? "Textures  /  " + textureTarget_ : std::string(drawerTitles[activeBottomTab_]),
                hierarchyWidth_ + 16.0f, drawerTop + 15.0f,
                SceneChromeStandardTextSize, TextStrong, cmd, 1.1f, 0.18f);
            DrawText(
                "▼",
                inspectorX - 31.0f,
                drawerTop + 15.0f,
                SceneChromeStandardTextSize,
                TextStrong,
                cmd,
                0.0f,
                0.18f);
            DrawRect(
                hierarchyWidth_ + 16.0f, drawerTop + 38.0f,
                inspectorX - hierarchyWidth_ - 32.0f,
                1.0f, BorderSoft, cmd);
            if (activeBottomTab_ == 0)
            {
                RenderAssetBrowser(drawerTop, inspectorX, cmd);
            }
            else if (activeBottomTab_ == 4 && materialGallery_)
            {
                materialGallery_->Draw(hierarchyWidth_, drawerTop, inspectorX-hierarchyWidth_,
                    drawerHeight_, width_, height_, cmd);
            }
            else if (activeBottomTab_ == 2)
            {
                const std::string outputStatus = statusText_.empty()
                    ? "Build output will appear here."
                    : statusText_;
                const float outputWidth = std::max(
                    120.0f,
                    inspectorX - hierarchyWidth_ - 32.0f);
                const std::size_t outputCharacters =
                    std::max<std::size_t>(
                        20,
                        static_cast<std::size_t>(
                            std::floor(outputWidth / 7.2f)));
                const auto lines = WrapTextLines(
                    outputStatus,
                    outputCharacters);
                float lineY = drawerTop + 55.0f;
                for (const auto& line : lines)
                {
                    if (lineY + 14.0f >= bottomTabsTop - 6.0f)
                    {
                        break;
                    }
                    DrawText(
                        line,
                        hierarchyWidth_ + 16.0f,
                        lineY,
                        SceneChromeSmallTextSize,
                        TextSecondary,
                        cmd,
                        0.0f,
                        0.18f);
                    lineY += 14.0f;
                }
            }
            else
            {
                const std::string message = activeBottomTab_ == 3 && !diagnosticText_.empty()
                    ? diagnosticText_ : activeBottomTab_ == 1
                    ? "Console connected. No messages in this session."
                    : "Runtime diagnostics are shown here when available.";
                const auto lines = WrapTextLines(message,
                    std::max<std::size_t>(20, static_cast<std::size_t>(
                        std::floor((inspectorX - hierarchyWidth_ - 32.0f) / 7.2f))));
                float lineY = drawerTop + 55.0f;
                for (const auto& line : lines)
                {
                    if (lineY + 14.0f >= bottomTabsTop - 6.0f) break;
                    DrawText(line, hierarchyWidth_ + 16.0f, lineY,
                        SceneChromeSmallTextSize, TextSecondary, cmd, 0.0f, 0.18f);
                    lineY += 14.0f;
                }
            }
        }

        // Hidden-until-needed bottom drawer tabs.
        DrawRect(
            hierarchyWidth_,
            bottomTabsTop,
            inspectorX - hierarchyWidth_,
            BottomTabsHeight,
            Surface0,
            cmd);
        DrawRect(
            hierarchyWidth_,
            bottomTabsTop,
            inspectorX - hierarchyWidth_,
            1.0f,
            Border,
            cmd);
        const float available = inspectorX - hierarchyWidth_;
        float bottomX = hierarchyWidth_;
        for (const auto& tab : DrawerTabs)
        {
            const float tabWidth = TabWidth(tab, available);
            const bool active = activeBottomTab_ == tab.id;
            if (active)
                DrawRect(bottomX+6, bottomTabsTop, tabWidth-12, 2.f, Forge, cmd);
            if (available >= 536.f || available < 423.f)
                icons::Draw(tab.icon, bottomX+(available < 423.f ? (tabWidth-16)*.5f : 7.f),
                    bottomTabsTop+8,16.f,active ? theme::AccentHover : Muted,cmd);
            if (available >= 423.f)
                DrawText(tab.title,bottomX+(available >= 536.f ? 27.f : 6.f),bottomTabsTop+9,
                    SceneChromeSmallTextSize,active ? TextStrong : TextSecondary,cmd);
            bottomX += tabWidth;
            DrawRect(bottomX-1,bottomTabsTop,1.f,BottomTabsHeight,BorderSoft,cmd);
        }
        DrawText(
            activeBottomTab_ >= 0 ? "▼" : "▲",
            inspectorX - 27.0f,
            bottomTabsTop + 10.0f,
            SceneChromeSmallTextSize,
            TextStrong,
            cmd,
            0.0f,
            0.18f);

        // Context Inspector background. Interactive Renegade controls render
        // over this surface and retain the existing command/service wiring.
        DrawRect(
            inspectorX, TopBarHeight,
            inspectorWidth_, statusTop - TopBarHeight,
            Surface0, cmd);
        DrawRect(
            inspectorX, TopBarHeight,
            1.0f, statusTop - TopBarHeight,
            Border, cmd);
        DrawRect(
            inspectorX, TopBarHeight,
            inspectorWidth_, PanelHeaderHeight,
            Surface2, cmd);
        DrawRect(
            inspectorX, TopBarHeight + PanelHeaderHeight - 1.0f,
            inspectorWidth_, 1.0f,
            BorderSoft, cmd);

        // Renegade-owned splitters replace the resize affordances lost when
        // the stock Wicked windows were removed. They remain quiet until
        // hovered or dragged.
        const wi::Color leftSplitter =
            hoveredSplitter_ == 1 || resizingPanel_ == 1 ? Forge : Border;
        const wi::Color rightSplitter =
            hoveredSplitter_ == 2 || resizingPanel_ == 2 ? Forge : Border;
        DrawRect(
            hierarchyWidth_ - 1.0f,
            TopBarHeight,
            2.0f,
            statusTop - TopBarHeight,
            leftSplitter,
            cmd);
        DrawRect(
            inspectorX - 1.0f,
            TopBarHeight,
            2.0f,
            statusTop - TopBarHeight,
            rightSplitter,
            cmd);
        if (activeBottomTab_ >= 0)
        {
            const float drawerTop = bottomTabsTop - drawerHeight_;
            DrawRect(
                hierarchyWidth_,
                drawerTop - 1.0f,
                inspectorX - hierarchyWidth_,
                2.0f,
                hoveredSplitter_ == 3 || resizingPanel_ == 3
                    ? Forge
                    : Border,
                cmd);
        }

        // Status is secondary information, never a second toolbar. The footer
        // summary is bounded before the FPS group so long errors cannot collide
        // with right-side status. The complete status remains in statusText_
        // and is presented unabridged by the wrapped Output drawer.
        DrawRect(0.0f, statusTop, width_, StatusBarHeight, Surface0, cmd);
        DrawRect(0.0f, statusTop, width_, 1.0f, Border, cmd);
        DrawRect(16.0f, statusTop + 10.0f, 7.0f, 7.0f, Success, cmd);
        DrawText(
            "Ready",
            31.0f,
            statusTop + 8.0f,
            SceneChromeSmallTextSize,
            Muted,
            cmd,
            1.15f);
        DrawText(
            Ellipsize(statusText_, StatusTextCapacity(width_)),
            105.0f,
            statusTop + 8.0f,
            SceneChromeSmallTextSize,
            Muted,
            cmd,
            0.75f);
        const std::string fpsText = displayedFps_ > 0.0f
            ? std::to_string(static_cast<int>(std::lround(displayedFps_))) +
                " FPS"
            : "-- FPS";
        DrawRect(
            width_ - 402.0f,
            statusTop + 7.0f,
            1.0f,
            14.0f,
            Border,
            cmd);
        DrawText(
            fpsText,
            width_ - 386.0f,
            statusTop + 8.0f,
            SceneChromeSmallTextSize,
            TextStrong,
            cmd,
            0.75f);
        DrawText(
            "Renegade Studio",
            width_ - 149.0f,
            statusTop + 8.0f,
            SceneChromeSmallTextSize,
            TextSecondary,
            cmd,
            0.9f);
    }
    int RenegadeStudioChrome::HitMenuItem(const XMFLOAT4& p) const noexcept
    {
        if (activeViewportMenu_ == 2)
        {
            const float x = hierarchyWidth_ + 12.0f;
            const float y = TopBarHeight + SceneTabsHeight + 42.0f;
            if (p.x < x || p.x >= x + 226 || p.y < y || p.y >= y + 180)
                return -1;
            const int row = int((p.y - y) / 30);
            return row == 1 ? -1 : 6 * 32 + row; // View Mode heading.
        }
        if(activeMenu_<0 || activeMenu_>=6) return -1;
        constexpr const char* names[]={"FILE","EDIT","ADD","VIEW","BUILD","WINDOW"};
        float x=214;
        for(int i=0;i<activeMenu_;++i)x+=std::string(names[i]).size()*8.0f+25.0f;
        if(p.x<x || p.x>=x+226 || p.y<TopBarHeight ||
            p.y>=TopBarHeight+popupItemCounts[activeMenu_]*30) return -1;
        return activeMenu_*32+int((p.y-TopBarHeight)/30);
    }

    void RenegadeStudioChrome::InvokeMenuItem(int menu,int item)
    {
                    const auto invoke = [this](const Action command)
                    {
                        if (action_)
                        {
                            action_(command);
                        }
                    };
                    if (menu == 6)
                    {
                        if (item == 0) invoke(Action::ToggleGrid);
                        else if (item == 2) invoke(Action::ViewShaded);
                        else if (item == 3) invoke(Action::ViewWireframe);
                        else if (item == 4) invoke(Action::ViewWireframeOverlay);
                        else if (item == 5) showZones_ = !showZones_;
                    }
                    else if (menu == 0 && item >= 0 && item < 5)
                    {
                        constexpr std::array<Action, 5> actions = {
                            Action::ProjectHub, Action::OpenScene,
                            Action::Save, Action::SaveAs, Action::Reopen};
                        invoke(actions[item]);
                    }
                    else if (menu == 1 && item >= 0 && item < 9)
                    {
                        constexpr std::array<Action, 9> actions = {
                            Action::Undo, Action::Redo, Action::Duplicate, Action::Delete,
                            Action::GroupSelection,Action::EditGroupPieces,Action::FinishGroupEdit,
                            Action::SaveGroupPrefab,Action::UnpackGroup};
                        invoke(actions[item]);
                    }
                    else if (menu == 2 && item >= 0 && item < 17)
                    {
                        constexpr std::array<Action, 17> actions = {
                            Action::CreatePointLight,
                            Action::CreateSpotLight,
                            Action::CreateDirectionalLight,
                            Action::CreateRectangleLight,
                            Action::CreateCamera,
                            Action::CreateDecal,
                            Action::CreateEnvironmentProbe,
                            Action::ImportStaticGlb, Action::CreateProjectile, Action::OpenDialogue,
                            Action::CreateParticleEffect,Action::CreateNavigationGrid,Action::CreateZone,Action::CreateLocationZone,Action::OpenWeaponEditor,Action::PlaceEnvironmentModel,Action::PlaceVehiclePrefab};
                        invoke(actions[item]);
                    }
                    else if (menu == 3 && item >= 0 && item < 4)
                    {
                        if (item == 0)
                        {
                            invoke(Action::Focus);
                        }
                        else if (item == 1)
                        {
                            invoke(Action::ToggleGrid);
                        }
                        else
                        {
                            SetActiveBottomTab(item == 2 ? 0 : 3, true);
                        }
                    }
                    else if (menu == 4 && item == 0)
                    {
                        invoke(Action::BuildWindowsGame);
                    }
                    else if (menu == 5 && item >= 0 && item < 4)
                    {
                        if (item == 2)
                        {
                            SetActiveBottomTab(
                                activeBottomTab_ >= 0 ? -1 : 0,
                                true);
                        }
                        else if (item == 3)
                        {
                            invoke(Action::ToggleAssistant);
                        }
                    }
    }

    void RenegadeStudioChrome::RenderPopups(const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if(!HasOpenMenuPopup()) toolbarInteraction_.RenderTooltip(canvas,cmd);
        if (!IsVisible()) return;
        const float viewportTop = TopBarHeight + SceneTabsHeight;
        const auto drawPopup = [this,cmd](
            const float x,
            const float y,
            const std::vector<std::pair<std::string, bool>>& items)
        {
            constexpr float popupWidth = 226.0f;
            constexpr float itemHeight = 30.0f;
            DrawBorderedRect(
                x,
                y,
                popupWidth,
                itemHeight * static_cast<float>(items.size()),
                theme::Panel,
                Border,
                cmd);
            for (std::size_t index = 0; index < items.size(); ++index)
            {
                const float itemY = y + index * itemHeight;
                const auto pointer=wi::input::GetPointer();
                const bool hovered=pointer.x>=x && pointer.x<x+popupWidth &&
                    pointer.y>=itemY && pointer.y<itemY+itemHeight;
                const int gestureMenu = activeViewportMenu_ == 2 ? 6 : activeMenu_;
                const bool pressed=gestureMenu>=0 &&
                    menuGesture_.Target()==gestureMenu*32+static_cast<int>(index) &&
                    wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
                theme::DrawButton(x+3,itemY+2,popupWidth-6,itemHeight-4,
                    items[index].first,{items[index].second,hovered,pressed,false,false},
                    11,cmd,true);

            }
        };

        if (activeMenu_ >= 0)
        {
            constexpr std::array<const char*, 6> menuLabels = {
                "File", "Edit", "Add", "View", "Build", "Window"};
            float popupX = 214.0f;
            for (int index = 0; index < activeMenu_; ++index)
            {
                popupX +=
                    std::string(menuLabels[index]).size() * 8.0f + 25.0f;
            }
            std::vector<std::pair<std::string, bool>> items;
            if (activeMenu_ == 0)
            {
                items = {{"PROJECT HUB", true}, {"OPEN SCENE...", true},
                    {"SAVE", true}, {"SAVE AS...", true},
                    {"REOPEN SCENE", true}};
            }
            else if (activeMenu_ == 1)
            {
                items = {{"UNDO", true}, {"REDO", true},
                    {"DUPLICATE", true}, {"DELETE", true},
                    {"GROUP SELECTION   Ctrl+G",true},{"EDIT PIECES",true},
                    {"FINISH EDITING   Esc",true},{"SAVE AS PREFAB...",true},
                    {"UNPACK   Ctrl+Shift+G",true}};
            }
            else if (activeMenu_ == 2)
            {
                items = {{"POINT LIGHT", true}, {"SPOT LIGHT", true},
                    {"DIRECTIONAL LIGHT", true}, {"RECTANGLE LIGHT", true},
                    {"CAMERA", true}, {"DECAL", true},
                    {"ENVIRONMENT PROBE", true}, {"IMPORT MODEL...", true}, {"PROJECTILE...", true}, {"DIALOGUE EDITOR...", true},
                    {"PARTICLE EMITTER", true}, {"NAVIGATION GRID", true}, {"GAMEPLAY ZONE", true},{"LOCATION ZONE",true}, {"WEAPON EDITOR...",true},{"ENVIRONMENT MODEL...",true},{"VEHICLE PREFAB...",true}};
            }
            else if (activeMenu_ == 3)
            {
                items = {{"FOCUS SELECTION", true},
                    {gridVisible_ ? "HIDE EDITOR GRID" : "SHOW EDITOR GRID", true},
                    {"ASSET BROWSER", true}, {"DIAGNOSTICS", true}};
            }
            else if (activeMenu_ == 4)
            {
                items = {{"BUILD WINDOWS GAME...", true}};
            }
            else
            {
                items = {{"DRAG PANEL DIVIDERS TO RESIZE", false},
                    {"INSPECTOR WIDTH IS ADJUSTABLE", false},
                    {activeBottomTab_ >= 0 ? "CLOSE BOTTOM DRAWER" :
                        "OPEN BOTTOM DRAWER", true},
                    {"OPEN LIVING CORE ORB", true}};
            }
            drawPopup(popupX, TopBarHeight, items);
        }

        if (activeViewportMenu_ >= 0)
        {
            const float popupX = hierarchyWidth_ + 12.0f;
            if (activeViewportMenu_ == 0)
            {
                drawPopup(
                    popupX,
                    viewportTop + 42.0f,
                    {{"PERSPECTIVE", true},
                        {"ORTHOGRAPHIC // NOT EXPOSED", false}});
            }
            else if (activeViewportMenu_ == 1)
            {
                drawPopup(
                    popupX,
                    viewportTop + 42.0f,
                    {{"LIT", true}, {"UNLIT // NOT EXPOSED", false}});
            }
            else
            {
                drawPopup(
                    popupX,
                    viewportTop + 42.0f,
                    {{gridVisible_ ? "[x] EDITOR GRID" : "[ ] EDITOR GRID", true},
                        {"VIEW MODE", false},
                        {viewportViewMode_ == 0 ? "[x] SHADED" : "[ ] SHADED", true},
                        {viewportViewMode_ == 1 ? "[x] WIREFRAME" : "[ ] WIREFRAME", true},
                        {viewportViewMode_ == 2 ? "[x] SHADED + WIREFRAME" : "[ ] SHADED + WIREFRAME", true},
                        {showZones_ ? "[x] ZONES" : "[ ] ZONES", true}});
            }
        }

    }

}
