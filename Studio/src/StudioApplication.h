#include <set>
#include <functional>
#include "renegade/bridge/ModelImportCandidateService.h"
#pragma once
#include "StartupFrameActivity.h"
#include "DialogueEditorWindow.h"
#include "StudioUiPolicy.h"
#include "renegade/bridge/ZoneService.h"
#include "renegade/bridge/SceneAssemblyService.h"
#include "renegade/bridge/PlaceableWaterfallRenderer.h"
#include "renegade/bridge/RiverFlowRenderer.h"
#include "renegade/bridge/EquipmentActionState.h"
#include "renegade/bridge/RiverTerrainLayerService.h"
#include "renegade/bridge/ProjectileAssetService.h"

#include <array>
#include <map>
#include "ModelImportPreview.h"
#include "LightPickerWindow.h"
#include "StudioColourWheel.h"
#include "StudioTextureDrag.h"
#include "ParticlePickerWindow.h"
#include "renegade/bridge/PlayerCameraPreviewService.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <WickedEngine.h>
#include <Translator.h>

#include "renegade/bridge/StudioSession.h"
#include "renegade/bridge/ModelImportCommitService.h"
#include "renegade/bridge/AssetBrowserService.h"
#include "renegade/bridge/LightService.h"
#include "renegade/bridge/CameraService.h"
#include "renegade/bridge/VehicleCockpitCamera.h"
#include "renegade/bridge/AudioService.h"
#include "renegade/bridge/DiagnosticService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/PlayerViewGripService.h"
#include "renegade/bridge/DecalProbeService.h"
#include "renegade/bridge/MaterialService.h"
#include "renegade/bridge/ImpactSurface.h"
#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/SceneComponentService.h"
#include "renegade/bridge/InventoryItemCatalogueService.h"
#include "renegade/bridge/InventoryPickupAuthoringService.h"
#include "renegade/bridge/InventoryLootAuthoringService.h"
#include "renegade/bridge/RenderSettingsService.h"
#include "renegade/bridge/RenderLutService.h"
#include "renegade/bridge/LightmapBakeService.h"
#include "renegade/bridge/OceanService.h"
#include "renegade/bridge/PrecipitationService.h"
#include "renegade/bridge/LightningAuthoringService.h"
#include "../../Runtime/src/RuntimeForkLightning.h"
#include "renegade/bridge/WeatherTransitionService.h"
#include "renegade/bridge/SunService.h"
#include "renegade/bridge/NightSkyService.h"
#include "renegade/bridge/MoonService.h"
#include "renegade/bridge/ShootingStarsService.h"
#include "renegade/bridge/TerrainService.h"
#include "renegade/bridge/RiverSplineService.h"
#include "renegade/bridge/RiverUnderwaterService.h"
#include "InspectorSectionFramework.h"
#include "RenegadeStudioChrome.h"
#include "RenegadeAssistantDock.h"
#include "RenegadePhysicsLabStudioChrome.h"
#include "RenegadeProjectHub.h"
#include "RenegadeProjectLoadingOverlay.h"
#include "RenegadeStoryFlowRenderPath.h"
#include "RenegadeScreenEditorRenderPath.h"
#include "StoryFlowStudioIntegration.h"
#include "TestLevelRuntimeProcess.h"

namespace renegade::bridge { class SurfaceMapping; }

namespace renegade::studio
{
    class StudioRenderPath : public wi::RenderPath3D_PathTracing
    {
    public:
        void OnDialogueDisplayEditor(std::function<void(const std::string&,const std::string&)> callback)
        { dialogueDisplayEditor_ = std::move(callback); }
        void OpenDialogueEditor()
        { if(session_) dialogueEditor_.Open(*session_,*this); }
        void SetLevelWorkspaceActive(bool active) noexcept { levelWorkspaceActive_ = active; }
        void SetStartupHubInputBlocked(bool blocked) noexcept
        { projectHubChrome_.SetStartupInputBlocked(blocked); }
        void SetStartupDeveloperIdentity(const std::string& identity)
        { projectHubChrome_.SetDeveloperIdentity(identity); }
        [[nodiscard]] bool SceneOverlaysVisible() const noexcept
        {
            return !cockpitPreviewCamera_ && CurrentSceneOverlayState().Visible();
        }
        [[nodiscard]] ui::SceneOverlayState CurrentSceneOverlayState() const noexcept
        {
            const bool tool = dialogueEditor_.IsVisible() || dialogueFrameSuspended_ ||
                lightPicker_.IsVisible() || particlePicker_.IsVisible() || lightPickerFrameSuspended_ ||
                modelImportPanel_.IsVisible() || assemblyPanel_.IsVisible() ||
                assemblyHandPanel_.IsVisible() || assemblyFirearmPanel_.IsVisible() ||
                handGripPanel_.IsVisible() || equipmentPanel_.IsVisible() || weaponWorkspacePanel_.IsVisible() ||
                weaponProjectilePanel_.IsVisible() || projectileCreatePanel_.IsVisible() ||
                projectileTimingPanel_.IsVisible() || launchSocketPanel_.IsVisible() ||
                pickupPanel_.IsVisible() || lootPanel_.IsVisible() || scenePrefabSavePanel_.IsVisible();
            return ui::SceneOverlayState{levelWorkspaceActive_,projectHubVisible_,
                projectLoadingOverlay_.IsVisible(),testLevelRuntime_.IsActive() || testLevelFrameSuspended_,
                studioChrome_.IsPhysicsLabActive(),tool};
        }
        [[nodiscard]] bool SceneOverlayInputAllowed(const XMFLOAT4& pointer) const noexcept
        {
            return !mapping_.active && !materialDrop_.source && SceneOverlaysVisible() && !scenePopupInputCaptured_ &&
                !studioChrome_.HasOpenMenuPopup() && !GetGUI().IsTyping() &&
                IsPointerOverViewport(pointer);
        }
        void ComposeUiForeground(wi::graphics::CommandList cmd) const;
        void SelectViewportObject(wi::ecs::Entity entity,bool toggle) {
            SelectSceneObject(entity,toggle);
            RefreshHierarchy();QueueInspectorRefresh();
        }

        void BindSession(bridge::StudioSession& session) noexcept;
        void PrepareCloudBodySelfTestView();
        void SetExitRequestHandler(std::function<void()> handler);
        void RequestExit();
        void UpdateLiveDiagnostics(const char* outerWorkspace);
        [[nodiscard]] std::string RuntimePeerSnapshot() const
        {return diagnosticService_.ReadPeerSnapshot();}
        void BindDiagnostics(
            wi::Application::InfoDisplayer& diagnostics) noexcept;
        void DeleteGPUResources() override;
        void Load() override;
        void PreRender() override;
        void Render() const override;
        void ResizeBuffers() override;
        void Update(float dt) override;
        void Compose(wi::graphics::CommandList cmd) const override;
        void RenderTransparents(wi::graphics::CommandList cmd) const override;
        void ResizeLayout() override;
        void RefreshStatus();
        void RefreshHierarchy();
        void RefreshInspector();
        void SetInspectorHeading(const std::string& text)
        {
            // Keep the full title independent of the fitted display string.
            inspectorLabel_.SetTooltip(text);
            inspectorLabel_.SetText(text);
        }
        void QueueInspectorRefresh() noexcept;
        void RefreshProjectHub();
        void RefreshAssetBrowser();
        void EndVehicleCockpitPreview();
        void UpdateVehicleCockpitPreview();
        std::optional<wi::scene::CameraComponent> cockpitPreviewCamera_;
        std::optional<bridge::VehicleCockpitCamera> cockpitPreviewDraft_;
        std::vector<wi::ecs::Entity> cockpitPreviewGlass_;
        bridge::VehicleCockpitCamera cockpitPreviewDefault_;
        wi::ecs::Entity cockpitPreviewChassis_ = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity cockpitPreviewSelection_ = wi::ecs::INVALID_ENTITY;
        std::uint64_t cockpitPreviewSceneRevision_ = 0;

        void UpdatePlayerCameraPreview(float dt);
        void DrawPlayerCameraPreview(wi::graphics::CommandList cmd) const;
        XMFLOAT4 PlayerCameraPreviewBounds() const noexcept;
        std::unique_ptr<bridge::PlayerCameraPreviewService> playerCameraPreview_;
        std::string playerCameraPreviewKey_, playerCameraPreviewError_;
        bool playerCameraPreviewVisible_ = false;
        bool playerCameraPreviewCollapsed_ = false;
        bool playerCameraPreviewHeaderPressed_ = false;
        bool playerCameraPreviewResizing_ = false;
        float playerCameraPreviewWidth_ = 432.0f;
        float playerCameraPreviewResizeStartWidth_ = 432.0f;
        XMFLOAT4 playerCameraPreviewResizeStartPointer_ = {};
        std::string playerCameraPreviewPendingKey_;
        float playerCameraPreviewRefreshDelay_ = 0;
        void CreateEquipmentEditor();
        void OpenWeaponWorkspacePicker();
        wi::gui::Window weaponWorkspacePanel_;
        RenegadeComboBox weaponWorkspaceOptions_;
        RenegadeButton weaponWorkspaceOpen_, weaponWorkspaceCancel_;
        bridge::StableId weaponWorkspaceProject_, installedAssetProject_;
        std::map<std::string, bridge::StableId> installedAssetIds_;

        void OpenEquipmentEditor();
        void RefreshEquipmentEditor();
        void CreateAssemblyEditor();
        void CreateAssemblyHandEditor();
        void RefreshAssemblyHandEditor(const wi::scene::Scene& arms);
        void ShowAssemblyHandPage(int page);
        void OpenAssemblyEditor(const bridge::StableId& presentation = {},bool sockets = false);
        void CreateLaunchSocketEditor();
        void OpenLaunchSocketEditor();
        void RefreshLaunchSocketEditor();
        void UpdateLaunchSocketEditor(float dt);
        void LoadAssemblyParts();
        void RebuildAssemblyPreview();
        void SaveAssemblyEditor(bool asNew);
        void RecordAssemblyDraft(const bridge::FirstPersonAssemblySettings& before);
        void QueueAssemblyPreviewRefresh();
        void RefreshAssemblyDraft();
        void OpenStaticModelImporter(bool fromProjectile = false, bool fromVehicle = false);
        void AppendModelImportAnimations();
        void AssignModelImportTexture();
        void RefreshModelImportTextureInfo();
        void CommitStaticModelImporter();
        void CommitStaticModelImporter(bool openWeaponEditor);
        void RestoreGovernedMaterialTextures();

        void RequestProjectHubFromStoryFlow();
        void RequestAssetBrowserFromStoryFlow();
        void RequestProjectPlayFromStoryFlow();
        void RequestWindowsGameBuild();
        [[nodiscard]] bool ConsumeWindowsGameBuildRequest() noexcept;
        void SetWindowsGameBuildStatus(std::string message);

        // Story Flow is now the project home. Project-level runtime lifecycle
        // must therefore be callable and pollable without asking the inactive
        // Level Editor render path to consume one of its private action queues.
        void StartProjectPlayFromStoryFlowNow()
        {
            StartProjectPlay();
        }

        void PollProjectPlayFromStoryFlow()
        {
            if (projectPreviewActive_ && testLevelRuntime_.IsActive())
                PollTestLevel();
        }

        void StopProjectPlayFromStoryFlowNow()
        {
            if (projectPreviewActive_)
                StopTestLevel();
        }

        [[nodiscard]] bool IsProjectPlayFromStoryFlowActive() const noexcept
        {
            return projectPreviewActive_ && testLevelRuntime_.IsActive();
        }

        [[nodiscard]] bool IsProjectPlayFromStoryFlowRunning() const noexcept
        {
            return IsProjectPlayFromStoryFlowActive() &&
                testLevelRuntime_.LastResult().state ==
                    TestLevelProcessState::Running;
        }

        [[nodiscard]] const TestLevelProcessResult&
        ProjectPlayFromStoryFlowResult() const noexcept
        {
            return testLevelRuntime_.LastResult();
        }

        // Gate 1 exposes only the presentation/lifecycle seams required by the
        // Story Flow adapter. Semantic Flow state remains in EngineBridge.
        [[nodiscard]] bool IsProjectHubVisible() const noexcept
        {
            return projectHubVisible_;
        }

        [[nodiscard]] bool IsProjectLoadBlocking() const noexcept
        {
            return projectLoadingOverlay_.IsBlocking();
        }

        [[nodiscard]] bool IsTestLevelRuntimeActive() const noexcept
        {
            return testLevelRuntime_.IsActive();
        }

        void OpenParticlePicker(bool editSelected=false);

        [[nodiscard]] bool IsLightAuthoringInputActive() const noexcept
        {
            return particlePlacementActive_ || particlePicker_.IsVisible() || lightPlacementActive_ || lightFinishRmbHeld_ ||
                lightPicker_.IsVisible() || lightPickerFrameSuspended_;
        }

        [[nodiscard]] bool IsPhysicsLabActive() const noexcept
        {
            return studioChrome_.IsPhysicsLabActive();
        }

