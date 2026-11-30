#pragma once
#include "renegade/bridge/InventoryService.h"
#include <cstdint>
#include <random>
#include <string>
#include <vector>
#include <utility>

namespace renegade::bridge {

enum class LootSource { Container, CharacterDeath, Spawn };

struct LootEntry {
    std::string itemId;
    unsigned chancePercent = 100;
    unsigned minimumQuantity = 1;
    unsigned maximumQuantity = 1;
};

struct InventoryLootTable {
    LootSource source = LootSource::Container;
    std::vector<LootEntry> entries;
};

inline bool ValidateLootEntries(const InventoryLootTable& table, std::string& error) {
    if (table.entries.empty() || table.entries.size() > 64) {
        error = "A loot table requires between one and 64 entries.";
        return false;
    }
    for (const auto& entry : table.entries) {
        if (entry.itemId.empty() || entry.itemId.size() > 256 || entry.chancePercent > 100 ||
            !entry.minimumQuantity || entry.minimumQuantity > entry.maximumQuantity ||
            entry.maximumQuantity > 1000) {
            error = "A loot entry has an invalid item, chance or quantity range.";
            return false;
        }
    }
    error.clear();
    return true;
}

// An empty, already-rolled container stays present in the level's inventory snapshot.
inline InventoryResult RollLootContainer(InventoryService& inventory, const std::string& containerId,
        const InventoryLootTable& table, std::mt19937& random, std::string& error) {
    if (inventory.FindContainer(containerId)) {
        error.clear();
        return InventoryResult::Success;
    }
    if (!ValidateLootEntries(table,error)) return InventoryResult::InvalidArgument;
    InventoryService staged = inventory;
    auto result = staged.CreateContainer(containerId);
    if (result != InventoryResult::Success) {
        error = "Could not create the loot container.";
        return result;
    }
    auto roll = random;
    for (const auto& entry : table.entries) {
        if (!staged.FindDefinition(entry.itemId)) {
            error = "Unknown catalogue item in loot table: " + entry.itemId;
            return InventoryResult::NotFound;
        }
        if (entry.chancePercent == 0 ||
            std::uniform_int_distribution<unsigned>(1,100)(roll) > entry.chancePercent) continue;
        const auto quantity = std::uniform_int_distribution<unsigned>(
            entry.minimumQuantity,entry.maximumQuantity)(roll);
        result = staged.Add(containerId,entry.itemId,quantity);
        if (result != InventoryResult::Success) {
            error = "The loot container could not hold the rolled items.";
            return result;
        }
    }
    inventory = std::move(staged);
    random = roll;
    error.clear();
    return InventoryResult::Success;
}
} // namespace renegade::bridge
