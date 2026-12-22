#include "renegade/bridge/GroundPaint.h"
#include "renegade/bridge/TerrainOperationProgress.h"
#include "renegade/bridge/TerrainService.h"
#include "renegade/bridge/RiverTerrainLayerService.h"
#include "renegade/bridge/ImpactSurface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <unordered_set>
#include <unordered_map>
#include <utility>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <thread>
#include "json.hpp"

namespace
{
    // Opt-in stage evidence, kept out of normal editor frame logging.
    struct TerrainStageTrace
    {
        const char* stage;
        std::chrono::steady_clock::time_point started;
        bool enabled;
        explicit TerrainStageTrace(const char* name) : stage(name),
            started(std::chrono::steady_clock::now()),
            enabled(std::getenv("RENEGADE_TERRAIN_TRACE") != nullptr) {}
        ~TerrainStageTrace()
        {
            if (!enabled) return;
            const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started).count();
            std::ofstream out("terrain-stage-timings.csv", std::ios::app);
            out << stage << ',' << us << '\n';
        }
    };

    namespace fs = std::filesystem;
    constexpr float Epsilon = 0.00001f;
    constexpr const char* TerrainHeightFloorOriginalKey =
        "renegade.terrain.authored-floor-original";

    constexpr const char* TerrainGeneratorRangeKey =
        "renegade.terrain.generator-range-reference.v1";

    // Affine rebasing preserves the original generator's absolute heights.
    // Existing chunks are never regenerated; later rings evaluate the same
    // height function inside the new encoding interval.
    bool RebaseGeneratorRange(wi::scene::Scene& scene,wi::terrain::Terrain& terrain,
        float targetMinimum)
    {
        using Json=nlohmann::json;
        auto* meta=scene.metadatas.GetComponent(terrain.terrainEntity);
        float baseMinimum=terrain.bottomLevel,baseMaximum=terrain.topLevel;
        std::size_t first=terrain.modifiers.size();
        bool hasPair=meta && meta->string_values.has(TerrainGeneratorRangeKey);
        try
        {
            if (hasPair)
            {
                const auto state=Json::parse(meta->string_values.get(TerrainGeneratorRangeKey));
                baseMinimum=state.at("minimum").get<float>();
                baseMaximum=state.at("maximum").get<float>();
                first=state.at("first").get<std::size_t>();
                const auto encoded=state.at("encoded_minimum").get<float>();
                if (first > terrain.modifiers.size() ||
                    terrain.modifiers.size()-first != 2 ||
                    !std::isfinite(encoded) || encoded>=baseMaximum ||
                    baseMaximum!=terrain.topLevel) return false;
                for (std::size_t i=0;i<2;++i)
                {
                    const auto& modifier=terrain.modifiers[first+i];
                    if (!modifier || modifier->type!=wi::terrain::Modifier::Type::Heightmap)
                        return false;
                    const auto* value=static_cast<const wi::terrain::HeightmapModifier*>(modifier.get());
                    const auto blend=i==0 ? wi::terrain::Modifier::BlendMode::Multiply
                        : wi::terrain::Modifier::BlendMode::Additive;
                    const float expected=i==0 ? (baseMaximum-baseMinimum)/(baseMaximum-encoded)
                        : (baseMinimum-encoded)/(baseMaximum-encoded);
                    if (value->blend!=blend || value->width!=1 || value->height!=1 ||
                        value->frequency!=0 || value->amount!=1 || value->data.size()!=1 ||
                        value->data[0]!=255 || !std::isfinite(value->weight) ||
                        std::abs(value->weight-expected)>.00001f) return false;
                }
            }
            else if (meta && meta->string_values.has(TerrainHeightFloorOriginalKey))
                baseMinimum=std::stof(meta->string_values.get(TerrainHeightFloorOriginalKey));
        }
        catch (...) {return false;}
        if (!std::isfinite(baseMinimum) || !std::isfinite(baseMaximum) ||
            baseMinimum>=baseMaximum || !std::isfinite(targetMinimum) ||
            targetMinimum>=baseMaximum) return false;
        if (targetMinimum==baseMinimum)
        {
            if (hasPair)
            {
                terrain.modifiers.resize(first);
                meta->string_values.erase(TerrainGeneratorRangeKey);
            }
            return true;
        }
        auto make=[&](wi::terrain::Modifier::BlendMode blend,float weight) {
            auto modifier=wi::allocator::make_shared<wi::terrain::HeightmapModifier>();
            modifier->width=modifier->height=1;modifier->data={255};
            modifier->amount=1;modifier->frequency=0;modifier->blend=blend;modifier->weight=weight;
            return modifier;
        };
        auto multiply=make(wi::terrain::Modifier::BlendMode::Multiply,
            (baseMaximum-baseMinimum)/(baseMaximum-targetMinimum));
        auto add=make(wi::terrain::Modifier::BlendMode::Additive,
            (baseMinimum-targetMinimum)/(baseMaximum-targetMinimum));
        if (hasPair) terrain.modifiers.resize(first);
        terrain.modifiers.push_back(std::move(multiply));
        terrain.modifiers.push_back(std::move(add));
        if (!meta) meta=&scene.metadatas.Create(terrain.terrainEntity);
        meta->string_values.set(TerrainGeneratorRangeKey,Json{
            {"minimum",baseMinimum},{"maximum",baseMaximum},{"first",first},
            {"encoded_minimum",targetMinimum}}.dump());
        return true;
    }

    bool CompleteNativeTerrainRing(wi::scene::Scene& scene,wi::terrain::Terrain& terrain,
        std::string& error)
    {
        const auto side=std::size_t(renegade::bridge::TerrainChunkCountPerSide(terrain.generation));
        const auto expected=side*side;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        wi::scene::CameraComponent camera;
        for (;;)
        {
            if (!terrain.IsGenerationStarted() || !terrain.modifiers_to_remove.empty())
            {error="Finish terrain initialisation before expanding";return false;}
            for (auto id:terrain.materialEntities)
                if (const auto* material=scene.materials.GetComponent(id);
                    material && material->IsDirty())
                {error="Finish applying terrain material changes before expanding";return false;}
            terrain.Generation_Update(camera); // native publication and generation; never restart
            while (terrain.IsGenerationBusy())
            {
                if (std::chrono::steady_clock::now()>=deadline)
                {terrain.Generation_Cancel();error="Terrain expansion exceeded its generation deadline";return false;}
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            bool ready=terrain.chunks.size()==expected;
            if (ready)
                for (const auto& item:terrain.chunks)
                    if (item.second.invalidated || !scene.meshes.Contains(item.second.entity))
                    {ready=false;break;}
            if (ready) return true;
            if (std::chrono::steady_clock::now()>=deadline)
            {error="Terrain expansion did not publish a complete resident ring";return false;}
        }
    }

    bool NearlyEqual(float left, float right) noexcept
    {
        return std::abs(left - right) <= Epsilon;
    }

    bool IsMeaningful(
        const renegade::bridge::TerrainState& before,
        const renegade::bridge::TerrainState& after) noexcept
    {
        return before.centerToCamera != after.centerToCamera ||
            before.removeDistantChunks != after.removeDistantChunks ||
            before.physics != after.physics ||
            before.tessellation != after.tessellation ||
            before.visibleChunkRadius != after.visibleChunkRadius ||
            before.propChunkRadius != after.propChunkRadius ||
            before.physicsChunkRadius != after.physicsChunkRadius ||
            !NearlyEqual(before.chunkScale, after.chunkScale) ||
            before.seed != after.seed ||
            !NearlyEqual(before.minimumHeight, after.minimumHeight) ||
            !NearlyEqual(before.maximumHeight, after.maximumHeight) ||
            !NearlyEqual(before.lowAltitudeBlend, after.lowAltitudeBlend) ||
            !NearlyEqual(before.baseBlend, after.baseBlend) ||
            !NearlyEqual(before.slopeBlend, after.slopeBlend) ||
            !NearlyEqual(before.lodBias, after.lodBias);
    }

    bool EntityExists(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity entity)
    {
        if (entity == wi::ecs::INVALID_ENTITY)
        {
            return false;
        }
        wi::unordered_set<wi::ecs::Entity> entities;
        scene.FindAllEntities(entities);
        return entities.count(entity) != 0;
    }

    std::string BundledDefaultGrassRoot()
    {
        const std::string executablePath = wi::helper::GetExecutablePath();
        if (!executablePath.empty())
        {
            return (fs::u8path(executablePath).parent_path() /
                    "Content" / "terrain" / "default_grass")
                       .lexically_normal()
                       .generic_u8string() +
                "/";
        }

        // The executable path is stable across native Open/Save dialogs. Keep
        // current_path only as a platform fallback; Windows dialogs can mutate
        // it and must never be the normal source of bundled terrain assets.
        return wi::helper::GetCurrentPath() +
            "/Content/terrain/default_grass/";
    }

    constexpr std::int64_t TerrainChunkStride =
        wi::terrain::chunk_width - 1;
    constexpr std::int64_t TerrainChunkHalfWidth =
        TerrainChunkStride / 2;

    struct TerrainGridKey
    {
        std::int64_t x = 0;
        std::int64_t z = 0;

        bool operator==(const TerrainGridKey& other) const noexcept
        {
            return x == other.x && z == other.z;
        }
    };

    struct TerrainGridKeyHash
    {
        std::size_t operator()(const TerrainGridKey& key) const noexcept
        {
            const auto x = static_cast<std::uint64_t>(key.x);
            const auto z = static_cast<std::uint64_t>(key.z);
            return static_cast<std::size_t>(
                (x * 0x9E3779B185EBCA87ull) ^
                (z + 0x9E3779B97F4A7C15ull + (x << 6u) + (x >> 2u)));
        }
    };

    struct TerrainVertexReference
    {
        wi::terrain::ChunkData* chunk = nullptr;
        wi::scene::MeshComponent* mesh = nullptr;
        std::size_t index = 0;
    };

    struct TerrainGridVertex
    {
        float height = 0.0f;
        XMFLOAT3 worldPosition = {};
        std::array<TerrainVertexReference, 4> references = {};
        std::size_t referenceCount = 0;
    };

    using TerrainGrid = std::unordered_map<
        TerrainGridKey,
        TerrainGridVertex,
        TerrainGridKeyHash>;

    TerrainGridKey GridKey(
        const wi::terrain::Chunk& chunk,
        const std::size_t vertexIndex) noexcept
    {
        const auto localX = static_cast<std::int64_t>(
            vertexIndex % wi::terrain::chunk_width);
        const auto localZ = static_cast<std::int64_t>(
            vertexIndex / wi::terrain::chunk_width);
        return {
            static_cast<std::int64_t>(chunk.x) * TerrainChunkStride +
                localX - TerrainChunkHalfWidth,
            static_cast<std::int64_t>(chunk.z) * TerrainChunkStride +
                localZ - TerrainChunkHalfWidth,
        };
    }

    TerrainGrid BuildTerrainGrid(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const XMFLOAT3* brushCenter = nullptr,
        const float brushRadius = 0.0f,
        const std::unordered_set<wi::ecs::Entity>* included = nullptr)
    {
        TerrainStageTrace trace("grid");
        TerrainGrid grid;
        std::size_t includedChunks = 0;
        const std::size_t reservedChunkCount = included ? included->size() : brushCenter == nullptr
            ? terrain.chunks.size()
            : std::min<std::size_t>(terrain.chunks.size(), 16);
        grid.reserve(reservedChunkCount * wi::terrain::vertexCount);

        for (auto& entry : terrain.chunks)
        {
            auto& chunk = entry.second;
            if(included && !included->count(chunk.entity)) continue;
            if (brushCenter != nullptr)
            {
                const float dx = chunk.sphere.center.x - brushCenter->x;
                const float dz = chunk.sphere.center.z - brushCenter->z;
                const float reach = brushRadius + chunk.sphere.radius +
                    terrain.chunk_scale * 2.0f;
                if (dx * dx + dz * dz > reach * reach)
                {
                    continue;
                }
            }
            auto* mesh = scene.meshes.GetComponent(chunk.entity);
            const auto* transform = scene.transforms.GetComponent(chunk.entity);
            if (mesh == nullptr || transform == nullptr ||
                mesh->vertex_positions.size() != wi::terrain::vertexCount)
            {
                continue;
            }

            ++includedChunks;
            const XMMATRIX world = transform->GetWorldMatrix();
            for (std::size_t index = 0;
                index < mesh->vertex_positions.size(); ++index)
            {
                auto& vertex = grid[GridKey(entry.first, index)];
                const auto& position = mesh->vertex_positions[index];
                XMFLOAT3 worldPosition;
                XMStoreFloat3(
                    &worldPosition,
                    XMVector3TransformCoord(XMLoadFloat3(&position), world));

                if (vertex.referenceCount == 0)
                {
                    vertex.height = position.y;
                    vertex.worldPosition = worldPosition;
                }
                else
                {
                    const float count = static_cast<float>(
                        vertex.referenceCount);
                    vertex.height =
                        (vertex.height * count + position.y) / (count + 1.0f);
                    vertex.worldPosition.y =
                        (vertex.worldPosition.y * count + worldPosition.y) /
                        (count + 1.0f);
                }
                if (vertex.referenceCount < vertex.references.size())
                {
                    vertex.references[vertex.referenceCount++] =
                        {&chunk, mesh, index};
                }
            }
        }
        if (trace.enabled)
        {
            std::size_t largestBucket = 0;
            for (std::size_t bucket = 0; bucket < grid.bucket_count(); ++bucket)
                largestBucket = std::max(largestBucket, grid.bucket_size(bucket));
            std::ofstream out("terrain-stage-timings.csv", std::ios::app);
            out << "grid_vertices," << grid.size() << '\n'
                << "grid_chunks," << includedChunks << '\n'
                << "grid_largest_bucket," << largestBucket << '\n';
            if (brushCenter != nullptr) out << "brush_x," << brushCenter->x << '\n' << "brush_z," << brushCenter->z << '\n';
        }
        return grid;
    }

    float GridHeight(
        const TerrainGrid& grid,
        const TerrainGridKey& key,
        const float fallback) noexcept
    {
        const auto found = grid.find(key);
        return found == grid.end() ? fallback : found->second.height;
    }

    void RefreshChunkPhysics(
        wi::terrain::Terrain& terrain,
        wi::terrain::ChunkData& chunk,
        wi::scene::MeshComponent& mesh);

    void UpdateTerrainChunkHeightData(
        wi::terrain::Terrain& terrain,
        wi::terrain::ChunkData& chunk,
        wi::scene::MeshComponent& mesh)
    {
        chunk.mesh_vertex_positions = mesh.vertex_positions.data();
        chunk.heightmap_data.resize(mesh.vertex_positions.size());
        const float heightRange = std::max(
            0.001f,
            terrain.topLevel - terrain.bottomLevel);
        for (std::size_t index = 0;
            index < mesh.vertex_positions.size(); ++index)
        {
            const float normalized = std::clamp(
                (mesh.vertex_positions[index].y - terrain.bottomLevel) /
                    heightRange,
                0.0f,
                1.0f);
            chunk.heightmap_data[index] = static_cast<std::uint16_t>(
                normalized * 65535.0f);
        }
        chunk.heightmap = {};
        terrain.CreateChunkRegionTexture(chunk);
    }

    void RebuildTerrainChunks(
        wi::terrain::Terrain& terrain,
        const TerrainGrid& grid,
        const std::unordered_set<wi::terrain::ChunkData*>& chunks,
        const bool refreshPhysics)
    {
        const float spacing = std::max(0.001f, terrain.chunk_scale);
        std::size_t completedChunks=0;
        for (auto* chunk : chunks)
        {
            if (chunk == nullptr || terrain.scene == nullptr)
            {
                continue;
            }
            auto* mesh = terrain.scene->meshes.GetComponent(chunk->entity);
            if (mesh == nullptr ||
                mesh->vertex_positions.size() != wi::terrain::vertexCount)
            {
                continue;
            }

            wi::terrain::Chunk coordinate = {};
            bool foundChunk = false;
            for (const auto& entry : terrain.chunks)
            {
                if (&entry.second == chunk)
                {
                    coordinate = entry.first;
                    foundChunk = true;
                    break;
                }
            }
            if (!foundChunk)
            {
                continue;
            }

            renegade::bridge::ReportTerrainOperation("Updating terrain",completedChunks,chunks.size());
            mesh->vertex_normals.resize(mesh->vertex_positions.size());
            mesh->vertex_tangents.resize(mesh->vertex_positions.size());
            for (std::size_t index = 0;
                index < mesh->vertex_positions.size(); ++index)
            {
                const TerrainGridKey key = GridKey(coordinate, index);
                const float center = GridHeight(
                    grid,
                    key,
                    mesh->vertex_positions[index].y);
                const float left = GridHeight(
                    grid,
                    {key.x - 1, key.z},
                    center);
                const float right = GridHeight(
                    grid,
                    {key.x + 1, key.z},
                    center);
                const float down = GridHeight(
                    grid,
                    {key.x, key.z - 1},
                    center);
                const float up = GridHeight(
                    grid,
                    {key.x, key.z + 1},
                    center);

                const XMVECTOR normal = XMVector3Normalize(XMVectorSet(
                    left - right,
                    2.0f * spacing,
                    down - up,
                    0.0f));
                XMStoreFloat3(&mesh->vertex_normals[index], normal);

                const XMVECTOR tangent = XMVector3Normalize(XMVectorSet(
                    2.0f * spacing,
                    right - left,
                    0.0f,
                    0.0f));
                XMStoreFloat4(&mesh->vertex_tangents[index], tangent);
                mesh->vertex_tangents[index].w = 1.0f;
            }

            { TerrainStageTrace trace("mesh_render_data"); mesh->CreateRenderData(); }
            if (mesh->bvh.IsValid())
            {
                TerrainStageTrace trace("bvh_build");
                mesh->BuildBVH();
            }
            chunk->sphere.center = mesh->aabb.getCenter();
            chunk->sphere.center.x += chunk->position.x;
            chunk->sphere.center.y += chunk->position.y;
            chunk->sphere.center.z += chunk->position.z;
            chunk->sphere.radius = mesh->aabb.getRadius();
            renegade::bridge::RefreshGroundSlope(terrain,*chunk,*mesh);
            renegade::bridge::RefreshGroundGrass(*terrain.scene,terrain,*chunk);
            { TerrainStageTrace trace("height_texture"); UpdateTerrainChunkHeightData(terrain, *chunk, *mesh); }

            if (refreshPhysics && terrain.IsPhysicsEnabled())
            {
                renegade::bridge::ReportTerrainOperation("Rebuilding collision",completedChunks,chunks.size());
                RefreshChunkPhysics(terrain, *chunk, *mesh);
            }
            renegade::bridge::ReportTerrainOperation("Updating terrain",++completedChunks,chunks.size());
        }
    }

    void RestartTerrainGeneration(wi::terrain::Terrain& terrain)
    {
        terrain.Generation_Restart();

        // Wicked's terrain restart creates the chunk-group entity without a
        // transform, then attaches it while preserving world space. A
        // transform-less intermediary prevents the terrain root transform from
        // reaching generated chunk transforms (and their Jolt heightfields).
        // Give the group an identity local transform after every restart so
        // render and physics chunks inherit Renegade's creator-facing root.
        if (terrain.scene == nullptr ||
            terrain.chunkGroupEntity == wi::ecs::INVALID_ENTITY)
        {
            return;
        }
        auto& chunkGroupTransform =
            terrain.scene->transforms.Create(terrain.chunkGroupEntity);
        chunkGroupTransform.ClearTransform();
        chunkGroupTransform.UpdateTransform();
        chunkGroupTransform.SetDirty();
    }

    void ConfigureDefaultGrassMaterial(
        wi::scene::MaterialComponent& material,
        const float textureScale =
            renegade::bridge::DefaultGrassTextureScale)
    {
        const std::string root = BundledDefaultGrassRoot();
        material.SetBaseColor(XMFLOAT4(1, 1, 1, 1));
        material.SetRoughness(1.0f);
        material.SetMetalness(0.0f);
        material.SetReflectance(0.02f);
        material.SetNormalMapStrength(1.0f);
        material.SetOcclusionEnabled_Primary(true);
        const float uvMultiplier = std::clamp(
            textureScale,
            1.0f,
            renegade::bridge::DefaultGrassPackedTileCount) /
            renegade::bridge::DefaultGrassPackedTileCount;
        material.texMulAdd = XMFLOAT4(
            uvMultiplier,
            uvMultiplier,
            0.0f,
            0.0f);
        material.textures[wi::scene::MaterialComponent::BASECOLORMAP].name =
            root + "default_grass_basecolor.tga";
        material.textures[wi::scene::MaterialComponent::NORMALMAP].name =
            root + "default_grass_normal.tga";
        material.textures[wi::scene::MaterialComponent::SURFACEMAP].name =
            root + "default_grass_surface.tga";
        // CPU authoring/physics tools retain texture names without a graphics
        // device. Once real bundled textures exist, Load would upload them and
        // dereference a null device in these headless callers.
        if (wi::graphics::GetDevice() == nullptr) return;
        material.textures[wi::scene::MaterialComponent::BASECOLORMAP].resource =
            wi::resourcemanager::Load(material.textures[
                wi::scene::MaterialComponent::BASECOLORMAP].name);
        material.textures[wi::scene::MaterialComponent::NORMALMAP].resource =
            wi::resourcemanager::Load(material.textures[
                wi::scene::MaterialComponent::NORMALMAP].name);
        material.textures[wi::scene::MaterialComponent::SURFACEMAP].resource =
            wi::resourcemanager::Load(material.textures[
                wi::scene::MaterialComponent::SURFACEMAP].name);
        material.CreateRenderData();
    }

    renegade::bridge::TerrainMaterialSlotState CaptureMaterialSlot(
        const wi::scene::MaterialComponent& material)
    {
        renegade::bridge::TerrainMaterialSlotState state;
        state.baseColor = material.baseColor;
        state.texMulAdd = material.texMulAdd;
        state.roughness = material.roughness;
        state.metalness = material.metalness;
        state.reflectance = material.reflectance;
        state.normalMapStrength = material.normalMapStrength;
        state.primaryOcclusion = material.IsOcclusionEnabled_Primary();
        state.baseColorMap = material.textures[
            wi::scene::MaterialComponent::BASECOLORMAP].name;
        state.normalMap = material.textures[
            wi::scene::MaterialComponent::NORMALMAP].name;
        state.surfaceMap = material.textures[
            wi::scene::MaterialComponent::SURFACEMAP].name;
        return state;
    }

    void ApplyMaterialSlot(
        wi::scene::MaterialComponent& material,
        const renegade::bridge::TerrainMaterialSlotState& state)
    {
        material.SetBaseColor(state.baseColor);
        material.texMulAdd = state.texMulAdd;
        material.SetRoughness(state.roughness);
        material.SetMetalness(state.metalness);
        material.SetReflectance(state.reflectance);
        material.SetNormalMapStrength(state.normalMapStrength);
        material.SetOcclusionEnabled_Primary(state.primaryOcclusion);
        auto bind = [&material](const int slot, const std::string& name)
        {
            auto& texture = material.textures[slot];
            texture.name = name;
            texture.resource = name.empty()
                ? wi::Resource{}
                : wi::resourcemanager::Load(name);
        };
        bind(wi::scene::MaterialComponent::BASECOLORMAP, state.baseColorMap);
        bind(wi::scene::MaterialComponent::NORMALMAP, state.normalMap);
        bind(wi::scene::MaterialComponent::SURFACEMAP, state.surfaceMap);
        material.SetDirty();
        material.CreateRenderData();
    }

    bool SameMaterialSlot(
        const renegade::bridge::TerrainMaterialSlotState& left,
        const renegade::bridge::TerrainMaterialSlotState& right) noexcept
    {
        const auto same4 = [](const XMFLOAT4& a, const XMFLOAT4& b)
        {
            return NearlyEqual(a.x, b.x) && NearlyEqual(a.y, b.y) &&
                NearlyEqual(a.z, b.z) && NearlyEqual(a.w, b.w);
        };
        return same4(left.baseColor, right.baseColor) &&
            same4(left.texMulAdd, right.texMulAdd) &&
            NearlyEqual(left.roughness, right.roughness) &&
            NearlyEqual(left.metalness, right.metalness) &&
            NearlyEqual(left.reflectance, right.reflectance) &&
            NearlyEqual(left.normalMapStrength, right.normalMapStrength) &&
            left.primaryOcclusion == right.primaryOcclusion &&
            left.baseColorMap == right.baseColorMap &&
            left.normalMap == right.normalMap &&
            left.surfaceMap == right.surfaceMap;
    }

    bool SameMaterialState(
        const renegade::bridge::TerrainMaterialState& left,
        const renegade::bridge::TerrainMaterialState& right) noexcept
    {
        for (std::size_t index = 0; index < left.slots.size(); ++index)
        {
            if (!SameMaterialSlot(left.slots[index], right.slots[index]))
            {
                return false;
            }
        }
        return true;
    }

    void RefreshChunkPhysics(
        wi::terrain::Terrain& terrain,
        wi::terrain::ChunkData& chunk,
        wi::scene::MeshComponent& mesh)
    {
        if (!terrain.IsPhysicsEnabled() || terrain.scene == nullptr)
        {
            return;
        }
        const auto* transform =
            terrain.scene->transforms.GetComponent(chunk.entity);
        if (transform == nullptr)
        {
            return;
        }
        TerrainStageTrace trace("collision_shape");
        auto& shape = mesh.precomputed_rigidbody_physics_shape;
        shape.shape = wi::scene::RigidBodyPhysicsComponent::HEIGHTFIELD;
        shape.mass = 0.0f;
        shape.friction = 0.8f;
        wi::physics::CreateRigidBodyShape(shape, transform->scale_local, &mesh);
        auto* rigidBody =
            terrain.scene->rigidbodies.GetComponent(chunk.entity);
        if (rigidBody != nullptr)
        {
            rigidBody->SetRefreshParametersNeeded();
        }
    }

}

