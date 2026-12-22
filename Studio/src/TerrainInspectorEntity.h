#pragma once
#include "wiScene.h"

namespace renegade::studio
{
    // Resolve a control point or a descendant without scanning unrelated
    // splines on every Inspector layout. Bound the walk for damaged hierarchies.
    inline wi::ecs::Entity InspectorRiver(const wi::scene::Scene& scene, wi::ecs::Entity entity)
    {
        for (std::size_t depth=0; entity!=wi::ecs::INVALID_ENTITY && depth<=scene.hierarchy.GetCount(); ++depth)
        {
            if (scene.splines.Contains(entity))
            {
                const auto* material=scene.materials.GetComponent(entity);
                if (material && material->shaderType==wi::scene::MaterialComponent::SHADERTYPE_WATER)
                    return entity;
            }
            const auto* parent=scene.hierarchy.GetComponent(entity);
            if (!parent || parent->parentID==entity) break;
            entity=parent->parentID;
        }
        return wi::ecs::INVALID_ENTITY;
    }

    // Authoring must target the same terrain presented by the workspace,
    // even while a river node or Player Start remains selected for preview.
    inline wi::ecs::Entity TerrainInspectorEntity(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity selection,
        const bool terrainWorkspace) noexcept
    {
        if (!terrainWorkspace) return selection;
        return scene.terrains.GetCount() > 0
            ? scene.terrains.GetEntity(0) : wi::ecs::INVALID_ENTITY;
    }
}
