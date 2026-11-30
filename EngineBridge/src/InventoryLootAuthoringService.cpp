#include "renegade/bridge/InventoryLootAuthoringService.h"
#include "renegade/bridge/IdentityService.h"
#include "json.hpp"
#include "renegade/bridge/InventoryItemCatalogueService.h"
#include "renegade/bridge/DependencyService.h"
#include <utility>

namespace renegade::bridge {
namespace {
const char* SourceName(LootSource source) {
    switch (source) {
        case LootSource::CharacterDeath: return "character";
        case LootSource::Spawn: return "spawn";
        case LootSource::Container: return "container";
    }
    return "";
}
}
bool ReadInventoryLootTable(const wi::scene::Scene& scene, wi::ecs::Entity entity,
        InventoryLootTable& table, std::string& error) {
    const auto* metadata = scene.metadatas.GetComponent(entity);
    if (!metadata || !metadata->string_values.has(InventoryLootTableKey)) {
        table = {};
        error.clear();
        return true;
    }
    try {
        const auto doc = nlohmann::json::parse(metadata->string_values.get(InventoryLootTableKey));
        const auto source = doc.at("source").get<std::string>();
        InventoryLootTable loaded;
        if (source == "spawn") loaded.source = LootSource::Spawn;
        else if (source == "character") loaded.source = LootSource::CharacterDeath;
        else if (source != "container") throw std::runtime_error("Unknown loot source.");
        const auto& rows = doc.at("entries");
        if (doc.at("version") != 1 || !rows.is_array() || rows.size() > 64)
            throw std::runtime_error("Unsupported loot table.");
        for (const auto& row : rows) {
            for (const auto* key : {"chance","min","max"}) {
                if (!row.at(key).is_number_unsigned() || row.at(key).get<std::uint64_t>() > 1000)
                    throw std::runtime_error("Invalid loot quantity or chance.");
            }
            loaded.entries.push_back({row.at("item").get<std::string>(),row.at("chance").get<unsigned>(),
                row.at("min").get<unsigned>(),row.at("max").get<unsigned>()});
        }
        if (!ValidateLootEntries(loaded,error)) return false;
        table = std::move(loaded);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool CollectInventoryLootEquipment(const wi::scene::Scene& scene,
    const std::string& projectRoot, const StableId& projectId,
    std::set<StableId>& equipment, std::string& error) {
    InventoryItemCatalogue catalogue;
    bool loaded = false;
    for (size_t i = 0; i < scene.metadatas.GetCount(); ++i) {
        if (!scene.metadatas[i].string_values.has(InventoryLootTableKey)) continue;
        if (!loaded) {
            const auto path = ResolveDependencyPath(projectRoot, "Content/Gameplay/Inventory.renegade-items");
            if (!path.accepted || !path.exists) { error = "Cannot resolve the loot item catalogue."; return false; }
            if (!ReadInventoryItemCatalogue(path.absolutePath, projectId, catalogue, error)) return false;
            loaded = true;
        }
        InventoryLootTable table;
        if (!ReadInventoryLootTable(scene, scene.metadatas.GetEntity(i), table, error)) return false;
        for (const auto& row : table.entries) {
            const auto* item = FindInventoryAuthoringItem(catalogue, row.itemId);
            if (!item) { error = "Unknown loot catalogue item: " + row.itemId; return false; }
            if (!item->equipmentAssetId.empty()) equipment.insert(item->equipmentAssetId);
        }
    }
    return true;
}

SetInventoryLootTableCommand::SetInventoryLootTableCommand(wi::scene::Scene& scene,
        wi::ecs::Entity entity, InventoryLootTable table)
    : scene_(scene), entity_(entity), table_(std::move(table)) {}

bool SetInventoryLootTableCommand::Execute() {
    if (!scene_.transforms.Contains(entity_)) return false;
    auto* metadata = scene_.metadatas.GetComponent(entity_);
    hadMetadata_ = metadata != nullptr;
    if (metadata) before_ = *metadata;
    if (table_.entries.empty()) {
        if (!metadata || !metadata->string_values.has(InventoryLootTableKey)) return false;
        metadata->string_values.erase(InventoryLootTableKey);
        return true;
    }
    std::string error;
    if (!ValidateLootEntries(table_,error) ||
        (table_.source == LootSource::CharacterDeath && !scene_.characters.Contains(entity_))) return false;
    const auto currentId = PersistentEntityId(scene_,entity_);
    if (!currentId.empty() && !IsValidStableId(currentId)) return false;
    if (currentId.empty()) {
        if (id_.empty()) id_ = GenerateStableId();
        if (!AssignPersistentEntityId(scene_,entity_,id_,error)) return false;
    }
    metadata = scene_.metadatas.GetComponent(entity_);
    if (!metadata) metadata = &scene_.metadatas.Create(entity_);
    auto rows = nlohmann::json::array();
    for (const auto& row : table_.entries)
        rows.push_back({{"item",row.itemId},{"chance",row.chancePercent},
            {"min",row.minimumQuantity},{"max",row.maximumQuantity}});
    metadata->string_values.set(InventoryLootTableKey,nlohmann::json{
        {"version",1},{"source",SourceName(table_.source)},{"entries",std::move(rows)}}.dump());
    return true;
}

void SetInventoryLootTableCommand::Undo() {
    if (!hadMetadata_) scene_.metadatas.Remove(entity_);
    else if (auto* metadata = scene_.metadatas.GetComponent(entity_)) *metadata = before_;
}
}
