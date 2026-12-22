#include "RenegadeNavigationWorkspace.h"

#include "RenegadeStudioChrome.h"
#include "StudioTheme.h"
#include "renegade/bridge/NavigationService.h"
#include "renegade/bridge/StudioSession.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using renegade::studio::SceneInspectorButton;
    using renegade::studio::SceneInspectorCheckBox;
    using renegade::studio::SceneInspectorSlider;

    constexpr float HeaderHeight = 112.0f;
    constexpr float RowHeight = 30.0f;
    constexpr float RowGap = 6.0f;

    constexpr wi::Color Surface0 = renegade::studio::theme::Panel;
    constexpr wi::Color Surface1 = renegade::studio::theme::Idle;
    constexpr wi::Color Border = renegade::studio::theme::Border;
    constexpr wi::Color TextStrong = renegade::studio::theme::Text;
    constexpr wi::Color TextSecondary = renegade::studio::theme::Text;
    constexpr wi::Color Muted = renegade::studio::theme::Muted;
    constexpr wi::Color Forge = renegade::studio::theme::Accent;
    constexpr wi::Color Error = wi::Color(229, 92, 92, 255);

    void DrawRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        if (width <= 0.0f || height <= 0.0f)
            return;
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    void DrawText(
        const std::string& value,
        const float x,
        const float y,
        const int size,
        const wi::Color color,
        const wi::graphics::CommandList cmd,
        const float bolden = 0.12f)
    {
        wi::font::Params params(
            x,
            y,
            size,
            wi::font::WIFALIGN_LEFT,
            wi::font::WIFALIGN_TOP,
            color,
            wi::Color::Transparent());
        params.bolden = bolden;
        wi::font::Draw(value, params, cmd);
    }

    std::uint32_t ResolutionForHalfWidth(
        const float halfWidth,
        const float voxelSize) noexcept
    {
        if (!(halfWidth > 0.0f) || !(voxelSize > 0.0f))
            return 4u;
        return std::clamp(
            static_cast<std::uint32_t>(std::ceil(halfWidth / voxelSize)),
            4u,
            1024u);
    }
}

namespace renegade::studio
{
    struct RenegadeNavigationWorkspace::Impl
    {
        bool created = false;
        bool active = false;
        bool pointerConsumed = false;
        bool refreshPending = true;
        bool pendingDirty = false;
        bool advanced = false;
        std::uint64_t historyRevision = 0;
        wi::ecs::Entity previewTarget = wi::ecs::INVALID_ENTITY;
        SceneInspectorButton settingsButton, selectGrid, selectAgent, selectTarget;
        float scroll = 0, maxScroll = 0;
        bool showVoxels = true;
        bool showPath = true;
        bool pathValid = false;
        XMFLOAT4 bounds = {};
        bridge::StudioSession* session = nullptr;
        wi::ecs::Entity selected = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity previewAgent = wi::ecs::INVALID_ENTITY;
        wi::ecs::Entity previewGrid = wi::ecs::INVALID_ENTITY;
        std::uint64_t sceneRevision = 0;
        bridge::NavigationGridSettings pending;
        bridge::NavigationPathResult previewPath;
        std::string status = "NAVIGATION // READY";
        bool statusError = false;
        std::string selectionInfo = "NO NAVIGATION ENTITY SELECTED";
        std::vector<wi::gui::Widget*> controls;

        SceneInspectorSlider resolutionX;
        SceneInspectorSlider resolutionY;
        SceneInspectorSlider resolutionZ;
        SceneInspectorSlider voxelSize;
        SceneInspectorButton rebuild;
        SceneInspectorButton fitScene;
        SceneInspectorButton createAgentPair;
        SceneInspectorButton refreshPath;
        SceneInspectorCheckBox debugVoxels;
        SceneInspectorCheckBox debugPath;

        [[nodiscard]] wi::scene::Scene* Scene() const noexcept
        {
            return session != nullptr ? &session->Scenes().GetScene() : nullptr;
        }

        [[nodiscard]] bool SelectedIsGrid() const noexcept
        {
            const auto* scene = Scene();
            return scene != nullptr &&
                bridge::IsRenegadeNavigationGrid(*scene, selected);
        }