namespace renegade::bridge
{
    int TerrainChunkCountPerSide(const int chunkRadius) noexcept
    {
        return std::max(0, chunkRadius) * 2 + 1;
    }

    float TerrainWidthMeters(
        const int chunkRadius,
        const float vertexSpacing) noexcept
    {
        return static_cast<float>(TerrainChunkCountPerSide(chunkRadius)) *
        TerrainChunkSpanInVertices * std::max(0.0f, vertexSpacing);
    }

    TerrainState CaptureTerrain(const wi::terrain::Terrain& terrain) noexcept
    {
        TerrainState state;
        state.centerToCamera = terrain.IsCenterToCamEnabled();
        state.removeDistantChunks = terrain.IsRemovalEnabled();
        state.physics = terrain.IsPhysicsEnabled();
        state.tessellation = terrain.IsTessellationEnabled();
        state.visibleChunkRadius = terrain.generation;
        state.propChunkRadius = terrain.prop_generation;
        state.physicsChunkRadius = terrain.physics_generation;
        state.chunkScale = terrain.chunk_scale;
        state.seed = terrain.seed;
        state.minimumHeight = terrain.bottomLevel;
        state.maximumHeight = terrain.topLevel;
        state.lowAltitudeBlend = terrain.region1;
        state.baseBlend = terrain.region2;
        state.slopeBlend = terrain.region3;
        state.lodBias = terrain.lod_bias;
        return state;
    }

