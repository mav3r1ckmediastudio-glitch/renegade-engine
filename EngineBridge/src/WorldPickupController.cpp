#include "renegade/bridge/WorldPickupController.h"
#include "renegade/bridge/IdentityService.h"
#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/WeaponSetupResources.h"
#include "renegade/bridge/DependencyService.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <iomanip>
#include <sstream>

namespace renegade::bridge {
namespace {
    // World pickup save/drop logic is CPU scene state. The same sphere
    // geometry must also be constructible on a headless server/test runner:
    // Wicked's Entity_CreateSphere unconditionally uploads GPU buffers.
    // Keep that exact Wicked implementation whenever a graphics device
    // exists; create its identical CPU mesh when there is no device.
    // In the no-device case no GPU buffers are uploaded or claimed.
    wi::ecs::Entity CreateDroppedOrb(wi::scene::Scene& scene,
                                      const std::string& name) {
        constexpr float radius=.22f;
        constexpr std::uint32_t latitudeBands=12,longitudeBands=12;
        if (wi::graphics::GetDevice())
            return scene.Entity_CreateSphere(name,radius,latitudeBands,longitudeBands);

        const auto entity=wi::ecs::CreateEntity();
        scene.names.Create(entity)=name;
        scene.layers.Create(entity);
        scene.transforms.Create(entity);
        auto& object=scene.objects.Create(entity);
        auto& mesh=scene.meshes.Create(entity);
        object.meshID=entity;
        for(std::uint32_t lat=0;lat<=latitudeBands;++lat) {
            const float theta=float(lat)*DirectX::XM_PI/float(latitudeBands);
            const float sinTheta=std::sin(theta),cosTheta=std::cos(theta);
            for(std::uint32_t lon=0;lon<=longitudeBands;++lon) {
                const float phi=float(lon)*2.f*DirectX::XM_PI/float(longitudeBands);
                const float sinPhi=std::sin(phi),cosPhi=std::cos(phi);
                const DirectX::XMFLOAT3 normal{cosPhi*sinTheta,cosTheta,sinPhi*sinTheta};
                mesh.vertex_normals.push_back(normal);
                mesh.vertex_positions.push_back({radius*normal.x,radius*normal.y,
                                                 radius*normal.z});
                mesh.vertex_uvset_0.push_back({float(lon)/float(longitudeBands),
                                                float(lat)/float(latitudeBands)});
            }
        }
        for(std::uint32_t lat=0;lat<latitudeBands;++lat)
            for(std::uint32_t lon=0;lon<longitudeBands;++lon) {
                const std::uint32_t first=lat*(longitudeBands+1)+lon;
                const std::uint32_t second=first+longitudeBands+1;
                mesh.indices.insert(mesh.indices.end(),{
                    first,second,first+1,second,second+1,first+1});
            }
        auto& subset=mesh.subsets.emplace_back();
        subset.indexCount=static_cast<std::uint32_t>(mesh.indices.size());
        scene.materials.Create(entity);
        subset.materialID=entity;
        return entity;
    }
    float DistanceSquared(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
        const float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
        return x*x+y*y+z*z;
    }
}
void WorldPickupController::Reset() noexcept {
    projectRoot_.clear();
    entries_.clear();
    touchLatch_.clear();
    authoredInstanceIds_.clear();
    retiredInstanceIds_.clear();
    dropped_.clear();
    equippedDrops_.clear();
    saveIdentityValid_=true;
}
void WorldPickupController::OpenForScene(const wi::scene::Scene& scene,
        const InventoryService& inventory, std::vector<std::string>& diagnostics, std::string projectRoot) {
    Reset();
    projectRoot_ = std::move(projectRoot);
    diagnostics.clear();
    for (std::size_t i=0; i<scene.metadatas.GetCount(); ++i) {
        const auto entity=scene.metadatas.GetEntity(i);
        const auto* metadata=scene.metadatas.GetComponent(entity);
        if (!metadata || !metadata->bool_values.has(PickupEnabledKey) ||
            !metadata->bool_values.get(PickupEnabledKey)) continue;
        InventoryPickupConfig config;
        std::string error;
        if (!ReadInventoryPickupConfig(scene,entity,config,error)) {
            diagnostics.push_back("World pickup has invalid settings: "+error);
            continue;
        }
        if (!inventory.FindDefinition(config.itemId)) {
            diagnostics.push_back("World pickup references an unavailable item: "+config.itemId);
            continue;
        }
        if (!scene.transforms.Contains(entity)) {
            diagnostics.push_back("World pickup has no transform: "+config.itemId);
            continue;
        }
        const auto* definition=inventory.FindDefinition(config.itemId);
        const auto persistentId=PersistentEntityId(scene,entity);
        if (persistentId.empty()) {
            // Old authored scenes still collect, but cannot yet be saved
            // safely. Re-applying pickup settings in Studio assigns an ID.
            saveIdentityValid_=false;
        } else if (!IsValidStableId(persistentId) ||
                   !authoredInstanceIds_.emplace(persistentId,entity).second) {
            // Do not guess between duplicated prefab/scene identities.
            saveIdentityValid_=false;
            diagnostics.push_back("World pickup has a duplicate or invalid persistent ID.");
            continue;
        }
        entries_.push_back({entity,std::move(config),definition->name,persistentId});
    }
    std::sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b) {
        return a.entity<b.entity;
    });
}
bool WorldPickupController::RegisterEquippedWeapon(const wi::scene::Scene& scene, wi::ecs::Entity owner,
        wi::ecs::Entity weapon, const InventoryItemDefinition& item, std::string& error) {
    const auto id = PersistentEntityId(scene, weapon);
    if (!IsValidStableId(id) || !scene.characters.Contains(owner) ||
        !scene.Entity_IsDescendant(weapon, owner) || authoredInstanceIds_.count(id)) {
        error = "Equipped pickup requires a distinct weapon attached to its owning character.";
        return false;
    }
    InventoryPickupConfig config;
    config.canCollect = true;
    config.itemId = item.id;
    entries_.push_back({weapon,config,item.name,id,false,true});
    authoredInstanceIds_.emplace(id, weapon);
    equippedDrops_.emplace(id, EquippedDrop{owner,weapon});
    return true;
}

