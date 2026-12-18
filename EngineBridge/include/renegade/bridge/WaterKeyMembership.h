#pragma once
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <utility>

// Included by the pinned MetadataComponent overlay. No Scene, renderer or
// scripting dependencies here. Only live string fields with water keys register.
namespace renegade::water_index
{
    inline constexpr char WaterfallKey[] = "renegade.placeable_waterfall.definition.v1";
    inline constexpr char ConnectionKey[] = "renegade.river.connection.v1";
    enum : unsigned { Waterfall = 1, Connection = 2 };

    inline unsigned Mask(const std::string& name)
    {
        if (name == WaterfallKey) return Waterfall;
        if (name == ConnectionKey) return Connection;
        return 0;
    }

    // The native component array is contiguous. Address order inside the
    // current array is therefore ECS order. We never dereference a saved
    // address. Moving a component moves its registration, including on reserve.
    class Registry
    {
        std::mutex guard;
        std::map<std::uintptr_t, unsigned> entries;

    public:
        static Registry& Instance()
        {
            // Scene singletons can release components late in process teardown.
            static auto* registry = new Registry();
            return *registry;
        }

        void Update(const void* owner, unsigned mask)
        {
            const auto address = reinterpret_cast<std::uintptr_t>(owner);
            std::lock_guard<std::mutex> lock(guard);
            if (mask) entries[address] = mask;
            else entries.erase(address);
        }

        template<class Visitor>
        void Visit(const void* first, const void* last, unsigned mask, Visitor visitor)
        {
            const auto begin = reinterpret_cast<std::uintptr_t>(first);
            const auto end = reinterpret_cast<std::uintptr_t>(last);
            std::lock_guard<std::mutex> lock(guard);
            for (auto it = entries.lower_bound(begin); it != entries.end() && it->first <= end; ++it)
                if ((it->second & mask) && !visitor(it->first - begin, it->second)) break;
        }
    };

    template<class T> struct Membership {};
    template<> class Membership<std::string>
    {
        unsigned bits = 0;
        void SetBits(unsigned next)
        {
            if (next == bits) return;
            Registry::Instance().Update(this, next);
            bits = next;
        }

    public:
        Membership() = default;
        ~Membership() { SetBits(0); }
        Membership(const Membership& other) { SetBits(other.bits); }
        Membership(Membership&& other) noexcept
        {
            SetBits(other.bits);
            other.SetBits(0);
        }
        Membership& operator=(const Membership& other)
        {
            SetBits(other.bits);
            return *this;
        }
        Membership& operator=(Membership&& other) noexcept
        {
            if (this != &other)
            {
                SetBits(other.bits);
                other.SetBits(0);
            }
            return *this;
        }
        void WaterKeyAdded(const std::string& name) { SetBits(bits | Mask(name)); }
        void WaterKeyRemoved(const std::string& name) { SetBits(bits & ~Mask(name)); }
    };
}
