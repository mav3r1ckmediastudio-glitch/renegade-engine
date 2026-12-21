#pragma once
#include "renegade/bridge/FlowService.h"
#include "renegade/bridge/IdentityService.h"

namespace renegade::bridge
{
    // Work only on a candidate owned by the caller. Recheck the output at
    // confirmation so an old picker cannot replace a newer route or guess
    // which conditional branch to edit. Ordinary pin wiring remains separate.
    inline bool ConnectFlowDestination(FlowDocument& candidate, const FlowRoute& intent,
        const StableId& destination, bool level, std::string& error)
    {
        if (intent.sourceNodeId.empty() || intent.outcome.empty() || destination.empty())
        {
            error = "Choose an output and a destination.";
            return false;
        }
        FlowRoute* existing = nullptr;
        for (auto& route : candidate.routes)
        {
            if (route.sourceNodeId != intent.sourceNodeId || route.outcome != intent.outcome) continue;
            if (existing || !route.conditions.empty())
            {
                error = "Choose a specific conditional route in Graph.";
                return false;
            }
            existing = &route;
        }
        if ((existing && (existing->id != intent.id ||
             existing->destinationNodeId != intent.destinationNodeId)) ||
            (!existing && !intent.id.empty()))
        {
            error = "The route changed. Drag the output again.";
            return false;
        }
        if (!existing)
        {
            candidate.routes.emplace_back();
            existing = &candidate.routes.back();
            existing->id = GenerateStableId();
            existing->sourceNodeId = intent.sourceNodeId;
            existing->outcome = intent.outcome;
        }
        if (existing->destinationNodeId != destination)
        {
            existing->destinationNodeId = destination;
            existing->destinationEntry = level ? "player_entry" : "";
        }
        return true;
    }
}