        // Audio and the ordinary Scene Inspector are independent top-level
        // Wicked widgets. Wicked can reorder active widgets during Update(),
        // so registration order alone cannot decide which surface owns the
        // right-hand panel. Toggle only the Window's base Widget visibility:
        // Window::SetVisible() also rewrites every child's visibility and
        // destroys the Inspector's section state.
        void SyncAudioInspectorPresentation()
        {
            if (studioChrome_.IsAudioWorkspaceActive() || studioChrome_.IsPhysicsLabActive())
            {
                inspectorPanel_.wi::gui::Widget::SetVisible(false);
                renderWorkspacePanel_.wi::gui::Widget::SetVisible(false);
                return;
            }

            if (!projectHubVisible_ && !renderWorkspaceActive_)
                inspectorPanel_.wi::gui::Widget::SetVisible(!waterfallInspector_.IsVisible() && !zoneInspector_.IsVisible());
        }

        void DrawZoneLabels(wi::graphics::CommandList cmd) const;

        [[nodiscard]] XMFLOAT4 StoryFlowWorkspaceBounds() const noexcept
        {
            return studioChrome_.ViewportBounds();
        }

        wi::gui::GUI& StoryFlowGui() noexcept
        {
            return GetGUI();
        }

        // Wicked renders top-level wiGUI widgets in reverse registration order.
        // Story Flow lifecycle controls are attached after Studio creation, so
        // a normal AddWidget() would put them behind the full Scene chrome.
        // Register the control, then deliberately move the chrome to the end:
        // reverse rendering paints the chrome first and the lifecycle control
        // afterwards, keeping the control visible and interactive above it.
        void RegisterStoryFlowLifecycleControl(wi::gui::Widget& control)
        {
            auto& gui = GetGUI();
            gui.AddWidget(&control);
            gui.RemoveWidget(&studioChrome_);
            gui.AddWidget(&studioChrome_);
        }

    private:
        enum class EditorAction
        {
            None,
            Undo,
            Redo,
            FocusSelection,
            GroupSelection, EditGroupPieces, FinishGroupEdit, SaveGroupPrefab, UnpackGroup,
            DuplicateSelection,
            DeleteSelection,
            CreateLight,
            CreatePlayerStart,
            CreateCamera,
            CreateDecal,
            CreateEnvironmentProbe,
            OpenScene,
            SaveScene,
            SaveSceneAs,
            ReopenScene,
            ProjectHub,
            SelectTool,
            TranslateTool,
            RotateTool,
            ScaleTool,
            ToggleGrid,
            OpenEnvironmentWorkspace,
            OpenTerrainWorkspace,
            OpenVegetationWorkspace,
            OpenRenderWorkspace,
            OpenSceneWorkspace,
            StartTestLevel,
            StartProjectPlay,
            StopTestLevel,
            BuildWindowsGame,
            StartSunPreview,
            PauseSunPreview,
            SetOceanEnabled,
            SetOceanResolution,
            ApplyOceanPreset,
            CreateTerrain,
            ExpandTerrain,
            ApplyTerrainMaterialPreset,
            ApplyDefaultGrass,
            ReloadTerrainMaterial,
        };

        struct GridConstants
        {
            XMFLOAT4X4 viewProjection;
            XMFLOAT4X4 inverseViewProjection;
            XMFLOAT4 cameraPosition;
            XMFLOAT4 minorColor;
            XMFLOAT4 majorColor;
            XMFLOAT4 axisColorX;
            XMFLOAT4 axisColorZ;
            XMFLOAT4 params;
        };

        enum class TransformTool
        {
            Select,
            Translate,
            Rotate,
            Scale,
        };

        enum class WeatherField
        {
            SkyExposure,
            Stars,
            AmbientIntensity,
            FogStart,
            FogDensity,
            FogHeightStart,
            FogHeightEnd,
            CloudCoverage,
            CloudMovementSpeed,
            CloudStartHeight,
            CloudThickness,
        };

        enum class NightField
        {
            Gradient, ZenithR, ZenithG, ZenithB,
            HorizonR, HorizonG, HorizonB, HorizonGlow,
            AuroraIntensity, AuroraCoverage, AuroraSpeed, MilkyWay,
            Count
        };
        enum class WeatherToggle
        {
            AerialPerspective,
            HeightFog,
            CloudsCastShadow,
        };

        enum class PrecipitationField
        {
            Intensity,
            FallSpeed,
            ParticleScale,
            WindAzimuth,
            WindSpeed,
            Turbulence,
        };

        enum class SunField
        {
            Time,
            Azimuth,
            Elevation,
        };

        enum class OceanField
        {
            PatchLength,
            TimeScale,
            WaveAmplitude,
            WindAzimuth,
            WindSpeed,
            WindDependency,
            ChoppyScale,
            WaterRed,
            WaterGreen,
            WaterBlue,
            WaterOpacity,
            ExtinctionRed,
            ExtinctionGreen,
            ExtinctionBlue,
            WaterHeight,
            SurfaceDetail,
            DisplacementTolerance,
        };

        enum class TerrainField
        {
            ChunkScale,
            MinimumHeight,
            MaximumHeight,
            LowAltitudeBlend,
            BaseBlend,
            SlopeBlend,
            LodBias,
        };

        enum class LightField
        {
            ColorRed,
            ColorGreen,
            ColorBlue,
            Intensity,
            Range,
            OuterCone,
            InnerCone,
            Radius,
            Length,
            Height,
            VolumetricBoost,
        };

        enum class LightToggle
        {
            CastShadow,
            Volumetrics,
        };

        enum class CameraField
        {
            FieldOfView,
            NearPlane,
            FarPlane,
            FocalLength,
            ApertureSize,
            OrthoVerticalSize,
        };

        enum class PlayerField
        {
            CapsuleRadius,
            CapsuleTotalHeight,
            EyeHeight,
            WalkSpeed,
            SprintSpeed,
            JumpSpeed,
            LookSensitivity,
            MaximumSlope,
            GravityFactor,
            MinimumPitch,
            MaximumPitch,
        };

        enum class MaterialField
        {
            BaseColorRed,
            BaseColorGreen,
            BaseColorBlue,
            Opacity,
            Metalness,
            Roughness,
            Reflectance,
            NormalMapStrength,
            AlphaRef,
            EmissiveRed,
            EmissiveGreen,
            EmissiveBlue,
            EmissiveStrength,
            TilingU,
            TilingV,
            OffsetU,
            OffsetV,
            ParallaxOcclusion,
            AnisotropyStrength,
            AnisotropyRotation,
            SheenRed,
            SheenGreen,
            SheenBlue,
            SheenRoughness,
            Clearcoat,
            ClearcoatRoughness,
            Transmission,
            Refraction,
            BlendWithTerrainHeight,
            MeshBlend,
            InteriorScaleX,
            InteriorScaleY,
            InteriorScaleZ,
            InteriorOffsetX,
            InteriorOffsetY,
            InteriorOffsetZ,
            InteriorRotation,
        };

        enum class MaterialToggle
        {
            ReceiveShadow,
            CastShadow,
            UseVertexColors,
            DoubleSided,
        };

        enum class RenderField
        {
            Exposure,
            Brightness,
            Contrast,
            Saturation,
            HdrCalibration,
            BloomThreshold,
            EyeAdaptationKey,
            EyeAdaptationRate,
            DepthOfFieldStrength,
            MotionBlurStrength,
            SharpenAmount,
            ChromaticAberrationAmount,
            AmbientOcclusionPower,
            AmbientOcclusionRange,
            AmbientOcclusionSampleCount,
            SsgiDepthRejection,
            GiBoost,
            PlanarReflectionResolutionScale,
            ReflectionRoughnessCutoff,
            RaytracedReflectionsRange,
            RaytracedDiffuseRange,
        };

        enum class RenderToggle
        {
            VerticalSync,
            ParallelRendering,
            ColorGrading,
            Bloom,
            EyeAdaptation,
            DepthOfField,
            MotionBlur,
            Sharpen,
            ChromaticAberration,
            Dither,
            Ssgi,
            PlanarReflections,
            Ssr,
        };

