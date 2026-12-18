#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace renegade::scheduling
{
    // Owned by a single ground virtual texture. Track live indices, never
    // pointers to the previous owners of physical tiles (they may be gone).
    class TerrainPages
    {
        struct Entry
        {
            std::uint32_t index;
            std::uint16_t previous;
        };
        struct Span
        {
            std::uint32_t first, count;
        };
        static constexpr std::size_t MaxSpans = 64;
        std::vector<Entry> live;
        std::vector<Span> spans;
        const void* buffer = nullptr;
        const void* storage = nullptr;
        std::size_t length = 0;
        std::uint64_t lastPass = 0;
        bool added = false;
        bool full = true;
        mutable std::atomic<bool> recorded{false};

    public:
        void Reset()
        {
            buffer = storage = nullptr;
            live.clear();
            spans.clear();
            added = false;
            full = true;
        }

        // Called only on successful allocation. The first pass discovers
        // all live pages, including mip tails, directly from the table.
        void Assigned(std::uint32_t index)
        {
            if (!buffer) return;
            live.push_back({index, 0xffff});
            added = true;
        }

        template<class Atlas, class Tile>
        void Prepare(const Atlas& atlas, Tile* tiles, std::size_t count,
            const void* destination, std::uint16_t* upload, std::uint64_t pass, bool atlasChanged)
        {
            static_assert(!Tile{}.IsValid() && std::uint16_t(Tile{}) == 0xffff);
            // The copy pass can be omitted when a view isn't rendered. Do
            // not discard an unpublished delta when the upload slot rotates.
            const bool rebuild = buffer != destination || storage != tiles || length != count ||
                !recorded.load(std::memory_order_acquire);
            const bool validate = atlasChanged || added || pass != lastPass + 1;
            lastPass = pass;
            spans.clear();
            full = rebuild;
            if (rebuild)
            {
                buffer = destination;
                storage = tiles;
                length = count;
                live.clear();
                added = false;
                for (std::size_t i = 0; i < count; ++i)
                {
                    if (atlas.check_tile_resident(tiles[i]))
                        live.push_back({std::uint32_t(i), std::uint16_t(tiles[i])});
                    else
                        tiles[i] = {};
                    const std::uint16_t page = tiles[i];
                    std::memcpy(upload + i, &page, sizeof(page));
                }
                recorded.store(false, std::memory_order_release);
                return;
            }
            if (!validate) return;

            if (added)
            {
                // Multiple requests can address a page. Keep its original
                // published value until all atlas assignments have settled.
                std::sort(live.begin(), live.end(), [](const Entry& a, const Entry& b) {
                    return a.index != b.index ? a.index < b.index : a.previous < b.previous;
                });
                live.erase(std::unique(live.begin(), live.end(), [](const Entry& a, const Entry& b) {
                    return a.index == b.index;
                }), live.end());
                added = false;
            }
            std::size_t retained = 0;
            for (const Entry entry : live)
            {
                auto& tile = tiles[entry.index];
                if (!atlas.check_tile_resident(tile))
                    tile = {};
                const std::uint16_t page = tile;
                if (tile.IsValid()) live[retained++] = {entry.index, page};
                if (page == entry.previous || full) continue;
                if (!spans.empty() && spans.back().first + spans.back().count == entry.index)
                    ++spans.back().count;
                else if (spans.size() < MaxSpans)
                    spans.push_back({entry.index, 1});
                else
                    full = true;
                std::memcpy(upload + entry.index, &page, sizeof(page));
            }
            live.resize(retained);
            if (full)
            {
                // Bound command count on scattered edits. Every tile has
                // already been validated, including pages evicted this pass.
                spans.clear();
                for (std::size_t i = 0; i < count; ++i)
                {
                    const std::uint16_t page = tiles[i];
                    std::memcpy(upload + i, &page, sizeof(page));
                }
            }
            if (full || !spans.empty()) recorded.store(false, std::memory_order_release);
        }

        // The GPU table persists. Read only ranges written in THIS upload
        // slot. Other bytes in a rotating staging buffer may be stale.
        template<class CopyAll, class CopyBytes>
        void Record(CopyAll copyAll, CopyBytes copyBytes) const
        {
            if (full)
                copyAll();
            else
                for (const auto& span : spans)
                    copyBytes(std::uint64_t(span.first) * 2, std::uint64_t(span.count) * 2);
            recorded.store(true, std::memory_order_release);
        }
    };
}
