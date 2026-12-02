#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include "renegade/bridge/PackageIntegrityService.h"
#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/CollisionService.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>

namespace renegade::bridge
{
    namespace fs = std::filesystem;

    void EnsureStockEnvironmentCollision(wi::scene::Scene& scene)
    {
        // Explicit collision proxies and animated assemblies own their physics.
        if (scene.rigidbodies.GetCount() || scene.colliders.GetCount() ||
            scene.armatures.GetCount() || scene.animations.GetCount()) return;
        using Body = wi::scene::RigidBodyPhysicsComponent;
        for (size_t i = 0; i < scene.objects.GetCount(); ++i)
        {
            const auto entity = scene.objects.GetEntity(i);
            if (!scene.objects[i].IsRenderable() || !CanAuthorCollisionShape(scene, entity, Body::TRIANGLE_MESH)) continue;
            if (const auto* component = scene.names.GetComponent(entity))
            {
                auto name = component->name;
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c){ return char(std::tolower(c)); });
                if (name.find("foliage") != std::string::npos || name.find("leaves") != std::string::npos) continue;
            }
            auto& body = scene.rigidbodies.Create(entity);
            body.shape = Body::TRIANGLE_MESH;
            body.mass = 0;
            body.friction = 0.85f;
            auto* metadata = scene.metadatas.GetComponent(entity);
            if (!metadata) metadata = &scene.metadatas.Create(entity);
            metadata->int_values.set(StockMeshCollisionKey,1);
        }
    }

    StockEnvironmentPreparation::~StockEnvironmentPreparation()
    {
        if (!temporaryDirectory.empty())
        {
            std::error_code ec;
            fs::remove_all(temporaryDirectory, ec);
        }
    }

    void PrepareStockEnvironmentModel(
        const fs::path& library, const fs::path& selection,
        const std::string& projectRoot, const StableId& projectId, StockEnvironmentPreparation& preparation)
    {
        auto& result = preparation.result;
        try
        {
            const auto chosen = fs::canonical(selection);
            const auto relative = chosen.lexically_relative(fs::canonical(library));
            if (std::distance(relative.begin(), relative.end()) != 3 ||
                *relative.begin() == ".." || relative.extension() != ".rmodel")
            {
                result.error = "Select a model inside an installed environment pack.";
                return;
            }
            const auto group = relative.parent_path().filename().u8string();
            const auto pack = relative.begin()->u8string();
            const auto name = chosen.stem().u8string();
            const auto folder = "Content/Models/" + pack + "/" + group;
            std::ifstream recipe(chosen);
            std::string line, expectedHash;
            if (!std::getline(recipe, line) || line != "Renegade stock GLB 1" ||
                !std::getline(recipe, expectedHash) || expectedHash.size() != 64)
            {
                result.error = "The installed model description is invalid.";
                return;
            }
            const auto sourceFolder = "SourceAssets/Models/" + name;
            const auto bundled = sourceFolder + "/" + name + ".glb";
            const auto sourcePath = fs::is_regular_file(fs::u8path(projectRoot) / fs::u8path(bundled))
                ? bundled : sourceFolder + ".glb";
            const auto retainedPath = fs::u8path(projectRoot) / fs::u8path(sourcePath);
            if (fs::is_regular_file(retainedPath))
            {
                AssetRegistry registry;
                if (!ReadAssetRegistry(projectRoot, projectId, registry, result.error)) return;
                const auto source = std::find_if(registry.records.begin(), registry.records.end(),
                    [&](const auto& record) { return record.projectRelativePath == sourcePath; });
                WindowsGamePackageFileDigest retained;
                if (source != registry.records.end() &&
                    DigestWindowsGamePackageFile(retainedPath.generic_u8string(), retained, result.error) &&
                    retained.sha256 == expectedHash)
                {
                    preparation.request.projectRoot = projectRoot;
                    preparation.request.projectId = projectId;
                    preparation.retainedSourceId = source->assetId;
                    return;
                }
                result.error = "A different or unavailable model already uses this source name: " + name;
                return;
            }
            const auto temp = fs::temp_directory_path() / ("renegade-stock-" + GenerateStableId());
            if (!fs::create_directory(temp)) { result.error = "Could not stage the selected model."; return; }
            preparation.temporaryDirectory = temp;
            const auto glb = temp / (name + ".glb");
            const auto data = chosen.parent_path().parent_path() / "Data";
            std::ofstream out(glb, std::ios::binary);
            while (std::getline(recipe, line))
            {
                if (line.size() != 64 || line.find_first_not_of("0123456789abcdef") != std::string::npos)
                { result.error = "Invalid stock model resource reference."; return; }
                std::ifstream in(data / line, std::ios::binary);
                if (!in || !(out << in.rdbuf()))
                { result.error = "Could not read the installed geometry or texture for " + name; return; }
            }
            out.close();
            if (!recipe.eof() || !out) { result.error = "Could not assemble " + name; return; }
            WindowsGamePackageFileDigest digest;
            if (!DigestWindowsGamePackageFile(glb.generic_u8string(), digest, result.error)) return;
            if (digest.sha256 != expectedHash) { result.error = "Installed model integrity check failed: " + name; return; }
            auto& candidate = preparation.candidate;
            candidate = ModelImportCandidateService().PrepareModel(glb.generic_u8string());
            if (!candidate.IsReady()) { result.error = candidate.Error(); return; }
            EnsureStockEnvironmentCollision(*candidate.PeekMutableScene());
            // Normal scene saves can refer to texture files outside the scene archive.
            // Give each embedded GLB image a durable name in the project import transaction.
            std::set<std::string> textures;
            const auto& model = *candidate.PeekScene();
            for (size_t i = 0; i < model.materials.GetCount(); ++i)
            {
                for (const auto& slot : model.materials[i].textures)
                {
                    if (slot.name.empty() || !textures.insert(slot.name).second) continue;
                    if (!slot.resource.IsValid() || slot.resource.GetFileData().empty())
                    {
                        result.error = "The stock model is missing texture data for " + slot.name;
                        return;
                    }
                    ModelImportDependency image;
                    image.referenceName = slot.name;
                    image.previewResourceName = slot.name;
                    const auto filename = fs::u8path(slot.name).filename();
                    image.retainedRelativePath = (fs::path("textures") / filename).generic_u8string();
                    const auto& bytes = slot.resource.GetFileData();
                    image.bytes.assign(bytes.begin(), bytes.end());
                    candidate.RetainMaterialInput(std::move(image));
                }
            }
            auto& request = preparation.request;
            request.projectRoot = projectRoot;
            request.projectId = projectId;
            request.assetName = name;
            request.destinationFolder = folder;
            request.creatorTags = {pack, group};
        }
        catch (const fs::filesystem_error& failure)
        {
            result.error = failure.what();
            return;
        }
    }
    ModelImportCommitResult CommitStockEnvironmentModel(StockEnvironmentPreparation& preparation)
    {
        if (!preparation.retainedSourceId.empty())
        {
            AssetCatalogue catalogue;
            auto& result = preparation.result;
            if (!CreatorAssetWorkflowService().BuildCatalogueSnapshot(preparation.request.projectRoot,
                    preparation.request.projectId, catalogue, result.error)) return result;
            for (const auto& entry : catalogue.entries)
            {
                if (entry.sourceAssetId != preparation.retainedSourceId || !CanPlaceCreatorModelAsset(entry)) continue;
                result.assetId = entry.assetId;
                result.assetProjectRelativePath = entry.projectRelativePath;
                result.succeeded = true;
                return result;
            }
            result.error = "The retained model has no placeable project asset.";
            return result;
        }
        if (preparation.result.succeeded || !preparation.result.error.empty() || !preparation.candidate.IsReady())
            return preparation.result;
        CreatorModelTransformRecipe transform;
        transform.authored = true;
        const auto& candidate = preparation.candidate;
        const bool animated = candidate.Summary().animations || candidate.PeekScene()->armatures.GetCount();
        return ModelImportCommitService().CommitModel(preparation.request, preparation.candidate, transform, animated);
    }

    ModelImportCommitResult AdoptStockEnvironmentModel(
        const fs::path& library, const fs::path& selection,
        const std::string& projectRoot, const StableId& projectId)
    {
        StockEnvironmentPreparation preparation;
        PrepareStockEnvironmentModel(library, selection, projectRoot, projectId, preparation);
        return CommitStockEnvironmentModel(preparation);
    }

}
