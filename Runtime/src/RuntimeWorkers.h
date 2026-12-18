#pragma once

#include "renegade/bridge/RuntimeWorkerPolicy.h"
#include "wiJobSystem.h"
#include <Windows.h>
#include <thread>

namespace renegade::runtime
{
    // One read during opted-in launch. Never change affinity or resize a live pool.
    inline unsigned DetectWorkerLimit() noexcept
    {
        const unsigned logical = std::thread::hardware_concurrency();
        if (logical < 6 || logical > 64 || GetActiveProcessorGroupCount() != 1)
            return 0;
        HANDLE process = GetCurrentProcess();
        DWORD_PTR allowed = 0, system = 0;
        ULONG defaults = 0;
        if (!GetProcessAffinityMask(process, &allowed, &system) ||
            allowed != system || allowed != (UINT64_MAX >> (64 - logical)) ||
            !GetProcessDefaultCpuSets(process, nullptr, 0, &defaults) || defaults != 0)
            return 0;

        // Bounded buffer for a single group. Larger future layouts fall back.
        using Info = SYSTEM_CPU_SET_INFORMATION;
        alignas(Info) unsigned char buffer[64 * sizeof(Info)]{};
        ULONG bytes = 0;
        if (!GetSystemCpuSetInformation(reinterpret_cast<Info*>(buffer),
                sizeof(buffer), &bytes, process, 0) || bytes > sizeof(buffer))
            return 0;
        bridge::WorkerTopology topology;
        for (ULONG offset = 0; offset < bytes;)
        {
            if (bytes - offset < sizeof(Info) || offset % alignof(Info))
                return 0;
            const auto& record = *reinterpret_cast<const Info*>(buffer + offset);
            if (record.Size < sizeof(Info) || record.Size > bytes - offset ||
                record.Type != CpuSetInformation)
                return 0;
            const auto& cpu = record.CpuSet;
            if (cpu.Allocated || !topology.Add(cpu.Group, cpu.LogicalProcessorIndex,
                    cpu.EfficiencyClass))
                return 0;
            offset += record.Size;
        }
        return topology.Limit(logical);
    }

    inline void StartAutoWorkers()
    {
        if (wi::jobsystem::GetThreadCount() != 0)
            return;
        if (const unsigned limit = DetectWorkerLimit())
            wi::jobsystem::Initialize(limit);
    }
}
