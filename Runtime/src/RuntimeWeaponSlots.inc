wi::ecs::Entity RuntimeWeaponEffects::Mesh(Scene& scene,const std::filesystem::path& path,bool casing){
    using namespace wi::scene;
    auto key=path.u8string();auto found=meshes.find(key);if(found!=meshes.end())return found->second;
    if(!std::filesystem::is_regular_file(path))return 0;
    if(casing){
        auto candidate=bridge::ModelImportCandidateService().PrepareModel(key);
        auto source=candidate.PeekMutableScene();if(!source||!source->objects.GetCount())return 0;
        auto mesh=source->objects[0].meshID;scene.meshes.Merge(source->meshes);scene.materials.Merge(source->materials);
        meshes.emplace(key,mesh);return mesh;
    }
    auto texture=wi::resourcemanager::Load(key);if(!texture.IsValid())return 0;
    Entity e=wi::ecs::CreateEntity();
    auto& mat=scene.materials.Create(e);
    mat.shaderType=MaterialComponent::SHADERTYPE_UNLIT;
    mat.userBlendMode=wi::enums::BLENDMODE_ADDITIVE;
    mat.baseColor={1.f,.76f,.37f,1};mat.SetCastShadow(false);
    auto& map=mat.textures[MaterialComponent::BASECOLORMAP];map.name=path.u8string();map.resource=texture;
    auto& mesh=scene.meshes.Create(e);mesh.SetDoubleSided(true);
    auto quad=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,XMFLOAT3 normal){
        uint32_t n=(uint32_t)mesh.vertex_positions.size();
        for(auto p:{a,b,c,d})mesh.vertex_positions.push_back(p);
        for(auto uv:{XMFLOAT2{0,1},XMFLOAT2{1,1},XMFLOAT2{1,0},XMFLOAT2{0,0}})mesh.vertex_uvset_0.push_back(uv);
        for(int i=0;i<4;++i)mesh.vertex_normals.push_back(normal);
        for(auto i:{0,1,2,0,2,3})mesh.indices.push_back(n+i);
    };
    // The bright base of each side texture lies about 14% above its bottom edge.
    quad({-.10f,0,-.034f},{.10f,0,-.034f},{.10f,0,.21f},{-.10f,0,.21f},{0,-1,0});
    quad({0,-.10f,-.034f},{0,.10f,-.034f},{0,.10f,.21f},{0,-.10f,.21f},{1,0,0});
    quad({-.043f,-.043f,.017f},{.043f,-.043f,.017f},{.043f,.043f,.017f},{-.043f,.043f,.017f},{0,0,1});
    auto& subset=mesh.subsets.emplace_back();subset.materialID=e;subset.indexCount=uint32_t(mesh.indices.size());
    mesh.CreateRenderData();meshes.emplace(key,e);return e;
}
void RuntimeWeaponEffects::NpcShot(Scene& scene,const std::string& shooter,XMFLOAT3 target,bool hit) {
    auto it=npcProfiles.find(shooter);
    if (it==npcProfiles.end()) return;
    auto& profile=it->second;
    const auto index=profile.shot++;
    if (!profile.effects.audio.count("Fire")) PlaySoundCue(profile.effects.sound);
    else for(const auto& sound:profile.effects.audio.at("Fire")) if(sound.first==0)PlaySoundCue(sound.second);
    const Entity muzzle=profile.policy==1 && index%2 && profile.otherMuzzle ? profile.otherMuzzle : profile.muzzle;
    for (const auto& cue:profile.effects.fire) {
        if (cue.casing || cue.socket==muzzle || (profile.policy==2 && cue.socket==profile.otherMuzzle))
            bursts.push_back({cue});
    }
    const auto emit=[&](Entity socket) {
        const auto* anchor=scene.transforms.GetComponent(socket);
        if (!anchor) return;
        const auto origin=anchor->GetPosition();
        auto delta=XMLoadFloat3(&target)-XMLoadFloat3(&origin);
        if (!hit) {
            auto side=XMVector3Cross(XMVectorSet(0,1,0,0),delta);
            if (XMVectorGetX(XMVector3LengthSq(side))>.001f)
                delta+=XMVector3Normalize(side)*(index%2?.85f:-.85f);
        }
        const float distance=XMVectorGetX(XMVector3Length(delta));
        if (!std::isfinite(distance) || distance<.15f) return;
        if (!tracerMesh) {
            tracerMesh=scene.Entity_CreateSphere("NPC tracer mesh",1.f,4,6);
            scene.objects.Remove(tracerMesh);
            auto* material=scene.materials.GetComponent(tracerMesh);
            material->shaderType=wi::scene::MaterialComponent::SHADERTYPE_UNLIT;
            material->SetBaseColor({1.f,.67f,.26f,1});
            material->SetEmissiveColor({1,.48f,.08f,3.f});
            material->SetCastShadow(false);material->SetDirty();
        }
        auto object=scene.Entity_CreateObject("NPC tracer");
        scene.objects.GetComponent(object)->meshID=tracerMesh;
        XMFLOAT3 direction;XMStoreFloat3(&direction,delta/distance);
        tracers.push_back({object,origin,direction,distance,0.f});
    };
    emit(muzzle);
    if(profile.policy==2 && profile.otherMuzzle!=muzzle)emit(profile.otherMuzzle);
}
void RuntimeWeaponEffects::UpdateTracers(Scene& scene,float dt) {
    for (auto it=tracers.begin();it!=tracers.end();) {
        auto* tr=scene.transforms.GetComponent(it->object);
        if (!tr || it->travelled>=it->distance) {
            scene.Entity_Remove(it->object,false);it=tracers.erase(it);continue;
        }
        const float end=std::min(it->distance,it->travelled+52.f*dt);
        const float length=std::min(.55f,end);
        auto direction=XMLoadFloat3(&it->direction);
        const auto pos=XMLoadFloat3(&it->origin)+direction*(end-length*.5f);
        const float yaw=std::atan2(it->direction.x,it->direction.z);
        const float pitch=-std::asin(std::clamp(it->direction.y,-1.f,1.f));
        tr->ClearTransform();
        tr->MatrixTransform(XMMatrixScaling(.013f,.013f,length*.5f)*
            XMMatrixRotationRollPitchYaw(pitch,yaw,0)*XMMatrixTranslationFromVector(pos));
        tr->UpdateTransform();it->travelled=end;++it;
    }
}
void RuntimeApplication::ApplyWeaponMaterials(const std::string& setup){
    if(setup.empty()||!playerViewRig_.viewModelRoot)return;
    std::ifstream file(std::filesystem::u8path(startupResult_.project.rootPath)/std::filesystem::u8path(setup));
    if(!file)return;
    auto doc=nlohmann::json::parse(file,nullptr,false);
    if(!doc.is_object() || !doc.contains("materials"))return;
    auto& scene=scenes_.GetScene();
    for(size_t i=0;i<scene.objects.GetCount();++i){
        auto entity=scene.objects.GetEntity(i);
        if(!scene.Entity_IsDescendant(entity,playerViewRig_.viewModelRoot))continue;
        bool weapon=false;
        for(auto ancestor=entity;ancestor && ancestor!=playerViewRig_.viewModelRoot;){
            auto n=scene.names.GetComponent(ancestor);
            if(n && (n->name=="weapon_mount" || n->name=="hand_r"))weapon=true;
            auto h=scene.hierarchy.GetComponent(ancestor);ancestor=h?h->parentID:0;
        }
        auto mesh=scene.meshes.GetComponent(scene.objects[i].meshID);if(!mesh)continue;
        for(size_t j=0;j<mesh->subsets.size();++j){
            auto id=mesh->subsets[j].materialID;auto mat=scene.materials.GetComponent(id);if(!mat)continue;
            auto n=scene.names.GetComponent(id);
            auto name=(n&&!n->name.empty())?n->name:"Material "+std::to_string(j+1);
            auto& rows=doc["materials"];const auto entry=rows.find(std::string(weapon?"Weapon / ":"Arms / ")+name);
            if(entry==rows.end() || !entry->is_array() || entry->size()!=3)continue;
            bridge::WeaponSurface values{};bool valid=true;
            for(int k=0;k<3;++k){if(!(*entry)[k].is_number()){valid=false;break;}values[k]=(*entry)[k].get<float>();if(!std::isfinite(values[k])||values[k]<0||values[k]>1)valid=false;}
            if(valid){
                bridge::SetWeaponSurface(*mat,values);
                const auto maps=doc.find("disabledSurfaceMaps");
                if(maps!=doc.end()&&maps->is_array()&&std::find(maps->begin(),maps->end(),entry.key())!=maps->end()){
                    mat->textures[wi::scene::MaterialComponent::SURFACEMAP]={};mat->SetDirty();
                }
            }
        }
    }
}
const bridge::InventoryItemStack* RuntimeApplication::FindPlayerWeaponStack(const std::string& id) const {
    const auto* inventory=inventorySession_.Inventory();
    const auto* player=inventory?inventory->FindContainer("player"):nullptr;
    if (!player) return nullptr;
    for (const auto& stack : player->stacks) {
        if (stack.instanceId!=id || !stack.quantity) continue;
        const auto* item=bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,stack.definitionId);
        if (item && item->kind==bridge::InventoryItemKind::Equipment && bridge::IsValidStableId(item->equipmentAssetId))
            return &stack;
    }
    return nullptr;
}