    void ApplyTerrain(
        wi::terrain::Terrain& terrain,
        const TerrainState& state,
        const bool restartGeneration) noexcept
    {
        const TerrainState before = CaptureTerrain(terrain);
        terrain.SetCenterToCamEnabled(state.centerToCamera);
        terrain.SetRemovalEnabled(state.removeDistantChunks);
        terrain.SetPhysicsEnabled(state.physics);
        terrain.SetTessellationEnabled(state.tessellation);
        terrain.generation = std::clamp(
            state.visibleChunkRadius,
            1,
            MaximumTerrainChunkRadius);
        terrain.prop_generation = std::clamp(state.propChunkRadius, 0, 16);
        const int requestedPhysicsRadius = std::clamp(
            state.physicsChunkRadius,
            0,
            MaximumTerrainChunkRadius + 1);
        // Renegade fixed terrain is deliberately resident. Give every generated
        // chunk its native Wicked/Jolt HEIGHTFIELD body rather than leaving outer
        // rings visually present but physically bottomless. Wicked creates chunk
        // bodies while dist < physics_generation, hence generation + 1.
        terrain.physics_generation =
            state.physics && !state.centerToCamera
                ? std::max(requestedPhysicsRadius, terrain.generation + 1)
                : requestedPhysicsRadius;
        terrain.chunk_scale = std::clamp(state.chunkScale, 0.25f, 16.0f);
        terrain.seed = state.seed;
        terrain.bottomLevel = std::clamp(state.minimumHeight, -2000.0f, 1999.0f);
        terrain.topLevel = std::clamp(
            state.maximumHeight,
            terrain.bottomLevel + 1.0f,
            2000.0f);
        terrain.region1 = std::clamp(state.lowAltitudeBlend, 0.0f, 1.0f);
        terrain.region2 = std::clamp(state.baseBlend, 0.0f, 1.0f);
        terrain.region3 = std::clamp(state.slopeBlend, 0.0f, 1.0f);
        terrain.lod_bias = std::clamp(state.lodBias, -4.0f, 4.0f);

        if (restartGeneration && terrain.scene != nullptr &&
            IsMeaningful(before, CaptureTerrain(terrain)))
        {
            RestartTerrainGeneration(terrain);
        }
    }

