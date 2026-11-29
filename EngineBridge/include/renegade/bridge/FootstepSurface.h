#pragma once
#include "renegade/bridge/ObjectImpactSurfaceService.h"

namespace renegade::bridge
{
    struct FootstepSurface { const char* folder; const char* prefix; const char* keyword; };
    inline constexpr FootstepSurface FootstepSurfaces[] = {
        {"01 Grass","grass","grass"}, {"02 Dirt","dirt","dirt"}, {"03 Gravel","gravel","gravel"},
        {"04 Sand","sand","sand"}, {"05 Mud","mud","mud"}, {"06 Shallow Water","shallow-water","water"},
        {"07 Snow","snow","snow"}, {"08 Wood Planks","wood-planks","wood"},
        {"09 Stone and Concrete","stone-and-concrete","stone"}, {"10 Metal","metal","metal"},
        {"11 Carpet and Interior","carpet-and-interior","carpet"}, {"12 Leaves and Forest Floor","leaves-and-forest-floor","forest"}
    };

    inline constexpr const char* FootstepSurfaceKey = "renegade.footstep_surface";
    // The inspector uses zero for automatic selection.
    inline size_t AuthoredFootstepSurface(const wi::scene::Scene& scene, wi::ecs::Entity entity)
    {
        const auto* metadata = scene.metadatas.GetComponent(entity);
        if (metadata && metadata->string_values.has(FootstepSurfaceKey)) {
            const auto& value = metadata->string_values.get(FootstepSurfaceKey);
            for (size_t i = 0; i < std::size(FootstepSurfaces); ++i)
                if (value == FootstepSurfaces[i].prefix) return i + 1;
        }
        return 0;
    }

    class SetFootstepSurfaceCommand final : public ICommand
    {
        wi::scene::Scene& scene;
        wi::ecs::Entity entity;
        size_t before, after;
        void Apply(size_t choice)
        {
            auto* metadata = scene.metadatas.GetComponent(entity);
            if (choice == 0) {
                if (metadata) metadata->string_values.erase(FootstepSurfaceKey);
                return;
            }
            if (!metadata) metadata = &scene.metadatas.Create(entity);
            metadata->string_values.set(FootstepSurfaceKey,FootstepSurfaces[choice-1].prefix);
        }
    public:
        SetFootstepSurfaceCommand(wi::scene::Scene& scene, wi::ecs::Entity entity, size_t choice)
            : scene(scene), entity(entity), before(AuthoredFootstepSurface(scene,entity)), after(choice) {}
        bool Execute() override
        {
            if (before == after || after > std::size(FootstepSurfaces) || !CanAuthorObjectImpactSurface(scene,entity)) return false;
            Apply(after);
            return true;
        }
        void Undo() override { Apply(before); }
    };
}
