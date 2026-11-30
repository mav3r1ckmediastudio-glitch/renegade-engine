#pragma once

#include "renegade/bridge/CharacterProfileService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/ReusableAssetService.h"
#include "renegade/bridge/ScriptDocumentService.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace renegade::bridge
{
    inline constexpr const char* CharacterPrefabFormat =
        "renegade-character-prefab";
    inline constexpr const char* CharacterPrefabExtension = ".rcharprefab";
    inline constexpr std::uint32_t CharacterPrefabSchemaVersion = 1;

    inline constexpr const char* CharacterPrefabOriginAssetMetadataKey =
        "renegade.character_prefab.origin_asset_id";
    inline constexpr const char* CharacterPrefabBaseAssetMetadataKey =
        "renegade.character_prefab.base_character_asset_id";
    inline constexpr const char* CharacterPrefabVersionMetadataKey =
        "renegade.character_prefab.version";
    inline constexpr const char* CharacterPrefabPlacementTemplateMetadataKey =
        "renegade.character_prefab.placement_template_json";

    struct CharacterPrefabScriptProperty
    {
        ScriptPropertyValue value;
        bool selfEntityReference = false;
    };

    struct CharacterPrefabScriptTemplate
    {
        ScriptSourceBinding source;
        bool enabled = true;
        std::uint32_t order = 0;
        std::vector<CharacterPrefabScriptProperty> properties;
    };

    inline constexpr const char* FittedWeaponEquipmentKey = "renegade.character.weapon.equipment";
    inline constexpr const char* FittedWeaponSceneKey = "renegade.character.weapon.scene";

    struct CharacterPrefabDocument
    {
        std::string formatIdentifier = CharacterPrefabFormat;
        std::uint32_t schemaVersion = CharacterPrefabSchemaVersion;
        StableId projectId;
        StableId assetId;
        StableId baseCharacterAssetId;
        std::string gibSettings;
        StableId fittedSceneAssetId;
        StableId playerEquipmentId;
        CharacterAuthoringSettings settings;
        std::string advancedOverrides;
        std::vector<CharacterPrefabScriptTemplate> scripts;
    };

    struct CharacterPrefabSaveRequest
    {
        std::string projectRoot;
        StableId projectId;
        wi::scene::Scene* scene = nullptr;
        wi::ecs::Entity character = wi::ecs::INVALID_ENTITY;
        std::string prefabName;
        const ScriptDocument* scriptDocument = nullptr;
        ProjectDocumentTransactionHook transactionHook;
        // Optional native preview snapshot. Stored atomically with the portable prefab.
        std::string fittedSceneFile;
        StableId playerEquipmentId;
        CombatStyle fittedStyle = CombatStyle::None;
    };

    struct CharacterPrefabSaveResult
    {
        bool succeeded = false;
        StableId assetId;
        StableId baseCharacterAssetId;
        std::string projectRelativePath;
        std::vector<std::string> warnings;
        ProjectDocumentTransactionResult transaction;
        std::string error;
    };

    struct PreparedCharacterPrefabPlacement
    {
        bool succeeded = false;
        CharacterPrefabDocument document;
        wi::allocator::shared_ptr<wi::scene::Scene> scene;
        ModelBounds bounds;
        float scale = 1.0f;
        std::string error;

        [[nodiscard]] bool IsReady() const noexcept
        {
            return succeeded && error.empty() && scene.IsValid();
        }

        [[nodiscard]] wi::scene::Scene* PeekMutableScene() noexcept
        {
            return scene.IsValid() ? scene.get() : nullptr;
        }

        [[nodiscard]] const wi::scene::Scene* PeekScene() const noexcept
        {
            return scene.IsValid() ? scene.get() : nullptr;
        }

        [[nodiscard]] wi::allocator::shared_ptr<wi::scene::Scene>
        ReleaseScene() noexcept
        {
            return std::move(scene);
        }
    };

    [[nodiscard]] bool ResolvePrefabWeaponSettings(
        wi::scene::Scene& scene, wi::ecs::Entity character, const CharacterPrefabDocument& prefab,
        CharacterAuthoringSettings& settings, std::string& error);

    [[nodiscard]] bool SerializeCharacterPrefab(
        const CharacterPrefabDocument& document,
        std::string& json,
        std::string& error);

    [[nodiscard]] bool DeserializeCharacterPrefab(
        const std::string& json,
        CharacterPrefabDocument& document,
        std::string& error);

    [[nodiscard]] bool IsCharacterPrefabProjectPath(
        const std::string& projectRelativePath) noexcept;

    [[nodiscard]] bool ResolveCharacterModelAssetPath(
        const wi::scene::Scene& scene, wi::ecs::Entity character,
        const std::string& projectRoot, const StableId& projectId,
        std::string& relativePath, std::string& error);

    [[nodiscard]] CharacterPrefabSaveResult SaveCharacterPrefab(
        const CharacterPrefabSaveRequest& request);

    [[nodiscard]] PreparedCharacterPrefabPlacement PrepareCharacterPrefabPlacement(
        const std::string& projectRoot,
        const StableId& projectId,
        const StableId& prefabAssetId);

    // Prepared prefab placement reuses the base Character's physical template.
    // The portable authoring layer is transiently stamped onto that in-memory
    // template so the existing browser preview/placement pipeline can carry it
    // without rewriting or duplicating the accepted base .rasset bytes.
    [[nodiscard]] bool MarkCharacterPrefabPlacementTemplate(
        wi::scene::Scene& scene,
        const CharacterPrefabDocument& document,
        std::string& error);

    [[nodiscard]] bool ReadCharacterPrefabPlacementTemplate(
        const wi::scene::Scene& scene,
        wi::ecs::Entity hierarchyRoot,
        CharacterPrefabDocument& document,
        std::string& error);

    class DuplicateCharacterInstanceCommand final : public ICommand
    {
    public:
        DuplicateCharacterInstanceCommand(
            wi::scene::Scene& scene,
            wi::ecs::Entity source,
            ScriptDocument* scriptDocument = nullptr);

        bool Execute() override;
        void Undo() override;

        [[nodiscard]] wi::ecs::Entity DuplicatedEntity() const noexcept;

    private:
        [[nodiscard]] bool ApplyCharacterAuthoring();
        [[nodiscard]] bool ApplyScriptDuplication();

        wi::scene::Scene* scene_ = nullptr;
        wi::ecs::Entity source_ = wi::ecs::INVALID_ENTITY;
        std::unique_ptr<DuplicateEntityCommand> duplicateCommand_;
        wi::ecs::Entity duplicate_ = wi::ecs::INVALID_ENTITY;
        CharacterAuthoringSettings settings_;
        CharacterAdvancedOverrides advancedOverrides_;
        ScriptDocument* scriptDocument_ = nullptr;
        ScriptDocument scriptBefore_;
        ScriptDocument scriptAfter_;
        bool scriptChanged_ = false;
        bool captured_ = false;
    };

    class PlaceCharacterPrefabCommand final : public ICommand
    {
    public:
        PlaceCharacterPrefabCommand(
            wi::scene::Scene& scene,
            wi::allocator::shared_ptr<wi::scene::Scene> preparedBaseCharacter,
            CharacterPrefabDocument document,
            const XMFLOAT3& placementPosition,
            float scaleFactor,
            std::string displayName = {},
            ScriptDocument* scriptDocument = nullptr);

        PlaceCharacterPrefabCommand(
            wi::scene::Scene& scene,
            CharacterPrefabDocument document,
            wi::ecs::Entity existingInstanceRoot,
            wi::ecs::Entity existingPayloadRoot,
            std::size_t firstMaterialIndex,
            std::string displayName = {},
            ScriptDocument* scriptDocument = nullptr);

        bool Execute() override;
        void Undo() override;

        [[nodiscard]] wi::ecs::Entity PlacedEntity() const noexcept;

    private:
        [[nodiscard]] bool ApplyPrefabLayer();
        [[nodiscard]] bool InstantiateScripts();

        wi::scene::Scene* scene_ = nullptr;
        CharacterPrefabDocument document_;
        std::unique_ptr<PlaceReusableModelCommand> placementCommand_;
        wi::ecs::Entity placed_ = wi::ecs::INVALID_ENTITY;
        ScriptDocument* scriptDocument_ = nullptr;
        ScriptDocument scriptBefore_;
        ScriptDocument scriptAfter_;
        bool scriptChanged_ = false;
        bool captured_ = false;
    };
}