    wi::ecs::Entity CreateTerrain(
        wi::scene::Scene& scene,
        const TerrainState& state,
        const char* name)
    {
        if (scene.weathers.GetCount() == 0)
        {
            return wi::ecs::INVALID_ENTITY;
        }

        const wi::ecs::Entity entity = wi::ecs::CreateEntity();
        auto& terrain = scene.terrains.Create(entity);
        terrain.terrainEntity = entity;
        terrain.scene = &scene;
        scene.names.Create(entity) = name == nullptr ? "Terrain" : name;
        scene.transforms.Create(entity);

        constexpr const char* materialNames[] = {
            "Terrain Base", "Terrain Rock", "Terrain Low", "Terrain High"};
        const XMFLOAT4 materialColors[] = {
            XMFLOAT4(0.10f, 0.14f, 0.10f, 1.0f),
            XMFLOAT4(0.18f, 0.19f, 0.20f, 1.0f),
            XMFLOAT4(0.16f, 0.13f, 0.09f, 1.0f),
            XMFLOAT4(0.32f, 0.34f, 0.33f, 1.0f),
        };
        terrain.materialEntities.resize(wi::terrain::MATERIAL_COUNT);
        for (std::size_t index = 0; index < wi::terrain::MATERIAL_COUNT; ++index)
        {
            const auto materialEntity = wi::ecs::CreateEntity();
            terrain.materialEntities[index] = materialEntity;
            scene.names.Create(materialEntity) = materialNames[index];
            auto& material = scene.materials.Create(materialEntity);
            material.baseColor = materialColors[index];
            material.SetRoughness(index == wi::terrain::MATERIAL_SLOPE ? 0.82f : 0.95f);
            material.SetReflectance(0.02f);
            ConfigureDefaultGrassMaterial(material);
            auto& metadata = scene.metadatas.Create(materialEntity);
            const auto impactSurface = index == wi::terrain::MATERIAL_SLOPE
                ? ImpactSurfaceType::Stone : ImpactSurfaceType::Dirt;
            metadata.string_values.set(
                ImpactSurfaceMetadataKey, ImpactSurfaceTypeToken(impactSurface));
            scene.Component_Attach(materialEntity, entity);
        }

        ApplyTerrain(terrain, state, false);

        // A new flat landscape must start at world Y=0 *inside* its encoded
        // height range. Use Wicked's serialized native heightmap modifier as a
        // constant generation input: it applies to every chunk, including chunks
        // generated by later ring expansion or a regeneration after reopening.
        // Unlike a root offset or post-generation vertex edit, the terrain's
        // root stays at zero and the -20 m carving envelope remains usable.
        // This is added ONLY during new creation; existing WISCENE landscapes
        // are loaded unchanged, with their original transforms and modifiers.
        if (terrain.bottomLevel <= 0.0f && terrain.topLevel > 0.0f)
        {
            auto flatHeight = wi::allocator::make_shared_single<wi::terrain::HeightmapModifier>();
            flatHeight->width = 1;
            flatHeight->height = 1;
            flatHeight->data = {255};
            flatHeight->amount = 1.0f;
            flatHeight->frequency = 0.0f; // world-independent sample (0,0)
            flatHeight->blend = wi::terrain::Modifier::BlendMode::Normal;
            flatHeight->weight = -terrain.bottomLevel / (terrain.topLevel - terrain.bottomLevel);
            terrain.modifiers.push_back(flatHeight);
        }

        // At local zero Wicked's altitude rules would seed procedural grass
        // with an unconfigured material. New Renegade terrain starts bare;
        // InitializeWickedVegetation enables native grass when the creator
        // first paints, then owns the persisted manual chunk masks.
        terrain.SetGrassEnabled(false);
        RestartTerrainGeneration(terrain);
        return entity;
    }

    void RebindDefaultTerrainMaterials(wi::scene::Scene& scene)
    {
        for (std::size_t terrainIndex = 0;
            terrainIndex < scene.terrains.GetCount(); ++terrainIndex)
        {
            auto& terrain = scene.terrains[terrainIndex];
            for (const auto materialEntity : terrain.materialEntities)
            {
                auto* material = scene.materials.GetComponent(materialEntity);
                if (material == nullptr)
                {
                    continue;
                }
                // Relocate missing stock maps individually. A scene can carry its
                // own images with these filenames, tint and UV settings.
                using Material = wi::scene::MaterialComponent;
                const auto repair = [material](Material::TEXTURESLOT index, const char* filename)
                {
                    auto& slot = material->textures[index];
                    if (slot.resource.IsValid() || wi::helper::GetFileNameFromPath(slot.name) != filename)
                        return;
                    slot.name = BundledDefaultGrassRoot() + filename;
                    if (wi::graphics::GetDevice() != nullptr)
                        slot.resource = wi::resourcemanager::Load(slot.name, material->GetTextureSlotResourceFlags(index));
                };
                repair(Material::BASECOLORMAP, "default_grass_basecolor.tga");
                repair(Material::NORMALMAP, "default_grass_normal.tga");
                repair(Material::SURFACEMAP, "default_grass_surface.tga");
            }
        }
    }

    TerrainMaterialState CaptureTerrainMaterial(
        const wi::scene::Scene& scene,
        const wi::terrain::Terrain& terrain)
    {
        TerrainMaterialState state;
        for (std::size_t index = 0; index < state.slots.size(); ++index)
        {
            if (index >= terrain.materialEntities.size())
            {
                continue;
            }
            const auto* material = scene.materials.GetComponent(
                terrain.materialEntities[index]);
            if (material != nullptr)
            {
                state.slots[index] = CaptureMaterialSlot(*material);
            }
        }
        return state;
    }

    void ApplyTerrainMaterial(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const TerrainMaterialState& state,
        const bool restartGeneration)
    {
        for (std::size_t index = 0; index < state.slots.size(); ++index)
        {
            if (index >= terrain.materialEntities.size())
            {
                continue;
            }
            auto* material = scene.materials.GetComponent(
                terrain.materialEntities[index]);
            if (material != nullptr)
            {
                ApplyMaterialSlot(*material, state.slots[index]);
            }
        }
        if (restartGeneration && terrain.scene != nullptr)
        {
            RestartTerrainGeneration(terrain);
        }
    }

    float CaptureTerrainTextureScale(
        const wi::scene::Scene& scene,
        const wi::terrain::Terrain& terrain) noexcept
    {
        if (terrain.materialEntities.empty())
        {
            return DefaultGrassTextureScale;
        }
        const auto* material = scene.materials.GetComponent(
            terrain.materialEntities.front());
        if (material == nullptr)
        {
            return DefaultGrassTextureScale;
        }
        return std::clamp(
            material->texMulAdd.x * DefaultGrassPackedTileCount,
            1.0f,
            DefaultGrassPackedTileCount);
    }

    void SetTerrainTextureScale(
        TerrainMaterialState& state,
        const float scale) noexcept
    {
        const float multiplier = std::clamp(
            scale,
            1.0f,
            DefaultGrassPackedTileCount) / DefaultGrassPackedTileCount;
        for (auto& slot : state.slots)
        {
            slot.texMulAdd.x = multiplier;
            slot.texMulAdd.y = multiplier;
            slot.texMulAdd.z = 0.0f;
            slot.texMulAdd.w = 0.0f;
        }
    }

    float MakeTerrainMaterialPreset(
        const TerrainMaterialPreset preset) noexcept
    {
        switch (preset)
        {
        case TerrainMaterialPreset::Meadow:
            return 8.0f;
        case TerrainMaterialPreset::CoarseGrass:
            return 12.0f;
        case TerrainMaterialPreset::FineGroundCover:
            return 16.0f;
        }
        return DefaultGrassTextureScale;
    }

    TerrainMaterialState MakeDefaultGrassMaterial(const float textureScale)
    {
        TerrainMaterialState state;
        TerrainMaterialSlotState slot;
        const std::string root = BundledDefaultGrassRoot();
        slot.baseColorMap = root + "default_grass_basecolor.tga";
        slot.normalMap = root + "default_grass_normal.tga";
        slot.surfaceMap = root + "default_grass_surface.tga";
        const float multiplier = std::clamp(
            textureScale,
            1.0f,
            DefaultGrassPackedTileCount) / DefaultGrassPackedTileCount;
        slot.texMulAdd = XMFLOAT4(multiplier, multiplier, 0.0f, 0.0f);
        state.slots.fill(slot);
        return state;
    }

    void ReloadDefaultTerrainMaterial(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain)
    {
        wi::resourcemanager::ReloadOutdatedResources();
        RebindDefaultTerrainMaterials(scene);
        RestartTerrainGeneration(terrain);
    }

    SetTerrainMaterialCommand::SetTerrainMaterialCommand(
        wi::scene::Scene& scene,
        const wi::ecs::Entity terrainEntity,
        TerrainMaterialState before,
        TerrainMaterialState after)
        : scene_(&scene)
        , terrainEntity_(terrainEntity)
        , before_(std::move(before))
        , after_(std::move(after))
    {
    }

    bool SetTerrainMaterialCommand::Execute()
    {
        return !SameMaterialState(before_, after_) && Apply(after_);
    }

    void SetTerrainMaterialCommand::Undo()
    {
        Apply(before_);
    }

    bool SetTerrainMaterialCommand::Apply(const TerrainMaterialState& state)
    {
        if (scene_ == nullptr)
        {
            return false;
        }
        auto* terrain = scene_->terrains.GetComponent(terrainEntity_);
        if (terrain == nullptr)
        {
            return false;
        }
        ApplyTerrainMaterial(*scene_, *terrain, state);
        return true;
    }

    CreateTerrainCommand::CreateTerrainCommand(
        wi::scene::Scene& scene,
        const TerrainState& terrain,
        const char* name)
        : scene_(&scene)
        , terrain_(terrain)
        , name_(name == nullptr ? "Terrain" : name)
    {
    }

    bool CreateTerrainCommand::Execute()
    {
        if (scene_ == nullptr)
        {
            return false;
        }
        if (entity_ == wi::ecs::INVALID_ENTITY)
        {
            entity_ = CreateTerrain(*scene_, terrain_, name_.c_str());
            return entity_ != wi::ecs::INVALID_ENTITY;
        }
        if (!hasSnapshot_ || EntityExists(*scene_, entity_))
        {
            return false;
        }
        snapshot_.SetReadModeAndResetPos(true);
        wi::ecs::EntitySerializer serializer;
        serializer.allow_remap = false;
        const auto restored = scene_->Entity_Serialize(snapshot_, serializer);
        auto* restoredTerrain = scene_->terrains.GetComponent(restored);
        if (restoredTerrain != nullptr)
        {
            restoredTerrain->scene = scene_;
            RestartTerrainGeneration(*restoredTerrain);
        }
        return restored == entity_;
    }

