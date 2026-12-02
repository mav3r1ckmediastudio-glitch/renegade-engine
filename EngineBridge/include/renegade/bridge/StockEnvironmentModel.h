#pragma once
#include "renegade/bridge/ModelImportCommitService.h"
#include <filesystem>

namespace renegade::bridge
{
    void EnsureStockEnvironmentCollision(wi::scene::Scene& scene);
    struct StockEnvironmentPreparation
    {
        ModelImportCandidate candidate;
        ModelImportCommitRequest request;
        ModelImportCommitResult result;
        std::filesystem::path temporaryDirectory;
        StableId retainedSourceId;
        ~StockEnvironmentPreparation();
    };
    // The worker owns the candidate and its temporary source until the main
    // thread commits it. Preparing never edits the project or the live scene.
    void PrepareStockEnvironmentModel(const std::filesystem::path& library,
        const std::filesystem::path& selection, const std::string& projectRoot,
        const StableId& projectId, StockEnvironmentPreparation& preparation);
    ModelImportCommitResult CommitStockEnvironmentModel(StockEnvironmentPreparation& preparation);
    // Materialize only the chosen stock GLB, then use the normal project importer.
    ModelImportCommitResult AdoptStockEnvironmentModel(
        const std::filesystem::path& library, const std::filesystem::path& selection,
        const std::string& projectRoot, const StableId& projectId);
}