        [[nodiscard]] bool SelectedIsAgent() const noexcept
        {
            const auto* scene = Scene();
            return scene != nullptr &&
                bridge::IsRenegadeNavigationAgent(*scene, selected);
        }

        [[nodiscard]] bool SelectedIsDestination() const noexcept
        {
            const auto* scene = Scene();
            return scene != nullptr &&
                bridge::IsRenegadeNavigationDestination(*scene, selected);
        }

        [[nodiscard]] bool SelectedIsNavigation() const noexcept
        {
            return SelectedIsGrid() || SelectedIsAgent() ||
                SelectedIsDestination();
        }

        void SetStatus(std::string value, const bool error = false)
        {
            status = std::move(value);
            statusError = error;
        }

        void MarkPending()
        {
            pendingDirty = true;
            SetStatus("Rebuild the grid to apply your edits.");
        }

        void SelectPart(wi::ecs::Entity id)
        {
            if (!session || id == wi::ecs::INVALID_ENTITY ||
                !bridge::IsRenegadeNavigationEntity(*Scene(), id)) return;
            if (pendingDirty)
            {
                SetStatus("Rebuild the grid to apply your edits first.", true);
                return;
            }
            session->Selection().Select(id);
        }

        void CreateControls()
        {
            settingsButton.Create("Navigation grid settings");
            settingsButton.OnClick([this](const auto&)
            {
                advanced = !advanced;
                scroll = 0;
                Layout();
            });
            selectGrid.Create("Select navigation grid");
            selectGrid.SetText("Grid");
            selectGrid.OnClick([this](const auto&) { SelectPart(previewGrid); });
            selectAgent.Create("Select path start");
            selectAgent.SetText("Agent");
            selectAgent.OnClick([this](const auto&) { SelectPart(previewAgent); });
            selectTarget.Create("Select destination");
            selectTarget.SetText("Target");
            selectTarget.OnClick([this](const auto&) { SelectPart(previewTarget); });
            resolutionX.Create(
                4.0f, 1024.0f, 128.0f, 1020.0f,
                "Navigation Resolution X", "Width in cells");
            resolutionX.OnValueCommitted([this](const float value)
            {
                pending.resolutionX = static_cast<std::uint32_t>(
                    std::clamp(std::lround(value), 4l, 1024l));
                MarkPending();
            });

            resolutionY.Create(
                4.0f, 1024.0f, 32.0f, 1020.0f,
                "Navigation Resolution Y", "Height in cells");
            resolutionY.OnValueCommitted([this](const float value)
            {
                pending.resolutionY = static_cast<std::uint32_t>(
                    std::clamp(std::lround(value), 4l, 1024l));
                MarkPending();
            });

            resolutionZ.Create(
                4.0f, 1024.0f, 128.0f, 1020.0f,
                "Navigation Resolution Z", "Depth in cells");
            resolutionZ.OnValueCommitted([this](const float value)
            {
                pending.resolutionZ = static_cast<std::uint32_t>(
                    std::clamp(std::lround(value), 4l, 1024l));
                MarkPending();
            });

            voxelSize.Create(
                0.05f, 4.0f, 0.25f, 395.0f,
                "Navigation Voxel Size", "Cell size (m)");
            voxelSize.OnValueCommitted([this](const float value)
            {
                pending.voxelSize = std::clamp(value, 0.05f, 4.0f);
                pending.fitToSceneBounds = false;
                MarkPending();
            });

            rebuild.Create("Navigation Rebuild");
            rebuild.SetText("Rebuild grid");
            rebuild.SetTooltip(
                "Regenerate this navigation grid from current terrain/navigation meshes and colliders using the authored resolution and voxel size.");
            rebuild.OnClick([this](const wi::gui::EventArgs&)
            {
                Rebuild(false);
            });

            fitScene.Create("Navigation Fit Scene");
            fitScene.SetText("Fit to scene");
            fitScene.SetTooltip(
                "Fit a uniform native Wicked voxel grid around current scene bounds. Voxel size is automatically increased when required to stay inside Renegade's bounded grid limits.");
            fitScene.OnClick([this](const wi::gui::EventArgs&)
            {
                Rebuild(true);
            });

            createAgentPair.Create("Navigation Create Agent Pair");
            createAgentPair.SetText("Add test agent and target");
            createAgentPair.SetTooltip(
                "Create a visible native Wicked CharacterComponent agent and linked destination for this grid. Move both markers with the normal gizmo, refresh the path, then run Test Level to prove native following.");
            createAgentPair.OnClick([this](const wi::gui::EventArgs&)
            {
                if (pendingDirty) SetStatus("Rebuild the grid to apply your edits first.", true);
                else CreateAgentPair();
            });

            refreshPath.Create("Navigation Refresh Path");
            refreshPath.SetText("Refresh path");
            refreshPath.SetTooltip(
                "Rebuild the native Wicked voxel grid from current terrain and rigid-body geometry, then query the authored agent-to-destination path.");
            refreshPath.OnClick([this](const wi::gui::EventArgs&)
            {
                if (pendingDirty) SetStatus("Rebuild the grid to apply your edits first.", true);
                else RefreshPathPreview(true);
            });

            debugVoxels.Create("Show grid cells");
            debugVoxels.SetCheck(true);
            debugVoxels.SetTooltip(
                "Draw Wicked VoxelGrid's native debug visualization in the editor viewport. This is editor-only presentation state.");
            debugVoxels.OnClick([this](const wi::gui::EventArgs& args)
            {
                showVoxels = args.bValue;
            });

            debugPath.Create("Show route");
            debugPath.SetCheck(true);
            debugPath.SetTooltip(
                "Draw the latest native Wicked PathQuery waypoints in the editor viewport. Move the target and press Refresh Path, or let scene edits refresh it automatically.");
            debugPath.OnClick([this](const wi::gui::EventArgs& args)
            {
                showPath = args.bValue;
            });

            controls = {
                &resolutionX, &resolutionY, &resolutionZ, &voxelSize,
                &rebuild, &fitScene, &createAgentPair, &refreshPath,
                &debugVoxels, &debugPath, &settingsButton, &selectGrid, &selectAgent, &selectTarget,
            };
            for (auto* control : controls)
                control->SetVisible(false);
            created = true;
        }