    void CreateTerrainCommand::Undo()
    {
        if (scene_ == nullptr || !EntityExists(*scene_, entity_))
        {
            return;
        }
        if (!hasSnapshot_)
        {
            snapshot_.SetReadModeAndResetPos(false);
            wi::ecs::EntitySerializer serializer;
            scene_->Entity_Serialize(snapshot_, serializer, entity_);
            hasSnapshot_ = true;
        }
        scene_->Entity_Remove(entity_);
    }

    wi::ecs::Entity CreateTerrainCommand::CreatedEntity() const noexcept
    {
        return entity_;
    }

    SetTerrainCommand::SetTerrainCommand(
        wi::scene::Scene& scene,
        const wi::ecs::Entity entity,
        const TerrainState& terrain)
        : scene_(&scene), entity_(entity), after_(terrain)
    {
        const auto* existing = scene.terrains.GetComponent(entity);
        before_ = existing == nullptr ? TerrainState{} : CaptureTerrain(*existing);
    }

    SetTerrainCommand::SetTerrainCommand(
        wi::scene::Scene& scene,
        const wi::ecs::Entity entity,
        const TerrainState& before,
        const TerrainState& after)
        : scene_(&scene), entity_(entity), before_(before), after_(after)
    {
    }

    bool SetTerrainCommand::Execute()
    {
        return IsMeaningful(before_, after_) && Apply(after_);
    }

    void SetTerrainCommand::Undo()
    {
        Apply(before_);
    }

    bool SetTerrainCommand::Apply(const TerrainState& state)
    {
        if (scene_ == nullptr)
        {
            return false;
        }
        auto* terrain = scene_->terrains.GetComponent(entity_);
        if (terrain == nullptr)
        {
            return false;
        }
        // Linked baselines bind to resident topology/transforms. Procedural
        // settings must not regenerate or move that authored landscape.
        if (HasRiverTerrainLayers(*scene_, entity_)) return false;
        ApplyTerrain(*terrain, state);
        return true;
    }

    struct ExpandTerrainCommand::State
    {
        TerrainSculptState before;
        wi::unordered_map<wi::terrain::Chunk,wi::terrain::ChunkData> retained;
        wi::Archive archive;
        std::vector<wi::ecs::Entity> roots;
        wi::vector<wi::allocator::shared_ptr<wi::terrain::Modifier>> modifiers;
        std::string generatorRange;
        bool hadGeneratorRange = false;
        bool retainedReady = false;
        bool applied = false;
        std::shared_ptr<std::string> errorReport;
    };

    ExpandTerrainCommand::ExpandTerrainCommand(
        wi::scene::Scene& scene,const wi::ecs::Entity terrainEntity,
        std::shared_ptr<std::string> errorReport)
        :scene_(&scene),terrainEntity_(terrainEntity),state_(std::make_shared<State>())
    {
        state_->errorReport=std::move(errorReport);
        const auto* terrain=scene.terrains.GetComponent(terrainEntity);
        if (terrain && !terrain->IsCenterToCamEnabled() && !terrain->IsRemovalEnabled())
        {
            beforeRadius_=terrain->generation;
            afterRadius_=std::min(beforeRadius_+1,MaximumTerrainChunkRadius);
        }
    }

    bool ExpandTerrainCommand::Execute()
    {
        error_.clear();
        bool applied=false;
        if (afterRadius_<=beforeRadius_)
            error_="Terrain is already at the maximum supported extent";
        else applied=ApplyExpandedRadius();
        if (state_->errorReport) *state_->errorReport=error_;
        state_->applied=applied;
        return applied;
    }

    void ExpandTerrainCommand::RemoveOuterRing(bool retain)
    {
        auto* terrain=scene_->terrains.GetComponent(terrainEntity_);
        if (!terrain) return;
        terrain->Generation_Cancel();
        terrain->generation=beforeRadius_;
        // Publish a just-finished native batch before removing its outer ring.
        // Using the smaller radius prevents another outer batch from starting.
        bool canPublish=terrain->IsGenerationStarted() && terrain->modifiers_to_remove.empty();
        for (auto id:terrain->materialEntities)
            if (const auto* material=scene_->materials.GetComponent(id);
                material && material->IsDirty()) canPublish=false;
        if (canPublish)
        {
            wi::scene::CameraComponent camera;
            terrain->Generation_Update(camera);
            terrain->Generation_Cancel();
        }
        std::vector<wi::ecs::Entity> candidates;
        if (retain) {state_->retained.clear();state_->roots.clear();}
        for (const auto& entry:terrain->chunks)
        {
            const auto distance=std::max(
                std::abs(std::int64_t(entry.first.x)-terrain->center_chunk.x),
                std::abs(std::int64_t(entry.first.z)-terrain->center_chunk.z));
            if (distance<=beforeRadius_) continue;
            for (auto id:{entry.second.entity,entry.second.grass_entity,entry.second.props_entity})
                if (id!=wi::ecs::INVALID_ENTITY && EntityExists(*scene_,id) &&
                    std::find(candidates.begin(),candidates.end(),id)==candidates.end())
                    candidates.push_back(id);
            if (retain)
            {
                auto saved=entry.second;
                saved.vt={};saved.mesh_vertex_positions=nullptr;
                if (saved.entity!=wi::ecs::INVALID_ENTITY && !EntityExists(*scene_,saved.entity))
                    saved.entity=wi::ecs::INVALID_ENTITY;
                state_->retained.emplace(entry.first,std::move(saved));
            }
        }
        std::vector<wi::ecs::Entity> roots;
        for (auto id:candidates)
        {
            bool child=false;
            for (auto other:candidates)
                if (id!=other && scene_->Entity_IsDescendant(id,other)) {child=true;break;}
            if (!child) roots.push_back(id);
        }
        if (retain)
        {
            state_->roots=roots;
            state_->archive.SetReadModeAndResetPos(false);
            state_->archive << std::uint64_t(roots.size());
            wi::ecs::EntitySerializer serializer;
            for (auto id:roots) scene_->Entity_Serialize(state_->archive,serializer,id);
            state_->retainedReady=true;
        }
        for (auto it=terrain->chunks.begin();it!=terrain->chunks.end();)
        {
            const auto distance=std::max(
                std::abs(std::int64_t(it->first.x)-terrain->center_chunk.x),
                std::abs(std::int64_t(it->first.z)-terrain->center_chunk.z));
            if (distance<=beforeRadius_) {++it;continue;}
            if (it->second.vt) it->second.vt->free(terrain->atlas);
            it=terrain->chunks.erase(it);
        }
        for (auto id:roots) scene_->Entity_Remove(id);
    }

    bool ExpandTerrainCommand::RestoreOuterRing()
    {
        if (!state_->retainedReady) return true;
        auto* terrain=scene_->terrains.GetComponent(terrainEntity_);
        for (const auto& item:state_->retained)
            if (terrain->chunks.find(item.first)!=terrain->chunks.end())
            {error_="Expansion history conflicts with a resident outer chunk";return false;}
        for (auto id:state_->roots)
            if (EntityExists(*scene_,id))
            {error_="Expansion history conflicts with an existing entity";return false;}
        state_->archive.SetReadModeAndResetPos(true);
        std::uint64_t count=0;state_->archive >> count;
        if (count!=state_->roots.size()) return false;
        wi::ecs::EntitySerializer serializer;serializer.allow_remap=false;
        for (auto id:state_->roots)
            if (scene_->Entity_Serialize(state_->archive,serializer)!=id) return false;
        terrain=scene_->terrains.GetComponent(terrainEntity_);
        for (const auto& item:state_->retained)
        {
            auto saved=item.second;saved.vt={};
            if (const auto* mesh=scene_->meshes.GetComponent(saved.entity))
                saved.mesh_vertex_positions=mesh->vertex_positions.data();
            terrain->chunks.emplace(item.first,std::move(saved));
        }
        return true;
    }

    void ExpandTerrainCommand::Undo()
    {
        if (!state_->applied || !scene_ || !scene_->terrains.Contains(terrainEntity_)) return;
        if(auto* gpu=wi::graphics::GetDevice())gpu->WaitForGPU();
        RemoveOuterRing(true);
        state_->applied=false;
        auto* terrain=scene_->terrains.GetComponent(terrainEntity_);
        if (!state_->before.chunks.empty())
            (void)ApplyTerrainSculpt(*scene_,*terrain,state_->before);
        terrain->modifiers=state_->modifiers;
        if (auto* meta=scene_->metadatas.GetComponent(terrainEntity_))
        {
            if (state_->hadGeneratorRange)
                meta->string_values.set(TerrainGeneratorRangeKey,state_->generatorRange);
            else meta->string_values.erase(TerrainGeneratorRangeKey);
        }
    }