namespace {
    void ClearHeldWeapon(wi::scene::Scene& scene, wi::ecs::Entity owner, const StableId& weaponId) {
        auto* metadata = scene.metadatas.GetComponent(owner);
        if (metadata && metadata->string_values.has(CharacterWeaponMetadataKey) &&
            metadata->string_values.get(CharacterWeaponMetadataKey) == weaponId) {
            metadata->string_values.erase(CharacterWeaponMetadataKey);
            metadata->int_values.set(CharacterCombatStyleMetadataKey, static_cast<int>(CombatStyle::None));
        }
    }
    void ReleaseWeapon(wi::scene::Scene& scene, wi::ecs::Entity entity) {
        auto* transform = scene.transforms.GetComponent(entity);
        if (!transform) return;
        scene.Component_Detach(entity);
        const auto inverse = DirectX::XMMatrixInverse(nullptr, transform->GetWorldMatrix());
        wi::primitive::AABB bounds;
        wi::vector<wi::ecs::Entity> parts;
        scene.GatherChildren(entity, parts);
        parts.push_back(entity);
        for (auto part : parts) {
            const auto* object = scene.objects.GetComponent(part);
            const auto* mesh = object ? scene.meshes.GetComponent(object->meshID) : nullptr;
            const auto* pose = scene.transforms.GetComponent(part);
            if (mesh && pose)
                bounds = wi::primitive::AABB::Merge(bounds, mesh->aabb.transform(pose->GetWorldMatrix() * inverse));
        }
        auto& body = scene.rigidbodies.Contains(entity) ? *scene.rigidbodies.GetComponent(entity) : scene.rigidbodies.Create(entity);
        body.SetKinematic(false);
        body.shape = wi::scene::RigidBodyPhysicsComponent::BOX;
        body.mass = 1;
        const auto half = bounds.getHalfWidth();
        if (half.x >= 0 && half.y >= 0 && half.z >= 0) {
            body.box.halfextents = {std::max(0.01f,half.x),std::max(0.01f,half.y),std::max(0.01f,half.z)};
            body.local_offset = bounds.getCenter();
        }
    }
}
void WorldPickupController::UpdateWeaponDrops(wi::scene::Scene& scene) {
    for (auto& [id,drop] : equippedDrops_) {
        if (drop.released) continue;
        const auto* owner = scene.characters.GetComponent(drop.owner);
        if (!owner || owner->health > 0 || !scene.transforms.Contains(drop.weapon)) continue;
        ReleaseWeapon(scene, drop.weapon);
        ClearHeldWeapon(scene, drop.owner, id);
        drop.released = true;
    }
}

