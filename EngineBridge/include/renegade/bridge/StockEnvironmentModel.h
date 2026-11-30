#pragma once
#include "renegade/bridge/ModelImportCommitService.h"
#include <filesystem>

namespace renegade::bridge
{
    // Materialize only the chosen stock GLB, then use the normal project importer.
    ModelImportCommitResult AdoptStockEnvironmentModel(
        const std::filesystem::path& library, const std::filesystem::path& selection,
        const std::string& projectRoot, const StableId& projectId);
}
