#pragma once

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

#include <WickedEngine.h>

#include "RenegadeStoryFlowJourneyRole.h"

namespace renegade::studio
{
    // Gate 9B reel/lane object. Lanes are presentation-only containers derived
    // from the Journey projection; they never own routes or Runtime semantics.
    class RenegadeStoryFlowJourneyLane final : public wi::gui::Widget
    {
    public:
        void Create(const std::size_t trackIndex)
        {
            trackIndex_ = trackIndex;
            SetName("Journey lane " + std::to_string(trackIndex_));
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
            const std::size_t visibleIndex,
            const bool mainTrack,
            const bool detached,
            const JourneyBranchRole role,
            const bool collapsed,
            std::string title)
        {
            visibleIndex_ = visibleIndex;
            mainTrack_ = mainTrack;
            detached_ = detached;
            role_ = role;
            collapsed_ = collapsed;
            title_ = std::move(title);
        }

        void Render(
            const wi::Canvas& canvas,
            const wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible())
                return;
            ApplyScissor(canvas, scissorRect, cmd);

            const wi::Color roleColour = RoleColor(role_);
            DrawRect(
                translation.x,
                translation.y,
                scale.x,
                scale.y,
                mainTrack_
                    ? wi::Color(26, 27, 31, 240)
                    : RoleSurface(role_),
                cmd);
            DrawRect(
                translation.x,
                translation.y,
                scale.x,
                1.0f,
                Border,
                cmd);
            DrawRect(
                translation.x,
                translation.y,
                mainTrack_ ? 1.0f : 6.0f,
                scale.y,
                mainTrack_ ? Border : roleColour,
                cmd);

            if (!mainTrack_ && scale.y >= 12.0f)
            {
                const auto index = visibleIndex_ - 1;
                const auto mark = index < 26 ? std::string(1, char('A' + index)) : std::to_string(index + 1);
                const float y = translation.y + scale.y * 0.5f - 6.0f;
                DrawText(mark, translation.x + 12.0f, y, 11, roleColour, cmd);
                if (!title_.empty() && scale.x > 260)
                    DrawText(title_, translation.x + 42.0f, y, 11, TextStrong, cmd);
                if (scale.x > 55)
                    DrawText(collapsed_ ? ">" : "v", translation.x + scale.x - 24.0f,
                        y, 11, Muted, cmd);
            }
        }

        const char* GetWidgetTypeName() const override
        {
            return "RenegadeStoryFlowJourneyLane";
        }

    private:
        static constexpr wi::Color Border = wi::Color(38, 52, 61, 255);
        static constexpr wi::Color BorderSoft = wi::Color(25, 36, 43, 255);
        static constexpr wi::Color TextStrong = wi::Color(244, 244, 244, 255);
        static constexpr wi::Color Muted = wi::Color(142, 151, 156, 255);
        static wi::Color RoleColor(JourneyBranchRole role) noexcept
        {
            const auto key = JourneyKeyFor(role);
            return wi::Color(key.red, key.green, key.blue, 255);
        }

        [[nodiscard]] static wi::Color RoleSurface(
            const JourneyBranchRole role) noexcept
        {
            switch (role)
            {
            case JourneyBranchRole::Options:
                return wi::Color(22, 17, 30, 238);
            case JourneyBranchRole::LoadSave:
                return wi::Color(12, 27, 31, 238);
            case JourneyBranchRole::Failure:
                return wi::Color(30, 16, 19, 238);
            case JourneyBranchRole::Detached:
                return wi::Color(29, 25, 14, 238);
            case JourneyBranchRole::Overlay:
                return wi::Color(34, 37, 44, 245);
            case JourneyBranchRole::Custom:
                return wi::Color(13, 23, 31, 238);
            case JourneyBranchRole::Main:
            default:
                return wi::Color(12, 20, 27, 238);
            }
        }

        static void DrawRect(
            const float x,
            const float y,
            const float width,
            const float height,
            const wi::Color color,
            const wi::graphics::CommandList cmd)
        {
            if (width <= 0.0f || height <= 0.0f)
                return;
            wi::image::Params params(x, y, width, height, color);
            params.blendFlag = wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(nullptr, params, cmd);
        }

        static void DrawText(
            const std::string& text,
            const float x,
            const float y,
            const int size,
            const wi::Color color,
            const wi::graphics::CommandList cmd)
        {
            wi::font::Params params(
                x,
                y,
                size,
                wi::font::WIFALIGN_LEFT,
                wi::font::WIFALIGN_TOP,
                color,
                wi::Color::Transparent());
            params.spacingX = 0.25f;
            params.bolden = 0.12f;
            wi::font::Draw(text, params, cmd);
        }

        [[nodiscard]] static std::string TwoDigit(const std::size_t value)
        {
            std::ostringstream stream;
            stream << std::setw(2) << std::setfill('0') << value;
            return stream.str();
        }

        std::size_t trackIndex_ = 0;
        std::size_t visibleIndex_ = 0;
        bool mainTrack_ = false;
        bool detached_ = false;
        JourneyBranchRole role_ = JourneyBranchRole::Custom;
        bool collapsed_ = false;
        std::string title_;
    };
}
