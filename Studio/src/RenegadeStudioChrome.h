#pragma once
#include "StudioNumericControl.h"

#include <array>
#include <string>
#include <functional>
#include <memory>
#include <cstdint>
#include <vector>
#include <unordered_set>

#include <WickedEngine.h>
#include "StudioUiPolicy.h"
#include "StudioButtonVisual.h"
#include "StudioIcons.h"

#include "renegade/bridge/AssetCatalogueService.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"

namespace renegade::studio
{
    // Gate 4 keeps Asset Browser readability isolated from the shared Studio
    // control defaults. The search field invokes the read-only browser overlay
    // after base chrome has rendered its cards/folders.
    void RenderCreatorAssetBrowserReadabilityOverlay(
        wi::graphics::CommandList cmd);

    class RenegadeTextInputField : public wi::gui::TextInputField
    {
    public:
        void SetPlaceholder(std::string placeholder);
        // Opt-in for destination titles only; ordinary property fields are unchanged.
        void SetClearOnEntry(bool enabled) noexcept { clearOnEntry_ = enabled; }
        [[nodiscard]] bool HasPendingReplacement(const std::string& saved) const;
        bool CommitReplacement(bool cancel = false);
        void Update(const wi::Canvas& canvas, float dt) override;
        void SetRenderTextSize(int size) noexcept;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override { return "RenegadeTextInputField"; }

    private:
        bool clearOnEntry_ = false;
        std::string placeholder_;
        int renderTextSize_ = 10;
    };

    class RenegadeButton : public ReleaseButton
    {
    public:
        void SetIcon(const std::string& id) { icon_=id; icons::Load(); if(GetTooltip().empty()) SetTooltip(icons::Title(id)); }
        void SetIconSelected(bool value) noexcept { iconSelected_=value; }
        void Update(const wi::Canvas& canvas,float dt) override;
        void RenderTooltip(const wi::Canvas& canvas,wi::graphics::CommandList cmd) const override;
        void SetRenderTextSize(int size) noexcept;
        void SetPrimaryStyle(bool primary) noexcept { primaryStyle_ = primary; }
        void SetAccentOutlineStyle(bool accent) noexcept { accentOutlineStyle_ = accent; }
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override { return "RenegadeButton"; }

    private:
        int renderTextSize_ = 12;
        std::string icon_;
        bool iconSelected_=false;
        icons::Tooltip iconTooltip_;
        bool primaryStyle_ = false;
        bool accentOutlineStyle_ = false;
    };

    class MaterialSampleButton final : public RenegadeButton
    {
    public:
        wi::Resource sample;
        wi::Color tint = wi::Color::White();
        bool swatch = false;
        bool Contains(float x, float y) const noexcept;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
    };

    class RenegadeCheckBox : public wi::gui::CheckBox
    {
    public:
        void SetRenderTextSize(int size) noexcept;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override { return "RenegadeCheckBox"; }

    private:
        int renderTextSize_ = 12;
    };

    class RenegadeComboBox : public wi::gui::ComboBox
    {
    public:
        void SetRenderTextSize(int size) noexcept;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override { return "RenegadeComboBox"; }

    private:
        int renderTextSize_ = 12;
    };

    class RenegadeSlider : public StudioNumericSlider
    {
    public:
        void Create(
            float minimum,
            float maximum,
            float defaultValue,
            float steps,
            const std::string& name,
            std::string label);
        void SetRenderTextSizes(int labelSize, int valueSize) noexcept;
        void OnDragStarted(std::function<void(float)> callback);
        void OnValuePreview(std::function<void(float)> callback);
        void OnValueCommitted(std::function<void(float)> callback);
        // Keep interactive river/waterfall inspector values stable during drags.
        bool IsDragging() const noexcept { return dragging_; }
        void Update(const wi::Canvas& canvas, float dt) override;
        void Render(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override
        {
            return "RenegadeSlider";
        }

    private:
        std::string label_;
        float valueBeforeUpdate_ = 0.0f;
        bool dragging_ = false;
        int labelTextSize_ = 9;
        int valueTextSize_ = 10;
        std::function<void(float)> dragStarted_;
        std::function<void(float)> valuePreview_;
        std::function<void(float)> valueCommitted_;
    };

