#pragma once
#include "renegade/bridge/ProjectUiScaffoldService.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>

#include <WickedEngine.h>

#include "RenegadeStudioChrome.h"
#include "StoryFlowTitleDraft.h"
#include "renegade/bridge/FlowService.h"
#include "renegade/bridge/StoryFlowAuthoringModel.h"
#include "renegade/bridge/StoryFlowScreenLifecycleService.h"

namespace renegade::studio
{
    // Compact Journey-native destination sheet. This replaces the legacy
    // full-width Level and Screen management rows without replacing their
    // governed lifecycle services.
    class RenegadeStoryFlowDestinationComposer final : public wi::gui::Widget
    {
    public:
        enum class Mode
        {
            Closed,
            Level,
            Screen,
            Connect,
        };

        void Create()
        {
            SetName("Story Flow Add Destination sheet");
            SetShadowRadius(12.0f);

            destinationName_.Create("Story Flow Destination Name");
            destinationName_.SetDescription("NAME  ");
            destinationName_.SetPlaceholder("Destination name...");
            destinationName_.SetValue("");
            destinationName_.SetCancelInputEnabled(false);
            destinationName_.SetClearOnEntry(true);
            destinationName_.OnInput([this](const wi::gui::EventArgs& args)
            {
                titleDraft_.Input(args.sValue);
            });
            destinationName_.OnInputAccepted([this](const wi::gui::EventArgs& args)
            {
                titleDraft_.Input(args.sValue);
            });

            screenTemplate_.Create("Story Flow Screen Template");
            screenTemplate_.AddItem("CUSTOM",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Custom));
            screenTemplate_.AddItem("TITLE / MAIN MENU",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Title));
            screenTemplate_.AddItem("LOADING",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Loading));
            screenTemplate_.AddItem("OPTIONS",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Options));
            screenTemplate_.AddItem("PAUSE",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Pause));
            screenTemplate_.AddItem("FAILURE / DEATH",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Failure));
            screenTemplate_.AddItem("VICTORY",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Victory));
            screenTemplate_.AddItem("SAVE / LOAD",
                static_cast<int>(bridge::StoryFlowScreenTemplate::SaveLoad));
            screenTemplate_.AddItem("CREDITS",
                static_cast<int>(bridge::StoryFlowScreenTemplate::Credits));
            const auto& starterTemplates=bridge::ProjectUiScaffoldTemplateNames();
            for(std::size_t index=0;index<starterTemplates.size();++index)
                screenTemplate_.AddItem("STARTER // "+starterTemplates[index],
                    static_cast<int>(bridge::StoryFlowScreenTemplate::ProjectScaffold)+static_cast<int>(index));
            screenTemplate_.SetSelectedWithoutCallback(1);
            screenTemplate_.OnSelect([this](const wi::gui::EventArgs& args)
            {
                selectedTemplate_ =
                    static_cast<bridge::StoryFlowScreenTemplate>(args.userdata);
                if (titleDraft_.UseTemplate(DefaultTitle(selectedTemplate_)))
                    destinationName_.SetValue(titleDraft_.text);
            });

            destinations_.Create("Choose where this action goes");
            // The native popup filter is an editable field with its own background.
            destinations_.SetColor(wi::Color(49, 50, 59, 255));
            destinations_.SetTooltip("Type to filter the list, or scroll to see more destinations.");
            destinations_.SetRenderTextSize(13);
            destinations_.SetMaxVisibleItemCount(8);
            destinations_.SetVisible(false);
            destinations_.SetEnabled(false);
            destinations_.OnSelect([this](const wi::gui::EventArgs&)
            {
                if (mode_ == Mode::Connect) UpdateChoice();
            });
            create_.Create("Story Flow Create Destination");
            create_.SetText("CREATE");
            create_.SetTooltip(
                "Create this governed destination and add it to the current Journey.");
            create_.OnClick([this](const wi::gui::EventArgs&)
            {
                if (mode_ == Mode::Connect) { confirm_ = true; return; }
                const std::string name = LiveName();
                if (mode_ == Mode::Level && createLevel_)
                    createLevel_(name);
                else if (mode_ == Mode::Screen && createScreen_)
                    createScreen_(name, selectedTemplate_);
            });

            adopt_.Create("Story Flow Adopt Existing Level");
            adopt_.SetText("ADD EXISTING...");
            adopt_.SetTooltip(
                "Levels: choose an existing WISCENE. Screens: open the whole-project catalogue; choose OPEN or ADD TO JOURNEY.");
            adopt_.OnClick([this](const wi::gui::EventArgs&)
            {
                if (mode_ == Mode::Level && adoptLevel_)
                    adoptLevel_(LiveName());
                else if (mode_ == Mode::Screen && adoptScreen_) adoptScreen_();
            });

            openSelected_.Create("Story Flow Open Selected Destination");
            openSelected_.SetText("OPEN SELECTED");
            openSelected_.SetTooltip(
                "Open the selected Journey card in its governed editor.");
            openSelected_.OnClick([this](const wi::gui::EventArgs&)
            {
                if (openSelectedCallback_ && CanOpenSelection())
                    openSelectedCallback_(selectedNodeId_);
            });

            close_.Create("Story Flow Close Add Destination");
            close_.SetText("Cancel");
            close_.SetTooltip("Cancel without changing the route.");
            close_.OnClick([this](const wi::gui::EventArgs&)
            {
                SetMode(Mode::Closed);
            });

            for (wi::gui::Widget* widget : {
                static_cast<wi::gui::Widget*>(&destinationName_),
                static_cast<wi::gui::Widget*>(&screenTemplate_),
                static_cast<wi::gui::Widget*>(&create_),
                static_cast<wi::gui::Widget*>(&adopt_),
                static_cast<wi::gui::Widget*>(&openSelected_),
                static_cast<wi::gui::Widget*>(&close_)})
            {
                widget->SetShadowRadius(4.0f);
            }

            SetMode(Mode::Closed);
            SetLayout(86.0f, 78.0f, 1280.0f);
        }

        void Attach(wi::gui::GUI& gui)
        {
            if (attached_) return;

            // Wicked renders registrations back-to-front. Register interactive
            // controls before the sheet so the sheet is behind its controls.
            gui.AddWidget(&close_);
            gui.AddWidget(&destinations_);
            gui.AddWidget(&openSelected_);
            gui.AddWidget(&adopt_);
            gui.AddWidget(&create_);
            gui.AddWidget(&screenTemplate_);
            gui.AddWidget(&destinationName_);
            gui.AddWidget(this);
            attached_ = true;
        }

        void Detach(wi::gui::GUI& gui)
        {
            if (!attached_) return;
            gui.RemoveWidget(&close_);
            gui.RemoveWidget(&destinations_);
            gui.RemoveWidget(&openSelected_);
            gui.RemoveWidget(&adopt_);
            gui.RemoveWidget(&create_);
            gui.RemoveWidget(&screenTemplate_);
            gui.RemoveWidget(&destinationName_);
            gui.RemoveWidget(this);
            attached_ = false;
        }

        void SetLayout(
            const float workspaceLeft,
            const float workspaceTop,
            const float viewportWidth)
        {
            anchorX_ = workspaceLeft;
            anchorY_ = workspaceTop;
            anchorWidth_ = viewportWidth;
            const float sheetWidth = std::clamp(viewportWidth - 36.0f, 360.0f, 520.0f);
            const float x = workspaceLeft + 18.0f;
            const float y = workspaceTop + 16.0f;
            SetPos(XMFLOAT2(x, y));
            SetSize(XMFLOAT2(sheetWidth, 154.0f));

            close_.SetPos(XMFLOAT2(x + sheetWidth - 88.0f, y + 12.0f));
            close_.SetSize(XMFLOAT2(72.0f, 24.0f));

            destinationName_.SetPos(XMFLOAT2(x + 18.0f, y + 48.0f));
            destinationName_.SetSize(XMFLOAT2(sheetWidth - 36.0f, 28.0f));
            screenTemplate_.SetPos(XMFLOAT2(x + 18.0f, y + 84.0f));
            screenTemplate_.SetSize(XMFLOAT2(sheetWidth - 36.0f, 28.0f));

            const float buttonY = y + 118.0f;
            create_.SetPos(XMFLOAT2(x + 18.0f, buttonY));
            create_.SetSize(XMFLOAT2(96.0f, 26.0f));
            adopt_.SetPos(XMFLOAT2(x + 122.0f, buttonY));
            adopt_.SetSize(XMFLOAT2(132.0f, 26.0f));
            openSelected_.SetPos(XMFLOAT2(x + sheetWidth - 148.0f, buttonY));
            openSelected_.SetSize(XMFLOAT2(130.0f, 26.0f));
            if (mode_ == Mode::Connect) UpdateChoice();
        }

        struct Choice
        {
            bridge::FlowRoute route;
            bridge::StableId destination;
            bridge::FlowNodeKind kind = bridge::FlowNodeKind::GameStart;
            std::string name;
        };

        bool Connecting() const { return mode_ == Mode::Connect; }

        void Offer(const bridge::FlowRoute& route, const bridge::StoryFlowAuthoringModel& model)
        {
            const auto* source = model.FindNode(route.sourceNodeId);
            if (!source) return;
            choice_ = {};
            choice_.route = route;
            caption_ = source->name + "  /  " + (route.outcome == bridge::GameStartOutcome ? "Start" : route.outcome);
            current_.clear();
            if (auto* existing = model.FindNode(route.destinationNodeId)) current_ = existing->name;
            destinations_.ClearItems();
            options_.clear();
            auto add = [this](std::string label, bridge::FlowNodeKind kind, bridge::StableId target = {})
            {
                destinations_.AddItem(label);
                options_.emplace_back(kind, std::move(target));
            };
            using Kind = bridge::FlowNodeKind;
            add("Choose a destination...", Kind::GameStart);
            add("+ New screen", Kind::Screen);
            add("+ New level", Kind::Level);
            add("+ Ending   /   Complete game", Kind::CompleteGame);
            add("+ Ending   /   Return to main menu", Kind::ReturnToMainMenu);
            add("+ Ending   /   Quit game", Kind::Quit);
            for (const auto& node : model.Nodes())
            {
                if (node.kind == Kind::GameStart || bridge::IsStarterPlayerHud(node) ||
                    node.screenPathHint == "Content/Screens/Loading.renegade-screen" ||
                    node.id == route.destinationNodeId || node.id == source->id) continue;
                const char* prefix = node.kind == Kind::Screen ? "Screen" :
                    node.kind == Kind::Level ? "Level" : "Ending";
                add(std::string(prefix) + "   /   " + node.name, node.kind, node.id);
            }
            destinations_.SetSelectedWithoutCallback(0);
            destinationName_.SetValue("");
            titleDraft_ = {};
            SetMode(Mode::Connect);
        }

        bool TakeChoice(Choice& result)
        {
            if (!Connecting() || !confirm_) return false;
            confirm_ = false;
            const int index = destinations_.GetSelected();
            if (index < 1 || size_t(index) >= options_.size()) return false;
            choice_.kind = options_[index].first;
            choice_.destination = options_[index].second;
            choice_.name = LiveName();
            if (NeedsName() && choice_.name.find_first_not_of(" \t\r\n") == std::string::npos)
            {
                destinationName_.SetPlaceholder("Enter a name before creating the destination");
                return false;
            }
            result = choice_;
            SetMode(Mode::Closed);
            return true;
        }

        void SetMode(const Mode mode)
        {
            if (mode != mode_)
            {
                confirm_ = false;
                destinations_.SetVisible(false);
                destinations_.SetEnabled(false);
                if (Connecting())
                {
                    choice_ = {};
                    destinationName_.SetValue("");
                    destinationName_.SetPlaceholder("Destination name...");
                    create_.SetTooltip("Create this destination and add it to the Journey.");
                    SetSize({GetSize().x, 154});
                }
                mode_ = mode;
                SetLayout(anchorX_, anchorY_, anchorWidth_);
            }
            if (mode == Mode::Screen && titleDraft_.text.empty() &&
                titleDraft_.UseTemplate(DefaultTitle(selectedTemplate_)))
                destinationName_.SetValue(titleDraft_.text);
            mode_ = mode;
            const bool active = workspaceActive_ && mode_ != Mode::Closed;
            SetVisible(active);
            SetEnabled(active);
            destinationName_.SetVisible(active);
            destinationName_.SetEnabled(active);
            screenTemplate_.SetVisible(active && mode_ == Mode::Screen);
            screenTemplate_.SetEnabled(active && mode_ == Mode::Screen);
            create_.SetVisible(active);
            create_.SetEnabled(active);
            create_.SetText(mode_ == Mode::Screen ? "CREATE SCREEN" : "CREATE LEVEL");
            adopt_.SetVisible(active);
            adopt_.SetEnabled(active);
            openSelected_.SetVisible(active);
            openSelected_.SetEnabled(active && CanOpenSelection());
            close_.SetVisible(active);
            close_.SetEnabled(active);
            if (Connecting()) UpdateChoice();
        }

        void SetWorkspaceActive(const bool active)
        {
            workspaceActive_ = active;
            SetMode(mode_);
        }

        void Toggle(const Mode mode)
        {
            SetMode(mode_ == mode ? Mode::Closed : mode);
        }

        void SetSelectedNode(bridge::StableId nodeId, const Mode destinationMode)
        {
            selectedNodeId_ = std::move(nodeId);
            selectedNodeMode_ = destinationMode;
            const bool active = workspaceActive_ && mode_ != Mode::Closed;
            openSelected_.SetEnabled(active && CanOpenSelection());
        }

        void Clear()
        {
            selectedNodeId_.clear();
            selectedNodeMode_ = Mode::Closed;
            destinationName_.SetValue("");
            titleDraft_ = {};
            SetMode(Mode::Closed);
        }

        [[nodiscard]] bool IsOpen() const noexcept
        {
            return mode_ != Mode::Closed;
        }

        void OnCreateLevel(std::function<void(const std::string&)> callback)
        {
            createLevel_ = std::move(callback);
        }

        void OnAdoptLevel(std::function<void(const std::string&)> callback)
        {
            adoptLevel_ = std::move(callback);
        }

        void OnAdoptScreen(std::function<void()> callback) { adoptScreen_ = std::move(callback); }

        void OnCreateScreen(std::function<void(
            const std::string&, bridge::StoryFlowScreenTemplate)> callback)
        {
            createScreen_ = std::move(callback);
        }

        void OnOpenSelected(
            std::function<void(const bridge::StableId&)> callback)
        {
            openSelectedCallback_ = std::move(callback);
        }

        void Render(
            const wi::Canvas&,
            const wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible()) return;

            wi::image::Params shadow(
                translation.x + 4.0f,
                translation.y + 7.0f,
                scale.x,
                scale.y,
                wi::Color(0, 0, 0, 118));
            shadow.blendFlag = wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(nullptr, shadow, cmd);

            wi::image::Params surface(
                translation.x,
                translation.y,
                scale.x,
                scale.y,
                wi::Color(36, 37, 43, 255));
            surface.blendFlag = wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(nullptr, surface, cmd);

            if (Connecting())
            {
                auto clip = [](const std::string& value) {
                    if (value.size() <= 46) return value;
                    size_t end = 43;
                    while (end && (value[end]&0xc0) == 0x80) --end;
                    return value.substr(0, end) + "...";
                };
                DrawLabel(current_.empty() ? "Connect an action" : "Change destination",
                    translation.x + 18, translation.y + 12, 16, wi::Color(255,153,75,255), cmd);
                DrawLabel(clip(caption_), translation.x + 18, translation.y + 39,
                    13, wi::Color(243,243,245,255), cmd);
                DrawLabel(current_.empty() ? "No destination yet" : "Currently goes to " + clip(current_),
                    translation.x + 18, translation.y + 59, 12, wi::Color(194,197,207,255), cmd);
                DrawLabel(NeedsName() ? "Saves the new file and pending flow edits." :
                    "Choose where this action leads.",
                    translation.x + 18, translation.y + 175, 11, wi::Color(194,197,207,255), cmd);
                return;
            }
            DrawLabel("ADD DESTINATION", translation.x + 18.0f,
                translation.y + 15.0f, 10, wi::Color(239, 242, 243, 255), cmd);
            DrawLabel(mode_ == Mode::Screen ? "SCREEN" : "LEVEL",
                translation.x + 148.0f, translation.y + 17.0f, 7,
                wi::Color(104, 180, 229, 255), cmd);
        }

        const char* GetWidgetTypeName() const override
        {
            return "RenegadeStoryFlowDestinationComposer";
        }

    private:
        static std::string DefaultTitle(const bridge::StoryFlowScreenTemplate value)
        {
            switch (value)
            {
            case bridge::StoryFlowScreenTemplate::Title: return "Main Menu";
            case bridge::StoryFlowScreenTemplate::Options: return "Options";
            case bridge::StoryFlowScreenTemplate::Loading: return "Loading";
            case bridge::StoryFlowScreenTemplate::Pause: return "Pause";
            case bridge::StoryFlowScreenTemplate::Failure: return "Failure";
            case bridge::StoryFlowScreenTemplate::Victory: return "Victory";
            case bridge::StoryFlowScreenTemplate::SaveLoad: return "Save Load";
            case bridge::StoryFlowScreenTemplate::Credits: return "Credits";
            default: return "Screen";
            }
        }

        [[nodiscard]] bool CanOpenSelection() const noexcept
        {
            return !selectedNodeId_.empty() && selectedNodeMode_ == mode_;
        }

        [[nodiscard]] std::string LiveName()
        {
            const std::string live = destinationName_.GetCurrentInputValue();
            return live;
        }

        static void DrawLabel(
            const std::string& value,
            const float x,
            const float y,
            const int size,
            const wi::Color color,
            const wi::graphics::CommandList cmd)
        {
            wi::font::Params params(
                x, y, size,
                wi::font::WIFALIGN_LEFT,
                wi::font::WIFALIGN_TOP,
                color,
                wi::Color::Transparent());
            params.bolden = 0.12f;
            wi::font::Draw(value, params, cmd);
        }

        bool NeedsName() const
        {
            const int selected = destinations_.GetSelected();
            return selected == 1 || selected == 2;
        }
        void UpdateChoice()
        {
            const auto p = GetPos();
            const float width = GetSize().x;
            SetSize({width, 208});
            const bool active = workspaceActive_ && Connecting();
            destinations_.SetVisible(active);
            destinations_.SetEnabled(active);
            destinations_.SetPos({p.x + 18, p.y + 84});
            destinations_.SetSize({width - 36, 28});
            destinationName_.SetVisible(active && NeedsName());
            destinationName_.SetEnabled(active && NeedsName());
            destinationName_.SetPos({p.x + 78, p.y + 125});
            destinationName_.SetSize({width - 96, 28});
            adopt_.SetVisible(false);
            openSelected_.SetVisible(false);
            create_.SetEnabled(active && destinations_.GetSelected() > 0);
            create_.SetTooltip("Only the selected action will change.");
            create_.SetText(NeedsName() ? "Create and connect" : current_.empty() ? "Connect" : "Change destination");
            create_.SetPos({p.x + width - 177, p.y + 167});
            create_.SetSize({159, 29});
        }
        float anchorX_ = 96, anchorY_ = 192, anchorWidth_ = 800;
        bool confirm_ = false;
        Choice choice_;
        std::string caption_, current_;
        RenegadeComboBox destinations_;
        std::vector<std::pair<bridge::FlowNodeKind, bridge::StableId>> options_;
        RenegadeTextInputField destinationName_;
        RenegadeComboBox screenTemplate_;
        RenegadeButton create_;
        RenegadeButton adopt_;
        RenegadeButton openSelected_;
        RenegadeButton close_;
        Mode mode_ = Mode::Closed;
        Mode selectedNodeMode_ = Mode::Closed;
        bridge::StoryFlowScreenTemplate selectedTemplate_ =
            bridge::StoryFlowScreenTemplate::Title;
        bridge::StableId selectedNodeId_;
        StoryFlowTitleDraft titleDraft_;
        std::function<void(const std::string&)> createLevel_;
        std::function<void(const std::string&)> adoptLevel_;
        std::function<void()> adoptScreen_;
        std::function<void(
            const std::string&, bridge::StoryFlowScreenTemplate)> createScreen_;
        std::function<void(const bridge::StableId&)> openSelectedCallback_;
        bool attached_ = false;
        bool workspaceActive_ = false;
    };
}