        [[nodiscard]] wi::ecs::Entity FindPreviewAgent() const
        {
            const auto* scene = Scene();
            if (scene == nullptr)
                return wi::ecs::INVALID_ENTITY;
            if (SelectedIsAgent())
                return selected;

            for (const auto agent : bridge::CollectNavigationAgents(*scene))
            {
                bridge::NavigationAgentBinding binding;
                std::string ignored;
                if (!bridge::ResolveNavigationAgentBinding(
                        *scene, agent, binding, ignored))
                    continue;
                if (SelectedIsGrid() && binding.grid == selected)
                    return agent;
                if (SelectedIsDestination() && binding.destination == selected)
                    return agent;
            }
            return wi::ecs::INVALID_ENTITY;
        }

        void RefreshPathPreview(const bool reportStatus)
        {
            pathValid = false;
            previewAgent = FindPreviewAgent();
            previewGrid = previewTarget = wi::ecs::INVALID_ENTITY;
            previewPath = {};
            if (previewAgent == wi::ecs::INVALID_ENTITY || Scene() == nullptr)
            {
                if (reportStatus)
                    SetStatus("NAVIGATION PATH // CREATE OR SELECT AN AGENT", true);
                return;
            }

            bridge::NavigationAgentBinding binding;
            std::string error;
            if (!bridge::ResolveNavigationAgentBinding(
                    *Scene(), previewAgent, binding, error))
            {
                if (reportStatus)
                    SetStatus("Path  /  " + error, true);
                return;
            }
            previewGrid = binding.grid;
            previewTarget = binding.destination;

            // A path query reads the already-baked VoxelGrid. Manual refresh is
            // the creator's request to account for obstacles moved or added
            // since the last grid build, so rebake through the normal undoable
            // command before querying. Passive preview refreshes remain
            // read-only and use the latest authored grid.
            if (reportStatus)
            {
                const auto settings = bridge::CaptureNavigationGridSettings(
                    *Scene(), binding.grid);
                if (session == nullptr ||
                    !session->Commands().Execute(std::make_unique<
                        bridge::RebuildNavigationGridCommand>(
                            *Scene(), binding.grid, settings)))
                {
                    SetStatus("NAVIGATION PATH // GRID REBUILD FAILED", true);
                    return;
                }
            }
            if (!bridge::QueryNavigationAgentPath(
                    *Scene(), previewAgent, previewPath, error))
            {
                if (reportStatus)
                    SetStatus("Path  /  " + error, true);
                return;
            }

            pathValid = previewPath.successful &&
                previewPath.waypoints.size() >= 2;
            if (reportStatus)
            {
                if (pathValid)
                {
                    SetStatus(
                        "Path  /  " +
                        std::to_string(previewPath.waypoints.size()) +
                        " waypoints. Check in Test Game.");
                }
                else
                {
                    SetStatus(
                        "No route. Move both markers onto walkable ground.",
                        true);
                }
            }
        }

