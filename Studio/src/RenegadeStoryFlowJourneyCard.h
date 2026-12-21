#pragma once

#include "renegade/bridge/StoryFlowAuthoringModel.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

#include <WickedEngine.h>

namespace renegade::studio
{
    // Gate 9B destination card: image-led, rounded and shadowed. Node kind is
    // communicated by text/iconography; it never becomes a coloured frame.
    class RenegadeStoryFlowJourneyCard final : public wi::gui::Widget
    {
    public:
        void Create(bridge::StableId nodeId)
        {
            nodeId_ = std::move(nodeId);
            SetName("Journey card " + nodeId_);
            SetShadowRadius(0.0f);
        }

        void SetBounds(const XMFLOAT4& bounds)
        {
            SetPos(XMFLOAT2(bounds.x, bounds.y));
            SetSize(XMFLOAT2(
                std::max(1.0f, bounds.z),
                std::max(1.0f, bounds.w)));
        }

        void SetPresentation(
            const bridge::FlowNodeKind kind,
            const std::size_t sequence,
            std::string name,
            const bool selected,
            const bool error,
            const bool warning,
            const bool mainCard,
            const bool canChooseThumbnail,
            wi::Resource thumbnail,
            const wi::graphics::Texture* screenPreview)
        {
            kind_ = kind;
            sequence_ = sequence;
            name_ = std::move(name);
            selected_ = selected;
            error_ = error;
            warning_ = warning;
            mainCard_ = mainCard;
            canChooseThumbnail_ = canChooseThumbnail;
            thumbnail_ = std::move(thumbnail);
            screenPreview_ = screenPreview ? *screenPreview : wi::graphics::Texture{};
            previewRequested_ = screenPreview != nullptr;
        }

        [[nodiscard]] const bridge::StableId& NodeId() const noexcept
        {
            return nodeId_;
        }

        [[nodiscard]] XMFLOAT4 ThumbnailButtonBounds() const noexcept
        {
            if (!mainCard_ || kind_ != bridge::FlowNodeKind::Level ||
                !canChooseThumbnail_ || thumbnail_.IsValid() || scale.x < 40)
                return {};
            // The visible prompt is the target. Its margins and title still
            // support selection and double-clicking through to the editor.
            return {translation.x + scale.x * .06f, translation.y + scale.y * .25f,
                    scale.x * .88f, scale.y * .42f};
        }

        void Render(
            const wi::Canvas& canvas,
            const wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible()) return;
            ApplyScissor(canvas, scissorRect, cmd);

            const XMFLOAT4 bounds(
                translation.x, translation.y, scale.x, scale.y);
            const float radius = mainCard_ ? 7.0f : 5.0f;

            Rounded({bounds.x + 3.0f, bounds.y + 5.0f, bounds.z, bounds.w},
                radius, wi::Color(0, 0, 0, 118), cmd);

            // Neutral edge by default. Orange is selection only; validation uses
            // a small state mark and never recolours the frame.
            Rounded(bounds, radius,
                selected_ ? SelectionOrange : Border, cmd);
            Rounded({bounds.x + 1.0f, bounds.y + 1.0f,
                std::max(1.0f, bounds.z - 2.0f),
                std::max(1.0f, bounds.w - 2.0f)},
                std::max(1.0f, radius - 1.0f), mainCard_ && selected_ ? SelectionOrange : Surface, cmd);

            if (!mainCard_)
            {
                RenderCompact(bounds, cmd);
                return;
            }

            const XMFLOAT4 media(
                bounds.x + 2.0f,
                bounds.y + 2.0f,
                std::max(1.0f, bounds.z - 4.0f),
                std::max(1.0f, bounds.w - 4.0f));
            if (kind_ == bridge::FlowNodeKind::Screen)
                DrawScreenCard(media, cmd);
            else if (thumbnail_.IsValid())
                DrawResourceCover(thumbnail_, media, radius - 1.0f, cmd);
            else
                DrawPlaceholder(media, radius - 1.0f, cmd);

            RenderMainCard(bounds, cmd);
        }

        const char* GetWidgetTypeName() const override
        {
            return "RenegadeStoryFlowJourneyCard";
        }