    // Scene UI Gate 3 keeps the accepted shared controls backwards compatible
    // while giving the Level Editor Inspector an explicit readable typography
    // policy. Story Flow, Screen Editor, Project Hub and creator-import surfaces
    // keep their own established sizes unless they opt in independently.
    class SceneInspectorTextInputField final : public RenegadeTextInputField
    {
    public:
        SceneInspectorTextInputField() { SetRenderTextSize(12); }
        const char* GetWidgetTypeName() const override
        {
            return "SceneInspectorTextInputField";
        }
    };

    class SceneInspectorButton final : public RenegadeButton
    {
    public:
        SceneInspectorButton() { SetRenderTextSize(11); }
        const char* GetWidgetTypeName() const override
        {
            return "SceneInspectorButton";
        }
    };

    class SceneInspectorCheckBox final : public RenegadeCheckBox
    {
    public:
        SceneInspectorCheckBox() { SetRenderTextSize(11); }
        const char* GetWidgetTypeName() const override
        {
            return "SceneInspectorCheckBox";
        }
    };

    class SceneInspectorComboBox final : public RenegadeComboBox
    {
    public:
        SceneInspectorComboBox() { SetRenderTextSize(12); }
        const char* GetWidgetTypeName() const override
        {
            return "SceneInspectorComboBox";
        }
    };

    class SceneInspectorSlider final : public RenegadeSlider
    {
    public:
        SceneInspectorSlider() { SetRenderTextSizes(11, 11); }
        const char* GetWidgetTypeName() const override
        {
            return "SceneInspectorSlider";
        }
    };

    class CreatorAssetTextInputField final : public RenegadeTextInputField
    {
    public:
        CreatorAssetTextInputField() { SetRenderTextSize(12); }
        const char* GetWidgetTypeName() const override
        {
            return "CreatorAssetTextInputField";
        }
    };

    class CreatorAssetSearchField final : public RenegadeTextInputField
    {
    public:
        CreatorAssetSearchField() { SetRenderTextSize(12); }
        void Render(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const override
        {
            RenegadeTextInputField::Render(canvas, cmd);
            RenderCreatorAssetBrowserReadabilityOverlay(cmd);
        }
        const char* GetWidgetTypeName() const override
        {
            return "CreatorAssetSearchField";
        }
    };

    class CreatorAssetComboBox final : public RenegadeComboBox
    {
    public:
        CreatorAssetComboBox() { SetRenderTextSize(11); }
        const char* GetWidgetTypeName() const override
        {
            return "CreatorAssetComboBox";
        }
    };

    class CreatorAssetButton final : public RenegadeButton
    {
    public:
        CreatorAssetButton() { SetRenderTextSize(10); }
        const char* GetWidgetTypeName() const override
        {
            return "CreatorAssetButton";
        }
    };

    class RenegadeAnimationClipTable final : public wi::gui::Widget
    {
    public:
        struct Row { std::string name; float start = 0; float end = 0; bool external = false; std::string source; std::size_t recipeIndex = 0; };
        void SetRows(std::vector<Row> rows, std::size_t selected);
        void OnSelected(std::function<void(std::size_t)> callback);
        void Update(const wi::Canvas& canvas, float dt) override;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override { return "RenegadeAnimationClipTable"; }
    private:
        std::vector<Row> rows_;
        std::size_t selected_ = 0, first_ = 0, hovered_ = 1000000;
        std::function<void(std::size_t)> selectedCallback_;
    };

    class RenegadeTextureMapList final : public wi::gui::Widget
    {
    public:
        static constexpr std::size_t SlotCount = 7;

        void ClearSlots();
        void SetSlot(
            std::size_t index,
            const wi::Resource& resource,
            std::string path);
        void SetSelectedSlot(std::size_t index);
        void OnSlotSelected(std::function<void(std::size_t)> callback);
        void OnBrowseRequested(std::function<void(std::size_t)> callback);
        void OnRemoveRequested(std::function<void(std::size_t)> callback);
        void Update(const wi::Canvas& canvas, float dt) override;
        void Render(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override
        {
            return "RenegadeTextureMapList";
        }

    private:
        std::array<wi::Resource, SlotCount> resources_;
        std::array<std::string, SlotCount> paths_;
        std::size_t selectedSlot_ = 0;
        std::size_t hoveredSlot_ = SlotCount;
        std::function<void(std::size_t)> slotSelected_;
        std::function<void(std::size_t)> browseRequested_;
        std::function<void(std::size_t)> removeRequested_;
    };

