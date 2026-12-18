#pragma once
#include <atomic>
#include <cstddef>

// Studio and Runtime each link the bridge and the renderer into one process.
// This is a request from the active render path, never serialised hardware state.
namespace renegade::scheduling
{
    inline std::atomic<bool> requested{false};
    inline void SetRequested(bool enabled) { requested.store(enabled, std::memory_order_relaxed); }
    inline bool Requested() { return requested.load(std::memory_order_relaxed); }
    inline bool UseWorkers(std::size_t objects, unsigned workers)
    {
        return Requested() && objects >= 1024 && workers >= 4;
    }
}
