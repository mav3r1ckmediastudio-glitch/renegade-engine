#include "../cmake/RenegadeFrameScheduling.h"
#include "../cmake/RenegadeTerrainPages.h"
#include "wiTerrain.h"
#include "renegade/bridge/StaticObjectService.h"
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include "../cmake/RenegadeShadowSpace.h"
#include "renegade/bridge/RuntimeWorkerPolicy.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>

#include "renegade/bridge/CommandService.h"
#include "renegade/bridge/RenderSettingsService.h"
#include "renegade/bridge/SceneService.h"

namespace
{
    int Fail(const char* message)
    {
        std::cerr << "FAIL: " << message << '\n';
        return 1;
    }

    bool NearlyEqual(const float left, const float right)
    {
        return std::abs(left - right) <= 0.0001f;
    }
}

int main()
{
    using namespace renegade::bridge;

    {
        using Atlas = wi::terrain::VirtualTextureAtlas;
        using Tile = Atlas::Tile;
        using renegade::scheduling::TerrainPages;
        TerrainPages pages;
        Atlas atlas;
        atlas.physical_tile_count_x = 16;
        atlas.physical_tile_count_y = 16;
        atlas.physical_tiles.resize(256);
        std::array<Tile, 512> tiles{};
        std::array<std::uint16_t, 512> gpu{}, expected{};
        std::array<std::array<std::uint16_t, 512>, 2> staging{};
        std::uint64_t pass = 0;
        int destinations[2]{};
        auto* destination = &destinations[0];

        auto assign = [&](unsigned index, unsigned physical) {
            tiles[index] = {std::uint8_t(physical % 16), std::uint8_t(physical / 16)};
            atlas.physical_tiles[physical].last_used = &tiles[index];
            pages.Assigned(index);
        };
        auto step = [&](bool changed, int copies, int entries, bool record = true) {
            auto& slot = staging[++pass % 2];
            slot.fill(0xfefe); // No valid data carried over from this or any earlier slot.
            for (std::size_t i = 0; i < tiles.size(); ++i)
                expected[i] = atlas.check_tile_resident(tiles[i]) ? std::uint16_t(tiles[i]) : 0xffff;
            pages.Prepare(atlas, tiles.data(), tiles.size(), destination, slot.data(), pass, changed);
            for (std::size_t i = 0; i < tiles.size(); ++i)
                if (std::uint16_t(tiles[i]) != expected[i]) return false;
            if (!record) return true;
            bool valid = true;
            int commands = 0, written = 0;
            pages.Record([&] {
                ++commands;
                written += int(gpu.size());
                gpu = slot;
            }, [&](std::uint64_t offset, std::uint64_t bytes) {
                if (!bytes || offset % 2 || bytes % 2 || offset + bytes > sizeof(gpu))
                {
                    valid = false;
                    return;
                }
                ++commands;
                written += int(bytes / 2);
                std::memcpy(gpu.data() + offset / 2, slot.data() + offset / 2, std::size_t(bytes));
            });
            return valid && gpu == expected && (copies < 0 || commands == copies) &&
                (entries < 0 || written == entries);
        };

        assign(511, 1);
        if (!step(true, 1, 512) || !step(false, 0, 0) || !step(false, 0, 0))
            return Fail("Terrain initialisation or idle page copies failed");
        assign(0, 2);
        assign(1, 3);
        assign(1, 4);
        assign(9, 5);
        if (!step(true, 2, 3)) return Fail("Duplicate or adjacent terrain page updates failed");
        assign(7, 1); // Also evicts the last entry.
        if (!step(true, 2, 2)) return Fail("Old terrain tile owner was retained");
        atlas.physical_tiles[5].last_used = nullptr;
        ++pass; // Inactive texture while another chunk reclaimed the physical tile.
        if (!step(false, 1, 1)) return Fail("Inactive terrain missed an eviction");
        assign(17, 6);
        if (!step(true, 0, 0, false) || !step(false, 1, 512))
            return Fail("Skipped copy lost a terrain update");
        destination = &destinations[1];
        if (!step(false, 1, 512)) return Fail("Replacement terrain buffer did not initialise");
        pages.Reset();
        if (!step(false, 1, 512)) return Fail("Reused terrain residency retained old state");
        for (unsigned i = 0; i < 65; ++i) assign(100 + 2 * i, 100 + i);
        if (!step(true, 1, 512) || !step(false, 0, 0))
            return Fail("Fragmented terrain edit fallback failed");

        // Exercise long rotations with deterministic collisions and ownership changes.
        std::uint32_t seed = 17;
        for (unsigned frame = 0; frame < 512; ++frame)
        {
            for (unsigned j = 0; j < frame % 19; ++j)
            {
                seed = seed * 1664525u + 1013904223u;
                assign((seed >> 16) % 512, (seed >> 5) % 256);
            }
            if (!step(frame % 19 != 0, -1, -1, frame % 23 != 0))
                return Fail("Incremental terrain pages diverged from the full table");
        }
    }

    {
        using namespace renegade::mobility;
        CreatorModelImportRecipe recipe, restored;
        std::string json, error;
        for (bool value : {true,false})
        {
            recipe.staticObject = value;
            if (!SerializeCreatorModelImportOptions(recipe,json,error) ||
                !ParseCreatorModelImportOptions(json,restored,error) || restored.staticObject != value)
                return Fail("Static import choice failed to round trip");
        }
        if (!ParseCreatorModelImportOptions("{}",restored,error) || restored.staticObject ||
            ParseCreatorModelImportOptions("{\"static_object\":1}",restored,error))
            return Fail("Static import option was not backward compatible or type safe");

        auto level = std::make_unique<wi::scene::Scene>();
        auto& s = *level;
        auto add = [&] {
            const auto id = wi::ecs::CreateEntity();
            s.transforms.Create(id);
            const auto mesh = wi::ecs::CreateEntity();
            s.meshes.Create(mesh);
            s.objects.Create(id).meshID = mesh;
            return id;
        };
        const auto wall = add(), gate = add(), body = add(), script = add(), animated = add();
        const auto transient = add();
        s.metadatas.Create(transient).runtimeProjectionOnly = true;
        if (StaticObjectTarget(s, transient) || StaticObjectCommand(s,{transient},true).Count())
            return Fail("Transient projection accepted a persistent edit");
        s.rigidbodies.Create(body).mass = 1;
        s.scripts.Create(script);
        s.animations.Create(wi::ecs::CreateEntity()).channels.resize(1);
        s.animations[0].channels[0].target = animated;
        CommandService history;
        auto explicitOff = std::make_unique<StaticObjectCommand>(s,std::vector<Entity>{gate},false);
        if (!history.Execute(std::move(explicitOff))) return Fail("Dynamic override failed");
        auto detect = std::make_unique<StaticObjectCommand>(s);
        if (detect->Count() != 1 || !history.Execute(std::move(detect)) ||
            Choice(s,wall) != true || Choice(s,gate) != false || StaticObjectCommand(s).Count() ||
            !history.Undo() || s.metadatas.Contains(wall) || Choice(s,wall) || !history.Redo() || Choice(s,wall) != true)
            return Fail("Static detection, exclusions or Undo/Redo failed");
        const std::vector<Entity> both{wall,gate,gate};
        if (!InspectStaticObjects(s,both).Mixed() ||
            !history.Execute(std::make_unique<StaticObjectCommand>(s,both,true)) ||
            InspectStaticObjects(s,both).Mixed() || !history.Undo() || Choice(s,gate) != false)
            return Fail("Static multi-edit failed");
        wi::Archive file;
        file.SetReadModeAndResetPos(false);
        wi::ecs::EntitySerializer writer;
        s.Entity_Serialize(file,writer,wall);
        file.SetReadModeAndResetPos(true);
        wi::ecs::EntitySerializer reader;
        auto reopened = std::make_unique<wi::scene::Scene>();
        const auto restoredId = reopened->Entity_Serialize(file,reader);
        if (Choice(*reopened,restoredId) != true) return Fail("Static reload failed");

        const auto parent = wi::ecs::CreateEntity();
        s.transforms.Create(parent);
        s.layers.Create(parent).layerMask = 3;
        s.layers.Create(wall);
        s.hierarchy.Create(wall).parentID = parent;
        StaticObjectCommand off(s,{parent},false);
        if (!off.Execute() || Choice(s,wall) != false) return Fail("Parent override failed");
        off.Undo();
        if (Choice(s,wall) != true) return Fail("Parent override undo lost child choice");
        s.hierarchy.GetComponent(wall)->parentID = gate;
        if (Choice(s,wall) != false) return Fail("Reparent missed the new dynamic parent");
    }

    // Compare with the native predicate, including order, all the way
    // through an edit, an absent light, a reorder and scene replacement.
    {
        using Space = renegade::scheduling::ShadowSpace;
        Space space;
        std::vector<Space::Box> boxes;
        for (unsigned i=0;i<2048;++i)
        {
            const float x=float((i*137)%2048);
            boxes.emplace_back(XMFLOAT3{x,-1,-1},XMFLOAT3{x+0.5f,1,1});
        }
        const Space::Sphere lamp({6,0,0},4);
        auto check = [&](const Space::Sphere& light)
        {
            if (!space.Update(boxes.data(),boxes.size(),2)) return false;
            const auto& picked=space.Select(0,light);
            std::vector<uint32_t> expected;
            for (uint32_t i=0;i<boxes.size();++i)
                if (light.intersects(boxes[i])) expected.push_back(i);
            return expected==picked.objects;
        };
        if (!check(lamp) || space.lights[0].skipped==0 ||
            !check(lamp) || space.lights[0].tested+space.lights[0].skipped!=boxes.size())
            return Fail("Spatial selection missed current shadow bounds");
        std::swap(boxes[0],boxes[15]);
        boxes[5]=Space::Box({4,-1,-1},{5,1,1});
        if (!check(lamp) || space.lights[0].tested+space.lights[0].skipped!=boxes.size())
            return Fail("Shadow caster motion invalidated the wrong bounds");
        const Space::Sphere moved({1400,0,0},15);
        if (!check(moved) || !check(Space::Sphere({1400,0,0},2)))
            return Fail("Light movement or range change left a stale caster");
        boxes.back()=boxes[5];
        if (!space.Update(boxes.data(),boxes.size(),2) || !check(lamp))
            return Fail("Re-entering light did not refresh");
        boxes.erase(boxes.begin()+1);
        if (!check(lamp)) return Fail("Shadow caster delete failed");
        boxes.emplace_back(XMFLOAT3{2,-1,-1},XMFLOAT3{4,1,1});
        if (!check(lamp)) return Fail("Shadow caster insert failed");
        for (auto& b:boxes) b=Space::Box({110,-1,-1},{111,1,1});
        if (!check(lamp) || !space.lights[0].objects.empty())
            return Fail("Same-size scene replacement kept old casters");
        boxes[6]=Space::Box();
        if (space.Update(boxes.data(),boxes.size(),2))
            return Fail("Invalid bounds bypassed native fallback");
        boxes[6]=Space::Box({4,-1,-1},{5,1,1});
        if (!check(lamp) || space.Update(nullptr,0,0))
            return Fail("Shadow selection recovery failed");
    }

    // Feed synthetic CPU layouts in reverse discovery order. Only a contiguous
    // high-performance prefix can be addressed by the pinned worker bindings.
    const auto workerLimit = [](unsigned count, unsigned fast)
    {
        WorkerTopology topology;
        for (unsigned i = count; i > 0; --i)
            if (!topology.Add(0, i - 1, i <= fast ? 2 : 0))
                return 0u;
        return topology.Limit(count);
    };
    if (workerLimit(32, 16) != 15 || workerLimit(20, 12) != 11 ||
        workerLimit(64, 24) != 23 || workerLimit(32, 32) || workerLimit(12, 4) ||
        workerLimit(8, 0) || workerLimit(0, 0))
        return Fail("Automatic worker selection failed on hybrid or uniform CPUs");
    WorkerTopology mixed;
    if (mixed.Add(1, 0, 0) || mixed.Add(0, 64, 1) || mixed.Limit(65))
        return Fail("Unsupported processor group or index accepted");
    for (unsigned i = 0; i < 8; ++i)
        if (!mixed.Add(0, i, i == 5 ? 0 : 1))
            return Fail("Could not create mixed processor layout");
    if (mixed.Add(0, 0, 1) || mixed.Limit(8) || mixed.Limit(9))
        return Fail("Duplicate, interleaved or partial processor layout accepted");
    mixed.classes[0] = 0;
    if (mixed.Limit(8))
        return Fail("Efficiency-first processor layout accepted");

    const auto defaults = DefaultRenderSettings();
    if (defaults.schemaVersion != RenderSettingsSchemaVersion ||
        defaults.tonemap != RenderTonemap::ACES ||
        !NearlyEqual(defaults.exposure, 1.0f) ||
        !defaults.colorGradingEnabled || !defaults.bloomEnabled || defaults.eyeAdaptationEnabled ||
        defaults.antiAliasing != AntiAliasingMode::Off ||
        defaults.motionBlurEnabled || !defaults.depthOfFieldEnabled ||
        defaults.sharpenEnabled || defaults.chromaticAberrationEnabled ||
        !defaults.ditherEnabled || !defaults.verticalSyncEnabled)
    {
        return Fail("Gate 5 defaults do not match the documented baseline");
    }

    auto malformed = defaults;
    malformed.schemaVersion = 99;
    malformed.tonemap = static_cast<RenderTonemap>(99);
    malformed.antiAliasing = static_cast<AntiAliasingMode>(99);
    malformed.exposure = std::numeric_limits<float>::quiet_NaN();
    malformed.brightness = -100.0f;
    malformed.contrast = 100.0f;
    malformed.hdrCalibration = -100.0f;
    malformed.saturation = 100.0f;
    malformed.bloomThreshold = 1000.0f;
    malformed.eyeAdaptationKey = 100.0f;
    malformed.eyeAdaptationRate = 100.0f;
    malformed.depthOfFieldStrength = 1000.0f;
    malformed.motionBlurStrength = 1000.0f;
    malformed.sharpenAmount = 100.0f;
    malformed.chromaticAberrationAmount = 1000.0f;
    const auto safe = SanitizeRenderSettings(malformed);
    if (safe.schemaVersion != RenderSettingsSchemaVersion ||
        safe.tonemap != RenderTonemap::ACES ||
        safe.antiAliasing != AntiAliasingMode::Off ||
        !NearlyEqual(safe.exposure, defaults.exposure) ||
        !NearlyEqual(safe.brightness, -1.0f) ||
        !NearlyEqual(safe.contrast, 2.0f) ||
        !NearlyEqual(safe.saturation, 2.0f) ||
        !NearlyEqual(safe.hdrCalibration, 0.0f) ||
        !NearlyEqual(safe.bloomThreshold, 10.0f) ||
        !NearlyEqual(safe.eyeAdaptationKey, 0.5f) ||
        !NearlyEqual(safe.eyeAdaptationRate, 4.0f) ||
        !NearlyEqual(safe.depthOfFieldStrength, 20.0f) ||
        !NearlyEqual(safe.motionBlurStrength, 400.0f) ||
        !NearlyEqual(safe.sharpenAmount, 4.0f) ||
        !NearlyEqual(safe.chromaticAberrationAmount, 40.0f))
    {
        return Fail("Gate 5 render state sanitization is not deterministic");
    }

    SceneService scenes;
    if (FindRenderSettingsCarrier(scenes.GetScene()) != wi::ecs::INVALID_ENTITY ||
        HasRenderSettingsChange(defaults, CaptureRenderSettings(scenes.GetScene())))
    {
        return Fail("fresh scene did not resolve to deterministic Gate 5 defaults");
    }

    auto parallel = defaults;
    parallel.parallelRenderingEnabled = true;
    if (defaults.parallelRenderingEnabled || !HasRenderSettingsChange(defaults, parallel) ||
        !SanitizeRenderSettings(parallel).parallelRenderingEnabled)
        return Fail("Parallel rendering must be opt-in and independently editable");

    // VSync-only edits must survive change detection and command history.
    auto uncapped = defaults;
    uncapped.verticalSyncEnabled = false;
    if (!HasRenderSettingsChange(defaults, uncapped))
        return Fail("VSync-only edit was ignored");
    int requestedVSync = -1;
    auto subscription = wi::eventhandler::Subscribe(wi::eventhandler::EVENT_SET_VSYNC,
        [&](uint64_t value) { requestedVSync = int(value); });
    ApplyVerticalSync(false);
    if (requestedVSync != 0) return Fail("Uncapped presentation request was not forwarded");
    ApplyVerticalSync(true);
    if (requestedVSync != 1) return Fail("VSync presentation request was not forwarded");

    auto authored = defaults;
    authored.verticalSyncEnabled = false;
    authored.parallelRenderingEnabled = true;
    authored.tonemap = RenderTonemap::Uchimura;
    authored.exposure = 1.75f;
    authored.brightness = 0.12f;
    authored.contrast = 1.25f;
    authored.saturation = 0.85f;
    authored.hdrCalibration = 1.5f;
    authored.colorGradingEnabled = false;
    authored.bloomEnabled = false;
    authored.bloomThreshold = 2.4f;
    authored.eyeAdaptationEnabled = true;
    authored.eyeAdaptationKey = 0.2f;
    authored.eyeAdaptationRate = 2.0f;
    authored.antiAliasing = AntiAliasingMode::MSAA4X;
    authored.depthOfFieldEnabled = false;
    authored.depthOfFieldStrength = 18.0f;
    authored.motionBlurEnabled = true;
    authored.motionBlurStrength = 42.0f;
    authored.sharpenEnabled = true;
    authored.sharpenAmount = 0.7f;
    authored.chromaticAberrationEnabled = true;
    authored.chromaticAberrationAmount = 3.5f;
    authored.ditherEnabled = false;

    // Enabling Wicked eye adaptation allocates a GPU luminance buffer.
    // This console regression intentionally has no graphics device, so keep
    // the same authored object/contract but temporarily disable only that
    // resource-owning toggle while verifying the live native RenderPath.
    authored.eyeAdaptationEnabled = false;
    const bool planarReflectionsBeforeHeadless = authored.planarReflectionsEnabled;
    authored.ambientOcclusion = RenderAmbientOcclusion::Off;
    authored.ssgiEnabled = false;
    authored.ssrEnabled = false;
    authored.planarReflectionsEnabled = false;

    wi::RenderPath3D nativePath;
    ApplyRenderSettingsToPath(nativePath, authored, false);
    if (!RenderSettingsMatchPath(nativePath, authored))
        return Fail("Gate 5 authored state did not reach the native Wicked RenderPath");

    // A scheduling-only edit must invalidate the RenderPath fast path.
    auto serial = authored;
    serial.parallelRenderingEnabled = false;
    if (RenderSettingsMatchPath(nativePath, serial) ||
        !renegade::scheduling::UseWorkers(1024, 4) ||
        renegade::scheduling::UseWorkers(1023, 4) ||
        renegade::scheduling::UseWorkers(1024, 3))
        return Fail("Parallel rendering selection or small-scene fallback failed");
    ApplyRenderSettingsToPath(nativePath, serial, false);
    if (!RenderSettingsMatchPath(nativePath, serial) ||
        renegade::scheduling::UseWorkers(10000, 16) ||
        RenderSettingsMatchPath(nativePath, authored))
        return Fail("Switching back to compatibility left parallel work enabled");
    ApplyRenderSettingsToPath(nativePath, authored, false);

    constexpr std::array<AntiAliasingMode, 6> aaModes = {
        AntiAliasingMode::Off,
        AntiAliasingMode::FXAA,
        AntiAliasingMode::TAA,
        AntiAliasingMode::MSAA2X,
        AntiAliasingMode::MSAA4X,
        AntiAliasingMode::MSAA8X,
    };
    for (const auto mode : aaModes)
    {
        auto aaState = authored;
        aaState.antiAliasing = mode;
        ApplyRenderSettingsToPath(nativePath, aaState, false);
        if (!RenderSettingsMatchPath(nativePath, aaState))
            return Fail("Gate 5 AA mode did not reach the native Wicked RenderPath");
    }

    // Restore the creator-authored resource-owning state before persistence,
    // WISCENE and Undo/Redo coverage. Real Studio owner testing exercises the
    // enabled GPU path.
    authored.eyeAdaptationEnabled = true;
    authored.planarReflectionsEnabled = planarReflectionsBeforeHeadless;

    if (!WriteRenderSettings(scenes.GetScene(), authored))
        return Fail("could not persist authored Gate 5 render settings");

    const auto carrier = FindRenderSettingsCarrier(scenes.GetScene());
    const auto captured = CaptureRenderSettings(scenes.GetScene());
    if (carrier == wi::ecs::INVALID_ENTITY ||
        !HasRenderSettingsChange(defaults, captured) ||
        HasRenderSettingsChange(authored, captured))
    {
        return Fail("Gate 5 persisted state did not round-trip through Metadata");
    }

    // The serialized carrier is an implementation detail, not a creator-facing
    // Hierarchy entity. SceneService already filters the reserved internal prefix.
    if (!scenes.ListEntities().empty())
        return Fail("Gate 5 render-settings carrier leaked into the creator hierarchy");

    // Prove the exact native Metadata carrier survives Wicked entity archive
    // serialization, which is the same component serializer used by WISCENE.
    wi::Archive snapshot;
    snapshot.SetReadModeAndResetPos(false);
    wi::ecs::EntitySerializer writeSerializer;
    scenes.GetScene().Entity_Serialize(snapshot, writeSerializer, carrier);

    wi::scene::Scene restoredScene;
    snapshot.SetReadModeAndResetPos(true);
    wi::ecs::EntitySerializer readSerializer;
    restoredScene.Entity_Serialize(snapshot, readSerializer);
    const auto restored = CaptureRenderSettings(restoredScene);
    if (HasRenderSettingsChange(authored, restored))
        return Fail("Gate 5 Metadata carrier did not survive native entity serialization");

    // Fresh-scene command: execution creates the carrier, Undo removes it so
    // the old scene remains byte-semantically free of Gate 5 state, and Redo
    // recreates it. The callback is the renderer-independent Studio seam.
    SceneService commandScenes;
    CommandService commands;
    RenderSettingsState applied = defaults;
    int applyCount = 0;
    auto apply = [&](const RenderSettingsState& state)
    {
        applied = state;
        ++applyCount;
    };

    if (!commands.Execute(std::make_unique<SetRenderSettingsCommand>(
            commandScenes.GetScene(), authored, apply)) ||
        !commands.IsDirty() || applyCount != 1 ||
        HasRenderSettingsChange(authored, applied) ||
        FindRenderSettingsCarrier(commandScenes.GetScene()) == wi::ecs::INVALID_ENTITY)
    {
        return Fail("Gate 5 render-settings command did not execute cleanly");
    }

    if (!commands.Undo() || applyCount != 2 ||
        HasRenderSettingsChange(defaults, applied) ||
        FindRenderSettingsCarrier(commandScenes.GetScene()) != wi::ecs::INVALID_ENTITY)
    {
        return Fail("Gate 5 Undo did not restore a carrier-free default scene");
    }

    if (!commands.Redo() || applyCount != 3 ||
        HasRenderSettingsChange(authored, CaptureRenderSettings(commandScenes.GetScene())))
    {
        return Fail("Gate 5 Redo did not restore the authored render state");
    }

    const auto undoCount = commands.UndoCount();
    if (commands.Execute(std::make_unique<SetRenderSettingsCommand>(
            commandScenes.GetScene(), authored, apply)) ||
        commands.UndoCount() != undoCount)
    {
        return Fail("Gate 5 no-op edit polluted command history");
    }

    // Existing-carrier command Undo must preserve the carrier and restore its
    // exact prior values rather than removing it.
    SceneService existingScenes;
    auto existing = defaults;
    existing.tonemap = RenderTonemap::Reinhard;
    existing.antiAliasing = AntiAliasingMode::TAA;
    existing.exposure = 0.65f;
    if (!WriteRenderSettings(existingScenes.GetScene(), existing))
        return Fail("could not seed existing Gate 5 state");

    CommandService existingCommands;
    if (!existingCommands.Execute(std::make_unique<SetRenderSettingsCommand>(
            existingScenes.GetScene(), authored)) ||
        !existingCommands.Undo() ||
        FindRenderSettingsCarrier(existingScenes.GetScene()) == wi::ecs::INVALID_ENTITY ||
        HasRenderSettingsChange(existing, CaptureRenderSettings(existingScenes.GetScene())))
    {
        return Fail("Gate 5 Undo did not preserve pre-existing render state");
    }

    std::cout << "Phase 5 Gate 5 render settings tests passed\n";
    return 0;
}
