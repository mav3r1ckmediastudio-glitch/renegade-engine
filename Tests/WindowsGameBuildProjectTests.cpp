#include "renegade/bridge/BuildService.h"
#include "renegade/bridge/FlowService.h"
#include "renegade/bridge/ScriptDocumentService.h"
#include "renegade/bridge/InventoryService.h"
#include "renegade/bridge/InventoryItemCatalogueService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/WindowsGameBuildProjectService.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
    using namespace renegade::bridge;

    int Fail(const fs::path& root, const std::string& message)
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
        std::cerr << "FAIL: " << message << '\n';
        return 1;
    }

    bool CopyTree(
        const fs::path& source,
        const fs::path& destination,
        std::string& error)
    {
        std::error_code ec;
        fs::create_directories(destination, ec);
        if (ec)
        {
            error = "could not create disposable project root: " + ec.message();
            return false;
        }

        fs::recursive_directory_iterator iterator(
            source,
            fs::directory_options::skip_permission_denied,
            ec);
        const fs::recursive_directory_iterator end;
        while (!ec && iterator != end)
        {
            const fs::path relative = fs::relative(iterator->path(), source, ec);
            if (ec)
                break;
            const fs::path target = destination / relative;
            if (iterator->is_directory(ec))
            {
                if (ec)
                    break;
                fs::create_directories(target, ec);
            }
            else if (iterator->is_regular_file(ec))
            {
                if (ec)
                    break;
                fs::create_directories(target.parent_path(), ec);
                if (ec)
                    break;
                fs::copy_file(
                    iterator->path(),
                    target,
                    fs::copy_options::overwrite_existing,
                    ec);
            }
            else if (!ec)
            {
                error = "fixture contains an unsupported filesystem entry";
                return false;
            }
            if (ec)
                break;
            iterator.increment(ec);
        }

        if (ec)
        {
            error = "could not copy disposable project fixture: " + ec.message();
            return false;
        }
        error.clear();
        return true;
    }

    const DependencyNode* FindNode(
        const DependencyGraph& graph,
        const std::string& path)
    {
        const auto found = std::find_if(
            graph.nodes.begin(),
            graph.nodes.end(),
            [&path](const DependencyNode& node)
            {
                return node.projectRelativePath == path;
            });
        return found == graph.nodes.end() ? nullptr : &*found;
    }

    const AssetRecord* FindRecord(
        const AssetRegistry& registry,
        const std::string& path)
    {
        const auto found = std::find_if(
            registry.records.begin(), registry.records.end(),
            [&path](const AssetRecord& record)
            {
                return record.projectRelativePath == path;
            });
        return found == registry.records.end() ? nullptr : &*found;
    }

    const WindowsGameBuildFile* FindPlanFile(
        const WindowsGameBuildPlan& plan,
        const std::string& destination)
    {
        const auto found = std::find_if(
            plan.files.begin(),
            plan.files.end(),
            [&destination](const WindowsGameBuildFile& file)
            {
                return file.destinationPath == destination;
            });
        return found == plan.files.end() ? nullptr : &*found;
    }

    bool HasEdge(
        const DependencyGraph& graph,
        const std::string& sourceId,
        const std::string& targetId,
        const std::string& provenance)
    {
        return std::any_of(
            graph.edges.begin(), graph.edges.end(),
            [&](const DependencyEdge& edge)
            {
                return edge.sourceId == sourceId &&
                    edge.targetId == targetId &&
                    edge.provenance == provenance;
            });
    }

    bool ReplaceDescriptorText(
        const fs::path& descriptor,
        const std::string& from,
        const std::string& to,
        std::string& error)
    {
        std::ifstream input(descriptor, std::ios::binary);
        if (!input)
        {
            error = "could not open project descriptor for Gate 10 migration proof";
            return false;
        }
        std::string text{
            std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()};
        const std::size_t found = text.find(from);
        if (found == std::string::npos)
        {
            error = "Gate 10 fixture descriptor did not contain expected legacy field";
            return false;
        }
        text.replace(found, from.size(), to);

        std::ofstream output(descriptor, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            error = "could not rewrite project descriptor for Gate 10 migration proof";
            return false;
        }
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!output)
        {
            error = "could not finish Gate 10 project descriptor rewrite";
            return false;
        }
        error.clear();
        return true;
    }

    FlowRoute Route(
        const StableId& source,
        std::string outcome,
        const StableId& destination,
        std::string destinationEntry = {})
    {
        FlowRoute route;
        route.id = GenerateStableId();
        route.sourceNodeId = source;
        route.outcome = std::move(outcome);
        route.destinationNodeId = destination;
        route.destinationEntry = std::move(destinationEntry);
        return route;
    }
}

