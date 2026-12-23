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

        Mapping At(float u, float v, float x, float y, bool snap = false,
            Point pixel = {1.f/1024.f,1.f/1024.f}) const noexcept
        {
            Mapping m = start;
            if (tool == Tool::Scale)
            {
                const float low = .01f / std::min(start.u, start.v);
                const float high = 10.f / std::max(start.u, start.v);
                if (low > high || low <= 0 || !std::isfinite(low) || !std::isfinite(high))
                    return start;
                float size = std::exp2((screenY-y)/150.f);
                if (snap) size = std::max(.01f,std::round(size*100.f)*.01f);
                const float factor = std::clamp(1.f/size,low,high);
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
            float dx = anchor.x-next.x, dy = anchor.y-next.y;
            if (snap && tool == Tool::Move)
            {
                dx = std::round(dx/pixel.x)*pixel.x;
                dy = std::round(dy/pixel.y)*pixel.y;
            }
            m.x += dx;
            m.y += dy;
            return m;
        }
        // Recompute a sequence from its initial value. Opposite taps and
        // sixteen turns must land exactly on the original, without drift.
        static Mapping Step(Mapping start, Tool tool, Point pivot, Point pixel,
            int horizontal, int vertical) noexcept
        {
            Mapping m=start;
            if (tool==Tool::Move)
            {
                m.x -= horizontal*pixel.x;
                m.y -= vertical*pixel.y;
                return m;
            }
            const int steps = horizontal-vertical;
            if (tool==Tool::Rotate)
            {
                if (steps%16==0) return start;
                m.degrees = std::remainder(start.degrees + (steps%16)*22.5f,360.f);
            }
            else
            {
                if (!steps || start.u<=0 || start.v<=0) return start;
                const float low=.01f/std::min(start.u,start.v);
                const float high=10.f/std::max(start.u,start.v);
                if (low>high) return start;
                const float factor=std::clamp(1.f/std::max(.01f,1.f+.01f*steps),low,high);
                m.u*=factor;
                m.v*=factor;
            }
            const auto a=start.Sample(pivot.x,pivot.y);
            const auto b=m.Sample(pivot.x,pivot.y);
            m.x+=a.x-b.x;
            m.y+=a.y-b.y;
            return m;
        }
    };
}
