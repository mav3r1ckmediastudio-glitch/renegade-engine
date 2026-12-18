#pragma once
#include "wiPrimitive.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <vector>
#include <mutex>

namespace renegade::scheduling
{
    // Index only the geometric predicate sphere.intersects(aabb). All other
    // visibility, animation, mesh and material decisions use the live scene.
    struct ShadowSpace
    {
        using Box = wi::primitive::AABB;
        using Sphere = wi::primitive::Sphere;
        static constexpr uint32_t Leaf = 32;
        static constexpr uint32_t MaxLights = 256;
        static constexpr uint32_t MaxObjects = 131072;

        struct Cell
        {
            Box box;
            uint32_t first = 0, end = 0;
            bool dirty = true;
        };
        struct Selection
        {
            std::vector<uint32_t> bits;
            std::vector<uint32_t> objects;
            uint32_t tested = 0, skipped = 0;
        };

        std::mutex access;
        std::vector<Box> previous;
        std::vector<Cell> cells;
        std::vector<uint32_t> order, owner;
        std::vector<Selection> lights;

        static bool Finite(const Box& b)
        {
            return b.IsValid() && std::isfinite(b._min.x) && std::isfinite(b._max.x) &&
                std::isfinite(b._min.y) && std::isfinite(b._max.y) &&
                std::isfinite(b._min.z) && std::isfinite(b._max.z);
        }

        // Balance by the widest centroid axis. Refit on motion, without
        // changing the native submission order or retaining entity pointers.
        void Split(uint32_t first, uint32_t end)
        {
            if (end-first <= Leaf)
            {
                const auto id = uint32_t(cells.size());
                cells.emplace_back();
                cells.back().first = first;
                cells.back().end = end;
                for (auto i=first; i<end; ++i) owner[order[i]]=id;
                return;
            }
            Box bounds;
            for (auto i=first; i<end; ++i)
                bounds = Box::Merge(bounds,previous[order[i]]);
            const auto span = bounds.getHalfWidth();
            const auto axis = span.x >= span.y && span.x >= span.z ? 0 : (span.y >= span.z ? 1 : 2);
            const auto mid = first+(end-first)/2;
            auto centre = [&](uint32_t i) {
                const auto& b = previous[i];
                if (axis==0) return double(b._min.x)+b._max.x;
                if (axis==1) return double(b._min.y)+b._max.y;
                return double(b._min.z)+b._max.z;
            };
            std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+end,
                [&](uint32_t a,uint32_t b){return centre(a)<centre(b);});
            Split(first,mid);
            Split(mid,end);
        }

        bool Update(const Box* boxes, size_t count, size_t lightCount)
        {
            if (!count || count>MaxObjects || !lightCount) return false;
            const auto n=uint32_t(count);
            const bool rebuild = previous.size()!=n;
            if (rebuild)
            {
                for (uint32_t i=0;i<n;++i) if (!Finite(boxes[i])) return false;
                previous.assign(boxes,boxes+n);
                cells.clear();
                lights.clear();
                order.resize(n);
                owner.resize(n);
                for (uint32_t i=0;i<n;++i) order[i]=i;
                Split(0,n);
            }
            else
            {
                for (uint32_t i=0;i<n;++i)
                {
                    if (std::memcmp(&boxes[i], &previous[i], sizeof(Box))==0) continue;
                    if (!Finite(boxes[i])) { previous.clear(); return false; }
                    previous[i]=boxes[i];
                    cells[owner[i]].dirty=true;
                }
            }
            for (auto& cell : cells)
            {
                if (!cell.dirty) continue;
                Box merged;
                for (auto i=cell.first;i<cell.end;++i)
                    merged=Box::Merge(merged,previous[order[i]]);
                cell.box=merged;
                cell.dirty=false;
            }
            // At most two million retained light/object pairs. Release buffers
            // on topology changes instead of accumulating high water marks.
            const size_t cap = std::min<size_t>(MaxLights, 2097152 / n);
            lights.resize(std::min(cap,lightCount));
            return true;
        }

        const Selection& Select(uint32_t id,const Sphere& sphere)
        {
            auto& result=lights[id];
            result.tested=result.skipped=0;
            result.bits.assign((previous.size()+31)/32,0u);
            for (const auto& cell:cells)
            {
                if (!sphere.intersects(cell.box))
                {
                    result.skipped+=cell.end-cell.first;
                    continue;
                }
                result.tested+=cell.end-cell.first;
                for (auto j=cell.first;j<cell.end;++j)
                {
                    const auto i=order[j];
                    if (sphere.intersects(previous[i])) result.bits[i/32]|=1u<<(i%32);
                }
            }
            result.objects.clear();
            for (uint32_t k=0;k<result.bits.size();++k)
            {
                uint32_t word=result.bits[k];
                if (!word) continue;
                for (uint32_t j=0;word;++j,word>>=1)
                    if (word&1u) result.objects.push_back(k*32+j);
            }
            return result;
        }
    };
}