        void CommitSelectedSceneName(const std::string& name);
        void ApplySelectedLayerBit(std::uint32_t bit, bool enabled);
        void ApplySelectedLayerMask(std::uint32_t mask);
        void ApplySelectedMetadataPreset(
            wi::scene::MetadataComponent::Preset preset);
        void ApplySelectedObjectParticipation(
            bridge::ObjectParticipationProperty property,
            bool value);
        void CommitSelectedPlayerField(PlayerField field, float value);
        void CommitSelectedPlayerArmsAsset(std::size_t choiceIndex);
        void CreateHandGripEditor();
        void OpenHandGripEditor();
        void RefreshHandGripEditor();
        void CommitHandGripValue(bool rotation, int axis, float value);
        void SaveHandGripEditor();
        void ApplySelectedTransformValue(
            TransformTool tool,
            int axis,
            float value);
        void ApplySelectedWeatherToggle(WeatherToggle toggle, bool value);
        void ApplySelectedSkyMode(bridge::WeatherState::SkyMode mode);
        void ApplyWeatherPreset(int preset);
        void StartWeatherPresetTransition();
        void TickWeatherPresetTransition(float deltaSeconds);
        void CancelWeatherPresetTransition();
        void BeginNightSlider(NightField field);
        void PreviewNightSlider(NightField field, float value);
        void CommitNightSlider(NightField field, float value);
        static void SetNightFieldValue(bridge::NightSkyState& state, NightField field, float value) noexcept;
        void BeginWeatherSlider(WeatherField field);
        void PreviewWeatherSlider(WeatherField field, float value);
        void CommitWeatherSlider(WeatherField field, float value);
        static void SetWeatherFieldValue(
            bridge::WeatherState& weather,
            WeatherField field,
            float value) noexcept;
        bool CommitSelectedWeather(const bridge::WeatherState& weather);
        void ApplyPrecipitationMode(bridge::PrecipitationMode mode);
        void BeginPrecipitationSlider(PrecipitationField field);
        void PreviewPrecipitationSlider(
            PrecipitationField field,
            float value);
        void CommitPrecipitationSlider(
            PrecipitationField field,
            float value);
        static void SetPrecipitationFieldValue(
            bridge::PrecipitationState& precipitation,
            PrecipitationField field,
            float value) noexcept;
        bool CommitPrecipitation(
            const bridge::PrecipitationState& precipitation);
        void ApplySunPreset(bridge::SunPreset preset);
        void BeginSunSlider(SunField field);
        void PreviewSunSlider(SunField field, float value);
        void CommitSunSlider(SunField field, float value);
        static void SetSunFieldValue(
            bridge::SunState& sun,
            SunField field,
            float value) noexcept;
        bool CommitSun(const bridge::SunState& sun);
        void StartSunPreview();
        void StopSunPreview(bool commit);
        void ApplyOceanEnabled(bool enabled);
        void ApplyOceanResolution(int dimension);
        void ApplyOceanPreset(bridge::OceanPreset preset);
        void BeginOceanSlider(OceanField field);
        void PreviewOceanSlider(OceanField field, float value);
        void CommitOceanSlider(OceanField field, float value);
        static void SetOceanFieldValue(
            bridge::OceanState& ocean,
            OceanField field,
            float value) noexcept;
        bool CommitOcean(const bridge::OceanState& ocean);
        void CreateTerrain();
        void ExpandTerrain();
        void BeginTerrainSlider(TerrainField field);
        void PreviewTerrainSlider(TerrainField field, float value);
        void CommitTerrainSlider(TerrainField field, float value);
        void ApplyTerrainMaterialPreset(bridge::TerrainMaterialPreset preset);
        void BeginTerrainTextureScale();
        void PreviewTerrainTextureScale(float value);
        void CommitTerrainTextureScale(float value);
        void ApplyDefaultGrass();
        void ReloadTerrainMaterial();
        static void SetTerrainFieldValue(
            bridge::TerrainState& terrain,
            TerrainField field,
            float value) noexcept;
        bool CommitTerrain(const bridge::TerrainState& terrain);
        void ApplySelectedLightType(
            wi::scene::LightComponent::LightType type);
        void ApplySelectedLightToggle(LightToggle toggle, bool value);
        void BeginLightSlider(LightField field);
        void PreviewLightSlider(LightField field, float value);
        void CommitLightSlider(LightField field, float value);
        static void SetLightFieldValue(
            bridge::LightState& light,
            LightField field,
            float value) noexcept;
        bool CommitSelectedLight(const bridge::LightState& light);
        bool CommitSelectedCamera(const bridge::CameraState& cameraState);
        void ApplySelectedCameraProjection(bool orthographic);
        void BeginCameraSlider(CameraField field);
        void PreviewCameraSlider(CameraField field, float value);
        void CommitCameraSlider(CameraField field, float value);
        static void SetCameraFieldValue(
            bridge::CameraState& cameraState,
            CameraField field,
            float value) noexcept;
        [[nodiscard]] bridge::TransformState CaptureEditorCameraTransform() const;
        void CreateCameraFromView();
        void CreatePlayerStartFromView();
        bool PlacePlayerPrefabAt(const bridge::StableId&, const XMFLOAT3&);
        void ProcessPlayerPrefabDrop();
        bridge::StableId playerPrefabDropId_;
        XMFLOAT2 playerPrefabDropPoint_ = {};
        void AlignSelectedCameraToView();
        void ViewFromSelectedCamera();
        void CreateDecalFromView();
        void CreateEnvironmentProbeFromView();
        bool CommitSelectedDecal(const bridge::DecalState& state);
        void ChooseSelectedDecalTexture();
        void CreateMaterialInspector();
        void CreatePickupEditor();
        void CreateLootEditor();
        void OpenLootEditor();
        void RefreshLootEntries();
        void OpenPickupEditor();
        void RefreshPickupEditor();
        void SavePickupItem();
        void ApplyPickupToScene();
        void ChoosePickupItemIcon();
        void CreateS1BInspectorSections();
        void ResetS1BInspectorDisclosure();
        void LayoutS1BInspectorSections();
        [[nodiscard]] bool IsS1BTransformSectionVisible() const;
        [[nodiscard]] bool IsS1BRenderingSectionVisible() const;
        void SetS1BMaterialContentVisible(bool visible);
        void OffsetS1BMaterialContent(float delta);
        void LayoutMaterialInspector(float fieldWidth);
        void RefreshMaterialInspector(
            bool candidateVisible,
            wi::ecs::Entity selectedEntity);
        bool CommitSelectedMaterial(const bridge::MaterialState& state);
        void ApplySelectedMaterialShader(
            wi::scene::MaterialComponent::SHADERTYPE shaderType);
        void ApplySelectedMaterialBlend(wi::enums::BLENDMODE blendMode);
        void ApplySelectedMaterialImpactSurface(bridge::ImpactSurfaceType type);
        void ApplySelectedMaterialToggle(MaterialToggle toggle, bool value);
        void BeginMaterialSlider(MaterialField field);
        void PreviewMaterialSlider(MaterialField field, float value);
        void CommitMaterialSlider(MaterialField field, float value);
        static void SetMaterialFieldValue(
            bridge::MaterialState& state,
            MaterialField field,
            float value) noexcept;
        void ChooseSelectedMaterialTexture(bridge::MaterialTextureSlot slot);
        void ImportMaterialMap(bridge::MaterialTextureSlot slot, const std::string& path);
        bool UseBrowserTexture(const bridge::AssetCatalogueEntry* entry, float x, float y);
        void OpenMaterialMap(std::size_t index);
        void FinishMaterialColour(bool apply);
        void ResetMaterialDrafts();
        bool UpdateMaterialDrop(const XMFLOAT4& pointer, wi::ecs::Entity pressedMaterial,
            bool held, bool released, bool cancel);
        void DrawMaterialDrop(wi::graphics::CommandList cmd) const;
        bool ApplyMappingPreview(const ui::TextureDrag::Mapping& result);
        void StepTextureMapping(const XMFLOAT4& pointer, int horizontal, int vertical, bool over);
        void BeginTextureMapping();
        void FinishTextureMapping(bool apply);
        bool TextureMappingValid() const;
        void GuardTextureMapping();
        bool UpdateTextureMapping(const XMFLOAT4& pointer);
        void DragTextureMapping(const XMFLOAT4& pointer, bool pressed, bool held, bool released, bool over);
        void DrawTextureMapping(wi::graphics::CommandList cmd) const;
        void ClearSelectedMaterialTexture(bridge::MaterialTextureSlot slot);
        bool CommitSelectedEnvironmentProbe(
            const bridge::EnvironmentProbeState& state);
        void CreateLight(
            wi::scene::LightComponent::LightType type);
        void PlaceLight(
            wi::scene::LightComponent::LightType type,
            const XMFLOAT3& position,
            const XMFLOAT4& rotation = XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f));
        bool HandleLightPlacement(const XMFLOAT4& pointer);
        void CancelLightPlacement();
        void BeginCreatorAssetPlacement(
            const bridge::StableId& assetId,
            const std::string& label);
        void DropCreatorAsset(
            const bridge::StableId& assetId,
            const std::string& label,
            float screenX,
            float screenY);
        bool HandleCreatorAssetPlacement(const XMFLOAT4& pointer);
        void CancelCreatorAssetPlacement();
        bool HandleCameraSceneIcons(const XMFLOAT4& pointer);
        bool HandlePlayerStartCapsule(const XMFLOAT4& pointer);
        bool HandleAudioSceneIcons(const XMFLOAT4& pointer);
        bool HandleDecalProbeSceneIcons(const XMFLOAT4& pointer);
        bool HandleLightSceneIcons(const XMFLOAT4& pointer);
        [[nodiscard]] bool ProjectEditorPoint(
            const XMFLOAT3& world,
            XMFLOAT2& screen) const noexcept;
        bool HandleTerrainSculpt(const XMFLOAT4& pointer);
        bool HandleTerrainRiver(const XMFLOAT4& pointer);
        void QueueSelectedRiverLayer(bool enabled, bool mountainFit = false, float suggestedBank = 0);
        void QueueSelectedRiverFlow(int operation, float requestedSpeed = 0.0f);
        void InitializeRiverFlowV2();
        void SyncRiverFlowV2(wi::ecs::Entity);
        void QueueRiverFlowV2(int operation,float value=0);
        std::vector<wi::gui::Widget*> RiverFlowV2Widgets();
        void QueueSelectedRiverReflectionAlignment();
        void QueueSelectedRiverRockyBed();
        bool HandleRiverSplineControlPoints(const XMFLOAT4& pointer);
        void CreateGroundPanel();
        void StopGroundPaint();
        bool HandleGroundPaint(const XMFLOAT4& pointer);
        std::vector<wi::gui::Widget*> GroundPaintWidgets();
        void CreateWd01VegetationControls();
        void LayoutWd01VegetationControls(float fieldWidth);
        void RefreshWd01VegetationControls(bool hasTerrain);
        void TickWd01Vegetation();
        void DisableWd01VegetationBrush();
        [[nodiscard]] bool IsWd01VegetationBrushActive() const;
        bool HandleWd01Vegetation(const XMFLOAT4& pointer);
        [[nodiscard]] wi::ecs::Entity EditableWeatherEntity() const noexcept;
        void SetEnvironmentWorkspaceActive(bool active);
        void SetTerrainWorkspaceActive(bool active, bool vegetation = false);
        void SetRenderWorkspaceActive(bool active);
        void CreateRenderWorkspace();
        void LayoutRenderWorkspace();
        void RefreshRenderWorkspace();
        void SyncRenderSettingsFromScene(bool resizeBuffersForMSAA);
        void ApplyRenderSettingsState(
            const bridge::RenderSettingsState& state,
            bool resizeBuffersForMSAA);
        bool CommitRenderSettings(const bridge::RenderSettingsState& state);
        void ApplyRenderToggle(RenderToggle toggle, bool value);
        void RefreshRenderLutLibrary();
        void ApplyRenderLutChoice(std::size_t choiceIndex);
        void ImportRenderLut();
        void ClearRenderLut();
        void CreateGate7RenderControls();
        void LayoutGate7RenderControls(float fieldWidth, float& y);
        void RefreshGate7RenderControls(const bridge::RenderSettingsState& state);
        void SetPathTracePreviewActive(bool active);
        void RestartPathTracePreview();
        void RefreshPathTracePreviewStatus();
        void CreateGate8BakeControls();
        void LayoutGate8BakeControls(float fieldWidth, float& y);
        void RefreshGate8BakeControls();
        void TickGate8BakeControls();
        [[nodiscard]] std::vector<wi::ecs::Entity> SelectedBakeTargets() const;
        void BeginSelectedLightmapBake();
        void FinishSelectedLightmapBake();
        void CancelGate8Bake();
        void ClearSelectedLightmap();
        void ComputeSelectedVertexAo();
        void ClearSelectedVertexAo();
        void CreateGate9DiagnosticsControls();
        void LayoutGate9DiagnosticsControls(float fieldWidth, float& y);
        void RefreshGate9DiagnosticsControls();
        void ResetGate9Diagnostics();
        void BeginRenderSlider(RenderField field);
        void PreviewRenderSlider(RenderField field, float value);
        void CommitRenderSlider(RenderField field, float value);
        static void SetRenderFieldValue(
            bridge::RenderSettingsState& state,
            RenderField field,
            float value) noexcept;
        void ApplyRenegadeTheme();
        void LoadGridResources();
        void LayoutInspectorActions(
            bool environment,
            bool terrain = false,
            bool light = false,
            bool sceneCamera = false,
            bool playerStart = false);
        void DrawEditorGrid(wi::graphics::CommandList cmd) const;
        void SetGridVisible(bool visible);
        void SetEditorViewMode(int mode);
        void CreateProjectHub();
        void CreateWorkspaceShell();
        void SelectAssetBrowserFolder(const std::string& relativePath);
        void SelectAssetBrowserItem(const std::string& relativePath);
        void CreateProject();
        void ClearSelectionOutline() noexcept;
        void DeleteSelection();
        void DuplicateSelection();
        void FocusSelection();
        void HandleEditorShortcuts();
        bool HandleViewportSelection(const XMFLOAT4& pointer);
        void HandleViewportNavigation(float dt, const XMFLOAT4& pointer);
        [[nodiscard]] bool IsPointerOverViewport(
            const XMFLOAT4& pointer, bool forNavigation = false) const noexcept;
        [[nodiscard]] bool IsSelectedEntityValid() const;
        void OpenProject();
        void OpenScene();
        void BeginOpenScene(const std::string& scenePath);
        void CompleteOpenScene(bridge::PreparedSceneOpen prepared);
        void AdoptOpenedSceneCamera();
        void AdoptOpenedSceneTerrainFallbackCamera(
            const wi::scene::Scene& openedScene);
        struct ProjectLoadOperation;
        void BeginProjectLoad(const std::string& descriptorPath);
        void CompleteProjectLoad(std::shared_ptr<ProjectLoadOperation> operation);
        void OpenProjectDescriptor(const std::string& descriptorPath);
        void PrepareHubExample(const std::string& descriptorPath);
        void PollHubExample();
        void OpenSelectedRecentProject();
        void ProcessPendingAction();
        void ShowStudioMessageBox(
            const std::string& message,
            const std::string& caption);
        void StartTestLevel();
        void StartProjectPlay();
        void PollTestLevel();
        void StopTestLevel();
        [[nodiscard]] std::string ResolveTestLevelRuntimePath() const;
        [[nodiscard]] std::string TestLevelBackendArgument() const;
        void ReturnToProjectHub();
        void SelectRecentProject(std::size_t index);
        void SetTransformTool(TransformTool tool);
        void SetProjectHubVisible(bool visible);
        void SyncGizmoSelection();
        void SelectSceneObject(wi::ecs::Entity,bool toggle=false);
        void RunAssemblyAction(EditorAction);
        void SaveAssemblyPrefabDialog();
        void CreateScenePrefabSavePanel();
        void CommitScenePrefabSave();
        void DrawSelectionGesture(wi::graphics::CommandList) const;
        bool HandleAssemblyToolbar(const XMFLOAT4&);
        void FinishGizmoDrag();
        void SyncSelectionOutline();
        void SaveSceneAfterTransientCleanup(
            const std::string& scenePath,
            std::function<void(bool)> completion = {});
        void SaveScene();
        void SaveSceneAs(
            std::function<void(bool)> completion = {});
        void ReopenScene();
        void RequestSceneReplacement(
            std::function<void()> continuation,
            std::function<void()> onCancelled = {});

        bridge::RiverUnderwaterRenderer riverUnderwater_;
        bridge::RiverFlowRenderer riverFlow_;
        bridge::PlaceableWaterfallRenderer waterfallRenderer_;
        SceneInspectorButton addWaterfallButton_,waterfallCrestButton_,waterfallLandingButton_,waterfallDeleteButton_;
        wi::gui::Window waterfallInspector_;
        wi::gui::Label waterfallStatus_,waterfallPlacement_,waterfallWater_,waterfallSpray_;
        std::array<SceneInspectorSlider,6> waterfallSliders_;
        bool waterfallControlsCreated_=false;std::string waterfallUiError_;
        wi::gui::Window zoneInspector_;
        SceneInspectorComboBox zonePreset_, zoneTarget_;
        std::array<SceneInspectorComboBox, 3> zoneOptions_;
        std::array<SceneInspectorSlider, 3> zoneNumbers_;
        SceneInspectorButton zoneScript_;
        SceneInspectorButton locationIcon_,locationAdvanced_;
        SceneInspectorTextInputField locationType_;
        SceneInspectorComboBox locationEffect_,locationVisibility_,locationFont_;
        std::vector<std::string> locationFontPaths_;
        std::string locationFontRoot_;
        bool locationFontsDirty_=true;
        std::array<SceneInspectorSlider,6> locationNumbers_;
        wi::gui::CheckBox locationAnnounce_,locationRepeat_,locationCompass_;
        bool locationAdvancedOpen_=false;
        bridge::zones::Behaviour zonePlacementPreset_=bridge::zones::Behaviour::Trigger;
        void CreateLocationControls();
        void LayoutLocationControls(const bridge::zones::Definition&,float width,float& y);
        void ChooseLocationIcon();
        void RefreshLocationFonts();
        void ImportLocationFont();