        // Show the complete authored frame, including controls at the edges.
        static void DrawScreenPreview(const wi::graphics::Texture& texture,
            const XMFLOAT4& box, wi::graphics::CommandList cmd)
        {
            if (!texture.IsValid() || box.z <= 0 || box.w <= 0) return;
            const auto& desc = texture.GetDesc();
            const float scale = std::min(box.z / desc.width, box.w / desc.height);
            const float width = desc.width * scale, height = desc.height * scale;
            wi::image::Params image(box.x + (box.z - width) * .5f,
                box.y + (box.w - height) * .5f, width, height);
            image.blendFlag = wi::enums::BLENDMODE_PREMULTIPLIED;
            image.sampleFlag = wi::image::SAMPLEMODE_CLAMP;
            wi::image::Draw(&texture, image, cmd);
        }
    private:
        void DrawScreenCard(const XMFLOAT4& media, wi::graphics::CommandList cmd) const
        {
            Rounded(media, 5.f, wi::Color(24, 25, 30, 255), cmd);
            const float header = std::min(media.w * .25f, media.z < 98 ? 24.f : 39.f);
            const float footer = std::min(media.w * .3f, media.z < 94 ? 20.f : (media.z < 151 ? 43.f : 55.f));
            const XMFLOAT4 box(media.x, media.y + header, media.z, media.w - header - footer);
            if (screenPreview_.IsValid())
                DrawScreenPreview(screenPreview_, box, cmd);
            else if (media.z > 75)
                TextLabel(FitName(previewRequested_ ? "Preview unavailable" : "Loading preview",
                    media.z - 10, 11), media.x + media.z * .5f, box.y + box.w * .5f - 6,
                    11, Muted, cmd, wi::font::WIFALIGN_CENTER);
        }
        static constexpr wi::Color Surface = wi::Color(35, 36, 41, 255);
        static constexpr wi::Color Border = wi::Color(71, 73, 82, 255);
        static constexpr wi::Color SelectionOrange = wi::Color(255, 143, 62, 255);
        static constexpr wi::Color TextStrong = wi::Color(247, 248, 249, 255);
        static constexpr wi::Color Text = wi::Color(214, 222, 227, 255);
        static constexpr wi::Color Muted = wi::Color(167, 179, 187, 255);
        static constexpr wi::Color Success = wi::Color(113, 205, 111, 255);
        static constexpr wi::Color Warning = wi::Color(232, 174, 77, 255);
        static constexpr wi::Color Error = wi::Color(226, 83, 76, 255);

        static void Rect(float x, float y, float width, float height,
            wi::Color color, wi::graphics::CommandList cmd)
        {
            if (width <= 0.0f || height <= 0.0f) return;
            wi::image::Params params(x, y, width, height, color);
            params.blendFlag = wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(nullptr, params, cmd);
        }

        static void Rounded(const XMFLOAT4& bounds, float radius,
            wi::Color color, wi::graphics::CommandList cmd)
        {
            wi::image::Params params(
                bounds.x, bounds.y, bounds.z, bounds.w, color);
            params.blendFlag = wi::enums::BLENDMODE_ALPHA;
            params.enableCornerRounding();
            for (auto& corner : params.corners_rounding)
            {
                corner.radius = radius;
                corner.segments = 8;
            }
            wi::image::Draw(nullptr, params, cmd);
        }

        static void TextLabel(const std::string& text, float x, float y,
            int size, wi::Color color, wi::graphics::CommandList cmd,
            wi::font::Alignment align = wi::font::WIFALIGN_LEFT)
        {
            wi::font::Params params(x, y, size, align,
                wi::font::WIFALIGN_TOP, color, wi::Color::Transparent());
            params.spacingX = 0.12f;
            params.bolden = 0.14f;
            wi::font::Draw(text, params, cmd);
        }

