#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include "renegade/bridge/PackageIntegrityService.h"
#include "renegade/bridge/AssetRegistryService.h"
#include <algorithm>
#include <fstream>
#include <set>

namespace renegade::bridge
{
    namespace fs = std::filesystem;

    ModelImportCommitResult AdoptStockEnvironmentModel(
        const fs::path& library, const fs::path& selection,
        const std::string& projectRoot, const StableId& projectId)
    {
        ModelImportCommitResult result;
        try
        {
            const auto chosen = fs::canonical(selection);
            const auto relative = chosen.lexically_relative(fs::canonical(library));
            if (std::distance(relative.begin(), relative.end()) != 3 ||
                *relative.begin() == ".." || relative.extension() != ".rmodel")
            {
                result.error = "Select a model inside an installed environment pack.";
                return result;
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
                return result;
            }
            AssetCatalogue catalogue;
            if (!CreatorAssetWorkflowService().BuildCatalogueSnapshot(projectRoot, projectId, catalogue, result.error))
                return result;
            const auto sourceFolder = "SourceAssets/Models/" + name;
            const auto bundled = sourceFolder + "/" + name + ".glb";
            const auto sourcePath = fs::is_regular_file(fs::u8path(projectRoot) / fs::u8path(bundled))
                ? bundled : sourceFolder + ".glb";
            const auto retainedPath = fs::u8path(projectRoot) / fs::u8path(sourcePath);
            if (fs::is_regular_file(retainedPath))
            {
                AssetRegistry registry;
                if (!ReadAssetRegistry(projectRoot, projectId, registry, result.error)) return result;
                const auto source = std::find_if(registry.records.begin(), registry.records.end(),
                    [&](const auto& record) { return record.projectRelativePath == sourcePath; });
                WindowsGamePackageFileDigest retained;
                if (source != registry.records.end() &&
                    DigestWindowsGamePackageFile(retainedPath.generic_u8string(), retained, result.error) &&
                    retained.sha256 == expectedHash)
                {
                    for (const auto& entry : catalogue.entries)
                    {
                        if (entry.sourceAssetId != source->assetId || !CanPlaceCreatorModelAsset(entry)) continue;
                        result.assetId = entry.assetId;
                        result.assetProjectRelativePath = entry.projectRelativePath;
                        result.succeeded = true;
                        return result;
                    }
                }
                result.error = "A different or unavailable model already uses this source name: " + name;
                return result;
            }
            const auto temp = fs::temp_directory_path() / ("renegade-stock-" + GenerateStableId());
            if (!fs::create_directory(temp)) { result.error = "Could not stage the selected model."; return result; }
            struct Cleanup { fs::path path; ~Cleanup(){ std::error_code ec; fs::remove_all(path, ec); } } cleanup{temp};
            const auto glb = temp / (name + ".glb");
            const auto data = chosen.parent_path().parent_path() / "Data";
            std::ofstream out(glb, std::ios::binary);
            while (std::getline(recipe, line))
            {
                if (line.size() != 64 || line.find_first_not_of("0123456789abcdef") != std::string::npos)
                { result.error = "Invalid stock model resource reference."; return result; }
                std::ifstream in(data / line, std::ios::binary);
                if (!in || !(out << in.rdbuf()))
                { result.error = "Could not read the installed geometry or texture for " + name; return result; }
            }
            out.close();
            if (!recipe.eof() || !out) { result.error = "Could not assemble " + name; return result; }
            WindowsGamePackageFileDigest digest;
            if (!DigestWindowsGamePackageFile(glb.generic_u8string(), digest, result.error)) return result;
            if (digest.sha256 != expectedHash) { result.error = "Installed model integrity check failed: " + name; return result; }
            auto candidate = ModelImportCandidateService().PrepareModel(glb.generic_u8string());
            if (!candidate.IsReady()) { result.error = candidate.Error(); return result; }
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
                        return result;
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
            ModelImportCommitRequest request;
            request.projectRoot = projectRoot;
            request.projectId = projectId;
            request.assetName = name;
            request.destinationFolder = folder;
            request.creatorTags = {pack, group};
            CreatorModelTransformRecipe transform;
            transform.authored = true; // glTF metres and the supplied assembly origin are intentional.
            const bool animated = candidate.Summary().animations != 0 || candidate.PeekScene()->armatures.GetCount() != 0;
            return ModelImportCommitService().CommitModel(request, candidate, transform, animated);
        }
        catch (const fs::filesystem_error& failure)
        {
            result.error = failure.what();
            return result;
        }
    }
}