        void OpenSelectedZoneScript();
        std::array<SceneInspectorSlider, 3> zoneSizes_;
        SceneInspectorTextInputField zoneName_;
        std::array<SceneInspectorTextInputField, 2> zoneEvents_;
        std::vector<std::string> zoneTargetIds_;
        std::vector<wi::ecs::Entity> editorZones_;
        bool zonePlacing_ = false;
        int zoneFace_ = -1;
        wi::ecs::Entity zoneDragEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::zones::Definition zoneStart_, zonePreview_;
        XMFLOAT2 zonePointerStart_{}, zonePixelsPerMetre_{};
        void CreateZoneControls();
        bool LayoutZoneInspector();
        void EditSelectedZone(const std::function<void(bridge::zones::Definition&)>& change);
        void DrawZones();
        bool HandleZonePointer(const XMFLOAT4& pointer);
        void CreateWaterfallControls();
        void TickWaterfallStudioProof();
        bool waterfallReviewConfigured_=false;int waterfallProofFrame_=0;
        void AddWaterfallFromView();
        bool LayoutWaterfallInspector();
        void CommitWaterfallSetting(size_t,float);
        bool CommitWaterfallGizmo(wi::ecs::Entity,const bridge::TransformState&);
        bool PickWaterfallHandles(const XMFLOAT4&);
        void DrawWaterfallHandles();
        void RenderWaterfallTransparents(wi::graphics::CommandList) const;
        void SelectWaterfallHandle(bool);

        bool exitRequestPending_ = false;
        bridge::StudioSession* session_ = nullptr;
        void InitializeLiveDiagnostics();
        void RequestDiagnosticAction(EditorAction action);
        void TraceDiagnosticAction(EditorAction action, const char* stage);
        static const char* DiagnosticActionName(EditorAction action);
        bridge::DiagnosticState CaptureVegetationDiagnostics() const;
        bridge::DiagnosticService diagnosticService_;
        std::uint64_t textureEvidenceRevision_ = ~std::uint64_t{0};
        std::uint64_t lastDiagnosticSampleMs_ = 0;
        std::uint64_t diagnosticActionSequence_ = 0;
        wi::Application::InfoDisplayer* diagnostics_ = nullptr;
        wi::gui::Window toolbarPanel_;
        wi::gui::Label workspaceTitle_;
        RenegadeButton translateToolButton_;
        RenegadeButton rotateToolButton_;
        RenegadeButton scaleToolButton_;
        RenegadeButton projectHubButton_;
        wi::gui::Window hierarchyPanel_;
        wi::gui::Label statusLabel_;
        wi::gui::Label hierarchyLabel_;
        wi::gui::TreeList hierarchyTree_;
        SceneInspectorTextInputField hierarchySearch_;
        wi::gui::Window inspectorPanel_;
        // Fold state belongs to the current editing context.
        SceneInspectorButton expandInspector_, collapseInspector_, surfaceHeader_, componentHeader_;
        bool componentExpanded_ = false;
        void SyncInspectorDisclosure();
        void SetInspectorSectionsExpanded(bool expanded);
        void ResetOptionalInspectorRows();
        float LayoutInspectorActionsRow(float width, float top);
        SceneInspectorButton expandRender_, collapseRender_;
        static constexpr size_t RenderSectionCount = 17;
        std::array<SceneInspectorButton,RenderSectionCount> renderHeaders_;
        std::array<bool,RenderSectionCount> renderExpanded_{};
        bool renderPreviewReady_ = false;
        bool LayoutRenderSection(size_t index, const std::string& title, float width, float& top);
        void SetRenderSectionsExpanded(bool expanded);
        InspectorSectionRegistry inspectorSectionRegistry_;
        std::weak_ptr<IInspectorSectionProvider> physicsInspectorSection_;
        std::weak_ptr<IInspectorSectionProvider> cockpitCameraInspectorSection_;
        std::uint64_t inspectorDisclosureSelectionRevision_ =
            static_cast<std::uint64_t>(-1);
        int inspectorDisclosureViewToken_ = -1;
        SceneInspectorButton inspectorMetadataHeader_;
        SceneInspectorButton transformSectionHeader_;
        SceneInspectorButton renderingSectionHeader_;
        SceneInspectorButton materialsSectionHeader_;
        wi::gui::Label inspectorLabel_;
        wi::gui::Label positionLabel_;
        wi::gui::Label rotationLabel_;
        wi::gui::Label scaleLabel_;
        SceneInspectorTextInputField translationX_;
        SceneInspectorTextInputField translationY_;
        SceneInspectorTextInputField translationZ_;
        SceneInspectorTextInputField rotationX_;
        SceneInspectorTextInputField rotationY_;
        SceneInspectorTextInputField rotationZ_;
        SceneInspectorTextInputField scaleX_;
        SceneInspectorTextInputField scaleY_;
        SceneInspectorTextInputField scaleZ_;
        wi::gui::Label sceneIdentityLabel_;
        SceneInspectorTextInputField sceneNameInput_;
        wi::gui::Label sceneLayerLabel_;
        SceneInspectorButton sceneLayerAllButton_;
        SceneInspectorButton sceneLayerNoneButton_;
        std::array<SceneInspectorCheckBox, 32> sceneLayerBits_;
        wi::gui::Label sceneMetadataLabel_;
        SceneInspectorComboBox sceneMetadataPreset_;
        SceneInspectorButton scenePickupButton_;
        wi::gui::Window pickupPanel_, lootPanel_;
        wi::gui::Label lootStatus_;
        SceneInspectorComboBox lootSource_,lootEntries_,lootItem_;
        SceneInspectorTextInputField lootChance_,lootMinimum_,lootMaximum_;
        SceneInspectorButton openLoot_,lootAdd_,lootRemove_,lootApply_,lootClose_;
        bridge::InventoryLootTable lootDraft_;
        wi::gui::Label pickupTitle_, pickupWorldLabel_, pickupStatus_, pickupIconStatus_;
        SceneInspectorCheckBox pickupEnabled_, pickupRemove_;
        SceneInspectorComboBox pickupItemSelect_, pickupMethod_, pickupKind_, pickupEffect_;
        SceneInspectorTextInputField pickupItemName_, pickupQty_, pickupHeal_;
        SceneInspectorTextInputField pickupStack_, pickupWeight_, pickupDistance_;
        SceneInspectorButton pickupNewItem_, pickupSaveItem_, pickupChooseIcon_;
        SceneInspectorButton pickupApply_, pickupClose_;
        bridge::InventoryItemCatalogue pickupCatalogue_;
        bridge::InventoryAuthoringItem pickupDraft_;
        bridge::InventoryPickupConfig pickupConfig_;
        bridge::StableId pickupProjectId_;
        wi::ecs::Entity pickupTarget_ = wi::ecs::INVALID_ENTITY;
        bool pickupRefreshing_ = false;
        wi::gui::Label sceneObjectLabel_;
        SceneInspectorCheckBox sceneObjectRenderable_;
        SceneInspectorCheckBox sceneObjectCastShadow_;
        SceneInspectorCheckBox sceneObjectForeground_;
        SceneInspectorCheckBox sceneObjectMainCamera_;
        SceneInspectorCheckBox sceneObjectReflections_;
        SceneInspectorCheckBox sceneObjectWetmap_;
        SceneInspectorCheckBox sceneStaticObject_;
        wi::gui::Label playerLabel_;
        wi::gui::Label playerCameraMode_;
        SceneInspectorComboBox playerFirstPersonArms_;
        std::vector<bridge::StableId> playerFirstPersonArmsChoices_;
        SceneInspectorButton playerHandGrips_;
        wi::gui::Window handGripPanel_;
        wi::gui::Label handGripTitle_, handGripAsset_, handGripPositionLabel_, handGripRotationLabel_, handGripStatus_;
        SceneInspectorComboBox handGripRole_, handGripBone_;
        std::array<SceneInspectorSlider, 3> handGripPosition_, handGripRotation_;
        SceneInspectorButton handGripUndo_, handGripRedo_, handGripSave_, handGripClose_;
        std::unique_ptr<bridge::PlayerViewGripSession> handGripSession_;
        bridge::StableId handGripProjectId_;
        std::size_t handGripRoleIndex_ = 0;
        bool handGripRefreshing_ = false;
        SceneInspectorSlider playerCapsuleRadius_;
        SceneInspectorSlider playerCapsuleHeight_;
        SceneInspectorSlider playerEyeHeight_;
        SceneInspectorSlider playerWalkSpeed_;
        SceneInspectorSlider playerSprintSpeed_;
        SceneInspectorSlider playerJumpSpeed_;
        SceneInspectorSlider playerLookSensitivity_;
        SceneInspectorSlider playerMaximumSlope_;
        SceneInspectorSlider playerGravityFactor_;
        SceneInspectorSlider playerMinimumPitch_;
        SceneInspectorSlider playerMaximumPitch_;
        std::array<MaterialSampleButton, 3> materialMapButtons_;
        MaterialSampleButton materialColour_;
        SceneInspectorCheckBox materialAdvanced_;
        SceneInspectorButton mappingEdit_, mappingCancel_;
        struct MaterialDrop
        {
            wi::ecs::Entity source = 0;
            wi::ecs::Entity target = 0;
            std::uint64_t revision = 0;
            int slot = -1;
            XMFLOAT2 origin{}, cursor{};
            bool dragging = false;
            bool unchanged = false;
        } materialDrop_;
        struct MappingPivot
        {
            wi::ecs::Entity object = 0, material = 0;
            std::uint64_t revision = 0, command = 0;
            int slot = -1;
            XMFLOAT2 uv{};
        } dropPivot_;
        struct MappingSession
        {
            bool active = false, offSurface = false, unsupported = false;
            ui::TextureDrag::Tool tool = ui::TextureDrag::Tool::Move;
            wi::ecs::Entity owner = wi::ecs::INVALID_ENTITY;
            wi::ecs::Entity material = wi::ecs::INVALID_ENTITY;
            wi::ecs::Entity object = wi::ecs::INVALID_ENTITY;
            int subset = -1;
            std::uint64_t revision = 0;
            ui::TextureDrag::Mapping original{}, preview{};
            std::shared_ptr<bridge::SurfaceMapping> surface;
            ui::TextureDrag drag;
            ui::TextureDrag::Point pixel{1.f/1024.f,1.f/1024.f};
            ui::TextureDrag::Mapping keyStart{};
            int stepsX = 0, stepsY = 0;
            bool stepping = false;
            ui::TextureDrag::Tool stepTool = ui::TextureDrag::Tool::Move;
        } mapping_;
        std::shared_ptr<bridge::SurfaceMapping> sliderMapping_;
        bool localMappingSlider_ = false;
        StudioColourWheel materialWheel_;
        SceneInspectorButton materialApply_, materialCancel_;
        bool materialWheelOpen_ = false;
        bool materialColourEdited_ = false;
        std::size_t materialMapIndex_ = 0;
        wi::ecs::Entity materialDraftOwner_ = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity materialDraftTarget_ = wi::ecs::INVALID_ENTITY;
        std::uint64_t materialDraftRevision_ = 0;
        wi::gui::Label materialLabel_;
        SceneInspectorComboBox materialSelector_;
        SceneInspectorComboBox materialShaderType_;
        SceneInspectorComboBox materialBlendMode_;
        wi::gui::Label objectSurfaceLabel_;
        SceneInspectorComboBox materialImpactSurface_;
        SceneInspectorComboBox objectFootstepSurface_;
        wi::gui::Label materialCoreLabel_;
        SceneInspectorSlider materialBaseColorRed_;
        SceneInspectorSlider materialBaseColorGreen_;
        SceneInspectorSlider materialBaseColorBlue_;
        SceneInspectorSlider materialOpacity_;
        SceneInspectorSlider materialMetalness_;
        SceneInspectorSlider materialRoughness_;
        SceneInspectorSlider materialReflectance_;
        SceneInspectorSlider materialNormalStrength_;
        SceneInspectorSlider materialAlphaRef_;
        SceneInspectorSlider materialEmissiveRed_;
        SceneInspectorSlider materialEmissiveGreen_;
        SceneInspectorSlider materialEmissiveBlue_;
        SceneInspectorSlider materialEmissiveStrength_;
        SceneInspectorCheckBox materialReceiveShadow_;
        SceneInspectorCheckBox materialCastShadow_;
        SceneInspectorCheckBox materialUseVertexColors_;
        SceneInspectorCheckBox materialDoubleSided_;
        wi::gui::Label materialUvLabel_;
        SceneInspectorSlider materialTilingU_;
        SceneInspectorSlider materialTilingV_;
        SceneInspectorSlider materialOffsetU_;
        SceneInspectorSlider materialOffsetV_;
        wi::gui::Label materialTexturesLabel_;
        std::array<SceneInspectorButton, 5> materialTextureAssign_;
        std::array<SceneInspectorButton, 5> materialTextureClear_;
        wi::gui::Label materialShaderSpecificLabel_;
        SceneInspectorSlider materialPomStrength_;
        SceneInspectorSlider materialAnisotropyStrength_;
        SceneInspectorSlider materialAnisotropyRotation_;
        SceneInspectorSlider materialSheenRed_;
        SceneInspectorSlider materialSheenGreen_;
        SceneInspectorSlider materialSheenBlue_;
        SceneInspectorSlider materialSheenRoughness_;
        SceneInspectorSlider materialClearcoat_;
        SceneInspectorSlider materialClearcoatRoughness_;
        SceneInspectorSlider materialTransmission_;
        SceneInspectorSlider materialRefraction_;
        SceneInspectorSlider materialTerrainBlendHeight_;
        SceneInspectorSlider materialMeshBlend_;
        SceneInspectorSlider materialInteriorScaleX_;
        SceneInspectorSlider materialInteriorScaleY_;
        SceneInspectorSlider materialInteriorScaleZ_;
        SceneInspectorSlider materialInteriorOffsetX_;
        SceneInspectorSlider materialInteriorOffsetY_;
        SceneInspectorSlider materialInteriorOffsetZ_;
        SceneInspectorSlider materialInteriorRotation_;
        wi::gui::Label cameraLabel_;
        SceneInspectorComboBox cameraProjection_;
        SceneInspectorSlider cameraFieldOfView_;
        SceneInspectorSlider cameraNearPlane_;
        SceneInspectorSlider cameraFarPlane_;
        SceneInspectorSlider cameraFocalLength_;
        SceneInspectorSlider cameraApertureSize_;
        SceneInspectorSlider cameraOrthoVerticalSize_;
        SceneInspectorButton cameraAlignToView_;
        SceneInspectorButton cameraViewFrom_;
        wi::gui::Label decalLabel_;
        SceneInspectorCheckBox decalBaseColorOnlyAlpha_;
        SceneInspectorSlider decalSlopeBlend_;
        wi::gui::Label decalMaterialLabel_;
        SceneInspectorSlider decalBaseColorRed_;
        SceneInspectorSlider decalBaseColorGreen_;
        SceneInspectorSlider decalBaseColorBlue_;
        SceneInspectorSlider decalOpacity_;
        SceneInspectorButton decalBaseColorTexture_;
        wi::gui::Label environmentProbeLabel_;
        SceneInspectorComboBox environmentProbeResolution_;
        SceneInspectorCheckBox environmentProbeRealtime_;
        SceneInspectorSlider environmentProbeInterval_;
        SceneInspectorCheckBox environmentProbeMsaa_;
        SceneInspectorSlider environmentProbeViewDistance_;
        SceneInspectorButton environmentProbeRefresh_;
        wi::gui::Label lightLabel_;
        SceneInspectorComboBox lightType_;
        SceneInspectorButton lightPickerButton_;
        wi::gui::GUI dialogueGui_;
        DialogueEditorWindow dialogueEditor_;
        std::function<void(const std::string&,const std::string&)> dialogueDisplayEditor_;
        LightPickerWindow lightPicker_;
        ParticlePickerWindow particlePicker_;
        bridge::ParticleEffect particlePlacementSetup_;
        bool particlePlacementActive_=false,particleKeepPlacing_=true;
        bool HandleParticlePlacement(const XMFLOAT4&);
        void UpdateParticlePicker(float);
        bridge::LightPreset lightPlacementSetup_;
        bool lightKeepPlacing_ = true;
        bool lightFinishRmbHeld_ = false;
        bool lightPickerFrameSuspended_ = false;
        bool dialogueFrameSuspended_=false;
        bool dialogueGuiActive_=false;
        bool dialogueSavedGuiVisibility_=true;
        void OpenLightPicker(wi::scene::LightComponent::LightType type, bool editSelected=false);
        void UpdateLightPicker(float dt);
        SceneInspectorSlider lightColorRed_;
        SceneInspectorSlider lightColorGreen_;
        SceneInspectorSlider lightColorBlue_;
        SceneInspectorSlider lightIntensity_;
        SceneInspectorSlider lightRange_;
        SceneInspectorSlider lightOuterCone_;
        SceneInspectorSlider lightInnerCone_;
        SceneInspectorSlider lightRadius_;
        SceneInspectorSlider lightLength_;
        SceneInspectorSlider lightHeight_;
        SceneInspectorCheckBox lightCastShadow_;
        SceneInspectorCheckBox lightVolumetrics_;
        SceneInspectorSlider lightVolumetricBoost_;
        void LayoutEnvironmentSections();
        void CreateTerrainPropControls();
        void TickTerrainProps();
        void TickTerrainPropProof();
        void DisableTerrainPropBrush();
        void RefreshTerrainPropControls();
        std::vector<wi::gui::Widget*> TerrainPropWidgets(std::vector<std::size_t>* pairedRows = nullptr);
        bool HandleTerrainProps(const XMFLOAT4& pointer);
        bool IsTerrainPropBrushActive() const;

