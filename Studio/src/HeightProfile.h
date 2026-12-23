#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace renegade::studio::ui
{
    // Normalised lower fade, plateau and upper fade. Keep a small positive
    // interval on both ramps so smoothstep never receives equal endpoints.
    struct HeightProfile
    {
        std::array<float,4> points{};
        static constexpr float Step = .001f;

        bool Valid() const
        {
            for (float v : points)
                if (!std::isfinite(v) || v < 0 || v > 1) return false;
            return points[0] < points[1] && points[1] <= points[2] && points[2] < points[3];
        }

        void Move(int i, float x)
        {
            if (i < 0 || i > 3 || !Valid() || !std::isfinite(x)) return;
            const float lo = i == 0 ? 0.f : points[i-1] + (i == 2 ? 0.f : Step);
            const float hi = i == 3 ? 1.f : points[i+1] - (i == 1 ? 0.f : Step);
            if (lo <= hi) points[i] = std::clamp(x,lo,hi);
        }

        float Value(float x) const
        {
            if (!Valid() || x <= points[0] || x >= points[3]) return 0;
            const auto smooth = [](float t) { return t*t*(3.f-2.f*t); };
            if (x < points[1]) return smooth((x-points[0])/(points[1]-points[0]));
            if (x > points[2]) return smooth((points[3]-x)/(points[3]-points[2]));
            return 1;
        }
    };
}
