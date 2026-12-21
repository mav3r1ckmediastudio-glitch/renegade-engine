#include "renegade/bridge/ParticleStarterEffects.h"
#include <algorithm>
#include <filesystem>
#include <map>

namespace renegade::bridge
{
    namespace
    {
        constexpr auto Owner = "b3d32dad-5089-4e09-a48f-232fc729146e";
        // The original eight effects share ten images. Aliases are normalised
        // once in the shipped data, so the three ember layers share a texture.
        const std::map<StableId, std::string> Sources = {
        {"b27d3687-835f-4c9d-8201-199bc47b70aa", "supplied-smoke"},
        {"88c8e2bf-7767-4a73-a0dc-7d99d72f2813", "supplied-candle"},
        {"0ee6305f-5146-41c1-a021-cde0bbb7bcda", "supplied-ember"},
        {"e88598f6-ce1c-4313-9015-d5c9696453ea", "supplied-distortion"},
        {"bd22d70a-2c4d-46a9-a1b9-fef751766115", "supplied-flame"},
        {"c0743792-f2c5-4499-9eeb-971a94cdc8fa", "supplied-steam"},
        {"ae39ec16-665e-43c5-b018-447a088bee41", "supplied-mist"},
        {"c803d845-1d18-460e-9ed5-d640e767cc6b", "supplied-leaf1"},
        {"bdd1a1ba-f727-4f1f-bbc7-01eaa108a3ca", "supplied-leaf3"},
        {"fb0f9e2c-e74d-4738-bff7-45ee4871d425", "supplied-leaf2"},
        };

        template<class Effect, class Visitor>
        bool VisitSlots(Effect& effect, Visitor visit)
        {
            constexpr MaterialTextureSlot extra[] = {MaterialTextureSlot::Normal,
                MaterialTextureSlot::Surface, MaterialTextureSlot::Emissive, MaterialTextureSlot::Occlusion};
            for (size_t i = 0; i < effect.layers.size(); ++i)
            {
                auto& layer = effect.layers[i];
                if (!layer.texture.empty() && !visit(i, MaterialTextureSlot::BaseColor, layer.texture))
                    return false;
                for (size_t j = 0; j < layer.extraTextures.size(); ++j)
                    if (!layer.extraTextures[j].empty() && !visit(i, extra[j], layer.extraTextures[j]))
                        return false;
            }
            return true;
        }
    }

    void ParticleStarterEffects::Load(const std::string& textureDirectory, std::string& warning)
    {
        namespace fs = std::filesystem;
        textures.clear();
        effects.clear();
        warning.clear();
        if (textureDirectory.empty()) { warning = "Cannot locate the stock effects folder."; return; }
        const auto base = fs::u8path(textureDirectory).parent_path() / "StarterEffects";
        std::string error;
        auto entries = ListParticleEffects(base.u8string(), Owner, error);
        if (entries.empty())
        {
            warning = "Stock effects are missing or unreadable. Check the Studio installation.";
            return;
        }
        std::vector<ParticleTextureEntry> images;
        if (!ReadIncludedParticleTextures(textureDirectory, images, warning)) return;
        for (const auto& source : Sources)
        {
            auto it = std::find_if(images.begin(), images.end(),
                [&](const auto& image) { return image.id == source.second; });
            if (it == images.end()) continue;
            auto texture = *it;
            // These two approved sheets differ from the texture browser variants.
            if (texture.id == "supplied-flame" || texture.id == "supplied-mist")
            {
                const bool flame = texture.id == "supplied-flame";
                texture.id = flame ? "starter-flame" : "starter-mist";
                texture.file = flame ? "flame.png" : "mist.png";
                texture.sourcePath = (base / texture.file).u8string();
                texture.width = 2048;
                texture.height = flame ? 2048 : 1024;
                std::error_code ec;
                if (!fs::is_regular_file(fs::u8path(texture.sourcePath), ec)) continue;
            }
            textures.emplace(source.first, std::move(texture));
        }
        for (auto& effect : entries)
        {
            if (!VisitSlots(effect, [&](size_t, MaterialTextureSlot, const auto& id) {
                return textures.count(id) != 0;
            })) { warning = "Some stock effects are missing their textures."; continue; }
            effects.push_back(std::move(effect));
        }
        if (!error.empty()) warning = "Some stock effects could not be read.";
        if (effects.size() < 8 && warning.empty()) warning = "Stock effects are incomplete. Check the Studio installation.";
    }

    bool ParticleStarterEffects::Adopt(const std::string& root, const StableId& project,
        ParticleEffect& draft, std::string& error) const
    {
        error.clear();
        if (!IsValidStableId(project) || !ValidateParticleEffect(draft, error)) return false;
        auto candidate = draft;
        std::unordered_map<StableId, StableId> mapped;
        const bool ok = VisitSlots(candidate, [&](size_t, MaterialTextureSlot, StableId& id) {
            const auto source = textures.find(id);
            if (source == textures.end()) return true; // user assigned a project texture
            if (!mapped.count(id))
            {
                auto texture = source->second;
                if (!AdoptParticleTexture(root, project, texture, error)) return false;
                mapped.emplace(id, texture.assetId);
            }
            id = mapped.at(id);
            return true;
        });
        if (!ok) return false;
        candidate.id.clear();
        draft = std::move(candidate);
        return true;
    }

    bool ParticleStarterEffects::Preview(wi::scene::Scene& scene, const std::string& root,
        const StableId& project, ParticleEffect draft, wi::ecs::Entity& entity, std::string& error) const
    {
        // Preview must not import anything. Keep real project bindings on the
        // native command and bind stock images only in the private preview.
        struct Binding { size_t layer; MaterialTextureSlot slot; wi::Resource resource; };
        std::vector<Binding> bindings;
        if (scene.emitters.GetCount()) { error = "Particle preview was not reset."; return false; }
        if (!VisitSlots(draft, [&](size_t layer, MaterialTextureSlot slot, StableId& id) {
            const auto source = textures.find(id);
            if (source == textures.end()) return true;
            auto image = LoadParticleTexturePreview(root, project, source->second, error);
            if (!image.IsValid()) return false;
            bindings.push_back({layer, slot, image});
            id.clear();
            return true;
        })) return false;
        ParticleEffectCommand command(scene, root, project, std::move(draft));
        if (!command.Execute()) { error = command.Error(); return false; }
        entity = command.Entity();
        for (const auto& binding : bindings)
        {
            auto* material = binding.layer < scene.emitters.GetCount()
                ? scene.materials.GetComponent(scene.emitters.GetEntity(binding.layer)) : nullptr;
            if (!material)
            {
                scene.Entity_Remove(entity);
                entity = wi::ecs::INVALID_ENTITY;
                error = "Could not bind the stock preview.";
                return false;
            }
            material->textures[WickedTextureSlot(binding.slot)].resource = binding.resource;
            material->SetDirty();
        }
        UpdateParticleEffectSprites(scene, 0);
        return true;
    }
}
