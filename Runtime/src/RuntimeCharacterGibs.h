#pragma once
#include "renegade/bridge/CharacterGibSettings.h"
#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/ModelImportCandidateService.h"
#include "renegade/bridge/ParticleEffectRuntimeService.h"
#include "renegade/bridge/PhysicsService.h"
#include "renegade/bridge/ReusableAssetRuntimeService.h"
#include "renegade/bridge/ReusableAssetService.h"
#include <filesystem>
#include <map>
#include <set>
namespace renegade::runtime {
class RuntimeCharacterGibs {
    using Entity=wi::ecs::Entity;
    using Scene=wi::scene::Scene;
    struct Part {
        Entity visible=0, hull=0;
        XMFLOAT4X4 visualPose{};
        XMFLOAT3 half{};
        bool box=false;
    };
    struct Body { Entity id; XMFLOAT3 impulse; };
    struct Group {std::vector<Body> bodies; Entity effect=0;float remaining=0;};
    std::map<std::string,std::vector<Part>> cache_;
    std::vector<Group> groups_;
    std::set<Entity> handled_;
    std::unique_ptr<bridge::ParticleEffectRuntimeService> particles_;
    static std::vector<XMFLOAT3> Hull(const wi::scene::MeshComponent& mesh,FXMMATRIX pose) {
        std::vector<XMFLOAT3> hull;
        // Support points in 26 directions bound the cost of each convex body.
        for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z) {
            if(!(x||y||z))continue;
            const XMVECTOR axis=XMVectorSet(float(x),float(y),float(z),0);
            float best=-FLT_MAX;XMFLOAT3 point{};
            for(const auto& vertex:mesh.vertex_positions) {
                auto p=XMVector3TransformCoord(XMLoadFloat3(&vertex),pose);
                float d=XMVectorGetX(XMVector3Dot(p,axis));
                if(d>best){best=d;XMStoreFloat3(&point,p);}
            }
            if(std::none_of(hull.begin(),hull.end(),[&](const auto& other){return wi::math::Distance(other,point)<.0001f;}))
                hull.push_back(point);
        }
        return hull;
    }
    bool Prepare(Scene& scene,const std::string& id,const std::string& projectRoot,
                 const std::string& project,const std::string& package,std::string& error) {
        if(cache_.count(id))return true;
        wi::allocator::shared_ptr<Scene> model;
        if (id.empty()) {
            auto path=std::filesystem::u8path(wi::helper::GetExecutablePath()).parent_path()/"Content/Models/Gibs/Stock.glb";
            auto candidate=bridge::ModelImportCandidateService().PrepareModel(path.u8string());
            if(!candidate.IsReady()){error=candidate.Error();return false;}
            model=candidate.ReleaseScene();
        } else if(!package.empty()){
            bridge::PreparedPackagedReusableAsset data;
            if(!bridge::PreparePackagedReusableAsset(package,project,id,data,error))return false;
            model=std::move(data.scene);
        } else {
            auto data=bridge::ReusableAssetService().PrepareModelAssetPlacement({projectRoot,project,id});
            if(!data.IsReady()){error=data.Result().error;return false;}
            model=data.ReleaseScene();
        }
        std::vector<Part> parts;
        for(size_t i=0;i<model->objects.GetCount();++i){
            const Entity meshId=model->objects[i].meshID;
            const auto* mesh=model->meshes.GetComponent(meshId);
            auto* transform=model->transforms.GetComponent(model->objects.GetEntity(i));
            if(!mesh || !transform || mesh->vertex_positions.empty())continue;
            auto pose=transform->GetWorldMatrix();
            auto bounds=mesh->aabb.transform(pose);auto center=bounds.getCenter();
            auto local=pose*XMMatrixTranslation(-center.x,-center.y,-center.z);
            Part part;part.visible=meshId;part.half=bounds.getHalfWidth();
            XMStoreFloat4x4(&part.visualPose,local);
            auto points=Hull(*mesh,local);
            if(points.size()<4 || std::min({part.half.x,part.half.y,part.half.z})<.001f)part.box=true;
            else {
                part.hull=wi::ecs::CreateEntity();
                auto& hull=model->meshes.Create(part.hull);
                hull.vertex_positions.assign(points.begin(),points.end());
                hull.aabb.createFromHalfWidth(XMFLOAT3{},part.half);
            }
            parts.push_back(part);
        }
        if(parts.empty()){error="Gib model contains no static meshes.";return false;}
        scene.meshes.Merge(model->meshes);scene.materials.Merge(model->materials);
        cache_.emplace(id,std::move(parts));return true;
    }
    static void HideBody(Scene& scene,Entity owner) {
        wi::vector<Entity> children;scene.GatherChildren(owner,children);children.push_back(owner);
        for(auto e:children) {
            if(auto* obj=scene.objects.GetComponent(e))obj->SetRenderable(false);
            if(auto* humanoid=scene.humanoids.GetComponent(e)){
                humanoid->SetRagdollPhysicsEnabled(false);humanoid->SetRagdollDisabled();
                humanoid->SetIntersectionDisabled();humanoid->SetCapsuleShadowDisabled();
            }
            scene.rigidbodies.Remove(e);scene.colliders.Remove(e);
        }
        if(auto* native=scene.characters.GetComponent(owner)){
            native->SetActive(false);
        }
    }
public:
    void Preload(Scene& scene,const std::string& root,const std::string& project,const std::string& package) {
        for(size_t i=0;i<scene.characters.GetCount();++i) {
            bridge::CharacterGibSettings config;std::string error;
            if(!bridge::ReadCharacterGibs(scene,scene.characters.GetEntity(i),config,error)||!config.enabled)continue;
            if(config.models.empty())config.models.emplace_back();
            for(const auto& id:config.models)
                if(!Prepare(scene,id,root,project,package,error))
                    wi::backlog::post("Character gib collection: "+error,wi::backlog::LogLevel::Warning);
        }
    }
    // Fragments are transient. Loading a save must not replay a death burst.
    void RestoreDeadCharacters(Scene& scene) {
        for (size_t i = 0; i < scene.characters.GetCount(); ++i) {
            if (scene.characters[i].health > 0) continue;
            const Entity entity = scene.characters.GetEntity(i);
            bridge::CharacterGibSettings settings;
            std::string error;
            if (!bridge::ReadCharacterGibs(scene, entity, settings, error) || !settings.enabled) continue;
            auto models = settings.models;
            if (models.empty()) models.emplace_back();
            if (!std::all_of(models.begin(), models.end(), [&](const auto& id) { return cache_.count(id) != 0; })) continue;
            HideBody(scene, entity);
            handled_.insert(entity);
        }
    }
    void Reset() {particles_.reset();handled_.clear();groups_.clear();cache_.clear();}
    size_t ActiveBodies() const {size_t total=0;for(const auto& group:groups_)total+=group.bodies.size();return total;}
    void Update(Scene& scene,float dt,const std::string& root,const std::string& project,const std::string& package) {
        if(dt<=0)return;
        for(auto it=groups_.begin();it!=groups_.end();) {
            for(auto& body:it->bodies) {
                if((body.impulse.x||body.impulse.y||body.impulse.z) &&
                    bridge::ApplyImpulse(scene,body.id,body.impulse))body.impulse={};
            }
            it->remaining-=dt;
            if(it->remaining>0){++it;continue;}
            for(auto body:it->bodies)scene.Entity_Remove(body.id,true);
            if(it->effect && particles_){std::string error;(void)particles_->Destroy(it->effect,error);}
            it=groups_.erase(it);
        }
        for(size_t i=0;i<scene.characters.GetCount();++i){
            auto e=scene.characters.GetEntity(i);
            auto& actor=scene.characters[i];
            if(actor.health>0){handled_.erase(e);continue;}
            if(!handled_.insert(e).second)continue;
            bridge::CharacterGibSettings s;std::string error;
            if(!bridge::ReadCharacterGibs(scene,e,s,error)||!s.enabled)continue;
            auto ids=s.models;if(ids.empty())ids.emplace_back();
            std::vector<Part> parts;
            for(const auto& id:ids){
                if(!Prepare(scene,id,root,project,package,error))break;
                const auto& source=cache_.at(id);parts.insert(parts.end(),source.begin(),source.end());
            }
            if(!error.empty()||parts.empty()){wi::backlog::post("Character gibs: "+error,wi::backlog::LogLevel::Warning);continue;}
            auto* pose=scene.transforms.GetComponent(e);
            if(!pose)continue;
            const auto feet=pose->GetPosition();const float scale=std::max(.01f,actor.scale);
            const float height=std::max(.1f,actor.height)*scale;
            const float radius=std::max(.05f,actor.width)*scale;
            Group group;group.remaining=s.lifetime;
            float thickness=0;
            for(const auto& part:parts)thickness+=std::max(.005f,part.half.y)*2*scale;
            const float gap=std::max(.004f,(height-thickness)/(parts.size()+1));
            float y=feet.y+gap;
            for(size_t n=0;n<parts.size();++n){
                const auto& part=parts[n];
                const float h=std::max(.005f,part.half.y)*scale;
                const float angle=2.39996323f*float(n)+float(e%37);
                const float dx=std::cos(angle),dz=std::sin(angle);
                auto body=scene.Entity_CreateObject("Gib physics");
                auto* object=scene.objects.GetComponent(body);
                object->meshID=part.hull?part.hull:part.visible;object->SetRenderable(false);
                auto* transform=scene.transforms.GetComponent(body);
                transform->Scale(XMFLOAT3{scale,scale,scale});transform->RotateRollPitchYaw(XMFLOAT3{0,angle,0});
                transform->Translate(XMFLOAT3{feet.x+dx*radius*.45f,y+h,feet.z+dz*radius*.45f});
                transform->UpdateTransform();y+=2*h+gap;
                auto visible=scene.Entity_CreateObject("Gib fragment");
                scene.objects.GetComponent(visible)->meshID=part.visible;
                scene.transforms.GetComponent(visible)->MatrixTransform(XMLoadFloat4x4(&part.visualPose));
                scene.Component_Attach(visible,body,true);
                auto& rigid=scene.rigidbodies.Create(body);
                rigid.shape=part.box?rigid.BOX:rigid.CONVEX_HULL;
                if(part.box)rigid.box.halfextents={std::max(.005f,part.half.x),std::max(.005f,part.half.y),std::max(.005f,part.half.z)};
                rigid.mass=std::clamp(8.f*part.half.x*part.half.y*part.half.z*350.f,.08f,3.f);
                rigid.friction=.72f;rigid.restitution=.12f;
                const float impulse=s.scatter*.7f*rigid.mass;
                group.bodies.push_back({body,{impulse*dx,impulse*.45f,impulse*dz}});
            }
            HideBody(scene,e);
            if(!s.particle.empty()){
                if(!particles_)particles_=std::make_unique<bridge::ParticleEffectRuntimeService>(scene,root,project);
                group.effect=particles_->Spawn(s.particle,{feet.x,feet.y+height*.5f,feet.z},error);
                if(!group.effect)wi::backlog::post("Character gib effect: "+error,wi::backlog::LogLevel::Warning);
            }
            groups_.push_back(std::move(group));
        }
    }
};
}
