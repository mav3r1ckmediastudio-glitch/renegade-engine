#pragma once
#include <optional>

#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/PlayerViewGripService.h"

#include <cstdint>
#include <string>
#include <vector>

namespace renegade::bridge
{
    // Classification is authored with the import recipe rather than inferred
    // from a later scene conversion. The default preserves existing recipes.
    enum class CreatorAssetImportKind : std::uint8_t
    {
        Model,
        Character,
    };

    struct CreatorTextureRelinkRecipe
    {
        std::uint32_t materialIndex = 0;
        std::uint32_t textureSlot = 0;
        std::string sourceProjectRelativePath;
    };

    struct CreatorMaterialImportRecipe
    {
        std::uint32_t materialIndex = 0;
        StableId baseColorAssetId;
        StableId normalAssetId;
        StableId surfaceAssetId;
        StableId emissiveAssetId;
        StableId occlusionAssetId;
        bool hasScalarSettings = false;
        float roughness = 0.75f;
        float metalness = 0.0f;
        float reflectance = 0.04f;
        float normalStrength = 1.0f;
        float aoStrength = 1.0f;
        float emissiveStrength = 0.0f;
    };

    enum class ModelClipStart : std::uint8_t { Legacy, Wait, Loop, Once };
    inline constexpr const char* ModelClipStartKey = "renegade.model.clip_start";

    struct CreatorAnimationImportRecipe
    {
        std::uint32_t sourceAnimationIndex = 0;
        std::string name;
        float start = 0.0f;
        float end = 0.0f;
        float speed = 1.0f; // Native playback multiplier, 0.1x..4x.
        // Empty means a legacy recipe. New Characters assign an action explicitly.
        std::string action;
        bool enabled = true;
        ModelClipStart modelStart = ModelClipStart::Legacy;
    };

    // External clips are project-governed import provenance. They deliberately
    // identify an action/take by retained source + source animation index,
    // never a transient scene entity or raw ECS ID. Source action labels stay
    // in the importer queue for presentation; the numeric index is the durable
    // converter identity already used by embedded animation recipes.
    struct CreatorExternalAnimationImportRecipe
    {
        std::string sourceProjectRelativePath;
        std::uint32_t sourceAnimationIndex = 0;
        std::string name;
        float start = 0.0f;
        float end = 0.0f;
        bool enabled = true;
        bool autoMapSource = false;
        bool matchingRig = false;
        ModelClipStart modelStart = ModelClipStart::Legacy;
        std::string action;
        float speed = 1.0f;
    };

    struct CreatorModelTransformRecipe
    {
        bool authored = false;
        float positionX = 0.0f;
        float positionY = 0.0f;
        float positionZ = 0.0f;
        float rotationXDegrees = 0.0f;
        float rotationYDegrees = 0.0f;
        float rotationZDegrees = 0.0f;
        float scaleX = 1.0f;
        float scaleY = 1.0f;
        float scaleZ = 1.0f;
    };

    struct CreatorModelImportRecipe
    {
        CreatorAssetImportKind assetKind = CreatorAssetImportKind::Model;
        CreatorModelTransformRecipe transform;
        bool hasHandGrips = false;
        PlayerViewGripSettings handGrips = {};
        std::vector<CreatorMaterialImportRecipe> materials;
        std::vector<CreatorTextureRelinkRecipe> textureRelinks;
        std::vector<CreatorAnimationImportRecipe> animations;
        std::vector<CreatorExternalAnimationImportRecipe> externalAnimations;
        std::optional<bool> staticObject; // Missing in legacy assets.
    };

    // Stored on each native animation entity inside the governed Character WISCENE.
    // Unassigned deliberately excludes a reference-pose clip.
    inline constexpr const char* CreatorCharacterAnimationActionMetadataKey =
        "renegade.character.animation.action";

    inline constexpr const char* CreatorAuthoredTransformRootName =
        "__renegade_creator_authored_transform";

    [[nodiscard]] bool HasCreatorAuthoredTransform(
        const wi::scene::Scene& scene) noexcept;

    // The public settings string is the canonical JSON object stored under the
    // reusable-model recipe's `options` member. Empty arrays may be omitted.
    [[nodiscard]] bool ParseCreatorModelImportOptions(
        const std::string& optionsJson,
        CreatorModelImportRecipe& recipe,
        std::string& error);

    [[nodiscard]] bool SerializeCreatorModelImportOptions(
        const CreatorModelImportRecipe& recipe,
        std::string& optionsJson,
        std::string& error);

    // Applies creator choices to Wicked's isolated converted scene before the
    // WISCENE payload is serialized. Governed texture IDs are resolved through
    // LP08 and written as durable material metadata; animation entries are an
    // authoritative clip list when present.
    [[nodiscard]] bool ApplyCreatorModelImportRecipe(
        wi::scene::Scene& scene,
        const std::string& projectRoot,
        const StableId& projectId,
        const CreatorModelImportRecipe& recipe,
        std::string& error);
}
