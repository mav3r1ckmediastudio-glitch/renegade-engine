#pragma once

#include "renegade/bridge/MaterialService.h"
#include "renegade/bridge/SurfaceMapping.h"

namespace renegade::bridge
{
    // One existing material, one object, one slot across all LODs. Never
    // modify the material's texture bindings or the original asset.
    class SurfaceMaterialCommand final : public ICommand
    {
        using Entity = wi::ecs::Entity;
        using Scene = wi::scene::Scene;
        Scene& scene_;
        Entity object_ = 0, material_ = 0, original_ = 0, copy_ = 0;
        size_t slot_ = 0, stride_ = 0;
        std::vector<Entity> before_;
        bool applied_ = false;

    public:
        static bool CanAssign(const Scene& scene, Entity object, int subset, Entity material)
        {
            const auto* o=scene.objects.GetComponent(object);
            const auto* m=o ? scene.meshes.GetComponent(o->meshID) : nullptr;
            if (!m || subset<0 || size_t(subset)>=m->subsets.size() ||
                !scene.materials.Contains(material) || IsTerrainOwnedMaterial(scene,material) ||
                m->IsDynamic() || m->IsSkinned() || !m->morph_targets.empty() ||
                !m->vertex_boneindices.empty() || !m->vertex_boneweights.empty() ||
                !m->vertex_boneindices2.empty() || !m->vertex_boneweights2.empty() ||
                scene.softbodies.Contains(o->meshID) || scene.impostors.Contains(o->meshID))
                return false;
            const auto stride=m->subsets_per_lod ? m->subsets_per_lod : m->subsets.size();
            if (m->subsets.size()%stride || m->subsets[subset].indexCount==0) return false;
            for (size_t i=size_t(subset)%stride;i<m->subsets.size();i+=stride)
            {
                const auto& s=m->subsets[i];
                if (s.indexCount%3 || size_t(s.indexOffset)+s.indexCount>m->indices.size() ||
                    IsTerrainOwnedMaterial(scene,s.materialID)) return false;
            }
            return true;
        }

        SurfaceMaterialCommand(Scene& scene, Entity object, int slot, Entity material)
            : scene_(scene), object_(object), material_(material), slot_(size_t(slot)) {}

        bool Execute() override
        {
            if (applied_ || !CanAssign(scene_,object_,int(slot_),material_)) return false;
            auto* object=scene_.objects.GetComponent(object_);
            auto* mesh=scene_.meshes.GetComponent(object->meshID);
            const auto stride=mesh->subsets_per_lod ? mesh->subsets_per_lod : mesh->subsets.size();
            if (before_.empty())
            {
                if (mesh->subsets[slot_].materialID==material_) return false;
                original_=object->meshID;
                stride_=stride;
                slot_%=stride;
                for (size_t i=slot_;i<mesh->subsets.size();i+=stride)
                    before_.push_back(mesh->subsets[i].materialID);
                if (SurfaceMapping::Shared(scene_,original_,object_)) copy_=wi::ecs::CreateEntity();
            }
            if (original_!=object->meshID || stride_!=stride ||
                before_.size()*stride!=mesh->subsets.size()) return false;
            for (size_t lod=0;lod<before_.size();++lod)
                if (mesh->subsets[lod*stride+slot_].materialID!=before_[lod]) return false;
            if (copy_)
            {
                if (scene_.meshes.Contains(copy_)) return false;
                auto local=SurfaceMapping::Clone(*mesh);
                local.SetSubsetMaterial(uint32_t(slot_),material_);
                local.CreateRenderData();
                if (local.IsBVHEnabled()) local.BuildBVH();
                scene_.meshes.Create(copy_)=std::move(local);
                object->meshID=copy_;
            }
            else mesh->SetSubsetMaterial(uint32_t(slot_),material_);
            applied_=true;
            return true;
        }

        bool TryUndo() override
        {
            const Entity id=copy_ ? copy_ : original_;
            auto* object=scene_.objects.GetComponent(object_);
            auto* mesh=scene_.meshes.GetComponent(id);
            if (!applied_ || !object || object->meshID!=id || !mesh ||
                !scene_.meshes.Contains(original_) || mesh->subsets.size()!=stride_*before_.size() ||
                SurfaceMapping::Shared(scene_,id,object_)) return false;
            for (size_t i=slot_;i<mesh->subsets.size();i+=stride_)
                if (mesh->subsets[i].materialID!=material_) return false;
            if (copy_)
            {
                object->meshID=original_;
                scene_.meshes.Remove(copy_);
            }
            else
            {
                for (size_t lod=0;lod<before_.size();++lod)
                    mesh->subsets[lod*stride_+slot_].materialID=before_[lod];
            }
            applied_=false;
            return true;
        }
        void Undo() override { (void)TryUndo(); }
    };

    // Native primitives can store an object, material and mesh on one
    // entity. After a drop the object's current mesh is authoritative.
    inline std::vector<wi::ecs::Entity> CollectSurfaceMaterials(
        const wi::scene::Scene& scene, wi::ecs::Entity selected)
    {
        const auto* o=scene.objects.GetComponent(selected);
        if (!o || (!scene.materials.Contains(selected) && !scene.meshes.Contains(selected)))
            return CollectEditableMaterialEntities(scene,selected);
        std::vector<wi::ecs::Entity> ids;
        const auto* mesh=scene.meshes.GetComponent(o->meshID);
        if (mesh)
            for (const auto& s : mesh->subsets)
                if (scene.materials.Contains(s.materialID) && !IsTerrainOwnedMaterial(scene,s.materialID) &&
                    std::find(ids.begin(),ids.end(),s.materialID)==ids.end())
                    ids.push_back(s.materialID);
        return ids;
    }
}
