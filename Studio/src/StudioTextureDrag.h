#pragma once
#include <algorithm>
#include <cmath>

namespace renegade::studio::ui
{
    struct TextureDrag
    {
        enum class Tool { Move, Rotate, Scale };
        struct Point { float x, y; };
        struct Mapping
        {
            float u = 1, v = 1, x = 0, y = 0, degrees = 0;

            // The pattern turns with the gesture, so the sampling coordinates
            // turn the other way. Use the original mesh UV for every stroke.
            Point Sample(float a, float b) const noexcept
            {
                const float r = degrees * .017453292519943295f;
                const float c = std::cos(r), s = std::sin(r);
                return {x + c*u*a + s*v*b, y - s*u*a + c*v*b};
            }
        };
        Mapping start;
        float u0 = 0, v0 = 0, screenX = 0, screenY = 0;
        Tool tool = Tool::Move;
        bool held = false;

        void Grab(Mapping mapping, float u, float v, float x, float y, Tool mode) noexcept
        {
            start = mapping;
            u0 = u;
            v0 = v;
            screenX = x;
            screenY = y;
            tool = mode;
            held = true;
        }

        Mapping At(float u, float v, float x, float y, bool snap = false) const noexcept
        {
            Mapping m = start;
            if (tool == Tool::Scale)
            {
                const float low = .01f / std::min(start.u, start.v);
                const float high = 10.f / std::max(start.u, start.v);
                if (low > high || low <= 0 || !std::isfinite(low) || !std::isfinite(high))
                    return start;
                const float factor = std::clamp(std::exp2((y - screenY) / 150.f), low, high);
                m.u *= factor;
                m.v *= factor;
            }
            else if (tool == Tool::Rotate)
            {
                float delta = (x - screenX) * .5f;
                if (snap) delta = std::round(delta / 15.f) * 15.f;
                m.degrees = std::remainder(start.degrees + delta, 360.f);
            }
            const auto anchor = start.Sample(u0,v0);
            const auto next = tool == Tool::Move ? m.Sample(u,v) : m.Sample(u0,v0);
            m.x += anchor.x - next.x;
            m.y += anchor.y - next.y;
            return m;
        }
    };
}
