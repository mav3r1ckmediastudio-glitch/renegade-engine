#pragma once
#include "wiScene.h"
#include <optional>
#include <unordered_set>

namespace renegade::mobility
{
    using wi::ecs::Entity;
    using wi::scene::Scene;
    inline const std::string Override = "renegade.static.override";
    inline const std::string Imported = "renegade.static.imported";
    inline const std::string Detected = "renegade.static.detected";

    // Reserved on the pinned ObjectComponent only. Bit 22 belongs to terrain.
    // Do not create a heavyweight metadata component on every loose mesh.
    inline constexpr uint32_t Mask = 3u << 20;
    inline constexpr uint32_t AutoStatic = 1u << 20;
    inline constexpr uint32_t ForceDynamic = 2u << 20;
    inline constexpr uint32_t ForceStatic = 3u << 20;
    static_assert(wi::scene::ObjectComponent::WETMAP_ENABLED < AutoStatic);

    inline Entity Parent(const Scene& scene, Entity id)
    {
        const auto* h = scene.hierarchy.GetComponent(id);
        return h ? h->parentID : wi::ecs::INVALID_ENTITY;
    }

    // An explicit child decision wins. Explicit ancestor decisions override
    // import/detection defaults on descendant payloads, including after refresh.
    inline std::optional<bool> Choice(const Scene& scene, Entity id)
    {
        std::optional<bool> fallback;
        for (size_t depth = 0; id != wi::ecs::INVALID_ENTITY && depth < 128; ++depth)
        {
            if (const auto* obj = scene.objects.GetComponent(id))
            {
                const auto mode = obj->_flags & Mask;
                if (mode == ForceStatic || mode == ForceDynamic) return mode == ForceStatic;
                if (!fallback && mode == AutoStatic) fallback = true;
            }
            if (const auto* m = scene.metadatas.GetComponent(id))
            {
                const auto& v = m->bool_values;
                if (v.has(Override)) return v.get(Override);
                if (!fallback && v.has(Imported)) fallback = v.get(Imported);
                if (!fallback && v.has(Detected)) fallback = v.get(Detected);
            }
            id = Parent(scene, id);
        }
        return id == wi::ecs::INVALID_ENTITY ? fallback : std::optional<bool>(false);
    }

    inline void SetImportDefault(Scene& scene, bool value)
    {
        for (size_t i = 0; i < scene.transforms.GetCount(); ++i)
        {
            const auto id = scene.transforms.GetEntity(i);
            if (Parent(scene, id) != wi::ecs::INVALID_ENTITY) continue;
            auto* m = scene.metadatas.GetComponent(id);
            if (!m) m = &scene.metadatas.Create(id);
            m->bool_values.set(Imported, value);
        }
    }

    // Instantiate(attached=true) creates an extra transform above the
    // imported roots. Transfer the template default to this new root.
    inline void InheritTemplate(Scene& scene, Entity root, const Scene& source)
    {
        if (root == wi::ecs::INVALID_ENTITY) return;
        for (size_t i = 0; i < source.transforms.GetCount(); ++i)
        {
            const auto id = source.transforms.GetEntity(i);
            if (Parent(source,id) != wi::ecs::INVALID_ENTITY) continue;
            const auto* m = source.metadatas.GetComponent(id);
            if (!m || !m->bool_values.has(Imported)) continue;
            const bool value = m->bool_values.get(Imported);
            auto* target = scene.metadatas.GetComponent(root);
            if (!target) target = &scene.metadatas.Create(root);
            target->bool_values.set(Imported,value);
            return;
        }
    }

    // The wrapper survives replacement of a reusable payload.
    inline void CopyDefault(Scene& scene, Entity root, Entity wrapper)
    {
        const auto* m = scene.metadatas.GetComponent(root);
        auto* dest = scene.metadatas.GetComponent(wrapper);
        if (!dest) return;
        if (m && m->bool_values.has(Imported))
            dest->bool_values.set(Imported, m->bool_values.get(Imported));
        else
            dest->bool_values.erase(Imported);
    }

    struct Candidates
    {
        std::unordered_set<Entity> animated;
        explicit Candidates(const Scene& scene)
        {
            for (size_t i = 0; i < scene.animations.GetCount(); ++i)
                for (const auto& channel : scene.animations[i].channels)
                    animated.insert(channel.target);
        }
        bool Safe(const Scene& s, Entity id) const
        {
            const auto* obj = s.objects.GetComponent(id);
            if (!obj || !s.transforms.Contains(id)) return false;
            const auto* mesh = s.meshes.GetComponent(obj->meshID);
            if (!mesh || mesh->IsSkinned() || mesh->IsDynamic() ||
                !mesh->morph_targets.empty() || s.softbodies.Contains(obj->meshID)) return false;
            for (size_t depth = 0; id != wi::ecs::INVALID_ENTITY && depth < 128; ++depth)
            {
                const auto* body = s.rigidbodies.GetComponent(id);
                if ((body && (body->mass != 0 || body->IsKinematic())) ||
                    animated.count(id) || s.characters.Contains(id) || s.armatures.Contains(id) ||
                    s.humanoids.Contains(id) || s.scripts.Contains(id) || s.terrains.Contains(id) ||
                    s.springs.Contains(id) || s.inverse_kinematics.Contains(id) ||
                    s.animations.Contains(id) || s.softbodies.Contains(id)) return false;
                const auto* m = s.metadatas.GetComponent(id);
                if (m && m->preset != wi::scene::MetadataComponent::Preset::Custom) return false;
                id = Parent(s, id);
            }
            return id == wi::ecs::INVALID_ENTITY;
        }
    };
}
