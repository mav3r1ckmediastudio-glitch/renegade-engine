#include "RenegadeStoryFlowWorkspace.h"
#include "StoryFlowOverviewPolicy.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <utility>

#include "renegade/bridge/StoryFlowInteractionPolicy.h"
#include "renegade/bridge/StoryFlowScreenReferenceService.h"
#include "renegade/bridge/WindowsGameBuildProjectService.h"
#include "renegade/bridge/ScreenService.h"
#include "RenegadeStoryFlowInspectorText.h"
#include "RenegadeStoryFlowJourneyLayout.h"

namespace
{
    constexpr float HeaderHeight = renegade::studio::JourneyWorkspaceHeaderHeight;
    constexpr float Padding = 18.0f;
    constexpr float NodeWidth = 210.0f;
    constexpr float NodeHeight = 112.0f;
    constexpr float JourneyCardWidth = 252.0f;
    constexpr float JourneyCardHeight = 390.0f;
    constexpr float JourneyColumnSpacing = 282.0f;
    constexpr float JourneyTrackTop = 52.0f;
    constexpr float JourneyBranchCardWidth = 220.0f;
    constexpr float JourneyBranchCardHeight = 42.0f;
    constexpr float JourneyBranchColumnSpacing = 238.0f;
    constexpr float JourneyBranchIndent = 235.0f;
    constexpr float JourneyBranchTrackTop = 517.0f;
    constexpr float JourneyBranchTrackSpacing = 58.0f;
    constexpr float MinZoom = 0.05f;
    constexpr float MaxZoom = 1.18f;

    constexpr wi::Color Surface(19, 19, 22, 255);
    constexpr wi::Color Raised(29, 30, 34, 255);
    constexpr wi::Color Border(54, 55, 62, 255);
    constexpr wi::Color Text(244, 244, 244, 255);
    constexpr wi::Color Muted(132, 143, 149, 255);
    constexpr wi::Color InspectorSecondary(205, 214, 220, 255);
    constexpr wi::Color Accent(210, 91, 29, 255);
    constexpr wi::Color Warning(229, 165, 82, 255);
    constexpr wi::Color Error(229, 92, 92, 255);