bool RuntimeApplication::EquipInventoryWeapon(const bridge::InventoryItemStack& stack) {
    const auto* item=bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,stack.definitionId);
    if (!item) return false;
    CheckInventoryWeaponOwnership();
    for (size_t index=0;index<numberedWeapons_.size();++index)
        if (numberedWeapons_[index].instance==stack.instanceId) return SelectNumberedWeapon(index);
    return false;
}

bool RuntimeApplication::EquipPublishedWeapon(const NumberedWeapon& weapon) {
    if (!playerViewRig_.IsSpawned()) return false;
    const auto token=weapon.Token();
    const auto slots=bridge::ReadWeaponSlots(std::filesystem::u8path(startupResult_.project.rootPath),weapon.equipment);
    auto source=std::find_if(slots.begin(),slots.end(),[&](const auto& slot){return slot.equipment==weapon.equipment;});
    if (source==slots.end()) return false;
    if (weaponSlots_.empty()) {
        // Retain the original empty hands or authored arms as a selectable return state.
        weaponSlots_.push_back({});slotNames_.emplace_back();slotAmmo_.push_back(-1);
        auto& empty=preparedWeapons_.emplace_back();
        empty.ready=true;empty.rig=playerViewRig_;empty.animation=playerViewAnimation_;
        empty.entities=std::move(ownedViewEntities_);
        activeWeaponSlot_=0;
    }
    const auto index=std::max<std::size_t>(1,authoredWeaponSlots_);
    if (token==inventoryWeaponInstance_ && preparedWeapons_.size()>index) {
        SelectWeaponSlot(index);return activeWeaponSlot_==index;
    }
    // Prepare the replacement alongside the current item. An invalid asset
    // must leave the previous weapon, its ammo and its view rig usable.
    const auto candidate = weaponSlots_.size();
    weaponSlots_.push_back(*source);
    slotNames_.push_back(weapon.name);
    slotAmmo_.push_back(-1);
    preparedWeapons_.emplace_back();
    SelectWeaponSlot(candidate);
    if (activeWeaponSlot_ != candidate) {
        preparedWeapons_.pop_back(); weaponSlots_.pop_back();
        slotNames_.pop_back(); slotAmmo_.pop_back();
        return false;
    }
    if (candidate != index) {
        if (!inventoryWeaponInstance_.empty() && slotAmmo_[index]>=0)
            inventoryWeaponAmmo_[inventoryWeaponInstance_] = slotAmmo_[index];
        for (auto entity : preparedWeapons_[index].entities)
            scenes_.GetScene().Entity_Remove(entity, false);
        preparedWeapons_[index] = std::move(preparedWeapons_.back());
        weaponSlots_[index] = std::move(weaponSlots_.back());
        slotNames_[index] = std::move(slotNames_.back());
        slotAmmo_[index] = slotAmmo_.back();
        preparedWeapons_.pop_back(); weaponSlots_.pop_back();
        slotNames_.pop_back(); slotAmmo_.pop_back();
        activeWeaponSlot_ = index;
    }
    inventoryWeaponInstance_ = token;
    auto saved=inventoryWeaponAmmo_.find(token);
    if (saved!=inventoryWeaponAmmo_.end() && saved->second>=0)
        playerViewAnimation_.loadedShells=std::min(saved->second,int(playerViewAnimation_.firearm.capacity));
    return true;
}

