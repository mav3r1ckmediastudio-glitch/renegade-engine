#pragma once
#include "renegade/bridge/ProjectMaterials.h"
#include "renegade/bridge/AtmosphereCommand.h"
#include "renegade/bridge/SurfaceMaterialCommand.h"

namespace renegade::tests
{
    // Two instances share a two-slot mesh. The slots share two corners,
    // and the lower LOD also references the corners of the first slot.
    inline bool SurfaceMappingGraphicsProof()
    {
        using namespace bridge;
        auto storage = std::make_unique<wi::scene::Scene>();
        auto& scene = *storage;
        const auto stone = scene.Entity_CreateMaterial("Stone");
        const auto trim = scene.Entity_CreateMaterial("Trim");
        const auto a = scene.Entity_CreateObject("Wall A");
        const auto b = scene.Entity_CreateObject("Wall B");
        const auto id = wi::ecs::CreateEntity();
        auto& mesh = scene.meshes.Create(id);
        mesh.vertex_positions={{0,0,0},{1,0,0},{0,1,0},{1,1,0}};
        mesh.vertex_normals.resize(4,XMFLOAT3(0,0,1));
        mesh.vertex_tangents.resize(4,XMFLOAT4(1,0,0,1));
        mesh.vertex_uvset_0={{0,0},{1,0},{0,1},{1,1}};
        mesh.vertex_uvset_1=mesh.vertex_uvset_0;
        mesh.indices={0,1,2,1,3,2,0,1,2,1,3,2};
        mesh.subsets_per_lod=2;
        for (uint32_t i=0;i<4;++i)
        {
            auto& slot=mesh.subsets.emplace_back();
            slot.materialID=i%2 ? trim : stone;
            slot.indexOffset=i*3;
            slot.indexCount=3;
        }
        mesh.CreateRenderData();
        scene.objects.GetComponent(a)->meshID=id;
        scene.objects.GetComponent(b)->meshID=id;
        const auto check=[](const wi::scene::MeshComponent& m)
        {
            const auto k=m.indices[1];
            return m.vertex_positions.size()==6 && k>=4 && k==m.indices[7] &&
                std::abs(m.vertex_uvset_0[k].x-.25f)<1e-5f &&
                std::abs(m.vertex_uvset_0[k].y+.5f)<1e-5f &&
                std::abs(m.vertex_tangents[k].y-1.f)<1e-5f &&
                m.vertex_uvset_1[k].x==1 && m.indices[3]==1 &&
                m.vertex_uvset_0[1].x==1 && m.vertex_uvset_0[1].y==0;
        };
        if (SurfaceMapping::Begin(scene,a,0,trim)) return false;
        const auto brick=scene.Entity_CreateMaterial("Brick");
        if (SurfaceMaterialCommand(scene,a,0,stone).Execute() ||
            SurfaceMaterialCommand(scene,a,-1,brick).Execute() ||
            SurfaceMaterialCommand(scene,a,4,brick).Execute() ||
            SurfaceMaterialCommand(scene,a,0,wi::ecs::INVALID_ENTITY).Execute() ||
            scene.meshes.GetCount()!=1) return false;
        SurfaceMaterialCommand drop(scene,a,0,brick);
        if (!drop.Execute()) return false;
        const auto changed=scene.objects.GetComponent(a)->meshID;
        const auto* assigned=scene.meshes.GetComponent(changed);
        if (!assigned || changed==id || assigned->subsets[0].materialID!=brick ||
            assigned->subsets[2].materialID!=brick || assigned->subsets[1].materialID!=trim ||
            assigned->subsets[3].materialID!=trim || scene.objects.GetComponent(b)->meshID!=id ||
            scene.meshes.GetComponent(id)->subsets[0].materialID!=stone ||
            scene.materials.GetCount()!=3 || !drop.TryUndo() || scene.meshes.GetCount()!=1 ||
            !drop.Execute() || scene.objects.GetComponent(a)->meshID!=changed ||
            !drop.TryUndo() || scene.objects.GetComponent(a)->meshID!=id) return false;
        {
            SurfaceSample sample;
            if (!sample.Capture(scene,stone) || SurfaceSlot(scene,a,stone)!=0) return false;
            const auto source=CaptureMaterial(sample.value);
            for (int i=1;i<=7;++i)
            {
                const auto finish=SurfaceFinish(source,i);
                if (finish.baseColor.x!=source.baseColor.x || finish.texMulAdd.x!=source.texMulAdd.x) return false;
            }
            CopySurfaceCommand local(scene,a,0,sample);
            if (!local.Execute()) return false;
            const auto localMesh=scene.objects.GetComponent(a)->meshID;
            const auto* unique=scene.meshes.GetComponent(localMesh);
            if (!unique || localMesh==id || unique->subsets[0].materialID!=local.MaterialID() ||
                unique->subsets[2].materialID!=local.MaterialID() || unique->subsets[1].materialID!=trim ||
                scene.objects.GetComponent(b)->meshID!=id) return false;
            scene.materials.GetComponent(local.MaterialID())->baseColor.x=.22f;
            if (scene.materials.GetComponent(stone)->baseColor.x!=source.baseColor.x ||
                !local.TryUndo() || scene.materials.Contains(local.MaterialID()) ||
                scene.objects.GetComponent(a)->meshID!=id || !local.Execute() || !local.TryUndo()) return false;
        }
        {
            using C=AtmosphereCommand;
            const auto weather=wi::ecs::CreateEntity();
            auto& w=scene.weathers.Create(weather);
            const auto before=C::Read(w,C::Field::Small);
            C bad(scene,weather,C::Field::Medium,{.1f,.7f,.4f,.8f});
            C gradient(scene,weather,C::Field::Small,{.05f,.18f,.27f,.63f});
            C horizon(scene,weather,C::Field::Horizon,{.2f,.3f,.4f,1});
            if (bad.Execute() || !gradient.Execute() || !horizon.Execute() || !w.IsOverrideFogColor() ||
                w.horizon.z!=.4f || C::Read(w,C::Field::Small).w!=.63f || !horizon.TryUndo() ||
                !gradient.TryUndo() || C::Read(w,C::Field::Small).w!=before.w) return false;
            scene.weathers.Remove(weather);
        }
        auto edit=SurfaceMapping::Begin(scene,a,0,stone);
        const XMFLOAT4 base(1,1,0,0), turn(1,1,.25f,.5f);
        if (!edit || !edit->Preview(scene,base,base,0) || scene.meshes.GetCount()!=1 ||
            !edit->Preview(scene,base,turn,90)) return false;
        const auto local=scene.objects.GetComponent(a)->meshID;
        if (local==id || !check(*scene.meshes.GetComponent(local)) ||
            scene.objects.GetComponent(b)->meshID!=id ||
            scene.meshes.GetComponent(id)->vertex_positions.size()!=4 ||
            scene.meshes.GetComponent(id)->vertex_uvset_0[1].x!=1 ||
            scene.materials.GetComponent(stone)->texMulAdd.z!=0) return false;
        SurfaceMappingCommand command(scene,edit);
        if (!command.TryUndo() || scene.meshes.GetCount()!=1 ||
            scene.objects.GetComponent(a)->meshID!=id || !command.Execute() ||
            !check(*scene.meshes.GetComponent(local))) return false;
        auto next=SurfaceMapping::Begin(scene,a,0,stone);
        if (!next || !next->Preview(scene,base,{2,2,0,0},0) || scene.meshes.GetCount()!=2 ||
            !next->Restore(scene) || !check(*scene.meshes.GetComponent(local))) return false;

        SurfaceMaterialCommand rebind(scene,a,0,brick);
        if (!rebind.Execute() || scene.objects.GetComponent(a)->meshID!=local ||
            !check(*scene.meshes.GetComponent(local)) || !rebind.TryUndo() ||
            scene.meshes.GetComponent(local)->subsets[0].materialID!=stone ||
            !rebind.Execute() || scene.meshes.GetCount()!=2) return false;
        wi::Archive archive;
        scene.Serialize(archive);
        archive.SetReadModeAndResetPos(true);
        auto reopened=std::make_unique<wi::scene::Scene>();
        reopened->Serialize(archive);
        if (reopened->objects.GetCount()!=2 || reopened->meshes.GetCount()!=2) return false;
        const auto* first=reopened->meshes.GetComponent(reopened->objects[0].meshID);
        const auto* second=reopened->meshes.GetComponent(reopened->objects[1].meshID);
        if (!first || !second || first==second) return false;
        if (first->vertex_positions.size()==4) std::swap(first,second);
        return check(*first) && second->vertex_positions.size()==4 &&
            second->vertex_uvset_0[1].x==1 &&
            first->subsets[0].materialID!=second->subsets[0].materialID &&
            first->subsets[2].materialID==first->subsets[0].materialID &&
            first->subsets[1].materialID==second->subsets[1].materialID &&
            reopened->materials.Contains(first->subsets[0].materialID);
    }
}
