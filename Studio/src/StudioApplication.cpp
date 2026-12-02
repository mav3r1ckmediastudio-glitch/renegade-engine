#include "renegade/bridge/RetargetJointKey.h"
#include "renegade/bridge/GroundPaint.h"
#include <cfloat>
#include <cstring>
#include "renegade/bridge/TestLevelLaunchTiming.h"
#include "EditorOverlayProjection.h"
#include "RiverbedProgressWindow.h"
#include "TestGameProgressWindow.h"
#include <wiProfiler.h>
#include "../../EngineBridge/src/PlaceableWaterfallAuthoring.h"
#include <sstream>
#include "shaders/ShaderInterop_Renderer.h"
#include "DiagnosticInputFrame.h"
#include "StudioApplication.h"
#include "WeaponEditor/WeaponWorkspace.h"
#include "renegade/bridge/MatchingRigAnimationService.h"
#include "StudioTheme.h"
#include "MarkerIconOverlay.h"
#include "CreatorAssetFrameBoundary.h"
#include "renegade/bridge/ScreenLibraryService.h"
#include "renegade/bridge/ScriptLibraryService.h"
#include "renegade/bridge/DependencyService.h"
#include <deque>
#include <future>
#include "PlayerStartFrameCache.h"
#include "TerrainInspectorEntity.h"
#include "../../Tools/night_sky/CloudStudioReplay.h"
#include "RiverNodeWidthGizmoAxis.h"
#include "renegade/bridge/CompoundColliderService.h"
#include "renegade/bridge/RiverWaterwayService.h"
#include "RenegadeLivingPresenceLaunch.h"
#include "renegade/bridge/PlayerPrefabService.h"
#include "renegade/bridge/RiverSplineService.h"
#include "renegade/bridge/RiverTerrainLayerService.h"
#include "renegade/bridge/RiverbedMaterialService.h"
#include "renegade/bridge/SpecialistComponentService.h"
#ifdef _WIN32
#include <Windows.h>
#include <commdlg.h>
#pragma comment(lib,"comdlg32.lib")
#endif
#include <cctype>
#include "StudioUserPreferences.h"

#include "renegade/bridge/TestLevelSnapshotService.h"
#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/InventoryScreenAssignmentService.h"
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include "renegade/bridge/ModelImportCommitService.h"
#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/StockVehiclePrefab.h"
#include "StockUiGraphicPicker.h"
#include "renegade/bridge/CreatorTextureWorkflowService.h"
#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/FlowService.h"
#include "renegade/bridge/FlightVehicleService.h"
#include "renegade/bridge/HumanoidRetargetService.h"
#include "renegade/bridge/ModelImporterFailureAdapter.h"
#include <ModelImporter.h>
#include "Utility/stb_image.h"
#include "renegade/bridge/AnimationService.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cfloat>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <set>
#include <utility>

namespace
{
    namespace fs = std::filesystem;
    std::unique_ptr<renegade::studio::TestGameProgressWindow> testGameProgress;
    // Share read-only resolution within a rendered frame. Authoring commands
    // and scene replacement invalidate immediately; live drag transforms are
    // always refreshed rather than cached with the marker lookup.
    renegade::bridge::PlayerStartResult ResolveStudioPlayerStart(
        const wi::scene::Scene& scene,uint64_t sceneRevision,uint64_t commandRevision)
    {
        const auto* device=wi::graphics::GetDevice();
        if(!device)return renegade::bridge::ResolvePlayerStart(scene);
        static thread_local renegade::studio::PlayerStartFrameCache cache;
        return cache.Resolve(scene,device->GetFrameCount(),sceneRevision,commandRevision);
    }

    std::string SuggestImportedCharacterAction(std::string name)
    {
        const auto marker = name.find_last_of('@');
        if (marker != std::string::npos) name.erase(0, marker + 1);
        std::string key;
        for (const unsigned char ch : name) if (std::isalnum(ch)) key += char(std::tolower(ch));
        if (key.rfind("thirdperson", 0) == 0) key.erase(0, 11);
        if (key == "idle" || key == "idleunarmed") return "Idle";
        if (key == "walk" || key == "walkforward" || key == "walkforwardunarmed") return "Walk";
        if (key == "run" || key == "runforward" || key == "runforwardunarmed") return "Run";
        if (key.rfind("attack", 0) == 0) return "Attack";
        if (key == "death" || key == "reload" || key == "hit") {
            key.front() = char(std::toupper(static_cast<unsigned char>(key.front())));
            return key;
        }
        return "Unassigned";
    }

    std::string CharacterIdleHint(const std::vector<std::string>& actions)
    {
        return std::find(actions.begin(),actions.end(),"Idle")==actions.end()
            ? "Add or assign an Idle clip for playback while standing in Test Game."
            : "Idle assigned for Test Game.";
    }

    constexpr std::uint8_t SelectionStencilReference = 0x0F;
    constexpr wi::Color HologramIdle = renegade::studio::theme::Idle;
    constexpr wi::Color HologramFocus = renegade::studio::theme::Focus;
    constexpr wi::Color HologramActive = renegade::studio::theme::Active;
    constexpr wi::Color HologramText = renegade::studio::theme::Text;
    constexpr wi::Color HologramMuted = renegade::studio::theme::Muted;
    constexpr wi::Color HologramBorder = renegade::studio::theme::Border;
    constexpr wi::Color HologramPanel = renegade::studio::theme::Panel;
    constexpr wi::Color HologramSelected = renegade::studio::theme::Selected;
    constexpr wi::Color HubBackground = wi::Color(4, 7, 10, 255);
    constexpr wi::Color HubSurface = wi::Color(8, 14, 18, 255);
    constexpr wi::Color HubSurfaceRaised = wi::Color(11, 20, 25, 255);
    constexpr wi::Color HubBorder = wi::Color(28, 68, 82, 255);
    constexpr wi::Color HubCyan = wi::Color(92, 208, 236, 255);
    constexpr wi::Color HubOrange = wi::Color(222, 91, 29, 255);
    constexpr wi::Color HubMuted = wi::Color(139, 158, 166, 255);
    constexpr wi::Color HubSelected = wi::Color(13, 35, 43, 255);
    constexpr wi::Color WarningAmber = wi::Color(255, 150, 40, 255);
    constexpr int LayoutPreferenceBits = 10;

    XMFLOAT4 RotationFromTo(
        const XMFLOAT3& source,
        const XMFLOAT3& target) noexcept
    {
        const XMVECTOR sourceVector = XMLoadFloat3(&source);
        const XMVECTOR targetVector = XMLoadFloat3(&target);
        if (XMVectorGetX(XMVector3LengthSq(sourceVector)) < 0.0001f ||
            XMVectorGetX(XMVector3LengthSq(targetVector)) < 0.0001f)
        {
            return XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f);
        }
        const XMVECTOR from = XMVector3Normalize(sourceVector);
        const XMVECTOR to = XMVector3Normalize(targetVector);
        const float dot = XMVectorGetX(XMVector3Dot(from, to));
        if (dot >= 0.9999f)
        {
            return XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f);
        }
        if (dot <= -0.9999f)
        {
            XMVECTOR axis = XMVector3Cross(from, XMVectorSet(1, 0, 0, 0));
            if (XMVectorGetX(XMVector3LengthSq(axis)) < 0.0001f)
            {
                axis = XMVector3Cross(from, XMVectorSet(0, 0, 1, 0));
            }
            XMFLOAT4 rotation;
            XMStoreFloat4(
                &rotation,
                XMQuaternionRotationAxis(XMVector3Normalize(axis), XM_PI));
            return rotation;
        }

        const XMVECTOR axis = XMVector3Cross(from, to);
        XMFLOAT4 rotation;
        XMStoreFloat4(
            &rotation,
            XMQuaternionNormalize(XMVectorSet(
                XMVectorGetX(axis),
                XMVectorGetY(axis),
                XMVectorGetZ(axis),
                1.0f + dot)));
        return rotation;
    }

    void SelectHierarchyObject(renegade::bridge::StudioSession& session,wi::ecs::Entity entity,
        bool toggle,wi::ecs::Entity editing)
    {
        auto& scene=session.Scenes().GetScene();
        const auto root=renegade::bridge::ResolveAssemblySelection(scene,entity,editing);
        // A scene assembly is a deliberate selection boundary. Ordinary model
        // hierarchies retain their existing explicit per-component inspection.
        if(renegade::bridge::IsSceneAssembly(scene,root))entity=root;
        const auto tool=[&](wi::ecs::Entity e) {
            return scene.terrains.Contains(e) ||
                renegade::bridge::RiverTransformNeedsTerrainTransaction(scene,e) ||
                renegade::bridge::placeable_waterfall::WaterfallOwner(scene,e)!=wi::ecs::INVALID_ENTITY;
        };
        if(tool(entity))toggle=false;
        for(auto e:session.Selection().Entities())if(tool(e))toggle=false;
        if(toggle)session.Selection().Toggle(entity);else session.Selection().Select(entity);
    }

    wi::ecs::Entity ResolveReusableSelectionRoot(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity selected) noexcept
    {
        if (selected == wi::ecs::INVALID_ENTITY)
            return wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity current = selected;
        const std::size_t maximumDepth = scene.hierarchy.GetCount() + 1;
        for (std::size_t depth = 0;
            current != wi::ecs::INVALID_ENTITY && depth <= maximumDepth; ++depth)
        {
            const auto* metadata = scene.metadatas.GetComponent(current);
            if (metadata != nullptr && metadata->string_values.has(
                    renegade::bridge::ReusableAssetInstanceIdMetadataKey))
            {
                return current;
            }
            const auto* hierarchy = scene.hierarchy.GetComponent(current);
            if (hierarchy == nullptr || hierarchy->parentID == wi::ecs::INVALID_ENTITY ||
                hierarchy->parentID == current)
            {
                break;
            }
            current = hierarchy->parentID;
        }
        return wi::ecs::INVALID_ENTITY;
    }

    void CollectReusableSelectionObjects(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity root,
        std::vector<wi::ecs::Entity>& objects)
    {
        objects.clear();
        if (root == wi::ecs::INVALID_ENTITY)
            return;
        for (std::size_t index = 0; index < scene.objects.GetCount(); ++index)
        {
            const wi::ecs::Entity entity = scene.objects.GetEntity(index);
            if (entity == root || scene.Entity_IsDescendant(entity, root))
                objects.push_back(entity);
        }
    }

    const char* PlacementLightName(
        const wi::scene::LightComponent::LightType type) noexcept
    {
        switch (type)
        {
        case wi::scene::LightComponent::SPOT:
            return "SPOT";
        case wi::scene::LightComponent::RECTANGLE:
            return "RECTANGLE";
        case wi::scene::LightComponent::DIRECTIONAL:
            return "DIRECTIONAL";
        case wi::scene::LightComponent::POINT:
        default:
            return "POINT";
        }
    }

    renegade::studio::RenegadeStudioChrome::HierarchyCategory
    ToHierarchyCategory(
        const renegade::bridge::SceneEntityCategory category) noexcept
    {
        using BridgeCategory = renegade::bridge::SceneEntityCategory;
        using ChromeCategory =
            renegade::studio::RenegadeStudioChrome::HierarchyCategory;
        switch (category)
        {
        case BridgeCategory::Lights:
            return ChromeCategory::Lights;
        case BridgeCategory::Models:
            return ChromeCategory::Models;
        case BridgeCategory::Characters:
            return ChromeCategory::Characters;
        case BridgeCategory::Cameras:
            return ChromeCategory::Cameras;
        case BridgeCategory::Terrain:
            return ChromeCategory::Terrain;
        case BridgeCategory::Effects:
            return ChromeCategory::Effects;
        case BridgeCategory::Audio:
            return ChromeCategory::Audio;
        case BridgeCategory::Other:
        default:
            return ChromeCategory::Other;
        }
    }

    void DrawEditorLine(
        const XMFLOAT2& start,
        const XMFLOAT2& end,
        const XMFLOAT4& color)
    {
        wi::renderer::RenderableLine2D line;
        line.start = start;
        line.end = end;
        line.color_start = color;
        line.color_end = color;
        wi::renderer::DrawLine(line);
    }

    int ReadLayoutPreference(
        const renegade::bridge::ProjectService& projects,
        const std::string& key,
        const int fallback)
    {
        int value = 0;
        for (int bit = 0; bit < LayoutPreferenceBits; ++bit)
        {
            if (projects.GetEditorPreference(
                    key + "_bit_" + std::to_string(bit),
                    false))
            {
                value |= 1 << bit;
            }
        }
        return value > 0 ? value : fallback;
    }

    void WriteLayoutPreference(
        renegade::bridge::ProjectService& projects,
        const std::string& key,
        const int value)
    {
        for (int bit = 0; bit < LayoutPreferenceBits; ++bit)
        {
            projects.SetEditorPreference(
                key + "_bit_" + std::to_string(bit),
                (value & (1 << bit)) != 0);
        }
    }

    // Keep the temporary preview beyond the normal camera's 1000 m far plane
    // so the authored level remains invisible, but do not push it to 100 km.
    // At Y=100000 a 32-bit transform has roughly 7.8 mm granularity, which
    // visibly quantizes detailed character geometry and normals even though
    // the source mesh is intact. Y=2048 keeps sub-millimetre precision while
    // retaining render isolation from the authored scene at the origin.
    }

namespace
{
    using StockCompletion = std::function<void()>;
    using StockPreparation = std::function<StockCompletion()>;
    std::deque<StockPreparation> pendingStockPreparations;
    std::future<StockCompletion> stockPreparation;
    struct EditableExampleResult
    {
        std::string descriptor;
        std::string projectId;
        std::string error;
    };
    std::future<EditableExampleResult> pendingHubExample;
    renegade::studio::detail::CreatorAssetFrameMutation stockCommit;

    void TickStockPreparations()
    {
        if (stockCommit.IsPending()) return;
        if (stockPreparation.valid())
        {
            if (stockPreparation.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            auto complete = stockPreparation.get();
            stockCommit = renegade::studio::detail::QueueCreatorAssetFrameMutation(
                [complete = std::move(complete)](uint64_t){ complete(); });
            return;
        }
        if (pendingStockPreparations.empty()) return;
        stockPreparation = std::async(std::launch::async, std::move(pendingStockPreparations.front()));
        pendingStockPreparations.pop_front();
    }
}

namespace renegade::studio
{
    #include "ImportMaterials.inc"
    struct StudioRenderPath::ProjectLoadOperation
    {
        std::string descriptorPath;
        std::string startupScenePath;
        bridge::ProjectMetadata project;
        bridge::PreparedSceneOpen preparedScene;
        bridge::MaterialTextureRestoreResult textureRestore;
        bool storyFlowNative = false;
        std::string error;
    };

    void StudioRenderPath::BindSession(bridge::StudioSession& session) noexcept
    {
        session_ = &session;
        scene = &session.Scenes().GetScene();
    }

    void StudioRenderPath::SetExitRequestHandler(std::function<void()> handler)
    {
        exitRequestHandler_ = std::move(handler);
    }

    void StudioRenderPath::RequestExit()
    {
        if (exitRequestPending_ ||
            (projectLoadingOverlay_.IsBlocking() &&
             projectLoadingOverlay_.CurrentPhase() != RenegadeProjectLoadingOverlay::Phase::Failed))
        {
            return;
        }
        if (session_ == nullptr)
        {
            if (exitRequestHandler_)
                exitRequestHandler_();
            return;
        }

        // A save can defer for transient preview cleanup or the Save As dialog.
        // Repeated X clicks must not create overlapping confirmation loops.
        exitRequestPending_ = true;
        RequestSceneReplacement(
            [this]()
            {
                exitRequestPending_ = false;
                if (exitRequestHandler_)
                    exitRequestHandler_();
            },
            [this]() { exitRequestPending_ = false; });
    }



    void StudioRenderPath::BindDiagnostics(
        wi::Application::InfoDisplayer& diagnostics) noexcept
    {
        diagnostics_ = &diagnostics;
        InitializeLiveDiagnostics();
    }

    void StudioRenderPath::Load()
    {
        setSSREnabled(false);
        setReflectionsEnabled(true);

        // Ambient occlusion grounds the deck props against the terrain, and
        // volumetric lights are what make the scene's fog react to lighting
        // instead of reading as a flat screen-space overlay.
        setAO(AO::AO_MSAO);
        setAOPower(1.4f);
        setVolumeLightsEnabled(true);

        // Gate 5 owns image-quality state per Level. Apply the persisted
        // state before RenderPath3D::Load() so the first rendered frame cannot
        // inherit arbitrary settings from the previous editor scene.
        SyncRenderSettingsFromScene(false);

        // Renegade draws its own grid. Wicked's stock helper is a fixed 20x20
        // unit line list whose adaptive path is gated behind gridHelper2D -
        // which rotates the grid into the vertical plane - and whose axis line
        // colours are hardcoded. It stays off permanently.
        wi::renderer::SetToDrawGridHelper(false);
        LoadGridResources();
        LoadPlayerMarkerResources();

        // The generated Proving Ground is composed around the world origin so
        // that it shares the grid helper's footprint.
        const XMVECTOR eye = XMVectorSet(13.0f, 7.6f, -16.5f, 1.0f);
        const XMVECTOR at = XMVectorSet(0.0f, 1.8f, 0.0f, 1.0f);
        const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        const XMMATRIX view = XMMatrixLookAtLH(eye, at, up);
        editorCameraTransform_.ClearTransform();
        editorCameraTransform_.MatrixTransform(
            XMMatrixInverse(nullptr, view));
        editorCameraTransform_.UpdateTransform();
        camera->TransformCamera(editorCameraTransform_);
        camera->UpdateCamera();

        CreateWorkspaceShell();
        CreateProjectHub();
        ApplyRenegadeTheme();

        gizmo_.translate_snap = 0.1f;
        gizmo_.rotate_snap = 15.0f / 180.0f * XM_PI;
        gizmo_.scale_snap = 0.1f;

        // Translator sizes itself as distance-to-camera * 0.05 * tool_scale,
        // so tool_scale is a direct screen-space multiplier. The default of
        // 1.0 dominated the viewport. Thinner arms and slightly reduced
        // opacity match the restrained-glow direction; negative axes are
        // darkened hard so the gizmo reads as a projected instrument rather
        // than a solid object.
        gizmo_.tool_scale = 0.60f;
        gizmo_.tool_thickness = 0.70f;
        gizmo_.tool_opacity = 0.85f;
        gizmo_.tool_darken_negative_axes = 0.35f;

        SetTransformTool(TransformTool::Translate);

        // Restore the creator's saved grid preference. This is Renegade's
        // first persisted editor preference; camera speed and layout should
        // follow the same route rather than inventing a second one.
        if (session_ != nullptr)
        {
            gridVisible_ =
                session_->Projects().GetEditorPreference("grid_visible", true);
        }
        gridToggleButton_.SetText(gridVisible_ ? "GRID ON" : "GRID OFF");
        studioChrome_.SetGridVisible(gridVisible_);

        if (session_ != nullptr)
        {
            for (int index = 0; index < 4; ++index)
            {
                if (session_->Projects().GetEditorPreference(
                        "drawer_tab_" + std::to_string(index),
                        index == 0))
                {
                    lastDrawerTab_ = index;
                    break;
                }
            }
            const bool drawerOpen =
                session_->Projects().GetEditorPreference(
                    "drawer_open",
                    false);
            studioChrome_.SetActiveBottomTab(
                drawerOpen ? lastDrawerTab_ : -1);

            auto& projects = session_->Projects();
            if (projects.GetEditorPreference(
                    "workspace_layout_saved",
                    false))
            {
                studioChrome_.SetPanelSizes(
                    static_cast<float>(ReadLayoutPreference(
                        projects,
                        "hierarchy_width",
                        static_cast<int>(studioChrome_.HierarchyWidth()))),
                    static_cast<float>(ReadLayoutPreference(
                        projects,
                        "inspector_width",
                        static_cast<int>(studioChrome_.InspectorWidth()))),
                    static_cast<float>(ReadLayoutPreference(
                        projects,
                        "drawer_height",
                        static_cast<int>(studioChrome_.DrawerHeight()))));
            }
        }

        if (session_ != nullptr)
            assistantDock_.SetOpen(false); // V1 Living Core replaces legacy face dock.
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        RefreshProjectHub();
        RefreshAssetBrowser();
        SetProjectHubVisible(true);

        RenderPath3D::Load();
        // Explicit isolated owner-test copy; never redirects ordinary launches.
        if(const char* diagnosticProject=std::getenv("RENEGADE_G4_STUDIO_TEST_PROJECT"))
            if(session_ && std::filesystem::is_regular_file(diagnosticProject))
                OpenProjectDescriptor(diagnosticProject);
        // Explicit local QA launch: only the separately generated preview project.
        if ((wi::arguments::HasArgument("cloud-formation-preview") ||
             wi::arguments::HasArgument("cloud-formation-boundary-preview") ||
             wi::arguments::HasArgument("cloud-body-preview") ||
             wi::arguments::HasArgument("cloud-motion-preview") ||
             wi::arguments::HasArgument("g2-lunar-locality-review") ||
             wi::arguments::HasArgument("g2-upper-moonlight-review") ||
             wi::arguments::HasArgument("g2-final-moonlight-review") ||
             wi::arguments::HasArgument("g3-weather-preview") ||
             wi::arguments::HasArgument("g3-weather-lua-review") ||
             wi::arguments::HasArgument("cloud-body-studio-test")) && session_)
        {
            const auto preview=std::filesystem::absolute(
                wi::arguments::HasArgument("g3-weather-lua-review") ?
                "../../../g3-weather-lua-review/Gate3WeatherLuaReview.renegade" :
                wi::arguments::HasArgument("g3-weather-preview") ?
                "../../../g3-weather-preview/Gate3WeatherPreview.renegade" :
                wi::arguments::HasArgument("g2-final-moonlight-review") ?
                "../../../g2-final-moonlight-review/Gate2FinalMoonlightReview.renegade" :
                wi::arguments::HasArgument("g2-upper-moonlight-review") ?
                "../../../g2-upper-moonlight-review/Gate2UpperMoonlightReview.renegade" :
                wi::arguments::HasArgument("g2-lunar-locality-review") ?
                "../../../g2-moonlit-locality-review/Gate2MoonlitLocalityReview.renegade" :
                wi::arguments::HasArgument("cloud-body-studio-test") ?
                "../../../cloud-body-studio-test/CloudBodyStudioTest.renegade" :
                wi::arguments::HasArgument("cloud-motion-preview") ?
                "../../../cloud-body-motion-preview/CloudBodyMotionPreview.renegade" :
                wi::arguments::HasArgument("cloud-body-preview") ?
                "../../../cloud-body-studio-preview/CloudBodyStudioPreview.renegade" :
                wi::arguments::HasArgument("cloud-formation-boundary-preview") ?
                "../../../cloud-formations-boundary-preview/CloudFormationBoundaryPreview.renegade" :
                "../../../cloud-formations-preview/CloudFormationPreview.renegade");
            if(std::filesystem::is_regular_file(preview))
                OpenProjectDescriptor(preview.generic_string());
        }
    }

    void StudioRenderPath::LoadGridResources()
    {
        auto* device = wi::graphics::GetDevice();
        if (device == nullptr)
        {
            return;
        }

        // Renegade owns these shaders, so they are not in Wicked's shader dump
        // and must be compiled from source shipped beside the executable. This
        // is the same approach Wicked's own Example_ImGui sample uses: point
        // the shader source path at the working directory just long enough to
        // resolve them, then restore it so Wicked's own shaders are unaffected.
        const std::string previousSourcePath =
            wi::renderer::GetShaderSourcePath();
        wi::renderer::SetShaderSourcePath(
            wi::helper::GetCurrentPath() + "/Content/shaders/");

        const bool vertexLoaded = wi::renderer::LoadShader(
            wi::graphics::ShaderStage::VS,
            gridVertexShader_,
            "RenegadeGridVS.cso");
        const bool pixelLoaded = wi::renderer::LoadShader(
            wi::graphics::ShaderStage::PS,
            gridPixelShader_,
            "RenegadeGridPS.cso");

        wi::renderer::SetShaderSourcePath(previousSourcePath);

        if (!vertexLoaded || !pixelLoaded ||
            !gridVertexShader_.IsValid() || !gridPixelShader_.IsValid())
        {
            // A missing grid is a visual downgrade, not a failure worth
            // taking the editor down for. Everything downstream checks
            // gridPipeline_ before drawing.
            wi::backlog::post(
                "Renegade: the editor grid shaders could not be loaded. "
                "The viewport will render without a grid.",
                wi::backlog::LogLevel::Warning);
            return;
        }

        wi::graphics::PipelineStateDesc description;
        description.vs = &gridVertexShader_;
        description.ps = &gridPixelShader_;
        description.rs = wi::renderer::GetRasterizerState(
            wi::enums::RSTYPE_DOUBLESIDED);
        // Depth read with no write. The pixel shader writes SV_Depth from the
        // ground intersection, so the hardware test occludes the grid behind
        // scene geometry without this pass ever sampling the depth buffer.
        description.dss = wi::renderer::GetDepthStencilState(
            wi::enums::DSSTYPE_DEPTHREAD);
        description.bs = wi::renderer::GetBlendState(
            wi::enums::BSTYPE_PREMULTIPLIED);
        description.pt = wi::graphics::PrimitiveTopology::TRIANGLELIST;

        if (!device->CreatePipelineState(&description, &gridPipeline_))
        {
            wi::backlog::post(
                "Renegade: the editor grid pipeline could not be created. "
                "The viewport will render without a grid.",
                wi::backlog::LogLevel::Warning);
        }
    }

    void StudioRenderPath::DrawEditorGrid(
        const wi::graphics::CommandList cmd) const
    {
        if (!gridVisible_ || projectHubVisible_ ||
            !gridPipeline_.IsValid() || camera == nullptr)
        {
            return;
        }

        auto* device = wi::graphics::GetDevice();
        device->EventBegin("Renegade Editor Grid", cmd);

        const XMMATRIX viewProjection = camera->GetViewProjection();

        GridConstants constants = {};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4x4(
            &constants.inverseViewProjection,
            XMMatrixInverse(nullptr, viewProjection));
        // w is the grid plane height. Y=0 is Renegade's creator-facing
        // world reference plane; keep only the 2 cm reverse-Z/depth epsilon.
        constexpr float gridPlaneHeight = 0.02f;
        constants.cameraPosition = XMFLOAT4(
            camera->Eye.x,
            camera->Eye.y,
            camera->Eye.z,
            gridPlaneHeight);

        // The authored editor uses ice-blue interaction lines.
        constants.minorColor = XMFLOAT4(0.36f, 0.84f, 1.0f, 0.28f);
        constants.majorColor = XMFLOAT4(0.46f, 0.90f, 1.0f, 0.50f);
        constants.axisColorX = XMFLOAT4(1.00f, 0.42f, 0.06f, 0.70f);
        constants.axisColorZ = XMFLOAT4(0.30f, 0.78f, 1.00f, 0.70f);

        // Fade start/end, base spacing, master opacity. The fade window keeps
        // the horizon from turning into an aliased smear.
        constants.params = XMFLOAT4(60.0f, 320.0f, 1.0f, 1.0f);

        device->BindPipelineState(&gridPipeline_, cmd);
        device->BindDynamicConstantBuffer(constants, 0, cmd);
        device->Draw(3, 0, cmd);

        device->EventEnd(cmd);
    }

    void StudioRenderPath::RenderTransparents(
        const wi::graphics::CommandList cmd) const
    {
        RenderWaterfallTransparents(cmd);
        if (projectHubVisible_ || camera == nullptr ||
            (!gridPipeline_.IsValid() && !playerMarkerPipeline_.IsValid())) return;

        // Wicked ends every render pass before RenderTransparents() returns.
        // Open an explicit pass over the main colour and depth attachments so
        // the grid is valid on both DX12 and Vulkan. Match Wicked's own
        // transparent-pass attachment setup, including an MSAA resolve.
        auto* device = wi::graphics::GetDevice();
        wi::graphics::RenderPassImage attachments[3] = {};
        std::uint32_t attachmentCount = 0;
        attachments[attachmentCount++] =
            wi::graphics::RenderPassImage::RenderTarget(
                &rtMain_render,
                wi::graphics::RenderPassImage::LoadOp::LOAD);
        if (getMSAASampleCount() > 1)
        {
            attachments[attachmentCount++] =
                wi::graphics::RenderPassImage::Resolve(&rtMain);
        }
        attachments[attachmentCount++] =
            wi::graphics::RenderPassImage::DepthStencil(
                &depthBuffer_Main,
                wi::graphics::RenderPassImage::LoadOp::LOAD,
                wi::graphics::RenderPassImage::StoreOp::STORE,
                wi::graphics::ResourceState::DEPTHSTENCIL,
                wi::graphics::ResourceState::DEPTHSTENCIL,
                wi::graphics::ResourceState::DEPTHSTENCIL);

        device->RenderPassBegin(attachments, attachmentCount, cmd);

        wi::graphics::Viewport viewport;
        viewport.width =
            static_cast<float>(depthBuffer_Main.GetDesc().width);
        viewport.height =
            static_cast<float>(depthBuffer_Main.GetDesc().height);
        viewport.min_depth = 0.0f;
        viewport.max_depth = 1.0f;
        device->BindViewports(1, &viewport, cmd);

        const wi::graphics::Rect scissor = GetScissorInternalResolution();
        device->BindScissorRects(1, &scissor, cmd);

        DrawEditorGrid(cmd);
        DrawPlayerStartMarkers(cmd);
        device->RenderPassEnd(cmd);
    }

    void StudioRenderPath::LoadPlayerMarkerResources()
    {
        auto* device = wi::graphics::GetDevice();
        if (!device) return;
        wi::graphics::PipelineStateDesc desc;
        desc.vs = wi::renderer::GetShader(wi::enums::VSTYPE_VERTEXCOLOR);
        desc.ps = wi::renderer::GetShader(wi::enums::PSTYPE_VERTEXCOLOR);
        desc.il = wi::renderer::GetInputLayout(wi::enums::ILTYPE_VERTEXCOLOR);
        desc.dss = wi::renderer::GetDepthStencilState(wi::enums::DSSTYPE_DEFAULT);
        desc.rs = wi::renderer::GetRasterizerState(wi::enums::RSTYPE_DOUBLESIDED);
        desc.bs = wi::renderer::GetBlendState(wi::enums::BSTYPE_OPAQUE);
        desc.pt = wi::graphics::PrimitiveTopology::TRIANGLELIST;
        if (!device->CreatePipelineState(&desc, &playerMarkerPipeline_))
            wi::backlog::post("Renegade: Player Start marker geometry unavailable.",
                wi::backlog::LogLevel::Warning);
    }

    void StudioRenderPath::DrawPlayerStartMarkers(wi::graphics::CommandList cmd) const
    {
        if (!playerMarkerPipeline_.IsValid() || !session_ || !camera ||
            projectHubVisible_ || testLevelRuntime_.IsActive() ||
            assemblyPanel_.IsVisible() || handGripPanel_.IsVisible() ||
            modelImportPanel_.IsVisible() || projectileCreatePanel_.IsVisible() || launchSocketPanel_.IsVisible()) return;
        const auto& scene = session_->Scenes().GetScene();
        const auto start = ResolveStudioPlayerStart(scene,session_->Scenes().Revision(),session_->Commands().Revision());
        if (start.resolution != bridge::PlayerStartResolution::Success ||
            !session_->Scenes().IsHierarchyVisible(start.start.entity)) return;
        const auto settings = bridge::SanitizePlayerControllerSettings(start.start.settings);
        const bool selected = session_->Selection().SelectedEntity() == start.start.entity;
        const float yaw = wi::math::QuaternionToRollPitchYaw(start.start.transform.rotation).y;
        const auto feet = start.start.transform.translation;
        const float eye = settings.eyeHeight;
        const XMFLOAT4 accent = selected ? XMFLOAT4(1.0f,0.43f,0.10f,1)
            : XMFLOAT4(0.18f,0.77f,0.95f,1);
        struct Vertex { XMFLOAT4 position; XMFLOAT4 color; };
        std::vector<Vertex> vertices;
        vertices.reserve(5000);
        const auto triangle = [&](const XMFLOAT3& a, const XMFLOAT3& b,
            const XMFLOAT3& c, const XMFLOAT4& color)
        {
            const auto normal = XMVector3Normalize(XMVector3Cross(
                XMLoadFloat3(&b)-XMLoadFloat3(&a), XMLoadFloat3(&c)-XMLoadFloat3(&a)));
            const auto worldNormal = XMVector3TransformNormal(normal, XMMatrixRotationY(yaw));
            const auto light = XMVector3Normalize(XMVectorSet(-0.45f,0.8f,-0.35f,0));
            const float shade = 0.45f + 0.50f * std::abs(XMVectorGetX(XMVector3Dot(worldNormal,light)));
            const XMFLOAT4 shaded(color.x*shade,color.y*shade,color.z*shade,1);
            for (const auto& p : {a,b,c})
                vertices.push_back({XMFLOAT4(p.x,p.y,p.z,1),shaded});
        };
        const auto quad = [&](const XMFLOAT3& a,const XMFLOAT3& b,
            const XMFLOAT3& c,const XMFLOAT3& d,const XMFLOAT4& color)
        { triangle(a,b,c,color); triangle(a,c,d,color); };
        const auto box = [&](float cx,float cy,float cz,float hx,float hy,float hz,
            float bevel,const XMFLOAT4& color)
        {
            // Chamfered body: four eight-sided perimeter rings, not a debug box.
            std::array<std::array<XMFLOAT3,8>,4> rings;
            for (int ring=0; ring<4; ++ring)
            {
                const bool end = ring==0 || ring==3;
                const float x=hx-(end?bevel:0), y=hy-(end?bevel:0);
                const float cut=std::min(bevel,std::min(x,y)*0.4f);
                const float z=cz + (ring<2?-1:1)*(hz-(end?0:bevel));
                rings[ring] = {XMFLOAT3(cx-x+cut,cy-y,z),XMFLOAT3(cx+x-cut,cy-y,z),
                    XMFLOAT3(cx+x,cy-y+cut,z),XMFLOAT3(cx+x,cy+y-cut,z),
                    XMFLOAT3(cx+x-cut,cy+y,z),XMFLOAT3(cx-x+cut,cy+y,z),
                    XMFLOAT3(cx-x,cy+y-cut,z),XMFLOAT3(cx-x,cy-y+cut,z)};
            }
            for (int ring=0;ring<3;++ring)
                for (int i=0;i<8;++i)
                    quad(rings[ring][i],rings[ring][(i+1)%8],rings[ring+1][(i+1)%8],rings[ring+1][i],color);
            for (int cap : {0,3})
                for (int i=0;i<8;++i)
                    triangle(XMFLOAT3(cx,cy,rings[cap][0].z),rings[cap][i],rings[cap][(i+1)%8],color);
        };
        const auto cylinder = [&](float cx,float cy,float z0,float z1,float radius,
            const XMFLOAT4& color)
        {
            constexpr int segments=48;
            for (int i=0;i<segments;++i)
            {
                const float a=i*XM_2PI/segments,b=(i+1)*XM_2PI/segments;
                const XMFLOAT3 p(cx+radius*std::cos(a),cy+radius*std::sin(a),z0);
                const XMFLOAT3 q(cx+radius*std::cos(b),cy+radius*std::sin(b),z0);
                const XMFLOAT3 u(p.x,p.y,z1),v(q.x,q.y,z1);
                quad(p,q,v,u,color);
                triangle(XMFLOAT3(cx,cy,z0),q,p,color);
                triangle(XMFLOAT3(cx,cy,z1),u,v,color);
            }
        };
        // A recognisable camera housing, rubber grip, viewfinder and stepped lens.
        const XMFLOAT4 body(0.27f,0.33f,0.39f,1), rubber(0.10f,0.13f,0.16f,1);
        const XMFLOAT4 metal(0.55f,0.62f,0.69f,1), glass(0.08f,0.43f,0.62f,1);
        box(0,eye,-0.07f,0.24f,0.16f,0.12f,0.025f,body);
        box(0.205f,eye,-0.03f,0.065f,0.17f,0.14f,0.018f,rubber);
        box(-0.04f,eye+0.19f,-0.06f,0.09f,0.055f,0.07f,0.018f,body);
        box(-0.07f,eye,-0.195f,0.13f,0.095f,0.008f,0.004f,metal);
        box(-0.07f,eye,-0.205f,0.115f,0.080f,0.003f,0.002f,glass);
        box(-0.18f,eye+0.12f,0.057f,0.020f,0.015f,0.005f,0.003f,XMFLOAT4(0.90f,0.12f,0.10f,1));
        cylinder(-0.045f,eye,0.045f,0.085f,0.135f,metal);
        cylinder(-0.045f,eye,0.085f,0.20f,0.115f,rubber);
        cylinder(-0.045f,eye,0.20f,0.225f,0.125f,accent);
        cylinder(-0.045f,eye,0.225f,0.245f,0.110f,metal);
        cylinder(-0.045f,eye,0.246f,0.249f,0.094f,glass);
        // Raised arrow with a broad head and a solid shaft.
        const float base=settings.capsuleRadius+0.05f,tip=base+1.10f;
        const std::array<XMFLOAT2,7> shape = {XMFLOAT2(-0.075f,base),
            XMFLOAT2(0.075f,base),XMFLOAT2(0.075f,tip-0.40f),
            XMFLOAT2(0.29f,tip-0.40f),XMFLOAT2(0,tip),
            XMFLOAT2(-0.29f,tip-0.40f),XMFLOAT2(-0.075f,tip-0.40f)};
        const XMFLOAT3 top(0,0.12f,tip-0.43f),bottom(0,0.065f,tip-0.43f);
        for (int i=0;i<7;++i)
        {
            const auto& a=shape[i];const auto& b=shape[(i+1)%7];
            const XMFLOAT3 at(a.x,0.12f,a.y),bt(b.x,0.12f,b.y);
            const XMFLOAT3 ab(a.x,0.065f,a.y),bb(b.x,0.065f,b.y);
            triangle(top,at,bt,accent); triangle(bottom,bb,ab,accent);
            quad(ab,bb,bt,at,XMFLOAT4(accent.x*0.60f,accent.y*0.60f,accent.z*0.60f,1));
        }
        auto* device=wi::graphics::GetDevice();
        const auto memory=device->AllocateGPU(vertices.size()*sizeof(Vertex),cmd);
        std::memcpy(memory.data,vertices.data(),vertices.size()*sizeof(Vertex));
        const wi::graphics::GPUBuffer* buffers[]={&memory.buffer};
        const uint32_t strides[]={sizeof(Vertex)};
        const uint64_t offsets[]={memory.offset};
        device->BindVertexBuffers(buffers,0,1,strides,offsets,cmd);
        MiscCB constants={};
        XMStoreFloat4x4(&constants.g_xTransform,XMMatrixRotationY(yaw)*
            XMMatrixTranslation(feet.x,feet.y,feet.z)*camera->GetViewProjection());
        constants.g_xColor=XMFLOAT4(1,1,1,1);
        device->BindPipelineState(&playerMarkerPipeline_,cmd);
        device->BindDynamicConstantBuffer(constants,CBSLOT_RENDERER_MISC,cmd);
        device->Draw(static_cast<uint32_t>(vertices.size()),0,cmd);
    }

    void StudioRenderPath::SetEditorViewMode(int mode)
    {
        if (pathTracePreviewActive_) return;
        // Negative requests restore the saved editor preference without writing
        // or recursively refreshing diagnostics. No scene/runtime state changes.
        const bool restore = mode < 0;
        if (restore)
        {
            mode = 0;
            if (session_ != nullptr)
            {
                auto& prefs = session_->Projects();
                mode = prefs.GetEditorPreference("viewport_wireframe_only", false) ? 1 :
                    (prefs.GetEditorPreference("viewport_wireframe_overlay", false) ? 2 : 0);
            }
        }
        mode = std::clamp(mode, 0, 2);
        wi::renderer::SetWireframeMode(static_cast<wi::renderer::WIREFRAME_MODE>(mode));
        studioChrome_.SetViewportViewMode(mode);
        if (!restore && session_ != nullptr)
        {
            auto& prefs = session_->Projects();
            prefs.SetEditorPreference("viewport_wireframe_only", mode == 1);
            prefs.SetEditorPreference("viewport_wireframe_overlay", mode == 2);
        }
        if (!restore) RefreshGate9DiagnosticsControls();
    }

    void StudioRenderPath::SetGridVisible(const bool visible)
    {
        gridVisible_ = visible;
        gridToggleButton_.SetText(visible ? "GRID ON" : "GRID OFF");
        studioChrome_.SetGridVisible(visible);

        if (session_ != nullptr)
        {
            session_->Projects().SetEditorPreference("grid_visible", visible);
        }
    }

    void StudioRenderPath::DeleteGPUResources()
    {
        selectionOutlineMask_ = {};
        selectionOutlineMaskMsaa_ = {};
        RenderPath3D::DeleteGPUResources();
    }

    void StudioRenderPath::ResizeBuffers()
    {
        if (pathTracePreviewActive_)
        {
            selectionOutlineMask_ = {};
            selectionOutlineMaskMsaa_ = {};
            RenderPath3D_PathTracing::ResizeBuffers();
            return;
        }
        RenderPath3D::ResizeBuffers();

        const auto* depthStencil = GetDepthStencil();
        if (depthStencil == nullptr)
        {
            return;
        }

        auto* device = wi::graphics::GetDevice();
        const XMUINT2 resolution = GetInternalResolution();
        wi::graphics::TextureDesc description;
        description.width = resolution.x;
        description.height = resolution.y;
        description.format = wi::graphics::Format::R8_UNORM;
        description.bind_flags =
            wi::graphics::BindFlag::RENDER_TARGET |
            wi::graphics::BindFlag::SHADER_RESOURCE;

        if (getMSAASampleCount() > 1)
        {
            description.sample_count = getMSAASampleCount();
            description.bind_flags = wi::graphics::BindFlag::RENDER_TARGET;
            if (device->CreateTexture(
                    &description,
                    nullptr,
                    &selectionOutlineMaskMsaa_))
            {
                device->SetName(
                    &selectionOutlineMaskMsaa_,
                    "renegade.selectionOutlineMaskMsaa");
            }
            description.sample_count = 1;
            description.bind_flags =
                wi::graphics::BindFlag::RENDER_TARGET |
                wi::graphics::BindFlag::SHADER_RESOURCE;
        }

        if (device->CreateTexture(
                &description,
                nullptr,
                &selectionOutlineMask_))
        {
            device->SetName(
                &selectionOutlineMask_,
                "renegade.selectionOutlineMask");
        }
    }

    void StudioRenderPath::PreRender()
    {
        if(lightPickerFrameSuspended_) {
            // Private previews stay shaded; restore the scene preference immediately.
            const auto savedMode=wi::renderer::GetWireframeMode();
            wi::renderer::SetWireframeMode(static_cast<wi::renderer::WIREFRAME_MODE>(0));
            if (modelImportPanel_.IsVisible() && modelImportPreview_ && modelImportPreview_->NeedsRender())
                modelImportPreview_->PreRender();
            lightPicker_.PreRenderPreview();particlePicker_.PreRenderPreview();
            wi::renderer::SetWireframeMode(savedMode);
            wi::RenderPath2D::PreRender();
            return;
        }
        lightPicker_.PreRenderPreview();particlePicker_.PreRenderPreview();
        if (testLevelFrameSuspended_ || testLevelRuntime_.IsActive())
        {
            // Runtime owns the live 3D world during Test Level. Keep only the
            // lightweight 2D Studio surface alive so STOP/status remain usable.
            wi::RenderPath2D::PreRender();
            return;
        }
        if (modelImportPanel_.IsVisible() && modelImportCandidate_ && modelImportPreview_ &&
            modelImportPreview_->NeedsRender())
            modelImportPreview_->PreRender();
        if (assemblyPanel_.IsVisible() && assemblyPreview_ && assemblyPreview_->NeedsRender())
            assemblyPreview_->PreRender();
        if (projectileCreatePanel_.IsVisible() && projectilePreview_ && projectilePreview_->NeedsRender())
            projectilePreview_->PreRender();
        if (playerCameraPreviewVisible_ && !playerCameraPreviewCollapsed_ && playerCameraPreview_ && playerCameraPreview_->NeedsRender()) playerCameraPreview_->PreRender();
        if(launchSocketPanel_.IsVisible()&&launchSocketPreview_&&launchSocketPreview_->NeedsRender())
            launchSocketPreview_->PreRender();
        {ScopedCPUProfiling("Studio river underwater");riverUnderwater_.Update(*this);}
        auto riverBindings=riverFlow_.Bind();
        wi::RenderPath3D::PreRender();
    }

    void StudioRenderPath::Render() const
    {
        if(lightPickerFrameSuspended_) {
            // Private previews stay shaded; restore the scene preference immediately.
            const auto savedMode=wi::renderer::GetWireframeMode();
            wi::renderer::SetWireframeMode(static_cast<wi::renderer::WIREFRAME_MODE>(0));
            if (modelImportPanel_.IsVisible() && modelImportPreview_ && modelImportPreview_->NeedsRender())
                modelImportPreview_->Render();
            lightPicker_.RenderPreview();particlePicker_.RenderPreview();
            wi::renderer::SetWireframeMode(savedMode);
            wi::RenderPath2D::Render();
            return;
        }
        if (testLevelFrameSuspended_ || testLevelRuntime_.IsActive())
        {
            wi::RenderPath2D::Render();
            return;
        }
        auto riverBindings=riverFlow_.Bind();
        riverFlow_.Dispatch();
        if (modelImportPanel_.IsVisible() && modelImportCandidate_ && modelImportPreview_ &&
            modelImportPreview_->NeedsRender())
        {
            modelImportPreview_->Render();
            // Retain the rendered texture once ready, until the view rotates.
        }
        lightPicker_.RenderPreview();particlePicker_.RenderPreview();
        if (assemblyPanel_.IsVisible() && assemblyPreview_ && assemblyPreview_->NeedsRender())
            assemblyPreview_->Render();
        if (projectileCreatePanel_.IsVisible() && projectilePreview_ && projectilePreview_->NeedsRender())
            projectilePreview_->Render();
        if (projectileTimingPreview_ && projectileTimingPanel_.IsVisible() && projectileTimingPreview_->NeedsRender())
            projectileTimingPreview_->Render();
        if(launchSocketPanel_.IsVisible()&&launchSocketPreview_&&launchSocketPreview_->NeedsRender())
            launchSocketPreview_->Render();
        if (playerCameraPreviewVisible_ && !playerCameraPreviewCollapsed_ && playerCameraPreview_ && playerCameraPreview_->NeedsRender()) playerCameraPreview_->Render();
        if (pathTracePreviewActive_)
        {
            RenderPath3D_PathTracing::Render();
            return;
        }
        if (cockpitPreviewCamera_ && scene)
        {
            // Renderer-only visibility. GUI callbacks and saves see authored flags.
            std::vector<wi::scene::ObjectComponent*> hidden;
            for (const auto id : cockpitPreviewGlass_)
                if (auto* object = scene->objects.GetComponent(id); object && object->IsRenderable())
                {
                    hidden.push_back(object);
                    object->SetRenderable(false);
                }
            RenderPath3D::Render();
            for (auto* object : hidden) object->SetRenderable(true);
            return;
        }
        RenderPath3D::Render();

        const auto* depthStencil = GetDepthStencil();
        if (projectHubVisible_ ||
            outlinedSelection_ == wi::ecs::INVALID_ENTITY ||
            depthStencil == nullptr ||
            !selectionOutlineMask_.IsValid())
        {
            return;
        }

        auto* device = wi::graphics::GetDevice();
        const auto commandList = device->BeginCommandList();
        device->EventBegin("Renegade Selection Outline Mask", commandList);

        if (selectionOutlineMaskMsaa_.IsValid())
        {
            const wi::graphics::RenderPassImage renderPass[] = {
                wi::graphics::RenderPassImage::RenderTarget(
                    &selectionOutlineMaskMsaa_,
                    wi::graphics::RenderPassImage::LoadOp::CLEAR,
                    wi::graphics::RenderPassImage::StoreOp::DONTCARE),
                wi::graphics::RenderPassImage::Resolve(
                    &selectionOutlineMask_),
                wi::graphics::RenderPassImage::DepthStencil(
                    depthStencil,
                    wi::graphics::RenderPassImage::LoadOp::LOAD,
                    wi::graphics::RenderPassImage::StoreOp::STORE),
            };
            device->RenderPassBegin(
                renderPass,
                arraysize(renderPass),
                commandList);
        }
        else
        {
            const wi::graphics::RenderPassImage renderPass[] = {
                wi::graphics::RenderPassImage::RenderTarget(
                    &selectionOutlineMask_,
                    wi::graphics::RenderPassImage::LoadOp::CLEAR),
                wi::graphics::RenderPassImage::DepthStencil(
                    depthStencil,
                    wi::graphics::RenderPassImage::LoadOp::LOAD,
                    wi::graphics::RenderPassImage::StoreOp::STORE),
            };
            device->RenderPassBegin(
                renderPass,
                arraysize(renderPass),
                commandList);
        }

        wi::graphics::Viewport viewport;
        viewport.width =
            static_cast<float>(selectionOutlineMask_.GetDesc().width);
        viewport.height =
            static_cast<float>(selectionOutlineMask_.GetDesc().height);
        device->BindViewports(1, &viewport, commandList);

        wi::image::Params mask;
        mask.enableFullScreen();
        mask.stencilComp = wi::image::STENCILMODE::STENCILMODE_EQUAL;
        mask.stencilRefMode = wi::image::STENCILREFMODE_USER;
        mask.stencilRef = SelectionStencilReference;
        wi::image::Draw(nullptr, mask, commandList);

        device->RenderPassEnd(commandList);
        device->EventEnd(commandList);
    }

    void StudioRenderPath::CreateWorkspaceShell()
    {
        toolbarPanel_.Create(
            "Renegade Command Bar",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        toolbarPanel_.SetShadowRadius(8.0f);
        GetGUI().AddWidget(&toolbarPanel_);

        workspaceTitle_.Create("Renegade Workspace Title");
        workspaceTitle_.SetText("RENEGADE STUDIO // PROVING GROUND");
        // Size 19 overflowed the 300px slot and clipped mid-word. Fit-text
        // also keeps long project names inside the label rather than running
        // them under the tool buttons.
        workspaceTitle_.font.params.size = 16;
        workspaceTitle_.SetFitTextEnabled(true);
        workspaceTitle_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        toolbarPanel_.AddWidget(&workspaceTitle_);

        const auto createToolButton = [this](
            wi::gui::Button& button,
            const char* name,
            const char* text,
            const char* tooltip,
            const EditorAction action)
        {
            button.Create(name);
            button.SetText(text);
            button.SetTooltip(tooltip);
            button.SetAngularHighlightWidth(4.0f);
            button.OnClick([this, action](const wi::gui::EventArgs&)
            {
                RequestDiagnosticAction(action);
            });
            toolbarPanel_.AddWidget(&button);
        };
        createToolButton(
            translateToolButton_,
            "Translate Tool",
            "MOVE [W]",
            "Translate the selected entity",
            EditorAction::TranslateTool);
        createToolButton(
            rotateToolButton_,
            "Rotate Tool",
            "ROTATE [E]",
            "Rotate the selected entity",
            EditorAction::RotateTool);
        createToolButton(
            scaleToolButton_,
            "Scale Tool",
            "SCALE [R]",
            "Scale the selected entity",
            EditorAction::ScaleTool);

        projectHubButton_.Create("Open Project Hub");
        gridToggleButton_.Create("Grid Toggle");
        gridToggleButton_.SetText("GRID ON");
        gridToggleButton_.SetTooltip(
            "Show or hide the editor grid [G]. The grid is never saved into a "
            "scene.");
        gridToggleButton_.OnClick([this](wi::gui::EventArgs)
        {
            RequestDiagnosticAction(EditorAction::ToggleGrid);
        });
        toolbarPanel_.AddWidget(&gridToggleButton_);

        projectHubButton_.SetText("PROJECTS");
        projectHubButton_.SetTooltip("Return to the Renegade Project Hub");
        projectHubButton_.SetAngularHighlightWidth(4.0f);
        projectHubButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            ReturnToProjectHub();
        });
        toolbarPanel_.AddWidget(&projectHubButton_);

        statusLabel_.Create("Renegade Studio Status");
        statusLabel_.SetSize(XMFLOAT2(720.0f, 22.0f));
        statusLabel_.font.params.size = 14;
        statusLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        toolbarPanel_.AddWidget(&statusLabel_);

        hierarchyPanel_.Create(
            "World Outliner",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        hierarchyPanel_.SetShadowRadius(8.0f);
        GetGUI().AddWidget(&hierarchyPanel_);

        hierarchyLabel_.Create("Scene Hierarchy");
        hierarchyLabel_.SetText("WORLD // HIERARCHY");
        hierarchyLabel_.font.params.size = 16;
        hierarchyLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        hierarchyPanel_.AddWidget(&hierarchyLabel_);

        CreateScenePrefabSavePanel();
        hierarchyTree_.Create("Renegade Hierarchy");
        hierarchyTree_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (session_ == nullptr)
            {
                return;
            }
            SelectHierarchyObject(*session_,static_cast<wi::ecs::Entity>(args.userdata),
                wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
                wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT),
                editingSceneRevision_==session_->Scenes().Revision()?editingAssembly_:wi::ecs::INVALID_ENTITY);
            RefreshHierarchy();
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            studioChrome_.OnSceneSelectionChanged();
            RefreshInspector();
            RefreshStatus();
        });
        hierarchyPanel_.AddWidget(&hierarchyTree_);

        hierarchySearch_.Create("Hierarchy Search");
        hierarchySearch_.SetDescription("");
        hierarchySearch_.SetValue("");
        hierarchySearch_.SetPlaceholder("SEARCH SCENE...");
        hierarchySearch_.SetTooltip("Filter the visible scene hierarchy");
        hierarchySearch_.SetCancelInputEnabled(false);
        hierarchySearch_.OnInput([this](const wi::gui::EventArgs& args)
        {
            studioChrome_.SetHierarchyFilter(args.sValue);
        });
        hierarchySearch_.OnInputAccepted(
            [this](const wi::gui::EventArgs& args)
        {
            studioChrome_.SetHierarchyFilter(args.sValue);
        });
        GetGUI().AddWidget(&hierarchySearch_);

        inspectorPanel_.Create(
            "Inspector",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        inspectorPanel_.SetShadowRadius(0.0f);
        inspectorPanel_.wi::gui::Widget::SetColor(wi::Color::Transparent());
        inspectorPanel_.SetColor(
            HologramPanel,
            wi::gui::WIDGET_ID_WINDOW_BASE);
        GetGUI().AddWidget(&inspectorPanel_);

        inspectorLabel_.Create("Transform Inspector");
        SetInspectorHeading("TRANSFORM // SELECT AN ENTITY");
        inspectorLabel_.font.params.size = 16;
        inspectorLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        inspectorLabel_.SetColor(wi::Color::Transparent());
        inspectorPanel_.AddWidget(&inspectorLabel_);

        const auto createSectionLabel = [this](
            wi::gui::Label& label,
            const char* name,
            const char* text)
        {
            label.Create(name);
            label.SetText(text);
            label.font.params.size = 12;
            label.font.params.color = HologramMuted;
            label.font.params.h_align = wi::font::WIFALIGN_LEFT;
            label.SetColor(wi::Color::Transparent());
            inspectorPanel_.AddWidget(&label);
        };
        createSectionLabel(
            positionLabel_,
            "Position Section",
            "POSITION");
        createSectionLabel(
            rotationLabel_,
            "Rotation Section",
            "ROTATION // DEGREES");
        createSectionLabel(
            scaleLabel_,
            "Scale Section",
            "SCALE");

        const auto createTransformInput = [this](
            wi::gui::TextInputField& input,
            const char* name,
            const char* description,
            const TransformTool tool,
            const int axis)
        {
            input.Create(name);
            input.SetDescription(description);
            input.SetValue(0.0f);
            input.SetSize(XMFLOAT2(90.0f, 28.0f));
            input.OnInputAccepted(
                [this, tool, axis](const wi::gui::EventArgs& args)
            {
                ApplySelectedTransformValue(tool, axis, args.fValue);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createTransformInput(
            translationX_,
            "Translation X",
            "X: ",
            TransformTool::Translate,
            0);
        createTransformInput(
            translationY_,
            "Translation Y",
            "Y: ",
            TransformTool::Translate,
            1);
        createTransformInput(
            translationZ_,
            "Translation Z",
            "Z: ",
            TransformTool::Translate,
            2);
        createTransformInput(
            rotationX_,
            "Rotation X",
            "X: ",
            TransformTool::Rotate,
            0);
        createTransformInput(
            rotationY_,
            "Rotation Y",
            "Y: ",
            TransformTool::Rotate,
            1);
        createTransformInput(
            rotationZ_,
            "Rotation Z",
            "Z: ",
            TransformTool::Rotate,
            2);
        createTransformInput(
            scaleX_,
            "Scale X",
            "X: ",
            TransformTool::Scale,
            0);
        createTransformInput(
            scaleY_,
            "Scale Y",
            "Y: ",
            TransformTool::Scale,
            1);
        createTransformInput(
            scaleZ_,
            "Scale Z",
            "Z: ",
            TransformTool::Scale,
            2);

        createSectionLabel(
            sceneIdentityLabel_,
            "Scene Identity Section",
            "SCENE // IDENTITY");
        sceneNameInput_.Create("Scene Entity Name");
        sceneNameInput_.SetPlaceholder("ENTITY NAME");
        sceneNameInput_.SetTooltip(
            "Creator-facing name. Reusable imported assets rename their stable top-level root, not an internal glTF node.");
        sceneNameInput_.OnInputAccepted([this](const wi::gui::EventArgs& args)
        {
            CommitSelectedSceneName(args.sValue);
        });
        inspectorPanel_.AddWidget(&sceneNameInput_);

        createSectionLabel(
            sceneLayerLabel_,
            "Scene Layer Section",
            "LAYERS // 32-BIT MASK");
        sceneLayerAllButton_.Create("Enable All Scene Layers");
        sceneLayerAllButton_.SetText("ALL");
        sceneLayerAllButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            ApplySelectedLayerMask(~0u);
        });
        inspectorPanel_.AddWidget(&sceneLayerAllButton_);
        sceneLayerNoneButton_.Create("Disable All Scene Layers");
        sceneLayerNoneButton_.SetText("NONE");
        sceneLayerNoneButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            ApplySelectedLayerMask(0u);
        });
        inspectorPanel_.AddWidget(&sceneLayerNoneButton_);
        for (std::uint32_t bit = 0; bit < sceneLayerBits_.size(); ++bit)
        {
            auto& checkbox = sceneLayerBits_[bit];
            // The CheckBox Create() label is creator-visible. Keep it compact
            // so all 32 native layer bits remain readable in the 8-column grid.
            checkbox.Create(std::to_string(bit));
            checkbox.SetTooltip(
                "Wicked layer bit " + std::to_string(bit) +
                ". Reusable assets apply the bit to the stable root and descendant render objects.");
            checkbox.OnClick([this, bit](const wi::gui::EventArgs& args)
            {
                ApplySelectedLayerBit(bit, args.bValue);
            });
            inspectorPanel_.AddWidget(&checkbox);
        }

        createSectionLabel(
            sceneMetadataLabel_,
            "Scene Metadata Section",
            "METADATA // PRESET");
        sceneMetadataPreset_.Create("Metadata Preset");
        sceneMetadataPreset_.AddItem("CUSTOM", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Custom));
        sceneMetadataPreset_.AddItem("WAYPOINT", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Waypoint));
        sceneMetadataPreset_.AddItem("PLAYER", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Player));
        sceneMetadataPreset_.AddItem("ENEMY", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Enemy));
        sceneMetadataPreset_.AddItem("NPC", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::NPC));
        sceneMetadataPreset_.AddItem("PICKUP", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Pickup));
        sceneMetadataPreset_.AddItem("VEHICLE", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::Vehicle));
        sceneMetadataPreset_.AddItem("POINT OF INTEREST", static_cast<std::uint64_t>(wi::scene::MetadataComponent::Preset::PointOfInterest));
        sceneMetadataPreset_.SetTooltip(
            "Native Wicked semantic preset. Existing typed metadata and Renegade asset identity are preserved.");
        sceneMetadataPreset_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedMetadataPreset(
                static_cast<wi::scene::MetadataComponent::Preset>(args.userdata));
        });
        inspectorPanel_.AddWidget(&sceneMetadataPreset_);
        scenePickupButton_.Create("Configure Inventory Pickup");
        scenePickupButton_.SetText("PICKUP / LOOT");
        scenePickupButton_.SetTooltip("Choose what this world object gives the player and how it is collected.");
        scenePickupButton_.OnClick([this](const wi::gui::EventArgs&) { OpenPickupEditor(); });
        inspectorPanel_.AddWidget(&scenePickupButton_);

        createSectionLabel(
            sceneObjectLabel_,
            "Scene Object Section",
            "OBJECT // RENDER PARTICIPATION");
        const auto createObjectToggle = [this](
            SceneInspectorCheckBox& checkbox,
            const char* name,
            const char* tooltip,
            const bridge::ObjectParticipationProperty property)
        {
            checkbox.Create(name);
            checkbox.SetTooltip(tooltip);
            checkbox.OnClick([this, property](const wi::gui::EventArgs& args)
            {
                ApplySelectedObjectParticipation(property, args.bValue);
            });
            inspectorPanel_.AddWidget(&checkbox);
        };
        createObjectToggle(sceneObjectRenderable_, "Renderable: ",
            "Participate in normal scene rendering.",
            bridge::ObjectParticipationProperty::Renderable);
        createObjectToggle(sceneObjectCastShadow_, "Cast shadow: ",
            "Allow this object to cast native Wicked shadows.",
            bridge::ObjectParticipationProperty::CastShadow);
        createObjectToggle(sceneObjectForeground_, "Foreground: ",
            "Render as foreground geometry.",
            bridge::ObjectParticipationProperty::Foreground);
        createObjectToggle(sceneObjectMainCamera_, "Main camera: ",
            "Visible to the main camera.",
            bridge::ObjectParticipationProperty::VisibleInMainCamera);
        createObjectToggle(sceneObjectReflections_, "Reflections: ",
            "Visible to reflection rendering.",
            bridge::ObjectParticipationProperty::VisibleInReflections);
        createObjectToggle(sceneObjectWetmap_, "Wetmap: ",
            "Enable native Wicked wetmap participation.",
            bridge::ObjectParticipationProperty::Wetmap);

        createSectionLabel(
            playerLabel_,
            "Player Start Section",
            "PLAYER START // FIRST PERSON");
        playerCameraMode_.Create("Player Camera Mode");
        playerCameraMode_.SetText(
            "CAMERA // FIRST PERSON // SPAWN HEADING FOLLOWS ROTATION Y");
        playerCameraMode_.font.params.size = 11;
        playerCameraMode_.font.params.color = HologramMuted;
        playerCameraMode_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        playerCameraMode_.SetColor(wi::Color::Transparent());
        inspectorPanel_.AddWidget(&playerCameraMode_);

        playerFirstPersonArms_.Create("Player First Person Arms");
        playerFirstPersonArms_.SetTooltip(
            "Choose a governed imported .rasset for the first-person arms View Rig. "
            "Choose NONE to leave the unarmed first-person view empty.");
        playerFirstPersonArms_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            CommitSelectedPlayerArmsAsset(
                static_cast<std::size_t>(args.userdata));
        });
        inspectorPanel_.AddWidget(&playerFirstPersonArms_);
        playerHandGrips_.Create("Player Hand Grips");
        playerHandGrips_.SetText("EDIT HAND GRIPS");
        playerHandGrips_.OnClick([this](const wi::gui::EventArgs&) { OpenHandGripEditor(); });
        inspectorPanel_.AddWidget(&playerHandGrips_);
        playerAssembly_.Create("Player First Person Assembly");
        playerAssembly_.SetText("ASSEMBLY");
        playerAssembly_.OnClick([this](const wi::gui::EventArgs&) { OpenAssemblyEditor(); });
        inspectorPanel_.AddWidget(&playerAssembly_);
        playerEquipment_.Create("Player Equipment");
        playerEquipment_.SetText("STARTING EQUIPMENT");
        playerEquipment_.OnClick([this](const wi::gui::EventArgs&){OpenEquipmentEditor();});
        inspectorPanel_.AddWidget(&playerEquipment_);
        playerPrefab_.Create("Player Prefab");
        playerPrefab_.SetText("");
        playerPrefab_.SetTooltip("Choose reusable player defaults. Spawn position and facing remain level-specific.");
        playerPrefab_.OnSelect([this](const wi::gui::EventArgs& args) {
            if (args.iValue <= 0) return;
            if (static_cast<std::size_t>(args.iValue) < playerPrefabChoices_.size())
                ApplySelectedPlayerPrefab(playerPrefabChoices_[args.iValue]);
        });
        inspectorPanel_.AddWidget(&playerPrefab_);
        playerPrefabSave_.Create("Save Player Prefab");
        playerPrefabSave_.SetText("SAVE AS PLAYER PREFAB");
        playerPrefabSave_.OnClick([this](const wi::gui::EventArgs&) { SaveSelectedPlayerPrefab(); });
        inspectorPanel_.AddWidget(&playerPrefabSave_);
        playerPrefabReset_.Create("Reset Player Prefab");
        playerPrefabReset_.SetText("RESET TO PREFAB");
        playerPrefabReset_.OnClick([this](const wi::gui::EventArgs&) { ResetSelectedPlayerPrefab(); });
        inspectorPanel_.AddWidget(&playerPrefabReset_);
        playerPrefabStatus_.Create("Player Prefab Status");
        playerPrefabStatus_.font.params.size = 11;
        playerPrefabStatus_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        playerPrefabStatus_.SetColor(wi::Color::Transparent());
        inspectorPanel_.AddWidget(&playerPrefabStatus_);


        const auto createPlayerSlider = [this](
            SceneInspectorSlider& slider,
            const char* name,
            const char* label,
            const char* tooltip,
            const PlayerField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            slider.Create(minimum, maximum, minimum, steps, name, label);
            slider.SetTooltip(tooltip);
            slider.OnValueCommitted([this, field](const float value)
            {
                CommitSelectedPlayerField(field, value);
            });
            inspectorPanel_.AddWidget(&slider);
        };
        createPlayerSlider(playerCapsuleRadius_, "Player Capsule Radius",
            "CAPSULE RADIUS // M", "Wicked/Jolt character capsule radius.",
            PlayerField::CapsuleRadius, 0.1f, 1.5f, 1401.0f);
        createPlayerSlider(playerCapsuleHeight_, "Player Capsule Height",
            "CAPSULE TOTAL HEIGHT // M", "Total height including both rounded caps.",
            PlayerField::CapsuleTotalHeight, 0.4f, 4.0f, 3601.0f);
        createPlayerSlider(playerEyeHeight_, "Player Eye Height",
            "EYE HEIGHT // M", "First-person camera height above the marker feet.",
            PlayerField::EyeHeight, 0.1f, 3.5f, 3401.0f);
        createPlayerSlider(playerWalkSpeed_, "Player Walk Speed",
            "WALK SPEED // M/S", "Normal movement speed.",
            PlayerField::WalkSpeed, 0.0f, 20.0f, 2001.0f);
        createPlayerSlider(playerSprintSpeed_, "Player Sprint Speed",
            "SPRINT SPEED // M/S", "Sprint speed; never lower than walk speed.",
            PlayerField::SprintSpeed, 0.0f, 30.0f, 3001.0f);
        createPlayerSlider(playerJumpSpeed_, "Player Jump Speed",
            "JUMP SPEED // M/S", "Vertical impulse requested through Wicked character physics.",
            PlayerField::JumpSpeed, 0.0f, 20.0f, 2001.0f);
        createPlayerSlider(playerLookSensitivity_, "Player Look Sensitivity",
            "LOOK SENSITIVITY", "Multiplier for mouse and gamepad look actions.",
            PlayerField::LookSensitivity, 0.05f, 5.0f, 991.0f);
        createPlayerSlider(playerMaximumSlope_, "Player Maximum Slope",
            "MAXIMUM SLOPE // DEG", "Steepest surface accepted by Wicked/Jolt.",
            PlayerField::MaximumSlope, 0.0f, 89.0f, 891.0f);
        createPlayerSlider(playerGravityFactor_, "Player Gravity Factor",
            "GRAVITY FACTOR", "Multiplier for world gravity on the character.",
            PlayerField::GravityFactor, 0.0f, 4.0f, 801.0f);
        createPlayerSlider(playerMinimumPitch_, "Player Minimum Pitch",
            "LOOK DOWN LIMIT // DEG", "Lowest first-person camera pitch.",
            PlayerField::MinimumPitch, -89.0f, 0.0f, 891.0f);
        createPlayerSlider(playerMaximumPitch_, "Player Maximum Pitch",
            "LOOK UP LIMIT // DEG", "Highest first-person camera pitch.",
            PlayerField::MaximumPitch, 0.0f, 89.0f, 891.0f);

        CreateMaterialInspector();
        CreateS1BInspectorSections();
        CreateRenderWorkspace();

        createSectionLabel(
            cameraLabel_,
            "Camera Section",
            "CAMERA // NATIVE WICKED");
        cameraProjection_.Create("Camera Projection");
        cameraProjection_.AddItem("PERSPECTIVE", 0);
        cameraProjection_.AddItem("ORTHOGRAPHIC", 1);
        cameraProjection_.SetTooltip(
            "Choose the selected scene camera's native projection mode.");
        cameraProjection_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedCameraProjection(args.userdata == 1);
        });
        inspectorPanel_.AddWidget(&cameraProjection_);

        const auto createCameraSlider = [this](
            SceneInspectorSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const CameraField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginCameraSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewCameraSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitCameraSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createCameraSlider(cameraFieldOfView_, "Camera FOV", "FIELD OF VIEW",
            "Perspective field of view in degrees.",
            CameraField::FieldOfView, 1.0f, 179.0f, 1780.0f);
        createCameraSlider(cameraNearPlane_, "Camera Near Plane", "NEAR CLIP",
            "Geometry nearer than this distance is clipped.",
            CameraField::NearPlane, 0.001f, 10.0f, 10000.0f);
        createCameraSlider(cameraFarPlane_, "Camera Far Plane", "FAR CLIP",
            "Geometry farther than this distance is clipped.",
            CameraField::FarPlane, 10.0f, 100000.0f, 100000.0f);
        createCameraSlider(cameraFocalLength_, "Camera Focal Length", "FOCAL DISTANCE",
            "Depth-of-field focus distance.",
            CameraField::FocalLength, 0.001f, 1000.0f, 10000.0f);
        createCameraSlider(cameraApertureSize_, "Camera Aperture", "APERTURE",
            "Depth-of-field aperture strength.",
            CameraField::ApertureSize, 0.0f, 1.0f, 1000.0f);
        createCameraSlider(cameraOrthoVerticalSize_, "Camera Ortho Size", "ORTHO // VERTICAL SIZE",
            "Vertical size of the orthographic camera volume.",
            CameraField::OrthoVerticalSize, 0.01f, 10000.0f, 100000.0f);

        cameraAlignToView_.Create("Align Camera To View");
        cameraAlignToView_.SetText("ALIGN CAMERA TO VIEW");
        cameraAlignToView_.SetTooltip(
            "Move the selected scene camera to the current editor viewpoint.");
        cameraAlignToView_.OnClick([this](const wi::gui::EventArgs&)
        {
            AlignSelectedCameraToView();
        });
        inspectorPanel_.AddWidget(&cameraAlignToView_);
        cameraViewFrom_.Create("View From Camera");
        cameraViewFrom_.SetText("VIEW FROM CAMERA");
        cameraViewFrom_.SetTooltip(
            "Move the transient editor view to the selected scene camera without changing the scene.");
        cameraViewFrom_.OnClick([this](const wi::gui::EventArgs&)
        {
            ViewFromSelectedCamera();
        });
        inspectorPanel_.AddWidget(&cameraViewFrom_);

        createSectionLabel(
            decalLabel_,
            "Decal Section",
            "DECAL // NATIVE WICKED");
        decalBaseColorOnlyAlpha_.Create("Base color alpha only: ");
        decalBaseColorOnlyAlpha_.SetTooltip(
            "Use only base-colour alpha while preserving normal/surface decal detail.");
        decalBaseColorOnlyAlpha_.OnClick([this](const wi::gui::EventArgs& args)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* decal = session_->Scenes().GetScene().decals.GetComponent(entity);
            if (decal == nullptr)
                return;
            auto state = bridge::CaptureDecal(*decal);
            state.baseColorOnlyAlpha = args.bValue;
            CommitSelectedDecal(state);
        });
        inspectorPanel_.AddWidget(&decalBaseColorOnlyAlpha_);

        decalSlopeBlend_.Create(
            0.0f, 8.0f, 0.0f, 801.0f,
            "Decal Slope Blend", "SLOPE BLEND");
        decalSlopeBlend_.SetTooltip(
            "Blend decal projection by receiving-surface slope. Zero disables slope rejection.");
        decalSlopeBlend_.OnValueCommitted([this](float value)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* decal = session_->Scenes().GetScene().decals.GetComponent(entity);
            if (decal == nullptr)
                return;
            auto state = bridge::CaptureDecal(*decal);
            state.slopeBlendPower = value;
            CommitSelectedDecal(state);
        });
        inspectorPanel_.AddWidget(&decalSlopeBlend_);

        createSectionLabel(
            decalMaterialLabel_,
            "Decal Material Section",
            "MATERIAL // RENEGRADE CORE");
        const auto createDecalMaterialSlider = [this](
            SceneInspectorSlider& slider,
            const char* name,
            const char* label,
            const int component)
        {
            slider.Create(0.0f, 1.0f, 1.0f, 1001.0f, name, label);
            slider.OnValueCommitted([this, component](float value)
            {
                if (session_ == nullptr)
                    return;
                const auto selected = session_->Selection().SelectedEntity();
                auto& scene = session_->Scenes().GetScene();
                if (!scene.decals.Contains(selected))
                    return;
                const auto materialEntity =
                    bridge::ResolveEditableMaterialEntity(scene, selected);
                auto* material = scene.materials.GetComponent(materialEntity);
                if (material == nullptr)
                    return;
                auto state = bridge::CaptureMaterial(*material);
                if (component == 0)
                    state.baseColor.x = value;
                else if (component == 1)
                    state.baseColor.y = value;
                else if (component == 2)
                    state.baseColor.z = value;
                else
                    state.baseColor.w = value;
                (void)session_->Commands().Execute(
                    std::make_unique<bridge::SetMaterialCommand>(
                        scene, materialEntity, state));
                RefreshInspector();
                RefreshStatus();
            });
            inspectorPanel_.AddWidget(&slider);
        };
        createDecalMaterialSlider(
            decalBaseColorRed_, "Decal Material Red", "BASE COLOR // R", 0);
        createDecalMaterialSlider(
            decalBaseColorGreen_, "Decal Material Green", "BASE COLOR // G", 1);
        createDecalMaterialSlider(
            decalBaseColorBlue_, "Decal Material Blue", "BASE COLOR // B", 2);
        createDecalMaterialSlider(
            decalOpacity_, "Decal Material Opacity", "OPACITY", 3);

        decalBaseColorTexture_.Create("Decal Base Color Texture");
        decalBaseColorTexture_.SetText("SELECT DECAL TEXTURE...");
        decalBaseColorTexture_.SetTooltip(
            "Choose a local image, import it as a governed Renegade texture, and bind it to this projected decal's base-colour/alpha slot.");
        decalBaseColorTexture_.OnClick([this](const wi::gui::EventArgs&)
        {
            ChooseSelectedDecalTexture();
        });
        inspectorPanel_.AddWidget(&decalBaseColorTexture_);

        createSectionLabel(
            environmentProbeLabel_,
            "Environment Probe Section",
            "ENVIRONMENT PROBE // NATIVE WICKED");
        environmentProbeResolution_.Create("Probe Resolution");
        for (const std::uint64_t resolution :
            {32ull, 64ull, 128ull, 256ull, 512ull, 1024ull, 2048ull})
        {
            environmentProbeResolution_.AddItem(
                std::to_string(resolution), resolution);
        }
        environmentProbeResolution_.SetTooltip(
            "Cubemap face resolution. Higher values cost more GPU memory and capture time.");
        environmentProbeResolution_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* probe = session_->Scenes().GetScene().probes.GetComponent(entity);
            if (probe == nullptr)
                return;
            auto state = bridge::CaptureEnvironmentProbe(*probe);
            state.resolution = static_cast<std::uint32_t>(args.userdata);
            CommitSelectedEnvironmentProbe(state);
        });
        inspectorPanel_.AddWidget(&environmentProbeResolution_);

        environmentProbeRealtime_.Create("Real-time update: ");
        environmentProbeRealtime_.SetTooltip(
            "Continuously recapture this probe using the configured interval.");
        environmentProbeRealtime_.OnClick([this](const wi::gui::EventArgs& args)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* probe = session_->Scenes().GetScene().probes.GetComponent(entity);
            if (probe == nullptr)
                return;
            auto state = bridge::CaptureEnvironmentProbe(*probe);
            state.realTime = args.bValue;
            CommitSelectedEnvironmentProbe(state);
        });
        inspectorPanel_.AddWidget(&environmentProbeRealtime_);

        environmentProbeInterval_.Create(
            0.0f, 60.0f, 0.0f, 601.0f,
            "Probe Update Interval", "UPDATE INTERVAL // S");
        environmentProbeInterval_.OnValueCommitted([this](float value)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* probe = session_->Scenes().GetScene().probes.GetComponent(entity);
            if (probe == nullptr)
                return;
            auto state = bridge::CaptureEnvironmentProbe(*probe);
            state.updateInterval = value;
            CommitSelectedEnvironmentProbe(state);
        });
        inspectorPanel_.AddWidget(&environmentProbeInterval_);

        environmentProbeMsaa_.Create("8x MSAA capture: ");
        environmentProbeMsaa_.SetTooltip(
            "Use Wicked's native 8-sample MSAA environment-probe capture path.");
        environmentProbeMsaa_.OnClick([this](const wi::gui::EventArgs& args)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* probe = session_->Scenes().GetScene().probes.GetComponent(entity);
            if (probe == nullptr)
                return;
            auto state = bridge::CaptureEnvironmentProbe(*probe);
            state.msaa = args.bValue;
            CommitSelectedEnvironmentProbe(state);
        });
        inspectorPanel_.AddWidget(&environmentProbeMsaa_);

        environmentProbeViewDistance_.Create(
            -1.0f, 5000.0f, -1.0f, 5002.0f,
            "Probe View Distance", "VIEW DISTANCE // -1 = CAMERA");
        environmentProbeViewDistance_.OnValueCommitted([this](float value)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            auto* probe = session_->Scenes().GetScene().probes.GetComponent(entity);
            if (probe == nullptr)
                return;
            auto state = bridge::CaptureEnvironmentProbe(*probe);
            state.viewDistance = value < 0.0f ? -1.0f : value;
            CommitSelectedEnvironmentProbe(state);
        });
        inspectorPanel_.AddWidget(&environmentProbeViewDistance_);

        environmentProbeRefresh_.Create("Refresh Environment Probe");
        environmentProbeRefresh_.SetText("REFRESH PROBE");
        environmentProbeRefresh_.SetTooltip(
            "Discard the generated cubemap and force Wicked to recapture this probe.");
        environmentProbeRefresh_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (session_ == nullptr)
                return;
            const auto entity = session_->Selection().SelectedEntity();
            if (bridge::RefreshEnvironmentProbe(
                    session_->Scenes().GetScene(), entity))
            {
                RefreshInspector();
                RefreshStatus();
            }
        });
        inspectorPanel_.AddWidget(&environmentProbeRefresh_);

        createSectionLabel(
            lightLabel_,
            "Light Section",
            "LIGHT // NATIVE WICKED");
        lightPickerButton_.Create("Open Light Picker");
        lightPickerButton_.SetText("COLOUR / LIGHT PICKER...");
        lightPickerButton_.OnClick([this](const wi::gui::EventArgs&) {
            if(session_&&(bridge::ParticleEffectRoot(session_->Scenes().GetScene(),session_->Selection().SelectedEntity())!=wi::ecs::INVALID_ENTITY||session_->Scenes().GetScene().emitters.Contains(session_->Selection().SelectedEntity())))OpenParticlePicker(true);
            else OpenLightPicker(wi::scene::LightComponent::POINT, true);
        });
        inspectorPanel_.AddWidget(&lightPickerButton_);
        lightType_.Create("Light Type");
        lightType_.AddItem(
            "DIRECTIONAL",
            static_cast<std::uint64_t>(
                wi::scene::LightComponent::DIRECTIONAL));
        lightType_.AddItem(
            "POINT",
            static_cast<std::uint64_t>(wi::scene::LightComponent::POINT));
        lightType_.AddItem(
            "SPOT",
            static_cast<std::uint64_t>(wi::scene::LightComponent::SPOT));
        lightType_.AddItem(
            "RECTANGLE",
            static_cast<std::uint64_t>(wi::scene::LightComponent::RECTANGLE));
        lightType_.SetTooltip(
            "Wicked's four native light types. Type-specific shape controls "
            "appear below.");
        lightType_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedLightType(
                static_cast<wi::scene::LightComponent::LightType>(
                    args.userdata));
        });
        inspectorPanel_.AddWidget(&lightType_);

        const auto createLightSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const LightField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginLightSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewLightSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitLightSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createLightSlider(
            lightColorRed_,
            "Light Color Red",
            "COLOUR // RED",
            "Red channel of the native light colour.",
            LightField::ColorRed,
            0.0f,
            1.0f,
            255.0f);
        createLightSlider(
            lightColorGreen_,
            "Light Color Green",
            "COLOUR // GREEN",
            "Green channel of the native light colour.",
            LightField::ColorGreen,
            0.0f,
            1.0f,
            255.0f);
        createLightSlider(
            lightColorBlue_,
            "Light Color Blue",
            "COLOUR // BLUE",
            "Blue channel of the native light colour.",
            LightField::ColorBlue,
            0.0f,
            1.0f,
            255.0f);
        createLightSlider(
            lightIntensity_,
            "Light Intensity",
            "INTENSITY",
            "Brightness in native units. Slider: 0-500; type an exact value and press Enter.",
            LightField::Intensity,
            0.0f,
            500.0f,
            50000.0f);
        createLightSlider(
            lightRange_,
            "Light Range",
            "RANGE",
            "Maximum influence distance. Directional lights are scene-wide.",
            LightField::Range,
            0.0f,
            1000.0f,
            10000.0f);
        createLightSlider(
            lightOuterCone_,
            "Light Outer Cone",
            "SPOT // OUTER CONE",
            "Outer spotlight cone angle in degrees.",
            LightField::OuterCone,
            0.1f,
            89.9f,
            898.0f);
        createLightSlider(
            lightInnerCone_,
            "Light Inner Cone",
            "SPOT // INNER CONE",
            "Inner spotlight cone angle; it cannot exceed the outer cone.",
            LightField::InnerCone,
            0.0f,
            89.9f,
            899.0f);
        createLightSlider(
            lightRadius_,
            "Light Radius",
            "SOURCE // RADIUS",
            "Physical source radius; also controls directional shadow softness.",
            LightField::Radius,
            0.0f,
            10.0f,
            1000.0f);
        createLightSlider(
            lightLength_,
            "Light Length Or Width",
            "SOURCE // LENGTH / WIDTH",
            "Point capsule length, or rectangle width.",
            LightField::Length,
            0.0f,
            100.0f,
            2000.0f);
        createLightSlider(
            lightHeight_,
            "Light Height",
            "SOURCE // HEIGHT",
            "Rectangle light height.",
            LightField::Height,
            0.0f,
            100.0f,
            2000.0f);

        lightCastShadow_.Create("Cast shadows: ");
        lightCastShadow_.SetTooltip(
            "Render native Wicked shadows from this light.");
        lightCastShadow_.OnClick([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedLightToggle(LightToggle::CastShadow, args.bValue);
        });
        inspectorPanel_.AddWidget(&lightCastShadow_);

        lightVolumetrics_.Create("Volumetric beam: ");
        lightVolumetrics_.SetTooltip(
            "Enable Wicked's real shadow-aware volumetric light scattering.");
        lightVolumetrics_.OnClick([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedLightToggle(LightToggle::Volumetrics, args.bValue);
        });
        inspectorPanel_.AddWidget(&lightVolumetrics_);
        createLightSlider(
            lightVolumetricBoost_,
            "Light Volumetric Boost",
            "VOLUMETRIC // BOOST",
            "Increase this light's contribution to volumetric fog.",
            LightField::VolumetricBoost,
            0.0f,
            10.0f,
            1000.0f);

        environmentPreset_.Create("Environment Preset");
        environmentPreset_.AddItem("CUSTOM", 0);
        environmentPreset_.AddItem("CLEAR", 1);
        environmentPreset_.AddItem("SCATTERED", 2);
        environmentPreset_.AddItem("OVERCAST", 3);
        environmentPreset_.AddItem("STORM", 4);
        environmentPreset_.SetTooltip(
            "Choose a starting point. Apply it immediately or blend smoothly.");
        environmentPreset_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            selectedWeatherPreset_ = static_cast<int>(args.userdata);
            weatherApplyNowButton_.SetEnabled(selectedWeatherPreset_ != 0);
            weatherStartTransitionButton_.SetEnabled(selectedWeatherPreset_ != 0);
        });
        inspectorPanel_.AddWidget(&environmentPreset_);

        weatherTransitionDuration_.Create(
            0.0f, 300.0f, 8.0f, 300.0f,
            "Transition Duration", "SECONDS");
        weatherTransitionDuration_.SetTooltip(
            "Duration in game seconds. 0 applies the selected preset instantly.");
        weatherTransitionDuration_.OnValuePreview([this](const float value)
        {
            weatherTransitionDurationSeconds_ = std::clamp(value, 0.0f, 300.0f);
        });
        weatherTransitionDuration_.OnValueCommitted([this](const float value)
        {
            weatherTransitionDurationSeconds_ = std::clamp(value, 0.0f, 300.0f);
        });
        inspectorPanel_.AddWidget(&weatherTransitionDuration_);

        weatherApplyNowButton_.Create("APPLY NOW");
        weatherApplyNowButton_.SetTooltip(
            "Apply the selected preset immediately as one Undo/Redo operation.");
        weatherApplyNowButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            ApplyWeatherPreset(selectedWeatherPreset_);
        });
        inspectorPanel_.AddWidget(&weatherApplyNowButton_);

        weatherStartTransitionButton_.Create("BLEND TO PRESET");
        weatherStartTransitionButton_.SetTooltip(
            "Gradually blend to the selected weather preset; one Undo step at completion.");
        weatherStartTransitionButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            StartWeatherPresetTransition();
        });
        inspectorPanel_.AddWidget(&weatherStartTransitionButton_);

        weatherCancelTransitionButton_.Create("CANCEL BLEND");
        weatherCancelTransitionButton_.SetTooltip(
            "Cancel the active preview and restore the previous weather.");
        weatherCancelTransitionButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            CancelWeatherPresetTransition();
        });
        inspectorPanel_.AddWidget(&weatherCancelTransitionButton_);

        skyMode_.Create("Sky Mode");
        skyMode_.AddItem(
            "REALISTIC SKY",
            static_cast<std::uint64_t>(
                bridge::WeatherState::SkyMode::Realistic));
        skyMode_.AddItem(
            "REALISTIC + CLOUDS",
            static_cast<std::uint64_t>(
                bridge::WeatherState::SkyMode::RealisticWithClouds));
        skyMode_.AddItem(
            "SKYBOX TEXTURE",
            static_cast<std::uint64_t>(
                bridge::WeatherState::SkyMode::Skybox));
        skyMode_.SetTooltip(
            "Choose Wicked's physical atmosphere, volumetric clouds, or the "
            "weather component's existing skybox texture.");
        skyMode_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedSkyMode(
                static_cast<bridge::WeatherState::SkyMode>(args.userdata));
        });
        inspectorPanel_.AddWidget(&skyMode_);

        const auto createWeatherToggle = [this](
            wi::gui::CheckBox& input,
            const char* name,
            const char* tooltip,
            const WeatherToggle toggle)
        {
            input.Create(name);
            input.SetTooltip(tooltip);
            input.OnClick([this, toggle](const wi::gui::EventArgs& args)
            {
                ApplySelectedWeatherToggle(toggle, args.bValue);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createWeatherToggle(
            aerialPerspective_,
            "Aerial perspective: ",
            "Apply atmospheric scattering to scene geometry.",
            WeatherToggle::AerialPerspective);

        const auto createWeatherSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const WeatherField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(
                minimum,
                maximum,
                0.0f,
                steps,
                name,
                label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginWeatherSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewWeatherSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitWeatherSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createWeatherSlider(
            skyExposure_,
            "Sky Exposure",
            "EXPOSURE",
            "Brightness of the physical sky.",
            WeatherField::SkyExposure,
            0.0f,
            4.0f,
            400.0f);
        createWeatherSlider(
            stars_,
            "Stars",
            "STARS",
            "Procedural star visibility in the native realistic sky.",
            WeatherField::Stars,
            0.0f,
            1.0f,
            100.0f);
        createWeatherSlider(
            ambientIntensity_,
            "Ambient Intensity",
            "AMBIENT",
            "Neutral intensity applied while preserving the authored hue.",
            WeatherField::AmbientIntensity,
            0.0f,
            2.0f,
            400.0f);

        createWeatherSlider(
            fogStart_,
            "Fog Start",
            "START",
            "Distance from the camera before fog begins.",
            WeatherField::FogStart,
            0.0f,
            500.0f,
            500.0f);
        createWeatherSlider(
            fogDensity_,
            "Fog Density",
            "DENSITY",
            "Overall atmospheric fog density.",
            WeatherField::FogDensity,
            0.0f,
            0.1f,
            1000.0f);
        createWeatherToggle(
            heightFog_,
            "Height fog: ",
            "Restrict fog vertically between the authored heights.",
            WeatherToggle::HeightFog);
        createWeatherSlider(
            fogHeightStart_,
            "Fog Height Start",
            "BASE",
            "Lower height of the fog layer.",
            WeatherField::FogHeightStart,
            -100.0f,
            100.0f,
            400.0f);
        createWeatherSlider(
            fogHeightEnd_,
            "Fog Height End",
            "TOP",
            "Upper height of the fog layer.",
            WeatherField::FogHeightEnd,
            -100.0f,
            200.0f,
            600.0f);

        cloudFormation_.Create("Cloud formation");
        for (const char* label : {"LEGACY (SAVED SCENE)", "CUMULUS", "TOWERING CUMULUS",
                                  "STRATOCUMULUS", "OVERCAST", "CIRRUS"})
            cloudFormation_.AddItem(label);
        cloudFormation_.SetTooltip("Independent 3D formation profile. Coverage, base and depth remain authored separately.");
        cloudFormation_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (!session_) return;
            const auto entity=EditableWeatherEntity();
            if(entity==wi::ecs::INVALID_ENTITY) return;
            session_->Commands().Execute(std::make_unique<bridge::SetCloudFormationCommand>(
                session_->Scenes().GetScene(),entity,static_cast<bridge::CloudFormation>(args.iValue)));
            RefreshInspector(); RefreshStatus();
        });
        inspectorPanel_.AddWidget(&cloudFormation_);
        createWeatherSlider(
            cloudCoverage_,
            "Cloud Coverage",
            "COVERAGE",
            "Primary cloud-layer coverage amount.",
            WeatherField::CloudCoverage,
            0.0f,
            1.0f,
            100.0f);
        createWeatherSlider(
            cloudMovementSpeed_,
            "Cloud Movement Speed",
            "MOVEMENT SPEED",
            "Animate clouds across the sky. 0 pauses motion; 2 is the native speed. Increase temporarily to verify motion.",
            WeatherField::CloudMovementSpeed,
            0.0f,
            12.0f,
            120.0f);
        createWeatherSlider(
            cloudStartHeight_,
            "Cloud Start Height",
            "BASE",
            "Altitude where the volumetric cloud volume begins.",
            WeatherField::CloudStartHeight,
            100.0f,
            10000.0f,
            990.0f);
        createWeatherSlider(
            cloudThickness_,
            "Cloud Thickness",
            "DEPTH",
            "Vertical depth of the volumetric cloud volume.",
            WeatherField::CloudThickness,
            100.0f,
            10000.0f,
            990.0f);
        createWeatherToggle(
            cloudsCastShadow_,
            "Cloud shadows: ",
            "Allow volumetric clouds to cast moving shadows on the world.",
            WeatherToggle::CloudsCastShadow);


        precipitationMode_.Create("Precipitation Mode");
        precipitationMode_.AddItem(
            "OFF",
            static_cast<std::uint64_t>(bridge::PrecipitationMode::None));
        precipitationMode_.AddItem(
            "RAIN",
            static_cast<std::uint64_t>(bridge::PrecipitationMode::Rain));
        precipitationMode_.AddItem(
            "SNOW",
            static_cast<std::uint64_t>(bridge::PrecipitationMode::Snow));
        precipitationMode_.SetTooltip(
            "Rain uses Wicked's native precipitation renderer. Snow uses a "
            "Renegade-authored slow flake profile over the same GPU emitter.");
        precipitationMode_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplyPrecipitationMode(
                static_cast<bridge::PrecipitationMode>(args.userdata));
        });
        inspectorPanel_.AddWidget(&precipitationMode_);

        const auto createPrecipitationSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const PrecipitationField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginPrecipitationSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewPrecipitationSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitPrecipitationSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createPrecipitationSlider(
            precipitationIntensity_,
            "Precipitation Intensity",
            "INTENSITY",
            "Particle density. Zero disables precipitation.",
            PrecipitationField::Intensity,
            0.0f,
            1.0f,
            200.0f);
        createPrecipitationSlider(
            precipitationFallSpeed_,
            "Precipitation Fall Speed",
            "FALL SPEED",
            "Downward particle speed; snow profiles start much slower.",
            PrecipitationField::FallSpeed,
            0.01f,
            2.0f,
            400.0f);
        createPrecipitationSlider(
            precipitationParticleScale_,
            "Precipitation Particle Scale",
            "PARTICLE SIZE",
            "Rendered particle size.",
            PrecipitationField::ParticleScale,
            0.005f,
            0.1f,
            400.0f);
        createPrecipitationSlider(
            precipitationWindAzimuth_,
            "Environment Wind Direction",
            "WIND DIRECTION",
            "Global horizontal wind direction in degrees; also affects foliage and rain, even when precipitation is Off.",
            PrecipitationField::WindAzimuth,
            -180.0f,
            180.0f,
            360.0f);
        createPrecipitationSlider(
            precipitationWindSpeed_,
            "Environment Wind Speed",
            "WIND SPEED",
            "Global wind strength affecting responsive foliage and precipitation; works with rain and snow Off.",
            PrecipitationField::WindSpeed,
            0.0f,
            20.0f,
            400.0f);
        createPrecipitationSlider(
            precipitationTurbulence_,
            "Environment Wind Turbulence",
            "TURBULENCE",
            "Global wind gust variation; also drives natural snow flurries when snowfall is enabled.",
            PrecipitationField::Turbulence,
            0.0f,
            20.0f,
            400.0f);

        CreateLightningControls();

        nightAuroraEnabled_.Create("Aurora Enabled: ");
        nightAuroraEnabled_.SetTooltip("Enable animated Northern Lights in procedural sky; unavailable with a skybox texture. Intensity 0 disables the effect.");
        nightAuroraEnabled_.OnClick([this](const wi::gui::EventArgs& args)
        {
            if (!session_) return;
            const auto entity = EditableWeatherEntity();
            if (entity == wi::ecs::INVALID_ENTITY) return;
            auto& scene = session_->Scenes().GetScene();
            auto next = bridge::CaptureNightSky(scene, entity);
            next.aurora = args.bValue ? std::max(next.aurora, 0.60f) : 0.0f;
            session_->Commands().Execute(std::make_unique<bridge::SetNightSkyCommand>(scene, entity, next));
            RefreshInspector();
            RefreshStatus();
        });
        inspectorPanel_.AddWidget(&nightAuroraEnabled_);
        const std::array<const char*, 12> nightNames = {
            "Gradient Brightness", "Zenith Red", "Zenith Green", "Zenith Blue",
            "Horizon Red", "Horizon Green", "Horizon Blue", "Horizon Glow",
            "Aurora Intensity", "Aurora Coverage", "Aurora Speed", "Milky Way intensity"
        };
        const std::array<const char*, 12> nightLabels = {
            "BRIGHTNESS", "ZENITH R", "ZENITH G", "ZENITH B",
            "HORIZON R", "HORIZON G", "HORIZON B", "HORIZON GLOW",
            "AURORA INTENSITY", "COVERAGE", "ANIMATION SPEED", "MILKY WAY INTENSITY"
        };
        for (std::size_t i=0; i<nightSkySliders_.size(); ++i)
        {
            const auto field = static_cast<NightField>(i);
            const float upper = i >= 1 && i <= 6 ? 0.10f :
                i == 7 || i == 10 ? 2.0f : 1.0f;
            auto& slider = nightSkySliders_[i];
            slider.Create(0.0f, upper, 0.0f, 200.0f, nightNames[i], nightLabels[i]);
            slider.SetTooltip("Live procedural sky; unavailable with a skybox texture. Commit is a single Undo action.");
            if (field == NightField::AuroraCoverage)
                slider.SetTooltip("Amount of sky occupied by aurora. Increase for broken curtains around you and higher overhead; clear gaps remain. Single Undo action.");
            if (field == NightField::MilkyWay)
                slider.SetTooltip("Procedural galactic band with star clusters and dark dust lanes. Zero disables it; fades with daylight. Single Undo action.");
            slider.OnDragStarted([this,field](float){BeginNightSlider(field);});
            slider.OnValuePreview([this,field](float v){PreviewNightSlider(field,v);});
            slider.OnValueCommitted([this,field](float v){CommitNightSlider(field,v);});
            inspectorPanel_.AddWidget(&slider);
        }

        sunPreset_.Create("Sun Preset");
        sunPreset_.AddItem("CUSTOM", 0);
        sunPreset_.AddItem(
            "DAWN",
            static_cast<std::uint64_t>(bridge::SunPreset::Dawn) + 1u);
        sunPreset_.AddItem(
            "MIDDAY",
            static_cast<std::uint64_t>(bridge::SunPreset::Midday) + 1u);
        sunPreset_.AddItem(
            "GOLDEN HOUR",
            static_cast<std::uint64_t>(bridge::SunPreset::GoldenHour) + 1u);
        sunPreset_.AddItem(
            "DUSK",
            static_cast<std::uint64_t>(bridge::SunPreset::Dusk) + 1u);
        sunPreset_.AddItem(
            "MIDNIGHT",
            static_cast<std::uint64_t>(bridge::SunPreset::Midnight) + 1u);
        sunPreset_.SetTooltip(
            "Move the serialized scene sun to a curated time of day.");
        sunPreset_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (args.userdata > 0)
            {
                ApplySunPreset(static_cast<bridge::SunPreset>(
                    args.userdata - 1u));
            }
        });
        inspectorPanel_.AddWidget(&sunPreset_);

        const auto createSunSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const SunField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginSunSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewSunSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitSunSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createSunSlider(
            sunTime_,
            "Sun Time",
            "TIME // HOURS",
            "Time from 00:00 to 24:00. The value box accepts direct input.",
            SunField::Time,
            0.0f,
            24.0f,
            288.0f);
        createSunSlider(
            sunAzimuth_,
            "Sun Azimuth",
            "AZIMUTH",
            "Horizontal sun direction in degrees.",
            SunField::Azimuth,
            -180.0f,
            180.0f,
            360.0f);
        createSunSlider(
            sunElevation_,
            "Sun Elevation",
            "ELEVATION",
            "Sun height above or below the horizon in degrees.",
            SunField::Elevation,
            -90.0f,
            90.0f,
            360.0f);

        sunPreviewSpeed_.Create(
            0.001f,
            24.0f,
            0.100f,
            23999.0f,
            "Sun Preview Speed",
            "PREVIEW HOURS / SEC");
        sunPreviewSpeed_.SetTooltip(
            "Editor-only preview speed from 0.001 to 24.000 hours per "
            "second. It is not written to the scene.");
        sunPreviewSpeed_.OnValuePreview([this](const float value)
        {
            sunPreviewSpeedHoursPerSecond_ = value;
        });
        sunPreviewSpeed_.OnValueCommitted([this](const float value)
        {
            sunPreviewSpeedHoursPerSecond_ = value;
        });
        inspectorPanel_.AddWidget(&sunPreviewSpeed_);

        sunPlayButton_.Create("Play Sun Preview");
        sunPlayButton_.SetText("PLAY DAY");
        sunPlayButton_.SetTooltip(
            "Preview the 24-hour path. Pausing commits one Undo step.");
        sunPlayButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::StartSunPreview);
        });
        inspectorPanel_.AddWidget(&sunPlayButton_);

        sunPauseButton_.Create("Pause Sun Preview");
        sunPauseButton_.SetText("PAUSE");
        sunPauseButton_.SetTooltip(
            "Pause the preview and commit its final time as one Undo step.");
        sunPauseButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::PauseSunPreview);
        });
        inspectorPanel_.AddWidget(&sunPauseButton_);

        oceanEnabled_.Create("Ocean enabled: ");
        oceanEnabled_.SetTooltip(
            "Enable Wicked's infinite camera-relative FFT ocean surface.");
        oceanEnabled_.OnClick([this](const wi::gui::EventArgs& args)
        {
            pendingOceanEnabled_ = args.bValue;
            RequestDiagnosticAction(EditorAction::SetOceanEnabled);
        });
        inspectorPanel_.AddWidget(&oceanEnabled_);

        oceanPreset_.Create("Ocean Preset");
        oceanPreset_.AddItem("CUSTOM", 0);
        oceanPreset_.AddItem(
            "CALM",
            static_cast<std::uint64_t>(bridge::OceanPreset::Calm) + 1u);
        oceanPreset_.AddItem(
            "COASTAL",
            static_cast<std::uint64_t>(bridge::OceanPreset::Coastal) + 1u);
        oceanPreset_.AddItem(
            "STORM",
            static_cast<std::uint64_t>(bridge::OceanPreset::Storm) + 1u);
        oceanPreset_.AddItem(
            "ALIEN",
            static_cast<std::uint64_t>(bridge::OceanPreset::Alien) + 1u);
        oceanPreset_.SetTooltip(
            "Apply a complete native-ocean starting point as one Undo step.");
        oceanPreset_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (args.userdata > 0)
            {
                pendingOceanPreset_ = static_cast<bridge::OceanPreset>(
                    args.userdata - 1u);
                RequestDiagnosticAction(EditorAction::ApplyOceanPreset);
            }
        });
        inspectorPanel_.AddWidget(&oceanPreset_);

        oceanResolution_.Create("Ocean FFT Resolution");
        oceanResolution_.AddItem("64 // LOW", 64);
        oceanResolution_.AddItem("128", 128);
        oceanResolution_.AddItem("256", 256);
        oceanResolution_.AddItem("512 // DEFAULT", 512);
        oceanResolution_.AddItem("1024 // EXPENSIVE", 1024);
        oceanResolution_.SetTooltip(
            "FFT displacement-map dimension. 1024 can be expensive and "
            "recreates the native simulation resources.");
        oceanResolution_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            pendingOceanResolution_ = static_cast<int>(args.userdata);
            RequestDiagnosticAction(EditorAction::SetOceanResolution);
        });
        inspectorPanel_.AddWidget(&oceanResolution_);

        const auto createOceanSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const OceanField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginOceanSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewOceanSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitOceanSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createOceanSlider(oceanWaterHeight_, "Ocean Water Height", "LEVEL",
            "World-space ocean height.", OceanField::WaterHeight,
            -100.0f, 100.0f, 800.0f);
        createOceanSlider(oceanPatchLength_, "Ocean Patch Length", "PATCH SIZE",
            "FFT tiling scale; changing it recreates the simulation.",
            OceanField::PatchLength, 1.0f, 1000.0f, 999.0f);
        createOceanSlider(oceanWaveAmplitude_, "Ocean Wave Amplitude", "WAVE AMPLITUDE",
            "Transverse wave energy; changing it recreates the simulation.",
            OceanField::WaveAmplitude, 0.0f, 1000.0f, 1000.0f);
        createOceanSlider(oceanChoppyScale_, "Ocean Choppy Scale", "CHOPPINESS",
            "Longitudinal wave displacement.", OceanField::ChoppyScale,
            0.0f, 10.0f, 1000.0f);
        createOceanSlider(oceanTimeScale_, "Ocean Time Scale", "SIMULATION SPEED",
            "Speed of FFT wave evolution.", OceanField::TimeScale,
            0.0f, 4.0f, 4000.0f);
        createOceanSlider(oceanWindAzimuth_, "Ocean Wind Azimuth", "WIND DIRECTION",
            "Ocean-specific horizontal wind direction in degrees.",
            OceanField::WindAzimuth, -180.0f, 180.0f, 720.0f);
        createOceanSlider(oceanWindSpeed_, "Ocean Wind Speed", "WIND SPEED",
            "Ocean spectrum wind speed; changing it recreates the simulation.",
            OceanField::WindSpeed, 0.0f, 1200.0f, 1200.0f);
        createOceanSlider(oceanWindDependency_, "Ocean Wind Dependency", "WIND DEPENDENCY",
            "Smaller values strengthen alignment with wind direction.",
            OceanField::WindDependency, 0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanSurfaceDetail_, "Ocean Surface Detail", "SURFACE DETAIL",
            "Geometry detail from 1 to 10; high values cost GPU time.",
            OceanField::SurfaceDetail, 1.0f, 10.0f, 9.0f);
        createOceanSlider(oceanDisplacementTolerance_,
            "Ocean Displacement Tolerance", "EDGE TOLERANCE",
            "Reduces screen-edge glitches from large waves at a detail cost.",
            OceanField::DisplacementTolerance, 1.0f, 10.0f, 900.0f);
        createOceanSlider(oceanWaterRed_, "Ocean Water Red", "WATER RED",
            "Native water surface red channel.", OceanField::WaterRed,
            0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanWaterGreen_, "Ocean Water Green", "WATER GREEN",
            "Native water surface green channel.", OceanField::WaterGreen,
            0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanWaterBlue_, "Ocean Water Blue", "WATER BLUE",
            "Native water surface blue channel.", OceanField::WaterBlue,
            0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanWaterOpacity_, "Ocean Water Opacity", "WATER OPACITY",
            "Native water surface alpha.", OceanField::WaterOpacity,
            0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanExtinctionRed_, "Ocean Extinction Red", "DEPTH RED",
            "Native absorption/extinction red channel.",
            OceanField::ExtinctionRed, 0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanExtinctionGreen_, "Ocean Extinction Green", "DEPTH GREEN",
            "Native absorption/extinction green channel.",
            OceanField::ExtinctionGreen, 0.0f, 1.0f, 1000.0f);
        createOceanSlider(oceanExtinctionBlue_, "Ocean Extinction Blue", "DEPTH BLUE",
            "Native absorption/extinction blue channel.",
            OceanField::ExtinctionBlue, 0.0f, 1.0f, 1000.0f);

        createSectionLabel(
            terrainLabel_,
            "Terrain Section",
            "TERRAIN // GENERATION");
        createTerrainButton_.Create("Create Native Terrain");
        createTerrainButton_.SetText("CREATE TERRAIN");
        createTerrainButton_.SetTooltip(
            "Create and select one native streamed terrain component");
        createTerrainButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::CreateTerrain);
        });
        inspectorPanel_.AddWidget(&createTerrainButton_);

        terrainSizeReadout_.Create("Current Terrain Size");
        terrainSizeReadout_.SetText("CURRENT TERRAIN // 1.25 KM x 1.25 KM");
        terrainSizeReadout_.SetTooltip(
            "Authored finite terrain size. Expansion preserves every existing chunk.");
        inspectorPanel_.AddWidget(&terrainSizeReadout_);

        expandTerrainButton_.Create("Expand Terrain");
        expandTerrainButton_.SetText("EXPAND TERRAIN // +1 RING");
        expandTerrainButton_.SetTooltip(
            "Add one 66 m chunk ring on every side without restarting or erasing sculpting.");
        expandTerrainButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::ExpandTerrain);
        });
        inspectorPanel_.AddWidget(&expandTerrainButton_);

        const auto createTerrainSlider = [this](
            RenegadeSlider& input,
            const char* name,
            const char* label,
            const char* tooltip,
            const TerrainField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            input.Create(minimum, maximum, 0.0f, steps, name, label);
            input.SetTooltip(tooltip);
            input.OnDragStarted([this, field](const float)
            {
                BeginTerrainSlider(field);
            });
            input.OnValuePreview([this, field](const float value)
            {
                PreviewTerrainSlider(field, value);
            });
            input.OnValueCommitted([this, field](const float value)
            {
                CommitTerrainSlider(field, value);
            });
            inspectorPanel_.AddWidget(&input);
        };
        createTerrainSlider(terrainChunkScale_, "Terrain Resolution",
            "VERTEX SPACING (M)",
            "Distance between sculptable terrain samples. 1 m is standard; "
            "larger spacing trades local detail for world coverage.",
            TerrainField::ChunkScale, 0.25f, 16.0f, 1575.0f);
        createTerrainSlider(terrainMinimumHeight_, "Terrain Minimum Height",
            "MIN HEIGHT", "Lowest generated terrain elevation.",
            TerrainField::MinimumHeight, -2000.0f, 1999.0f, 3999.0f);
        createTerrainSlider(terrainMaximumHeight_, "Terrain Maximum Height",
            "MAX HEIGHT", "Highest generated terrain elevation.",
            TerrainField::MaximumHeight, -1999.0f, 2000.0f, 3999.0f);
        createTerrainSlider(terrainLowAltitudeBlend_, "Terrain Rock Slope",
            "ROCK ON SLOPES", "Steepness required before rock appears; lower values put rock on gentler slopes.",
            TerrainField::LowAltitudeBlend, 0.0f, 1.0f, 1000.0f);
        createTerrainSlider(terrainBaseBlend_, "Terrain Low Height",
            "LOW-GROUND MATERIAL", "How far the low-ground material reaches up from minimum height.",
            TerrainField::BaseBlend, 0.0f, 1.0f, 1000.0f);
        createTerrainSlider(terrainSlopeBlend_, "Terrain High Height",
            "HIGH-GROUND MATERIAL", "How far the high-ground material reaches down from maximum height.",
            TerrainField::SlopeBlend, 0.0f, 1.0f, 1000.0f);
        createTerrainSlider(terrainLodBias_, "Terrain LOD Bias",
            "LOD BIAS", "Terrain detail bias; zero is the safe default.",
            TerrainField::LodBias, -4.0f, 4.0f, 800.0f);

        createSectionLabel(
            terrainMaterialLabel_,
            "Terrain Material Section",
            "MATERIAL // DEFAULT GRASS");
        terrainMaterialPreset_.Create("Terrain Material Preset");
        terrainMaterialPreset_.AddItem("CUSTOM", 0u);
        terrainMaterialPreset_.AddItem(
            "MEADOW // 8X",
            static_cast<std::uint64_t>(
                bridge::TerrainMaterialPreset::Meadow) + 1u);
        terrainMaterialPreset_.AddItem(
            "COARSE GRASS // 12X",
            static_cast<std::uint64_t>(
                bridge::TerrainMaterialPreset::CoarseGrass) + 1u);
        terrainMaterialPreset_.AddItem(
            "FINE GROUND COVER // 16X",
            static_cast<std::uint64_t>(
                bridge::TerrainMaterialPreset::FineGroundCover) + 1u);
        terrainMaterialPreset_.SetTooltip(
            "Change grass density live without regenerating texture files.");
        terrainMaterialPreset_.OnSelect(
            [this](const wi::gui::EventArgs& args)
        {
            if (args.userdata > 0u)
            {
                pendingTerrainMaterialPreset_ =
                    static_cast<bridge::TerrainMaterialPreset>(
                        args.userdata - 1u);
                RequestDiagnosticAction(EditorAction::ApplyTerrainMaterialPreset);
            }
        });
        inspectorPanel_.AddWidget(&terrainMaterialPreset_);

        terrainTextureScale_.Create(
            1.0f,
            bridge::DefaultGrassPackedTileCount,
            bridge::DefaultGrassTextureScale,
            31.0f,
            "Terrain Texture Scale",
            "TEXTURE SCALE");
        terrainTextureScale_.SetTooltip(
            "Visible grass repeats. Updates live and is stored in WISCENE.");
        terrainTextureScale_.OnDragStarted([this](const float)
        {
            BeginTerrainTextureScale();
        });
        terrainTextureScale_.OnValuePreview([this](const float value)
        {
            PreviewTerrainTextureScale(value);
        });
        terrainTextureScale_.OnValueCommitted([this](const float value)
        {
            CommitTerrainTextureScale(value);
        });
        inspectorPanel_.AddWidget(&terrainTextureScale_);

        terrainApplyDefaultGrassButton_.Create("Apply Default Grass");
        terrainApplyDefaultGrassButton_.SetText("APPLY DEFAULT");
        terrainApplyDefaultGrassButton_.SetTooltip(
            "Assign the bundled grass to all four terrain material regions.");
        terrainApplyDefaultGrassButton_.OnClick(
            [this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::ApplyDefaultGrass);
        });
        inspectorPanel_.AddWidget(&terrainApplyDefaultGrassButton_);

        terrainReloadMaterialButton_.Create("Reload Terrain Material");
        terrainReloadMaterialButton_.SetText("RELOAD FILES");
        terrainReloadMaterialButton_.SetTooltip(
            "Reload changed bundled texture files without rebuilding Studio.");
        terrainReloadMaterialButton_.OnClick(
            [this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::ReloadTerrainMaterial);
        });
        inspectorPanel_.AddWidget(&terrainReloadMaterialButton_);

        createSectionLabel(terrainSculptLabel_, "Terrain Sculpt Section", "SCULPT // VIEWPORT BRUSH");
        terrainSculptMode_.Create("Terrain Sculpt Mode");
        terrainSculptMode_.AddItem("RAISE", static_cast<std::uint64_t>(bridge::TerrainSculptMode::Raise));
        terrainSculptMode_.AddItem("LOWER", static_cast<std::uint64_t>(bridge::TerrainSculptMode::Lower));
        terrainSculptMode_.AddItem("SMOOTH", static_cast<std::uint64_t>(bridge::TerrainSculptMode::Smooth));
        terrainSculptMode_.AddItem("FLATTEN", static_cast<std::uint64_t>(bridge::TerrainSculptMode::Flatten));
        terrainSculptMode_.SetTooltip("Choose how dragging the left mouse button changes terrain.");
        terrainSculptMode_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            DisableTerrainPropBrush();
            terrainSculptModeValue_ = static_cast<bridge::TerrainSculptMode>(args.userdata);
            terrainRiverBrushActive_ = false;
            DisableWd01VegetationBrush();
            if (session_ && session_->Scenes().GetScene().terrains.GetCount()==1)
            {
                session_->Selection().Select(session_->Scenes().GetScene().terrains.GetEntity(0));
                SyncGizmoSelection();RefreshInspector();RefreshStatus();
            }
        });
        inspectorPanel_.AddWidget(&terrainSculptMode_);
        const auto createBrushSlider = [this](RenegadeSlider& slider, const char* name,
            const char* label, const char* tooltip, float minimum, float maximum,
            float value, float steps, float* target)
        {
            slider.Create(minimum, maximum, value, steps, name, label);
            slider.SetTooltip(tooltip);
            const auto update = [this, target](const float value)
            {
                *target = value;
                std::ostringstream brush;
                brush << "BRUSH // SIZE " << std::fixed
                      << std::setprecision(0) << terrainBrushRadiusValue_
                      << " // STRENGTH " << std::setprecision(2)
                      << terrainBrushStrengthValue_;
                terrainBrushReadout_.SetText(brush.str());
            };
            slider.OnValuePreview(update);
            slider.OnValueCommitted(update);
            inspectorPanel_.AddWidget(&slider);
        };
        createBrushSlider(terrainBrushRadius_, "Terrain Brush Radius", "BRUSH SIZE",
            "Radius of the brush in world units.", 1.0f, 100.0f, 12.0f, 990.0f, &terrainBrushRadiusValue_);
        createBrushSlider(terrainBrushStrength_, "Terrain Brush Strength", "STRENGTH",
            "Height change applied while dragging.", 0.05f, 5.0f, 1.0f, 990.0f, &terrainBrushStrengthValue_);
        createBrushSlider(terrainBrushFalloff_, "Terrain Brush Falloff", "FALLOFF",
            "Zero is soft; one concentrates the effect at the centre.", 0.0f, 1.0f, 0.55f, 1000.0f, &terrainBrushFalloffValue_);

        terrainBrushReadout_.Create("Terrain Brush Readout");
        terrainBrushReadout_.SetText("BRUSH // SIZE 12 // STRENGTH 1.00");
        inspectorPanel_.AddWidget(&terrainBrushReadout_);
        terrainStrokeDiagnostic_.Create("Terrain Stroke Diagnostic");
        terrainStrokeDiagnostic_.SetText("LAST STROKE // READY");
        inspectorPanel_.AddWidget(&terrainStrokeDiagnostic_);

        CreateZoneControls();
        CreateWaterfallControls();
        createSectionLabel(terrainRiverLabel_, "Terrain River Section",
            "WATER // DRAG TO DRAW RIVER");
        terrainRiverBrushButton_.Create("Draw River Water");
        terrainRiverBrushButton_.SetText("DRAW RIVER");
        terrainRiverBrushButton_.SetTooltip(
            "Arm river drawing, then left-drag across terrain to create a "
            "water-material spline. Release to finish one Undo/Redo step. "
            "Then select the new River Water and click LINK / UPDATE BED to cut the channel. "
            "New terrain supports shallow beds directly; deeper cuts may need ALLOW DEEPER BEDS +10M.");
        terrainRiverBrushButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            DisableTerrainPropBrush();
            riverDrawingReceiver_.clear();riverDrawingControl_.clear();
            terrainRiverBrushActive_ = !terrainRiverBrushActive_;
            if (terrainRiverBrushActive_)
                DisableWd01VegetationBrush();
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverBrushButton_.SetText(
                terrainRiverBrushActive_ ? "STOP RIVER" : "DRAW RIVER");
            terrainRiverStatus_.SetText(
                terrainRiverBrushActive_
                    ? "RIVER // DRAG ON TERRAIN TO DRAW"
                    : "RIVER // READY");
        });
        inspectorPanel_.AddWidget(&terrainRiverBrushButton_);
        terrainRiverWidth_.Create(1.0f, 50.0f, 8.0f, 490.0f,
            "River Width", "RIVER WIDTH");
        terrainRiverWidth_.SetTooltip(
            "Total generated river ribbon width in world metres.");
        terrainRiverWidth_.OnValuePreview([this](float value)
        {
            terrainRiverWidthValue_ = value;
        });
        terrainRiverWidth_.OnValueCommitted([this](float value)
        {
            terrainRiverWidthValue_ = value;
        });
        inspectorPanel_.AddWidget(&terrainRiverWidth_);
        terrainRiverCarveDepth_.Create(0.1f, 3.0f, bridge::DefaultRiverBedDepthMeters, 490.0f,
            "Riverbed Depth", "BED DEPTH");
        terrainRiverCarveDepth_.SetTooltip(
            "Depth in metres below the river surface. This cannot extend "
            "below the authored terrain's heightmap minimum.");
        terrainRiverCarveDepth_.OnValuePreview([this](float value)
        {
            terrainRiverCarveDepthValue_ = value;
        });
        terrainRiverCarveDepth_.OnValueCommitted([this](float value)
        {
            terrainRiverCarveDepthValue_ = value;
            QueueSelectedRiverLayer(true);
        });
        inspectorPanel_.AddWidget(&terrainRiverCarveDepth_);
        terrainRiverCarveBank_.Create(0.5f, 15.0f, bridge::DefaultRiverBankWidthMeters, 490.0f,
            "Riverbank Width", "BANK WIDTH");
        terrainRiverCarveBank_.SetTooltip(
            "Extra metres beyond the water's edge to blend the riverbed "
            "back into the existing sculpted terrain.");
        terrainRiverCarveBank_.OnValuePreview([this](float value)
        {
            terrainRiverCarveBankValue_ = value;
        });
        terrainRiverCarveBank_.OnValueCommitted([this](float value)
        {
            terrainRiverCarveBankValue_ = value;
            QueueSelectedRiverLayer(true);
        });
        inspectorPanel_.AddWidget(&terrainRiverCarveBank_);
        terrainRiverFitButton_.Create("Fit Mountain Stream");
        terrainRiverFitButton_.SetText("FIT MOUNTAIN STREAM + BED");
        terrainRiverFitButton_.SetTooltip(
            "Explicitly fit a downhill water surface below both banks and link the channel. "
            "Adds editable points; Undo restores the previous river and sculpt. "
            "No automatic fitting on load or drawing. Refit after moving points. "
            "Cliffs, excessive cuts, unsupported scale and terrain boundaries are refused.");
        terrainRiverFitButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverLayer(true, true); });
        inspectorPanel_.AddWidget(&terrainRiverFitButton_);
        terrainRiverReflectionAlignButton_.Create("Align Native Water Reflection");
        terrainRiverReflectionAlignButton_.SetText("ALIGN WATER REFLECTION (TEST)");
        terrainRiverReflectionAlignButton_.SetTooltip(
            "Optional native-Wicked WATER correction for a near-planar downhill river. "
            "Aligns the root reflection orientation while preserving its existing "
            "world-space spline points and linked bed. Undoable. No automatic "
            "changes on opening, drawing or fitting rivers. Flat streams, "
            "waterfalls, sharp grade changes and already rotated rivers are refused. "
            "BACK UP YOUR SCENE BEFORE TESTING; inspect visually before saving.");
        terrainRiverReflectionAlignButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverReflectionAlignment(); });
        inspectorPanel_.AddWidget(&terrainRiverReflectionAlignButton_);
        terrainRiverRockyBedButton_.Create("Paint Rocky Riverbed");
        terrainRiverRockyBedButton_.SetText("PAINT ROCKY BED (TEST)");
        terrainRiverRockyBedButton_.SetTooltip(
            "Apply your supplied 2K Rocky Rugged Terrain PBR as a new FIFTH "
            "material layer on the actual carved terrain. This does not "
            "replace existing grass or sculpt, does not change WATER shader, "
            "and is Undoable. Requires a linked riverbed and a single finite "
            "terrain with four original slots and an optional shared rocky "
            "layer. Multiple rivers can share it. Not automatically repainted after "
            "spline edits; inspect in a COPIED project before saving.");
        terrainRiverRockyBedButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverRockyBed(); });
        inspectorPanel_.AddWidget(&terrainRiverRockyBedButton_);
        terrainRiverCarveButton_.Create("Link Riverbed");
        terrainRiverCarveButton_.SetText("LINK / UPDATE BED");
        terrainRiverCarveButton_.SetTooltip(
            "Cut a channel while retaining the sculpted landscape beneath it. "
            "Moving spline points updates the channel; Remove Bed restores the base. "
            "Use Allow Deeper Beds first if the channel exceeds the height range.");
        terrainRiverCarveButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverLayer(true); });
        inspectorPanel_.AddWidget(&terrainRiverCarveButton_);
        terrainRiverUnlinkButton_.Create("Remove Riverbed");
        terrainRiverUnlinkButton_.SetText("REMOVE BED");
        terrainRiverUnlinkButton_.SetTooltip(
            "Remove this river's channel and restore the sculpted base beneath it. "
            "The water and other linked channels remain. Undo restores the channel.");
        terrainRiverUnlinkButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverLayer(false); });
        inspectorPanel_.AddWidget(&terrainRiverUnlinkButton_);
        terrainRiverFlowSlowerButton_.Create("Slower River Flow");
        terrainRiverFlowSlowerButton_.SetText("FLOW // SLOWER");
        terrainRiverFlowSlowerButton_.SetTooltip("Reduce this river's animated surface-flow speed. Undoable.");
        terrainRiverFlowSlowerButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverFlow(-1); });
        inspectorPanel_.AddWidget(&terrainRiverFlowSlowerButton_);
        terrainRiverFlowFasterButton_.Create("Faster River Flow");
        terrainRiverFlowFasterButton_.SetText("FLOW // FASTER");
        terrainRiverFlowFasterButton_.SetTooltip("Increase this river's animated surface-flow speed. Undoable.");
        terrainRiverFlowFasterButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverFlow(1); });
        inspectorPanel_.AddWidget(&terrainRiverFlowFasterButton_);
        terrainRiverFlowReverseButton_.Create("Reverse River Flow");
        terrainRiverFlowReverseButton_.SetText("FLOW // REVERSE");
        terrainRiverFlowReverseButton_.SetTooltip("Reverse the river's longitudinal animated normal-map flow. Undoable.");
        terrainRiverFlowReverseButton_.OnClick([this](const wi::gui::EventArgs&)
        { QueueSelectedRiverFlow(0); });
        inspectorPanel_.AddWidget(&terrainRiverFlowReverseButton_);
        terrainRiverFlowSpeed_.Create(0.00025f, 0.01f, 0.001f, 975.0f,
            "River Surface Flow Speed", "FLOW SPEED");
        terrainRiverFlowSpeed_.SetTooltip("Longitudinal normal-map animation speed for this river. Set its angle with SCROLL DIRECTION or use FLOW // REVERSE. Undoable; not a physical current.");
        terrainRiverFlowSpeed_.OnValueCommitted([this](float speed)
        { QueueSelectedRiverFlow(2, speed); });
        inspectorPanel_.AddWidget(&terrainRiverFlowSpeed_);
        terrainRiverFlowDirection_.Create(0,360,0,360,"River Scroll Direction","SCROLL DIRECTION (DEG)");
        terrainRiverFlowDirection_.SetTooltip("Scroll angle relative to the drawn stream: 0 source-to-outlet; 180 reverse; 90/270 across. Native water waves retain their built-in cross-ripples. Surface animation, not a physical current.");
        terrainRiverFlowDirection_.OnValueCommitted([this](float degrees){QueueSelectedRiverFlow(3,degrees);});
        inspectorPanel_.AddWidget(&terrainRiverFlowDirection_);
        InitializeRiverFlowV2();
        // Wicked WATER alpha is a depth-fog coefficient, not ordinary alpha
        // blending (objectHF.hlsli computes exp(-depth * color.a)). Present
        // its inverse as intuitive CLARITY: 0 murky, 1 clear.
        const bridge::RiverWaterMaterialState stockRiverWater;
        const float riverChannelDefaults[5] = {
            stockRiverWater.tintOpacity.x,
            stockRiverWater.tintOpacity.y,
            stockRiverWater.tintOpacity.z,
            1.0f - stockRiverWater.tintOpacity.w, stockRiverWater.normalStrength};
        constexpr const char* riverChannelLabels[5] = {"WATER RED", "WATER GREEN", "WATER BLUE", "WATER CLARITY", "SURFACE RIPPLE STRENGTH"};
        for (std::size_t i = 0; i < terrainRiverAppearance_.size(); ++i)
        {
            auto& slider = terrainRiverAppearance_[i];
            slider.Create(0.0f, i==4?3.0f:1.0f, riverChannelDefaults[i], 1000.0f,
                std::string("River ") + riverChannelLabels[i], riverChannelLabels[i]);
            slider.SetTooltip(i == 3 ? "Clarity in the original 0-1 range. Shallow rivers can remain clear even at zero. For much stronger muddy or peaty water use ADVANCED MURKINESS directly below; both controls change the SAME native WATER fog density and synchronize. Undoable."
                : i == 4 ? "Normal-map ripple strength: 0 = flat; 3 = strong. Saved per river and undoable."
                : "Native water-material surface tint channel. Changes are saved with the river and undoable.");
            slider.OnValueCommitted([this, i](float value)
            { QueueSelectedRiverAppearance(static_cast<int>(i), value); });
            inspectorPanel_.AddWidget(&slider);
        }
        terrainRiverFogDensity_.Create(0.f,16.f,
            stockRiverWater.tintOpacity.w,1000.f,
            "River Native Water Optical Density",
            "ADVANCED MURKINESS");
        terrainRiverFogDensity_.SetTooltip(
            "Wicked's existing WATER depth-fog coefficient (0-16 / metre). "
            "Same underlying setting as Water Clarity, but extends beyond its "
            "0-1 range. 0 = clear, 3 = murky, 8 = very murky even in shallow "
            "water. It does not change ripples, surface geometry or reflection "
            "orientation. Higher values can look much darker in deep water. "
            "Undoable and saved per river. Moving Clarity resets to the basic range.");
        terrainRiverFogDensity_.OnValueCommitted([this](float density)
        { QueueSelectedRiverAppearance(5,density); });
        inspectorPanel_.AddWidget(&terrainRiverFogDensity_);
        terrainRiverExtendFloorButton_.Create("Allow Deeper Riverbeds");
        terrainRiverExtendFloorButton_.SetText("ALLOW DEEPER BEDS +10M");
        terrainRiverExtendFloorButton_.SetTooltip(
            "Explicitly extend this finite terrain's R16 elevation range "
            "10 metres downward, without moving its surface or repainting "
            "its masks. Use for cuts beyond the current minimum elevation. "
            "Undoable; slightly reduces height encoding precision.");
        terrainRiverExtendFloorButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (session_ == nullptr || testLevelRuntime_.IsActive() ||
                !terrainWorkspaceActive_) return;
            auto& scene = session_->Scenes().GetScene();
            if (scene.terrains.GetCount() != 1)
            {
                terrainRiverStatus_.SetText("RANGE // REQUIRE ONE TERRAIN");
                return;
            }
            const auto terrainEntity = scene.terrains.GetEntity(0);
            const auto* terrain = scene.terrains.GetComponent(terrainEntity);
            if (terrain == nullptr) return;
            const float requestedMinimum = terrain->bottomLevel - 10.0f;
            const auto sceneRevision = session_->Scenes().Revision();
            terrainRiverStatus_.SetText("RANGE // QUEUED");
            studioChrome_.SetStatusText(
                "RIVERBED // Preparing +10m height-range extension (not a carve)");
            wi::eventhandler::Subscribe_Once(
                wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, sceneRevision, terrainEntity, requestedMinimum]
                (std::uint64_t)
            {
                if (session_ == nullptr || testLevelRuntime_.IsActive() ||
                    !terrainWorkspaceActive_ ||
                    sceneRevision != session_->Scenes().Revision())
                    return;
                auto& scene = session_->Scenes().GetScene();
                auto* terrain = scene.terrains.GetComponent(terrainEntity);
                if (terrain == nullptr ||
                    std::abs(terrain->bottomLevel -
                        (requestedMinimum + 10.0f)) > 0.0001f)
                    return;
                if (!session_->Commands().Execute(
                        std::make_unique<bridge::SetTerrainHeightFloorCommand>(
                            scene, terrainEntity, requestedMinimum)))
                {
                    terrainRiverStatus_.SetText(
                        "RANGE // UNSAFE OR INCOMPLETE TERRAIN");
                    studioChrome_.SetStatusText(
                        "RIVERBED RANGE NOT CHANGED // Terrain must be finite and fully generated");
                    return;
                }
                terrainRiverStatus_.SetText(
                    "RANGE // 10M LOWER // UNDO READY");
                RefreshStatus();
                studioChrome_.SetStatusText(
                    "RIVERBED RANGE READY // Now select River Water and press LINK / UPDATE BED");
            });
        });
        inspectorPanel_.AddWidget(&terrainRiverExtendFloorButton_);
        terrainRiverStatus_.Create("River Brush Status");
        terrainRiverStatus_.SetText("RIVER // READY");
        inspectorPanel_.AddWidget(&terrainRiverStatus_);

        CreateWd01VegetationControls();
        CreateTerrainPropControls();

        focusButton_.Create("Focus Selected");
        focusButton_.SetText("FOCUS [F]");
        focusButton_.SetTooltip("Frame the selected entity in the viewport");
        focusButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::FocusSelection);
        });
        inspectorPanel_.AddWidget(&focusButton_);

        duplicateButton_.Create("Duplicate Selected");
        duplicateButton_.SetText("DUPLICATE");
        duplicateButton_.SetTooltip("Duplicate selected entity (Ctrl+D)");
        duplicateButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::DuplicateSelection);
        });
        inspectorPanel_.AddWidget(&duplicateButton_);

        deleteButton_.Create("Delete Selected");
        deleteButton_.SetText("DELETE");
        deleteButton_.SetTooltip("Delete selected entity (Delete)");
        deleteButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::DeleteSelection);
        });
        inspectorPanel_.AddWidget(&deleteButton_);

        undoButton_.Create("Undo Transform");
        undoButton_.SetText("UNDO");
        undoButton_.SetSize(XMFLOAT2(92.0f, 28.0f));
        undoButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::Undo);
        });
        inspectorPanel_.AddWidget(&undoButton_);

        redoButton_.Create("Redo Transform");
        redoButton_.SetText("REDO");
        redoButton_.SetSize(XMFLOAT2(92.0f, 28.0f));
        redoButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::Redo);
        });
        inspectorPanel_.AddWidget(&redoButton_);

        saveButton_.Create("Save Scene");
        saveButton_.SetText("SAVE");
        saveButton_.SetSize(XMFLOAT2(92.0f, 28.0f));
        saveButton_.SetTooltip("Save the current scene (Ctrl+S)");
        saveButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::SaveScene);
        });
        inspectorPanel_.AddWidget(&saveButton_);

        saveAsButton_.Create("Save Scene As");
        saveAsButton_.SetText("SAVE AS...");
        saveAsButton_.SetSize(XMFLOAT2(112.0f, 28.0f));
        saveAsButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::SaveSceneAs);
        });
        inspectorPanel_.AddWidget(&saveAsButton_);

        reopenButton_.Create("Reopen Scene");
        reopenButton_.SetText("REOPEN");
        reopenButton_.SetSize(XMFLOAT2(92.0f, 28.0f));
        reopenButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            RequestDiagnosticAction(EditorAction::ReopenScene);
        });
        inspectorPanel_.AddWidget(&reopenButton_);

        contentPanel_.Create(
            "Content Browser",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        contentPanel_.SetShadowRadius(8.0f);
        GetGUI().AddWidget(&contentPanel_);

        contentLabel_.Create("Content Browser Title");
        contentLabel_.SetText("CONTENT // PROJECT ASSETS");
        contentLabel_.font.params.size = 16;
        contentLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        contentPanel_.AddWidget(&contentLabel_);

        contentPlaceholder_.Create("Content Browser Placeholder");
        contentPlaceholder_.SetText(
            "No assets imported yet.\n\n"
            "Asset import and the project-aware browser are not built. Until "
            "they are, scenes are authored from the generated Proving Ground "
            "and edited in the viewport.");
        contentPlaceholder_.SetFitTextEnabled(true);
        contentPlaceholder_.font.params.color = HologramMuted;
        contentPlaceholder_.font.params.size = 14;
        contentPanel_.AddWidget(&contentPlaceholder_);

        // The proof slice is a Renegade-owned renderer. It is added after the
        // legacy widgets so it sits behind future interactive components in
        // wiGUI's back-to-front render order. The legacy workspace panels are
        // hidden by SetProjectHubVisible(); they are retained temporarily as
        // a behavioural reference, not used as the finished presentation.
        studioChrome_.Create();
        studioChrome_.OnHierarchySelected(
            [this](const std::uint64_t entity, const bool frameWholeObject)
        {
            if (session_ == nullptr)
            {
                return;
            }
            SelectHierarchyObject(*session_,static_cast<wi::ecs::Entity>(entity),
                wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
                wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT),
                editingSceneRevision_==session_->Scenes().Revision()?editingAssembly_:wi::ecs::INVALID_ENTITY);
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            studioChrome_.OnSceneSelectionChanged();
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
            if (frameWholeObject)
                FocusSelection();
        });
        studioChrome_.OnToolSelected([this](const int tool)
        {
            pendingAction_ = tool == 0
                ? EditorAction::SelectTool
                : tool == 1
                    ? EditorAction::TranslateTool
                    : tool == 2
                        ? EditorAction::RotateTool
                        : EditorAction::ScaleTool;
        });
        studioChrome_.OnAction(
            [this](const RenegadeStudioChrome::Action action)
        {
            if (action == RenegadeStudioChrome::Action::ProjectHub ||
                action == RenegadeStudioChrome::Action::SceneWorkspace ||
                action == RenegadeStudioChrome::Action::EnvironmentWorkspace ||
                action == RenegadeStudioChrome::Action::TerrainWorkspace ||
                action == RenegadeStudioChrome::Action::VegetationWorkspace ||
                action == RenegadeStudioChrome::Action::RenderWorkspace)
            {
                ResetS1BInspectorDisclosure();
            }
            switch (action)
            {
            case RenegadeStudioChrome::Action::ProjectHub:
                RequestDiagnosticAction(EditorAction::ProjectHub);
                break;
            case RenegadeStudioChrome::Action::OpenScene:
                RequestDiagnosticAction(EditorAction::OpenScene);
                break;
            case RenegadeStudioChrome::Action::Save:
                RequestDiagnosticAction(EditorAction::SaveScene);
                break;
            case RenegadeStudioChrome::Action::SaveAs:
                RequestDiagnosticAction(EditorAction::SaveSceneAs);
                break;
            case RenegadeStudioChrome::Action::Reopen:
                RequestDiagnosticAction(EditorAction::ReopenScene);
                break;
            case RenegadeStudioChrome::Action::Undo:
                RequestDiagnosticAction(EditorAction::Undo);
                break;
            case RenegadeStudioChrome::Action::Redo:
                RequestDiagnosticAction(EditorAction::Redo);
                break;
            case RenegadeStudioChrome::Action::GroupSelection: pendingAction_=EditorAction::GroupSelection;break;
            case RenegadeStudioChrome::Action::EditGroupPieces: pendingAction_=EditorAction::EditGroupPieces;break;
            case RenegadeStudioChrome::Action::FinishGroupEdit: pendingAction_=EditorAction::FinishGroupEdit;break;
            case RenegadeStudioChrome::Action::SaveGroupPrefab: pendingAction_=EditorAction::SaveGroupPrefab;break;
            case RenegadeStudioChrome::Action::UnpackGroup: pendingAction_=EditorAction::UnpackGroup;break;
            case RenegadeStudioChrome::Action::Duplicate:
                RequestDiagnosticAction(EditorAction::DuplicateSelection);
                break;
            case RenegadeStudioChrome::Action::Delete:
                RequestDiagnosticAction(EditorAction::DeleteSelection);
                break;
            case RenegadeStudioChrome::Action::CreatePointLight:
                pendingLightType_ = wi::scene::LightComponent::POINT;
                RequestDiagnosticAction(EditorAction::CreateLight);
                break;
            case RenegadeStudioChrome::Action::CreateSpotLight:
                pendingLightType_ = wi::scene::LightComponent::SPOT;
                RequestDiagnosticAction(EditorAction::CreateLight);
                break;
            case RenegadeStudioChrome::Action::CreateDirectionalLight:
                pendingLightType_ = wi::scene::LightComponent::DIRECTIONAL;
                RequestDiagnosticAction(EditorAction::CreateLight);
                break;
            case RenegadeStudioChrome::Action::OpenDialogue:
                if(session_&&!projectHubVisible_&&!testLevelRuntime_.IsActive()){dialogueEditor_.SetPos({std::max(8.0f,(GetLogicalWidth()-1150)*.5f),32});dialogueEditor_.Open(*session_,*this);}
                break;
            case RenegadeStudioChrome::Action::CreateRectangleLight:
                pendingLightType_ = wi::scene::LightComponent::RECTANGLE;
                RequestDiagnosticAction(EditorAction::CreateLight);
                break;
            case RenegadeStudioChrome::Action::CreateZone:
            case RenegadeStudioChrome::Action::CreateLocationZone:
                if (session_ && !testLevelRuntime_.IsActive() && !projectHubVisible_)
                {
                    SetEnvironmentWorkspaceActive(false);
                    SetTerrainWorkspaceActive(false);
                    SetRenderWorkspaceActive(false);
                    CancelLightPlacement();
                    particlePlacementActive_ = false;
                    DisableWd01VegetationBrush();
                    DisableTerrainPropBrush();
                    studioChrome_.PrepareViewportPlacement();
                    zonePlacementPreset_=action==RenegadeStudioChrome::Action::CreateLocationZone?bridge::zones::Behaviour::Location:bridge::zones::Behaviour::Trigger;
                    zonePlacing_ = true;
                    studioChrome_.SetStatusText("ZONE // CLICK GROUND TO PLACE // RIGHT CLICK TO CANCEL");
                }
                break;
            case RenegadeStudioChrome::Action::CreatePlayerStart:
                RequestDiagnosticAction(EditorAction::CreatePlayerStart);
                break;
            case RenegadeStudioChrome::Action::CreateCamera:
                RequestDiagnosticAction(EditorAction::CreateCamera);
                break;
            case RenegadeStudioChrome::Action::CreateDecal:
                RequestDiagnosticAction(EditorAction::CreateDecal);
                break;
            case RenegadeStudioChrome::Action::CreateEnvironmentProbe:
                RequestDiagnosticAction(EditorAction::CreateEnvironmentProbe);
                break;
            case RenegadeStudioChrome::Action::CreateProjectile:
                OpenProjectileAssetEditor();
                break;
            case RenegadeStudioChrome::Action::OpenWeaponEditor:
                if(session_ && session_->Projects().HasProject() && !testLevelRuntime_.IsActive())
                    OpenWeaponWorkspacePicker();
                break;
            case RenegadeStudioChrome::Action::PlaceVehiclePrefab:
            case RenegadeStudioChrome::Action::PlaceEnvironmentModel:
            {
                if (!session_ || !session_->Projects().HasProject() || testLevelRuntime_.IsActive()) break;
                const auto project = session_->Projects().CurrentProject();
                const auto revision = session_->Scenes().Revision();
                const bool vehicle = action == RenegadeStudioChrome::Action::PlaceVehiclePrefab;
                const std::string title = vehicle ? "Vehicle prefabs" : "Environment models";
                const auto library = fs::u8path(wi::helper::GetExecutablePath()).parent_path() / (vehicle ? "Content/Vehicles" : "Content/EnvironmentPacks");
                if (!fs::is_directory(library)) {
                    ShowStudioMessageBox("This stock library is missing from the Studio installation.", title);
                    break;
                }
                const auto choose = vehicle ? ChooseStockVehiclePrefab : ChooseStockEnvironmentModel;
                choose([this, project, revision, library, vehicle, title](std::string selection) {
                    if (selection.empty()) return;
                    detail::QueueCreatorAssetFrameMutation([this, project, revision, library, selection, vehicle, title](uint64_t) {
                        if (!session_ || !session_->Projects().HasProject() || testLevelRuntime_.IsActive() ||
                            session_->Projects().CurrentProject().projectId != project.projectId ||
                            session_->Scenes().Revision() != revision) return;
                        const auto adopt = vehicle ? bridge::AdoptStockVehiclePrefab : bridge::AdoptStockEnvironmentModel;
                        const auto result = adopt(library, fs::u8path(selection),
                            project.rootPath, project.projectId);
                        if (!result.succeeded) { ShowStudioMessageBox(result.error, title); return; }
                        RefreshAssetBrowser();
                        BeginCreatorAssetPlacement(result.assetId, fs::u8path(selection).stem().u8string());
                    });
                });
                break;
            }
            case RenegadeStudioChrome::Action::ImportVehicleModel:
                OpenStaticModelImporter(false, true);
                break;
            case RenegadeStudioChrome::Action::ImportStaticGlb:
                OpenStaticModelImporter();
                break;
            case RenegadeStudioChrome::Action::Focus:
                RequestDiagnosticAction(EditorAction::FocusSelection);
                break;
            case RenegadeStudioChrome::Action::ViewShaded:
                SetEditorViewMode(0); break;
            case RenegadeStudioChrome::Action::ViewWireframe:
                SetEditorViewMode(1); break;
            case RenegadeStudioChrome::Action::ViewWireframeOverlay:
                SetEditorViewMode(2); break;
            case RenegadeStudioChrome::Action::ToggleGrid:
                RequestDiagnosticAction(EditorAction::ToggleGrid);
                break;
            case RenegadeStudioChrome::Action::EnvironmentWorkspace:
                RequestDiagnosticAction(EditorAction::OpenEnvironmentWorkspace);
                break;
            case RenegadeStudioChrome::Action::VegetationWorkspace:
                RequestDiagnosticAction(EditorAction::OpenVegetationWorkspace);
                break;
            case RenegadeStudioChrome::Action::TerrainWorkspace:
                RequestDiagnosticAction(EditorAction::OpenTerrainWorkspace);
                break;
            case RenegadeStudioChrome::Action::RenderWorkspace:
                RequestDiagnosticAction(EditorAction::OpenRenderWorkspace);
                break;
            case RenegadeStudioChrome::Action::SceneWorkspace:
                RequestDiagnosticAction(EditorAction::OpenSceneWorkspace);
                break;
            case RenegadeStudioChrome::Action::TestLevelPlay:
                RequestDiagnosticAction(EditorAction::StartTestLevel);
                break;
            case RenegadeStudioChrome::Action::TestLevelStop:
                RequestDiagnosticAction(EditorAction::StopTestLevel);
                break;
            case RenegadeStudioChrome::Action::BuildWindowsGame:
                RequestDiagnosticAction(EditorAction::BuildWindowsGame);
                break;
            case RenegadeStudioChrome::Action::ToggleAssistant:
                LaunchLivingCoreFromStudio();
                break;
            }
        });
        studioChrome_.OnDrawerChanged([this](const int tab)
        {
            if (tab >= 0)
            {
                lastDrawerTab_ = tab;
            }
            if (tab == 0)
            {
                RefreshAssetBrowser();
            }
            if (session_ == nullptr)
            {
                return;
            }
            auto& projects = session_->Projects();
            projects.SetEditorPreference("drawer_open", tab >= 0);
            for (int index = 0; index < 4; ++index)
            {
                projects.SetEditorPreference(
                    "drawer_tab_" + std::to_string(index),
                    lastDrawerTab_ == index);
            }
        });
        studioChrome_.OnAssetBrowserFolderSelected(
            [this](const std::string& relativePath)
        {
            SelectAssetBrowserFolder(relativePath);
        });
        studioChrome_.OnAssetBrowserItemSelected(
            [this](const std::string& relativePath)
        {
            SelectAssetBrowserItem(relativePath);
        });
        studioChrome_.OnCreatorAssetPlaceRequested(
            [this](
                const bridge::StableId& assetId,
                const std::string& label)
        {
            BeginCreatorAssetPlacement(assetId, label);
        });
        studioChrome_.onInstalledAssetUse = [this](const std::string& key, bool drop, float x, float y)
        {
            if (!session_ || !session_->Projects().HasProject() || testLevelRuntime_.IsActive() ||
                (drop && !IsPointerOverViewport(XMFLOAT4(x,y,0,0)))) return;
            const auto project=session_->Projects().CurrentProject();
            const auto revision=session_->Scenes().Revision();
            const auto path=fs::u8path(key);
            auto part=path.begin();
            if(part==path.end() || *part++!="Stock" || part==path.end()) return;
            const auto kind=*part++;
            fs::path relative;
            for(;part!=path.end();++part) relative/=*part;
            const auto content=fs::u8path(wi::helper::GetExecutablePath()).parent_path()/"Content";
            studioChrome_.SetStatusText("PREPARING // "+relative.stem().u8string());
            detail::QueueCreatorAssetFrameMutation([this,project,revision,kind,relative,content,drop,x,y](uint64_t)
            {
                if (!session_ || !session_->Projects().HasProject() || session_->Projects().CurrentProject().projectId!=project.projectId ||
                    session_->Scenes().Revision()!=revision || testLevelRuntime_.IsActive()) return;
                if (kind == "Resources")
                {
                    const auto source = content/relative;
                    std::string selected, error;
                    try
                    {
                        if (relative.filename()=="renegade-ui-package.json")
                        {
                            bridge::ScreenPortableAdoptionResult adopted;
                            if (bridge::AdoptPortableScreenPackage(project.rootPath,project.projectId,
                                    source.parent_path().u8string(),adopted,error)) selected = adopted.pathHint;
                        }
                        else if (*relative.begin()=="ScriptLibrary" && relative.extension()==".lua")
                        {
                            auto folder=source.parent_path();
                            while (folder!=content/"ScriptLibrary" && !fs::is_regular_file(folder/bridge::ScriptLibraryPackageFilename))
                                folder=folder.parent_path();
                            bridge::ScriptLibraryAdoptionResult adopted;
                            if (bridge::ScriptLibraryService().AdoptEntry(project.rootPath,
                                    (folder/bridge::ScriptLibraryPackageFilename).u8string(),
                                    source.lexically_relative(folder).generic_u8string(),adopted,error))
                                selected=adopted.projectSourcePath;
                        }
                        else
                        {
                            const auto hint=fs::path("Content/Stock Resources")/relative;
                            const auto resolved=bridge::ResolveDependencyPath(project.rootPath,hint.generic_u8string());
                            if (!resolved.accepted) throw std::runtime_error("Stock resource destination is outside this project.");
                            const auto destination=fs::u8path(resolved.absolutePath);
                            if (!fs::is_regular_file(destination))
                            {
                                fs::create_directories(destination.parent_path());
                                const auto staged=destination.parent_path()/fs::u8path(".stock-"+bridge::GenerateStableId()+".tmp");
                                struct Cleanup { fs::path file; ~Cleanup(){std::error_code ec;fs::remove(file,ec);} } cleanup{staged};
                                fs::copy_file(source,staged);
                                if (!MoveFileExW(staged.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH) &&
                                    !fs::is_regular_file(destination)) throw std::runtime_error("Could not publish stock resource.");
                            }
                            selected=hint.generic_u8string();
                        }
                    }
                    catch (const std::exception& failure) { error=failure.what(); }
                    if (selected.empty()) studioChrome_.SetStatusText("STOCK RESOURCE // "+error);
                    else
                    {
                        SelectAssetBrowserFolder(fs::u8path(selected).parent_path().generic_u8string());
                        SelectAssetBrowserItem(selected);
                    }
                    return;
                }
                bridge::ModelImportCommitResult result;
                if (installedAssetProject_ != project.projectId)
                {
                    installedAssetIds_.clear();
                    installedAssetProject_ = project.projectId;
                }
                const auto key = (kind/relative).generic_u8string();
                const auto cached = installedAssetIds_.find(key);
                if (cached != installedAssetIds_.end())
                {
                    bridge::AssetRegistry registry;
                    if (bridge::ReadAssetRegistry(project.rootPath,project.projectId,registry,result.error))
                    {
                        for (const auto& record : registry.records)
                            if (record.assetId == cached->second && record.sourceAvailable &&
                                fs::is_regular_file(fs::u8path(project.rootPath)/fs::u8path(record.projectRelativePath)))
                            {
                                result.assetId = record.assetId;
                                result.assetProjectRelativePath = record.projectRelativePath;
                                result.succeeded = true;
                                break;
                            }
                    }
                    if (!result.succeeded) installedAssetIds_.erase(cached);
                }
                const auto finish = [this,project,revision,key,relative,drop,x,y](const bridge::ModelImportCommitResult& adopted)
                {
                    if (!adopted.succeeded) { studioChrome_.SetStatusText("STOCK ASSET // "+adopted.error); return; }
                    installedAssetIds_[key] = adopted.assetId;
                    if (drop) detail::QueueCreatorAssetDrop(adopted.assetId,adopted.assetProjectRelativePath,x,y);
                    else BeginCreatorAssetPlacement(adopted.assetId,relative.stem().u8string());
                };
                if (!result.succeeded && kind == "Environments")
                {
                    const auto library = content/"EnvironmentPacks";
                    pendingStockPreparations.push_back([this,project,revision,library,relative,finish]() -> StockCompletion {
                        auto prepared = std::make_shared<bridge::StockEnvironmentPreparation>();
                        try {
                            bridge::PrepareStockEnvironmentModel(library,library/relative,
                                project.rootPath,project.projectId,*prepared);
                        } catch (const std::exception& error) { prepared->result.error = error.what(); }
                        return [this,project,revision,prepared,finish]{
                            if (!session_ || !session_->Projects().HasProject() || testLevelRuntime_.IsActive() ||
                                session_->Projects().CurrentProject().projectId != project.projectId ||
                                session_->Scenes().Revision() != revision) return;
                            try { finish(bridge::CommitStockEnvironmentModel(*prepared)); }
                            catch (const std::exception& error) { studioChrome_.SetStatusText(error.what()); }
                        };
                    });
                    return;
                }
                try
                {
                    if (!result.succeeded && kind=="Weapons")
                    {
                        const auto stock=content/"WeaponEditor/Stock";
                        result.assetId=weapons::AdoptStockPickup(project.rootPath,stock,stock/relative,result.assetProjectRelativePath);
                        result.succeeded=true;
                    }
                    else if (!result.succeeded)
                    {
                        if (kind != "Vehicles") return;
                        const auto root = content/"Vehicles";
                        result = bridge::AdoptStockVehiclePrefab(root,root/relative,project.rootPath,project.projectId);
                    }
                }
                catch(const std::exception& e){result.error=e.what();}
                finish(result);
            });
        };
        studioChrome_.OnCreatorAssetDropped(
            [this](
                const bridge::StableId& assetId,
                const std::string& label,
                const float x,
                const float y)
        {
            DropCreatorAsset(assetId, label, x, y);
        });
        studioChrome_.OnLayoutChanged(
            [this](
                const float hierarchyWidth,
                const float inspectorWidth,
                const float drawerHeight,
                const bool finished)
        {
            workspaceLayoutDirty_ = true;
            if (!finished || session_ == nullptr)
            {
                return;
            }

            // ProjectService currently exposes durable boolean preferences.
            // Encode the three bounded pixel dimensions without bypassing the
            // service or leaking editor layout into project/scene data.
            auto& projects = session_->Projects();
            WriteLayoutPreference(
                projects,
                "hierarchy_width",
                static_cast<int>(std::round(hierarchyWidth)));
            WriteLayoutPreference(
                projects,
                "inspector_width",
                static_cast<int>(std::round(inspectorWidth)));
            WriteLayoutPreference(
                projects,
                "drawer_height",
                static_cast<int>(std::round(drawerHeight)));
            projects.SetEditorPreference("workspace_layout_saved", true);
        });
        // Audio is an independent top-level authoring surface. Keep the
        // accepted Inspector alive and untouched underneath it: Wicked's
        // Window::SetVisible(true) makes every child visible, so using parent
        // visibility as a z-order switch corrupts per-section Inspector state.
        // Register Audio ahead of the Inspector in Wicked's reverse render
        // order, then keep the chrome behind both authoring surfaces.
        GetGUI().RemoveWidget(&inspectorPanel_);
        GetGUI().AddWidget(&studioChrome_.AudioWorkspace());
        GetGUI().AddWidget(&inspectorPanel_);
        modelImportPanel_.Create("Model Importer");
        modelImportPanel_.SetSize(XMFLOAT2(560.0f, 610.0f));
        modelImportPreviewImage_.Create("Rendered Model Preview");
        modelImportPreviewImage_.SetText("");
        modelImportPreviewImage_.SetColor(wi::Color::White());
        modelImportPreviewImage_.SetPos(XMFLOAT2(20.0f, 35.0f));
        modelImportPreviewImage_.SetSize(XMFLOAT2(512.0f, 320.0f));
        modelImportPanel_.AddWidget(&modelImportPreviewImage_);
        importNavigationHint_.Create("Preview navigation");
        importNavigationHint_.SetText("RMB orbit   |   MMB pan   |   Wheel zoom   |   Shift for precision");
        modelImportPanel_.AddWidget(&importNavigationHint_);
        modelImportRotateLeft_.Create("Rotate Preview Left");
        modelImportRotateLeft_.SetText("ROTATE LEFT");
        modelImportRotateLeft_.SetPos(XMFLOAT2(20.0f, 365.0f));
        modelImportRotateLeft_.SetSize(XMFLOAT2(245.0f, 28.0f));
        modelImportRotateLeft_.OnClick([this](const wi::gui::EventArgs&) {
            if (modelImportPreview_) modelImportPreview_->Rotate(-XM_PIDIV4);
        });
        modelImportPanel_.AddWidget(&modelImportRotateLeft_);
        modelImportRotateRight_.Create("Rotate Preview Right");
        modelImportRotateRight_.SetText("ROTATE RIGHT");
        modelImportRotateRight_.SetPos(XMFLOAT2(285.0f, 365.0f));
        modelImportRotateRight_.SetSize(XMFLOAT2(245.0f, 28.0f));
        modelImportRotateRight_.OnClick([this](const wi::gui::EventArgs&) {
            if (modelImportPreview_) modelImportPreview_->Rotate(XM_PIDIV4);
        });
        modelImportPanel_.AddWidget(&modelImportRotateRight_);
        modelImportSummary_.Create("Model Import Summary");
        modelImportSummary_.SetPos(XMFLOAT2(20.0f, 405.0f));
        modelImportSummary_.SetSize(XMFLOAT2(480.0f, 85.0f));
        modelImportSummary_.SetFitTextEnabled(true);
        modelImportPanel_.AddWidget(&modelImportSummary_);
        modelImportMaterial_.Create("Model material");
        modelImportMaterial_.SetText("Material: ");
        modelImportMaterial_.SetPos({650,45}); modelImportMaterial_.SetSize({355,30});
        modelImportMaterial_.OnSelect([this](const wi::gui::EventArgs&) { RefreshModelImportTextureInfo(); });
        modelImportPanel_.AddWidget(&modelImportMaterial_);
        importMaterials_=std::make_shared<ImportMaterials>(*this);
        modelImportMapSlot_.Create("Material map slot");
        modelImportMapSlot_.SetText("Map: ");
        modelImportMapSlot_.SetPos({650,95}); modelImportMapSlot_.SetSize({355,30});
        for (const auto* name : {"Base colour / Albedo", "Normal", "Surface (packed AO / Roughness / Metalness)",
            "Emissive", "Displacement / Height", "Ambient occlusion", "Transmission",
            "Sheen colour", "Sheen roughness", "Clearcoat", "Clearcoat roughness",
            "Clearcoat normal", "Specular", "Anisotropy", "Transparency"})
            modelImportMapSlot_.AddItem(name);
        modelImportMapSlot_.OnSelect([this](const wi::gui::EventArgs&) { RefreshModelImportTextureInfo(); });
        modelImportPanel_.AddWidget(&modelImportMapSlot_);
        modelImportAssignMap_.Create("Assign material texture map");
        modelImportAssignMap_.SetText("CHOOSE / REPLACE MAP");
        modelImportAssignMap_.SetPos({575,145}); modelImportAssignMap_.SetSize({430,32});
        modelImportAssignMap_.OnClick([this](const wi::gui::EventArgs&) { AssignModelImportTexture(); });
        modelImportPanel_.AddWidget(&modelImportAssignMap_);
        modelImportMapInfo_.Create("Selected material map");
        modelImportMapInfo_.SetPos({575,195}); modelImportMapInfo_.SetSize({430,110});
        modelImportMapInfo_.SetFitTextEnabled(true);
        modelImportPanel_.AddWidget(&modelImportMapInfo_);
        modelImportWarnings_.Create("Source texture warnings");
        modelImportWarnings_.SetPos({575,330}); modelImportWarnings_.SetSize({430,300});
        modelImportWarnings_.SetFitTextEnabled(true);
        modelImportPanel_.AddWidget(&modelImportWarnings_);

        modelImportClip_.Create("Animation clip");
        modelImportClip_.SetPos(XMFLOAT2(110.0f, 470.0f));
        modelImportClip_.SetSize(XMFLOAT2(390.0f, 30.0f));
        modelImportClip_.OnSelect([this](const wi::gui::EventArgs& args) {
            if (!modelImportPreview_ || !modelImportPreview_->SelectClip(args.iValue - 1)) return;
            const auto clips = modelImportPreview_->Clips();
            const bool selected = args.iValue > 0 && size_t(args.iValue) <= clips.size();
            modelImportPlay_.SetEnabled(selected);
            modelImportRestart_.SetEnabled(selected);
            for (auto& step : importStep_) step.SetEnabled(selected);
            modelImportTime_.SetEnabled(selected);
            modelImportSpeed_.SetEnabled(selected);
            if (selected) {
                const auto& clip = clips[args.iValue - 1];
                modelImportTime_.SetRange(clip.start, std::max(clip.end, clip.start + 0.001f));
                modelImportTime_.SetValue(clip.start);
                modelImportSpeed_.SetValue(clip.speed);
            }
            if(modelImportCandidate_)LayoutImportWorkspace();
        });
        modelImportPanel_.AddWidget(&modelImportClip_);
        modelImportPlay_.Create("Preview Play Pause");
        modelImportPlay_.SetText("PLAY");
        modelImportPlay_.SetPos(XMFLOAT2(20.0f, 515.0f));
        modelImportPlay_.SetSize(XMFLOAT2(245.0f, 30.0f));
        modelImportPlay_.OnClick([this](const wi::gui::EventArgs&) {
            if (modelImportPreview_) modelImportPreview_->PlayPause();
        });
        modelImportPanel_.AddWidget(&modelImportPlay_);
        modelImportRestart_.Create("Restart Selected Preview Clip");
        modelImportRestart_.SetText("RESTART");
        modelImportRestart_.SetPos(XMFLOAT2(285.0f, 515.0f));
        modelImportRestart_.SetSize(XMFLOAT2(245.0f, 30.0f));
        modelImportRestart_.OnClick([this](const wi::gui::EventArgs&) {
            if (!modelImportPreview_) return;
            const auto clips = modelImportPreview_->Clips();
            const int index = modelImportClip_.GetSelected() - 1;
            if (index >= 0 && size_t(index) < clips.size())
                modelImportPreview_->Scrub(clips[index].start);
        });
        modelImportPanel_.AddWidget(&modelImportRestart_);
        modelImportTime_.Create(0.0f, 1.0f, 0.0f, 10000, "Preview time (seconds)");
        modelImportTime_.SetPos(XMFLOAT2(160.0f, 560.0f));
        modelImportTime_.SetSize(XMFLOAT2(350.0f, 25.0f));
        modelImportTime_.OnSlide([this](const wi::gui::EventArgs& args) {
            if (modelImportPreview_) modelImportPreview_->Scrub(args.fValue);
        });
        modelImportPanel_.AddWidget(&modelImportTime_);
        modelImportSpeed_.Create(0.1f, 4.0f, 1.0f, 390, "Preview speed");
        modelImportSpeed_.SetPos(XMFLOAT2(160.0f, 605.0f));
        modelImportSpeed_.SetSize(XMFLOAT2(350.0f, 25.0f));
        modelImportSpeed_.OnSlide([this](const wi::gui::EventArgs& args) {
            if (modelImportPreview_) modelImportPreview_->SetSpeed(args.fValue);
        });
        modelImportPanel_.AddWidget(&modelImportSpeed_);
        actionTable_.Create("Animation entries", wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        modelImportPanel_.AddWidget(&actionTable_);
        auto entryButton=[this](wi::gui::Button& button,const char* caption,auto callback) {
            button.Create(caption);
            button.OnClick([callback](const wi::gui::EventArgs&){callback();});
            modelImportPanel_.AddWidget(&button);
        };
        sourceHeading_.Create("Animation clips");
        entriesHeading_.Create("Action entries");
        modelImportPanel_.AddWidget(&sourceHeading_);
        modelImportPanel_.AddWidget(&entriesHeading_);
        const char* columns[]={"Name","Action","Source clip","Start","End","Speed"};
        for(int c=0;c<6;++c) {
            entryHeaders_[c].Create(columns[c]);
            modelImportPanel_.AddWidget(&entryHeaders_[c]);
        }
        actionSources_.Create("Source clips", wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        modelImportPanel_.AddWidget(&actionSources_);
        entryButton(referencePose_,"Preview reference pose",[this]{SelectActionEntry(-1);});
        entryButton(removeEntry_,"Remove",[this]{
            const int row=actionEntries_.selected;
            if(row<0 || row>=int(actionEntries_.rows.size())) return;
            RememberActionEdit();
            actionEntries_.rows.erase(actionEntries_.rows.begin()+row);
            SelectActionEntry(std::min(row,int(actionEntries_.rows.size())-1));
        });
        entryButton(addEntry_,"+ Add entry",[this]{
            if(!actionSourceCount_) return;
            RememberActionEdit();
            bridge::CreatorAnimationImportRecipe entry;
            if(actionEntries_.selected>=0) entry=actionEntries_.rows[actionEntries_.selected];
            else {
                const int sourceIndex=std::max(0,modelImportClip_.GetSelected()-1);
                entry.sourceAnimationIndex=uint32_t(sourceIndex);
                const auto clip=modelImportPreview_->Clips()[sourceIndex];
                const auto& source=modelImportCandidate_->PeekScene()->animations[sourceIndex];
                entry.name=clip.name; entry.start=source.start; entry.end=source.end; entry.speed=source.speed;
                entry.action="Unassigned";
            }
            entry.modelStart=bridge::ModelClipStart::Wait;
            const auto base=entry.name;
            for(int suffix=2;std::any_of(actionEntries_.rows.begin(),actionEntries_.rows.end(),
                [&](const auto& other){return other.name==entry.name;});++suffix)
                entry.name=base+" "+std::to_string(suffix);
            actionEntries_.rows.push_back(entry);
            SelectActionEntry(int(actionEntries_.rows.size())-1);
            actionTable_.scrollbar_vertical.SetOffset(-float(actionEntries_.rows.size()*34));
        });
        entryButton(entryUndo_,"Undo",[this]{UndoActionEdit(false);});
        entryButton(entryRedo_,"Redo",[this]{UndoActionEdit(true);});
        entryHint_.Create("Add to Library saves these entries with the character.");
        modelImportPanel_.AddWidget(&entryHint_);
        modelImportAddAnimation_.Create("Add External Animation FBX");
        modelImportAddAnimation_.SetText("Add animation clips...");
        modelImportAddAnimation_.SetTooltip("Select one or more FBX files with Ctrl or Shift. Use Retargeting for manual overrides.");
        modelImportAddAnimation_.SetPos(XMFLOAT2(20.0f, 685.0f));
        modelImportAddAnimation_.SetSize(XMFLOAT2(510.0f, 30.0f));
        modelImportAddAnimation_.OnClick([this](const wi::gui::EventArgs&) { AppendModelImportAnimations(); });
        modelImportPanel_.AddWidget(&modelImportAddAnimation_);
        modelImportName_.Create("Model Asset Name");
        // Preserve typed names when clicking Import without first pressing Enter.
        modelImportName_.SetCancelInputEnabled(false);
        modelImportName_.SetDescription("Asset name: ");
        modelImportName_.SetPos(XMFLOAT2(110.0f, 500.0f));
        modelImportName_.SetSize(XMFLOAT2(390.0f, 30.0f));
        modelImportPanel_.AddWidget(&modelImportName_);
        modelImportFolderChoices_.Create("Existing Content folders");
        modelImportFolderChoices_.SetText("Folder: ");
        modelImportFolderChoices_.SetSize({390,26});
        modelImportFolderChoices_.OnSelect([this](const wi::gui::EventArgs& a) {
            modelImportFolder_.SetValue(modelImportFolderChoices_.GetItemText(a.iValue));
        });
        modelImportPanel_.AddWidget(&modelImportFolderChoices_);
        modelImportFolder_.Create("Import destination");
        modelImportFolder_.SetDescription("Import to: ");
        modelImportFolder_.SetCancelInputEnabled(false);
        modelImportFolder_.SetSize({390,26});
        modelImportFolder_.SetTooltip("Project-relative Content folder. Type a new folder here; import creates it.");
        modelImportPanel_.AddWidget(&modelImportFolder_);
        modelImportRole_.Create("Asset role");
        modelImportRole_.SetText("Asset role: ");
        modelImportRole_.SetSize({390,26});
        modelImportRole_.AddItem("Choose asset role...");modelImportRole_.AddItem("Player arms");modelImportRole_.AddItem("Weapon model");modelImportRole_.AddItem("Assembled arms and weapon");
        modelImportRole_.OnSelect([this](const wi::gui::EventArgs& a) {
            if (importWorkflow_ != ImportWorkflow::Player) return;
            const std::string folder = a.iValue>=2 ? "Content/Player/Weapons" :
                a.iValue==1 ? "Content/Player/Arms" : "Content/Models";
            modelImportFolder_.SetValue(folder);
            for(int i=0;i<int(modelImportFolderChoices_.GetItemCount());++i)
                if(modelImportFolderChoices_.GetItemText(i)==folder)modelImportFolderChoices_.SetSelectedWithoutCallback(i);
            LayoutImportWorkspace();
        });
        modelImportPanel_.AddWidget(&modelImportRole_);
        modelImportTags_.Create("Import tags");modelImportTags_.SetDescription("Tags: ");
        modelImportTags_.SetCancelInputEnabled(false);modelImportTags_.SetSize({390,26});
        modelImportTags_.SetTooltip("Optional comma-separated search labels. Tags do not choose the destination.");
        modelImportPanel_.AddWidget(&modelImportTags_);
        modelImportCommit_.Create("Commit Model Asset");
        modelImportCommit_.SetText("Add to Library");
        modelImportCommit_.SetPos(XMFLOAT2(20.0f, 550.0f));
        modelImportCommit_.SetSize(XMFLOAT2(220.0f, 32.0f));
        modelImportCommit_.OnClick([this](const wi::gui::EventArgs&)
        {
            CommitStaticModelImporter();
        });
        modelImportPanel_.AddWidget(&modelImportCommit_);
        modelImportCancel_.Create("Cancel Model Import");
        modelImportCancel_.SetText("CANCEL");
        modelImportCancel_.SetPos(XMFLOAT2(260.0f, 550.0f));
        modelImportCancel_.SetSize(XMFLOAT2(220.0f, 32.0f));
        modelImportCancel_.OnClick([this](const wi::gui::EventArgs&)
        {
            modelImportPanel_.SetVisible(false);
            modelImportCandidate_.reset();
            modelImportPreviewImage_.SetImage({});
            modelImportPreview_.reset();
            if (modelImportFromProjectile_) {
                modelImportFromProjectile_ = false;
                if (session_ && session_->Projects().HasProject() &&
                    session_->Projects().CurrentProject().projectId == projectileEditorProject_) {
                    projectileCreatePanel_.SetVisible(true);
                    projectileCreatePanel_.Activate();
                }
            }
        });
        modelImportPanel_.AddWidget(&modelImportCancel_);
        CreateImportWorkspace();
        modelImportPreviewImage_.SetColor(wi::Color::White());
        modelImportPanel_.SetVisible(false);
        CreateHandGripEditor();
        CreatePickupEditor();
        CreateAssemblyEditor();
        CreateEquipmentEditor();
        weaponWorkspacePanel_.Create("Weapon Editor");
        weaponWorkspacePanel_.SetSize({470,160});
        weaponWorkspaceOptions_.Create("Preset or setup");
        weaponWorkspaceOptions_.SetPos({132,22}); weaponWorkspaceOptions_.SetSize({310,29});
        weaponWorkspacePanel_.AddWidget(&weaponWorkspaceOptions_);
        weaponWorkspaceOpen_.Create("OPEN"); weaponWorkspaceOpen_.SetText("OPEN");
        weaponWorkspaceOpen_.SetPos({204,80}); weaponWorkspaceOpen_.SetSize({110,30});
        weaponWorkspacePanel_.AddWidget(&weaponWorkspaceOpen_);
        weaponWorkspaceCancel_.Create("CANCEL"); weaponWorkspaceCancel_.SetText("CANCEL");
        weaponWorkspaceCancel_.SetPos({332,80}); weaponWorkspaceCancel_.SetSize({110,30});
        weaponWorkspacePanel_.AddWidget(&weaponWorkspaceCancel_);
        weaponWorkspaceCancel_.OnClick([this](const wi::gui::EventArgs&){ weaponWorkspacePanel_.SetVisible(false); });
        weaponWorkspaceOpen_.OnClick([this](const wi::gui::EventArgs&){
            const int choice=static_cast<int>(weaponWorkspaceOptions_.GetSelectedUserdata());
            const auto projectId=weaponWorkspaceProject_;
            weaponWorkspacePanel_.SetVisible(false);
            detail::QueueCreatorAssetFrameMutation([this,choice,projectId](uint64_t){
                if (!session_ || !session_->Projects().HasProject() || testLevelRuntime_.IsActive()) return;
                const auto& project=session_->Projects().CurrentProject();
                if (project.projectId==projectId) weapons::OpenWorkspaceChoice(project.rootPath,choice);
            });
        });
        weaponWorkspacePanel_.SetVisible(false);
        GetGUI().AddWidget(&weaponWorkspacePanel_);
        dialogueEditor_.Create();dialogueGui_.AddWidget(&dialogueEditor_);
        lightPicker_.Create();
        GetGUI().AddWidget(&lightPicker_);
        particlePicker_.Create();GetGUI().AddWidget(&particlePicker_);GetGUI().AddWidget(&particlePicker_.TextureBrowserWidget());
        studioChrome_.SetParticlePickerAction([this](bool edit){OpenParticlePicker(edit);});
        dialogueGui_.AddWidget(&modelImportPanel_);

        assistantDock_.Create();
        assistantDock_.OnOpenChanged([this](const bool open)
        {
            if (session_ != nullptr)
                session_->Projects().SetEditorPreference("assistant_open", open);
            workspaceLayoutDirty_ = true;
        });
        // wiGUI's top-level widgets render in reverse registration order:
        // Studio chrome paints first, then the assistant above its reserved
        // dock region; neither overlays the viewport.
        GetGUI().AddWidget(&assistantDock_.Panel());
        GetGUI().AddWidget(&studioChrome_);
    }

    void StudioRenderPath::CreateProjectHub()
    {
        projectHubPanel_.Create(
            "Renegade Project Hub",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        projectHubPanel_.SetShadowRadius(0.0f);
        GetGUI().AddWidget(&projectHubPanel_);

        hubBrandLabel_.Create("Renegade Hub Brand");
        hubBrandLabel_.SetText("RENEGADE");
        hubBrandLabel_.font.params.size = 15;
        hubBrandLabel_.font.params.bolden = 0.30f;
        hubBrandLabel_.font.params.color = HubOrange;
        hubBrandLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        projectHubPanel_.AddWidget(&hubBrandLabel_);

        hubTitleLabel_.Create("Renegade Project Hub Title");
        hubTitleLabel_.SetText("PROJECT HUB");
        hubTitleLabel_.font.params.size = 38;
        hubTitleLabel_.font.params.bolden = 0.28f;
        hubTitleLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        projectHubPanel_.AddWidget(&hubTitleLabel_);

        hubSubtitleLabel_.Create("Renegade Project Hub Subtitle");
        hubSubtitleLabel_.SetText(
            "PROJECT LIFECYCLE CONTROL // CREATE // OPEN // CONTINUE");
        hubSubtitleLabel_.font.params.size = 14;
        hubSubtitleLabel_.font.params.color = HubMuted;
        hubSubtitleLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        projectHubPanel_.AddWidget(&hubSubtitleLabel_);

        projectNameInput_.Create("New Project Name");
        projectNameInput_.SetDescription("NEW PROJECT // NAME: ");
        projectNameInput_.SetText("New Renegade Project");
        projectNameInput_.SetCancelInputEnabled(false);
        projectNameInput_.SetTooltip("Name the project, then choose its parent folder");
        projectHubPanel_.AddWidget(&projectNameInput_);

        createProjectButton_.Create("Create Renegade Project");
        createProjectButton_.SetText("CREATE NEW PROJECT");
        createProjectButton_.SetTooltip(
            "Choose a parent folder and create a project from the Proving Ground");
        createProjectButton_.SetAngularHighlightWidth(3.0f);
        createProjectButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            CreateProject();
        });
        projectHubPanel_.AddWidget(&createProjectButton_);

        openProjectButton_.Create("Open Renegade Project");
        openProjectButton_.SetText("OPEN PROJECT...");
        openProjectButton_.SetTooltip(
            "Open an existing Renegade project descriptor (.renegade)");
        openProjectButton_.SetAngularHighlightWidth(3.0f);
        openProjectButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            OpenProject();
        });
        projectHubPanel_.AddWidget(&openProjectButton_);

        // Project Hub is deliberately project-level. OPEN SCENE remains an
        // editor command in the Renegade Studio chrome, but is not presented
        // as a primary startup action here.
        openSceneButton_.Create("Open Renegade Scene");
        openSceneButton_.SetText("OPEN SCENE...");
        openSceneButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            OpenScene();
        });
        openSceneButton_.SetVisible(false);
        projectHubPanel_.AddWidget(&openSceneButton_);

        recentProjectsLabel_.Create("Recent Projects");
        recentProjectsLabel_.SetText("RECENT PROJECTS");
        recentProjectsLabel_.font.params.size = 17;
        recentProjectsLabel_.font.params.bolden = 0.22f;
        recentProjectsLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        projectHubPanel_.AddWidget(&recentProjectsLabel_);

        for (std::size_t index = 0; index < recentProjectButtons_.size(); ++index)
        {
            auto& button = recentProjectButtons_[index];
            button.Create("Recent Project " + std::to_string(index));
            button.SetText("");
            button.SetAngularHighlightWidth(2.0f);
            button.SetShadowRadius(1.0f);
            button.font.params.size = 14;
            button.font.params.h_align = wi::font::WIFALIGN_LEFT;
            button.font.params.v_align = wi::font::WIFALIGN_CENTER;
            button.OnClick([this, index](const wi::gui::EventArgs&)
            {
                SelectRecentProject(index);
            });
            projectHubPanel_.AddWidget(&button);
        }

        selectedProjectLabel_.Create("Selected Project");
        selectedProjectLabel_.SetText("PROJECT DETAILS");
        selectedProjectLabel_.SetFitTextEnabled(true);
        selectedProjectLabel_.font.params.size = 15;
        selectedProjectLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        selectedProjectLabel_.font.params.v_align = wi::font::WIFALIGN_TOP;
        projectHubPanel_.AddWidget(&selectedProjectLabel_);

        launchProjectButton_.Create("Launch Selected Project");
        launchProjectButton_.SetText("OPEN PROJECT");
        launchProjectButton_.SetAngularHighlightWidth(3.0f);
        launchProjectButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            OpenSelectedRecentProject();
        });
        projectHubPanel_.AddWidget(&launchProjectButton_);

        continueProjectButton_.Create("Continue Current Project");
        continueProjectButton_.SetText("BACK TO EDITOR");
        continueProjectButton_.SetTooltip(
            "Close Project Hub and return to the currently active project");
        continueProjectButton_.SetAngularHighlightWidth(2.0f);
        continueProjectButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            SetProjectHubVisible(false);
        });
        projectHubPanel_.AddWidget(&continueProjectButton_);

        hubMessageLabel_.Create("Project Hub Message");
        hubMessageLabel_.SetText(
            "PROJECT SERVICES // ONLINE     FORMAT // RENEGADE PROJECT V1");
        hubMessageLabel_.SetFitTextEnabled(true);
        hubMessageLabel_.font.params.size = 13;
        hubMessageLabel_.font.params.color = HubMuted;
        hubMessageLabel_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        projectHubPanel_.AddWidget(&hubMessageLabel_);
        projectHubPanel_.SetVisible(false);

        projectLoadingOverlay_.Create();
        projectLoadingOverlay_.OnReturnToHub([this]()
        {
            projectLoadingOverlay_.SetVisible(false);
            RefreshProjectHub();
            SetProjectHubVisible(true);
        });
        GetGUI().AddWidget(&projectLoadingOverlay_);

        projectHubChrome_.Create();
        const auto savedIdentity = StudioUserPreferences::LoadDeveloperIdentity();
        projectHubChrome_.SetDeveloperIdentity(savedIdentity.has_value()
            ? fs::path(*savedIdentity).u8string() : std::string("DEVELOPER"));
        projectHubChrome_.SetStatusProvider([this]() { return hubMessageLabel_.GetText(); });
        projectHubChrome_.OnRecentProjectSelected([this](std::size_t index) { SelectRecentProject(index); });
        projectHubChrome_.OnExampleSelected([this](const std::string& descriptor)
        {
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, descriptor](uint64_t) { PrepareHubExample(descriptor); });
        });
        projectHubChrome_.OnAction([this](RenegadeProjectHub::Action action)
        {
            switch (action)
            {
            case RenegadeProjectHub::Action::NewProject:
                hubNewProjectMode_ = true;
                projectHubChrome_.SetNewProjectMode(true);
                hubNewProjectNameInput_.SetText("New Renegade Project");
                hubNewProjectNameInput_.SetVisible(true);
                hubNewProjectConfirmButton_.SetVisible(true);
                hubNewProjectCancelButton_.SetVisible(true);
                break;
            case RenegadeProjectHub::Action::OpenProject:
                // Defer the native browser until the next thread-safe point.
                // Calling it directly from the custom Hub input pass can race
                // the GUI/input update and was observed by the owner as a
                // dead OPEN PROJECT control.
                hubMessageLabel_.font.params.color = HologramMuted;
                hubMessageLabel_.SetText("PROJECT BROWSER // OPENING");
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this](uint64_t) { OpenProject(); });
                break;
            case RenegadeProjectHub::Action::OpenSelectedProject: OpenSelectedRecentProject(); break;
            case RenegadeProjectHub::Action::BackToEditor:
                if (session_ && session_->Projects().HasProject()) SetProjectHubVisible(false);
                break;
            case RenegadeProjectHub::Action::ExitRenegade:
                RequestExit();
                break;
            case RenegadeProjectHub::Action::CancelNewProject:
                hubNewProjectMode_ = false;
                projectHubChrome_.SetNewProjectMode(false);
                hubNewProjectNameInput_.SetVisible(false);
                hubNewProjectConfirmButton_.SetVisible(false);
                hubNewProjectCancelButton_.SetVisible(false);
                break;
            }
        });
        projectHubChrome_.SetVisible(projectHubVisible_);

        hubNewProjectNameInput_.Create("Hub New Project Name");
        hubNewProjectNameInput_.SetPlaceholder("PROJECT NAME");
        hubNewProjectNameInput_.SetText("New Renegade Project");
        hubNewProjectNameInput_.SetCancelInputEnabled(false);
        hubNewProjectNameInput_.OnInputAccepted([this](const wi::gui::EventArgs&) { CreateProject(); });
        hubNewProjectNameInput_.SetVisible(false);
        GetGUI().AddWidget(&hubNewProjectNameInput_);
        hubNewProjectConfirmButton_.Create("Hub Create Project Confirm");
        hubNewProjectConfirmButton_.SetText("CREATE PROJECT");
        hubNewProjectConfirmButton_.OnClick([this](const wi::gui::EventArgs&) { CreateProject(); });
        hubNewProjectConfirmButton_.SetVisible(false);
        GetGUI().AddWidget(&hubNewProjectConfirmButton_);
        hubNewProjectCancelButton_.Create("Hub Create Project Cancel");
        hubNewProjectCancelButton_.SetText("CANCEL");
        hubNewProjectCancelButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            hubNewProjectMode_ = false;
            projectHubChrome_.SetNewProjectMode(false);
            hubNewProjectNameInput_.SetVisible(false);
            hubNewProjectConfirmButton_.SetVisible(false);
            hubNewProjectCancelButton_.SetVisible(false);
        });
        hubNewProjectCancelButton_.SetVisible(false);
        GetGUI().AddWidget(&hubNewProjectCancelButton_);

        // Wicked GUI renders top-level widgets back-to-front. Register the
        // authored Hub chrome after its native NEW PROJECT controls so the
        // input/CREATE/CANCEL controls render above the modal on their very
        // first visible frame instead of only being promoted after a click.
        GetGUI().AddWidget(&projectHubChrome_);
    }

    void StudioRenderPath::ApplyRenegadeTheme()
    {
        wi::gui::Theme theme;
        theme.image.background = false;
        theme.image.blendFlag = wi::enums::BLENDMODE_ALPHA;
        theme.image.corner_rounding = true;
        for (auto& corner : theme.image.corners_rounding)
        {
            corner.radius = 7.0f;
        }
        theme.font.color = HologramText;
        theme.font.bolden = .12f;
        theme.font.shadow_color = wi::Color::Transparent();
        theme.shadow = 0.0f;
        theme.shadow_color = HologramBorder;
        theme.shadow_highlight = false;
        theme.shadow_highlight_color = XMFLOAT3(0.28f, 0.30f, 0.32f);
        theme.shadow_highlight_spread = 0.18f;
        theme.tooltipImage = theme.image;
        theme.tooltipImage.color = HologramIdle;
        theme.tooltipFont = theme.font;
        theme.tooltip_shadow_color = HologramBorder;

        auto& gui = GetGUI();
        auto applyWorkspaceTheme = [&](auto& surface) {
            surface.SetTheme(theme);
            surface.SetColor(HologramIdle, wi::gui::IDLE);
            surface.SetColor(HologramFocus, wi::gui::FOCUS);
            surface.SetColor(HologramActive, wi::gui::ACTIVE);
            surface.SetColor(HologramFocus, wi::gui::DEACTIVATING);
            surface.SetColor(HologramPanel, wi::gui::WIDGET_ID_WINDOW_BASE);
            // Dropdown lists have their own colour; ordinary widget states do not
            // replace Wicked's translucent default menu surface.
            surface.SetColor(wi::Color(33,35,37,255), wi::gui::WIDGET_ID_COMBO_DROPDOWN);
            surface.SetColor(
                wi::Color(7, 10, 12, 255),
                wi::gui::WIDGET_ID_TEXTINPUTFIELD_IDLE);
            surface.SetColor(
                HologramFocus,
                wi::gui::WIDGET_ID_TEXTINPUTFIELD_FOCUS);
            surface.SetColor(
                HologramActive,
                wi::gui::WIDGET_ID_TEXTINPUTFIELD_ACTIVE);
            surface.SetColor(
                wi::Color(2, 12, 20, 245),
                wi::gui::WIDGET_ID_SCROLLBAR_BASE_IDLE);
            surface.SetColor(
                HologramFocus,
                wi::gui::WIDGET_ID_SCROLLBAR_KNOB_HOVER);
            surface.SetColor(
                HologramActive,
                wi::gui::WIDGET_ID_SCROLLBAR_KNOB_GRABBED);
        };
        applyWorkspaceTheme(gui);
        for(auto& corner:theme.image.corners_rounding) corner.radius=3.f;
        theme.shadow=1.f;
        theme.shadow_color=wi::Color(65,73,79,255);
        applyWorkspaceTheme(modelImportPanel_);
        applyWorkspaceTheme(weaponWorkspacePanel_);
        applyWorkspaceTheme(renderWorkspacePanel_);
        renderWorkspacePanel_.SetColor(theme::Canvas,wi::gui::WIDGET_ID_WINDOW_BASE);
        renderWorkspacePanel_.SetColor(theme::Idle,wi::gui::WIDGET_ID_SCROLLBAR_BASE_IDLE);
        modelImportPanel_.SetColor(wi::Color(15,18,20,255),wi::gui::WIDGET_ID_WINDOW_BASE);
        modelImportPreviewImage_.SetColor(wi::Color::White());

        // Rendered pixels need an untinted image; the global GUI theme uses
        // dark sprite colours and background blur for ordinary controls.
        modelImportPreviewImage_.SetColor(wi::Color::White());
        for (auto& sprite : modelImportPreviewImage_.sprites)
            sprite.params.disableBackground();
        assemblyImage_.SetColor(wi::Color::White());
        for (auto& sprite : assemblyImage_.sprites)
            sprite.params.disableBackground();

        projectHubPanel_.SetColor(
            HubBackground,
            wi::gui::WIDGET_ID_WINDOW_BASE);
        projectHubPanel_.SetShadowRadius(0.0f);
        for (auto& sprite : projectHubPanel_.sprites)
        {
            sprite.params.disableCornerRounding();
        }

        // The global Project Hub theme is intentionally not the workspace
        // theme. Reassert the owned Inspector host after the global pass so
        // Wicked cannot repaint its rounded cyan window or section pills.
        inspectorPanel_.wi::gui::Widget::SetColor(wi::Color::Transparent());
        inspectorPanel_.SetColor(
            wi::Color(8, 11, 13, 255),
            wi::gui::WIDGET_ID_WINDOW_BASE);
        inspectorPanel_.SetShadowRadius(0.0f);

        const auto ownLabel = [](wi::gui::Label& label)
        {
            label.SetColor(HologramIdle);
            label.SetShadowRadius(0.0f);
            label.font.params.color = HologramText;
            label.font.params.bolden = 0.18f;
            label.font.params.shadowColor = wi::Color::Transparent();
        };
        ownLabel(inspectorLabel_);
        ownLabel(positionLabel_);
        ownLabel(rotationLabel_);
        ownLabel(scaleLabel_);
        ownLabel(playerLabel_);
        ownLabel(playerCameraMode_);
        ownLabel(cameraLabel_);
        ownLabel(decalLabel_);
        ownLabel(decalMaterialLabel_);
        ownLabel(materialLabel_);
        ownLabel(materialCoreLabel_);
        ownLabel(materialUvLabel_);
        ownLabel(materialTexturesLabel_);
        ownLabel(materialShaderSpecificLabel_);
        ownLabel(environmentProbeLabel_);
        ownLabel(lightLabel_);
        ownLabel(workspaceTitle_);
        ownLabel(statusLabel_);
        ownLabel(hierarchyLabel_);
        ownLabel(terrainLabel_);
        ownLabel(terrainMaterialLabel_);
        ownLabel(terrainSculptLabel_);
        ownLabel(terrainBrushReadout_);
        ownLabel(terrainStrokeDiagnostic_);
        ownLabel(contentLabel_);
        ownLabel(contentPlaceholder_);
        const auto ownHubLabel = [](
            wi::gui::Label& label,
            const wi::Color foreground,
            const wi::Color background = wi::Color::Transparent())
        {
            label.SetColor(background);
            label.SetShadowRadius(0.0f);
            label.font.params.color = foreground;
            label.font.params.shadowColor = wi::Color::Transparent();
        };
        ownHubLabel(hubBrandLabel_, HubOrange);
        ownHubLabel(hubTitleLabel_, HologramText);
        ownHubLabel(hubSubtitleLabel_, HubMuted);
        ownHubLabel(recentProjectsLabel_, HubCyan);
        ownHubLabel(selectedProjectLabel_, HologramText, HubSurfaceRaised);
        ownHubLabel(hubMessageLabel_, HubMuted);

        const auto styleHubButton = [](
            wi::gui::Button& button,
            const wi::Color idle,
            const wi::Color focus,
            const wi::Color active)
        {
            button.SetColor(idle, wi::gui::IDLE);
            button.SetColor(focus, wi::gui::FOCUS);
            button.SetColor(active, wi::gui::ACTIVE);
            button.SetColor(idle, wi::gui::DEACTIVATING);
            button.SetShadowRadius(1.0f);
            button.font.params.color = HologramText;
            button.font.params.shadowColor = wi::Color::Transparent();
        };
        styleHubButton(
            createProjectButton_, HubSurfaceRaised, HubOrange, HubSelected);
        styleHubButton(
            openProjectButton_, HubSurface, HubBorder, HubSelected);
        styleHubButton(
            launchProjectButton_, HubSelected, HubCyan, HubBorder);
        styleHubButton(
            continueProjectButton_, HubSurface, HubBorder, HubSelected);
        for (auto& button : recentProjectButtons_)
        {
            styleHubButton(button, HubSurface, HubBorder, HubSelected);
        }
        wi::gui::Theme scrollbarTheme = theme;
        scrollbarTheme.image.corner_rounding = false;
        for (auto& corner : scrollbarTheme.image.corners_rounding)
        {
            corner.radius = 0.0f;
        }
        scrollbarTheme.shadow = 0.0f;
        inspectorPanel_.scrollbar_vertical.SetTheme(scrollbarTheme);
        inspectorPanel_.scrollbar_vertical.SetColor(
            wi::Color(12, 18, 22, 255),
            wi::gui::WIDGET_ID_SCROLLBAR_BASE_IDLE);
        inspectorPanel_.scrollbar_vertical.SetColor(
            wi::Color(38, 52, 61, 255),
            wi::gui::WIDGET_ID_SCROLLBAR_KNOB_INACTIVE);
        inspectorPanel_.scrollbar_vertical.SetColor(
            wi::Color(210, 91, 29, 255),
            wi::gui::WIDGET_ID_SCROLLBAR_KNOB_HOVER);
        inspectorPanel_.scrollbar_vertical.SetColor(
            wi::Color(210, 91, 29, 255),
            wi::gui::WIDGET_ID_SCROLLBAR_KNOB_GRABBED);
    }

    void StudioRenderPath::PrepareCloudBodySelfTestView()
    {
        if(!session_ || !wi::arguments::HasArgument("cloud-body-studio-test") ||
            !wi::arguments::HasArgument("cloud-studio-replay-audit-exit") ||
            !session_->Projects().HasProject() ||
            session_->Projects().CurrentProject().projectId!="9dc8e035-52f9-4474-a319-7465698ae7cd") return;
        AdoptOpenedSceneCamera();
        SetEnvironmentWorkspaceActive(true);
        RefreshHierarchy();RefreshInspector();RefreshStatus();
    }

    void StudioRenderPath::CaptureCloudBodyReplay()
    {
        if(cloudBodyReplayCaptured_ || !wi::arguments::HasArgument("cloud-studio-replay-audit") ||
            !session_ || projectHubVisible_ || sceneOpenInProgress_ ||
            !session_->Projects().HasProject()) return;
        const bool selfTest=wi::arguments::HasArgument("cloud-studio-replay-audit-exit");
        const auto& projectId=session_->Projects().CurrentProject().projectId;
        const bool ownTest=selfTest && wi::arguments::HasArgument("cloud-body-studio-test") &&
            projectId=="9dc8e035-52f9-4474-a319-7465698ae7cd";
        const bool ownPreview=!selfTest && wi::arguments::HasArgument("cloud-body-preview") &&
            projectId=="f39f4b51-1a9e-4ebd-820b-29d5f1409eb1";
        if(!ownTest && !ownPreview) return;
        auto& scene=session_->Scenes().GetScene();
        if(scene.weather.volumetricCloudParameters.layerFirst.padding0!=1) return;
        // Explicit QA audit freezes only this isolated scene; no project save.
        for(size_t i=0;i<scene.weathers.GetCount();++i)
            scene.weathers[i].volumetricCloudParameters.animationMultiplier=0;
        scene.weather.volumetricCloudParameters.animationMultiplier=0;
        if(++cloudBodyReplayFrames_<120) return;
        cloudBodyReplayCaptured_=true;
        const auto output=std::filesystem::absolute(selfTest ?
            "../../../body-studio-replay-split" : "../../../body-studio-replay");
        bool saved=false;
        try { saved=renegade::cloudqa::SaveStudioReplay(*this,scene,output); }
        catch(const std::exception& exception)
        { wi::backlog::post(std::string("Cloud Studio replay audit: ")+exception.what()); }
        wi::backlog::post(saved ? "Cloud Studio replay audit saved" : "Cloud Studio replay audit FAILED");
#ifdef _WIN32
        // Explicit disposable automation only; the exact private project GUID
        // above is mandatory. Regular previews and owner sessions never exit here.
        if(selfTest) PostQuitMessage(saved ? 0 : 1);
#endif
    }

    void StudioRenderPath::EndVehicleCockpitPreview()
    {
        if (!cockpitPreviewCamera_) return;
        if (camera && session_ && cockpitPreviewSceneRevision_ == session_->Scenes().Revision())
        {
            const auto width = camera->width;
            const auto height = camera->height;
            *camera = *cockpitPreviewCamera_;
            camera->width = width;
            camera->height = height;
            camera->UpdateCamera();
        }
        cockpitPreviewCamera_.reset();
        cockpitPreviewDraft_.reset();
        cockpitPreviewGlass_.clear();
        QueueInspectorRefresh();
    }

    void StudioRenderPath::UpdateVehicleCockpitPreview()
    {
        if (!cockpitPreviewCamera_) return;
        if (!session_ || !camera || projectHubVisible_ || environmentWorkspaceActive_ || terrainWorkspaceActive_ ||
            renderWorkspaceActive_ || studioChrome_.IsAudioWorkspaceActive() || studioChrome_.IsPhysicsLabActive() ||
            !inspectorSectionRegistry_.IsExpanded("cockpit-camera") ||
            session_->Scenes().Revision() != cockpitPreviewSceneRevision_ ||
            session_->Selection().Entities().size() != 1 ||
            session_->Selection().SelectedEntity() != cockpitPreviewSelection_ ||
            (wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE) && !GetGUI().HasFocus()))
        {
            EndVehicleCockpitPreview();
            return;
        }
        const auto& scene = session_->Scenes().GetScene();
        const auto* transform = scene.transforms.GetComponent(cockpitPreviewChassis_);
        if (!transform || !bridge::SupportsCockpitCamera(scene, cockpitPreviewChassis_))
        {
            EndVehicleCockpitPreview();
            return;
        }
        const auto authored = bridge::ReadVehicleCockpitCamera(scene, cockpitPreviewChassis_);
        const auto resolved = cockpitPreviewDraft_.value_or(authored.value_or(cockpitPreviewDefault_));
        camera->SetOrtho(false);
        camera->SetCustomProjectionEnabled(false);
        bridge::ApplyVehicleCockpitCamera(*camera, *transform, resolved, true);
    }

    void StudioRenderPath::Update(const float dt)
    {
        scenePopupInputCaptured_ = studioChrome_.HasOpenMenuPopup();
        UpdateVehicleCockpitPreview();
        CaptureCloudBodyReplay();
        DiagnosticInputFrame diagnosticInput(diagnosticService_,
            wi::input::Down(wi::input::MOUSE_BUTTON_LEFT), wi::input::Down(wi::input::MOUSE_BUTTON_RIGHT));
        PollTestLevel();
        if (dialogueEditor_.TakeTestGameRequest()) StartTestLevel();
        std::string displayId,displayPath;
        if(dialogueEditor_.TakeDisplayEditorRequest(displayId,displayPath) && dialogueDisplayEditor_)
            dialogueDisplayEditor_(displayId,displayPath);
        dialogueFrameSuspended_=dialogueEditor_.IsVisible() || modelImportPanel_.IsVisible();
        if(dialogueFrameSuspended_&&!dialogueGuiActive_){dialogueSavedGuiVisibility_=GetGUI().IsVisible();dialogueGuiActive_=true;}
        if(dialogueFrameSuspended_)GetGUI().SetVisible(false);
        else if(dialogueGuiActive_){GetGUI().SetVisible(dialogueSavedGuiVisibility_);dialogueGuiActive_=false;}
        lightPickerFrameSuspended_=lightPicker_.IsVisible()||particlePicker_.IsVisible()||dialogueFrameSuspended_;
        if(session_)dialogueEditor_.Tick(*session_,*this);
        // STOP may run from the 2D GUI update below. Retain 2D ownership for
        // the rest of that frame; 3D must first receive a fresh Scene::Update.
        testLevelFrameSuspended_ = testLevelRuntime_.IsActive();
        {ScopedCPUProfiling("Studio assistant tick");assistantDock_.Tick();}
        if (testLevelRuntime_.IsActive())
        {
            diagnosticInput.StopAt("test_level");
            // The child Runtime is the sole 3D owner while Test Level runs.
            // RenderPath2D keeps wiGUI/chrome responsive without ticking the
            // editor scene, visibility, physics, vegetation or render graph.
            playerCameraPreviewVisible_ = false;
            wi::RenderPath2D::Update(dt);

            if (pendingAction_ == EditorAction::StopTestLevel)
            {
                ProcessPendingAction();
                return;
            }
            pendingAction_ = EditorAction::None;

            const auto state = testLevelRuntime_.LastResult().state;
            statusLabel_.SetText(
                state == TestLevelProcessState::Running
                    ? "TEST LEVEL // RUNNING // UNSAVED SNAPSHOT"
                    : testLevelRuntime_.LastResult().message);
            if (session_ != nullptr)
                studioChrome_.SetSceneDirty(session_->Commands().IsDirty());
            studioChrome_.SetStatusText(statusLabel_.GetText());
            return;
        }

        if (!pathTracePreviewActive_ && session_ != nullptr &&
            (!appliedRenderSettingsInitialized_ ||
                appliedRenderSettingsSceneRevision_ !=
                    session_->Scenes().Revision()))
        {
            SyncRenderSettingsFromScene(true);
        }
        if (renderWorkspaceActive_)
        {
            // The Window owns child transforms while it processes scrolling and
            // pointer state. Never relayout its children from the frame loop.
            renderWorkspacePanel_.SetVisible(
                !projectHubVisible_);
            inspectorPanel_.SetVisible(false);
            TickGate8BakeControls();
        }
        // Scene deserialization runs on Wicked's job system. Keep the current
        // document visible but immutable until its prepared replacement is
        // committed at EVENT_THREAD_SAFE_POINT. This check intentionally
        // precedes RenderPath3D::Update(), because wiGUI callbacks can author
        // scene changes from inside the base update.
        if (sceneOpenInProgress_)
        {
            diagnosticInput.StopAt("scene_loading");
            detail::ClearCreatorAssetDragPreview();
            pendingAction_ = EditorAction::None;
            return;
        }

        if (projectLoadingOverlay_.IsVisible())
        {
            // Only the loader receives input while its Ready/Idle handoff cover is visible.
            const bool wasVisible = GetGUI().IsVisible();
            GetGUI().SetVisible(false);
            RenderPath3D::Update(dt);
            GetGUI().SetVisible(wasVisible);
            projectLoadingOverlay_.Update(*this,dt);
            playerCameraPreviewVisible_ = false;
            selectionGesture_ = selectionBox_ = false;
            pendingAction_ = EditorAction::None;
            detail::ClearCreatorAssetDragPreview();
            diagnosticInput.StopAt("project_loading");
            return;
        }

        if(dialogueFrameSuspended_){
            // A separate native GUI owns the modal. Background chrome never
            // receives clicks or shortcuts while a conversation is being edited.
            wi::RenderPath2D::Update(dt);
            // Wicked discards the active text buffer on a click outside its field.
            // Commit the draft before the GUI dispatches that click (including Save).
            if (modelImportPanel_.IsVisible() && importPage_ == ImportPage::Model &&
                (wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) || wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT))) {
                const auto pointer = wi::input::GetPointer();
                for (auto& field : importTransformFields_) {
                    if (!field.IsVisible() || field.GetState() != wi::gui::ACTIVE) continue;
                    const auto pos = field.GetPos(), size = field.GetSize();
                    if (pointer.x >= pos.x && pointer.x < pos.x+size.x &&
                        pointer.y >= pos.y && pointer.y < pos.y+size.y) break;
                    field.SetValue(field.GetCurrentInputValue());
                    ApplyImportTransform();
                    break;
                }
            }
            dialogueGui_.Update(*this,dt);
            if (modelImportPanel_.IsVisible() && modelImportPreview_ && !NavigateImportViewport() && RigEditingVisible())
                UpdateImportRigInput();
            if (modelImportPanel_.IsVisible() && modelImportCandidate_ && modelImportPreview_)
            {
                importMaterials_->held.update();
                importMaterials_->hover();
                const auto viewport = modelImportPreviewImage_.GetSize();
                const float dpi = GetPhysicalWidth() / std::max(1.f, GetLogicalWidth());
                modelImportPreview_->SetViewportSize(
                    std::max(1, int(viewport.x * dpi)), std::max(1, int(viewport.y * dpi)));
                if (modelImportPreview_->NeedsRender())
                {
                    modelImportPreview_->PreUpdate();
                    modelImportPreview_->Update(dt);
                    if(mapEditingClip_ && importPage_==ImportPage::Pose && rigDrag_==RigHandle::None &&
                       displayedPoseTime_!=modelImportPreview_->ClipTime()){
                        displayedPoseTime_=modelImportPreview_->ClipTime();
                        RefreshPoseFields();
                    }
                }
                importMaterials_->parts.update();
                wi::Resource image;
                image.SetTexture(modelImportPreview_->GetRenderResult3D());
                modelImportPreviewImage_.SetImage(image);
                modelImportCommit_.SetEnabled(modelImportPreview_->IsReady() && importWorkflow_ != ImportWorkflow::None && (importWorkflow_ != ImportWorkflow::Player || modelImportRole_.GetSelected()>0));
                modelImportPlay_.SetText(modelImportPreview_->IsPlaying() ? "PAUSE" : "PLAY");
                if (modelImportPreview_->HasClip())
                    modelImportTime_.SetValue(modelImportPreview_->ClipTime());
            }

            if(session_)dialogueEditor_.Tick(*session_,*this);
            wi::input::HidePointer(false);
            pendingAction_=EditorAction::None;
            diagnosticInput.StopAt("dialogue_editor");
            return;
        }
        if(lightPickerFrameSuspended_) {
            // The modal owns the only active 3D preview. Keep the last authored
            // viewport image; never prepare two different Scene worlds every
            // frame just to edit one light. Retain this boundary through a
            // close/apply gesture until a fresh main Scene::Update next frame.
            wi::RenderPath2D::Update(dt);
            // Resize invalidates the background inspector layout even while the
            // main scene is paused. Reconcile once after the native window update.
            if(inspectorRefreshPending_) {
                inspectorRefreshPending_=false;
                RefreshInspector();
            }
            if(lightPicker_.IsVisible())UpdateLightPicker(dt);
            if(particlePicker_.IsVisible())UpdateParticlePicker(dt);
            pendingAction_=EditorAction::None;
            diagnosticInput.StopAt("light_picker");
            return;
        }

        if (session_ != nullptr)
        {
            ScopedCPUProfiling("Studio weather authoring");
            DrawZones();
            TickWeatherPresetTransition(dt);
            bridge::RefreshPrecipitationVisual(session_->Scenes().GetScene());
        }
        if (pathTracePreviewActive_)
        {
            RenderPath3D_PathTracing::Update(dt);
            RefreshPathTracePreviewStatus();
        }
        else
        {
            // Finish an existing gesture even when release occurs over chrome,
            // an Inspector, or outside the viewport. Commit its normal Undo
            // transaction before deciding whether river preparation is suspended.
            if (gizmoDragActive_ && !wi::input::Down(wi::input::MOUSE_BUTTON_LEFT) &&
                !wi::input::IsTouchPanning() && session_ && camera)
            {
                gizmo_.Update(*camera, wi::input::GetPointer(), *this);
                FinishGizmoDrag();
            }
            {ScopedCPUProfiling("Studio waterfall prepare");
            if(session_)waterfallRenderer_.Prepare(session_->Scenes().GetScene(),session_->Scenes().Revision(),dt,gizmoDragActive_ || detail::CreatorAssetDragPreviewBlocksSave());}
            if(waterfallInspector_.IsVisible())waterfallStatus_.SetText(waterfallUiError_.empty()?waterfallRenderer_.Status():waterfallUiError_);
            {ScopedCPUProfiling("Studio waterfall handles");DrawWaterfallHandles();}
            riverFlow_.SetSuspended(gizmoDragActive_ || detail::CreatorAssetDragPreviewBlocksSave() || IsWd01VegetationBrushActive());
            {ScopedCPUProfiling("Studio river prepare");
            if(session_)riverFlow_.Prepare(session_->Scenes().GetScene(),
                session_->Scenes().Revision(),dt,session_->Commands().Revision());}
            // Renderer readiness can change after the command's Inspector
            // refresh (terrain/native resources settle on later frames).
            // Refresh this cached label only; never rebuild Inspector widgets.
            if(riverDrawingReceiver_.empty()&&riverConnectionSource_.empty()&&terrainRiverInspectorEntity_!=wi::ecs::INVALID_ENTITY){
                auto status=riverFlow_.Status(terrainRiverInspectorEntity_);
                const auto prior=riverFlowStatus_.GetText();
                if(prior.rfind("Shared foam: ",0)==0){const auto split=prior.find(" | ");if(split!=std::string::npos)status=prior.substr(0,split+3)+status;}
                if(prior!=status)riverFlowStatus_.SetText(status);
            }
            if(session_ && camera && !projectHubVisible_) {
                ScopedCPUProfiling("Studio weather effects");
                auto& lightningScene=session_->Scenes().GetScene();
                const auto revision=session_->Scenes().Revision();
                renegade::runtime::ThunderAudio().OnSceneRevision(revision);
                studioSheetLightning_.Update(lightningScene,revision,camera->Eye,camera->At,dt);
                studioForkLightning_.Update(lightningScene,revision,camera->Eye,camera->At,dt);
                renegade::runtime::ThunderAudio().Update(dt,camera->Eye,camera->At);
            }
            {
                ScopedCPUProfiling("Studio native 3D update");
                auto riverBindings=riverFlow_.Bind();
                bridge::UpdateParticleEffectSprites(*scene,dt);
                // Popup input is exclusive without promoting the chrome's
                // opaque panel backgrounds above native Inspector controls.
                const bool popupInput = studioChrome_.HasOpenMenuPopup();
                const bool guiVisible = GetGUI().IsVisible();
                const bool physicsLabActive = studioChrome_.IsPhysicsLabActive();
                const auto transformCount = physicsLabActive ? scene->transforms.GetCount() : 0;
                if (popupInput) GetGUI().SetVisible(false);
                RenderPath3D::Update(dt);
                if (popupInput)
                {
                    GetGUI().SetVisible(guiVisible);
                    studioChrome_.Update(*this,dt);
                }
                // Lab commands can add transform children during GUI update.
                if (physicsLabActive && scene->transforms.GetCount() != transformCount)
                {
                    RefreshHierarchy();
                    RefreshStatus();
                }
            }
        }

        PollHubExample();
        TickWaterfallStudioProof();
        TickTerrainPropProof();
        {ScopedCPUProfiling("Studio player camera preview");UpdatePlayerCameraPreview(dt);}

        if (inspectorRefreshPending_)
        {
            inspectorRefreshPending_ = false;
            RefreshInspector();
        }

        if (session_ == nullptr || projectHubVisible_)
        {
            diagnosticInput.StopAt("project_hub");
            detail::ClearCreatorAssetDragPreview();
            return;
        }

        UpdateLaunchSocketEditor(dt);
        if(launchSocketPanel_.IsVisible()) {
            diagnosticInput.StopAt("launch_socket_editor");detail::ClearCreatorAssetDragPreview();
            pendingAction_=EditorAction::None;return;
        }
        if(!assemblyPanel_.IsVisible()){assemblyHandPanel_.SetVisible(false);assemblyFirearmPanel_.SetVisible(false);}
        if (assemblyPanel_.IsVisible())
        {
            if (!session_->Projects().HasProject() ||
                session_->Projects().CurrentProject().projectId != assemblyProjectId_) {
                assemblyPanel_.SetVisible(false); assemblyPreview_.reset();
            } else {
                // Window visibility propagates to children; enforce the selected page afterwards.
                for(size_t i=0;i<bridge::FirstPersonAssemblyActions.size();++i) {
                    const bool visible=i/6==size_t(std::max(assemblyActionPage_.GetSelected(),0));
                    assemblyArmsClips_[i].SetVisible(visible);assemblyWeaponClips_[i].SetVisible(visible && !assemblySettings_.IndependentHands());
                }
                if(assemblyHandPanel_.IsVisible())ShowAssemblyHandPage(std::max(assemblyHandPage_.GetSelected(),0));
                if(assemblyPreviewRefreshPending_) {
                    assemblyPreviewRefreshDelay_-=dt;
                    if(assemblyPreviewRefreshDelay_<=0) {
                        assemblyPreviewRefreshPending_=false;
                        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                            [this](std::uint64_t){if(assemblyPanel_.IsVisible())RebuildAssemblyPreview();});
                    }
                }
                if (assemblyPreview_) {
                    if (assemblyPreview_->NeedsRender()) { assemblyPreview_->PreUpdate(); assemblyPreview_->Update(dt); }
                    if(!assemblyDraftPreviewDirty_&&assemblyPreview_->IsReady()) {
                        wi::Resource image; image.SetTexture(assemblyPreview_->GetRenderResult3D());
                        assemblyImage_.SetColor(wi::Color::White());
                        assemblyImage_.SetImage(image);
                    }
                    assemblyTime_.SetValue(assemblyPreview_->ClipTime());
                    assemblyPlay_.SetText(assemblyPreview_->IsPlaying() ? "PAUSE" : "PLAY");
                    assemblySave_.SetEnabled(!assemblyDraftPreviewDirty_&&assemblyPreview_->IsReady()&&!assemblyAssetId_.empty());
                    assemblySaveNew_.SetEnabled(!assemblyDraftPreviewDirty_&&assemblyPreview_->IsReady());
                }
                assemblyUndo_.SetEnabled(assemblyCommands_.CanUndo());
                assemblyRedo_.SetEnabled(assemblyCommands_.CanRedo());
                if(!assemblyPreview_){assemblySave_.SetEnabled(false);assemblySaveNew_.SetEnabled(false);}
                diagnosticInput.StopAt("first_person_assembly"); detail::ClearCreatorAssetDragPreview();
                pendingAction_ = EditorAction::None; return;
            }
        }
        if (handGripPanel_.IsVisible())
        {
            if (!session_->Projects().HasProject() ||
                session_->Projects().CurrentProject().projectId != handGripProjectId_)
            { handGripPanel_.SetVisible(false); handGripSession_.reset(); }
            else
            {
                diagnosticInput.StopAt("player_hand_grips");
                detail::ClearCreatorAssetDragPreview();
                pendingAction_ = EditorAction::None;
                return;
            }
        }

        if(particlePicker_.IsVisible()){UpdateParticlePicker(dt);return;}
        if (lightPicker_.IsVisible()) {
            UpdateLightPicker(dt);
            diagnosticInput.StopAt("light_picker");
            pendingAction_=EditorAction::None;
            return;
        }
        UpdateProjectilePreview(dt);
        if (projectileCreatePanel_.IsVisible()) {
            diagnosticInput.StopAt("projectile_editor");detail::ClearCreatorAssetDragPreview();
            pendingAction_=EditorAction::None;return;
        }

        {ScopedCPUProfiling("Studio vegetation tick");TickWd01Vegetation();}
        TickStockPreparations();
        TickTerrainProps();

        // Process the asset browser's drag release after GUI callbacks and
        // before chrome input ownership can short-circuit this frame.
        ProcessPlayerPrefabDrop();
        wi::ecs::Entity dragPlaced = wi::ecs::INVALID_ENTITY;
        if (camera != nullptr)
            dragPlaced = detail::UpdateCreatorAssetDragPreview(*this, *camera);
        else
            detail::ClearCreatorAssetDragPreview();
        if (dragPlaced != wi::ecs::INVALID_ENTITY)
        {
            session_->Selection().Select(dragPlaced);
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
            SyncGizmoSelection();
            SyncSelectionOutline();
            studioChrome_.SetStatusText(
                "PLACE ASSET // LIVE CURSOR INSTANCE COMMITTED // READY");
        }

        if (workspaceLayoutDirty_)
        {
            workspaceLayoutDirty_ = false;
            ResizeLayout();
        }

        viewportBounds_ = studioChrome_.ViewportBounds();
        const XMFLOAT4 pointer = wi::input::GetPointer();
        if(scenePrefabSavePanel_.IsVisible()) {
            pendingAction_=EditorAction::None;
            if(wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE))scenePrefabSavePanel_.SetVisible(false);
            return;
        }
        const bool sceneOverlayAvailable = SceneOverlaysVisible() && !IsTerrainPropBrushActive();
        if (selectionGesture_)
        {
            if (!CurrentSceneOverlayState().CanNavigateViewport() || IsTerrainPropBrushActive() ||
                scenePopupInputCaptured_ || studioChrome_.HasOpenMenuPopup())
                selectionGesture_ = selectionBox_ = false;
            else if (HandleViewportSelection(pointer)) return; // Also finish a drag released over a panel.
        }
        if(!IsTerrainPropBrushActive() && SceneOverlayInputAllowed(pointer) && HandleAssemblyToolbar(pointer))return;
        // An anchored drawing gesture owns viewport input before icon picking
        // or the selected node's gizmo can capture the same press.
        const bool drawingTributary = !riverDrawingReceiver_.empty();
        const bool playerStartCapsuleConsumed = sceneOverlayAvailable && !drawingTributary && HandlePlayerStartCapsule(pointer);
        const bool cameraIconConsumed = sceneOverlayAvailable && !drawingTributary && HandleCameraSceneIcons(pointer);
        const bool audioIconConsumed = sceneOverlayAvailable && !drawingTributary && HandleAudioSceneIcons(pointer);
        bool riverPointConsumed=false;
        {ScopedCPUProfiling("Studio river point handles");
        riverPointConsumed = sceneOverlayAvailable && !drawingTributary && HandleRiverSplineControlPoints(pointer);}
        const bool decalProbeIconConsumed = sceneOverlayAvailable && !drawingTributary && HandleDecalProbeSceneIcons(pointer);
        const bool lightIconConsumed = sceneOverlayAvailable && !drawingTributary && HandleLightSceneIcons(pointer);

        // A vegetation stroke can be released after the pointer has crossed
        // from the viewport onto native GUI or Renegade chrome. Finalize that
        // release before a UI callback, shortcut or ownership check can return
        // from this frame. HandleWd01Vegetation() applies its own focus and
        // viewport guards after completing an in-flight release, so this does
        // not let a brush begin through the UI.
        const bool propsConsumed = HandleTerrainProps(pointer);
        const bool vegetationConsumed =
            HandleWd01Vegetation(pointer);
        bool riverConsumed=false;
        {ScopedCPUProfiling("Studio river drawing");
        riverConsumed=HandleTerrainRiver(pointer);}

        if (sunPreviewPlaying_)
        {
            bridge::SetSunTime(
                sunPreviewCurrent_,
                sunPreviewCurrent_.timeHours +
                    dt * sunPreviewSpeedHoursPerSecond_);
            bridge::ApplySun(
                session_->Scenes().GetScene(),
                EditableWeatherEntity(),
                sunPreviewCurrent_);
            sunTime_.SetValue(sunPreviewCurrent_.timeHours);
            sunAzimuth_.SetValue(sunPreviewCurrent_.azimuthDegrees);
            sunElevation_.SetValue(sunPreviewCurrent_.elevationDegrees);
        }

        {ScopedCPUProfiling("Studio shortcuts");HandleEditorShortcuts();}

        // wiGUI invokes OnClick while Button::Update is still active. Apply
        // editor actions only after the complete GUI update has returned.
        if (pendingAction_ != EditorAction::None)
        {
            diagnosticInput.StopAt("editor_action");
            ProcessPendingAction();
            return;
        }

        // The Renegade-owned shell uses deliberate hit regions rather than
        // stock Wicked widgets. Never let a chrome click fall through into
        // scene selection, gizmo manipulation, or camera navigation.
        if (studioChrome_.ConsumedPointerThisFrame())
        {
            diagnosticInput.StopAt("studio_chrome");
            // Renegade chrome owns this pointer press. Cancel the persistent
            // vegetation tool so a viewport brush can never retain input
            // ownership across top-menu or bottom-drawer interaction.
            DisableWd01VegetationBrush();
            return;
        }

        if (playerStartCapsuleConsumed || cameraIconConsumed || audioIconConsumed ||
            riverPointConsumed || decalProbeIconConsumed || lightIconConsumed)
        {
            diagnosticInput.StopAt("scene_icon");
            return;
        }

        if (propsConsumed) { diagnosticInput.StopAt("terrain_props"); return; }
        if (vegetationConsumed)
        {
            diagnosticInput.StopAt("vegetation");
            return;
        }
        if (riverConsumed)
        {
            diagnosticInput.StopAt("river_brush");
            return;
        }

        if (gizmoSelectionRevision_ != session_->Selection().Revision())
        {
            SyncGizmoSelection();
            SyncSelectionOutline();
        }

        if (HandleCreatorAssetPlacement(pointer))
        {
            diagnosticInput.StopAt("asset_placement");
            return;
        }

        if (HandleZonePointer(pointer)) return;
        if(HandleParticlePlacement(pointer))return;
        if (HandleLightPlacement(pointer))
        {
            diagnosticInput.StopAt("light_placement");
            return;
        }

        {ScopedCPUProfiling("Studio viewport navigation");HandleViewportNavigation(dt, pointer);}
        diagnosticInput.CameraReached(flyCameraActive_);

        if (GetGUI().HasFocus() && !gizmoDragActive_)
        {
            diagnosticInput.StopAt("native_gui_focus");
            return;
        }

        if (gizmoEntity_ != wi::ecs::INVALID_ENTITY &&
            !flyCameraActive_ && !drawingTributary &&
            (gizmoDragActive_ || (!wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) &&
                !wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT))))
        {
            gizmo_.Update(*camera, pointer, *this);
            // Native spline width is persisted in node scale X, but X is
            // often the ALONG-river world axis. Remap the lateral world gizmo
            // handle (Z for X-running reaches, X for Z-running reaches) onto
            // stored scale X. The ordinary gizmo and project format stay intact.
            if(gizmo_.isScalator && gizmo_.IsInteracting() &&
                bridge::IsRiverSplineControlNode(session_->Scenes().GetScene(),gizmoEntity_))
            {
                auto& scene=session_->Scenes().GetScene();
                if(auto* node=scene.transforms.GetComponent(gizmoEntity_)){
                    const bool lateralZ=detail::RiverNodeWidthUsesZHandle(scene,gizmoEntity_);
                    const auto active=gizmo_.state;
                    const bool chosen=(lateralZ?active==Translator::TRANSLATOR_Z:
                        active==Translator::TRANSLATOR_X) ||
                        active==Translator::TRANSLATOR_XYZ;
                    const float originalAxis=lateralZ?gizmoTransformBefore_.scale.z:
                        gizmoTransformBefore_.scale.x;
                    const float draggedAxis=lateralZ?node->scale_local.z:
                        node->scale_local.x;
                    const float factor=chosen && originalAxis>.0001f?
                        draggedAxis/originalAxis:1.f;
                    node->scale_local.x=std::clamp(
                        gizmoTransformBefore_.scale.x*factor,.125f,4.f);
                    node->scale_local.y=gizmoTransformBefore_.scale.y;
                    node->scale_local.z=gizmoTransformBefore_.scale.z;
                    node->translation_local=gizmoTransformBefore_.translation;
                    node->rotation_local=gizmoTransformBefore_.rotation;
                    node->SetDirty();
                    node->UpdateTransform();
                }
            }
            if (gizmo_.IsDragStarted()) gizmoDragActive_ = true;
            if(gizmo_.IsDragStarted() && !gizmo_.isScalator &&
                bridge::IsRiverSplineControlNode(session_->Scenes().GetScene(),gizmoEntity_))
            {
                riverGizmoPreview_=std::make_unique<bridge::RiverNodeMovePreview>(
                    session_->Scenes().GetScene(),gizmoEntity_,gizmoTransformBefore_);
                riverGizmoPreviewRevision_=session_->Scenes().Revision();
            }
            if(riverGizmoPreview_ && gizmo_.IsInteracting() && !gizmo_.IsDragEnded())
                if(const auto* point=session_->Scenes().GetScene().transforms.GetComponent(gizmoEntity_)){
                    auto proposed=bridge::CaptureTransform(*point);
                    if(gizmo_.isScalator){
                        // Only X is meaningful for native WATER node width.
                        // Never let an accidental uniform scale distort Y/Z.
                        proposed.scale.y=gizmoTransformBefore_.scale.y;
                        proposed.scale.z=gizmoTransformBefore_.scale.z;
                        proposed.scale.x=std::clamp(proposed.scale.x,.125f,4.f);
                    }
                    (void)riverGizmoPreview_->Apply(proposed);
                }

            FinishGizmoDrag();

            if (gizmo_.IsInteracting())
            {
                // The controller overwrites gizmo edits, even if inactive.
                bridge::SyncNativeCharacterPoseFromTransform(
                    session_->Scenes().GetScene(), gizmoEntity_);
            }
        }

        if (HandleTerrainSculpt(pointer))
        {
            diagnosticInput.StopAt("terrain_sculpt");
            return;
        }
        if (HandleViewportSelection(pointer))
        {
            diagnosticInput.StopAt("viewport_selection");
            return;
        }

        if (gizmoEntity_ == wi::ecs::INVALID_ENTITY ||
            flyCameraActive_)
        {
            return;
        }

        FinishGizmoDrag();

    }

    void StudioRenderPath::FinishGizmoDrag()
    {
        if (gizmoDragActive_ && gizmo_.IsDragEnded())
        {
            gizmoDragActive_ = false;
            auto* transform =
                session_->Scenes().GetScene().transforms.GetComponent(gizmoEntity_);
            if (transform == nullptr)
            {
                return;
            }

            if(selectionTransformsBefore_.size()>1) {
                auto batch=std::make_unique<bridge::SelectionBatchCommand>();
                for(const auto& entry:selectionTransformsBefore_) {
                    auto* t=session_->Scenes().GetScene().transforms.GetComponent(entry.first);
                    if(!t)continue;
                    auto after=bridge::CaptureTransform(*t);
                    const auto& before=entry.second;
                    // Only changed members enter the atomic transaction.
                    if(bridge::AssemblyTransformChanged(before,after))
                        batch->Add(std::make_unique<bridge::SetTransformCommand>(
                            session_->Scenes().GetScene(),entry.first,before,after));
                    t->translation_local=before.translation;t->rotation_local=before.rotation;
                    t->scale_local=before.scale;t->SetDirty();t->UpdateTransform();
                }
                session_->Commands().Execute(std::move(batch));
                SyncGizmoSelection();RefreshInspector();RefreshStatus();return;
            }
            auto transformAfter = bridge::CaptureTransform(*transform);
            const bool riverNode = bridge::IsRiverSplineControlNode(
                session_->Scenes().GetScene(),gizmoEntity_);
            if(riverNode && gizmo_.isScalator){
                // The lateral gizmo handle was already mapped into stored X
                // during Update. Other axes are never committed as width.
                transformAfter.translation=gizmoTransformBefore_.translation;
                transformAfter.rotation=gizmoTransformBefore_.rotation;
                transformAfter.scale.y=gizmoTransformBefore_.scale.y;
                transformAfter.scale.z=gizmoTransformBefore_.scale.z;
                transformAfter.scale.x=std::clamp(transformAfter.scale.x,.125f,4.f);
            }
            if(riverGizmoPreview_)
            {
                riverGizmoPreview_->Restore();
                riverGizmoPreview_.reset();
            }

            transform->translation_local =
                gizmoTransformBefore_.translation;
            transform->rotation_local =
                gizmoTransformBefore_.rotation;
            transform->scale_local =
                gizmoTransformBefore_.scale;
            transform->SetDirty();
            transform->UpdateTransform();

            if(riverNode && gizmo_.isScalator &&
                std::abs(transformAfter.scale.x-gizmoTransformBefore_.scale.x)<.0001f){
                // The user dragged an along-river or vertical axis, or did not
                // change width: do not record a no-op terrain transaction.
                SyncGizmoSelection();RefreshInspector();RefreshStatus();return;
            }
            if(CommitWaterfallGizmo(gizmoEntity_,transformAfter)){SyncGizmoSelection();RefreshInspector();RefreshStatus();return;}
            if (riverNode || bridge::RiverTransformNeedsTerrainTransaction(
                session_->Scenes().GetScene(),gizmoEntity_))
            {
                const auto entity=gizmoEntity_;
                const auto before=gizmoTransformBefore_;
                const auto revision=session_->Scenes().Revision();
                wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this,entity,before,transformAfter,revision,riverNode](std::uint64_t)
                {
                    if (!session_ || testLevelRuntime_.IsActive() ||
                        revision!=session_->Scenes().Revision()) return;
                    if (!session_->Commands().Execute(std::make_unique<bridge::SetWatercourseTransformCommand>(
                        session_->Scenes().GetScene(),entity,before,transformAfter)))
                        studioChrome_.SetStatusText(riverNode?
                            "RIVER EDIT REFUSED // Width must preserve valid banks and connections":
                            "MOVE NOT APPLIED // Linked channel exceeds terrain limits or has conflicting edits");
                    SyncGizmoSelection();RefreshInspector();RefreshStatus();
                });
            }
            else
                session_->Commands().Execute(
                    std::make_unique<bridge::SetTransformCommand>(
                        session_->Scenes().GetScene(),gizmoEntity_,gizmoTransformBefore_,transformAfter));
            gizmoTransformBefore_ = transformAfter;
            RefreshInspector();
            RefreshStatus();
        }
    }

    void StudioRenderPath::Compose(const wi::graphics::CommandList cmd) const
    {
        if(lightPickerFrameSuspended_) {
            // Every suspended-scene modal uses the same 2D composition boundary.
            // Resize can replace the main 3D targets while only a private preview
            // is rendering, so no modal may sample the main scene's unwritten image.
            wi::image::Params backdrop(0,0,float(GetLogicalWidth()),float(GetLogicalHeight()),HologramPanel);
            wi::image::Draw(nullptr,backdrop,cmd);
            wi::RenderPath2D::Compose(cmd);
            if(dialogueFrameSuspended_) {
                dialogueGui_.Render(*this,cmd);
                if(modelImportPanel_.IsVisible() && importMaterials_){importMaterials_->render(cmd);importMaterials_->held.draw(cmd);importMaterials_->parts.draw(cmd);}
                if (RigEditingVisible()) DrawImportRig(cmd);
                if (modelImportPanel_.IsVisible() && importPage_==ImportPage::Retarget && rtScene_.IsValid()) DrawRetargetSource(cmd);
            }
            else ComposeUiForeground(cmd);
            return;
        }
        if (testLevelFrameSuspended_ || testLevelRuntime_.IsActive())
        {
            wi::RenderPath2D::Compose(cmd);
            ComposeUiForeground(cmd);
            return;
        }
        if (pathTracePreviewActive_)
        {
            RenderPath3D_PathTracing::Compose(cmd);
            ComposeUiForeground(cmd);
            return;
        }
        auto* device = wi::graphics::GetDevice();
        wi::image::Params sceneImage;
        sceneImage.blendFlag = wi::enums::BLENDMODE_OPAQUE;
        sceneImage.quality = wi::image::QUALITY_LINEAR;
        sceneImage.enableFullScreen();
        wi::image::Draw(&GetRenderResult3D(),sceneImage,cmd);
        if (wi::renderer::GetDebugLightCulling() ||
            wi::renderer::GetVariableRateShadingClassificationDebug() ||
            wi::renderer::GetSurfelGIDebugEnabled())
        {
            sceneImage.blendFlag = wi::enums::BLENDMODE_PREMULTIPLIED;
            wi::image::Draw(&debugUAV,sceneImage,cmd);
        }
        const auto overlays = CurrentSceneOverlayState();
        // The spawn capsule shares the viewport's visibility, including the docked Lab.
        if (!overlays.CanNavigateViewport())
        {
            wi::RenderPath2D::Compose(cmd);
            ComposeUiForeground(cmd);
            return;
        }
        const wi::graphics::Rect viewportScissor = {
            static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.x)),
            static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.y)),
            static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.z)),
            static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.w)),
        };
        device->BindScissorRects(1, &viewportScissor, cmd);

        const bool showSceneTools = overlays.Visible() && !cockpitPreviewCamera_;
        if (showSceneTools)
            DrawMarkerIconOverlay(*this,*this,cmd);

        // Draw the capsule after temporal postprocessing, before GUI, alongside the gizmo.
        // Project its connected 3D edges using one camera matrix for this frame.
        if (!projectHubVisible_ && !assemblyPanel_.IsVisible() &&
            !handGripPanel_.IsVisible() && !modelImportPanel_.IsVisible() &&
            !projectileCreatePanel_.IsVisible() && !launchSocketPanel_.IsVisible() && session_ && camera)
        {
            const auto& scene = session_->Scenes().GetScene();
            const auto resolved = ResolveStudioPlayerStart(scene,session_->Scenes().Revision(),session_->Commands().Revision());
            const auto entity = resolved.start.entity;
            const auto* transform = scene.transforms.GetComponent(entity);
            if (resolved.resolution == bridge::PlayerStartResolution::Success &&
                transform && session_->Scenes().IsHierarchyVisible(entity))
            {
                const bool selected =
                    session_->Selection().SelectedEntity() == entity;
                const auto settings = bridge::SanitizePlayerControllerSettings(
                    resolved.start.settings);
                const auto feet = transform->GetPosition();
                const float radius = settings.capsuleRadius;
                const float height = bridge::PlayerCapsuleTotalHeight(settings);
                const auto vp = EditorOverlayViewProjection(*camera);
                const auto edge = [&](const XMFLOAT3& a, const XMFLOAT3& b)
                {
                    XMFLOAT4 ca, cb;
                    XMStoreFloat4(&ca, XMVector4Transform(
                        XMVectorSet(a.x,a.y,a.z,1), vp));
                    XMStoreFloat4(&cb, XMVector4Transform(
                        XMVectorSet(b.x,b.y,b.z,1), vp));
                    // Clip homogeneous line endpoints at the camera planes.
                    const auto clip = [&](float da, float db)
                    {
                        if (da < 0 && db < 0) return false;
                        if (da < 0 || db < 0)
                        {
                            const float t = da / (da-db);
                            const XMFLOAT4 c(ca.x+(cb.x-ca.x)*t,
                                ca.y+(cb.y-ca.y)*t, ca.z+(cb.z-ca.z)*t,
                                ca.w+(cb.w-ca.w)*t);
                            if (da < 0) ca=c; else cb=c;
                        }
                        return true;
                    };
                    if (!clip(ca.w-0.001f,cb.w-0.001f) ||
                        !clip(ca.z,cb.z) || !clip(ca.w-ca.z,cb.w-cb.z))
                        return;
                    const float ax=(ca.x/ca.w*0.5f+0.5f)*GetLogicalWidth();
                    const float ay=(-ca.y/ca.w*0.5f+0.5f)*GetLogicalHeight();
                    const float bx=(cb.x/cb.w*0.5f+0.5f)*GetLogicalWidth();
                    const float by=(-cb.y/cb.w*0.5f+0.5f)*GetLogicalHeight();
                    const float dx=bx-ax, dy=by-ay;
                    wi::image::Params params;
                    params.pos=XMFLOAT3((ax+bx)*0.5f,(ay+by)*0.5f,0);
                    params.siz=XMFLOAT2(std::sqrt(dx*dx+dy*dy),1.5f);
                    params.pivot=XMFLOAT2(0.5f,0.5f);
                    params.rotation=std::atan2(dy,dx);
                    params.color=selected ? wi::Color(255,122,31,255)
                        : wi::Color(51,214,255,230);
                    params.blendFlag=wi::enums::BLENDMODE_ALPHA;
                    wi::image::Draw(nullptr,params,cmd);
                };
                const auto point = [&](float angle, float ringRadius, float y)
                {
                    return XMFLOAT3(feet.x+std::cos(angle)*ringRadius,
                        feet.y+y,feet.z+std::sin(angle)*ringRadius);
                };
                constexpr int segments=48;
                // Cylinder seams and cap latitude rings share exact endpoints.
                for (int cap=0; cap<2; ++cap)
                {
                    const float center=cap ? height-radius : radius;
                    for (int ring=0; ring<3; ++ring)
                    {
                        const float latitude=ring*XM_PIDIV2/3;
                        const float rr=radius*std::cos(latitude);
                        const float y=center+(cap?1:-1)*radius*std::sin(latitude);
                        for (int i=0;i<segments;++i)
                            edge(point(i*XM_2PI/segments,rr,y),
                                point((i+1)*XM_2PI/segments,rr,y));
                    }
                }
                for (int meridian=0;meridian<8;++meridian)
                {
                    const float angle=meridian*XM_2PI/8;
                    edge(point(angle,radius,radius),
                        point(angle,radius,height-radius));
                    for (int cap=0;cap<2;++cap)
                    {
                        const float center=cap?height-radius:radius;
                        for (int i=0;i<12;++i)
                        {
                            const float a=i*XM_PIDIV2/12,b=(i+1)*XM_PIDIV2/12;
                            edge(point(angle,radius*std::cos(a),
                                center+(cap?1:-1)*radius*std::sin(a)),
                                point(angle,radius*std::cos(b),
                                center+(cap?1:-1)*radius*std::sin(b)));
                        }
                    }
                }

            }
        }

        if (!cockpitPreviewCamera_ && !projectHubVisible_ && !handGripPanel_.IsVisible() && !assemblyPanel_.IsVisible() &&
            !projectileCreatePanel_.IsVisible() && !launchSocketPanel_.IsVisible() &&
            !scenePrefabSavePanel_.IsVisible() &&
            outlinedSelection_ != wi::ecs::INVALID_ENTITY &&
            selectionOutlineMask_.IsValid())
        {
            wi::renderer::BindCommonResources(cmd);
            // Thickness was 2.0, double Wicked's default, which read as a
            // heavy halo rather than a projected edge. 1.0 is one pixel.
            wi::renderer::Postprocess_Outline(
                selectionOutlineMask_,
                cmd,
                0.1f,
                1.0f,
                XMFLOAT4(0.30f, 0.86f, 1.0f, 0.90f));
        }

        bool physicsAuthoringGizmo = false;
        if (session_ && studioChrome_.IsPhysicsLabActive() && gizmoEntity_ != wi::ecs::INVALID_ENTITY)
        {
            const auto& scene = session_->Scenes().GetScene();
            physicsAuthoringGizmo = scene.constraints.Contains(gizmoEntity_) ||
                bridge::GetCompoundPartParent(scene, gizmoEntity_) != wi::ecs::INVALID_ENTITY;
        }
        if ((showSceneTools || physicsAuthoringGizmo) && !projectHubVisible_ && !handGripPanel_.IsVisible() &&
            !assemblyPanel_.IsVisible() && !projectileCreatePanel_.IsVisible() && !launchSocketPanel_.IsVisible() &&
            !scenePrefabSavePanel_.IsVisible() &&
            !gizmoSuppressedForCameraView_ && !cockpitPreviewCamera_ &&
            gizmoEntity_ != wi::ecs::INVALID_ENTITY)
        {
            gizmo_.Draw(*camera, wi::input::GetPointer(), cmd);
        }

        if (showSceneTools)
        {
            DrawSelectionGesture(cmd);
            if (!projectileCreatePanel_.IsVisible() && !launchSocketPanel_.IsVisible())
                DrawPlayerCameraPreview(cmd);
        }

        const wi::graphics::Rect fullScissor = {
            0,
            0,
            static_cast<std::int32_t>(GetPhysicalWidth()),
            static_cast<std::int32_t>(GetPhysicalHeight()),
        };
        device->BindScissorRects(1, &fullScissor, cmd);
        wi::RenderPath2D::Compose(cmd);
        ComposeUiForeground(cmd);
    }

    void StudioRenderPath::ComposeUiForeground(const wi::graphics::CommandList cmd) const
    {
        const wi::graphics::Rect full = {0,0,
            static_cast<std::int32_t>(GetPhysicalWidth()),
            static_cast<std::int32_t>(GetPhysicalHeight())};
        wi::graphics::GetDevice()->BindScissorRects(1,&full,cmd);
        if (projectLoadingOverlay_.IsVisible())
        {
            // Final opaque owner: independent of wiGUI activation/registration order.
            projectLoadingOverlay_.Render(*this,cmd);
            return;
        }
        if (!dialogueFrameSuspended_ && !lightPickerFrameSuspended_ &&
            !testLevelRuntime_.IsActive() && GetGUI().IsVisible())
            studioChrome_.RenderPopups(*this,cmd);
    }

    void StudioRenderPath::ResizeLayout()
    {
        RenderPath3D::ResizeLayout();

        const float width = GetLogicalWidth();
        const float height = GetLogicalHeight();
        const bool sideBySide=assemblyHandPanel_.IsVisible() && width>=1840;
        assemblyPanel_.SetPos(XMFLOAT2(sideBySide?20.0f:std::max(0.0f,(width-1080)*0.5f),std::max(0.0f,(height-810)*0.5f)));
        assemblyHandPanel_.SetPos(XMFLOAT2(sideBySide?1120.0f:std::max(0.0f,(width-730)*0.5f),std::max(0.0f,(height-780)*0.5f)));
        ResizeImportWorkspace(width, height);
        pickupPanel_.SetPos(XMFLOAT2(
            std::max(0.0f, (width - 560.0f) * 0.5f),
            std::max(30.0f, (height - 740.0f) * 0.5f)));
        lootPanel_.SetPos(XMFLOAT2(std::max(0.f,(width-560.f)*.5f),std::max(30.f,(height-500.f)*.5f)));
        handGripPanel_.SetPos(XMFLOAT2(
            std::max(0.0f, (width - 560.0f) * 0.5f),
            std::max(60.0f, (height - 550.0f) * 0.5f)));
        const bool showAssistantDock = assistantDock_.IsOpen() &&
            !projectHubVisible_ && width >= 1300.0f;
        const float assistantDockWidth = showAssistantDock
            ? std::clamp(width * 0.20f, 290.0f, 328.0f) : 0.0f;
        studioChrome_.SetAssistantDockWidth(assistantDockWidth);
        studioChrome_.SetLayout(width, height);
        assistantDock_.SetLayout(
            width - assistantDockWidth, 64.0f,
            assistantDockWidth > 0.0f ? assistantDockWidth : 290.0f,
            height - 64.0f - 28.0f);
        assistantDock_.Panel().SetVisible(showAssistantDock);
        projectHubChrome_.SetLayout(width, height);

        projectLoadingOverlay_.SetLayout(width, height);
        const XMFLOAT4 n = projectHubChrome_.NewProjectInputBounds();
        hubNewProjectNameInput_.SetPos(XMFLOAT2(n.x,n.y));
        hubNewProjectNameInput_.SetSize(XMFLOAT2(n.z-n.x,n.w-n.y));
        const XMFLOAT4 c = projectHubChrome_.NewProjectConfirmBounds();
        hubNewProjectConfirmButton_.SetPos(XMFLOAT2(c.x,c.y));
        hubNewProjectConfirmButton_.SetSize(XMFLOAT2(c.z-c.x,c.w-c.y));
        const XMFLOAT4 x = projectHubChrome_.NewProjectCancelBounds();
        hubNewProjectCancelButton_.SetPos(XMFLOAT2(x.x,x.y));
        hubNewProjectCancelButton_.SetSize(XMFLOAT2(x.z-x.x,x.w-x.y));
        const float toolbarHeight = 54.0f;
        const float leftWidth = projectHubVisible_
            ? std::clamp(width * 0.2f, 250.0f, 310.0f)
            : studioChrome_.HierarchyWidth();
        const float rightWidth = projectHubVisible_
            ? std::clamp(width * 0.22f, 290.0f, 350.0f)
            : studioChrome_.InspectorWidth();
        const float bottomHeight = projectHubVisible_
            ? std::clamp(height * 0.22f, 160.0f, 220.0f)
            : studioChrome_.DrawerHeight();

        viewportBounds_ = projectHubVisible_
            ? XMFLOAT4(
                leftWidth + 16.0f,
                toolbarHeight + 16.0f,
                width - rightWidth - 16.0f,
                height - bottomHeight - 16.0f)
            : studioChrome_.ViewportBounds();

        toolbarPanel_.SetPos(XMFLOAT2(8.0f, 8.0f));
        toolbarPanel_.SetSize(XMFLOAT2(width - 16.0f, toolbarHeight));
        workspaceTitle_.SetPos(XMFLOAT2(14.0f, 12.0f));
        workspaceTitle_.SetSize(XMFLOAT2(300.0f, 30.0f));
        translateToolButton_.SetPos(XMFLOAT2(314.0f, 9.0f));
        translateToolButton_.SetSize(XMFLOAT2(92.0f, 30.0f));
        rotateToolButton_.SetPos(XMFLOAT2(414.0f, 9.0f));
        rotateToolButton_.SetSize(XMFLOAT2(100.0f, 30.0f));
        scaleToolButton_.SetPos(XMFLOAT2(522.0f, 9.0f));
        scaleToolButton_.SetSize(XMFLOAT2(92.0f, 30.0f));
        gridToggleButton_.SetPos(XMFLOAT2(630.0f, 9.0f));
        gridToggleButton_.SetSize(XMFLOAT2(92.0f, 30.0f));
        projectHubButton_.SetPos(XMFLOAT2(width - 132.0f, 9.0f));
        projectHubButton_.SetSize(XMFLOAT2(108.0f, 30.0f));
        statusLabel_.SetPos(XMFLOAT2(736.0f, 14.0f));
        statusLabel_.SetSize(XMFLOAT2(
            std::max(120.0f, width - 890.0f),
            24.0f));

        hierarchyPanel_.SetPos(XMFLOAT2(8.0f, toolbarHeight + 16.0f));
        hierarchyPanel_.SetSize(XMFLOAT2(
            leftWidth,
            height - toolbarHeight - 24.0f));
        hierarchyLabel_.SetPos(XMFLOAT2(12.0f, 10.0f));
        hierarchyLabel_.SetSize(XMFLOAT2(leftWidth - 24.0f, 28.0f));
        hierarchyTree_.SetPos(XMFLOAT2(10.0f, 44.0f));
        hierarchyTree_.SetSize(XMFLOAT2(
            leftWidth - 20.0f,
            height - toolbarHeight - 82.0f));
        hierarchySearch_.SetPos(XMFLOAT2(12.0f, 117.0f));
        hierarchySearch_.SetSize(XMFLOAT2(leftWidth - 24.0f, 31.0f));

        inspectorPanel_.SetPos(XMFLOAT2(
            projectHubVisible_ ? width - rightWidth - 8.0f :
                width - rightWidth - assistantDockWidth,
            projectHubVisible_ ? toolbarHeight + 16.0f : 64.0f));
        inspectorPanel_.SetSize(XMFLOAT2(
            rightWidth,
            projectHubVisible_
                ? height - toolbarHeight - 24.0f
                : height - 64.0f - 28.0f));
        const float inspectorContentPanelWidth = rightWidth - inspectorPanel_.GetControlSize();
        inspectorLabel_.SetPos(XMFLOAT2(12.0f, 10.0f));
        inspectorLabel_.SetSize(XMFLOAT2(inspectorContentPanelWidth - 24.0f, 28.0f));
        const float fieldGap = 8.0f;
        const float fieldWidth = (inspectorContentPanelWidth - 40.0f) / 3.0f;
        const auto positionInputRow = [&](
            wi::gui::TextInputField& x,
            wi::gui::TextInputField& y,
            wi::gui::TextInputField& z,
            const float rowY)
        {
            x.SetPos(XMFLOAT2(12.0f, rowY));
            y.SetPos(XMFLOAT2(12.0f + fieldWidth + fieldGap, rowY));
            z.SetPos(XMFLOAT2(
                12.0f + (fieldWidth + fieldGap) * 2.0f,
                rowY));
            x.SetSize(XMFLOAT2(fieldWidth, 28.0f));
            y.SetSize(XMFLOAT2(fieldWidth, 28.0f));
            z.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        };
        positionLabel_.SetPos(XMFLOAT2(12.0f, 44.0f));
        positionLabel_.SetSize(XMFLOAT2(inspectorContentPanelWidth - 24.0f, 20.0f));
        positionInputRow(
            translationX_,
            translationY_,
            translationZ_,
            64.0f);
        rotationLabel_.SetPos(XMFLOAT2(12.0f, 104.0f));
        rotationLabel_.SetSize(XMFLOAT2(inspectorContentPanelWidth - 24.0f, 20.0f));
        positionInputRow(rotationX_, rotationY_, rotationZ_, 124.0f);
        scaleLabel_.SetPos(XMFLOAT2(12.0f, 164.0f));
        scaleLabel_.SetSize(XMFLOAT2(inspectorContentPanelWidth - 24.0f, 20.0f));
        positionInputRow(scaleX_, scaleY_, scaleZ_, 184.0f);

        const float environmentFieldWidth = inspectorContentPanelWidth - 24.0f;
        const auto positionEnvironmentWidget =
            [environmentFieldWidth](
                wi::gui::Widget& widget,
                const float rowY,
                const float height = 28.0f)
        {
            widget.SetPos(XMFLOAT2(12.0f, rowY));
            widget.SetSize(XMFLOAT2(environmentFieldWidth, height));
        };
        positionEnvironmentWidget(sceneIdentityLabel_, 224.0f, 20.0f);
        positionEnvironmentWidget(sceneNameInput_, 244.0f);
        positionEnvironmentWidget(sceneLayerLabel_, 282.0f, 20.0f);
        const float layerActionWidth = (environmentFieldWidth - 8.0f) * 0.5f;
        sceneLayerAllButton_.SetPos(XMFLOAT2(12.0f, 302.0f));
        sceneLayerNoneButton_.SetPos(XMFLOAT2(20.0f + layerActionWidth, 302.0f));
        sceneLayerAllButton_.SetSize(XMFLOAT2(layerActionWidth, 28.0f));
        sceneLayerNoneButton_.SetSize(XMFLOAT2(layerActionWidth, 28.0f));
        const float layerBitGap = 4.0f;
        const float layerBitWidth =
            (environmentFieldWidth - layerBitGap * 7.0f) / 8.0f;
        for (std::size_t bit = 0; bit < sceneLayerBits_.size(); ++bit)
        {
            const float x = 12.0f +
                static_cast<float>(bit % 8u) * (layerBitWidth + layerBitGap);
            const float y = 336.0f +
                static_cast<float>(bit / 8u) * 26.0f;
            sceneLayerBits_[bit].SetPos(XMFLOAT2(x, y));
            sceneLayerBits_[bit].SetSize(XMFLOAT2(layerBitWidth, 22.0f));
        }
        positionEnvironmentWidget(sceneMetadataLabel_, 446.0f, 20.0f);
        // Both actions belong to Metadata; keep the pickup shortcut in the
        // same row, not in the overlapping Character/Make Character block.
        const float metadataChoiceWidth = (environmentFieldWidth - 8.0f) * 0.5f;
        sceneMetadataPreset_.SetPos(XMFLOAT2(12.0f, 466.0f));
        sceneMetadataPreset_.SetSize(XMFLOAT2(metadataChoiceWidth, 28.0f));
        scenePickupButton_.SetPos(XMFLOAT2(20.0f + metadataChoiceWidth, 466.0f));
        scenePickupButton_.SetSize(XMFLOAT2(metadataChoiceWidth, 28.0f));
        positionEnvironmentWidget(sceneObjectLabel_, 506.0f, 20.0f);
        const float objectToggleWidth = (environmentFieldWidth - 8.0f) * 0.5f;
        const auto layoutObjectToggle = [objectToggleWidth](
            wi::gui::Widget& widget,
            const int column,
            const float y)
        {
            widget.SetPos(XMFLOAT2(
                12.0f + static_cast<float>(column) * (objectToggleWidth + 8.0f),
                y));
            widget.SetSize(XMFLOAT2(objectToggleWidth, 28.0f));
        };
        layoutObjectToggle(sceneObjectRenderable_, 0, 526.0f);
        layoutObjectToggle(sceneObjectCastShadow_, 1, 526.0f);
        layoutObjectToggle(sceneObjectForeground_, 0, 558.0f);
        layoutObjectToggle(sceneObjectMainCamera_, 1, 558.0f);
        layoutObjectToggle(sceneObjectReflections_, 0, 590.0f);
        layoutObjectToggle(sceneObjectWetmap_, 1, 590.0f);
        positionEnvironmentWidget(playerPrefab_, 224.0f);
        positionEnvironmentWidget(playerPrefabSave_, 258.0f);
        positionEnvironmentWidget(playerPrefabReset_, 292.0f);
        positionEnvironmentWidget(playerPrefabStatus_, 326.0f, 28.0f);
        positionEnvironmentWidget(playerLabel_, 366.0f, 20.0f);
        positionEnvironmentWidget(playerCameraMode_, 386.0f, 32.0f);
        positionEnvironmentWidget(playerFirstPersonArms_, 422.0f);
        positionEnvironmentWidget(playerHandGrips_, 456.0f);
        playerHandGrips_.SetSize(XMFLOAT2(environmentFieldWidth * 0.49f, 28));
        playerAssembly_.SetPos(XMFLOAT2(12 + environmentFieldWidth * 0.51f, 314));
        playerAssembly_.SetSize(XMFLOAT2(environmentFieldWidth * 0.49f, 28));
        positionEnvironmentWidget(playerCapsuleRadius_, 490.0f);
        positionEnvironmentWidget(playerCapsuleHeight_, 524.0f);
        positionEnvironmentWidget(playerEyeHeight_, 558.0f);
        positionEnvironmentWidget(playerWalkSpeed_, 592.0f);
        positionEnvironmentWidget(playerSprintSpeed_, 626.0f);
        positionEnvironmentWidget(playerJumpSpeed_, 660.0f);
        positionEnvironmentWidget(playerLookSensitivity_, 694.0f);
        positionEnvironmentWidget(playerMaximumSlope_, 728.0f);
        positionEnvironmentWidget(playerGravityFactor_, 762.0f);
        positionEnvironmentWidget(playerMinimumPitch_, 796.0f);
        positionEnvironmentWidget(playerMaximumPitch_, 830.0f);
        LayoutMaterialInspector(environmentFieldWidth);

        positionEnvironmentWidget(cameraLabel_, 506.0f, 20.0f);
        positionEnvironmentWidget(cameraProjection_, 526.0f);
        positionEnvironmentWidget(cameraFieldOfView_, 560.0f);
        positionEnvironmentWidget(cameraNearPlane_, 594.0f);
        positionEnvironmentWidget(cameraFarPlane_, 628.0f);
        positionEnvironmentWidget(cameraFocalLength_, 662.0f);
        positionEnvironmentWidget(cameraApertureSize_, 696.0f);
        positionEnvironmentWidget(cameraOrthoVerticalSize_, 730.0f);
        const float cameraActionWidth = (environmentFieldWidth - 8.0f) * 0.5f;
        cameraAlignToView_.SetPos(XMFLOAT2(12.0f, 764.0f));
        cameraViewFrom_.SetPos(XMFLOAT2(20.0f + cameraActionWidth, 764.0f));
        cameraAlignToView_.SetSize(XMFLOAT2(cameraActionWidth, 28.0f));
        cameraViewFrom_.SetSize(XMFLOAT2(cameraActionWidth, 28.0f));

        positionEnvironmentWidget(decalLabel_, 506.0f, 20.0f);
        positionEnvironmentWidget(decalBaseColorOnlyAlpha_, 528.0f);
        positionEnvironmentWidget(decalSlopeBlend_, 562.0f);
        positionEnvironmentWidget(decalMaterialLabel_, 596.0f, 20.0f);
        positionEnvironmentWidget(decalBaseColorRed_, 620.0f);
        positionEnvironmentWidget(decalBaseColorGreen_, 654.0f);
        positionEnvironmentWidget(decalBaseColorBlue_, 688.0f);
        positionEnvironmentWidget(decalOpacity_, 722.0f);
        positionEnvironmentWidget(decalBaseColorTexture_, 756.0f);

        positionEnvironmentWidget(environmentProbeLabel_, 506.0f, 20.0f);
        positionEnvironmentWidget(environmentProbeResolution_, 530.0f);
        positionEnvironmentWidget(environmentProbeRealtime_, 564.0f);
        positionEnvironmentWidget(environmentProbeInterval_, 598.0f);
        positionEnvironmentWidget(environmentProbeMsaa_, 632.0f);
        positionEnvironmentWidget(environmentProbeViewDistance_, 666.0f);
        positionEnvironmentWidget(environmentProbeRefresh_, 708.0f);

        positionEnvironmentWidget(lightLabel_, 630.0f, 20.0f);
        positionEnvironmentWidget(lightType_, 650.0f);
        positionEnvironmentWidget(lightColorRed_, 684.0f);
        positionEnvironmentWidget(lightColorGreen_, 718.0f);
        positionEnvironmentWidget(lightColorBlue_, 752.0f);
        positionEnvironmentWidget(lightIntensity_, 786.0f);
        positionEnvironmentWidget(lightRange_, 820.0f);
        positionEnvironmentWidget(lightOuterCone_, 854.0f);
        positionEnvironmentWidget(lightInnerCone_, 888.0f);
        positionEnvironmentWidget(lightRadius_, 922.0f);
        positionEnvironmentWidget(lightLength_, 956.0f);
        positionEnvironmentWidget(lightHeight_, 990.0f);
        positionEnvironmentWidget(lightCastShadow_, 1024.0f);
        positionEnvironmentWidget(lightVolumetrics_, 1056.0f);
        positionEnvironmentWidget(lightVolumetricBoost_, 1088.0f);
        // Environment children are positioned by LayoutEnvironmentSections().

        // Terrain rows and nested disclosures are positioned by LayoutTerrainSections().

        const bool environmentSelected =
            environmentWorkspaceActive_;
        const bool terrainSelected = terrainWorkspaceActive_;
        const bool lightSelected =
            session_ != nullptr && !environmentSelected && !terrainSelected &&
            session_->Scenes().GetScene().lights.Contains(
                session_->Selection().SelectedEntity());
        const bool playerStartSelected =
            session_ != nullptr && !environmentSelected && !terrainSelected &&
            bridge::IsPlayerStart(
                session_->Scenes().GetScene(),
                session_->Selection().SelectedEntity());
        LayoutInspectorActions(
            environmentSelected,
            terrainSelected,
            lightSelected,
            false,
            playerStartSelected);
        LayoutS1BInspectorSections();

        contentPanel_.SetPos(XMFLOAT2(
            leftWidth + 16.0f,
            height - bottomHeight - 8.0f));
        contentPanel_.SetSize(XMFLOAT2(
            width - leftWidth - rightWidth - 32.0f,
            bottomHeight));
        contentLabel_.SetPos(XMFLOAT2(12.0f, 10.0f));
        contentLabel_.SetSize(XMFLOAT2(
            contentPanel_.GetSize().x - 24.0f,
            28.0f));
        contentPlaceholder_.SetPos(XMFLOAT2(12.0f, 50.0f));
        contentPlaceholder_.SetSize(XMFLOAT2(
            contentPanel_.GetSize().x - 24.0f,
            bottomHeight - 62.0f));

        const float hubMargin = std::clamp(width * 0.025f, 24.0f, 40.0f);
        const float hubGap = 18.0f;
        const float hubHeaderHeight = 112.0f;
        const float hubStatusHeight = 34.0f;
        const float hubContentTop = hubMargin + hubHeaderHeight;
        const float hubStatusY = std::max(
            hubContentTop + 280.0f,
            height - hubMargin - hubStatusHeight);
        const bool hubCompact = width < 1080.0f;
        const float hubLeftWidth = std::clamp(width * 0.205f, 230.0f, 300.0f);
        const float hubRightWidth = hubCompact
            ? hubLeftWidth
            : std::clamp(width * 0.27f, 310.0f, 410.0f);
        const float hubMainX = hubMargin + hubLeftWidth + hubGap;
        const float hubRightX = hubCompact
            ? hubMargin
            : width - hubMargin - hubRightWidth;
        const float hubMainWidth = std::max(
            220.0f,
            (hubCompact ? width - hubMargin : hubRightX) - hubGap - hubMainX);

        projectHubPanel_.SetPos(XMFLOAT2(0.0f, 0.0f));
        projectHubPanel_.SetSize(XMFLOAT2(width, height));
        hubBrandLabel_.SetPos(XMFLOAT2(hubMargin, hubMargin));
        hubBrandLabel_.SetSize(XMFLOAT2(280.0f, 22.0f));
        hubTitleLabel_.SetPos(XMFLOAT2(hubMargin, hubMargin + 24.0f));
        hubTitleLabel_.SetSize(XMFLOAT2(520.0f, 48.0f));
        hubSubtitleLabel_.SetPos(XMFLOAT2(hubMargin, hubMargin + 75.0f));
        hubSubtitleLabel_.SetSize(XMFLOAT2(width - hubMargin * 2.0f, 26.0f));

        projectNameInput_.SetPos(XMFLOAT2(hubMargin, hubContentTop + 30.0f));
        projectNameInput_.SetSize(XMFLOAT2(hubLeftWidth, 38.0f));
        createProjectButton_.SetPos(XMFLOAT2(hubMargin, hubContentTop + 82.0f));
        createProjectButton_.SetSize(XMFLOAT2(hubLeftWidth, 46.0f));
        openProjectButton_.SetPos(XMFLOAT2(hubMargin, hubContentTop + 140.0f));
        openProjectButton_.SetSize(XMFLOAT2(hubLeftWidth, 42.0f));
        continueProjectButton_.SetPos(XMFLOAT2(hubMargin, hubContentTop + 194.0f));
        continueProjectButton_.SetSize(XMFLOAT2(hubLeftWidth, 40.0f));
        openSceneButton_.SetVisible(false);
        openSceneButton_.SetPos(XMFLOAT2(0.0f, 0.0f));
        openSceneButton_.SetSize(XMFLOAT2(0.0f, 0.0f));

        recentProjectsLabel_.SetPos(XMFLOAT2(hubMainX, hubContentTop));
        recentProjectsLabel_.SetSize(XMFLOAT2(hubMainWidth, 26.0f));
        const float hubCardsTop = hubContentTop + 38.0f;
        const std::size_t hubColumns = hubMainWidth >= 430.0f ? 2u : 1u;
        const std::size_t hubRows =
            (recentProjectButtons_.size() + hubColumns - 1u) / hubColumns;
        const float hubCardGap = 10.0f;
        const float hubCardsAvailable = std::max(
            180.0f,
            hubStatusY - hubCardsTop - 14.0f);
        const float hubCardHeight = std::clamp(
            (hubCardsAvailable - hubCardGap * static_cast<float>(hubRows - 1u)) /
                static_cast<float>(hubRows),
            38.0f,
            68.0f);
        const float hubCardWidth =
            (hubMainWidth - hubCardGap * static_cast<float>(hubColumns - 1u)) /
            static_cast<float>(hubColumns);
        for (std::size_t index = 0; index < recentProjectButtons_.size(); ++index)
        {
            const std::size_t column = index % hubColumns;
            const std::size_t row = index / hubColumns;
            recentProjectButtons_[index].SetPos(XMFLOAT2(
                hubMainX + static_cast<float>(column) * (hubCardWidth + hubCardGap),
                hubCardsTop + static_cast<float>(row) * (hubCardHeight + hubCardGap)));
            recentProjectButtons_[index].SetSize(XMFLOAT2(hubCardWidth, hubCardHeight));
        }

        const float hubDetailsY = hubCompact
            ? hubContentTop + 252.0f
            : hubContentTop;
        const float hubDetailsHeight = hubCompact
            ? std::max(110.0f, hubStatusY - hubDetailsY - 66.0f)
            : std::clamp(height * 0.36f, 210.0f, 300.0f);
        selectedProjectLabel_.SetPos(XMFLOAT2(hubRightX, hubDetailsY));
        selectedProjectLabel_.SetSize(XMFLOAT2(hubRightWidth, hubDetailsHeight));
        launchProjectButton_.SetPos(XMFLOAT2(
            hubRightX,
            hubDetailsY + hubDetailsHeight + 12.0f));
        launchProjectButton_.SetSize(XMFLOAT2(hubRightWidth, 46.0f));

        hubMessageLabel_.SetPos(XMFLOAT2(hubMargin, hubStatusY));
        hubMessageLabel_.SetSize(XMFLOAT2(
            width - hubMargin * 2.0f,
            hubStatusHeight));

        // Layout the Render window only when the Studio layout itself changes.
        // Repositioning Window children every frame breaks Wicked GUI mouse/scroll ownership.
        if (renderWorkspaceActive_)
            LayoutRenderWorkspace();

        if (diagnostics_ != nullptr)
        {
            diagnostics_->rect.left = static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.x + 10.0f));
            diagnostics_->rect.top = static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.y + 10.0f));
            diagnostics_->rect.right = static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.z));
            diagnostics_->rect.bottom = static_cast<std::int32_t>(
                LogicalToPhysical(viewportBounds_.w));
        }
        // Native Window layout and the section registry both own child geometry.
        // A resize must finish with the current selection's complete layout.
        QueueInspectorRefresh();
    }

    void StudioRenderPath::RefreshStatus()
    {
        if (session_ == nullptr)
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "studio", "session.unavailable", "Studio session unavailable");
            statusLabel_.SetText("ENGINEBRIDGE SESSION UNAVAILABLE");
            return;
        }

        const auto& scenes = session_->Scenes();
        if (sceneOpenInProgress_)
        {
            const std::string openingName = wi::helper::GetFileNameFromPath(
                openingScenePath_);
            statusLabel_.SetText("OPENING SCENE // " + openingName);
            studioChrome_.SetStatusText(statusLabel_.GetText());
            return;
        }
        if (!scenes.LastError().empty())
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "scene", "scene.error", scenes.LastError());
            statusLabel_.SetText("SCENE ERROR // " + scenes.LastError());
            studioChrome_.SetSceneDirty(session_->Commands().IsDirty());
            studioChrome_.SetStatusText(statusLabel_.GetText());
            return;
        }

        if (!session_->Documents().LastWarning().empty())
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Warning, "scene", "scene.warning", session_->Documents().LastWarning());
            statusLabel_.SetText(
                "SCENE WARNING // " + session_->Documents().LastWarning());
            studioChrome_.SetSceneDirty(session_->Commands().IsDirty());
            studioChrome_.SetStatusText(statusLabel_.GetText());
            return;
        }

        if(particlePlacementActive_){statusLabel_.SetText("PLACE EFFECT // CLICK A SURFACE // RMB TO FINISH");return;}
        if (lightPlacementActive_)
        {
            statusLabel_.SetText(
                std::string("PLACE ") +
                PlacementLightName(lightPlacementType_) +
                " LIGHT // LEFT CLICK TO PLACE // RMB TO FINISH");
            studioChrome_.SetSceneDirty(session_->Commands().IsDirty());
            studioChrome_.SetStatusText(statusLabel_.GetText());
            return;
        }

        const std::string projectName = session_->Projects().HasProject()
            ? session_->Projects().CurrentProject().name
            : "PROVING GROUND";
        const char* transformTool = gizmo_.isRotator
            ? "ROTATE"
            : gizmo_.isScalator
                ? "SCALE"
                : "MOVE";
        statusLabel_.SetText(
            projectName + " // " +
            std::to_string(scenes.ListEntities().size()) +
            " ITEMS // " +
            transformTool +
            " // UNDO " +
            std::to_string(session_->Commands().UndoCount()) +
            " // REDO " +
            std::to_string(session_->Commands().RedoCount()));
        std::string sceneName = projectName;
        if (!scenes.CurrentPath().empty())
        {
            sceneName = wi::helper::RemoveExtension(
                wi::helper::GetFileNameFromPath(scenes.CurrentPath()));
        }
        studioChrome_.SetSceneName(sceneName);
        studioChrome_.SetSceneDirty(session_->Commands().IsDirty());
        studioChrome_.SetStatusText(statusLabel_.GetText());
    }

    void StudioRenderPath::RefreshHierarchy()
    {
        editorZones_.clear();
        hierarchyTree_.ClearItems();
        std::vector<RenegadeStudioChrome::HierarchyRow> chromeRows;
        if (session_ == nullptr)
        {
            studioChrome_.SetHierarchyRows({});
            return;
        }

        const auto selected = session_->Selection().SelectedEntity();
        const auto weatherEntity = session_->Scenes().WeatherEntity();
        const auto& scene = session_->Scenes().GetScene();
        for (const auto& entity : session_->Scenes().ListEntities())
        {
            if(waterfallRenderer_.Owns(entity.entity))continue;
            const auto effectRoot = bridge::ParticleEffectRoot(scene,entity.entity);
            if(effectRoot != wi::ecs::INVALID_ENTITY && effectRoot != entity.entity)continue;
            // A broken Gate 5 build could serialize Wicked's fallback Weather
            // onto the Terrain entity. Hide only the dedicated Environment
            // carrier; legacy dual-role terrain must remain discoverable.
            if (entity.entity == weatherEntity &&
                !scene.terrains.Contains(entity.entity))
            {
                continue;
            }
            wi::gui::TreeList::Item item;
            item.name = entity.name;
            item.level = entity.depth;
            item.userdata = entity.entity;
            item.open = true;
            item.selected = session_->Selection().Contains(entity.entity);
            hierarchyTree_.AddItem(item);
            const bool zone = bridge::zones::IsZone(scene, entity.entity);
            if (zone) editorZones_.push_back(entity.entity);
            chromeRows.push_back({
                entity.name,
                entity.depth,
                session_->Selection().Contains(entity.entity),
                static_cast<std::uint64_t>(entity.entity),
                entity.logicalAsset,
                zone ? RenegadeStudioChrome::HierarchyCategory::Zones : ToHierarchyCategory(entity.category),
            });
        }
        studioChrome_.SetHierarchyRows(std::move(chromeRows));
    }

    void StudioRenderPath::LayoutInspectorActions(
        const bool environment,
        const bool terrain,
        const bool light,
        const bool sceneCamera,
        const bool playerStart)
    {
        const float width = inspectorPanel_.GetSize().x;
        constexpr float gap = 8.0f;
        const float threeButtonWidth = (width - 40.0f) / 3.0f;
        const float twoButtonWidth = (width - 32.0f) / 2.0f;
        const float actionStart = environment
            ? std::max(1772.0f, inspectorPanel_.GetSize().y - 82.0f)
            : terrain
                ? 1340.0f
                : light
                    ? 1130.0f
                    : sceneCamera
                        ? 804.0f
                        : playerStart
                            ? 670.0f
                        : materialInspectorVisible_
                            ? std::max(630.0f, materialInspectorBottom_ + 16.0f)
                            : 630.0f;
        const float historyRow = environment
            ? actionStart
            : actionStart + 40.0f;
        const float saveRow = historyRow + 40.0f;

        focusButton_.SetPos(XMFLOAT2(12.0f, actionStart));
        duplicateButton_.SetPos(XMFLOAT2(
            12.0f + threeButtonWidth + gap,
            actionStart));
        deleteButton_.SetPos(XMFLOAT2(
            12.0f + (threeButtonWidth + gap) * 2.0f,
            actionStart));
        focusButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));
        duplicateButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));
        deleteButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));

        undoButton_.SetPos(XMFLOAT2(12.0f, historyRow));
        redoButton_.SetPos(XMFLOAT2(
            20.0f + twoButtonWidth,
            historyRow));
        undoButton_.SetSize(XMFLOAT2(twoButtonWidth, 28.0f));
        redoButton_.SetSize(XMFLOAT2(twoButtonWidth, 28.0f));

        saveButton_.SetPos(XMFLOAT2(12.0f, saveRow));
        saveAsButton_.SetPos(XMFLOAT2(
            12.0f + threeButtonWidth + gap,
            saveRow));
        reopenButton_.SetPos(XMFLOAT2(
            12.0f + (threeButtonWidth + gap) * 2.0f,
            saveRow));
        saveButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));
        saveAsButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));
        reopenButton_.SetSize(XMFLOAT2(threeButtonWidth, 28.0f));
    }

    void StudioRenderPath::QueueInspectorRefresh() noexcept
    {
        inspectorRefreshPending_ = true;
    }

    void StudioRenderPath::RefreshInspector()
    {
        if (LayoutZoneInspector()) return;
        // Standalone waterfall selection owns a dedicated panel, not the generic component inspector.
        if(session_ && session_->Selection().Entities().size()<2 && LayoutWaterfallInspector())return;
        if(!projectHubVisible_&&!renderWorkspaceActive_)inspectorPanel_.SetVisible(true);
        diagnosticService_.SetState("inspector_refresh", {{"elapsed_ms", diagnosticService_.ElapsedMs()},
            {"stage", std::string("refresh_entered")}});
        const bool hasSession = session_ != nullptr;
        if(hasSession && (editingSceneRevision_!=session_->Scenes().Revision() ||
            !session_->Scenes().GetScene().transforms.Contains(editingAssembly_)))editingAssembly_=wi::ecs::INVALID_ENTITY;
        const auto selectedEntity = hasSession
            ? session_->Selection().SelectedEntity()
            : wi::ecs::INVALID_ENTITY;
        const auto terrainWorkspaceEntity = hasSession
            ? TerrainInspectorEntity(session_->Scenes().GetScene(),
                selectedEntity, terrainWorkspaceActive_)
            : wi::ecs::INVALID_ENTITY;
        const bool multiple=hasSession && session_->Selection().Entities().size()>1;
        const bool assemblySelected=hasSession && bridge::IsSceneAssembly(session_->Scenes().GetScene(),selectedEntity);
        const auto entity = multiple ? wi::ecs::INVALID_ENTITY : environmentWorkspaceActive_
            ? EditableWeatherEntity()
            : terrainWorkspaceActive_
                ? terrainWorkspaceEntity
                : selectedEntity;
        auto* transform = hasSession
            ? session_->Scenes().GetScene().transforms.GetComponent(
                environmentWorkspaceActive_ || terrainWorkspaceActive_
                    ? wi::ecs::INVALID_ENTITY
                    : selectedEntity)
            : nullptr;
        if(multiple) {
            multiInspectorTransform_.ClearTransform();
            XMVECTOR center=XMVectorZero();float count=0;
            for(auto e:bridge::SelectionRoots(session_->Scenes().GetScene(),session_->Selection().Entities())) {
                center+=bridge::AssemblyWorldMatrix(session_->Scenes().GetScene(),e).r[3];++count;
            }
            if(count>0)center/=count;
            XMStoreFloat3(&multiInspectorTransform_.translation_local,center);
            multiInspectorTransform_.SetDirty();multiInspectorTransform_.UpdateTransform();
            transform=&multiInspectorTransform_;
        }
        // Terrain generation in an older blank Level can leave Weather on the
        // Terrain entity. Terrain mode must still resolve only Terrain controls;
        // Environment owns Weather presentation in its dedicated workspace.
        auto* weather = hasSession && !terrainWorkspaceActive_
            ? session_->Scenes().GetScene().weathers.GetComponent(entity)
            : nullptr;
        auto* terrain = hasSession && !environmentWorkspaceActive_
            ? session_->Scenes().GetScene().terrains.GetComponent(entity)
            : nullptr;
        auto* light = hasSession && !environmentWorkspaceActive_ &&
            !terrainWorkspaceActive_
            ? session_->Scenes().GetScene().lights.GetComponent(entity)
            : nullptr;
        auto* authoredCamera = hasSession && !environmentWorkspaceActive_ &&
            !terrainWorkspaceActive_
            ? session_->Scenes().GetScene().cameras.GetComponent(entity)
            : nullptr;
        auto* decal = hasSession && !environmentWorkspaceActive_ &&
            !terrainWorkspaceActive_
            ? session_->Scenes().GetScene().decals.GetComponent(entity)
            : nullptr;
        auto* environmentProbe = hasSession && !environmentWorkspaceActive_ &&
            !terrainWorkspaceActive_
            ? session_->Scenes().GetScene().probes.GetComponent(entity)
            : nullptr;
        auto* decalMaterial = hasSession && decal != nullptr
            ? session_->Scenes().GetScene().materials.GetComponent(entity)
            : nullptr;
        SyncSelectionOutline();

        bool hasSelectedRiver = false;
        if (hasSession && !terrainWorkspaceActive_ && !environmentWorkspaceActive_)
        {
            const auto& scene = session_->Scenes().GetScene();
            for (std::size_t i = 0; i < scene.splines.GetCount(); ++i)
            {
                const auto root = scene.splines.GetEntity(i);
                const auto* material = scene.materials.GetComponent(root);
                if (material && material->shaderType ==
                        wi::scene::MaterialComponent::SHADERTYPE_WATER &&
                    (selectedEntity == root || scene.Entity_IsDescendant(selectedEntity, root)))
                { hasSelectedRiver = true; break; }
            }
        }
        const bool hasTransform = transform != nullptr;
        const bool hasWeather = weather != nullptr;
        const bool hasTerrain = terrain != nullptr;
        const bool hasLight = light != nullptr;
        const bool hasCamera = authoredCamera != nullptr;
        const bool hasDecal = decal != nullptr;
        const bool hasEnvironmentProbe = environmentProbe != nullptr;
        const bool hasPlayerStart = hasSession &&
            !environmentWorkspaceActive_ && !terrainWorkspaceActive_ &&
            bridge::IsPlayerStart(
                session_->Scenes().GetScene(), selectedEntity);
        const bool sceneComponentsVisible =
            hasSession && selectedEntity != wi::ecs::INVALID_ENTITY &&
            !environmentWorkspaceActive_ && !terrainWorkspaceActive_ &&
            !multiple && !assemblySelected && !hasWeather && !hasTerrain && !hasPlayerStart && !hasSelectedRiver;
        wi::ecs::Entity sceneAuthoringRoot = wi::ecs::INVALID_ENTITY;
        bridge::SceneLayerMaskState sceneLayerState;
        bridge::ObjectParticipationState objectRenderableState;
        bridge::ObjectParticipationState objectCastShadowState;
        bridge::ObjectParticipationState objectForegroundState;
        bridge::ObjectParticipationState objectMainCameraState;
        bridge::ObjectParticipationState objectReflectionsState;
        bridge::ObjectParticipationState objectWetmapState;
        if (sceneComponentsVisible)
        {
            const auto& currentScene = session_->Scenes().GetScene();
            sceneAuthoringRoot = bridge::ResolveSceneComponentAuthoringRoot(
                currentScene, selectedEntity);
            sceneLayerState = bridge::InspectSceneLayerMask(
                currentScene, selectedEntity);
            objectRenderableState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::Renderable);
            objectCastShadowState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::CastShadow);
            objectForegroundState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::Foreground);
            objectMainCameraState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::VisibleInMainCamera);
            objectReflectionsState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::VisibleInReflections);
            objectWetmapState = bridge::InspectObjectParticipation(
                currentScene, selectedEntity,
                bridge::ObjectParticipationProperty::Wetmap);
        }
        const bool hasObjectTargets = objectRenderableState.targetCount > 0;
        if (hasSession && selectedEntity != wi::ecs::INVALID_ENTITY &&
            !environmentWorkspaceActive_ && !terrainWorkspaceActive_)
        {
            const auto* selectedName =
                session_->Scenes().GetScene().names.GetComponent(
                    selectedEntity);
            studioChrome_.SetSelectionName(
                multiple ? std::to_string(session_->Selection().Entities().size())+" objects selected" :
                    selectedName != nullptr ? selectedName->name : std::string{});
        }
        else
        {
            studioChrome_.SetSelectionName({});
        }
        LayoutInspectorActions(
            hasWeather, hasTerrain, hasLight,
            hasCamera || hasDecal || hasEnvironmentProbe,
            hasPlayerStart);

        sceneIdentityLabel_.SetVisible(sceneComponentsVisible);
        sceneNameInput_.SetVisible(sceneComponentsVisible);
        sceneLayerLabel_.SetVisible(sceneComponentsVisible);
        sceneLayerAllButton_.SetVisible(sceneComponentsVisible);
        sceneLayerNoneButton_.SetVisible(sceneComponentsVisible);
        for (auto& bit : sceneLayerBits_)
            bit.SetVisible(sceneComponentsVisible);
        sceneMetadataLabel_.SetVisible(sceneComponentsVisible);
        sceneMetadataPreset_.SetVisible(sceneComponentsVisible);
        scenePickupButton_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectLabel_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectRenderable_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectCastShadow_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectForeground_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectMainCamera_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectReflections_.SetVisible(sceneComponentsVisible && hasObjectTargets);
        sceneObjectWetmap_.SetVisible(sceneComponentsVisible && hasObjectTargets);

        RefreshMaterialInspector(
            sceneComponentsVisible && !hasCamera && !hasDecal &&
                !hasEnvironmentProbe && !hasLight,
            selectedEntity);
        LayoutInspectorActions(
            hasWeather, hasTerrain, hasLight,
            hasCamera || hasDecal || hasEnvironmentProbe,
            hasPlayerStart);

        const auto setPlayerVisible = [hasPlayerStart](wi::gui::Widget& widget)
        {
            widget.SetVisible(hasPlayerStart);
        };
        setPlayerVisible(playerPrefab_);
        setPlayerVisible(playerPrefabSave_);
        setPlayerVisible(playerPrefabReset_);
        setPlayerVisible(playerPrefabStatus_);
        setPlayerVisible(playerLabel_);
        setPlayerVisible(playerCameraMode_);
        setPlayerVisible(playerFirstPersonArms_);
        setPlayerVisible(playerHandGrips_);
        setPlayerVisible(playerAssembly_);
        setPlayerVisible(playerEquipment_);
        setPlayerVisible(playerCapsuleRadius_);
        setPlayerVisible(playerCapsuleHeight_);
        setPlayerVisible(playerEyeHeight_);
        setPlayerVisible(playerWalkSpeed_);
        setPlayerVisible(playerSprintSpeed_);
        setPlayerVisible(playerJumpSpeed_);
        setPlayerVisible(playerLookSensitivity_);
        setPlayerVisible(playerMaximumSlope_);
        setPlayerVisible(playerGravityFactor_);
        setPlayerVisible(playerMinimumPitch_);
        setPlayerVisible(playerMaximumPitch_);
        if (hasPlayerStart)
        {
            RefreshPlayerPrefabInspector();
            const auto settings = bridge::CapturePlayerControllerSettings(
                session_->Scenes().GetScene(), selectedEntity);

            playerFirstPersonArms_.ClearItems();
            playerFirstPersonArmsChoices_.clear();
            playerFirstPersonArmsChoices_.push_back({});
            playerFirstPersonArms_.AddItem("NONE", 0);

            std::size_t selectedArmsChoice = 0;
            bool currentArmsFound = settings.firstPersonArmsAssetId.empty();
            if (session_->Projects().HasProject())
            {
                bridge::AssetRegistry registry;
                std::string registryError;
                const auto& project = session_->Projects().CurrentProject();
                if (bridge::ReadAssetRegistry(
                        project.rootPath,
                        project.projectId,
                        registry,
                        registryError))
                {
                    for (const auto& record : registry.records)
                    {
                        std::string extension =
                            fs::u8path(record.projectRelativePath)
                                .extension().generic_string();
                        std::transform(
                            extension.begin(), extension.end(), extension.begin(),
                            [](const unsigned char value)
                            {
                                return static_cast<char>(std::tolower(value));
                            });
                        if (!record.sourceAvailable || extension != ".rasset")
                            continue;

                        const bool importedProduct = std::any_of(
                            registry.importedProducts.begin(),
                            registry.importedProducts.end(),
                            [&record](const bridge::ImportedProductRecord& product)
                            {
                                return product.productAssetId == record.assetId;
                            });
                        if (!importedProduct ||
                            !bridge::IsValidStableId(record.assetId))
                        {
                            continue;
                        }

                        const std::size_t choice =
                            playerFirstPersonArmsChoices_.size();
                        playerFirstPersonArmsChoices_.push_back(record.assetId);
                        std::string label =
                            fs::u8path(record.projectRelativePath)
                                .filename().generic_string();
                        label += " // " + record.assetId.substr(0, 8);
                        playerFirstPersonArms_.AddItem(label, choice);
                        if (record.assetId == settings.firstPersonArmsAssetId)
                        {
                            selectedArmsChoice = choice;
                            currentArmsFound = true;
                        }
                    }
                }
            }

            if (!currentArmsFound &&
                bridge::IsValidStableId(settings.firstPersonArmsAssetId))
            {
                selectedArmsChoice = playerFirstPersonArmsChoices_.size();
                playerFirstPersonArmsChoices_.push_back(
                    settings.firstPersonArmsAssetId);
                playerFirstPersonArms_.AddItem(
                    "MISSING // " +
                        settings.firstPersonArmsAssetId.substr(0, 12),
                    selectedArmsChoice);
            }
            playerFirstPersonArms_.SetSelected(
                static_cast<int>(selectedArmsChoice));
            playerHandGrips_.SetEnabled(currentArmsFound && !settings.firstPersonArmsAssetId.empty());

            playerCapsuleRadius_.SetValue(settings.capsuleRadius);
            playerCapsuleHeight_.SetValue(
                bridge::PlayerCapsuleTotalHeight(settings));
            playerEyeHeight_.SetValue(settings.eyeHeight);
            playerWalkSpeed_.SetValue(settings.walkSpeed);
            playerSprintSpeed_.SetValue(settings.sprintSpeed);
            playerJumpSpeed_.SetValue(settings.jumpSpeed);
            playerLookSensitivity_.SetValue(settings.lookSensitivity);
            playerMaximumSlope_.SetValue(settings.maximumSlopeDegrees);
            playerGravityFactor_.SetValue(settings.gravityFactor);
            playerMinimumPitch_.SetValue(
                settings.minimumPitch / XM_PI * 180.0f);
            playerMaximumPitch_.SetValue(
                settings.maximumPitch / XM_PI * 180.0f);
        }

        cameraLabel_.SetVisible(hasCamera);
        cameraProjection_.SetVisible(hasCamera);
        cameraFieldOfView_.SetVisible(hasCamera);
        cameraNearPlane_.SetVisible(hasCamera);
        cameraFarPlane_.SetVisible(hasCamera);
        cameraFocalLength_.SetVisible(hasCamera);
        cameraApertureSize_.SetVisible(hasCamera);
        cameraOrthoVerticalSize_.SetVisible(hasCamera);
        cameraAlignToView_.SetVisible(hasCamera);
        cameraViewFrom_.SetVisible(hasCamera);

        decalLabel_.SetVisible(hasDecal);
        decalBaseColorOnlyAlpha_.SetVisible(hasDecal);
        decalSlopeBlend_.SetVisible(hasDecal);
        decalMaterialLabel_.SetVisible(hasDecal && decalMaterial != nullptr);
        decalBaseColorRed_.SetVisible(hasDecal && decalMaterial != nullptr);
        decalBaseColorGreen_.SetVisible(hasDecal && decalMaterial != nullptr);
        decalBaseColorBlue_.SetVisible(hasDecal && decalMaterial != nullptr);
        decalOpacity_.SetVisible(hasDecal && decalMaterial != nullptr);
        decalBaseColorTexture_.SetVisible(hasDecal && decalMaterial != nullptr);
        if (hasDecal && decalMaterial != nullptr)
        {
            decalBaseColorTexture_.SetText(
                decalMaterial->textures[wi::scene::MaterialComponent::BASECOLORMAP]
                        .resource.IsValid()
                    ? "CHANGE DECAL TEXTURE..."
                    : "SELECT DECAL TEXTURE...");
        }
        if (hasDecal)
        {
            const auto state = bridge::CaptureDecal(*decal);
            decalBaseColorOnlyAlpha_.SetCheck(state.baseColorOnlyAlpha);
            decalSlopeBlend_.SetValue(state.slopeBlendPower);
            if (decalMaterial != nullptr)
            {
                const auto material = bridge::CaptureMaterial(*decalMaterial);
                decalBaseColorRed_.SetValue(material.baseColor.x);
                decalBaseColorGreen_.SetValue(material.baseColor.y);
                decalBaseColorBlue_.SetValue(material.baseColor.z);
                decalOpacity_.SetValue(material.baseColor.w);
            }
        }

        environmentProbeLabel_.SetVisible(hasEnvironmentProbe);
        environmentProbeResolution_.SetVisible(hasEnvironmentProbe);
        environmentProbeRealtime_.SetVisible(hasEnvironmentProbe);
        environmentProbeInterval_.SetVisible(hasEnvironmentProbe);
        environmentProbeMsaa_.SetVisible(hasEnvironmentProbe);
        environmentProbeViewDistance_.SetVisible(hasEnvironmentProbe);
        environmentProbeRefresh_.SetVisible(hasEnvironmentProbe);
        if (hasEnvironmentProbe)
        {
            const auto state = bridge::CaptureEnvironmentProbe(*environmentProbe);
            environmentProbeResolution_.SetSelectedByUserdataWithoutCallback(
                state.resolution);
            environmentProbeRealtime_.SetCheck(state.realTime);
            environmentProbeInterval_.SetValue(state.updateInterval);
            environmentProbeMsaa_.SetCheck(state.msaa);
            environmentProbeViewDistance_.SetValue(state.viewDistance);
        }

        if (hasCamera)
        {
            const auto cameraState = bridge::CaptureCamera(*authoredCamera);
            cameraProjection_.SetSelectedByUserdataWithoutCallback(
                cameraState.orthographic ? 1u : 0u);
            cameraFieldOfView_.SetValue(cameraState.fieldOfViewDegrees);
            cameraNearPlane_.SetValue(cameraState.nearPlane);
            cameraFarPlane_.SetValue(cameraState.farPlane);
            cameraFocalLength_.SetValue(cameraState.focalLength);
            cameraApertureSize_.SetValue(cameraState.apertureSize);
            cameraOrthoVerticalSize_.SetValue(cameraState.orthoVerticalSize);
            cameraFieldOfView_.SetEnabled(!cameraState.orthographic);
            cameraOrthoVerticalSize_.SetEnabled(cameraState.orthographic);
        }

        if (sceneComponentsVisible && sceneAuthoringRoot != wi::ecs::INVALID_ENTITY)
        {
            const auto& currentScene = session_->Scenes().GetScene();
            const auto* sceneName = currentScene.names.GetComponent(sceneAuthoringRoot);
            sceneNameInput_.SetValue(sceneName != nullptr ? sceneName->name : std::string{});
            sceneLayerLabel_.SetText(sceneLayerState.mixed
                ? "LAYERS // MIXED // EDITING PRESERVES OTHER BITS"
                : "LAYERS // 32-BIT MASK");
            for (std::uint32_t bit = 0; bit < sceneLayerBits_.size(); ++bit)
            {
                sceneLayerBits_[bit].SetCheck(
                    (sceneLayerState.mask & (std::uint32_t{1} << bit)) != 0u);
            }
            const auto* metadata = currentScene.metadatas.GetComponent(sceneAuthoringRoot);
            sceneMetadataPreset_.SetSelectedByUserdataWithoutCallback(
                static_cast<std::uint64_t>(metadata != nullptr
                    ? metadata->preset
                    : wi::scene::MetadataComponent::Preset::Custom));
            const bool objectMixed = objectRenderableState.mixed ||
                objectCastShadowState.mixed || objectForegroundState.mixed ||
                objectMainCameraState.mixed || objectReflectionsState.mixed ||
                objectWetmapState.mixed;
            sceneObjectLabel_.SetText(objectMixed
                ? "OBJECT // MIXED // WHOLE-ASSET EDIT"
                : "OBJECT // RENDERING");
            sceneObjectRenderable_.SetCheck(objectRenderableState.value);
            sceneObjectCastShadow_.SetCheck(objectCastShadowState.value);
            sceneObjectForeground_.SetCheck(objectForegroundState.value);
            sceneObjectMainCamera_.SetCheck(objectMainCameraState.value);
            sceneObjectReflections_.SetCheck(objectReflectionsState.value);
            sceneObjectWetmap_.SetCheck(objectWetmapState.value);
        }

        const auto setTransformVisible = [this, hasWeather, hasTerrain, hasSelectedRiver](wi::gui::Widget& widget)
        {
            widget.SetVisible(!environmentWorkspaceActive_ && !terrainWorkspaceActive_ && !hasWeather && !hasTerrain && !hasSelectedRiver);
        };
        setTransformVisible(positionLabel_);
        setTransformVisible(rotationLabel_);
        setTransformVisible(scaleLabel_);
        setTransformVisible(translationX_);
        setTransformVisible(translationY_);
        setTransformVisible(translationZ_);
        setTransformVisible(rotationX_);
        setTransformVisible(rotationY_);
        setTransformVisible(rotationZ_);
        setTransformVisible(scaleX_);
        setTransformVisible(scaleY_);
        setTransformVisible(scaleZ_);
        if (hasPlayerStart)
        {
            rotationLabel_.SetText("ROTATION // Y CAMERA HEADING");
            rotationX_.SetVisible(false);
            rotationZ_.SetVisible(false);
            scaleLabel_.SetVisible(false);
            scaleX_.SetVisible(false);
            scaleY_.SetVisible(false);
            scaleZ_.SetVisible(false);
        }
        else
        {
            rotationLabel_.SetText("ROTATION // DEGREES");
        }

        const auto setLightVisible = [hasLight](wi::gui::Widget& widget)
        {
            widget.SetVisible(hasLight);
        };
        setLightVisible(lightLabel_);
        const bool particleEffectSelected=hasSession&&!environmentWorkspaceActive_&&!terrainWorkspaceActive_&&(bridge::ParticleEffectRoot(session_->Scenes().GetScene(),selectedEntity)!=wi::ecs::INVALID_ENTITY||session_->Scenes().GetScene().emitters.Contains(selectedEntity));
        lightPickerButton_.SetVisible(hasLight||particleEffectSelected);lightPickerButton_.SetText(particleEffectSelected?"EDIT EFFECT...":"COLOUR / LIGHT PICKER...");
        setLightVisible(lightType_);
        setLightVisible(lightColorRed_);
        setLightVisible(lightColorGreen_);
        setLightVisible(lightColorBlue_);
        setLightVisible(lightIntensity_);
        setLightVisible(lightRange_);
        setLightVisible(lightOuterCone_);
        setLightVisible(lightInnerCone_);
        setLightVisible(lightRadius_);
        setLightVisible(lightLength_);
        setLightVisible(lightHeight_);
        setLightVisible(lightCastShadow_);
        setLightVisible(lightVolumetrics_);
        setLightVisible(lightVolumetricBoost_);

        const auto setEnvironmentVisible =
            [hasWeather](wi::gui::Widget& widget)
        {
            widget.SetVisible(hasWeather);
        };
        setEnvironmentVisible(environmentPreset_);
        setEnvironmentVisible(weatherTransitionDuration_);
        setEnvironmentVisible(weatherApplyNowButton_);
        setEnvironmentVisible(weatherStartTransitionButton_);
        setEnvironmentVisible(weatherCancelTransitionButton_);
        weatherApplyNowButton_.SetEnabled(hasWeather && selectedWeatherPreset_ != 0);
        weatherStartTransitionButton_.SetEnabled(hasWeather && selectedWeatherPreset_ != 0);
        weatherCancelTransitionButton_.SetEnabled(hasWeather && weatherTransition_.IsActive());
        setEnvironmentVisible(skyMode_);
        setEnvironmentVisible(aerialPerspective_);
        setEnvironmentVisible(skyExposure_);
        stars_.SetVisible(hasWeather);
        nightAuroraEnabled_.SetVisible(hasWeather);
        // Procedural Night Sky runs only with Wicked realistic sky, not texture skyboxes.
        const bool nightSkySupported = hasWeather &&
            bridge::CaptureWeather(*weather).skyMode != bridge::WeatherState::SkyMode::Skybox;
        nightAuroraEnabled_.SetEnabled(nightSkySupported);
        stars_.SetEnabled(nightSkySupported);
        for (auto& slider : nightSkySliders_)
        {
            slider.SetVisible(hasWeather);
            slider.SetEnabled(nightSkySupported);
        }
        setEnvironmentVisible(ambientIntensity_);
        setEnvironmentVisible(fogStart_);
        setEnvironmentVisible(fogDensity_);
        setEnvironmentVisible(heightFog_);
        setEnvironmentVisible(fogHeightStart_);
        setEnvironmentVisible(fogHeightEnd_);
        setEnvironmentVisible(cloudFormation_);
        setEnvironmentVisible(cloudCoverage_);
        setEnvironmentVisible(cloudMovementSpeed_);
        setEnvironmentVisible(cloudStartHeight_);
        setEnvironmentVisible(cloudThickness_);
        setEnvironmentVisible(cloudsCastShadow_);
        setEnvironmentVisible(precipitationMode_);
        setEnvironmentVisible(precipitationIntensity_);
        setEnvironmentVisible(precipitationFallSpeed_);
        setEnvironmentVisible(precipitationParticleScale_);
        setEnvironmentVisible(precipitationWindAzimuth_);
        setEnvironmentVisible(precipitationWindSpeed_);
        setEnvironmentVisible(precipitationTurbulence_);
        setEnvironmentVisible(lightningMode_);
        setEnvironmentVisible(sheetLightningFrequency_);
        setEnvironmentVisible(forkLightningFrequency_);
        setEnvironmentVisible(lightningGlow_);
        setEnvironmentVisible(lightningBranches_);
        setEnvironmentVisible(lightningThunder_);
        setEnvironmentVisible(thunderVolume_);
        setEnvironmentVisible(lightningDelay_);
        setEnvironmentVisible(lightningSoundSet_);
        setEnvironmentVisible(sunPreset_);
        setEnvironmentVisible(sunTime_);
        setEnvironmentVisible(sunAzimuth_);
        setEnvironmentVisible(sunElevation_);
        setEnvironmentVisible(sunPreviewSpeed_);
        setEnvironmentVisible(sunPlayButton_);
        setEnvironmentVisible(sunPauseButton_);
        setEnvironmentVisible(oceanEnabled_);
        setEnvironmentVisible(oceanPreset_);
        setEnvironmentVisible(oceanResolution_);
        setEnvironmentVisible(oceanWaterHeight_);
        setEnvironmentVisible(oceanPatchLength_);
        setEnvironmentVisible(oceanWaveAmplitude_);
        setEnvironmentVisible(oceanChoppyScale_);
        setEnvironmentVisible(oceanTimeScale_);
        setEnvironmentVisible(oceanWindAzimuth_);
        setEnvironmentVisible(oceanWindSpeed_);
        setEnvironmentVisible(oceanWindDependency_);
        setEnvironmentVisible(oceanSurfaceDetail_);
        setEnvironmentVisible(oceanDisplacementTolerance_);
        setEnvironmentVisible(oceanWaterRed_);
        setEnvironmentVisible(oceanWaterGreen_);
        setEnvironmentVisible(oceanWaterBlue_);
        setEnvironmentVisible(oceanWaterOpacity_);
        setEnvironmentVisible(oceanExtinctionRed_);
        setEnvironmentVisible(oceanExtinctionGreen_);
        setEnvironmentVisible(oceanExtinctionBlue_);

        const auto setTerrainVisible = [this, hasTerrain](wi::gui::Widget& widget)
        {
            widget.SetVisible(terrainWorkspaceActive_ && hasTerrain);
        };
        terrainLabel_.SetVisible(
            terrainWorkspaceActive_);
        createTerrainButton_.SetVisible(
            hasSession && terrainWorkspaceActive_ && !hasTerrain);
        setTerrainVisible(terrainSizeReadout_);
        setTerrainVisible(expandTerrainButton_);
        setTerrainVisible(terrainChunkScale_);
        setTerrainVisible(terrainMinimumHeight_);
        setTerrainVisible(terrainMaximumHeight_);
        setTerrainVisible(terrainLowAltitudeBlend_);
        setTerrainVisible(terrainBaseBlend_);
        setTerrainVisible(terrainSlopeBlend_);
        setTerrainVisible(terrainLodBias_);
        setTerrainVisible(terrainMaterialLabel_);
        setTerrainVisible(terrainMaterialPreset_);
        setTerrainVisible(terrainTextureScale_);
        setTerrainVisible(terrainApplyDefaultGrassButton_);
        setTerrainVisible(terrainReloadMaterialButton_);
        setTerrainVisible(terrainSculptLabel_);
        setTerrainVisible(terrainSculptMode_);
        setTerrainVisible(terrainBrushRadius_);
        setTerrainVisible(terrainBrushStrength_);
        setTerrainVisible(terrainBrushFalloff_);
        setTerrainVisible(terrainBrushReadout_);
        setTerrainVisible(terrainStrokeDiagnostic_);
        setTerrainVisible(terrainRiverLabel_);
        setTerrainVisible(terrainRiverBrushButton_);
        setTerrainVisible(terrainRiverWidth_);
        setTerrainVisible(terrainRiverCarveDepth_);
        setTerrainVisible(terrainRiverCarveBank_);
        setTerrainVisible(terrainRiverCarveButton_);
        setTerrainVisible(terrainRiverRockyBedButton_);
        setTerrainVisible(terrainRiverUnlinkButton_);
        setTerrainVisible(terrainRiverExtendFloorButton_);
        setTerrainVisible(terrainRiverStatus_);
        RefreshWd01VegetationControls(hasTerrain);
        RefreshTerrainPropControls();

        translationX_.SetEnabled(hasTransform);
        translationY_.SetEnabled(hasTransform);
        translationZ_.SetEnabled(hasTransform);
        rotationX_.SetEnabled(hasTransform);
        rotationY_.SetEnabled(hasTransform);
        rotationZ_.SetEnabled(hasTransform);
        scaleX_.SetEnabled(hasTransform);
        scaleY_.SetEnabled(hasTransform);
        scaleZ_.SetEnabled(hasTransform);
        focusButton_.SetEnabled(hasTransform);
        duplicateButton_.SetEnabled(hasTransform);
        deleteButton_.SetEnabled(hasTransform);
        focusButton_.SetVisible(!hasWeather);
        duplicateButton_.SetVisible(!hasWeather);
        deleteButton_.SetVisible(!hasWeather);
        duplicateButton_.SetEnabled(
            hasTransform && !hasTerrain && !hasPlayerStart);
        undoButton_.SetEnabled(hasSession && session_->Commands().CanUndo());
        redoButton_.SetEnabled(hasSession && session_->Commands().CanRedo());
        saveButton_.SetEnabled(
            hasSession && !session_->Scenes().CurrentPath().empty());
        saveAsButton_.SetEnabled(hasSession);
        reopenButton_.SetEnabled(
            hasSession && !session_->Scenes().CurrentPath().empty());

        if (hasWeather)
        {
            const auto* name =
                session_->Scenes().GetScene().names.GetComponent(entity);
            SetInspectorHeading(
                environmentWorkspaceActive_
                    ? "ENVIRONMENT // SCENE WEATHER"
                    : "ENVIRONMENT // " +
                        (name != nullptr && !name->name.empty()
                            ? name->name
                            : "ENTITY " + std::to_string(entity)));

            const auto state = bridge::CaptureWeather(*weather);
            environmentPreset_.SetSelectedWithoutCallback(selectedWeatherPreset_);
            weatherTransitionDuration_.SetValue(weatherTransitionDurationSeconds_);
            skyMode_.SetSelectedByUserdataWithoutCallback(
                static_cast<std::uint64_t>(state.skyMode));
            aerialPerspective_.SetCheck(state.aerialPerspective);
            skyExposure_.SetValue(state.skyExposure);
            stars_.SetValue(state.stars);
            const auto nightState = bridge::CaptureNightSky(session_->Scenes().GetScene(), entity);
            nightAuroraEnabled_.SetCheck(nightState.aurora > 0.0f);
            const std::array<float, static_cast<std::size_t>(NightField::Count)> nightValues = {
                nightState.gradient, nightState.zenith.x, nightState.zenith.y, nightState.zenith.z,
                nightState.horizon.x, nightState.horizon.y, nightState.horizon.z, nightState.horizonGlow,
                nightState.aurora, nightState.auroraCoverage, nightState.auroraSpeed, nightState.milkyWay
            };
            for (std::size_t i = 0; i < nightValues.size(); ++i)
                nightSkySliders_[i].SetValue(nightValues[i]);
            ambientIntensity_.SetValue(state.ambientIntensity);
            fogStart_.SetValue(state.fogStart);
            fogDensity_.SetValue(state.fogDensity);
            heightFog_.SetCheck(state.heightFog);
            fogHeightStart_.SetValue(state.fogHeightStart);
            fogHeightEnd_.SetValue(state.fogHeightEnd);
            cloudFormation_.SetSelectedWithoutCallback(static_cast<int>(bridge::CaptureCloudFormation(session_->Scenes().GetScene(),entity)));
            cloudCoverage_.SetValue(state.cloudCoverage);
            cloudMovementSpeed_.SetValue(state.cloudMovementSpeed);
            cloudStartHeight_.SetValue(state.cloudStartHeight);
            cloudThickness_.SetValue(state.cloudThickness);
            cloudsCastShadow_.SetCheck(state.cloudsCastShadow);

            const auto precipitation =
                bridge::CapturePrecipitation(*weather);
            precipitationMode_.SetSelectedByUserdataWithoutCallback(
                static_cast<std::uint64_t>(precipitation.mode));
            precipitationIntensity_.SetValue(precipitation.intensity);
            precipitationFallSpeed_.SetValue(precipitation.fallSpeed);
            precipitationParticleScale_.SetValue(
                precipitation.particleScale);
            precipitationWindAzimuth_.SetValue(
                precipitation.windAzimuthDegrees);
            precipitationWindSpeed_.SetValue(precipitation.windSpeed);
            precipitationTurbulence_.SetValue(precipitation.turbulence);
            RefreshLightningControls();

            const auto sun = bridge::CaptureSun(
                session_->Scenes().GetScene(),
                entity);
            sunPreset_.SetSelectedWithoutCallback(0);
            sunTime_.SetValue(sun.timeHours);
            sunAzimuth_.SetValue(sun.azimuthDegrees);
            sunElevation_.SetValue(sun.elevationDegrees);
            sunPreviewSpeed_.SetValue(sunPreviewSpeedHoursPerSecond_);
            sunPlayButton_.SetEnabled(!sunPreviewPlaying_);
            sunPauseButton_.SetEnabled(sunPreviewPlaying_);

            const auto ocean = bridge::CaptureOcean(*weather);
            oceanEnabled_.SetCheck(ocean.enabled);
            oceanPreset_.SetSelectedWithoutCallback(0);
            oceanResolution_.SetSelectedByUserdataWithoutCallback(
                static_cast<std::uint64_t>(
                    ocean.displacementMapDimension));
            oceanWaterHeight_.SetValue(ocean.waterHeight);
            oceanPatchLength_.SetValue(ocean.patchLength);
            oceanWaveAmplitude_.SetValue(ocean.waveAmplitude);
            oceanChoppyScale_.SetValue(ocean.choppyScale);
            oceanTimeScale_.SetValue(ocean.timeScale);
            oceanWindAzimuth_.SetValue(ocean.windAzimuthDegrees);
            oceanWindSpeed_.SetValue(ocean.windSpeed);
            oceanWindDependency_.SetValue(ocean.windDependency);
            oceanSurfaceDetail_.SetValue(
                static_cast<float>(ocean.surfaceDetail));
            oceanDisplacementTolerance_.SetValue(
                ocean.surfaceDisplacementTolerance);
            oceanWaterRed_.SetValue(ocean.waterColor.x);
            oceanWaterGreen_.SetValue(ocean.waterColor.y);
            oceanWaterBlue_.SetValue(ocean.waterColor.z);
            oceanWaterOpacity_.SetValue(ocean.waterColor.w);
            oceanExtinctionRed_.SetValue(ocean.extinctionColor.x);
            oceanExtinctionGreen_.SetValue(ocean.extinctionColor.y);
            oceanExtinctionBlue_.SetValue(ocean.extinctionColor.z);

            oceanResolution_.SetEnabled(ocean.enabled);
            oceanWaterHeight_.SetEnabled(ocean.enabled);
            oceanPatchLength_.SetEnabled(ocean.enabled);
            oceanWaveAmplitude_.SetEnabled(ocean.enabled);
            oceanChoppyScale_.SetEnabled(ocean.enabled);
            oceanTimeScale_.SetEnabled(ocean.enabled);
            oceanWindAzimuth_.SetEnabled(ocean.enabled);
            oceanWindSpeed_.SetEnabled(ocean.enabled);
            oceanWindDependency_.SetEnabled(ocean.enabled);
            oceanSurfaceDetail_.SetEnabled(ocean.enabled);
            oceanDisplacementTolerance_.SetEnabled(ocean.enabled);
            oceanWaterRed_.SetEnabled(ocean.enabled);
            oceanWaterGreen_.SetEnabled(ocean.enabled);
            oceanWaterBlue_.SetEnabled(ocean.enabled);
            oceanWaterOpacity_.SetEnabled(ocean.enabled);
            oceanExtinctionRed_.SetEnabled(ocean.enabled);
            oceanExtinctionGreen_.SetEnabled(ocean.enabled);
            oceanExtinctionBlue_.SetEnabled(ocean.enabled);

            const bool physicalSky =
                state.skyMode != bridge::WeatherState::SkyMode::Skybox;
            const bool volumetricClouds =
                state.skyMode ==
                bridge::WeatherState::SkyMode::RealisticWithClouds;
            aerialPerspective_.SetEnabled(physicalSky);
            cloudFormation_.SetEnabled(volumetricClouds);
            cloudCoverage_.SetEnabled(volumetricClouds);
            cloudMovementSpeed_.SetEnabled(volumetricClouds);
            cloudStartHeight_.SetEnabled(volumetricClouds);
            cloudThickness_.SetEnabled(volumetricClouds);
            cloudsCastShadow_.SetEnabled(volumetricClouds);
            fogHeightStart_.SetEnabled(state.heightFog);
            fogHeightEnd_.SetEnabled(state.heightFog);
            const bool precipitationEnabled = precipitation.mode !=
                bridge::PrecipitationMode::None;
            precipitationIntensity_.SetEnabled(precipitationEnabled);
            precipitationFallSpeed_.SetEnabled(precipitationEnabled);
            precipitationParticleScale_.SetEnabled(precipitationEnabled);
            // Global wind is independent of precipitation: a windy day can
            // have no rain or snow. These controls write WeatherComponent
            // wind fields used by vegetation and the GPU wind field too.
            precipitationWindAzimuth_.SetEnabled(true);
            precipitationWindSpeed_.SetEnabled(true);
            precipitationTurbulence_.SetEnabled(true);
            SyncGizmoSelection();
            LayoutS1BInspectorSections();
            return;
        }

        if (hasTerrain)
        {
            const auto* name =
                session_->Scenes().GetScene().names.GetComponent(entity);
            SetInspectorHeading(
                (terrainWorkspaceActive_ && vegetationWorkspace_ ? "VEGETATION // " : "TERRAIN // ") +
                (multiple ? std::to_string(session_->Selection().Entities().size())+" OBJECTS" :
                    name != nullptr && !name->name.empty()
                    ? name->name
                    : "ENTITY " + std::to_string(entity)));
            const auto state = bridge::CaptureTerrain(*terrain);
            const float terrainWidthKm = bridge::TerrainWidthMeters(
                state.visibleChunkRadius,
                state.chunkScale) / 1000.0f;
            std::ostringstream terrainSize;
            terrainSize << "CURRENT TERRAIN // " << std::fixed
                        << std::setprecision(2) << terrainWidthKm
                        << " KM x " << terrainWidthKm << " KM";
            terrainSizeReadout_.SetText(terrainSize.str());
            expandTerrainButton_.SetEnabled(
                !state.centerToCamera && !state.removeDistantChunks &&
                state.visibleChunkRadius < bridge::MaximumTerrainChunkRadius);
            terrainChunkScale_.SetValue(state.chunkScale);
            terrainMinimumHeight_.SetValue(state.minimumHeight);
            terrainMaximumHeight_.SetValue(state.maximumHeight);
            terrainLowAltitudeBlend_.SetValue(state.lowAltitudeBlend);
            terrainBaseBlend_.SetValue(state.baseBlend);
            terrainSlopeBlend_.SetValue(state.slopeBlend);
            terrainLodBias_.SetValue(state.lodBias);
            const float textureScale = bridge::CaptureTerrainTextureScale(
                session_->Scenes().GetScene(),
                *terrain);
            terrainTextureScale_.SetValue(textureScale);
            int materialPreset = 0;
            for (int presetIndex = 0; presetIndex < 3; ++presetIndex)
            {
                const auto preset = static_cast<bridge::TerrainMaterialPreset>(
                    presetIndex);
                if (std::abs(
                        textureScale -
                        bridge::MakeTerrainMaterialPreset(preset)) < 0.01f)
                {
                    materialPreset = presetIndex + 1;
                    break;
                }
            }
            terrainMaterialPreset_.SetSelectedWithoutCallback(materialPreset);
            std::ostringstream brush;
            brush << "BRUSH // SIZE " << std::fixed << std::setprecision(0)
                  << terrainBrushRadiusValue_ << " // STRENGTH "
                  << std::setprecision(2) << terrainBrushStrengthValue_;
            terrainBrushReadout_.SetText(brush.str());
            SyncGizmoSelection();
            LayoutS1BInspectorSections();
            return;
        }

        if (hasLight)
        {
            const auto* name =
                session_->Scenes().GetScene().names.GetComponent(entity);
            SetInspectorHeading(
                "LIGHT // " +
                (multiple ? std::to_string(session_->Selection().Entities().size())+" OBJECTS" :
                    name != nullptr && !name->name.empty()
                    ? name->name
                    : "ENTITY " + std::to_string(entity)));
            const auto state = bridge::CaptureLight(*light);
            lightType_.SetSelectedByUserdataWithoutCallback(
                static_cast<std::uint64_t>(state.type));
            lightColorRed_.SetValue(state.color.x);
            lightColorGreen_.SetValue(state.color.y);
            lightColorBlue_.SetValue(state.color.z);
            lightIntensity_.SetValue(state.intensity);
            lightRange_.SetValue(state.range);
            lightOuterCone_.SetValue(state.outerConeDegrees);
            lightInnerCone_.SetValue(state.innerConeDegrees);
            lightRadius_.SetValue(state.radius);
            lightLength_.SetValue(state.length);
            lightHeight_.SetValue(state.height);
            lightCastShadow_.SetCheck(state.castShadow);
            lightVolumetrics_.SetCheck(state.volumetrics);
            lightVolumetricBoost_.SetValue(state.volumetricBoost);

            const bool directional = state.type ==
                wi::scene::LightComponent::DIRECTIONAL;
            const bool point = state.type ==
                wi::scene::LightComponent::POINT;
            const bool spot = state.type ==
                wi::scene::LightComponent::SPOT;
            const bool rectangle = state.type ==
                wi::scene::LightComponent::RECTANGLE;
            lightRange_.SetEnabled(!directional);
            lightOuterCone_.SetVisible(spot);
            lightInnerCone_.SetVisible(spot);
            lightRadius_.SetVisible(directional || point || spot);
            lightLength_.SetVisible(point || rectangle);
            lightHeight_.SetVisible(rectangle);
            lightVolumetricBoost_.SetEnabled(state.volumetrics);
        }

        if (!hasTransform)
        {
            if (!hasLight)
            {
                SetInspectorHeading(terrainWorkspaceActive_
                    ? "TERRAIN // CREATE OR EDIT LANDSCAPE"
                    : "TRANSFORM // SELECT AN ENTITY");
            }
            translationX_.SetValue(0.0f);
            translationY_.SetValue(0.0f);
            translationZ_.SetValue(0.0f);
            rotationX_.SetValue(0.0f);
            rotationY_.SetValue(0.0f);
            rotationZ_.SetValue(0.0f);
            scaleX_.SetValue(1.0f);
            scaleY_.SetValue(1.0f);
            scaleZ_.SetValue(1.0f);
            LayoutS1BInspectorSections();
            return;
        }

        const auto* name =
            session_->Scenes().GetScene().names.GetComponent(entity);
        if (hasPlayerStart)
        {
            SetInspectorHeading("PLAYER START // SPAWN + CONTROLLER");
        }
        else if (!hasLight)
        {
            SetInspectorHeading(
                std::string(multiple ? "SELECTION PIVOT // " : hasSelectedRiver ? "RIVER // " : "TRANSFORM // ") +
                (multiple ? std::to_string(session_->Selection().Entities().size())+" OBJECTS" :
                    name != nullptr && !name->name.empty()
                    ? name->name
                    : "ENTITY " + std::to_string(entity)));
        }
        translationX_.SetValue(transform->translation_local.x);
        translationY_.SetValue(transform->translation_local.y);
        translationZ_.SetValue(transform->translation_local.z);
        const auto rotation =
            wi::math::QuaternionToRollPitchYaw(transform->rotation_local);
        rotationX_.SetValue(rotation.x / XM_PI * 180.0f);
        rotationY_.SetValue(rotation.y / XM_PI * 180.0f);
        rotationZ_.SetValue(rotation.z / XM_PI * 180.0f);
        scaleX_.SetValue(transform->scale_local.x);
        scaleY_.SetValue(transform->scale_local.y);
        scaleZ_.SetValue(transform->scale_local.z);
        LayoutS1BInspectorSections();
        SyncGizmoSelection();
    }

    void StudioRenderPath::HandleEditorShortcuts()
    {
        if (projectHubVisible_ ||
            flyCameraActive_ ||
            GetGUI().IsTyping() ||
            pendingAction_ != EditorAction::None ||
            gizmoDragActive_ ||
            weatherSliderActive_ ||
            precipitationSliderActive_ ||
            sunSliderActive_ ||
            oceanSliderActive_ ||
            lightSliderActive_ ||
            materialSliderActive_ ||
            lightPlacementActive_ || particlePlacementActive_ ||
            terrainSliderActive_ ||
            terrainTextureScaleActive_ ||
            terrainStrokeActive_)
        {
            return;
        }

        const auto key = [](const char value)
        {
            return static_cast<wi::input::BUTTON>(value);
        };
        const bool control =
            wi::input::Down(wi::input::KEYBOARD_BUTTON_LCONTROL) ||
            wi::input::Down(wi::input::KEYBOARD_BUTTON_RCONTROL);
        const bool shift =
            wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
            wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT);

        if(control && wi::input::Press(key('G'))) {
            pendingAction_=shift?EditorAction::UnpackGroup:EditorAction::GroupSelection;
        }
        else if(wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE) && editingAssembly_!=wi::ecs::INVALID_ENTITY) {
            pendingAction_=EditorAction::FinishGroupEdit;
        }
        else if (control && wi::input::Press(key('Z')))
        {
            RequestDiagnosticAction(EditorAction::Undo);
        }
        else if (control && wi::input::Press(key('Y')))
        {
            RequestDiagnosticAction(EditorAction::Redo);
        }
        else if (control && wi::input::Press(key('D')))
        {
            RequestDiagnosticAction(EditorAction::DuplicateSelection);
        }
        else if (control && wi::input::Press(key('S')))
        {
            pendingAction_ = shift
                ? EditorAction::SaveSceneAs
                : EditorAction::SaveScene;
        }
        else if (wi::input::Press(wi::input::KEYBOARD_BUTTON_DELETE))
        {
            RequestDiagnosticAction(EditorAction::DeleteSelection);
        }
        else if (wi::input::Press(key('F')))
        {
            RequestDiagnosticAction(EditorAction::FocusSelection);
        }
        else if (wi::input::Press(key('W')))
        {
            RequestDiagnosticAction(EditorAction::TranslateTool);
        }
        else if (wi::input::Press(key('E')))
        {
            RequestDiagnosticAction(EditorAction::RotateTool);
        }
        else if (wi::input::Press(key('R')))
        {
            RequestDiagnosticAction(EditorAction::ScaleTool);
        }
        else if (wi::input::Press(key('G')))
        {
            RequestDiagnosticAction(EditorAction::ToggleGrid);
        }
    }

    bool StudioRenderPath::IsSelectedEntityValid() const
    {
        return session_ != nullptr &&
            session_->Selection().HasSelection() &&
            session_->Scenes().ContainsEntity(
                session_->Selection().SelectedEntity());
    }

    void StudioRenderPath::ProcessPendingAction()
    {
        TraceDiagnosticAction(pendingAction_, session_ ? "handler_entered" : "blocked.scene_unavailable");
        if (session_ == nullptr)
        {
            pendingAction_ = EditorAction::None;
            return;
        }

        const EditorAction action = pendingAction_;
        pendingAction_ = EditorAction::None;
        // Save an authored weather target, never an accidental in-between
        // transient preview. Saving during a blend finalises it as ONE
        // Undoable command first; Undo, Reopen and navigation cancel instead.
        if (weatherTransition_.IsActive())
        {
            if (action == EditorAction::SaveScene ||
                action == EditorAction::SaveSceneAs)
            {
                TickWeatherPresetTransition(weatherTransition_.Duration());
            }
            else if (action == EditorAction::Undo ||
                     action == EditorAction::Redo ||
                     action == EditorAction::OpenScene ||
                     action == EditorAction::ReopenScene ||
                     action == EditorAction::ProjectHub)
            {
                CancelWeatherPresetTransition();
            }
        }
        if ((lightPlacementActive_||particlePlacementActive_) && action != EditorAction::CreateLight)
        {
            CancelLightPlacement();
        }
        switch (action)
        {
        case EditorAction::Undo:
        case EditorAction::Redo:
        {
            // A terrain undo can replace the same GPU buffers as a live stroke.
            // Run history mutations before scene preparation, never after it.
            const auto revision = session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, action, revision](std::uint64_t)
            {
                if (session_ == nullptr || revision != session_->Scenes().Revision() ||
                    testLevelRuntime_.IsActive()) return;
                StopSunPreview(true);
                ClearSelectionOutline();
                const bool changed = action == EditorAction::Undo
                    ? session_->Commands().Undo()
                    : session_->Commands().Redo();
                if (changed)
                {
                    session_->Selection().Prune(session_->Scenes().GetScene());
                    SyncGizmoSelection();
                    RefreshHierarchy();
                    RefreshInspector();
                    RefreshStatus();
                }
                else
                {
                    SyncSelectionOutline();
                }
            });
            break;
        }
        case EditorAction::GroupSelection:
        case EditorAction::EditGroupPieces:
        case EditorAction::FinishGroupEdit:
        case EditorAction::SaveGroupPrefab:
        case EditorAction::UnpackGroup:
            RunAssemblyAction(action);
            break;
        case EditorAction::FocusSelection:
            FocusSelection();
            break;
        case EditorAction::DuplicateSelection:
            DuplicateSelection();
            break;
        case EditorAction::DeleteSelection:
            DeleteSelection();
            break;
        case EditorAction::CreateLight:
            CreateLight(pendingLightType_);
            break;
        case EditorAction::CreatePlayerStart:
            CreatePlayerStartFromView();
            break;
        case EditorAction::CreateCamera:
            CreateCameraFromView();
            break;
        case EditorAction::CreateDecal:
            CreateDecalFromView();
            break;
        case EditorAction::CreateEnvironmentProbe:
        {
            // Scene::Update has already prepared aabb_probes for this frame.
            // Appending a component here leaves RefreshEnvProbes indexing past
            // that array. Author before the next Scene::Update instead.
            const auto revision = session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, revision](std::uint64_t)
            {
                if (session_ == nullptr || revision != session_->Scenes().Revision() ||
                    testLevelRuntime_.IsActive() || sceneOpenInProgress_) return;
                CreateEnvironmentProbeFromView();
            });
            break;
        }
        case EditorAction::OpenScene:
            OpenScene();
            break;
        case EditorAction::SaveScene:
            SaveScene();
            break;
        case EditorAction::SaveSceneAs:
            SaveSceneAs();
            break;
        case EditorAction::ReopenScene:
            ReopenScene();
            break;
        case EditorAction::ProjectHub:
            ReturnToProjectHub();
            break;
        case EditorAction::SelectTool:
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            SetTransformTool(TransformTool::Select);
            break;
        case EditorAction::TranslateTool:
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            SetTransformTool(TransformTool::Translate);
            break;
        case EditorAction::RotateTool:
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            SetTransformTool(TransformTool::Rotate);
            break;
        case EditorAction::ScaleTool:
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            SetTransformTool(TransformTool::Scale);
            break;
        case EditorAction::ToggleGrid:
            SetGridVisible(!gridVisible_);
            break;
        case EditorAction::OpenEnvironmentWorkspace:
            SetEnvironmentWorkspaceActive(true);
            break;
        case EditorAction::OpenVegetationWorkspace:
            SetTerrainWorkspaceActive(true, true);
            break;
        case EditorAction::OpenTerrainWorkspace:
            SetTerrainWorkspaceActive(true);
            break;
        case EditorAction::OpenRenderWorkspace:
            SetRenderWorkspaceActive(true);
            break;
        case EditorAction::OpenSceneWorkspace:
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            break;
        case EditorAction::StartTestLevel:
            StartTestLevel();
            break;
        case EditorAction::StartProjectPlay:
            StartProjectPlay();
            break;
        case EditorAction::StopTestLevel:
            StopTestLevel();
            break;
        case EditorAction::BuildWindowsGame:
            RequestWindowsGameBuild();
            break;
        case EditorAction::StartSunPreview:
            StartSunPreview();
            break;
        case EditorAction::PauseSunPreview:
            StopSunPreview(true);
            break;
        case EditorAction::SetOceanEnabled:
            ApplyOceanEnabled(pendingOceanEnabled_);
            break;
        case EditorAction::SetOceanResolution:
            ApplyOceanResolution(pendingOceanResolution_);
            break;
        case EditorAction::ApplyOceanPreset:
            ApplyOceanPreset(pendingOceanPreset_);
            break;
        case EditorAction::CreateTerrain:
            CreateTerrain();
            break;
        case EditorAction::ExpandTerrain:
            ExpandTerrain();
            break;
        case EditorAction::ApplyTerrainMaterialPreset:
            ApplyTerrainMaterialPreset(pendingTerrainMaterialPreset_);
            break;
        case EditorAction::ApplyDefaultGrass:
            ApplyDefaultGrass();
            break;
        case EditorAction::ReloadTerrainMaterial:
            ReloadTerrainMaterial();
            break;
        case EditorAction::None:
        default:
            break;
        }
        TraceDiagnosticAction(action, "handler_returned");
    }

    void StudioRenderPath::SetTransformTool(const TransformTool tool)
    {
        gizmo_.isTranslator = tool == TransformTool::Translate;
        gizmo_.isRotator = tool == TransformTool::Rotate;
        gizmo_.isScalator = tool == TransformTool::Scale;

        translateToolButton_.SetColor(
            gizmo_.isTranslator ? HologramSelected : HologramIdle,
            wi::gui::IDLE);
        rotateToolButton_.SetColor(
            gizmo_.isRotator ? HologramSelected : HologramIdle,
            wi::gui::IDLE);
        scaleToolButton_.SetColor(
            gizmo_.isScalator ? HologramSelected : HologramIdle,
            wi::gui::IDLE);
        studioChrome_.SetActiveTool(
            tool == TransformTool::Select
                ? 0
                : tool == TransformTool::Translate
                ? 1
                : tool == TransformTool::Rotate
                    ? 2
                    : 3);
        SyncGizmoSelection();
        RefreshStatus();
    }

    wi::ecs::Entity StudioRenderPath::EditableWeatherEntity() const noexcept
    {
        if (session_ == nullptr)
        {
            return wi::ecs::INVALID_ENTITY;
        }
        if (environmentWorkspaceActive_)
        {
            return session_->Scenes().WeatherEntity();
        }
        const auto selected = session_->Selection().SelectedEntity();
        return session_->Scenes().GetScene().weathers.Contains(selected)
            ? selected
            : wi::ecs::INVALID_ENTITY;
    }

    void StudioRenderPath::SetEnvironmentWorkspaceActive(const bool active)
    {
        if (active && renderWorkspaceActive_)
            SetRenderWorkspaceActive(false);
        if (!active && sunPreviewPlaying_)
        {
            StopSunPreview(true);
        }
        if (active && session_ != nullptr &&
            session_->Scenes().WeatherEntity() == wi::ecs::INVALID_ENTITY)
        {
            const auto environmentState = bridge::CaptureWeather(
                session_->Scenes().GetScene().weather);
            session_->Commands().Execute(
                std::make_unique<bridge::CreateEnvironmentCommand>(
                    session_->Scenes().GetScene(),
                    environmentState,
                    "Environment"));
        }
        if (active && session_ != nullptr)
        {
            auto& scene = session_->Scenes().GetScene();
            const auto weatherEntity = session_->Scenes().WeatherEntity();
            if (weatherEntity != wi::ecs::INVALID_ENTITY &&
                bridge::FindPrimarySunLight(scene) ==
                    wi::ecs::INVALID_ENTITY)
            {
                session_->Commands().Execute(
                    std::make_unique<bridge::CreateSunCommand>(
                        scene,
                        weatherEntity));
            }
        }
        environmentWorkspaceActive_ = active && session_ != nullptr &&
            session_->Scenes().WeatherEntity() != wi::ecs::INVALID_ENTITY;
        if (environmentWorkspaceActive_)
        {
            terrainWorkspaceActive_ = false;
        }
        studioChrome_.SetEnvironmentWorkspaceActive(
            environmentWorkspaceActive_);
        studioChrome_.SetTerrainWorkspaceActive(terrainWorkspaceActive_, vegetationWorkspace_);
        ClearSelectionOutline();
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::SetTerrainWorkspaceActive(const bool active, const bool vegetation)
    {
        if (terrainWorkspaceActive_ && vegetationWorkspace_ != vegetation)
        {
            DisableWd01VegetationBrush();
            DisableTerrainPropBrush();
            terrainRiverBrushActive_ = false;
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverBrushButton_.SetText("DRAW RIVER");
        }
        vegetationWorkspace_ = active && vegetation;
        if (active && renderWorkspaceActive_)
            SetRenderWorkspaceActive(false);
        if (sunPreviewPlaying_)
        {
            StopSunPreview(true);
        }
        terrainWorkspaceActive_ = active && session_ != nullptr;
        if (terrainWorkspaceActive_)
        {
            environmentWorkspaceActive_ = false;
        }
        else
        {
            DisableWd01VegetationBrush();
            terrainRiverBrushActive_ = false;
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverBrushButton_.SetText("DRAW RIVER");
        }
        studioChrome_.SetEnvironmentWorkspaceActive(environmentWorkspaceActive_);
        studioChrome_.SetTerrainWorkspaceActive(terrainWorkspaceActive_, vegetationWorkspace_);
        // Preserve a selected river (or one of its spline control points).
        // The Terrain workspace already edits its own terrain carrier; forcing
        // selection to that carrier made every river material control inert.
        if (terrainWorkspaceActive_ &&
            session_->Scenes().GetScene().terrains.GetCount() > 0)
        {
            const auto& scene = session_->Scenes().GetScene();
            const auto selected = session_->Selection().SelectedEntity();
            bool riverSelected = false;
            for (std::size_t i = 0; i < scene.splines.GetCount(); ++i)
            {
                const auto root = scene.splines.GetEntity(i);
                const auto* material = scene.materials.GetComponent(root);
                if (material && material->shaderType ==
                        wi::scene::MaterialComponent::SHADERTYPE_WATER &&
                    (selected == root || scene.Entity_IsDescendant(selected, root)))
                {
                    riverSelected = true;
                    break;
                }
            }
            if (vegetationWorkspace_ || !riverSelected)
                session_->Selection().Select(scene.terrains.GetEntity(0));
        }
        SyncGizmoSelection();
        ClearSelectionOutline();
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::FocusSelection()
    {
        if (!IsSelectedEntityValid())
        {
            return;
        }

        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        // Focus is a camera operation. Native Scene::Update already ran for
        // this frame; a second late update can invalidate terrain/renderer
        // preparation and must not be used to refresh selection bounds.
        const auto* transform = scene.transforms.GetComponent(entity);
        if (transform == nullptr)
        {
            return;
        }

        XMVECTOR center = transform->GetPositionV();
        float distance = 5.0f;
        wi::primitive::AABB aggregateBounds;
        bool hasBounds = false;
        // The selected logical Character/asset root is usually a transform
        // wrapper, not a mesh. Frame its complete rendered hierarchy rather
        // than just the wrapper's origin or an arbitrary single child mesh.
        for (std::size_t index = 0;
             index < scene.objects.GetCount() && index < scene.aabb_objects.size();
             ++index)
        {
            const auto candidate = scene.objects.GetEntity(index);
            bool selected=session_->Selection().Contains(candidate);
            for(auto selectedRoot:session_->Selection().Entities())
                selected=selected || scene.Entity_IsDescendant(candidate,selectedRoot);
            if(!selected)continue;
            const auto& objectBounds = scene.aabb_objects[index];
            const XMFLOAT3 minimum = objectBounds.getMin();
            const XMFLOAT3 maximum = objectBounds.getMax();
            if (!std::isfinite(minimum.x) || !std::isfinite(minimum.y) ||
                !std::isfinite(minimum.z) || !std::isfinite(maximum.x) ||
                !std::isfinite(maximum.y) || !std::isfinite(maximum.z) ||
                minimum.x > maximum.x || minimum.y > maximum.y ||
                minimum.z > maximum.z)
            {
                continue;
            }
            aggregateBounds = hasBounds
                ? wi::primitive::AABB::Merge(aggregateBounds, objectBounds)
                : objectBounds;
            hasBounds = true;
        }
        if (hasBounds)
        {
            const XMFLOAT3 boundsCenter = aggregateBounds.getCenter();
            center = XMLoadFloat3(&boundsCenter);
            distance = std::max(2.5f, aggregateBounds.getRadius() * 2.5f);
        }

        const XMVECTOR forward = XMVector3Normalize(camera->GetAt());
        const XMVECTOR eye = center - forward * distance;
        const XMMATRIX view = XMMatrixLookAtLH(
            eye,
            center,
            camera->GetUp());
        editorCameraTransform_.ClearTransform();
        editorCameraTransform_.MatrixTransform(
            XMMatrixInverse(nullptr, view));
        editorCameraTransform_.UpdateTransform();
        camera->TransformCamera(editorCameraTransform_);
        camera->UpdateCamera();
    }

    void StudioRenderPath::DuplicateSelection()
    {
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,"studio.selection","duplicate.begin",
            "valid="+std::to_string(IsSelectedEntityValid())+" selected="+
            std::to_string(session_?session_->Selection().Entities().size():0)+" roots="+
            std::to_string(session_?bridge::SelectionRoots(session_->Scenes().GetScene(),session_->Selection().Entities()).size():0));
        if (!IsSelectedEntityValid())
        {
            return;
        }

        if(session_->Selection().Entities().size()>1) {
            auto batch=std::make_unique<bridge::SelectionBatchCommand>();
            std::vector<bridge::DuplicateEntityCommand*> results;
            for(auto e:bridge::SelectionRoots(session_->Scenes().GetScene(),session_->Selection().Entities())) {
                auto c=std::make_unique<bridge::DuplicateEntityCommand>(session_->Scenes().GetScene(),e);
                results.push_back(c.get());batch->Add(std::move(c));
            }
            ClearSelectionOutline();
            const bool duplicated=session_->Commands().Execute(std::make_unique<bridge::SelectionHistoryCommand>(
                session_->Selection(),std::move(batch),[results] {
                    std::vector<wi::ecs::Entity> selected;for(auto* c:results)selected.push_back(c->DuplicatedEntity());
                    return selected;
                }));
            diagnosticService_.Record(duplicated?bridge::DiagnosticSeverity::Info:bridge::DiagnosticSeverity::Error,
                "studio.selection","duplicate.result",duplicated?"Selection duplicated":"Duplicate command refused the selection");
            if(duplicated) {
                std::vector<wi::ecs::Entity> values;
                for(auto* c:results)values.push_back(c->DuplicatedEntity());
                session_->Selection().Set(std::move(values));
            }
            SyncGizmoSelection();RefreshHierarchy();RefreshInspector();RefreshStatus();return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        ClearSelectionOutline();
        auto command = std::make_unique<bridge::DuplicateEntityCommand>(
            session_->Scenes().GetScene(),
            entity);
        auto* duplicateCommand = command.get();
        if (!session_->Commands().Execute(std::make_unique<bridge::SelectionHistoryCommand>(
                session_->Selection(),std::move(command),[duplicateCommand] {
                    return std::vector<wi::ecs::Entity>{duplicateCommand->DuplicatedEntity()};
                })))
        {
            SyncSelectionOutline();
            return;
        }

        session_->Selection().Select(
            duplicateCommand->DuplicatedEntity());
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::DeleteSelection()
    {
        if (!IsSelectedEntityValid())
        {
            return;
        }

        bridge::ScriptDocument* scripts=nullptr;
        if(!session_->Scenes().CurrentPath().empty()) {
            std::string error;
            if(!session_->Scripts().EnsureCurrent(error)) {
                studioChrome_.SetStatusText("DELETE NOT APPLIED // "+error);return;
            }
            scripts=session_->Scripts().Document();
        }
        if(session_->Selection().Entities().size()>1) {
            auto& scene=session_->Scenes().GetScene();
            const auto roots=bridge::SelectionRoots(scene,session_->Selection().Entities());
            auto batch=std::make_unique<bridge::SelectionBatchCommand>();
            for(auto e:roots) {
                if(bridge::RiverTransformNeedsTerrainTransaction(scene,e) ||
                    bridge::placeable_waterfall::WaterfallOwner(scene,e)!=wi::ecs::INVALID_ENTITY) {
                    studioChrome_.SetStatusText("Select linked terrain or water tools individually for deletion");return;
                }
                batch->Add(bridge::MakeDeleteSceneHierarchyCommand(scene,scripts,e));
            }
            ClearSelectionOutline();
            if(session_->Commands().Execute(std::make_unique<bridge::SelectionHistoryCommand>(
                session_->Selection(),std::move(batch),[]{return std::vector<wi::ecs::Entity>{};})))session_->Selection().Clear();
            SyncGizmoSelection();RefreshHierarchy();RefreshInspector();RefreshStatus();return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        const auto waterfallRoot=bridge::placeable_waterfall::WaterfallOwner(session_->Scenes().GetScene(),entity);
        if(waterfallRoot!=wi::ecs::INVALID_ENTITY){bridge::placeable_waterfall::AuthoredWaterfall record;std::string error;if(bridge::placeable_waterfall::ReadWaterfall(session_->Scenes().GetScene(),waterfallRoot,record,error)){session_->Commands().Execute(bridge::placeable_waterfall::MakeRemoveWaterfallCommand(session_->Scenes().GetScene(),record.id));session_->Selection().Clear();RefreshHierarchy();RefreshInspector();RefreshStatus();}return;}
        if (bridge::RiverTransformNeedsTerrainTransaction(session_->Scenes().GetScene(),entity))
        {
            const auto revision=session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this,entity,revision](std::uint64_t)
            {
                if (!session_ || testLevelRuntime_.IsActive() || revision!=session_->Scenes().Revision()) return;
                auto& scene=session_->Scenes().GetScene();
                ClearSelectionOutline();
                if (session_->Commands().Execute(std::make_unique<bridge::WatercourseSceneCommand>(
                    scene,std::make_unique<bridge::DeleteEntityCommand>(scene,entity))))
                    session_->Selection().Clear();
                else studioChrome_.SetStatusText("DELETE NOT APPLIED // Remove linked beds before deleting terrain or required spline points");
                SyncSelectionOutline();RefreshHierarchy();RefreshInspector();RefreshStatus();
            });
            return;
        }
        ClearSelectionOutline();
        auto deleteCommand=bridge::MakeDeleteSceneHierarchyCommand(session_->Scenes().GetScene(),scripts,entity);
        if (!session_->Commands().Execute(std::move(deleteCommand)))
        {
            SyncSelectionOutline();
            return;
        }

        session_->Selection().Clear();
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CreateDecalFromView()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        auto transform = CaptureEditorCameraTransform();
        const XMVECTOR forward = XMVector3Rotate(
            XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
            XMLoadFloat4(&transform.rotation));
        XMFLOAT3 direction = {};
        XMStoreFloat3(&direction, XMVector3Normalize(forward));
        transform.translation.x += direction.x * 4.0f;
        transform.translation.y += direction.y * 4.0f;
        transform.translation.z += direction.z * 4.0f;
        transform.scale = XMFLOAT3(1.5f, 1.5f, 0.5f);

        auto command = std::make_unique<bridge::CreateDecalCommand>(
            session_->Scenes().GetScene(), bridge::DecalState{}, transform);
        auto* created = command.get();
        if (session_->Commands().Execute(std::move(command)))
        {
            session_->Selection().Select(created->CreatedEntity());
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
        }
    }

    #include "ImportRigOverlay.inc"
    #include "ImportRigWorkspace.inc"
    static XMMATRIX ImportRigToObject(const wi::scene::Scene&);
#include "RetargetWorkspace.inc"
#include "RetargetTable.inc"
    #include "RetargetRigOverlay.inc"
    #include "UnifiedImportWorkspace.inc"

    void StudioRenderPath::OpenStaticModelImporter(bool fromProjectile, bool fromVehicle)
    {
        ++modelImportGeneration_;
        modelImportAddAnimation_.SetEnabled(true);
        mappedTakes_.clear();mapHistory_.clear();mapCursor_=0;mapEditingClip_=mapDirty_=false;mapKept_.clear();sourceScreenPoints_.clear();rtScene_ = {}; rtFile_.clear(); rtPairs_.clear(); rtSourcePose_.clear();
        rtSourceNames_.clear(); rtTargetNames_.clear();
        rtSource_.ClearItems(); rtTarget_.ClearItems(); rtClip_.ClearItems();
        importCameraDrag_ = ImportCameraDrag::None;
        rigDrag_ = RigHandle::None;
        importPoseRotations_.clear();
        importBones_.clear();
        if (session_ == nullptr || !session_->Projects().HasProject())
            return;
        assemblyPanel_.SetVisible(false); assemblyImage_.SetImage({}); assemblyPreview_.reset();
        modelImportPanel_.SetVisible(false);
        modelImportCandidate_.reset();
        modelImportPreviewImage_.SetImage({});
        modelImportPreview_.reset();
        const bridge::StableId projectId =
            session_->Projects().CurrentProject().projectId;
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Select GLB, FBX or OBJ model (FBX/GLB for rigged characters)";
        params.extensions = {"glb", "fbx", "obj"};
        wi::helper::FileDialog(params,
            [this, projectId, fromProjectile, fromVehicle](const std::string& path)
            {
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, projectId, path, fromProjectile, fromVehicle](std::uint64_t)
                    {
                        if (path.empty() || session_ == nullptr ||
                            !session_->Projects().HasProject() ||
                            session_->Projects().CurrentProject().projectId != projectId)
                            return;
                        studioChrome_.SetStatusText("MODEL IMPORT // CONVERTING MODEL");
                        auto candidate = std::make_unique<bridge::ModelImportCandidate>(
                            bridge::ModelImportCandidateService().PrepareModel(path));
                        if (!candidate->IsReady())
                        {
                            studioChrome_.SetStatusText(
                                "MODEL IMPORT // " + candidate->Error());
                            ShowStudioMessageBox(candidate->Error(), "Import Model");
                            return;
                        }
                        const bool character = candidate->Evidence().skinnedMeshes != 0 &&
                            candidate->Evidence().armatureBones != 0;
                        auto preview = std::make_unique<ModelImportPreview>();
                        std::string previewError;
                        if (!preview->Prepare(*candidate->PeekMutableScene(), previewError))
                        {
                            ShowStudioMessageBox(previewError, "Model Preview");
                            return;
                        }
                        preview->AddImportFloor();
                        modelImportPreview_ = std::move(preview);
                        modelImportFolderChoices_.ClearItems();
                        std::vector<std::string> folders={"Content","Content/Models","Content/Characters","Content/Player/Arms","Content/Player/Weapons"};
                        std::error_code folderError;
                        const auto content=fs::u8path(session_->Projects().CurrentProject().rootPath)/"Content";
                        for(fs::recursive_directory_iterator it(content,fs::directory_options::skip_permission_denied,folderError),end;
                            it!=end && !folderError;it.increment(folderError)) {
                            if(it->is_symlink()){it.disable_recursion_pending();continue;}
                            if(it->is_directory())folders.push_back(it->path().lexically_relative(content.parent_path()).generic_u8string());
                        }
                        std::sort(folders.begin(),folders.end());folders.erase(std::unique(folders.begin(),folders.end()),folders.end());
                        for(const auto& folder:folders)modelImportFolderChoices_.AddItem(folder);
                        std::filesystem::path resolvedFolder;std::string folderValidation;
                        modelImportFolder_.SetValue(bridge::ResolveCreatorContentFolder(session_->Projects().CurrentProject().rootPath,
                            assetBrowserCurrentFolder_,resolvedFolder,folderValidation)?assetBrowserCurrentFolder_:"Content/Models");
                        for(size_t i=0;i<modelImportFolderChoices_.GetItemCount();++i)
                            if(modelImportFolderChoices_.GetItemText(int(i))==modelImportFolder_.GetValue())modelImportFolderChoices_.SetSelected(int(i));
                        modelImportRole_.SetSelectedWithoutCallback(0);modelImportTags_.SetValue("");
                        modelImportActions_.clear();
                        for(const auto& clip:modelImportPreview_->Clips())modelImportActions_.push_back(SuggestImportedCharacterAction(clip.name));
                        for(auto& button : sourceClipButtons_) actionSources_.RemoveWidget(button.get());
                        sourceClipButtons_.clear(); actionEntries_={}; actionSourceCount_=0; for(auto& row:actionWidgets_) row->source.ClearItems(); entryUndoStack_.clear(); entryRedoStack_.clear();
                        modelImportAddAnimation_.SetVisible(character);
                        modelImportClip_.SetVisible(character);
                        modelImportPlay_.SetVisible(character);
                        modelImportRestart_.SetVisible(character);
                        modelImportTime_.SetVisible(character);
                        modelImportSpeed_.SetVisible(character);
                        modelImportClip_.ClearItems();
                        modelImportClip_.AddItem("REFERENCE POSE");
                        for (const auto& clip : modelImportPreview_->Clips())
                            modelImportClip_.AddItem(clip.name + " (" + std::to_string(clip.end - clip.start) + " s)");
                        modelImportClip_.SetSelected(0);
                        ResizeLayout();
                        modelImportCommit_.SetEnabled(false);
                        modelImportProjectId_ = projectId;
                        const std::string name = fs::u8path(path).stem().generic_u8string();
                        modelImportName_.SetValue(name);
                        const auto& summary = candidate->Summary();
                        modelImportSummary_.SetText(
                            "SOURCE // " + fs::u8path(path).filename().generic_u8string() +
                            "\n" + std::string(bridge::ImportService::ModelSourceFormatName(candidate->SourceFormat())) + " // " + std::to_string(summary.meshes) +
                            " meshes / " + std::to_string(summary.materials) +
                            " materials / " + std::to_string(summary.objects) + " objects" +
                            (character ? " / " + std::to_string(candidate->Evidence().armatureBones) + " bones / " +
                                std::to_string(summary.animations) + " clips" : "") +
                            "\nChoose a workflow above to configure this model.");
                        modelImportMaterial_.ClearItems();
                        for (size_t i = 0; i < candidate->PeekScene()->materials.GetCount(); ++i)
                        {
                            const auto entity = candidate->PeekScene()->materials.GetEntity(i);
                            const auto* materialName = candidate->PeekScene()->names.GetComponent(entity);
                            modelImportMaterial_.AddItem(std::to_string(i + 1) + " // " +
                                (materialName ? materialName->name : "Material"));
                        }
                        modelImportCandidate_ = std::move(candidate);
                        importMaterials_->reset();
                        // Selection callbacks read the active candidate: install it first
                        // so the initial review shows this source's maps and warnings.
                        modelImportMaterial_.SetSelected(0);
                        modelImportMapSlot_.SetSelected(0);
                        modelImportFromProjectile_ = fromProjectile;
                        modelImportFromVehicle_ = fromVehicle;
                        if (fromProjectile) {
                            modelImportFolder_.SetValue("Content/Projectiles/Models");
                            projectileCreatePanel_.SetVisible(false);
                        }
                        modelImportPanel_.SetVisible(true);
                        importTransform_ = {};
                        for (size_t i = 0; i < importTransformFields_.size(); ++i)
                            importTransformFields_[i].SetValue(i == 6 ? "1" : "0");
                        modelImportPanel_.SetText("Model Importer   /   " + fs::u8path(path).filename().generic_u8string());
                        SelectImportWorkflow(fromProjectile || fromVehicle ? ImportWorkflow::Static : ImportWorkflow::None);
                        ResizeLayout();
                        studioChrome_.SetStatusText("MODEL IMPORT // REVIEW AND IMPORT ASSET");
                    });
            });
    }

    void StudioRenderPath::RefreshModelImportTextureInfo()
    {
        if (!modelImportCandidate_ || !modelImportCandidate_->IsReady()) return;
        const auto* scene = modelImportCandidate_->PeekScene();
        const int material = modelImportMaterial_.GetSelected(), slot = modelImportMapSlot_.GetSelected();
        const bool valid = material >= 0 && size_t(material) < scene->materials.GetCount() &&
            slot >= 0 && slot < wi::scene::MaterialComponent::TEXTURESLOT_COUNT;
        modelImportAssignMap_.SetEnabled(valid);
        if (valid)
        {
            const auto& texture = scene->materials[material].textures[slot];
            const auto& mat = scene->materials[material];
            std::string shader = "Standard PBR";
            if (mat.customShaderID >= 0) shader = "Custom " + std::to_string(mat.customShaderID);
            else if (mat.shaderType != wi::scene::MaterialComponent::SHADERTYPE_PBR) {
                shader.clear();
                for (const auto& define : mat.shaderTypeDefines[mat.shaderType]) shader += define + " ";
            }
            modelImportMapInfo_.SetText("Shader: " + shader + "\n" + (texture.name.empty()
                ? "No map assigned. The model can still be imported.\nChoose a map to preview it on this material."
                : "Assigned: " + fs::u8path(texture.name).filename().generic_u8string() +
                    "\nChanges appear in the preview and are saved with the asset."));
        }
        std::string warnings = "Missing maps do not block model import.\nSelect a material and map above to assign replacements.";
        if (!modelImportCandidate_->Warnings().empty())
        {
            warnings = "SOURCE WARNINGS // " + std::to_string(modelImportCandidate_->Warnings().size()) +
                "\nGeometry loaded; unavailable maps use material defaults.\n";
            for (size_t i = 0; i < modelImportCandidate_->Warnings().size() && i < 5; ++i)
                warnings += "\n" + modelImportCandidate_->Warnings()[i];
            if (modelImportCandidate_->Warnings().size() > 5)
                warnings += "\nAdditional source maps are unavailable; inspect each material slot.";
        }
        modelImportWarnings_.SetText(warnings);
        if(importMaterials_) importMaterials_->refresh();
    }

    void StudioRenderPath::AssignModelImportTexture()
    {
        if (!modelImportCandidate_ || !modelImportPanel_.IsVisible()) return;
        const auto projectId = modelImportProjectId_;
        const auto generation = modelImportGeneration_;
        const auto source = modelImportCandidate_->SourcePath();
        const int material = modelImportMaterial_.GetSelected(), slot = modelImportMapSlot_.GetSelected();
        if (material < 0 || slot < 0) return;
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Select texture map";
        params.extensions = {"png", "jpg", "jpeg", "tga", "dds", "bmp", "webp"};
        wi::helper::FileDialog(params, [this, projectId, generation, source, material, slot](const std::string& path) {
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, projectId, generation, source, material, slot, path](std::uint64_t) {
                    if (path.empty() || !modelImportCandidate_ || !modelImportPanel_.IsVisible() ||
                        modelImportGeneration_ != generation || modelImportProjectId_ != projectId || modelImportCandidate_->SourcePath() != source ||
                        session_ == nullptr || !session_->Projects().HasProject() ||
                        session_->Projects().CurrentProject().projectId != projectId) return;
                    std::string error;
                    if (!bridge::ModelImportCandidateService().AssignTexture(*modelImportCandidate_,
                        {std::uint32_t(material), std::uint32_t(slot), path}, error))
                    { ShowStudioMessageBox(error, "Assign Texture Map"); return; }
                    modelImportPreview_->RefreshMaterials(*modelImportCandidate_->PeekScene());
                    modelImportCommit_.SetEnabled(false);
                    RefreshModelImportTextureInfo();
                    studioChrome_.SetStatusText("MODEL IMPORT // MAP ASSIGNED; REVIEW PREVIEW");
                });
        });
    }

static bool AppendCharacterAnimationFile(bridge::ModelImportCandidate& candidate,const std::string& path,std::string& error)
{
    bridge::ModelImportCandidateService importer;
    if(importer.AppendExternalAnimations(candidate,path,error))return true;
    ImportRetargetSource source;
    if(!PrepareImportRetargetSource(path,*candidate.PeekMutableScene(),source,error))return false;
    if(!source.bodyAligned || source.scene->animations.GetCount()!=1){
        error="Open this source in Retargeting to review its skeleton and clips.";return false;
    }
    for(size_t i=0;i<source.pairs.size();++i){
        if(source.pairs[i]!=-2)continue;
        const auto key=RetargetJointKey(source.sourceNames[i]);
        if(key.empty() || key.find("ponytail")!=std::string::npos || key.find("attachment")!=std::string::npos){
            source.pairs[i]=-1;continue;
        }
        error="Review unmatched joint "+source.sourceNames[i]+" in Retargeting.";return false;
    }
    return importer.AppendMappedClip(candidate,*source.scene,0,source.pairs,{},{},fs::u8path(path).stem().u8string(),error);
}

static void ChooseAnimationFiles(bool objectClip,std::function<void(std::vector<std::string>)> selected)
{
#ifdef _WIN32
    std::vector<wchar_t> names(65536);
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();
    dialog.lpstrTitle=L"Add animation clips (Ctrl or Shift to select multiple)";
    dialog.lpstrFilter=objectClip ? L"Object animation (*.fbx;*.glb)\0*.fbx;*.glb\0" : L"Animation FBX (*.fbx)\0*.fbx\0";
    dialog.lpstrFile=names.data();dialog.nMaxFile=DWORD(names.size());
    dialog.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&dialog)){
        if(CommDlgExtendedError())MessageBoxW(dialog.hwndOwner,L"The file picker could not read the selection. Try a smaller group.",L"Add animations",MB_OK);
        return;
    }
    fs::path first(names.data());
    const wchar_t* file=names.data()+wcslen(names.data())+1;
    std::vector<std::string> paths;
    if(!*file)paths.push_back(first.u8string());
    else while(*file){paths.push_back((first/file).u8string());file+=wcslen(file)+1;}
    selected(std::move(paths));
#else
    wi::helper::FileDialogParams params;
    params.type=wi::helper::FileDialogParams::OPEN;params.description="Add animation";params.extensions={"fbx"};if(objectClip)params.extensions.push_back("glb");
    wi::helper::FileDialog(params,[selected](const std::string& file){if(!file.empty())selected({file});});
#endif
}

    void StudioRenderPath::AppendModelImportAnimations()
    {
        if(!modelImportCandidate_ || !modelImportPanel_.IsVisible())return;
        const auto generation=modelImportGeneration_;
        ChooseAnimationFiles(importWorkflow_==ImportWorkflow::Animated,[this,generation](std::vector<std::string> files){
            if(files.empty())return;
            struct Batch {
                std::vector<std::string> files;
                size_t index=0, added=0;
                std::string failures;
            };
            auto batch=std::make_shared<Batch>();
            batch->files=std::move(files);
            auto advance=[this,generation,batch](auto self)->void {
                wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,[this,generation,batch,self](uint64_t){
                    if(generation!=modelImportGeneration_ || !modelImportCandidate_ || !modelImportPanel_.IsVisible() ||
                       !session_ || !session_->Projects().HasProject() || session_->Projects().CurrentProject().projectId!=modelImportProjectId_)return;
                    modelImportAddAnimation_.SetEnabled(false);
                    const auto& file=batch->files[batch->index++];
                    std::string error;
                    if(importWorkflow_==ImportWorkflow::Animated ? bridge::ModelImportCandidateService().AppendExternalAnimations(*modelImportCandidate_,file,error,true) : AppendCharacterAnimationFile(*modelImportCandidate_,file,error))++batch->added;
                    else batch->failures+=fs::u8path(file).filename().u8string()+" - "+error+"\n";
                    if(batch->index<batch->files.size()){
                        modelImportSummary_.SetText("Adding animations "+std::to_string(batch->index)+" / "+std::to_string(batch->files.size()));
                        self(self);return;
                    }
                    modelImportAddAnimation_.SetEnabled(true);
                    if(!batch->added){ShowStudioMessageBox(batch->failures,"Animations requiring review");return;}
                    auto preview = std::make_unique<ModelImportPreview>();
                    if (!preview->Prepare(*modelImportCandidate_->PeekMutableScene(), error, importTransform_, modelImportProjectId_)) {
                        modelImportCandidate_.reset();
                        modelImportPreview_.reset();
                        modelImportPreviewImage_.SetImage({});
                        modelImportPanel_.SetVisible(false);
                        ShowStudioMessageBox(error, "Animation Preview");
                        return;
                    }
                    preview->AddImportFloor();
                    modelImportPreview_ = std::move(preview);
                    modelImportPreviewImage_.SetImage({});
                    modelImportCommit_.SetEnabled(false);
                    const auto reviewedClips=modelImportPreview_->Clips();
                    while(modelImportActions_.size()<reviewedClips.size())modelImportActions_.push_back(SuggestImportedCharacterAction(reviewedClips[modelImportActions_.size()].name));
                    modelImportClip_.ClearItems();
                    modelImportClip_.AddItem("REFERENCE POSE");
                    for (const auto& clip : modelImportPreview_->Clips())
                        modelImportClip_.AddItem(clip.name + " (" + std::to_string(clip.end - clip.start) + " s)");
                    modelImportClip_.SetSelected(int(modelImportCandidate_->ExternalAnimations().back().firstAnimationIndex + 1));
                    modelImportSummary_.SetText(std::to_string(batch->added)+" animation file(s) added. "+(importWorkflow_==ImportWorkflow::Character ? CharacterIdleHint(modelImportActions_) : "Select a clip to preview it."));
                    studioChrome_.SetStatusText("MODEL IMPORT // ANIMATIONS ADDED");
                    if(!batch->failures.empty())ShowStudioMessageBox(batch->failures,"Remaining animations requiring review");
                });
            };
            advance(advance);
        });
    }

    void StudioRenderPath::CommitStaticModelImporter(){CommitStaticModelImporter(false);}

    void StudioRenderPath::CommitStaticModelImporter(bool openWeaponEditor)
    {
        if (!modelImportCandidate_ || session_ == nullptr ||
            !session_->Projects().HasProject() ||
            session_->Projects().CurrentProject().projectId != modelImportProjectId_)
            return;
        const std::string name = modelImportName_.GetValue();
        const std::string folder = modelImportFolder_.GetValue();
        const int role = importWorkflow_ == ImportWorkflow::Player ? modelImportRole_.GetSelected() : 0;
        if(importWorkflow_==ImportWorkflow::Player && role<=0)return;
        std::vector<std::string> tags;
        std::stringstream tagStream(modelImportTags_.GetValue());std::string tag;
        while(std::getline(tagStream,tag,','))if(!tag.empty())tags.push_back(tag);
        wi::eventhandler::Subscribe_Once(
            wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this, name, folder, role, tags, openWeaponEditor, projectId = modelImportProjectId_](std::uint64_t)
            {
                if (!modelImportCandidate_ || session_ == nullptr ||
                    !session_->Projects().HasProject() ||
                    session_->Projects().CurrentProject().projectId != projectId)
                    return;
                bridge::ModelImportCommitRequest request;
                request.projectRoot = session_->Projects().CurrentProject().rootPath;
                request.projectId = projectId;
                request.assetName = name;
                request.destinationFolder = folder;
                request.creatorTags = tags;
                request.playerRole = role == 1 ? "arms" : role >= 2 ? "weapon" : "";
                const bool saveClipEntries = importWorkflow_ == ImportWorkflow::Character || importWorkflow_ == ImportWorkflow::Animated;
                if (saveClipEntries) SyncActionSources();
                request.characterAsset = importWorkflow_ == ImportWorkflow::Character;
                std::string thumbnailError;
                if (!modelImportPreview_ ||
                    !modelImportPreview_->CapturePng(request.thumbnailPng, thumbnailError))
                {
                    ShowStudioMessageBox(thumbnailError, "Model Thumbnail");
                    return;
                }
                auto materialCandidate=modelImportCandidate_->CaptureBakeState();
                if(!importMaterials_->retain(materialCandidate,thumbnailError)){ShowStudioMessageBox(thumbnailError,"Save material");return;}
                if(request.characterAsset && !importMaterials_->held.save(materialCandidate,thumbnailError)){ShowStudioMessageBox(thumbnailError,"Held item");return;}
                const auto result = bridge::ModelImportCommitService().CommitModel(
                    request, materialCandidate, importTransform_, importWorkflow_ == ImportWorkflow::Animated || importWorkflow_ == ImportWorkflow::Player,
                    saveClipEntries ? &actionEntries_.rows : nullptr);
                if (!result.succeeded)
                {
                    studioChrome_.SetStatusText("MODEL IMPORT // " + result.error);
                    ShowStudioMessageBox(result.error, "Import Model");
                    if (result.committed)
                    {
                        modelImportPanel_.SetVisible(false);
                        modelImportCandidate_.reset();
                        modelImportPreviewImage_.SetImage({});
                        modelImportPreview_.reset();
                        RefreshAssetBrowser();
                    }
                    return;
                }
                modelImportPanel_.SetVisible(false);
                modelImportCandidate_.reset();
                modelImportPreviewImage_.SetImage({});
                modelImportPreview_.reset();
                RefreshAssetBrowser();
                if (modelImportFromProjectile_) {
                    modelImportFromProjectile_ = false;
                    if (projectileEditorProject_ == projectId) {
                        projectileDraftMesh_ = result.assetId;
                        RefreshProjectileMeshChoices();
                        projectileCreatePanel_.SetVisible(true);
                        projectileCreatePanel_.Activate();
                    }
                }
                studioChrome_.SetActiveBottomTab(0, true);
                bridge::AssetCatalogue catalogue;
                std::string revealError;
                if (!bridge::CreatorAssetWorkflowService().BuildCatalogueSnapshot(
                        request.projectRoot, projectId, catalogue, revealError) ||
                    !studioChrome_.RevealCreatorAsset(result.assetId,
                        result.assetProjectRelativePath, projectId,
                        std::move(catalogue), revealError))
                {
                    studioChrome_.SetStatusText(
                        "MODEL IMPORT // COMMITTED; REVEAL FAILED // " + revealError);
                    ShowStudioMessageBox(
                        "The model was committed, but its Asset Browser card "
                        "could not be revealed. Do not import it again.\n\n" +
                        revealError, "Import Model");
                    return;
                }
                studioChrome_.SetStatusText(
                    "MODEL IMPORT // ASSET REGISTERED // " +
                    result.assetProjectRelativePath);
                if (modelImportFromVehicle_ && !openWeaponEditor && !request.characterAsset && role == 0) {
                    modelImportFromVehicle_ = false;
                    BeginCreatorAssetPlacement(result.assetId, name);
                    guideAfterPlacement_ = true;
                    studioChrome_.SetStatusText("VEHICLE SETUP // CLICK A SURFACE TO PLACE THE MODEL");
                }
                if(openWeaponEditor)weapons::Choose(request.projectRoot,fs::u8path(request.projectRoot)/fs::u8path(result.assetProjectRelativePath),role==1,role==3);
            });
    }

    void StudioRenderPath::ChooseSelectedDecalTexture()
    {
        if (session_ == nullptr || !session_->Projects().HasProject() ||
            wi::jobsystem::IsBusy(decalTextureImportWorkload_))
        {
            return;
        }

        const wi::ecs::Entity decalEntity =
            session_->Selection().SelectedEntity();
        if (!session_->Scenes().GetScene().decals.Contains(decalEntity))
            return;

        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Projected decal base-colour / alpha texture";
        params.extensions = {
            "png", "tga", "dds", "jpg", "jpeg", "bmp", "hdr"};
        wi::helper::FileDialog(
            params,
            [this, decalEntity](const std::string& sourcePath)
            {
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, decalEntity, sourcePath](std::uint64_t)
                    {
                        if (sourcePath.empty() || session_ == nullptr ||
                            !session_->Projects().HasProject() ||
                            wi::jobsystem::IsBusy(decalTextureImportWorkload_))
                        {
                            return;
                        }

                        auto& scene = session_->Scenes().GetScene();
                        if (!scene.decals.Contains(decalEntity))
                        {
                            studioChrome_.SetStatusText(
                                "DECAL TEXTURE // TARGET NO LONGER EXISTS");
                            return;
                        }

                        const bridge::ResourceSourceFormat format =
                            bridge::DetectResourceSourceFormat(sourcePath);
                        if (format == bridge::ResourceSourceFormat::Unknown ||
                            bridge::ClassifyResourceSourceFormat(format) !=
                                bridge::ResourceClass::Texture)
                        {
                            studioChrome_.SetStatusText(
                                "DECAL TEXTURE // UNSUPPORTED IMAGE FORMAT");
                            ShowStudioMessageBox(
                                "Choose a supported image texture (PNG, TGA, DDS, JPG/JPEG, BMP or HDR).",
                                "Select Decal Texture");
                            return;
                        }

                        struct DecalTextureImportState
                        {
                            std::string projectRoot;
                            bridge::StableId projectId;
                            wi::ecs::Entity decalEntity = wi::ecs::INVALID_ENTITY;
                            std::string sourcePath;
                            bridge::CreatorTextureImportResult imported;
                        };

                        auto state = std::make_shared<DecalTextureImportState>();
                        const auto& project =
                            session_->Projects().CurrentProject();
                        state->projectRoot = project.rootPath;
                        state->projectId = project.projectId;
                        state->decalEntity = decalEntity;
                        state->sourcePath = sourcePath;
                        studioChrome_.SetStatusText(
                            "DECAL TEXTURE // IMPORTING + REGISTERING // " +
                            fs::u8path(sourcePath).filename().generic_u8string());

                        wi::jobsystem::Execute(
                            decalTextureImportWorkload_,
                            [this, state](wi::jobsystem::JobArgs)
                            {
                                bridge::CreatorTextureWorkflowService workflow;
                                state->imported = workflow.ImportTexture(
                                    state->projectRoot,
                                    state->projectId,
                                    state->sourcePath);

                                wi::eventhandler::Subscribe_Once(
                                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                                    [this, state](std::uint64_t)
                                    {
                                        if (!state->imported.succeeded)
                                        {
                                            const std::string prefix =
                                                state->imported.committed
                                                    ? "DECAL TEXTURE // IMPORT COMMITTED // VERIFY FAILED // "
                                                    : "DECAL TEXTURE // IMPORT FAILED // ";
                                            studioChrome_.SetStatusText(
                                                prefix + state->imported.error);
                                            ShowStudioMessageBox(
                                                "Could not prepare the selected decal texture.\n\nReason: " +
                                                    state->imported.error,
                                                "Select Decal Texture");
                                            return;
                                        }

                                        if (session_ == nullptr ||
                                            !session_->Projects().HasProject() ||
                                            session_->Projects().CurrentProject().projectId !=
                                                state->projectId)
                                        {
                                            return;
                                        }

                                        auto& currentScene =
                                            session_->Scenes().GetScene();
                                        if (!currentScene.decals.Contains(
                                                state->decalEntity))
                                        {
                                            studioChrome_.SetStatusText(
                                                "DECAL TEXTURE // IMPORTED // TARGET NO LONGER EXISTS");
                                            RefreshAssetBrowser();
                                            return;
                                        }

                                        const wi::ecs::Entity materialEntity =
                                            bridge::ResolveEditableMaterialEntity(
                                                currentScene,
                                                state->decalEntity);
                                        if (materialEntity ==
                                            wi::ecs::INVALID_ENTITY)
                                        {
                                            studioChrome_.SetStatusText(
                                                "DECAL TEXTURE // IMPORTED // DECAL MATERIAL MISSING");
                                            RefreshAssetBrowser();
                                            return;
                                        }

                                        bridge::PreparedMaterialTextureAsset prepared;
                                        std::string error;
                                        if (!bridge::PrepareMaterialTextureAsset(
                                                state->projectRoot,
                                                state->projectId,
                                                state->imported.assetId,
                                                prepared,
                                                error))
                                        {
                                            studioChrome_.SetStatusText(
                                                "DECAL TEXTURE // IMPORTED // PREPARE FAILED // " +
                                                error);
                                            RefreshAssetBrowser();
                                            return;
                                        }

                                        auto command = std::make_unique<
                                            bridge::SetMaterialBaseColorTextureAssetCommand>(
                                                currentScene,
                                                materialEntity,
                                                std::move(prepared));
                                        if (!session_->Commands().Execute(
                                                std::move(command)))
                                        {
                                            studioChrome_.SetStatusText(
                                                "DECAL TEXTURE // IMPORTED // ASSIGN FAILED");
                                            RefreshAssetBrowser();
                                            return;
                                        }

                                        studioChrome_.SetSceneDirty(
                                            session_->Commands().IsDirty());
                                        RefreshAssetBrowser();
                                        RefreshInspector();
                                        RefreshStatus();
                                        studioChrome_.SetStatusText(
                                            "DECAL TEXTURE // GOVERNED + ASSIGNED // " +
                                            fs::u8path(state->sourcePath)
                                                .filename().generic_u8string());
                                    });
                            });
                    });
            });
    }

    void StudioRenderPath::CreateEnvironmentProbeFromView()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        auto transform = CaptureEditorCameraTransform();
        const XMVECTOR forward = XMVector3Rotate(
            XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
            XMLoadFloat4(&transform.rotation));
        XMFLOAT3 direction = {};
        XMStoreFloat3(&direction, XMVector3Normalize(forward));
        transform.translation.x += direction.x * 5.0f;
        transform.translation.y += direction.y * 5.0f;
        transform.translation.z += direction.z * 5.0f;
        transform.rotation = XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f);
        transform.scale = XMFLOAT3(5.0f, 5.0f, 5.0f);

        // New editor probes should immediately follow changes around them.
        // Existing saved probes retain their authored static/live policy.
        bridge::EnvironmentProbeState probeState;
        probeState.realTime = true;
        auto command = std::make_unique<bridge::CreateEnvironmentProbeCommand>(
            session_->Scenes().GetScene(), probeState, transform);
        auto* created = command.get();
        if (session_->Commands().Execute(std::move(command)))
        {
            session_->Selection().Select(created->CreatedEntity());
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
        }
    }

    bool StudioRenderPath::CommitSelectedDecal(
        const bridge::DecalState& state)
    {
        if (session_ == nullptr)
            return false;
        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        if (!scene.decals.Contains(entity))
            return false;
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetDecalCommand>(scene, entity, state));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    bool StudioRenderPath::CommitSelectedEnvironmentProbe(
        const bridge::EnvironmentProbeState& state)
    {
        if (session_ == nullptr)
            return false;
        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        if (!scene.probes.Contains(entity))
            return false;
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetEnvironmentProbeCommand>(
                scene, entity, state));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }


    void StudioRenderPath::OpenParticlePicker(bool editSelected) {
        if(!session_||!session_->Projects().HasProject()||testLevelRuntime_.IsActive())return;
        CancelLightPlacement();lightPicker_.SetVisible(false);particlePlacementActive_=false;StopSunPreview(true);
        auto target=editSelected?session_->Selection().SelectedEntity():wi::ecs::INVALID_ENTITY;
        auto& scene=session_->Scenes().GetScene();auto root=bridge::ParticleEffectRoot(scene,target);
        if(root!=wi::ecs::INVALID_ENTITY)target=root;
        if(editSelected&&!scene.emitters.Contains(target)&&root==wi::ecs::INVALID_ENTITY)return;
        studioChrome_.PrepareViewportPlacement();
        particlePicker_.SetPos({std::max(8.0f,(GetLogicalWidth()-1150)*.5f),32});
        particlePicker_.Open(*session_,target);
    }
    void StudioRenderPath::UpdateParticlePicker(float dt) {
        if(!particlePicker_.MatchesSession(*session_)){particlePicker_.SetVisible(false);return;}
        particlePicker_.UpdatePreview(dt);if(!particlePicker_.TakeApplyRequest())return;
        auto setup=particlePicker_.Draft();std::string error;
        if(!bridge::ValidateParticleEffect(setup,error)){particlePicker_.ShowError(error);return;}
        auto target=particlePicker_.Target();
        if(target==wi::ecs::INVALID_ENTITY){
            particlePlacementSetup_=setup;particleKeepPlacing_=particlePicker_.KeepPlacing();
            session_->Selection().Clear();studioChrome_.PrepareViewportPlacement();
            SetEnvironmentWorkspaceActive(false);SetTerrainWorkspaceActive(false);SetRenderWorkspaceActive(false);
            DisableWd01VegetationBrush();particlePlacementActive_=true;particlePicker_.SetVisible(false);
            RefreshHierarchy();RefreshInspector();RefreshStatus();
        }else {
            const auto revision=session_->Scenes().Revision();const auto project=session_->Projects().CurrentProject();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,[this,setup,target,revision,project](uint64_t){
                if(!session_||session_->Scenes().Revision()!=revision)return;
                auto command=std::make_unique<bridge::ParticleEffectCommand>(session_->Scenes().GetScene(),project.rootPath,project.projectId,setup,target);
                if(session_->Commands().Execute(std::move(command))){RefreshHierarchy();RefreshInspector();RefreshStatus();}
            });
            particlePicker_.SetVisible(false);
        }
    }
    bool StudioRenderPath::HandleParticlePlacement(const XMFLOAT4& pointer) {
        if(!particlePlacementActive_||!session_)return false;
        if(wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT)){
            particlePlacementActive_=false;lightFinishRmbHeld_=true;RefreshStatus();return true;
        }
        if(GetGUI().HasFocus()||!IsPointerOverViewport(pointer))return true;
        auto ray=wi::renderer::GetPickRay((long)pointer.x,(long)pointer.y,*this,*camera);
        auto picked=wi::scene::Pick(ray,wi::enums::FILTER_OBJECT_ALL|wi::enums::FILTER_TERRAIN,~0u,session_->Scenes().GetScene());
        XMFLOAT3 pos=picked.position;bool surface=picked.entity!=wi::ecs::INVALID_ENTITY;
        if(!surface&&std::abs(ray.direction.y)>.0001f){
            float d=-ray.origin.y/ray.direction.y;if(d>=ray.TMin&&d<=ray.TMax){pos={ray.origin.x+ray.direction.x*d,0,ray.origin.z+ray.direction.z*d};surface=true;}
        }
        if(!surface){wi::input::SetCursor(wi::input::CURSOR_NOTALLOWED);return true;}
        wi::input::SetCursor(wi::input::CURSOR_CROSS);
        wi::renderer::DrawSphere(wi::primitive::Sphere(pos,.12f),{.54f,.88f,.82f,.9f},false);
        if(!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))return true;
        auto setup=particlePlacementSetup_;auto revision=session_->Scenes().Revision();auto project=session_->Projects().CurrentProject();
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,[this,setup,pos,revision,project](uint64_t){
            if(!session_||session_->Scenes().Revision()!=revision)return;
            auto command=std::make_unique<bridge::ParticleEffectCommand>(session_->Scenes().GetScene(),project.rootPath,project.projectId,setup,wi::ecs::INVALID_ENTITY,pos);
            auto* result=command.get();if(session_->Commands().Execute(std::move(command))){session_->Selection().Select(result->Entity());RefreshHierarchy();RefreshInspector();RefreshStatus();}
        });
        particlePlacementActive_=particleKeepPlacing_;return true;
    }

    void StudioRenderPath::OpenLightPicker(const wi::scene::LightComponent::LightType type,bool editSelected)
    {
        if(!session_||!session_->Projects().HasProject()||testLevelRuntime_.IsActive())return;
        particlePlacementActive_=false;particlePicker_.SetVisible(false);
        CancelLightPlacement();StopSunPreview(true);
        const auto target=editSelected?session_->Selection().SelectedEntity():wi::ecs::INVALID_ENTITY;
        if(editSelected&&!session_->Scenes().GetScene().lights.Contains(target))return;
        lightPicker_.SetPos({std::max(8.0f,(GetLogicalWidth()-1020.0f)*.5f),40});
        studioChrome_.PrepareViewportPlacement();
        if(target==wi::ecs::INVALID_ENTITY) {
            session_->Selection().Clear();
            // Creation clears the selection before the modal pauses Studio.
            // Keep hierarchy and section visibility consistent with that state.
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
        }
        lightPicker_.Open(*session_,type,target);
    }
    void StudioRenderPath::UpdateLightPicker(float dt)
    {
        if(!lightPicker_.MatchesSession(*session_)){lightPicker_.SetVisible(false);return;}
        lightPicker_.UpdatePreview(dt);
        if(!lightPicker_.TakePlaceRequest()&&!lightPicker_.TakeApplyRequest())return;
        const auto setup=lightPicker_.Draft();
        std::string error;
        bridge::ScriptDocument* scripts=nullptr;
        if(session_->Scripts().EnsureCurrent(error))scripts=session_->Scripts().Document();
        if(setup.behaviour!=bridge::LightBehaviour::Constant) {
            if(!scripts||!bridge::EnsureLightBehaviourSource(session_->Projects().CurrentProject().rootPath,error)){
                lightPicker_.ShowError(error);return;
            }
        }
        const auto target=lightPicker_.Target();
        if(target==wi::ecs::INVALID_ENTITY) {
            lightPlacementSetup_=setup;lightPlacementType_=setup.light.type;
            lightKeepPlacing_=lightPicker_.KeepPlacing();
            session_->Selection().Clear();
            studioChrome_.PrepareViewportPlacement();
            SetEnvironmentWorkspaceActive(false);SetTerrainWorkspaceActive(false);SetRenderWorkspaceActive(false);
            DisableWd01VegetationBrush();
            lightPlacementActive_=true;ClearSelectionOutline();lightPicker_.SetVisible(false);
            RefreshHierarchy();RefreshInspector();RefreshStatus();
        } else {
            const auto revision=session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this,setup,target,revision](uint64_t){
                    if(!session_||session_->Scenes().Revision()!=revision)return;
                    std::string error;
                    bridge::ScriptDocument* doc=session_->Scripts().EnsureCurrent(error)?session_->Scripts().Document():nullptr;
                    if(session_->Commands().Execute(std::make_unique<bridge::LightSetupCommand>(
                       session_->Scenes().GetScene(),doc,setup,target))) {
                        RefreshHierarchy();RefreshInspector();RefreshStatus();
                    }
                });
            lightPicker_.SetVisible(false);
        }
    }
    void StudioRenderPath::CreateLight(const wi::scene::LightComponent::LightType type)
    {
        OpenLightPicker(type);
    }

    void StudioRenderPath::PlaceLight(
        const wi::scene::LightComponent::LightType type,
        const XMFLOAT3& position,
        const XMFLOAT4& rotation)
    {
        if (session_ == nullptr)
        {
            return;
        }

        ClearSelectionOutline();
        std::string error;
        bridge::ScriptDocument* scripts=session_->Scripts().EnsureCurrent(error)
            ?session_->Scripts().Document():nullptr;
        if(lightPlacementSetup_.behaviour!=bridge::LightBehaviour::Constant&&!scripts)return;
        auto command = std::make_unique<bridge::LightSetupCommand>(
            session_->Scenes().GetScene(),scripts,lightPlacementSetup_,
            wi::ecs::INVALID_ENTITY,position,rotation);
        auto* createCommand = command.get();
        if (!session_->Commands().Execute(std::move(command)))
        {
            SyncSelectionOutline();
            return;
        }

        lightPlacementActive_ = lightKeepPlacing_;
        wi::input::SetCursor(wi::input::CURSOR_DEFAULT);
        session_->Selection().Select(createCommand->Entity());
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CancelLightPlacement()
    {
        particlePlacementActive_=false;
        if (!lightPlacementActive_)
        {
            return;
        }
        lightPlacementActive_ = false;
        wi::input::SetCursor(wi::input::CURSOR_DEFAULT);
        RefreshStatus();
    }

    void StudioRenderPath::BeginCreatorAssetPlacement(
        const bridge::StableId& assetId,
        const std::string& label)
    {
        if (session_ == nullptr || !bridge::IsValidStableId(assetId))
            return;
        CancelLightPlacement();
        studioChrome_.PrepareViewportPlacement();
        creatorAssetPlacementActive_ = true;
        guideAfterPlacement_ = false;
        creatorAssetPlacementId_ = assetId;
        creatorAssetPlacementLabel_ = label;
        creatorAssetDropPending_ = false;
        studioChrome_.SetActiveBottomTab(-1, true);
        studioChrome_.SetStatusText(
            "PLACE ASSET // CLICK A SURFACE // ESC OR RMB TO CANCEL");
    }

    void StudioRenderPath::DropCreatorAsset(
        const bridge::StableId& assetId,
        const std::string& label,
        const float screenX,
        const float screenY)
    {
        if (detail::CreatorAssetDragPreviewOwnsDrop(assetId))
        {
            // A live preview or a cancelled gesture consumes this release.
            // This also suppresses the player-prefab fallback after cancellation.
            // Raw cancel input is checked synchronously before prefab processing.
            playerPrefabDropId_.clear();
            return;
        }
        if (fs::u8path(label).extension() == bridge::PlayerPrefabExtension)
        {
            playerPrefabDropId_ = assetId; playerPrefabDropPoint_ = {screenX, screenY};
            return;
        }

        // Chrome has already consumed the release event by the time Studio
        // reaches its drag-preview update. Preserve the stable asset identity
        // and release point so a background preparation that is still finishing
        // can complete the same drop instead of cancelling it as "not ready".
        detail::QueueCreatorAssetDrop(assetId, label, screenX, screenY);
    }

    void StudioRenderPath::CancelCreatorAssetPlacement()
    {
        if (!creatorAssetPlacementActive_)
            return;
        creatorAssetPlacementActive_ = false;
        guideAfterPlacement_ = false;
        creatorAssetPlacementId_.clear();
        creatorAssetPlacementLabel_.clear();
        creatorAssetDropPending_ = false;
        detail::ClearCreatorAssetDragPreview();
        wi::input::SetCursor(wi::input::CURSOR_DEFAULT);
        studioChrome_.SetStatusText("PLACE ASSET // CANCELLED");
    }

    bool StudioRenderPath::HandleCreatorAssetPlacement(
        const XMFLOAT4& pointer)
    {
        if (!creatorAssetPlacementActive_ || session_ == nullptr)
            return false;

        if (wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE) ||
            wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT))
        {
            CancelCreatorAssetPlacement();
            return true;
        }

        if (flyCameraActive_ ||
            GetGUI().HasFocus() ||
            !IsPointerOverViewport(pointer))
        {
            wi::input::SetCursor(wi::input::CURSOR_NOTALLOWED);
            return true;
        }

        auto& scene = session_->Scenes().GetScene();
        const auto ray = wi::renderer::GetPickRay(
            static_cast<long>(pointer.x),
            static_cast<long>(pointer.y),
            *this,
            *camera);
        const auto picked = wi::scene::Pick(
            ray,
            wi::enums::FILTER_OBJECT_ALL | wi::enums::FILTER_TERRAIN,
            ~0u,
            scene);
        XMFLOAT3 surfacePosition = picked.position;
        bool hasSurface = picked.entity != wi::ecs::INVALID_ENTITY;
        if (!hasSurface && std::abs(ray.direction.y) > 0.0001f)
        {
            const float distance = -ray.origin.y / ray.direction.y;
            if (distance >= ray.TMin && distance <= ray.TMax)
            {
                surfacePosition = XMFLOAT3(
                    ray.origin.x + ray.direction.x * distance,
                    0.0f,
                    ray.origin.z + ray.direction.z * distance);
                hasSurface = true;
            }
        }
        if (!hasSurface)
        {
            wi::input::SetCursor(wi::input::CURSOR_NOTALLOWED);
            return true;
        }

        wi::input::SetCursor(wi::input::CURSOR_CROSS);
        wi::renderer::DrawSphere(
            wi::primitive::Sphere(surfacePosition, 0.16f),
            XMFLOAT4(1.0f, 0.36f, 0.06f, 0.9f),
            false);
        if (!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
            return true;

        // GUI/input runs after this frame's Scene::Update. Publishing a new
        // object here would expose a stale mesh_index to native shadow jobs.
        const bool resumeVehicleGuide = guideAfterPlacement_;
        const auto assetId = creatorAssetPlacementId_;
        const auto label = creatorAssetPlacementLabel_;
        const auto revision = session_->Scenes().Revision();
        const auto projectId = session_->Projects().CurrentProject().projectId;
        creatorAssetPlacementActive_ = false; // Consume this click only once.
        studioChrome_.SetStatusText("PLACE ASSET // QUEUED");
        detail::QueueCreatorAssetFrameMutation(
            [this, assetId, label, revision, projectId, surfacePosition, resumeVehicleGuide](std::uint64_t)
        {
            if (!session_ || !session_->Projects().HasProject() ||
                revision != session_->Scenes().Revision() ||
                projectId != session_->Projects().CurrentProject().projectId ||
                testLevelRuntime_.IsActive())
                return;
            auto& scene = session_->Scenes().GetScene();
            for (std::size_t i = 0; i < scene.terrains.GetCount(); ++i)
                scene.terrains[i].Generation_Cancel();
            const auto& project = session_->Projects().CurrentProject();
            bridge::PlayerPrefabDocument playerPrefab;
            std::string playerError;
            if (bridge::LoadPlayerPrefab(project.rootPath, project.projectId,
                assetId, playerPrefab, playerError))
            {
                creatorAssetPlacementActive_ =
                    !PlacePlayerPrefabAt(assetId, surfacePosition);
                if (!creatorAssetPlacementActive_)
                    creatorAssetPlacementId_.clear();
                return;
            }
            bridge::CreatorAssetWorkflowService workflow;
            auto prepared = workflow.PrepareModelPlacement(
                project.rootPath, project.projectId, assetId);
            if (!prepared.IsReady())
            {
                creatorAssetPlacementActive_ = true;
                studioChrome_.SetStatusText(
                    "PLACE ASSET // PREPARE FAILED // " + prepared.Result().error);
                return;
            }
            const auto* preparedScene = prepared.PeekScene();
            const float scale = bridge::HasCreatorAuthoredTransform(*preparedScene)
                ? 1.0f : bridge::ImportService::ResolveScaleFactor(
                    bridge::ModelScaleMode::Automatic, *preparedScene);
            const auto bounds = bridge::ImportService::MeasureModelBounds(*preparedScene);
            XMFLOAT3 position = surfacePosition;
            if (bounds.valid)
                position.y = bridge::ImportService::ResolveGroundedPlacementY(
                    surfacePosition.y, bounds, scale);
            auto command = std::make_unique<bridge::PlaceReusableModelCommand>(
                scene, prepared.ReleaseScene(), assetId, position, scale, label);
            auto* placed = command.get();
            const auto placementError = command->ErrorState();
            if (!session_->Commands().Execute(std::move(command)))
            {
                creatorAssetPlacementActive_ = true;
                studioChrome_.SetStatusText(placementError->empty()?"PLACE ASSET // FAILED":"PLACE ASSET // "+*placementError);
                return;
            }
            creatorAssetPlacementId_.clear();
            creatorAssetPlacementLabel_.clear();
            creatorAssetDropPending_ = false;
            wi::input::SetCursor(wi::input::CURSOR_DEFAULT);
            session_->Selection().Select(placed->PlacedEntity());
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
            studioChrome_.SetStatusText("PLACE ASSET // " + label +
                " // SURFACE GROUNDED // STABLE RASSET INSTANCE");
            guideAfterPlacement_ = false;
            if (resumeVehicleGuide) studioChrome_.StartVehicleGuide();
        });
        return true;
    }

    bool StudioRenderPath::HandleLightPlacement(const XMFLOAT4& pointer)
    {
        // Consume the entire finish gesture, including a held RMB, so it cannot
        // become fly-camera navigation on the frame after placement ends.
        if(lightFinishRmbHeld_) {
            if(!wi::input::Down(wi::input::MOUSE_BUTTON_RIGHT))lightFinishRmbHeld_=false;
            return true;
        }
        if (!lightPlacementActive_ || session_ == nullptr)
        {
            return false;
        }

        if (wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT))
        {
            lightFinishRmbHeld_=true;
            CancelLightPlacement();
            return true;
        }

        if (flyCameraActive_ || GetGUI().HasFocus() ||
            !IsPointerOverViewport(pointer))
        {
            wi::input::SetCursor(wi::input::CURSOR_DEFAULT);
            return false;
        }

        const auto ray = wi::renderer::GetPickRay(
            static_cast<long>(pointer.x),
            static_cast<long>(pointer.y),
            *this,
            *camera);
        const auto picked = wi::scene::Pick(
            ray,
            wi::enums::FILTER_OBJECT_ALL,
            ~0u,
            session_->Scenes().GetScene());
        if (picked.entity == wi::ecs::INVALID_ENTITY)
        {
            wi::input::SetCursor(wi::input::CURSOR_NOTALLOWED);
            return true;
        }

        wi::input::SetCursor(wi::input::CURSOR_CROSS);
        wi::renderer::DrawSphere(
            wi::primitive::Sphere(picked.position, 0.18f),
            XMFLOAT4(0.20f, 0.92f, 1.0f, 0.90f),
            false);
        wi::renderer::RenderableLine normal;
        normal.start = picked.position;
        XMStoreFloat3(
            &normal.end,
            XMLoadFloat3(&picked.position) +
                XMLoadFloat3(&picked.normal) * 0.8f);
        normal.color_start = XMFLOAT4(0.20f, 0.92f, 1.0f, 0.95f);
        normal.color_end = XMFLOAT4(1.0f, 0.55f, 0.15f, 0.95f);
        wi::renderer::DrawLine(normal, false);

        if (!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
        {
            return true;
        }

        XMFLOAT4 rotation = XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f);
        if (lightPlacementType_ == wi::scene::LightComponent::SPOT)
        {
            rotation = RotationFromTo(XMFLOAT3(0, 1, 0), picked.normal);
        }
        else if (lightPlacementType_ == wi::scene::LightComponent::RECTANGLE)
        {
            rotation = RotationFromTo(XMFLOAT3(0, 0, -1), picked.normal);
        }
        XMFLOAT3 anchor;
        XMStoreFloat3(&anchor,XMLoadFloat3(&picked.position)+XMLoadFloat3(&picked.normal)*0.08f);
        PlaceLight(lightPlacementType_, anchor, rotation);
        return true;
    }

    bool StudioRenderPath::ProjectEditorPoint(
        const XMFLOAT3& world,
        XMFLOAT2& screen) const noexcept
    {
        if (camera == nullptr)
        {
            return false;
        }
        const XMVECTOR clip = XMVector4Transform(
            XMVectorSet(world.x, world.y, world.z, 1.0f),
            camera->GetViewProjection());
        const float w = XMVectorGetW(clip);
        if (w <= 0.001f)
        {
            return false;
        }
        const XMVECTOR ndc = clip / w;
        const float z = XMVectorGetZ(ndc);
        if (z < 0.0f || z > 1.0f)
        {
            return false;
        }
        screen.x = (XMVectorGetX(ndc) * 0.5f + 0.5f) * GetLogicalWidth();
        screen.y = (-XMVectorGetY(ndc) * 0.5f + 0.5f) * GetLogicalHeight();
        return IsPointerOverViewport(XMFLOAT4(screen.x, screen.y, 0, 0));
    }


bool StudioRenderPath::HandleAudioSceneIcons(
    const XMFLOAT4& pointer)
{
    if (session_ == nullptr || camera == nullptr || projectHubVisible_)
    {
        return false;
    }

    auto& scene = session_->Scenes().GetScene();
    const auto selected = session_->Selection().SelectedEntity();
    const bool canSelect = !lightPlacementActive_ && !particlePlacementActive_ && !flyCameraActive_ &&
        !GetGUI().HasFocus() && !gizmo_.IsInteracting() &&
        IsPointerOverViewport(pointer) &&
        wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
    wi::ecs::Entity best = wi::ecs::INVALID_ENTITY;
    float bestDistanceSquared = 24.0f * 24.0f;

    const auto drawCircle = [this](
        const XMFLOAT2& center,
        const float radius,
        const XMFLOAT4& color)
    {
        constexpr int Segments = 18;
        for (int segment = 0; segment < Segments; ++segment)
        {
            const float a0 = XM_2PI * static_cast<float>(segment) / Segments;
            const float a1 = XM_2PI * static_cast<float>(segment + 1) / Segments;
            DrawEditorLine(
                XMFLOAT2(center.x + std::cos(a0) * radius,
                    center.y + std::sin(a0) * radius),
                XMFLOAT2(center.x + std::cos(a1) * radius,
                    center.y + std::sin(a1) * radius),
                color);
        }
    };

    for (std::size_t index = 0; index < scene.sounds.GetCount(); ++index)
    {
        const auto entity = scene.sounds.GetEntity(index);
        if (!bridge::IsRenegadeSoundSource(scene, entity) ||
            !session_->Scenes().IsHierarchyVisible(entity))
        {
            continue;
        }
        const auto* transform = scene.transforms.GetComponent(entity);
        if (transform == nullptr)
            continue;
        const auto source = bridge::CaptureSoundSource(scene, entity);
        const XMFLOAT3 position = transform->GetPosition();
        XMFLOAT2 center = {};
        if (!ProjectEditorPoint(position, center))
            continue;

        XMFLOAT4 baseColor;
        switch (source.bus)
        {
        case bridge::AudioBus::Music:
            baseColor = XMFLOAT4(0.78f, 0.42f, 1.0f, 0.96f);
            break;
        case bridge::AudioBus::Ambience:
            baseColor = XMFLOAT4(0.25f, 0.92f, 0.62f, 0.96f);
            break;
        case bridge::AudioBus::Voice:
            baseColor = XMFLOAT4(0.35f, 0.78f, 1.0f, 0.96f);
            break;
        case bridge::AudioBus::SoundEffect:
        default:
            baseColor = XMFLOAT4(1.0f, 0.55f, 0.15f, 0.96f);
            break;
        }
        const float dx = pointer.x - center.x;
        const float dy = pointer.y - center.y;
        const float distanceSquared = dx * dx + dy * dy;
        const bool hovered = distanceSquared <= 24.0f * 24.0f;
        const XMFLOAT4 color = entity == selected
            ? XMFLOAT4(1.0f, 0.88f, 0.42f, 1.0f)
            : hovered
                ? XMFLOAT4(0.70f, 0.96f, 1.0f, 1.0f)
                : baseColor;

        // Bus-specific editor-only glyphs remain a constant readable size.
        if (source.bus == bridge::AudioBus::SoundEffect)
        {
            DrawEditorLine(XMFLOAT2(center.x - 10, center.y - 5),
                XMFLOAT2(center.x - 4, center.y - 5), color);
            DrawEditorLine(XMFLOAT2(center.x - 10, center.y + 5),
                XMFLOAT2(center.x - 4, center.y + 5), color);
            DrawEditorLine(XMFLOAT2(center.x - 10, center.y - 5),
                XMFLOAT2(center.x - 10, center.y + 5), color);
            DrawEditorLine(XMFLOAT2(center.x - 4, center.y - 5),
                XMFLOAT2(center.x + 4, center.y - 11), color);
            DrawEditorLine(XMFLOAT2(center.x - 4, center.y + 5),
                XMFLOAT2(center.x + 4, center.y + 11), color);
            DrawEditorLine(XMFLOAT2(center.x + 4, center.y - 11),
                XMFLOAT2(center.x + 4, center.y + 11), color);
            drawCircle(XMFLOAT2(center.x + 4, center.y), 14.0f, color);
        }
        else if (source.bus == bridge::AudioBus::Music)
        {
            drawCircle(XMFLOAT2(center.x - 5, center.y + 8), 5.0f, color);
            DrawEditorLine(XMFLOAT2(center.x, center.y + 8),
                XMFLOAT2(center.x, center.y - 12), color);
            DrawEditorLine(XMFLOAT2(center.x, center.y - 12),
                XMFLOAT2(center.x + 11, center.y - 9), color);
            DrawEditorLine(XMFLOAT2(center.x + 11, center.y - 9),
                XMFLOAT2(center.x + 11, center.y + 2), color);
            drawCircle(XMFLOAT2(center.x + 6, center.y + 3), 5.0f, color);
        }
        else if (source.bus == bridge::AudioBus::Ambience)
        {
            drawCircle(center, 6.0f, color);
            drawCircle(center, 12.0f, color);
            drawCircle(center, 18.0f, color);
        }
        else
        {
            DrawEditorLine(XMFLOAT2(center.x - 6, center.y - 10),
                XMFLOAT2(center.x + 6, center.y - 10), color);
            DrawEditorLine(XMFLOAT2(center.x - 6, center.y - 10),
                XMFLOAT2(center.x - 6, center.y + 3), color);
            DrawEditorLine(XMFLOAT2(center.x + 6, center.y - 10),
                XMFLOAT2(center.x + 6, center.y + 3), color);
            drawCircle(XMFLOAT2(center.x, center.y + 3), 6.0f, color);
            DrawEditorLine(XMFLOAT2(center.x, center.y + 9),
                XMFLOAT2(center.x, center.y + 16), color);
        }

        if (canSelect && distanceSquared < bestDistanceSquared)
        {
            bestDistanceSquared = distanceSquared;
            best = entity;
        }
    }

    if (canSelect && best != wi::ecs::INVALID_ENTITY)
    {
        session_->Selection().Select(best);
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        SyncGizmoSelection();
        SyncSelectionOutline();
        return true;
    }
    return false;
}

void StudioRenderPath::QueueSelectedRiverRockyBed()
{
    if(!session_ || testLevelRuntime_.IsActive() || projectHubVisible_ ||
        environmentWorkspaceActive_ || renderWorkspaceActive_)return;
    auto& scene=session_->Scenes().GetScene();
    auto river=session_->Selection().SelectedEntity();
    if(!scene.splines.Contains(river))
        for(size_t i=0;i<scene.splines.GetCount();++i)
            if(scene.Entity_IsDescendant(river,scene.splines.GetEntity(i)))
            {river=scene.splines.GetEntity(i);break;}
    if(!scene.splines.Contains(river) ||
       scene.terrains.GetCount()!=1)
    {
        studioChrome_.SetStatusText(
            "ROCKY BED // Select a linked River Water or its point; requires one terrain");
        return;
    }
    const auto terrainID=scene.terrains.GetEntity(0);
    const auto revision=session_->Scenes().Revision();
    const auto assetRoot=(fs::u8path(wi::helper::GetExecutablePath())
        .parent_path()/"Content"/"terrain"/"riverbed"/"rocky_rugged")
        .generic_u8string();
    wi::eventhandler::Subscribe_Once(
        wi::eventhandler::EVENT_THREAD_SAFE_POINT,
        [this,river,terrainID,revision,assetRoot](std::uint64_t)
    {
        if(!session_ || testLevelRuntime_.IsActive() ||
            session_->Scenes().Revision()!=revision)return;
        auto& current=session_->Scenes().GetScene();
        if(!current.terrains.Contains(terrainID) ||
           !current.splines.Contains(river))return;
        // The bridge verifies native WATER + LINKED terrain + four original
        // material slots, loads ALL assets before mutation, then pushes one
        // rollback-safe Undo transaction. Nothing happens on scene load.
        if(!session_->Commands().Execute(
            std::make_unique<bridge::PaintRockyRiverbedCommand>(
                current,terrainID,river,assetRoot)))
        {
            terrainRiverStatus_.SetText("ROCKY BED // NOT PAINTED // NO CHANGE");
            studioChrome_.SetStatusText(
                "ROCKY BED // Refused: link bed first, then use one finite terrain, "
                "4 original paint slots plus optional shared rocky layer and installed PBR textures");
            return;
        }
        terrainRiverStatus_.SetText("ROCKY BED // PAINTED // UNDO READY");
        QueueInspectorRefresh();
        RefreshStatus();
        studioChrome_.SetStatusText(
            "ROCKY BED // Native terrain material painted // Undo ready // "
            "Inspect in copied project before saving");
    });
}

void StudioRenderPath::QueueSelectedRiverReflectionAlignment()
{
    if (!session_ || testLevelRuntime_.IsActive() || projectHubVisible_ ||
        environmentWorkspaceActive_ || renderWorkspaceActive_) return;
    auto& scene = session_->Scenes().GetScene();
    auto river = session_->Selection().SelectedEntity();
    if (!scene.splines.Contains(river))
        for (std::size_t i=0; i<scene.splines.GetCount(); ++i)
            if (scene.Entity_IsDescendant(river, scene.splines.GetEntity(i)))
            { river=scene.splines.GetEntity(i); break; }
    const auto* water = scene.materials.GetComponent(river);
    if (!scene.splines.Contains(river) || !water ||
        water->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER)
    {
        studioChrome_.SetStatusText("REFLECTION // Select a river or a spline point");
        return;
    }
    const auto revision=session_->Scenes().Revision();
    wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
        [this, river, revision](std::uint64_t)
    {
        if (!session_ || testLevelRuntime_.IsActive() ||
            revision!=session_->Scenes().Revision()) return;
        auto& current=session_->Scenes().GetScene();
        if (!current.splines.Contains(river)) return;
        // The command validates near-planar grade, native WATER, parent graph,
        // transform and control-point constraints BEFORE any mutation.
        // This is always opt-in; scene load and water brush never call it.
        if (!session_->Commands().Execute(
                std::make_unique<bridge::OrientNearPlanarRiverWaterPlaneCommand>(
                    current,river)))
        {
            terrainRiverStatus_.SetText("REFLECTION // UNSUITABLE REACH // NO CHANGE");
            studioChrome_.SetStatusText(
                "REFLECTION // Refused: flat, steeply varying, already aligned or non-planar river");
            return;
        }
        terrainRiverStatus_.SetText("REFLECTION // ALIGNMENT APPLIED // UNDO READY");
        QueueInspectorRefresh();
        RefreshStatus();
        studioChrome_.SetStatusText(
            "REFLECTION // Native water plane aligned // Inspect water before saving // Undo ready");
    });
}

void StudioRenderPath::QueueSelectedRiverAppearance(const int channel, const float value)
{
    if (!session_ || testLevelRuntime_.IsActive() || projectHubVisible_ ||
        environmentWorkspaceActive_ || renderWorkspaceActive_ ||
        channel < 0 || channel > 4 || !std::isfinite(value)) return;
    auto& scene = session_->Scenes().GetScene();
    auto river = session_->Selection().SelectedEntity();
    if (!scene.splines.Contains(river))
        for (std::size_t i = 0; i < scene.splines.GetCount(); ++i)
            if (scene.Entity_IsDescendant(river, scene.splines.GetEntity(i)))
            { river = scene.splines.GetEntity(i); break; }
    const auto* water = scene.materials.GetComponent(river);
    if (!scene.splines.Contains(river) || !water ||
        water->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER)
    {
        studioChrome_.SetStatusText("WATER // Select a river or one of its spline points");
        return;
    }
    const auto revision = session_->Scenes().Revision();
    wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
        [this, river, revision, channel, value](std::uint64_t)
    {
        if (!session_ || testLevelRuntime_.IsActive() ||
            revision != session_->Scenes().Revision()) return;
        auto& current = session_->Scenes().GetScene();
        auto* material = current.materials.GetComponent(river);
        if (!material || !current.splines.Contains(river) ||
            material->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER) return;
        bridge::RiverWaterMaterialState after;
        if (!bridge::CaptureRiverWaterMaterialState(current, river, after)) return;
        switch (channel)
        {
        case 0: after.tintOpacity.x = std::clamp(value, 0.0f, 1.0f); break;
        case 1: after.tintOpacity.y = std::clamp(value, 0.0f, 1.0f); break;
        case 2: after.tintOpacity.z = std::clamp(value, 0.0f, 1.0f); break;
        case 3: after.tintOpacity.w = 1.0f - std::clamp(value, 0.0f, 1.0f); break;
        case 4: after.normalStrength=std::clamp(value,0.f,3.f); break;
        case 5: after.tintOpacity.w=std::clamp(value,0.f,16.f); break;
        default: return;
        }
        if (!session_->Commands().Execute(
                std::make_unique<bridge::SetRiverWaterMaterialCommand>(current, river, after)))
        {
            studioChrome_.SetStatusText("WATER // No material change recorded");
            return;
        }
        QueueInspectorRefresh();
        RefreshStatus();
        studioChrome_.SetStatusText("WATER // River appearance updated // Undo ready");
    });
}

void StudioRenderPath::QueueSelectedRiverFlow(const int operation, const float requestedSpeed)
{
    if (!session_ || testLevelRuntime_.IsActive() || projectHubVisible_ ||
        environmentWorkspaceActive_ || renderWorkspaceActive_ ||
        ((operation == 2 || operation == 3) && !std::isfinite(requestedSpeed))) return;
    auto& scene = session_->Scenes().GetScene();
    auto river = session_->Selection().SelectedEntity();
    if (!scene.splines.Contains(river))
        for (std::size_t i = 0; i < scene.splines.GetCount(); ++i)
            if (scene.Entity_IsDescendant(river, scene.splines.GetEntity(i)))
            { river = scene.splines.GetEntity(i); break; }
    const auto* water = scene.materials.GetComponent(river);
    if (!scene.splines.Contains(river) || !water ||
        water->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER)
    {
        studioChrome_.SetStatusText("FLOW // Select a river or one of its spline points");
        return;
    }
    const auto revision = session_->Scenes().Revision();
    wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
        [this, river, revision, operation, requestedSpeed](std::uint64_t)
    {
        if (!session_ || testLevelRuntime_.IsActive() ||
            revision != session_->Scenes().Revision()) return;
        auto& current = session_->Scenes().GetScene();
        auto* material = current.materials.GetComponent(river);
        if (!material || !current.splines.Contains(river) ||
            material->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER) return;
        bridge::RiverWaterMaterialState afterState;
        if (!bridge::CaptureRiverWaterMaterialState(current, river, afterState)) return;
        const float magnitude=std::hypot(afterState.flowUvU,afterState.flowUvV);
        float angle=std::atan2(-afterState.flowUvU,-afterState.flowUvV);
        float speed=std::clamp(magnitude,0.00025f,0.01f);
        if(operation==0) angle+=DirectX::XM_PI;
        else if(operation==3)angle=DirectX::XMConvertToRadians(std::clamp(requestedSpeed,0.f,360.f));
        else if(operation==2)speed=std::clamp(requestedSpeed,.00025f,.01f);
        else if(operation>0)speed=std::min(.01f,speed+.00025f);
        else speed=std::max(.00025f,speed-.00025f);
        afterState.flowUvU=-speed*std::sin(angle);
        afterState.flowUvV=-speed*std::cos(angle);
        if (!session_->Commands().Execute(
                std::make_unique<bridge::SetRiverWaterMaterialCommand>(current, river, afterState)))
            return;
        QueueInspectorRefresh();
        RefreshStatus();
        studioChrome_.SetStatusText(operation == 0
            ? "FLOW // Direction reversed // Undo ready"
            : "FLOW // Surface scroll updated // Undo ready");
    });
}

void StudioRenderPath::QueueSelectedRiverLayer(const bool enabled, const bool mountainFit)
{
    if (!session_ || testLevelRuntime_.IsActive() || projectHubVisible_ ||
        environmentWorkspaceActive_ || renderWorkspaceActive_) return;
    auto& scene=session_->Scenes().GetScene();
    auto river=session_->Selection().SelectedEntity();
    if (!scene.splines.Contains(river))
        for (std::size_t i=0;i<scene.splines.GetCount();++i)
            if (scene.Entity_IsDescendant(river,scene.splines.GetEntity(i)))
            { river=scene.splines.GetEntity(i);break; }
    const auto* water=scene.materials.GetComponent(river);
    if (!scene.splines.Contains(river) || !water || water->shaderType !=
        wi::scene::MaterialComponent::SHADERTYPE_WATER || scene.terrains.GetCount()!=1)
    {
        studioChrome_.SetStatusText("CHANNEL // Select a river or one of its points; one terrain is required");
        return;
    }
    const auto terrainID=scene.terrains.GetEntity(0);
    const auto revision=session_->Scenes().Revision();
    const float depth=terrainRiverCarveDepthValue_,bank=terrainRiverCarveBankValue_;
    wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
        [this,river,terrainID,revision,depth,bank,enabled,mountainFit](std::uint64_t)
    {
        if (!session_ || testLevelRuntime_.IsActive() || revision!=session_->Scenes().Revision()) return;
        auto& current=session_->Scenes().GetScene();
        auto* terrain=current.terrains.GetComponent(terrainID);
        if (!terrain || !current.splines.Contains(river)) return;
        if (mountainFit)
        {
            auto command=std::make_unique<bridge::FitMountainStreamCommand>(
                current,terrainID,river,depth,bank);
            auto* fit=command.get();
            if (!fit->Execute())
            {
                studioChrome_.SetStatusText("STREAM FIT // " + fit->Error());
                return;
            }
            // RecordExecuted cannot fail in ordinary editor history; retain
            // the command locally until history accepts it.
            if (!session_->Commands().RecordExecuted(std::move(command)))
            {
                studioChrome_.SetStatusText("STREAM FIT // History unavailable");
                return;
            }
            session_->Selection().Select(river);
            RefreshHierarchy(); RefreshInspector(); RefreshStatus();
            studioChrome_.SetStatusText("STREAM FIT // Downhill surface and linked channel // Undo ready");
            return;
        }
        RiverbedProgressWindow progressWindow;
        const auto rollback=bridge::CaptureTerrainSculpt(current,*terrain);
        auto command=std::make_unique<bridge::SetRiverTerrainLayerCommand>(
            current,terrainID,river,depth,bank,enabled);
        if (!command->Execute())
        {
            terrainRiverStatus_.SetText("CHANNEL ERROR // " + command->Error());
            terrainRiverStatus_.SetTooltip(command->Error());
            studioChrome_.SetStatusText("CHANNEL // " + command->Error());
            return;
        }
        if (!session_->Commands().RecordExecuted(std::move(command)))
        {
            bridge::ApplyTerrainSculpt(current,*terrain,rollback);
            studioChrome_.SetStatusText("CHANNEL // History unavailable; terrain restored");
            return;
        }
        terrainRiverStatus_.SetText(enabled ? "CHANNEL // LINKED // UNDO READY" : "CHANNEL // REMOVED // UNDO READY");
        RefreshStatus();
        studioChrome_.SetStatusText(enabled
            ? "CHANNEL LINKED // Move spline points to reshape it; manual sculpting preserves the base"
            : "CHANNEL REMOVED // Sculpted base restored; water kept");
    });
}

bool StudioRenderPath::HandleRiverSplineControlPoints(const XMFLOAT4& pointer)
{
    if (session_ == nullptr || camera == nullptr || projectHubVisible_)
        return false;

    auto& scene = session_->Scenes().GetScene();
    const auto selected = session_->Selection().SelectedEntity();
    const bool canPick = !terrainRiverBrushActive_ && !IsWd01VegetationBrushActive() && !flyCameraActive_ &&
        !lightPlacementActive_ && !particlePlacementActive_ && !GetGUI().HasFocus() &&
        !gizmo_.IsInteracting() && !studioChrome_.ConsumedPointerThisFrame() &&
        IsPointerOverViewport(pointer) &&
        wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
    wi::ecs::Entity nearest = wi::ecs::INVALID_ENTITY;
    float nearestDistance = 14.0f * 14.0f;

    for (size_t i = 0; i < scene.splines.GetCount(); ++i)
    {
        const auto root = scene.splines.GetEntity(i);
        const auto* material = scene.materials.GetComponent(root);
        if (material == nullptr || material->shaderType !=
                wi::scene::MaterialComponent::SHADERTYPE_WATER ||
            !session_->Scenes().IsHierarchyVisible(root))
            continue;

        // Editor overlays must be enqueued every frame, independently of
        // Inspector layout/refresh. A selected member shows its shared domain.
        if (riverFlowArrowsVisible_ &&
            (selected == root || scene.Entity_IsDescendant(selected,root)))
            riverFlow_.DrawArrows(root);
        const auto& spline = scene.splines[i];
        const auto samples = bridge::SampleSplineWorldPoints(scene, root,
            std::max<std::size_t>(2, (spline.spline_node_entities.size() > 1
                ? spline.spline_node_entities.size() - 1 : 1) *
                std::size_t(std::clamp(spline.mesh_generation_subdivision, 1, 24))));
        XMFLOAT2 previous = {};
        bool previousVisible = false;
        for (const auto& point : samples)
        {
            XMFLOAT2 screen = {};
            const bool visible = ProjectEditorPoint(point, screen);
            if (previousVisible && visible)
                DrawEditorLine(previous, screen, XMFLOAT4(0.12f, 0.83f, 1.0f, 0.94f));
            previous = screen;
            previousVisible = visible;
        }
        for (const auto node : spline.spline_node_entities)
        {
            const auto* transform = scene.transforms.GetComponent(node);
            if (transform == nullptr)
            {
                previousVisible = false;
                continue;
            }
            XMFLOAT2 screen = {};
            XMFLOAT3 worldPosition; XMStoreFloat3(&worldPosition,scene.ComputeEntityMatrixRecursive(node).r[3]);
            const bool visible = ProjectEditorPoint(worldPosition, screen);
            if (!visible)
                continue;

            const bool active = selected == node;
            const bool hovered = IsPointerOverViewport(pointer) &&
                std::hypot(screen.x-pointer.x,screen.y-pointer.y)<14.f;
            const XMFLOAT4 color = active ? XMFLOAT4(1.f,.57f,.08f,1.f)
                : hovered ? XMFLOAT4(1.f,.9f,.4f,1.f) : XMFLOAT4(.08f,.78f,1.f,1.f);
            // Shaded spherical editor handles: constant readable pixel size,
            // no authored mesh/material/entity and no effect in Runtime/export.
            const auto inverseView=XMMatrixInverse(nullptr,camera->GetView());
            const auto right=inverseView.r[0],up=inverseView.r[1],front=-inverseView.r[2];
            const float viewDepth=XMVectorGetZ(XMVector3TransformCoord(XMLoadFloat3(&worldPosition),camera->GetView()));
            const float radius=(active?12.f:hovered?11.f:9.f)*2.f*viewDepth/
                (std::max(1.f,float(GetLogicalHeight()))*std::max(.001f,XMVectorGetY(camera->GetProjection().r[1])));
            auto vertex=[&](int ring,int segment,XMFLOAT3& position,XMFLOAT4& tint){
                const float theta=XM_PIDIV2*ring/4.f,phi=XM_2PI*segment/16.f;
                const float nx=std::sin(theta)*std::cos(phi),ny=std::sin(theta)*std::sin(phi),nz=std::cos(theta);
                XMStoreFloat3(&position,XMLoadFloat3(&worldPosition)+radius*(right*nx+up*ny+front*nz));
                const float light=std::clamp(nx*-.35f+ny*.55f+nz*.76f,0.f,1.f);
                const float spec=std::pow(light,24.f)*.5f;
                const float shade=.2f+.8f*light;
                tint={std::min(1.f,color.x*shade+spec),std::min(1.f,color.y*shade+spec),std::min(1.f,color.z*shade+spec),1.f};
            };
            for(int ring=0;ring<4;++ring)for(int segment=0;segment<16;++segment){
                wi::renderer::RenderableTriangle t;
                vertex(ring,segment,t.positionA,t.colorA);vertex(ring+1,segment,t.positionB,t.colorB);
                vertex(ring+1,segment+1,t.positionC,t.colorC);wi::renderer::DrawTriangle(t,false,false);
                if(ring){vertex(ring,segment+1,t.positionB,t.colorB);wi::renderer::DrawTriangle(t,false,false);}
            }
            if (canPick)
            {
                const float dx = screen.x-pointer.x;
                const float dy = screen.y-pointer.y;
                const float distance = dx*dx + dy*dy;
                if (distance < nearestDistance)
                {
                    nearestDistance = distance;
                    nearest = node;
                }
            }
        }
    }
    // Let an already-selected point's gizmo own its centre handle click.
    if (nearest == wi::ecs::INVALID_ENTITY || nearest == selected)
        return false;
    session_->Selection().Select(nearest);
    RefreshHierarchy();
    RefreshInspector();
    RefreshStatus();
    SyncGizmoSelection();
    SyncSelectionOutline();
    return true;
}

bool StudioRenderPath::HandleDecalProbeSceneIcons(
    const XMFLOAT4& pointer)
{
    if (session_ == nullptr || camera == nullptr || projectHubVisible_)
    {
        return false;
    }

    auto& scene = session_->Scenes().GetScene();
    const bool canSelect = !lightPlacementActive_ && !particlePlacementActive_ && !flyCameraActive_ &&
        !GetGUI().HasFocus() && !gizmo_.IsInteracting() &&
        IsPointerOverViewport(pointer) &&
        wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
    wi::ecs::Entity best = wi::ecs::INVALID_ENTITY;
    float bestDistanceSquared = 22.0f * 22.0f;
    const auto selected = session_->Selection().SelectedEntity();

    const auto drawVolume = [this](
        const wi::scene::TransformComponent& transform,
        const XMFLOAT4& color)
    {
        constexpr XMFLOAT3 local[8] = {
            XMFLOAT3(-1, -1, -1), XMFLOAT3(1, -1, -1),
            XMFLOAT3(1, 1, -1), XMFLOAT3(-1, 1, -1),
            XMFLOAT3(-1, -1, 1), XMFLOAT3(1, -1, 1),
            XMFLOAT3(1, 1, 1), XMFLOAT3(-1, 1, 1)};
        constexpr int edges[12][2] = {
            {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},
            {0,4},{1,5},{2,6},{3,7}};
        XMFLOAT2 projected[8] = {};
        bool visible[8] = {};
        const XMMATRIX world = transform.GetWorldMatrix();
        for (int index = 0; index < 8; ++index)
        {
            XMFLOAT3 worldPoint = {};
            XMStoreFloat3(
                &worldPoint,
                XMVector3TransformCoord(XMLoadFloat3(&local[index]), world));
            visible[index] = ProjectEditorPoint(worldPoint, projected[index]);
        }
        for (const auto& edge : edges)
        {
            if (visible[edge[0]] && visible[edge[1]])
                DrawEditorLine(projected[edge[0]], projected[edge[1]], color);
        }
    };

    const auto drawEntity = [&](
        const wi::ecs::Entity entity,
        const bool probe)
    {
        if (!session_->Scenes().IsHierarchyVisible(entity))
            return;
        const auto* transform = scene.transforms.GetComponent(entity);
        if (transform == nullptr)
            return;
        XMFLOAT2 center = {};
        if (!ProjectEditorPoint(transform->GetPosition(), center))
            return;
        const XMFLOAT4 color = probe
            ? XMFLOAT4(0.20f, 0.92f, 1.0f, 0.95f)
            : XMFLOAT4(1.0f, 0.48f, 0.10f, 0.95f);
        constexpr float radius = 8.0f;
        if (probe)
        {
            DrawEditorLine(
                XMFLOAT2(center.x - radius, center.y - radius),
                XMFLOAT2(center.x + radius, center.y - radius), color);
            DrawEditorLine(
                XMFLOAT2(center.x + radius, center.y - radius),
                XMFLOAT2(center.x + radius, center.y + radius), color);
            DrawEditorLine(
                XMFLOAT2(center.x + radius, center.y + radius),
                XMFLOAT2(center.x - radius, center.y + radius), color);
            DrawEditorLine(
                XMFLOAT2(center.x - radius, center.y + radius),
                XMFLOAT2(center.x - radius, center.y - radius), color);
            DrawEditorLine(
                XMFLOAT2(center.x - radius, center.y),
                XMFLOAT2(center.x + radius, center.y), color);
            DrawEditorLine(
                XMFLOAT2(center.x, center.y - radius),
                XMFLOAT2(center.x, center.y + radius), color);
        }
        else
        {
            DrawEditorLine(
                XMFLOAT2(center.x, center.y - radius - 3.0f),
                XMFLOAT2(center.x + radius + 3.0f, center.y), color);
            DrawEditorLine(
                XMFLOAT2(center.x + radius + 3.0f, center.y),
                XMFLOAT2(center.x, center.y + radius + 3.0f), color);
            DrawEditorLine(
                XMFLOAT2(center.x, center.y + radius + 3.0f),
                XMFLOAT2(center.x - radius - 3.0f, center.y), color);
            DrawEditorLine(
                XMFLOAT2(center.x - radius - 3.0f, center.y),
                XMFLOAT2(center.x, center.y - radius - 3.0f), color);
        }
        if (selected == entity)
        {
            drawVolume(
                *transform,
                XMFLOAT4(color.x, color.y, color.z, 0.72f));
        }
        if (canSelect)
        {
            const float dx = pointer.x - center.x;
            const float dy = pointer.y - center.y;
            const float distanceSquared = dx * dx + dy * dy;
            if (distanceSquared < bestDistanceSquared)
            {
                bestDistanceSquared = distanceSquared;
                best = entity;
            }
        }
    };

    for (std::size_t index = 0; index < scene.decals.GetCount(); ++index)
        drawEntity(scene.decals.GetEntity(index), false);
    for (std::size_t index = 0; index < scene.probes.GetCount(); ++index)
        drawEntity(scene.probes.GetEntity(index), true);

    if (canSelect && best != wi::ecs::INVALID_ENTITY)
    {
        session_->Selection().Select(best);
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        return true;
    }
    return false;
}

bool StudioRenderPath::HandlePlayerStartCapsule(
    const XMFLOAT4& pointer)
{
    if (session_ == nullptr || camera == nullptr || projectHubVisible_)
    {
        return false;
    }

    // This path only selects on a click; Compose owns capsule hover/drawing.
    if(!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) || flyCameraActive_ ||
        GetGUI().HasFocus() || gizmo_.IsInteracting() || !IsPointerOverViewport(pointer))
        return false;
    auto& scene = session_->Scenes().GetScene();
    const auto resolved = ResolveStudioPlayerStart(scene,session_->Scenes().Revision(),session_->Commands().Revision());
    if (resolved.resolution != bridge::PlayerStartResolution::Success ||
        !session_->Scenes().IsHierarchyVisible(resolved.start.entity))
    {
        return false;
    }
    const auto* transform = scene.transforms.GetComponent(resolved.start.entity);
    if (transform == nullptr)
        return false;

    const auto settings = bridge::SanitizePlayerControllerSettings(
        resolved.start.settings);
    const XMFLOAT3 feet = transform->GetPosition();
    const XMFLOAT3 top(feet.x,
        feet.y + bridge::PlayerCapsuleTotalHeight(settings), feet.z);
    // Pick the complete capsule volume, so its open wireframe interior is
    // clickable as well as its edges. Use the same upright bounds as Compose.
    const wi::primitive::Capsule capsule(feet, top, settings.capsuleRadius);
    const auto ray = wi::renderer::GetPickRay(
        static_cast<long>(pointer.x), static_cast<long>(pointer.y),
        *this, *camera);
    const bool hovered = capsule.intersects(ray);

    const bool selectRequested = hovered && !flyCameraActive_ &&
        !GetGUI().HasFocus() && !gizmo_.IsInteracting() &&
        IsPointerOverViewport(pointer) &&
        wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
    if (selectRequested)
    {
        SelectSceneObject(resolved.start.entity,wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT)||wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT));
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        SyncGizmoSelection();
        SyncSelectionOutline();
        return true;
    }
    return false;
}

bool StudioRenderPath::HandleCameraSceneIcons(
    const XMFLOAT4& pointer)
{
    if (session_ == nullptr || camera == nullptr || projectHubVisible_)
    {
        return false;
    }

    auto& scene = session_->Scenes().GetScene();
    const bool selectRequested =
        !flyCameraActive_ && !GetGUI().HasFocus() &&
        !gizmo_.IsInteracting() &&
        IsPointerOverViewport(pointer) &&
        wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);

    for (std::size_t index = 0; index < scene.cameras.GetCount(); ++index)
    {
        const wi::ecs::Entity entity = scene.cameras.GetEntity(index);
        if (!session_->Scenes().IsHierarchyVisible(entity))
            continue;

        const auto* transform = scene.transforms.GetComponent(entity);
        if (transform == nullptr)
            continue;

        wi::scene::CameraComponent authoredCamera = scene.cameras[index];
        authoredCamera.TransformCamera(*transform);
        authoredCamera.UpdateCamera();

        XMFLOAT3 eye = {};
        XMFLOAT3 ahead = {};
        const XMVECTOR eyeVector = authoredCamera.GetEye();
        const XMVECTOR aheadVector = XMVectorAdd(
            eyeVector,
            XMVectorScale(authoredCamera.GetAt(), 1.0f));
        XMStoreFloat3(&eye, eyeVector);
        XMStoreFloat3(&ahead, aheadVector);

        XMFLOAT2 center = {};
        if (!ProjectEditorPoint(eye, center))
            continue;

        XMFLOAT2 direction = XMFLOAT2(1.0f, 0.0f);
        XMFLOAT2 aheadScreen = {};
        if (ProjectEditorPoint(ahead, aheadScreen))
        {
            const float dx = aheadScreen.x - center.x;
            const float dy = aheadScreen.y - center.y;
            const float length = std::sqrt(dx * dx + dy * dy);
            if (length > 0.001f)
            {
                direction.x = dx / length;
                direction.y = dy / length;
            }
        }
        const XMFLOAT2 perpendicular(-direction.y, direction.x);

        const bool selected =
            session_->Selection().SelectedEntity() == entity;
        const float pointerDx = pointer.x - center.x;
        const float pointerDy = pointer.y - center.y;
        const bool hovered =
            pointerDx * pointerDx + pointerDy * pointerDy <= 18.0f * 18.0f;
        const XMFLOAT4 color = selected
            ? XMFLOAT4(0.58f, 0.95f, 1.0f, 1.0f)
            : hovered
                ? XMFLOAT4(1.0f, 0.68f, 0.30f, 1.0f)
                : XMFLOAT4(0.20f, 0.84f, 1.0f, 0.92f);

        const auto point = [&](const float forward, const float side)
        {
            return XMFLOAT2(
                center.x + direction.x * forward + perpendicular.x * side,
                center.y + direction.y * forward + perpendicular.y * side);
        };

        const XMFLOAT2 backLeft = point(-7.0f, 5.0f);
        const XMFLOAT2 backRight = point(-7.0f, -5.0f);
        const XMFLOAT2 frontLeft = point(6.0f, 5.0f);
        const XMFLOAT2 frontRight = point(6.0f, -5.0f);
        const XMFLOAT2 lensLeft = point(12.0f, 7.0f);
        const XMFLOAT2 lensRight = point(12.0f, -7.0f);
        const XMFLOAT2 facingEnd = point(27.0f, 0.0f);

        DrawEditorLine(backLeft, frontLeft, color);
        DrawEditorLine(frontLeft, frontRight, color);
        DrawEditorLine(frontRight, backRight, color);
        DrawEditorLine(backRight, backLeft, color);
        DrawEditorLine(frontLeft, lensLeft, color);
        DrawEditorLine(frontRight, lensRight, color);
        DrawEditorLine(lensLeft, lensRight, color);
        DrawEditorLine(point(12.0f, 0.0f), facingEnd, color);
        DrawEditorLine(
            facingEnd,
            XMFLOAT2(
                facingEnd.x - direction.x * 6.0f + perpendicular.x * 4.0f,
                facingEnd.y - direction.y * 6.0f + perpendicular.y * 4.0f),
            color);
        DrawEditorLine(
            facingEnd,
            XMFLOAT2(
                facingEnd.x - direction.x * 6.0f - perpendicular.x * 4.0f,
                facingEnd.y - direction.y * 6.0f - perpendicular.y * 4.0f),
            color);

        if (hovered && selectRequested)
        {
            session_->Selection().Select(entity);
            gizmoSuppressedForCameraView_ = false;
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
            SyncGizmoSelection();
            SyncSelectionOutline();
            return true;
        }
    }
    return false;
}

    bool StudioRenderPath::HandleLightSceneIcons(
        const XMFLOAT4& pointer)
    {
        if (session_ == nullptr || camera == nullptr || projectHubVisible_)
        {
            return false;
        }

        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        wi::ecs::Entity hit = wi::ecs::INVALID_ENTITY;
        float bestDistanceSquared = 22.0f * 22.0f;
        const bool canSelect = !lightPlacementActive_ && !particlePlacementActive_ &&
            !flyCameraActive_ && !GetGUI().HasFocus() &&
            !gizmo_.IsInteracting() &&
            IsPointerOverViewport(pointer) &&
            wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);

        for (std::size_t index = 0; index < scene.lights.GetCount(); ++index)
        {
            const auto entity = scene.lights.GetEntity(index);
            const auto& light = scene.lights[index];
            if (!session_->Scenes().IsHierarchyVisible(entity))
            {
                continue;
            }
            const auto* transform = scene.transforms.GetComponent(entity);
            if (transform == nullptr)
            {
                continue;
            }

            const XMFLOAT3 position = transform->GetPosition();
            XMFLOAT2 center;
            if (!ProjectEditorPoint(position, center))
            {
                continue;
            }
            const float dx = pointer.x - center.x;
            const float dy = pointer.y - center.y;
            const float distanceSquared = dx * dx + dy * dy;
            const bool hovered = distanceSquared <= 22.0f * 22.0f;
            const XMFLOAT4 color = entity == selected
                ? XMFLOAT4(1.0f, 0.55f, 0.15f, 1.0f)
                : hovered
                    ? XMFLOAT4(0.58f, 0.95f, 1.0f, 1.0f)
                    : XMFLOAT4(0.20f, 0.84f, 1.0f, 0.92f);

            const auto drawCircle = [&](const float radius)
            {
                constexpr int Segments = 16;
                for (int segment = 0; segment < Segments; ++segment)
                {
                    const float angle0 = static_cast<float>(segment) /
                        static_cast<float>(Segments) * XM_2PI;
                    const float angle1 = static_cast<float>(segment + 1) /
                        static_cast<float>(Segments) * XM_2PI;
                    DrawEditorLine(
                        XMFLOAT2(center.x + std::cos(angle0) * radius,
                            center.y + std::sin(angle0) * radius),
                        XMFLOAT2(center.x + std::cos(angle1) * radius,
                            center.y + std::sin(angle1) * radius),
                        color);
                }
            };

            XMFLOAT3 directionTarget = position;
            directionTarget.x += light.direction.x;
            directionTarget.y += light.direction.y;
            directionTarget.z += light.direction.z;
            XMFLOAT2 projectedDirection;
            XMFLOAT2 arrow = XMFLOAT2(0.0f, 1.0f);
            if (ProjectEditorPoint(directionTarget, projectedDirection))
            {
                arrow = XMFLOAT2(
                    projectedDirection.x - center.x,
                    projectedDirection.y - center.y);
                const float length = std::sqrt(
                    arrow.x * arrow.x + arrow.y * arrow.y);
                if (length > 0.001f)
                {
                    arrow.x /= length;
                    arrow.y /= length;
                }
            }
            const XMFLOAT2 perpendicular = XMFLOAT2(-arrow.y, arrow.x);

            switch (light.GetType())
            {
            case wi::scene::LightComponent::POINT:
                drawCircle(7.0f);
                for (int rayIndex = 0; rayIndex < 4; ++rayIndex)
                {
                    const float angle =
                        static_cast<float>(rayIndex) * XM_PIDIV2;
                    DrawEditorLine(
                        XMFLOAT2(center.x + std::cos(angle) * 10.0f,
                            center.y + std::sin(angle) * 10.0f),
                        XMFLOAT2(center.x + std::cos(angle) * 15.0f,
                            center.y + std::sin(angle) * 15.0f),
                        color);
                }
                break;
            case wi::scene::LightComponent::SPOT:
            {
                const XMFLOAT2 tip = XMFLOAT2(
                    center.x + arrow.x * 15.0f,
                    center.y + arrow.y * 15.0f);
                const XMFLOAT2 baseLeft = XMFLOAT2(
                    center.x - arrow.x * 7.0f + perpendicular.x * 8.0f,
                    center.y - arrow.y * 7.0f + perpendicular.y * 8.0f);
                const XMFLOAT2 baseRight = XMFLOAT2(
                    center.x - arrow.x * 7.0f - perpendicular.x * 8.0f,
                    center.y - arrow.y * 7.0f - perpendicular.y * 8.0f);
                DrawEditorLine(baseLeft, baseRight, color);
                DrawEditorLine(baseLeft, tip, color);
                DrawEditorLine(baseRight, tip, color);
                DrawEditorLine(center, tip, color);
                break;
            }
            case wi::scene::LightComponent::RECTANGLE:
            {
                constexpr float HalfWidth = 10.0f;
                constexpr float HalfHeight = 7.0f;
                const XMFLOAT2 topLeft(
                    center.x - HalfWidth,
                    center.y - HalfHeight);
                const XMFLOAT2 topRight(
                    center.x + HalfWidth,
                    center.y - HalfHeight);
                const XMFLOAT2 bottomLeft(
                    center.x - HalfWidth,
                    center.y + HalfHeight);
                const XMFLOAT2 bottomRight(
                    center.x + HalfWidth,
                    center.y + HalfHeight);
                DrawEditorLine(topLeft, topRight, color);
                DrawEditorLine(topRight, bottomRight, color);
                DrawEditorLine(bottomRight, bottomLeft, color);
                DrawEditorLine(bottomLeft, topLeft, color);
                DrawEditorLine(topLeft, bottomRight, color);
                DrawEditorLine(topRight, bottomLeft, color);
                break;
            }
            case wi::scene::LightComponent::DIRECTIONAL:
            default:
                drawCircle(8.0f);
                for (int rayIndex = 0; rayIndex < 8; ++rayIndex)
                {
                    const float angle =
                        static_cast<float>(rayIndex) / 8.0f * XM_2PI;
                    DrawEditorLine(
                        XMFLOAT2(center.x + std::cos(angle) * 11.0f,
                            center.y + std::sin(angle) * 11.0f),
                        XMFLOAT2(center.x + std::cos(angle) * 16.0f,
                            center.y + std::sin(angle) * 16.0f),
                        color);
                }
                break;
            }

            if (light.GetType() != wi::scene::LightComponent::POINT)
            {
                const XMFLOAT2 arrowEnd = XMFLOAT2(
                    center.x + arrow.x * 22.0f,
                    center.y + arrow.y * 22.0f);
                DrawEditorLine(center, arrowEnd, color);
                DrawEditorLine(
                    arrowEnd,
                    XMFLOAT2(
                        arrowEnd.x - arrow.x * 6.0f + perpendicular.x * 4.0f,
                        arrowEnd.y - arrow.y * 6.0f + perpendicular.y * 4.0f),
                    color);
                DrawEditorLine(
                    arrowEnd,
                    XMFLOAT2(
                        arrowEnd.x - arrow.x * 6.0f - perpendicular.x * 4.0f,
                        arrowEnd.y - arrow.y * 6.0f - perpendicular.y * 4.0f),
                    color);
            }

            if (canSelect && hovered && distanceSquared < bestDistanceSquared)
            {
                bestDistanceSquared = distanceSquared;
                hit = entity;
            }
        }

        if (hit == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        SetEnvironmentWorkspaceActive(false);
        SetTerrainWorkspaceActive(false);
        SelectSceneObject(hit,wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT)||wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT));
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        return true;
    }

    bool StudioRenderPath::IsPointerOverViewport(
        const XMFLOAT4& pointer, const bool forNavigation) const noexcept
    {
        const auto overlay = CurrentSceneOverlayState();
        if (cockpitPreviewCamera_ ||
            !(forNavigation ? overlay.CanNavigateViewport() : overlay.Visible()) || scenePopupInputCaptured_ ||
            studioChrome_.HasOpenMenuPopup() || playerCameraPreviewHeaderPressed_) return false;
        const auto inset = PlayerCameraPreviewBounds();
        if (playerCameraPreviewVisible_ && pointer.x >= inset.x && pointer.x < inset.z &&
            pointer.y >= inset.y && pointer.y < inset.w) return false;
        return pointer.x >= viewportBounds_.x &&
            pointer.x < viewportBounds_.z &&
            pointer.y >= viewportBounds_.y &&
            pointer.y < viewportBounds_.w;
    }

    void StudioRenderPath::HandleViewportNavigation(
        const float dt,
        const XMFLOAT4& pointer)
    {
        const bool pointerOverViewport = IsPointerOverViewport(pointer, true);
        if (!flyCameraActive_ &&
            pointerOverViewport &&
            !GetGUI().HasFocus() &&
            wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT))
        {
            gizmoSuppressedForCameraView_ = false;
            flyCameraActive_ = true;
            cameraPointerAnchor_ = pointer;
        }

        if (flyCameraActive_ &&
            !wi::input::Down(wi::input::MOUSE_BUTTON_RIGHT))
        {
            flyCameraActive_ = false;
            wi::input::HidePointer(false);
            return;
        }

        if (pointerOverViewport && !GetGUI().HasFocus())
        {
            if (pointer.z > 0.1f)
            {
                cameraMoveSpeed_ = std::min(
                    100.0f,
                    cameraMoveSpeed_ * 1.25f);
            }
            else if (pointer.z < -0.1f)
            {
                cameraMoveSpeed_ = std::max(
                    0.1f,
                    cameraMoveSpeed_ / 1.25f);
            }
        }

        if (!flyCameraActive_)
        {
            return;
        }

        const auto& mouse = wi::input::GetMouseState();
        constexpr float lookSensitivity = 0.0017f;
        const float yaw = mouse.delta_position.x * lookSensitivity;
        const float pitch = mouse.delta_position.y * lookSensitivity;

        XMVECTOR movement = XMVectorZero();
        const auto key = [](const char value)
        {
            return static_cast<wi::input::BUTTON>(value);
        };
        if (wi::input::Down(key('W')))
        {
            movement += XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        }
        if (wi::input::Down(key('S')))
        {
            movement += XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
        }
        if (wi::input::Down(key('A')))
        {
            movement += XMVectorSet(-1.0f, 0.0f, 0.0f, 0.0f);
        }
        if (wi::input::Down(key('D')))
        {
            movement += XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
        }
        if (wi::input::Down(key('Q')))
        {
            movement += XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f);
        }
        if (wi::input::Down(key('E')))
        {
            movement += XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        }

        const float movementLength =
            XMVectorGetX(XMVector3LengthSq(movement));
        if (movementLength > 0.0f)
        {
            movement = XMVector3Normalize(movement);
            const float speedMultiplier =
                wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT)
                ? 4.0f
                : 1.0f;
            movement *=
                cameraMoveSpeed_ *
                speedMultiplier *
                std::min(dt, 0.1f);
            const XMMATRIX cameraRotation = XMMatrixRotationQuaternion(
                XMLoadFloat4(&editorCameraTransform_.rotation_local));
            editorCameraTransform_.Translate(
                XMVector3TransformNormal(movement, cameraRotation));
        }

        if (yaw != 0.0f || pitch != 0.0f)
        {
            editorCameraTransform_.RotateRollPitchYaw(
                XMFLOAT3(pitch, yaw, 0.0f));
        }

        if (movementLength > 0.0f || yaw != 0.0f || pitch != 0.0f)
        {
            editorCameraTransform_.UpdateTransform();
            camera->TransformCamera(editorCameraTransform_);
            camera->UpdateCamera();
        }

        wi::input::SetPointer(cameraPointerAnchor_);
        wi::input::HidePointer(true);
    }


    bool StudioRenderPath::HandleTerrainRiver(const XMFLOAT4& pointer)
    {
        if ((!terrainWorkspaceActive_ && riverDrawingReceiver_.empty()) || !terrainRiverBrushActive_ ||
            session_ == nullptr || camera == nullptr)
            return false;

        const bool tributary=!riverDrawingReceiver_.empty();
        if(tributary&&riverDrawingSceneRevision_!=session_->Scenes().Revision()){
            riverDrawingReceiver_.clear();riverDrawingControl_.clear();terrainRiverBrushActive_=false;terrainRiverStrokeActive_=false;terrainRiverStrokePoints_.clear();return false;
        }
        auto project=[&](const wi::primitive::Ray& ray,XMFLOAT3& point){
            if(!tributary)return true;
            if(std::abs(ray.direction.y)<1e-7f)return false;
            const float distance=(riverDrawingAnchor_.y-ray.origin.y)/ray.direction.y;
            if(!std::isfinite(distance)||distance<=0||distance>10000)return false;
            point={ray.origin.x+ray.direction.x*distance,riverDrawingAnchor_.y,ray.origin.z+ray.direction.z*distance};return true;
        };
        if(tributary)wi::renderer::DrawSphere(wi::primitive::Sphere(riverDrawingAnchor_,.4f),XMFLOAT4(1,.45f,.05f,1),true);
        const bool pressed = wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
        const bool held = wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
        const bool released = wi::input::Release(wi::input::MOUSE_BUTTON_LEFT);

        // Right-click cancels only an in-progress stroke without creating
        // an Undo entry; it does not steal normal RMB camera navigation
        // while the brush is merely armed.
        if (terrainRiverStrokeActive_ &&
            wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT))
        {
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverStatus_.SetText("RIVER // STROKE CANCELLED");
            if(tributary){riverDrawingReceiver_.clear();riverDrawingControl_.clear();terrainRiverBrushActive_=false;terrainRiverBrushButton_.SetText("DRAW RIVER");QueueInspectorRefresh();}
            return true;
        }

        // Finish a stroke even if release happens over the Inspector or
        // another panel, matching the native foliage brush's input policy.
        if (terrainRiverStrokeActive_ && released)
        {
            // Also sample the release position: a fast drag can deliver only
            // press and release events without an intermediate held frame.
            // Releasing over GUI/another panel still finishes the last
            // valid stroke rather than accidentally sampling that surface.
            if (!flyCameraActive_ && !GetGUI().HasFocus() &&
                IsPointerOverViewport(pointer) &&
                terrainRiverStrokePoints_.size() < 512)
            {
                auto& releaseScene = session_->Scenes().GetScene();
                const auto ray = wi::renderer::GetPickRay(
                    static_cast<long>(pointer.x),
                    static_cast<long>(pointer.y), *this, *camera);
                auto hit = wi::scene::Pick(
                    ray, wi::enums::FILTER_TERRAIN, ~0u, releaseScene);
                if (hit.entity != wi::ecs::INVALID_ENTITY && project(ray,hit.position) &&
                    !terrainRiverStrokePoints_.empty())
                {
                    const auto& previous = terrainRiverStrokePoints_.back();
                    const float dx = hit.position.x - previous.x;
                    const float dz = hit.position.z - previous.z;
                    if (dx * dx + dz * dz >= 0.25f)
                        terrainRiverStrokePoints_.push_back(hit.position);
                }
            }
            terrainRiverStrokeActive_ = false;
            auto points = std::move(terrainRiverStrokePoints_);
            terrainRiverStrokePoints_.clear();
            if (!bridge::IsRiverSplineStrokeValid(points))
            {
                terrainRiverStatus_.SetText(
                    "RIVER // STROKE TOO SHORT (DRAG FURTHER)");
                return true;
            }
            if(tributary){
                const auto receiver=riverDrawingReceiver_,control=riverDrawingControl_;
                const auto width=terrainRiverWidthValue_;const auto revision=session_->Scenes().Revision();
                const auto anchor=riverDrawingAnchor_;
                for(auto& point:points)point.y=anchor.y;
                std::reverse(points.begin(),points.end());points.back()=anchor;
                riverDrawingReceiver_.clear();riverDrawingControl_.clear();terrainRiverBrushActive_=false;terrainRiverBrushButton_.SetText("DRAW RIVER");
                wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this,receiver,control,width,revision,points=std::move(points)](uint64_t){
                    if(!session_||testLevelRuntime_.IsActive()||revision!=session_->Scenes().Revision())return;
                    auto& scene=session_->Scenes().GetScene();bridge::EntityIdentityIndex index;std::string error;
                    if(scene.terrains.GetCount()!=1||!index.Build(scene,error)){studioChrome_.SetStatusText("TRIBUTARY // Scene changed; draw again");return;}
                    auto created=std::make_shared<bridge::CreateRiverTributaryCommand>(scene,points,index.Resolve(receiver),index.Resolve(control),width,scene.terrains.GetEntity(0));
                    // Retain the bridge result through a refused history Execute
                    // so the creator receives a meaningful failure explanation.
                    struct Retained final:bridge::ICommand {
                        std::shared_ptr<bridge::CreateRiverTributaryCommand> inner;
                        explicit Retained(std::shared_ptr<bridge::CreateRiverTributaryCommand> p):inner(std::move(p)){}
                        bool Execute()override{return inner->Execute();}void Undo()override{inner->Undo();}
                    };
                    if(session_->Commands().Execute(std::make_unique<Retained>(created))){
                        session_->Selection().Select(created->CreatedEntity());RefreshHierarchy();RefreshInspector();RefreshStatus();
                        studioChrome_.SetStatusText("TRIBUTARY CREATED // Flow enters the selected river; one Undo restores the original riverbed");
                    }else {
                        const auto error=created->Error();wi::backlog::post("Tributary creation refused: "+error);
                        RefreshHierarchy();RefreshInspector();RefreshStatus();
                        studioChrome_.SetStatusText(error.find("incoming flow")!=std::string::npos
                            ?"TRIBUTARY // Curve into the receiving flow; draw a gentler upstream approach"
                            :"TRIBUTARY // Could not create this join and bed here; try a broader curve or another node. Existing river kept");
                    }
                });return true;
            }
            const float width = terrainRiverWidthValue_;
            const auto revision = session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(
                wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, revision, width, points = std::move(points)](std::uint64_t)
            {
                if (session_ == nullptr || testLevelRuntime_.IsActive() ||
                    revision != session_->Scenes().Revision())
                    return;
                auto& scene = session_->Scenes().GetScene();
                bridge::RiverSplineOptions options;
                options.widthMeters = width;
                auto river = std::make_unique<bridge::CreateRiverSplineCommand>(
                    scene, points, options);
                auto* riverCommand = river.get();
                if (session_->Commands().Execute(std::move(river)))
                {
                    const auto entity = riverCommand->CreatedEntity();
                    terrainRiverStatus_.SetText(
                        "WATER ONLY // FIT MOUNTAIN STREAM + BED FOR SLOPES");
                    session_->Selection().Select(entity);
                    // Each freshly drawn river starts from the same approved
                    // riverbed defaults, even after editing an older river.
                    // The bed is still linked only on explicit user request.
                    terrainRiverCarveDepthValue_ = bridge::DefaultRiverBedDepthMeters;
                    terrainRiverCarveBankValue_ = bridge::DefaultRiverBankWidthMeters;
                    terrainRiverInspectorEntity_ = wi::ecs::INVALID_ENTITY;
                    terrainRiverCarveDepth_.SetValue(terrainRiverCarveDepthValue_);
                    terrainRiverCarveBank_.SetValue(terrainRiverCarveBankValue_);
                    RefreshHierarchy();
                    RefreshInspector(); // New river must immediately enable its material controls.
                    RefreshStatus();
                    studioChrome_.SetStatusText(
                        "RIVER WATER DRAWN // Use LINK / UPDATE BED to add an editable channel");
                }
                else
                {
                    terrainRiverStatus_.SetText("RIVER // CREATION FAILED");
                }
            });
            return true;
        }

        if (flyCameraActive_ || GetGUI().HasFocus() ||
            !IsPointerOverViewport(pointer) ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
            return false;

        auto& scene = session_->Scenes().GetScene();
        const auto ray = wi::renderer::GetPickRay(
            static_cast<long>(pointer.x),
            static_cast<long>(pointer.y), *this, *camera);
        auto picked = wi::scene::Pick(
            ray, wi::enums::FILTER_TERRAIN, ~0u, scene);
        const bool hasHit = picked.entity != wi::ecs::INVALID_ENTITY && project(ray,picked.position);
        if (hasHit)
        {
            wi::renderer::DrawSphere(
                wi::primitive::Sphere(picked.position,
                    terrainRiverWidthValue_ * 0.5f),
                XMFLOAT4(0.08f, 0.55f, 0.95f, 0.2f), true);
        }
        // Keep the provisional river centreline visible while dragging.
        // Only debug geometry is emitted here; native scene mutation remains
        // deferred until the safe point after mouse release.
        if (terrainRiverStrokeActive_ && !terrainRiverStrokePoints_.empty())
        {
            const XMFLOAT4 colour(0.08f, 0.82f, 1.0f, 1.0f);
            const auto preview = [&](XMFLOAT3 from, XMFLOAT3 to)
            {
                from.y += 0.2f;
                to.y += 0.2f;
                wi::renderer::RenderableLine line;
                line.start = from;
                line.end = to;
                line.color_start = colour;
                line.color_end = colour;
                wi::renderer::DrawLine(line);
            };
            for (std::size_t index = 1;
                 index < terrainRiverStrokePoints_.size(); ++index)
            {
                preview(terrainRiverStrokePoints_[index - 1],
                    terrainRiverStrokePoints_[index]);
            }
            if (hasHit)
                preview(terrainRiverStrokePoints_.back(), picked.position);
        }
        if (pressed && hasHit)
        {
            if(tributary&&std::hypot(picked.position.x-riverDrawingAnchor_.x,picked.position.z-riverDrawingAnchor_.z)>1.f){
                studioChrome_.SetStatusText("DRAW TRIBUTARY // Start the drag on the highlighted receiving node");return true;
            }
            terrainRiverStrokeActive_ = true;
            terrainRiverStrokePoints_.clear();
            terrainRiverStrokePoints_.push_back(tributary?riverDrawingAnchor_:picked.position);
            terrainRiverStatus_.SetText("RIVER // DRAWING");
            return true;
        }
        if (terrainRiverStrokeActive_ && held && hasHit &&
            terrainRiverStrokePoints_.size() < 512)
        {
            const XMFLOAT3& previous = terrainRiverStrokePoints_.back();
            const float dx = picked.position.x - previous.x;
            const float dz = picked.position.z - previous.z;
            if (dx * dx + dz * dz >= 4.0f)
                terrainRiverStrokePoints_.push_back(picked.position);
            return true;
        }
        return pressed || (terrainRiverStrokeActive_ && held);
    }

    bool StudioRenderPath::HandleTerrainSculpt(const XMFLOAT4& pointer)
    {
        // Never consume a gizmo's press/drag/release as a sculpt stroke.
        if (gizmo_.IsInteracting() || gizmoDragActive_) return false;
        if (session_ && session_->Selection().HasSelection())
        {
            const auto& scene=session_->Scenes().GetScene();
            const auto selected=session_->Selection().SelectedEntity();
            for (std::size_t i=0;i<scene.splines.GetCount();++i)
            {
                const auto root=scene.splines.GetEntity(i);
                const auto* material=scene.materials.GetComponent(root);
                if (material && material->shaderType==wi::scene::MaterialComponent::SHADERTYPE_WATER &&
                    (selected==root || scene.Entity_IsDescendant(selected,root)))
                    return false; // Select terrain again to resume manual sculpting.
            }
        }
        if (vegetationWorkspace_ || !terrainWorkspaceActive_ || session_ == nullptr || flyCameraActive_ ||
            GetGUI().HasFocus() || !IsPointerOverViewport(pointer) ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
        {
            return false;
        }
        auto& scene = session_->Scenes().GetScene();
        const auto terrainEntity = scene.terrains.GetEntity(0);
        auto* terrain = scene.terrains.GetComponent(terrainEntity);
        if (terrain == nullptr) return false;
        const auto ray = wi::renderer::GetPickRay(static_cast<long>(pointer.x),
            static_cast<long>(pointer.y), *this, *camera);
        const auto picked = wi::scene::Pick(ray, wi::enums::FILTER_TERRAIN, ~0u, scene);
        if (picked.entity != wi::ecs::INVALID_ENTITY)
        {
            wi::renderer::DrawSphere(wi::primitive::Sphere(picked.position,
                terrainBrushRadiusValue_), XMFLOAT4(0.20f, 0.92f, 1.0f, 0.22f), true);
        }
        const bool pressed = wi::input::Press(wi::input::MOUSE_BUTTON_LEFT);
        const bool held = wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
        const bool released = wi::input::Release(wi::input::MOUSE_BUTTON_LEFT);
        const bool hasHit = picked.entity != wi::ecs::INVALID_ENTITY;
        if (!terrainStrokeActive_ && !(pressed && hasHit)) return false;

        // Scene::Update has already uploaded geometry/material descriptors for
        // this frame. Replacing mesh buffers here would leave those descriptors
        // referring to retired allocations. Apply input before the NEXT update,
        // after previous render recording has finished. Never invalidate VT
        // resolution between its CPU preparation and GPU writeback.
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this, terrainEntity, revision = session_->Scenes().Revision(),
             hitPosition = picked.position,
             hasHit, pressed, held, released](std::uint64_t)
        {
            if (session_ == nullptr || testLevelRuntime_.IsActive() ||
                revision != session_->Scenes().Revision()) return;
            auto& scene = session_->Scenes().GetScene();
            auto* terrain = scene.terrains.GetComponent(terrainEntity);
            if (terrain == nullptr) return;
            // Generation owns chunk storage and cached mesh pointers until its
            // job exits. Cancellation joins it without regenerating authored data.
            terrain->Generation_Cancel();
            if (pressed &&
                hasHit)
            {
                terrainStrokeActive_ = true;
                terrainStrokeChanged_ = false;
                terrainStrokeEntity_ = terrainEntity;
                terrainStrokeBefore_ = bridge::CaptureTerrainSculpt(scene, *terrain);
                terrainFlattenHeight_ = hitPosition.y;
            }
            if (terrainStrokeActive_ && (held || pressed) &&
                hasHit)
            {
                terrainStrokeChanged_ |= bridge::SculptTerrain(scene, *terrain,
                    hitPosition, terrainBrushRadiusValue_,
                    terrainBrushStrengthValue_ * 0.12f, terrainBrushFalloffValue_,
                    terrainSculptModeValue_, terrainFlattenHeight_);
            }
            if (terrainStrokeActive_ && released)
            {
                terrainStrokeActive_ = false;
                if (terrainStrokeChanged_)
                {
                    const auto finishStarted =
                        std::chrono::steady_clock::now();
                    auto after = bridge::CaptureTerrainSculpt(scene, *terrain);
                    const std::size_t affectedChunks =
                        bridge::RetainChangedTerrainSculpt(
                            terrainStrokeBefore_,
                            after);
                    if (affectedChunks > 0)
                    {
                        bridge::RefreshTerrainSculptPhysics(
                            scene,
                            *terrain,
                            after);
                        session_->Commands().RecordExecuted(
                            std::make_unique<bridge::SculptTerrainCommand>(
                                scene,
                                terrainStrokeEntity_,
                                std::move(terrainStrokeBefore_),
                                std::move(after)));
                    }
                    const auto elapsed = std::chrono::duration_cast<
                        std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - finishStarted);
                    terrainStrokeDiagnostic_.SetText(
                        "LAST STROKE // " +
                        std::to_string(affectedChunks) +
                        " TILES // " +
                        std::to_string(elapsed.count()) +
                        " MS");
                    RefreshStatus();
                }
                return;
            }
        });
        return true;
    }

    void StudioRenderPath::SelectSceneObject(wi::ecs::Entity entity,bool toggle)
    {
        if(!session_)return;
        auto& scene=session_->Scenes().GetScene();
        if(editingSceneRevision_!=session_->Scenes().Revision() || !scene.transforms.Contains(editingAssembly_))
            editingAssembly_=wi::ecs::INVALID_ENTITY;
        if(editingAssembly_!=wi::ecs::INVALID_ENTITY && entity!=editingAssembly_ &&
            !scene.Entity_IsDescendant(entity,editingAssembly_))editingAssembly_=wi::ecs::INVALID_ENTITY;
        const auto aircraft = editingAssembly_ == wi::ecs::INVALID_ENTITY
            ? bridge::ResolveAircraftChassis(scene, entity) : wi::ecs::INVALID_ENTITY;
        entity = aircraft != wi::ecs::INVALID_ENTITY
            ? aircraft : bridge::ResolveAssemblySelection(scene, entity, editingAssembly_);
        // A deliberate viewport selection owns the Inspector just like a
        // hierarchy selection, even when Environment or Render was active.
        SetEnvironmentWorkspaceActive(false);
        SetTerrainWorkspaceActive(false);
        SetRenderWorkspaceActive(false);
        const auto authoringTool=[&](wi::ecs::Entity e) {
            return scene.terrains.Contains(e) ||
                bridge::RiverTransformNeedsTerrainTransaction(scene,e) ||
                bridge::placeable_waterfall::WaterfallOwner(scene,e)!=wi::ecs::INVALID_ENTITY;
        };
        // Terrain, spline nodes and waterfall handles retain their existing
        // exclusive authoring gestures and transactional mutation paths.
        if(authoringTool(entity))toggle=false;
        for(auto existing:session_->Selection().Entities())if(authoringTool(existing))toggle=false;
        if(toggle)session_->Selection().Toggle(entity);else session_->Selection().Select(entity);
        SyncGizmoSelection();
        studioChrome_.OnSceneSelectionChanged();
    }

    bool StudioRenderPath::HandleViewportSelection(const XMFLOAT4& pointer)
    {
        if(!session_ || !camera)return false;
        if(flyCameraActive_ || wi::input::Down(wi::input::MOUSE_BUTTON_RIGHT) ||
            wi::input::Down(wi::input::MOUSE_BUTTON_MIDDLE)) {
            selectionGesture_=false;selectionBox_=false;return false;
        }
        auto& scene=session_->Scenes().GetScene();
        if(selectionGesture_) {
            selectionGestureEnd_=pointer;
            const float dx=pointer.x-selectionGestureStart_.x,dy=pointer.y-selectionGestureStart_.y;
            selectionBox_=selectionBox_ || dx*dx+dy*dy>25;
            if(wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE)) {
                selectionGesture_=false;selectionBox_=false;return true;
            }
            if(wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))return true;
            selectionGesture_=false;
            if(selectionBox_) {
                const float left=std::min(pointer.x,selectionGestureStart_.x),right=std::max(pointer.x,selectionGestureStart_.x);
                const float top=std::min(pointer.y,selectionGestureStart_.y),bottom=std::max(pointer.y,selectionGestureStart_.y);
                std::vector<wi::ecs::Entity> selected=selectionGestureAdd_?session_->Selection().Entities():std::vector<wi::ecs::Entity>{};
                const auto vp=EditorOverlayViewProjection(*camera);
                std::vector<bridge::SelectionScreenBounds> screenBounds;
                // Scene's native object bounds are already prepared this frame.
                // Box queries run only on release, never as a per-frame scene scan.
                for(size_t i=0;i<scene.objects.GetCount() && i<scene.aabb_objects.size();++i) {
                    const auto e=scene.objects.GetEntity(i);
                    if(!session_->Scenes().IsHierarchyVisible(e))continue;
                    const auto& bounds=scene.aabb_objects[i];
                    float xmin=FLT_MAX,ymin=FLT_MAX,xmax=-FLT_MAX,ymax=-FLT_MAX;
                    bool visible=false;
                    for(int corner=0;corner<8;++corner) {
                        const auto& lo=bounds._min;const auto& hi=bounds._max;
                        XMFLOAT4 clip;
                        XMStoreFloat4(&clip,XMVector4Transform(XMVectorSet(
                            corner&1?hi.x:lo.x,corner&2?hi.y:lo.y,corner&4?hi.z:lo.z,1),vp));
                        if(clip.w<=0.001f || clip.z<0 || clip.z>clip.w)continue;
                        visible=true;
                        float x=(clip.x/clip.w*.5f+.5f)*GetLogicalWidth();
                        float y=(-clip.y/clip.w*.5f+.5f)*GetLogicalHeight();
                        xmin=std::min(xmin,x);xmax=std::max(xmax,x);ymin=std::min(ymin,y);ymax=std::max(ymax,y);
                    }
                    if(visible)screenBounds.push_back({
                        bridge::ResolveAssemblySelection(scene,e,editingAssembly_),xmin,ymin,xmax,ymax});
                }
                for(auto root:bridge::BoxSelectionHits(screenBounds,left,top,right,bottom,pointer.x>=selectionGestureStart_.x))
                    if(std::find(selected.begin(),selected.end(),root)==selected.end())selected.push_back(root);
                session_->Selection().Set(std::move(selected));SyncGizmoSelection();
            } else if(!selectionGestureAdd_)session_->Selection().Clear();
            selectionBox_=false;
            if(session_->Selection().HasSelection()) {
                SetEnvironmentWorkspaceActive(false);
                SetTerrainWorkspaceActive(false);
                SetRenderWorkspaceActive(false);
                studioChrome_.OnSceneSelectionChanged();
            }
            RefreshHierarchy();RefreshInspector();RefreshStatus();return true;
        }
        // Picking shares viewport access with navigation while Physics Lab is docked.
        if(GetGUI().HasFocus() || !IsPointerOverViewport(pointer, true) ||
            !wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) ||
            (gizmo_.IsInteracting() && !wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) &&
                !wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT)))return false;
        if(PickWaterfallHandles(pointer))return true;
        const auto ray=wi::renderer::GetPickRay(static_cast<long>(pointer.x),static_cast<long>(pointer.y),*this,*camera);
        const auto objectHit=wi::scene::Pick(ray,wi::enums::FILTER_OBJECT_ALL,~0u,scene);
        auto hit=objectHit.entity;
        if (studioChrome_.IsSceneWorkspaceActive() && !studioChrome_.IsPhysicsLabActive() && !studioChrome_.IsAudioWorkspaceActive())
        {
            float nearest = hit == wi::ecs::INVALID_ENTITY ? ray.TMax : objectHit.distance;
            for (auto id : editorZones_)
            {
                if (!studioChrome_.ShowZones() && !session_->Selection().Contains(id)) continue;
                const auto* transform = scene.transforms.GetComponent(id);
                bridge::zones::Definition bounds;
                float distance;
                if (transform && bridge::zones::Read(scene,id,bounds) &&
                    bridge::zones::HitDistance(bounds,XMLoadFloat4x4(&transform->world),ray,distance) &&
                    distance <= nearest)
                {
                    nearest = distance;
                    hit = id;
                }
            }
        }
        if(waterfallRenderer_.Owns(hit))hit=waterfallRenderer_.Owner(hit);
        const bool add=wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) || wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT);
        environmentWorkspaceActive_=false;terrainWorkspaceActive_=false;
        studioChrome_.SetEnvironmentWorkspaceActive(false);studioChrome_.SetTerrainWorkspaceActive(false);
        if(hit==wi::ecs::INVALID_ENTITY) {
            selectionGesture_=true;selectionBox_=false;selectionGestureAdd_=add;
            selectionGestureStart_=selectionGestureEnd_=pointer;return true;
        }
        SelectSceneObject(hit,add);
        RefreshHierarchy();RefreshInspector();RefreshStatus();return true;
    }

    bool StudioRenderPath::HandleAssemblyToolbar(const XMFLOAT4& pointer)
    {
        // Specialist inspectors do not own scene/prefab action hit targets.
        if(studioChrome_.IsAudioWorkspaceActive() || studioChrome_.IsPhysicsLabActive())
            return false;
        if(pendingAction_!=EditorAction::None || studioChrome_.HasOpenMenuPopup() ||
            scenePrefabSavePanel_.IsVisible() || lightPicker_.IsVisible() || particlePicker_.IsVisible())return false;
        if(!session_ || projectHubVisible_ || environmentWorkspaceActive_ || terrainWorkspaceActive_ || renderWorkspaceActive_ ||
            modelImportPanel_.IsVisible() || assemblyPanel_.IsVisible() || handGripPanel_.IsVisible() ||
            !session_->Selection().HasSelection())return false;
        const float x=viewportBounds_.x+16,y=viewportBounds_.y+54;
        if(pointer.x<x || pointer.x>x+520 || pointer.y<y || pointer.y>y+30)return false;
        if(!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))return wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
        const int item=int((pointer.x-x)/130.f);
        if(item<0 || item>=4 || pointer.x-x-item*130.f>=122.f)return true;

        const auto selected=session_->Selection().SelectedEntity();
        const bool group=session_->Selection().Entities().size()==1 &&
            bridge::IsSceneAssembly(session_->Scenes().GetScene(),selected);
        if(item==0 && session_->Selection().Entities().size()>1)pendingAction_=EditorAction::GroupSelection;
        if(item==1 && (group||editingAssembly_!=wi::ecs::INVALID_ENTITY))
            pendingAction_=editingAssembly_!=wi::ecs::INVALID_ENTITY?EditorAction::FinishGroupEdit:EditorAction::EditGroupPieces;
        if(item==2)pendingAction_=EditorAction::SaveGroupPrefab;
        if(item==3 && group)pendingAction_=EditorAction::UnpackGroup;
        return true;
    }

    void StudioRenderPath::DrawSelectionGesture(wi::graphics::CommandList cmd) const
    {
        const bool showSceneSelectionTools =
            !studioChrome_.IsAudioWorkspaceActive() && !studioChrome_.IsPhysicsLabActive();
        // Keep box-selection feedback available in the viewport, while the
        // prefab toolbar and scene-editing hints belong only to scene editing.
        // Native menus and modal pickers own this screen space and gesture.
        if(scenePrefabSavePanel_.IsVisible() || studioChrome_.HasOpenMenuPopup() ||
            lightPicker_.IsVisible() || particlePicker_.IsVisible())return;
        if(showSceneSelectionTools && session_ && !projectHubVisible_ && !environmentWorkspaceActive_ && !terrainWorkspaceActive_ && !renderWorkspaceActive_ &&
            !modelImportPanel_.IsVisible() && !assemblyPanel_.IsVisible() && !handGripPanel_.IsVisible() &&
            session_->Selection().HasSelection()) {
            const float x=viewportBounds_.x+16,y=viewportBounds_.y+54;
            const bool group=session_->Selection().Entities().size()==1 &&
                bridge::IsSceneAssembly(session_->Scenes().GetScene(),session_->Selection().SelectedEntity());
            const char* labels[]={"Group","Edit Pieces","Save Prefab","Unpack"};
            if(editingAssembly_!=wi::ecs::INVALID_ENTITY)labels[1]="Finish Editing";
            const bool enabled[]={session_->Selection().Entities().size()>1,group||editingAssembly_!=wi::ecs::INVALID_ENTITY,true,group};
            for(int i=0;i<4;++i) {
                wi::image::Params bg;bg.pos={x+i*130.f,y,0};bg.siz={122,30};
                bg.color=enabled[i]?wi::Color(48,65,65,245):wi::Color(35,38,40,220);
                bg.blendFlag=wi::enums::BLENDMODE_ALPHA;wi::image::Draw(nullptr,bg,cmd);
                wi::font::Params text;text.posX=x+i*130.f+12;text.posY=y+8;text.size=12;
                text.color=enabled[i]?wi::Color(205,240,235,255):wi::Color(100,108,110,255);
                wi::font::Draw(labels[i],text,cmd);
            }
        }
        if(showSceneSelectionTools && session_ && !projectHubVisible_ && !environmentWorkspaceActive_ && !terrainWorkspaceActive_ && !renderWorkspaceActive_ &&
            !modelImportPanel_.IsVisible() && !assemblyPanel_.IsVisible() && !handGripPanel_.IsVisible() &&
            editingAssembly_==wi::ecs::INVALID_ENTITY) {
            wi::font::Params help;help.posX=viewportBounds_.x+16;
            help.posY=viewportBounds_.y+(session_->Selection().HasSelection()?94.f:54.f);
            help.size=12;help.color=wi::Color(170,190,190,255);
            wi::font::Draw("Shift+click: toggle selection  |  Drag empty space: box select",help,cmd);
        }
        if(selectionGesture_ && selectionBox_) {
            const float x=std::min(selectionGestureStart_.x,selectionGestureEnd_.x);
            const float y=std::min(selectionGestureStart_.y,selectionGestureEnd_.y);
            const float w=std::abs(selectionGestureStart_.x-selectionGestureEnd_.x);
            const float h=std::abs(selectionGestureStart_.y-selectionGestureEnd_.y);
            auto rect=[&](float px,float py,float sx,float sy,wi::Color color) {
                wi::image::Params p;p.pos={px,py,0};p.siz={sx,sy};p.color=color;
                p.blendFlag=wi::enums::BLENDMODE_ALPHA;wi::image::Draw(nullptr,p,cmd);
            };
            rect(x,y,w,h,wi::Color(70,210,190,30));
            wi::font::Params hint;hint.posX=x;hint.posY=std::max(viewportBounds_.y+8,y-22);
            hint.size=12;hint.color=wi::Color(190,250,235,255);
            const bool enclosed=selectionGestureEnd_.x>=selectionGestureStart_.x;
            const std::string mode=selectionGestureAdd_?"ADD: ":"SELECT: ";
            wi::font::Draw(mode+(enclosed?"fully enclosed objects":"intersecting objects")+"  |  Esc: cancel",hint,cmd);
            const wi::Color edge(100,230,210,230);
            rect(x,y,w,1,edge);rect(x,y+h,w,1,edge);rect(x,y,1,h,edge);rect(x+w,y,1,h,edge);
        }
        if(showSceneSelectionTools && editingAssembly_!=wi::ecs::INVALID_ENTITY && session_ &&
            editingSceneRevision_==session_->Scenes().Revision() &&
            session_->Scenes().GetScene().transforms.Contains(editingAssembly_)) {
            auto* n=session_->Scenes().GetScene().names.GetComponent(editingAssembly_);
            wi::font::Params p;p.posX=viewportBounds_.x+16;p.posY=viewportBounds_.y+94;
            p.size=14;p.color=wi::Color(140,240,220,255);
            wi::font::Draw("EDITING PIECES: "+(n?n->name:std::string("Group"))+"   |   Esc: Finish editing",p,cmd);
        }
    }

    void StudioRenderPath::CreateScenePrefabSavePanel()
    {
        scenePrefabSavePanel_.Create("Save Prefab");
        scenePrefabSavePanel_.SetSize({440,210});
        scenePrefabName_.Create("Prefab Name");scenePrefabName_.SetDescription("Name: ");
        scenePrefabName_.SetPos({80,50});scenePrefabName_.SetSize({325,30});
        scenePrefabName_.SetCancelInputEnabled(false);
        scenePrefabName_.OnInputAccepted([this](const wi::gui::EventArgs&){CommitScenePrefabSave();});
        scenePrefabSavePanel_.AddWidget(&scenePrefabName_);
        scenePrefabHelp_.Create("Prefab Destination");scenePrefabHelp_.SetText("Includes components and behaviours. Saved in Content/Prefabs.");
        scenePrefabHelp_.SetPos({18,90});scenePrefabHelp_.SetSize({400,50});
        scenePrefabHelp_.font.params.size=12;scenePrefabHelp_.SetFitTextEnabled(true);
        scenePrefabSavePanel_.AddWidget(&scenePrefabHelp_);
        scenePrefabSaveButton_.Create("Save Prefab");scenePrefabSaveButton_.SetText("SAVE PREFAB");
        scenePrefabSaveButton_.SetPos({140,148});scenePrefabSaveButton_.SetSize({130,30});
        scenePrefabSaveButton_.OnClick([this](const wi::gui::EventArgs&){CommitScenePrefabSave();});
        scenePrefabSavePanel_.AddWidget(&scenePrefabSaveButton_);
        scenePrefabCancelButton_.Create("Cancel Prefab Save");scenePrefabCancelButton_.SetText("CANCEL");
        scenePrefabCancelButton_.SetPos({282,148});scenePrefabCancelButton_.SetSize({120,30});
        scenePrefabCancelButton_.OnClick([this](const wi::gui::EventArgs&){scenePrefabSavePanel_.SetVisible(false);});
        scenePrefabSavePanel_.AddWidget(&scenePrefabCancelButton_);
        GetGUI().AddWidget(&scenePrefabSavePanel_);scenePrefabSavePanel_.SetVisible(false);
    }

    void StudioRenderPath::SaveAssemblyPrefabDialog()
    {
        if(!session_ || !session_->Projects().HasProject()) {
            studioChrome_.SetStatusText("Open a project before saving a prefab");return;
        }
        scenePrefabSaveRevision_=session_->Scenes().Revision();
        const auto target=editingAssembly_!=wi::ecs::INVALID_ENTITY &&
            editingSceneRevision_==session_->Scenes().Revision()?editingAssembly_:session_->Selection().SelectedEntity();
        scenePrefabSaveSelection_=editingAssembly_!=wi::ecs::INVALID_ENTITY?
            std::vector<wi::ecs::Entity>{target}:session_->Selection().Entities();
        auto* name=session_->Scenes().GetScene().names.GetComponent(target);
        scenePrefabName_.SetValue(name?name->name:"New Prefab");
        scenePrefabHelp_.SetText("Includes components and behaviours. Saved in Content/Prefabs.");
        scenePrefabSavePanel_.SetPos({std::max(0.f,(GetLogicalWidth()-440)*.5f),std::max(0.f,(GetLogicalHeight()-210)*.5f)});
        scenePrefabSavePanel_.SetVisible(true);scenePrefabSaving_=false;
    }

    void StudioRenderPath::CommitScenePrefabSave()
    {
        if(scenePrefabSaving_||!scenePrefabSavePanel_.IsVisible())return;
        scenePrefabSaving_=true;
        const auto name=scenePrefabName_.GetText();
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,[this,name](std::uint64_t) {
            scenePrefabSaving_=false;
            if(!session_||scenePrefabSaveRevision_!=session_->Scenes().Revision()||!session_->Projects().HasProject()) {
                scenePrefabHelp_.SetText("The scene changed. Close this window and select the pieces again.");return;
            }
            const auto& project=session_->Projects().CurrentProject();bridge::StableId asset;std::string error;
            const bridge::ScriptDocument* scripts=nullptr;
            if(!session_->Scenes().CurrentPath().empty()) {
                if(!session_->Scripts().EnsureCurrent(error)) {
                    scenePrefabHelp_.SetText("Could not read the selected objects' scripts: "+error);return;
                }
                scripts=session_->Scripts().Document();
            }
            // The selection stencil is an editor preview, not prefab content.
            // Restore the authored values before serializing, just as Scene Save does.
            ClearSelectionOutline();
            const bool saved=bridge::SaveSceneAssemblyPrefab(project.rootPath,project.projectId,session_->Scenes().GetScene(),
                scenePrefabSaveSelection_,name,asset,error,scripts);
            SyncSelectionOutline();
            if(saved) {
                scenePrefabSavePanel_.SetVisible(false);
                // A successful save is an explicit content lifecycle change.
                // Refresh the folder inventory before revealing a newly created Prefabs folder.
                assetBrowserCurrentFolder_="Content/Prefabs";
                RefreshAssetBrowser();
                bridge::AssetCatalogue catalogue;std::string revealError;
                studioChrome_.SetActiveBottomTab(0,true);
                if(!bridge::CreatorAssetWorkflowService().BuildCatalogueSnapshot(project.rootPath,project.projectId,catalogue,revealError) ||
                    !studioChrome_.RevealCreatorAsset(asset,"Content/Prefabs/"+name+".rasset",project.projectId,std::move(catalogue),revealError))
                    studioChrome_.SetStatusText("Prefab saved; browser reveal failed: "+revealError);
                else studioChrome_.SetStatusText("Prefab saved | Drag the selected card into the scene");
            } else scenePrefabHelp_.SetText(error);
        });
    }

    void StudioRenderPath::RunAssemblyAction(EditorAction action)
    {
        if(!session_)return;
        const auto revision=session_->Scenes().Revision();
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this,action,revision](std::uint64_t) {
            if(!session_ || revision!=session_->Scenes().Revision() || testLevelRuntime_.IsActive())return;
            auto& scene=session_->Scenes().GetScene();
            auto selected=session_->Selection().SelectedEntity();
            if(action==EditorAction::UnpackGroup && session_->Selection().Entities().size()!=1) {
                studioChrome_.SetStatusText("Select one group or prefab to unpack.");
                return;
            }
            if(action==EditorAction::EditGroupPieces && session_->Selection().Entities().size()!=1) {
                studioChrome_.SetStatusText("Select one group or prefab to edit its pieces.");
                return;
            }
            ClearSelectionOutline();
            if(action==EditorAction::GroupSelection) {
                auto command=std::make_unique<bridge::SceneAssemblyCommand>(scene,session_->Selection().Entities(),"Group");
                auto* result=command.get();
                if(session_->Commands().Execute(std::make_unique<bridge::SelectionHistoryCommand>(
                    session_->Selection(),std::move(command),[result]{return std::vector<wi::ecs::Entity>{result->Root()};}))) {
                    session_->Selection().Select(result->Root());editingAssembly_=wi::ecs::INVALID_ENTITY;
                    studioChrome_.SetStatusText("Group created | Edit > Edit Pieces to change a component");
                } else studioChrome_.SetStatusText("Select at least two separate pieces to group");
            } else if(action==EditorAction::EditGroupPieces) {
                if(session_->Selection().Entities().size()==1 && bridge::IsSceneAssembly(scene,selected)) {
                    editingAssembly_=selected;editingSceneRevision_=revision;
                    studioChrome_.SetStatusText("Editing pieces | Click a piece or select it in the hierarchy | Esc to finish");
                } else studioChrome_.SetStatusText("Select one group or prefab first");
            } else if(action==EditorAction::FinishGroupEdit) {
                if(editingSceneRevision_==revision && scene.transforms.Contains(editingAssembly_))
                    session_->Selection().Select(editingAssembly_);
                editingAssembly_=wi::ecs::INVALID_ENTITY;
            } else if(action==EditorAction::UnpackGroup) {
                bridge::ScriptDocument* scripts=nullptr;
                if(!session_->Scenes().CurrentPath().empty()) {
                    std::string error;
                    if(!session_->Scripts().EnsureCurrent(error)) {
                        SyncSelectionOutline();studioChrome_.SetStatusText("UNPACK NOT APPLIED // "+error);return;
                    }
                    scripts=session_->Scripts().Document();
                }
                const auto owner=bridge::PersistentEntityId(scene,selected);
                const bool keepRoot=scripts&&std::any_of(scripts->attachments.begin(),scripts->attachments.end(),[&](const auto& row) {
                    return row.scope==bridge::ScriptScope::Entity&&row.ownerEntityId==owner;
                });
                auto command=std::make_unique<bridge::SceneAssemblyCommand>(scene,selected,keepRoot);
                auto* result=command.get();
                if(session_->Commands().Execute(std::make_unique<bridge::SelectionHistoryCommand>(
                    session_->Selection(),std::move(command),[result]{return result->Pieces();}))) {
                    session_->Selection().Set(result->Pieces());editingAssembly_=wi::ecs::INVALID_ENTITY;
                    studioChrome_.SetStatusText("Unpacked "+std::to_string(result->Pieces().size())+" objects | Behaviours retained | Undo restores the group");
                } else studioChrome_.SetStatusText("Select a group or prefab to unpack");
            } else if(action==EditorAction::SaveGroupPrefab) {
                SaveAssemblyPrefabDialog();
            }
            SyncGizmoSelection();RefreshHierarchy();RefreshInspector();RefreshStatus();
        });
    }

    void StudioRenderPath::RefreshProjectHub()
    {
        if (!session_) return;
        const auto& projects = session_->Projects().RecentProjects();
        if (projects.empty()) selectedRecentProject_ = -1;
        else if (selectedRecentProject_ < 0 || static_cast<std::size_t>(selectedRecentProject_) >= projects.size())
            selectedRecentProject_ = 0;

        for (auto& button : recentProjectButtons_) button.SetVisible(false);
        launchProjectButton_.SetEnabled(selectedRecentProject_ >= 0);
        continueProjectButton_.SetVisible(false);

        std::vector<RenegadeProjectHub::ProjectEntry> entries;
        entries.reserve(projects.size());
        for (const auto& recent : projects)
        {
            RenegadeProjectHub::ProjectEntry entry;
            entry.name = recent.name;
            entry.descriptorPath = recent.descriptorPath;
            bridge::ProjectMetadata meta;
            std::string error;
            entry.descriptorValid = session_->Projects().InspectProject(recent.descriptorPath, meta, error);
            if (entry.descriptorValid)
            {
                if (!meta.name.empty()) entry.name = meta.name;
                entry.rootPath = meta.rootPath;
                entry.startupScene = meta.startupScene;
                entry.startupFlow = meta.startupFlow;
                entry.formatVersion = meta.formatVersion;
            }
            entries.push_back(std::move(entry));
        }
        projectHubChrome_.SetProjects(std::move(entries), selectedRecentProject_);
        if (session_->Projects().HasProject())
            projectHubChrome_.SetCurrentProject(session_->Projects().CurrentProject().name, true);
        else
            projectHubChrome_.SetCurrentProject({}, false);
    }

    void StudioRenderPath::ApplySelectedTransformValue(
        const TransformTool tool,
        const int axis,
        const float value)
    {
        if (environmentWorkspaceActive_ || session_ == nullptr ||
            !session_->Selection().HasSelection())
        {
            return;
        }

        if(session_->Selection().Entities().size()>1) {
            auto& scene=session_->Scenes().GetScene();
            const auto operation=tool==TransformTool::Translate?bridge::SelectionTransformOperation::Position:
                tool==TransformTool::Rotate?bridge::SelectionTransformOperation::RotateDegrees:bridge::SelectionTransformOperation::ScaleFactor;
            std::string error;
            auto command=bridge::CreateSelectionTransformCommand(scene,session_->Selection().Entities(),operation,axis,value,error);
            if(command)session_->Commands().Execute(std::move(command));
            SyncGizmoSelection();RefreshInspector();RefreshStatus();
            if(!error.empty())studioChrome_.SetStatusText(error);
            return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        auto* transform =
            session_->Scenes().GetScene().transforms.GetComponent(entity);
        if (transform == nullptr)
        {
            return;
        }

        auto next = bridge::CaptureTransform(*transform);
        if (tool == TransformTool::Translate)
        {
            if (axis == 0)
            {
                next.translation.x = value;
            }
            else if (axis == 1)
            {
                next.translation.y = value;
            }
            else
            {
                next.translation.z = value;
            }
        }
        else if (tool == TransformTool::Rotate)
        {
            auto rotation =
                wi::math::QuaternionToRollPitchYaw(transform->rotation_local);
            const float radians = value / 180.0f * XM_PI;
            if (axis == 0)
            {
                rotation.x = radians;
            }
            else if (axis == 1)
            {
                rotation.y = radians;
            }
            else
            {
                rotation.z = radians;
            }
            XMStoreFloat4(
                &next.rotation,
                XMQuaternionNormalize(
                    XMQuaternionRotationRollPitchYaw(
                        rotation.x,
                        rotation.y,
                        rotation.z)));
        }
        else
        {
            if (axis == 0)
            {
                next.scale.x = value;
            }
            else if (axis == 1)
            {
                next.scale.y = value;
            }
            else
            {
                next.scale.z = value;
            }
        }

        if (bridge::RiverTransformNeedsTerrainTransaction(session_->Scenes().GetScene(),entity))
        {
            const auto before=bridge::CaptureTransform(*transform);
            const auto revision=session_->Scenes().Revision();
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this,entity,before,next,revision](std::uint64_t)
            {
                if (!session_ || testLevelRuntime_.IsActive() || revision!=session_->Scenes().Revision()) return;
                if (!session_->Commands().Execute(std::make_unique<bridge::SetWatercourseTransformCommand>(
                    session_->Scenes().GetScene(),entity,before,next)))
                    studioChrome_.SetStatusText("TRANSFORM NOT APPLIED // Linked terrain limits or conflicting edits");
                SyncGizmoSelection();RefreshInspector();RefreshStatus();
            });
        }
        else
            session_->Commands().Execute(std::make_unique<bridge::SetTransformCommand>(
                session_->Scenes().GetScene(),entity,next));
        SetTransformTool(tool);
        RefreshInspector();
        RefreshStatus();
    }

    bool StudioRenderPath::CommitSelectedWeather(
        const bridge::WeatherState& weather)
    {
        if (weatherTransition_.IsActive()) CancelWeatherPresetTransition();
        if (session_ == nullptr)
        {
            return false;
        }

        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetWeatherCommand>(
                session_->Scenes().GetScene(),
                entity,
                weather));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::SetWeatherFieldValue(
        bridge::WeatherState& weather,
        const WeatherField field,
        const float value) noexcept
    {
        switch (field)
        {
        case WeatherField::SkyExposure:
            weather.skyExposure = std::clamp(value, 0.0f, 8.0f);
            break;
        case WeatherField::Stars:
            weather.stars = std::clamp(value, 0.0f, 1.0f);
            break;
        case WeatherField::AmbientIntensity:
            weather.ambientIntensity = std::clamp(value, 0.0f, 8.0f);
            break;
        case WeatherField::FogStart:
            weather.fogStart = std::clamp(value, 0.0f, 100000.0f);
            break;
        case WeatherField::FogDensity:
            weather.fogDensity = std::clamp(value, 0.0f, 1.0f);
            break;
        case WeatherField::FogHeightStart:
            weather.fogHeightStart =
                std::clamp(value, -100000.0f, 100000.0f);
            break;
        case WeatherField::FogHeightEnd:
            weather.fogHeightEnd =
                std::clamp(value, -100000.0f, 100000.0f);
            break;
        case WeatherField::CloudCoverage:
            weather.cloudCoverage = std::clamp(value, 0.0f, 1.0f);
            break;
        case WeatherField::CloudMovementSpeed:
            weather.cloudMovementSpeed = std::clamp(value, 0.0f, 12.0f);
            break;
        case WeatherField::CloudStartHeight:
            weather.cloudStartHeight =
                std::clamp(value, 0.0f, 50000.0f);
            break;
        case WeatherField::CloudThickness:
            weather.cloudThickness =
                std::clamp(value, 1.0f, 50000.0f);
            break;
        }
    }

    void StudioRenderPath::BeginWeatherSlider(const WeatherField field)
    {
        weatherSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }
        weatherSliderActive_ = true;
        weatherSliderField_ = field;
        weatherSliderEntity_ = entity;
        weatherSliderBefore_ = bridge::CaptureWeather(*component);
        weatherSliderAfter_ = weatherSliderBefore_;
    }

    void StudioRenderPath::PreviewWeatherSlider(
        const WeatherField field,
        const float value)
    {
        if (!weatherSliderActive_ || weatherSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* component = scene.weathers.GetComponent(weatherSliderEntity_);
        if (component == nullptr)
        {
            weatherSliderActive_ = false;
            return;
        }
        weatherSliderAfter_ = weatherSliderBefore_;
        SetWeatherFieldValue(weatherSliderAfter_, field, value);
        bridge::ApplyWeather(*component, weatherSliderAfter_);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == weatherSliderEntity_)
        {
            scene.weather = *component;
        }
    }

    void StudioRenderPath::CommitWeatherSlider(
        const WeatherField field,
        const float value)
    {
        if (!weatherSliderActive_ || weatherSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* component = scene.weathers.GetComponent(weatherSliderEntity_);
        if (component == nullptr)
        {
            weatherSliderActive_ = false;
            return;
        }

        SetWeatherFieldValue(weatherSliderAfter_, field, value);
        bridge::ApplyWeather(*component, weatherSliderBefore_);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == weatherSliderEntity_)
        {
            scene.weather = *component;
        }
        session_->Commands().Execute(
            std::make_unique<bridge::SetWeatherCommand>(
                scene,
                weatherSliderEntity_,
                weatherSliderBefore_,
                weatherSliderAfter_));
        weatherSliderActive_ = false;
        weatherSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplySelectedWeatherToggle(
        const WeatherToggle toggle,
        const bool value)
    {
        if (session_ == nullptr)
        {
            return;
        }

        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }

        auto next = bridge::CaptureWeather(*component);
        switch (toggle)
        {
        case WeatherToggle::AerialPerspective:
            next.aerialPerspective = value;
            break;
        case WeatherToggle::HeightFog:
            next.heightFog = value;
            break;
        case WeatherToggle::CloudsCastShadow:
            next.cloudsCastShadow = value;
            break;
        }
        CommitSelectedWeather(next);
    }

    void StudioRenderPath::ApplySelectedSkyMode(
        const bridge::WeatherState::SkyMode mode)
    {
        if (session_ == nullptr)
        {
            return;
        }

        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }

        auto next = bridge::CaptureWeather(*component);
        next.skyMode = mode;
        CommitSelectedWeather(next);
    }

    void StudioRenderPath::StartWeatherPresetTransition()
    {
        if (session_ == nullptr || selectedWeatherPreset_ < 1 ||
            selectedWeatherPreset_ > 4 || projectHubVisible_ ||
            sceneOpenInProgress_ || testLevelRuntime_.IsActive())
            return;
        if (weatherTransitionDurationSeconds_ <= 0.0f)
        {
            ApplyWeatherPreset(selectedWeatherPreset_);
            return;
        }
        const auto entity = EditableWeatherEntity();
        auto& scene = session_->Scenes().GetScene();
        auto* component = scene.weathers.GetComponent(entity);
        if (component == nullptr) return;
        const auto current = bridge::CaptureWeather(*component);
        if (!weatherTransition_.IsActive() ||
            entity != weatherTransitionEntity_ ||
            weatherTransitionSceneRevision_ != session_->Scenes().Revision())
            weatherTransitionBefore_ = current;

        // Retarget a running blend from the CURRENT interpolated weather,
        // retaining the original scene state as the single Undo baseline.
        const auto target = bridge::MakeWeatherPreset(
            current, static_cast<bridge::WeatherPreset>(selectedWeatherPreset_ - 1));
        if (!weatherTransition_.Start(current, target, weatherTransitionDurationSeconds_))
            return;
        weatherTransitionEntity_ = entity;
        weatherTransitionSceneRevision_ = session_->Scenes().Revision();
        weatherCancelTransitionButton_.SetEnabled(true);
        weatherStartTransitionButton_.SetText("BLENDING // 0%");
    }

    void StudioRenderPath::TickWeatherPresetTransition(const float deltaSeconds)
    {
        if (!weatherTransition_.IsActive() || session_ == nullptr ||
            projectHubVisible_ || sceneOpenInProgress_ || testLevelRuntime_.IsActive())
            return;
        if (weatherTransitionSceneRevision_ != session_->Scenes().Revision())
        {
            // A loaded different level must never receive the old transition.
            weatherTransition_.Cancel();
            weatherTransitionEntity_ = wi::ecs::INVALID_ENTITY;
            weatherStartTransitionButton_.SetText("BLEND TO PRESET");
            weatherCancelTransitionButton_.SetEnabled(false);
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* component = scene.weathers.GetComponent(weatherTransitionEntity_);
        if (component == nullptr)
        {
            weatherTransition_.Cancel();
            weatherTransitionEntity_ = wi::ecs::INVALID_ENTITY;
            return;
        }
        weatherTransition_.Advance(deltaSeconds);
        const auto frameState = weatherTransition_.Current();
        bridge::ApplyWeather(*component, frameState);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == weatherTransitionEntity_)
            scene.weather = *component;
        const auto progress = static_cast<int>(std::round(
            weatherTransition_.Progress() * 100.0f));
        if (weatherTransition_.IsActive())
        {
            weatherStartTransitionButton_.SetText(
                "BLENDING // " + std::to_string(progress) + "%");
            return;
        }
        // One Undo/Redo command at completion; no commands while previewing.
        bridge::ApplyWeather(*component, weatherTransitionBefore_);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == weatherTransitionEntity_)
            scene.weather = *component;
        session_->Commands().Execute(std::make_unique<bridge::SetWeatherCommand>(
            scene, weatherTransitionEntity_,
            weatherTransitionBefore_, weatherTransition_.Target()));
        weatherTransitionEntity_ = wi::ecs::INVALID_ENTITY;
        weatherStartTransitionButton_.SetText("BLEND TO PRESET");
        weatherCancelTransitionButton_.SetEnabled(false);
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CancelWeatherPresetTransition()
    {
        if (!weatherTransition_.IsActive() || session_ == nullptr)
            return;
        auto& scene = session_->Scenes().GetScene();
        if (weatherTransitionSceneRevision_ == session_->Scenes().Revision())
        {
            auto* component = scene.weathers.GetComponent(weatherTransitionEntity_);
            if (component != nullptr)
            {
                bridge::ApplyWeather(*component, weatherTransitionBefore_);
                if (scene.weathers.GetCount() > 0 &&
                    scene.weathers.GetEntity(0) == weatherTransitionEntity_)
                    scene.weather = *component;
            }
        }
        weatherTransition_.Cancel();
        weatherTransitionEntity_ = wi::ecs::INVALID_ENTITY;
        weatherStartTransitionButton_.SetText("BLEND TO PRESET");
        weatherCancelTransitionButton_.SetEnabled(false);
        RefreshInspector();
    }

    void StudioRenderPath::ApplyWeatherPreset(const int preset)
    {
        if (weatherTransition_.IsActive()) CancelWeatherPresetTransition();
        if (session_ == nullptr)
        {
            return;
        }

        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }

        const auto current = bridge::CaptureWeather(*component);
        bridge::WeatherPreset selectedPreset;
        switch (preset)
        {
        case 1:
            selectedPreset = bridge::WeatherPreset::Clear;
            break;
        case 2:
            selectedPreset = bridge::WeatherPreset::Scattered;
            break;
        case 3:
            selectedPreset = bridge::WeatherPreset::Overcast;
            break;
        case 4:
            selectedPreset = bridge::WeatherPreset::Storm;
            break;
        default:
            return;
        }
        CommitSelectedWeather(
            bridge::MakeWeatherPreset(current, selectedPreset));
    }

    bool StudioRenderPath::CommitPrecipitation(
        const bridge::PrecipitationState& precipitation)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetPrecipitationCommand>(
                session_->Scenes().GetScene(),
                entity,
                precipitation));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplyPrecipitationMode(
        const bridge::PrecipitationMode mode)
    {
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }
        CommitPrecipitation(bridge::MakePrecipitationProfile(
            bridge::CapturePrecipitation(*component),
            mode));
    }

    void StudioRenderPath::SetPrecipitationFieldValue(
        bridge::PrecipitationState& precipitation,
        const PrecipitationField field,
        const float value) noexcept
    {
        switch (field)
        {
        case PrecipitationField::Intensity:
            precipitation.intensity = std::clamp(value, 0.0f, 1.0f);
            break;
        case PrecipitationField::FallSpeed:
            precipitation.fallSpeed = std::clamp(value, 0.01f, 2.0f);
            break;
        case PrecipitationField::ParticleScale:
            precipitation.particleScale =
                std::clamp(value, 0.005f, 0.1f);
            break;
        case PrecipitationField::WindAzimuth:
            precipitation.windAzimuthDegrees =
                std::clamp(value, -180.0f, 180.0f);
            break;
        case PrecipitationField::WindSpeed:
            precipitation.windSpeed = std::clamp(value, 0.0f, 50.0f);
            break;
        case PrecipitationField::Turbulence:
            precipitation.turbulence = std::clamp(value, 0.0f, 20.0f);
            break;
        }
    }

    void StudioRenderPath::BeginPrecipitationSlider(
        const PrecipitationField field)
    {
        precipitationSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* component =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (component == nullptr)
        {
            return;
        }
        precipitationSliderActive_ = true;
        precipitationSliderField_ = field;
        precipitationSliderEntity_ = entity;
        precipitationSliderBefore_ =
            bridge::CapturePrecipitation(*component);
        precipitationSliderAfter_ = precipitationSliderBefore_;
    }

    void StudioRenderPath::PreviewPrecipitationSlider(
        const PrecipitationField field,
        const float value)
    {
        if (!precipitationSliderActive_ ||
            precipitationSliderField_ != field || session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* component =
            scene.weathers.GetComponent(precipitationSliderEntity_);
        if (component == nullptr)
        {
            precipitationSliderActive_ = false;
            return;
        }
        precipitationSliderAfter_ = precipitationSliderBefore_;
        SetPrecipitationFieldValue(precipitationSliderAfter_, field, value);
        bridge::ApplyPrecipitation(*component, precipitationSliderAfter_);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == precipitationSliderEntity_)
        {
            scene.weather = *component;
        }
    }

    void StudioRenderPath::CommitPrecipitationSlider(
        const PrecipitationField field,
        const float value)
    {
        if (!precipitationSliderActive_ ||
            precipitationSliderField_ != field || session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* component =
            scene.weathers.GetComponent(precipitationSliderEntity_);
        if (component == nullptr)
        {
            precipitationSliderActive_ = false;
            return;
        }
        SetPrecipitationFieldValue(precipitationSliderAfter_, field, value);
        bridge::ApplyPrecipitation(*component, precipitationSliderBefore_);
        if (scene.weathers.GetCount() > 0 &&
            scene.weathers.GetEntity(0) == precipitationSliderEntity_)
        {
            scene.weather = *component;
        }
        session_->Commands().Execute(
            std::make_unique<bridge::SetPrecipitationCommand>(
                scene,
                precipitationSliderEntity_,
                precipitationSliderBefore_,
                precipitationSliderAfter_));
        precipitationSliderActive_ = false;
        precipitationSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    bool StudioRenderPath::CommitSun(const bridge::SunState& sun)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetSunCommand>(
                session_->Scenes().GetScene(),
                entity,
                sun));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplySunPreset(const bridge::SunPreset preset)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto current = bridge::CaptureSun(
            session_->Scenes().GetScene(),
            entity);
        CommitSun(bridge::MakeSunPreset(current, preset));
    }

    void StudioRenderPath::SetSunFieldValue(
        bridge::SunState& sun,
        const SunField field,
        const float value) noexcept
    {
        switch (field)
        {
        case SunField::Time:
            bridge::SetSunTime(sun, value);
            break;
        case SunField::Azimuth:
            bridge::SetSunAzimuth(sun, value);
            break;
        case SunField::Elevation:
            bridge::SetSunElevation(sun, value);
            break;
        }
    }

    void StudioRenderPath::BeginSunSlider(const SunField field)
    {
        StopSunPreview(true);
        sunSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return;
        }
        sunSliderActive_ = true;
        sunSliderField_ = field;
        sunSliderBefore_ = bridge::CaptureSun(
            session_->Scenes().GetScene(),
            entity);
        sunSliderAfter_ = sunSliderBefore_;
    }

    void StudioRenderPath::PreviewSunSlider(
        const SunField field,
        const float value)
    {
        if (!sunSliderActive_ || sunSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        sunSliderAfter_ = sunSliderBefore_;
        SetSunFieldValue(sunSliderAfter_, field, value);
        bridge::ApplySun(
            session_->Scenes().GetScene(),
            EditableWeatherEntity(),
            sunSliderAfter_);
    }

    void StudioRenderPath::CommitSunSlider(
        const SunField field,
        const float value)
    {
        if (!sunSliderActive_ || sunSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        SetSunFieldValue(sunSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        const auto entity = EditableWeatherEntity();
        bridge::ApplySun(scene, entity, sunSliderBefore_);
        session_->Commands().Execute(
            std::make_unique<bridge::SetSunCommand>(
                scene,
                entity,
                sunSliderBefore_,
                sunSliderAfter_));
        sunSliderActive_ = false;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::StartSunPreview()
    {
        if (sunPreviewPlaying_ || session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return;
        }
        sunPreviewBefore_ = bridge::CaptureSun(
            session_->Scenes().GetScene(),
            entity);
        sunPreviewCurrent_ = sunPreviewBefore_;
        sunPreviewPlaying_ = true;
        sunPlayButton_.SetEnabled(false);
        sunPauseButton_.SetEnabled(true);
    }

    void StudioRenderPath::StopSunPreview(const bool commit)
    {
        if (!sunPreviewPlaying_ || session_ == nullptr)
        {
            return;
        }
        sunPreviewPlaying_ = false;
        auto& scene = session_->Scenes().GetScene();
        const auto entity = EditableWeatherEntity();
        bridge::ApplySun(scene, entity, sunPreviewBefore_);
        if (commit)
        {
            session_->Commands().Execute(
                std::make_unique<bridge::SetSunCommand>(
                    scene,
                    entity,
                    sunPreviewBefore_,
                    sunPreviewCurrent_));
        }
        sunPlayButton_.SetEnabled(true);
        sunPauseButton_.SetEnabled(false);
        RefreshInspector();
        RefreshStatus();
    }

    bool StudioRenderPath::CommitOcean(const bridge::OceanState& ocean)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        const auto entity = EditableWeatherEntity();
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetOceanCommand>(
                session_->Scenes().GetScene(),
                entity,
                ocean));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplyOceanEnabled(const bool enabled)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* weather =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (weather == nullptr)
        {
            return;
        }
        auto ocean = bridge::CaptureOcean(*weather);
        ocean.enabled = enabled;
        CommitOcean(ocean);
    }

    void StudioRenderPath::ApplyOceanResolution(const int dimension)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* weather =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (weather == nullptr)
        {
            return;
        }
        auto ocean = bridge::CaptureOcean(*weather);
        ocean.displacementMapDimension = dimension;
        CommitOcean(ocean);
    }

    void StudioRenderPath::ApplyOceanPreset(const bridge::OceanPreset preset)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* weather =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (weather == nullptr)
        {
            return;
        }
        CommitOcean(bridge::MakeOceanPreset(
            bridge::CaptureOcean(*weather),
            preset));
    }

    void StudioRenderPath::SetOceanFieldValue(
        bridge::OceanState& ocean,
        const OceanField field,
        const float value) noexcept
    {
        switch (field)
        {
        case OceanField::PatchLength:
            ocean.patchLength = std::clamp(value, 1.0f, 2000.0f);
            break;
        case OceanField::TimeScale:
            ocean.timeScale = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::WaveAmplitude:
            ocean.waveAmplitude = std::clamp(value, 0.0f, 2000.0f);
            break;
        case OceanField::WindAzimuth:
            ocean.windAzimuthDegrees =
                std::clamp(value, -180.0f, 180.0f);
            break;
        case OceanField::WindSpeed:
            ocean.windSpeed = std::clamp(value, 0.0f, 2000.0f);
            break;
        case OceanField::WindDependency:
            ocean.windDependency = std::clamp(value, 0.0f, 1.0f);
            break;
        case OceanField::ChoppyScale:
            ocean.choppyScale = std::clamp(value, 0.0f, 10.0f);
            break;
        case OceanField::WaterRed:
            ocean.waterColor.x = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::WaterGreen:
            ocean.waterColor.y = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::WaterBlue:
            ocean.waterColor.z = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::WaterOpacity:
            ocean.waterColor.w = std::clamp(value, 0.0f, 1.0f);
            break;
        case OceanField::ExtinctionRed:
            ocean.extinctionColor.x = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::ExtinctionGreen:
            ocean.extinctionColor.y = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::ExtinctionBlue:
            ocean.extinctionColor.z = std::clamp(value, 0.0f, 4.0f);
            break;
        case OceanField::WaterHeight:
            ocean.waterHeight = std::clamp(value, -1000.0f, 1000.0f);
            break;
        case OceanField::SurfaceDetail:
            ocean.surfaceDetail = static_cast<std::uint32_t>(
                std::clamp(std::lround(value), 1l, 10l));
            break;
        case OceanField::DisplacementTolerance:
            ocean.surfaceDisplacementTolerance =
                std::clamp(value, 1.0f, 10.0f);
            break;
        }
    }

    void StudioRenderPath::BeginOceanSlider(const OceanField field)
    {
        StopSunPreview(true);
        oceanSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = EditableWeatherEntity();
        const auto* weather =
            session_->Scenes().GetScene().weathers.GetComponent(entity);
        if (weather == nullptr)
        {
            return;
        }
        oceanSliderActive_ = true;
        oceanSliderField_ = field;
        oceanSliderEntity_ = entity;
        oceanSliderBefore_ = bridge::CaptureOcean(*weather);
        oceanSliderAfter_ = oceanSliderBefore_;
    }

    void StudioRenderPath::PreviewOceanSlider(
        const OceanField field,
        const float value)
    {
        if (!oceanSliderActive_ || oceanSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        oceanSliderAfter_ = oceanSliderBefore_;
        SetOceanFieldValue(oceanSliderAfter_, field, value);
        bridge::ApplyOcean(
            session_->Scenes().GetScene(),
            oceanSliderEntity_,
            oceanSliderAfter_);
    }

    void StudioRenderPath::CommitOceanSlider(
        const OceanField field,
        const float value)
    {
        if (!oceanSliderActive_ || oceanSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        SetOceanFieldValue(oceanSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        bridge::ApplyOcean(scene, oceanSliderEntity_, oceanSliderBefore_);
        session_->Commands().Execute(
            std::make_unique<bridge::SetOceanCommand>(
                scene,
                oceanSliderEntity_,
                oceanSliderBefore_,
                oceanSliderAfter_));
        oceanSliderActive_ = false;
        oceanSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CommitSelectedSceneName(const std::string& name)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        const auto target = bridge::ResolveSceneComponentAuthoringRoot(scene, selected);
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetSceneNameCommand>(scene, selected, name));
        if (changed && target != wi::ecs::INVALID_ENTITY)
            session_->Selection().Select(target);
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplySelectedLayerBit(
        const std::uint32_t bit,
        const bool enabled)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetSceneLayerBitCommand>(
                scene, selected, bit, enabled));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplySelectedLayerMask(const std::uint32_t mask)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetSceneLayerMaskCommand>(
                scene, selected, mask));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplySelectedMetadataPreset(
        const wi::scene::MetadataComponent::Preset preset)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetMetadataPresetCommand>(
                scene, selected, preset));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplySelectedObjectParticipation(
        const bridge::ObjectParticipationProperty property,
        const bool value)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto selected = session_->Selection().SelectedEntity();
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetObjectParticipationCommand>(
                scene, selected, property, value));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CommitSelectedPlayerField(
        const PlayerField field,
        const float value)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto entity = session_->Selection().SelectedEntity();
        if (!bridge::IsPlayerStart(scene, entity))
            return;

        auto settings = bridge::CapturePlayerControllerSettings(scene, entity);
        switch (field)
        {
        case PlayerField::CapsuleRadius:
            settings.capsuleRadius = value;
            break;
        case PlayerField::CapsuleTotalHeight:
            settings.capsuleHeight = std::max(
                0.01f, (value - settings.capsuleRadius * 2.0f) * 0.5f);
            break;
        case PlayerField::EyeHeight:
            settings.eyeHeight = value;
            break;
        case PlayerField::WalkSpeed:
            settings.walkSpeed = value;
            break;
        case PlayerField::SprintSpeed:
            settings.sprintSpeed = value;
            break;
        case PlayerField::JumpSpeed:
            settings.jumpSpeed = value;
            break;
        case PlayerField::LookSensitivity:
            settings.lookSensitivity = value;
            break;
        case PlayerField::MaximumSlope:
            settings.maximumSlopeDegrees = value;
            break;
        case PlayerField::GravityFactor:
            settings.gravityFactor = value;
            break;
        case PlayerField::MinimumPitch:
            settings.minimumPitch = wi::math::DegreesToRadians(value);
            break;
        case PlayerField::MaximumPitch:
            settings.maximumPitch = wi::math::DegreesToRadians(value);
            break;
        }

        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetPlayerControllerSettingsCommand>(
                scene, entity, settings));
        RefreshInspector();
        RefreshStatus();
    }


    void StudioRenderPath::CommitSelectedPlayerArmsAsset(
        const std::size_t choiceIndex)
    {
        if (session_ == nullptr ||
            !session_->Selection().HasSelection() ||
            choiceIndex >= playerFirstPersonArmsChoices_.size())
        {
            return;
        }

        auto& scene = session_->Scenes().GetScene();
        const auto entity = session_->Selection().SelectedEntity();
        if (!bridge::IsPlayerStart(scene, entity))
            return;

        auto settings =
            bridge::CapturePlayerControllerSettings(scene, entity);
        settings.firstPersonArmsAssetId =
            playerFirstPersonArmsChoices_[choiceIndex];

        if (session_->Commands().Execute(
                std::make_unique<bridge::SetPlayerControllerSettingsCommand>(
                    scene, entity, settings)))
        {
            RefreshInspector();
            RefreshStatus();
        }
    }



    void StudioRenderPath::CreateHandGripEditor()
    {
        handGripPanel_.Create("Hand Grips", wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        handGripPanel_.SetShadowRadius(0);
        handGripPanel_.SetColor(HologramPanel, wi::gui::WIDGET_ID_WINDOW_BASE);
        handGripPanel_.SetSize(XMFLOAT2(560, 550));
        const auto label = [this](wi::gui::Label& widget, const char* name,
            const char* text, float y, float height)
        {
            widget.Create(name); widget.SetText(text);
            widget.font.params.size = 12;
            widget.font.params.color = HologramMuted;
            widget.font.params.h_align = wi::font::WIFALIGN_LEFT;
            widget.SetColor(wi::Color::Transparent());
            widget.SetPos(XMFLOAT2(20, y)); widget.SetSize(XMFLOAT2(520, height));
            handGripPanel_.AddWidget(&widget);
        };
        label(handGripTitle_, "Hand Grips Title", "HAND GRIPS // FIRST PERSON ARMS", 16, 24);
        label(handGripAsset_, "Hand Grips Asset", "", 43, 32);
        label(handGripPositionLabel_, "Grip Position Label", "POSITION // METRES RELATIVE TO BONE", 168, 20);
        label(handGripRotationLabel_, "Grip Rotation Label", "ROTATION // DEGREES RELATIVE TO BONE", 294, 20);
        label(handGripStatus_, "Hand Grips Status", "Shared arms asset. Save applies to all players using it.", 510, 30);
        handGripRole_.Create("Grip Role");
        handGripRole_.AddItem("PRIMARY HAND", 0);
        handGripRole_.AddItem("OFF HAND", 1);
        handGripRole_.AddItem("TWO HAND SUPPORT", 2);
        handGripRole_.SetPos(XMFLOAT2(20, 85)); handGripRole_.SetSize(XMFLOAT2(520, 28));
        handGripRole_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (handGripRefreshing_) return;
            handGripRoleIndex_ = static_cast<std::size_t>(args.userdata);
            RefreshHandGripEditor();
        });
        handGripPanel_.AddWidget(&handGripRole_);
        handGripBone_.Create("Grip Bone");
        handGripBone_.SetTooltip("Choose a native skeleton bone. NONE uses the Runtime socket's default camera offset.");
        handGripBone_.SetPos(XMFLOAT2(20, 125)); handGripBone_.SetSize(XMFLOAT2(520, 28));
        handGripBone_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            if (handGripRefreshing_ || !handGripSession_) return;
            auto binding = handGripSession_->Settings()[handGripRoleIndex_];
            const auto index = static_cast<std::size_t>(args.userdata);
            if (index > handGripSession_->Bones().size()) return;
            binding.bonePath = index == 0 ? "" : handGripSession_->Bones()[index - 1].path;
            std::string error;
            if (!handGripSession_->SetBinding(handGripRoleIndex_, binding, error))
                handGripStatus_.SetText(error);
            RefreshHandGripEditor();
        });
        handGripPanel_.AddWidget(&handGripBone_);
        const char* axes[] = {"X", "Y", "Z"};
        for (int axis = 0; axis < 3; ++axis)
        {
            auto& position = handGripPosition_[axis];
            const std::string positionName = std::string("Grip Position ") + axes[axis];
            position.Create(-2, 2, 0, 4000, positionName, axes[axis]);
            position.SetPos(XMFLOAT2(65, 192.0f + axis * 34.0f));
            position.SetSize(XMFLOAT2(420, 28));
            position.OnValueCommitted([this, axis](float value) { CommitHandGripValue(false, axis, value); });
            handGripPanel_.AddWidget(&position);
            auto& rotation = handGripRotation_[axis];
            const std::string rotationName = std::string("Grip Rotation ") + axes[axis];
            rotation.Create(-180, 180, 0, 3600, rotationName, axes[axis]);
            rotation.SetPos(XMFLOAT2(65, 318.0f + axis * 34.0f));
            rotation.SetSize(XMFLOAT2(420, 28));
            rotation.OnValueCommitted([this, axis](float value) { CommitHandGripValue(true, axis, value); });
            handGripPanel_.AddWidget(&rotation);
        }
        const auto button = [this](SceneInspectorButton& widget, const char* name,
            const char* text, float x, float y)
        {
            widget.Create(name); widget.SetText(text);
            widget.SetPos(XMFLOAT2(x, y)); widget.SetSize(XMFLOAT2(252, 28));
            handGripPanel_.AddWidget(&widget);
        };
        button(handGripUndo_, "Grip Undo", "UNDO", 20, 428);
        button(handGripRedo_, "Grip Redo", "REDO", 288, 428);
        button(handGripSave_, "Grip Save", "SAVE SHARED ASSET", 20, 472);
        button(handGripClose_, "Grip Close", "CLOSE / DISCARD UNSAVED", 288, 472);
        handGripUndo_.OnClick([this](const wi::gui::EventArgs&)
        { if (handGripSession_) { handGripSession_->Undo(); RefreshHandGripEditor(); } });
        handGripRedo_.OnClick([this](const wi::gui::EventArgs&)
        { if (handGripSession_) { handGripSession_->Redo(); RefreshHandGripEditor(); } });
        handGripSave_.OnClick([this](const wi::gui::EventArgs&)
        {
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this](std::uint64_t) { SaveHandGripEditor(); });
        });
        handGripClose_.OnClick([this](const wi::gui::EventArgs&)
        { handGripPanel_.SetVisible(false); handGripSession_.reset(); });
        handGripPanel_.SetVisible(false);
        GetGUI().AddWidget(&handGripPanel_);
    }

    void StudioRenderPath::OpenHandGripEditor()
    {
        if (!session_ || !session_->Projects().HasProject() ||
            !session_->Selection().HasSelection()) return;
        const auto& scene = session_->Scenes().GetScene();
        const auto entity = session_->Selection().SelectedEntity();
        if (!bridge::IsPlayerStart(scene, entity)) return;
        const auto assetId = bridge::CapturePlayerControllerSettings(scene, entity).firstPersonArmsAssetId;
        if (assetId.empty()) return;
        const auto project = session_->Projects().CurrentProject();
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this, assetId, project](std::uint64_t)
        {
            if (!session_->Projects().HasProject() ||
                session_->Projects().CurrentProject().projectId != project.projectId) return;
            auto working = std::make_unique<bridge::PlayerViewGripSession>();
            std::string error;
            if (!working->Open(project.rootPath, project.projectId, assetId, error))
            { studioChrome_.SetStatusText("HAND GRIPS // " + error); return; }
            handGripSession_ = std::move(working);
            handGripProjectId_ = project.projectId;
            handGripRoleIndex_ = 0;
            handGripRole_.SetSelected(0);
            handGripBone_.ClearItems();
            handGripBone_.AddItem("NONE // DEFAULT CAMERA OFFSET", 0);
            std::size_t index = 1;
            for (const auto& bone : handGripSession_->Bones())
                handGripBone_.AddItem(bone.label, index++);
            handGripAsset_.SetText(handGripSession_->AssetPath());
            handGripStatus_.SetText("Shared arms asset. Save applies to all players using it.");
            handGripPanel_.SetVisible(true);
            RefreshHandGripEditor();
            ResizeLayout();
        });
    }

    void StudioRenderPath::RefreshHandGripEditor()
    {
        if (!handGripSession_ || handGripRoleIndex_ >= 3) return;
        handGripRefreshing_ = true;
        const auto& binding = handGripSession_->Settings()[handGripRoleIndex_];
        int choice = 0;
        for (std::size_t i = 0; i < handGripSession_->Bones().size(); ++i)
            if (handGripSession_->Bones()[i].path == binding.bonePath)
                choice = static_cast<int>(i + 1);
        handGripBone_.SetSelected(choice);
        handGripBone_.SetTooltip(choice == 0 ? "Default Runtime camera socket offset." :
            handGripSession_->Bones()[choice - 1].label);
        const float positions[] = {binding.position.x, binding.position.y, binding.position.z};
        const float rotations[] = {binding.rotationDegrees.x, binding.rotationDegrees.y, binding.rotationDegrees.z};
        for (int axis = 0; axis < 3; ++axis)
        {
            handGripPosition_[axis].SetValue(positions[axis]);
            handGripRotation_[axis].SetValue(rotations[axis]);
            handGripPosition_[axis].SetEnabled(choice != 0);
            handGripRotation_[axis].SetEnabled(choice != 0);
        }
        handGripUndo_.SetEnabled(handGripSession_->CanUndo());
        handGripRedo_.SetEnabled(handGripSession_->CanRedo());
        handGripSave_.SetEnabled(handGripSession_->IsDirty());
        handGripTitle_.SetText(handGripSession_->IsDirty() ?
            "HAND GRIPS // UNSAVED CHANGES" : "HAND GRIPS // FIRST PERSON ARMS");
        handGripRefreshing_ = false;
    }

    void StudioRenderPath::CommitHandGripValue(bool rotation, int axis, float value)
    {
        if (handGripRefreshing_ || !handGripSession_ || axis < 0 || axis > 2) return;
        auto binding = handGripSession_->Settings()[handGripRoleIndex_];
        auto& vector = rotation ? binding.rotationDegrees : binding.position;
        if (axis == 0) vector.x = value;
        else if (axis == 1) vector.y = value;
        else vector.z = value;
        std::string error;
        if (!handGripSession_->SetBinding(handGripRoleIndex_, binding, error))
            handGripStatus_.SetText(error);
        RefreshHandGripEditor();
    }

    void StudioRenderPath::SaveHandGripEditor()
    {
        if (!handGripSession_ || !session_->Projects().HasProject() ||
            session_->Projects().CurrentProject().projectId != handGripProjectId_) return;
        std::string error;
        if (!handGripSession_->Save(error))
        { handGripStatus_.SetText("SAVE FAILED // " + error); return; }
        handGripStatus_.SetText("SAVED // Reopen Test Level to load the updated hand grips.");
        RefreshHandGripEditor();
        RefreshAssetBrowser();
        RefreshInspector();
    }

    bridge::TransformState StudioRenderPath::CaptureEditorCameraTransform() const
    {
        bridge::TransformState state;
        if (camera == nullptr)
            return state;
        wi::scene::TransformComponent transform;
        transform.MatrixTransform(camera->GetInvView());
        transform.UpdateTransform();
        return bridge::CaptureTransform(transform);
    }

    void StudioRenderPath::CreateCameraFromView()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        auto command = std::make_unique<bridge::CreateCameraCommand>(
            session_->Scenes().GetScene(),
            bridge::CaptureCamera(*camera),
            CaptureEditorCameraTransform(),
            camera->width,
            camera->height);
        auto* created = command.get();
        if (session_->Commands().Execute(std::move(command)))
        {
            session_->Selection().Select(created->CreatedEntity());
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
        }
    }

    void StudioRenderPath::CreatePlayerStartFromView()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto existing = bridge::ResolvePlayerStart(scene);
        if (existing.resolution != bridge::PlayerStartResolution::Missing)
        {
            studioChrome_.SetStatusText(
                "PLAYER START // LEVEL ALREADY HAS ONE");
            return;
        }

        auto playerStartTransform = CaptureEditorCameraTransform();
        // The editor camera represents eye position; Player Start represents
        // capsule feet. This makes Test Level begin from the view the creator
        // was composing instead of spawning the capsule 1.65 metres above it.
        playerStartTransform.translation.y -= 1.65f;
        const XMFLOAT3 cameraEuler = wi::math::QuaternionToRollPitchYaw(
            playerStartTransform.rotation);
        XMStoreFloat4(
            &playerStartTransform.rotation,
            XMQuaternionRotationRollPitchYaw(0.0f, cameraEuler.y, 0.0f));
        auto command = std::make_unique<bridge::CreatePlayerStartCommand>(
            scene,
            playerStartTransform);
        auto* created = command.get();
        if (session_->Commands().Execute(std::move(command)))
        {
            session_->Selection().Select(created->CreatedEntity());
            SetEnvironmentWorkspaceActive(false);
            SetTerrainWorkspaceActive(false);
            SetRenderWorkspaceActive(false);
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
            studioChrome_.SetStatusText(
                "PLAYER START // CREATED // POSITION WITH GIZMO");
        }
    }

    bool StudioRenderPath::CommitSelectedCamera(
        const bridge::CameraState& cameraState)
    {
        if (session_ == nullptr)
            return false;
        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        if (!scene.cameras.Contains(entity))
            return false;
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetCameraCommand>(
                scene, entity, cameraState));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplySelectedCameraProjection(
        const bool orthographic)
    {
        if (session_ == nullptr)
            return;
        const auto entity = session_->Selection().SelectedEntity();
        const auto* authoredCamera =
            session_->Scenes().GetScene().cameras.GetComponent(entity);
        if (authoredCamera == nullptr)
            return;
        auto state = bridge::CaptureCamera(*authoredCamera);
        state.orthographic = orthographic;
        CommitSelectedCamera(state);
    }

    void StudioRenderPath::SetCameraFieldValue(
        bridge::CameraState& cameraState,
        const CameraField field,
        const float value) noexcept
    {
        switch (field)
        {
        case CameraField::FieldOfView:
            cameraState.fieldOfViewDegrees = value;
            break;
        case CameraField::NearPlane:
            cameraState.nearPlane = value;
            break;
        case CameraField::FarPlane:
            cameraState.farPlane = value;
            break;
        case CameraField::FocalLength:
            cameraState.focalLength = value;
            break;
        case CameraField::ApertureSize:
            cameraState.apertureSize = value;
            break;
        case CameraField::OrthoVerticalSize:
            cameraState.orthoVerticalSize = value;
            break;
        }
        cameraState = bridge::SanitizeCameraState(cameraState);
    }

    void StudioRenderPath::BeginCameraSlider(const CameraField field)
    {
        cameraSliderActive_ = false;
        if (session_ == nullptr)
            return;
        const auto entity = session_->Selection().SelectedEntity();
        const auto* authoredCamera =
            session_->Scenes().GetScene().cameras.GetComponent(entity);
        if (authoredCamera == nullptr)
            return;
        cameraSliderActive_ = true;
        cameraSliderField_ = field;
        cameraSliderEntity_ = entity;
        cameraSliderBefore_ = bridge::CaptureCamera(*authoredCamera);
        cameraSliderAfter_ = cameraSliderBefore_;
    }

    void StudioRenderPath::PreviewCameraSlider(
        const CameraField field,
        const float value)
    {
        if (!cameraSliderActive_ || cameraSliderField_ != field ||
            session_ == nullptr)
            return;
        cameraSliderAfter_ = cameraSliderBefore_;
        SetCameraFieldValue(cameraSliderAfter_, field, value);
        auto* authoredCamera = session_->Scenes().GetScene().cameras.GetComponent(
            cameraSliderEntity_);
        if (authoredCamera != nullptr)
            bridge::ApplyCamera(*authoredCamera, cameraSliderAfter_);
    }

    void StudioRenderPath::CommitCameraSlider(
        const CameraField field,
        const float value)
    {
        if (!cameraSliderActive_ || cameraSliderField_ != field ||
            session_ == nullptr)
            return;
        SetCameraFieldValue(cameraSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        auto* authoredCamera = scene.cameras.GetComponent(cameraSliderEntity_);
        if (authoredCamera != nullptr)
            bridge::ApplyCamera(*authoredCamera, cameraSliderBefore_);
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetCameraCommand>(
                scene,
                cameraSliderEntity_,
                cameraSliderBefore_,
                cameraSliderAfter_));
        cameraSliderActive_ = false;
        cameraSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::AlignSelectedCameraToView()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        auto* authoredCamera = scene.cameras.GetComponent(entity);
        if (authoredCamera == nullptr)
            return;
        if (session_->Commands().Execute(
                std::make_unique<bridge::SetTransformCommand>(
                    scene, entity, CaptureEditorCameraTransform())))
        {
            if (auto* transform = scene.transforms.GetComponent(entity))
            {
                authoredCamera->TransformCamera(*transform);
                authoredCamera->UpdateCamera();
            }
            gizmoSuppressedForCameraView_ = true;
            RefreshInspector();
            RefreshStatus();
        }
    }

    void StudioRenderPath::ViewFromSelectedCamera()
    {
        if (session_ == nullptr || camera == nullptr)
            return;
        const auto entity = session_->Selection().SelectedEntity();
        const auto& scene = session_->Scenes().GetScene();
        const auto* authoredCamera = scene.cameras.GetComponent(entity);
        const auto* transform = scene.transforms.GetComponent(entity);
        if (authoredCamera == nullptr || transform == nullptr)
            return;
        bridge::ApplyCamera(*camera, bridge::CaptureCamera(*authoredCamera));
        camera->TransformCamera(*transform);
        camera->UpdateCamera();
        gizmoSuppressedForCameraView_ = true;
        RefreshStatus();
    }

    bool StudioRenderPath::CommitSelectedLight(
        const bridge::LightState& light)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        if (!scene.lights.Contains(entity))
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetLightCommand>(
                scene,
                entity,
                light));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplySelectedLightType(
        const wi::scene::LightComponent::LightType type)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        const auto* light =
            session_->Scenes().GetScene().lights.GetComponent(entity);
        if (light == nullptr)
        {
            return;
        }
        auto state = bridge::CaptureLight(*light);
        state.type = type;
        CommitSelectedLight(state);
    }

    void StudioRenderPath::ApplySelectedLightToggle(
        const LightToggle toggle,
        const bool value)
    {
        StopSunPreview(true);
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        const auto* light =
            session_->Scenes().GetScene().lights.GetComponent(entity);
        if (light == nullptr)
        {
            return;
        }
        auto state = bridge::CaptureLight(*light);
        switch (toggle)
        {
        case LightToggle::CastShadow:
            state.castShadow = value;
            break;
        case LightToggle::Volumetrics:
            state.volumetrics = value;
            break;
        }
        CommitSelectedLight(state);
    }

    void StudioRenderPath::SetLightFieldValue(
        bridge::LightState& light,
        const LightField field,
        const float value) noexcept
    {
        switch (field)
        {
        case LightField::ColorRed:
            light.color.x = std::clamp(value, 0.0f, 1.0f);
            break;
        case LightField::ColorGreen:
            light.color.y = std::clamp(value, 0.0f, 1.0f);
            break;
        case LightField::ColorBlue:
            light.color.z = std::clamp(value, 0.0f, 1.0f);
            break;
        case LightField::Intensity:
            light.intensity = std::clamp(value, 0.0f, 100000.0f);
            break;
        case LightField::Range:
            light.range = std::clamp(value, 0.0f, 100000.0f);
            break;
        case LightField::OuterCone:
            light.outerConeDegrees = std::clamp(value, 0.1f, 89.9f);
            light.innerConeDegrees = std::min(
                light.innerConeDegrees,
                light.outerConeDegrees);
            break;
        case LightField::InnerCone:
            light.innerConeDegrees = std::clamp(
                value,
                0.0f,
                light.outerConeDegrees);
            break;
        case LightField::Radius:
            light.radius = std::clamp(value, 0.0f, 100000.0f);
            break;
        case LightField::Length:
            light.length = std::clamp(value, 0.0f, 100000.0f);
            break;
        case LightField::Height:
            light.height = std::clamp(value, 0.0f, 100000.0f);
            break;
        case LightField::VolumetricBoost:
            light.volumetricBoost = std::clamp(value, 0.0f, 10.0f);
            break;
        }
    }

    void StudioRenderPath::BeginLightSlider(const LightField field)
    {
        StopSunPreview(true);
        lightSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = session_->Selection().SelectedEntity();
        const auto* light =
            session_->Scenes().GetScene().lights.GetComponent(entity);
        if (light == nullptr)
        {
            return;
        }
        lightSliderActive_ = true;
        lightSliderField_ = field;
        lightSliderEntity_ = entity;
        lightSliderBefore_ = bridge::CaptureLight(*light);
        lightSliderAfter_ = lightSliderBefore_;
    }

    void StudioRenderPath::PreviewLightSlider(
        const LightField field,
        const float value)
    {
        if (!lightSliderActive_ || lightSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        auto* light = session_->Scenes().GetScene().lights.GetComponent(
            lightSliderEntity_);
        if (light == nullptr)
        {
            return;
        }
        lightSliderAfter_ = lightSliderBefore_;
        SetLightFieldValue(lightSliderAfter_, field, value);
        bridge::ApplyLight(*light, lightSliderAfter_);
    }

    void StudioRenderPath::CommitLightSlider(
        const LightField field,
        const float value)
    {
        if (!lightSliderActive_ || lightSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        SetLightFieldValue(lightSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        auto* light = scene.lights.GetComponent(lightSliderEntity_);
        if (light != nullptr)
        {
            bridge::ApplyLight(*light, lightSliderBefore_);
            session_->Commands().Execute(
                std::make_unique<bridge::SetLightCommand>(
                    scene,
                    lightSliderEntity_,
                    lightSliderBefore_,
                    lightSliderAfter_));
        }
        lightSliderActive_ = false;
        lightSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::CreateTerrain()
    {
        if (session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        // Wicked creates Weather on the Terrain entity when generation starts
        // in a blank scene. Establish Renegade's dedicated Environment carrier
        // first so the two Inspector workspaces never acquire the same owner.
        if (scene.weathers.GetCount() == 0)
        {
            const auto environmentState = bridge::CaptureWeather(
                scene.weather);
            if (!session_->Commands().Execute(
                    std::make_unique<bridge::CreateEnvironmentCommand>(
                        scene,
                        environmentState,
                        "Environment")))
            {
                return;
            }
        }
        if (bridge::FindPrimarySunLight(scene) == wi::ecs::INVALID_ENTITY)
        {
            if (!session_->Commands().Execute(
                    std::make_unique<bridge::CreateSunCommand>(
                        scene,
                        session_->Scenes().WeatherEntity())))
            {
                return;
            }
        }
        if (scene.terrains.GetCount() > 0)
        {
            session_->Selection().Select(scene.terrains.GetEntity(0));
            RefreshHierarchy();
            RefreshInspector();
            return;
        }
        auto command = std::make_unique<bridge::CreateTerrainCommand>(
            scene,
            bridge::TerrainState{},
            "Terrain");
        auto* createCommand = command.get();
        if (!session_->Commands().Execute(std::move(command)))
        {
            return;
        }
        if (session_->Projects().HasProject())
        {
            const auto root=fs::u8path(session_->Projects().CurrentProject().rootPath);
            const auto palette=bridge::GroundPalette(root);
            std::string error;
            const auto rock=bridge::ResolveGroundMaterial(scene,palette.at(4),root,error);
            auto* created=scene.terrains.GetComponent(createCommand->CreatedEntity());
            if(rock!=wi::ecs::INVALID_ENTITY && created && !created->materialEntities.empty())
            {
                // CreateTerrainCommand captures this configured terrain on the first Undo.
                auto defaults=bridge::SetGroundBase(scene,created->terrainEntity,created->materialEntities.front(),rock,{});
                defaults->Execute();
            }
            else if(!error.empty())studioChrome_.SetStatusText(error);
        }
        session_->Selection().Select(createCommand->CreatedEntity());
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ExpandTerrain()
    {
        if (!session_) return;
        const auto entity=TerrainInspectorEntity(session_->Scenes().GetScene(),
            session_->Selection().SelectedEntity(),terrainWorkspaceActive_);
        const auto revision=session_->Scenes().Revision();
        wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this,entity,revision](std::uint64_t)
        {
            if (!session_ || revision!=session_->Scenes().Revision() || testLevelRuntime_.IsActive())
                return;
            auto& scene=session_->Scenes().GetScene();
            if (!scene.terrains.Contains(entity)) return;
            auto error=std::make_shared<std::string>();
            auto command=std::make_unique<bridge::ExpandTerrainCommand>(scene,entity,error);
            const bool applied=session_->Commands().Execute(std::move(command));
            RefreshInspector();
            RefreshStatus();
            if (!applied)
                studioChrome_.SetStatusText("TERRAIN // "+*error);
        });
    }

    bool StudioRenderPath::CommitTerrain(const bridge::TerrainState& terrain)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        auto& scene = session_->Scenes().GetScene();
        const auto entity = TerrainInspectorEntity(scene,
            session_->Selection().SelectedEntity(), terrainWorkspaceActive_);
        if (!scene.terrains.Contains(entity))
        {
            return false;
        }
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetTerrainCommand>(
                scene,
                entity,
                terrain));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::SetTerrainFieldValue(
        bridge::TerrainState& terrain,
        const TerrainField field,
        const float value) noexcept
    {
        switch (field)
        {
        case TerrainField::ChunkScale:
            terrain.chunkScale = std::clamp(value, 0.25f, 16.0f);
            break;
        case TerrainField::MinimumHeight:
            terrain.minimumHeight = std::clamp(value, -2000.0f, 1999.0f);
            break;
        case TerrainField::MaximumHeight:
            terrain.maximumHeight = std::clamp(value, -1999.0f, 2000.0f);
            break;
        case TerrainField::LowAltitudeBlend:
            terrain.lowAltitudeBlend = std::clamp(value, 0.0f, 1.0f);
            break;
        case TerrainField::BaseBlend:
            terrain.baseBlend = std::clamp(value, 0.0f, 1.0f);
            break;
        case TerrainField::SlopeBlend:
            terrain.slopeBlend = std::clamp(value, 0.0f, 1.0f);
            break;
        case TerrainField::LodBias:
            terrain.lodBias = std::clamp(value, -4.0f, 4.0f);
            break;
        }
    }

    void StudioRenderPath::BeginTerrainSlider(const TerrainField field)
    {
        terrainSliderActive_ = false;
        if (session_ == nullptr)
        {
            return;
        }
        const auto entity = TerrainInspectorEntity(
            session_->Scenes().GetScene(),
            session_->Selection().SelectedEntity(), terrainWorkspaceActive_);
        const auto* terrain =
            session_->Scenes().GetScene().terrains.GetComponent(entity);
        if (terrain == nullptr)
        {
            return;
        }
        terrainSliderActive_ = true;
        terrainSliderField_ = field;
        terrainSliderEntity_ = entity;
        terrainSliderBefore_ = bridge::CaptureTerrain(*terrain);
        terrainSliderAfter_ = terrainSliderBefore_;
    }

    void StudioRenderPath::PreviewTerrainSlider(
        const TerrainField field,
        const float value)
    {
        if (!terrainSliderActive_ || terrainSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        auto* terrain = session_->Scenes().GetScene().terrains.GetComponent(
            terrainSliderEntity_);
        if (terrain == nullptr)
        {
            return;
        }
        terrainSliderAfter_ = terrainSliderBefore_;
        SetTerrainFieldValue(terrainSliderAfter_, field, value);
        bridge::ApplyTerrain(*terrain, terrainSliderAfter_, false);
    }

    void StudioRenderPath::CommitTerrainSlider(
        const TerrainField field,
        const float value)
    {
        if (!terrainSliderActive_ || terrainSliderField_ != field ||
            session_ == nullptr)
        {
            return;
        }
        SetTerrainFieldValue(terrainSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        auto* terrain = scene.terrains.GetComponent(terrainSliderEntity_);
        if (terrain != nullptr)
        {
            bridge::ApplyTerrain(*terrain, terrainSliderBefore_, false);
            session_->Commands().Execute(
                std::make_unique<bridge::SetTerrainCommand>(
                    scene,
                    terrainSliderEntity_,
                    terrainSliderBefore_,
                    terrainSliderAfter_));
        }
        terrainSliderActive_ = false;
        terrainSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplyTerrainMaterialPreset(
        const bridge::TerrainMaterialPreset preset)
    {
        if (session_ == nullptr ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        const auto entity = scene.terrains.GetEntity(0);
        const auto* terrain = scene.terrains.GetComponent(entity);
        if (terrain == nullptr)
        {
            return;
        }
        auto before = bridge::CaptureTerrainMaterial(scene, *terrain);
        auto after = before;
        bridge::SetTerrainTextureScale(
            after,
            bridge::MakeTerrainMaterialPreset(preset));
        session_->Commands().Execute(
            std::make_unique<bridge::SetTerrainMaterialCommand>(
                scene,
                entity,
                std::move(before),
                std::move(after)));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::BeginTerrainTextureScale()
    {
        terrainTextureScaleActive_ = false;
        if (session_ == nullptr ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        terrainMaterialEntity_ = scene.terrains.GetEntity(0);
        const auto* terrain = scene.terrains.GetComponent(
            terrainMaterialEntity_);
        if (terrain == nullptr)
        {
            terrainMaterialEntity_ = wi::ecs::INVALID_ENTITY;
            return;
        }
        terrainMaterialBefore_ = bridge::CaptureTerrainMaterial(scene, *terrain);
        terrainMaterialAfter_ = terrainMaterialBefore_;
        terrainTextureScaleActive_ = true;
    }

    void StudioRenderPath::PreviewTerrainTextureScale(const float value)
    {
        if (!terrainTextureScaleActive_ || session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* terrain = scene.terrains.GetComponent(terrainMaterialEntity_);
        if (terrain == nullptr)
        {
            return;
        }
        terrainMaterialAfter_ = terrainMaterialBefore_;
        bridge::SetTerrainTextureScale(terrainMaterialAfter_, value);
        bridge::ApplyTerrainMaterial(
            scene,
            *terrain,
            terrainMaterialAfter_,
            true);
    }

    void StudioRenderPath::CommitTerrainTextureScale(const float value)
    {
        if (!terrainTextureScaleActive_ || session_ == nullptr)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* terrain = scene.terrains.GetComponent(terrainMaterialEntity_);
        if (terrain != nullptr)
        {
            bridge::SetTerrainTextureScale(terrainMaterialAfter_, value);
            const float before = terrainMaterialBefore_.slots[0].texMulAdd.x;
            const float after = terrainMaterialAfter_.slots[0].texMulAdd.x;
            if (std::abs(before - after) > 0.00001f)
            {
                bridge::ApplyTerrainMaterial(
                    scene,
                    *terrain,
                    terrainMaterialAfter_,
                    true);
                session_->Commands().RecordExecuted(
                    std::make_unique<bridge::SetTerrainMaterialCommand>(
                        scene,
                        terrainMaterialEntity_,
                        std::move(terrainMaterialBefore_),
                        std::move(terrainMaterialAfter_)));
            }
        }
        terrainTextureScaleActive_ = false;
        terrainMaterialEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ApplyDefaultGrass()
    {
        if (session_ == nullptr ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        const auto entity = scene.terrains.GetEntity(0);
        const auto* terrain = scene.terrains.GetComponent(entity);
        if (terrain == nullptr)
        {
            return;
        }
        auto before = bridge::CaptureTerrainMaterial(scene, *terrain);
        auto after = bridge::MakeDefaultGrassMaterial(
            bridge::DefaultGrassTextureScale);
        session_->Commands().Execute(
            std::make_unique<bridge::SetTerrainMaterialCommand>(
                scene,
                entity,
                std::move(before),
                std::move(after)));
        RefreshInspector();
        RefreshStatus();
    }

    void StudioRenderPath::ReloadTerrainMaterial()
    {
        if (session_ == nullptr ||
            session_->Scenes().GetScene().terrains.GetCount() == 0)
        {
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        auto* terrain = scene.terrains.GetComponent(
            scene.terrains.GetEntity(0));
        if (terrain != nullptr)
        {
            bridge::ReloadDefaultTerrainMaterial(scene, *terrain);
            terrainStrokeDiagnostic_.SetText("MATERIAL // FILES RELOADED");
        }
        RefreshInspector();
        RefreshStatus();
    }

























    std::string StudioRenderPath::ResolveTestLevelRuntimePath() const
    {
        // fs::current_path() is not reliable here: common Windows file-open
        // dialogs (Open Project, Open Scene, etc.) are documented to change
        // the calling process's working directory as a side effect, and
        // once that happens every candidate below silently resolves against
        // the wrong root - RenegadeRuntime.exe still exists exactly where
        // it always did, but this lookup would no longer find it. Anchor to
        // this process's own executable path instead, which cannot drift.
        wchar_t modulePath[MAX_PATH] = {};
        if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0)
        {
            return {};
        }
        const fs::path workingDirectory = fs::path(modulePath).parent_path();

        std::vector<fs::path> candidates = {
            workingDirectory / "Runtime" / "RenegadeRuntime.exe",
            workingDirectory / "RenegadeRuntime.exe",
        };

        const fs::path configuration = workingDirectory.filename();
        const fs::path buildRoot = workingDirectory.parent_path().parent_path();
        if (!configuration.empty() && !buildRoot.empty())
        {
            candidates.push_back(
                buildRoot / "Runtime" / configuration / "RenegadeRuntime.exe");
        }

        for (const auto& candidate : candidates)
        {
            std::error_code pathError;
            if (fs::is_regular_file(candidate, pathError) && !pathError)
            {
                return candidate.lexically_normal().generic_u8string();
            }
        }
        return {};
    }

    std::string StudioRenderPath::TestLevelBackendArgument() const
    {
        const auto* device = wi::graphics::GetDevice();
        if (device != nullptr && std::string(device->GetTag()) == "[Vulkan]")
        {
            return "vulkan";
        }
        return "dx12";
    }

    void StudioRenderPath::ShowStudioMessageBox(
        const std::string& message,
        const std::string& caption)
    {
        // Native modal dialogs stop Wicked's input update loop. Reporting
        // failures through the backlog keeps the Studio window interactive,
        // while the status line still identifies the failed operation.
        wi::backlog::post(
            caption + " // " + message,
            wi::backlog::LogLevel::Error);
        const std::size_t firstLine = message.find('\n');
        studioChrome_.SetStatusText(
            caption + " // " +
            message.substr(0, firstLine == std::string::npos
                ? message.size()
                : firstLine));
        wi::input::ClearForNextFrame();
        wi::input::HidePointer(false);
        wi::input::ResetCursors();
        studioChrome_.ResetTransientPointerState();
    }

    void StudioRenderPath::StartTestLevel()
    {
        projectPreviewActive_ = false;
        if (session_ == nullptr || !session_->Projects().HasProject())
        {
            ShowStudioMessageBox(
                "Open or create a Renegade project before starting Test Level.",
                "Test Level");
            return;
        }
        if (testLevelRuntime_.IsActive())
        {
            return;
        }

        bridge::TestLevelSnapshotService snapshotService(
            session_->Scenes(),
            session_->Commands(),
            &session_->Scripts());
        bridge::TestLevelSnapshot snapshot;
        std::string error;
        ClearSelectionOutline();
        bridge::TestLevelLaunchTiming launchTimings(
            session_->Projects().CurrentProject().rootPath, "studio_launch");
        testGameProgress = std::make_unique<TestGameProgressWindow>();
        studioChrome_.SetStatusText("TEST LEVEL // CAPTURING LEVEL");
        const bool snapshotCreated = snapshotService.CreateDeferred(
            session_->Projects().CurrentProject(),
            snapshot,
            error);
        launchTimings.Mark("snapshot");
        SyncSelectionOutline();
        if (!snapshotCreated)
        {
            testGameProgress.reset();
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Idle);
            studioChrome_.SetStatusText("TEST LEVEL // SNAPSHOT FAILED");
            ShowStudioMessageBox(
                "Renegade could not create the Test Level snapshot.\n\n" +
                    error,
                "Test Level");
            return;
        }

        const std::string runtimePath = ResolveTestLevelRuntimePath();
        if (runtimePath.empty())
        {
            testGameProgress.reset();
            std::string cleanupError;
            snapshotService.Cleanup(snapshot, cleanupError);
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Idle);
            studioChrome_.SetStatusText("TEST LEVEL // RUNTIME NOT FOUND");

            std::string message =
                "RenegadeRuntime.exe was not found beside this Studio build.";
            if (!cleanupError.empty())
            {
                message += "\n\nSnapshot cleanup warning: " + cleanupError;
            }
            ShowStudioMessageBox(message, "Test Level");
            return;
        }

        TestLevelLaunchOptions options;
        // A bundled companion yields its model GPU memory during Runtime.
        // Layouts without the companion script remain an uncoupled no-op.
        options.yieldAssistantGpu = true;
        options.executablePath = runtimePath;
        options.workingDirectory =
            fs::u8path(runtimePath).parent_path().generic_u8string();
        options.arguments = {
            TestLevelBackendArgument(),
            "--project",
            snapshot.descriptorPath,
        };
        options.startupTimeout = std::chrono::milliseconds(60000);

        if (!testLevelRuntime_.Launch(
                std::move(options),
                std::move(snapshot),
                error))
        {
            testGameProgress.reset();
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Idle);
            studioChrome_.SetStatusText("TEST LEVEL // LAUNCH FAILED");
            ShowStudioMessageBox(
                "Renegade could not launch Test Level.\n\n" + error,
                "Test Level");
            return;
        }

        studioChrome_.SetTestLevelState(
            RenegadeStudioChrome::TestLevelState::Starting);
        studioChrome_.SetStatusText(
            "TEST LEVEL // STARTING // UNSAVED SNAPSHOT");
        launchTimings.Mark("runtime_process_launch");
    }

    void StudioRenderPath::StartProjectPlay()
    {
        projectPreviewActive_ = false;
        if (session_ == nullptr || !session_->Projects().HasProject())
        {
            ShowStudioMessageBox(
                "Open or create a Renegade project before previewing Story Flow.",
                "Story Flow Preview");
            return;
        }
        if (testLevelRuntime_.IsActive())
            return;

        const std::string runtimePath = ResolveTestLevelRuntimePath();
        if (runtimePath.empty())
        {
            studioChrome_.SetStatusText("STORY FLOW PREVIEW // RUNTIME NOT FOUND");
            ShowStudioMessageBox(
                "RenegadeRuntime.exe was not found beside this Studio build.",
                "Story Flow Preview");
            return;
        }

        const auto& project = session_->Projects().CurrentProject();
        TestLevelLaunchOptions options;
        // A bundled companion yields its model GPU memory during Runtime.
        // Layouts without the companion script remain an uncoupled no-op.
        options.yieldAssistantGpu = true;
        options.executablePath = runtimePath;
        options.workingDirectory =
            fs::u8path(runtimePath).parent_path().generic_u8string();
        options.arguments = {
            TestLevelBackendArgument(),
            "--project",
            project.descriptorPath,
        };
        options.startupTimeout = std::chrono::milliseconds(60000);
        options.ownsSnapshot = false;
        projectPreviewActive_ = true;

        bridge::TestLevelSnapshot noSnapshot;
        std::string error;
        if (!testLevelRuntime_.Launch(
                std::move(options), std::move(noSnapshot), error))
        {
            projectPreviewActive_ = false;
            studioChrome_.SetStatusText("STORY FLOW PREVIEW // LAUNCH FAILED");
            ShowStudioMessageBox(
                "Renegade could not launch Story Flow Preview.\n\n" + error,
                "Story Flow Preview");
            return;
        }

        studioChrome_.SetTestLevelState(
            RenegadeStudioChrome::TestLevelState::Starting);
        studioChrome_.SetStatusText("STORY FLOW PREVIEW // STARTING");
    }

    void StudioRenderPath::PollTestLevel()
    {
        if (!testLevelRuntime_.IsActive())
        {
            testGameProgress.reset();
            return;
        }

        const TestLevelProcessResult result = testLevelRuntime_.Poll();
        if (result.finished || result.state == TestLevelProcessState::Running)
            testGameProgress.reset();
        else if (testGameProgress)
        {
            const auto& message = result.message;
            testGameProgress->SetStage(
                message.find("VALIDATING") != std::string::npos ? "Checking level..." :
                message.find("GRAPHICS") != std::string::npos ? "Preparing graphics..." :
                message.find("LEVEL DATA") != std::string::npos ? "Preparing level..." :
                "Opening game...");
        }
        if (result.state == TestLevelProcessState::Running)
        {
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Running);
            studioChrome_.SetStatusText(projectPreviewActive_
                ? "STORY FLOW PREVIEW // RUNNING"
                : "TEST LEVEL // RUNNING // UNSAVED SNAPSHOT");
            return;
        }
        if (!result.finished)
        {
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Starting);
            return;
        }

        studioChrome_.SetTestLevelState(
            RenegadeStudioChrome::TestLevelState::Idle);
        if (result.succeeded)
        {
            studioChrome_.SetStatusText(projectPreviewActive_
                ? "STORY FLOW PREVIEW // COMPLETED"
                : "TEST LEVEL // COMPLETED");
            projectPreviewActive_ = false;
            return;
        }

        const bool wasProjectPreview = projectPreviewActive_;
        studioChrome_.SetStatusText(wasProjectPreview
            ? "STORY FLOW PREVIEW // FAILED"
            : "TEST LEVEL // FAILED");
        projectPreviewActive_ = false;
        std::string message = result.message.empty()
            ? (wasProjectPreview
                ? "The Story Flow Preview Runtime stopped before it became ready."
                : "The Test Level Runtime stopped before it became ready.")
            : result.message;
        if (!result.warning.empty())
        {
            message += "\n\nWarning: " + result.warning;
        }
        ShowStudioMessageBox(message,
            wasProjectPreview ? "Story Flow Preview" : "Test Level");
    }

    void StudioRenderPath::StopTestLevel()
    {
        testGameProgress.reset();
        if (!testLevelRuntime_.IsActive())
        {
            studioChrome_.SetTestLevelState(
                RenegadeStudioChrome::TestLevelState::Idle);
            return;
        }

        const bool wasProjectPreview = projectPreviewActive_;
        const TestLevelProcessResult result = testLevelRuntime_.Stop();
        projectPreviewActive_ = false;
        studioChrome_.SetTestLevelState(
            RenegadeStudioChrome::TestLevelState::Idle);
        studioChrome_.SetStatusText(wasProjectPreview
            ? "STORY FLOW PREVIEW // STOPPED"
            : (result.cleanupSucceeded
                ? "TEST LEVEL // STOPPED // SNAPSHOT CLEAN"
                : "TEST LEVEL // STOPPED // CLEANUP WARNING"));
        if (!result.warning.empty())
        {
            ShowStudioMessageBox(result.warning,
                wasProjectPreview ? "Story Flow Preview" : "Test Level");
        }
    }

    void StudioRenderPath::RestoreGovernedMaterialTextures()
    {
        if (session_ == nullptr || !session_->Projects().HasProject())
            return;

        const auto& project = session_->Projects().CurrentProject();
        const auto restored = bridge::RestoreMaterialTextureBindings(
            session_->Scenes().GetScene(), project.rootPath, project.projectId);
        if (!restored.succeeded)
        {
            studioChrome_.SetStatusText(
                "TEXTURE BINDING // RESTORE WARNING // " + restored.error);
        }
        else if (restored.restored > 0)
        {
            studioChrome_.SetStatusText(
                "TEXTURE BINDING // RESTORED " +
                std::to_string(restored.restored) +
                " GOVERNED MATERIAL TEXTURE");
        }
    }

    void StudioRenderPath::RequestProjectHubFromStoryFlow()
    {
        RequestDiagnosticAction(EditorAction::ProjectHub);
    }

    void StudioRenderPath::RequestAssetBrowserFromStoryFlow()
    {
        RefreshAssetBrowser();
    }

    void StudioRenderPath::RequestProjectPlayFromStoryFlow()
    {
        RequestDiagnosticAction(EditorAction::StartProjectPlay);
    }

    void StudioRenderPath::RequestWindowsGameBuild()
    {
        if (session_ == nullptr || !session_->Projects().HasProject())
        {
            SetWindowsGameBuildStatus(
                "BUILD FAILED // AN ACTIVE RENEGADE PROJECT IS REQUIRED");
            return;
        }
        if (windowsGameBuildPreparationActive_ || windowsGameBuildRequested_)
        {
            SetWindowsGameBuildStatus(
                "BUILD WINDOWS GAME // ALREADY QUEUED");
            return;
        }

        windowsGameBuildPreparationActive_ = true;
        SetWindowsGameBuildStatus(
            "BUILD WINDOWS GAME // SAVING DIRTY PROJECT DOCUMENTS");
        StopSunPreview(true);

        const auto finishScenePreparation = [this](const bool saved)
        {
            windowsGameBuildPreparationActive_ = false;
            if (!saved)
            {
                const std::string detail = session_ == nullptr
                    ? std::string{}
                    : session_->Scenes().LastError();
                SetWindowsGameBuildStatus(
                    detail.empty()
                        ? "BUILD FAILED // SCENE SAVE WAS CANCELLED OR FAILED"
                        : "BUILD FAILED // SCENE SAVE FAILED // " + detail);
                return;
            }

            windowsGameBuildRequested_ = true;
            SetWindowsGameBuildStatus(
                "BUILD WINDOWS GAME // QUEUED // SCENE SAVED");
        };

        if (!session_->Commands().IsDirty())
        {
            finishScenePreparation(true);
            return;
        }

        const std::string scenePath = session_->Scenes().CurrentPath();
        if (scenePath.empty())
        {
            SaveSceneAs(finishScenePreparation);
            return;
        }
        SaveSceneAfterTransientCleanup(scenePath, finishScenePreparation);
    }

    bool StudioRenderPath::ConsumeWindowsGameBuildRequest() noexcept
    {
        return std::exchange(windowsGameBuildRequested_, false);
    }

    void StudioRenderPath::SetWindowsGameBuildStatus(std::string message)
    {
        studioChrome_.SetStatusText(std::move(message));
        studioChrome_.SetActiveBottomTab(2, true);
    }

    void StudioRenderPath::OpenWeaponWorkspacePicker()
    {
        const auto& project=session_->Projects().CurrentProject();
        weaponWorkspaceProject_=project.projectId;
        weaponWorkspaceOptions_.ClearItems();
        for (const auto& choice:weapons::WorkspaceChoices(project.rootPath))
            weaponWorkspaceOptions_.AddItem(choice.second,choice.first);
        weaponWorkspaceOptions_.SetSelectedWithoutCallback(0);
        weaponWorkspacePanel_.SetPos({std::max(4.f,(GetLogicalWidth()-470)*.5f),std::max(40.f,(GetLogicalHeight()-160)*.5f)});
        weaponWorkspacePanel_.SetVisible(true);
        weaponWorkspacePanel_.SetMinimized(false);
    }

    void StudioRenderPath::RefreshAssetBrowser()
    {
        std::vector<RenegadeStudioChrome::AssetFolderRow> folders;
        std::vector<RenegadeStudioChrome::AssetCard> assets;

        if (session_ == nullptr || !session_->Projects().HasProject())
        {
            studioChrome_.SetAssetBrowserData(
                std::move(folders),
                std::move(assets),
                "NO PROJECT");
            return;
        }

        const auto& playerProject = session_->Projects().CurrentProject();
        std::string playerError;
        if (!bridge::EnsureBasicPlayerPrefab(playerProject.rootPath, playerProject.projectId, playerError))
            studioChrome_.SetStatusText("PLAYERS // " + playerError);
        const auto snapshot = assetBrowserService_.Scan(
            session_->Projects().CurrentProject().rootPath,
            assetBrowserCurrentFolder_);
        if (!snapshot.succeeded)
        {
            studioChrome_.SetAssetBrowserData(
                std::move(folders),
                std::move(assets),
                "CONTENT UNAVAILABLE");
            studioChrome_.SetStatusText(
                "ASSET BROWSER // " + snapshot.error);
            return;
        }

        assetBrowserCurrentFolder_ = snapshot.currentFolder;
        folders.reserve(snapshot.folders.size());
        for (const auto& folder : snapshot.folders)
        {
            RenegadeStudioChrome::AssetFolderRow row;
            row.name = folder.name;
            row.relativePath = folder.projectRelativePath;
            row.depth = static_cast<int>(folder.depth);
            row.selected = folder.selected;
            folders.push_back(std::move(row));
        }

        assets.reserve(snapshot.assets.size());
        for (const auto& asset : snapshot.assets)
        {
            RenegadeStudioChrome::AssetCard card;
            card.name = asset.name;
            card.relativePath = asset.projectRelativePath;
            card.typeLabel =
                bridge::AssetBrowserService::TypeLabel(asset.type);
            card.directory = asset.directory;
            if (!asset.directory)
            {
                fs::path thumbnailPath =
                    fs::u8path(session_->Projects().CurrentProject().rootPath) /
                    fs::u8path(asset.projectRelativePath);
                thumbnailPath.replace_extension(".thumbnail.png");
                if (fs::exists(thumbnailPath))
                    card.thumbnail = wi::resourcemanager::Load(
                        thumbnailPath.generic_u8string());
            }
            assets.push_back(std::move(card));
        }

        studioChrome_.SetAssetBrowserData(
            std::move(folders),
            std::move(assets),
            snapshot.currentFolder);
        studioChrome_.SetStatusText(
            "ASSET BROWSER // " + snapshot.currentFolder);
    }

    void StudioRenderPath::SelectAssetBrowserFolder(
        const std::string& relativePath)
    {
        if (relativePath.empty())
        {
            return;
        }
        if (studioChrome_.BrowseInstalledFolder(relativePath)) return;
        assetBrowserCurrentFolder_ = relativePath;
        RefreshAssetBrowser();
    }

    void StudioRenderPath::SelectAssetBrowserItem(
        const std::string& relativePath)
    {
        if (session_ == nullptr || relativePath.empty())
        {
            return;
        }

        const fs::path absolute =
            fs::u8path(session_->Projects().CurrentProject().rootPath) /
            fs::u8path(relativePath);
        if (fs::is_directory(absolute))
        {
            SelectAssetBrowserFolder(relativePath);
            return;
        }

        // V1 deliberately stops at real project browsing and selection.
        // Type-specific open/place/apply and drag payloads are the next slice.
        studioChrome_.SetStatusText(
            "ASSET SELECTED // " + relativePath);
    }

    void StudioRenderPath::CreateProject()
    {
        if (session_ == nullptr)
        {
            return;
        }

        const std::string projectName = hubNewProjectNameInput_.GetText();
        const std::string parentDirectory = wi::helper::FolderDialog(
            "Select the folder that will contain the new Renegade project.");
        if (parentDirectory.empty())
        {
            return;
        }

        wi::eventhandler::Subscribe_Once(
            wi::eventhandler::EVENT_THREAD_SAFE_POINT,
            [this, parentDirectory, projectName](uint64_t)
            {
                RequestSceneReplacement(
                    [this, parentDirectory, projectName]()
                    {
                        if (!session_->Projects().CreateStoryFlowProject(
                                parentDirectory,
                                projectName))
                        {
                            hubMessageLabel_.font.params.color = WarningAmber;
                            hubMessageLabel_.SetText(
                                "PROJECT CREATE FAILED // " +
                                session_->Projects().LastError());
                            return;
                        }

                        ClearSelectionOutline();
                        if (!session_->CommitPendingProjectWithoutScene())
                        {
                            hubMessageLabel_.font.params.color = WarningAmber;
                            hubMessageLabel_.SetText(
                                "PROJECT HOME FAILED // " +
                                session_->Scenes().LastError());
                            return;
                        }

                        workspaceTitle_.SetText(
                            "RENEGADE STUDIO // " +
                            session_->Projects().CurrentProject().name);
                        hubMessageLabel_.font.params.color = HologramMuted;
                        hubMessageLabel_.SetText(
                            "PROJECT CREATED // " +
                            session_->Projects().CurrentProject().descriptorPath);
                        selectedRecentProject_ = -1;
                        RefreshProjectHub();
                        SetProjectHubVisible(false);
                    });
            });
    }

    void StudioRenderPath::OpenProject()
    {
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Renegade Project (.renegade)";
        params.extensions.push_back("renegade");
        wi::helper::FileDialog(
            params,
            [this](const std::string& descriptorPath)
            {
                if (descriptorPath.empty())
                    return;
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, descriptorPath](uint64_t)
                    {
                        RequestSceneReplacement(
                            [this, descriptorPath]()
                            {
                                hubMessageLabel_.font.params.color = HologramMuted;
                                hubMessageLabel_.SetText(
                                    "PROJECT OPENING // " +
                                    wi::helper::GetFileNameFromPath(descriptorPath));
                                OpenProjectDescriptor(descriptorPath);
                            });
                    });
            });
    }

    void StudioRenderPath::RequestSceneReplacement(
        std::function<void()> continuation,
        std::function<void()> onCancelled)
    {
        if (session_ == nullptr || !continuation)
        {
            if (onCancelled) onCancelled();
            return;
        }

        // An in-progress preview must enter the scene's real dirty history
        // before deciding whether closing can proceed without a prompt.
        StopSunPreview(true);
        if (!session_->Commands().IsDirty())
        {
            continuation();
            return;
        }

        const std::string currentPath = session_->Scenes().CurrentPath();
        const std::string sceneName = currentPath.empty()
            ? "the current scene"
            : "\"" + wi::helper::GetFileNameFromPath(currentPath) + "\"";
        const auto result = wi::helper::messageBoxCustom(
            "Do you want to save changes to " + sceneName + "?",
            "Unsaved changes",
            "YesNoCancel");
        if (result == wi::helper::MessageBoxResult::No ||
            result == wi::helper::MessageBoxResult::OK)
        {
            continuation();
            return;
        }
        if (result != wi::helper::MessageBoxResult::Yes)
        {
            if (onCancelled) onCancelled();
            return;
        }

        // A successful scene archive write does NOT necessarily mean the
        // scripting companion and Build Game closure were persisted. Studio
        // Session reports combined save success/failure. Never silently
        // swallow failures and make creators repeat the exit prompt.
        auto afterSave = [this, continuation = std::move(continuation),
                          onCancelled = std::move(onCancelled)](bool saved)
        {
            if (saved && session_ && !session_->Commands().IsDirty())
            {
                continuation();
                return;
            }
            const std::string detail = !session_
                ? "The editor session is no longer available."
                : !session_->Scenes().LastError().empty()
                    ? session_->Scenes().LastError()
                    : "The save was not confirmed complete; the scene still has unsaved changes.";
            studioChrome_.SetStatusText("SAVE FAILED // " + detail);
            (void)wi::helper::messageBoxCustom(
                "The save did not finish successfully, so Renegade will stay open.\n\n"
                + detail +
                "\n\nThe scene archive may already have been written, but "
                "its companion data has not been confirmed saved. "
                "Your open scene is preserved. Fix the error and retry, "
                "or choose No at the close prompt to exit without another save.",
                "Save could not complete", "OK");
            if (onCancelled) onCancelled();
        };
        if (currentPath.empty())
            SaveSceneAs(std::move(afterSave));
        else
            SaveSceneAfterTransientCleanup(currentPath, std::move(afterSave));
    }

    void StudioRenderPath::OpenScene()
    {
        if (session_ == nullptr || sceneOpenInProgress_)
        {
            return;
        }

        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Renegade Scene (.wiscene)";
        params.extensions.push_back("wiscene");
        wi::helper::FileDialog(
            params,
            [this](const std::string& scenePath)
            {
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, scenePath](uint64_t)
                    {
                        RequestSceneReplacement(
                            [this, scenePath]()
                            {
                                BeginOpenScene(scenePath);
                            });
                    });
            });
    }

    void StudioRenderPath::BeginOpenScene(const std::string& scenePath)
    {
        if (session_ == nullptr || sceneOpenInProgress_)
        {
            return;
        }

        sceneOpenInProgress_ = true;
        openingScenePath_ = scenePath;
        sceneOpenWorkload_.priority = wi::jobsystem::Priority::Low;
        if (projectHubVisible_)
        {
            hubMessageLabel_.font.params.color = HologramMuted;
            hubMessageLabel_.SetText(
                "SCENE OPENING // " +
                wi::helper::GetFileNameFromPath(scenePath));
        }
        RefreshStatus();

        auto prepared = std::make_shared<bridge::PreparedSceneOpen>();
        wi::jobsystem::Execute(
            sceneOpenWorkload_,
            [this, scenePath, prepared](wi::jobsystem::JobArgs)
            {
                *prepared = session_->Documents().PrepareOpen(scenePath);
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, prepared](uint64_t)
                    {
                        CompleteOpenScene(std::move(*prepared));
                    });
            });
    }

    void StudioRenderPath::CompleteOpenScene(
        bridge::PreparedSceneOpen prepared)
    {
        sceneOpenInProgress_ = false;
        openingScenePath_.clear();

        if (session_ == nullptr)
        {
            return;
        }

        ClearSelectionOutline();
        if (!session_->Documents().CommitPreparedOpen(std::move(prepared)))
        {
            SyncSelectionOutline();
            if (projectHubVisible_)
            {
                hubMessageLabel_.font.params.color = WarningAmber;
                hubMessageLabel_.SetText(
                    "SCENE OPEN FAILED // " +
                    session_->Scenes().LastError());
            }
            RefreshStatus();
            RefreshInspector();
            return;
        }

        // Reaffirm native/test river shader binding on the editor render
        // thread AFTER asynchronous scene adoption and engine initialization.
        // SceneService also restores it for Runtime and headless consumers.
        // This extra editor pass prevents a preload/init ordering failure
        // from silently making both comparison launchers look identical.
        bridge::RestoreRiverCaustics(session_->Scenes().GetScene());
        AdoptOpenedSceneCamera();
        RestoreGovernedMaterialTextures();
        SetEnvironmentWorkspaceActive(false);
        SetTerrainWorkspaceActive(false);
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        SetProjectHubVisible(false);
    }

    void StudioRenderPath::AdoptOpenedSceneCamera()
    {
        if (session_ == nullptr || camera == nullptr)
        {
            return;
        }

        const auto cameraEntity = session_->Documents().LastOpenedCamera();
        const auto& openedScene = session_->Scenes().GetScene();
        const auto* openedCamera =
            openedScene.cameras.GetComponent(cameraEntity);
        if (openedCamera == nullptr)
        {
            // No authored camera in the opened document (common for
            // terrain-only scenes that were never given an explicit
            // Camera entity). Wicked's terrain chunk streaming
            // (wi::terrain::Terrain::Generation_Update, run every real
            // frame from RenderPath3D::Update) evicts and permanently
            // discards any chunk whose distance from the *current*
            // editor camera exceeds its removal radius. Leaving the
            // camera wherever it happened to be from the previous
            // document means a freshly opened terrain scene has its
            // just-loaded, correctly-deserialized chunks evicted and
            // silently replaced with fresh procedural generation before
            // the user ever sees them - which reads as "the terrain
            // didn't save" even though the archive round-trip was
            // correct. Recenter over the terrain's own saved chunk
            // position instead of leaving the stale camera in place.
            AdoptOpenedSceneTerrainFallbackCamera(openedScene);
            return;
        }

        camera->Eye = openedCamera->Eye;
        camera->At = openedCamera->At;
        camera->Up = openedCamera->Up;
        camera->fov = openedCamera->fov;
        camera->zNearP = openedCamera->zNearP;
        camera->zFarP = openedCamera->zFarP;
        camera->focal_length = openedCamera->focal_length;
        camera->aperture_size = openedCamera->aperture_size;
        camera->aperture_shape = openedCamera->aperture_shape;
        camera->width = static_cast<float>(GetInternalResolution().x);
        camera->height = static_cast<float>(GetInternalResolution().y);

        const auto* openedTransform =
            openedScene.transforms.GetComponent(cameraEntity);
        if (openedTransform != nullptr)
        {
            editorCameraTransform_ = *openedTransform;
            camera->TransformCamera(editorCameraTransform_);
        }
        camera->UpdateCamera();
    }

    void StudioRenderPath::AdoptOpenedSceneTerrainFallbackCamera(
        const wi::scene::Scene& openedScene)
    {
        if (camera == nullptr || openedScene.terrains.GetCount() == 0)
        {
            return;
        }

        const wi::terrain::Terrain& terrain = openedScene.terrains[0];
        if (terrain.chunks.empty())
        {
            return;
        }

        // Prefer the chunk at the terrain's own saved center; fall back
        // to whichever loaded chunk is closest to it if that exact
        // coordinate was not generated/saved.
        auto best = terrain.chunks.find(terrain.center_chunk);
        if (best == terrain.chunks.end())
        {
            best = terrain.chunks.begin();
            int bestDist =
                std::max(
                    std::abs(terrain.center_chunk.x - best->first.x),
                    std::abs(terrain.center_chunk.z - best->first.z));
            for (auto it = terrain.chunks.begin();
                 it != terrain.chunks.end();
                 ++it)
            {
                const int dist = std::max(
                    std::abs(terrain.center_chunk.x - it->first.x),
                    std::abs(terrain.center_chunk.z - it->first.z));
                if (dist < bestDist)
                {
                    bestDist = dist;
                    best = it;
                }
            }
        }
        if (best == terrain.chunks.end())
        {
            return;
        }

        const XMFLOAT3 targetPosition = best->second.sphere.center;
        const float radius = std::max(best->second.sphere.radius, 1.0f);
        const XMVECTOR at = XMLoadFloat3(&targetPosition);
        const XMVECTOR eye =
            at +
            XMVectorSet(0.0f, radius * 1.5f, -radius * 2.5f, 0.0f);
        const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        const XMMATRIX view = XMMatrixLookAtLH(eye, at, up);
        editorCameraTransform_.ClearTransform();
        editorCameraTransform_.MatrixTransform(
            XMMatrixInverse(nullptr, view));
        editorCameraTransform_.UpdateTransform();
        camera->TransformCamera(editorCameraTransform_);
        camera->width = static_cast<float>(GetInternalResolution().x);
        camera->height = static_cast<float>(GetInternalResolution().y);
        camera->UpdateCamera();
    }

    void StudioRenderPath::BeginProjectLoad(
        const std::string& descriptorPath)
    {
        if (session_ == nullptr || descriptorPath.empty() ||
            projectLoadingOverlay_.IsBlocking() ||
            wi::jobsystem::IsBusy(projectLoadWorkload_))
        {
            return;
        }

        projectLoadingOverlay_.Begin(
            wi::helper::GetFileNameFromPath(descriptorPath));
        projectHubChrome_.SetVisible(false);
        hubNewProjectNameInput_.SetVisible(false);
        hubNewProjectConfirmButton_.SetVisible(false);
        hubNewProjectCancelButton_.SetVisible(false);

        projectLoadingOverlay_.SetPhase(
            RenegadeProjectLoadingOverlay::Phase::ValidatingProject);
        if (!session_->Projects().OpenProject(descriptorPath))
        {
            projectLoadingOverlay_.Fail(
                "Project validation failed: " + session_->Projects().LastError());
            return;
        }

        auto operation = std::make_shared<ProjectLoadOperation>();
        operation->descriptorPath = descriptorPath;
        operation->startupScenePath = session_->Projects().StartupScenePath();
        operation->project = session_->Projects().PendingProject();
        operation->storyFlowNative = operation->startupScenePath.empty();
        projectLoadingOverlay_.SetPhase(
            RenegadeProjectLoadingOverlay::Phase::PreparingScene);

        projectLoadWorkload_.priority = wi::jobsystem::Priority::Low;
        wi::jobsystem::Execute(
            projectLoadWorkload_,
            [this, operation](wi::jobsystem::JobArgs)
            {
                if (operation->storyFlowNative)
                {
                    std::string resolvedFlow;
                    bridge::FlowDocument flow;
                    if (!bridge::ResolveStoryFlowDocumentPath(
                            operation->project.rootPath,
                            operation->project.projectId,
                            operation->project.startupFlowId,
                            operation->project.startupFlow,
                            resolvedFlow,
                            operation->error) ||
                        !bridge::ReadFlowDocument(
                            resolvedFlow,
                            operation->project.projectId,
                            flow,
                            operation->error))
                    {
                        operation->error =
                            "The Story Flow project home could not be prepared: " +
                            operation->error;
                    }
                }
                else
                {
                    operation->preparedScene = session_->Documents().PrepareOpen(
                        operation->startupScenePath);
                    if (!operation->preparedScene.IsReady())
                    {
                        operation->error = operation->preparedScene.Error().empty()
                            ? "The startup scene could not be prepared."
                            : operation->preparedScene.Error();
                    }
                    else
                    {
                        auto* candidate =
                            operation->preparedScene.MutablePreparedScene();
                        if (candidate != nullptr)
                        {
                            projectLoadingOverlay_.SetPhase(
                                RenegadeProjectLoadingOverlay::Phase::RestoringAssets,
                                0, 0);
                            operation->textureRestore =
                                bridge::RestoreMaterialTextureBindings(
                                    *candidate,
                                    operation->project.rootPath,
                                    operation->project.projectId,
                                    {},
                                    [this](const std::size_t completed,
                                        const std::size_t total)
                                    {
                                        projectLoadingOverlay_.SetPhase(
                                            RenegadeProjectLoadingOverlay::Phase::RestoringAssets,
                                            completed, total);
                                    });
                        }
                    }
                }

                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, operation](std::uint64_t)
                    {
                        CompleteProjectLoad(operation);
                    });
            });
    }

    void StudioRenderPath::CompleteProjectLoad(
        std::shared_ptr<ProjectLoadOperation> operation)
    {
        if (session_ == nullptr || !operation)
            return;

        if (!operation->error.empty())
        {
            session_->Projects().DiscardPendingProject();
            projectLoadingOverlay_.Fail(operation->error);
            return;
        }

        projectLoadingOverlay_.SetPhase(
            RenegadeProjectLoadingOverlay::Phase::Finalising);
        ClearSelectionOutline();
        const bool adopted = operation->storyFlowNative
            ? session_->CommitPendingProjectWithoutScene()
            : session_->CommitPendingProjectScene(
                std::move(operation->preparedScene));
        if (!adopted)
        {
            SyncSelectionOutline();
            projectLoadingOverlay_.Fail(
                session_->Scenes().LastError().empty()
                    ? "The prepared project could not be adopted."
                    : session_->Scenes().LastError());
            return;
        }

        if (!operation->storyFlowNative)
        {
            AdoptOpenedSceneCamera();
        }
        SetEnvironmentWorkspaceActive(false);
        SetTerrainWorkspaceActive(false);
        workspaceTitle_.SetText(
            "RENEGADE STUDIO // " +
            session_->Projects().CurrentProject().name);
        hubMessageLabel_.font.params.color =
            operation->storyFlowNative || operation->textureRestore.succeeded
            ? HologramMuted : WarningAmber;
        hubMessageLabel_.SetText(
            operation->storyFlowNative || operation->textureRestore.succeeded
            ? "PROJECT ONLINE // " + session_->Projects().CurrentProject().descriptorPath
            : "PROJECT ONLINE // GOVERNED RESOURCE WARNING // " +
                operation->textureRestore.error);
        selectedRecentProject_ = -1;
        RefreshProjectHub();
        RefreshAssetBrowser();
        RefreshHierarchy();
        RefreshInspector();
        RefreshStatus();
        SetProjectHubVisible(false);
        projectLoadingOverlay_.SetPhase(
            RenegadeProjectLoadingOverlay::Phase::Ready);
        if((wi::arguments::HasArgument("cloud-formation-preview") &&
            std::filesystem::path(operation->descriptorPath).filename()=="CloudFormationPreview.renegade") ||
           (wi::arguments::HasArgument("cloud-formation-boundary-preview") &&
            std::filesystem::path(operation->descriptorPath).filename()=="CloudFormationBoundaryPreview.renegade") ||
           (wi::arguments::HasArgument("g3-weather-lua-review") &&
            session_->Projects().CurrentProject().projectId=="82f02a47-5e37-422b-aeda-3fb7ad0a9713" &&
            std::filesystem::path(operation->descriptorPath).filename()=="Gate3WeatherLuaReview.renegade") ||
           (wi::arguments::HasArgument("g3-weather-preview") &&
            session_->Projects().CurrentProject().projectId=="720d45ab-37bf-4b8d-a2ab-3b2ab91d97d0" &&
            std::filesystem::path(operation->descriptorPath).filename()=="Gate3WeatherPreview.renegade") ||
           (wi::arguments::HasArgument("g2-final-moonlight-review") &&
            session_->Projects().CurrentProject().projectId=="5af7c70c-5c88-4e8d-905c-d59a4b225b90" &&
            std::filesystem::path(operation->descriptorPath).filename()=="Gate2FinalMoonlightReview.renegade") ||
           (wi::arguments::HasArgument("g2-upper-moonlight-review") &&
            session_->Projects().CurrentProject().projectId=="3d8c144a-7897-48a2-a306-112e74d8fd54" &&
            std::filesystem::path(operation->descriptorPath).filename()=="Gate2UpperMoonlightReview.renegade") ||
           (wi::arguments::HasArgument("g2-lunar-locality-review") &&
            session_->Projects().CurrentProject().projectId=="bb7e3f74-8fa0-430d-8390-934e58421c2e" &&
            std::filesystem::path(operation->descriptorPath).filename()=="Gate2MoonlitLocalityReview.renegade") ||
           (wi::arguments::HasArgument("cloud-motion-preview") &&
            session_->Projects().CurrentProject().projectId=="e2d3e3f4-73a2-452a-b6c3-1d894f281302" &&
            std::filesystem::path(operation->descriptorPath).filename()=="CloudBodyMotionPreview.renegade") ||
           (wi::arguments::HasArgument("cloud-body-preview") &&
            session_->Projects().CurrentProject().projectId=="f39f4b51-1a9e-4ebd-820b-29d5f1409eb1" &&
            std::filesystem::path(operation->descriptorPath).filename()=="CloudBodyStudioPreview.renegade") ||
           (wi::arguments::HasArgument("cloud-body-studio-test") &&
            session_->Projects().CurrentProject().projectId=="9dc8e035-52f9-4474-a319-7465698ae7cd" &&
            std::filesystem::path(operation->descriptorPath).filename()=="CloudBodyStudioTest.renegade"))
            SetEnvironmentWorkspaceActive(true);
        if(std::getenv("RENEGADE_G4_STUDIO_TEST_PROJECT"))SetEnvironmentWorkspaceActive(true);
    }

    void StudioRenderPath::PrepareHubExample(const std::string& descriptorPath)
    {
        if (!session_ || pendingHubExample.valid()) return;
        auto& projects=session_->Projects();
        bridge::ProjectMetadata sourceProject;
        std::string error;
        if (!projects.InspectProject(descriptorPath,sourceProject,error))
        {
            hubMessageLabel_.SetText("Could not read the example. " + error);
            return;
        }
        const auto stock=fs::u8path(wi::helper::GetExecutablePath()).parent_path()/"Examples";
        const auto source=fs::u8path(sourceProject.descriptorPath);
        const auto packageGroup=source.parent_path().parent_path();
        std::error_code ec;
        if (!fs::equivalent(packageGroup,stock/"Arcade",ec) &&
            !fs::equivalent(packageGroup,stock/"Environments",ec)) return;

        for (const auto& recent : projects.RecentProjects())
        {
            bridge::ProjectMetadata candidate;
            if (!projects.InspectProject(recent.descriptorPath,candidate,error) ||
                candidate.projectId!=sourceProject.projectId) continue;
            const auto candidateGroup=fs::u8path(candidate.descriptorPath).parent_path().parent_path();
            if (fs::equivalent(candidateGroup,stock/"Arcade",ec) ||
                fs::equivalent(candidateGroup,stock/"Environments",ec)) continue;
            const auto existing=recent.descriptorPath;
            if (projects.RememberProject(existing,error))
            {
                SelectRecentProject(0);
                hubMessageLabel_.SetText("Example selected. Choose OPEN PROJECT to continue.");
            }
            return;
        }
        const auto* profile=_wgetenv(L"USERPROFILE");
        if (!profile || !*profile)
        {
            hubMessageLabel_.SetText("Could not find your Documents folder for editable examples.");
            return;
        }
        const auto library=fs::path(profile)/"Documents"/"Renegade Projects"/"Examples";
        const auto parent=fs::weakly_canonical(library/packageGroup.filename(),ec);
        const auto stockRoot=fs::canonical(stock,ec);
        auto outsideExamples=[&] {
            for (auto ancestor=parent; !ancestor.empty(); ancestor=ancestor.parent_path())
            {
                if (ancestor==stockRoot) return false;
                if (ancestor==ancestor.root_path()) break;
            }
            return true;
        };
        if (parent.empty() || ec || !outsideExamples())
        {
            hubMessageLabel_.SetText("Choose an installation outside your editable examples folder.");
            return;
        }
        const auto destination=parent/source.parent_path().filename();
        hubMessageLabel_.SetText("Preparing " + sourceProject.name + " for editing...");
        pendingHubExample=std::async(std::launch::async,[source,parent,destination,id=sourceProject.projectId] {
            EditableExampleResult result;
            result.projectId=id;
            const auto descriptor=destination/source.filename();
            if (!fs::exists(descriptor))
            {
                fs::path staging;
                try
                {
                    fs::create_directories(parent);
                    const auto candidate=parent/(".rg-"+bridge::GenerateStableId().substr(0,8));
                    if (!fs::create_directory(candidate))
                        throw std::runtime_error("Temporary example folder is already in use.");
                    staging=candidate;
                    fs::copy(source.parent_path(),staging,fs::copy_options::recursive);
                    std::error_code installed;
                    fs::rename(staging,destination,installed);
                    if (installed && !fs::is_regular_file(descriptor)) throw fs::filesystem_error(
                        "Could not publish editable example",staging,destination,installed);
                }
                catch (const std::exception& failure) { result.error=failure.what(); }
                if (!staging.empty())
                {
                    std::error_code cleanup;
                    fs::remove_all(staging,cleanup);
                }
            }
            if (result.error.empty()) result.descriptor=descriptor.u8string();
            return result;
        });
    }

    void StudioRenderPath::PollHubExample()
    {
        if (!pendingHubExample.valid() ||
            pendingHubExample.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        EditableExampleResult result;
        try { result=pendingHubExample.get(); }
        catch (const std::exception& failure) { result.error=failure.what(); }
        if (!session_) return;
        auto& projects=session_->Projects();
        bridge::ProjectMetadata metadata;
        if (result.error.empty() && projects.InspectProject(result.descriptor,metadata,result.error))
        {
            if (metadata.projectId!=result.projectId)
                result.error="The editable example location contains a different project.";
            else if (projects.RememberProject(result.descriptor,result.error))
            {
                if (projectHubVisible_) SelectRecentProject(0);
                hubMessageLabel_.SetText("Example selected. Choose OPEN PROJECT to continue.");
                return;
            }
        }
        hubMessageLabel_.SetText("Could not prepare editable example. " + result.error);
    }

    void StudioRenderPath::OpenProjectDescriptor(const std::string& descriptorPath)
    {
        const auto source=fs::u8path(descriptorPath);
        const auto stock=fs::u8path(wi::helper::GetExecutablePath()).parent_path()/"Examples";
        const auto group=source.parent_path().parent_path();
        std::error_code ec;
        if (fs::equivalent(group,stock/"Arcade",ec) || fs::equivalent(group,stock/"Environments",ec))
            PrepareHubExample(descriptorPath);
        else
            BeginProjectLoad(descriptorPath);
    }

    void StudioRenderPath::OpenSelectedRecentProject()
    {
        if (session_ == nullptr || selectedRecentProject_ < 0)
        {
            return;
        }

        const auto& recent = session_->Projects().RecentProjects();
        const auto index = static_cast<std::size_t>(selectedRecentProject_);
        if (index >= recent.size())
        {
            return;
        }

        const std::string descriptorPath = recent[index].descriptorPath;
        RequestSceneReplacement(
            [this, descriptorPath]()
            {
                OpenProjectDescriptor(descriptorPath);
            });
    }

    void StudioRenderPath::ReturnToProjectHub()
    {
        if (session_ == nullptr)
        {
            return;
        }

        RequestSceneReplacement(
            [this]()
            {
                selectedRecentProject_ = -1;
                hubMessageLabel_.font.params.color = HologramMuted;
                hubMessageLabel_.SetText(
                    "PROJECT HUB ONLINE // SELECT AN OPERATION");
                RefreshProjectHub();
                SetProjectHubVisible(true);
            });
    }

    void StudioRenderPath::SelectRecentProject(const std::size_t index)
    {
        if (session_ == nullptr ||
            index >= session_->Projects().RecentProjects().size())
        {
            return;
        }

        selectedRecentProject_ = static_cast<int>(index);
        RefreshProjectHub();
    }

    void StudioRenderPath::SetProjectHubVisible(const bool visible)
    {
        if (visible && flyCameraActive_)
        {
            flyCameraActive_ = false;
            wi::input::HidePointer(false);
        }

        projectHubVisible_ = visible;
        workspaceLayoutDirty_ = true;
        if (visible)
        {
            modelImportPanel_.SetVisible(false);
            modelImportCandidate_.reset();
            modelImportPreviewImage_.SetImage({});
            modelImportPreview_.reset();
        }
        projectHubPanel_.SetVisible(false);
        projectHubChrome_.SetVisible(visible);
        if (!visible)
        {
            hubNewProjectMode_ = false;
            projectHubChrome_.SetNewProjectMode(false);
        }
        hubNewProjectNameInput_.SetVisible(visible && hubNewProjectMode_);
        if(visible)lightPicker_.SetVisible(false);
        hubNewProjectConfirmButton_.SetVisible(visible && hubNewProjectMode_);
        hubNewProjectCancelButton_.SetVisible(visible && hubNewProjectMode_);
        // Stock workspace surfaces stay hidden. RenegadeStudioChrome owns the
        // shell, while the opaque Inspector host schedules the functional
        // controls rendered by Renegade subclasses.
        toolbarPanel_.SetVisible(false);
        hierarchyPanel_.SetVisible(false);
        inspectorPanel_.SetVisible(!visible);
        hierarchySearch_.SetVisible(!visible);
        contentPanel_.SetVisible(false);
        studioChrome_.SetVisible(!visible);

        // The stock overlay collides with Renegade's owned shell. Live FPS is
        // rendered by RenegadeStudioChrome's status bar instead and therefore
        // hides automatically with the rest of the workspace on Project Hub.
        if (diagnostics_ != nullptr)
        {
            diagnostics_->active = false;
        }

        if (!visible)
        {
            RefreshHierarchy();
            RefreshInspector();
            RefreshStatus();
        }
    }

    void StudioRenderPath::SyncGizmoSelection()
    {
        // Undo/delete/reopen can remove the group being edited without another
        // viewport click. Never leave an orphaned "Finish Editing" mode behind.
        if(session_ && editingAssembly_!=wi::ecs::INVALID_ENTITY &&
            (editingSceneRevision_!=session_->Scenes().Revision() ||
             !bridge::IsSceneAssembly(session_->Scenes().GetScene(),editingAssembly_)))
            editingAssembly_=wi::ecs::INVALID_ENTITY;

        if(riverGizmoPreview_)
        {
            if(session_ && riverGizmoPreviewRevision_==session_->Scenes().Revision())
                riverGizmoPreview_->Restore();
            riverGizmoPreview_.reset();
        }
        gizmoSuppressedForCameraView_ = false;
        gizmo_.selected.clear();
        gizmo_.selectedEntitiesNonRecursive.clear();
        gizmoEntity_ = wi::ecs::INVALID_ENTITY;
        gizmoDragActive_ = false;

        if (environmentWorkspaceActive_ || session_ == nullptr ||
            !session_->Selection().HasSelection())
        {
            return;
        }

        const auto entity = session_->Selection().SelectedEntity();
        auto& scene = session_->Scenes().GetScene();
        if (terrainWorkspaceActive_ && vegetationWorkspace_ && scene.terrains.Contains(entity))
        {
            gizmoSelectionRevision_=session_->Selection().Revision();
            return;
        }
        const auto* transform = scene.transforms.GetComponent(entity);
        if (transform == nullptr)
        {
            return;
        }

        gizmoSelectionRevision_=session_->Selection().Revision();
        selectionTransformsBefore_.clear();
        // A single zone has six face handles. Editing its local bounds keeps the
        // placement transform and the aspect ratio of any attached artwork intact.
        if (gizmo_.isScalator && session_->Selection().Entities().size() == 1 &&
            bridge::zones::IsZone(scene, entity))
            return;
        gizmo_.scene=&scene;
        for(auto e:bridge::SelectionRoots(scene,session_->Selection().Entities())) {
            wi::scene::PickResult selected;selected.entity=e;
            gizmo_.selected.push_back(selected);
            gizmo_.selectedEntitiesNonRecursive.push_back(e);
            selectionTransformsBefore_.push_back({e,bridge::CaptureTransform(*scene.transforms.GetComponent(e))});
        }
        gizmo_.PreTranslate();
        if(!selectionTransformsBefore_.empty()) {
            gizmoEntity_=selectionTransformsBefore_.back().first;
            gizmoTransformBefore_=selectionTransformsBefore_.back().second;
        }
    }

    void StudioRenderPath::ClearSelectionOutline() noexcept
    {
        if (session_ != nullptr)
        {
            auto& scene = session_->Scenes().GetScene();
            const std::size_t count = std::min(
                outlinedEntities_.size(), outlinedEntityPreviousStencils_.size());
            for (std::size_t index = 0; index < count; ++index)
            {
                auto* object = scene.objects.GetComponent(outlinedEntities_[index]);
                if (object != nullptr)
                    object->SetUserStencilRef(outlinedEntityPreviousStencils_[index]);
            }
        }
        outlinedSelection_ = wi::ecs::INVALID_ENTITY;
        outlinedEntities_.clear();
        outlinedEntityPreviousStencils_.clear();
    }

    void StudioRenderPath::SyncSelectionOutline()
    {
        if (environmentWorkspaceActive_)
        {
            ClearSelectionOutline();
            return;
        }
        const auto selected = session_ != nullptr
            ? session_->Selection().SelectedEntity()
            : wi::ecs::INVALID_ENTITY;
        if (terrainWorkspaceActive_ && vegetationWorkspace_ && session_ &&
            session_->Scenes().GetScene().terrains.Contains(selected))
        {
            if (outlinedSelection_ != wi::ecs::INVALID_ENTITY) ClearSelectionOutline();
            return;
        }
        if (session_ && selected == outlinedSelection_ && outlineSelectionRevision_ == session_->Selection().Revision())
            return;

        ClearSelectionOutline();
        if (session_ == nullptr || selected == wi::ecs::INVALID_ENTITY)
            return;

        auto& scene = session_->Scenes().GetScene();
        outlineSelectionRevision_=session_->Selection().Revision();
        for(size_t i=0;i<scene.objects.GetCount();++i) {
            auto e=scene.objects.GetEntity(i);
            bool included=session_->Selection().Contains(e);
            for(auto root:session_->Selection().Entities())
                included=included || scene.Entity_IsDescendant(e,root);
            if(!included)continue;
            auto& object=scene.objects[i];
            outlinedEntities_.push_back(e);
            outlinedEntityPreviousStencils_.push_back(object.userStencilRef);
            object.SetUserStencilRef(SelectionStencilReference);
        }
        outlinedSelection_=selected;
    }

    void StudioRenderPath::SaveSceneAfterTransientCleanup(
        const std::string& scenePath,
        std::function<void(bool)> completion)
    {
        if (session_ == nullptr)
        {
            if (completion)
                completion(false);
            return;
        }

        if (detail::CreatorAssetDragPreviewBlocksSave())
        {
            detail::ClearCreatorAssetDragPreview();
            studioChrome_.SetStatusText(
                "SAVE // WAITING FOR TRANSIENT ASSET PREVIEW CLEANUP");
            wi::eventhandler::Subscribe_Once(
                wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, scenePath, completion](std::uint64_t)
                {
                    SaveSceneAfterTransientCleanup(scenePath, completion);
                });
            return;
        }

        // Lightning bolts and cloud-flash radiance are transient preview-only effects.
        // Never serialize their ephemeral mesh entities or GPU weather fields.
        auto& savingScene=session_->Scenes().GetScene();
        studioForkLightning_.Reset(savingScene);
        studioSheetLightning_.Reset(savingScene);
        renegade::runtime::ThunderAudio().Reset();
        ClearSelectionOutline();
        const bool saved = session_->SaveScene(scenePath);
        SyncSelectionOutline();
        RefreshStatus();
        RefreshInspector();
        if (completion)
            completion(saved);
    }

    void StudioRenderPath::SaveScene()
    {
        if (session_ == nullptr)
            return;

        const std::string scenePath = session_->Scenes().CurrentPath();
        if (scenePath.empty())
        {
            SaveSceneAs();
            return;
        }

        StopSunPreview(true);
        SaveSceneAfterTransientCleanup(scenePath);
    }

    void StudioRenderPath::SaveSceneAs(
        std::function<void(bool)> completion)
    {
        if (session_ == nullptr)
        {
            if (completion)
                completion(false);
            return;
        }

        StopSunPreview(true);

        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::SAVE;
        params.description = "Renegade Scene (.wiscene)";
        params.extensions.push_back("wiscene");
        wi::helper::FileDialog(
            params,
            [this, completion](const std::string& selectedPath)
            {
                const std::string scenePath =
                    wi::helper::ForceExtension(selectedPath, "wiscene");
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, scenePath, completion](std::uint64_t)
                    {
                        SaveSceneAfterTransientCleanup(
                            scenePath,
                            completion);
                    });
            },
            [completion]()
            {
                if (completion)
                    completion(false);
            });
    }

    void StudioRenderPath::ReopenScene()
    {
        if (session_ == nullptr)
        {
            return;
        }

        const std::string scenePath = session_->Scenes().CurrentPath();
        if (scenePath.empty())
        {
            session_->ReloadScene();
            RefreshStatus();
            return;
        }

        RequestSceneReplacement(
            [this, scenePath]()
            {
                BeginOpenScene(scenePath);
            });
    }

    void StudioApplication::SetStartupScene(std::string filePath)
    {
        if (!filePath.empty())
        {
            startupScene_ = std::move(filePath);
        }
    }

    void StudioApplication::PrepareProvingGround()
    {
        if (wi::helper::FileExists(startupScene_) &&
            session_.LoadScene(startupScene_))
        {
            return;
        }

        session_.Scenes().CreateProvingGround();
        session_.SaveScene(startupScene_);
    }

    void StudioApplication::SetExitRequestHandler(std::function<void()> handler)
    {
        renderer_.SetExitRequestHandler(std::move(handler));
    }

    void StudioApplication::RequestExit()
    {
        renderer_.RequestExit();
    }

    void StudioApplication::UpdateCloudBodySelfTest()
    {
        // The desktop material regression opens a disposable scene-first project.
        // Project Home adopts its startup scene before switching to Story Flow.
        // Return that already-loaded scene to the real editor for background QA.
        if (wi::arguments::HasArgument("character-texture-review") &&
            GetActivePath() == &storyFlowRenderer_ && session_.Projects().HasProject() &&
            !session_.Scenes().CurrentPath().empty()) {
            storyFlowIntegration_.RequestLevelEditor();
            return;
        }
        // The opt-in terrain controller must keep ticking after Project Home routing.
        if(std::getenv("RENEGADE_TERRAIN_PROP_PROOF_PROJECT") && std::getenv("RENEGADE_TERRAIN_PROP_PROOF_LOG")){
            storyFlowIntegration_.RequestLevelEditor();
            if(GetActivePath()!=&renderer_)ActivatePath(&renderer_);
            renderer_.SetLevelWorkspaceActive(true);return;
        }
        if(cloudBodySelfTestOpened_ || !wi::arguments::HasArgument("cloud-body-studio-test") ||
            !wi::arguments::HasArgument("cloud-studio-replay-audit") ||
            !wi::arguments::HasArgument("cloud-studio-replay-audit-exit") ||
            GetActivePath()!=&storyFlowRenderer_ || !session_.Projects().HasProject()) return;
        const auto& project=session_.Projects().CurrentProject();
        if(project.projectId!="9dc8e035-52f9-4474-a319-7465698ae7cd" ||
            std::filesystem::path(project.descriptorPath).filename()!="CloudBodyStudioTest.renegade") return;
        cloudBodySelfTestOpened_=true;
        // Same native document/session adoption as Story Flow's Open Level.
        // Refuse dirty scene replacement, even inside the disposable fixture.
        const auto path=std::filesystem::path(project.rootPath)/"Content/Scenes/Main.wiscene";
        if(session_.Commands().IsDirty() || !session_.LoadScene(path.generic_string()))
        {
            wi::backlog::post("Cloud self-test: native Level open FAILED",wi::backlog::LogLevel::Error);
#ifdef _WIN32
            PostQuitMessage(112);
#endif
            return;
        }
        renderer_.PrepareCloudBodySelfTestView();
        storyFlowIntegration_.RequestLevelEditor();
        wi::backlog::post("Cloud self-test: startup Level opened through native session pipeline");
    }

    void StudioApplication::Initialize()
    {
        wi::Application::Initialize();

        infoDisplay.active = true;
        infoDisplay.watermark = false;
        infoDisplay.device_name = false;
        infoDisplay.resolution = false;
        infoDisplay.logical_size = false;
        infoDisplay.colorspace = false;
        infoDisplay.fpsinfo = false;
        infoDisplay.size = 14;

        session_.Projects().Initialize("Saved/RenegadeStudio.ini");
        if(const char* review=std::getenv("RENEGADE_WATERFALL_REVIEW_SCENE"))SetStartupScene(review);
        PrepareProvingGround();

        renderer_.BindSession(session_);
        renderer_.BindDiagnostics(infoDisplay);
        renderer_.init(canvas);
        renderer_.Load();
        // The Screen Designer observes Runtime's existing read-only loopback
        // diagnostic cache; it never writes gameplay or invents sample values.
        screenEditorRenderer_.SetLiveRuntimeProbe([this]()
        {return renderer_.RuntimePeerSnapshot();});

        screenEditorRenderer_.OnSetGameplayAttributes([this](const std::string& id,const std::string& path,std::string& error)
        {
            if(session_.Projects().HasPendingProject()){error="Finish the project switch before attaching gameplay profiles.";return false;}
            auto& projects=static_cast<bridge::ProjectService&>(session_.Projects());
            if(!projects.SetGameplayAttributes(id,path)){error=projects.LastError();return false;}
            error.clear();return true;
        });
        screenEditorRenderer_.OnSetProjectHud([this](const bridge::StableId& id,const std::string& path,std::string& error)
        {
            if(session_.Projects().HasPendingProject())
            {error="Finish the project switch before changing HUD settings.";return false;}
            auto& projects=static_cast<bridge::ProjectService&>(session_.Projects());
            if(!projects.SetDefaultHud(id,path)){error=projects.LastError();return false;}
            error.clear();return true;
        });
        screenEditorRenderer_.OnSetProjectInventory([this](const bridge::StableId& id,const std::string& path,std::string& error)
        {
            if(session_.Projects().HasPendingProject() || !session_.Projects().HasProject()) {
                error="Finish the project switch before changing Inventory Screen settings.";
                return false;
            }
            const auto& project=session_.Projects().CurrentProject();
            return bridge::SetInventoryScreenAssignment(project.rootPath,project.projectId,id,path,error);
        });
        screenEditorRenderer_.OnReadProjectInventory([this]() -> bridge::StableId
        {
            if(session_.Projects().HasPendingProject() || !session_.Projects().HasProject())return {};
            const auto& project=session_.Projects().CurrentProject();
            bridge::InventoryScreenAssignment selected;
            std::string error;
            if(bridge::ReadInventoryScreenAssignment(project.rootPath,project.projectId,selected,error))
                return selected.screenId;
            return {};
        });

        storyFlowIntegration_.OnScreenEditorOpen(
            [this](const StoryFlowScreenEditorHandoff& handoff)
            {
                if (!session_.Projects().HasProject()) return;
                const auto& project = session_.Projects().CurrentProject();
                std::string error;
                if (!screenEditorRenderer_.OpenScreen(
                        handoff, project.rootPath, project.projectId, error))
                {
                    wi::backlog::post(
                        "Renegade Screen Editor: " + error,
                        wi::backlog::LogLevel::Error);
                    return;
                }
                screenEditorRenderer_.SetGameplayAttributeDocumentReference(project.attributeDocumentId,project.attributeDocument);
                screenEditorRenderer_.SetBindingActorCatalogue(
                    bridge::CollectScreenBindingActors(session_.Scenes().GetScene()));
                storyFlowIntegration_.RequestScreenEditor();
            });
        screenEditorRenderer_.OnReturnRequested([this]()
        {
            if(returnToDialogue_){
                returnToDialogue_=false;storyFlowIntegration_.RequestLevelEditor();
                renderer_.OpenDialogueEditor();return;
            }
            storyFlowIntegration_.RequestStoryFlow();
        });
        renderer_.OnDialogueDisplayEditor([this](const std::string& id,const std::string& path){
            if(!session_.Projects().HasProject())return;
            const auto& project=session_.Projects().CurrentProject();
            StoryFlowScreenEditorHandoff handoff;std::string error;
            if(!BuildStandaloneScreenEditorHandoff(project.rootPath,project.projectId,id,path,handoff,error)||
                !screenEditorRenderer_.OpenScreen(handoff,project.rootPath,project.projectId,error)){
                wi::backlog::post("Dialogue display editor: "+error,wi::backlog::LogLevel::Error);
                renderer_.OpenDialogueEditor();return;
            }
            returnToDialogue_=true;storyFlowIntegration_.RequestScreenEditor();
        });
        ActivatePath(&renderer_);
    }
}

namespace renegade::studio
{
    XMFLOAT4 StudioRenderPath::PlayerCameraPreviewBounds() const noexcept
    {
        const float maxWidth=std::max(0.0f,std::min((viewportBounds_.z-viewportBounds_.x)-24.0f,
            ((viewportBounds_.w-viewportBounds_.y)-54.0f)*16.0f/9.0f));
        const float width=std::min(playerCameraPreviewWidth_,maxWidth);
        const float height=playerCameraPreviewCollapsed_ ? 0.0f : width*9.0f/16.0f;
        return XMFLOAT4(viewportBounds_.z-width-12,viewportBounds_.w-height-42,
            viewportBounds_.z-12,viewportBounds_.w-12);
    }
    void StudioRenderPath::UpdatePlayerCameraPreview(float dt)
    {
        playerCameraPreviewHeaderPressed_=false;
        const bool wasVisible=playerCameraPreviewVisible_;
        playerCameraPreviewVisible_=false;
        if(!wi::input::Down(wi::input::MOUSE_BUTTON_LEFT)) playerCameraPreviewResizing_=false;
        if(!session_ || projectHubVisible_ || sceneOpenInProgress_ || pathTracePreviewActive_ ||
            assemblyPanel_.IsVisible() || handGripPanel_.IsVisible() || modelImportPanel_.IsVisible() ||
            !session_->Projects().HasProject()) return;
        auto& source=session_->Scenes().GetScene();
        // A camera preview can only be visible for the selected Player Start.
        // Reject all other selections before scanning the scene's metadata.
        const auto selectedPreviewEntity=session_->Selection().SelectedEntity();
        if(selectedPreviewEntity==wi::ecs::INVALID_ENTITY ||
            !bridge::IsPlayerStart(source,selectedPreviewEntity))return;
        const auto resolved=ResolveStudioPlayerStart(source,session_->Scenes().Revision(),session_->Commands().Revision());
        if(resolved.resolution!=bridge::PlayerStartResolution::Success ||
            session_->Selection().SelectedEntity()!=resolved.start.entity ||
            !session_->Scenes().IsHierarchyVisible(resolved.start.entity)) return;
        playerCameraPreviewVisible_=true;
        if(!wasVisible)
            playerCameraPreviewCollapsed_=session_->Projects().GetEditorPreference("player_camera_preview_collapsed",false);
        const auto bounds=PlayerCameraPreviewBounds();
        const auto pointer=wi::input::GetPointer();
        const bool resizeHandle=!playerCameraPreviewCollapsed_ &&
            pointer.x>=bounds.x && pointer.x<bounds.x+24 && pointer.y>=bounds.y && pointer.y<bounds.y+30;
        if(resizeHandle && wi::input::Press(wi::input::MOUSE_BUTTON_LEFT)) {
            playerCameraPreviewResizing_=true;
            playerCameraPreviewResizeStartWidth_=bounds.z-bounds.x;
            playerCameraPreviewResizeStartPointer_=pointer;
        }
        if(playerCameraPreviewResizing_) {
            playerCameraPreviewHeaderPressed_=true;
            const float dx=pointer.x-playerCameraPreviewResizeStartPointer_.x;
            const float dy=pointer.y-playerCameraPreviewResizeStartPointer_.y;
            constexpr float ratio=9.0f/16.0f;
            const float maximum=std::max(0.0f,std::min((viewportBounds_.z-viewportBounds_.x)-24.0f,
                ((viewportBounds_.w-viewportBounds_.y)-54.0f)/ratio));
            playerCameraPreviewWidth_=std::clamp(playerCameraPreviewResizeStartWidth_-(dx+dy*ratio)/(1+ratio*ratio),
                std::min(240.0f,maximum),maximum);
        }
        if(!resizeHandle && !playerCameraPreviewResizing_ && bounds.z-bounds.x>=120 &&
            pointer.x>=bounds.x && pointer.x<bounds.z &&
            pointer.y>=bounds.y && pointer.y<bounds.y+30 &&
            wi::input::Press(wi::input::MOUSE_BUTTON_LEFT)) {
            playerCameraPreviewHeaderPressed_=true;
            playerCameraPreviewCollapsed_=!playerCameraPreviewCollapsed_;
            session_->Projects().SetEditorPreference("player_camera_preview_collapsed",playerCameraPreviewCollapsed_);
        }
        if(playerCameraPreviewCollapsed_) return;
        if(!wasVisible) { playerCameraPreviewKey_.clear(); playerCameraPreviewPendingKey_.clear(); }
        const auto& project=session_->Projects().CurrentProject();
        const auto& start=resolved.start;
        const auto& settings=start.settings;
        std::ostringstream key;
        key.precision(9);
        key<<project.projectId<<':'<<session_->Scenes().Revision()<<':'<<start.entity<<':'
            <<session_->Commands().UndoCount()<<':'<<session_->Commands().RedoCount()<<':'
            <<start.transform.translation.x<<':'<<start.transform.translation.y<<':'<<start.transform.translation.z<<':'
            <<start.transform.rotation.x<<':'<<start.transform.rotation.y<<':'<<start.transform.rotation.z<<':'<<start.transform.rotation.w<<':'
            <<settings.eyeHeight<<':'<<settings.firstPersonArmsAssetId<<':'
            <<settings.primaryEquipmentAssetId<<':'<<settings.offHandEquipmentAssetId;
        if(key.str()!=playerCameraPreviewPendingKey_) {
            playerCameraPreviewPendingKey_=key.str();
            playerCameraPreviewRefreshDelay_=playerCameraPreviewKey_.empty() ? 0 : 0.2f;
        }
        playerCameraPreviewRefreshDelay_-=std::max(0.0f,dt);
        if(playerCameraPreviewPendingKey_!=playerCameraPreviewKey_ && playerCameraPreviewRefreshDelay_<=0) {
            playerCameraPreviewKey_=playerCameraPreviewPendingKey_;
            auto prepared=std::make_unique<bridge::PlayerCameraPreviewService>();
            if(prepared->Prepare(source,start,project.rootPath,project.projectId,playerCameraPreviewError_))
                playerCameraPreview_=std::move(prepared);
            else {
                playerCameraPreview_.reset();
                if (playerCameraPreviewError_ == "Preview deferred until terrain generation settles") {
                    playerCameraPreviewKey_.clear();
                    playerCameraPreviewRefreshDelay_ = 0.25f;
                }
            }
        }
        if(playerCameraPreview_ && playerCameraPreview_->NeedsRender()) {
            playerCameraPreview_->PreUpdate();
            playerCameraPreview_->Update(0);
        }
    }
    void StudioRenderPath::DrawPlayerCameraPreview(const wi::graphics::CommandList cmd) const
    {
        if(!playerCameraPreviewVisible_) return;
        const auto bounds=PlayerCameraPreviewBounds();
        if(bounds.z-bounds.x<120) return;
        wi::image::Params panel;
        panel.pos=XMFLOAT3(bounds.x-1,bounds.y-1,0);
        panel.siz=XMFLOAT2(bounds.z-bounds.x+2,bounds.w-bounds.y+2);
        panel.color=wi::Color(51,214,255,255);
        wi::image::Draw(nullptr,panel,cmd);
        panel.pos=XMFLOAT3(bounds.x,bounds.y,0);
        panel.siz=XMFLOAT2(bounds.z-bounds.x,bounds.w-bounds.y);
        panel.color=wi::Color(16,22,30,255);
        wi::image::Draw(nullptr,panel,cmd);
        wi::font::Params title;
        title.posX=bounds.x+(playerCameraPreviewCollapsed_ ? 10 : 30); title.posY=bounds.y+6; title.size=13;
        title.color=wi::Color(180,231,244,255);
        wi::font::Draw(playerCameraPreviewCollapsed_ ? "[+] PLAYER CAMERA PREVIEW" : "[-] PLAYER CAMERA PREVIEW",title,cmd);
        if(playerCameraPreviewCollapsed_) return;
        title.posX=bounds.x+7;
        wi::font::Draw("/",title,cmd);
        if(playerCameraPreview_ && playerCameraPreview_->GetRenderResult3D().IsValid()) {
            wi::image::Params picture;
            picture.pos=XMFLOAT3(bounds.x,bounds.y+30,0);
            picture.siz=XMFLOAT2(bounds.z-bounds.x,bounds.w-bounds.y-30);
            picture.color=wi::Color::White();
            wi::image::Draw(&playerCameraPreview_->GetRenderResult3D(),picture,cmd);
        } else {
            title.posY=bounds.y+44; title.size=12;
            wi::font::Draw("Preview unavailable: check equipped presentation.",title,cmd);
        }
    }
}
