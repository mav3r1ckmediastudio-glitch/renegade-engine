#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/TerrainService.h"
#include "renegade/bridge/PreparedSceneAssembly.h"
#include "renegade/bridge/FlightVehicleService.h"
#include "renegade/bridge/CollisionService.h"
#include "renegade/bridge/FootstepSurface.h"
#include <set>
#include "../Runtime/src/RuntimeFootsteps.h"
#include "renegade/bridge/TerrainPropPhysicsAdapter.h"
#include <cctype>
#include <set>
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <cfloat>
#include <stdexcept>

using namespace renegade::bridge;
namespace fs = std::filesystem;
using Scene = wi::scene::Scene;
using Entity = wi::ecs::Entity;
constexpr auto invalid = wi::ecs::INVALID_ENTITY;

namespace
{
    void Require(bool condition, const std::string& message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct Bounds
    {
        XMFLOAT3 low{FLT_MAX, FLT_MAX, FLT_MAX}, high{-FLT_MAX, -FLT_MAX, -FLT_MAX};
        void Include(XMFLOAT3 p)
        {
            low = {std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high = {std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        }
    };

    Bounds MeshBounds(const Scene& scene, Entity root = invalid)
    {
        Bounds result;
        for (size_t i = 0; i < scene.objects.GetCount(); ++i)
        {
            const auto entity = scene.objects.GetEntity(i);
            if (root != invalid && entity != root && !scene.Entity_IsDescendant(entity, root)) continue;
            const auto* mesh = scene.meshes.GetComponent(scene.objects[i].meshID);
            const auto* transform = scene.transforms.GetComponent(entity);
            if (!transform || !mesh) continue;
            const auto world = transform->GetLocalMatrix() * scene.ComputeParentMatrixRecursive(entity);
            for (const auto& vertex : mesh->vertex_positions)
            {
                XMFLOAT3 p;
                XMStoreFloat3(&p, XMVector3TransformCoord(XMLoadFloat3(&vertex), world));
                result.Include(p);
            }
        }
        Require(result.low.y <= result.high.y, "No positioned mesh vertices in exemplar");
        return result;
    }

    void Save(Scene& scene, const fs::path& path)
    {
        wi::Archive output(path.generic_u8string(), false, false);
        Require(output.IsOpen(),"Could not open level for saving");
        scene.Serialize(output);
        Require(output.SaveFile(path.generic_u8string()),"Could not write level");
        output = wi::Archive();
    }

    void Read(Scene& scene, const fs::path& path)
    {
        wi::Archive archive(path.generic_u8string(), true);
        Require(archive.IsOpen(), "Could not read " + path.u8string());
        scene.Serialize(archive);
        Require(archive.GetPos() == archive.GetSize(), "Incomplete level archive");
    }

    void Ground(Scene& scene, float grade)
    {
        Require(scene.terrains.GetCount()==0, "Example already contains terrain");
        Require(scene.weathers.GetCount()>0,"Terrain requires an authored environment");
        TerrainState settings;
        settings.visibleChunkRadius=1;
        settings.propChunkRadius=0;
        settings.physicsChunkRadius=2;
        const Entity land = CreateTerrain(scene,settings,"Terrain");
        auto* terrain=scene.terrains.GetComponent(land);
        Require(terrain!=nullptr,"Terrain creation failed");
        auto& pose=*scene.transforms.GetComponent(land);
        pose.translation_local.y=grade;
        pose.SetDirty();
        pose.UpdateTransform();
        auto ready=[&]{
            if (terrain->chunks.size()!=9 || terrain->IsGenerationBusy()) return false;
            for (const auto& pair:terrain->chunks)
                if (pair.second.invalidated || !scene.meshes.Contains(pair.second.entity)) return false;
            return true;
        };
        const auto deadline=GetTickCount64()+60000;
        do
        {
            wi::eventhandler::FireEvent(wi::eventhandler::EVENT_THREAD_SAFE_POINT,0);
            scene.Update(1.f/60.f);
            while (terrain->IsGenerationBusy() && GetTickCount64()<deadline) Sleep(1);
        } while (!ready() && GetTickCount64()<deadline);
        terrain->Generation_Cancel();
        Require(ready(),"Terrain chunks failed to finish");
        const auto measured=MeshBounds(scene,land);
        Require(std::abs(measured.low.y-grade)<.03f && std::abs(measured.high.y-grade)<.03f,"Terrain grade mismatch");
        std::cout<<"Terrain ground Y "<<measured.low.y<<" to "<<measured.high.y<<std::endl;
    }

    void Start(Scene& scene,XMFLOAT3 feet,float yaw)
    {
        TransformState pose;
        pose.translation=feet;
        pose.translation.y+=.08f;
        XMStoreFloat4(&pose.rotation,XMQuaternionRotationRollPitchYaw(0,yaw,0));
        CreatePlayerStartCommand start(scene,pose);
        Require(start.Execute(),"Could not create a unique Player Start");
    }

    void Validate(const fs::path& path)
    {
        Scene loaded;
        Read(loaded,path);
        auto start=ResolvePlayerStart(loaded);
        Require(start.resolution==PlayerStartResolution::Success,"Missing or duplicate Player Start");
        Require(loaded.terrains.GetCount()==1 && loaded.terrains[0].IsPhysicsEnabled(),"Missing collidable terrain");
        const auto& land=loaded.terrains[0];
        const auto bounds=MeshBounds(loaded,loaded.terrains.GetEntity(0));
        const auto p=start.start.transform.translation;
        std::cout<<"Authored Player Start "<<p.x<<","<<p.y<<","<<p.z<<" landscape Y "<<bounds.low.y<<" to "<<bounds.high.y<<std::endl;
        Require(p.x>bounds.low.x && p.x<bounds.high.x && p.z>bounds.low.z && p.z<bounds.high.z,
            "Player Start outside terrain extent");
        float floor=-FLT_MAX;
        for (const auto& pair:land.chunks)
        {
            const auto entity=pair.second.entity;
            const auto* object=loaded.objects.GetComponent(entity);
            const auto* mesh=object ? loaded.meshes.GetComponent(object->meshID) : nullptr;
            if (!mesh) continue;
            const auto world=loaded.ComputeEntityMatrixRecursive(entity);
            const size_t begin=mesh->subsets.empty()?0:mesh->subsets.front().indexOffset;
            const size_t end=mesh->subsets.empty()?mesh->indices.size():begin+mesh->subsets.front().indexCount;
            for (size_t i=begin;i+2<end;i+=3)
            {
                XMFLOAT3 v[3];
                for (int k=0;k<3;++k)
                    XMStoreFloat3(&v[k],XMVector3TransformCoord(XMLoadFloat3(&mesh->vertex_positions[mesh->indices[i+k]]),world));
                const float ax=v[1].x-v[0].x, az=v[1].z-v[0].z, bx=v[2].x-v[0].x, bz=v[2].z-v[0].z;
                const float determinant=ax*bz-az*bx;
                if (std::abs(determinant)<1e-7f) continue;
                const float dx=p.x-v[0].x,dz=p.z-v[0].z;
                const float u=(dx*bz-dz*bx)/determinant,w=(ax*dz-az*dx)/determinant;
                if (u>=-.0001f && w>=-.0001f && u+w<=1.0001f)
                    floor=std::max(floor,v[0].y+u*(v[1].y-v[0].y)+w*(v[2].y-v[0].y));
            }
        }
        Require(floor>-FLT_MAX && p.y>=floor-.035f,"Player Start below the terrain surface");
        std::cout<<"Terrain immediately under Player Start "<<floor<<" m"<<std::endl;
        std::cout<<"PASS "<<path.filename().string()<<" terrain grade="<<bounds.high.y<<" spawn="<<p.x<<","<<p.y<<","<<p.z<<std::endl;
    }

    void PrepareCastle(const fs::path& path)
    {
        Scene scene;
        Read(scene,path);
        const auto resolved=ResolvePlayerStart(scene);
        Require(resolved.resolution==PlayerStartResolution::Success,"Original Moonlit Ruins needs a Player Start");
        const fs::path project=path.parent_path().parent_path().parent_path();
        const auto grass=(project / "Content/Textures/Scene/grassparticle.png").generic_u8string();
        auto restoreGrass=[&](wi::scene::MaterialComponent& material)
        {
            for (auto& slot:material.textures)
            {
                if (fs::u8path(slot.name).filename()!="grassparticle.png") continue;
                slot.name=grass;
                slot.resource=wi::resourcemanager::Load(grass,wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA);
                Require(slot.resource.IsValid() && slot.resource.GetTexture().IsValid(),"Could not load the stock grass texture");
            }
            material.SetDirty();
        };
        for (size_t i=0;i<scene.materials.GetCount();++i) restoreGrass(scene.materials[i]);
        for (size_t i=0;i<scene.terrains.GetCount();++i) restoreGrass(scene.terrains[i].grass_material);
        auto settings=resolved.start.settings;
        if (!settings.firstPersonArmsAssetId.empty() || !settings.primaryEquipmentAssetId.empty() ||
            !settings.offHandEquipmentAssetId.empty())
        {
            settings.firstPersonArmsAssetId.clear();
            settings.primaryEquipmentAssetId.clear();
            settings.offHandEquipmentAssetId.clear();
            SetPlayerControllerSettingsCommand clear(scene,resolved.start.entity,settings);
            Require(clear.Execute(),"Could not clear review equipment");
        }
        Save(scene,path);
        Validate(path);
    }

    void ExportVehicle(const fs::path& source, const fs::path& output, PlayerVehicleMode expected)
    {
        Scene original, prefab;
        wi::Archive input(source.generic_u8string(), true);
        Require(input.IsOpen(), "Missing vehicle source: " + source.string());
        original.Serialize(input);
        Entity chassis = invalid;
        for (size_t i = 0; i < original.rigidbodies.GetCount(); ++i) {
            const auto e = original.rigidbodies.GetEntity(i);
            if (GetPlayerVehicleMode(original, e) != expected) continue;
            Require(chassis == invalid, "Multiple driveable chassis in " + source.string());
            chassis = e;
        }
        Require(chassis != invalid, "Expected driveable chassis is missing: " + source.string());
        const float clearance = XMVectorGetY(AssemblyWorldMatrix(original, chassis).r[3]);
        std::string error;
        Require(PrepareSceneAssembly(original, {chassis}, prefab, error, {}, {}, nullptr), error);
        Require(prefab.rigidbodies.GetCount() == 1 && prefab.objects.GetCount() > 0, "Incomplete vehicle assembly");
        // Placement is at the ground contact point. Preserve the original parked ride height.
        auto* pose = prefab.transforms.GetComponent(prefab.rigidbodies.GetEntity(0));
        pose->translation_local.y += clearance;
        pose->SetDirty();
        pose->UpdateTransform();
        wi::Archive archive(output.generic_u8string(), false, false);
        Require(archive.IsOpen(), "Could not create " + output.string());
        archive.SetCompressionEnabled(true);
        prefab.Serialize(archive);
        Require(archive.SaveFile(output.generic_u8string()), "Could not save " + output.string());
        std::cout << output.stem().string() << ": " << prefab.objects.GetCount() << " model parts, chassis height " << clearance << std::endl;
    }

    void Vehicles(const fs::path& templates, const fs::path& output)
    {
        struct Template { const char* source; const char* name; PlayerVehicleMode mode; };
        const Template vehicles[] = {
            {"Van","Workshop Van",PlayerVehicleMode::Ground}, {"Kestrel","Kestrel",PlayerVehicleMode::FixedWing},
            {"Bastion","Bastion",PlayerVehicleMode::Tracked}, {"Merlin","Merlin",PlayerVehicleMode::Helicopter},
            {"Oriole","Oriole",PlayerVehicleMode::Spacecraft}, {"Vesper","Vesper",PlayerVehicleMode::PhysicalVTOL}
        };
        if (fs::exists(output)) {
            for (const auto& existing : fs::directory_iterator(output)) {
                const auto known = std::any_of(std::begin(vehicles), std::end(vehicles), [&](const auto& v) {
                    return existing.path().filename() == std::string(v.name) + ".rvehicle";
                });
                Require(known && existing.is_regular_file() && !existing.is_symlink(), "Unexpected file in vehicle destination");
            }
        }
        fs::create_directories(output.parent_path());
        const auto pending = output.parent_path() / (".vehicles-" + GenerateStableId());
        fs::create_directory(pending);
        struct Cleanup { fs::path p; ~Cleanup(){std::error_code ec; fs::remove_all(p, ec);} } cleanup{pending};
        wi::resourcemanager::SetMode(wi::resourcemanager::Mode::EMBED_FILE_DATA);
        for (const auto& v : vehicles)
            ExportVehicle(templates/v.source/"Content/Scenes/Main.wiscene", pending/(std::string(v.name)+".rvehicle"), v.mode);
        if (!fs::exists(output)) { fs::rename(pending, output); return; }
        const auto previous = output.parent_path() / (".previous-vehicles-" + GenerateStableId());
        fs::rename(output, previous);
        try { fs::rename(pending, output); }
        catch (...) { fs::rename(previous, output); throw; }
        fs::remove_all(previous);
    }

    bool AtOrBelow(const Scene& scene, Entity entity, Entity root)
    {
        return entity==root || scene.Entity_IsDescendant(entity,root);
    }

    std::size_t AddExampleSceneryCollision(Scene& scene, Entity root)
    {
        for (std::size_t i=0;i<scene.rigidbodies.GetCount();++i)
            if (AtOrBelow(scene,scene.rigidbodies.GetEntity(i),root)) return 0;
        for (std::size_t i=0;i<scene.colliders.GetCount();++i)
            if (AtOrBelow(scene,scene.colliders.GetEntity(i),root)) return 0;
        for (std::size_t i=0;i<scene.armatures.GetCount();++i)
            if (AtOrBelow(scene,scene.armatures.GetEntity(i),root)) return 0;

        std::set<Entity> animated;
        for (std::size_t i=0;i<scene.animations.GetCount();++i)
        {
            for (const auto& channel : scene.animations[i].channels)
                if (channel.target!=invalid && AtOrBelow(scene,channel.target,root))
                    animated.insert(channel.target);
        }
        std::size_t added=0;
        using Body=wi::scene::RigidBodyPhysicsComponent;
        for (std::size_t i=0;i<scene.objects.GetCount();++i)
        {
            const auto object=scene.objects.GetEntity(i);
            if (!scene.objects[i].IsRenderable() || !AtOrBelow(scene,object,root) ||
                std::any_of(animated.begin(),animated.end(),[&](Entity moving){ return AtOrBelow(scene,object,moving); }) ||
                !CanAuthorCollisionShape(scene,object,Body::TRIANGLE_MESH)) continue;
            const auto* label=scene.names.GetComponent(object);
            auto name=label ? label->name : std::string{};
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){ return char(std::tolower(c)); });
            if (name.find("foliage")!=std::string::npos || name.find("leaves")!=std::string::npos ||
                name.find("leaf")!=std::string::npos || name.find("needles")!=std::string::npos) continue;
            auto& body=scene.rigidbodies.Create(object);
            body.shape=Body::TRIANGLE_MESH;
            body.mass=0;
            body.friction=.85f;
            auto* metadata=scene.metadatas.GetComponent(object);
            if (!metadata) metadata=&scene.metadatas.Create(object);
            metadata->int_values.set(StockMeshCollisionKey,1);
            ++added;
        }
        return added;
    }

    void SetExampleGrassFootsteps(Scene& scene)
    {
        for (std::size_t i=0;i<scene.terrains.GetCount();++i)
        {
            const auto entity=scene.terrains.GetEntity(i);
            auto* metadata=scene.metadatas.GetComponent(entity);
            if (!metadata) metadata=&scene.metadatas.Create(entity);
            if (!metadata->string_values.has(FootstepSurfaceKey))
                metadata->string_values.set(FootstepSurfaceKey,"grass");
        }
    }

    // Canopy has a flat terrain. Align the walking surfaces, allowing roots
    // and the underside of the timber landings to extend below the surface.
    XMFLOAT3 GroundAccess(Scene& scene, bool adjust)
    {
        std::vector<ReusableAssetInstanceRecord> placements;
        std::string error;
        Require(InspectReusableAssetInstances(scene,placements,error),error);
        Require(scene.terrains.GetCount()==1,"Expected Canopy terrain");
        const auto ground=MeshBounds(scene,scene.terrains.GetEntity(0));
        Require(std::abs(ground.high.y)<.015f && std::abs(ground.low.y)<.015f,
                "Canopy access repair requires the flat example terrain");
        XMFLOAT3 landing{};
        unsigned checked=0;
        for(const auto& p:placements)
        {
            const auto root=p.instanceRoot;
            const auto id=scene.names.GetComponent(root)->name.substr(0,3);
            const float scale=scene.transforms.GetComponent(root)->scale_local.y;
            const bool tower=id=="I03", loose=id=="CV_";
            if(id!="I01" && id!="I02" && !tower && !loose) continue;
            const std::string anchor=tower?"Warden_Deck_Lower":loose?"RusticRamp90_Rise":
                id=="I01"?"CV_Landing_200":"TrunkStair_GroundLanding";
            Entity entry=invalid, ramp=invalid;
            for(size_t i=0;i<scene.objects.GetCount();++i)
            {
                auto e=scene.objects.GetEntity(i);
                auto n=scene.names.GetComponent(e);
                if(!n || !AtOrBelow(scene,e,root)) continue;
                if(n->name.find(anchor)!=std::string::npos) entry=e;
                if(n->name=="Lookout approach deck") ramp=e;
            }
            Require(entry!=invalid,"Missing access datum: "+anchor);
            const auto b=MeshBounds(scene,entry);
            // The curved ramp stringer extends 338 mm below the entry tread.
            const float base=loose?b.low.y+.33844f*scale:b.high.y-(tower?6.f*scale:0.f);
            if(adjust) scene.transforms.GetComponent(root)->Translate(XMFLOAT3(0,.01f-base,0));
            else Require(std::abs(base-.01f)<.015f,"Floating access: "+id);
            std::cout<<"Entry datum "<<id<<" "<<base<<std::endl;
            Require(b.low.x>ground.low.x && b.high.x<ground.high.x &&
                b.low.z-(tower?16.f*scale:0.f)>ground.low.z && b.high.z<ground.high.z,"Entry outside terrain");
            if(!adjust && id=="I01")
            {
                float ladder=100.f, tread=100.f;
                for(size_t i=0;i<scene.objects.GetCount();++i){
                    auto e=scene.objects.GetEntity(i);
                    auto n=scene.names.GetComponent(e);
                    if(!n || !AtOrBelow(scene,e,root)) continue;
                    if(n->name.find("RopeLadder600")!=std::string::npos)
                        ladder=std::min(ladder,MeshBounds(scene,e).low.y);
                    if(n->name.find("RusticRamp90")!=std::string::npos)
                        tread=std::min(tread,MeshBounds(scene,e).low.y+.33844f*scale);
                }
                Require(std::abs(ladder)<.02f && std::abs(tread)<.02f,"Floating lodge ladder or ramp");
                std::cout<<"Lodge ladder "<<ladder<<" ramp entry "<<tread<<std::endl;
            }
            ++checked;
            if(!tower) continue;
            // The original ladder connects two upper decks. Supply a separate
            // walkable approach through the lower deck's south railing gap.
            const float x=b.low.x+3.4f*scale, end=b.low.z+.025f*scale;
            landing=XMFLOAT3(x,6.f*scale,end);
            if(adjust && ramp==invalid)
            {
                scene.Update(0);
                const float angle=std::atan(.375f), length=std::sqrt(292.f);
                auto beam=[&](const char* name,float dx,float y,float z,float w,float h,float l,float pitch){
                    auto e=scene.Entity_CreateCube(name);
                    auto t=scene.transforms.GetComponent(e);
                    t->Scale(XMFLOAT3(w*.5f*scale,h*.5f*scale,l*.5f*scale));
                    t->RotateRollPitchYaw(XMFLOAT3(pitch,0,0));
                    t->Translate(XMFLOAT3(x+dx*scale,.01f+(y-.01f)*scale,end+z*scale));
                    t->UpdateTransform();
                    scene.Component_Attach(e,root);
                    scene.objects.GetComponent(e)->color=XMFLOAT4(.24f,.13f,.065f,1);
                    auto& body=scene.rigidbodies.Create(e);
                    body.shape=wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
                    body.mass=0; body.friction=.85f;
                    scene.metadatas.Create(e).int_values.set(StockMeshCollisionKey,1);
                    return e;
                };
                ramp=beam("Lookout approach deck",0,3.01f-.10f*std::cos(angle),
                    -8+.10f*std::sin(angle),2,.2f,length,-angle);
                for(float side:{-.94f,.94f})
                {
                    beam("Lookout handrail",side,4,-8,.12f,.12f,length,-angle);
                    for(int i=0;i<=8;++i){
                        const float height=1.12f+.75f*i;
                        beam("Lookout timber post",side,height*.5f-.1f,-16.f+2*i,.12f,height,.12f,0);
                    }
                }
            }
            Require(ramp!=invalid,"Missing lookout approach");
            if(!adjust) for(int i=0;i<32;++i){
                const float d=(.25f+.5f*i)*scale;
                const auto hit=wi::physics::Intersects(scene,wi::primitive::Ray(
                    XMFLOAT3(x,.09f+.375f*d,end-16*scale+d),XMFLOAT3(0,-1,0),0,.16f));
                Require(hit.entity==ramp,"Missing lookout ramp collision");
            }
        }
        Require(checked==4,"Unexpected Canopy access layout");
        // Scale each instance about the entry plane, including attached ramps.
        // Use an absolute target so repeated staging never compounds the scale.
        for (const auto& p : placements)
        {
            auto* t = scene.transforms.GetComponent(p.instanceRoot);
            constexpr float target = 1.25f;
            if (adjust)
            {
                Require(t->scale_local.y > 0, "Invalid Canopy scale");
                t->translation_local.y = .01f + (t->translation_local.y-.01f)*target/t->scale_local.y;
                t->scale_local = XMFLOAT3(target,target,target);
                t->SetDirty();
            }
            else Require(std::abs(t->scale_local.x-target)<.001f &&
                         std::abs(t->scale_local.y-target)<.001f &&
                         std::abs(t->scale_local.z-target)<.001f,"Unexpected Canopy prefab scale");
        }
        if (adjust) scene.Update(0);
        return landing;
    }

    void CheckExampleScenePhysics(Scene& scene, bool canopy)
    {
        std::vector<ReusableAssetInstanceRecord> placements;
        std::string error;
        Require(InspectReusableAssetInstances(scene,placements,error),error);
        Require(placements.size()==(canopy?6u:3u),"Unexpected stock scenery count");
        wi::physics::SetSimulationEnabled(true);
        for(int frame=0;frame<12;++frame) scene.Update(1.f/60.f);
        for (const auto& placed : placements)
        {
            std::size_t live=0;
            for(std::size_t i=0;i<scene.rigidbodies.GetCount();++i)
            {
                auto entity=scene.rigidbodies.GetEntity(i);
                if (!AtOrBelow(scene,entity,placed.instanceRoot))continue;
                Require(scene.rigidbodies[i].mass==0,"A scenery body can move");
                if (wi::physics::terrain_props::HasLiveBody(scene,entity))++live;
            }
            const auto* name=scene.names.GetComponent(placed.instanceRoot);
            const auto label=name ? name->name : placed.assetId;
            Require(live>0,"Missing live collision for "+label);
            bool rayContact=false;
            for (std::size_t i=0;i<scene.objects.GetCount() && !rayContact;++i)
            {
                const auto entity=scene.objects.GetEntity(i);
                if (!scene.rigidbodies.Contains(entity) || !AtOrBelow(scene,entity,placed.instanceRoot)) continue;
                const auto* mesh=scene.meshes.GetComponent(scene.objects[i].meshID);
                const auto* transform=scene.transforms.GetComponent(entity);
                if (!mesh || !transform) continue;
                const auto world=transform->GetWorldMatrix();
                for (std::size_t tri=0;tri+2<mesh->indices.size() && tri<360 && !rayContact;tri+=3)
                {
                    const auto vertex=[&](std::size_t k){
                        return XMVector3TransformCoord(XMLoadFloat3(&mesh->vertex_positions[mesh->indices[tri+k]]),world);
                    };
                    const auto a=vertex(0),b=vertex(1),c=vertex(2);
                    const auto cross=XMVector3Cross(b-a,c-a);
                    if (XMVectorGetX(XMVector3LengthSq(cross))<1e-8f) continue;
                    const auto normal=XMVector3Normalize(cross);
                    const auto center=(a+b+c)/3.f;
                    for (float side : {-1.f,1.f})
                    {
                        XMFLOAT3 origin,direction;
                        XMStoreFloat3(&origin,center+normal*.05f*side);
                        XMStoreFloat3(&direction,-normal*side);
                        const auto hit=wi::physics::Intersects(scene,wi::primitive::Ray(origin,direction,0,.1f));
                        if (hit.entity!=invalid && AtOrBelow(scene,hit.entity,placed.instanceRoot))
                        {
                            rayContact=true;
                            break;
                        }
                    }
                }
            }
            Require(rayContact,"Jolt surface ray missed "+label);
            std::cout<<label<<": "<<live<<" live static bodies, Jolt contact verified"<<std::endl;
        }
        if (canopy)
        {
            const auto landing=GroundAccess(scene,false); Require(scene.terrains.GetCount()==1,"Canopy requires one terrain");
            const auto terrain=scene.terrains.GetEntity(0);
            Require(AuthoredFootstepSurface(scene,terrain)==1,"Canopy terrain is missing its grass footstep profile");
            const auto start=ResolvePlayerStart(scene);
            Require(start.resolution==PlayerStartResolution::Success,"Missing Canopy player start");
            for (float offset : {-4.f,-2.f,0.f,2.f,4.f})
            {
                auto origin=start.start.transform.translation;
                origin.x+=offset;
                origin.y+=.15f;
                const wi::primitive::Ray ray(origin,XMFLOAT3(0,-1,0),0,.4f);
                const auto hit=scene.Intersects(ray,wi::enums::FILTER_OPAQUE|wi::enums::FILTER_TERRAIN);
                Require(hit.entity!=invalid && AtOrBelow(scene,hit.entity,terrain),
                        "Footstep ray at Canopy spawn did not hit terrain");
                auto ancestor=hit.entity;
                size_t surface=0;
                for (size_t i=0;ancestor!=invalid && i<=scene.hierarchy.GetCount();++i)
                {
                    surface=AuthoredFootstepSurface(scene,ancestor);
                    if (surface) break;
                    const auto* link=scene.hierarchy.GetComponent(ancestor);
                    ancestor=link ? link->parentID : invalid;
                }
                Require(surface==1,"Runtime terrain ray failed to resolve the grass footstep profile");
            }
            std::cout<<"Canopy spawn footstep rays selected Grass at five ground positions"<<std::endl;
            auto approach=start.start;
            approach.transform.translation=XMFLOAT3(landing.x,.05f,landing.z-22.f);
            RuntimePlayerState player;
            std::string spawnError;
            Require(SpawnRuntimePlayer(scene,approach,player,spawnError,approach.settings),spawnError);
            PlayerInputFrame input;
            XMFLOAT3 position{};
            for(int i=0;i<600;++i){
                scene.Update(1.f/60.f);
                input.moveForward=i<20?0.f:1.f;
                UpdateRuntimePlayer(scene,player,input,approach.settings);
                position=scene.transforms.GetComponent(player.entity)->GetPosition();
                if(position.z>landing.z+.4f) break;
            }
            DespawnRuntimePlayer(scene,player);
            std::cout<<"Lookout player "<<position.x<<" "<<position.y<<" "<<position.z<<std::endl;
            Require(position.z>landing.z+.4f && position.y>landing.y-.1f,"Player could not walk to lookout deck");
        }
        wi::physics::SetSimulationEnabled(false);
    }

    void RepairExampleScenery(const fs::path& input,const fs::path& output,bool canopy)
    {
        Require(!fs::exists(output),"Repair output already exists");
        Require(input.parent_path()==output.parent_path(),"Keep the repaired scene beside the source for relative resources");
        Scene scene;
        Read(scene,input);
        std::vector<ReusableAssetInstanceRecord> placements;
        std::string error;
        Require(InspectReusableAssetInstances(scene,placements,error),error);
        Require(placements.size()==(canopy?6u:3u),"Unexpected environment example layout");
        for (const auto& placed : placements)
            std::cout<<"Added "<<AddExampleSceneryCollision(scene,placed.instanceRoot)<<" static bodies"<<std::endl;
        if (canopy) { GroundAccess(scene,true); SetExampleGrassFootsteps(scene); }
        Save(scene,output);
        Scene reopened;
        Read(reopened,output);
        CheckExampleScenePhysics(reopened,canopy);
    }

    void InspectExample(const fs::path& path)
    {
        Scene scene;
        Read(scene,path);
        std::vector<ReusableAssetInstanceRecord> instances;
        std::string error;
        Require(InspectReusableAssetInstances(scene,instances,error),error);
        for(size_t i=0;i<scene.terrains.GetCount();++i){
            const auto& land=scene.terrains[i];
            std::cout<<"Terrain override "<<AuthoredFootstepSurface(scene,scene.terrains.GetEntity(i))<<std::endl;
            for(auto e:land.materialEntities){
                auto n=scene.names.GetComponent(e);
                auto m=scene.materials.GetComponent(e);
                std::cout<<"Layer "<<(n?n->name:"")<<" "<<(m?fs::path(m->textures[0].name).filename().string():"")<<std::endl;
            }
        }
        scene.Update(0);
        auto start=ResolvePlayerStart(scene);
        if(start.resolution==PlayerStartResolution::Success){
            std::set<std::string> seen;
            for(int dx=-4;dx<=4;++dx) for(int dz=-4;dz<=4;++dz){
                auto pos=start.start.transform.translation;
                pos.x+=dx*2;pos.z+=dz*2;pos.y+=1;
                auto hit=scene.Intersects(wi::primitive::Ray(pos,{0,-1,0},0,50),wi::enums::FILTER_OPAQUE|wi::enums::FILTER_TERRAIN);
                if(hit.entity==invalid) continue;
                auto n=scene.names.GetComponent(hit.entity);
                auto o=scene.objects.GetComponent(hit.entity);
                auto mesh=o?scene.meshes.GetComponent(o->meshID):nullptr;
                auto m=mesh && size_t(hit.subsetIndex)<mesh->subsets.size()?scene.materials.GetComponent(mesh->subsets[hit.subsetIndex].materialID):nullptr;
                auto result=renegade::runtime::RuntimeFootsteps::SurfaceAt(scene,hit.position);
                std::string key=std::string(FootstepSurfaces[result].prefix)+" "+(m?fs::path(m->textures[0].name).filename().string():"");
                if(m) if(auto label=scene.names.GetComponent(mesh->subsets[hit.subsetIndex].materialID)) key+=" "+label->name;
                if(seen.insert(key).second) std::cout<<"Sample "<<key<<" "<<(n?n->name:"")<<std::endl;
            }
        }
        std::cout<<path.generic_u8string()<<" terrain="<<scene.terrains.GetCount()
                 <<" render_objects="<<scene.objects.GetCount()<<" rigid_bodies="
                 <<scene.rigidbodies.GetCount()<<" colliders="<<scene.colliders.GetCount()
                 <<" animations="<<scene.animations.GetCount()
                 <<" reusable_placements="<<instances.size()<<std::endl;
        for (const auto& instance : instances)
        {
            const auto root=instance.instanceRoot;
            const auto under=[&](Entity entity){ return entity==root || scene.Entity_IsDescendant(entity,root); };
            std::size_t bodies=0, colliders=0;
            for (std::size_t i=0;i<scene.rigidbodies.GetCount();++i) bodies+=under(scene.rigidbodies.GetEntity(i));
            for (std::size_t i=0;i<scene.colliders.GetCount();++i) colliders+=under(scene.colliders.GetEntity(i));
            const auto* label=scene.names.GetComponent(root);
            std::cout<<"  "<<(label ? label->name : instance.assetId)<<" rigid_bodies="<<bodies
                     <<" colliders="<<colliders<<std::endl;
        }
    }

    void Environment(const fs::path& destination,const fs::path& pack,bool canopy)
    {
        const std::string name=canopy ? "Canopy Village" : "Kestrel Station";
        const fs::path folder=destination/name;
        Require(!fs::exists(folder),"Canopy project already exists");
        fs::create_directories(destination);
        Scene scene;
        Require(CreateEnvironment(scene,{},"Daylight")!=invalid,"Could not create daylight");
        auto& weather=scene.weathers[0];
        weather.ambient={.52f,.54f,.48f};
        Ground(scene,0);
        const auto seed=destination/(name+" seed.wiscene");
        Save(scene,seed);
        ProjectService projects;
        Require(projects.CreateProject(destination.generic_u8string(),name,seed.generic_u8string()),projects.LastError());
        fs::remove(seed);
        const auto project=projects.CurrentProject();
        struct Prop { const char* file; float x,z; };
        const std::vector<Prop> layout = canopy ? std::vector<Prop>{
            {"Treehouses/I01_Round_Lodge_on_Porch_Oak",0,7},
            {"Treehouses/I02_Two_Storey_Inn_on_Porch_Oak",-38,36},
            {"Treehouses/I03_Warden_House_and_Higher_Lookout",39,44},
            {"Buildings/P01_Cottage",-18,-7},
            {"Trees/T04_Towering_Conifer_D",-28,10},
            {"Modules/CV_Access_RusticRamp90_Rise150",13,-3}} : std::vector<Prop>{
            {"Assemblies/Assembled_Bay",0,6}, {"Assemblies/Engineering_Annex",-18,13},
            {"Assemblies/Maintenance_Wing",20,18}};
        CreatorAssetWorkflowService workflow;
        for (const auto& prop:layout)
        {
            const auto descriptor=pack/name/(std::string(prop.file)+".rmodel");
            const auto adopted=AdoptStockEnvironmentModel(pack,descriptor,project.rootPath,project.projectId);
            Require(adopted.succeeded,adopted.error);
            auto model=workflow.PrepareModelPlacement(project.rootPath,project.projectId,adopted.assetId);
            Require(model.IsReady(),model.Result().error);
            const auto bounds=MeshBounds(*model.PeekScene());
            const XMFLOAT3 anchor{prop.x-(bounds.low.x+bounds.high.x)*.5f, -bounds.low.y, prop.z-(bounds.low.z+bounds.high.z)*.5f};
            PlaceReusableModelCommand place(scene,model.ReleaseScene(),adopted.assetId,anchor,1,descriptor.stem().u8string());
            Require(place.Execute(),"Could not place "+descriptor.stem().string());
            std::vector<ReusableAssetInstanceRecord> placed;
            std::string error;
            Require(InspectReusableAssetInstances(scene,placed,error),error);
            const auto item=std::find_if(placed.begin(),placed.end(),[&](const auto& v){return v.assetId==adopted.assetId;});
            Require(item!=placed.end(),"Missing placed instance");
            AddExampleSceneryCollision(scene,item->instanceRoot);
            const auto final=MeshBounds(scene,item->instanceRoot);
            Require(std::abs(final.low.y)<.035f,"Model ground contact failed: "+descriptor.stem().string());
            std::cout<<prop.file<<" grounded at "<<final.low.y<<" top "<<final.high.y<<std::endl;
        }
        if (canopy) { GroundAccess(scene,true); SetExampleGrassFootsteps(scene); }
        Start(scene,{0,0,canopy ? -21.f : -8.f},0);
        const auto path=projects.StartupScenePath();
        Save(scene,path);
        Validate(path);
        Scene reopened;
        Read(reopened,path);
        CheckExampleScenePhysics(reopened,canopy);
    }
}

int main(int argc,char** argv)
{
    try
    {
        if (argc<3) return 2;
        HWND window=CreateWindowExW(0,L"STATIC",L"Example level preparation",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        wi::Application app;
        app.allow_hdr=false;
        app.SetWindow(window);
        wi::initializer::InitializeComponentsImmediate();
        struct Drain { ~Drain(){while(wi::renderer::IsPipelineCreationActive()) Sleep(10);wi::graphics::GetDevice()->WaitForGPU();} } drain;
        wi::physics::SetSimulationEnabled(false);
        const std::string mode=argv[1];
        if ((mode=="canopy" || mode=="kestrel") && argc==4)
            Environment(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])),mode=="canopy");
        else if(mode=="vehicles" && argc==4) Vehicles(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])));
        else if(mode=="castle" && argc==3) PrepareCastle(fs::absolute(fs::u8path(argv[2])));
        else if(mode=="validate" && argc==3) Validate(fs::absolute(fs::u8path(argv[2])));
        else if(mode=="inspect-example" && argc==3) InspectExample(fs::absolute(fs::u8path(argv[2])));
        else if((mode=="repair-canopy" || mode=="repair-kestrel") && argc==4)
            RepairExampleScenery(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])),mode=="repair-canopy");
        else return 2;
        return 0;
    }
    catch(const std::exception& ex){std::cerr<<ex.what()<<std::endl;return 1;}
}
