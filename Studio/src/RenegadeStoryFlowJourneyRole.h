#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace renegade::studio
{
    enum class JourneyBranchRole
    {
        Main,
        Options,
        LoadSave,
        Failure,
        Detached,
        Custom,
        Overlay,
    };

    // A node can have one status and sit on a differently coloured route.
    // Keep category names and RGB values independent of the rendering toolkit.
    struct JourneyKey { const char* label; unsigned char red, green, blue; };
    inline JourneyKey JourneyKeyFor(JourneyBranchRole role) noexcept
    {
        switch (role)
        {
        case JourneyBranchRole::Main:     return {"Progress", 114, 204, 134};
        case JourneyBranchRole::Options:  return {"Settings", 185, 137, 248};
        case JourneyBranchRole::LoadSave: return {"Save / load", 61, 199, 194};
        case JourneyBranchRole::Failure:  return {"Failure / exit", 243, 106, 96};
        case JourneyBranchRole::Detached: return {"Unreachable", 240, 179, 83};
        case JourneyBranchRole::Overlay:  return {"Overlay", 170, 183, 201};
        default:                          return {"Other", 94, 173, 249};
        }
    }

    // One classification seam drives both branch-lane accents and Inspector
    // exit bullets, so colour can never disagree between those two surfaces.
    [[nodiscard]] inline JourneyBranchRole JourneyRoleForOutcome(
        std::string outcome,
        const bool detached = false)
    {
        if (detached)
            return JourneyBranchRole::Detached;
        std::transform(outcome.begin(), outcome.end(), outcome.begin(),
            [](const unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
        const auto contains = [&](const char* token)
        {
            return outcome.find(token) != std::string::npos;
        };
        if (outcome == "next" || contains("new_game") ||
            contains("flow.start") || outcome == "continue" ||
            outcome == "start" || outcome == "level.complete")
        {
            return JourneyBranchRole::Main;
        }
        if (contains("option") || contains("setting") ||
            contains("audio") || contains("video") || contains("control") ||
            contains("graphic") || contains("accessib"))
        {
            return JourneyBranchRole::Options;
        }
        if (contains("load") || contains("save") ||
            contains("slot"))
        {
            return JourneyBranchRole::LoadSave;
        }
        if (contains("death") || contains("fail") || contains("respawn") ||
            contains("restart") || contains("quit") || contains("lose") ||
            outcome == "retry" || outcome == "exit")
        {
            return JourneyBranchRole::Failure;
        }
        return JourneyBranchRole::Custom;
    }
}
