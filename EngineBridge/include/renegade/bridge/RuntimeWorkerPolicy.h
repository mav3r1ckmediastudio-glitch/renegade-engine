#pragma once

#include <array>
#include <cstdint>

namespace renegade::bridge
{
    inline constexpr char AutoWorkersArgument[] = "--renegade-auto-workers";

    // The pinned Windows job system binds worker i to logical processor i+1.
    // A count can only select a contiguous prefix. Zero leaves Wicked in charge.
    struct WorkerTopology
    {
        std::array<std::uint8_t, 64> classes{};
        std::uint64_t seen = 0;

        bool Add(unsigned group, unsigned index, std::uint8_t efficiencyClass) noexcept
        {
            if (group != 0 || index >= classes.size() || (seen & (1ull << index)))
                return false;
            seen |= 1ull << index;
            classes[index] = efficiencyClass;
            return true;
        }

        unsigned Limit(unsigned logicalCount) const noexcept
        {
            if (logicalCount < 6 || logicalCount > classes.size())
                return 0;
            const auto mask = UINT64_MAX >> (64 - logicalCount);
            if (seen != mask)
                return 0;
            unsigned fast = 1;
            while (fast < logicalCount && classes[fast] == classes[0])
                ++fast;
            if (fast < 5 || fast == logicalCount)
                return 0;
            for (unsigned i = fast; i < logicalCount; ++i)
                if (classes[i] >= classes[0])
                    return 0;
            return fast - 1;
        }
    };
}
