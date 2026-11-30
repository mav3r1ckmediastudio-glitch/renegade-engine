#include "renegade/bridge/ReusableAssetDependencyService.h"
#include "renegade/bridge/InventoryLootAuthoringService.h"
#include "renegade/bridge/InventoryPickupAuthoringService.h"
#include "renegade/bridge/CharacterGibSettings.h"
#include "renegade/bridge/CharacterPrefabService.h"
#include "renegade/bridge/WeaponSetupResources.h"
#include "renegade/bridge/WeaponLoadout.h"

#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/ReusableAssetService.h"
#include "renegade/bridge/TerrainPropDocument.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/PlayerPrefabService.h"
#include "renegade/bridge/EquipmentAssetService.h"
#include "renegade/bridge/ProjectileAssetService.h"
#include "renegade/bridge/SceneDocumentService.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <utility>

namespace renegade::bridge
{
    namespace
    {
        namespace fs = std::filesystem;

        std::string LowerExtension(const std::string& path)
        {
            std::string extension =
                fs::u8path(path).extension().generic_u8string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](const unsigned char value)
                {
                    return static_cast<char>(std::tolower(value));
                });
            return extension;
        }

        const AssetRecord* FindAssetById(
            const AssetRegistry& registry,
            const StableId& assetId)
        {
            const auto found = std::find_if(
                registry.records.begin(), registry.records.end(),
                [&assetId](const AssetRecord& record)
                {
                    return record.assetId == assetId;
                });
            return found == registry.records.end() ? nullptr : &*found;
        }

        const AssetRecord* FindAssetByPath(
            const AssetRegistry& registry,
            const std::string& projectRelativePath)
        {
            const fs::path wanted =
                fs::u8path(projectRelativePath).lexically_normal();
            const auto found = std::find_if(
                registry.records.begin(), registry.records.end(),
                [&wanted](const AssetRecord& record)
                {
                    return fs::u8path(record.projectRelativePath)
                        .lexically_normal() == wanted;
                });
            return found == registry.records.end() ? nullptr : &*found;
        }

        const ImportedProductRecord* FindImportedProduct(
            const AssetRegistry& registry,
            const StableId& productId)
        {
            const auto found = std::find_if(
                registry.importedProducts.begin(),
                registry.importedProducts.end(),
                [&productId](const ImportedProductRecord& record)
                {
                    return record.productAssetId == productId;
                });
            return found == registry.importedProducts.end() ? nullptr : &*found;
        }

        DependencyCandidate ProjectRelativeCandidate(
            const std::string& projectRoot,
            DependencyCandidate candidate)
        {
            const fs::path declared = fs::u8path(candidate.declaredPath);
            if (!declared.is_absolute())
                return candidate;

            std::error_code ec;
            const fs::path root = fs::weakly_canonical(
                fs::u8path(projectRoot), ec);
            if (ec)
                return candidate;

            const fs::path relative =
                declared.lexically_normal().lexically_relative(root);
            if (!relative.empty())
                candidate.declaredPath = relative.generic_u8string();
            return candidate;
        }

        bool ReadRegistryForProvider(
            const DependencyProviderContext& context,
            const StableId& projectId,
            AssetRegistry& registry,
            std::string& error)
        {
            if (!IsValidStableId(projectId))
            {
                error =
                    "Reusable asset dependency provider requires a valid project ID.";
                return false;
            }
            if (!ReadAssetRegistry(
                    context.projectRoot, projectId, registry, error))
            {
                error =
                    "Reusable asset dependency provider could not read LC01: " + error;
                return false;
            }
            return true;
        }
    }

    ReusableAssetDependencyProvider::ReusableAssetDependencyProvider(
        StableId projectId)
        : projectId_(std::move(projectId))
    {
    }

    const char* ReusableAssetDependencyProvider::Name() const noexcept
    {
        // Gate 3 established this provider identity on the durable product
        // record. Reaching that same product from a saved scene must not cause
        // a build-time LC01 refresh to relabel it and invalidate Gate 4's
        // source/product relationship guard.
        return "lp07.rasset";
    }

    std::uint32_t ReusableAssetDependencyProvider::Version() const noexcept
    {
        return 1;
    }

    bool ReusableAssetDependencyProvider::Supports(
        const DependencyClass dependencyClass) const noexcept
    {
        return dependencyClass == DependencyClass::Scene ||
            dependencyClass == DependencyClass::ImportedContent ||
            dependencyClass == DependencyClass::Data;
    }

    bool ReusableAssetDependencyProvider::Discover(
        const DependencyProviderContext& context,
        const DependencyCandidateSink& emit,
        const DependencyDiagnosticSink&,
        std::string& error) const
    {
        if (context.source == nullptr || context.projectRoot.empty())
        {
            error =
                "Reusable asset dependency provider requires a source node and project root.";
            return false;
        }

        if (context.source->dependencyClass == DependencyClass::Scene)
        {
            const auto resolved = ResolveDependencyPath(
                context.projectRoot, context.source->projectRelativePath);
            if (!resolved.accepted || !resolved.exists)
            {
                error = resolved.accepted
                    ? "Reusable asset dependency scene is unavailable."
                    : resolved.error;
                return false;
            }

            auto prepared = PrepareWickedSceneOpen(resolved.absolutePath);
            if (!prepared.IsReady() || prepared.ReadOnlyScene() == nullptr)
            {
                error = prepared.Error().empty()
                    ? "Reusable asset dependency scene could not be inspected."
                    : prepared.Error();
                return false;
            }

            const wi::scene::Scene& inspectedScene =
                *prepared.ReadOnlyScene();

            std::vector<ReusableAssetInstanceRecord> instances;
            if (!InspectReusableAssetInstances(
                    inspectedScene, instances, error))
            {
                error =
                    "Reusable asset dependency scene metadata is invalid: " + error;
                return false;
            }

            StableId firstPersonArmsAssetId;
            const PlayerStartResult playerStart =
                ResolvePlayerStart(inspectedScene);
            if (playerStart.resolution == PlayerStartResolution::Success)
            {
                firstPersonArmsAssetId =
                    playerStart.start.settings.firstPersonArmsAssetId;
            }

            const StableId prefabId = playerStart.resolution == PlayerStartResolution::Success
                ? CapturePlayerPrefabOrigin(inspectedScene, playerStart.start.entity) : StableId{};
            std::vector<std::string> terrainFiles;
            std::vector<StableId> terrainModels;
            if (!CollectTerrainPropDependencies(inspectedScene, fs::u8path(context.projectRoot), projectId_,
                    terrainFiles, terrainModels, error)) return false;
            for (const auto& path : terrainFiles)
            {
                DependencyCandidate candidate;
                candidate.declaredPath = path;
                candidate.dependencyClass = DependencyClass::Data;
                candidate.requirement = DependencyRequirement::Required;
                candidate.provenance = "terrain_props.revision";
                emit(candidate);
            }
            std::set<StableId> fittedItems, gibModels;
            for(size_t i=0;i<inspectedScene.metadatas.GetCount();++i){
                const auto& values=inspectedScene.metadatas[i].string_values;
                if(values.has(FittedWeaponEquipmentKey))fittedItems.insert(values.get(FittedWeaponEquipmentKey));
                if(values.has(WeaponPickupEquipmentKey))fittedItems.insert(values.get(WeaponPickupEquipmentKey));
                if(values.has(CharacterGibsKey)){
                    CharacterGibSettings settings;
                    if(!DecodeCharacterGibs(values.get(CharacterGibsKey),settings,error))return false;
                    gibModels.insert(settings.models.begin(),settings.models.end());
                }
            }
            if (!CollectInventoryLootEquipment(inspectedScene, context.projectRoot, projectId_, fittedItems, error)) return false;
            if (fittedItems.empty() && gibModels.empty() && instances.empty() && terrainModels.empty() && firstPersonArmsAssetId.empty() && prefabId.empty() &&
                playerStart.start.settings.primaryEquipmentAssetId.empty() &&
                playerStart.start.settings.offHandEquipmentAssetId.empty())
            {
                error.clear();
                return true;
            }

            AssetRegistry registry;
            if (!ReadRegistryForProvider(
                    context, projectId_, registry, error))
                return false;

            std::set<StableId> emittedAssetIds;
            const auto emitGovernedProduct =
                [&](const StableId& assetId,
                    const std::string& provenancePrefix,
                    const std::string& failureContext) -> bool
                {
                    if (!emittedAssetIds.insert(assetId).second)
                        return true;

                    const AssetRecord* product =
                        FindAssetById(registry, assetId);
                    const ImportedProductRecord* provenance =
                        FindImportedProduct(registry, assetId);
                    if (product == nullptr || provenance == nullptr ||
                        product->dependencyClass !=
                            DependencyClass::ImportedContent ||
                        !product->sourceAvailable ||
                        LowerExtension(product->projectRelativePath) !=
                            ReusableAssetExtension)
                    {
                        error = failureContext +
                            " does not resolve to an available governed .rasset product in LC01: " +
                            assetId;
                        return false;
                    }

                    DependencyCandidate candidate;
                    candidate.declaredPath = product->projectRelativePath;
                    candidate.dependencyClass =
                        DependencyClass::ImportedContent;
                    candidate.requirement =
                        DependencyRequirement::Required;
                    candidate.provenance =
                        provenancePrefix + assetId;
                    emit(candidate);
                    return true;
                };

            for(const auto& id:gibModels)
                if(!emitGovernedProduct(id,"character.gib_model:","Character gib model"))return false;
            for (const auto& id : terrainModels)
                if (!emitGovernedProduct(id, "terrain_props.model:", "Terrain prop profile")) return false;

            for (const auto& instance : instances)
            {
                if (!emitGovernedProduct(
                        instance.assetId,
                        "lp07.reusable_asset_instance:",
                        "Reusable asset scene instance"))
                {
                    return false;
                }
            }

            if (!firstPersonArmsAssetId.empty() &&
                !emitGovernedProduct(
                    firstPersonArmsAssetId,
                    "p1.player_first_person_arms:",
                    "Player first-person arms assignment"))
            {
                return false;
            }

            const auto& loadout=playerStart.start.settings;
            if(!ValidateStartingEquipment(context.projectRoot,projectId_,
                loadout.primaryEquipmentAssetId,loadout.offHandEquipmentAssetId,error))return false;
            fittedItems.insert(loadout.primaryEquipmentAssetId);
            fittedItems.insert(loadout.offHandEquipmentAssetId);
            for(const auto& id:fittedItems)
            {
                if(id.empty()||!emittedAssetIds.insert(id).second)continue;
                const auto* record=FindAssetById(registry,id);
                if(!record){error="Missing character equipment asset: "+id;return false;}
                DependencyCandidate candidate;
                candidate.declaredPath=record->projectRelativePath;
                candidate.dependencyClass=DependencyClass::Data;
                candidate.requirement=DependencyRequirement::Required;
                candidate.provenance="p2.player.equipment:"+id;emit(candidate);
            }
            if (!prefabId.empty())
            {
                PlayerPrefabDocument prefab;
                if (!LoadPlayerPrefab(context.projectRoot, projectId_, prefabId, prefab, error))
                    return false;
                const auto* record = FindAssetById(registry, prefabId);
                DependencyCandidate candidate;
                candidate.declaredPath = record->projectRelativePath;
                candidate.dependencyClass = DependencyClass::Data;
                candidate.requirement = DependencyRequirement::Required;
                candidate.provenance = "player.prefab:" + prefabId;
                emit(candidate);
            }
            error.clear();
            return true;
        }
        if (context.source->dependencyClass == DependencyClass::Data)
        {
            const auto setupPath=fs::u8path(context.source->projectRelativePath);
            if (setupPath.extension()==".weapon" && setupPath.generic_u8string().rfind("Content/Player/Weapons/",0)==0) {
                const auto admitted=ResolveDependencyPath(context.projectRoot,context.source->projectRelativePath);
                if (!admitted.accepted || !admitted.exists) {error="Published weapon setup is unavailable.";return false;}
                std::ifstream input(fs::u8path(admitted.absolutePath));
                const auto setup=nlohmann::json::parse(input,nullptr,false);
                if (!setup.is_object()) {error="Invalid published weapon setup.";return false;}
                if (HasPublishedWorldModel(setup)) {
                    DependencyCandidate model;
                    model.declaredPath=(setupPath.parent_path()/"weapon.wiscene").generic_u8string();
                    model.dependencyClass=DependencyClass::Data;
                    model.requirement=DependencyRequirement::Required;
                    model.provenance="equipment.weapon_world_model";
                    emit(model);
                }
                return true;
            }
            if (LowerExtension(context.source->projectRelativePath) == ProjectileAssetExtension)
            {
                const auto path=ResolveDependencyPath(context.projectRoot,context.source->projectRelativePath);
                ProjectileAssetDocument d,registered;
                if (!path.accepted || !path.exists || !ReadProjectileAssetFile(path.absolutePath,d,error) ||
                    !LoadProjectileAsset(context.projectRoot,projectId_,d.assetId,registered,error)) return false;
                AssetRegistry registry;
                if (!ReadRegistryForProvider(context,projectId_,registry,error)) return false;
                const auto* record=FindAssetById(registry,d.assetId);
                if (record->projectRelativePath!=context.source->projectRelativePath) {
                    error="Projectile dependency path does not match its registry."; return false;
                }
                if (!d.meshAssetId.empty()) {
                    const auto* model=FindAssetById(registry,d.meshAssetId);
                    DependencyCandidate candidate;
                    candidate.declaredPath=model->projectRelativePath;
                    candidate.dependencyClass=DependencyClass::ImportedContent;
                    candidate.requirement=DependencyRequirement::Required;
                    candidate.provenance="p3.projectile.mesh:"+model->assetId; emit(candidate);
                }
                error.clear(); return true;
            }
            if(LowerExtension(context.source->projectRelativePath)==EquipmentAssetExtension)
            {
                const auto path=ResolveDependencyPath(context.projectRoot,context.source->projectRelativePath);
                EquipmentAssetDocument d,registered;
                if(!path.accepted||!path.exists||!ReadEquipmentAssetFile(path.absolutePath,d,error)||
                    !LoadEquipmentAsset(context.projectRoot,projectId_,d.equipment.assetId,registered,error))return false;
                AssetRegistry registry;
                if(!ReadRegistryForProvider(context,projectId_,registry,error))return false;
                const auto* record=FindAssetById(registry,d.equipment.assetId);
                if(record->projectRelativePath!=context.source->projectRelativePath) {
                    error="Equipment dependency path does not match its registry.";return false;
                }
                if(!d.equipment.presentationAssetId.empty()) {
                    const auto* presentation=FindAssetById(registry,d.equipment.presentationAssetId);
                    DependencyCandidate candidate;
                    candidate.declaredPath=presentation->projectRelativePath;
                    candidate.dependencyClass=DependencyClass::ImportedContent;
                    candidate.requirement=DependencyRequirement::Required;
                    candidate.provenance="p2.equipment.presentation:"+presentation->assetId;emit(candidate);
                }
                const auto root=fs::u8path(context.projectRoot);
                std::set<fs::path> files;
                if (!CollectPublishedWeaponFiles(root,d.equipment.assetId,files,error)) return false;
                for(const auto& file:files){
                    auto path=file.lexically_normal().generic_u8string();
                    if(file.has_root_path() || path.rfind("Content/",0)!=0){error="Weapon dependency escapes Content.";return false;}
                    DependencyCandidate candidate;candidate.declaredPath=path;
                    candidate.dependencyClass=DependencyClass::Data;candidate.requirement=DependencyRequirement::Required;
                    candidate.provenance="equipment.weapon_setup:"+d.equipment.assetId;emit(candidate);
                }
                for(const auto& binding:d.equipment.projectiles) {
                    if(binding.projectileAssetId.empty())continue;
                    const auto* projectile=FindAssetById(registry,binding.projectileAssetId);
                    DependencyCandidate candidate;
                    candidate.declaredPath=projectile->projectRelativePath;
                    candidate.dependencyClass=DependencyClass::Data;
                    candidate.requirement=DependencyRequirement::Required;
                    candidate.provenance="p3.equipment.projectile:"+projectile->assetId;emit(candidate);
                }
                error.clear();return true;
            }
            if (LowerExtension(context.source->projectRelativePath) != PlayerPrefabExtension)
                return true;
            const auto path = ResolveDependencyPath(context.projectRoot, context.source->projectRelativePath);
            PlayerPrefabDocument prefab;
            if (!path.accepted || !path.exists ||
                !ReadPlayerPrefabFile(path.absolutePath, prefab, error) || prefab.projectId != projectId_)
            {
                if (error.empty()) error = "Invalid player prefab dependency.";
                return false;
            }
            PlayerPrefabDocument registered;
            if (!LoadPlayerPrefab(context.projectRoot, projectId_, prefab.assetId, registered, error))
                return false;
            for(const auto& id:{prefab.settings.primaryEquipmentAssetId,prefab.settings.offHandEquipmentAssetId}) {
                if(id.empty())continue;
                AssetRegistry registry;
                if(!ReadRegistryForProvider(context,projectId_,registry,error))return false;
                const auto* item=FindAssetById(registry,id);
                DependencyCandidate candidate;
                candidate.declaredPath=item->projectRelativePath;
                candidate.dependencyClass=DependencyClass::Data;
                candidate.requirement=DependencyRequirement::Required;
                candidate.provenance="p2.player.prefab.equipment:"+id;emit(candidate);
            }
            if (!prefab.settings.firstPersonArmsAssetId.empty())
            {
                AssetRegistry registry;
                if (!ReadRegistryForProvider(context, projectId_, registry, error)) return false;
                const auto* arms = FindAssetById(registry, prefab.settings.firstPersonArmsAssetId);
                DependencyCandidate candidate;
                candidate.declaredPath = arms->projectRelativePath;
                candidate.dependencyClass = DependencyClass::ImportedContent;
                candidate.requirement = DependencyRequirement::Required;
                candidate.provenance = "player.prefab.arms:" + arms->assetId;
                emit(candidate);
            }
            error.clear();
            return true;
        }

        // ImportedContent is broader than reusable assets. Be completely inert
        // for FBX, GLTF, GLB and every other imported source handled elsewhere.
        if (LowerExtension(context.source->projectRelativePath) !=
            ReusableAssetExtension)
        {
            error.clear();
            return true;
        }

        AssetRegistry registry;
        if (!ReadRegistryForProvider(context, projectId_, registry, error))
            return false;
        const AssetRecord* product = FindAssetByPath(
            registry, context.source->projectRelativePath);
        if (product == nullptr ||
            product->dependencyClass != DependencyClass::ImportedContent ||
            FindImportedProduct(registry, product->assetId) == nullptr)
        {
            error =
                "Reachable .rasset is not an authoritative LC01 imported product.";
            return false;
        }

        ReusableAssetService reusableAssets;
        ReusableModelPlacementRequest request;
        request.projectRoot = context.projectRoot;
        request.projectId = projectId_;
        request.assetId = product->assetId;
        std::unordered_set<std::string> embeddedResources;
        auto prepared = reusableAssets.PrepareModelAssetPlacementLegacy(request, &embeddedResources);
        if (!prepared.IsReady() || prepared.PeekScene() == nullptr)
        {
            error = prepared.Result().error.empty()
                ? "Reachable .rasset payload could not be inspected."
                : prepared.Result().error;
            return false;
        }

        WisceneDependencyDocument payloadDependencies;
        InspectWisceneDependencies(
            *prepared.PeekScene(), payloadDependencies);
        for (auto reference : payloadDependencies.references)
        {
            // Compare names in the same archive directory before converting
            // them to project paths. Loose textures still enter the graph.
            if (reference.dependencyClass == DependencyClass::Texture &&
                embeddedResources.count(reference.declaredPath) != 0)
                continue;
            reference = ProjectRelativeCandidate(
                context.projectRoot, std::move(reference));
            reference.provenance =
                "lp07.rasset_payload." + reference.provenance;
            emit(reference);
        }

        error.clear();
        return true;
    }
}