size_t RuntimeApplication::CurrentNumberedWeapon() const {
    const auto none=numberedWeapons_.size();
    if (activeWeaponSlot_>=weaponSlots_.size()) return none;
    for (size_t i=0;i<none;++i) {
        const auto& slot=numberedWeapons_[i];
        if (slot.equipment.empty()) continue;
        if (activeWeaponSlot_<authoredWeaponSlots_) {
            if (slot.instance.empty() && slot.equipment==weaponSlots_[activeWeaponSlot_].equipment) return i;
        } else if (activeWeaponSlot_==std::max<std::size_t>(1,authoredWeaponSlots_) &&
                   slot.Token()==inventoryWeaponInstance_) return i;
    }
    return none;
}

bool RuntimeApplication::RequestWeaponExchange(const bridge::WorldPickupController::Entry& pickup) {
    const auto* item=bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,pickup.config.itemId);
    if (!item || item->kind!=bridge::InventoryItemKind::Equipment || !bridge::IsValidStableId(item->equipmentAssetId)) return false;
    if (std::any_of(numberedWeapons_.begin(),numberedWeapons_.end(),
            [](const auto& slot){return slot.equipment.empty();})) return false;
    const auto selected=CurrentNumberedWeapon();
    if (selected>=numberedWeapons_.size()) {
        worldPickupFeedback_="Select a numbered weapon to exchange.";worldPickupFeedbackSeconds_=2.f;
        return true;
    }
    const auto& outgoing=numberedWeapons_[selected];
    weaponExchange_={pickup.entity,item->id,selected,outgoing.Token(),
        "Drop "+outgoing.name+" for "+item->name+" in slot "+std::to_string(selected+1)+"?   Y  Yes    N  Keep current"};
    diagnosticService_.Record(bridge::DiagnosticSeverity::Info,"Weapon pickup","weapon.exchange.offered",weaponExchange_.prompt);
    return true;
}

