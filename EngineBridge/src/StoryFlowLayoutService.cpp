#include "renegade/bridge/StoryFlowLayoutService.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <unordered_map>
#include <utility>

#include "json.hpp"

namespace renegade::bridge
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr float DefaultColumnSpacing = 360.0f;
        constexpr float DefaultRowSpacing = 220.0f;
        constexpr float MinimumZoom = 0.05f;
        constexpr float MaximumZoom = 8.0f;
        constexpr float MaximumCoordinateMagnitude = 10000000.0f;

        bool IsFiniteCoordinate(const float value) noexcept
        {
            return std::isfinite(value) &&
                std::abs(value) <= MaximumCoordinateMagnitude;
        }

        bool HasOnlyKeys(
            const nlohmann::json& object,
            const std::set<std::string>& allowed)
        {
            if (!object.is_object())
                return false;
            for (auto iterator = object.begin(); iterator != object.end(); ++iterator)
            {
                if (allowed.find(iterator.key()) == allowed.end())
                    return false;
            }
            return true;
        }

        bool ReadFiniteFloat(
            const nlohmann::json& object,
            const char* key,
            float& value,
            std::string& error)
        {
            if (!object.contains(key) || !object.at(key).is_number())
            {
                error = std::string("Story Flow layout '") + key +
                    "' must be numeric.";
                return false;
            }
            value = object.at(key).get<float>();
            if (!std::isfinite(value))
            {
                error = std::string("Story Flow layout '") + key +
                    "' must be finite.";
                return false;
            }
            return true;
        }

        void RemoveWithoutThrow(const fs::path& path)
        {
            std::error_code ignored;
            fs::remove(path, ignored);
        }

        bool ReadCanvas(
            const nlohmann::json& object,
            StoryFlowCanvasLayout& canvas,
            std::string& error)
        {
            if (!object.is_object() ||
                !HasOnlyKeys(object, {"pan_x", "pan_y", "zoom"}) ||
                !ReadFiniteFloat(object, "pan_x", canvas.panX, error) ||
                !ReadFiniteFloat(object, "pan_y", canvas.panY, error) ||
                !ReadFiniteFloat(object, "zoom", canvas.zoom, error))
            {
                if (error.empty())
                    error = "The Story Flow layout has invalid canvas state.";
                return false;
            }
            return true;
        }
    }

    const char* StoryFlowViewModeName(const StoryFlowViewMode mode) noexcept
    {
        switch (mode)
        {
        case StoryFlowViewMode::Journey: return "journey";
        case StoryFlowViewMode::Graph: return "graph";
        default: return "journey";
        }
    }

    std::string ResolveStoryFlowLayoutPath(
        const std::string& projectRoot,
        const StableId& flowDocumentId)
    {
        if (projectRoot.empty() || !IsValidStableId(flowDocumentId))
            return {};
        return (fs::u8path(projectRoot) /
            "Saved" /
            "EditorState" /
            "StoryFlow" /
            fs::u8path(flowDocumentId + StoryFlowLayoutExtension))
            .lexically_normal()
            .generic_u8string();
    }

    StoryFlowLayoutDocument BuildDeterministicStoryFlowLayout(
        const StoryFlowAuthoringModel& model,
        const StableId& projectId,
        const StableId& flowDocumentId)
    {
        StoryFlowLayoutDocument layout;
        layout.projectId = projectId;
        layout.flowDocumentId = flowDocumentId;
        layout.nodes.reserve(model.Nodes().size());
        layout.journeyCards.reserve(model.Nodes().size());
        for (const auto& node : model.Nodes())
        {
            layout.nodes.push_back({
                node.id,
                static_cast<float>(node.presentationColumn) * DefaultColumnSpacing,
                static_cast<float>(node.presentationRow) * DefaultRowSpacing,
            });
            layout.journeyCards.push_back({node.id, 0.0f, 0.0f});
        }
        // Keep the starter HUD visually grouped with its gameplay Level
        // instead of placing this intentionally unconnected overlay among
        // unreachable screens at the far edge of the Graph canvas.
        const auto level=std::find_if(model.Nodes().begin(),model.Nodes().end(),
            [](const auto& node){return node.kind==FlowNodeKind::Level;});
        const auto hud=std::find_if(model.Nodes().begin(),model.Nodes().end(),
            [](const auto& node){return IsStarterPlayerHud(node);});
        if(level!=model.Nodes().end() && hud!=model.Nodes().end())
        {
            const auto levelPosition=std::find_if(layout.nodes.begin(),layout.nodes.end(),
                [&](const auto& position){return position.nodeId==level->id;});
            const auto hudPosition=std::find_if(layout.nodes.begin(),layout.nodes.end(),
                [&](const auto& position){return position.nodeId==hud->id;});
            if(levelPosition!=layout.nodes.end() && hudPosition!=layout.nodes.end())
            {
                hudPosition->x=levelPosition->x;
                hudPosition->y=levelPosition->y+DefaultRowSpacing*2.0f;
            }
        }
        return layout;
    }

    bool ReconcileStoryFlowLayout(
        const StoryFlowAuthoringModel& model,
        const StableId& projectId,
        const StableId& flowDocumentId,
        StoryFlowLayoutDocument& layout,
        std::string& error)
    {
        if (!model.IsLoaded())
        {
            error = "Story Flow layout cannot be reconciled without a loaded Flow.";
            return false;
        }
        if (layout.projectId.empty() && layout.flowDocumentId.empty())
        {
            layout = BuildDeterministicStoryFlowLayout(
                model, projectId, flowDocumentId);
            error.clear();
            return true;
        }
        if (!ValidateStoryFlowLayout(
                layout, projectId, flowDocumentId, error))
        {
            return false;
        }

        std::unordered_map<StableId, StoryFlowNodeLayout> saved;
        saved.reserve(layout.nodes.size());
        for (const auto& item : layout.nodes)
            saved.emplace(item.nodeId, item);

        std::unordered_map<StableId, StoryFlowJourneyCardLayout> savedJourney;
        savedJourney.reserve(layout.journeyCards.size());
        for (const auto& item : layout.journeyCards)
            savedJourney.emplace(item.nodeId, item);

        StoryFlowLayoutDocument reconciled =
            BuildDeterministicStoryFlowLayout(model, projectId, flowDocumentId);
        reconciled.canvas = layout.canvas;
        reconciled.journeyCanvas = layout.journeyCanvas;
        reconciled.activeView = layout.activeView;
        reconciled.journeyLibraryOrder = layout.journeyLibraryOrder;
        for (auto& item : reconciled.nodes)
        {
            const auto found = saved.find(item.nodeId);
            if (found != saved.end())
            {
                item.x = found->second.x;
                item.y = found->second.y;
            }
        }
        for (auto& item : reconciled.journeyCards)
        {
            const auto found = savedJourney.find(item.nodeId);
            if (found != savedJourney.end())
            {
                item = found->second;
            }
            // Carry a library card's position across explicit adoption into Graph.
            const auto* node = model.FindNode(item.nodeId);
            if (node && node->kind == FlowNodeKind::Screen)
            {
                auto pinned = reconciled.journeyLibraryOrder.find(node->screenDocumentId);
                if (pinned != reconciled.journeyLibraryOrder.end())
                {
                    if (item.storyOrder == 0) item.storyOrder = pinned->second;
                    reconciled.journeyLibraryOrder.erase(pinned);
                }
            }
        }

        layout = std::move(reconciled);
        error.clear();
        return true;
    }

    bool ValidateStoryFlowLayout(
        const StoryFlowLayoutDocument& layout,
        const StableId& expectedProjectId,
        const StableId& expectedFlowDocumentId,
        std::string& error)
    {
        if (layout.formatIdentifier != StoryFlowLayoutFormat)
        {
            error = "The Story Flow layout has an unsupported format identifier.";
            return false;
        }
        if (layout.schemaVersion != StoryFlowLayoutDocument::CurrentSchemaVersion)
        {
            error = "Unsupported Story Flow layout schema version: " +
                std::to_string(layout.schemaVersion);
            return false;
        }
        if (!IsValidStableId(layout.projectId) ||
            (!expectedProjectId.empty() && layout.projectId != expectedProjectId))
        {
            error = "The Story Flow layout belongs to a different or invalid project.";
            return false;
        }
        if (!IsValidStableId(layout.flowDocumentId) ||
            (!expectedFlowDocumentId.empty() &&
             layout.flowDocumentId != expectedFlowDocumentId))
        {
            error = "The Story Flow layout belongs to a different or invalid Flow document.";
            return false;
        }
        if (!IsFiniteCoordinate(layout.canvas.panX) ||
            !IsFiniteCoordinate(layout.canvas.panY) ||
            !std::isfinite(layout.canvas.zoom) ||
            layout.canvas.zoom < MinimumZoom ||
            layout.canvas.zoom > MaximumZoom)
        {
            error = "The Story Flow layout contains invalid canvas state.";
            return false;
        }
        if (!IsFiniteCoordinate(layout.journeyCanvas.panX) ||
            !IsFiniteCoordinate(layout.journeyCanvas.panY) ||
            !std::isfinite(layout.journeyCanvas.zoom) ||
            layout.journeyCanvas.zoom < MinimumZoom ||
            layout.journeyCanvas.zoom > MaximumZoom)
        {
            error = "The Story Flow layout contains invalid Journey canvas state.";
            return false;
        }

        std::set<StableId> nodeIds;
        for (const auto& node : layout.nodes)
        {
            if (!IsValidStableId(node.nodeId) ||
                !nodeIds.insert(node.nodeId).second)
            {
                error = "The Story Flow layout contains a malformed or duplicate node ID.";
                return false;
            }
            if (!IsFiniteCoordinate(node.x) || !IsFiniteCoordinate(node.y))
            {
                error = "The Story Flow layout contains an invalid node position.";
                return false;
            }
        }

        std::set<StableId> journeyNodeIds;
        for (const auto& card : layout.journeyCards)
        {
            if (!IsValidStableId(card.nodeId) ||
                !journeyNodeIds.insert(card.nodeId).second)
            {
                error = "The Story Flow layout contains a malformed or duplicate Journey card ID.";
                return false;
            }
            if (!IsFiniteCoordinate(card.offsetX) ||
                !IsFiniteCoordinate(card.offsetY) || card.storyOrder < -1)
            {
                error = "The Story Flow layout contains an invalid Journey card offset.";
                return false;
            }
        }
        if (journeyNodeIds != nodeIds)
        {
            error = "Story Flow Graph nodes and Journey cards must reference the same semantic nodes.";
            return false;
        }

        for (const auto& [documentId, position] : layout.journeyLibraryOrder)
        {
            if (!IsValidStableId(documentId) || position <= 0)
            {
                error = "Invalid library screen in the Main Journey layout.";
                return false;
            }
        }
        error.clear();
        return true;
    }

    bool WriteStoryFlowLayout(
        const std::string& filePath,
        const StoryFlowLayoutDocument& layout,
        std::string& error)
    {
        if (filePath.empty())
        {
            error = "A Story Flow layout path is required.";
            return false;
        }
        if (!ValidateStoryFlowLayout(
                layout, layout.projectId, layout.flowDocumentId, error))
        {
            return false;
        }

        nlohmann::json root;
        root["format"] = layout.formatIdentifier;
        root["schema_version"] = layout.schemaVersion;
        root["project_id"] = layout.projectId;
        root["flow_document_id"] = layout.flowDocumentId;
        root["active_view"] = StoryFlowViewModeName(layout.activeView);
        root["canvas"] = {
            {"pan_x", layout.canvas.panX},
            {"pan_y", layout.canvas.panY},
            {"zoom", layout.canvas.zoom},
        };
        root["journey_canvas"] = {
            {"pan_x", layout.journeyCanvas.panX},
            {"pan_y", layout.journeyCanvas.panY},
            {"zoom", layout.journeyCanvas.zoom},
        };
        root["nodes"] = nlohmann::json::array();
        for (const auto& node : layout.nodes)
        {
            root["nodes"].push_back({
                {"node_id", node.nodeId},
                {"x", node.x},
                {"y", node.y},
            });
        }
        root["journey_cards"] = nlohmann::json::array();
        for (const auto& card : layout.journeyCards)
        {
            root["journey_cards"].push_back({
                {"node_id", card.nodeId},
                {"offset_x", card.offsetX},
                {"offset_y", card.offsetY},
            });
            auto& record = root["journey_cards"].back();
            if (card.storyOrder != 0) record["story_order"] = card.storyOrder;
            if (card.artworkHidden) record["artwork_hidden"] = true;
        }
        if (!layout.journeyLibraryOrder.empty())
            root["journey_library_order"] = layout.journeyLibraryOrder;
        const std::string content = root.dump();

        try
        {
            std::error_code pathError;
            const fs::path destination =
                fs::absolute(fs::u8path(filePath), pathError).lexically_normal();
            if (pathError || destination.filename().empty())
            {
                error = "Could not resolve the Story Flow layout path: " +
                    pathError.message();
                return false;
            }
            fs::create_directories(destination.parent_path(), pathError);
            if (pathError)
            {
                error = "Could not create the Story Flow layout folder: " +
                    pathError.message();
                return false;
            }

            const fs::path temporary = destination.parent_path() /
                fs::u8path(destination.filename().generic_u8string() +
                    ".tmp-" + GenerateStableId());
            const fs::path backup = destination.parent_path() /
                fs::u8path(destination.filename().generic_u8string() + ".bak");

            {
                std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
                if (!stream)
                {
                    error = "Could not create the Story Flow layout render file.";
                    return false;
                }
                stream.write(content.data(), static_cast<std::streamsize>(content.size()));
                stream.flush();
                if (!stream)
                {
                    RemoveWithoutThrow(temporary);
                    error = "Could not write complete Story Flow layout content.";
                    return false;
                }
            }

            const bool destinationExists = fs::exists(destination, pathError);
            if (pathError)
            {
                RemoveWithoutThrow(temporary);
                error = "Could not inspect the existing Story Flow layout: " +
                    pathError.message();
                return false;
            }

            if (destinationExists)
            {
                RemoveWithoutThrow(backup);
                fs::rename(destination, backup, pathError);
                if (pathError)
                {
                    RemoveWithoutThrow(temporary);
                    error = "Could not preserve the previous Story Flow layout: " +
                        pathError.message();
                    return false;
                }
            }

            fs::rename(temporary, destination, pathError);
            if (pathError)
            {
                RemoveWithoutThrow(temporary);
                if (destinationExists)
                {
                    std::error_code rollbackError;
                    fs::rename(backup, destination, rollbackError);
                }
                error = "Could not promote the Story Flow layout: " +
                    pathError.message();
                return false;
            }

            if (destinationExists)
                RemoveWithoutThrow(backup);
            error.clear();
            return true;
        }
        catch (const std::exception& exception)
        {
            error = std::string("Could not write Story Flow layout: ") +
                exception.what();
            return false;
        }
    }

    bool ReadStoryFlowLayout(
        const std::string& filePath,
        const StableId& expectedProjectId,
        const StableId& expectedFlowDocumentId,
        StoryFlowLayoutDocument& layout,
        std::string& error)
    {
        layout = {};
        try
        {
            std::ifstream stream(fs::u8path(filePath), std::ios::binary);
            if (!stream)
            {
                error = "Could not read Story Flow layout: " + filePath;
                return false;
            }
            const std::string content(
                (std::istreambuf_iterator<char>(stream)),
                std::istreambuf_iterator<char>());
            const nlohmann::json root = nlohmann::json::parse(content);
            if (!root.is_object() ||
                !root.contains("format") || !root.at("format").is_string() ||
                !root.contains("schema_version") ||
                !root.at("schema_version").is_number_unsigned() ||
                !root.contains("project_id") ||
                !root.at("project_id").is_string() ||
                !root.contains("flow_document_id") ||
                !root.at("flow_document_id").is_string() ||
                !root.contains("canvas") || !root.at("canvas").is_object() ||
                !root.contains("nodes") || !root.at("nodes").is_array())
            {
                error = "The Story Flow layout has an invalid root structure.";
                return false;
            }

            StoryFlowLayoutDocument parsed;
            parsed.formatIdentifier = root.at("format").get<std::string>();
            parsed.schemaVersion = root.at("schema_version").get<std::uint32_t>();
            parsed.projectId = root.at("project_id").get<std::string>();
            parsed.flowDocumentId = root.at("flow_document_id").get<std::string>();

            const bool schemaOne = parsed.schemaVersion == 1;
            const bool schemaTwo =
                parsed.schemaVersion == StoryFlowLayoutDocument::CurrentSchemaVersion;
            if (!schemaOne && !schemaTwo)
            {
                error = "Unsupported Story Flow layout schema version: " +
                    std::to_string(parsed.schemaVersion);
                return false;
            }

            const std::set<std::string> allowedRootKeys = schemaOne
                ? std::set<std::string>{
                    "format", "schema_version", "project_id",
                    "flow_document_id", "canvas", "nodes"}
                : std::set<std::string>{
                    "format", "schema_version", "project_id",
                    "flow_document_id", "active_view", "canvas", "nodes",
                "journey_canvas", "journey_cards", "journey_library_order"};
            if (!HasOnlyKeys(root, allowedRootKeys))
            {
                error = "The Story Flow layout has an invalid root structure.";
                return false;
            }

            if (!ReadCanvas(root.at("canvas"), parsed.canvas, error))
                return false;

            parsed.nodes.reserve(root.at("nodes").size());
            for (const auto& item : root.at("nodes"))
            {
                if (!HasOnlyKeys(item, {"node_id", "x", "y"}) ||
                    !item.contains("node_id") || !item.at("node_id").is_string())
                {
                    error = "The Story Flow layout contains an invalid node record.";
                    return false;
                }
                StoryFlowNodeLayout node;
                node.nodeId = item.at("node_id").get<std::string>();
                if (!ReadFiniteFloat(item, "x", node.x, error) ||
                    !ReadFiniteFloat(item, "y", node.y, error))
                {
                    return false;
                }
                parsed.nodes.push_back(std::move(node));
            }

            if (schemaOne)
            {
                parsed.schemaVersion = StoryFlowLayoutDocument::CurrentSchemaVersion;
                parsed.activeView = StoryFlowViewMode::Journey;
                parsed.journeyCanvas = {};
                parsed.journeyCards.reserve(parsed.nodes.size());
                for (const auto& node : parsed.nodes)
                    parsed.journeyCards.push_back({node.nodeId, 0.0f, 0.0f});
            }
            else
            {
                if (!root.contains("active_view") ||
                    !root.at("active_view").is_string() ||
                    !root.contains("journey_canvas") ||
                    !root.contains("journey_cards") ||
                    !root.at("journey_cards").is_array())
                {
                    error = "The Story Flow layout is missing Journey View state.";
                    return false;
                }
                const std::string activeView =
                    root.at("active_view").get<std::string>();
                if (activeView == "journey")
                    parsed.activeView = StoryFlowViewMode::Journey;
                else if (activeView == "graph")
                    parsed.activeView = StoryFlowViewMode::Graph;
                else
                {
                    error = "The Story Flow layout has an invalid active view.";
                    return false;
                }
                if (!ReadCanvas(
                        root.at("journey_canvas"), parsed.journeyCanvas, error))
                {
                    return false;
                }

            if (root.contains("journey_library_order"))
            {
                const auto& entries = root.at("journey_library_order");
                if (!entries.is_object())
                {
                    error = "Invalid Main Journey library records.";
                    return false;
                }
                for (auto it = entries.begin(); it != entries.end(); ++it)
                {
                    if (!it->is_number_integer() || *it < 1 || *it > INT32_MAX)
                    {
                        error = "Invalid Main Journey library card order.";
                        return false;
                    }
                    parsed.journeyLibraryOrder.emplace(it.key(), it->get<std::int32_t>());
                }
            }
                parsed.journeyCards.reserve(root.at("journey_cards").size());
                for (const auto& item : root.at("journey_cards"))
                {
                if (!HasOnlyKeys(item, {"node_id", "offset_x", "offset_y", "story_order", "artwork_hidden"}) ||
                        !item.contains("node_id") ||
                        !item.at("node_id").is_string())
                    {
                        error = "The Story Flow layout contains an invalid Journey card record.";
                        return false;
                    }
                    StoryFlowJourneyCardLayout card;
                    card.nodeId = item.at("node_id").get<std::string>();
                    if (!ReadFiniteFloat(item, "offset_x", card.offsetX, error) ||
                        !ReadFiniteFloat(item, "offset_y", card.offsetY, error))
                    {
                        return false;
                    }
                if (item.contains("story_order"))
                {
                    const auto& order = item.at("story_order");
                    if (!order.is_number_integer() || order < -1 || order > INT32_MAX)
                    {
                        error = "Invalid Main Journey card order.";
                        return false;
                    }
                    card.storyOrder = order.get<std::int32_t>();
                }
                if (item.contains("artwork_hidden"))
                {
                    if (!item.at("artwork_hidden").is_boolean())
                    {
                        error = "Invalid Journey artwork visibility.";
                        return false;
                    }
                    card.artworkHidden = item.at("artwork_hidden").get<bool>();
                }
                    parsed.journeyCards.push_back(std::move(card));
                }
            }

            if (!ValidateStoryFlowLayout(
                    parsed,
                    expectedProjectId,
                    expectedFlowDocumentId,
                    error))
            {
                return false;
            }

            layout = std::move(parsed);
            error.clear();
            return true;
        }
        catch (const std::exception& exception)
        {
            error = std::string("Could not parse Story Flow layout: ") +
                exception.what();
            return false;
        }
    }
}