int main(int argc, char** argv)
{
    using namespace renegade::bridge;

    if (argc != 3)
    {
        std::cerr <<
            "usage: RenegadeWindowsGameBuildProjectTests <LP03 fixture root> <cube.wiscene>\n";
        return 2;
    }

    const fs::path fixtureRoot = fs::absolute(fs::u8path(argv[1]));
    const fs::path cubeScene = fs::absolute(fs::u8path(argv[2]));
    const fs::path root = fs::temp_directory_path() /
        fs::u8path(
            "renegade-gate5-project-state-" +
            std::to_string(GetCurrentProcessId()));
    const fs::path projectRoot = root / "LP06-Gate5-Owner-Test";

    std::error_code ignored;
    fs::remove_all(root, ignored);

    if (!fs::is_directory(fixtureRoot) || !fs::is_regular_file(cubeScene))
        return Fail(root, "required owner-build regression fixtures are missing");

    std::string error;
    if (!CopyTree(fixtureRoot, projectRoot, error))
        return Fail(root, error);

    std::error_code ec;
    const fs::path levelOne =
        projectRoot / "Content" / "Scenes" / "LevelOne.wiscene";
    const fs::path levelTwo =
        projectRoot / "Content" / "Scenes" / "LevelTwo.wiscene";
    fs::copy_file(cubeScene, levelOne, fs::copy_options::overwrite_existing, ec);
    if (ec)
        return Fail(root, "could not materialize Level One WISCENE fixture: " + ec.message());
    ec.clear();
    fs::copy_file(cubeScene, levelTwo, fs::copy_options::overwrite_existing, ec);
    if (ec)
        return Fail(root, "could not materialize Level Two WISCENE fixture: " + ec.message());

    ProjectService projects;
    ProjectMetadata project;
    const fs::path descriptor = projectRoot / "ScreenProject.renegade";
    if (!projects.InspectProject(descriptor.generic_u8string(), project, error))
        return Fail(root, "could not inspect disposable owner project: " + error);

    // Preserve the accepted LP06 regression first. The old Level-only fixture
    // must continue producing exactly the established deterministic smoke.
    WindowsGameBuildProjectState state;
    if (!PrepareWindowsGameBuildProjectState(project, state, error))
        return Fail(root, "owner-build project preparation failed: " + error);

    // A reachable scene carries its attached Lua into the standalone player.
    {
        const std::string scene = "Content/Scenes/LevelOne.wiscene";
        const std::string companion = ScriptDocumentPathForScene(scene);
        DocumentEnvelope identity;
        if (!ReadDocumentEnvelope(levelOne.generic_u8string() + ".rmeta", identity, error))
            return Fail(root, "read script owner identity: " + error);
        auto scripts = CreateScriptDocument(project.projectId, identity.documentId, scene, "export-test");
        ScriptSourceBinding source;
        source.sourceId = GenerateStableId();
        source.sourcePath = "Content/Scripts/PackageRegression.lua";
        fs::create_directories((projectRoot / source.sourcePath).parent_path());
        std::ofstream(projectRoot / source.sourcePath) << "return {}";
        auto attachment = CreateScriptAttachment(ScriptScope::Level, {}, source);
        attachment.presentation = ScriptPresentation::GlobalScript;
        scripts.attachments.push_back(attachment);
        if (!WriteScriptDocument((projectRoot / companion).generic_u8string(), scripts, error))
            return Fail(root, "write attached script fixture: " + error);
        WindowsGameBuildProjectState scripted;
        if (!PrepareWindowsGameBuildProjectState(project, scripted, error) ||
            !FindNode(scripted.dependencyGraph, companion) ||
            !FindNode(scripted.dependencyGraph, source.sourcePath))
            return Fail(root, "standalone export lost an attached script: " + error);
        fs::remove(projectRoot / source.sourcePath);
        fs::remove(projectRoot / companion);
    }

    // A package closure must not delete unrelated saved creator assets or
    // their dependencies from the source project's catalog.
    AssetRegistry catalog;
    if(!ReadAssetRegistry(project.rootPath,project.projectId,catalog,error) ||
       catalog.records.empty()) return Fail(root,"read creator catalog: "+error);
    AssetRecord unused = catalog.records.front();
    unused.assetId = "79ad7e34-8ddd-4f65-9a54-764b43acf518";
    unused.dependencyNodeId = "fixture:unused-authoring";
    unused.projectRelativePath = "Content/UnusedCreatorAsset.data";
    unused.dependencyClass = DependencyClass::Data;
    unused.provider = "fixture.unused-authoring";
    unused.root = false;
    unused.dependencyAssetIds = {catalog.records.front().assetId};
    std::ofstream(projectRoot / unused.projectRelativePath) << "unused authoring";
    catalog.records.push_back(unused);
    if(!WriteAssetRegistry(project.rootPath,catalog).success ||
       !PrepareWindowsGameBuildProjectState(project,state,error) ||
       !ReadAssetRegistry(project.rootPath,project.projectId,catalog,error))
        return Fail(root,"creator catalog build preservation: "+error);
    const auto retained=std::find_if(catalog.records.begin(),catalog.records.end(),
        [&unused](const auto& entry){return entry.assetId==unused.assetId;});
    if(retained==catalog.records.end() ||
       retained->dependencyAssetIds!=unused.dependencyAssetIds ||
       FindNode(state.dependencyGraph,unused.projectRelativePath)!=nullptr ||
       std::any_of(state.assetRegistry.records.begin(),state.assetRegistry.records.end(),
           [&unused](const auto& entry){return entry.assetId==unused.assetId;}))
        return Fail(root,"build changed creator catalog or packaged unused asset");

    const std::string levelOnePath = "Content/Scenes/LevelOne.wiscene";
    const std::string levelTwoPath = "Content/Scenes/LevelTwo.wiscene";
    const std::string levelOneMeta = levelOnePath + ".rmeta";
    const std::string levelTwoMeta = levelTwoPath + ".rmeta";

    const DependencyNode* levelOneNode = FindNode(state.dependencyGraph, levelOnePath);
    const DependencyNode* levelTwoNode = FindNode(state.dependencyGraph, levelTwoPath);
    const DependencyNode* levelOneMetaNode = FindNode(state.dependencyGraph, levelOneMeta);
    const DependencyNode* levelTwoMetaNode = FindNode(state.dependencyGraph, levelTwoMeta);
    if (levelOneNode == nullptr || levelTwoNode == nullptr ||
        levelOneMetaNode == nullptr || levelTwoMetaNode == nullptr)
    {
        return Fail(root,
            "owner-build dependency graph omitted reachable scene identity companions");
    }

    const auto validCompanion = [](const DependencyNode& node)
    {
        return node.dependencyClass == DependencyClass::GeneratedData &&
            node.requirement == DependencyRequirement::Required &&
            node.provider == "lp06-scene-identity-companion" &&
            node.providerVersion == 1 &&
            node.contentHash != "missing";
    };
    if (!validCompanion(*levelOneMetaNode) ||
        !validCompanion(*levelTwoMetaNode))
    {
        return Fail(root,
            "scene identity companions were not governed as required generated data");
    }

    if (!HasEdge(
            state.dependencyGraph,
            levelOneNode->id,
            levelOneMetaNode->id,
            "lp06.scene_identity_companion") ||
        !HasEdge(
            state.dependencyGraph,
            levelTwoNode->id,
            levelTwoMetaNode->id,
            "lp06.scene_identity_companion"))
    {
        return Fail(root,
            "scene identity companion graph edges lost LP06 provenance");
    }

    if (FindRecord(state.assetRegistry, levelOneMeta) == nullptr ||
        FindRecord(state.assetRegistry, levelTwoMeta) == nullptr)
    {
        return Fail(root,
            "LC01 refresh omitted reachable scene identity companion records");
    }

    if (state.levelCompletionCount != 2 ||
        state.expectedFlowTrace.size() != 4 ||
        state.smokeOutcomes !=
            std::vector<std::string>{"level.complete", "level.complete"})
    {
        return Fail(root,
            "owner-build project preparation changed the established LP06 route");
    }

    // Gate 10: convert the disposable project to the current Story Flow-native
    // architecture. The project descriptor no longer owns a startup Scene or
    // startup Screen; the Screen is an executable destination inside Flow and
    // must be discovered, packaged and traversed from there.
    const StableId screenDocumentId = project.startupScreenId;
    const std::string screenPath = project.startupScreen;
    const fs::path flowPath = projectRoot / "Content/Flow/Main.renegade-flow";
    FlowDocument flow;
    if (!ReadFlowDocument(
            flowPath.generic_u8string(), project.projectId, flow, error) ||
        flow.nodes.size() != 4 || flow.routes.size() != 3)
    {
        return Fail(root, "could not read established Flow before Gate 10 conversion: " + error);
    }

    const StableId gameStartId = flow.startNodeId;
    const StableId levelOneId = flow.nodes[1].id;
    const StableId levelTwoId = flow.nodes[2].id;
    const StableId completeId = flow.nodes[3].id;
    const FlowRoute levelOneComplete = flow.routes[1];
    const FlowRoute levelTwoComplete = flow.routes[2];

    FlowNode titleScreen;
    titleScreen.id = GenerateStableId();
    titleScreen.kind = FlowNodeKind::Screen;
    titleScreen.name = "Title Screen";
    titleScreen.screenDocumentId = screenDocumentId;
    titleScreen.screenPathHint = screenPath;

    FlowNode quit;
    quit.id = GenerateStableId();
    quit.kind = FlowNodeKind::Quit;
    quit.name = "Quit";

    flow.nodes.push_back(titleScreen);
    flow.nodes.push_back(quit);
    flow.routes = {
        Route(gameStartId, GameStartOutcome, titleScreen.id),
        Route(titleScreen.id, "play", levelOneId, "default"),
        Route(titleScreen.id, "quit", quit.id),
        levelOneComplete,
        levelTwoComplete,
    };

    StoryFlowRuntimeRoute liveRoute;
    if (!ResolveStoryFlowRuntimeRoute(flow, liveRoute, error) ||
        liveRoute.outcomes !=
            std::vector<std::string>{
                "play", "level.complete", "level.complete"})
    {
        return Fail(root,
            "shared live Story Flow Runtime readiness rejected the valid journey: " +
                error);
    }
    FlowDocument unrouted = flow;
    unrouted.routes.erase(
        std::remove_if(
            unrouted.routes.begin(),
            unrouted.routes.end(),
            [&](const FlowRoute& route)
            {
                return route.sourceNodeId == gameStartId;
            }),
        unrouted.routes.end());
    if (ResolveStoryFlowRuntimeRoute(unrouted, liveRoute, error) ||
        error.find("could not leave Game Start") == std::string::npos)
    {
        return Fail(root,
            "shared live Story Flow Runtime readiness accepted an unrouted Game Start");
    }

    if (!WriteFlowDocument(flowPath.generic_u8string(), flow, error))
        return Fail(root, "could not persist Gate 10 Screen/Level Story Flow: " + error);

    // Scene UI Gate 6 recovery: new Terrain binds Renegade's bundled default
    // grass through an absolute Studio-package path. It remains outside the
    // creator project, but the exact file is safe only when the controller
    // also stages it as hashed Runtime support at its governed destination.
    const fs::path bundledBaseColor = root / "StudioPackage" / "Content" /
        "terrain" / "default_grass" / "default_grass_basecolor.tga";
    fs::create_directories(bundledBaseColor.parent_path(), ec);
    if (ec)
        return Fail(root, "could not create bundled Terrain resource fixture");
    std::ofstream(bundledBaseColor, std::ios::binary) << "bundled-grass";

    wi::scene::Scene terrainScene;
    auto& terrainMaterial =
        terrainScene.materials.Create(wi::ecs::CreateEntity());
    terrainMaterial.textures[
        wi::scene::MaterialComponent::BASECOLORMAP].name =
            bundledBaseColor.generic_u8string();
    wi::Archive terrainArchive(levelOne.generic_u8string(), false, false);
    if (!terrainArchive.IsOpen())
        return Fail(root, "could not open Terrain build regression archive");
    terrainScene.Serialize(terrainArchive);
    if (!terrainArchive.SaveFile(levelOne.generic_u8string()))
        return Fail(root, "could not save Terrain build regression archive");
    terrainArchive = wi::Archive();

    if (!ReplaceDescriptorText(
            descriptor,
            "startup_scene = Content/Scenes/LevelOne.wiscene",
            "startup_scene = ",
            error) ||
        !ReplaceDescriptorText(
            descriptor,
            "startup_screen_id = " + screenDocumentId,
            "startup_screen_id = ",
            error) ||
        !ReplaceDescriptorText(
            descriptor,
            "startup_screen = " + screenPath,
            "startup_screen = ",
            error))
    {
        return Fail(root, error);
    }

    ProjectMetadata gate10Project;
    if (!projects.InspectProject(
            descriptor.generic_u8string(), gate10Project, error) ||
        !gate10Project.startupScene.empty() ||
        !gate10Project.startupScreen.empty() ||
        gate10Project.startupFlowId != project.startupFlowId)
    {
        return Fail(root,
            "Gate 10 Flow-native project descriptor did not reopen cleanly: " + error);
    }

    WindowsGameBuildProjectState unsafeTerrainState;
    if (!PrepareWindowsGameBuildProjectState(
            gate10Project, unsafeTerrainState, error))
    {
        return Fail(root,
            "unmapped Terrain dependency could not be inspected: " + error);
    }
    const auto hasOutsideProject = [](const DependencyGraph& graph)
    {
        return std::any_of(
            graph.diagnostics.begin(),
            graph.diagnostics.end(),
            [](const DependencyDiagnostic& diagnostic)
            {
                return diagnostic.code ==
                    DependencyDiagnosticCode::OutsideProject;
            });
    };
    if (!hasOutsideProject(unsafeTerrainState.dependencyGraph))
    {
        return Fail(root,
            "unmapped Studio-package Terrain resource was not rejected as external");
    }

    const fs::path unrelatedBundled = root / "StudioPackage" / "Content" /
        "terrain" / "unrelated.tga";
    std::ofstream(unrelatedBundled, std::ios::binary) << "unrelated";
    const std::vector<WindowsGameBundledResource> wrongBundledResources = {
        {
            "renegade-unrelated-resource",
            unrelatedBundled.generic_u8string(),
            "Content/terrain/unrelated.tga",
        },
    };
    WindowsGameBuildProjectState wrongTerrainState;
    if (!PrepareWindowsGameBuildProjectState(
            gate10Project, wrongBundledResources, wrongTerrainState, error) ||
        !hasOutsideProject(wrongTerrainState.dependencyGraph))
    {
        return Fail(root,
            "an unrelated bundled file admitted an arbitrary external Scene dependency");
    }

    const std::vector<WindowsGameBundledResource> bundledResources = {
        {
            "renegade-terrain-default-grass-basecolor",
            bundledBaseColor.generic_u8string(),
            "Content/terrain/default_grass/default_grass_basecolor.tga",
        },
    };
    WindowsGameBuildProjectState gate10State;
    if (!PrepareWindowsGameBuildProjectState(
            gate10Project, bundledResources, gate10State, error))
    {
        return Fail(root,
            "Gate 10 build preparation rejected a Story Flow Screen/Level journey: " + error);
    }
    if (hasOutsideProject(gate10State.dependencyGraph))
    {
        return Fail(root,
            "exact governed Terrain Runtime resource remained an external dependency");
    }
    if (gate10State.bundledResources.size() != 1 ||
        gate10State.bundledResources.front().logicalName !=
            bundledResources.front().logicalName ||
        gate10State.bundledResources.front().sourcePath !=
            bundledResources.front().sourcePath ||
        gate10State.bundledResources.front().destinationPath !=
            bundledResources.front().destinationPath)
    {
        return Fail(root,
            "build preparation did not preserve the validated Runtime resource declaration");
    }

    const std::vector<std::string> expectedOutcomes = {
        "play",
        "level.complete",
        "level.complete",
    };
    if (gate10State.smokeOutcomes != expectedOutcomes ||
        gate10State.levelCompletionCount != 2 ||
        gate10State.expectedFlowTrace.size() != 5)
    {
        return Fail(root,
            "Gate 10 did not derive the exact Screen/Level standalone smoke path");
    }

    if (FindNode(gate10State.dependencyGraph, "Content/Flow/Main.renegade-flow") == nullptr ||
        FindNode(gate10State.dependencyGraph, screenPath) == nullptr ||
        FindNode(gate10State.dependencyGraph, levelOnePath) == nullptr ||
        FindNode(gate10State.dependencyGraph, levelTwoPath) == nullptr)
    {
        return Fail(root,
            "Gate 10 Flow-native dependency closure omitted Screen or Level content");
    }

    WindowsGameBuildRequest request;
    request.gameName = gate10Project.name;
    request.executableBaseName = gate10Project.name;
    request.saveDataId = gate10Project.projectId;

    const std::vector<WindowsRuntimeSupportInput> runtimeSupport = {
        {
            "renegade-runtime",
            gate10Project.name + ".exe",
            1,
            std::string(64, 'a'),
            "repo:gate10-owner-regression",
        },
        {
            "directx-shader-compiler",
            "dxcompiler.dll",
            1,
            std::string(64, 'b'),
            "pinned:gate10-owner-regression",
        },
        {
            "renegade-terrain-default-grass-basecolor",
            "Content/terrain/default_grass/default_grass_basecolor.tga",
            13,
            std::string(64, 'c'),
            "repo:gate10-owner-regression",
        },
    };

    WindowsGameBuildPlan plan;
    if (!CreateWindowsGameBuildPlan(
            gate10Project,
            gate10State.dependencyGraph,
            gate10State.assetRegistry,
            request,
            runtimeSupport,
            plan,
            error))
    {
        return Fail(root, "Gate 10 build plan rejected corrected project state: " + error);
    }

    if (FindPlanFile(plan, "GameData/" + levelOneMeta) == nullptr ||
        FindPlanFile(plan, "GameData/" + levelTwoMeta) == nullptr ||
        FindPlanFile(plan, "GameData/Content/Flow/Main.renegade-flow") == nullptr ||
        FindPlanFile(plan, "GameData/" + screenPath) == nullptr)
    {
        return Fail(root,
            "Gate 10 build plan omitted governed Flow/Screen/Scene runtime content");
    }
    const WindowsGameBuildFile* bundledTerrain = FindPlanFile(
        plan, "Content/terrain/default_grass/default_grass_basecolor.tga");
    if (bundledTerrain == nullptr ||
        bundledTerrain->kind != WindowsGameBuildFileKind::RuntimeSupport)
    {
        return Fail(root,
            "Gate 6 build recovery omitted governed Terrain Runtime support");
    }

    // A scene moved from an older Studio install must use the current
    // governed default terrain textures, while unrelated external assets remain
    // blocked. Exercise actual archive round trips and the full build collector.
    {
        std::ifstream sceneBefore(levelOne, std::ios::binary);
        const std::string originalSceneBytes(
            (std::istreambuf_iterator<char>(sceneBefore)), std::istreambuf_iterator<char>());
        if (!sceneBefore || originalSceneBytes.empty())
            return Fail(root, "could not preserve scene fixture before relocation proof");
        sceneBefore.close();
        const fs::path stockRoot = root / "new-studio/Content/terrain/default_grass";
        fs::create_directories(stockRoot, ec);
        if (ec) return Fail(root, "cannot create relocated terrain fixture");
        const char* names[] = {"default_grass_basecolor.tga",
            "default_grass_normal.tga", "default_grass_surface.tga"};
        const char* ids[] = {"renegade-terrain-default-grass-basecolor",
            "renegade-terrain-default-grass-normal",
            "renegade-terrain-default-grass-surface"};
        std::vector<WindowsGameBundledResource> relocatedResources;
        for (int i = 0; i < 3; ++i)
        {
            const auto file = stockRoot / names[i];
            std::ofstream(file, std::ios::binary) << "stock-" << i;
            relocatedResources.push_back({ids[i], file.generic_u8string(),
                std::string("Content/terrain/default_grass/") + names[i]});
        }
        wi::scene::Scene movedScene;
        const auto terrainEntity = wi::ecs::CreateEntity();
        const auto materialEntity = wi::ecs::CreateEntity();
        auto& movedMaterial = movedScene.materials.Create(materialEntity);
        const auto oldRoot = root / "removed-old-studio/Content/terrain/default_grass";
        movedMaterial.textures[wi::scene::MaterialComponent::BASECOLORMAP].name =
            (oldRoot / names[0]).generic_u8string();
        movedMaterial.textures[wi::scene::MaterialComponent::NORMALMAP].name =
            (oldRoot / names[1]).generic_u8string();
        movedMaterial.textures[wi::scene::MaterialComponent::SURFACEMAP].name =
            (oldRoot / names[2]).generic_u8string();
        movedScene.terrains.Create(terrainEntity).materialEntities.push_back(materialEntity);
        auto saveMoved = [&]() {
            wi::Archive archive(levelOne.generic_u8string(), false, false);
            if (!archive.IsOpen()) return false;
            movedScene.Serialize(archive);
            return archive.SaveFile(levelOne.generic_u8string());
        };
        if (!saveMoved()) return Fail(root, "could not save relocated terrain scene");
        WindowsGameBuildProjectState movedState;
        if (!PrepareWindowsGameBuildProjectState(
                gate10Project, relocatedResources, movedState, error) ||
            hasOutsideProject(movedState.dependencyGraph))
            return Fail(root, "relocated bundled terrain was rejected: " + error);
        // Relocated managed grass and native river resources must be rebased
        // before discovery, and use package-local names in the staging copy.
        // The owner archive remains byte-for-byte unchanged by preparation.
        using Material = wi::scene::MaterialComponent;
        const auto newGrass=stockRoot.parent_path()/"grassparticle.png";
        const auto newNormal=root/"new-studio/Content/river/waterNormalMap.jpg";
        const auto oldGrass=root/"old-studio/Content/terrain/grassparticle.png";
        const auto oldNormal=root/"old-studio/Content/river/waterNormalMap.jpg";
        for (const auto& f:{newGrass,newNormal,oldGrass,oldNormal})
        {
            fs::create_directories(f.parent_path());
            std::ofstream(f,std::ios::binary)<<"identical-built-in-asset";
        }
        auto resources=relocatedResources;
        resources.push_back({"renegade-terrain-native-grass-particle",newGrass.generic_u8string(),
            "Content/terrain/grassparticle.png"});
        resources.push_back({"renegade-river-normal-map",newNormal.generic_u8string(),
            "Content/river/waterNormalMap.jpg"});
        auto& terrain=movedScene.terrains[0];terrain.terrainEntity=terrainEntity;
        movedScene.metadatas.Create(terrainEntity).bool_values.set(
            "renegade.wicked_vegetation.manual_terrain_v1",true);
        const auto grassEntity=wi::ecs::CreateEntity();terrain.grassEntity=grassEntity;
        terrain.grass_material.textures[Material::BASECOLORMAP].name=oldGrass.generic_u8string();
        movedScene.materials.Create(grassEntity).textures[Material::BASECOLORMAP].name=oldGrass.generic_u8string();
        const auto river=wi::ecs::CreateEntity();movedScene.splines.Create(river);
        movedScene.metadatas.Create(river).string_values.set("renegade.river.native-caustics.v1","1");
        movedScene.materials.Create(river).shaderType=Material::SHADERTYPE_WATER;
        movedScene.materials.GetComponent(river)->textures[Material::NORMALMAP].name=oldNormal.generic_u8string();
        if (!saveMoved()) return Fail(root,"could not save relocated grass/river fixture");
        std::ifstream beforeInputs(levelOne,std::ios::binary);
        const std::string savedInputs((std::istreambuf_iterator<char>(beforeInputs)),{});beforeInputs.close();
        WindowsGameBuildProjectState grassRiverState;
        if (!PrepareWindowsGameBuildProjectState(gate10Project,resources,grassRiverState,error) ||
            hasOutsideProject(grassRiverState.dependencyGraph))
            return Fail(root,"relocated managed grass/river rejected: "+error);
        std::ifstream afterInputs(levelOne,std::ios::binary);
        const std::string untouchedInputs((std::istreambuf_iterator<char>(afterInputs)),{});afterInputs.close();
        if (savedInputs!=untouchedInputs) return Fail(root,"export discovery rewrote the creator archive");
        const auto packagePrefix=std::string("../../../");
        if (RebindWindowsGameBundledSceneResources(movedScene,resources,packagePrefix)<3 ||
            movedScene.materials.GetComponent(grassEntity)->textures[Material::BASECOLORMAP].name!=
                "../../../Content/terrain/grassparticle.png" ||
            movedScene.materials.GetComponent(river)->textures[Material::NORMALMAP].name!=
                "../../../Content/river/waterNormalMap.jpg")
            return Fail(root,"staged grass/river names were not package-local");
        // With the original installation gone, retained identical bytes prove
        // identity; missing or changed bytes are never guessed from a basename.
        auto& normalSlot=movedScene.materials.GetComponent(river)->textures[Material::NORMALMAP];
        const std::string bytes="identical-built-in-asset";
        normalSlot.name=(root/"missing-studio/Content/river/waterNormalMap.jpg").generic_u8string();
        normalSlot.resource.SetFileData(wi::vector<uint8_t>(bytes.begin(),bytes.end()));
        if (!RebindWindowsGameBundledSceneResources(movedScene,resources) ||
            normalSlot.name!=newNormal.generic_u8string())
            return Fail(root,"verified embedded river bytes did not survive a removed installation");
        normalSlot.name=oldNormal.generic_u8string();normalSlot.resource={};
        std::ofstream(oldNormal,std::ios::binary|std::ios::trunc)<<"creator-custom-map";
        (void)RebindWindowsGameBundledSceneResources(movedScene,resources);
        if (normalSlot.name!=oldNormal.generic_u8string())
            return Fail(root,"changed custom normal was silently replaced");
        normalSlot.name=(root/"creator-textures/waterNormalMap.jpg").generic_u8string();
        normalSlot.resource.SetFileData(wi::vector<uint8_t>(bytes.begin(),bytes.end()));
        const auto customName=normalSlot.name;
        (void)RebindWindowsGameBundledSceneResources(movedScene,resources);
        if (normalSlot.name!=customName) return Fail(root,"same-basename custom normal was replaced");
        // Restore the terrain-only fixture for the unrelated external control.
        movedScene.Entity_Remove(river);movedScene.Entity_Remove(grassEntity);
        terrain.grassEntity=wi::ecs::INVALID_ENTITY;terrain.grass_material={};
        std::cout<<"PASS: relocated grass/river discovery, immutable archives, package-local names, retained identity and custom-map controls\n";
        // Rocky beds use a separately governed terrain material. Exercise
        // the dependency collector with real archive bytes, then the detached
        // package-relative cook. No author archive may be rewritten.
        const auto rockyEntity = wi::ecs::CreateEntity();
        movedScene.names.Create(rockyEntity) = "Renegade Rocky Riverbed";
        movedScene.materials.Create(rockyEntity);
        terrain.materialEntities.push_back(rockyEntity);
        const char* rockyNames[] = {
            "rocky_basecolor.png", "rocky_normal_dx.png", "rocky_surface.png"};
        const char* rockyIds[] = {"renegade-terrain-rocky-riverbed-basecolor",
            "renegade-terrain-rocky-riverbed-normal", "renegade-terrain-rocky-riverbed-surface"};
        const int rockySlots[] = {Material::BASECOLORMAP, Material::NORMALMAP, Material::SURFACEMAP};
        const auto rockyOldRoot = root / "old-rocky-studio/Content/terrain/riverbed/rocky_rugged";
        const auto rockyNewRoot = root / "new-studio/Content/terrain/riverbed/rocky_rugged";
        fs::create_directories(rockyOldRoot);
        fs::create_directories(rockyNewRoot);
        auto rockyResources = relocatedResources;
        std::array<std::string, 3> rockyBytes;
        for (int i = 0; i < 3; ++i)
        {
            rockyBytes[i] = "approved-rocky-map-" + std::to_string(i);
            std::ofstream(rockyOldRoot / rockyNames[i], std::ios::binary) << rockyBytes[i];
            std::ofstream(rockyNewRoot / rockyNames[i], std::ios::binary) << rockyBytes[i];
            rockyResources.push_back({rockyIds[i], (rockyNewRoot / rockyNames[i]).generic_u8string(),
                std::string("Content/terrain/riverbed/rocky_rugged/") + rockyNames[i]});
        }
        const auto resetRocky = [&]() {
            auto& material = *movedScene.materials.GetComponent(rockyEntity);
            for (int i = 0; i < 3; ++i)
            {
                material.textures[rockySlots[i]].name = (rockyOldRoot / rockyNames[i]).generic_u8string();
                material.textures[rockySlots[i]].resource = {};
            }
        };
        const auto rockyNamesUnchanged = [&]() {
            const auto& material = *movedScene.materials.GetComponent(rockyEntity);
            for (int i = 0; i < 3; ++i)
                if (material.textures[rockySlots[i]].name != (rockyOldRoot / rockyNames[i]).generic_u8string())
                    return false;
            return true;
        };
        resetRocky();
        if (!saveMoved()) return Fail(root, "could not save Rocky export fixture");
        WindowsGameBuildProjectState rockyUnlisted;
        if (!PrepareWindowsGameBuildProjectState(gate10Project, relocatedResources, rockyUnlisted, error) ||
            !hasOutsideProject(rockyUnlisted.dependencyGraph))
            return Fail(root, "undeclared Rocky maps escaped outside-project policy");
        std::ifstream rockyBefore(levelOne, std::ios::binary);
        const std::string rockyArchiveBefore((std::istreambuf_iterator<char>(rockyBefore)), {});
        rockyBefore.close();
        WindowsGameBuildProjectState rockyAccepted;
        if (!PrepareWindowsGameBuildProjectState(gate10Project, rockyResources, rockyAccepted, error) ||
            hasOutsideProject(rockyAccepted.dependencyGraph))
            return Fail(root, "verified built-in Rocky terrain was rejected: " + error);
        std::ifstream rockyAfter(levelOne, std::ios::binary);
        const std::string rockyArchiveAfter((std::istreambuf_iterator<char>(rockyAfter)), {});
        rockyAfter.close();
        if (rockyArchiveBefore != rockyArchiveAfter)
            return Fail(root, "Rocky dependency discovery rewrote the author archive");
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources, packagePrefix);
        for (int i = 0; i < 3; ++i)
            if (movedScene.materials.GetComponent(rockyEntity)->textures[rockySlots[i]].name !=
                packagePrefix + "Content/terrain/riverbed/rocky_rugged/" + rockyNames[i])
                return Fail(root, "cooked Rocky map still references an installation");

        // Incomplete declarations and one altered map must leave all three
        // original names intact and remain rejected by the full collector.
        resetRocky();
        auto incompleteRocky = rockyResources;
        incompleteRocky.pop_back();
        (void)RebindWindowsGameBundledSceneResources(movedScene, incompleteRocky);
        if (!rockyNamesUnchanged() || !saveMoved())
            return Fail(root, "incomplete Rocky declaration partially rewrote the material");
        WindowsGameBuildProjectState rockyIncomplete;
        if (!PrepareWindowsGameBuildProjectState(gate10Project, incompleteRocky, rockyIncomplete, error) ||
            !hasOutsideProject(rockyIncomplete.dependencyGraph))
            return Fail(root, "incomplete Rocky declaration admitted external maps");
        std::ofstream(rockyOldRoot / rockyNames[1], std::ios::binary | std::ios::trunc) << "custom-normal";
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources);
        if (!rockyNamesUnchanged() || !saveMoved())
            return Fail(root, "changed Rocky map was silently replaced");
        WindowsGameBuildProjectState rockyCustom;
        if (!PrepareWindowsGameBuildProjectState(gate10Project, rockyResources, rockyCustom, error) ||
            !hasOutsideProject(rockyCustom.dependencyGraph))
            return Fail(root, "changed Rocky map escaped outside-project policy");
        std::ofstream(rockyOldRoot / rockyNames[1], std::ios::binary | std::ios::trunc) << rockyBytes[1];

        // An identical basename/bytes without the complete built-in path and
        // terrain material ownership is not authority for substitution.
        resetRocky();
        auto& rockyMaterial = *movedScene.materials.GetComponent(rockyEntity);
        const auto customRockyName = (root / "creator-maps/rocky_basecolor.png").generic_u8string();
        rockyMaterial.textures[Material::BASECOLORMAP].name = customRockyName;
        rockyMaterial.textures[Material::BASECOLORMAP].resource.SetFileData(
            wi::vector<uint8_t>(rockyBytes[0].begin(), rockyBytes[0].end()));
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources);
        if (rockyMaterial.textures[Material::BASECOLORMAP].name != customRockyName ||
            rockyMaterial.textures[Material::NORMALMAP].name != (rockyOldRoot / rockyNames[1]).generic_u8string())
            return Fail(root, "same-basename custom Rocky material was replaced");
        resetRocky();
        movedScene.names.GetComponent(rockyEntity)->name = "Creator Rocky";
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources);
        if (!rockyNamesUnchanged()) return Fail(root, "unowned Rocky material was replaced");
        movedScene.names.GetComponent(rockyEntity)->name = "Renegade Rocky Riverbed";
        terrain.materialEntities.pop_back();
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources);
        if (!rockyNamesUnchanged()) return Fail(root, "non-terrain Rocky material was replaced");
        terrain.materialEntities.push_back(rockyEntity);

        // Retained verified bytes still work after the old installation goes.
        for (int i = 0; i < 3; ++i)
        {
            auto& slot = rockyMaterial.textures[rockySlots[i]];
            slot.name = (root / "missing-rocky-studio/Content/terrain/riverbed/rocky_rugged" /
                rockyNames[i]).generic_u8string();
            slot.resource.SetFileData(wi::vector<uint8_t>(rockyBytes[i].begin(), rockyBytes[i].end()));
        }
        (void)RebindWindowsGameBundledSceneResources(movedScene, rockyResources);
        for (int i = 0; i < 3; ++i)
            if (rockyMaterial.textures[rockySlots[i]].name != (rockyNewRoot / rockyNames[i]).generic_u8string())
                return Fail(root, "verified retained Rocky maps did not survive installation relocation");
        terrain.materialEntities.pop_back();
        movedScene.Entity_Remove(rockyEntity);
        std::cout << "PASS: Rocky built-in closure, immutable archive, package-local cook, retained bytes and custom-map rejection\n";
        const auto otherEntity = wi::ecs::CreateEntity();
        movedScene.materials.Create(otherEntity).textures[
            wi::scene::MaterialComponent::BASECOLORMAP].name =
            (oldRoot / names[0]).generic_u8string();
        if (!saveMoved()) return Fail(root, "could not save external material scene");
        WindowsGameBuildProjectState unsafeState;
        if (!PrepareWindowsGameBuildProjectState(
                gate10Project, relocatedResources, unsafeState, error) ||
            !hasOutsideProject(unsafeState.dependencyGraph))
            return Fail(root, "unrelated external material was incorrectly accepted");
        std::ofstream restoreScene(levelOne, std::ios::binary | std::ios::trunc);
        restoreScene.write(originalSceneBytes.data(),
            static_cast<std::streamsize>(originalSceneBytes.size()));
        restoreScene.close();
        if (!restoreScene) return Fail(root, "could not restore scene fixture after relocation proof");

    }

    // Inventory G3-E: exercise the actual StoryFlow reachability collector and
    // package-plan authority, not just InventoryDependencyProvider in isolation.
    const auto initialInventoryPath = levelOnePath + ".rinventory";
    const auto initialAccessPath = levelOnePath + ".rinventory-access";
    if (FindPlanFile(plan, "GameData/" + initialInventoryPath) != nullptr ||
        FindPlanFile(plan, "GameData/" + initialAccessPath) != nullptr)
        return Fail(root, "inventory-free Build Game unexpectedly emitted inventory files");

    InventoryService inventory;
    if (inventory.RegisterItem({"health-potion", "Health potion", 10, 0.2, {}}) !=
            InventoryResult::Success ||
        inventory.CreateContainer("player", 12, 5.0) != InventoryResult::Success ||
        inventory.CreateContainer("chest", 12, 5.0) != InventoryResult::Success ||
        inventory.Add("player", "health-potion", 5) != InventoryResult::Success)
        return Fail(root, "could not create G3-E inventory Build Game fixture");

    const fs::path inventoryFile =
        fs::u8path(levelOne.generic_u8string() + ".rinventory");
    const fs::path accessFile =
        fs::u8path(levelOne.generic_u8string() + ".rinventory-access");
    {
        std::ofstream inventoryOut(inventoryFile, std::ios::binary | std::ios::trunc);
        const std::string snapshot = inventory.SerializeSnapshot();
        inventoryOut.write(snapshot.data(), static_cast<std::streamsize>(snapshot.size()));
        inventoryOut.close();
        std::ofstream accessOut(accessFile, std::ios::binary | std::ios::trunc);
        accessOut <<
            "RENEGADE_INVENTORY_ACCESS 1 2\n"
            "CONTAINER \"pickup-script\" \"-\" \"player\" 1 1 1\n"
            "CONTAINER \"pickup-script\" \"-\" \"chest\" 1 1 1\n";
        accessOut.close();
        if (!inventoryOut || !accessOut)
            return Fail(root, "could not write G3-E inventory fixture");
    }

    WindowsGameBuildProjectState inventoryState;
    if (!PrepareWindowsGameBuildProjectState(
            gate10Project, bundledResources, inventoryState, error))
        return Fail(root, "G3-E inventory project dependency collection failed: " + error);
    const auto* stateInventoryNode = FindNode(
        inventoryState.dependencyGraph, initialInventoryPath);
    const auto* stateAccessNode = FindNode(
        inventoryState.dependencyGraph, initialAccessPath);
    if (!stateInventoryNode || !stateAccessNode ||
        stateInventoryNode->requirement != DependencyRequirement::Required ||
        stateAccessNode->requirement != DependencyRequirement::Required ||
        FindNode(inventoryState.dependencyGraph,
                 "Content/Scenes/LevelTwo.wiscene.rinventory") != nullptr)
        return Fail(root, "G3-E collector omitted or misclassified reachable inventory");

    WindowsGameBuildPlan inventoryPlan;
    if (!CreateWindowsGameBuildPlan(
            gate10Project, inventoryState.dependencyGraph,
            inventoryState.assetRegistry, request, runtimeSupport,
            inventoryPlan, error))
        return Fail(root, "G3-E inventory package plan rejected: " + error);
    const auto* packagedInventory =
        FindPlanFile(inventoryPlan, "GameData/" + initialInventoryPath);
    const auto* packagedAccess =
        FindPlanFile(inventoryPlan, "GameData/" + initialAccessPath);
    if (!packagedInventory || !packagedAccess)
        return Fail(root, "G3-E Build Game plan omitted inventory companion files");

    // G5: the *real* Windows Build Game collector and package planner must
    // include a reachable level's shared catalogue and referenced PNG icons,
    // without requiring the same item/icon in unrelated levels.
    const std::string authoredCataloguePath =
        "Content/Gameplay/Inventory.renegade-items";
    const std::string authoredIconPath =
        "Content/UI/InventoryIcons/potion.png";
    const fs::path catalogueFile=projectRoot/fs::u8path(authoredCataloguePath);
    const fs::path iconFile=projectRoot/fs::u8path(authoredIconPath);
    fs::create_directories(catalogueFile.parent_path(),ignored);
    fs::create_directories(iconFile.parent_path(),ignored);
    if (ignored) return Fail(root,"could not create G5 catalogue directories");
    InventoryItemCatalogue catalogue;
    catalogue.envelope=CreateDocumentEnvelope(gate10Project.projectId,
        InventoryItemCatalogueDocumentType,authoredCataloguePath,"G5 Test");
    InventoryAuthoringItem potion;
    potion.id="health-potion";
    potion.name="Health potion";
    potion.kind=InventoryItemKind::Consumable;
    potion.effect=InventoryItemEffect::RestoreHealth;
    potion.healthRestored=50;
    potion.maximumStack=10;
    potion.weightPerUnit=0.2;
    potion.iconProjectRelativePath=authoredIconPath;
    if (!UpsertInventoryAuthoringItem(catalogue,potion,error) ||
        !WriteInventoryItemCatalogue(catalogueFile.generic_u8string(),
            catalogue,error))
        return Fail(root,"could not author G5 catalogue: "+error);
    {
        // A real PNG signature, not an absolute developer-only source path.
        const unsigned char pngSignature[]={
            137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,
            0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,
            0,0,0,11,73,68,65,84,120,156,99,0,1,0,0,
            5,0,1,166,245,156,238,0,0,0,0,73,69,78,68,
            174,66,96,130
        };
        std::ofstream png(iconFile,std::ios::binary|std::ios::trunc);
        png.write(reinterpret_cast<const char*>(pngSignature),sizeof(pngSignature));
        if (!png) return Fail(root,"could not create G5 icon fixture");
    }
    WindowsGameBuildProjectState g5State;
    if (!PrepareWindowsGameBuildProjectState(
            gate10Project,bundledResources,g5State,error))
        return Fail(root,"G5 catalogue/icon Build Game collection failed: "+error);
    const auto* graphCatalogue=FindNode(g5State.dependencyGraph,
        authoredCataloguePath);
    const auto* graphIcon=FindNode(g5State.dependencyGraph,
        authoredIconPath);
    if (!graphCatalogue || !graphIcon ||
        graphCatalogue->requirement!=DependencyRequirement::Required ||
        graphIcon->requirement!=DependencyRequirement::Required)
        return Fail(root,"G5 catalogue/icon missing from reachable dependency graph");
    WindowsGameBuildPlan g5Plan;
    if (!CreateWindowsGameBuildPlan(gate10Project,g5State.dependencyGraph,
            g5State.assetRegistry,request,runtimeSupport,g5Plan,error))
        return Fail(root,"G5 authored item package plan failed: "+error);
    if (!FindPlanFile(g5Plan,"GameData/"+authoredCataloguePath) ||
        !FindPlanFile(g5Plan,"GameData/"+authoredIconPath))
        return Fail(root,"G5 Windows package plan omitted item definition or icon");
    fs::remove(iconFile,ignored);
    WindowsGameBuildProjectState missingIconState;
    if (PrepareWindowsGameBuildProjectState(
            gate10Project,bundledResources,missingIconState,error))
        return Fail(root,"G5 Build Game accepted a missing required item icon");

    // Invalid creator grants must prevent production package plans.
    {
        std::ofstream broken(accessFile, std::ios::binary | std::ios::trunc);
        broken <<
            "RENEGADE_INVENTORY_ACCESS 1 1\n"
            "CONTAINER \"pickup-script\" \"-\" \"missing-container\" 1 1 1\n";
    }
    WindowsGameBuildProjectState invalidInventoryState;
    if (PrepareWindowsGameBuildProjectState(
            gate10Project, bundledResources, invalidInventoryState, error))
        return Fail(root, "G3-E invalid inventory policy was accepted for packaging");

    fs::remove_all(root, ignored);
    std::cout
        << "PASS: Gate 10 Windows build follows Story Flow Screen/Level authority\n";
    return 0;
}