        void Refresh()
        {
            if (session == nullptr)
                session = bridge::StudioSession::Current();

            wi::ecs::Entity next = wi::ecs::INVALID_ENTITY;
            if (session != nullptr && session->Selection().HasSelection())
                next = session->Selection().SelectedEntity();
            selected = next;

            const bool gridSelected = SelectedIsGrid();
            if (gridSelected)
            {
                pending = bridge::CaptureNavigationGridSettings(*Scene(), selected);
                pending.fitToSceneBounds = false;
                pendingDirty = false;
                resolutionX.SetValue(static_cast<float>(pending.resolutionX));
                resolutionY.SetValue(static_cast<float>(pending.resolutionY));
                resolutionZ.SetValue(static_cast<float>(pending.resolutionZ));
                voxelSize.SetValue(pending.voxelSize);

                std::ostringstream stream;
                stream << pending.resolutionX << " x " << pending.resolutionY << " x "
                       << pending.resolutionZ << "    /    " << pending.voxelSize << " m cells";
                selectionInfo = stream.str();
            }
            else
            {
                selectionInfo = SelectedIsAgent() ? "Move the start with the gizmo." :
                    SelectedIsDestination() ? "Move the destination with the gizmo." : "Select a grid or route marker.";
                pendingDirty = false;
            }

            debugVoxels.SetCheck(showVoxels);
            RefreshPathPreview(false);
            debugPath.SetCheck(showPath);
            refreshPending = false;
        }

        void Layout()
        {
            const float x = bounds.x + 12.f;
            const float width = std::max(80.f, bounds.z - 24.f);
            const float top = bounds.y + HeaderHeight;
            const float bottom = bounds.y + bounds.w - 48.f;
            float y = top - scroll;
            const bool grid = SelectedIsGrid();
            const bool route = previewAgent != wi::ecs::INVALID_ENTITY && SelectedIsNavigation();
            std::vector<wi::gui::Widget*> rows;
            const auto place = [&](wi::gui::Widget& widget, float left, float w)
            {
                if (y < top || y + RowHeight > bottom) return;
                widget.SetPos({left, y});
                widget.SetSize({w, RowHeight});
                rows.push_back(&widget);
            };
            const auto full = [&](auto& widget)
            {
                place(widget, x, width);
                y += RowHeight + RowGap;
            };
            if (route)
            {
                const float third = (width - 2 * RowGap) / 3;
                selectGrid.SetAccentOutlineStyle(grid);
                selectAgent.SetAccentOutlineStyle(SelectedIsAgent());
                selectTarget.SetAccentOutlineStyle(SelectedIsDestination());
                place(selectGrid, x, third);
                place(selectAgent, x + third + RowGap, third);
                place(selectTarget, x + 2 * (third + RowGap), third);
                y += RowHeight + 12;
            }
            if (grid)
            {
                fitScene.SetAccentOutlineStyle(!route);
                const float half = (width - RowGap) * .5f;
                place(fitScene, x, half);
                place(rebuild, x + half + RowGap, half);
                y += RowHeight + RowGap;
                full(createAgentPair);
            }
            if (route)
            {
                refreshPath.SetAccentOutlineStyle(true);
                full(refreshPath);
                full(debugPath);
            }
            if (SelectedIsNavigation()) full(debugVoxels);
            if (grid)
            {
                settingsButton.SetText(advanced ? "-  Grid settings" : "+  Grid settings");
                full(settingsButton);
                if (advanced)
                {
                    full(resolutionX);
                    full(resolutionY);
                    full(resolutionZ);
                    full(voxelSize);
                }
            }
            maxScroll = std::max(0.f, y + scroll - bottom);
            if (scroll > maxScroll + .1f) { scroll = maxScroll; Layout(); return; }
            for (auto* control : controls)
                control->SetVisible(active && std::find(rows.begin(), rows.end(), control) != rows.end());
        }