    bool ExpandTerrainCommand::ApplyExpandedRadius()
    {
        if (!scene_) return false;
        auto* terrain=scene_->terrains.GetComponent(terrainEntity_);
        if (!terrain || terrain->generation!=beforeRadius_ ||
            terrain->IsCenterToCamEnabled() || terrain->IsRemovalEnabled() ||
            beforeRadius_<1 || afterRadius_>MaximumTerrainChunkRadius)
        {error_="Terrain extent changed outside expansion history";return false;}
        terrain->Generation_Cancel();
        if(auto* gpu=wi::graphics::GetDevice())gpu->WaitForGPU();
        const bool layered=HasRiverTerrainLayers(*scene_,terrainEntity_);
        if (layered && !ValidateRiverTerrainLayers(*scene_,terrainEntity_,error_)) return false;
        state_->before=layered ? CaptureTerrainSculpt(*scene_,*terrain) : TerrainSculptState{};
        state_->modifiers=terrain->modifiers;
        const auto* meta=scene_->metadatas.GetComponent(terrainEntity_);
        state_->hadGeneratorRange=meta && meta->string_values.has(TerrainGeneratorRangeKey);
        state_->generatorRange=state_->hadGeneratorRange
            ? meta->string_values.get(TerrainGeneratorRangeKey) : std::string{};
        if (!RebaseGeneratorRange(*scene_,*terrain,terrain->bottomLevel))
        {error_="Terrain generator range reference is invalid";return false;}
        terrain->generation=afterRadius_;
        if (terrain->IsPhysicsEnabled())
            terrain->physics_generation=std::max(terrain->physics_generation,afterRadius_+1);
        const bool restored=RestoreOuterRing();
        terrain=scene_->terrains.GetComponent(terrainEntity_);
        const bool complete=restored && (!layered || CompleteNativeTerrainRing(*scene_,*terrain,error_));
        if (complete && (!layered ||
            ExtendRiverTerrainCoverage(*scene_,terrainEntity_,beforeRadius_,error_)))
            return true;
        RemoveOuterRing(false);
        terrain=scene_->terrains.GetComponent(terrainEntity_);
        if (!state_->before.chunks.empty())
            (void)ApplyTerrainSculpt(*scene_,*terrain,state_->before);
        terrain->modifiers=state_->modifiers;
        if (auto* current=scene_->metadatas.GetComponent(terrainEntity_))
        {
            if (state_->hadGeneratorRange)
                current->string_values.set(TerrainGeneratorRangeKey,state_->generatorRange);
            else current->string_values.erase(TerrainGeneratorRangeKey);
        }
        if (error_.empty()) error_="Terrain expansion failed without committing";
        return false;
    }

    TerrainSculptState CaptureTerrainSculpt(
        const wi::scene::Scene& scene,
        const wi::terrain::Terrain& terrain)
    {
        TerrainSculptState state;
        const auto* metadata = scene.metadatas.GetComponent(terrain.terrainEntity);
        if (metadata && metadata->string_values.has(RiverTerrainLayersMetadataKey))
            state.riverLayerDocument = metadata->string_values.get(RiverTerrainLayersMetadataKey);
        state.chunks.reserve(terrain.chunks.size());
        for (const auto& entry : terrain.chunks)
        {
            const auto& chunk = entry.second;
            const auto* mesh = scene.meshes.GetComponent(chunk.entity);
            if (mesh == nullptr || mesh->vertex_positions.empty()) continue;
            auto& saved = state.chunks.emplace_back();
            saved.entity = chunk.entity;
            saved.heights.reserve(mesh->vertex_positions.size());
            for (const auto& position : mesh->vertex_positions)
                saved.heights.push_back(position.y);
        }
        return state;
    }

    std::size_t RetainChangedTerrainSculpt(
        TerrainSculptState& before,
        TerrainSculptState& after) noexcept
    {
        std::unordered_map<wi::ecs::Entity, const TerrainChunkHeights*>
            afterByEntity;
        afterByEntity.reserve(after.chunks.size());
        for (const auto& chunk : after.chunks)
        {
            afterByEntity.emplace(chunk.entity, &chunk);
        }

        TerrainSculptState changedBefore;
        TerrainSculptState changedAfter;
        changedBefore.riverLayerDocument = before.riverLayerDocument;
        changedAfter.riverLayerDocument = after.riverLayerDocument;
        const bool baselineChanged = before.riverLayerDocument != after.riverLayerDocument;
        const bool exactLayerHeights = !before.riverLayerDocument.empty() || !after.riverLayerDocument.empty();
        changedBefore.chunks.reserve(before.chunks.size());
        changedAfter.chunks.reserve(before.chunks.size());
        for (auto& beforeChunk : before.chunks)
        {
            const auto found = afterByEntity.find(beforeChunk.entity);
            if (found == afterByEntity.end() ||
                found->second->heights.size() != beforeChunk.heights.size())
            {
                continue;
            }
            bool changed = false;
            for (std::size_t index = 0;
                index < beforeChunk.heights.size(); ++index)
            {
                if (exactLayerHeights
                    ? beforeChunk.heights[index] != found->second->heights[index]
                    : !NearlyEqual(beforeChunk.heights[index], found->second->heights[index]))
                {
                    changed = true;
                    break;
                }
            }
            if (!changed)
            {
                continue;
            }
            changedBefore.chunks.push_back(std::move(beforeChunk));
            changedAfter.chunks.push_back(*found->second);
        }
        before = std::move(changedBefore);
        after = std::move(changedAfter);
        // A base sculpt hidden by an existing channel still needs history,
        // but no unchanged chunk should be rebuilt merely for metadata.
        return before.chunks.empty() && baselineChanged ? 1 : before.chunks.size();
    }

    void RefreshTerrainSculptPhysics(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const TerrainSculptState& changedState)
    {
        terrain.Generation_Cancel();
        for (const auto& saved : changedState.chunks)
        {
            auto* mesh = scene.meshes.GetComponent(saved.entity);
            if (mesh == nullptr)
            {
                continue;
            }
            for (auto& entry : terrain.chunks)
            {
                if (entry.second.entity == saved.entity)
                {
                    RefreshChunkPhysics(terrain, entry.second, *mesh);
                    break;
                }
            }
        }
    }