WorldPickupFrame WorldPickupController::Update(wi::scene::Scene& scene,
        const DirectX::XMFLOAT3& position, bool interactPressed, bool inputAllowed,
        InventoryGameplayGateway& playerGateway,const std::function<bool(const Entry&)>& requestExchange) {
    WorldPickupFrame output;
    if (!inputAllowed) return output;
    // Select one deterministic nearby pickup per frame. Touch has priority
    // when physically contacted; E chooses the nearest eligible interact item.
    std::size_t chosen=entries_.size();
    float best=std::numeric_limits<float>::infinity();
    bool touch=false;
    for (std::size_t i=0;i<entries_.size();++i) {
        const auto& entry=entries_[i];
        if (entry.equipped && !equippedDrops_.at(entry.persistentId).released) continue;
        const auto* transform=scene.transforms.GetComponent(entry.entity);
        if (!transform) continue;
        const float distance=DistanceSquared(position,transform->GetPosition());
        const bool contact=distance<=1.25f*1.25f;
        if (!contact) touchLatch_.erase(entry.entity);
        if (entry.config.method==InventoryPickupMethod::OnTouch) {
            if (!contact || touchLatch_.count(entry.entity)) continue;
            if (!touch || distance<best || (distance==best &&
                entry.entity<entries_[chosen].entity)) {
                chosen=i; best=distance; touch=true;
            }
        } else if (!touch && distance<=entry.config.interactDistance*
                     entry.config.interactDistance &&
                   (distance<best || (distance==best &&
                    (chosen==entries_.size() || entry.entity<entries_[chosen].entity)))) {
            chosen=i; best=distance;
        }
    }
    if (chosen==entries_.size()) return output;
    const auto picked=entries_[chosen];
    if (!touch) {
        output.prompt="Press E to collect "+picked.displayName;
        if (!interactPressed) return output;
        output.consumedInteract=true;
    } else {
        touchLatch_.insert(picked.entity);
    }
    if (requestExchange && requestExchange(picked)) {
        output.consumedInteract=true;
        return output;
    }
    output.result=playerGateway.Add("player",picked.config.itemId,picked.config.quantity);
    if (output.result!=InventoryResult::Success) {
        output.prompt=output.result==InventoryResult::CapacityExceeded
            ? "Inventory full - cannot collect "+picked.displayName
            : "Cannot collect "+picked.displayName;
        return output;
    }
    output.collected=true;
    output.collectedEntity=picked.entity;
    output.collectedItem=picked.config.itemId;
    if (picked.dynamic) output.loadedRounds=dropped_.at(picked.persistentId).loadedRounds;
    output.prompt="Collected "+std::to_string(picked.config.quantity)+
                  " x "+picked.displayName;
    if (picked.config.removeWhenCollected) Retire(scene,picked);
    return output;
}

void WorldPickupController::Retire(wi::scene::Scene& scene,const Entry& picked) {
    if (picked.dynamic) {
        for (auto entity : dropped_.at(picked.persistentId).modelEntities) scene.Entity_Remove(entity,false);
        dropped_.erase(picked.persistentId);
    } else if (!picked.persistentId.empty()) retiredInstanceIds_.insert(picked.persistentId);
    entries_.erase(std::remove_if(entries_.begin(),entries_.end(),
        [&](const Entry& entry){return entry.entity==picked.entity;}),entries_.end());
    touchLatch_.erase(picked.entity);
    scene.Entity_Remove(picked.entity,true);
}

