#pragma once

namespace renegade::studio::ui
{
    // Defaults apply only on first layout. Restored sizes still go through
    // SetPanelSizes, which keeps enough room for the scene and scrollbars.
    struct ScenePanelWidths { float hierarchy, inspector; };
    constexpr ScenePanelWidths DefaultScenePanels(float width) noexcept
    {
        if (width < 1350.f) return {220.f, 280.f};
        if (width < 2200.f) return {236.f, 296.f};
        return {272.f, 320.f};
    }

    // Leave 12 px between tool groups. Left tools end at 712 or 860.
    // The workspace buttons reserve the last 268 px of the toolbar.
    constexpr bool CompactSceneTools(float width) noexcept { return width < 1184.f; }
    constexpr float TestGameWidth(float width) noexcept
    {
        return width >= 1312.f ? 160.f : 32.f;
    }

    // Three square map buttons share the Inspector row at every splitter width.
    constexpr float MaterialTileSide(float width) noexcept
    {
        return (width - 12.f) / 3.f;
    }
    constexpr float MaterialTileLeft(float width, int index) noexcept
    {
        return 12.f + index * (MaterialTileSide(width) + 6.f);
    }

    constexpr float InspectorContentWidth(float panelWidth, float scrollbarWidth) noexcept
    {
        const float width = panelWidth - scrollbarWidth - 24.f;
        return width > 1.f ? width : 1.f;
    }

    struct SceneOverlayState
    {
        bool levelWorkspace = true;
        bool hub = false;
        bool loading = false; // Includes the visible Ready/Idle handoff cover.
        bool runtime = false;
        bool physics = false;
        bool toolWindow = false;

        constexpr bool CanNavigateViewport() const noexcept
        {
            return levelWorkspace && !hub && !loading && !runtime && !toolWindow;
        }

        constexpr bool Visible() const noexcept
        {
            return CanNavigateViewport() && !physics;
        }
    };

    // The same state vocabulary is used by native buttons and custom menu rows.
    struct ButtonVisual
    {
        bool enabled = true;
        bool hovered = false;
        bool pressed = false;
        bool primary = false;
        bool selected = false;
        constexpr float Depression() const noexcept { return enabled && pressed ? 2.0f : 0.0f; }
    };

    class ReleaseAction
    {
    public:
        void Begin(int target) noexcept { target_ = target; }
        void Cancel() noexcept { target_ = -1; }
        int Target() const noexcept { return target_; }
        int Release(int hoveredTarget) noexcept
        {
            const int result = target_ >= 0 && target_ == hoveredTarget ? target_ : -1;
            Cancel();
            return result;
        }
    private:
        int target_ = -1;
    };
}
