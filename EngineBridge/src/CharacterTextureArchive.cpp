#include "renegade/bridge/CharacterTextureArchive.h"

#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/DiagnosticService.h"
#include "renegade/bridge/PayloadDigest.h"
#include "renegade/bridge/ImportService.h"

#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace renegade::bridge
{
    using wi::ecs::Entity;
    using namespace wi::scene;

    static std::set<Entity> CharacterMaterials(const Scene& scene, bool fittedTemplate)
    {
        std::set<Entity> materials;
        if (fittedTemplate) {
            for (size_t i = 0; i < scene.materials.GetCount(); ++i)
                materials.insert(scene.materials.GetEntity(i));
        } else if (scene.metadatas.GetCount() != 0) {
            for (size_t i = 0; i < scene.objects.GetCount(); ++i) {
                auto node = scene.objects.GetEntity(i);
                while (node && !IsRenegadeCharacter(scene, node)) {
                    const auto* parent = scene.hierarchy.GetComponent(node);
                    node = parent ? parent->parentID : wi::ecs::INVALID_ENTITY;
                }
                if (!node) continue;
                const auto* mesh = scene.meshes.GetComponent(scene.objects[i].meshID);
                if (mesh)
                    for (const auto& subset : mesh->subsets) materials.insert(subset.materialID);
            }
        }

        return materials;
    }

    size_t EmbeddedCharacterImageSize(const MaterialComponent::TextureMap& slot)
    {
        const auto path = std::filesystem::u8path(slot.name);
        if (path.parent_path().filename() != "RenegadeCharacterImages" || !slot.resource.IsValid())
            return 0;
        const auto& bytes = slot.resource.GetFileData();
        std::string digest, error;
        if (bytes.empty() || !ComputePayloadSha256(bytes.data(), bytes.size(), digest, error) ||
            path.stem().u8string() != digest)
            return 0;
        std::error_code ec;
        return std::filesystem::is_regular_file(path, ec) ? 0 : bytes.size();
    }

    std::string CharacterTextureEvidence(const Scene& scene, bool fittedTemplate, bool checkPortableNames)
    {
        std::multiset<std::string> rows;
        for (const auto entity : CharacterMaterials(scene,fittedTemplate)) {
            const auto* material = scene.materials.GetComponent(entity);
            if (!material) continue;
            const auto* label = scene.names.GetComponent(entity);
            for (unsigned index=0; index<MaterialComponent::TEXTURESLOT_COUNT; ++index) {
                const auto& slot=material->textures[index];
                if (slot.name.empty() && !slot.resource.IsValid()) continue;
                std::string digest="missing";
                if (slot.resource.IsValid() && slot.resource.GetTexture().IsValid()) {
                    const auto& bytes=slot.resource.GetFileData();
                    std::string error;
                    if (bytes.empty()) digest="gpu-only";
                    else if (!ComputePayloadSha256(bytes.data(),bytes.size(),digest,error)) digest="unreadable";
                }
                if (checkPortableNames && !slot.name.empty()) {
                    const auto path = std::filesystem::u8path(slot.name);
                    if (path.parent_path().filename() != "RenegadeCharacterImages" ||
                        path.stem().u8string() != digest || std::filesystem::is_regular_file(path))
                        digest = "external:" + slot.name;
                }
                rows.insert((label ? label->name : std::string{})+"\t"+std::to_string(index)+"\t"+digest+"\n");
            }
        }
        std::ostringstream result;
        for (const auto& row:rows) result << row;
        return result.str();
    }

    void CaptureCharacterReviewFrame(const wi::graphics::Texture& frame)
    {
        static const char* output = std::getenv("RENEGADE_NPC_TEST_FRAME");
        static bool completed = false;
        if (!output || completed || !frame.IsValid()) return;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(std::string(output) + ".request", ec)) return;
        completed = true;
        const bool saved = wi::helper::saveTextureToFile(frame, output);
        std::ofstream(std::string(output) + ".status") << (saved ? "saved" : "failed");
    }

    void RecordCharacterTextureEvidence(DiagnosticService& diagnostics, const Scene& scene)
    {
        const auto bindings = CharacterTextureEvidence(scene, false, true);
        std::string digest, error;
        if (!ComputePayloadSha256(reinterpret_cast<const uint8_t*>(bindings.data()), bindings.size(), digest, error))
            digest = error;
        diagnostics.SetState("character_materials", {{"bindings", bindings}, {"sha256", digest}});
    }

    bool SerializeCharacterTextures(Scene& scene, wi::Archive& archive,
        bool fittedTemplate, std::string& error, ImportedSceneSummary* serializedSummary)
    {
        const auto materials=CharacterMaterials(scene,fittedTemplate);

        // Wicked serializes a texture by its resource-manager key. Temporarily
        // give native character maps portable keys, retaining the encoded image
        // until serialization finishes. Never rename the creator's live maps.
        struct ScopedNames {
            std::vector<std::pair<std::string*, std::string>> originals;
            ~ScopedNames() {
                for (auto& entry : originals) entry.first->swap(entry.second);
            }
        } names;
        struct Image { std::string key; wi::Resource retained; };
        std::map<std::pair<std::string,const void*>, Image> images;
        for (auto entity : materials) {
            auto* material = scene.materials.GetComponent(entity);
            if (!material) continue;
            for (auto& slot : material->textures) {
                // Stable-ID texture bindings have an empty Wicked path and use
                // the project's existing governed texture restoration service.
                if (slot.name.empty()) continue;
                auto& image = images[{slot.name,slot.resource.internal_state.get()}];
                if (image.key.empty()) {
                    wi::vector<uint8_t> fileBytes;
                    const auto* bytes = slot.resource.IsValid() ? &slot.resource.GetFileData() : nullptr;
                    if (!bytes || bytes->empty()) {
                        if (!wi::helper::FileRead(slot.name, fileBytes) || fileBytes.empty()) {
                            error = "Missing character material texture: " + slot.name;
                            return false;
                        }
                        bytes = &fileBytes;
                    }
                    std::string digest;
                    if (!ComputePayloadSha256(bytes->data(),bytes->size(),digest,error)) return false;
                    image.key = "RenegadeCharacterImages/" + digest +
                        std::filesystem::u8path(slot.name).extension().u8string();
                    image.retained = wi::resourcemanager::Load(image.key,
                        wi::resourcemanager::Flags::IMPORT_DELAY | wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA,
                        bytes->data(),bytes->size());
                    if (!image.retained.IsValid() || image.retained.GetFileData().size() != bytes->size()) {
                        error = "Could not retain character texture: " + slot.name;
                        return false;
                    }
                }
                names.originals.emplace_back(&slot.name,slot.name);
                slot.name = image.key;
            }
        }
        // The import round-trip fingerprint includes texture basenames. Compare
        // the reopened model to its serialized identities while these are live.
        if (serializedSummary) *serializedSummary = ImportService::Summarize(scene);
        // The resource mode controls the whole archive, including ordinary
        // mesh textures and sounds. An empty character image set only means
        // no character paths needed remapping.
        struct RestoreMode {
            wi::resourcemanager::Mode before = wi::resourcemanager::GetMode();
            ~RestoreMode() { wi::resourcemanager::SetMode(before); }
        } restore;
        wi::resourcemanager::SetMode(wi::resourcemanager::Mode::EMBED_FILE_DATA);
        scene.Serialize(archive);
        return true;
    }
}