        static void DrawResourceCover(const wi::Resource& resource,
            const XMFLOAT4& bounds, float radius,
            wi::graphics::CommandList cmd)
        {
            const auto desc = resource.GetTexture().GetDesc();
            XMFLOAT4 sourceRect(
                0.0f, 0.0f,
                static_cast<float>(desc.width),
                static_cast<float>(desc.height));
            if (desc.width > 0 && desc.height > 0)
            {
                const float sourceAspect = static_cast<float>(desc.width) /
                    static_cast<float>(desc.height);
                const float targetAspect = bounds.z / bounds.w;
                if (sourceAspect > targetAspect)
                {
                    sourceRect.z = static_cast<float>(desc.height) * targetAspect;
                    sourceRect.x =
                        (static_cast<float>(desc.width) - sourceRect.z) * 0.5f;
                }
                else
                {
                    sourceRect.w = static_cast<float>(desc.width) / targetAspect;
                    sourceRect.y =
                        (static_cast<float>(desc.height) - sourceRect.w) * 0.5f;
                }
            }
            wi::image::Params image(
                bounds.x, bounds.y, bounds.z, bounds.w);
            image.blendFlag = wi::enums::BLENDMODE_ALPHA;
            image.sampleFlag = wi::image::SAMPLEMODE_CLAMP;
            image.enableDrawRect(sourceRect);
            image.enableCornerRounding();
            for (auto& corner : image.corners_rounding)
            {
                corner.radius = radius;
                corner.segments = 8;
            }
            wi::image::Draw(&resource.GetTexture(), image, cmd);
        }

        void DrawPlaceholder(const XMFLOAT4& bounds, float radius,
            wi::graphics::CommandList cmd) const
        {
            Rounded(bounds, radius, wi::Color(27, 28, 33, 255), cmd);
            const auto hit = ThumbnailButtonBounds();
            if (hit.z <= 0) return;
            const float x = hit.x + hit.z * .5f;
            const float y = hit.y + hit.w * .5f;
            const auto p = wi::input::GetPointer();
            const bool over = p.x >= hit.x && p.x < hit.x + hit.z &&
                p.y >= hit.y && p.y < hit.y + hit.w;
            const auto ink = over ? SelectionOrange : Muted;
            const float ring = std::min(17.f, hit.w * .25f);
            const float cy = y - (hit.z >= 67 ? 11.f : 0.f);
            Rounded({x - ring, cy - ring, ring * 2, ring * 2}, ring, ink, cmd);
            Rounded({x - ring + 1, cy - ring + 1, ring * 2 - 2, ring * 2 - 2},
                ring - 1, wi::Color(36, 37, 43, 255), cmd);
            const float arm = ring * .43f;
            Rect(x - arm, cy - 1, arm * 2, 2, ink, cmd);
            Rect(x - 1, cy - arm, 2, arm * 2, ink, cmd);
            if (hit.z >= 67)
                TextLabel(hit.z >= 122 ? "Click to add artwork" : "Add artwork",
                    x, cy + ring + 6, hit.z >= 100 ? 12 : 10, over ? TextStrong : Text,
                    cmd, wi::font::WIFALIGN_CENTER);
        }

        // Measure the actual glyphs using the drawing style. Truncate only at a
        // character boundary, even for non-ASCII titles and renamed screens.
        static std::string FitName(const std::string& value, float width, int size)
        {
            wi::font::Params params;
            params.size = size;
            params.spacingX = 0.12f;
            params.bolden = 0.14f;
            if (width <= 0) return {};
            if (wi::font::TextSize(value, params).x <= width) return value;
            const std::string dots = "...";
            if (wi::font::TextSize(dots, params).x >= width) return {};
            size_t lo = 0, hi = value.size();
            while (lo < hi)
            {
                size_t mid = lo + (hi - lo + 1) / 2;
                size_t end = mid;
                while (end < value.size() && (value[end] & 0xc0) == 0x80) --end;
                if (wi::font::TextSize(value.substr(0, end) + dots, params).x <= width)
                    lo = mid;
                else hi = mid - 1;
            }
            while (lo < value.size() && (value[lo] & 0xc0) == 0x80) --lo;
            return value.substr(0, lo) + dots;
        }