    class RenegadeStudioChrome : public wi::gui::Widget
    {
    public:
        enum class HierarchyCategory : std::uint8_t
        {
            Lights,
            Models,
            Characters,
            Cameras,
            Terrain,
            Effects,
            Audio,
            Zones,
            Other,
            Count,
        };

        enum class TestLevelState : std::uint8_t
        {
            Idle,
            Starting,
            Running,
        };

        enum class Action
        {
            ProjectHub,
            OpenScene,
            Save,
            SaveAs,
            Reopen,
            Undo,
            Redo,
            GroupSelection, EditGroupPieces, FinishGroupEdit, SaveGroupPrefab, UnpackGroup,
            Duplicate,
            Delete,
            CreatePointLight,
            CreateSpotLight,
            CreateDirectionalLight,
            CreateRectangleLight,
            OpenDialogue,
            CreatePlayerStart,
            CreateCamera,
            CreateDecal,
            CreateEnvironmentProbe,
            ImportStaticGlb, ImportVehicleModel,
            CreateProjectile,
            CreateZone,CreateLocationZone,
            CreateParticleEffect,
            CreateNavigationGrid,
            Focus,
            ToggleGrid,
            ViewShaded,
            ViewWireframe,
            ViewWireframeOverlay,
            EnvironmentWorkspace,
            TerrainWorkspace,
            VegetationWorkspace,
            RenderWorkspace,
            SceneWorkspace,
            PhysicsWorkspace,
            TestLevelPlay,
            TestLevelStop,
            BuildWindowsGame,
            ToggleAssistant,
            OpenWeaponEditor,
            PlaceEnvironmentModel,
            PlaceVehiclePrefab,
        };

        struct HierarchyRow
        {
            std::string name;
            int depth = 0;
            bool selected = false;
            std::uint64_t entity = 0;
            bool logicalAsset = false;
            HierarchyCategory category = HierarchyCategory::Other;
        };

        struct AssetFolderRow
        {
            std::string name;
            std::string relativePath;
            int depth = 0;
            bool selected = false;
        };

        struct AssetCard
        {
            std::string name;
            std::string relativePath;
            std::string typeLabel;
            wi::Resource thumbnail;
            bool directory = false;
            std::string previewSource;
            bool previewAttempted = false;
        };

