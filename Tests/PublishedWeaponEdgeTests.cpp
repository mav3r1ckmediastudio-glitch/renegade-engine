#include "renegade/bridge/EquipmentAssetService.h"
#include "renegade/bridge/AssetRegistryService.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

using namespace renegade::bridge;
namespace fs=std::filesystem;
void Check(bool ok,const std::string& message);

void CheckPublishedWeaponEdges(const fs::path& root,const StableId& project,const StableId& weaponId) {
    AssetRegistry registry;
    EquipmentAssetDocument parsed;
    std::string error;
    // The build graph adds loadout and setup edges to a published equipment record.
    const auto loadoutPath = fs::path("Content/Player/Loadouts") / (weaponId + ".slots");
    const auto setupPath = fs::path("Content/Player/Weapons/Fixture/setup.weapon");
    fs::create_directories((root / loadoutPath).parent_path());
    fs::create_directories((root / setupPath).parent_path());
    std::ofstream(root / loadoutPath) << weaponId << '\t' << setupPath.generic_u8string() << '\n';
    std::ofstream(root / setupPath) << "{}";
    Check(ReadAssetRegistry(root.generic_u8string(),project,registry,error),"read equipment registry");
    std::vector<StableId> fileIds;
    for (const auto& path : {loadoutPath, setupPath}) {
        AssetRecord file;
        file.assetId = GenerateStableId();
        file.dependencyNodeId = "asset:" + file.assetId;
        file.projectRelativePath = path.generic_u8string();
        file.provider = "lp07.rasset";
        file.contentHash = "fnv1a64:0000000000000001";
        registry.records.push_back(file);
        fileIds.push_back(file.assetId);
    }
    auto weaponRecord = std::find_if(registry.records.begin(), registry.records.end(),
        [&](const AssetRecord& asset) { return asset.assetId == weaponId; });
    Check(weaponRecord != registry.records.end(),"packaged weapon registry record");
    weaponRecord->provider = "lp07.rasset";
    weaponRecord->dependencyAssetIds = fileIds;
    Check(WriteAssetRegistry(root.generic_u8string(),registry).success,"persist packaged edges");
    Check(LoadEquipmentAsset(root.generic_u8string(),project,weaponId,parsed,error),error);
    weaponRecord->dependencyAssetIds.pop_back();
    Check(WriteAssetRegistry(root.generic_u8string(),registry).success,"persist incomplete graph");
    Check(!LoadEquipmentAsset(root.generic_u8string(),project,weaponId,parsed,error),
        "accepted missing published weapon setup edge");
}
