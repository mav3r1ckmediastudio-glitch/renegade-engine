#pragma once
#include "CommandService.h"
#include <unordered_map>
#include "StaticObjectPolicy.h"

namespace renegade::bridge
{
    inline bool StaticObjectTarget(const wi::scene::Scene& s, wi::ecs::Entity id)
    {
        // Transient terrain and vegetation projections are recreated at load.
        // Only their authored sources are eligible for persistent edits.
        const auto* meta = s.metadatas.GetComponent(id);
        if (meta && meta->runtimeProjectionOnly) return false;
        return s.transforms.Contains(id) && !s.cameras.Contains(id) &&
            !s.lights.Contains(id) && !s.characters.Contains(id) &&
            !s.terrains.Contains(id) && !s.weathers.Contains(id) &&
            !s.emitters.Contains(id) && !s.sounds.Contains(id);
    }

    struct StaticSelection
    {
        size_t count = 0, enabled = 0;
        bool Mixed() const { return enabled && enabled != count; }
    };
    inline StaticSelection InspectStaticObjects(const wi::scene::Scene& s,
        const std::vector<wi::ecs::Entity>& selection)
    {
        StaticSelection result;
        for (auto id : selection)
        {
            if (!StaticObjectTarget(s,id)) continue;
            ++result.count;
            if (mobility::Choice(s,id).value_or(false)) ++result.enabled;
        }
        return result;
    }

    class StaticObjectCommand final : public ICommand
    {
        using Entity = wi::ecs::Entity;
        using Scene = wi::scene::Scene;
        Scene& scene;
        struct Edit { Entity id; bool created; std::optional<bool> old; bool object; uint32_t bits; };
        std::vector<Edit> edits;
        const std::string& key;
        bool value;

        uint32_t Mode() const
        {
            return key == mobility::Detected ? mobility::AutoStatic :
                (value ? mobility::ForceStatic : mobility::ForceDynamic);
        }

        void Add(Entity id)
        {
            if (const auto* obj = scene.objects.GetComponent(id))
            {
                const auto bits = obj->_flags & mobility::Mask;
                if (bits != Mode()) edits.push_back({id, false, {}, true, bits});
                return;
            }
            auto* m = scene.metadatas.GetComponent(id);
            std::optional<bool> old;
            if (m && m->bool_values.has(key)) old = m->bool_values.get(key);
            if (old != value) edits.push_back({id, !m, old, false, 0});
        }
    public:
        StaticObjectCommand(Scene& s, const std::vector<Entity>& ids, bool enabled)
            : scene(s), key(mobility::Override), value(enabled)
        {
            std::unordered_set<Entity> seen;
            for (auto id : ids)
                if (StaticObjectTarget(s,id) && seen.insert(id).second) Add(id);
        }

        // Discovery is explicit. Only wholly eligible reusable instances
        // get a wrapper default. Never store a decision in a replaceable child.
        explicit StaticObjectCommand(Scene& s)
            : scene(s), key(mobility::Detected), value(true)
        {
            mobility::Candidates filter(s);
            std::unordered_map<Entity,bool> eligible;
            for (size_t i = 0; i < s.objects.GetCount(); ++i)
            {
                const auto id = s.objects.GetEntity(i);
                Entity root = id;
                for (auto cur = id, depth = Entity(0); cur != wi::ecs::INVALID_ENTITY && depth < 128;
                    cur = mobility::Parent(s,cur), ++depth)
                {
                    auto* m = s.metadatas.GetComponent(cur);
                    if (m && m->string_values.has("renegade.reusable_asset_id")) { root = cur; break; }
                }
                bool safe = !mobility::Choice(s,id).has_value() && filter.Safe(s,id);
                auto pair = eligible.emplace(root,safe);
                if (!safe) pair.first->second = false;
            }
            for (size_t i = 0; i < s.transforms.GetCount(); ++i)
            {
                auto id = s.transforms.GetEntity(i);
                auto it = eligible.find(id);
                if (it != eligible.end() && it->second && StaticObjectTarget(s,id)) Add(id);
            }
        }
        size_t Count() const { return edits.size(); }
        bool Execute() override
        {
            if (edits.empty()) return false;
            for (const auto& e : edits)
                if (!scene.transforms.Contains(e.id) || scene.objects.Contains(e.id) != e.object) return false;
            for (const auto& e : edits)
            {
                if (e.object)
                {
                    auto& flags = scene.objects.GetComponent(e.id)->_flags;
                    flags = (flags & ~mobility::Mask) | Mode();
                    continue;
                }
                auto* m = scene.metadatas.GetComponent(e.id);
                if (!m) m = &scene.metadatas.Create(e.id);
                m->bool_values.set(key,value);
            }
            return true;
        }
        void Undo() override
        {
            for (auto it = edits.rbegin(); it != edits.rend(); ++it)
            {
                if (it->object)
                {
                    if (auto* obj = scene.objects.GetComponent(it->id))
                        obj->_flags = (obj->_flags & ~mobility::Mask) | it->bits;
                    continue;
                }
                auto* m = scene.metadatas.GetComponent(it->id);
                if (!m) continue;
                if (it->old) m->bool_values.set(key,*it->old);
                else m->bool_values.erase(key);
                if (it->created && m->preset == wi::scene::MetadataComponent::Preset::Custom &&
                    !m->_flags && !m->runtimeProjectionOnly && !m->bool_values.size() &&
                    !m->int_values.size() && !m->float_values.size() && !m->string_values.size())
                    scene.metadatas.Remove(it->id);
            }
        }
    };
}
