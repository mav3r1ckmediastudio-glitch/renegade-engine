#pragma once

#include "renegade/bridge/SoftBodyPhysicsService.h"

namespace renegade::bridge
{
    enum class ClothEdge { Top, Left, Right, Bottom, Front, Back };

    // Work in mesh space. Keep coincident graphic vertices at UV seams pinned
    // together. Reject collapsed axes instead of pinning an entire flat mesh.
    inline bool CollectClothEdge(const wi::scene::MeshComponent& mesh,
        ClothEdge edge, wi::vector<uint32_t>& pins)
    {
        pins.clear();
        const auto coordinate = [edge](const XMFLOAT3& p)
        {
            switch (edge)
            {
            case ClothEdge::Left: return -p.x;
            case ClothEdge::Right: return p.x;
            case ClothEdge::Bottom: return -p.y;
            case ClothEdge::Front: return p.z;
            case ClothEdge::Back: return -p.z;
            default: return p.y;
            }
        };
        const auto& points = mesh.vertex_positions;
        if (points.empty()) return false;
        float low = coordinate(points.front()), high = low;
        for (const auto& p : points)
        {
            const auto value = coordinate(p);
            if (!std::isfinite(value)) return false;
            low = std::min(low, value);
            high = std::max(high, value);
        }
        const float span = high - low;
        if (!(span > 0.f) || !std::isfinite(span)) return false;
        const float threshold = high - span * .0001f;
        for (size_t i = 0; i < points.size(); ++i)
            if (coordinate(points[i]) >= threshold) pins.push_back(static_cast<uint32_t>(i));
        return !pins.empty() && pins.size() < points.size();
    }

    inline bool HasClothSkin(const wi::scene::MeshComponent& mesh)
    {
        return mesh.armatureID != wi::ecs::INVALID_ENTITY ||
            !mesh.vertex_boneindices.empty() || !mesh.vertex_boneweights.empty() ||
            !mesh.vertex_boneindices2.empty() || !mesh.vertex_boneweights2.empty();
    }

    // Creation and its initial pins form one undo step. The existing soft-body
    // component and its weights are the only serialized representation.
    class CreateClothCommand final : public ICommand
    {
    public:
        CreateClothCommand(wi::scene::Scene& scene, wi::ecs::Entity object, ClothEdge edge)
            : scene_(scene), object_(object), edge_(edge) {}

        bool Execute() override
        {
            if (GetSoftBodyCreationBlock(scene_, object_) != SoftBodyCreationBlock::None)
                return false;
            const auto id = ResolveSoftBodyMeshEntity(scene_, object_);
            const auto* mesh = scene_.meshes.GetComponent(id);
            wi::vector<uint32_t> pins;
            if (!mesh || HasClothSkin(*mesh) || mesh->indices.size() < 3 || !CollectClothEdge(*mesh, edge_, pins))
                return false;
            SoftBodyPhysicsState state;
            state.vertexRadius = .02f;
            state.windEnabled = true;
            CreateSoftBodyPhysicsCommand create(scene_, object_, state);
            if (!create.Execute()) return false;
            if (!SetSoftBodyPinsCommand(scene_, object_, std::move(pins)).Execute())
            {
                create.Undo();
                return false;
            }
            mesh_ = id;
            return true;
        }

        void Undo() override
        {
            // Native simulation may have generated bone streams since creation.
            if (mesh_ != wi::ecs::INVALID_ENTITY)
                RemoveSoftBodyPhysicsCommand(scene_, mesh_).Execute();
        }

    private:
        wi::scene::Scene& scene_;
        wi::ecs::Entity object_;
        ClothEdge edge_;
        wi::ecs::Entity mesh_ = wi::ecs::INVALID_ENTITY;
    };
}