        void QueueTerrainPropEdit(int operation);
        void SyncTerrainPropPalette(bool force = false);
        void RebuildTerrainPropRows();
        void LayoutTerrainSections();
        void QueueSelectedRiverAppearance(int channel, float value);
        float LayoutOceanSubsections(float top, float width, bool visible);
        std::vector<wi::gui::Widget*> TerrainVegetationWidgets(int group);
        std::array<SceneInspectorButton, 16> terrainSectionHeaders_;
        std::array<bool, 16> terrainSectionExpanded_ = {};
        bool terrainSectionsCreated_ = false;
        // The selected-river Inspector has its own disclosure state; the Terrain
        // workspace's persisted tool layout must not silently collapse it.
        bool selectedRiverInspectorActive_ = false;
        bool selectedRiverInspectorExpanded_ = false;
        std::array<bool, 3> selectedRiverSubsectionExpanded_ = {};
        std::array<SceneInspectorButton, 4> oceanSubsectionHeaders_;
        std::array<bool, 4> oceanSubsectionExpanded_ = {};
        bool oceanSubsectionsCreated_ = false;
        void OpenNightColour(bool horizon);
        void FinishNightColour(bool apply);
        void CreateNightColourEditor();
        wi::gui::ColorPicker nightColourPicker_;
        SceneInspectorButton nightZenithColour_, nightHorizonColour_;
        RenegadeButton nightColourApply_, nightColourCancel_;
        bool nightColourOpen_ = false, nightColourIsHorizon_ = false;
        wi::ecs::Entity nightColourEntity_ = wi::ecs::INVALID_ENTITY;
        XMFLOAT3 nightColourValue_;

