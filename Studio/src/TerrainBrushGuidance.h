#pragma once
#include <algorithm>
#include <cmath>

namespace renegade::studio
{
    // The native channel blends inward. The composer further limits the
    // distance at tapered points. This is a guide for the nominal ribbon.
    struct BankGuide
    {
        float width = 0;
        bool canSoften = false;
        bool narrow = false;
    };

    inline BankGuide GuideRiverBank(float spacing, float halfWidth, float depth, float current)
    {
        if (!std::isfinite(spacing) || !std::isfinite(halfWidth) ||
            !std::isfinite(depth) || !std::isfinite(current) ||
            spacing <= 0 || halfWidth <= 0 || depth <= 0 || current < 0.5f || current > 15.f)
            return {};
        const float available = halfWidth - std::min(0.35f, halfWidth * 0.15f);
        // Aim for four intervals and at least a 2:1 run. Never steepen an
        // authored slope or request a larger bank than the slider supports.
        const float target = std::max(4.f * spacing, 2.f * depth);
        const float width = std::max(current, std::min({target, available, 15.f}));
        return {width, width > current + 0.001f, available < 3.f * spacing};
    }
}
