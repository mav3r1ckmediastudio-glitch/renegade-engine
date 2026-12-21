#pragma once

#include "RenegadeStoryFlowJourneyRole.h"
#include "renegade/bridge/StoryFlowJourneyModel.h"
#include "renegade/bridge/StoryFlowLayoutService.h"
#include <algorithm>
#include <map>

namespace renegade::studio
{
    inline bool AutomaticOverlay(const bridge::StoryFlowNodeView& node)
    {
        return bridge::IsStarterPlayerHud(node) ||
            (node.kind == bridge::FlowNodeKind::Screen &&
             node.screenPathHint == "Content/Screens/Loading.renegade-screen");
    }

    // Reuse the canonical traversal for default order. The storyboard edits
    // only the presentation of stable IDs. Graph and play retain every exit.
    class StoryFlowJourneyTimeline final
    {
        using Card = bridge::StoryFlowJourneyCard;
        using Track = bridge::StoryFlowJourneyTrack;
        using Id = bridge::StableId;
        using Role = JourneyBranchRole;
        std::vector<Card> cards_;
        std::vector<Track> tracks_;
        std::vector<Role> roles_;
        std::unordered_map<Id, std::size_t> lookup_;

        void Append(Card card)
        {
            auto& track = tracks_.back();
            card.trackIndex = track.index;
            card.sequenceIndex = track.cardNodeIds.size();
            card.columnIndex = track.startColumn + card.sequenceIndex;
            track.cardNodeIds.push_back(card.nodeId);
            lookup_.emplace(card.nodeId, cards_.size());
            cards_.push_back(std::move(card));
        }

        static Role BranchRole(const bridge::StoryFlowNodeView& node,
            const bridge::StoryFlowAuthoringModel& model)
        {
            if (AutomaticOverlay(node)) return Role::Overlay;
            if (!node.reachableFromStart) return Role::Detached;
            if (node.kind == bridge::FlowNodeKind::Quit) return Role::Failure;
            if (node.kind == bridge::FlowNodeKind::Level ||
                node.kind == bridge::FlowNodeKind::CompleteGame) return Role::Main;
            // Prefer specific incoming actions over generic next/back links.
            for (const auto& id : node.incomingRouteIds)
            {
                if (const auto* route = model.FindRoute(id))
                {
                    const auto role = JourneyRoleForOutcome(route->outcome);
                    if (role != Role::Custom && role != Role::Main) return role;
                    if (route->outcome == "new_game" || route->outcome == "level.complete")
                        return Role::Main;
                }
            }
            // Nested stock settings often receive only generic "more" or
            // "targets" actions. Their document name identifies that family.
            if (node.kind == bridge::FlowNodeKind::Screen &&
                JourneyRoleForOutcome(node.screenPathHint) == Role::Options)
                return Role::Options;
            return Role::Custom;
        }

    public:
        // A library card is a visual reference only. The prefix cannot
        // collide with a governed node ID. Only the document ID is saved.
        static Id LibraryKey(const Id& id) { return "screen/" + id; }
        static bool IsLibraryKey(const Id& key) { return key.rfind("screen/", 0) == 0; }

        enum class Change { Include, Exclude, Earlier, Later };
        static bool Eligible(const bridge::StoryFlowNodeView& node)
        {
            return node.kind == bridge::FlowNodeKind::Level ||
                node.kind == bridge::FlowNodeKind::Screen;
        }
        void Clear()
        {
            cards_.clear();
            tracks_.clear();
            lookup_.clear();
            roles_.clear();
        }
        const auto& Cards() const noexcept { return cards_; }
        const auto& Tracks() const noexcept { return tracks_; }
        Role TrackRole(std::size_t index) const noexcept { return roles_[index]; }
        const Card* FindCard(const Id& id) const noexcept
        {
            const auto it = lookup_.find(id);
            return it == lookup_.end() ? nullptr : &cards_[it->second];
        }

