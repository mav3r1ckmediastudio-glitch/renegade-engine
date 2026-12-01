#include "renegade/bridge/CharacterTextureArchive.h"
#include "StudioApplication.h"
#include "MarkerIconOverlay.h"

#include <algorithm>

namespace renegade::studio
{
    const char* StudioRenderPath::DiagnosticActionName(EditorAction action)
    {
        switch (action)
        {
        case EditorAction::None: return "None";
        case EditorAction::Undo: return "Undo";
        case EditorAction::Redo: return "Redo";
        case EditorAction::FocusSelection: return "FocusSelection";
        case EditorAction::GroupSelection:return "GroupSelection";
        case EditorAction::EditGroupPieces:return "EditGroupPieces";
        case EditorAction::FinishGroupEdit:return "FinishGroupEdit";
        case EditorAction::SaveGroupPrefab:return "SaveGroupPrefab";
        case EditorAction::UnpackGroup:return "UnpackGroup";
        case EditorAction::DuplicateSelection: return "DuplicateSelection";
        case EditorAction::DeleteSelection: return "DeleteSelection";
        case EditorAction::CreateLight: return "CreateLight";
        case EditorAction::CreatePlayerStart: return "CreatePlayerStart";
        case EditorAction::CreateCamera: return "CreateCamera";
        case EditorAction::CreateDecal: return "CreateDecal";
        case EditorAction::CreateEnvironmentProbe: return "CreateEnvironmentProbe";
        case EditorAction::OpenScene: return "OpenScene";
        case EditorAction::SaveScene: return "SaveScene";
        case EditorAction::SaveSceneAs: return "SaveSceneAs";
        case EditorAction::ReopenScene: return "ReopenScene";
        case EditorAction::ProjectHub: return "ProjectHub";
        case EditorAction::SelectTool: return "SelectTool";
        case EditorAction::TranslateTool: return "TranslateTool";
        case EditorAction::RotateTool: return "RotateTool";
        case EditorAction::ScaleTool: return "ScaleTool";
        case EditorAction::ToggleGrid: return "ToggleGrid";
        case EditorAction::OpenEnvironmentWorkspace: return "OpenEnvironmentWorkspace";
        case EditorAction::OpenVegetationWorkspace: return "OpenVegetationWorkspace";
        case EditorAction::OpenTerrainWorkspace: return "OpenTerrainWorkspace";
        case EditorAction::OpenRenderWorkspace: return "OpenRenderWorkspace";
        case EditorAction::OpenSceneWorkspace: return "OpenSceneWorkspace";
        case EditorAction::StartTestLevel: return "StartTestLevel";
        case EditorAction::StartProjectPlay: return "StartProjectPlay";
        case EditorAction::StopTestLevel: return "StopTestLevel";
        case EditorAction::BuildWindowsGame: return "BuildWindowsGame";
        case EditorAction::StartSunPreview: return "StartSunPreview";
        case EditorAction::PauseSunPreview: return "PauseSunPreview";
        case EditorAction::SetOceanEnabled: return "SetOceanEnabled";
        case EditorAction::SetOceanResolution: return "SetOceanResolution";
        case EditorAction::ApplyOceanPreset: return "ApplyOceanPreset";
        case EditorAction::CreateTerrain: return "CreateTerrain";
        case EditorAction::ExpandTerrain: return "ExpandTerrain";
        case EditorAction::ApplyTerrainMaterialPreset: return "ApplyTerrainMaterialPreset";
        case EditorAction::ApplyDefaultGrass: return "ApplyDefaultGrass";
        case EditorAction::ReloadTerrainMaterial: return "ReloadTerrainMaterial";
        }
        return "unknown";
    }

    void StudioRenderPath::InitializeLiveDiagnostics()
    {
        diagnosticService_.Identify("studio");
        diagnosticService_.StartLocalEndpoint(38741);
    }

    void StudioRenderPath::RequestDiagnosticAction(EditorAction action)
    {
        pendingAction_ = action;
        ++diagnosticActionSequence_;
        TraceDiagnosticAction(action, "requested");
    }