    bool ApplyTerrainSculpt(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const TerrainSculptState& state,
        const bool refreshPhysics)
    {
        terrain.Generation_Cancel();
        ReportTerrainOperation("Finding changed chunks");
        std::unordered_map<wi::ecs::Entity,wi::terrain::Chunk> coordinates;
        for(const auto& entry:terrain.chunks) coordinates.emplace(entry.second.entity,entry.first);
        // History snapshots retain full validation, but only changed heights
        // may cause mesh, texture, BVH or collision reconstruction.
        std::unordered_set<wi::ecs::Entity> edited;
        std::size_t applicableChunks=0;
        for(const auto& saved:state.chunks) {
            const auto* mesh=scene.meshes.GetComponent(saved.entity);
            if(!mesh || mesh->vertex_positions.size()!=saved.heights.size() || !coordinates.count(saved.entity)) continue;
            ++applicableChunks;
            for(std::size_t i=0;i<saved.heights.size();++i)
                if(mesh->vertex_positions[i].y!=saved.heights[i]) {edited.insert(saved.entity);break;}
        }
        // Normal/tangent lookups require the neighbouring samples, including
        // duplicated corners. Keep the existing global grid-key convention.
        std::unordered_set<wi::ecs::Entity> lookup;
        for(const auto entity:edited) {
            const auto found=coordinates.find(entity);
            if(found==coordinates.end()) continue;
            for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x) {
                wi::terrain::Chunk key=found->second;key.x+=x;key.z+=z;
                const auto chunk=terrain.chunks.find(key);
                if(chunk!=terrain.chunks.end())lookup.insert(chunk->second.entity);
            }
        }
        TerrainGrid grid = edited.empty() ? TerrainGrid{} :
            BuildTerrainGrid(scene, terrain,nullptr,0.f,&lookup);
        if (!state.riverLayerDocument.empty() || HasRiverTerrainLayers(scene, terrain.terrainEntity))
        {
            // Layer transactions cannot partially restore a stale topology.
            // Validate every target before changing the first mesh vertex.
            std::unordered_set<wi::ecs::Entity> checked;
            for (const auto& saved : state.chunks)
            {
                const auto* mesh = scene.meshes.GetComponent(saved.entity);
                bool resident = false;
                for (const auto& item : terrain.chunks)
                    if (item.second.entity == saved.entity) { resident = true; break; }
                if (!resident || !mesh || !checked.insert(saved.entity).second ||
                    mesh->vertex_positions.size() != saved.heights.size()) return false;
                for (const float y : saved.heights)
                    if (!std::isfinite(y) || y < terrain.bottomLevel || y > terrain.topLevel)
                        return false;
            }
        }
        std::unordered_set<wi::terrain::ChunkData*> changedChunks;
        for (const auto& saved : state.chunks)
        {
            if(!edited.count(saved.entity)) continue;
            auto* mesh = scene.meshes.GetComponent(saved.entity);
            if (mesh == nullptr || mesh->vertex_positions.size() != saved.heights.size())
                continue;
            wi::terrain::ChunkData* chunk = nullptr;
            for (auto& entry : terrain.chunks)
                if (entry.second.entity == saved.entity) { chunk = &entry.second; break; }
            if (chunk == nullptr) continue;
            wi::terrain::Chunk coordinate = {};
            bool foundCoordinate = false;
            for (const auto& entry : terrain.chunks)
            {
                if (&entry.second == chunk)
                {
                    coordinate = entry.first;
                    foundCoordinate = true;
                    break;
                }
            }
            if (!foundCoordinate) continue;
            for (std::size_t index = 0; index < saved.heights.size(); ++index)
            {
                mesh->vertex_positions[index].y = saved.heights[index];
                auto found = grid.find(GridKey(coordinate, index));
                if (found != grid.end())
                {
                    found->second.height = saved.heights[index];
                }
            }
            changedChunks.insert(chunk);
        }
        RebuildTerrainChunks(terrain, grid, changedChunks, refreshPhysics);
        auto* metadata = scene.metadatas.GetComponent(terrain.terrainEntity);
        const bool hadLayers = metadata && metadata->string_values.has(RiverTerrainLayersMetadataKey);
        if (state.riverLayerDocument.empty())
        {
            if (metadata) metadata->string_values.erase(RiverTerrainLayersMetadataKey);
        }
        else
        {
            if (!metadata) metadata = &scene.metadatas.Create(terrain.terrainEntity);
            metadata->string_values.set(RiverTerrainLayersMetadataKey, state.riverLayerDocument);
        }
        return !changedChunks.empty() || applicableChunks != 0 || hadLayers || !state.riverLayerDocument.empty();
    }

    bool SetAuthoredTerrainHeightFloor(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const float requestedMinimumHeight)
    {
        // Only re-encode already-authored, fully resident finite terrain.
        // Wicked Generation_Restart would destroy the sculpted meshes/masks.
        // The caller runs at EVENT_THREAD_SAFE_POINT, outside the render
        // descriptor consumption phase (same ownership as SculptTerrain).
        if (terrain.scene != &scene ||
            !scene.terrains.Contains(terrain.terrainEntity) ||
            terrain.IsCenterToCamEnabled() || terrain.IsRemovalEnabled() ||
            terrain.generation < 1 ||
            terrain.generation > MaximumTerrainChunkRadius ||
            !std::isfinite(requestedMinimumHeight) ||
            !std::isfinite(terrain.bottomLevel) ||
            !std::isfinite(terrain.topLevel) ||
            requestedMinimumHeight < -2000.0f ||
            requestedMinimumHeight >= terrain.topLevel - 1.0f ||
            terrain.topLevel - requestedMinimumHeight > 512.0f ||
            std::abs(terrain.bottomLevel - requestedMinimumHeight) < 0.0001f)
            return false;

        terrain.Generation_Cancel();
        const std::size_t side = static_cast<std::size_t>(
            TerrainChunkCountPerSide(terrain.generation));
        if (terrain.chunks.size() != side * side)
            return false; // Incomplete terrain must not be partially migrated.

        // Validate EVERY resident chunk and vertex before changing the
        // terrain minimum or releasing any R16 texture resources.
        for (const auto& [coordinate, chunk] : terrain.chunks)
        {
            if (chunk.invalidated ||
                chunk.heightmap_data.size() != wi::terrain::vertexCount)
                return false;
            const auto* mesh = scene.meshes.GetComponent(chunk.entity);
            if (mesh == nullptr ||
                mesh->vertex_positions.size() != wi::terrain::vertexCount)
                return false;
            for (const auto& vertex : mesh->vertex_positions)
            {
                if (!std::isfinite(vertex.y) ||
                    vertex.y < requestedMinimumHeight - 0.0001f ||
                    vertex.y > terrain.topLevel + 0.0001f)
                    return false;
            }
        }

        // A persistent marker distinguishes an intentionally expanded
        // floor from other terrain edits. It also protects future ring
        // expansion after a save/reopen from generating cliffs where new
        // procedural chunks meet previously authored world-zero chunks.
        auto* metadata = scene.metadatas.GetComponent(terrain.terrainEntity);
        float originalMinimum = terrain.bottomLevel;
        if (metadata != nullptr &&
            metadata->string_values.has(TerrainHeightFloorOriginalKey))
        {
            const auto savedOriginal =
                metadata->string_values.get(TerrainHeightFloorOriginalKey);
            try { originalMinimum = std::stof(savedOriginal); }
            catch (...) { return false; }
            if (!std::isfinite(originalMinimum) ||
                requestedMinimumHeight > originalMinimum + 0.0001f)
                return false;
        }

        // Mesh, root position, BVHs, physics, grass and painted material
        // masks stay exactly as they are. Rebuild only the R16 textures
        // against the expanded vertical interval. Never restart the
        // background terrain generator or invalidate terrain chunks.
        const float priorMinimum = terrain.bottomLevel;
        if (!RebaseGeneratorRange(scene,terrain,requestedMinimumHeight)) return false;
        metadata=scene.metadatas.GetComponent(terrain.terrainEntity);
        terrain.bottomLevel = requestedMinimumHeight;
        for (auto& [coordinate, chunk] : terrain.chunks)
        {
            auto* mesh = scene.meshes.GetComponent(chunk.entity);
            UpdateTerrainChunkHeightData(terrain, chunk, *mesh);
        }
        if (metadata == nullptr)
            metadata = &scene.metadatas.Create(terrain.terrainEntity);
        if (std::abs(requestedMinimumHeight - originalMinimum) < 0.0001f)
            metadata->string_values.erase(TerrainHeightFloorOriginalKey);
        else if (!metadata->string_values.has(TerrainHeightFloorOriginalKey))
            metadata->string_values.set(TerrainHeightFloorOriginalKey,
                std::to_string(priorMinimum));
        return true;
    }

    SetTerrainHeightFloorCommand::SetTerrainHeightFloorCommand(
        wi::scene::Scene& scene,
        const wi::ecs::Entity terrainEntity,
        const float targetMinimumHeight)
        : scene_(&scene), terrainEntity_(terrainEntity),
          targetMinimumHeight_(targetMinimumHeight) {}

    bool SetTerrainHeightFloorCommand::Execute()
    {
        if (scene_ == nullptr) return false;
        auto* terrain = scene_->terrains.GetComponent(terrainEntity_);
        if (terrain == nullptr) return false;
        if (!capturedPrevious_)
        {
            previousMinimumHeight_ = terrain->bottomLevel;
            if (!SetAuthoredTerrainHeightFloor(
                    *scene_, *terrain, targetMinimumHeight_))
                return false;
            capturedPrevious_ = true;
            return true;
        }
        // Redo must not overwrite a terrain range changed outside history.
        if (std::abs(terrain->bottomLevel - previousMinimumHeight_) > 0.0001f)
            return false;
        return SetAuthoredTerrainHeightFloor(
            *scene_, *terrain, targetMinimumHeight_);
    }

    void SetTerrainHeightFloorCommand::Undo()
    {
        if (!capturedPrevious_ || scene_ == nullptr) return;
        auto* terrain = scene_->terrains.GetComponent(terrainEntity_);
        if (terrain != nullptr &&
            std::abs(terrain->bottomLevel - targetMinimumHeight_) < 0.0001f)
        {
            // Undo after carving is correct only once the following carve
            // operation has itself been undone by the command history.
            (void)SetAuthoredTerrainHeightFloor(
                *scene_, *terrain, previousMinimumHeight_);
        }
    }

    bool CarveTerrainRiverbed(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const wi::ecs::Entity riverEntity,
        const float depthMeters,
        const float bankWidthMeters)
    {
        // Do not enable terrain_modifier_amount: Wicked would regenerate
        // authored chunks from procedural source, discarding sculpted data.
        if (HasRiverTerrainLayers(scene, terrain.terrainEntity)) return false;
        if (!std::isfinite(depthMeters) || !std::isfinite(bankWidthMeters) ||
            depthMeters < 0.05f || depthMeters > 5.0f ||
            bankWidthMeters < 0.5f || bankWidthMeters > 20.0f ||
            terrain.scene != &scene || terrain.chunks.empty())
        {
            return false;
        }
        const auto* spline = scene.splines.GetComponent(riverEntity);
        const auto* material = scene.materials.GetComponent(riverEntity);
        if (spline == nullptr || material == nullptr ||
            material->shaderType != wi::scene::MaterialComponent::SHADERTYPE_WATER ||
            spline->terrain_modifier_amount != 0 ||
            spline->spline_node_entities.size() < 2 ||
            spline->spline_node_entities.size() > 512 ||
            !std::isfinite(spline->width) || spline->width <= 0)
        {
            return false;
        }
        const float halfWidth = spline->width;
        const float totalRadius = halfWidth + bankWidthMeters;
        std::vector<XMFLOAT3> nodes;
        nodes.reserve(spline->spline_node_entities.size());
        float minX = FLT_MAX, minZ = FLT_MAX;
        float maxX = -FLT_MAX, maxZ = -FLT_MAX;
        const auto* terrainRoot = scene.transforms.GetComponent(terrain.terrainEntity);
        if (terrainRoot == nullptr) return false;
        // Heightmap edits operate in chunk-local Y and require one world
        // metre to equal one local vertical metre. Rotated/non-unit-height
        // terrain needs a separate, transform-aware authoring contract.
        XMFLOAT3 verticalAxis;
        XMStoreFloat3(&verticalAxis, XMVector3TransformNormal(
            XMVectorSet(0, 1, 0, 0), terrainRoot->GetWorldMatrix()));
        if (!std::isfinite(verticalAxis.y) ||
            std::abs(verticalAxis.x) > 0.001f ||
            std::abs(verticalAxis.y - 1.0f) > 0.001f ||
            std::abs(verticalAxis.z) > 0.001f)
            return false;
        XMFLOAT3 rootWorld;
        XMStoreFloat3(&rootWorld, XMVector3TransformCoord(
            XMVectorZero(), terrainRoot->GetWorldMatrix()));
        const float worldFloor = rootWorld.y + terrain.bottomLevel;
        for (const auto nodeID : spline->spline_node_entities)
        {
            if (!scene.transforms.Contains(nodeID)) return false;
            XMFLOAT3 position;
            XMStoreFloat3(&position, XMVector3TransformCoord(XMVectorZero(),
                scene.ComputeEntityMatrixRecursive(nodeID)));
            if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) ||
                position.y - depthMeters < worldFloor + 0.001f)
            {
                // A newly created world-zero terrain is at its heightmap
                // encoding floor; silently clamping would make a fake trench.
                return false;
            }
            nodes.push_back(position);
            minX = std::min(minX, position.x);
            maxX = std::max(maxX, position.x);
            minZ = std::min(minZ, position.z);
            maxZ = std::max(maxZ, position.z);
        }
        for (std::size_t i = 1; i < nodes.size(); ++i)
        {
            const float dx = nodes[i].x - nodes[i - 1].x;
            const float dz = nodes[i].z - nodes[i - 1].z;
            if (dx * dx + dz * dz < 0.01f) return false;
        }
        // Sample the same native curve as the visible ribbon, rather than
        // carving straight chords between authored handles. Build a private
        // world-space evaluator so recently edited transforms do not depend
        // on the next asynchronous scene spline update.
        wi::scene::SplineComponent curve;
        curve.SetLooped(spline->IsLooped());
        for (const auto nodeID : spline->spline_node_entities)
        {
            wi::scene::TransformComponent transform;
            transform.MatrixTransform(scene.ComputeEntityMatrixRecursive(nodeID));
            transform.UpdateTransform();
            curve.spline_node_transforms.push_back(transform);
        }
        curve.PrecomputeSplineNodeDistances();
        const std::size_t sampleCount = std::max<std::size_t>(2,
            (nodes.size() - 1) * static_cast<std::size_t>(
                std::clamp(spline->mesh_generation_subdivision, 1, 24)));
        nodes.clear();
        minX = minZ = FLT_MAX;
        maxX = maxZ = -FLT_MAX;
        for (std::size_t i = 0; i < sampleCount; ++i)
        {
            XMFLOAT3 position;
            XMStoreFloat3(&position, curve.EvaluateSplineAt(
                static_cast<float>(i) / static_cast<float>(sampleCount - 1)).r[3]);
            if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                !std::isfinite(position.z) ||
                position.y - depthMeters < worldFloor + 0.001f)
                return false;
            nodes.push_back(position);
            minX = std::min(minX, position.x);
            maxX = std::max(maxX, position.x);
            minZ = std::min(minZ, position.z);
            maxZ = std::max(maxZ, position.z);
        }
        // Reduce the terrain-grid snapshot to potentially affected chunks.
        const XMFLOAT3 boundsCentre(
            (minX + maxX) * 0.5f, 0, (minZ + maxZ) * 0.5f);
        const float dx = (maxX - minX) * 0.5f;
        const float dz = (maxZ - minZ) * 0.5f;
        const float boundsRadius =
            std::sqrt(dx * dx + dz * dz) + totalRadius + 2.0f;
        if (!std::isfinite(boundsRadius)) return false;

        // Must run before the NEXT scene update (EVENT_THREAD_SAFE_POINT),
        // never after viewport descriptors have been prepared.
        terrain.Generation_Cancel();
        TerrainGrid grid = BuildTerrainGrid(
            scene, terrain, &boundsCentre, boundsRadius);
        if (grid.empty()) return false;
        std::unordered_map<TerrainGridKey, float, TerrainGridKeyHash> changes;
        for (const auto& entry : grid)
        {
            const auto& vertex = entry.second;
            const XMFLOAT3& point = vertex.worldPosition;
            float nearestDistanceSquared = FLT_MAX;
            float waterY = 0;
            for (std::size_t i = 1; i < nodes.size(); ++i)
            {
                const XMFLOAT3& start = nodes[i - 1];
                const XMFLOAT3& end = nodes[i];
                const float vx = end.x - start.x, vz = end.z - start.z;
                const float lengthSquared = vx * vx + vz * vz;
                if (lengthSquared < 0.000001f) continue;
                const float t = std::clamp(((point.x - start.x) * vx +
                    (point.z - start.z) * vz) / lengthSquared, 0.0f, 1.0f);
                const float ex = point.x - (start.x + vx * t);
                const float ez = point.z - (start.z + vz * t);
                const float dist2 = ex * ex + ez * ez;
                if (dist2 < nearestDistanceSquared)
                {
                    nearestDistanceSquared = dist2;
                    waterY = start.y + (end.y - start.y) * t;
                }
            }
            if (nearestDistanceSquared >= totalRadius * totalRadius)
                continue;
            const float dist = std::sqrt(nearestDistanceSquared);
            const float edge = std::clamp(
                (totalRadius - dist) / bankWidthMeters, 0.0f, 1.0f);
            const float weight = edge * edge * (3.0f - 2.0f * edge);
            const float desiredWorldY = waterY - depthMeters;
            const float newWorldY = std::min(point.y,
                point.y + weight * (desiredWorldY - point.y));
            const float newLocalY =
                vertex.height + (newWorldY - point.y);
            if (newLocalY < terrain.bottomLevel - 0.0001f)
                return false; // Fail closed; no vertices changed yet.
            if (vertex.height - newLocalY > 0.0001f)
                changes.emplace(entry.first, newLocalY);
        }
        if (changes.empty()) return false;
        std::unordered_set<wi::terrain::ChunkData*> modified;
        for (const auto& change : changes)
        {
            auto& vertex = grid.at(change.first);
            vertex.height = change.second;
            for (std::size_t i = 0; i < vertex.referenceCount; ++i)
            {
                const auto& reference = vertex.references[i];
                reference.mesh->vertex_positions[reference.index].y =
                    change.second;
                modified.insert(reference.chunk);
            }
            for (std::int64_t z = -1; z <= 1; ++z)
            {
                for (std::int64_t x = -1; x <= 1; ++x)
                {
                    const auto neighbor = grid.find(
                        {change.first.x + x, change.first.z + z});
                    if (neighbor == grid.end()) continue;
                    for (std::size_t i = 0; i < neighbor->second.referenceCount; ++i)
                        modified.insert(neighbor->second.references[i].chunk);
                }
            }
        }
        RebuildTerrainChunks(terrain, grid, modified, false);
        return true;
    }

    bool SculptTerrain(
        wi::scene::Scene& scene,
        wi::terrain::Terrain& terrain,
        const XMFLOAT3& center,
        const float radius,
        const float strength,
        const float falloff,
        const TerrainSculptMode mode,
        const float flattenHeight)
    {
        if (radius <= 0.0f || strength <= 0.0f) return false;
        TerrainStageTrace trace("sculpt_total");
        terrain.Generation_Cancel();
        TerrainGrid grid = BuildTerrainGrid(
            scene,
            terrain,
            &center,
            radius);
        if (grid.empty()) return false;

        const bool layered = HasRiverTerrainLayers(scene, terrain.terrainEntity);
        TerrainSculptState baseline;
        std::unordered_map<wi::ecs::Entity, TerrainChunkHeights*> baselineByEntity;
        if (layered)
        {
            std::string error;
            if (!ReadRiverTerrainBaseline(scene, terrain.terrainEntity, baseline, error))
                return false;
            for (auto& chunk : baseline.chunks) baselineByEntity.emplace(chunk.entity, &chunk);
            for (auto& [key, vertex] : grid)
            {
                const auto& reference = vertex.references[0];
                const auto found = baselineByEntity.find(reference.chunk->entity);
                if (found == baselineByEntity.end() || reference.index >= found->second->heights.size())
                    return false;
                const float base = found->second->heights[reference.index];
                vertex.worldPosition.y += base - vertex.height;
                vertex.height = base;
            }
        }

        std::unordered_map<TerrainGridKey, float, TerrainGridKeyHash>
            nextHeights;
        for (const auto& entry : grid)
        {
            const auto& key = entry.first;
            const auto& vertex = entry.second;
            const float dx = vertex.worldPosition.x - center.x;
            const float dz = vertex.worldPosition.z - center.z;
            const float distance = std::sqrt(dx * dx + dz * dz);
            if (distance > radius) continue;

            const float edge = std::clamp(
                1.0f - distance / radius,
                0.0f,
                1.0f);
            // A linear radial profile leaves a cusp under every brush dab.
            // Ease both ends for new height strokes. Smooth and Flatten
            // retain their original weighting and saved heights are untouched.
            const bool round = mode == TerrainSculptMode::Raise || mode == TerrainSculptMode::Lower;
            const float profile = round ? edge * edge * (3.0f - 2.0f * edge) : edge;
            const float weight = strength * std::pow(
                profile,
                1.0f + std::clamp(falloff, 0.0f, 1.0f) * 3.0f);
            float next = vertex.height;
            switch (mode)
            {
            case TerrainSculptMode::Raise:
                next += weight;
                break;
            case TerrainSculptMode::Lower:
                next -= weight;
                break;
            case TerrainSculptMode::Smooth:
            {
                float sum = 0.0f;
                std::size_t count = 0;
                for (std::int64_t z = -1; z <= 1; ++z)
                {
                    for (std::int64_t x = -1; x <= 1; ++x)
                    {
                        const auto neighbour = grid.find(
                            {key.x + x, key.z + z});
                        if (neighbour == grid.end()) continue;
                        sum += neighbour->second.height;
                        ++count;
                    }
                }
                if (count > 0)
                {
                    const float mean = sum / static_cast<float>(count);
                    next += (mean - next) * std::min(weight, 1.0f);
                }
                break;
            }
            case TerrainSculptMode::Flatten:
                next += (flattenHeight - next) * std::min(weight, 1.0f);
                break;
            }
            // The brush must keep its live mesh and Jolt shape inside the
            // same envelope as the serialized R16 heightmap. Texture-only
            // clamping would otherwise change the authored shape on reopening.
            // River composition retains its separate fail-closed range check.
            next = std::clamp(next, terrain.bottomLevel, terrain.topLevel);
            if (!NearlyEqual(next, vertex.height))
            {
                nextHeights.emplace(key, next);
            }
        }
        if (nextHeights.empty()) return false;

        if (layered)
        {
            for (const auto& [key, height] : nextHeights)
            {
                const auto& vertex = grid.at(key);
                for (std::size_t i=0; i<vertex.referenceCount; ++i)
                {
                    const auto& reference = vertex.references[i];
                    auto found = baselineByEntity.find(reference.chunk->entity);
                    if (found == baselineByEntity.end()) return false;
                    found->second->heights[reference.index] = height;
                }
            }
            std::string error;
            return SetRiverTerrainBaseline(scene, terrain.terrainEntity, baseline, error, false);
        }

        std::unordered_set<wi::terrain::ChunkData*> changedChunks;
        for (const auto& change : nextHeights)
        {
            auto& vertex = grid.at(change.first);
            vertex.height = change.second;
            for (std::size_t index = 0;
                index < vertex.referenceCount; ++index)
            {
                const auto& reference = vertex.references[index];
                reference.mesh->vertex_positions[reference.index].y =
                    change.second;
                changedChunks.insert(reference.chunk);
            }

            for (std::int64_t z = -1; z <= 1; ++z)
            {
                for (std::int64_t x = -1; x <= 1; ++x)
                {
                    const auto neighbour = grid.find(
                        {change.first.x + x, change.first.z + z});
                    if (neighbour == grid.end()) continue;
                    for (std::size_t index = 0;
                        index < neighbour->second.referenceCount; ++index)
                    {
                        const auto& reference =
                            neighbour->second.references[index];
                        changedChunks.insert(reference.chunk);
                    }
                }
            }
        }
        RebuildTerrainChunks(terrain, grid, changedChunks, false);
        return true;
    }

    SculptTerrainCommand::SculptTerrainCommand(wi::scene::Scene& scene,
        const wi::ecs::Entity terrainEntity, TerrainSculptState before,
        TerrainSculptState after)
        : scene_(&scene), terrainEntity_(terrainEntity), before_(std::move(before)), after_(std::move(after)) {}

    bool SculptTerrainCommand::Execute() { return Apply(after_); }
    void SculptTerrainCommand::Undo() { Apply(before_); }
    bool SculptTerrainCommand::Apply(const TerrainSculptState& state)
    {
        if (scene_ == nullptr) return false;
        auto* terrain = scene_->terrains.GetComponent(terrainEntity_);
        return terrain != nullptr && ApplyTerrainSculpt(*scene_, *terrain, state);
    }
}
