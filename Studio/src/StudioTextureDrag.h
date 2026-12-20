#pragma once
#include <algorithm>
#include <cmath>

namespace renegade::studio::ui
{
    // UV0 is sampled at uv * tiling + offset. Keep the point grabbed with
    // the mouse at that same sample for the whole stroke, independent of FPS.
    struct TextureDrag
    {
        struct Mapping
        {
            float u = 1, v = 1, x = 0, y = 0;
        };
        Mapping start;
        float u0 = 0, v0 = 0, screenY = 0;
        bool scaling = false;
        bool held = false;

        void Grab(Mapping mapping, float u, float v, float y, bool scale) noexcept
        {
            start = mapping;
            u0 = u;
            v0 = v;
            screenY = y;
            scaling = scale;
            held = true;
        }

        Mapping At(float u, float v, float y) const noexcept
        {
            Mapping m = start;
            if (scaling)
            {
                // Dragging up enlarges the texture. Clamp the factor once
                // so the UV aspect ratio and the point under the grab survive.
                const float low = .01f / std::min(start.u, start.v);
                const float high = 10.f / std::max(start.u, start.v);
                if (low > high || low <= 0 || !std::isfinite(low) || !std::isfinite(high))
                    return start;
                const float factor = std::clamp(std::exp2((y - screenY) / 150.f), low, high);
                m.u *= factor;
                m.v *= factor;
                m.x += u0 * (start.u - m.u);
                m.y += v0 * (start.v - m.v);
            }
            else
            {
                m.x += (u0 - u) * start.u;
                m.y += (v0 - v) * start.v;
            }
            m.x = std::clamp(m.x, -1000.f, 1000.f);
            m.y = std::clamp(m.y, -1000.f, 1000.f);
            return m;
        }
    };
}