        void RenderCompact(const XMFLOAT4& bounds, wi::graphics::CommandList cmd) const
        {
            const auto state = error_ ? Error : (warning_ ? Warning : Success);
            if (bounds.w < 13.0f || bounds.z < 32.0f)
            {
                if (bounds.z >= 7 && bounds.w >= 4)
                    Rect(bounds.x + 2, bounds.y + 2, bounds.z - 4,
                        std::min(2.0f, bounds.w - 3), state, cmd);
                return;
            }
            const float mid = bounds.y + bounds.w * 0.5f;
            const int size = bounds.w < 18 ? 10 : (bounds.z < 82 ? 11 : 12);
            const float inset = bounds.z < 82 ? 4.f : 8.f;
            TextLabel(FitName(name_, bounds.z - inset - 17, size), bounds.x + inset,
                mid - size * .55f, size, TextStrong, cmd);
            Rounded({bounds.x + bounds.z - 12, mid - 3, 6, 6}, 3, state, cmd);
        }

        void RenderMainCard(const XMFLOAT4& bounds,
            wi::graphics::CommandList cmd) const
        {
            if (bounds.z < 40) return;
            const float x = bounds.x, y = bounds.y, w = bounds.z;
            const float bottom = y + bounds.w - 2;
            const bool small = w < 98;
            const float pad = small ? 4.f : (w < 140 ? 7.f : 11.f);
            const auto state = error_ ? Error : (warning_ ? Warning : Success);
            const auto dark = wi::Color(11, 12, 16, 236);
            const float tag = small ? 16.f : 23.f;
            Rounded({x + pad, y + pad, tag + 6, tag}, 4, dark, cmd);
            TextLabel(TwoDigit(sequence_ + 1), x + pad + tag * .5f + 3, y + pad + 2,
                small ? 10 : 14, TextStrong, cmd, wi::font::WIFALIGN_CENTER);
            if (w >= 54)
            {
                const float dot = x + w - pad - 8;
                Rounded({dot - 7, y + pad, 14, 14}, 7, dark, cmd);
                Rounded({dot - 4, y + pad + 3, 8, 8}, 4, state, cmd);
            }
            // Shade the title over the same cover crop regardless of aspect ratio.
            const float footer = small ? 20.f : (w < 155 ? 43.f : 55.f);
            if (thumbnail_.IsValid())
            {
                const float strip = std::min(3.f, w / 55.f);
                for (int i = 0; i < 10; ++i)
                    Rect(x + 2, bottom - footer - (10 - i) * strip, w - 4, strip + .1f,
                        wi::Color(11, 12, 16, static_cast<unsigned char>(i * 23)), cmd);
            }
            Rounded({x + 2, bottom - footer, w - 4, footer}, 5, dark, cmd);
            const int size = small ? 10 : (w < 130 ? 12 : (w < 168 ? 14 : 16));
            TextLabel(FitName(name_, w - 2 * pad, size), x + pad, bottom - footer + 3,
                size, TextStrong, cmd);
            if (!small)
                TextLabel(KindLabel(kind_), x + pad, bottom - (w < 155 ? 19 : 23), 10, Text, cmd);
        }
        [[nodiscard]] static const char* KindLabel(
            bridge::FlowNodeKind kind) noexcept
        {
            switch (kind)
            {
            case bridge::FlowNodeKind::GameStart: return "ENTRY POINT";
            case bridge::FlowNodeKind::Level: return "LEVEL";
            case bridge::FlowNodeKind::Screen: return "SCREEN";
            case bridge::FlowNodeKind::CompleteGame: return "VICTORY";
            case bridge::FlowNodeKind::ReturnToMainMenu: return "RETURN";
            case bridge::FlowNodeKind::Quit: return "QUIT";
            default: return "FLOW";
            }
        }

        [[nodiscard]] static std::string TwoDigit(std::size_t value)
        {
            std::ostringstream stream;
            stream << std::setw(2) << std::setfill('0') << value;
            return stream.str();
        }

        bridge::StableId nodeId_;
        bridge::FlowNodeKind kind_ = bridge::FlowNodeKind::GameStart;
        std::size_t sequence_ = 0;
        std::string name_;
        wi::Resource thumbnail_;
        wi::graphics::Texture screenPreview_;
        bool previewRequested_ = false;
        bool selected_ = false;
        bool error_ = false;
        bool warning_ = false;
        bool mainCard_ = true;
        bool canChooseThumbnail_ = false;
    };
}