void RuntimeApplication::UpdateWeaponExchange() {
    if (!weaponExchange_.pickup) return;
    if (wi::input::Press(static_cast<wi::input::BUTTON>('N'))) {
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,"Weapon pickup","weapon.exchange.cancelled",weaponExchange_.item);
        weaponExchange_={};return;
    }
    if (!wi::input::Press(static_cast<wi::input::BUTTON>('Y'))) return;
    const auto pending=std::move(weaponExchange_);
    weaponExchange_={};
    const auto selected=CurrentNumberedWeapon();
    auto* inventory=inventorySession_.Inventory();
    const auto* player=scenes_.GetScene().transforms.GetComponent(player_.entity);
    const auto* item=bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,pending.item);
    if (!inventory || !player || !item || selected!=pending.slot || numberedWeapons_[selected].Token()!=pending.outgoingToken) return;
    RememberWeaponRounds();
    const auto old=numberedWeapons_[selected];
    bridge::InventoryItemDefinition outgoing{old.equipment,old.name,1,0,old.equipment};
    if (!old.instance.empty()) {
        const auto* stack=FindPlayerWeaponStack(old.instance);
        if (!stack) return;
        outgoing=*inventory->FindDefinition(stack->definitionId);
    } else {
        const auto found=std::find_if(runtimeItemCatalogue_.items.begin(),runtimeItemCatalogue_.items.end(),
            [&](const auto& entry){return entry.equipmentAssetId==old.equipment;});
        if (found!=runtimeItemCatalogue_.items.end()) outgoing=bridge::MakeRuntimeInventoryDefinition(*found);
    }
    std::string error;
    NumberedWeapon next;
    const bool exchanged=worldPickups_.ExchangeWeapon(scenes_.GetScene(),*inventory,pending.pickup,
        player->GetPosition(),outgoing,old.instance,old.rounds,[&](const std::string& stack,int rounds){
            next={item->equipmentAssetId,stack,item->name,rounds};
            if (!EquipPublishedWeapon(next)) return false;
            if (rounds>=0) playerViewAnimation_.loadedShells=std::min(rounds,int(playerViewAnimation_.firearm.capacity));
            return true;
        },error);
    if (exchanged) {
        numberedWeapons_[selected]=std::move(next);
        inventoryWeaponAmmo_.erase(old.Token());
        if (!bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,outgoing.id)) {
            bridge::InventoryAuthoringItem dropped;
            dropped.id=outgoing.id;dropped.name=outgoing.name;
            dropped.kind=bridge::InventoryItemKind::Equipment;dropped.maximumStack=1;
            dropped.equipmentAssetId=outgoing.equipmentAssetId;
            runtimeItemCatalogue_.items.push_back(std::move(dropped));
        }
        RememberWeaponRounds();
    }
    diagnosticService_.Record(exchanged?bridge::DiagnosticSeverity::Info:bridge::DiagnosticSeverity::Warning,
        "Weapon pickup",exchanged?"weapon.exchange.accepted":"weapon.exchange.failed",exchanged?pending.item:error);
    worldPickupFeedback_=exchanged?"Equipped "+numberedWeapons_[selected].name:error;
    worldPickupFeedbackSeconds_=2.f;
}

