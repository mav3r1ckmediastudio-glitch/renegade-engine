#include "StudioProjectLoading.h"

#include "renegade/bridge/FlowService.h"

#include <utility>

namespace renegade::studio
{
    StudioProjectStartup PrepareStudioProjectStartup(
        const bridge::SceneDocumentService& documents,
        const bridge::ProjectMetadata& project,
        const std::string& startupScenePath,
        bridge::MaterialTextureRestoreProgress onTextureProgress)
    {
        StudioProjectStartup startup;
        startup.storyFlowNative = startupScenePath.empty();
        if (startup.storyFlowNative)
        {
            std::string resolvedFlow;
            bridge::FlowDocument flow;
            if (!bridge::ResolveStoryFlowDocumentPath(
                    project.rootPath, project.projectId, project.startupFlowId,
                    project.startupFlow, resolvedFlow, startup.error) ||
                !bridge::ReadFlowDocument(resolvedFlow, project.projectId,
                    flow, startup.error))
            {
                startup.error = "The Story Flow project home could not be prepared: " +
                    startup.error;
            }
            return startup;
        }

        startup.preparedScene = documents.PrepareOpen(startupScenePath);
        if (!startup.preparedScene.IsReady())
        {
            startup.error = startup.preparedScene.Error().empty()
                ? "The startup scene could not be prepared."
                : startup.preparedScene.Error();
            return startup;
        }

        if (auto* candidate = startup.preparedScene.MutablePreparedScene())
        {
            if (onTextureProgress)
                onTextureProgress(0, 0);
            startup.textureRestore = bridge::RestoreMaterialTextureBindings(
                *candidate, project.rootPath, project.projectId, {},
                std::move(onTextureProgress));
        }
        return startup;
    }
}