bool WorldPickupController::ExchangeWeapon(wi::scene::Scene& scene,InventoryService& inventory,
        wi::ecs::Entity incoming,const DirectX::XMFLOAT3& playerPosition,const InventoryItemDefinition& outgoing,
        const std::string& outgoingStack,int rounds,const std::function<bool(const std::string&,int)>& equipIncoming,
        std::string& error) {
    const auto found=std::find_if(entries_.begin(),entries_.end(),[&](const Entry& entry){return entry.entity==incoming;});
    const auto* transform=scene.transforms.GetComponent(incoming);
    if (found==entries_.end() || !transform || !found->config.removeWhenCollected || found->config.quantity!=1 ||
        !IsValidStableId(outgoing.equipmentAssetId) || dropped_.size()>=1024 || rounds<0 || rounds>100000) {
        error="This weapon exchange is unavailable.";return false;
    }
    const auto picked=*found;
    const auto position=transform->GetPosition();
    const float radius=picked.config.method==InventoryPickupMethod::OnTouch?1.25f:picked.config.interactDistance;
    if (DistanceSquared(playerPosition,position)>radius*radius) {error="Weapon is out of reach.";return false;}
    auto staged=inventory;
    const auto* definition=staged.FindDefinition(picked.config.itemId);
    if (!definition || !IsValidStableId(definition->equipmentAssetId) || definition->maximumStack!=1) {
        error="The incoming pickup needs an individual equipment definition.";return false;
    }
    if (!outgoingStack.empty()) {
        const auto* bag=staged.FindContainer("player");
        if (!bag || std::none_of(bag->stacks.begin(),bag->stacks.end(),[&](const auto& s){
            return s.instanceId==outgoingStack && s.definitionId==outgoing.id && s.quantity==1;
        }) || staged.Remove("player",outgoingStack,1)!=InventoryResult::Success) {
            error="The equipped item is no longer in the backpack.";return false;
        }
    }
    if ((!staged.FindDefinition(outgoing.id) && staged.RegisterItem(outgoing)!=InventoryResult::Success) ||
        staged.Add("player",picked.config.itemId,1)!=InventoryResult::Success) {
        error="The backpack cannot accept this exchange.";return false;
    }
    const auto newStack=staged.FindContainer("player")->stacks.back().instanceId;
    DroppedItem drop{GenerateStableId(),outgoing.id,1,position};
    drop.loadedRounds=rounds;
    if (!CreateDropVisual(scene,outgoing,drop,error,true)) return false;
    const auto incomingRounds=picked.dynamic?dropped_.at(picked.persistentId).loadedRounds:-1;
    if (!equipIncoming(newStack,incomingRounds)) {
        for(auto entity:drop.modelEntities) scene.Entity_Remove(entity,false);
        scene.Entity_Remove(drop.entity,true);
        error="Could not equip the incoming weapon.";return false;
    }
    InventoryPickupConfig config;
    config.canCollect=true;config.itemId=outgoing.id;
    Retire(scene,picked);
    entries_.push_back({drop.entity,config,outgoing.name,drop.id,true});
    dropped_.emplace(drop.id,drop);
    inventory=std::move(staged);
    error.clear();
    return true;
}

InventoryResult WorldPickupController::DropFromPlayer(
    wi::scene::Scene& scene,const InventoryService& inventory,
    InventoryGameplayGateway& gateway,const std::string& instanceId,
    std::uint32_t quantity,const DirectX::XMFLOAT3& position,std::string& error,int loadedRounds) {
    return DropFromContainer(scene,inventory,gateway,"player",instanceId,quantity,position,error,loadedRounds);
}

