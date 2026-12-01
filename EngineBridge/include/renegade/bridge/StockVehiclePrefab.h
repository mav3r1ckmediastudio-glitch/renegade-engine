#pragma once
#include "renegade/bridge/ModelImportCommitService.h"
#include <filesystem>

namespace renegade::bridge {
ModelImportCommitResult AdoptStockVehiclePrefab(const std::filesystem::path& library,
    const std::filesystem::path& selection, const std::string& projectRoot, const StableId& project);
}