    void StudioRenderPath::TraceDiagnosticAction(EditorAction action, const char* stage)
    {
        if (action == EditorAction::None) return;
        diagnosticService_.SetState("last_action", {{"name", std::string(DiagnosticActionName(action))},
            {"stage", std::string(stage)}, {"sequence", diagnosticActionSequence_},
            {"elapsed_ms", diagnosticService_.ElapsedMs()},
            {"source", std::string("Studio/src/StudioApplication.cpp:ProcessPendingAction")}});
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
            "Studio/src/StudioApplication.cpp:ProcessPendingAction", stage, DiagnosticActionName(action));
    }

    void StudioRenderPath::UpdateLiveDiagnostics(const char* outerWorkspace)
    {
        // MarkerIcons is a non-interactive Studio overlay. Registration is
        // idempotent and deliberately lives outside StudioApplication.cpp so
        // feature branches that alter scene/runtime systems do not collide.
        EnsureMarkerIconOverlay(*this);

        diagnosticService_.Heartbeat();
        const auto now = diagnosticService_.ElapsedMs();
        if (now - lastDiagnosticSampleMs_ < 250) return;
        lastDiagnosticSampleMs_ = now;
        const bool levelEditor = std::string(outerWorkspace) == "level_editor";
        const std::string workspace = !levelEditor ? outerWorkspace : projectHubVisible_ ? "project_hub" :
            studioChrome_.IsPhysicsLabActive() ? "physics" : studioChrome_.IsParticleWorkspaceActive() ? "particles" :
            studioChrome_.IsAudioWorkspaceActive() ? "audio" :
            terrainWorkspaceActive_ ? (vegetationWorkspace_ ? "vegetation" : "terrain") : environmentWorkspaceActive_ ? "environment" :
            renderWorkspaceActive_ ? "render" : "scene";
        const bool projectOpen = session_ && session_->Projects().HasProject();
        if (projectOpen && levelEditor && std::getenv("RENEGADE_TRACE_CHARACTER_TEXTURES") &&
            textureEvidenceRevision_ != session_->Scenes().Revision()) {
            textureEvidenceRevision_=session_->Scenes().Revision();
            bridge::RecordCharacterTextureEvidence(diagnosticService_, session_->Scenes().GetScene());
        }
        if (projectOpen && levelEditor && !projectHubVisible_)
            bridge::CaptureCharacterReviewFrame(GetRenderResult3D());
        const auto selected = session_ ? session_->Selection().SelectedEntity() : wi::ecs::INVALID_ENTITY;
        const bool selectedValid = session_ && selected != wi::ecs::INVALID_ENTITY;
        // Direct component lookups only: ContainsEntity performs a full-scene scan.
        std::string selectedName;
        if (selectedValid)
            if (const auto* name = session_->Scenes().GetScene().names.GetComponent(selected)) selectedName = name->name;

        wi::ecs::Entity river=wi::ecs::INVALID_ENTITY;
        bridge::RiverWaterMaterialState water;
        if(selectedValid)
        {
            const auto& scene=session_->Scenes().GetScene();
            if(bridge::CaptureRiverWaterMaterialState(scene,selected,water))river=selected;
            else for(std::size_t i=0;i<scene.splines.GetCount();++i)
            {
                const auto root=scene.splines.GetEntity(i);
                if(scene.Entity_IsDescendant(selected,root) &&
                    bridge::CaptureRiverWaterMaterialState(scene,root,water))
                {river=root;break;}
            }
        }
        if(river!=wi::ecs::INVALID_ENTITY)
            diagnosticService_.SetState("selected_river",{{"available",true},
                {"entity",static_cast<std::uint64_t>(river)},
                {"flow_status",riverFlow_.Status(river)},
                {"updates_suspended",gizmoDragActive_ || detail::CreatorAssetDragPreviewBlocksSave() || IsWd01VegetationBrushActive()},
                {"red",std::to_string(water.tintOpacity.x)},{"green",std::to_string(water.tintOpacity.y)},
                {"blue",std::to_string(water.tintOpacity.z)},{"clarity",std::to_string(1.f-water.tintOpacity.w)},
                {"normal_strength",std::to_string(water.normalStrength)},{"flow_u",std::to_string(water.flowUvU)},
                {"flow_v",std::to_string(water.flowUvV)},
                {"undo_count",static_cast<std::uint64_t>(session_->Commands().UndoCount())},
                {"redo_count",static_cast<std::uint64_t>(session_->Commands().RedoCount())}});
        else diagnosticService_.SetState("selected_river",{{"available",false}});
        diagnosticService_.Observe("editor", {{"workspace", workspace}, {"project_open", projectOpen},
            {"project", projectOpen ? session_->Projects().CurrentProject().descriptorPath : std::string()},
            {"scene", session_ ? session_->Scenes().CurrentPath() : std::string()},
            {"player_camera_preview_visible", playerCameraPreviewVisible_},
            {"player_camera_preview_collapsed", playerCameraPreviewCollapsed_},
            {"player_camera_preview_width", static_cast<std::uint64_t>(PlayerCameraPreviewBounds().z-PlayerCameraPreviewBounds().x)},
            {"player_camera_preview_resizing", playerCameraPreviewResizing_},
            {"player_camera_preview_ready", playerCameraPreview_ && !playerCameraPreview_->NeedsRender()},
            {"player_camera_preview_error", playerCameraPreviewError_},
            {"scene_loading", sceneOpenInProgress_}, {"has_selection", selectedValid},
            {"selected_entity", selectedValid ? bridge::DiagnosticValue(static_cast<std::uint64_t>(selected)) : bridge::DiagnosticValue(nullptr)},
            {"selected_count",session_?static_cast<std::uint64_t>(session_->Selection().Entities().size()):0ull},
            {"editing_assembly",static_cast<std::uint64_t>(editingAssembly_)},
            {"selected_name", selectedName}, {"selection_scope", std::string("process-local ECS id")},
            {"inspector_owner", levelEditor ? workspace : std::string(outerWorkspace)},
            {"selection_applicable", levelEditor},
            {"tool", !levelEditor ? std::string("not_applicable") : lightPlacementActive_ ? std::string("light_placement") :
                creatorAssetPlacementActive_ ? std::string("asset_placement") : gizmo_.isTranslator ? std::string("translate") :
                gizmo_.isRotator ? std::string("rotate") : gizmo_.isScalator ? std::string("scale") : std::string("select")},
            {"placement_active", lightPlacementActive_ || particlePlacementActive_ || creatorAssetPlacementActive_},
            {"gizmo_drag_active", gizmoDragActive_}, {"terrain_stroke_active", terrainStrokeActive_},
            {"asset_drop_pending", creatorAssetDropPending_}},
            "Studio/src/StudioLiveDiagnostics.cpp");
        diagnosticService_.SetState("input", {{"applicable", levelEditor}, {"gui_focus", GetGUI().HasFocus()},
            {"pointer_over_viewport", levelEditor && IsPointerOverViewport(wi::input::GetPointer())},
            {"fly_camera_active", flyCameraActive_}, {"snapshot_elapsed_ms", now}});
        diagnosticService_.SetState("vegetation", CaptureVegetationDiagnostics());
        const auto& play = testLevelRuntime_.LastResult();
        diagnosticService_.Observe("test_level", {{"active", testLevelRuntime_.IsActive()}, {"ready", play.ready},
            {"state_code", static_cast<std::uint64_t>(play.state)}, {"message", play.message},
            {"warning", play.warning}, {"child_pid", static_cast<std::uint64_t>(testLevelRuntime_.ProcessId())}},
            "Studio/src/TestLevelRuntimeProcess.cpp");

        // The drawer renderer performs its own wrapping and line advance. Feed it
        // one logical stream rather than embedded newlines so Wicked does not draw
        // multiple internal font lines on top of the next wrapped drawer row.
        // Full structured diagnostics remain available unchanged on /snapshot.
        std::string text = diagnosticService_.SummaryText();
        std::replace(text.begin(), text.end(), '\n', ' ');
        const auto peer = diagnosticService_.ReadPeerSummary();
        if (peer.empty())
        {
            text += " // RUNTIME // endpoint unavailable";
        }
        else
        {
            std::string peerText = peer;
            std::replace(peerText.begin(), peerText.end(), '\n', ' ');
            text += " // RUNTIME // " + peerText;
        }
        studioChrome_.SetDiagnosticText(std::move(text));
    }
}