        std::array<SceneInspectorButton, 11> environmentSectionHeaders_;
        std::array<bool, 11> environmentSectionExpanded_ = {};
        bool environmentSectionsCreated_ = false;
        SceneInspectorComboBox environmentPreset_;
        SceneInspectorSlider weatherTransitionDuration_;
        SceneInspectorButton weatherApplyNowButton_;
        SceneInspectorButton weatherStartTransitionButton_;
        SceneInspectorButton weatherCancelTransitionButton_;
        int selectedWeatherPreset_ = 0;
        float weatherTransitionDurationSeconds_ = 8.0f;
        bridge::WeatherTransitionController weatherTransition_;
        wi::ecs::Entity weatherTransitionEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::WeatherState weatherTransitionBefore_{};
        std::uint64_t weatherTransitionSceneRevision_ = 0;
        SceneInspectorComboBox skyMode_;
        SceneInspectorCheckBox aerialPerspective_;
        SceneInspectorSlider skyExposure_;
        SceneInspectorSlider stars_;
        SceneInspectorCheckBox nightAuroraEnabled_;
        SceneInspectorCheckBox shootingStarsEnabled_;
        std::array<SceneInspectorSlider,3> shootingStarsSliders_;
        SceneInspectorButton shootingStarsPreview_;
        bridge::ShootingStarsState meteorSliderBefore_,meteorSliderAfter_;
        wi::ecs::Entity meteorSliderEntity_=wi::ecs::INVALID_ENTITY;
        bool meteorSliderActive_=false;
        void CreateShootingStarsControls();
        void RefreshShootingStarsControls(bool visible,bool procedural);
        void PreviewShootingStarsSlider(std::size_t index,float value);
        void CommitShootingStarsSlider(std::size_t index,float value);
        SceneInspectorCheckBox moonEnabled_;
        SceneInspectorComboBox moonPhasePreset_;
        SceneInspectorComboBox moonMovement_;
        std::array<SceneInspectorSlider, 5> moonSliders_;
        bridge::MoonState moonSliderBefore_, moonSliderAfter_;
        wi::ecs::Entity moonSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bool moonSliderActive_ = false;
        void CreateMoonControls();
        void RefreshMoonControls(bool visible, bool procedural);
        void PreviewMoonSlider(std::size_t index, float value);
        void CommitMoonSlider(std::size_t index, float value);
        std::array<SceneInspectorSlider, static_cast<std::size_t>(NightField::Count)> nightSkySliders_;
        SceneInspectorSlider ambientIntensity_;
        SceneInspectorSlider fogStart_;
        SceneInspectorSlider fogDensity_;
        SceneInspectorCheckBox heightFog_;
        SceneInspectorSlider fogHeightStart_;
        SceneInspectorSlider fogHeightEnd_;
        void CaptureCloudBodyReplay();
        uint32_t cloudBodyReplayFrames_=0;
        bool cloudBodyReplayCaptured_=false;
        RenegadeComboBox cloudFormation_;
        SceneInspectorSlider cloudCoverage_;
        SceneInspectorSlider cloudMovementSpeed_;
        SceneInspectorSlider cloudStartHeight_;
        SceneInspectorSlider cloudThickness_;
        SceneInspectorCheckBox cloudsCastShadow_;
        SceneInspectorComboBox lightningMode_;
        SceneInspectorSlider sheetLightningFrequency_, forkLightningFrequency_, lightningGlow_, lightningBranches_, thunderVolume_;
        SceneInspectorCheckBox lightningThunder_, lightningDelay_;
        SceneInspectorComboBox lightningSoundSet_;
        renegade::runtime::RuntimeSheetLightning studioSheetLightning_;
        renegade::runtime::RuntimeForkLightning studioForkLightning_;
        void CreateLightningControls();
        void RefreshLightningControls();
        void CommitLightning(const bridge::LightningAuthoringState& state);
        SceneInspectorComboBox precipitationMode_;
        SceneInspectorSlider precipitationIntensity_;
        SceneInspectorSlider precipitationFallSpeed_;
        SceneInspectorSlider precipitationParticleScale_;
        SceneInspectorSlider precipitationWindAzimuth_;
        SceneInspectorSlider precipitationWindSpeed_;
        SceneInspectorSlider precipitationTurbulence_;
        SceneInspectorComboBox sunPreset_;
        SceneInspectorSlider sunTime_;
        SceneInspectorSlider sunAzimuth_;
        SceneInspectorSlider sunElevation_;
        SceneInspectorSlider sunPreviewSpeed_;
        SceneInspectorButton sunPlayButton_;
        SceneInspectorButton sunPauseButton_;
        SceneInspectorCheckBox oceanEnabled_;
        SceneInspectorComboBox oceanPreset_;
        SceneInspectorComboBox oceanResolution_;
        SceneInspectorSlider oceanWaterHeight_;
        SceneInspectorSlider oceanPatchLength_;
        SceneInspectorSlider oceanWaveAmplitude_;
        SceneInspectorSlider oceanChoppyScale_;
        SceneInspectorSlider oceanTimeScale_;
        SceneInspectorSlider oceanWindAzimuth_;
        SceneInspectorSlider oceanWindSpeed_;
        SceneInspectorSlider oceanWindDependency_;
        SceneInspectorSlider oceanSurfaceDetail_;
        SceneInspectorSlider oceanDisplacementTolerance_;
        SceneInspectorSlider oceanWaterRed_;
        SceneInspectorSlider oceanWaterGreen_;
        SceneInspectorSlider oceanWaterBlue_;
        SceneInspectorSlider oceanWaterOpacity_;
        SceneInspectorSlider oceanExtinctionRed_;
        SceneInspectorSlider oceanExtinctionGreen_;
        SceneInspectorSlider oceanExtinctionBlue_;
        wi::gui::Label terrainLabel_;
        SceneInspectorButton createTerrainButton_;
        wi::gui::Label terrainSizeReadout_;
        SceneInspectorButton expandTerrainButton_;
        SceneInspectorSlider terrainChunkScale_;
        SceneInspectorSlider terrainMinimumHeight_;
        SceneInspectorSlider terrainMaximumHeight_;
        SceneInspectorSlider terrainLowAltitudeBlend_;
        SceneInspectorSlider terrainBaseBlend_;
        SceneInspectorSlider terrainSlopeBlend_;
        SceneInspectorSlider terrainLodBias_;
        wi::gui::Label terrainMaterialLabel_;
        SceneInspectorComboBox terrainMaterialPreset_;
        SceneInspectorSlider terrainTextureScale_;
        SceneInspectorButton terrainApplyDefaultGrassButton_;
        SceneInspectorButton terrainReloadMaterialButton_;
        wi::gui::Label terrainSculptLabel_;
        SceneInspectorComboBox terrainSculptMode_;
        SceneInspectorSlider terrainBrushRadius_;
        SceneInspectorSlider terrainBrushStrength_;
        SceneInspectorSlider terrainBrushFalloff_;
        wi::gui::Label terrainBrushReadout_;
        wi::gui::Label terrainStrokeDiagnostic_;
        wi::gui::Label terrainRiverLabel_;
        SceneInspectorButton terrainRiverBrushButton_;
        SceneInspectorSlider terrainRiverWidth_;
        SceneInspectorSlider terrainRiverCarveDepth_;
        SceneInspectorSlider terrainRiverCarveBank_;
        SceneInspectorButton terrainRiverFitButton_;
        SceneInspectorButton terrainRiverReflectionAlignButton_;
        SceneInspectorButton terrainRiverRockyBedButton_;
        SceneInspectorButton terrainRiverCarveButton_;
        SceneInspectorButton terrainRiverSoftenButton_;
        SceneInspectorButton terrainRiverUnlinkButton_;
        SceneInspectorButton terrainRiverFlowSlowerButton_;
        SceneInspectorButton terrainRiverFlowFasterButton_;
        SceneInspectorButton terrainRiverFlowReverseButton_;
        SceneInspectorSlider terrainRiverFlowSpeed_;
        SceneInspectorSlider terrainRiverFlowDirection_;
        SceneInspectorButton riverFlowEnable_,riverFlowFoam_,riverFlowReverse_,riverFlowReset_,riverFlowArrows_,riverFlowRapids_,riverFlowStartFoam_;
        SceneInspectorButton riverConnect_,riverDisconnect_,riverConnectCancel_,riverDrawTributary_;
        SceneInspectorButton riverNodeWidthReset_,riverFlowStartHere_;
        SceneInspectorSlider riverNodeWidth_;
        std::string riverDrawingReceiver_,riverDrawingControl_;
        uint64_t riverDrawingSceneRevision_=0;
        DirectX::XMFLOAT3 riverDrawingAnchor_{};
        std::string riverConnectionSource_;
        uint64_t riverConnectionSceneRevision_=0;
        std::array<SceneInspectorSlider,9> riverFlowSliders_;
        wi::gui::Label riverFlowStatus_;
        bool riverFlowArrowsVisible_=false;
        std::array<SceneInspectorSlider, 5> terrainRiverAppearance_;
        SceneInspectorSlider terrainRiverFogDensity_;
        SceneInspectorButton terrainRiverExtendFloorButton_;
        wi::gui::Label terrainRiverStatus_;
        wi::gui::Window renderWorkspacePanel_;
        wi::gui::Label renderWorkspaceTitle_;
        SceneInspectorCheckBox renderVerticalSync_;
        SceneInspectorCheckBox renderParallelRendering_;
        SceneInspectorButton detectStaticObjects_;
        wi::gui::Label renderImageLabel_;
        SceneInspectorComboBox renderTonemap_;
        SceneInspectorSlider renderExposure_;
        SceneInspectorSlider renderBrightness_;
        SceneInspectorSlider renderContrast_;
        SceneInspectorSlider renderSaturation_;
        SceneInspectorSlider renderHdrCalibration_;
        wi::gui::Label renderColorGradingLabel_;
        SceneInspectorCheckBox renderColorGradingEnabled_;
        SceneInspectorComboBox renderLutLibrary_;
        SceneInspectorButton renderLutImport_;
        SceneInspectorButton renderLutClear_;
        std::vector<bridge::ColorGradingLutEntry> renderLutChoices_;
        wi::gui::Label renderBloomLabel_;
        SceneInspectorCheckBox renderBloomEnabled_;
        SceneInspectorSlider renderBloomThreshold_;
        SceneInspectorCheckBox renderEyeAdaptationEnabled_;
        SceneInspectorSlider renderEyeAdaptationKey_;
        SceneInspectorSlider renderEyeAdaptationRate_;
        wi::gui::Label renderAntiAliasingLabel_;
        SceneInspectorComboBox renderAntiAliasing_;
        wi::gui::Label renderPostFxLabel_;
        SceneInspectorCheckBox renderDepthOfFieldEnabled_;
        SceneInspectorSlider renderDepthOfFieldStrength_;
        SceneInspectorCheckBox renderMotionBlurEnabled_;
        SceneInspectorSlider renderMotionBlurStrength_;
        SceneInspectorCheckBox renderSharpenEnabled_;
        SceneInspectorSlider renderSharpenAmount_;
        SceneInspectorCheckBox renderChromaticAberrationEnabled_;
        SceneInspectorSlider renderChromaticAberrationAmount_;
        SceneInspectorCheckBox renderDitherEnabled_;
        wi::gui::Label renderAmbientOcclusionLabel_;
        SceneInspectorComboBox renderAmbientOcclusion_;
        SceneInspectorSlider renderAmbientOcclusionPower_;
        SceneInspectorSlider renderAmbientOcclusionRange_;
        SceneInspectorSlider renderAmbientOcclusionSampleCount_;
        wi::gui::Label renderGlobalIlluminationLabel_;
        SceneInspectorCheckBox renderSsgiEnabled_;
        SceneInspectorSlider renderSsgiDepthRejection_;
        SceneInspectorSlider renderGiBoost_;
        wi::gui::Label renderReflectionsLabel_;
        SceneInspectorCheckBox renderPlanarReflectionsEnabled_;
        SceneInspectorSlider renderPlanarReflectionResolutionScale_;
        SceneInspectorComboBox renderPlanarReflectionMsaa_;
        SceneInspectorCheckBox renderSsrEnabled_;
        SceneInspectorComboBox renderSsrQuality_;
        SceneInspectorSlider renderReflectionRoughnessCutoff_;
        wi::gui::Label renderRayTracingLabel_;
        wi::gui::Label renderRayTracingCapability_;
        SceneInspectorCheckBox renderRaytracedShadowsEnabled_;
        SceneInspectorCheckBox renderRaytracedReflectionsEnabled_;
        SceneInspectorSlider renderRaytracedReflectionsRange_;
        SceneInspectorComboBox renderRaytracedReflectionsQuality_;
        SceneInspectorCheckBox renderRaytracedDiffuseEnabled_;
        SceneInspectorSlider renderRaytracedDiffuseRange_;
        SceneInspectorComboBox renderRaytracedDiffuseQuality_;
        SceneInspectorCheckBox renderSurfelGiEnabled_;
        wi::gui::Label renderPathTraceLabel_;
        wi::gui::Label renderPathTraceStatus_;
        SceneInspectorButton renderPathTraceToggle_;
        SceneInspectorSlider renderPathTraceSamples_;
        SceneInspectorSlider renderPathTraceBounces_;
        SceneInspectorButton renderPathTraceRestart_;
        wi::gui::Label renderLightmapBakeLabel_;
        wi::gui::Label renderLightmapBakeStatus_;
        SceneInspectorComboBox renderLightmapResolution_;
        SceneInspectorComboBox renderLightmapUvSource_;
        SceneInspectorCheckBox renderLightmapBlockCompression_;
        SceneInspectorButton renderLightmapStart_;
        SceneInspectorButton renderLightmapStop_;
        SceneInspectorButton renderLightmapClear_;
        SceneInspectorButton renderLightmapPreview_;
        wi::gui::Label renderVertexAoBakeLabel_;
        wi::gui::Label renderVertexAoBakeStatus_;
        SceneInspectorSlider renderVertexAoRayCount_;
        SceneInspectorSlider renderVertexAoRayLength_;
        SceneInspectorButton renderVertexAoCompute_;
        SceneInspectorButton renderVertexAoClear_;
        bridge::LightmapBakeSettings lightmapBakeSettings_;
        bridge::LightmapBakeSession lightmapBakeSession_;
        bridge::VertexAoBakeSettings vertexAoBakeSettings_;
        std::string renderBakeLastMessage_;
        SceneInspectorButton focusButton_;
        SceneInspectorButton duplicateButton_;
        SceneInspectorButton deleteButton_;
        SceneInspectorButton undoButton_;
        SceneInspectorButton redoButton_;
        SceneInspectorButton saveButton_;
        SceneInspectorButton saveAsButton_;
        SceneInspectorButton reopenButton_;
        wi::gui::Window contentPanel_;
        wi::gui::Label contentLabel_;
        wi::gui::Label contentPlaceholder_;
        bridge::AssetBrowserService assetBrowserService_;
        std::string assetBrowserCurrentFolder_ = "Content";
        wi::gui::Window projectHubPanel_;
        RenegadeProjectHub projectHubChrome_;
        RenegadeProjectLoadingOverlay projectLoadingOverlay_;
        wi::gui::Label hubBrandLabel_;
        wi::gui::Label hubTitleLabel_;
        wi::gui::Label hubSubtitleLabel_;
        wi::gui::TextInputField projectNameInput_;
        RenegadeButton createProjectButton_;
        RenegadeButton openProjectButton_;
        RenegadeButton openSceneButton_;
        wi::gui::Label recentProjectsLabel_;
        std::array<
            RenegadeButton,
            bridge::ProjectService::MaximumRecentProjects> recentProjectButtons_;
        wi::gui::Label selectedProjectLabel_;
        RenegadeButton launchProjectButton_;
        RenegadeButton continueProjectButton_;
        wi::gui::Label hubMessageLabel_;
        RenegadeTextInputField hubNewProjectNameInput_;
        RenegadeButton hubNewProjectConfirmButton_;
        RenegadeButton hubNewProjectCancelButton_;
        RenegadeButton gridToggleButton_;
        RenegadePhysicsLabStudioChrome studioChrome_;
        RenegadeAssistantDock assistantDock_;
        std::vector<std::string> playerPrefabChoices_;
        RenegadeComboBox playerPrefab_;
        RenegadeButton playerPrefabSave_, playerPrefabReset_;
        wi::gui::Label playerPrefabStatus_;
        void SaveSelectedPlayerPrefab();
        void ApplySelectedPlayerPrefab(std::string assetId);
        void ResetSelectedPlayerPrefab();
        void RefreshPlayerPrefabInspector();
        RenegadeButton playerAssembly_, playerEquipment_;
        void CreateProjectileEditor();
        void OpenWeaponProjectileEditor();
        void OpenProjectileAssetEditor();
        void RefreshProjectileMeshChoices();
        void UpdateProjectilePreview(float dt);
        void RefreshWeaponProjectileEditor();
        void RefreshProjectileChoices();
        void RefreshProjectileEditorLayout();
        void RefreshWeaponProjectileLayout();
        wi::gui::Window weaponProjectilePanel_, projectileCreatePanel_;
        RenegadeComboBox projectileWeapon_, projectileAction_, projectileFireMode_, projectileChoice_, projectilePreset_;
        wi::gui::TextInputField projectileSearch_, projectileName_;
        wi::gui::Slider projectileSpeed_, projectileGravity_, projectileLifetime_;
        RenegadeButton equipmentProjectile_, projectileAssign_, projectileNew_, projectileEditCopy_,
            projectileClose_, projectileSave_, projectileCancel_;
        wi::gui::Label projectileSummary_, projectileCreateHelp_;
        std::vector<bridge::StableId> projectileChoices_;
        std::vector<bridge::EquipmentAction> projectileActions_;
        bridge::StableId projectilePreferred_;
        float projectileDraftDamage_=10;
        bridge::StableId projectileDraftMesh_, projectileEditorProject_;
        std::vector<bridge::StableId> projectileMeshChoices_;
        RenegadeComboBox projectileMesh_;
        wi::gui::Slider projectileVisualScale_, projectileRotationX_, projectileRotationY_, projectileRotationZ_;
        RenegadeButton projectileImportMesh_, projectileSocketEdit_;
        RenegadeComboBox projectileSocket_, projectileSecondSocket_, projectileSocketPolicy_;
        wi::gui::Slider projectileReleaseTime_, projectileHitscanRange_, projectileHitscanDamage_;
        wi::gui::Slider projectileStormRadius_,projectileStormDuration_,projectileStormCount_,projectileStormDamage_;
        RenegadeComboBox projectileReleaseMode_;
        RenegadeButton projectileAdvanced_;
        wi::gui::Window projectileTimingPanel_;
        RenegadeButton projectileTimingOpen_, projectileTimingPlay_, projectileTimingMark_, projectileTimingUse_, projectileTimingClose_;
        wi::gui::Slider projectileTimingCursor_, projectileTimingMarker_;
        wi::gui::Label projectileTimingImage_, projectileTimingInfo_;
        std::unique_ptr<ModelImportPreview> projectileTimingPreview_;
        void OpenProjectileTiming();
        void UpdateProjectileTiming(float dt);
        float projectileTimingDuration_=0;
        bool projectileAdvancedVisible_=false;
        size_t projectileAvailableSocketCount_=0;
        int projectileEditorLayout_=-1, projectileWeaponLayout_=-1;
        RenegadeComboBox projectileEffectA_, projectileEffectB_, projectileImpactEffect_, projectileImpactMode_;
        wi::gui::Slider projectileEffectSize_, projectileEffectRate_, projectileEffectLife_, projectileEffectOffset_,
            projectileDamage_, projectileStuckLife_, projectileEmbedDepth_;
        void SetProjectileEffectControls(const bridge::ProjectileAssetDocument&);
        std::vector<bridge::ProjectileEffectLayer> ProjectileEffectControls() const;
        std::vector<std::string> projectileSocketNames_;
        wi::gui::Window launchSocketPanel_;
        RenegadeComboBox launchSocketChoice_, launchSocketPart_, launchSocketParent_;
        wi::gui::TextInputField launchSocketName_;
        RenegadeButton launchSocketNew_, launchSocketRemove_, launchSocketPlace_,
            launchSocketFireSpot_, launchSocketApply_, launchSocketClose_, launchSocketFit_;
        std::array<SceneInspectorSlider,6> launchSocketValues_;
        wi::gui::Label launchSocketImage_, launchSocketHelp_;
        std::vector<bridge::LaunchSocketDefinition> launchSocketDraft_;
        std::vector<bridge::PlayerViewBoneChoice> launchSocketParents_;
        std::unique_ptr<ModelImportPreview> launchSocketPreview_;
        int launchSocketSelected_=0, launchSocketDrag_=0;
        bool launchSocketRefreshing_=false, launchSocketReload_=false, launchSocketChanged_=false,
            launchSocketPlacing_=false, launchSocketRestoreAssembly_=false;
        XMFLOAT2 launchSocketPointer_ = {};
        std::unique_ptr<ModelImportPreview> projectilePreview_;
        wi::gui::Label projectilePreviewImage_, projectilePreviewInfo_;
        RenegadeButton projectilePreviewFit_;
        int projectilePreviewDrag_ = 0;
        XMFLOAT2 projectilePreviewPointer_ = {};
        bridge::StableId projectilePreviewMesh_, projectilePreviewProject_;
        float projectilePreviewScale_ = -1;
        std::array<float,3> projectilePreviewRotation_ = {};
        bool projectileStandaloneEditor_=false;
        bool modelImportFromProjectile_=false;
        bool modelImportFromVehicle_ = false;
        wi::gui::Window equipmentPanel_;
        RenegadeComboBox equipmentPrimary_, equipmentOffHand_, equipmentHandUse_;
        wi::gui::TextInputField equipmentName_;
        RenegadeButton equipmentCreate_, equipmentApply_, equipmentClose_;
        wi::gui::Label equipmentHelp_, equipmentStatus_;
        std::vector<bridge::StableId> equipmentChoices_;
        bridge::StableId equipmentProject_;
        wi::ecs::Entity equipmentPlayer_=wi::ecs::INVALID_ENTITY;
        wi::gui::Window assemblyPanel_, assemblyFirearmPanel_;
        RenegadeButton assemblyFirearmButton_, assemblyHandButton_;
        wi::gui::Window assemblyHandPanel_;
        RenegadeComboBox assemblyHandPage_, assemblyOffWeapon_;
        std::array<wi::gui::ComboBox,3> assemblyHandBones_, assemblyBlockClips_;
        std::array<wi::gui::ComboBox,12> assemblyDirectionalClips_;
        std::array<wi::gui::ComboBox,4> assemblyAttackVariants_;
        std::array<SceneInspectorSlider,25> assemblyHandValues_;
        RenegadeCheckBox assemblyAvoidance_, assemblyPreviewShield_;
        std::vector<std::string> assemblyPreviewActions_;
        wi::gui::Label assemblyHandHelp_;
        wi::gui::Label assemblyFirearmHelp_;
        SceneInspectorSlider assemblyCapacity_, assemblyShotInterval_;
        RenegadeCheckBox assemblyPartialReload_;
        wi::gui::Label assemblyImage_, assemblyStatus_;
        RenegadeComboBox assemblyArms_, assemblyWeapon_, assemblyBone_, assemblyAction_, assemblyActionPage_;
        std::array<wi::gui::ComboBox, bridge::FirstPersonAssemblyActions.size()> assemblyArmsClips_, assemblyWeaponClips_;
        std::array<SceneInspectorSlider, 12> assemblyValues_;
        wi::gui::Slider assemblyTime_;
        wi::gui::TextInputField assemblyName_;
        RenegadeButton assemblyLoad_, assemblyPreviewButton_, assemblyPlay_, assemblySave_, assemblySaveNew_, assemblyUndo_, assemblyRedo_, assemblyClose_;
        bridge::CommandService assemblyCommands_;
        bridge::StableId assemblyAssetId_;
        std::string assemblyOriginalHash_;
        std::unique_ptr<ModelImportPreview> assemblyPreview_;
        bridge::FirstPersonAssemblySettings assemblySettings_;
        std::vector<bridge::StableId> assemblyPartIds_;
        std::vector<bridge::PlayerViewBoneChoice> assemblyBones_;
        bridge::StableId assemblyProjectId_;
        std::array<std::string,3> assemblyPartHashes_;
        wi::ecs::Entity assemblyPlayer_ = wi::ecs::INVALID_ENTITY;
        bool assemblyRefreshing_ = false;
        bool assemblyPreviewRefreshPending_ = false, assemblyDraftPreviewDirty_ = true;
        float assemblyPreviewRefreshDelay_ = 0;
        struct ImportMaterials;
        std::shared_ptr<ImportMaterials> importMaterials_;
        wi::gui::Window modelImportPanel_;
        wi::gui::ComboBox modelImportMaterial_, modelImportMapSlot_;
        wi::gui::Button modelImportAssignMap_;
        wi::gui::Label modelImportMapInfo_, modelImportWarnings_;
        wi::gui::Label modelImportSummary_;
        wi::gui::Label modelImportPreviewImage_;
        wi::gui::Button modelImportRotateLeft_;
        wi::gui::Button modelImportRotateRight_;
        wi::gui::ComboBox modelImportClip_;
        struct ActionRowWidgets {
            wi::gui::Button preview;
            wi::gui::TextInputField name, start, end, speed;
            wi::gui::ComboBox type, source;
        };
        struct ActionEntries {
            std::vector<bridge::CreatorAnimationImportRecipe> rows;
            int selected=-1;
        } actionEntries_;
        wi::gui::Window actionTable_;
        wi::gui::Window actionSources_;
        std::vector<std::unique_ptr<wi::gui::Button>> sourceClipButtons_;
        wi::gui::Label sourceHeading_, entriesHeading_;
        std::array<wi::gui::Label,6> entryHeaders_;
        wi::gui::Button removeEntry_;
        void PreviewActionSource(int index);
        void PositionActionRow(ActionRowWidgets& row, int index);