void RuntimeApplication::RememberWeaponRounds() {
    const auto index=CurrentNumberedWeapon();
    if (index>=numberedWeapons_.size()) return;
    auto& slot=numberedWeapons_[index];
    slot.rounds=playerViewAnimation_.loadedShells;
    if (!slot.instance.empty()) inventoryWeaponAmmo_[slot.instance]=slot.rounds;
}

bool RuntimeApplication::SelectNumberedWeapon(size_t index) {
    if (index>=numberedWeapons_.size() || numberedWeapons_[index].equipment.empty()) return false;
    if (CurrentNumberedWeapon()==index) return true;
    RememberWeaponRounds();
    const auto& slot=numberedWeapons_[index];
    if (slot.instance.empty()) {
        for (size_t i=0;i<authoredWeaponSlots_;++i) if (weaponSlots_[i].equipment==slot.equipment) {
            if (slot.rounds>=0) slotAmmo_[i]=slot.rounds;
            SelectWeaponSlot(i);
            return activeWeaponSlot_==i;
        }
    } else if (!FindPlayerWeaponStack(slot.instance)) return false;
    if (slot.rounds>=0) inventoryWeaponAmmo_[slot.Token()]=slot.rounds;
    return EquipPublishedWeapon(slot);
}

void RuntimeApplication::SelectUnarmed() {
    if (weaponSlots_.empty()) return;
    if (authoredWeaponSlots_==0) { SelectWeaponSlot(0); return; }
    // Reserve the published-weapon cache and keep a separate empty presentation.
    const auto empty = authoredWeaponSlots_+1;
    if (weaponSlots_.size()<=empty) {
        weaponSlots_.resize(empty+1);
        slotNames_.resize(empty+1);
        slotAmmo_.resize(empty+1,-1);
        preparedWeapons_.resize(empty+1);
        auto& hands=preparedWeapons_[empty];
        hands.rig=playerViewRig_;
        hands.rig.viewModelRoot=wi::ecs::INVALID_ENTITY;
        hands.rig.viewModelAssetId.clear();
        hands.rig.socketTargets={};
        hands.ready=true;
    }
    SelectWeaponSlot(empty);
}

void RuntimeApplication::CheckInventoryWeaponOwnership() {
    const auto* inventory=inventorySession_.Inventory();
    if (!inventory || checkedInventoryRevision_==inventory->Revision()) return;
    checkedInventoryRevision_=inventory->Revision();
    bool activeRemoved=false;
    for (auto& slot:numberedWeapons_) {
        if (!slot.instance.empty() && !FindPlayerWeaponStack(slot.instance)) {
            if (inventoryWeaponInstance_==slot.instance &&
                activeWeaponSlot_==std::max<std::size_t>(1,authoredWeaponSlots_)) {
                inventoryWeaponAmmo_[slot.instance]=playerViewAnimation_.loadedShells;
                activeRemoved=true;
            }
            slot={};
        }
    }
    const auto* player=inventory->FindContainer("player");
    if (!player) return;
    for (const auto& stack:player->stacks) {
        const auto* item=bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,stack.definitionId);
        if (!item || item->kind!=bridge::InventoryItemKind::Equipment || !bridge::IsValidStableId(item->equipmentAssetId)) continue;
        if (std::any_of(numberedWeapons_.begin(),numberedWeapons_.end(),
                [&](const auto& slot){return slot.instance==stack.instanceId;})) continue;
        auto free=std::find_if(numberedWeapons_.begin(),numberedWeapons_.end(),
            [](const auto& slot){return slot.equipment.empty();});
        if (free==numberedWeapons_.end()) break;
        *free={item->equipmentAssetId,stack.instanceId,item->name};
        const auto saved=inventoryWeaponAmmo_.find(stack.instanceId);
        if (saved!=inventoryWeaponAmmo_.end()) free->rounds=saved->second;
    }
    if (activeRemoved) {
        for (size_t i=0;i<numberedWeapons_.size();++i) {
            if (!numberedWeapons_[i].equipment.empty() && SelectNumberedWeapon(i)) return;
        }
        SelectUnarmed();
    }
}

