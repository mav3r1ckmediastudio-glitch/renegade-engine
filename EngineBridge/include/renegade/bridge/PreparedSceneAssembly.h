#pragma once
#include "renegade/bridge/SceneAssemblyService.h"

namespace renegade::bridge {
bool PrepareSceneAssembly(wi::scene::Scene& source, const std::vector<wi::ecs::Entity>& selected,
    wi::scene::Scene& result, std::string& error, const std::string& projectRoot,
    const StableId& project, const ScriptDocument* scripts, bool groundVehiclePivot = false);
bool CommitSceneAssemblyPrefab(const std::string& projectRoot, const StableId& project,
    wi::scene::Scene& scene, const std::string& name, StableId& asset, std::string& error,
    const std::vector<std::uint8_t>* preparedPayload = nullptr);
}