InventoryResult WorldPickupController::DropFromContainer(
    wi::scene::Scene& scene,const InventoryService& inventory,InventoryGameplayGateway& gateway,
    const std::string& containerId,const std::string& instanceId,std::uint32_t quantity,
    const DirectX::XMFLOAT3& position,std::string& error,int loadedRounds) {
    if(loadedRounds < -1 || loadedRounds > 100000 || quantity==0 || instanceId.empty() || dropped_.size()>=1024 ||
       !std::isfinite(position.x)||!std::isfinite(position.y)||
       !std::isfinite(position.z)) {
        error="Invalid world drop, position, or maximum drop count reached.";
        return InventoryResult::InvalidArgument;
    }
    const auto* player=inventory.FindContainer(containerId);
    if(!player) {error="Player backpack not found.";return InventoryResult::NotFound;}
    const auto stack=std::find_if(player->stacks.begin(),player->stacks.end(),
        [&](const InventoryItemStack& s){return s.instanceId==instanceId;});
    if(stack==player->stacks.end() || stack->quantity<quantity) {
        error="Item quantity changed before drop.";
        return InventoryResult::InsufficientQuantity;
    }
    const auto* definition=inventory.FindDefinition(stack->definitionId);
    if(!definition) {error="Item definition unavailable.";return InventoryResult::NotFound;}
    const std::string itemId=stack->definitionId;
    const auto id=GenerateStableId();
    if(!IsValidStableId(id)) {error="Could not allocate drop identity.";return InventoryResult::InvalidArgument;}
    DroppedItem drop{id,itemId,quantity,position};
    drop.loadedRounds=loadedRounds;
    if (!CreateDropVisual(scene,*definition,drop,error)) return InventoryResult::InvalidArgument;
    const auto entity=drop.entity;
    InventoryPickupConfig config;
    config.canCollect=true;
    config.itemId=itemId;
    config.quantity=quantity;
    config.method=InventoryPickupMethod::PressE;
    config.removeWhenCollected=true;
    config.interactDistance=2.5f;
    // Register the world object before withdrawing from the player.
    // Every failure path can then safely roll back the visual and registry.
    entries_.push_back({entity,config,definition->name,id,true});
    dropped_.emplace(id,std::move(drop));
    const auto removed=gateway.Remove(containerId,instanceId,quantity);
    if(removed!=InventoryResult::Success) {
        entries_.erase(std::remove_if(entries_.begin(),entries_.end(),
            [&](const Entry& e){return e.persistentId==id;}),entries_.end());
        for (auto owned : dropped_.at(id).modelEntities) scene.Entity_Remove(owned,false);
        dropped_.erase(id);
        scene.Entity_Remove(entity,true);
        error="Drop cancelled: backpack refused the withdrawal.";
        return removed;
    }
    std::sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b) {
        return a.entity<b.entity;
    });
    error.clear();
    return InventoryResult::Success;
}

bool WorldPickupController::CreateDropVisual(wi::scene::Scene& scene,const InventoryItemDefinition& item,
        DroppedItem& drop,std::string& error,bool requireWeaponModel) const {
    namespace fs = std::filesystem;
    float scale = 1;
    bool hasWorldModel = false;
    if (!projectRoot_.empty() && !item.equipmentAssetId.empty()) {
        const auto root = fs::u8path(projectRoot_);
        for (const auto& slot : ReadWeaponSlots(root,item.equipmentAssetId)) {
            if (slot.equipment != item.equipmentAssetId || slot.setup.empty()) continue;
            const auto setupPath = ResolveDependencyPath(projectRoot_,slot.setup);
            if (!setupPath.accepted || !setupPath.exists) {error="Weapon setup is unavailable.";return false;}
            std::ifstream in(fs::u8path(setupPath.absolutePath));
            try {
                const auto setup = nlohmann::json::parse(in);
                if (!HasPublishedWorldModel(setup)) break;
                scale = setup.value("scale",1.f);
            } catch (const std::exception& ex) {error=ex.what();return false;}
            const auto modelPath = fs::u8path(slot.setup).parent_path() / "weapon.wiscene";
            const auto model = ResolveDependencyPath(projectRoot_,modelPath.generic_u8string());
            if (!model.accepted || !model.exists || !std::isfinite(scale) || scale<=0) {
                error="The published weapon world model is unavailable.";return false;
            }
            wi::scene::Scene native;
            wi::Archive archive(model.absolutePath,true);
            if (!archive.IsOpen()) {error="Could not open the weapon world model.";return false;}
            native.Serialize(archive);
            if (native.objects.GetCount()==0) {error="Weapon world model has no visible objects.";return false;}
            wi::unordered_set<wi::ecs::Entity> before,after;
            scene.FindAllEntities(before);
            drop.entity=scene.Instantiate(native,true);
            scene.FindAllEntities(after);
            for (auto id : after) if (!before.count(id)) drop.modelEntities.push_back(id);
            hasWorldModel=true;
            break;
        }
    }
    if (!hasWorldModel && requireWeaponModel) {error="The equipped weapon has no published world model.";return false;}
    if (!hasWorldModel) {
        drop.entity=CreateDroppedOrb(scene,"Dropped "+item.name);
        if (auto* material=scene.materials.GetComponent(drop.entity)) {
            material->baseColor={.18f,.78f,.59f,1.f};
            material->emissiveColor={.025f,.13f,.10f,1.f};
            material->SetDirty();
        }
    }
    auto* transform=scene.transforms.GetComponent(drop.entity);
    if (!transform) {
        for (auto entity : drop.modelEntities) scene.Entity_Remove(entity,false);
        if (drop.entity) scene.Entity_Remove(drop.entity,true);
        error="Could not create the dropped item.";return false;
    }
    transform->Scale(DirectX::XMFLOAT3(scale,scale,scale));
    transform->Translate(drop.position);
    transform->UpdateTransform();
    return true;
}