void RuntimeApplication::SelectWeaponSlot(size_t index){
    if(index>=weaponSlots_.size() || index==activeWeaponSlot_ || activeWeaponSlot_>=preparedWeapons_.size())return;
    auto& scene=scenes_.GetScene();
    auto& current=preparedWeapons_[activeWeaponSlot_];
    auto& target=preparedWeapons_[index];
    auto settings=playerSettings_;
    settings.primaryEquipmentAssetId=weaponSlots_[index].equipment;
    const auto& project=startupResult_.project;
    std::string error;
    if(!target.ready){
        if(!target.equipment.Load(project.rootPath,project.projectId,settings))return;
        const auto asset=target.equipment.Presentation("");
        target.rig=playerViewRig_;
        wi::unordered_set<wi::ecs::Entity> before;
        scene.FindAllEntities(before);
        bool loaded=startupResult_.packageRelativeLaunch?
            LoadPackagedRuntimePlayerViewAsset(scene,target.rig,startupResult_.packageRootPath,project.projectId,asset,error):
            LoadRuntimePlayerViewAsset(scene,target.rig,project.rootPath,project.projectId,asset,error);
        target.entities.clear();
        scene.FindAllEntities(target.entities);
        for(auto entity:before)target.entities.erase(entity);
        if(!loaded || !InitializeRuntimePlayerViewAnimations(scene,target.rig,target.animation,error)){
            (void)BindRuntimePlayerViewRigSockets(scene,playerViewRig_,playerViewRig_.viewModelRoot,error);
            for(auto entity:target.entities)scene.Entity_Remove(entity,false);
            target={};
            return;
        }
        weaponEffects_.Prepare(scene,target.rig.viewModelRoot,std::filesystem::u8path(project.rootPath),weaponSlots_[index].setup,target.shotProfile);
        target.ready=true;
        for(const auto& request:target.equipment.resolvedProjectiles)
            if(request.fireMode==bridge::EquipmentFireMode::Projectile)
                projectileVisuals_.Prepare(project.rootPath,startupResult_.packageRelativeLaunch?startupResult_.packageRootPath:"",project.projectId,request.projectile);
    }else if(target.rig.viewModelRoot && !BindRuntimePlayerViewRigSockets(scene,target.rig,target.rig.viewModelRoot,error))return;
    current.equipment=std::move(playerEquipment_);
    slotAmmo_[activeWeaponSlot_]=playerViewAnimation_.loadedShells;
    ResetRuntimePlayerViewAnimations(scene,playerViewAnimation_);
    for(auto entity:current.entities){
        if(auto* object=scene.objects.GetComponent(entity)){
            current.parkedObjects.emplace_back(entity,std::move(*object));
            scene.objects.Remove(entity);
        }
    }
    for(auto& [entity,object]:target.parkedObjects)scene.objects.Create(entity)=std::move(object);
    target.parkedObjects.clear();
    auto animation=target.animation;
    if(slotAmmo_[index]>=0)animation.loadedShells=std::min(slotAmmo_[index],int(animation.firearm.capacity));
    playerViewRig_=target.rig;
    playerViewAnimation_=std::move(animation);
    playerEquipment_=std::move(target.equipment);
    settings.firstPersonArmsAssetId=target.rig.viewModelAssetId;
    if (!target.rig.viewModelRoot) {
        for (auto socket:{target.rig.primaryHandSocket,target.rig.offHandSocket,target.rig.twoHandSupportSocket})
            if (scene.transforms.Contains(socket)) scene.Component_Attach(socket,target.rig.presentationRoot,true);
    }
    playerSettings_=settings;
    activeWeaponSlot_=index;
    renderer_.SetProjectileAim(playerEquipment_.ready && !playerEquipment_.resolvedProjectiles.empty());
    if(slotAmmo_[index]<0)ApplyWeaponMaterials(weaponSlots_[index].setup);
    (void)RequestRuntimePlayerViewAnimation(scene,playerViewAnimation_,PlayerViewAction::Idle);
}
