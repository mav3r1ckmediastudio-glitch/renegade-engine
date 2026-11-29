#pragma once
#include "renegade/bridge/DependencyService.h"
#include "renegade/bridge/FootstepLibrary.h"
#include <filesystem>

namespace renegade::bridge
{
    template<typename Visit>
    bool VisitFootstepOverrides(const std::string& root, Visit visit, std::string& error)
    {
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::u8path(root) / "Content/Audio/Footsteps",ec)) {
            if (ec) error = ec.message();
            return !ec;
        }
        for (const auto& clip : FootstepRecordings) {
            const auto path = std::string("Content/Audio/Footsteps/") + clip.relativePath;
            const auto source = ResolveDependencyPath(root,path);
            if (!source.accepted) { error = source.error; return false; }
            if (source.exists && !visit(path,source)) return false;
        }
        return true;
    }
}