        wi::gui::Button referencePose_, addEntry_, entryUndo_, entryRedo_;
        wi::gui::Label entryHint_;
        std::vector<std::unique_ptr<ActionRowWidgets>> actionWidgets_;
        std::vector<ActionEntries> entryUndoStack_, entryRedoStack_;
        size_t actionSourceCount_=0;
        void RefreshCharacterClips();
        void SyncActionSources();
        void SelectActionEntry(int row);
        void CreateActionRow(int row);
        void EditActionRow(int row,int field,const std::string& value,int choice=-1);
        void RememberActionEdit();
        void UndoActionEdit(bool redo);
        wi::gui::Button modelImportAddAnimation_;
        std::vector<std::string> modelImportActions_;
        wi::gui::Button modelImportPlay_;
        wi::gui::Button modelImportRestart_;
        wi::gui::Slider modelImportTime_;
        wi::gui::Slider modelImportSpeed_;
        std::unique_ptr<ModelImportPreview> modelImportPreview_;
        wi::gui::TextInputField modelImportName_;
        wi::gui::ComboBox modelImportFolderChoices_, modelImportRole_;
        wi::gui::TextInputField modelImportFolder_, modelImportTags_;
        wi::gui::Button modelImportCommit_;
        wi::gui::Button modelImportCancel_;
        std::unique_ptr<bridge::ModelImportCandidate> modelImportCandidate_;
        bridge::StableId modelImportProjectId_;
        std::uint64_t modelImportGeneration_ = 0;
        TestLevelRuntimeProcess testLevelRuntime_;
        bool testLevelFrameSuspended_ = false;
        bool projectPreviewActive_ = false;
        wi::gui::Window scenePrefabSavePanel_;
        SceneInspectorTextInputField scenePrefabName_;
        SceneInspectorButton scenePrefabSaveButton_,scenePrefabCancelButton_;
        wi::gui::Label scenePrefabHelp_;
        std::vector<wi::ecs::Entity> scenePrefabSaveSelection_;
        std::uint64_t scenePrefabSaveRevision_=~0ull;
        bool scenePrefabSaving_=false;
        Translator gizmo_;
        wi::scene::TransformComponent multiInspectorTransform_;
        wi::graphics::Shader gridVertexShader_;
        wi::graphics::Shader gridPixelShader_;
        wi::graphics::PipelineState gridPipeline_;
        wi::graphics::PipelineState playerMarkerPipeline_;
        void LoadPlayerMarkerResources();
        void DrawPlayerStartMarkers(wi::graphics::CommandList cmd) const;
        wi::graphics::Texture selectionOutlineMask_;
        wi::graphics::Texture selectionOutlineMaskMsaa_;
        wi::scene::TransformComponent editorCameraTransform_;
        wi::ecs::Entity gizmoEntity_ = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity outlinedSelection_ = wi::ecs::INVALID_ENTITY;
        std::vector<wi::ecs::Entity> outlinedEntities_;
        std::vector<std::uint8_t> outlinedEntityPreviousStencils_;
        bridge::TransformState gizmoTransformBefore_;
        std::vector<std::pair<wi::ecs::Entity,bridge::TransformState>> selectionTransformsBefore_;
        std::uint64_t gizmoSelectionRevision_=~0ull, outlineSelectionRevision_=~0ull;
        wi::ecs::Entity editingAssembly_=wi::ecs::INVALID_ENTITY;
        std::uint64_t editingSceneRevision_=~0ull;
        bool selectionGesture_=false, selectionBox_=false, selectionGestureAdd_=false;
        XMFLOAT4 selectionGestureStart_={}, selectionGestureEnd_={};
        wi::ecs::Entity selectionGestureHit_=wi::ecs::INVALID_ENTITY;
        std::unique_ptr<bridge::RiverNodeMovePreview> riverGizmoPreview_;
        std::uint64_t riverGizmoPreviewRevision_=0;
        XMFLOAT4 viewportBounds_ = {};
        XMFLOAT4 cameraPointerAnchor_ = {};
        float cameraMoveSpeed_ = 5.0f;
        bool gizmoDragActive_ = false;
        bool flyCameraActive_ = false;
        bool gizmoSuppressedForCameraView_ = false;
        bool gridVisible_ = true;
        int lastDrawerTab_ = 0;
        bool workspaceLayoutDirty_ = false;
        bool inspectorRefreshPending_ = false;
        bool weatherSliderActive_ = false;
        WeatherField weatherSliderField_ = WeatherField::SkyExposure;
        wi::ecs::Entity weatherSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::WeatherState weatherSliderBefore_;
        bridge::WeatherState weatherSliderAfter_;
        bool environmentWorkspaceActive_ = false;
        bool nightSliderActive_ = false;
        NightField nightSliderField_ = NightField::Gradient;
        wi::ecs::Entity nightSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::NightSkyState nightSliderBefore_, nightSliderAfter_;
        bool terrainWorkspaceActive_ = false;
        bool vegetationWorkspace_ = false;
        bool renderWorkspaceActive_ = false;
        bool renderSliderActive_ = false;
        bool renderSliderHadCarrierBefore_ = false;
        RenderField renderSliderField_ = RenderField::Exposure;
        bridge::RenderSettingsState renderSliderBefore_;
        bridge::RenderSettingsState renderSliderAfter_;
        bridge::RenderSettingsState appliedRenderSettings_;
        bool appliedRenderSettingsInitialized_ = false;
        std::uint64_t appliedRenderSettingsSceneRevision_ = 0;
        wi::ecs::Entity wd01SynchronizedTerrainEntity_ =
            wi::ecs::INVALID_ENTITY;
        std::size_t wd01SynchronizedChunkCount_ = 0;
        bool pathTracePreviewActive_ = false;
        int pathTraceTargetSamples_ = 1024;
        std::uint32_t pathTraceBounceCount_ = 1;
        std::uint32_t pathTracePreviousBounceCount_ = 1;
        bool precipitationSliderActive_ = false;
        PrecipitationField precipitationSliderField_ =
            PrecipitationField::Intensity;
        wi::ecs::Entity precipitationSliderEntity_ =
            wi::ecs::INVALID_ENTITY;
        bridge::PrecipitationState precipitationSliderBefore_;
        bridge::PrecipitationState precipitationSliderAfter_;
        bool sunSliderActive_ = false;
        SunField sunSliderField_ = SunField::Time;
        bridge::SunState sunSliderBefore_;
        bridge::SunState sunSliderAfter_;
        bool sunPreviewPlaying_ = false;
        float sunPreviewSpeedHoursPerSecond_ = 0.100f;
        bridge::SunState sunPreviewBefore_;
        bridge::SunState sunPreviewCurrent_;
        bool oceanSliderActive_ = false;
        OceanField oceanSliderField_ = OceanField::WaterHeight;
        wi::ecs::Entity oceanSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::OceanState oceanSliderBefore_;
        bridge::OceanState oceanSliderAfter_;
        bool pendingOceanEnabled_ = false;
        int pendingOceanResolution_ = 512;
        bridge::OceanPreset pendingOceanPreset_ = bridge::OceanPreset::Calm;
        bool terrainSliderActive_ = false;
        TerrainField terrainSliderField_ = TerrainField::ChunkScale;
        wi::ecs::Entity terrainSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::TerrainState terrainSliderBefore_;
        bridge::TerrainState terrainSliderAfter_;
        bool terrainTextureScaleActive_ = false;
        wi::ecs::Entity terrainMaterialEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::TerrainMaterialState terrainMaterialBefore_;
        bridge::TerrainMaterialState terrainMaterialAfter_;
        bridge::TerrainMaterialPreset pendingTerrainMaterialPreset_ =
            bridge::TerrainMaterialPreset::Meadow;
        bridge::TerrainSculptMode terrainSculptModeValue_ =
            bridge::TerrainSculptMode::Raise;
        float terrainBrushRadiusValue_ = 12.0f;
        float terrainBrushStrengthValue_ = 1.0f;
        float terrainBrushFalloffValue_ = 0.55f;
        float terrainFlattenHeight_ = 0.0f;
        bool terrainStrokeActive_ = false;
        bool terrainStrokeChanged_ = false;
        wi::ecs::Entity terrainStrokeEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::TerrainSculptState terrainStrokeBefore_;
        bool terrainRiverBrushActive_ = false;
        bool terrainRiverStrokeActive_ = false;
        float terrainRiverWidthValue_ = 8.0f;
        float terrainRiverCarveDepthValue_ = bridge::DefaultRiverBedDepthMeters;
        float terrainRiverCarveBankValue_ = bridge::DefaultRiverBankWidthMeters;
        wi::ecs::Entity terrainRiverInspectorEntity_ = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity terrainRiverInspectorTerrain_ = wi::ecs::INVALID_ENTITY;
        std::size_t terrainRiverInspectorUndoCount_ = std::size_t(-1);
        std::size_t terrainRiverInspectorRedoCount_ = std::size_t(-1);
        bool terrainRiverInspectorLinked_ = false;
        bool terrainRiverInspectorMetadataValid_ = false;
        std::vector<XMFLOAT3> terrainRiverStrokePoints_;
        bool lightSliderActive_ = false;
        LightField lightSliderField_ = LightField::Intensity;
        wi::ecs::Entity lightSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::LightState lightSliderBefore_;
        bridge::LightState lightSliderAfter_;
        bool cameraSliderActive_ = false;
        CameraField cameraSliderField_ = CameraField::FieldOfView;
        wi::ecs::Entity cameraSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::CameraState cameraSliderBefore_;
        bridge::CameraState cameraSliderAfter_;
        bool materialInspectorVisible_ = false;
        float materialInspectorBottom_ = 630.0f;
        std::size_t materialInspectorMaterialCount_ = 0;
        wi::ecs::Entity materialInspectorEntity_ = wi::ecs::INVALID_ENTITY;
        wi::scene::MaterialComponent::SHADERTYPE materialInspectorShaderType_ =
            wi::scene::MaterialComponent::SHADERTYPE_PBR;
        bool materialSliderActive_ = false;
        MaterialField materialSliderField_ = MaterialField::Roughness;
        wi::ecs::Entity materialSliderEntity_ = wi::ecs::INVALID_ENTITY;
        bridge::MaterialState materialSliderBefore_;
        bridge::MaterialState materialSliderAfter_;
        wi::scene::LightComponent::LightType pendingLightType_ =
            wi::scene::LightComponent::POINT;
        wi::scene::LightComponent::LightType lightPlacementType_ =
            wi::scene::LightComponent::POINT;
        bool lightPlacementActive_ = false;
        bool creatorAssetPlacementActive_ = false;
        bool guideAfterPlacement_ = false;
        bridge::StableId creatorAssetPlacementId_;
        std::string creatorAssetPlacementLabel_;
        XMFLOAT2 creatorAssetDropPoint_ = {};
        bool creatorAssetDropPending_ = false;
        bool projectHubVisible_ = true;
        bool hubNewProjectMode_ = false;
        std::function<void()> exitRequestHandler_;
        int selectedRecentProject_ = -1;
        EditorAction pendingAction_ = EditorAction::None;
        bool windowsGameBuildPreparationActive_ = false;
        bool windowsGameBuildRequested_ = false;
        wi::jobsystem::context sceneOpenWorkload_;
        wi::jobsystem::context projectLoadWorkload_;
        wi::jobsystem::context decalTextureImportWorkload_;
        wi::jobsystem::context materialTextureImportWorkload_;
        std::string openingScenePath_;
        bool sceneOpenInProgress_ = false;
        bool levelWorkspaceActive_ = true;
        bool scenePopupInputCaptured_ = false;