        void CreateGrid()
        {
            if (session == nullptr)
                session = bridge::StudioSession::Current();
            if (session == nullptr || !session->Projects().HasProject())
            {
                SetStatus("NAVIGATION // OPEN A PROJECT FIRST", true);
                return;
            }

            auto& scene = session->Scenes().GetScene();
            bridge::NavigationGridSettings settings;
            auto command = std::make_unique<bridge::CreateNavigationGridCommand>(
                scene, settings);
            auto* createdCommand = command.get();
            if (!session->Commands().Execute(std::move(command)))
            {
                SetStatus("NAVIGATION // GRID CREATION FAILED", true);
                return;
            }

            selected = createdCommand->CreatedEntity();
            session->Selection().Select(selected);
            refreshPending = true;
            pendingDirty = false;
            SetStatus("Fit the grid, then add an agent and target.");
        }

        void CreateAgentPair()
        {
            if (!SelectedIsGrid() || session == nullptr)
            {
                SetStatus("NAVIGATION // SELECT A NAVIGATION GRID", true);
                return;
            }

            const auto& camera = wi::scene::GetCamera();
            const XMFLOAT3 agentPosition{
                camera.Eye.x + camera.At.x * 3.0f,
                camera.Eye.y + camera.At.y * 3.0f,
                camera.Eye.z + camera.At.z * 3.0f};
            const XMFLOAT3 destinationPosition{
                camera.Eye.x + camera.At.x * 8.0f,
                camera.Eye.y + camera.At.y * 8.0f,
                camera.Eye.z + camera.At.z * 8.0f};

            auto& scene = session->Scenes().GetScene();
            auto command = std::make_unique<bridge::CreateNavigationAgentPairCommand>(
                scene, selected, agentPosition, destinationPosition);
            auto* createdCommand = command.get();
            if (!session->Commands().Execute(std::move(command)))
            {
                SetStatus("NAVIGATION // AGENT + TARGET CREATION FAILED", true);
                return;
            }

            // Leave the target selected so the creator can immediately place it
            // with the normal transform gizmo. Selecting either marker keeps
            // this specialist Inspector active.
            advanced = false;
            scroll = 0;
            selected = createdCommand->CreatedDestination();
            session->Selection().Select(selected);
            refreshPending = true;
            SetStatus(
                "Move both markers onto walkable ground.");
        }