        bool Build(const bridge::StoryFlowAuthoringModel& model,
            const bridge::StoryFlowLayoutDocument& layout, std::string& error)
        {
            Clear();
            bridge::StoryFlowJourneyModel canonical;
            if (!canonical.Build(model, error)) return false;
            std::unordered_map<Id, std::int32_t> ranks;
            for (const auto& item : layout.journeyCards)
                if (item.storyOrder != 0) ranks.emplace(item.nodeId, item.storyOrder);
            // The supplied title is a starting suggestion only. Never insert
            // a new default into a timeline somebody has already arranged.
            const bool useStarterTitle = ranks.empty();
            std::vector<Card> main;
            std::map<Role, std::vector<Card>> branches;
            for (const auto& card : canonical.Cards())
            {
                const auto& node = *model.FindNode(card.nodeId);
                const auto it = ranks.find(card.nodeId);
                const bool title = useStarterTitle && node.kind == bridge::FlowNodeKind::Screen &&
                    node.screenPathHint == "Content/Screens/Title.renegade-screen";
                const bool include = it == ranks.end()
                    ? (node.kind == bridge::FlowNodeKind::Level || title) && node.reachableFromStart
                    : it->second > 0;
                if (include && Eligible(node))
                {
                    main.push_back(card);
                    if (it == ranks.end()) ranks.emplace(card.nodeId, title ? 0 : INT32_MAX);
                }
                else branches[BranchRole(node, model)].push_back(card);
            }
            for (const auto& [document, rank] : layout.journeyLibraryOrder)
            {
                const auto id = LibraryKey(document);
                ranks.emplace(id, rank);
                main.push_back({id, 0, 0, 0, true});
            }
            std::stable_sort(main.begin(), main.end(), [&](const Card& a, const Card& b)
            {
                return ranks.at(a.nodeId) < ranks.at(b.nodeId);
            });
            // Keep track zero even when the author starts with a blank timeline.
            tracks_.emplace_back().mainTrack = true;
            roles_.push_back(Role::Main);
            for (const auto& card : main) Append(card);
            for (const auto role : {Role::Custom, Role::LoadSave, Role::Options,
                     Role::Main, Role::Failure, Role::Overlay, Role::Detached})
            {
                constexpr std::size_t rowCapacity = 6;
                for (const auto& card : branches[role])
                {
                    if (tracks_.back().mainTrack || roles_.back() != role ||
                        tracks_.back().cardNodeIds.size() == rowCapacity)
                    {
                        auto& track = tracks_.emplace_back();
                        track.index = tracks_.size() - 1;
                        track.detached = role == Role::Detached;
                        track.startColumn = 1;
                        roles_.push_back(role);
                    }
                    Append(card);
                }
            }
            return true;
        }

        bool Arrange(const bridge::StoryFlowNodeView& node, Change change,
            bridge::StoryFlowLayoutDocument& layout) const
        {
            if (!Eligible(node)) return false;
            const bool pin = IsLibraryKey(node.id);
            if (tracks_.empty() || (!FindCard(node.id) && !(pin && change == Change::Include)))
                return false;
            auto ids = tracks_.front().cardNodeIds;
            auto it = std::find(ids.begin(), ids.end(), node.id);
            if (change == Change::Include)
            {
                if (it != ids.end()) return false;
                ids.push_back(node.id);
            }
            else
            {
                if (it == ids.end()) return false;
                if (change == Change::Exclude) ids.erase(it);
                else if (change == Change::Earlier && it != ids.begin())
                    std::iter_swap(it, it - 1);
                else if (change == Change::Later && it + 1 != ids.end())
                    std::iter_swap(it, it + 1);
                else return false;
            }
            std::unordered_map<Id, std::int32_t> order;
            for (std::size_t i = 0; i < ids.size(); ++i)
                order.emplace(ids[i], static_cast<std::int32_t>(i + 1));
            if (change == Change::Exclude) order.emplace(node.id, -1);
            if (pin)
            {
                if (change == Change::Exclude) layout.journeyLibraryOrder.erase(node.screenDocumentId);
                else layout.journeyLibraryOrder.emplace(node.screenDocumentId, 1);
            }
            for (auto& [document, rank] : layout.journeyLibraryOrder)
                rank = order.at(LibraryKey(document));
            for (auto& card : layout.journeyCards)
            {
                const auto found = order.find(card.nodeId);
                if (found != order.end()) card.storyOrder = found->second;
            }
            return true;
        }
    };
}
