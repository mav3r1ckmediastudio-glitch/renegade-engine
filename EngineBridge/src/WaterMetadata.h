#pragma once
#include "wiScene.h"
#include "renegade/bridge/WaterKeyMembership.h"
#include <cassert>
#include <string>
#include <vector>

namespace renegade::bridge::water_metadata
{
    // Current array bounds isolate this scene, even while another scene loads.
    // No membership or raw component pointer is cached by a renderer.
    template<class Visitor>
    inline void Visit(const wi::scene::Scene& scene, unsigned mask, Visitor visitor)
    {
        using Binding = water_index::Membership<std::string>;
        using Record = wi::scene::MetadataComponent;
        const auto& records = scene.metadatas;
        const size_t count = records.GetCount();
        if (!count) return;
        const Binding* first = &records[0].string_values;
        const Binding* last = &records[count - 1].string_values;
        water_index::Registry::Instance().Visit(first, last, mask,
            [&](std::uintptr_t offset, unsigned bits) {
                assert(offset % sizeof(Record) == 0);
                const size_t slot = offset / sizeof(Record);
                assert(slot < count);
                return visitor(slot, bits);
            });
    }

    // Return slots in native order for the current read phase only. Always
    // decode current values, including replacements under an existing key.
    inline std::vector<size_t> Find(const wi::scene::Scene& scene,
        const std::string& key, bool /*allowWorkers*/)
    {
        std::vector<size_t> matches;
        const unsigned mask = water_index::Mask(key);
        if (mask)
        {
            Visit(scene, mask, [&](size_t slot, unsigned) {
                matches.push_back(slot);
                return true;
            });
        }
        else
        {
            const auto& records = scene.metadatas;
            for (size_t i = 0; i < records.GetCount(); ++i)
                if (records[i].string_values.has(key)) matches.push_back(i);
        }
        return matches;
    }

    inline bool ContainsEither(const wi::scene::Scene& scene,
        const std::string& first, const std::string& second)
    {
        const unsigned a = water_index::Mask(first);
        const unsigned b = water_index::Mask(second);
        if (!a || !b)
            return !Find(scene, first, false).empty() || !Find(scene, second, false).empty();
        bool found = false;
        Visit(scene, a | b, [&](size_t, unsigned) {
            found = true;
            return false;
        });
        return found;
    }
}