        bool FitSettingsToScene(bridge::NavigationGridSettings& settings)
        {
            auto* scene = Scene();
            if (scene == nullptr)
                return false;

            XMFLOAT3 halfWidth = scene->bounds.getHalfWidth();
            XMFLOAT3 center = scene->bounds.getCenter();
            if (!std::isfinite(halfWidth.x) || !std::isfinite(halfWidth.y) ||
                !std::isfinite(halfWidth.z) || !std::isfinite(center.x) ||
                !std::isfinite(center.y) || !std::isfinite(center.z) ||
                halfWidth.x <= 0.0f || halfWidth.z <= 0.0f)
            {
                SetStatus("Add walkable geometry before fitting.", true);
                return false;
            }

            // A perfectly flat terrain has a valid X/Z scene footprint but
            // zero Y thickness. That is normal ground, not an empty scene.
            // Give fitted navigation useful headroom above the surface plus a
            // small margin below it so grounded PathQuery has occupied floor
            // voxels and free character voxels inside the same volume.
            const float authoredVoxel = std::max(0.05f, settings.voxelSize);
            const float belowPadding = std::max(0.5f, authoredVoxel * 2.0f);
            const float abovePadding = std::max(3.0f, authoredVoxel * 8.0f);
            const float sourceHalfY = std::max(0.0f, halfWidth.y);
            const float minimumY = center.y - sourceHalfY - belowPadding;
            const float maximumY = center.y + sourceHalfY + abovePadding;
            center.y = (minimumY + maximumY) * 0.5f;
            halfWidth.y = (maximumY - minimumY) * 0.5f;

            // Keep the outermost navigable geometry away from the voxel-grid
            // boundary. This also makes Fit to Scene less sensitive to exact
            // terrain AABB rounding at chunk edges.
            const float horizontalPadding = std::max(0.5f, authoredVoxel * 2.0f);
            halfWidth.x += horizontalPadding;
            halfWidth.z += horizontalPadding;

            float size = authoredVoxel;
            const float axisMinimum = std::max({
                halfWidth.x / 1024.0f,
                halfWidth.y / 1024.0f,
                halfWidth.z / 1024.0f});
            size = std::max(size, axisMinimum);

            // Also respect the global 128M-voxel staging budget. Increasing a
            // uniform voxel size monotonically decreases all three dimensions.
            for (int attempt = 0; attempt < 64; ++attempt)
            {
                const auto rx = ResolutionForHalfWidth(halfWidth.x, size);
                const auto ry = ResolutionForHalfWidth(halfWidth.y, size);
                const auto rz = ResolutionForHalfWidth(halfWidth.z, size);
                const std::uint64_t count =
                    static_cast<std::uint64_t>(rx) * ry * rz;
                if (count <= 128ull * 1024ull * 1024ull)
                {
                    settings.center = center;
                    settings.voxelSize = size;
                    settings.resolutionX = rx;
                    settings.resolutionY = ry;
                    settings.resolutionZ = rz;
                    settings.fitToSceneBounds = false;
                    return true;
                }
                size *= 1.1f;
            }

            SetStatus("The scene exceeds the grid size limit.", true);
            return false;
        }

        void Rebuild(const bool fitSceneBounds)
        {
            if (!SelectedIsGrid() || session == nullptr)
            {
                SetStatus("NAVIGATION // SELECT A NAVIGATION GRID", true);
                return;
            }

            auto settings = pending;
            auto& scene = session->Scenes().GetScene();

            // The grid entity is deliberately gizmo-editable. For a normal
            // rebuild, treat the current gizmo translation as the authored
            // native VoxelGrid center instead of snapping back to the previous
            // grid center captured before the transform edit.
            if (!fitSceneBounds)
            {
                if (const auto* transform = scene.transforms.GetComponent(selected);
                    transform != nullptr &&
                    std::isfinite(transform->translation_local.x) &&
                    std::isfinite(transform->translation_local.y) &&
                    std::isfinite(transform->translation_local.z))
                {
                    settings.center = transform->translation_local;
                }
            }

            if (fitSceneBounds && !FitSettingsToScene(settings))
                return;

            std::string error;
            if (!bridge::ValidateNavigationGridSettings(settings, error))
            {
                SetStatus("NAVIGATION // " + error, true);
                return;
            }

            if (!session->Commands().Execute(
                    std::make_unique<bridge::RebuildNavigationGridCommand>(
                        scene, selected, settings)))
            {
                SetStatus("NAVIGATION // REBUILD FAILED", true);
                return;
            }

            pending = settings;
            pendingDirty = false;
            refreshPending = true;
            SetStatus(
                fitSceneBounds
                    ? "Grid fitted and rebuilt."
                    : "Grid rebuilt.");
        }