bool WorldPickupController::CaptureRuntimeState(
    const std::string& projectId,const std::string& sceneId,
    std::string& out,std::string& error,const wi::scene::Scene* scene) const {
    out.clear();
    if (!IsValidStableId(projectId) || !IsValidStableId(sceneId)) {
        error="World pickup save requires valid project and scene identities.";
        return false;
    }
    if (!saveIdentityValid_ || authoredInstanceIds_.size()>10000) {
        error="World pickups lack unique persistent IDs. Re-apply the Pickup / Item settings in Studio before saving.";
        return false;
    }
    std::ostringstream stream;
    const auto releasedCount = std::count_if(equippedDrops_.begin(), equippedDrops_.end(), [&](const auto& pair) {
        return pair.second.released && !retiredInstanceIds_.count(pair.first);
    });
    std::set<std::string> dead;
    if (scene) for (size_t i=0;i<scene->characters.GetCount();++i) {
        if (scene->characters[i].health>0) continue;
        const auto id=PersistentEntityId(*scene,scene->characters.GetEntity(i));
        if (IsValidStableId(id) && !dead.insert(id).second) {
            error="Two dead characters share a persistent identity.";return false;
        }
    }
    const bool hasAmmo = std::any_of(dropped_.begin(),dropped_.end(),
        [](const auto& entry){return entry.second.loadedRounds>=0;});
    stream << "RENEGADE_WORLD_PICKUPS " << (hasAmmo?5:!dead.empty()?4:equippedDrops_.empty()?2:3) << ' ' << projectId << ' '
           << sceneId << ' ' << retiredInstanceIds_.size() << ' '
           << dropped_.size();
    if (hasAmmo || !dead.empty() || !equippedDrops_.empty()) stream << ' ' << releasedCount;
    if (hasAmmo || !dead.empty()) stream << ' ' << dead.size();
    stream << '\n';
    stream<<std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto& id:retiredInstanceIds_)stream << id << '\n';
    for (const auto& [id,drop]:dropped_) {
        stream<<id<<' '<<drop.itemId<<' '<<drop.quantity<<' '
              <<drop.position.x<<' '<<drop.position.y<<' '<<drop.position.z;
        if (hasAmmo) stream<<' '<<drop.loadedRounds;
        stream<<'\n';
    }
    for (const auto& [id, drop] : equippedDrops_) {
        if (!drop.released || retiredInstanceIds_.count(id)) continue;
        const auto* tr = scene ? scene->transforms.GetComponent(drop.weapon) : nullptr;
        if (!tr) { error = "Dropped weapon has no world transform."; return false; }
        const auto p = tr->GetPosition();
        const auto q = tr->GetRotation();
        stream << id << ' ' << p.x << ' ' << p.y << ' ' << p.z << ' ' <<
            q.x << ' ' << q.y << ' ' << q.z << ' ' << q.w << '\n';
    }
    for (const auto& id:dead) stream<<id<<'\n';
    out=stream.str();
    if (out.size()>4u*1024u*1024u) {
        error="World pickup state exceeds its save budget.";
        out.clear();
        return false;
    }
    error.clear();
    return true;
}
bool WorldPickupController::RestoreRuntimeState(
    wi::scene::Scene& scene,const std::string& projectId,
    const std::string& sceneId,const std::string& bytes,
    std::string& error,bool validateOnly,const InventoryService* inventory) {
    if (!IsValidStableId(projectId) || !IsValidStableId(sceneId) ||
        !saveIdentityValid_ || bytes.empty() ||
        bytes.size()>4u*1024u*1024u) {
        error="World pickup save identity or payload is invalid.";
        return false;
    }
    std::istringstream input(bytes);
    std::string magic,savedProject,savedScene;
    unsigned version=0;
    std::size_t count=0,dropCount=0,weaponCount=0,deadCount=0;
    if (!(input >> magic >> version >> savedProject >> savedScene >> count) ||
        magic!="RENEGADE_WORLD_PICKUPS" || (version<1 || version>5) ||
        savedProject!=projectId || savedScene!=sceneId ||
        count>10000 || count>authoredInstanceIds_.size()) {
        error="World pickup save belongs to another project/scene or has an unsupported schema.";
        return false;
    }
    if ((version>=2 && (!(input>>dropCount) || dropCount>1024)) ||
        (version>=3 && (!(input>>weaponCount) || weaponCount>equippedDrops_.size())) ||
        (version>=4 && (!(input>>deadCount) || deadCount>scene.characters.GetCount()))) {
        error="World pickup save belongs to another project/scene or has an unsupported schema.";
        return false;
    }
    std::set<std::string> desired;
    for(std::size_t i=0;i<count;++i) {
        std::string id;
        if (!(input >> id) || !IsValidStableId(id) ||
            !desired.insert(id).second || !authoredInstanceIds_.count(id)) {
            error="World pickup save contains duplicate, unknown or invalid object IDs.";
            return false;
        }
    }
    std::map<std::string,DroppedItem> desiredDrops;
    for(std::size_t i=0;i<dropCount;++i) {
        DroppedItem drop;
        if(!(input>>drop.id>>drop.itemId>>drop.quantity>>
                    drop.position.x>>drop.position.y>>drop.position.z) ||
           (version>=5 && (!(input>>drop.loadedRounds) || drop.loadedRounds < -1 || drop.loadedRounds>100000)) ||
           !IsValidStableId(drop.id) || desired.count(drop.id) ||
           authoredInstanceIds_.count(drop.id) ||
           !desiredDrops.emplace(drop.id,drop).second ||
           drop.quantity==0 || drop.quantity>100000 ||
           !std::isfinite(drop.position.x) ||
           !std::isfinite(drop.position.y) ||
           !std::isfinite(drop.position.z) ||
           std::fabs(drop.position.x)>10000000.f ||
           std::fabs(drop.position.y)>10000000.f ||
           std::fabs(drop.position.z)>10000000.f ||
           !inventory || !inventory->FindDefinition(drop.itemId)) {
            error="Saved dropped item has invalid ID, quantity, location or item definition.";
            return false;
        }
    }
    struct WeaponPose { DirectX::XMFLOAT3 p; DirectX::XMFLOAT4 q; };
    std::map<std::string,WeaponPose> weapons;
    for (size_t i=0; i<weaponCount; ++i) {
        std::string id;
        WeaponPose pose;
        auto& p = pose.p;
        auto& q = pose.q;
        if (!(input >> id >> p.x >> p.y >> p.z >> q.x >> q.y >> q.z >> q.w) ||
            !equippedDrops_.count(id) || desired.count(id) ||
            !weapons.emplace(id,pose).second || !scene.transforms.Contains(equippedDrops_.at(id).weapon) ||
            !(std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)}) <= 1e7f) ||
            !(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.f) < .01f)) {
            error="Invalid dropped weapon identity or pose."; return false;
        }
    }
    std::vector<wi::ecs::Entity> deadActors;
    if (deadCount) {
        std::map<std::string,wi::ecs::Entity> actors;
        for (size_t i=0;i<scene.characters.GetCount();++i) {
            const auto entity=scene.characters.GetEntity(i);
            const auto id=PersistentEntityId(scene,entity);
            if (IsValidStableId(id) && !actors.emplace(id,entity).second) {
                error="Two characters share the same saved identity.";return false;
            }
        }
        for (size_t i=0;i<deadCount;++i) {
            std::string id;
            if (!(input>>id) || !actors.count(id)) {error="Unknown or repeated dead character.";return false;}
            deadActors.push_back(actors.at(id));actors.erase(id);
        }
    }
    std::string extra;
    if (input >> extra) {
        error="World pickup save has unexpected extra data.";
        return false;
    }
    // A retired native scene object cannot be resurrected in-place. Host must
    // reload a fresh authored scene before restoring an older slot.
    for (const auto& id:retiredInstanceIds_)
        if (!desired.count(id)) {
            error="Reload the original scene before restoring an older pickup save.";
            return false;
        }
    for (const auto& id:desired) {
        if (retiredInstanceIds_.count(id)) continue;
        const auto entity=authoredInstanceIds_.at(id);
        if (const auto entry=std::find_if(entries_.begin(),entries_.end(),
                [&](const Entry& e){return e.entity==entity;});
            entry==entries_.end() || !entry->config.removeWhenCollected ||
            !scene.transforms.Contains(entity)) {
            error="Saved world pickup is no longer a removable object in this scene.";
            return false;
        }
    }
    // A preflight is mandatory before replacing the current Runtime level:
    // reject corrupt/mismatched world IDs without altering live gameplay.
    if (validateOnly) { error.clear(); return true; }
    if (!dropped_.empty()) { error="Reload the original scene before restoring saved dropped objects."; return false; }
    for (auto& [id,drop] : equippedDrops_) {
        auto saved = weapons.find(id);
        if (saved == weapons.end() && !desired.count(id)) continue;
        drop.released = true;
        if (auto* character=scene.characters.GetComponent(drop.owner)) character->health=0;
        ClearHeldWeapon(scene, drop.owner, id);
        if (saved == weapons.end()) continue;
        ReleaseWeapon(scene, drop.weapon);
        auto* transform = scene.transforms.GetComponent(drop.weapon);
        transform->translation_local = saved->second.p;
        transform->rotation_local = saved->second.q;
        transform->SetDirty();
        transform->UpdateTransform();
    }
    // Commit only after validating the complete payload against this scene.
    entries_.erase(std::remove_if(entries_.begin(),entries_.end(),
        [&](const Entry& e) {
            if (!desired.count(e.persistentId)) return false;
            touchLatch_.erase(e.entity);
            scene.Entity_Remove(e.entity,true);
            return true;
        }),entries_.end());
    // Rebuild persisted dynamic objects only from the fresh authored scene.
    // The validateOnly pass above cannot create or remove scene entities.
    for(auto& [id,drop]:desiredDrops) {
        if (!CreateDropVisual(scene,*inventory->FindDefinition(drop.itemId),drop,error)) {
            for (const auto& [createdId,created]:dropped_) {
                for (auto entity : created.modelEntities) scene.Entity_Remove(entity,false);
                scene.Entity_Remove(created.entity,true);
            }
            entries_.erase(std::remove_if(entries_.begin(),entries_.end(),
                [](const Entry& e){return e.dynamic;}),entries_.end());
            dropped_.clear();
            return false;
        }
        const auto entity=drop.entity;
        InventoryPickupConfig config;
        config.canCollect=true;
        config.itemId=drop.itemId;
        config.quantity=drop.quantity;
        config.method=InventoryPickupMethod::PressE;
        config.removeWhenCollected=true;
        config.interactDistance=2.5f;
        entries_.push_back({entity,config,inventory->FindDefinition(drop.itemId)->name,id,true});
        dropped_.emplace(id,drop);
    }
    std::sort(entries_.begin(),entries_.end(),[](const Entry& a,const Entry& b){
        return a.entity<b.entity;
    });
    for (auto entity:deadActors) {
        auto* actor=scene.characters.GetComponent(entity);
        if (actor) {actor->health=0;actor->SetActive(false);}
    }
    retiredInstanceIds_=std::move(desired);
    error.clear();
    return true;
}
}