        void Create();
        void SetLayout(float width, float height);
        void SetPhysicsWorkspaceIndicator(bool active) noexcept { physicsWorkspaceActive_=active; }
        void SetAssistantDockWidth(float width) noexcept;
        [[nodiscard]] float AssistantDockWidth() const noexcept
        {
            return assistantDockWidth_;
        }
        void SetHierarchyRows(std::vector<HierarchyRow> rows);
        void SetAssetBrowserData(
            std::vector<AssetFolderRow> folders,
            std::vector<AssetCard> assets,
            std::string currentPath);
        void SetAssetBrowserSelectedPath(std::string relativePath);
        void SetSceneName(std::string sceneName);
        void SetSceneDirty(bool dirty) noexcept;
        void SetStatusText(std::string statusText);
        void SetDiagnosticText(std::string diagnosticText);
        void SetSelectionName(std::string selectionName);
        void SetActiveTool(int toolIndex) noexcept;
        void SetHierarchyFilter(std::string filter);
        void SetGridVisible(bool visible) noexcept;
        void SetViewportViewMode(int mode) noexcept { viewportViewMode_ = mode; }
        void SetEnvironmentWorkspaceActive(bool active) noexcept;
        void SetTerrainWorkspaceActive(bool active, bool vegetation = false) noexcept;
        void SetRenderWorkspaceActive(bool active) noexcept;
        [[nodiscard]] bool IsRenderWorkspaceActive() const noexcept
        {
            return renderWorkspaceActive_;
        }
        [[nodiscard]] bool IsSceneWorkspaceActive() const noexcept
        {
            return !environmentWorkspaceActive_ &&
                !terrainWorkspaceActive_ && !renderWorkspaceActive_;
        }
        bool ShowZones() const noexcept { return showZones_; }
        void SetTestLevelState(TestLevelState state) noexcept;
        void ResetTransientPointerState() noexcept;
        void SetPanelSizes(
            float hierarchyWidth,
            float inspectorWidth,
            float drawerHeight) noexcept;
        void SetActiveBottomTab(int tab, bool notify = false);
        void ResetDisclosureState();
        [[nodiscard]] bool HasOpenMenuPopup() const noexcept
        {
            return activeMenu_ >= 0 || activeViewportMenu_ >= 0;
        }
        virtual void RenderPopups(const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const;
        void OnHierarchySelected(std::function<void(std::uint64_t, bool)> callback);
        void OnToolSelected(std::function<void(int)> callback);
        void OnAction(std::function<void(Action)> callback);
        void OnDrawerChanged(std::function<void(int)> callback);
        void OnAssetBrowserFolderSelected(
            std::function<void(const std::string&)> callback);
        void OnAssetBrowserItemSelected(
            std::function<void(const std::string&)> callback);
        void OnAssetBrowserItemDropped(
            std::function<void(
                const std::string&,
                float,
                float)> callback);
        void OnLayoutChanged(
            std::function<void(float, float, float, bool)> callback);

        // Importer close uses this to replay the active workspace through the
        // same action path as the Scene/Environment/Terrain headings. The
        // StudioRenderPath action handler then performs the authoritative
        // Inspector visibility refresh on the following update.
        void RequestCurrentWorkspaceReconcile()
        {
            if (!action_)
                return;
            action_(environmentWorkspaceActive_
                ? Action::EnvironmentWorkspace
                : terrainWorkspaceActive_
                    ? (vegetationWorkspace_ ? Action::VegetationWorkspace : Action::TerrainWorkspace)
                    : renderWorkspaceActive_
                        ? Action::RenderWorkspace
                        : Action::SceneWorkspace);
        }

        [[nodiscard]] XMFLOAT4 ViewportBounds() const noexcept;
        [[nodiscard]] float HierarchyWidth() const noexcept;
        [[nodiscard]] float InspectorWidth() const noexcept;
        [[nodiscard]] float DrawerHeight() const noexcept;
        [[nodiscard]] int ActiveBottomTab() const noexcept { return activeBottomTab_; }
        [[nodiscard]] wi::ecs::Entity MaterialPress() const noexcept { return materialPress_; }
        void DrawMaterialGhost(wi::ecs::Entity material, float x, float y,
            wi::graphics::CommandList cmd) const;
        [[nodiscard]] bool ConsumedPointerThisFrame() const noexcept;
        [[nodiscard]] bool AssetBrowserDragCandidate() const noexcept
        {
            return assetBrowserDragCandidate_;
        }
        [[nodiscard]] bool AssetBrowserDragging() const noexcept
        {
            return assetBrowserDragging_;
        }
        [[nodiscard]] const std::string& AssetBrowserDragPath() const noexcept
        {
            return assetBrowserDragPath_;
        }

        // Gate 4 exposes read-only browser presentation state so the creator
        // overlay can improve readability without duplicating or mutating the
        // Asset Browser's selection, scrolling, filtering or drag ownership.
        [[nodiscard]] float LayoutWidth() const noexcept { return width_; }
        [[nodiscard]] float LayoutHeight() const noexcept { return height_; }
        void SetTextureTarget(std::string label) { textureTarget_ = std::move(label); }
        [[nodiscard]] bool PickingTexture() const noexcept { return !textureTarget_.empty(); }
        [[nodiscard]] bool AssetBrowserFoldersVisible() const noexcept
        {
            return assetBrowserFoldersVisible_ && !PickingTexture();
        }
        [[nodiscard]] std::size_t AssetBrowserFolderScrollRow() const noexcept
        {
            return assetBrowserFolderScrollRow_;
        }
        [[nodiscard]] std::size_t AssetBrowserAssetScrollRow() const noexcept
        {
            return assetBrowserAssetScrollRow_;
        }
        [[nodiscard]] const std::vector<AssetFolderRow>& AssetBrowserFolders() const noexcept
        {
            return assetBrowserFolders_;
        }
        [[nodiscard]] const std::vector<std::size_t>& VisibleAssetFolderRows() const noexcept
        {
            return visibleAssetFolderRows_;
        }
        [[nodiscard]] const std::vector<AssetCard>& AssetBrowserAssets() const noexcept
        {
            return assetBrowserAssets_;
        }
        [[nodiscard]] const std::string& AssetBrowserSelectedPath() const noexcept
        {
            return assetBrowserSelectedPath_;
        }

        void Update(const wi::Canvas& canvas, float dt) override;
        void Render(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override
        {
            return "RenegadeStudioChrome";
        }

    private:
        struct VisibleHierarchyItem
        {
            bool header = false;
            HierarchyCategory category = HierarchyCategory::Other;
            std::size_t rowIndex = 0;
        };

        [[nodiscard]] bool HierarchyRowHasChildren(
            std::size_t rowIndex) const noexcept;
        void ResetHierarchyDisclosureToSelection();
        void ResetAssetFolderDisclosureToSelection();
        void RebuildVisibleAssetFolders();
        void RenderAssetBrowser(
            float drawerTop,
            float inspectorX,
            wi::graphics::CommandList cmd) const;

        std::vector<icons::Control> ToolbarControls() const;
        icons::Interaction toolbarInteraction_;
        bool physicsWorkspaceActive_=false;
        float width_ = 1920.0f;
        float height_ = 1080.0f;
        float hierarchyWidth_ = ui::DefaultScenePanels(1920.f).hierarchy;
        float inspectorWidth_ = ui::DefaultScenePanels(1920.f).inspector;
        float assistantDockWidth_ = 0.0f;
        float drawerHeight_ = 238.0f;
        bool layoutInitialized_ = false;
        int resizingPanel_ = 0;
        int hoveredSplitter_ = 0;
        int activeTool_ = 1;
        int activeBottomTab_ = -1;
        std::shared_ptr<struct StudioMaterialGallery> materialGallery_;
        wi::ecs::Entity materialPress_ = wi::ecs::INVALID_ENTITY;
        int HitMenuItem(const XMFLOAT4& pointer) const noexcept;
        void InvokeMenuItem(int menu,int item);
        ui::ReleaseAction menuGesture_;
        int activeMenu_ = -1;
        int activeViewportMenu_ = -1;
        bool showZones_ = true;
        bool gridVisible_ = true;
        int viewportViewMode_ = 0;
        bool environmentWorkspaceActive_ = false;
        bool terrainWorkspaceActive_ = false;
        bool vegetationWorkspace_ = false;
        bool renderWorkspaceActive_ = false;
        TestLevelState testLevelState_ = TestLevelState::Idle;
        bool pointerConsumed_ = false;
        wi::Resource brandLockup_;
        std::vector<HierarchyRow> hierarchyRows_;
        std::array<std::size_t, static_cast<std::size_t>(HierarchyCategory::Count)>
            hierarchyCategoryCounts_{};
        std::vector<VisibleHierarchyItem> visibleHierarchyRows_;
        std::vector<AssetFolderRow> assetBrowserFolders_;
        std::vector<std::size_t> visibleAssetFolderRows_;
        std::vector<AssetCard> assetBrowserAssets_;
        void UpdateTextureSamples();
        std::shared_ptr<struct TexturePreviewQueue> texturePreviews_;
        std::unordered_set<std::string> collapsedAssetFolders_;
        std::unordered_set<std::uint64_t> collapsedHierarchyEntities_;
        std::unordered_set<std::uint64_t> initializedHierarchyDisclosureEntities_;
        std::array<bool,
            static_cast<std::size_t>(HierarchyCategory::Count)>
            collapsedHierarchyCategories_ = {};
        std::size_t hierarchyScrollRow_ = 0;
        std::size_t assetBrowserFolderScrollRow_ = 0;
        std::size_t assetBrowserAssetScrollRow_ = 0;
        std::uint64_t lastHierarchySelection_ = 0;
        bool hierarchyScrollbarDragging_ = false;
        float hierarchyScrollbarDragOffsetY_ = 0.0f;
        std::string sceneName_ = "PROVING GROUND";
        bool sceneDirty_ = false;
        std::string statusText_ = "STUDIO READY";
        std::string diagnosticText_;
        std::string selectionName_;
        std::string hierarchyFilter_;
        std::string assetBrowserCurrentPath_ = "Content";
        std::string textureTarget_;
        std::string assetBrowserSelectedPath_;
        bool assetBrowserFoldersVisible_ = true;
        float fpsSampleTime_ = 0.0f;
        float displayedFps_ = 0.0f;
        std::uint32_t fpsSampleFrames_ = 0;
        std::function<void(std::uint64_t, bool)> hierarchySelected_;
        std::function<void(int)> toolSelected_;
        std::function<void(Action)> action_;
        std::function<void(int)> drawerChanged_;
        std::function<void(const std::string&)>
            assetBrowserFolderSelected_;
        std::function<void(const std::string&)>
            assetBrowserItemSelected_;
        std::function<void(const std::string&, float, float)>
            assetBrowserItemDropped_;
        std::string assetBrowserDragPath_;
        XMFLOAT2 assetBrowserDragStart_ = {};
        bool assetBrowserDragCandidate_ = false;
        bool assetBrowserDragging_ = false;
        std::function<void(float, float, float, bool)> layoutChanged_;
    };

    namespace detail
    {
        void RequestCreatorAssetDragPreparation(
            const bridge::StableId& assetId,
            const std::string& assetPath);
        void WarmCreatorAssetDragPreparation(
            const bridge::StableId& assetId,
            const std::string& assetPath);
        void PrimeCreatorAssetDragPreparation(
            const bridge::StableId& assetId,
            const std::string& assetPath,
            bridge::PreparedReusableModelPlacement prepared);
        void QueueCreatorAssetDrop(
            const bridge::StableId& assetId,
            const std::string& assetPath,
            float screenX,
            float screenY);
        [[nodiscard]] bool CreatorAssetDragPreviewOwnsDrop(
            const bridge::StableId& assetId) noexcept;
        [[nodiscard]] wi::ecs::Entity UpdateCreatorAssetDragPreview(
            const wi::Canvas& canvas,
            const wi::scene::CameraComponent& camera);
        void ClearCreatorAssetDragPreview();
        [[nodiscard]] bool CreatorAssetDragPreviewBlocksSave() noexcept;
    }

    // LP07 Gate 5 overlays the creator Asset Browser lifecycle on Renegade's
    // existing custom chrome. The base chrome remains the rendering/interaction
    // authority for the rest of Studio; this subtype only intercepts the
    // existing Import Model and asset-card callbacks and adds creator controls
    // inside the already-owned Assets drawer. It remains extensible so bounded
    // Renegade-owned workspaces can layer on the established creator shell.
    class CreatorAssetStudioChrome : public RenegadeStudioChrome
    {
    public:
        // Null requests an external import. Negative coordinates use the pending
        // slot. A drop always resolves the slot from the visible button bounds.
        std::function<bool(const bridge::AssetCatalogueEntry*, float, float)> materialTextureAction;
        void OpenTextureBrowser(const std::string& label);
        void CloseTextureBrowser();
        CreatorAssetStudioChrome()
        {
            current_ = this;
        }
        ~CreatorAssetStudioChrome() override
        {
            detail::ClearCreatorAssetDragPreview();
            if (current_ == this)
                current_ = nullptr;
        }

        [[nodiscard]] static CreatorAssetStudioChrome* Current() noexcept
        {
            return current_;
        }
        [[nodiscard]] const bridge::StableId& SelectedCreatorAssetId() const noexcept
        {
            return creatorSelectedAssetId_;
        }
        [[nodiscard]] const std::string& SelectedCreatorAssetPath() const noexcept
        {
            return creatorSelectedAssetPath_;
        }

        void Create();
        void SetLayout(float width, float height);
        void SetAssetBrowserData(
            std::vector<AssetFolderRow> folders,
            std::vector<AssetCard> assets,
            std::string currentPath);
        void SetActiveBottomTab(int tab, bool notify = false);
        void OnAction(std::function<void(Action)> callback);
        void OnAssetBrowserItemSelected(
            std::function<void(const std::string&)> callback);
        void OnCreatorAssetPlaceRequested(
            std::function<void(
                const bridge::StableId&,
                const std::string&)> callback);
        void OnCreatorAssetDropped(
            std::function<void(
                const bridge::StableId&,
                const std::string&,
                float,
                float)> callback);
        bool BrowseInstalledFolder(const std::string& path);
        std::function<void(const std::string&, bool, float, float)> onInstalledAssetUse;
        [[nodiscard]] bool RevealCreatorAsset(
            const bridge::StableId& assetId,
            const std::string& relativePath,
            const bridge::StableId& projectId,
            bridge::AssetCatalogue verifiedCatalogue,
            std::string& error);
        [[nodiscard]] bool ConsumedPointerThisFrame() const noexcept;

        void Update(const wi::Canvas& canvas, float dt) override;
        void Render(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const override;
        const char* GetWidgetTypeName() const override
        {
            return "CreatorAssetStudioChrome";
        }

    private:
        std::vector<AssetCard> installedAssets_;
        std::vector<AssetFolderRow> installedFolders_;
        std::string installedFolder_, installedSelection_;
        void IndexInstalledAssets();
        const AssetCard* InstalledCard(const std::string& path) const;
        void CreateCreatorAssetControls();
        void LayoutCreatorAssetControls();
        void UpdateCreatorAssetControls(
            const wi::Canvas& canvas,
            float dt);
        void RenderCreatorAssetControls(
            const wi::Canvas& canvas,
            wi::graphics::CommandList cmd) const;
        void RefreshCreatorAssetBrowser();
        bool SelectCreatorAsset(const std::string& relativePath);
        void PlaceSelectedCreatorAsset();
        void SaveSelectedCreatorTags();
        void OpenCreatorMovePanel();
        wi::gui::Window creatorMovePanel_;
        CreatorAssetComboBox creatorMoveFolderChoices_;
        CreatorAssetTextInputField creatorMoveFolder_;
        CreatorAssetButton creatorMoveApply_, creatorMoveCancel_, creatorAssetMoveButton_;
        bridge::StableId creatorMoveProjectId_, creatorMoveAssetId_;
        void RefreshCreatorHierarchyRows();
        [[nodiscard]] bridge::AssetCatalogueQuery CreatorAssetQuery() const;
        [[nodiscard]] std::vector<std::string> CreatorTagInput() const;

        inline static CreatorAssetStudioChrome* current_ = nullptr;
        bridge::CreatorAssetWorkflowService creatorAssetWorkflow_;
        bridge::AssetCatalogue creatorAssetCatalogue_;
        bridge::StableId creatorCatalogueProjectId_;
        bridge::StableId creatorSelectedAssetId_;
        std::string creatorSelectedAssetPath_;
        bool creatorAssetRefreshPending_ = true;
        bool creatorAssetCatalogueDirty_ = true;
        bool creatorAssetControlConsumed_ = false;
        std::string creatorAssetLastSearch_;
        int creatorAssetStateFilter_ = 0;
        int creatorAssetFormatFilter_ = 0;
        int creatorAssetRigFilter_ = 0;
        std::function<void(Action)> creatorAction_;
        std::function<void(const bridge::StableId&, const std::string&)>
            creatorAssetPlaceRequested_;
        std::function<void(
            const bridge::StableId&,
            const std::string&,
            float,
            float)> creatorAssetDropped_;
        std::string previousTextureSearch_;
        CreatorAssetSearchField creatorAssetSearch_;
        CreatorAssetTextInputField creatorAssetTags_;
        CreatorAssetComboBox creatorAssetStateCombo_;
        CreatorAssetComboBox creatorAssetFormatCombo_;
        CreatorAssetComboBox creatorAssetRigCombo_;
        CreatorAssetButton creatorAssetPlaceButton_;
        CreatorAssetButton creatorAssetSaveTagsButton_;
        float creatorLayoutWidth_ = 1920.0f;
        float creatorLayoutHeight_ = 1080.0f;
        std::vector<AssetFolderRow> creatorFilesystemFolders_;
        std::vector<AssetCard> creatorFilesystemAssets_;
        std::vector<std::string> creatorVisibleAssetPaths_;
        std::unordered_set<std::string> creatorVisibleThumbnailPaths_;
        std::string creatorCurrentPath_ = "Content";
    };
}
