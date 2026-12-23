#pragma once

#include "renegade/bridge/ParticleTextureLibraryService.h"
#include <unordered_map>

namespace renegade::bridge
{
    // The catalogue is read only. Stock texture identifiers are local to a
    // starter draft, never valid as project bindings in a scene or preset.
    struct ParticleStarterEffects
    {
        std::vector<ParticleEffect> effects;
        std::unordered_map<StableId, ParticleTextureEntry> textures;

        void Load(const std::string& textureDirectory, std::string& warning);
        bool Adopt(const std::string& root, const StableId& project,
            ParticleEffect& draft, std::string& error) const;

        // Only for the picker's private, single-effect preview scene.
        bool Preview(wi::scene::Scene& scene, const std::string& root,
            const StableId& project, ParticleEffect draft,
            wi::ecs::Entity& entity, std::string& error) const;
    };
}
