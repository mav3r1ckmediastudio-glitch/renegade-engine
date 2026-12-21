#include "renegade/bridge/ParticleStarterEffects.h"
#include "renegade/bridge/AssetRegistryService.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

using namespace renegade::bridge;
namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    unsigned failures = 0;
    std::string error;
    auto check = [&](bool ok, const std::string& test) {
        if (!ok) { ++failures; std::cerr << test << " failed. " << error << '\n'; }
        error.clear();
        return ok;
    };
    const auto root = fs::temp_directory_path() / ("particle-starters-" + GenerateStableId());
    struct Cleanup { fs::path dir; ~Cleanup(){ std::error_code ec; fs::remove_all(dir, ec); } } cleanup{root};
    fs::create_directories(root / "Content");
    fs::create_directories(root / "SourceAssets");
    fs::create_directories(root / "Intermediate/Transactions");
    const auto project = GenerateStableId();
    AssetRegistry registry;
    registry.projectId = project;
    if (!check(WriteAssetRegistry(root.string(), registry).success, "fresh project")) return 1;
    ParticleStarterEffects stock;
    stock.Load((root / "Missing/TextureLibrary").string(), error);
    check(!error.empty() && stock.effects.empty(), "missing installation warning");
    stock.Load(argv[1], error);
    if (!check(error.empty() && stock.effects.size() == 8 && stock.textures.size() == 10, "installed collection"))
        return 1;
    check(ListParticleEffects(root.string(), project, error).empty() && error.empty(), "empty project");
    std::map<std::string, size_t> expected = {{"Brazier Fire",6},{"Candle Flame",1},{"Embers",3},
        {"Ground Mist",1},{"Heat Shimmer",1},{"Smoke",1},{"Steam",1},{"Swirling Leaves",3}};
    for (const auto& item : stock.effects)
    {
        check(item.layers.size() == expected[item.name] && expected.erase(item.name) == 1, item.name);
        auto draft = item;
        if (!check(stock.Adopt(root.string(), project, draft, error), "adopt " + item.name)) continue;
        check(draft.id.empty() && !item.id.empty(), "new identity");
        if (item.name == "Brazier Fire" || item.name == "Embers")
            check(draft.fields.size() == 2, "preserve movement fields");
        if (item.name == "Candle Flame")
            check(draft.layers.front().playback == ParticlePlayback::StationaryLoop, "stationary candle");
        if (item.name == "Heat Shimmer")
            check(!draft.layers.front().extraTextures[0].empty(), "distortion binding");
        for (const auto& layer : draft.layers)
        {
            auto validate = [&](const StableId& id) {
                if (id.empty()) return;
                PreparedMaterialTextureAsset prepared;
                check(!stock.textures.count(id) && PrepareMaterialTextureAsset(root.string(), project, id, prepared, error),
                    "project-owned image " + item.name);
            };
            validate(layer.texture);
            for (const auto& id : layer.extraTextures) validate(id);
        }
        check(SaveParticleEffect(root.string(), project, draft, true, error) && draft.id != item.id, "save copy");
        const auto id = draft.id;
        check(SaveParticleEffect(root.string(), project, draft, false, error) && draft.id == id, "update copy");
    }
    check(expected.empty(), "all eight names");
    check(ReadAssetRegistry(root.string(), project, registry, error), "read registry");
    const auto count = registry.records.size();
    auto another = stock.effects.front();
    check(stock.Adopt(root.string(), project, another, error) &&
        ReadAssetRegistry(root.string(), project, registry, error) && registry.records.size() == count,
        "reuse project images");
    stock = {};
    check(ListParticleEffects(root.string(), project, error).size() == 8 && error.empty(), "reopen without library");
    std::ofstream(root / "Content/Particles/broken.rparticle") << "bad preset";
    check(ListParticleEffects(root.string(), project, error).size() == 8 && !error.empty(), "malformed neighbour");
    return failures ? 1 : 0;
}
