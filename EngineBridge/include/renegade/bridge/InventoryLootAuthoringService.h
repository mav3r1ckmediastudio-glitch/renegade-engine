#pragma once
#include <set>
#include "renegade/bridge/IdentityService.h"
#include "renegade/bridge/InventoryLootTable.h"
#include "renegade/bridge/SceneComponentService.h"

namespace renegade::bridge {
inline constexpr const char* InventoryLootTableKey = "renegade.inventory.loot.table";

bool ReadInventoryLootTable(const wi::scene::Scene& scene, wi::ecs::Entity entity,
    InventoryLootTable& table, std::string& error);

bool CollectInventoryLootEquipment(const wi::scene::Scene& scene,
    const std::string& projectRoot, const StableId& projectId,
    std::set<StableId>& equipment, std::string& error);

class SetInventoryLootTableCommand final : public ICommand {
public:
    SetInventoryLootTableCommand(wi::scene::Scene& scene, wi::ecs::Entity entity, InventoryLootTable table);
    bool Execute() override;
    void Undo() override;
private:
    wi::scene::Scene& scene_;
    wi::ecs::Entity entity_;
    InventoryLootTable table_;
    wi::scene::MetadataComponent before_;
    bool hadMetadata_ = false;
    std::string id_;
};
}
