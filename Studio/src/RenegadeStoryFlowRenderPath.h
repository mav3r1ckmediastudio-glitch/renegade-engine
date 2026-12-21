#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <WickedEngine.h>

#include "RenegadeStoryFlowConditionEditor.h"
#include "RenegadeStoryFlowDestinationComposer.h"
#include "RenegadeStoryFlowGraphEditor.h"
#include "ScreenControlTour.h"
#include "RenegadeStoryFlowJourneyChrome.h"
#include "RenegadeStoryFlowWorkspace.h"
#include "StoryFlowGuiLayerPolicy.h"

namespace renegade::studio
{
    // Native wiGUI host for the ImNodes Graph canvas. Graph rendering and input
    // live in one stable GUI layer; the shared workspace never interprets Graph
    // canvas gestures underneath it.
    class RenegadeStoryFlowGraphLayer final : public wi::gui::Widget
    {
    public:
        void Create(RenegadeStoryFlowGraphEditor* editor)
        {
            editor_ = editor;
            SetName("Story Flow Graph canvas");
            SetShadowRadius(0.0f);
            SetVisible(false);
            SetEnabled(false);
        }

        void SetViewport(const XMFLOAT4& bounds)
        {
            bounds_ = bounds;
            SetPos(XMFLOAT2(bounds.x, bounds.y));
            SetSize(XMFLOAT2(
                std::max(1.0f, bounds.z),
                std::max(1.0f, bounds.w)));
        }

        [[nodiscard]] bool OwnsPointer() const noexcept
        {
            return IsVisible() && IsEnabled() && GetState() > wi::gui::IDLE;
        }

        void Update(const wi::Canvas& canvas, const float dt) override
        {
            wi::gui::Widget::Update(canvas, dt);
            if (!IsVisible() || !IsEnabled() || force_disable)
            {
                state = wi::gui::IDLE;
                return;
            }

            const XMFLOAT4 pointer = wi::input::GetPointer();
            const bool inside = pointer.x >= bounds_.x &&
                pointer.y >= bounds_.y &&
                pointer.x < bounds_.x + bounds_.z &&
                pointer.y < bounds_.y + bounds_.w;
            if (!inside)
            {
                state = wi::gui::IDLE;
                return;
            }

            const bool mouseDown =
                wi::input::Down(wi::input::MOUSE_BUTTON_LEFT) ||
                wi::input::Down(wi::input::MOUSE_BUTTON_RIGHT) ||
                wi::input::Down(wi::input::MOUSE_BUTTON_MIDDLE);
            state = mouseDown ? wi::gui::ACTIVE : wi::gui::FOCUS;
        }

        void Render(
            const wi::Canvas&,
            const wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible())
                return;

            wi::image::Params background(
                translation.x,
                translation.y,
                scale.x,
                scale.y,
                wi::Color(18, 18, 21, 255));
            background.blendFlag = wi::enums::BLENDMODE_OPAQUE;
            wi::image::Draw(nullptr, background, cmd);

            if (editor_)
            {
                editor_->Render(cmd);
                editor_->RenderOverview(cmd);
            }
        }

        const char* GetWidgetTypeName() const override
        {
            return "RenegadeStoryFlowGraphLayer";
        }