        void QueuePathDebugDraw() const
        {
            if (!showPath || !pathValid || previewPath.waypoints.size() < 2)
                return;
            for (std::size_t index = 1; index < previewPath.waypoints.size(); ++index)
            {
                wi::renderer::RenderableLine line;
                line.start = previewPath.waypoints[index - 1];
                line.end = previewPath.waypoints[index];
                line.color_start = XMFLOAT4(1.0f, 0.45f, 0.08f, 1.0f);
                line.color_end = XMFLOAT4(1.0f, 0.75f, 0.12f, 1.0f);
                wi::renderer::DrawLine(line);
            }
        }
    };

    RenegadeNavigationWorkspace::RenegadeNavigationWorkspace()
        : impl_(std::make_unique<Impl>())
    {
    }

    RenegadeNavigationWorkspace::~RenegadeNavigationWorkspace() = default;

    void RenegadeNavigationWorkspace::Create()
    {
        if (!impl_->created)
        {
            SetName("Native Navigation Workspace");
            wi::gui::Widget::SetVisible(false);
            impl_->CreateControls();
        }
    }

    void RenegadeNavigationWorkspace::SetActive(const bool active)
    {
        if (impl_->active == active) return;
        impl_->advanced = false;
        impl_->scroll = 0;
        impl_->status.clear();
        impl_->active = active;
        impl_->refreshPending = true;
        wi::gui::Widget::SetVisible(active);
        if (!active)
        {
            for (auto* control : impl_->controls)
                control->SetVisible(false);
        }
    }

    bool RenegadeNavigationWorkspace::IsActive() const noexcept
    {
        return impl_->active;
    }

    void RenegadeNavigationWorkspace::SetBounds(const XMFLOAT4& bounds)
    {
        const auto old = impl_->bounds;
        if (old.x == bounds.x && old.y == bounds.y && old.z == bounds.z && old.w == bounds.w) return;
        impl_->bounds = bounds;
        SetPos(XMFLOAT2(bounds.x, bounds.y));
        SetSize(XMFLOAT2(bounds.z, bounds.w));
        if (impl_->created)
            impl_->Layout();
    }

    bool RenegadeNavigationWorkspace::ContainsPointer(
        const XMFLOAT4& pointer) const noexcept
    {
        const auto& b = impl_->bounds;
        return impl_->active && pointer.x >= b.x && pointer.x < b.x + b.z &&
            pointer.y >= b.y && pointer.y < b.y + b.w;
    }

    bool RenegadeNavigationWorkspace::ConsumedPointerThisFrame() const noexcept
    {
        return impl_->pointerConsumed;
    }

    bool RenegadeNavigationWorkspace::HasSelectedNavigationGrid() const noexcept
    {
        return impl_->SelectedIsGrid();
    }

    void RenegadeNavigationWorkspace::CreateNavigationGridForScene()
    {
        impl_->CreateGrid();
    }

    void RenegadeNavigationWorkspace::Update(
        const wi::Canvas& canvas,
        const float dt)
    {
        impl_->pointerConsumed = false;
        if (!impl_->created || !impl_->active)
            return;

        wi::gui::Widget::Update(canvas, dt);

        auto* currentSession = bridge::StudioSession::Current();
        const wi::ecs::Entity currentSelection =
            currentSession != nullptr && currentSession->Selection().HasSelection()
                ? currentSession->Selection().SelectedEntity()
                : wi::ecs::INVALID_ENTITY;
        const std::uint64_t currentRevision = currentSession != nullptr
            ? currentSession->Scenes().Revision()
            : 0;
        const auto history = currentSession ? currentSession->Commands().Revision() : 0;
        if (currentSelection != impl_->selected || currentSession != impl_->session)
        {
            impl_->advanced = false;
            impl_->scroll = 0;
            impl_->status.clear();
        }
        if (currentSession != impl_->session ||
            currentSelection != impl_->selected ||
            currentRevision != impl_->sceneRevision || (!impl_->pendingDirty && history != impl_->historyRevision))
        {
            impl_->session = currentSession;
            impl_->sceneRevision = currentRevision;
            impl_->historyRevision = history;
            impl_->refreshPending = true;
        }
        if (impl_->refreshPending)
        {
            impl_->Refresh();
            impl_->Layout();
        }

        const XMFLOAT4 pointer = wi::input::GetPointer();
        const bool inspectorConsumed = ContainsPointer(pointer);
        impl_->pointerConsumed = inspectorConsumed;
        if (inspectorConsumed)
        {
            Activate();
            if (pointer.z != 0 && impl_->maxScroll > 0)
            {
                impl_->scroll = std::clamp(impl_->scroll - pointer.z * 36.f, 0.f, impl_->maxScroll);
                impl_->Layout();
            }
        }
        else
            state = wi::gui::IDLE;

        for (auto* control : impl_->controls)
        {
            if (control->IsVisible())
                control->Update(canvas, dt);
        }
        impl_->QueuePathDebugDraw();
    }