    void Rect(float x, float y, float w, float h, wi::Color color,
        wi::graphics::CommandList cmd)
    {
        if (w <= 0 || h <= 0) return;
        wi::image::Params params(x, y, w, h, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    void BorderedRect(float x, float y, float w, float h,
        wi::Color fill, wi::Color border, wi::graphics::CommandList cmd)
    {
        Rect(x, y, w, h, fill, cmd);
        Rect(x, y, w, 1.0f, border, cmd);
        Rect(x, y + h - 1.0f, w, 1.0f, border, cmd);
        Rect(x, y, 1.0f, h, border, cmd);
        Rect(x + w - 1.0f, y, 1.0f, h, border, cmd);
    }

    void RoundedRect(float x, float y, float w, float h, float radius,
        wi::Color color, wi::graphics::CommandList cmd)
    {
        if (w <= 0.0f || h <= 0.0f) return;
        wi::image::Params params(x, y, w, h, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        params.enableCornerRounding();
        for (auto& corner : params.corners_rounding)
        {
            corner.radius = radius;
            corner.segments = 8;
        }
        wi::image::Draw(nullptr, params, cmd);
    }

    wi::Color JourneyRoleColor(
        const renegade::studio::JourneyBranchRole role)
    {
        const auto key = renegade::studio::JourneyKeyFor(role);
        return wi::Color(key.red, key.green, key.blue, 255);
    }


    std::string DestinationHint(const renegade::bridge::FlowNode& node)
    {
        using Kind = renegade::bridge::FlowNodeKind;
        switch (node.kind)
        {
        case Kind::GameStart: return "The game begins here. Change the first destination below to choose what players see first.";
        case Kind::Level: return "Double-click to build your level. Its outcomes decide where the player goes on success, failure or pause.";
        case Kind::Quit: return "Closes the game. This is an ending and needs no outgoing route.";
        case Kind::CompleteGame: return "Finishes the game successfully. No outgoing route is needed.";
        case Kind::ReturnToMainMenu: return "Returns to the main menu. No outgoing route is needed.";
        default: break;
        }
        const auto& p = node.screenPathHint;
        if (p == "Content/Screens/Title.renegade-screen")
            return "Double-click to edit your title screen. The Continue action takes players to the destination below.";
        if (p == "Content/Screens/MainMenu.renegade-screen")
            return "Double-click to design your menu. Each action below connects a button to another part of your game.";
        if (p == "Content/Screens/HUD.renegade-screen")
            return "Drawn over gameplay. Double-click to edit the HUD. It needs no navigation route.";
        if (p == "Content/Screens/Loading.renegade-screen")
            return "Shown automatically during loading. Double-click to change the artwork and hints.";
        if (p == "Content/Screens/NewGame.renegade-screen")
            return "Use the Start action to choose your first playable level. Double-click to edit the introduction.";
        if (p == "Content/Screens/Pause.renegade-screen")
            return "Opens when play is paused. Keep a route back to gameplay so the player can resume.";
        if (p == "Content/Screens/Credits.renegade-screen")
            return "Double-click to add your team and acknowledgements. Keep a way back to the menu.";
        return "Double-click to design this screen. Choose destinations below or drag a wire in Graph to connect a button.";
    }

    void DrawResourceCover(const wi::Resource& resource,
        const XMFLOAT4& bounds, wi::graphics::CommandList cmd)
    {
        if (!resource.IsValid()) return;
        const auto desc = resource.GetTexture().GetDesc();
        XMFLOAT4 sourceRect(
            0.0f, 0.0f,
            static_cast<float>(desc.width),
            static_cast<float>(desc.height));
        if (desc.width > 0 && desc.height > 0)
        {
            const float sourceAspect = static_cast<float>(desc.width) /
                static_cast<float>(desc.height);
            const float targetAspect = bounds.z / bounds.w;
            if (sourceAspect > targetAspect)
            {
                sourceRect.z = static_cast<float>(desc.height) * targetAspect;
                sourceRect.x =
                    (static_cast<float>(desc.width) - sourceRect.z) * 0.5f;
            }
            else
            {
                sourceRect.w = static_cast<float>(desc.width) / targetAspect;
                sourceRect.y =
                    (static_cast<float>(desc.height) - sourceRect.w) * 0.5f;
            }
        }
        wi::image::Params params(
            bounds.x, bounds.y, bounds.z, bounds.w);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        params.sampleFlag = wi::image::SAMPLEMODE_CLAMP;
        params.enableDrawRect(sourceRect);
        wi::image::Draw(&resource.GetTexture(), params, cmd);
    }

    void Label(const std::string& value, float x, float y, int size,
        wi::Color color, wi::graphics::CommandList cmd)
    {
        wi::font::Params params(x, y, size, wi::font::WIFALIGN_LEFT,
            wi::font::WIFALIGN_TOP, color, wi::Color::Transparent());
        params.bolden = 0.14f;
        wi::font::Draw(value, params, cmd);
    }

    const char* KindLabel(renegade::bridge::FlowNodeKind kind)
    {
        using renegade::bridge::FlowNodeKind;
        switch (kind)
        {
        case FlowNodeKind::GameStart: return "GAME START";
        case FlowNodeKind::Level: return "LEVEL";
        case FlowNodeKind::Screen: return "SCREEN";
        case FlowNodeKind::CompleteGame: return "COMPLETE GAME";
        case FlowNodeKind::ReturnToMainMenu: return "RETURN TO MENU";
        case FlowNodeKind::Quit: return "QUIT";
        default: return "UNKNOWN";
        }
    }

    bool Contains(const XMFLOAT4& bounds, const XMFLOAT4& pointer)
    {
        return pointer.x >= bounds.x && pointer.y >= bounds.y &&
            pointer.x < bounds.x + bounds.z && pointer.y < bounds.y + bounds.w;
    }

    std::string Trim(std::string value)
    {
        const auto whitespace = [](const unsigned char c)
        {
            return std::isspace(c) != 0;
        };
        while (!value.empty() && whitespace(value.front())) value.erase(value.begin());
        while (!value.empty() && whitespace(value.back())) value.pop_back();
        return value;
    }

    std::string Shorten(std::string value, const std::size_t limit)
    {
        if (value.size() <= limit) return value;
        if (limit <= 3) return value.substr(0, limit);
        value.resize(limit - 3);
        value += "...";
        return value;
    }

    std::string ReadableStatus(std::string value)
    {
        constexpr const char* separator = " // ";
        std::size_t position = 0;
        while ((position = value.find(separator, position)) !=
            std::string::npos)
        {
            value.replace(position, 4, " - ");
            position += 3;
        }
        return value;
    }
}

namespace renegade::studio
{
    void RenegadeStoryFlowWorkspace::Create()
    {
        SetName("Renegade Story Flow workspace");
        SetShadowRadius(0.0f);
        CreateAuthoringControls();
        SetLayout(width_, height_);
    }

    void RenegadeStoryFlowWorkspace::SetLayout(float width, float height)
    {
        width_ = std::max(1.0f, width);
        height_ = std::max(1.0f, height);
        SetSize(XMFLOAT2(width_, height_));
        LayoutAuthoringControls();
    }

    void RenegadeStoryFlowWorkspace::Bind(
        bridge::StoryFlowAuthoringSession* session,
        bridge::StoryFlowAuthoringModel* model,
        bridge::StoryFlowLayoutDocument* layout)
    {
        session_ = session;
        model_ = model;
        layout_ = layout;
        selectedRouteId_.clear();
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        projectRoot_.clear();
        journeyThumbnailResources_.clear();
        RefreshScreenPreviews();
        journeyCardObjects_.clear();
        journeyLaneObjects_.clear();
        collapsedJourneyTracks_.clear();
        pendingJourneyExitIndex_ = MaxJourneyInspectorExits;
        pendingJourneyDestinationIndex_ = 0;
        pendingAddJourneyAction_ = false;
        runtimeValidationReady_ = true;
        runtimeValidationMessage_ = "Runtime readiness checks passed.";

        if (session_ && model_ && layout_ && session_->IsLoaded() && model_->IsLoaded())
        {
            // Keep the persisted/current view when rebinding after creation.
            if (layout_->journeyCanvas.zoom < MinZoom ||
                layout_->journeyCanvas.zoom > MaxZoom)
            {
                layout_->journeyCanvas.zoom = 1.0f;
                layout_->journeyCanvas.panX = 0.0f;
                layout_->journeyCanvas.panY = 0.0f;
            }
            std::string thumbnailError;
            if (!bridge::StoryFlowJourneyThumbnailService::ResolveProjectRootFromFlowPath(
                    session_->FilePath(), projectRoot_, thumbnailError))
            {
                projectRoot_.clear();
                wi::backlog::post(
                    "Renegade Story Flow Gate 9B: Level thumbnails unavailable: " +
                        thumbnailError,
                    wi::backlog::LogLevel::Warning);
            }

            const bool journeyReady = RebuildJourneyProjection();
            selectedNodeId_ = model_->GameStartNodeId();
            RefreshRuntimeValidation();
            if (journeyReady)
            {
                statusMessage_ = "JOURNEY READY // GRAPH SYNCHRONIZED";
                if (projectRoot_.empty())
                    statusMessage_ += " // THUMBNAILS UNAVAILABLE";
            }
        }
        else
        {
            selectedNodeId_.clear();
            statusMessage_ = "NO FLOW OPEN";
            runtimeValidationReady_ = false;
            runtimeValidationMessage_ = "No StoryFlow document is open.";
        }
        RefreshInspectorControls();
    }

    void RenegadeStoryFlowWorkspace::Clear() noexcept
    {
        session_ = nullptr;
        model_ = nullptr;
        layout_ = nullptr;
        journeyModel_.Clear();
        libraryViews_.clear();
        journeyCardObjects_.clear();
        journeyLaneObjects_.clear();
        journeyThumbnailResources_.clear();
        RefreshScreenPreviews();
        collapsedJourneyTracks_.clear();
        pendingJourneyExitIndex_ = MaxJourneyInspectorExits;
        pendingJourneyDestinationIndex_ = 0;
        pendingAddJourneyAction_ = false;
        projectRoot_.clear();
        eligibleHuds_.clear();
        levelHudCombo_.ClearItems();contextHudCombo_.ClearItems();
        contextRuleIndex_=contextHudChoice_=0;
        selectedNodeId_.clear();
        selectedRouteId_.clear();
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        draggedNodeId_.clear();
        panning_ = false;
        nodeDragging_ = false;
        previousClickedNodeId_.clear();
        secondsSincePreviousNodeClick_ = 1000.0f;
        statusMessage_ = "NO FLOW OPEN";
        runtimeValidationReady_ = false;
        runtimeValidationMessage_ = "No StoryFlow document is open.";
    }

    void RenegadeStoryFlowWorkspace::OnSelectionChanged(
        std::function<void(const bridge::StableId&)> callback)
    {
        selectionChanged_ = std::move(callback);
    }

    void RenegadeStoryFlowWorkspace::OnLayoutChanged(
        std::function<void()> callback)
    {
        layoutChanged_ = std::move(callback);
    }

    void RenegadeStoryFlowWorkspace::OnNodeActivated(
        std::function<void(const bridge::StableId&)> callback)
    {
        nodeActivated_ = std::move(callback);
    }

    void RenegadeStoryFlowWorkspace::OnScreenOutcomeQuery(
        ScreenOutcomeQuery callback)
    {
        screenOutcomeQuery_ = std::move(callback);
    }

    void RenegadeStoryFlowWorkspace::OnSemanticChanged(
        std::function<void()> callback)
    {
        semanticChanged_ = std::move(callback);
    }

    void RenegadeStoryFlowWorkspace::SetExternalStatus(std::string message)
    {
        SetStatus(std::move(message));
    }

    void RenegadeStoryFlowWorkspace::SetHudChoices(std::vector<bridge::ScreenLibraryEntry> screens)
    {
        eligibleHuds_.clear();
        for (auto& screen : screens)
            if (screen.available && screen.enabledInGame && screen.usage == bridge::ScreenUsage::Hud)
                eligibleHuds_.push_back(std::move(screen));
        RefreshHudChoice();
        RefreshHudContextRule();
    }

    void RenegadeStoryFlowWorkspace::RefreshHudChoice()
    {
        levelHudCombo_.ClearItems();
        levelHudCombo_.AddItem("INHERIT PROJECT", 0);
        levelHudCombo_.AddItem("NONE", 1);
        const auto* node = FindDocumentNode(selectedNodeId_);
        int selected = 0;
        if (node && node->kind == bridge::FlowNodeKind::Level)
        {
            if (node->levelHud.mode == bridge::LevelHudMode::None) selected = 1;
            if (node->levelHud.mode == bridge::LevelHudMode::Override)
            {
                selected = -1;
            }
        }
        for (std::size_t i = 0; i < eligibleHuds_.size(); ++i)
        {
            const auto& hud = eligibleHuds_[i];
            levelHudCombo_.AddItem("HUD: " + Shorten(hud.name, 22), static_cast<std::uint64_t>(i + 2));
            if (node && node->kind == bridge::FlowNodeKind::Level && node->levelHud.hud &&
                node->levelHud.hud->documentId == hud.documentId &&
                node->levelHud.mode == bridge::LevelHudMode::Override)
                selected = static_cast<int>(i + 2);
        }
        if (selected == -1)
            levelHudCombo_.AddItem("MISSING HUD // REASSIGN", static_cast<std::uint64_t>(eligibleHuds_.size() + 2));
        levelHudCombo_.SetSelectedWithoutCallback(selected == -1 ? static_cast<int>(eligibleHuds_.size() + 2) : selected);
    }

    void RenegadeStoryFlowWorkspace::RefreshHudContextRule()
    {
        contextHudCombo_.ClearItems();
        contextHudCombo_.AddItem("SELECT CONTEXT HUD",0);
        for(std::size_t i=0;i<eligibleHuds_.size();++i)
            contextHudCombo_.AddItem("HUD: "+Shorten(eligibleHuds_[i].name,22),
                static_cast<std::uint64_t>(i+1));
        const auto* node=FindDocumentNode(selectedNodeId_);
        if(!node||node->kind!=bridge::FlowNodeKind::Level)
        {
            contextEnter_.SetValue(std::string{});contextExit_.SetValue(std::string{});
            contextHudChoice_=contextRuleIndex_=0;
            contextHudCombo_.SetSelectedWithoutCallback(0);
            contextCycle_.SetText("HUD EVENT RULE: NO LEVEL SELECTED");
            return;
        }
        const auto count=node->hudContextRules.size();
        contextRuleIndex_=std::min(contextRuleIndex_,count);
        const bool editing=contextRuleIndex_<count;
        contextCycle_.SetText(editing?
            ("HUD EVENT RULE "+std::to_string(contextRuleIndex_+1)+"/"+
                std::to_string(count)+" // NEXT"):
            ("HUD EVENT RULE: NEW "+std::to_string(count+1)+"/17"));
        int index=0;
        if(editing)
        {
            const auto& rule=node->hudContextRules[contextRuleIndex_];
            contextEnter_.SetValue(rule.enterEvent);
            contextExit_.SetValue(rule.exitEvent);
            for(std::size_t i=0;i<eligibleHuds_.size();++i)
                if(eligibleHuds_[i].documentId==rule.hud.documentId)
                {index=static_cast<int>(i+1);break;}
            if(!index)
            {
                index=static_cast<int>(eligibleHuds_.size()+1);
                contextHudCombo_.AddItem("MISSING HUD // REASSIGN",static_cast<std::uint64_t>(0));
            }
        }
        else {contextEnter_.SetValue(std::string{});contextExit_.SetValue(std::string{});}
        contextHudChoice_=index>=1&&static_cast<std::size_t>(index)<=eligibleHuds_.size()?
            static_cast<std::size_t>(index):0;
        contextHudCombo_.SetSelectedWithoutCallback(index);
    }

    void RenegadeStoryFlowWorkspace::ApplyHudContextRule()
    {
        if(!session_||!session_->IsLoaded())return;
        const auto* node=FindDocumentNode(selectedNodeId_);
        if(!node||node->kind!=bridge::FlowNodeKind::Level)return;
        if(contextHudChoice_==0||contextHudChoice_>eligibleHuds_.size())
        {SetStatus("HUD EVENT REJECTED // SELECT AN ENABLED PROJECT HUD");return;}
        const auto& choice=eligibleHuds_[contextHudChoice_-1];
        bridge::HudContextEventRule rule{contextEnter_.GetValue(),contextExit_.GetValue(),
            {choice.documentId,choice.pathHint}};
        auto rules=node->hudContextRules;
        if(contextRuleIndex_<rules.size())rules[contextRuleIndex_]=std::move(rule);
        else rules.push_back(std::move(rule));
        std::string error;
        if(!session_->SetLevelHudContextRules(node->id,std::move(rules),error))
        {SetStatus("HUD EVENT REJECTED // "+error);return;}
        if(!RefreshPresentationAfterSemanticChange())
        {SetStatus("HUD EVENT UPDATED // PRESENTATION REFRESH FAILED");return;}
        RefreshHudContextRule();
        SetStatus("HUD EVENT RULE UPDATED // SAVE STORYFLOW");
    }

    void RenegadeStoryFlowWorkspace::RemoveHudContextRule()
    {
        if(!session_||!session_->IsLoaded())return;
        const auto* node=FindDocumentNode(selectedNodeId_);
        if(!node||node->kind!=bridge::FlowNodeKind::Level||
            contextRuleIndex_>=node->hudContextRules.size())return;
        auto rules=node->hudContextRules;
        rules.erase(rules.begin()+static_cast<std::ptrdiff_t>(contextRuleIndex_));
        std::string error;
        if(!session_->SetLevelHudContextRules(node->id,std::move(rules),error))
        {SetStatus("HUD EVENT REMOVE REJECTED // "+error);return;}
        contextRuleIndex_=0;
        if(!RefreshPresentationAfterSemanticChange())
        {SetStatus("HUD EVENT REMOVED // PRESENTATION REFRESH FAILED");return;}
        RefreshHudContextRule();
        SetStatus("HUD EVENT RULE REMOVED // SAVE STORYFLOW");
    }

    void RenegadeStoryFlowWorkspace::ApplyHudChoice(std::size_t choice)
    {
        if (!session_ || !session_->IsLoaded()) return;
        const auto* node = FindDocumentNode(selectedNodeId_);
        if (!node || node->kind != bridge::FlowNodeKind::Level) return;
        bridge::LevelHudSelection selection;
        if (choice == 1) selection.mode = bridge::LevelHudMode::None;
        else if (choice >= 2 && choice - 2 < eligibleHuds_.size())
        {
            const auto& hud = eligibleHuds_[choice - 2];
            selection.mode = bridge::LevelHudMode::Override;
            selection.hud = bridge::HudReference{hud.documentId, hud.pathHint};
        }
        else if (choice != 0) { RefreshHudChoice(); return; }
        std::string error;
        if (!session_->SetLevelHud(node->id, std::move(selection), error))
        { SetStatus("LEVEL HUD REJECTED // " + error); RefreshHudChoice(); return; }
        if (!RefreshPresentationAfterSemanticChange())
        { SetStatus("LEVEL HUD CHANGED // PRESENTATION REFRESH FAILED"); return; }
        SetStatus("LEVEL HUD UPDATED // UNSAVED STORYFLOW");
    }

    const bridge::StoryFlowNodeLayout* RenegadeStoryFlowWorkspace::FindLayout(
        const bridge::StableId& id) const noexcept
    {
        if (!layout_) return nullptr;
        const auto it = std::find_if(layout_->nodes.begin(), layout_->nodes.end(),
            [&](const bridge::StoryFlowNodeLayout& item) { return item.nodeId == id; });
        return it == layout_->nodes.end() ? nullptr : &*it;
    }

    bridge::StoryFlowNodeLayout* RenegadeStoryFlowWorkspace::FindLayout(
        const bridge::StableId& id) noexcept
    {
        if (!layout_) return nullptr;
        const auto it = std::find_if(layout_->nodes.begin(), layout_->nodes.end(),
            [&](const bridge::StoryFlowNodeLayout& item) { return item.nodeId == id; });
        return it == layout_->nodes.end() ? nullptr : &*it;
    }

    const bridge::StoryFlowJourneyCardLayout*
    RenegadeStoryFlowWorkspace::FindJourneyLayout(
        const bridge::StableId& id) const noexcept
    {
        if (!layout_) return nullptr;
        const auto it = std::find_if(
            layout_->journeyCards.begin(), layout_->journeyCards.end(),
            [&](const bridge::StoryFlowJourneyCardLayout& item)
            {
                return item.nodeId == id;
            });
        return it == layout_->journeyCards.end() ? nullptr : &*it;
    }

    bridge::StoryFlowJourneyCardLayout*
    RenegadeStoryFlowWorkspace::FindJourneyLayout(
        const bridge::StableId& id) noexcept
    {
        if (!layout_) return nullptr;
        const auto it = std::find_if(
            layout_->journeyCards.begin(), layout_->journeyCards.end(),
            [&](const bridge::StoryFlowJourneyCardLayout& item)
            {
                return item.nodeId == id;
            });
        return it == layout_->journeyCards.end() ? nullptr : &*it;
    }

    const bridge::FlowNode* RenegadeStoryFlowWorkspace::FindDocumentNode(
        const bridge::StableId& id) const noexcept
    {
        if (!session_ || !session_->IsLoaded()) return nullptr;
        const auto& nodes = session_->Document().nodes;
        const auto it = std::find_if(nodes.begin(), nodes.end(),
            [&](const bridge::FlowNode& item) { return item.id == id; });
        return it == nodes.end() ? nullptr : &*it;
    }

    const bridge::FlowRoute* RenegadeStoryFlowWorkspace::FindDocumentRoute(
        const bridge::StableId& id) const noexcept
    {
        if (!session_ || !session_->IsLoaded()) return nullptr;
        const auto& routes = session_->Document().routes;
        const auto it = std::find_if(routes.begin(), routes.end(),
            [&](const bridge::FlowRoute& item) { return item.id == id; });
        return it == routes.end() ? nullptr : &*it;
    }

    XMFLOAT2 RenegadeStoryFlowWorkspace::CanvasToScreen(float x, float y) const noexcept
    {
        const auto& canvas = ActiveCanvas();
        const float zoom = layout_ ? canvas.zoom : 1.0f;
        return XMFLOAT2(
            translation.x + Padding + (layout_ ? canvas.panX : 0) + x * zoom,
            translation.y + HeaderHeight + Padding + (layout_ ? canvas.panY : 0) + y * zoom);
    }

    XMFLOAT2 RenegadeStoryFlowWorkspace::ScreenToCanvas(float x, float y) const noexcept
    {
        const auto& canvas = ActiveCanvas();
        const float zoom = layout_ ? std::max(0.001f, canvas.zoom) : 1.0f;
        return XMFLOAT2(
            (x - translation.x - Padding - (layout_ ? canvas.panX : 0)) / zoom,
            (y - translation.y - HeaderHeight - Padding - (layout_ ? canvas.panY : 0)) / zoom);
    }

    XMFLOAT4 RenegadeStoryFlowWorkspace::NodeScreenBounds(
        const bridge::StoryFlowNodeLayout& node) const noexcept
    {
        const XMFLOAT2 p = CanvasToScreen(node.x, node.y);
        const float zoom = layout_ ? layout_->canvas.zoom : 1.0f;
        return XMFLOAT4(p.x, p.y, NodeWidth * zoom, NodeHeight * zoom);
    }

    XMFLOAT4 RenegadeStoryFlowWorkspace::JourneyCardCanvasBounds(
        const bridge::StoryFlowJourneyCard& card) const noexcept
    {
        const float sequence = static_cast<float>(card.sequenceIndex);
        if (card.trackIndex == 0)
            return {sequence * JourneyColumnSpacing, JourneyTrackTop,
                    JourneyCardWidth, JourneyCardHeight};
        const auto* offset = FindJourneyLayout(card.nodeId);
        return {JourneyBranchIndent + sequence * JourneyBranchColumnSpacing +
                    (offset ? offset->offsetX : 0.f),
                JourneyBranchTrackTop + static_cast<float>(card.trackIndex - 1) *
                    JourneyBranchTrackSpacing + (offset ? offset->offsetY : 0.f),
                JourneyBranchCardWidth, JourneyBranchCardHeight};
    }

    XMFLOAT4 RenegadeStoryFlowWorkspace::JourneyCardScreenBounds(
        const bridge::StoryFlowJourneyCard& card) const noexcept
    {
        const auto box = JourneyCardCanvasBounds(card);
        const auto position = CanvasToScreen(box.x, box.y);
        const float zoom = layout_ ? layout_->journeyCanvas.zoom : 1.0f;
        return {position.x, position.y, box.z * zoom, box.w * zoom};
    }

    wi::graphics::Rect
    RenegadeStoryFlowWorkspace::JourneyCanvasScissorRect() const noexcept
    {
        wi::graphics::Rect clip;
        clip.left = static_cast<std::int32_t>(std::floor(translation.x));
        clip.top = static_cast<std::int32_t>(
            std::floor(translation.y + HeaderHeight));
        clip.right = static_cast<std::int32_t>(
            std::ceil(translation.x + GraphWidth()));
        clip.bottom = static_cast<std::int32_t>(
            std::ceil(translation.y + scale.y));
        return clip;
    }

    XMFLOAT4 RenegadeStoryFlowWorkspace::NodeBounds(
        const bridge::StableId& nodeId) const noexcept
    {
        if (layout_ && layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            const auto* card = journeyModel_.FindCard(nodeId);
            return card ? JourneyCardScreenBounds(*card) : XMFLOAT4{};
        }
        const auto* position = FindLayout(nodeId);
        return position ? NodeScreenBounds(*position) : XMFLOAT4{};
    }

    bridge::StoryFlowCanvasLayout&
    RenegadeStoryFlowWorkspace::ActiveCanvas() noexcept
    {
        static bridge::StoryFlowCanvasLayout fallback;
        if (!layout_) return fallback;
        return layout_->activeView == bridge::StoryFlowViewMode::Journey
            ? layout_->journeyCanvas
            : layout_->canvas;
    }

    const bridge::StoryFlowCanvasLayout&
    RenegadeStoryFlowWorkspace::ActiveCanvas() const noexcept
    {
        static const bridge::StoryFlowCanvasLayout fallback;
        if (!layout_) return fallback;
        return layout_->activeView == bridge::StoryFlowViewMode::Journey
            ? layout_->journeyCanvas
            : layout_->canvas;
    }

    float RenegadeStoryFlowWorkspace::GraphWidth() const noexcept
    {
        const auto shell = ComputeJourneyShellLayout(width_ + translation.x, height_);
        return std::max(1.0f, shell.inspector.x - translation.x);
    }

    bool RenegadeStoryFlowWorkspace::PointerInsideGraph(const XMFLOAT4& p) const noexcept
    {
        return p.x >= translation.x && p.y >= translation.y + HeaderHeight &&
            p.x < translation.x + GraphWidth() && p.y < translation.y + scale.y;
    }

    bridge::StableId RenegadeStoryFlowWorkspace::HitTestRoute(
        const XMFLOAT4&) const
    {
        return {};
    }

    bool RenegadeStoryFlowWorkspace::IsTerminalKind(
        const bridge::FlowNodeKind kind) noexcept
    {
        return kind == bridge::FlowNodeKind::CompleteGame ||
            kind == bridge::FlowNodeKind::ReturnToMainMenu ||
            kind == bridge::FlowNodeKind::Quit;
    }

    void RenegadeStoryFlowWorkspace::SelectNode(const bridge::StableId& id)
    {
        if (selectedNodeId_ == id && selectedRouteId_.empty()) return;
        selectedNodeId_ = id;
        selectedRouteId_.clear();
        RefreshInspectorControls();
        if (selectionChanged_) selectionChanged_(selectedNodeId_);
    }

    void RenegadeStoryFlowWorkspace::SelectRoute(const bridge::StableId& id)
    {
        selectedRouteId_ = id;
        selectedNodeId_.clear();
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        RefreshInspectorControls();
        if (selectionChanged_) selectionChanged_({});
    }

    void RenegadeStoryFlowWorkspace::NotifyLayoutChanged()
    {
        if (layoutChanged_) layoutChanged_();
    }

    void RenegadeStoryFlowWorkspace::SetStatus(std::string message)
    {
        statusMessage_ = std::move(message);
    }

    void RenegadeStoryFlowWorkspace::EnsureSelectionValid()
    {
        if (model_ && !selectedNodeId_.empty() && !JourneyNode(selectedNodeId_))
            selectedNodeId_.clear();
        if (model_ && !selectedRouteId_.empty() && !model_->FindRoute(selectedRouteId_))
            selectedRouteId_.clear();
        if (model_ && !connectionSourceNodeId_.empty() &&
            !model_->FindNode(connectionSourceNodeId_))
        {
            connectionSourceNodeId_.clear();
            reconnectRouteId_.clear();
        }
    }

    void RenegadeStoryFlowWorkspace::SetActiveView(
        const bridge::StoryFlowViewMode view)
    {
        if (!layout_ || layout_->activeView == view) return;
        if (view == bridge::StoryFlowViewMode::Graph &&
            StoryFlowJourneyTimeline::IsLibraryKey(selectedNodeId_)) SelectNode({});
        if (view == bridge::StoryFlowViewMode::Journey && !selectedRouteId_.empty())
        {
            const auto* route = FindDocumentRoute(selectedRouteId_);
            selectedNodeId_ = route ? route->sourceNodeId : bridge::StableId{};
            selectedRouteId_.clear();
            RefreshInspectorControls();
            if (selectionChanged_) selectionChanged_(selectedNodeId_);
        }
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        layout_->activeView = view;
        panning_ = false;
        nodeDragging_ = false;
        draggedNodeId_.clear();
        SetStatus(view == bridge::StoryFlowViewMode::Journey
            ? "JOURNEY VIEW // INSPECTOR ROUTING"
            : "GRAPH VIEW // EXACT SHARED TOPOLOGY");
        NotifyLayoutChanged();
    }

    bool RenegadeStoryFlowWorkspace::RebuildJourneyProjection()
    {
        if (!model_ || !model_->IsLoaded() || !layout_)
        {
            journeyModel_.Clear();
            journeyCardObjects_.clear();
            journeyLaneObjects_.clear();
            journeyThumbnailResources_.clear();
            RefreshScreenPreviews();
            return false;
        }
        std::string error;
        if (!journeyModel_.Build(*model_, *layout_, error))
        {
            SetStatus("JOURNEY PROJECTION ERROR // " + error);
            return false;
        }
        RebuildJourneyObjects();
        RefreshJourneyThumbnailResources();
        return true;
    }

    void RenegadeStoryFlowWorkspace::RebuildJourneyObjects()
    {
        for (const auto& card : journeyModel_.Cards())
        {
            if (journeyCardObjects_.find(card.nodeId) != journeyCardObjects_.end())
                continue;
            auto object = std::make_unique<RenegadeStoryFlowJourneyCard>();
            object->Create(card.nodeId);
            journeyCardObjects_.emplace(card.nodeId, std::move(object));
        }
        for (auto it = journeyCardObjects_.begin(); it != journeyCardObjects_.end();)
        {
            if (journeyModel_.FindCard(it->first) == nullptr)
                it = journeyCardObjects_.erase(it);
            else
                ++it;
        }

        for (const auto& track : journeyModel_.Tracks())
        {
            if (journeyLaneObjects_.find(track.index) != journeyLaneObjects_.end())
                continue;
            auto object = std::make_unique<RenegadeStoryFlowJourneyLane>();
            object->Create(track.index);
            journeyLaneObjects_.emplace(track.index, std::move(object));
        }
        for (auto it = journeyLaneObjects_.begin(); it != journeyLaneObjects_.end();)
        {
            const bool exists = std::any_of(
                journeyModel_.Tracks().begin(), journeyModel_.Tracks().end(),
                [&](const bridge::StoryFlowJourneyTrack& track)
                {
                    return track.index == it->first;
                });
            if (!exists)
                it = journeyLaneObjects_.erase(it);
            else
                ++it;
        }
    }

    void RenegadeStoryFlowWorkspace::RefreshJourneyThumbnailResources()
    {
        journeyThumbnailResources_.clear();
        if (projectRoot_.empty() || !model_)
            return;
        for (const auto& card : journeyModel_.Cards())
        {
            if (card.trackIndex != 0) continue;
            if (const auto* slot = FindJourneyLayout(card.nodeId); slot && slot->artworkHidden)
                continue;
            const auto* node = model_->FindNode(card.nodeId);
            if (!node || node->kind != bridge::FlowNodeKind::Level)
                continue;
            std::string relativePath;
            std::string resolvedPath;
            std::string error;
            if (!journeyThumbnailService_.ResolveManaged(
                    projectRoot_, node->id,
                    relativePath, resolvedPath, error))
            {
                wi::backlog::post(
                    "Renegade Story Flow: thumbnail slot for '" + node->name +
                        "' is invalid: " + error,
                    wi::backlog::LogLevel::Warning);
                continue;
            }
            if (resolvedPath.empty()) continue;
            wi::Resource resource = wi::resourcemanager::Load(resolvedPath);
            if (!resource.IsValid())
            {
                wi::backlog::post(
                    "Renegade Story Flow: could not load Journey thumbnail '" +
                        relativePath + "'.",
                    wi::backlog::LogLevel::Warning);
                continue;
            }
            journeyThumbnailResources_.emplace(node->id, std::move(resource));
        }
    }

    void RenegadeStoryFlowWorkspace::UpdateJourneyObjects(
        const wi::Canvas& canvas,
        const float dt)
    {
        if (!model_ || !layout_ ||
            layout_->activeView != bridge::StoryFlowViewMode::Journey)
            return;
        const wi::graphics::Rect journeyClip = JourneyCanvasScissorRect();
        screenPreviews_.BeginUpdate();
        std::size_t visibleLane = 1;
        for (const auto& track : journeyModel_.Tracks())
        {
            auto laneIt = journeyLaneObjects_.find(track.index);
            if (laneIt == journeyLaneObjects_.end()) continue;
            if (track.mainTrack || track.cardNodeIds.empty())
            {
                laneIt->second->SetVisible(false);
                continue;
            }
            if (hideDetached_ && track.detached)
            {
                laneIt->second->SetVisible(false);
                continue;
            }
            float minX = std::numeric_limits<float>::max();
            float minY = std::numeric_limits<float>::max();
            float maxX = std::numeric_limits<float>::lowest();
            float maxY = std::numeric_limits<float>::lowest();
            for (const auto& nodeId : track.cardNodeIds)
            {
                const auto* card = journeyModel_.FindCard(nodeId);
                if (!card) continue;
                const XMFLOAT4 bounds = JourneyCardScreenBounds(*card);
                minX = std::min(minX, bounds.x);
                minY = std::min(minY, bounds.y);
                maxX = std::max(maxX, bounds.x + bounds.z);
                maxY = std::max(maxY, bounds.y + bounds.w);
            }
            if (minX > maxX || minY > maxY)
                continue;
            auto& lane = *laneIt->second;
            const auto role = journeyModel_.TrackRole(track.index);
            const float laneX = translation.x + 18.0f;
            const float margin = std::min(3.0f, layout_->journeyCanvas.zoom * 5.0f);
            const float laneRight = translation.x + GraphWidth() - 18.0f;
            lane.SetBounds(XMFLOAT4(
                laneX,
                minY - margin,
                std::max(1.0f, laneRight - laneX),
                std::max(1.0f, maxY - minY + 2.0f * margin)));
            const bool closed = collapsedJourneyTracks_.count(track.index) != 0;
            const auto* first = model_->FindNode(track.cardNodeIds.front());
            const std::string title = closed && first ? Shorten(first->name, 25)
                : minX > laneX + 119 ? JourneyKeyFor(role).label : "";
            lane.SetPresentation(visibleLane++, track.mainTrack, track.detached, role, closed, title);
            lane.SetVisible(true);
            lane.Update(canvas, dt);
            lane.scissorRect = journeyClip;
        }
        for (const auto& card : journeyModel_.Cards())
        {
            const auto* node = JourneyNode(card.nodeId);
            const auto objectIt = journeyCardObjects_.find(card.nodeId);
            if (!node || objectIt == journeyCardObjects_.end())
                continue;
            if ((hideDetached_ && !card.reachableFromStart &&
                    !AutomaticOverlay(*node)) ||
                collapsedJourneyTracks_.find(card.trackIndex) !=
                    collapsedJourneyTracks_.end())
            {
                objectIt->second->SetVisible(false);
                continue;
            }
            bool hasError = false;
            bool hasWarning = !card.reachableFromStart &&
                !AutomaticOverlay(*node);
            hasError = brokenScreens_.count(node->id) != 0 ||
                (StoryFlowJourneyTimeline::IsLibraryKey(node->id) && node->screenPathHint.empty());
            hasWarning = hasWarning || deadEnds_.count(node->id) != 0;
            for (const auto& diagnostic : model_->Diagnostics())
            {
                if (diagnostic.nodeId != node->id)
                    continue;
                if (diagnostic.severity == bridge::StoryFlowDiagnosticSeverity::Error)
                    hasError = true;
                else if (diagnostic.severity == bridge::StoryFlowDiagnosticSeverity::Warning)
                    hasWarning = true;
            }
            wi::Resource thumbnail;
            const auto thumbnailIt = journeyThumbnailResources_.find(node->id);
            if (thumbnailIt != journeyThumbnailResources_.end())
                thumbnail = thumbnailIt->second;
            auto& object = *objectIt->second;
            const auto bounds = JourneyCardScreenBounds(card);
            object.SetBounds(bounds);
            const wi::graphics::Texture* preview = nullptr;
            if (card.trackIndex == 0 && node->kind == bridge::FlowNodeKind::Screen && session_ &&
                (node->id == selectedNodeId_ ||
                    (bounds.x < journeyClip.right && bounds.x + bounds.z > journeyClip.left &&
                     bounds.y < journeyClip.bottom && bounds.y + bounds.w > journeyClip.top)))
            {
                screenPreviews_.Request(projectRoot_, session_->ProjectId(),
                    node->screenDocumentId, node->screenPathHint);
                preview = screenPreviews_.Find(node->screenDocumentId);
            }
            object.SetPresentation(
                node->kind,
                card.sequenceIndex,
                node->name,
                node->id == selectedNodeId_,
                hasError,
                hasWarning,
                card.trackIndex == 0,
                card.trackIndex == 0 && node->kind == bridge::FlowNodeKind::Level && !projectRoot_.empty(),
                std::move(thumbnail), preview);
            object.SetVisible(true);
            object.Update(canvas, dt);
            object.scissorRect = journeyClip;
        }
        screenPreviews_.EndUpdate();
    }

    void RenegadeStoryFlowWorkspace::ChooseJourneyArtwork(
        const bridge::StableId& nodeId)
    {
        const auto* node = model_ ? model_->FindNode(nodeId) : nullptr;
        const auto* card = journeyModel_.FindCard(nodeId);
        if (!node || !card || card->trackIndex != 0 || node->kind != bridge::FlowNodeKind::Level)
        {
            SetStatus("Select a level to add artwork.");
            return;
        }
        if (projectRoot_.empty() || !session_ || !session_->IsLoaded())
        {
            SetStatus("Open a project to add artwork.");
            return;
        }
        SelectNode(nodeId);
        previousClickedNodeId_.clear();
        secondsSincePreviousNodeClick_ = 1000.0f;
        const std::string expectedRoot = projectRoot_;
        const bridge::StableId expectedFlowId =
            session_->Document().envelope.documentId;
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Choose Main Journey artwork";
        params.extensions = {"jpg", "jpeg", "png", "bmp", "tga"};
        wi::helper::FileDialog(
            params,
            [this, nodeId, expectedRoot, expectedFlowId](
                const std::string& selectedPath)
            {
                if (selectedPath.empty()) return;
                if (!session_ || !session_->IsLoaded() || !model_ ||
                    projectRoot_ != expectedRoot ||
                    session_->Document().envelope.documentId != expectedFlowId ||
                    model_->FindNode(nodeId) == nullptr)
                {
                    SetStatus("Artwork cancelled because the project changed.");
                    return;
                }
                ImportJourneyArtwork(nodeId, selectedPath);
            });
    }

    void RenegadeStoryFlowWorkspace::ImportJourneyArtwork(
        const bridge::StableId& nodeId, const std::string& selectedPath)
    {
        const auto* card = journeyModel_.FindCard(nodeId);
        auto* slot = FindJourneyLayout(nodeId);
        const auto* node = model_ ? model_->FindNode(nodeId) : nullptr;
        if (!node || node->kind != bridge::FlowNodeKind::Level ||
            !card || !slot || card->trackIndex != 0 || selectedPath.empty()) return;
        // Reject an unreadable replacement before changing the managed file.
        const auto source = wi::resourcemanager::Load(selectedPath);
        if (!source.IsValid() || !source.GetTexture().IsValid())
        {
            SetStatus("Choose a valid image.");
            return;
        }
        const auto imported = journeyThumbnailService_.Import(projectRoot_, nodeId, selectedPath);
        if (!imported.succeeded)
        {
            SetStatus("Artwork import failed. " + imported.message);
            return;
        }
        slot->artworkHidden = false;
        const auto old = journeyThumbnailResources_.find(nodeId);
        if (old != journeyThumbnailResources_.end() && old->second.IsValid())
            old->second.SetOutdated();
        auto resource = wi::resourcemanager::Load(imported.resolvedPath);
        if (!resource.IsValid())
        {
            journeyThumbnailResources_.erase(nodeId);
            SetStatus("Artwork imported. Preview unavailable.");
        }
        else
        {
            journeyThumbnailResources_[nodeId] = std::move(resource);
            SetStatus("Main Journey artwork saved.");
        }
        NotifyLayoutChanged();
    }

    void RenegadeStoryFlowWorkspace::SetArtworkHidden(bool hidden)
    {
        const auto* card = journeyModel_.FindCard(selectedNodeId_);
        auto* slot = FindJourneyLayout(selectedNodeId_);
        const auto* node = model_ ? model_->FindNode(selectedNodeId_) : nullptr;
        if (!node || node->kind != bridge::FlowNodeKind::Level ||
            !slot || !card || card->trackIndex != 0) return;
        slot->artworkHidden = hidden;
        RefreshJourneyThumbnailResources();
        NotifyLayoutChanged();
        SetStatus(hidden ? "Artwork hidden." :
            (journeyThumbnailResources_.count(selectedNodeId_) ?
                "Artwork restored." : "Artwork unavailable. Choose another image."));
    }

    void RenegadeStoryFlowWorkspace::ArrangeJourney(StoryFlowJourneyTimeline::Change change)
    {
        const auto* node = JourneyNode(selectedNodeId_);
        if (!node || !layout_ || !journeyModel_.Arrange(*node, change, *layout_)) return;
        if (!RebuildJourneyProjection()) return;
        if (!journeyModel_.FindCard(selectedNodeId_)) SelectNode({});
        FitToContent();
        SetStatus("Journey updated. Routes unchanged.");
    }

    const bridge::StoryFlowNodeView* RenegadeStoryFlowWorkspace::JourneyNode(
        const bridge::StableId& id) const
    {
        if (!StoryFlowJourneyTimeline::IsLibraryKey(id))
            return model_ ? model_->FindNode(id) : nullptr;
        auto it = libraryViews_.find(id);
        return it == libraryViews_.end() ? nullptr : &it->second;
    }

    void RenegadeStoryFlowWorkspace::SetJourneyLibrary(
        const std::vector<bridge::ScreenLibraryEntry>& screens)
    {
        libraryViews_.clear();
        for (const auto& screen : screens)
        {
            if (screen.documentId.empty() || !screen.available) continue;
            const auto key = StoryFlowJourneyTimeline::LibraryKey(screen.documentId);
            auto& item = libraryViews_[key];
            item.kind = bridge::FlowNodeKind::Screen;
            item.name = screen.name;
            item.id = key;
            item.screenDocumentId = screen.documentId;
            item.screenPathHint = screen.pathHint;
        }
        // A deleted document must still be removable from a saved timeline.
        if (!layout_) return;
        for (const auto& pin : layout_->journeyLibraryOrder)
        {
            const auto key = StoryFlowJourneyTimeline::LibraryKey(pin.first);
            if (libraryViews_.count(key)) continue;
            auto& missing = libraryViews_[key];
            missing.kind = bridge::FlowNodeKind::Screen;
            missing.name = "Missing screen";
            missing.id = key;
            missing.screenDocumentId = pin.first;
        }
    }

    bool RenegadeStoryFlowWorkspace::PinJourneyScreen(const bridge::ScreenLibraryEntry& entry)
    {
        if (!model_ || !layout_ || !entry.available || entry.documentId.empty()) return false;
        for (const auto& node : model_->Nodes())
            if (node.kind == bridge::FlowNodeKind::Screen && node.screenDocumentId == entry.documentId)
                return IncludeJourneyScreen(node.id);

        const auto id = StoryFlowJourneyTimeline::LibraryKey(entry.documentId);
        const auto* screen = JourneyNode(id);
        if (!screen) return false;
        SetActiveView(bridge::StoryFlowViewMode::Journey);
        if (!journeyModel_.FindCard(id))
        {
            if (!journeyModel_.Arrange(*screen, StoryFlowJourneyTimeline::Change::Include, *layout_) ||
                !RebuildJourneyProjection()) return false;
        }
        SelectNode(id);
        FitToContent();
        SetStatus("Screen shown in Main Journey.");
        return true;
    }

    bool RenegadeStoryFlowWorkspace::IncludeJourneyScreen(const bridge::StableId& nodeId)
    {
        const auto* node = model_ ? model_->FindNode(nodeId) : nullptr;
        const auto* card = journeyModel_.FindCard(nodeId);
        if (!layout_ || !card || !node || node->kind != bridge::FlowNodeKind::Screen) return false;
        SetActiveView(bridge::StoryFlowViewMode::Journey);
        SelectNode(nodeId);
        if (card->trackIndex != 0) ArrangeJourney(StoryFlowJourneyTimeline::Change::Include);
        else FitToContent();
        const auto* placed = journeyModel_.FindCard(nodeId);
        return placed && placed->trackIndex == 0;
    }
    void RenegadeStoryFlowWorkspace::RememberOrActivateNodeClick(
        const bridge::StoryFlowNodeView& node,
        const XMFLOAT4& pointer)
    {
        const float dx = pointer.x - previousClickPointer_.x;
        const float dy = pointer.y - previousClickPointer_.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        const bool activate = bridge::ShouldActivateStoryFlowNodeClick(
            node.kind,
            previousClickedNodeId_ == node.id,
            secondsSincePreviousNodeClick_,
            distance);
        previousClickedNodeId_ = node.id;
        previousClickPointer_ = XMFLOAT2(pointer.x, pointer.y);
        secondsSincePreviousNodeClick_ = activate ? 1000.0f : 0.0f;
        if (activate && nodeActivated_)
            nodeActivated_(node.id);
    }

    void RenegadeStoryFlowWorkspace::FitToContent()
    {
        panning_ = false;
        nodeDragging_ = false;
        draggedNodeId_.clear();
        hideDetached_ = false;
        collapsedJourneyTracks_.clear();
        if (!model_ || !layout_) return;
        float minX = std::numeric_limits<float>::max();
        float minY = std::numeric_limits<float>::max();
        float maxX = std::numeric_limits<float>::lowest();
        float maxY = std::numeric_limits<float>::lowest();
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            minX = minY = 0;
            for (const auto& card : journeyModel_.Cards())
            {
                const auto box = JourneyCardCanvasBounds(card);
                minX = std::min(minX, box.x);
                minY = std::min(minY, box.y);
                maxX = std::max(maxX, box.x + box.z);
                maxY = std::max(maxY, box.y + box.w);
            }
        }
        else
        {
            for (const auto& node : layout_->nodes)
            {
                if (!model_->FindNode(node.nodeId)) continue;
                minX = std::min(minX, node.x); minY = std::min(minY, node.y);
                maxX = std::max(maxX, node.x + NodeWidth);
                maxY = std::max(maxY, node.y + NodeHeight);
            }
        }
        if (minX > maxX || minY > maxY) return;
        const bool journey = layout_->activeView == bridge::StoryFlowViewMode::Journey;
        const auto shell = ComputeJourneyShellLayout(width_ + translation.x, height_);
        const float reserve = journey ? shell.storyOverview.height + 20.f : 0.f;
        const auto fitted = FitOverview(minX, minY, maxX, maxY,
            GraphWidth(), height_ - HeaderHeight - reserve, journey ? 26.f : 2 * Padding, MaxZoom);
        auto& activeCanvas = ActiveCanvas();
        activeCanvas.zoom = fitted.zoom;
        activeCanvas.panX = fitted.panX - Padding;
        activeCanvas.panY = fitted.panY - Padding;
        NotifyLayoutChanged();
    }

    void RenegadeStoryFlowWorkspace::AdjustJourneyZoom(const float factor)
    {
        if (!layout_ || layout_->activeView != bridge::StoryFlowViewMode::Journey ||
            factor <= 0.0f) return;
        auto& canvas = layout_->journeyCanvas;
        const float oldZoom = std::clamp(canvas.zoom, MinZoom, MaxZoom);
        const float newZoom = std::clamp(oldZoom * factor, MinZoom, MaxZoom);
        if (std::abs(newZoom - oldZoom) < 0.0001f) return;
        const float viewportCenterX = GraphWidth() * 0.5f;
        const float viewportCenterY = (height_ - HeaderHeight) * 0.5f;
        const float canvasCenterX =
            (viewportCenterX - Padding - canvas.panX) / oldZoom;
        const float canvasCenterY =
            (viewportCenterY - Padding - canvas.panY) / oldZoom;
        canvas.zoom = newZoom;
        canvas.panX = viewportCenterX - Padding - canvasCenterX * newZoom;
        canvas.panY = viewportCenterY - Padding - canvasCenterY * newZoom;
        NotifyLayoutChanged();
        SetStatus("JOURNEY ZOOM // " +
            std::to_string(static_cast<int>(std::round(newZoom * 100.0f))) + "%");
    }

    void RenegadeStoryFlowWorkspace::SetJourneyZoom(const float zoom)
    {
        if (!layout_ || layout_->activeView != bridge::StoryFlowViewMode::Journey)
            return;
        const float current = std::clamp(
            layout_->journeyCanvas.zoom, MinZoom, MaxZoom);
        const float target = std::clamp(zoom, MinZoom, MaxZoom);
        if (std::abs(target - current) < 0.0001f) return;
        AdjustJourneyZoom(target / current);
    }

    void RenegadeStoryFlowWorkspace::SaveJourney()
    {
        SaveFlow();
    }

    void RenegadeStoryFlowWorkspace::ValidateRuntimeReadiness()
    {
        RefreshRuntimeValidation();
        SetStatus(runtimeValidationReady_
            ? "VALIDATION // RUNTIME READY"
            : "VALIDATION FAILED // " + runtimeValidationMessage_);
    }

    void RenegadeStoryFlowWorkspace::AddJourneyTerminal(
        const bridge::FlowNodeKind kind)
    {
        switch (kind)
        {
        case bridge::FlowNodeKind::CompleteGame:
            AddTerminalNode(kind, "Complete Game");
            break;
        case bridge::FlowNodeKind::ReturnToMainMenu:
            AddTerminalNode(kind, "Return To Main Menu");
            break;
        case bridge::FlowNodeKind::Quit:
            AddTerminalNode(kind, "Quit");
            break;
        default:
            SetStatus("ADD TERMINAL REJECTED // INVALID TERMINAL KIND");
            break;
        }
    }

    void RenegadeStoryFlowWorkspace::ToggleJourneyFilter()
    {
        hideDetached_ = !hideDetached_;
        SetStatus(hideDetached_
            ? "FILTER // DETACHED JOURNEYS HIDDEN"
            : "FILTER // ALL JOURNEYS VISIBLE");
    }

    void RenegadeStoryFlowWorkspace::UndoJourney()
    {
        UndoFlow();
    }

    void RenegadeStoryFlowWorkspace::RedoJourney()
    {
        RedoFlow();
    }

    void RenegadeStoryFlowWorkspace::CenterOnGameStart()
    {
        if (!model_ || !layout_) return;
        auto& activeCanvas = ActiveCanvas();
        float x = 0.0f;
        float y = 0.0f;
        float width = NodeWidth;
        float height = NodeHeight;
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            const auto* card = journeyModel_.FindCard(model_->GameStartNodeId());
            if (!card) return;
            const auto box = JourneyCardCanvasBounds(*card);
            x = box.x;
            y = box.y;
            width = box.z;
            height = box.w;
        }
        else
        {
            const auto* node = FindLayout(model_->GameStartNodeId());
            if (!node) return;
            x = node->x;
            y = node->y;
        }
        activeCanvas.panX = GraphWidth() * 0.5f - Padding -
            (x + width * 0.5f) * activeCanvas.zoom;
        activeCanvas.panY = (height_ - HeaderHeight) * 0.5f - Padding -
            (y + height * 0.5f) * activeCanvas.zoom;
        NotifyLayoutChanged();
    }

    void RenegadeStoryFlowWorkspace::PlaceNewNodeAtViewportCentre(
        const bridge::StableId& nodeId)
    {
        if (!layout_ || !model_ || !model_->FindNode(nodeId)) return;
        hideDetached_ = false;
        if (const auto* card = journeyModel_.FindCard(nodeId))
            collapsedJourneyTracks_.erase(card->trackIndex);
        SelectNode(nodeId);
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            if (const auto* card = journeyModel_.FindCard(nodeId); card && card->trackIndex == 0)
            {
                FitToContent();
                return;
            }
        }
        const auto bounds = NodeBounds(nodeId);
        const float zoom = ActiveCanvas().zoom;
        if (bounds.z <= 0 || bounds.w <= 0 || zoom <= 0) return;
        const auto delta = CentreNewCard(
            translation.x + GraphWidth() * 0.5f, translation.y + HeaderHeight + (height_ - HeaderHeight) * 0.5f,
            bounds.x, bounds.y, zoom, bounds.z / zoom, bounds.w / zoom);
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            if (auto* offset = FindJourneyLayout(nodeId))
            { offset->offsetX += delta.x; offset->offsetY += delta.y; }
        }
        NotifyLayoutChanged();
    }

    void RenegadeStoryFlowWorkspace::SelectAndFocusNode(
        const bridge::StableId& nodeId)
    {
        if (!model_ || !layout_ || !JourneyNode(nodeId)) return;
        hideDetached_ = false;
        if (const auto* card = journeyModel_.FindCard(nodeId))
            collapsedJourneyTracks_.erase(card->trackIndex);
        layout_->journeyCanvas.zoom = 1.0f;
        SelectNode(nodeId);
        const XMFLOAT4 bounds = NodeBounds(nodeId);
        if (bounds.z <= 0.0f || bounds.w <= 0.0f) return;
        auto& activeCanvas = ActiveCanvas();
        activeCanvas.panX += translation.x + GraphWidth() * 0.5f -
            (bounds.x + bounds.z * 0.5f);
        activeCanvas.panY += translation.y + HeaderHeight +
            (height_ - HeaderHeight) * 0.5f -
            (bounds.y + bounds.w * 0.5f);
        NotifyLayoutChanged();
        SetStatus("NODE SELECTED // VIEW CENTERED");
    }

    bool RenegadeStoryFlowWorkspace::FindAndFocusJourneyNode(
        const std::string& query)
    {
        if (!model_ || query.empty()) return false;
        std::string loweredQuery = query;
        std::transform(loweredQuery.begin(), loweredQuery.end(),
            loweredQuery.begin(), [](const unsigned char character)
            {
                return static_cast<char>(std::tolower(character));
            });
        for (const auto& card : journeyModel_.Cards())
        {
            const auto* candidate = JourneyNode(card.nodeId);
            if (!candidate) continue;
            const auto& node = *candidate;
            std::string loweredName = node.name;
            std::transform(loweredName.begin(), loweredName.end(),
                loweredName.begin(), [](const unsigned char character)
                {
                    return static_cast<char>(std::tolower(character));
                });
            if (loweredName.find(loweredQuery) == std::string::npos)
                continue;
            SelectAndFocusNode(node.id);
            SetStatus("SEARCH // " + node.name);
            return true;
        }
        SetStatus("SEARCH // NO JOURNEY DESTINATION MATCHED '" + query + "'");
        return false;
    }

    void RenegadeStoryFlowWorkspace::CreateAuthoringControls()
    {
        saveButton_.Create("Story Flow Save");
        saveButton_.SetText("SAVE");
        saveButton_.SetIcon("save");
        saveButton_.SetTooltip("Save — Transactionally save the authoritative Story Flow document.");
        saveButton_.OnClick([this](const wi::gui::EventArgs&) { SaveFlow(); });
        undoButton_.Create("Story Flow Undo");
        undoButton_.SetText("UNDO");
        undoButton_.SetIcon("undo");
        undoButton_.SetTooltip("Undo — Undo the previous Story Flow semantic edit.");
        undoButton_.OnClick([this](const wi::gui::EventArgs&) { UndoFlow(); });
        redoButton_.Create("Story Flow Redo");
        redoButton_.SetText("REDO");
        redoButton_.SetIcon("redo");
        redoButton_.SetTooltip("Redo — Redo the next Story Flow semantic edit.");
        redoButton_.OnClick([this](const wi::gui::EventArgs&) { RedoFlow(); });
        connectButton_.Create("Story Flow Connect");
        connectButton_.SetText("CONNECT");
        connectButton_.SetVisible(false);
        connectButton_.SetEnabled(false);
        levelHudCombo_.Create("Story Flow Level HUD Selection");
        levelHudCombo_.SetRenderTextSize(11);
        levelHudCombo_.SetTooltip("Level HUD: inherit the project default, hide HUD, or override with a project HUD.");
        levelHudCombo_.OnSelect([this](const wi::gui::EventArgs& args)
        { ApplyHudChoice(static_cast<std::size_t>(args.userdata)); });
        contextCycle_.Create("Select existing or new contextual HUD rule");
        contextCycle_.SetText("HUD EVENT RULE: NEW");
        contextCycle_.OnClick([this](const wi::gui::EventArgs&)
        {
            const auto* node=FindDocumentNode(selectedNodeId_);
            const auto count=node&&node->kind==bridge::FlowNodeKind::Level?
                node->hudContextRules.size():std::size_t{0};
            contextRuleIndex_=(contextRuleIndex_+1)%(count+1);
            RefreshHudContextRule();
        });
        contextEnter_.Create("Context HUD enter gameplay event");
        contextEnter_.SetDescription("ENTER EVENT  ");
        contextEnter_.SetCancelInputEnabled(false);
        contextExit_.Create("Context HUD exit gameplay event");
        contextExit_.SetDescription("EXIT EVENT  ");
        contextExit_.SetCancelInputEnabled(false);
        contextHudCombo_.Create("Context HUD project Screen");
        contextHudCombo_.SetRenderTextSize(11);
        contextHudCombo_.OnSelect([this](const wi::gui::EventArgs& args)
        {contextHudChoice_=static_cast<std::size_t>(args.userdata);});
        contextApply_.Create("Apply Level contextual HUD event rule");
        contextApply_.SetText("APPLY HUD RULE");
        contextApply_.OnClick([this](const wi::gui::EventArgs&){ApplyHudContextRule();});
        contextDelete_.Create("Remove Level contextual HUD event rule");
        contextDelete_.SetText("REMOVE RULE");
        contextDelete_.OnClick([this](const wi::gui::EventArgs&){RemoveHudContextRule();});
        nodeNameInput_.Create("Story Flow Node Name");
        nodeNameInput_.SetDescription("DISPLAY NAME  ");
        nodeNameInput_.SetPlaceholder("Destination name...");
        nodeNameInput_.SetRenderTextSize(12);
        nodeNameInput_.SetCancelInputEnabled(false);
        nodeNameInput_.SetClearOnEntry(true);
        nodeNameInput_.OnInputAccepted([this](const wi::gui::EventArgs&) { ApplySelectedNode(); });
        applyNodeButton_.Create("Story Flow Apply Node");
        applyNodeButton_.SetText("APPLY NAME");
        applyNodeButton_.SetRenderTextSize(11);
        applyNodeButton_.OnClick([this](const wi::gui::EventArgs&) { ApplySelectedNode(); });
        deleteNodeButton_.Create("Story Flow Delete Node");
        deleteNodeButton_.SetText("DELETE NODE");
        deleteNodeButton_.SetRenderTextSize(11);
        deleteNodeButton_.SetTooltip("Delete this Graph node and its connected routes as one semantic edit.");
        deleteNodeButton_.OnClick([this](const wi::gui::EventArgs&) { DeleteSelectedNode(); });
        openDestinationButton_.Create("Story Flow Open Selected Destination");
        openDestinationButton_.SetText("OPEN EDITOR");
        openDestinationButton_.SetRenderTextSize(11);
        openDestinationButton_.SetTooltip(
            "Open the selected governed Level or Screen editor.");
        openDestinationButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (nodeActivated_ && !selectedNodeId_.empty())
                nodeActivated_(selectedNodeId_);
        });
        using Change = StoryFlowJourneyTimeline::Change;
        const auto prepare = [](RenegadeButton& button, const char* text, const char* tip)
        {
            button.Create(text);
            button.SetText(text);
            button.SetRenderTextSize(11);
            button.SetTooltip(tip);
        };
        prepare(journeyMembership_, "Add to Main Journey", "Change where this card appears without changing game routes.");
        prepare(journeyEarlier_, "Earlier", "Move one place earlier in the story.");
        prepare(journeyLater_, "Later", "Move one place later in the story.");
        prepare(journeyArtwork_, "Add artwork", "Choose a screenshot or illustration for this card.");
        prepare(journeyVisibility_, "Remove", "Hide or restore this image. The project copy is kept.");
        journeyMembership_.OnClick([this](const wi::gui::EventArgs&)
        {
            const auto* card = journeyModel_.FindCard(selectedNodeId_);
            if (card) ArrangeJourney(card->trackIndex == 0 ? Change::Exclude : Change::Include);
        });
        journeyEarlier_.OnClick([this](const wi::gui::EventArgs&) { ArrangeJourney(Change::Earlier); });
        journeyLater_.OnClick([this](const wi::gui::EventArgs&) { ArrangeJourney(Change::Later); });
        journeyArtwork_.OnClick([this](const wi::gui::EventArgs&) { ChooseJourneyArtwork(selectedNodeId_); });
        journeyVisibility_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (const auto* slot = FindJourneyLayout(selectedNodeId_))
                SetArtworkHidden(!slot->artworkHidden);
        });
        addJourneyActionButton_.Create("Story Flow Add Journey Action");
        addJourneyActionButton_.SetText("+ ADD ACTION");
        addJourneyActionButton_.SetRenderTextSize(11);
        addJourneyActionButton_.SetTooltip(
            "Create a governed exit and configure its destination here in the Inspector.");
        addJourneyActionButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            pendingAddJourneyAction_ = true;
        });
        for (std::size_t index = 0;
            index < journeyExitDestinationCombos_.size(); ++index)
        {
            auto& combo = journeyExitDestinationCombos_[index];
            combo.Create("Story Flow Journey Exit Destination " +
                std::to_string(index + 1));
            combo.SetRenderTextSize(11);
            combo.SetTooltip(
                "Route this authored action directly to a governed Journey destination.");
            combo.OnSelect([this, index](const wi::gui::EventArgs& args)
            {
                pendingJourneyExitIndex_ = index;
                pendingJourneyDestinationIndex_ =
                    static_cast<std::size_t>(args.userdata);
            });
        }
        routeOutcomeInput_.Create("Story Flow Route Outcome");
        routeOutcomeInput_.SetDescription("OUTCOME  ");
        routeOutcomeInput_.SetPlaceholder("next / failed / new_game...");
        routeOutcomeInput_.SetRenderTextSize(11);
        routeOutcomeInput_.SetCancelInputEnabled(false);
        routeEntryInput_.Create("Story Flow Route Player Entry");
        routeEntryInput_.SetDescription("ENTRY  ");
        routeEntryInput_.SetPlaceholder("player_entry");
        routeEntryInput_.SetRenderTextSize(11);
        routeEntryInput_.SetCancelInputEnabled(false);
        routePriorityInput_.Create("Story Flow Route Priority");
        routePriorityInput_.SetDescription("PRIORITY  ");
        routePriorityInput_.SetPlaceholder("0");
        routePriorityInput_.SetRenderTextSize(11);
        routePriorityInput_.SetCancelInputEnabled(false);
        routePriorityInput_.OnInputAccepted([this](const wi::gui::EventArgs&) { ApplySelectedRoute(); });
        applyRouteButton_.Create("Story Flow Apply Route");
        applyRouteButton_.SetText("APPLY ROUTE");
        applyRouteButton_.SetRenderTextSize(11);
        applyRouteButton_.OnClick([this](const wi::gui::EventArgs&) { ApplySelectedRoute(); });
        reconnectRouteButton_.Create("Story Flow Reconnect Route");
        reconnectRouteButton_.SetText("RECONNECT");
        reconnectRouteButton_.SetVisible(false);
        reconnectRouteButton_.SetEnabled(false);
        deleteRouteButton_.Create("Story Flow Delete Route");
        deleteRouteButton_.SetText("DELETE ROUTE");
        deleteRouteButton_.SetRenderTextSize(11);
        deleteRouteButton_.OnClick([this](const wi::gui::EventArgs&) { DeleteSelectedRoute(); });
        addCompleteButton_.Create("Story Flow Add Complete Game");
        addCompleteButton_.SetText("+ COMPLETE");
        addCompleteButton_.SetRenderTextSize(11);
        addCompleteButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            AddTerminalNode(bridge::FlowNodeKind::CompleteGame, "Complete Game");
        });
        addReturnButton_.Create("Story Flow Add Return To Menu");
        addReturnButton_.SetText("+ RETURN MENU");
        addReturnButton_.SetRenderTextSize(11);
        addReturnButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            AddTerminalNode(bridge::FlowNodeKind::ReturnToMainMenu, "Return To Main Menu");
        });
        addQuitButton_.Create("Story Flow Add Quit");
        addQuitButton_.SetText("+ QUIT");
        addQuitButton_.SetRenderTextSize(11);
        addQuitButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            AddTerminalNode(bridge::FlowNodeKind::Quit, "Quit");
        });
        for (wi::gui::Widget* widget : {
            static_cast<wi::gui::Widget*>(&saveButton_),
            static_cast<wi::gui::Widget*>(&undoButton_),
            static_cast<wi::gui::Widget*>(&redoButton_),
            static_cast<wi::gui::Widget*>(&connectButton_),
            static_cast<wi::gui::Widget*>(&levelHudCombo_),
            static_cast<wi::gui::Widget*>(&contextCycle_),
            static_cast<wi::gui::Widget*>(&contextEnter_),
            static_cast<wi::gui::Widget*>(&contextExit_),
            static_cast<wi::gui::Widget*>(&contextHudCombo_),
            static_cast<wi::gui::Widget*>(&contextApply_),
            static_cast<wi::gui::Widget*>(&contextDelete_),
            static_cast<wi::gui::Widget*>(&nodeNameInput_),
            static_cast<wi::gui::Widget*>(&applyNodeButton_),
            static_cast<wi::gui::Widget*>(&deleteNodeButton_),
            static_cast<wi::gui::Widget*>(&openDestinationButton_),
                 static_cast<wi::gui::Widget*>(&journeyMembership_),
                 static_cast<wi::gui::Widget*>(&journeyEarlier_),
                 static_cast<wi::gui::Widget*>(&journeyLater_),
                 static_cast<wi::gui::Widget*>(&journeyArtwork_),
                 static_cast<wi::gui::Widget*>(&journeyVisibility_),
            static_cast<wi::gui::Widget*>(&addJourneyActionButton_),
            static_cast<wi::gui::Widget*>(&routeOutcomeInput_),
            static_cast<wi::gui::Widget*>(&routeEntryInput_),
            static_cast<wi::gui::Widget*>(&routePriorityInput_),
            static_cast<wi::gui::Widget*>(&applyRouteButton_),
            static_cast<wi::gui::Widget*>(&reconnectRouteButton_),
            static_cast<wi::gui::Widget*>(&deleteRouteButton_),
            static_cast<wi::gui::Widget*>(&addCompleteButton_),
            static_cast<wi::gui::Widget*>(&addReturnButton_),
            static_cast<wi::gui::Widget*>(&addQuitButton_)})
        {
            widget->SetShadowRadius(0.0f);
            widget->SetVisible(false);
        }
        for (auto& combo : journeyExitDestinationCombos_)
        {
            combo.SetShadowRadius(0.0f);
            combo.SetVisible(false);
        }
    }

    void RenegadeStoryFlowWorkspace::LayoutAuthoringControls()
    {
        const float top = translation.y + 10.0f;
        float x = translation.x + 220.0f;
        const auto headerButton = [&x, top](wi::gui::Widget& widget, const float width)
        {
            widget.SetPos(XMFLOAT2(x, top));
            widget.SetSize(XMFLOAT2(width, 32.0f));
            x += width + 5.0f;
        };
        headerButton(undoButton_, 32.0f);
        headerButton(redoButton_, 32.0f);
        headerButton(saveButton_, 32.0f);
        headerButton(connectButton_, 78.0f);
        const float inspectorX = translation.x + GraphWidth() + 14.0f;
        const float inspectorWidth = std::max(90.0f, width_ - GraphWidth() - 28.0f);
        const float fieldWidth = inspectorWidth;
        const float inspectorTop = translation.y + 108.0f;
        const float previewHeight = std::clamp(
            height_ * 0.16f, 100.0f, 150.0f);
        const float generalY =
            inspectorTop + 46.0f + previewHeight + 9.0f + 45.0f;
        const bool journeyView = layout_ &&
            layout_->activeView == bridge::StoryFlowViewMode::Journey;
        const float nodeY0 = journeyView
            ? generalY + 22.0f
            : translation.y + HeaderHeight + 26.0f;
        const float routeY0 = journeyView
            ? generalY + 22.0f
            : translation.y + HeaderHeight + 26.0f;
        levelHudCombo_.SetPos(XMFLOAT2(inspectorX, nodeY0 + 77.0f));
        levelHudCombo_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        contextCycle_.SetPos(XMFLOAT2(inspectorX,nodeY0+112.0f));
        contextCycle_.SetSize(XMFLOAT2(fieldWidth,27.0f));
        contextEnter_.SetPos(XMFLOAT2(inspectorX,nodeY0+145.0f));
        contextEnter_.SetSize(XMFLOAT2(fieldWidth,28.0f));
        contextExit_.SetPos(XMFLOAT2(inspectorX,nodeY0+179.0f));
        contextExit_.SetSize(XMFLOAT2(fieldWidth,28.0f));
        contextHudCombo_.SetPos(XMFLOAT2(inspectorX,nodeY0+213.0f));
        contextHudCombo_.SetSize(XMFLOAT2(fieldWidth,28.0f));
        contextApply_.SetPos(XMFLOAT2(inspectorX,nodeY0+246.0f));
        contextApply_.SetSize(XMFLOAT2(fieldWidth*0.52f-3,28.0f));
        contextDelete_.SetPos(XMFLOAT2(inspectorX+fieldWidth*0.52f+3,nodeY0+246.0f));
        contextDelete_.SetSize(XMFLOAT2(fieldWidth*0.48f-3,28.0f));
        nodeNameInput_.SetPos(XMFLOAT2(inspectorX, nodeY0));
        nodeNameInput_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        applyNodeButton_.SetPos(XMFLOAT2(inspectorX, nodeY0 + 38.0f));
        applyNodeButton_.SetSize(XMFLOAT2(fieldWidth * 0.52f - 3.0f, 28.0f));
        deleteNodeButton_.SetPos(XMFLOAT2(inspectorX + fieldWidth * 0.52f + 3.0f, nodeY0 + 38.0f));
        deleteNodeButton_.SetSize(XMFLOAT2(fieldWidth * 0.48f - 3.0f, 28.0f));
        openDestinationButton_.SetPos(XMFLOAT2(
            inspectorX, translation.y + height_ -
                (height_ >= 850.0f ? 167.0f : 55.0f)));
        openDestinationButton_.SetSize(XMFLOAT2(fieldWidth, 34.0f));
        constexpr float addActionWidth = 110.0f;
        addJourneyActionButton_.SetPos(XMFLOAT2(
            inspectorX + std::max(0.0f, fieldWidth - addActionWidth),
            generalY + 108.0f));
        addJourneyActionButton_.SetSize(XMFLOAT2(addActionWidth, 27.0f));
        const float exitDestinationX = inspectorX + 133.0f;
        const float exitDestinationWidth = std::max(80.0f,
            fieldWidth - 133.0f);
        const float exitsY = generalY + 120.0f;
        for (std::size_t index = 0;
            index < journeyExitDestinationCombos_.size(); ++index)
        {
            journeyExitDestinationCombos_[index].SetPos(XMFLOAT2(
                exitDestinationX,
                exitsY + 24.0f + static_cast<float>(index) * 31.0f));
            journeyExitDestinationCombos_[index].SetSize(XMFLOAT2(
                exitDestinationWidth, 27.0f));
        }
        routeOutcomeInput_.SetPos(XMFLOAT2(inspectorX, routeY0));
        routeOutcomeInput_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        routeEntryInput_.SetPos(XMFLOAT2(inspectorX, routeY0 + 38.0f));
        routeEntryInput_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        routePriorityInput_.SetPos(XMFLOAT2(inspectorX, routeY0 + 76.0f));
        routePriorityInput_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        applyRouteButton_.SetPos(XMFLOAT2(inspectorX, routeY0 + 114.0f));
        applyRouteButton_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        reconnectRouteButton_.SetPos(XMFLOAT2(inspectorX, routeY0 + 152.0f));
        reconnectRouteButton_.SetSize(XMFLOAT2(fieldWidth * 0.52f - 3.0f, 28.0f));
        deleteRouteButton_.SetPos(XMFLOAT2(inspectorX, routeY0 + 152.0f));
        deleteRouteButton_.SetSize(XMFLOAT2(fieldWidth, 28.0f));
        const float addY = translation.y + HeaderHeight + 236.0f;
        addCompleteButton_.SetPos(XMFLOAT2(inspectorX, addY));
        addCompleteButton_.SetSize(XMFLOAT2(fieldWidth, 27.0f));
        addReturnButton_.SetPos(XMFLOAT2(inspectorX, addY + 35.0f));
        addReturnButton_.SetSize(XMFLOAT2(fieldWidth, 27.0f));
        addQuitButton_.SetPos(XMFLOAT2(inspectorX, addY + 70.0f));
        addQuitButton_.SetSize(XMFLOAT2(fieldWidth, 27.0f));
    }

    void RenegadeStoryFlowWorkspace::UpdateAuthoringControls(
        const wi::Canvas& canvas,
        const float dt)
    {
        LayoutAuthoringControls();
        const bool loaded = session_ && model_ && layout_ &&
            session_->IsLoaded() && model_->IsLoaded();
        const bool graphMode = loaded &&
            layout_->activeView == bridge::StoryFlowViewMode::Graph;
        saveButton_.SetVisible(graphMode);
        undoButton_.SetVisible(graphMode);
        redoButton_.SetVisible(graphMode);
        connectButton_.SetVisible(false);
        connectButton_.SetEnabled(false);
        saveButton_.SetEnabled(graphMode && IsDirty());
        undoButton_.SetEnabled(graphMode && session_->CanUndo());
        redoButton_.SetEnabled(graphMode && session_->CanRedo());
        const auto* selectedNode = FindDocumentNode(selectedNodeId_);
        const auto* selectedRoute = FindDocumentRoute(selectedRouteId_);
        const bool nodeSelected = loaded && selectedNode != nullptr;
        levelHudCombo_.SetVisible(nodeSelected && selectedNode->kind == bridge::FlowNodeKind::Level && graphMode);
        levelHudCombo_.SetEnabled(levelHudCombo_.IsVisible());
        for(auto* control:{static_cast<wi::gui::Widget*>(&contextCycle_),
            static_cast<wi::gui::Widget*>(&contextEnter_),
            static_cast<wi::gui::Widget*>(&contextExit_),
            static_cast<wi::gui::Widget*>(&contextHudCombo_),
            static_cast<wi::gui::Widget*>(&contextApply_),
            static_cast<wi::gui::Widget*>(&contextDelete_)})
        {control->SetVisible(levelHudCombo_.IsVisible());control->SetEnabled(levelHudCombo_.IsVisible());}
        contextDelete_.SetEnabled(levelHudCombo_.IsVisible() &&
            contextRuleIndex_<selectedNode->hudContextRules.size());
        nodeNameInput_.SetVisible(nodeSelected);
        applyNodeButton_.SetVisible(nodeSelected && graphMode);
        deleteNodeButton_.SetVisible(nodeSelected && graphMode);
        deleteNodeButton_.SetEnabled(
            nodeSelected && graphMode &&
            selectedNode->kind != bridge::FlowNodeKind::GameStart);
        const bool libraryCard = loaded && StoryFlowJourneyTimeline::IsLibraryKey(selectedNodeId_);
        const bool activatableNode = libraryCard || (nodeSelected &&
            (selectedNode->kind == bridge::FlowNodeKind::Level ||
             selectedNode->kind == bridge::FlowNodeKind::Screen));
        openDestinationButton_.SetVisible(
            activatableNode && layout_->activeView == bridge::StoryFlowViewMode::Journey);
        openDestinationButton_.SetEnabled(
            activatableNode && layout_->activeView == bridge::StoryFlowViewMode::Journey);
        const bool journeyMode = loaded &&
            layout_->activeView == bridge::StoryFlowViewMode::Journey;
        const auto* selectedNodeView = journeyMode && model_
            ? JourneyNode(selectedNodeId_) : nullptr;
        const auto* story = selectedNodeView && StoryFlowJourneyTimeline::Eligible(*selectedNodeView)
            ? journeyModel_.FindCard(selectedNodeId_) : nullptr;
        const bool mainCard = story && story->trackIndex == 0;
        const auto* slot = mainCard ? FindJourneyLayout(selectedNodeId_) : nullptr;
        const bool hidden = slot && slot->artworkHidden;
        const bool hasArt = mainCard && journeyThumbnailResources_.count(selectedNodeId_) != 0;
        const bool canChoose = mainCard && selectedNodeView->kind == bridge::FlowNodeKind::Level &&
            !projectRoot_.empty();
        const float left = translation.x + GraphWidth() + 14;
        const float width = std::max(90.f, width_ - GraphWidth() - 28.f);
        const float row = translation.y + 163 + std::clamp(height_ * .16f, 100.f, 150.f);
        const auto place = [&](RenegadeButton& button, float x, float y, float span, bool visible)
        {
            button.SetVisible(visible);
            button.SetPos(XMFLOAT2(left + x, y));
            button.SetSize(XMFLOAT2(std::max(1.f, span), 26));
        };
        const float step = width * .28f;
        place(journeyEarlier_, 0, row, step - 4, mainCard);
        place(journeyLater_, step, row, step - 4, mainCard);
        journeyEarlier_.SetEnabled(mainCard && story->sequenceIndex > 0);
        journeyLater_.SetEnabled(mainCard && story->sequenceIndex + 1 <
            journeyModel_.Tracks().front().cardNodeIds.size());
        const float start = mainCard ? 2 * step : 0;
        place(journeyMembership_, start, row, width - start, story != nullptr);
        journeyMembership_.SetText(libraryCard ? "Remove card" : (mainCard ? "To branches" : "Add to Main Journey"));
        const float artWidth = hidden || hasArt ? width * .64f : width;
        place(journeyArtwork_, 0, row - 35, artWidth - (hidden || hasArt ? 4 : 0), canChoose);
        journeyArtwork_.SetText(hasArt ? "Replace artwork" : "Add artwork");
        place(journeyVisibility_, artWidth, row - 35, width - artWidth, canChoose && (hidden || hasArt));
        journeyVisibility_.SetText(hidden ? "Restore" : "Remove");
        const std::size_t inspectorExitCapacity = height_ < 800.0f
            ? std::size_t{3} : MaxJourneyInspectorExits;
        const std::size_t journeyExitCount = std::min<std::size_t>(
            selectedNodeView ? selectedNodeView->outgoingRouteIds.size() : 0,
            inspectorExitCapacity);
        addJourneyActionButton_.SetVisible(journeyMode && nodeSelected);
        addJourneyActionButton_.SetEnabled(
            journeyMode && journeyAddActionAvailable_);
        for (std::size_t index = 0;
            index < journeyExitDestinationCombos_.size(); ++index)
        {
            journeyExitDestinationCombos_[index].SetVisible(
                index < journeyExitCount);
            journeyExitDestinationCombos_[index].SetEnabled(
                index < journeyExitCount && journeyExitDestinationIds_.size() > 1);
        }
        const bool routeSelected = graphMode && selectedRoute != nullptr;
        routeOutcomeInput_.SetVisible(routeSelected);
        routeEntryInput_.SetVisible(routeSelected);
        routePriorityInput_.SetVisible(routeSelected);
        applyRouteButton_.SetVisible(routeSelected);
        reconnectRouteButton_.SetVisible(false);
        reconnectRouteButton_.SetEnabled(false);
        deleteRouteButton_.SetVisible(routeSelected);
        if (routeSelected)
        {
            const auto* destination = FindDocumentNode(selectedRoute->destinationNodeId);
            routeEntryInput_.SetEnabled(
                destination && destination->kind == bridge::FlowNodeKind::Level);
        }
        // The Level inspector dedicates its lower pane to contextual HUD
        // event authoring. Terminal-destination creation remains available
        // when another graph node (or an empty graph area) is selected.
        const bool editingLevelHudEvents=graphMode&&selectedNode&&
            selectedNode->kind==bridge::FlowNodeKind::Level;
        addCompleteButton_.SetVisible(graphMode&&!editingLevelHudEvents);
        addReturnButton_.SetVisible(graphMode&&!editingLevelHudEvents);
        addQuitButton_.SetVisible(graphMode&&!editingLevelHudEvents);
        for (wi::gui::Widget* widget : {
            static_cast<wi::gui::Widget*>(&saveButton_),
            static_cast<wi::gui::Widget*>(&undoButton_),
            static_cast<wi::gui::Widget*>(&redoButton_),
            static_cast<wi::gui::Widget*>(&connectButton_),
            static_cast<wi::gui::Widget*>(&levelHudCombo_),
            static_cast<wi::gui::Widget*>(&contextCycle_),
            static_cast<wi::gui::Widget*>(&contextEnter_),
            static_cast<wi::gui::Widget*>(&contextExit_),
            static_cast<wi::gui::Widget*>(&contextHudCombo_),
            static_cast<wi::gui::Widget*>(&contextApply_),
            static_cast<wi::gui::Widget*>(&contextDelete_),
            static_cast<wi::gui::Widget*>(&nodeNameInput_),
            static_cast<wi::gui::Widget*>(&applyNodeButton_),
            static_cast<wi::gui::Widget*>(&deleteNodeButton_),
            static_cast<wi::gui::Widget*>(&openDestinationButton_),
                 static_cast<wi::gui::Widget*>(&journeyMembership_),
                 static_cast<wi::gui::Widget*>(&journeyEarlier_),
                 static_cast<wi::gui::Widget*>(&journeyLater_),
                 static_cast<wi::gui::Widget*>(&journeyArtwork_),
                 static_cast<wi::gui::Widget*>(&journeyVisibility_),
            static_cast<wi::gui::Widget*>(&addJourneyActionButton_),
            static_cast<wi::gui::Widget*>(&routeOutcomeInput_),
            static_cast<wi::gui::Widget*>(&routeEntryInput_),
            static_cast<wi::gui::Widget*>(&routePriorityInput_),
            static_cast<wi::gui::Widget*>(&applyRouteButton_),
            static_cast<wi::gui::Widget*>(&reconnectRouteButton_),
            static_cast<wi::gui::Widget*>(&deleteRouteButton_),
            static_cast<wi::gui::Widget*>(&addCompleteButton_),
            static_cast<wi::gui::Widget*>(&addReturnButton_),
            static_cast<wi::gui::Widget*>(&addQuitButton_)})
        {
            if (widget->IsVisible()) widget->Update(canvas, dt);
        }
        for (auto& combo : journeyExitDestinationCombos_)
            if (combo.IsVisible()) combo.Update(canvas, dt);
        if (pendingAddJourneyAction_)
        {
            pendingAddJourneyAction_ = false;
            AddJourneyAction();
        }
        if (pendingJourneyExitIndex_ < MaxJourneyInspectorExits)
        {
            const std::size_t exitIndex = pendingJourneyExitIndex_;
            const std::size_t destinationIndex =
                pendingJourneyDestinationIndex_;
            pendingJourneyExitIndex_ = MaxJourneyInspectorExits;
            pendingJourneyDestinationIndex_ = 0;
            RewireJourneyExit(exitIndex, destinationIndex);
        }
    }

    void RenegadeStoryFlowWorkspace::RenderAuthoringControls(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        for (const wi::gui::Widget* widget : {
            static_cast<const wi::gui::Widget*>(&saveButton_),
            static_cast<const wi::gui::Widget*>(&undoButton_),
            static_cast<const wi::gui::Widget*>(&redoButton_),
            static_cast<const wi::gui::Widget*>(&connectButton_),
            static_cast<const wi::gui::Widget*>(&levelHudCombo_),
            static_cast<const wi::gui::Widget*>(&contextCycle_),
            static_cast<const wi::gui::Widget*>(&contextEnter_),
            static_cast<const wi::gui::Widget*>(&contextExit_),
            static_cast<const wi::gui::Widget*>(&contextHudCombo_),
            static_cast<const wi::gui::Widget*>(&contextApply_),
            static_cast<const wi::gui::Widget*>(&contextDelete_),
            static_cast<const wi::gui::Widget*>(&nodeNameInput_),
            static_cast<const wi::gui::Widget*>(&applyNodeButton_),
            static_cast<const wi::gui::Widget*>(&deleteNodeButton_),
            static_cast<const wi::gui::Widget*>(&openDestinationButton_),
                 static_cast<const wi::gui::Widget*>(&journeyMembership_),
                 static_cast<const wi::gui::Widget*>(&journeyEarlier_),
                 static_cast<const wi::gui::Widget*>(&journeyLater_),
                 static_cast<const wi::gui::Widget*>(&journeyArtwork_),
                 static_cast<const wi::gui::Widget*>(&journeyVisibility_),
            static_cast<const wi::gui::Widget*>(&addJourneyActionButton_),
            static_cast<const wi::gui::Widget*>(&routeOutcomeInput_),
            static_cast<const wi::gui::Widget*>(&routeEntryInput_),
            static_cast<const wi::gui::Widget*>(&routePriorityInput_),
            static_cast<const wi::gui::Widget*>(&applyRouteButton_),
            static_cast<const wi::gui::Widget*>(&reconnectRouteButton_),
            static_cast<const wi::gui::Widget*>(&deleteRouteButton_),
            static_cast<const wi::gui::Widget*>(&addCompleteButton_),
            static_cast<const wi::gui::Widget*>(&addReturnButton_),
            static_cast<const wi::gui::Widget*>(&addQuitButton_)})
        {
            if (!widget->IsVisible()) continue;
            // TextInputField binds its own narrow scissor and the custom
            // RenegadeButton/ComboBox renderers intentionally do not. Restore
            // the workspace clip before every manually rendered control so a
            // preceding field can never clip Add Action or exit destinations.
            ApplyScissor(canvas, scissorRect, cmd);
            widget->Render(canvas, cmd);
        }
        for (auto combo = journeyExitDestinationCombos_.rbegin();
            combo != journeyExitDestinationCombos_.rend(); ++combo)
        {
            if (!combo->IsVisible()) continue;
            ApplyScissor(canvas, scissorRect, cmd);
            combo->Render(canvas, cmd);
        }
        ApplyScissor(canvas, scissorRect, cmd);
    }

    void RenegadeStoryFlowWorkspace::RefreshInspectorControls()
    {
        if (const auto* node = FindDocumentNode(selectedNodeId_))
            nodeNameInput_.SetValue(node->name);
        if (const auto* route = FindDocumentRoute(selectedRouteId_))
        {
            routeOutcomeInput_.SetValue(route->outcome);
            routeEntryInput_.SetValue(route->destinationEntry);
            routePriorityInput_.SetValue(std::to_string(route->priority));
        }
        RefreshJourneyExitControls();
        RefreshHudChoice();
        RefreshHudContextRule();
    }

    void RenegadeStoryFlowWorkspace::RefreshJourneyExitControls()
    {
        journeyAddActionAvailable_ = false;
        addJourneyActionButton_.SetText("+ ADD ACTION");
        addJourneyActionButton_.SetTooltip(
            "Create a governed exit and configure its destination here in the Inspector.");
        journeyExitDestinationIds_.clear();
        for (auto& routeId : journeyExitRouteIds_) routeId.clear();
        for (auto& combo : journeyExitDestinationCombos_)
        {
            combo.ClearItems();
            combo.SetSelectedWithoutCallback(-1);
        }
        if (!model_ || !model_->IsLoaded() || selectedNodeId_.empty()) return;
        for (const auto& destination : model_->Nodes())
        {
            if (destination.kind == bridge::FlowNodeKind::GameStart)
                continue;
            journeyExitDestinationIds_.push_back(destination.id);
        }
        const auto* source = model_->FindNode(selectedNodeId_);
        if (!source) return;
        const auto* sourceDocument = FindDocumentNode(selectedNodeId_);
        if (!sourceDocument) return;
        if (IsTerminalKind(sourceDocument->kind))
        {
            addJourneyActionButton_.SetText("TERMINAL");
            addJourneyActionButton_.SetTooltip(
                "Terminal destinations cannot own outgoing actions.");
        }
        else if (source->outgoingRouteIds.size() >= MaxJourneyInspectorExits)
        {
            addJourneyActionButton_.SetText("LIMIT REACHED");
            addJourneyActionButton_.SetTooltip(
                "This destination already uses the supported Inspector exit capacity.");
        }
        else if (sourceDocument->kind == bridge::FlowNodeKind::GameStart)
        {
            journeyAddActionAvailable_ = source->outgoingRouteIds.empty();
            if (!journeyAddActionAvailable_)
            {
                addJourneyActionButton_.SetText("ENTRY SET");
                addJourneyActionButton_.SetTooltip(
                    "Game Start already has its single governed entry route.");
            }
        }
        else if (sourceDocument->kind == bridge::FlowNodeKind::Screen)
        {
            std::vector<std::string> authoredOutcomes;
            std::string outcomeError;
            if (QueryScreenOutcomes(
                    sourceDocument->id, authoredOutcomes, outcomeError))
            {
                std::unordered_set<std::string> usedOutcomes;
                for (const auto& routeId : source->outgoingRouteIds)
                {
                    const auto* route = model_->FindRoute(routeId);
                    if (route) usedOutcomes.insert(route->outcome);
                }
                journeyAddActionAvailable_ = std::any_of(
                    authoredOutcomes.begin(), authoredOutcomes.end(),
                    [&](const std::string& outcome)
                    {
                        return usedOutcomes.find(outcome) ==
                            usedOutcomes.end();
                    });
                if (!journeyAddActionAvailable_)
                {
                    addJourneyActionButton_.SetText("NO ACTIONS");
                    addJourneyActionButton_.SetTooltip(
                        "Every authored Screen action is already routed.");
                }
            }
            else
            {
                addJourneyActionButton_.SetText("UNAVAILABLE");
                addJourneyActionButton_.SetTooltip(
                    outcomeError.empty()
                        ? "Screen actions could not be resolved."
                        : outcomeError);
            }
        }
        else
        {
            journeyAddActionAvailable_ = true;
        }
        const std::size_t exitCount = std::min<std::size_t>(
            source->outgoingRouteIds.size(), MaxJourneyInspectorExits);
        for (std::size_t exitIndex = 0; exitIndex < exitCount; ++exitIndex)
        {
            auto& combo = journeyExitDestinationCombos_[exitIndex];
            journeyExitRouteIds_[exitIndex] = source->outgoingRouteIds[exitIndex];
            const auto* route = model_->FindRoute(source->outgoingRouteIds[exitIndex]);
            int selectedDestination = -1;
            for (std::size_t destinationIndex = 0;
                destinationIndex < journeyExitDestinationIds_.size(); ++destinationIndex)
            {
                const auto* destination = model_->FindNode(
                    journeyExitDestinationIds_[destinationIndex]);
                if (!destination) continue;
                combo.AddItem(Shorten(destination->name, 24),
                    static_cast<std::uint64_t>(destinationIndex));
                if (route && destination->id == route->destinationNodeId)
                    selectedDestination = static_cast<int>(destinationIndex);
            }
            combo.SetSelectedWithoutCallback(selectedDestination);
        }
    }

    void RenegadeStoryFlowWorkspace::RefreshRuntimeValidation()
    {
        runtimeValidationReady_ = true;
        runtimeValidationMessage_ = "Runtime readiness checks passed.";
        if (!session_ || !session_->IsLoaded() || !model_ || !model_->IsLoaded())
        {
            runtimeValidationReady_ = false;
            runtimeValidationMessage_ = "No authoritative StoryFlow document is loaded.";
            return;
        }
        if (projectRoot_.empty())
        {
            runtimeValidationReady_ = false;
            runtimeValidationMessage_ = "Project root is unavailable for Runtime validation.";
            return;
        }

        // A missing exit can be intentional in a sandbox. Flag it for review
        // without changing runtime validity or creating an automatic route.
        deadEnds_.clear();
        brokenScreens_.clear();
        for (const auto& node : model_->Nodes())
            if (node.reachableFromStart && node.outgoingRouteIds.empty() &&
                !AutomaticOverlay(node) && !IsTerminalKind(node.kind))
                deadEnds_.emplace(node.id, node.name);

        bridge::StoryFlowRuntimeRoute runtimeRoute;
        std::string routeError;
        if (!bridge::ResolveStoryFlowRuntimeRoute(
                session_->Document(), runtimeRoute, routeError))
        {
            runtimeValidationReady_ = false;
            runtimeValidationMessage_ = routeError;
        }

        bridge::StoryFlowScreenReferenceService service;
        for (const auto& node : session_->Document().nodes)
        {
            if (node.kind != bridge::FlowNodeKind::Screen) continue;
            const auto audit = service.AuditScreenOutcomes(
                projectRoot_, session_->ProjectId(), session_->Document(), node.id);
            if (!audit.succeeded)
            {
                std::string reason = audit.message;
                if (!audit.unroutedButtonActionIds.empty())
                    reason = "Connect the button action '" + audit.unroutedButtonActionIds.front() + "' in Graph.";
                else if (!audit.invalidRouteOutcomes.empty())
                    reason = "This screen no longer has action '" + audit.invalidRouteOutcomes.front() + "'. Check its route.";
                if (runtimeValidationReady_) runtimeValidationMessage_ = node.name + " - " + reason;
                runtimeValidationReady_ = false;
                brokenScreens_.emplace(node.id, reason);
                deadEnds_.erase(node.id);
            }
            if(runtimeValidationReady_ && audit.localInventoryActionCount)runtimeValidationMessage_=audit.message;
        }
    }

    void RenegadeStoryFlowWorkspace::RewireJourneyExit(
        const std::size_t exitIndex,
        const std::size_t destinationIndex)
    {
        if (!session_ || exitIndex >= journeyExitRouteIds_.size() ||
            destinationIndex >= journeyExitDestinationIds_.size()) return;
        const bridge::StableId routeId = journeyExitRouteIds_[exitIndex];
        const auto* current = FindDocumentRoute(routeId);
        if (!current) return;
        bridge::FlowRoute replacement = *current;
        replacement.destinationNodeId =
            journeyExitDestinationIds_[destinationIndex];
        const auto* destination = FindDocumentNode(replacement.destinationNodeId);
        if (!destination || destination->kind != bridge::FlowNodeKind::Level)
            replacement.destinationEntry.clear();
        std::string error;
        if (!session_->UpdateRoute(routeId, std::move(replacement), error))
        {
            SetStatus("JOURNEY ROUTE REJECTED // " + error);
            RefreshJourneyExitControls();
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("JOURNEY EXIT ROUTED // UNSAVED FLOW CHANGE");
    }

    void RenegadeStoryFlowWorkspace::AddJourneyAction()
    {
        if (!session_ || !model_ || selectedNodeId_.empty()) return;
        const auto* source = FindDocumentNode(selectedNodeId_);
        const auto* sourceView = model_->FindNode(selectedNodeId_);
        if (!source || !sourceView || IsTerminalKind(source->kind))
        {
            SetStatus("ADD ACTION REJECTED // SELECT A NON-TERMINAL DESTINATION");
            return;
        }
        std::unordered_set<std::string> usedOutcomes;
        for (const auto& routeId : sourceView->outgoingRouteIds)
        {
            const auto* route = model_->FindRoute(routeId);
            if (route) usedOutcomes.insert(route->outcome);
        }
        std::string outcome;
        std::string error;
        if (source->kind == bridge::FlowNodeKind::Screen)
        {
            std::vector<std::string> authoredOutcomes;
            if (!QueryScreenOutcomes(source->id, authoredOutcomes, error))
            {
                SetStatus("ADD ACTION REJECTED // " + error);
                return;
            }
            const auto available = std::find_if(
                authoredOutcomes.begin(), authoredOutcomes.end(),
                [&](const std::string& candidate)
                {
                    return usedOutcomes.find(candidate) == usedOutcomes.end();
                });
            if (available == authoredOutcomes.end())
            {
                SetStatus("ADD ACTION REJECTED // ALL SCREEN ACTIONS ARE ALREADY ROUTED");
                return;
            }
            outcome = *available;
        }
        else if (source->kind == bridge::FlowNodeKind::GameStart)
        {
            outcome = bridge::GameStartOutcome;
            if (usedOutcomes.find(outcome) != usedOutcomes.end())
            {
                SetStatus("ADD ACTION REJECTED // GAME START ALREADY HAS ITS ENTRY ROUTE");
                return;
            }
        }
        else
        {
            outcome = "next";
            std::size_t branch = 2;
            while (usedOutcomes.find(outcome) != usedOutcomes.end())
                outcome = "branch_" + std::to_string(branch++);
        }
        const bridge::StoryFlowNodeView* destination = nullptr;
        for (const auto& candidate : model_->Nodes())
        {
            if (candidate.id == source->id ||
                candidate.kind == bridge::FlowNodeKind::GameStart)
                continue;
            if (!destination ||
                (candidate.presentationColumn > sourceView->presentationColumn &&
                 destination->presentationColumn <= sourceView->presentationColumn))
                destination = &candidate;
        }
        if (!destination)
        {
            SetStatus("ADD ACTION REJECTED // ADD ANOTHER DESTINATION FIRST");
            return;
        }
        bridge::FlowRoute route;
        route.sourceNodeId = source->id;
        route.outcome = std::move(outcome);
        route.destinationNodeId = destination->id;
        if (destination->kind == bridge::FlowNodeKind::Level)
            route.destinationEntry = "player_entry";
        bridge::StableId createdRouteId;
        if (!session_->AddRoute(std::move(route), createdRouteId, error))
        {
            SetStatus("ADD ACTION REJECTED // " + error);
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("JOURNEY ACTION ADDED // CHOOSE ITS DESTINATION");
    }

    bool RenegadeStoryFlowWorkspace::RefreshPresentationAfterSemanticChange()
    {
        if (!session_ || !model_ || !layout_ || !session_->IsLoaded()) return false;
        std::string error;
        if (!model_->Load(session_->Document(), session_->ProjectId(), error))
        {
            SetStatus("PRESENTATION ERROR // " + error);
            return false;
        }
        const bridge::StableId flowId = session_->Document().envelope.documentId;
        if (!bridge::ReconcileStoryFlowLayout(
                *model_, session_->ProjectId(), flowId, *layout_, error))
        {
            *layout_ = bridge::BuildDeterministicStoryFlowLayout(
                *model_, session_->ProjectId(), flowId);
            SetStatus("LAYOUT REBUILT // " + error);
        }
        if (!RebuildJourneyProjection()) return false;
        EnsureSelectionValid();
        RefreshInspectorControls();
        RefreshRuntimeValidation();
        NotifyLayoutChanged();
        if (semanticChanged_) semanticChanged_();
        return true;
    }

    void RenegadeStoryFlowWorkspace::SaveFlow()
    {
        if (!session_) return;
        // Save owns the live title draft as well as the committed Flow state.
        // Native controls may process this click before the Inspector loses focus.
        nodeNameInput_.CommitReplacement();
        std::string error;
        if (!session_->Save(error))
        {
            SetStatus("SAVE FAILED // " + error);
            return;
        }
        SetStatus("FLOW SAVED // TRANSACTION COMMITTED");
    }

    void RenegadeStoryFlowWorkspace::UndoFlow()
    {
        if (!session_) return;
        std::string error;
        if (!session_->Undo(error))
        {
            SetStatus("UNDO REFUSED // " + error);
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("FLOW UNDO // VALID STATE RESTORED");
    }

    void RenegadeStoryFlowWorkspace::RedoFlow()
    {
        if (!session_) return;
        std::string error;
        if (!session_->Redo(error))
        {
            SetStatus("REDO REFUSED // " + error);
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("FLOW REDO // VALID STATE RESTORED");
    }

    void RenegadeStoryFlowWorkspace::ApplySelectedNode()
    {
        if (!session_ || selectedNodeId_.empty()) return;
        std::string error;
        const std::string name = Trim(nodeNameInput_.GetCurrentInputValue());
        if (name.empty()) { RefreshInspectorControls(); return; }
        if (!session_->RenameNode(selectedNodeId_, name, error))
        {
            SetStatus("NODE EDIT REJECTED // " + error);
            RefreshInspectorControls();
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("NODE UPDATED // UNSAVED FLOW CHANGE");
    }

    void RenegadeStoryFlowWorkspace::DeleteSelectedNode()
    {
        if (!session_ || selectedNodeId_.empty()) return;
        const bridge::StableId deleting = selectedNodeId_;
        std::string error;
        if (!session_->DeleteNode(deleting, error))
        {
            SetStatus("DELETE REJECTED // " + error);
            return;
        }
        selectedNodeId_.clear();
        selectedRouteId_.clear();
        RefreshPresentationAfterSemanticChange();
        SetStatus("NODE + CONNECTED ROUTES DELETED // UNSAVED");
    }

    bool RenegadeStoryFlowWorkspace::QueryScreenOutcomes(
        const bridge::StableId& sourceNodeId,
        std::vector<std::string>& outcomes,
        std::string& error) const
    {
        outcomes.clear();
        const auto* source = FindDocumentNode(sourceNodeId);
        if (!source)
        {
            error = "route source no longer exists";
            return false;
        }
        if (source->kind != bridge::FlowNodeKind::Screen)
        {
            error.clear();
            return true;
        }
        if (!screenOutcomeQuery_)
        {
            error = "Screen outcome authority is unavailable";
            return false;
        }
        return screenOutcomeQuery_(sourceNodeId, outcomes, error);
    }

    bool RenegadeStoryFlowWorkspace::ValidateRouteOutcomeForSource(
        const bridge::StableId& sourceNodeId,
        const std::string& outcome,
        std::string& error) const
    {
        const auto* source = FindDocumentNode(sourceNodeId);
        if (!source)
        {
            error = "route source no longer exists";
            return false;
        }
        if (source->kind != bridge::FlowNodeKind::Screen)
        {
            error.clear();
            return true;
        }
        std::vector<std::string> outcomes;
        if (!QueryScreenOutcomes(sourceNodeId, outcomes, error)) return false;
        if (outcomes.empty())
        {
            error = "Screen has no authored actions";
            return false;
        }
        if (std::find(outcomes.begin(), outcomes.end(), outcome) == outcomes.end())
        {
            error = "'" + outcome + "' IS NOT AN AUTHORED SCREEN ACTION";
            return false;
        }
        error.clear();
        return true;
    }

    void RenegadeStoryFlowWorkspace::ApplySelectedRoute()
    {
        if (!session_ || selectedRouteId_.empty()) return;
        const auto* current = FindDocumentRoute(selectedRouteId_);
        if (!current) return;
        bridge::FlowRoute route = *current;
        route.outcome = Trim(routeOutcomeInput_.GetValue());
        route.destinationEntry = Trim(routeEntryInput_.GetValue());
        std::string error;
        if (!ValidateRouteOutcomeForSource(
                route.sourceNodeId, route.outcome, error))
        {
            SetStatus("ROUTE EDIT REJECTED // " + error);
            RefreshInspectorControls();
            return;
        }
        const std::string priorityText = Trim(routePriorityInput_.GetValue());
        try
        {
            std::size_t used = 0;
            route.priority = std::stoi(priorityText, &used);
            if (used != priorityText.size())
            {
                SetStatus("ROUTE EDIT REJECTED // PRIORITY MUST BE AN INTEGER");
                RefreshInspectorControls();
                return;
            }
        }
        catch (...)
        {
            SetStatus("ROUTE EDIT REJECTED // PRIORITY MUST BE AN INTEGER");
            RefreshInspectorControls();
            return;
        }
        if (!session_->UpdateRoute(selectedRouteId_, std::move(route), error))
        {
            SetStatus("ROUTE EDIT REJECTED // " + error);
            RefreshInspectorControls();
            return;
        }
        RefreshPresentationAfterSemanticChange();
        SetStatus("ROUTE UPDATED // UNSAVED FLOW CHANGE");
    }

    void RenegadeStoryFlowWorkspace::DeleteSelectedRoute()
    {
        if (!session_ || selectedRouteId_.empty()) return;
        const bridge::StableId deleting = selectedRouteId_;
        std::string error;
        if (!session_->DeleteRoute(deleting, error))
        {
            SetStatus("ROUTE DELETE REJECTED // " + error);
            return;
        }
        selectedRouteId_.clear();
        RefreshPresentationAfterSemanticChange();
        SetStatus("ROUTE DELETED // UNSAVED FLOW CHANGE");
    }

    void RenegadeStoryFlowWorkspace::AddTerminalNode(
        const bridge::FlowNodeKind kind,
        const char* defaultName)
    {
        if (!session_ || !layout_) return;
        XMFLOAT2 anchor(0.0f, 0.0f);
        bool hasAnchor = false;
        if (const auto* selectedLayout = FindLayout(selectedNodeId_))
        {
            anchor = XMFLOAT2(selectedLayout->x, selectedLayout->y);
            hasAnchor = true;
        }
        bridge::FlowNode node;
        node.kind = kind;
        node.name = defaultName;
        bridge::StableId createdId;
        std::string error;
        if (!session_->AddNode(std::move(node), createdId, error))
        {
            SetStatus("ADD NODE REJECTED // " + error);
            return;
        }
        RefreshPresentationAfterSemanticChange();
        if (auto* createdLayout = FindLayout(createdId))
        {
            if (hasAnchor)
            {
                createdLayout->x = anchor.x + 300.0f;
                createdLayout->y = anchor.y + 135.0f;
            }
            NotifyLayoutChanged();
        }
        SelectNode(createdId);
        SetStatus("TERMINAL DESTINATION ADDED // UNSAVED FLOW CHANGE");
    }

    void RenegadeStoryFlowWorkspace::BeginConnect()
    {
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        SetStatus("GRAPH ROUTES // DRAG FROM AN OUTPUT SOCKET");
    }

    void RenegadeStoryFlowWorkspace::BeginReconnect()
    {
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
        SetStatus("GRAPH REWIRE // DRAG THE EXISTING LINK ENDPOINT");
    }

    void RenegadeStoryFlowWorkspace::CommitConnectionTo(
        const bridge::StableId&)
    {
        connectionSourceNodeId_.clear();
        reconnectRouteId_.clear();
    }

    void RenegadeStoryFlowWorkspace::Update(const wi::Canvas& canvas, float dt)
    {
        Widget::Update(canvas, dt);
        secondsSincePreviousNodeClick_ = std::min(
            1000.0f, secondsSincePreviousNodeClick_ + std::max(0.0f, dt));
        pointerConsumed_ = false;
        UpdateAuthoringControls(canvas, dt);
        UpdateJourneyObjects(canvas, dt);
        if (!IsVisible() || !IsEnabled() || !model_ || !layout_) return;
        if (layout_->activeView != bridge::StoryFlowViewMode::Journey) return;
        const XMFLOAT4 pointer = wi::input::GetPointer();
        const float graphRight = translation.x + GraphWidth();
        const bool insideHeader =
            pointer.x >= translation.x && pointer.x < translation.x + scale.x &&
            pointer.y >= translation.y && pointer.y < translation.y + HeaderHeight;
        const bool insideInspector = pointer.x >= graphRight &&
            pointer.x < translation.x + scale.x &&
            pointer.y >= translation.y + HeaderHeight &&
            pointer.y < translation.y + scale.y;
        if (insideHeader)
        {
            pointerConsumed_ = true;
            return;
        }
        if (insideInspector)
        {
            pointerConsumed_ = true;
            return;
        }
        const bool inside = PointerInsideGraph(pointer);
        pointerConsumed_ = pointerConsumed_ || inside;
        if (inside && std::abs(pointer.z) > 0.001f)
        {
            const XMFLOAT2 before = ScreenToCanvas(pointer.x, pointer.y);
            auto& activeCanvas = ActiveCanvas();
            activeCanvas.zoom = std::clamp(
                activeCanvas.zoom * (pointer.z > 0 ? 1.1f : 1.0f / 1.1f),
                MinZoom,
                MaxZoom);
            const XMFLOAT2 after = CanvasToScreen(before.x, before.y);
            activeCanvas.panX += pointer.x - after.x;
            activeCanvas.panY += pointer.y - after.y;
            NotifyLayoutChanged();
        }
        if (inside && wi::input::Press(wi::input::MOUSE_BUTTON_LEFT))
        {
            for (const auto& card : journeyModel_.Cards())
            {
                const auto* node = model_->FindNode(card.nodeId);
                const auto objectIt = journeyCardObjects_.find(card.nodeId);
                if (!node || node->kind != bridge::FlowNodeKind::Level ||
                    objectIt == journeyCardObjects_.end() || !objectIt->second->IsVisible())
                    continue;
                const auto hit = objectIt->second->ThumbnailButtonBounds();
                if (card.trackIndex == 0 && hit.z > 0 && Contains(hit, pointer))
                {
                    ChooseJourneyArtwork(node->id);
                    return;
                }
            }
        }
        if (inside && wi::input::Press(wi::input::MOUSE_BUTTON_MIDDLE))
        {
            panning_ = true;
            panPointerAnchor_ = XMFLOAT2(pointer.x, pointer.y);
            panValueAnchor_ = XMFLOAT2(ActiveCanvas().panX, ActiveCanvas().panY);
        }
        if (panning_ && wi::input::Down(wi::input::MOUSE_BUTTON_MIDDLE))
        {
            ActiveCanvas().panX = panValueAnchor_.x + pointer.x - panPointerAnchor_.x;
            ActiveCanvas().panY = panValueAnchor_.y + pointer.y - panPointerAnchor_.y;
            NotifyLayoutChanged();
        }
        else if (panning_)
        {
            panning_ = false;
        }
        if (nodeDragging_ && wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))
        {
            const float zoom = std::max(0.001f, ActiveCanvas().zoom);
            if (auto* pos = FindJourneyLayout(draggedNodeId_))
            {
                pos->offsetX = nodeDragValueAnchor_.x +
                    (pointer.x - nodeDragPointerAnchor_.x) / zoom;
                pos->offsetY = nodeDragValueAnchor_.y +
                    (pointer.y - nodeDragPointerAnchor_.y) / zoom;
                NotifyLayoutChanged();
            }
        }
        else if (nodeDragging_)
        {
            nodeDragging_ = false;
            draggedNodeId_.clear();
        }
        if (!inside || !wi::input::Press(wi::input::MOUSE_BUTTON_LEFT)) return;
        for (const auto& track : journeyModel_.Tracks())
        {
            if (track.mainTrack) continue;
            const auto lane = journeyLaneObjects_.find(track.index);
            if (lane == journeyLaneObjects_.end() || !lane->second->IsVisible())
                continue;
            const XMFLOAT2 lanePos = lane->second->GetPos();
            const XMFLOAT2 laneSize = lane->second->GetSize();
            const XMFLOAT4 collapseBounds(
                lanePos.x + laneSize.x - 36.0f,
                lanePos.y,
                36.0f,
                laneSize.y);
            if (!Contains(collapseBounds, pointer)) continue;
            if (collapsedJourneyTracks_.erase(track.index) == 0)
                collapsedJourneyTracks_.insert(track.index);
            SetStatus(collapsedJourneyTracks_.find(track.index) !=
                    collapsedJourneyTracks_.end()
                ? "BRANCH LANE // COLLAPSED"
                : "BRANCH LANE // EXPANDED");
            return;
        }
        for (const auto& item : journeyModel_.Cards())
        {
            const auto* candidate = JourneyNode(item.nodeId);
            if (!candidate) continue;
            const auto& node = *candidate;
            const auto object = journeyCardObjects_.find(node.id);
            if (object == journeyCardObjects_.end() || !object->second->IsVisible()) continue;
            const XMFLOAT4 bounds = NodeBounds(node.id);
            if (bounds.z <= 0.0f || !Contains(bounds, pointer)) continue;
            SelectNode(node.id);
            RememberOrActivateNodeClick(node, pointer);
            if (secondsSincePreviousNodeClick_ >= 999.0f) return;
            if (const auto* card = journeyModel_.FindCard(node.id); card && card->trackIndex == 0)
                return;
            nodeDragging_ = true;
            draggedNodeId_ = node.id;
            nodeDragPointerAnchor_ = XMFLOAT2(pointer.x, pointer.y);
            const auto* pos = FindJourneyLayout(node.id);
            nodeDragValueAnchor_ = pos
                ? XMFLOAT2(pos->offsetX, pos->offsetY)
                : XMFLOAT2{};
            return;
        }
        SelectNode({});
    }

    void RenegadeStoryFlowWorkspace::Render(
        const wi::Canvas& canvas,
        wi::graphics::CommandList cmd) const
    {
        if (!IsVisible()) return;
        ApplyScissor(canvas, scissorRect, cmd);
        const float graphWidth = GraphWidth();
        const float graphRight = translation.x + graphWidth;
        const float inspectorWidth = std::max(0.0f, scale.x - graphWidth);
        Rect(translation.x, translation.y, graphWidth, scale.y, Surface, cmd);
        Rect(graphRight, translation.y, inspectorWidth, scale.y, Raised, cmd);
        Rect(translation.x, translation.y, scale.x, HeaderHeight, Raised, cmd);
        Rect(graphRight, translation.y + HeaderHeight, 1.0f, scale.y - HeaderHeight, Border, cmd);
        Label("STORY FLOW", translation.x + 18, translation.y + 13, 14, Text, cmd);
        if (!model_ || !layout_ || !session_)
        {
            ApplyScissor(canvas,scissorRect,cmd);
        RenderAuthoringControls(canvas, cmd);
            return;
        }
        const int zoomPercent = static_cast<int>(std::round(ActiveCanvas().zoom * 100.0f));
        const std::string dirty = session_->IsDirty() ? "DIRTY" : "SAVED";
        Label(
            dirty + " | " + std::to_string(model_->Nodes().size()) + " NODES | " +
                std::to_string(model_->Routes().size()) + " ROUTES | " +
                std::to_string(zoomPercent) + "%",
            translation.x + 112.0f,
            translation.y + 52.0f,
            10,
            session_->IsDirty() ? Accent : InspectorSecondary,
            cmd);
        // Graph is intentionally not rendered here. ImNodes is the sole Graph
        // renderer and is composed by RenegadeStoryFlowGraphLayer. Journey keeps
        // its native lane/card projection in this shared presentation workspace.
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey)
        {
            ApplyScissor(canvas, JourneyCanvasScissorRect(), cmd);
            const float branchHeaderY = CanvasToScreen(0.0f, JourneyBranchTrackTop).y;
            const float rowGap = (JourneyBranchTrackTop - JourneyTrackTop - JourneyCardHeight)
                * layout_->journeyCanvas.zoom;
            if (rowGap >= 21 && journeyModel_.Tracks().size() > 1)
                Label("BRANCHES", translation.x + 28, branchHeaderY - rowGap * .5f - 6, 11, Muted, cmd);
            for (const auto& track : journeyModel_.Tracks())
            {
                const auto laneIt = journeyLaneObjects_.find(track.index);
                if (laneIt != journeyLaneObjects_.end())
                    laneIt->second->Render(canvas, cmd);
            }
            const auto origin = CanvasToScreen(0, JourneyTrackTop);
            const float zoom = layout_->journeyCanvas.zoom;
            if (zoom * JourneyTrackTop >= 14)
                Label("MAIN JOURNEY", translation.x + 28, origin.y - std::min(26.f, 50 * zoom), 12, Text, cmd);
            if (!journeyModel_.Tracks().empty() && journeyModel_.Tracks().front().cardNodeIds.empty())
                Label("Select a level or screen below to add it to Main Journey.",
                    translation.x + 28, origin.y + 12, 12, Muted, cmd);
            for (const auto& card : journeyModel_.Cards())
            {
                if (card.trackIndex == 0 && card.sequenceIndex > 0 && zoom >= .4f)
                {
                    const auto box = JourneyCardScreenBounds(card);
                    Label(">", box.x - (JourneyColumnSpacing - JourneyCardWidth) * zoom * .5f - 4,
                        box.y + box.w * .5f - 8, 13, wi::Color(246, 141, 67, 255), cmd);
                }
                const auto objectIt = journeyCardObjects_.find(card.nodeId);
                if (objectIt != journeyCardObjects_.end())
                    objectIt->second->Render(canvas, cmd);
            }
            ApplyScissor(canvas, scissorRect, cmd);
            float mainTrackRight = 0.0f;
            float mainTrackCenterY = 0.0f;
            for (const auto& card : journeyModel_.Cards())
            {
                if (card.trackIndex != 0) continue;
                const XMFLOAT4 bounds = JourneyCardScreenBounds(card);
                mainTrackRight = std::max(mainTrackRight, bounds.x + bounds.z);
                mainTrackCenterY = bounds.y + bounds.w * 0.5f;
            }
            if (mainTrackRight > graphRight - 24.0f)
            {
                RoundedRect(graphRight - 38.0f, mainTrackCenterY - 20.0f,
                    26.0f, 40.0f, 5.0f, wi::Color(7, 14, 19, 235), cmd);
                Label(">", graphRight - 29.0f,
                    mainTrackCenterY - 7.0f, 10, Muted, cmd);
            }
            const auto shell = ComputeJourneyShellLayout(
                translation.x + width_, height_);
            const auto& overview = shell.storyOverview;
            RoundedRect(overview.x, overview.y, overview.width, overview.height,
                5.0f, wi::Color(8, 15, 20, 244), cmd);
            const float barLeft = overview.x + 18.0f;
            const float barWidth = std::max(1.0f, overview.width - 36.0f);
            const float barTop = overview.y + 30.0f;
            std::size_t maximumColumn = 1;
            for (const auto& card : journeyModel_.Cards())
                maximumColumn = std::max(maximumColumn, card.columnIndex + 1);
            for (const auto& track : journeyModel_.Tracks())
            {
                const auto role = journeyModel_.TrackRole(track.index);
                const float step = (overview.height - 39.0f) /
                    std::max(1.0f, static_cast<float>(journeyModel_.Tracks().size()));
                const float y = barTop + static_cast<float>(track.index) * step;
                for (const auto& nodeId : track.cardNodeIds)
                {
                    const auto* card = journeyModel_.FindCard(nodeId);
                    if (!card) continue;
                    const float x = barLeft + barWidth *
                        (static_cast<float>(card->columnIndex) /
                            static_cast<float>(maximumColumn));
                    const float w = std::max(5.0f,
                        barWidth / static_cast<float>(maximumColumn) - 2.0f);
                    Rect(x, y, w, std::min(6.f, step * .75f), JourneyRoleColor(role), cmd);
                }
            }
            const float visibleFraction = std::clamp(
                graphWidth /
                    std::max(graphWidth,
                        static_cast<float>(maximumColumn) * JourneyColumnSpacing *
                            layout_->journeyCanvas.zoom),
                0.12f, 1.0f);
            const float viewportX = barLeft + std::clamp(
                -layout_->journeyCanvas.panX /
                    std::max(1.0f,
                        static_cast<float>(maximumColumn) * JourneyColumnSpacing *
                            layout_->journeyCanvas.zoom),
                0.0f, 1.0f - visibleFraction) * barWidth;
            BorderedRect(viewportX, barTop - 3.0f,
                barWidth * visibleFraction,
                std::max(18.0f, overview.height - 39.0f),
                wi::Color(40, 92, 127, 28),
                wi::Color(103, 171, 219, 220), cmd);
        }
        const float inspectorX = graphRight + 14.0f;
        const auto* selectedView = JourneyNode(selectedNodeId_);
        const auto* selectedCard = journeyModel_.FindCard(selectedNodeId_);
        const bool previewingUI = layout_->activeView == bridge::StoryFlowViewMode::Journey &&
            selectedView && selectedView->kind == bridge::FlowNodeKind::Screen &&
            selectedCard && selectedCard->trackIndex == 0;
        const auto* screenImage = previewingUI ? screenPreviews_.Find(selectedView->screenDocumentId) : nullptr;
        const XMFLOAT4 screenBox(inspectorX, translation.y + 154.f,
            std::max(1.f, inspectorWidth - 28.f), std::clamp(height_ * .16f, 100.f, 150.f));
        const auto drawUI = [&]()
        {
            if (screenImage && screenImage->IsValid())
            {
                Label("Hover to enlarge", screenBox.x + screenBox.z - 94, screenBox.y - 24,
                    10, InspectorSecondary, cmd);
                RenegadeStoryFlowJourneyCard::DrawScreenPreview(*screenImage, screenBox, cmd);
            }
            else
                Label(screenImage ? "Screen preview unavailable" : "Loading screen preview",
                    screenBox.x + 12, screenBox.y + 12, 12, InspectorSecondary, cmd);
        };
        if (layout_->activeView == bridge::StoryFlowViewMode::Journey &&
            selectedView && StoryFlowJourneyTimeline::IsLibraryKey(selectedNodeId_))
        {
            const float top = translation.y + 108.f;
            const float h = std::clamp(height_ * .16f, 100.f, 150.f);
            Label(Shorten(selectedView->name, 32), inspectorX, top, 14, Text, cmd);
            Label("LIBRARY SCREEN", inspectorX, top + 22, 10, InspectorSecondary, cmd);
            drawUI();
            Label("This card shows a screen from the library.", inspectorX,
                top + h + 107, 11, InspectorSecondary, cmd);
            Label("Removing it keeps the screen file.", inspectorX,
                top + h + 125, 11, InspectorSecondary, cmd);
        }
        else if (const auto* node = FindDocumentNode(selectedNodeId_))
        {
            if (layout_->activeView == bridge::StoryFlowViewMode::Graph)
            {
                Label(Shorten(node->name, 22), inspectorX, translation.y + 113, 14, Text, cmd);
                Label(KindLabel(node->kind), inspectorX, translation.y + 137, 10,
                    node->kind == bridge::FlowNodeKind::GameStart ? Accent : InspectorSecondary, cmd);
                Label("ID  " + Shorten(node->id, 32), inspectorX, translation.y + 159, 10, InspectorSecondary, cmd);
                if (node->kind == bridge::FlowNodeKind::Level || node->kind == bridge::FlowNodeKind::Screen)
                {
                    const auto& path = node->kind == bridge::FlowNodeKind::Level ? node->scenePathHint : node->screenPathHint;
                    Label(Shorten(path, 38), inspectorX, translation.y + 179, 10, InspectorSecondary, cmd);
                }
                if (node->kind != bridge::FlowNodeKind::Level)
                {
                    const auto* view = model_->FindNode(node->id);
                    const auto note = brokenScreens_.count(node->id) ? brokenScreens_.at(node->id) :
                        IsTerminalKind(node->kind) ? DestinationHint(*node) :
                        node->kind == bridge::FlowNodeKind::GameStart ?
                            "Drag the orange Start output to the first screen or level players should see." :
                        view && AutomaticOverlay(*view) ? DestinationHint(*node) :
                            "Drag a button output onto empty space to choose where it leads. Zoom in to read the button names.";
                    float lineY = translation.y + HeaderHeight + 119;
                    for (const auto& line : WrapInspectorText(note, InspectorWrapCharacterLimit(inspectorWidth - 38, 12)))
                    {
                        if (lineY > translation.y + HeaderHeight + 180) break;
                        Label(line, inspectorX, lineY, 12, InspectorSecondary, cmd);
                        lineY += 17;
                    }
                }
            }
            else
            {
                const float inspectorTop = translation.y + 108.0f;
                Label(Shorten(node->name, 34), inspectorX,
                    inspectorTop, 14, Text, cmd);
                Label(KindLabel(node->kind), inspectorX,
                    inspectorTop + 22.0f, 10, InspectorSecondary, cmd);
                const float previewY = inspectorTop + 46.0f;
                const float previewHeight = std::clamp(
                    height_ * 0.16f, 100.0f, 150.0f);
                const auto* storyCard = journeyModel_.FindCard(node->id);
                const bool onTimeline = storyCard && storyCard->trackIndex == 0;
                const bool showScreen = onTimeline && node->kind == bridge::FlowNodeKind::Screen;
                const float mediaHeight = previewHeight - (onTimeline && !showScreen ? 31.f : 0.f);
                RoundedRect(inspectorX, previewY,
                    std::max(1.0f, width_ - GraphWidth() - 28.0f),
                    mediaHeight, 5.0f, wi::Color(38, 39, 45, 255), cmd);
                const auto preview = journeyThumbnailResources_.find(node->id);
                if (showScreen)
                    drawUI();
                else if (preview != journeyThumbnailResources_.end())
                {
                    DrawResourceCover(preview->second,
                        XMFLOAT4(inspectorX, previewY,
                            std::max(1.0f, width_ - GraphWidth() - 28.0f),
                            mediaHeight), cmd);
                }
                else if (onTimeline && !brokenScreens_.count(node->id) && !deadEnds_.count(node->id))
                {
                    Label("MAIN JOURNEY", inspectorX + 12, previewY + 10, 11, Text, cmd);
                    Label("Add a screenshot or illustration.", inspectorX + 12, previewY + 31,
                        12, InspectorSecondary, cmd);
                }
                else
                {
                    const float hintWidth = std::max(1.f, inspectorWidth - 54.f);
                    Label("HOW IT WORKS", inspectorX + 12, previewY + 10, 11, wi::Color(255, 154, 78, 255), cmd);
                    float lineY = previewY + 31;
                    const auto* current = model_->FindNode(node->id);
                    auto help = DestinationHint(*node);
                    if (brokenScreens_.count(node->id))
                        help = brokenScreens_.at(node->id);
                    else if (current && !current->reachableFromStart && !AutomaticOverlay(*current))
                        help = "Unreachable from Game Start. Connect an action to this destination in Graph.";
                    else if (deadEnds_.count(node->id))
                        help = "No outgoing route. If play should continue, connect an outcome in Graph or add an action below.";
                    for (const auto& line : WrapInspectorText(help, InspectorWrapCharacterLimit(hintWidth,12)))
                    {
                        if (lineY + 14 > previewY + mediaHeight) break;
                        Label(line, inspectorX + 12, lineY, 12, InspectorSecondary, cmd);
                        lineY += 16;
                    }
                }

                const float tabsY = previewY + previewHeight + 9.0f;
                Rect(inspectorX, tabsY + 27.0f,
                    std::max(1.0f, width_ - GraphWidth() - 28.0f),
                    1.0f, Border, cmd);
                if (const auto* view = model_->FindNode(node->id);
                    !view || !StoryFlowJourneyTimeline::Eligible(*view))
                {
                    Label("DESTINATION DETAILS", inspectorX + 4.0f, tabsY + 6.0f, 11, Text, cmd);
                    Rect(inspectorX + 4.0f, tabsY + 26.0f,
                        118.0f, 2.0f, wi::Color(246, 141, 67, 255), cmd);
                }
                const float generalY = tabsY + 45.0f;
                Label("GENERAL", inspectorX, generalY, 12, Text, cmd);
                Label("Type", inspectorX, generalY + 60.0f,
                    10, InspectorSecondary, cmd);
                Label(KindLabel(node->kind), inspectorX + 104.0f,
                    generalY + 60.0f, 10, Text, cmd);
                Label(node->kind == bridge::FlowNodeKind::Level
                        ? "Scene Document"
                        : (node->kind == bridge::FlowNodeKind::Screen
                            ? "Screen Document" : "Flow Destination"),
                    inspectorX, generalY + 84.0f,
                    10, InspectorSecondary, cmd);
                Label(Shorten(node->kind == bridge::FlowNodeKind::Level
                        ? node->scenePathHint : node->screenPathHint, 28),
                    inspectorX + 120.0f, generalY + 84.0f, 10, Text, cmd);
                const float exitsY = generalY + 120.0f;
                Label("ACTIONS / EXITS", inspectorX, exitsY, 12, Text, cmd);
                const auto* nodeView = model_->FindNode(node->id);
                const std::size_t inspectorExitCapacity = height_ < 800.0f
                    ? std::size_t{3} : MaxJourneyInspectorExits;
                const std::size_t count = std::min<std::size_t>(
                    nodeView ? nodeView->outgoingRouteIds.size() : 0,
                    inspectorExitCapacity);
                for (std::size_t i = 0; i < count; ++i)
                {
                    const auto* route = model_->FindRoute(
                        nodeView->outgoingRouteIds[i]);
                    const auto* destination = route
                        ? model_->FindNode(route->destinationNodeId) : nullptr;
                    if (!route) continue;
                    const float y = exitsY + 24.0f +
                        static_cast<float>(i) * 31.0f;
                    const JourneyBranchRole role = JourneyRoleForOutcome(
                        route->outcome, false);
                    RoundedRect(inspectorX + 2.0f, y + 7.0f,
                        8.0f, 8.0f, 4.0f, JourneyRoleColor(role), cmd);
                    Label(route->outcome == bridge::GameStartOutcome ? "Start" : Shorten(route->outcome, 14),
                        inspectorX + 19.0f, y + 4.0f, 10, Text, cmd);
                    Label("->", inspectorX + 111.0f, y + 4.0f,
                        10, InspectorSecondary, cmd);
                    BorderedRect(inspectorX + 133.0f, y,
                        std::max(1.0f,
                            width_ - GraphWidth() - 161.0f), 27.0f,
                        Surface, Border, cmd);
                    Label(Shorten(destination ? destination->name
                            : route->destinationNodeId, 16),
                        inspectorX + 141.0f, y + 6.0f, 10, Text, cmd);
                }
                if (count == 0)
                {
                    const std::string emptyState = nodeView && AutomaticOverlay(*nodeView)
                        ? "Automatic overlay. No route needed."
                        : IsTerminalKind(node->kind)
                        ? "Terminal destination - no outgoing actions."
                        : (node->kind == bridge::FlowNodeKind::Screen &&
                            !journeyAddActionAvailable_)
                            ? "No unused authored Screen actions available."
                            : (node->kind == bridge::FlowNodeKind::GameStart &&
                                !journeyAddActionAvailable_)
                                ? "The project entry route is already configured."
                                : "No exits yet - use Add Action.";
                    Label(emptyState, inspectorX,
                        exitsY + 31.0f, 10, InspectorSecondary, cmd);
                }
            }
        }
        else if (layout_->activeView == bridge::StoryFlowViewMode::Graph)
        {
            if (const auto* route = FindDocumentRoute(selectedRouteId_))
            {
                Label("Route", inspectorX, translation.y + 113, 14, Text, cmd);
                Label("ID  " + Shorten(route->id, 32), inspectorX,
                    translation.y + 143, 10, InspectorSecondary, cmd);
                Label("Conditions  " + std::to_string(route->conditions.size()), inspectorX,
                    translation.y + 164, 10, InspectorSecondary, cmd);
            }
            else
            {
                Label("SELECT A NODE OR ROUTE", inspectorX,
                    translation.y + HeaderHeight + 38.0f,
                    11, InspectorSecondary, cmd);
            }
        }
        else
        {
            Label("Select a card to see what it does", inspectorX,
                translation.y + 112.0f, 11, InspectorSecondary, cmd);
        }
        const auto* inspectedGraphNode=FindDocumentNode(selectedNodeId_);
        const bool editingGraphHudEvents=
            layout_->activeView==bridge::StoryFlowViewMode::Graph&&
            inspectedGraphNode&&inspectedGraphNode->kind==bridge::FlowNodeKind::Level;
        if(editingGraphHudEvents)
        {
            Label("HUD EVENT RULES // LEVEL CONTEXT", inspectorX,
                translation.y+HeaderHeight+327.0f,11,Text,cmd);
            const auto brief=WrapInspectorText(ReadableStatus(statusMessage_),
                InspectorWrapCharacterLimit(
                    std::max(1.0f,width_-GraphWidth()-28.0f),10));
            for(std::size_t index=0;index<std::min<std::size_t>(brief.size(),3);++index)
                Label(brief[index],inspectorX,
                    translation.y+HeaderHeight+349.0f+index*16.0f,
                    10,InspectorSecondary,cmd);
        }
        if (layout_->activeView == bridge::StoryFlowViewMode::Graph && !editingGraphHudEvents)
        {
            Label("ADD AN ENDING", inspectorX,
                translation.y + HeaderHeight + 214.0f, 11, Text, cmd);
        }
        // The lower graph inspector is mutually exclusive: either Level
        // HUD rules or terminal/validation/status. Rendering both covered
        // input widgets and made the newly authored rules unusable.
        if(!editingGraphHudEvents)
        {
        const float inspectorContentWidth = std::max(
            1.0f, width_ - GraphWidth() - 28.0f);
        auto statusLines = WrapInspectorText(
            ReadableStatus(statusMessage_),
            InspectorWrapCharacterLimit(inspectorContentWidth, 10));
        const wi::Color statusColor =
            statusMessage_.find("FAILED") != std::string::npos ||
            statusMessage_.find("REJECTED") != std::string::npos ||
            statusMessage_.find("ERROR") != std::string::npos
                ? Error : InspectorSecondary;
        float validationY = layout_->activeView == bridge::StoryFlowViewMode::Journey
            ? translation.y + height_ -
                (height_ >= 850.0f ? 235.0f : 150.0f)
            : translation.y + HeaderHeight + 354.0f;
        const bool runtimeIssue = !runtimeValidationReady_;
        const std::size_t diagnosticCount =
            model_->Diagnostics().size() + deadEnds_.size() + std::max<std::size_t>(runtimeIssue ? 1u : 0u, brokenScreens_.size());
        const std::size_t validationWrapLimit =
            InspectorWrapCharacterLimit(inspectorContentWidth, 11);
        std::vector<std::pair<std::string, wi::Color>> validationLines;
        if (runtimeIssue)
        {
            for (auto& line : WrapInspectorText(
                    runtimeValidationMessage_, validationWrapLimit))
                validationLines.emplace_back(std::move(line), Error);
        }
        for (const auto& node : model_->Nodes())
        {
            if (!deadEnds_.count(node.id)) continue;
            validationLines.emplace_back(Shorten(node.name, 21) + " has no exit. Check in Graph.", Warning);
            if (validationLines.size() > 4) break;
        }
        if (!model_->Diagnostics().empty())
        {
            constexpr std::size_t modelCapacity = 2;
            const std::size_t count = std::min(
                modelCapacity, model_->Diagnostics().size());
            for (std::size_t i = 0; i < count; ++i)
            {
                if (i + 1 == modelCapacity &&
                    model_->Diagnostics().size() > modelCapacity)
                {
                    validationLines.emplace_back(
                        "+ " + std::to_string(
                            model_->Diagnostics().size() - i) +
                            " more issues",
                        Warning);
                    break;
                }
                const auto& diagnostic = model_->Diagnostics()[i];
                std::string message = diagnostic.message;
                if (diagnostic.code == "flow.unreachable_node")
                {
                    const auto* issueNode = model_->FindNode(diagnostic.nodeId);
                    message = "Unreachable from Game Start: " +
                        (issueNode ? issueNode->name : std::string("destination"));
                }
                const wi::Color color =
                    diagnostic.severity ==
                        bridge::StoryFlowDiagnosticSeverity::Error
                    ? Error : Warning;
                for (auto& line : WrapInspectorText(
                        message, validationWrapLimit))
                    validationLines.emplace_back(std::move(line), color);
            }
        }
        auto validDetailLines = WrapInspectorText(
            runtimeValidationMessage_.empty()
                ? "Runtime readiness and governed references resolve correctly."
                : runtimeValidationMessage_,
            InspectorWrapCharacterLimit(inspectorContentWidth, 10));
        const std::size_t messageLimit=height_>=850?4:3;
        if(validationLines.size()>messageLimit) {
            validationLines.resize(messageLimit);
            validationLines.back()={"More issues: use Validate / Output for details.",Warning};
        }
        if(validDetailLines.size()>3)validDetailLines.resize(3);
        if(statusLines.size()>2) {
            statusLines.resize(2);statusLines.back()="More details in Output.";
        }
        const float validationBlockHeight = diagnosticCount == 0
            ? 36.0f + static_cast<float>(validDetailLines.size()) * 17.0f
            : 20.0f + static_cast<float>(validationLines.size()) * 17.0f;
        constexpr float statusLineHeight = 17.0f;
        const auto messageLayout = ComputeInspectorMessageLayout(
            layout_->activeView == bridge::StoryFlowViewMode::Graph,
            validationY,
            validationBlockHeight,
            translation.y + scale.y,
            statusLines.size());
        validationY = messageLayout.validationY;
        const float statusY = messageLayout.statusY;
        const wi::graphics::Rect messageClip{
            int(inspectorX),int(validationY),int(translation.x+scale.x),int(translation.y+scale.y)};
        ApplyScissor(canvas,messageClip,cmd);
        Label(diagnosticCount == 0
                ? "VALIDATION"
                : "VALIDATION (" + std::to_string(diagnosticCount) +
                    (diagnosticCount == 1 ? " ISSUE)" : " ISSUES)"),
            inspectorX, validationY, 12, Text, cmd);
        if (diagnosticCount == 0)
        {
            RoundedRect(inspectorX, validationY + 20.0f,
                8.0f, 8.0f, 4.0f, wi::Color(113, 205, 111, 255), cmd);
            Label("Runtime Ready", inspectorX + 16.0f,
                validationY + 16.0f, 10,
                wi::Color(113, 205, 111, 255), cmd);
            for (std::size_t i = 0; i < validDetailLines.size(); ++i)
            {
                Label(validDetailLines[i], inspectorX,
                    validationY + 36.0f +
                        static_cast<float>(i) * 17.0f,
                    10, InspectorSecondary, cmd);
            }
        }
        else
        {
            float diagnosticY = validationY + 20.0f;
            for (const auto& line : validationLines)
            {
                Label(line.first, inspectorX, diagnosticY,
                    11, line.second, cmd);
                diagnosticY += 17.0f;
            }
        }
        Label("STATUS", inspectorX, statusY, 11, Text, cmd);
        for (std::size_t i = 0; i < statusLines.size(); ++i)
        {
            Label(statusLines[i], inspectorX,
                statusY + 17.0f + static_cast<float>(i) * statusLineHeight,
                10, statusColor, cmd);
        }
        }
        ApplyScissor(canvas,scissorRect,cmd);
        // Enlarge the same saved frame beside the Inspector without
        // activating the screen's controls or obscuring the hover target.
        if (IsEnabled() && screenImage && screenImage->IsValid() &&
            Contains(screenBox, wi::input::GetPointer()))
        {
            const auto& desc = screenImage->GetDesc();
            const float ratio = std::min({1.f, (graphWidth - 48.f) / desc.width,
                (height_ - HeaderHeight - 52.f) / desc.height});
            if (ratio > 0)
            {
                const float width = desc.width * ratio, height = desc.height * ratio;
                const float left = graphRight - width - 20;
                const float top = translation.y + HeaderHeight + 22.f;
                RoundedRect(left - 7, top - 7, width + 14, height + 14, 7.f, Border, cmd);
                RoundedRect(left - 6, top - 6, width + 12, height + 12, 6.f, Raised, cmd);
                RenegadeStoryFlowJourneyCard::DrawScreenPreview(*screenImage,
                    {left, top, width, height}, cmd);
            }
        }
        RenderAuthoringControls(canvas, cmd);
    }
}