        enum class ImportWorkflow { None, Static, Animated, Character, Player };
        enum class ImportPage { Model, Materials, Actions, Advanced, Pose, Retarget };
        ImportWorkflow importWorkflow_ = ImportWorkflow::None;
        ImportPage importPage_ = ImportPage::Model;
        std::array<wi::gui::Button, 4> importWorkflowButtons_;
        std::array<wi::gui::Button, 6> importPageButtons_;
        wi::gui::Button rtOpen_, rtSourceTurn_, rtTargetTurn_, rtBake_;
        wi::gui::ComboBox rtSource_, rtTarget_, rtClip_;
        wi::gui::Label rtSummary_;
        wi::allocator::shared_ptr<wi::scene::Scene> rtScene_;
        std::vector<int> rtPairs_;
        std::vector<std::string> rtSourceNames_, rtTargetNames_;
        std::map<std::string,XMFLOAT4> rtSourcePose_;
        std::string rtFile_;
        void CreateRetargetWorkspace();
        void OpenRetargetSource();
        void SelectRetargetBone();
        void UpdateRetargetStatus();
        void RotateRetargetBone(bool source);
        void BakeRetargetClip();
        void DrawRetargetSource(wi::graphics::CommandList) const;
        std::array<wi::gui::TextInputField, 7> importTransformFields_;
        wi::gui::Button importResetTransform_;
        SceneInspectorCheckBox importStaticObject_;
        void CreateImportRigTools();
        void EnterImportPose();
        void RefreshPoseFields();
        void HideImportPoseMarker();
        void DrawImportRig(wi::graphics::CommandList cmd) const;
        void UpdateImportRigInput();
        bool NavigateImportViewport();
        enum class ImportCameraDrag { None, Orbit, Pan };
        ImportCameraDrag importCameraDrag_ = ImportCameraDrag::None;
        XMFLOAT2 importCameraPointer_{};
        wi::gui::Label importNavigationHint_;
        enum class RigHandle { None, Target, Pole };
        RigHandle rigDrag_ = RigHandle::None;
        XMFLOAT3 dragTarget_{}, dragPole_{}, dragAnchor_{};
        XMFLOAT2 dragStart_{};
        std::map<std::string, XMFLOAT4> dragOriginalPose_;
        XMFLOAT3 ImportPosePoint(int field) const;
        XMFLOAT3 ProjectImportPoint(XMFLOAT3 world) const;
        XMFLOAT3 UnprojectImportPoint(XMFLOAT3 screen) const;
        bool RigEditingVisible() const;
        wi::gui::Slider poseInfluence_;
        void ApplyPoseEdit(bool solve);
        void ApplyReferencePose(bool original);
        void ImportPoseFile(bool save);
        std::map<std::string, XMFLOAT4> importPoseRotations_;
        std::vector<bridge::PlayerViewBoneChoice> importBones_;
        wi::gui::ComboBox importBone_;
        std::array<wi::gui::TextInputField, 9> importPoseFields_;
        wi::gui::Button poseRotate_, poseSolve_, poseCompare_, poseReset_, poseSave_, poseLoad_;
        wi::gui::Button importFront_, importFit_, importZoomIn_, importZoomOut_;
        wi::gui::Label importRigInfo_;
        bool comparingPose_ = false;
        wi::gui::Button importSide_, importStep_[2];
        bridge::CreatorModelTransformRecipe importTransform_;
        void CreateImportWorkspace();
        void SelectImportWorkflow(ImportWorkflow workflow);
        void LayoutImportWorkspace();
        void ResizeImportWorkspace(float width, float height);
        void ApplyImportTransform();
        void ApplySourceRigRotation();
        std::array<wi::gui::TextInputField,3> rtRigDegrees_;
        wi::gui::Button rtRigApply_,rtRigReset_;
        wi::ecs::Entity rtOrientationRoot_ = wi::ecs::INVALID_ENTITY;
        static constexpr int MapRows=5;
        std::array<wi::gui::ComboBox,MapRows> mapSourceRows_;
        std::array<wi::gui::Button,MapRows> mapTargetRows_;
        wi::gui::Button mapPrev_,mapNext_,mapUndo_,mapRedo_,mapReviewExtras_,mapHoldBranch_,clipPose_;
        wi::gui::Label mapSourceHeader_,mapTargetHeader_;
        wi::gui::TextInputField mapSearch_,mapSourceLabel_,mapTargetLabel_;
        wi::gui::ComboBox clipEditScope_, reviewSources_;
        wi::gui::Button reviewShowAll_, reviewAssign_;
        bool reviewingPairs_ = false;
        int reviewSource_ = -1;
        std::vector<std::string> sourceLabels_,targetLabels_;
        std::vector<int> mapFiltered_;
        std::set<int> mapKept_;
        int mapFirst_=0,mapTargetIndex_=-1;
        bool mapDragging_ = false;
        float mapDragY_ = 0;
        bool ScrollRetargetTable();
        bool mapEditingClip_=false,mapReplaying_=false,mapDirty_=false;
        struct EditableTake {
            int clip=-1;
            std::vector<bridge::RetargetPoseKey> keys;
        };
        std::map<int,EditableTake> mappedTakes_;
        std::vector<std::function<void()>> mapHistory_;
        std::size_t mapCursor_=0;
        void MapHistory(std::function<void()>);
        void ReplayMapEdit(bool redo);
        void SelectMapTarget(int target);
        void RefreshMapRows();
        void AssignMapSource(int target,int source);
        void RefreshBakedPreview(int clip,float time);
        bool WriteMappedTake(bool explicitBake);
        std::array<float,3> appliedRigAngles_{};
        float displayedPoseTime_ = -FLT_MAX;
        struct InspectorTools;
        std::shared_ptr<InspectorTools> inspectorTools_;
        void CreateInspectorTools();
        void RefreshSurfaceTools();
        void LayoutSurfaceTools(float width, float& y);
        void MoveSurfaceTools(bool hide, float offset);
        void RefreshProjectMaterials();
        void ApplySurfaceCopy(bool library);
        void SaveProjectMaterial();
        void UpdateAtmosphereTools(bool visible, bool clouds,
            std::array<std::vector<wi::gui::Widget*>, 11>& groups);
        float AtmosphereRowHeight(const wi::gui::Widget* child) const;
        void FinishAtmosphereColour(bool apply);
        mutable std::vector<XMFLOAT3> sourceScreenPoints_;

    };

    // The Physics Lab shares the live Scene render path and the Inspector dock.
    class PhysicsLabStudioRenderPath final : public StudioRenderPath
    {
    public:
        void Update(float dt) override
        {
            StudioRenderPath::Update(dt);
            SyncAudioInspectorPresentation();
        }

        void Render() const override
        {
            // Test Level owns the foreground Runtime. Its resource handoff
            // takes precedence over specialist Studio viewport routing.
            if (IsTestLevelRuntimeActive())
            {
                StudioRenderPath::Render();
                return;
            }
            StudioRenderPath::Render();
        }

        void Compose(wi::graphics::CommandList cmd) const override
        {
            // Shared composition suppresses world overlays in Physics Lab and
            // retains final foreground menus and loading covers.
            StudioRenderPath::Compose(cmd);
        }
    };

    class StudioApplication final : public wi::Application
    {
    public:
        void SetStartupScene(std::string filePath);
        void SetStartupHubInputBlocked(bool blocked) noexcept
        { renderer_.SetStartupHubInputBlocked(blocked); }
        void SetStartupDeveloperIdentity(const std::string& identity)
        { renderer_.SetStartupDeveloperIdentity(identity); }
        void DropScreenVideo(const std::string& file,float x,float y)
        {
            if (GetActivePath()==&screenEditorRenderer_) screenEditorRenderer_.DropVideo(file,x,y);
        }
        void SetExitRequestHandler(std::function<void()> handler);
        void RequestExit();
        void Initialize() override;

        // Workspace activation is resolved after Wicked completes the current
        // frame. ActivatePath() then owns the following frame, so the inactive
        // Level Editor cannot continue ticking/rendering behind Story Flow.
        void Run()
        {
            wi::Application::Run();
            storyFlowIntegration_.Tick(
                *this,
                renderer_,
                storyFlowRenderer_,
                screenEditorRenderer_,
                session_);
            renderer_.SetLevelWorkspaceActive(GetActivePath() == &renderer_);
            UpdateCloudBodySelfTest();
            renderer_.UpdateLiveDiagnostics(GetActivePath() == &storyFlowRenderer_ ? "story_flow" :
                GetActivePath() == &screenEditorRenderer_ ? "screen_editor" : "level_editor");
        }

        // Called only while a native startup cover blocks Hub input.
        // Focus ownership remains independent of rendering the covered frame.
        void RunCoveredStartupFrame()
        {
            startup::RunCoveredFrame(alwaysactive, [this] { Run(); });
        }

    private:
        void UpdateCloudBodySelfTest();
        bool cloudBodySelfTestOpened_=false;
        bool returnToDialogue_ = false;
        void PrepareProvingGround();

        bridge::StudioSession session_;
        PhysicsLabStudioRenderPath renderer_;
        RenegadeStoryFlowRenderPath storyFlowRenderer_;
        RenegadeScreenEditorRenderPath screenEditorRenderer_;
        StoryFlowStudioIntegration storyFlowIntegration_;
        std::string startupScene_ = "Content/ProvingGround.wiscene";
    };
}
