#include "renegade/bridge/StockVehiclePrefab.h"
#include "renegade/bridge/PreparedSceneAssembly.h"
#include "renegade/bridge/AssetRegistryService.h"
#include <fstream>

namespace renegade::bridge {
namespace fs = std::filesystem;
ModelImportCommitResult AdoptStockVehiclePrefab(const fs::path& library, const fs::path& selection,
    const std::string& projectRoot, const StableId& project)
{
    ModelImportCommitResult result;
    std::error_code ec;
    const auto root = fs::canonical(library, ec);
    if (ec) { result.error = "The vehicle library is unavailable."; return result; }
    const auto file = fs::canonical(selection, ec);
    if (ec || file.parent_path() != root || file.extension() != ".rvehicle") {
        result.error = "Choose a prefab from the installed vehicle library."; return result;
    }
    std::ifstream input(file, std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    if (bytes.empty() || input.bad()) { result.error = "Could not read the vehicle prefab."; return result; }
    const auto name = file.stem().u8string();
    result.assetProjectRelativePath = "Content/Prefabs/" + name + ".rasset";
    const auto destination = fs::u8path(projectRoot) / fs::u8path(result.assetProjectRelativePath);
    if (fs::exists(destination)) {
        ReusableModelAssetDocument existing;
        AssetRegistry registry;
        if (!ReadReusableModelAssetDocument(destination.generic_u8string(), existing, result.error) ||
            !ReadAssetRegistry(projectRoot, project, registry, result.error)) return result;
        for (const auto& entry : registry.records) {
            if (entry.projectRelativePath == result.assetProjectRelativePath && entry.assetId == existing.manifest.assetId &&
                existing.manifest.projectId == project && existing.payload == bytes) {
                result.succeeded = true;
                result.assetId = entry.assetId;
                return result;
            }
        }
        result.error = "A different prefab already uses the name " + name + ".";
        return result;
    }
    wi::Archive archive(file.generic_u8string(), true);
    if (!archive.IsOpen()) { result.error = "Could not open the vehicle scene."; return result; }
    wi::scene::Scene scene;
    scene.Serialize(archive);
    const auto anchor = scene.Entity_FindByName("__renegade_creator_authored_transform");
    if (!IsSceneAssembly(scene, anchor) || scene.rigidbodies.GetCount() != 1 || scene.objects.GetCount() == 0) {
        result.error = "The installed vehicle has no complete chassis."; return result;
    }
    result.succeeded = CommitSceneAssemblyPrefab(projectRoot, project, scene, name, result.assetId, result.error, &bytes);
    result.committed = result.succeeded;
    return result;
}
}
