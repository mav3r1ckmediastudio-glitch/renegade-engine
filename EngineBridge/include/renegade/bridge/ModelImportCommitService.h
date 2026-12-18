#pragma once
#include <optional>

#include "renegade/bridge/ModelImportCandidateService.h"
#include "renegade/bridge/ProjectDocumentTransaction.h"
#include "renegade/bridge/ReusableAssetService.h"

#include <string>

namespace renegade::bridge
{
    struct CreatorModelTransformRecipe;
    struct CreatorAnimationImportRecipe;

    struct ModelImportCommitRequest
    {
        std::string projectRoot;
        StableId projectId;
        std::string assetName;
        bool characterAsset = false;
        std::string destinationFolder = "Content/Models";
        std::vector<std::string> creatorTags;
        // Explicit classification, independent of folder. Empty, arms or weapon.
        std::string playerRole;
        // Native clip order; empty defaults new clips to Unassigned.
        std::vector<std::string> animationActions;
        // Optional for headless callers; Studio supplies its rendered PNG.
        std::vector<std::uint8_t> thumbnailPng;
        std::optional<bool> staticObject; // Missing in legacy assets.
    };

    struct ModelImportCommitResult
    {
        bool succeeded = false;
        bool committed = false;
        StableId assetId;
        StableId sourceAssetId;
        std::string assetProjectRelativePath;
        std::string sourceProjectRelativePath;
        ProjectDocumentTransactionResult transaction;
        std::string error;
    };

    class ModelImportCommitService
    {
    public:
        // Run on Wicked's thread-safe point. All project-visible writes cross
        // one journaled transaction; success requires catalogue and placement
        // reopen by the committed stable ID.
        [[nodiscard]] ModelImportCommitResult CommitModel(
            const ModelImportCommitRequest& request, ModelImportCandidate& candidate) const;
        [[nodiscard]] ModelImportCommitResult CommitModel(
            const ModelImportCommitRequest& request, ModelImportCandidate& candidate,
            const CreatorModelTransformRecipe& transform, bool animatedModel) const;
        [[nodiscard]] ModelImportCommitResult CommitModel(
            const ModelImportCommitRequest& request, ModelImportCandidate& candidate,
            const CreatorModelTransformRecipe& transform, bool animatedModel,
            const std::vector<CreatorAnimationImportRecipe>* entries) const;
        [[nodiscard]] ModelImportCommitResult CommitStaticModel(
            const ModelImportCommitRequest& request,
            ModelImportCandidate& candidate) const;
        [[nodiscard]] ModelImportCommitResult CommitGlb(
            const ModelImportCommitRequest& request,
            ModelImportCandidate& candidate) const;
    };
}