    private:
        RenegadeStoryFlowGraphEditor* editor_ = nullptr;
        XMFLOAT4 bounds_ = {};
    };

    // Story Flow is a first-class 2D RenderPath. Journey remains the native
    // card/reel presentation. Graph has exactly one canvas implementation:
    // ImNodes hosted by RenegadeStoryFlowGraphLayer. Lifecycle/header/search
    // controls are native wiGUI objects above both presentations.
    class RenegadeStoryFlowRenderPath final : public wi::RenderPath2D
    {
        enum class NativeCommand
        {
            None,
            Journey,
            Graph,
            Fit,
            Start,
            Find,
            DeleteSelection,
            Save,
            Undo,
            Redo,
            ZoomOut,
            ZoomIn,
            TestGame,
            BuildGame,
            Validate,
            Filter,
            AddCompleteTerminal,
            AddReturnTerminal,
            AddQuitTerminal,
        };

    public:
        ~RenegadeStoryFlowRenderPath() override
        {
            if (loaded_)
            {
                destinationComposer_.Detach(GetGUI());
                GetGUI().RemoveWidget(&addQuitTerminalButton_);
                GetGUI().RemoveWidget(&addReturnTerminalButton_);
                GetGUI().RemoveWidget(&addCompleteTerminalButton_);
                GetGUI().RemoveWidget(&libraryRefreshButton_);
            GetGUI().RemoveWidget(&screenLibraryCombo_);
            GetGUI().RemoveWidget(&saveFlowButton_);
                GetGUI().RemoveWidget(&deleteSelectionButton_);
                GetGUI().RemoveWidget(&findButton_);
                GetGUI().RemoveWidget(&findInput_);
                GetGUI().RemoveWidget(&startButton_);
                GetGUI().RemoveWidget(&fitButton_);
                GetGUI().RemoveWidget(&guideButton_);
                GetGUI().RemoveWidget(&graphViewButton_);
                GetGUI().RemoveWidget(&journeyViewButton_);
                GetGUI().RemoveWidget(&conditionEditor_);
                GetGUI().RemoveWidget(&journeyChrome_);
                GetGUI().RemoveWidget(&graphLayer_);
                GetGUI().RemoveWidget(&workspace_);
            }
        }

        void EnsureLoaded()
        {
            if (loaded_)
                return;

            workspace_.Create();
            workspace_.SetVisible(false);
            workspace_.SetEnabled(false);

            graphLayer_.Create(&graphEditor_);

            journeyChrome_.Create();
            journeyChrome_.SetVisible(false);
            journeyChrome_.SetEnabled(false);
            journeyChrome_.OnAction(
                [this](const RenegadeStoryFlowJourneyChrome::Action action)
                {
                    using Action = RenegadeStoryFlowJourneyChrome::Action;
                    switch (action)
                    {
                    case Action::StoryFlow:
                    case Action::Select:
                        pendingNativeCommand_ = NativeCommand::Journey;
                        break;
                    case Action::Arrange:
                        pendingNativeCommand_ = NativeCommand::Fit;
                        break;
                    case Action::Search:
                        searchOpen_ = !searchOpen_;
                        break;
                    case Action::Validate:
                        pendingNativeCommand_ = NativeCommand::Validate;
                        break;
                    case Action::Undo:
                        pendingNativeCommand_ = NativeCommand::Undo;
                        break;
                    case Action::Redo:
                        pendingNativeCommand_ = NativeCommand::Redo;
                        break;
                    case Action::ZoomOut:
                        pendingNativeCommand_ = NativeCommand::ZoomOut;
                        break;
                    case Action::ZoomIn:
                        pendingNativeCommand_ = NativeCommand::ZoomIn;
                        break;
                    case Action::TestPlay:
                        pendingNativeCommand_ = NativeCommand::TestGame;
                        break;
                    case Action::BuildGame:
                        pendingNativeCommand_ = NativeCommand::BuildGame;
                        break;
                    case Action::Fit:
                        pendingNativeCommand_ = NativeCommand::Fit;
                        break;
                    case Action::Start:
                        pendingNativeCommand_ = NativeCommand::Start;
                        break;
                    case Action::Filter:
                        if (workspace_.ActiveView() ==
                            bridge::StoryFlowViewMode::Graph)
                        {
                            workspace_.SetExternalStatus(
                                "FILTER UNAVAILABLE // JOURNEY VIEW ONLY");
                        }
                        else
                        {
                            pendingNativeCommand_ = NativeCommand::Filter;
                        }
                        break;
                    case Action::Hub:
                    case Action::Assets:
                    case Action::Variables:
                    case Action::ProjectSelector:
                    case Action::Settings:
                    case Action::MainMenu:
                        if (journeyShellAction_)
                            journeyShellAction_(action);
                        break;
                    case Action::Levels:
                        pendingNativeCommand_ = NativeCommand::Journey;
                        destinationComposer_.Toggle(
                            RenegadeStoryFlowDestinationComposer::Mode::Level);
                        workspace_.SetExternalStatus(
                            "ADD DESTINATION // LEVEL LIFECYCLE");
                        break;
                    case Action::Screens:
                        pendingNativeCommand_ = NativeCommand::Journey;
                        destinationComposer_.Toggle(
                            RenegadeStoryFlowDestinationComposer::Mode::Screen);
                        workspace_.SetExternalStatus(
                            "ADD DESTINATION // SCREEN LIFECYCLE");
                        break;
                    }
                });
            journeyChrome_.OnZoomRequested([this](const float zoom)
            {
                workspace_.SetJourneyZoom(zoom);
            });

            graphEditor_.onDropOutput = [this](const bridge::FlowRoute& intent)
            {
                if (!boundModel_ || workspace_.ActiveView() != bridge::StoryFlowViewMode::Graph) return;
                destinationComposer_.SetWorkspaceActive(true);
                destinationComposer_.Offer(intent, *boundModel_);
            };
            destinationComposer_.Create();
            destinationComposer_.OnAdoptScreen([this]()
            {
                destinationComposer_.SetMode(RenegadeStoryFlowDestinationComposer::Mode::Closed);
                screenLibraryCombo_.Activate();
            });
            destinationComposer_.Attach(GetGUI());

            conditionEditor_.Create();
            conditionEditor_.SetVisible(false);
            conditionEditor_.SetEnabled(false);

            journeyViewButton_.Create("Story Flow Journey View");
            journeyViewButton_.SetIcon("journey");
            journeyViewButton_.SetText("JOURNEY");
            journeyViewButton_.SetTooltip("Journey View — Show the high-level player journey presentation.");
            journeyViewButton_.SetShadowRadius(0.0f);
            journeyViewButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Journey;
            });

            graphViewButton_.Create("Story Flow Graph View");
            graphViewButton_.SetIcon("graph");
            graphViewButton_.SetText("GRAPH");
            graphViewButton_.SetTooltip("Graph View — Show exact Story Flow topology and route wiring.");
            graphViewButton_.SetShadowRadius(0.0f);
            graphViewButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Graph;
            });

            saveFlowButton_.Create("Story Flow Save");
            saveFlowButton_.SetIcon("save");
            saveFlowButton_.SetText("SAVE");
            saveFlowButton_.SetTooltip(
                "Save — Save the authoritative StoryFlow document. Shortcut: Ctrl+S.");
            saveFlowButton_.SetShadowRadius(0.0f);
            saveFlowButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Save;
            });

            addCompleteTerminalButton_.Create("Story Flow Journey Add Complete Game");
            addCompleteTerminalButton_.SetIcon("victory");
            addCompleteTerminalButton_.SetText("+ COMPLETE");
            addCompleteTerminalButton_.SetTooltip(
                "Complete Game — Add a Complete Game terminal destination to StoryFlow.");
            addCompleteTerminalButton_.SetShadowRadius(0.0f);
            addCompleteTerminalButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::AddCompleteTerminal;
            });

            addReturnTerminalButton_.Create("Story Flow Journey Add Return Menu");
            addReturnTerminalButton_.SetIcon("return");
            addReturnTerminalButton_.SetText("+ RETURN");
            addReturnTerminalButton_.SetTooltip(
                "Return — Add a Return To Main Menu terminal destination to StoryFlow.");
            addReturnTerminalButton_.SetShadowRadius(0.0f);
            addReturnTerminalButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::AddReturnTerminal;
            });

            addQuitTerminalButton_.Create("Story Flow Journey Add Quit");
            addQuitTerminalButton_.SetIcon("quit");
            addQuitTerminalButton_.SetText("+ QUIT");
            addQuitTerminalButton_.SetTooltip(
                "Quit — Add a Quit terminal destination to StoryFlow.");
            addQuitTerminalButton_.SetShadowRadius(0.0f);
            addQuitTerminalButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::AddQuitTerminal;
            });

            screenLibraryCombo_.Create("Story Flow Project UI Library");
            screenLibraryCombo_.SetRenderTextSize(11);
            screenLibraryCombo_.SetTooltip("Open a screen in UI Designer or add it to Main Journey. Ordering does not change game routes.");
            screenLibraryCombo_.SetMaxVisibleItemCount(16);
            screenLibraryCombo_.SetFixedDropWidth(460.0f);
            screenLibraryCombo_.OnSelect([this](const wi::gui::EventArgs& args)
            {
                const auto index = static_cast<std::size_t>(args.userdata);
                if (index >= 200000 && index - 200000 < libraryScreens_.size())
                {
                    if (!workspace_.PinJourneyScreen(libraryScreens_[index - 200000]))
                        workspace_.SetExternalStatus("Refresh the screen library and try again.");
                }
                else if (index >= 100000 && index - 100000 < libraryScreens_.size())
                {
                    const auto& item = libraryScreens_[index - 100000];
                    if (libraryAdoptRequested_) libraryAdoptRequested_(item.documentId);
                }
                else if (index >= 1 && index <= 4)
                {
                    const auto usage = index == 1 ? bridge::ScreenUsage::Hud :
                        index == 2 ? bridge::ScreenUsage::Menu :
                        index == 3 ? bridge::ScreenUsage::Overlay : bridge::ScreenUsage::Modal;
                    if (libraryCreateRequested_) libraryCreateRequested_(usage);
                }
                else if (index >= 5 && index - 5 < libraryScreens_.size())
                {
                    const auto& item = libraryScreens_[index - 5];
                    if (item.available && !item.documentId.empty())
                    {
                        if (libraryDocumentRequested_) libraryDocumentRequested_(item.documentId);
                    }
                    else workspace_.SetExternalStatus("UI LIBRARY // SELECTED SCREEN UNAVAILABLE");
                }
                screenLibraryCombo_.SetSelectedWithoutCallback(0);
            });
            libraryRefreshButton_.Create("Story Flow Refresh UI Library");
            libraryRefreshButton_.SetIcon("refresh");
            libraryRefreshButton_.SetText("REFRESH UI");
            libraryRefreshButton_.SetRenderTextSize(10);
            libraryRefreshButton_.SetTooltip("Refresh — Refresh Screen and HUD documents after external changes.");
            libraryRefreshButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                if (libraryRefreshRequested_) libraryRefreshRequested_();
            });
            guideButton_.Create("Story Flow guide");
            guideButton_.SetText("Guide");
            guideButton_.SetRenderTextSize(13);
            guideButton_.SetTooltip("Take a short tour of your project and its routes.");
            guideButton_.OnClick([this](const wi::gui::EventArgs&) { StartGuide(); });
            fitButton_.Create("Story Flow Fit");
            fitButton_.SetIcon("fit");
            fitButton_.SetText("FIT / HOME");
            fitButton_.SetTooltip("Fit — Frame all content in the active Story Flow view.");
            fitButton_.SetShadowRadius(0.0f);
            fitButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Fit;
            });

            startButton_.Create("Story Flow Start");
            startButton_.SetIcon("game-start");
            startButton_.SetText("START");
            startButton_.SetTooltip("Game Start — Center the permanent Game Start destination.");
            startButton_.SetShadowRadius(0.0f);
            startButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Start;
            });

            findInput_.Create("Story Flow Find Node");
            findInput_.SetDescription("FIND  ");
            findInput_.SetPlaceholder("Node name...");
            findInput_.SetCancelInputEnabled(false);
            findInput_.SetShadowRadius(0.0f);
            findInput_.OnInput([this](const wi::gui::EventArgs& args)
            {
                findDraft_ = args.sValue;
            });
            findInput_.OnInputAccepted([this](const wi::gui::EventArgs& args)
            {
                findDraft_ = args.sValue;
                pendingNativeCommand_ = NativeCommand::Find;
            });

            findButton_.Create("Story Flow Find");
            findButton_.SetIcon("search");
            findButton_.SetText("FIND");
            findButton_.SetTooltip("Search — Focus the first exact or partial Story Flow node-name match.");
            findButton_.SetShadowRadius(0.0f);
            findButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::Find;
            });

            deleteSelectionButton_.Create("Story Flow Delete Selection");
            deleteSelectionButton_.SetIcon("delete");
            deleteSelectionButton_.SetText("DELETE");
            deleteSelectionButton_.SetTooltip(
                "Delete — Delete the selected Graph route or non-Game-Start node. Delete also works from the keyboard in Graph View.");
            deleteSelectionButton_.SetShadowRadius(0.0f);
            deleteSelectionButton_.SetVisible(false);
            deleteSelectionButton_.SetEnabled(false);
            deleteSelectionButton_.OnClick([this](const wi::gui::EventArgs&)
            {
                pendingNativeCommand_ = NativeCommand::DeleteSelection;
            });

            // Wicked updates in registration order and renders in reverse. Keep
            // native commands in front of the background presentation layers.
            GetGUI().AddWidget(&addQuitTerminalButton_);
            GetGUI().AddWidget(&addReturnTerminalButton_);
            GetGUI().AddWidget(&addCompleteTerminalButton_);
            GetGUI().AddWidget(&saveFlowButton_);
            GetGUI().AddWidget(&libraryRefreshButton_);
            GetGUI().AddWidget(&screenLibraryCombo_);
            GetGUI().AddWidget(&deleteSelectionButton_);
            GetGUI().AddWidget(&conditionEditor_);
            GetGUI().AddWidget(&findButton_);
            GetGUI().AddWidget(&findInput_);
            GetGUI().AddWidget(&startButton_);
            GetGUI().AddWidget(&fitButton_);
            GetGUI().AddWidget(&guideButton_);
            GetGUI().AddWidget(&graphViewButton_);
            GetGUI().AddWidget(&journeyViewButton_);
            GetGUI().AddWidget(&journeyChrome_);
            GetGUI().AddWidget(&graphLayer_);
            GetGUI().AddWidget(&workspace_);

            SetNativeControlsActive(false);
            loaded_ = true;
            LayoutWorkspace();
        }

        void Load() override
        {
            EnsureLoaded();
        }

        void Start() override
        {
            EnsureLoaded();
            LayoutWorkspace();
            const bool graphActive = workspaceActive_ &&
                workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph;
            workspace_.SetVisible(workspaceActive_);
            workspace_.SetEnabled(
                workspaceActive_ && !graphActive && !destinationComposer_.IsOpen());
            journeyChrome_.SetVisible(workspaceActive_);
            journeyChrome_.SetEnabled(workspaceActive_);
            destinationComposer_.SetWorkspaceActive(workspaceActive_ && (!graphActive || destinationComposer_.Connecting()));
            conditionEditor_.SetVisible(workspaceActive_);
            conditionEditor_.SetEnabled(workspaceActive_);
            graphLayer_.SetVisible(graphActive);
            graphLayer_.SetEnabled(graphActive);
            SetNativeControlsActive(workspaceActive_);
            UpdateDeleteControl(graphActive);
        }

        void Stop() override
        {
            if (!loaded_)
                return;

            graphEditor_.ResetTransientInteractionState();
            graphInputBlockedLastFrame_ = false;
            pendingNativeCommand_ = NativeCommand::None;
            SetNativeControlsActive(false);
            destinationComposer_.SetWorkspaceActive(false);
            deleteSelectionButton_.SetVisible(false);
            deleteSelectionButton_.SetEnabled(false);
            conditionEditor_.SetVisible(false);
            conditionEditor_.SetEnabled(false);
            journeyChrome_.SetVisible(false);
            journeyChrome_.SetEnabled(false);
            graphLayer_.SetVisible(false);
            graphLayer_.SetEnabled(false);
            workspace_.SetVisible(false);
            workspace_.SetEnabled(false);
        }

        void ResizeLayout() override
        {
            wi::RenderPath2D::ResizeLayout();
            LayoutWorkspace();
        }

        void Update(const float dt) override
        {
            EnsureLoaded();
            LayoutWorkspace();
            if (guide_.Active())
            {
                if (wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE)) { guide_.Stop(); return; }
                if (guide_.Consume(*this, GuideSurface())) return;
            }
            journeyChrome_.SetSearchVisible(searchOpen_);
            journeyChrome_.SetProjectContext(
                projectName_,
                workspace_.IsDirty(),
                workspace_.CanUndo(),
                workspace_.CanRedo(),
                workspace_.JourneyZoom(),
                workspace_.JourneyFilterActive());

            const bool graphBeforeUpdate = workspaceActive_ &&
                workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph;
            journeyChrome_.SetGraphViewActive(graphBeforeUpdate);
            graphLayer_.SetVisible(graphBeforeUpdate);
            graphLayer_.SetEnabled(graphBeforeUpdate);
            SetNativeControlsActive(workspaceActive_);
            UpdateDeleteControl(graphBeforeUpdate);

            // FIT/START live in the lower-left canvas navigation host. Journey
            // uses raw canvas input, so the shared workspace must not receive the
            // same press when one of those native controls owns the pointer.
            // Graph already disables the shared workspace entirely.
            const XMFLOAT4 pointerBeforeGui = wi::input::GetPointer();
            const bool nativeCanvasNavigationOwnsPointer =
                workspaceActive_ && !graphBeforeUpdate &&
                journeyChrome_.CanvasOverlayOwnsPointer(pointerBeforeGui);
            workspace_.SetEnabled(
                workspaceActive_ && !graphBeforeUpdate &&
                !nativeCanvasNavigationOwnsPointer &&
                !destinationComposer_.IsOpen());

            // Native callbacks queue intent only. Execute the command after the
            // complete wiGUI update so Story Flow never mutates canvas/view/
            // semantic state re-entrantly while Wicked is traversing widgets.
            wi::RenderPath2D::Update(dt);

            // StoryFlow now owns an explicit manual save path in both Journey
            // and Graph. The shortcut is suppressed while a text field owns
            // keyboard input so Ctrl+S can never corrupt an active edit.
            const bool controlDown =
                wi::input::Down(wi::input::KEYBOARD_BUTTON_LCONTROL) ||
                wi::input::Down(wi::input::KEYBOARD_BUTTON_RCONTROL);
            if (workspaceActive_ && !GetGUI().IsTyping() && controlDown &&
                !destinationComposer_.IsOpen())
            {
                const bool shiftDown =
                    wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
                    wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT);
                if (wi::input::Press(static_cast<wi::input::BUTTON>('S')))
                    pendingNativeCommand_ = NativeCommand::Save;
                else if (wi::input::Press(static_cast<wi::input::BUTTON>('Z')))
                    pendingNativeCommand_ = shiftDown
                        ? NativeCommand::Redo : NativeCommand::Undo;
                else if (wi::input::Press(static_cast<wi::input::BUTTON>('Y')))
                    pendingNativeCommand_ = NativeCommand::Redo;
            }

            ProcessPendingNativeCommand();

            const bool graphActive = workspaceActive_ &&
                workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph;
            if (destinationComposer_.Connecting())
            {
                if (!graphActive || wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE))
                    destinationComposer_.SetMode(RenegadeStoryFlowDestinationComposer::Mode::Closed);
                else
                    ConfirmConnection();
            }
            journeyChrome_.SetGraphViewActive(graphActive);
            journeyViewButton_.SetIconSelected(!graphActive);
            graphViewButton_.SetIconSelected(graphActive);
            graphLayer_.SetVisible(graphActive);
            graphLayer_.SetEnabled(graphActive);
            destinationComposer_.SetWorkspaceActive(workspaceActive_ && (!graphActive || destinationComposer_.Connecting()));
            workspace_.SetEnabled(
                workspaceActive_ && !graphActive && !destinationComposer_.IsOpen());

            const XMFLOAT4 pointer = wi::input::GetPointer();
            const bool pointerInsideGraph = graphActive &&
                graphEditor_.ContainsPointer(pointer);
            const bool graphInputBlocked = destinationComposer_.Connecting() ||
                (pointerInsideGraph && !graphLayer_.OwnsPointer());

            if (graphActive)
            {
                if (graphInputBlocked)
                {
                    // A higher native control (notably a lifecycle dropdown)
                    // owns the pointer. Keep the last Graph frame visible and
                    // terminate only transient ImNodes interaction state once.
                    if (!graphInputBlockedLastFrame_)
                        graphEditor_.ResetTransientInteractionState();
                }
                else
                {
                    graphEditor_.Update(*this, dt, true);
                    graphEditor_.ReconcileHostInteractions(!GetGUI().IsTyping());
                    graphEditor_.RecoverTransientInteractionIfIdle();
                }
            }
            else
            {
                if (graphBeforeUpdate)
                    graphEditor_.ResetTransientInteractionState();
                graphEditor_.Update(*this, dt, false);
            }

            graphInputBlockedLastFrame_ = graphInputBlocked;
            UpdateDeleteControl(graphActive);
        }

        void Render() const override
        {
            if (workspaceActive_ && workspace_.ActiveView() == bridge::StoryFlowViewMode::Journey)
                workspace_.RenderScreenPreviews();
            wi::RenderPath2D::Render();
        }

        void RefreshScreenPreviews() { workspace_.RefreshScreenPreviews(); }

        void Compose(const wi::graphics::CommandList cmd) const override
        {
            wi::RenderPath2D::Compose(cmd);
            if (workspaceActive_ && guide_.Active()) guide_.Render(*this, GuideSurface(), cmd);
            if(workspaceActive_&&!destinationComposer_.IsOpen())journeyChrome_.RenderIconTooltip(*this,cmd);
        }

        void SyncCanvas(const wi::Canvas& canvas)
        {
            init(canvas);
            EnsureLoaded();
            LayoutWorkspace();
        }

        void Bind(
            bridge::StoryFlowAuthoringSession* session,
            bridge::StoryFlowAuthoringModel* model,
            bridge::StoryFlowLayoutDocument* layout)
        {
            EnsureLoaded();
            boundModel_ = model;
            boundSession_ = session;
            if (destinationComposer_.Connecting()) destinationComposer_.SetMode(
                RenegadeStoryFlowDestinationComposer::Mode::Closed);
            workspace_.Bind(session, model, layout);
            UpdateDestinationSelection(workspace_.SelectedNodeId());
            graphEditor_.Bind(session, model, layout, &workspace_);
            graphEditor_.ResetTransientInteractionState();
            conditionEditor_.Bind(session, model, &workspace_);
        }

        void Clear() noexcept
        {
            if (loaded_)
            {
                conditionEditor_.Clear();
                graphEditor_.Clear();
                workspace_.Clear();
                graphLayer_.SetVisible(false);
                graphLayer_.SetEnabled(false);
                deleteSelectionButton_.SetVisible(false);
                deleteSelectionButton_.SetEnabled(false);
                graphInputBlockedLastFrame_ = false;
                pendingNativeCommand_ = NativeCommand::None;
                findDraft_.clear();
                findInput_.SetValue("");
                destinationComposer_.Clear();
                boundModel_ = nullptr;
                boundSession_ = nullptr;
            }
        }

        void FitToContent()
        {
            EnsureLoaded();
            if (workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph)
                graphEditor_.FitToContent();
            else
                workspace_.FitToContent();
        }

        [[nodiscard]] bool RefreshAfterExternalRouteMutation()
        {
            EnsureLoaded();
            // Existing Journey and ImNodes Graph share this one model/session.
            return workspace_.RefreshAfterExternalRouteMutation();
        }

        void CenterOnGameStart()
        {
            EnsureLoaded();
            if (workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph)
                graphEditor_.CenterOnGameStart();
            else
                workspace_.CenterOnGameStart();
        }

        void SetWorkspaceActive(const bool active)
        {
            const bool wasActive = workspaceActive_;
            workspaceActive_ = active;
            if (active && !wasActive) workspace_.RefreshScreenPreviews();
            if (!active) guide_.Stop();
            if (!active && destinationComposer_.Connecting()) destinationComposer_.Clear();
            if (!loaded_)
                return;

            if (wasActive && !active)
                graphEditor_.ResetTransientInteractionState();

            const bool graphActive = active &&
                workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph;
            workspace_.SetVisible(active);
            destinationComposer_.SetWorkspaceActive(active && (!graphActive || destinationComposer_.Connecting()));
            workspace_.SetEnabled(
                active && !graphActive && !destinationComposer_.IsOpen());
            journeyChrome_.SetVisible(active);
            journeyChrome_.SetEnabled(active);
            conditionEditor_.SetVisible(active);
            conditionEditor_.SetEnabled(active);
            graphLayer_.SetVisible(graphActive);
            graphLayer_.SetEnabled(graphActive);
            SetNativeControlsActive(active);
            UpdateDeleteControl(graphActive);
            if (!active)
            {
                graphInputBlockedLastFrame_ = false;
                pendingNativeCommand_ = NativeCommand::None;
            }
        }

        void OnLayoutChanged(std::function<void()> callback)
        {
            EnsureLoaded();
            workspace_.OnLayoutChanged(std::move(callback));
        }

        void OnSelectionChanged(
            std::function<void(const bridge::StableId&)> callback)
        {
            EnsureLoaded();
            workspace_.OnSelectionChanged(
                [this, callback = std::move(callback)](
                    const bridge::StableId& nodeId)
                {
                    UpdateDestinationSelection(nodeId);
                    if (callback) callback(nodeId);
                });
        }

        void OnSemanticChanged(std::function<void()> callback)
        {
            EnsureLoaded();
            workspace_.OnSemanticChanged(std::move(callback));
        }

        void OnScreenOutcomeQuery(
            RenegadeStoryFlowWorkspace::ScreenOutcomeQuery callback)
        {
            EnsureLoaded();
            graphEditor_.OnScreenOutcomeQuery(callback);
            workspace_.OnScreenOutcomeQuery(std::move(callback));
        }

        void SetExternalStatus(std::string message)
        {
            EnsureLoaded();
            workspace_.SetExternalStatus(std::move(message));
        }

        void SetHudChoices(std::vector<bridge::ScreenLibraryEntry> choices)
        {
            EnsureLoaded();
            workspace_.SetHudChoices(std::move(choices));
        }

        void OnLibraryDocumentRequested(std::function<void(const bridge::StableId&)> callback)
        {
            libraryDocumentRequested_ = std::move(callback);
        }

        void OnLibraryAdoptRequested(std::function<void(const bridge::StableId&)> callback)
        { libraryAdoptRequested_ = std::move(callback); }

        void OnLibraryRefreshRequested(std::function<void()> callback)
        {
            libraryRefreshRequested_ = std::move(callback);
        }

        void OnLibraryCreateRequested(std::function<void(bridge::ScreenUsage)> callback)
        {
            libraryCreateRequested_ = std::move(callback);
        }

        void SetScreenLibrary(std::vector<bridge::ScreenLibraryEntry> screens)
        {
            EnsureLoaded();
            workspace_.SetJourneyLibrary(screens);
            libraryScreens_.clear();
            screenLibraryCombo_.ClearItems();
            screenLibraryCombo_.AddItem("Screen library", 0);
            screenLibraryCombo_.AddItem("+ NEW HUD", 1);
            screenLibraryCombo_.AddItem("+ NEW MENU", 2);
            screenLibraryCombo_.AddItem("+ NEW OVERLAY", 3);
            screenLibraryCombo_.AddItem("+ NEW MODAL", 4);
            for (auto& screen : screens)
            {
                if (screen.documentId.empty()) continue;
                libraryScreens_.push_back(std::move(screen));
                const auto& entry = libraryScreens_.back();
                const char* category = entry.usage == bridge::ScreenUsage::Hud ? "HUD" :
                    entry.usage == bridge::ScreenUsage::Overlay ? "OVERLAY" :
                    entry.usage == bridge::ScreenUsage::Modal ? "MODAL" : "MENU";
                const std::string label = std::string(entry.available ? "" : "MISSING ") +
                    category + " // " + entry.name + (entry.enabledInGame ? "" : " [OFF]");
                screenLibraryCombo_.AddItem("OPEN // " + label, static_cast<std::uint64_t>(libraryScreens_.size() + 4));
                if (!entry.available) continue;
                screenLibraryCombo_.AddItem("ADD TO MAIN JOURNEY // " + label,
                    static_cast<std::uint64_t>(200000 + libraryScreens_.size() - 1));
                if (entry.usage != bridge::ScreenUsage::Hud && boundModel_ &&
                    std::none_of(boundModel_->Nodes().begin(), boundModel_->Nodes().end(),
                        [&](const auto& node) { return node.screenDocumentId == entry.documentId; }))
                    screenLibraryCombo_.AddItem("ADD TO GRAPH // " + label,
                        static_cast<std::uint64_t>(100000 + libraryScreens_.size() - 1));
            }
            if (libraryScreens_.empty()) screenLibraryCombo_.AddItem("NO PROJECT SCREENS", 0);
            screenLibraryCombo_.SetSelectedWithoutCallback(0);
        }

        void SetProjectName(std::string name)
        {
            projectName_ = std::move(name);
        }

        void SetProjectCommandState(
            const bool testGameRunning,
            const bool buildGameBusy)
        {
            EnsureLoaded();
            journeyChrome_.SetProjectCommandState(
                testGameRunning,
                buildGameBusy);
        }

        void OnNodeActivated(
            std::function<void(const bridge::StableId&)> callback)
        {
            EnsureLoaded();
            workspace_.OnNodeActivated([this, activate = std::move(callback)](const auto& id)
            {
                if (StoryFlowJourneyTimeline::IsLibraryKey(id))
                {
                    if (libraryDocumentRequested_) libraryDocumentRequested_(id.substr(7));
                }
                else if (activate) activate(id);
            });
        }

        void OnJourneyShellAction(std::function<void(
            RenegadeStoryFlowJourneyChrome::Action)> callback)
        {
            journeyShellAction_ = std::move(callback);
        }

        using ConnectionCallback = std::function<void(const bridge::FlowRoute&,
            bridge::FlowNodeKind, const std::string&)>;
        void OnCreateConnected(ConnectionCallback fn) { connected_ = std::move(fn); }

        void OnCreateLevel(std::function<void(const std::string&)> callback)
        {
            EnsureLoaded();
            destinationComposer_.OnCreateLevel(std::move(callback));
        }

        void OnAdoptLevel(std::function<void(const std::string&)> callback)
        {
            EnsureLoaded();
            destinationComposer_.OnAdoptLevel(std::move(callback));
        }

        void OnCreateScreen(std::function<void(
            const std::string&, bridge::StoryFlowScreenTemplate)> callback)
        {
            EnsureLoaded();
            destinationComposer_.OnCreateScreen(std::move(callback));
        }

        void OnOpenSelectedDestination(
            std::function<void(const bridge::StableId&)> callback)
        {
            EnsureLoaded();
            destinationComposer_.OnOpenSelected(std::move(callback));
        }

        void PlaceNewNodeAtViewportCentre(const bridge::StableId& nodeId)
        {
            EnsureLoaded();
            destinationComposer_.SetMode(RenegadeStoryFlowDestinationComposer::Mode::Closed);
            workspace_.PlaceNewNodeAtViewportCentre(nodeId);
            if (workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph)
                graphEditor_.PlaceNewNodeAtViewportCentre(nodeId);
        }

        void SelectAndFocusNode(const bridge::StableId& nodeId)
        {
            EnsureLoaded();
            destinationComposer_.SetMode(RenegadeStoryFlowDestinationComposer::Mode::Closed);
            workspace_.SelectAndFocusNode(nodeId);
            if (workspace_.ActiveView() == bridge::StoryFlowViewMode::Graph)
            {
                // Apply the workspace camera to the native graph without fitting all nodes.
                graphEditor_.ResetTransientInteractionState();
            }
        }

        [[nodiscard]] const bridge::StableId& SelectedNodeId() const noexcept
        {
            return workspace_.SelectedNodeId();
        }

        [[nodiscard]] bool IsWorkspaceActive() const noexcept
        {
            return workspaceActive_;
        }

    private:
        [[nodiscard]] static bool Contains(
            const XMFLOAT4& bounds,
            const XMFLOAT4& pointer) noexcept
        {
            return pointer.x >= bounds.x &&
                pointer.y >= bounds.y &&
                pointer.x < bounds.x + bounds.z &&
                pointer.y < bounds.y + bounds.w;
        }

        void ProcessPendingNativeCommand()
        {
            const NativeCommand command = std::exchange(
                pendingNativeCommand_, NativeCommand::None);
            switch (command)
            {
            case NativeCommand::Journey:
                workspace_.ActivateView(bridge::StoryFlowViewMode::Journey);
                graphInputBlockedLastFrame_ = false;
                break;
            case NativeCommand::Graph:
                workspace_.ActivateView(bridge::StoryFlowViewMode::Graph);
                graphInputBlockedLastFrame_ = false;
                break;
            case NativeCommand::Fit:
                FitToContent();
                break;
            case NativeCommand::Start:
                CenterOnGameStart();
                break;
            case NativeCommand::Find:
                RunFind();
                break;
            case NativeCommand::DeleteSelection:
                workspace_.DeleteSelection();
                break;
            case NativeCommand::Save:
                workspace_.SaveJourney();
                break;
            case NativeCommand::Undo:
                workspace_.UndoJourney();
                break;
            case NativeCommand::Redo:
                workspace_.RedoJourney();
                break;
            case NativeCommand::ZoomOut:
                workspace_.AdjustJourneyZoom(1.0f / 1.1f);
                break;
            case NativeCommand::ZoomIn:
                workspace_.AdjustJourneyZoom(1.1f);
                break;
            case NativeCommand::TestGame:
                if (workspace_.IsDirty())
                    workspace_.SaveJourney();
                if (workspace_.IsDirty())
                {
                    workspace_.SetExternalStatus(
                        "TEST GAME BLOCKED // STORY FLOW SAVE FAILED");
                    break;
                }
                if (journeyShellAction_)
                {
                    journeyShellAction_(
                        RenegadeStoryFlowJourneyChrome::Action::TestPlay);
                }
                break;
            case NativeCommand::BuildGame:
                if (workspace_.IsDirty())
                    workspace_.SaveJourney();
                if (workspace_.IsDirty())
                {
                    workspace_.SetExternalStatus(
                        "BUILD GAME BLOCKED // STORY FLOW SAVE FAILED");
                    break;
                }
                if (journeyShellAction_)
                {
                    journeyShellAction_(
                        RenegadeStoryFlowJourneyChrome::Action::BuildGame);
                }
                break;
            case NativeCommand::Validate:
                workspace_.ValidateRuntimeReadiness();
                break;
            case NativeCommand::Filter:
                workspace_.ToggleJourneyFilter();
                break;
            case NativeCommand::AddCompleteTerminal:
                workspace_.AddJourneyTerminal(bridge::FlowNodeKind::CompleteGame);
                break;
            case NativeCommand::AddReturnTerminal:
                workspace_.AddJourneyTerminal(bridge::FlowNodeKind::ReturnToMainMenu);
                break;
            case NativeCommand::AddQuitTerminal:
                workspace_.AddJourneyTerminal(bridge::FlowNodeKind::Quit);
                break;
            case NativeCommand::None:
            default:
                break;
            }
        }

        void SetNativeControlsActive(const bool active)
        {
            // Graph remains the existing synchronized topology editor. The
            // compact switch restores deliberate access without making Graph
            // part of the Journey visual-recovery scope.
            journeyViewButton_.SetVisible(active);
            journeyViewButton_.SetEnabled(active);
            graphViewButton_.SetVisible(active);
            graphViewButton_.SetEnabled(active);
            saveFlowButton_.SetVisible(active);
            screenLibraryCombo_.SetVisible(active);
            screenLibraryCombo_.SetEnabled(active);
            libraryRefreshButton_.SetVisible(active);
            libraryRefreshButton_.SetEnabled(active);
            saveFlowButton_.SetEnabled(active && workspace_.IsDirty());

            const bool journeyActive = active &&
                workspace_.ActiveView() == bridge::StoryFlowViewMode::Journey;
            addCompleteTerminalButton_.SetVisible(journeyActive);
            addCompleteTerminalButton_.SetEnabled(journeyActive);
            addReturnTerminalButton_.SetVisible(journeyActive);
            addReturnTerminalButton_.SetEnabled(journeyActive);
            addQuitTerminalButton_.SetVisible(journeyActive);
            addQuitTerminalButton_.SetEnabled(journeyActive);

            fitButton_.SetVisible(active);
            fitButton_.SetEnabled(active);
            guideButton_.SetVisible(active);
            guideButton_.SetEnabled(active);
            startButton_.SetVisible(false);
            startButton_.SetEnabled(false);
            findInput_.SetVisible(active && searchOpen_);
            findInput_.SetEnabled(active && searchOpen_);
            findButton_.SetVisible(active && searchOpen_);
            findButton_.SetEnabled(active && searchOpen_);
        }

        void UpdateDeleteControl(const bool graphActive)
        {
            const bool canDelete = workspaceActive_ && graphActive &&
                workspace_.CanDeleteSelection();
            deleteSelectionButton_.SetVisible(canDelete);
            deleteSelectionButton_.SetEnabled(canDelete);
        }

        void RunFind()
        {
            const std::string live = findInput_.GetCurrentInputValue();
            if (!live.empty())
                findDraft_ = live;
            if (workspace_.ActiveView() == bridge::StoryFlowViewMode::Journey)
                (void)workspace_.FindAndFocusJourneyNode(findDraft_);
            else
                (void)graphEditor_.FocusNodeByName(findDraft_);
        }

        void UpdateDestinationSelection(const bridge::StableId& nodeId)
        {
            using Mode = RenegadeStoryFlowDestinationComposer::Mode;
            Mode mode = Mode::Closed;
            if (boundModel_)
            {
                const auto* node = boundModel_->FindNode(nodeId);
                if (node && node->kind == bridge::FlowNodeKind::Level)
                    mode = Mode::Level;
                else if (node && node->kind == bridge::FlowNodeKind::Screen)
                    mode = Mode::Screen;
            }
            destinationComposer_.SetSelectedNode(nodeId, mode);
        }

        void LayoutWorkspace()
        {
            if (!loaded_)
                return;

            const float width = std::max(1.0f, GetLogicalWidth());
            const float height = std::max(1.0f, GetLogicalHeight());
            if (std::abs(width - lastLogicalWidth_) < 0.01f &&
                std::abs(height - lastLogicalHeight_) < 0.01f)
            {
                return;
            }

            lastLogicalWidth_ = width;
            lastLogicalHeight_ = height;

            journeyChrome_.SetPos(XMFLOAT2(0.0f, 0.0f));
            journeyChrome_.SetLayout(width, height);

            const float workspaceLeft = journeyChrome_.WorkspaceLeftInset();
            const float workspaceWidth = std::max(1.0f, width - workspaceLeft);
            workspace_.SetPos(XMFLOAT2(workspaceLeft, 0.0f));
            workspace_.SetLayout(workspaceWidth, height);

            const float inspectorWidth = journeyChrome_.ShellLayout().inspector.width;
            const float graphWidth = std::max(1.0f, workspaceWidth - inspectorWidth);
            destinationComposer_.SetLayout(
                workspaceLeft,
                RenegadeStoryFlowJourneyChrome::WorkspaceHeaderHeight,
                graphWidth);
            const XMFLOAT4 graphViewport(
                workspaceLeft,
                RenegadeStoryFlowJourneyChrome::WorkspaceHeaderHeight,
                graphWidth,
                std::max(
                    1.0f,
                    height - RenegadeStoryFlowJourneyChrome::WorkspaceHeaderHeight));
            graphEditor_.SetViewport(graphViewport);
            graphLayer_.SetViewport(graphViewport);

            const auto& shell = journeyChrome_.ShellLayout();
            const float viewSwitchY =
                shell.workspaceTitle.Bottom() - 34.0f;
            RenegadeButton* compact[]={&journeyViewButton_,&graphViewButton_,&saveFlowButton_,
                &addCompleteTerminalButton_,&addReturnTerminalButton_,&addQuitTerminalButton_,&libraryRefreshButton_};
            for(int i=0;i<7;++i) {
                compact[i]->SetPos({shell.workspaceTitle.x+20.f+i*36.f,viewSwitchY-4.f});
                compact[i]->SetSize({32,32});
            }
            journeyViewButton_.SetIconSelected(workspace_.ActiveView()==bridge::StoryFlowViewMode::Journey);
            graphViewButton_.SetIconSelected(workspace_.ActiveView()==bridge::StoryFlowViewMode::Graph);
            screenLibraryCombo_.SetPos({shell.workspaceTitle.x+286.f,viewSwitchY});
            screenLibraryCombo_.SetSize({180,27});

            // Canvas navigation lives in the existing lower-left navigation
            // host area, away from Level/Screen lifecycle controls in the two
            // header rows. The complete host is reserved from Journey raw input.
            const float canvasNavY = std::max(
                RenegadeStoryFlowJourneyChrome::WorkspaceHeaderHeight + 18.0f,
                height - 52.0f);
            guideButton_.SetPos({shell.workspaceTitle.x + 20, shell.workspaceTitle.y + 43});
            guideButton_.SetSize({96, 32});
            fitButton_.SetPos(XMFLOAT2(shell.workspaceTitle.x + 140.0f, shell.workspaceTitle.y + 43.0f));
            fitButton_.SetSize(XMFLOAT2(32.0f, 32.0f));
            startButton_.SetPos(XMFLOAT2(workspaceLeft + 76.0f, canvasNavY));
            startButton_.SetSize(XMFLOAT2(64.0f, 28.0f));
            canvasNavigationBounds_ = XMFLOAT4(
                workspaceLeft + 18.0f,
                canvasNavY,
                122.0f,
                28.0f);

            const float inspectorX = workspaceLeft + graphWidth + 14.0f;
            const float findY = shell.workspaceTitle.y + 22.0f;
            const float findButtonWidth = 32.0f;
            const float findFieldWidth = std::clamp(
                graphWidth * 0.28f, 210.0f, 320.0f);
            const float findX = workspaceLeft +
                std::max(220.0f, graphWidth - findFieldWidth - findButtonWidth - 30.0f);
            findInput_.SetPos(XMFLOAT2(findX, findY));
            findInput_.SetSize(XMFLOAT2(findFieldWidth, 27.0f));
            findButton_.SetPos(XMFLOAT2(
                findX + findFieldWidth + 6.0f, findY));
            findButton_.SetSize(XMFLOAT2(findButtonWidth, 32.0f));

            deleteSelectionButton_.SetPos(XMFLOAT2(
                workspaceLeft + graphWidth + std::max(0.0f, inspectorWidth - 88.0f),
                110.0f));
            deleteSelectionButton_.SetSize(XMFLOAT2(74.0f, 26.0f));

            conditionEditor_.SetLayout(width, height);
        }

        void ConfirmConnection()
        {
            RenegadeStoryFlowDestinationComposer::Choice choice;
            if (!boundSession_ || !destinationComposer_.TakeChoice(choice)) return;
            const bool create = choice.destination.empty();
            if (create && (choice.kind == bridge::FlowNodeKind::Level ||
                           choice.kind == bridge::FlowNodeKind::Screen))
            {
                if (connected_) connected_(choice.route, choice.kind, choice.name);
                return;
            }
            std::string error;
            if (!boundSession_->ConnectDestination(choice.route, choice.destination, choice.kind, error))
            {
                workspace_.SetExternalStatus("Route rejected - " + error);
                return;
            }
            if (!RefreshAfterExternalRouteMutation()) return;
            if (create) graphEditor_.PlaceNewNodeAtViewportCentre(choice.destination);
            else workspace_.SelectAndFocusNode(choice.destination);
            workspace_.SetExternalStatus("Connected. Save the flow or undo to restore the previous route.");
        }

        ConnectionCallback connected_;
        bridge::StoryFlowAuthoringSession* boundSession_ = nullptr;
        RenegadeStoryFlowWorkspace workspace_;
        RenegadeStoryFlowGraphEditor graphEditor_;
        RenegadeStoryFlowGraphLayer graphLayer_;
        RenegadeStoryFlowJourneyChrome journeyChrome_;
        RenegadeStoryFlowDestinationComposer destinationComposer_;
        RenegadeStoryFlowConditionEditor conditionEditor_;
        bridge::StoryFlowAuthoringModel* boundModel_ = nullptr;
        RenegadeButton journeyViewButton_;
        RenegadeButton graphViewButton_;
        RenegadeButton saveFlowButton_;
        RenegadeComboBox screenLibraryCombo_;
        RenegadeButton libraryRefreshButton_;
        std::vector<bridge::ScreenLibraryEntry> libraryScreens_;
        std::function<void(const bridge::StableId&)> libraryDocumentRequested_;
        std::function<void()> libraryRefreshRequested_;
        std::function<void(const bridge::StableId&)> libraryAdoptRequested_;
        std::function<void(bridge::ScreenUsage)> libraryCreateRequested_;
        RenegadeButton addCompleteTerminalButton_;
        RenegadeButton addReturnTerminalButton_;
        RenegadeButton addQuitTerminalButton_;
        RenegadeButton guideButton_;
        ScreenControlTour guide_;
        ScreenControlTour::Surface GuideSurface() const
        {
            const auto bounds = journeyChrome_.ShellLayout().inspector;
            ScreenControlTour::Surface surface(XMFLOAT4(bounds.x, bounds.y,
                bounds.width, std::min(490.f, bounds.height)));
            surface.cardBeside = true;
            return surface;
        }

        void StartGuide()
        {
            searchOpen_ = false;
            std::vector<ScreenControlTour::Step> steps = {
                {&journeyViewButton_, &journeyViewButton_, "Your project at a glance",
                    "Select a screen in Branches, then choose",
                    "Add to Main Journey in the Inspector."},
                {&journeyViewButton_, &journeyViewButton_, "Tell your story",
                    "Screens show your saved UI. Levels have artwork.",
                    "Earlier, Later and To branches leave routes intact."},
                {&fitButton_, &fitButton_, "Find your starting point",
                    "Fit shows the whole project. Start at Game Start.",
                    "Choose New Game in Main Menu to reach your level."},
                {nullptr, nullptr, "Edit the supplied screens",
                    "The Inspector shows actions for the selected card.",
                    "In Journey, double-click a screen to edit its buttons."},
                {&graphViewButton_, &graphViewButton_, "Connect an action",
                    "Open Graph to see every route, including loops.",
                    "Drag an output to a destination or an empty spot."},
                {&saveFlowButton_, &saveFlowButton_, "Keep your changes",
                    "Save stores the routes used in both views.",
                    "Test Game starts your project from Game Start."}
            };
            // Queue all steps together so Next does not briefly lose letters
            // while the font atlas loads glyphs in the two tour sizes.
            const wi::font::Params heading(0, 0, 18), body(0, 0, 15);
            (void)wi::font::TextSize("12345 / ", heading);
            (void)wi::font::TextSize("Exit guide Back Next", body);
            for (const auto& step : steps)
            {
                (void)wi::font::TextSize(step.heading, heading);
                (void)wi::font::TextSize(step.instruction, body);
                (void)wi::font::TextSize(step.detail, body);
            }
            guide_.Start(std::move(steps));
        }

        RenegadeButton fitButton_;
        RenegadeButton startButton_;
        RenegadeTextInputField findInput_;
        RenegadeButton findButton_;
        RenegadeButton deleteSelectionButton_;
        std::function<void(RenegadeStoryFlowJourneyChrome::Action)>
            journeyShellAction_;
        std::string findDraft_;
        std::string projectName_ = "Renegade Project";
        XMFLOAT4 canvasNavigationBounds_ = {};
        NativeCommand pendingNativeCommand_ = NativeCommand::None;
        bool loaded_ = false;
        bool workspaceActive_ = false;
        bool graphInputBlockedLastFrame_ = false;
        bool searchOpen_ = false;
        float lastLogicalWidth_ = -1.0f;
        float lastLogicalHeight_ = -1.0f;
    };
}