    void RenegadeNavigationWorkspace::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (!impl_->created || !impl_->active)
            return;

        // This workspace renders its child controls manually. RenegadeSlider
        // deliberately sets a tight per-control scissor, so restore the
        // workspace scissor before every subsequent control/status draw or the
        // last slider clips all buttons and check boxes beneath it.
        ApplyScissor(canvas, scissorRect, cmd);

        if (impl_->showVoxels)
        {
            const auto gridEntity = impl_->SelectedIsGrid() ? impl_->selected : impl_->previewGrid;
            if (gridEntity != wi::ecs::INVALID_ENTITY && impl_->Scene() != nullptr)
            {
                if (const auto* grid =
                        impl_->Scene()->voxel_grids.GetComponent(gridEntity);
                    grid != nullptr && grid->IsValid())
                {
                    grid->debugdraw(cmd);
                }
            }
        }

        const auto& b = impl_->bounds;
        DrawRect(b.x, b.y, b.z, b.w, Surface0, cmd);
        DrawRect(b.x, b.y, b.z, 1.0f, Border, cmd);
        const auto& m = *impl_;
        const float x = b.x + 12;
        DrawRect(x, b.y + 11, 3, 15, Forge, cmd);
        DrawText("Pathfinding", x + 10, b.y + 9, 15, TextStrong, cmd);
        DrawRect(x, b.y + 37, b.z - 24, 64, Surface1, cmd);
        const bool route = m.previewAgent != wi::ecs::INVALID_ENTITY;
        const std::string title = m.pendingDirty ? "Grid changes pending" :
            !route ? "Navigation grid" : m.pathValid ?
                "Route found    /    " + std::to_string(m.previewPath.waypoints.size()) + " points" :
                "No route yet";
        DrawText(title, x + 10, b.y + 48, 14, TextStrong, cmd);
        DrawText(m.selectionInfo, x + 10, b.y + 72, 12, Muted, cmd);
        if (m.maxScroll > 0)
        {
            const float height = std::max(1.f, b.w - HeaderHeight - 48);
            const float ratio = height / (height + m.maxScroll);
            DrawRect(b.x + b.z - 6, b.y + HeaderHeight + m.scroll * ratio, 3, height * ratio, Muted, cmd);
        }
        for (auto* control : impl_->controls)
        {
            if (control->IsVisible())
            {
                ApplyScissor(canvas, scissorRect, cmd);
                control->Render(canvas, cmd);
            }
        }

        ApplyScissor(canvas, scissorRect, cmd);
        const float statusY = b.y + b.w - 42;
        DrawRect(b.x, statusY, b.z, 42, Surface1, cmd);
        const auto message = m.status.empty() ? (route ?
            "Move the markers, then refresh the path." : "Fit the grid, then add an agent and target.") : m.status;
        wi::font::Params font;
        font.size = 12;
        const auto colour = m.statusError && !m.status.empty() ? Error : Muted;
        auto split = message.size();
        while (split && wi::font::TextWidth(message.substr(0, split), font) > b.z - 24)
        {
            auto next = message.rfind(' ', split - 1);
            if (next == std::string::npos) break;
            split = next;
        }
        DrawText(message.substr(0, split), x, statusY + 5, 12, colour, cmd);
        if (split < message.size()) DrawText(message.substr(split + 1), x, statusY + 21, 12, colour, cmd);
    }
}
