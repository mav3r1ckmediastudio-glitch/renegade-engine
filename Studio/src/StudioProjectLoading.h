#pragma once

#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/SceneDocumentService.h"

namespace renegade::studio
{
    struct StudioProjectStartup
    {
        bridge::PreparedSceneOpen preparedScene;
        bridge::MaterialTextureRestoreResult textureRestore;
        bool storyFlowNative = false;
        std::string error;
    };

    // Prepare detached startup data on Studio's worker. Only the caller owns
    // UI updates, pending-project adoption, and failure cleanup.
    [[nodiscard]] StudioProjectStartup PrepareStudioProjectStartup(
        const bridge::SceneDocumentService& documents,
        const bridge::ProjectMetadata& project,
        const std::string& startupScenePath,
        bridge::MaterialTextureRestoreProgress onTextureProgress);
}
