using FireBinding=bridge::EquipmentProjectileBinding;
json firingDraft, altDraft;
bridge::FirearmSettings magazine;
bool magazineEdited=false;
enum class FirePage { Primary, Alternate, Magazine };
FirePage firePage=FirePage::Primary;
wi::gui::Button instantHit,primaryTab, altTab, magazineTab, enableAlt, togglePartial, barrelOptions, triggerToggle;
wi::gui::Label fireHint, numberLabels[4], socketCaption;
wi::gui::TextInputField shotNumbers[4];
bool barrelsOpen=false,slidingRelease=false;
std::string altKey;
bool editingAlt() const {return firePage==FirePage::Alternate;}
std::string shotClip(bool aimed=false) const {
    if(mapClips)return assembledActions.value(aimed?"AimAttack":"Attack",std::string{});
    return aimed?"ADS Fire":"Fire";
}
json& activeDraft() {return editingAlt()?altDraft:firingDraft;}
std::string linkedItem,linkedHash,linkedPresentationHash;
fs::path linkedSetup;
wi::gui::Button firingButton,saveExisting,exportCopy,shotPreview,makeProjectile,createProjectile,cancelProjectile;
wi::gui::ComboBox firingMode,projectileList,firstBarrel,otherBarrel,barrelPolicy,newPreset;
wi::gui::TextInputField newName;
wi::gui::Slider fireTime;
wi::gui::Label fireCaption;
bool firingOpen=false,newProjectile=false,scheduledShot=false;
unsigned alternatingBarrel=0;
bridge::ProjectMetadata firingProject;
std::vector<bridge::ProjectileAssetDocument> projectileLibrary;
bridge::ProjectileSimulation shotSimulation;
std::vector<std::pair<XMFLOAT3,XMFLOAT3>> shotLines;
std::vector<std::string> previewBarrels;
std::map<uint64_t,Entity> shotObjects;
std::map<std::string,std::shared_ptr<Scene>> previewModels;
#include "ShotSetup.h"
void clearShotObjects(){
    for(auto& visual:shotObjects)arms.Entity_Remove(visual.second);
    shotObjects.clear();shotSimulation.Reset();shotLines.clear();previewBarrels.clear();scheduledShot=false;
}
void spawnShotObject(uint64_t id,const bridge::ProjectileAssetDocument& asset){
    auto root=arms.Entity_CreateTransform("Shot preview");shotObjects.emplace(id,root);
    if(!asset.meshAssetId.empty()){
        auto& mesh=previewModels[asset.meshAssetId];
        if(!mesh){
            auto placed=bridge::ReusableAssetService().PrepareModelAssetPlacement({projectRoot.u8string(),firingProject.projectId,asset.meshAssetId});
            if(placed.IsReady()){mesh=std::make_shared<Scene>();mesh->Merge(*placed.PeekMutableScene());}
        }
        if(mesh){auto node=arms.Instantiate(*mesh,true);arms.Component_Attach(node,root,true);}
    }
    for(auto& layer:asset.flightEffects){
        auto emitter=bridge::CreateProjectileEffectEmitter(arms,layer,{layer.offset[0],layer.offset[1],layer.offset[2]});
        if(emitter)arms.Component_Attach(emitter,root,true);
    }
}
void positionShotObjects(){
    std::set<uint64_t> live;
    for(auto& shot:shotSimulation.Records()){
        live.insert(shot.id);auto it=shotObjects.find(shot.id);if(it==shotObjects.end())continue;
        for(auto& d:projectileLibrary)if(d.assetId==shot.launch.source.sourceAssetId){
            auto t=arms.transforms.GetComponent(it->second);t->ClearTransform();t->MatrixTransform(bridge::ProjectileVisualPose(d,shot.launch.velocity,shot.launch.position,shot.grenadeAngle));t->UpdateTransform();break;
        }
    }
    for(auto it=shotObjects.begin();it!=shotObjects.end();){if(live.count(it->first)){++it;continue;}arms.Entity_Remove(it->second);it=shotObjects.erase(it);}
}

float trailTime=0;
std::optional<FireBinding> originalFiring,originalAlt;
bool altEnabled() const {
    return altDraft.is_object()?altDraft.value("enabled",true):originalAlt.has_value();
}
void resetFiring(){
    clearShotObjects();
    originalFiring.reset();originalAlt.reset();
    firingDraft=altDraft=nullptr;magazine={};magazineEdited=false;
    placingPoint=shotDetails=firingOpen=newProjectile=barrelsOpen=false;firePage=FirePage::Primary;
    alternatingBarrel=0;
}
void saveExistingWeapon();
void exportWeaponCopy();
void updateLibraryWeapon();
std::string equipmentForSetup(const fs::path& path){
    auto folder=projectRoot/"Content/Player/Loadouts";
    if(path.empty()||!fs::is_directory(folder))return {};
    for(auto& f:fs::directory_iterator(folder))if(f.path().extension()==".slots")
        for(auto& slot:bridge::ReadWeaponSlots(projectRoot,f.path().stem().u8string())){
            std::error_code ec;if(!slot.setup.empty()&&fs::equivalent(path,projectRoot/fs::u8path(slot.setup),ec))return slot.equipment;
        }
    return {};
}
void resolveFiringProject(){
    std::string error;firingProject={};
    for(auto& f:fs::directory_iterator(projectRoot))if(f.path().extension()==".renegade"&&bridge::ProjectService().InspectProject(f.path().u8string(),firingProject,error))return;
    throw std::runtime_error("Open a project before editing firing.");
}
void linkEquipment(const fs::path& path){
    linkedItem=equipmentForSetup(path);linkedSetup=linkedItem.empty()?fs::path{}:path;
    linkedHash.clear();linkedPresentationHash.clear();originalFiring.reset();originalAlt.reset();if(linkedItem.empty())return;
    resolveFiringProject();bridge::AssetRegistry reg;std::string error;
    if(!bridge::ReadAssetRegistry(projectRoot.u8string(),firingProject.projectId,reg,error))throw std::runtime_error(error);
    for(auto& rec:reg.records)if(rec.assetId==linkedItem)linkedHash=rec.contentHash;
    bridge::EquipmentAssetDocument source;
    if(!bridge::LoadEquipmentAsset(projectRoot.u8string(),firingProject.projectId,linkedItem,source,error))throw std::runtime_error(error);
    for(auto& rec:reg.records)if(rec.assetId==source.equipment.presentationAssetId)linkedPresentationHash=rec.contentHash;
    for(const auto& v:source.equipment.projectiles){
        if(v.action==bridge::EquipmentAction::PrimaryUse)originalFiring=v;
        if(v.action==bridge::EquipmentAction::AlternateUse)originalAlt=v;
    }
    bridge::FirstPersonAssemblySettings assembly;
    if(!source.equipment.presentationAssetId.empty()){
        if(!bridge::FirstPersonAssemblyService().ReadSettings(projectRoot.u8string(),firingProject.projectId,
            source.equipment.presentationAssetId,assembly,error))throw std::runtime_error(error);
        magazine=assembly.firearm;
    }
    magazineEdited=false;
}
FireBinding bindingFor(bool alt) const {
    const auto& original=alt?originalAlt:originalFiring;
    const auto& draft=alt?altDraft:firingDraft;
    FireBinding b=original.value_or(FireBinding{});
    b.action=alt?bridge::EquipmentAction::AlternateUse:bridge::EquipmentAction::PrimaryUse;
    if(!original)b.fireMode=bridge::EquipmentFireMode::Hitscan;
    if(draft.is_object()){
        b.fireMode=static_cast<bridge::EquipmentFireMode>(draft.value("mode",int(b.fireMode)));
        b.projectileAssetId=draft.value("projectile",b.projectileAssetId);
        b.launchSocketName=draft.value("socket",b.launchSocketName);
        b.socketPolicy=draft.value("policy",b.socketPolicy);
        b.secondSocketName=draft.value("second",b.secondSocketName);
        b.hitscanDamage=draft.value("damage",b.hitscanDamage);
        b.hitscanRangeMetres=draft.value("range",b.hitscanRangeMetres);
    }
    if(!original && !draft.contains("socket") && b.launchSocketName.empty()&&!spawnPoints.empty())b.launchSocketName=spawnPoints.front().name;
    if(!original){
        auto it=flashTimes.find(b.launchSocketName);
        if(it!=flashTimes.end()&&it->second.count("Fire"))b.releaseSeconds=it->second.at("Fire");
    }
    if(draft.contains("time"))b.releaseSeconds=draft.at("time").get<float>();
    if(!b.socketPolicy)b.secondSocketName.clear();
    return b;
}
FireBinding firingBinding() const {return bindingFor(editingAlt());}
void applyFiring(bridge::EquipmentDefinition& item)const{
    if(melee){item.projectiles.clear();return;}
    auto present=[&](const auto& n){return std::any_of(spawnPoints.begin(),spawnPoints.end(),[&](const auto& s){return s.name==n;});};
    for(bool alt:{false,true}){
        if((alt?altDraft:firingDraft).is_null())continue;
        const auto binding=bindingFor(alt);
        auto it=std::find_if(item.projectiles.begin(),item.projectiles.end(),
            [&](const auto& v){return v.action==binding.action;});
        if(alt&&!altEnabled()){
            if(it!=item.projectiles.end())item.projectiles.erase(it);
            continue;
        }
        if(binding.fireMode==bridge::EquipmentFireMode::Projectile&&binding.projectileAssetId.empty())
            throw std::runtime_error(alt?"Choose an alt fire projectile.":"Choose a primary projectile.");
        if((!binding.launchSocketName.empty()&&!present(binding.launchSocketName))||
           (binding.socketPolicy&&(!present(binding.secondSocketName)||binding.secondSocketName==binding.launchSocketName)))
            throw std::runtime_error("Choose a muzzle for each barrel under Firing.");
        if(it==item.projectiles.end())item.projectiles.push_back(binding);else *it=binding;
    }
    if(!item.actions.empty()&&!altDraft.is_null())ensureAltFireAction(item);
}
void changeFirePage(FirePage page){
    if(firingOpen){pauseForFit();clearFlashPlayback();}
    shotDetails=newProjectile=barrelsOpen=false;firePage=page;alternatingBarrel=0;syncFiring();
    if(page==FirePage::Magazine)
        status.SetText("Press Enter to apply a value. Save changes to update the shared magazine.");
    else if(editingAlt() && !altEnabled())
        status.SetText("Enable alt fire to add another shot. Aiming keeps its own control.");
    else status.SetText("Place or move a firepoint, choose effects and a projectile, then click Test shot.");
}
void syncFiring(){
    // Cancel pending releases before replacing a binding or switching barrels.
    clearShotObjects();
    auto b=firingBinding();
    shotNumbers[0].SetValue(b.hitscanDamage);
    shotNumbers[1].SetValue(b.hitscanRangeMetres);
    shotNumbers[2].SetValue(magazine.capacity);
    shotNumbers[3].SetValue(magazine.minimumShotInterval);
    firingMode.ClearItems();firingMode.AddItem("Travelling projectile");firingMode.AddItem("Instant hit (hitscan)");if(int(b.fireMode)>1)firingMode.AddItem(b.fireMode==bridge::EquipmentFireMode::Storm?"Storm (advanced)":"Channel (advanced)");if(!editingAlt()&&!originalFiring&&firingDraft.is_null()){
        firingMode.AddItem("Choose shot type...");
        firingMode.SetSelectedWithoutCallback(firingMode.GetItemCount()-1);
    }else firingMode.SetSelectedWithoutCallback(std::min(2,int(b.fireMode)));
    projectileList.ClearItems();projectileList.AddItem("Choose projectile...");int pick=0;
    for(auto& p:projectileLibrary){projectileList.AddItem(p.name);if(p.assetId==b.projectileAssetId)pick=projectileList.GetItemCount()-1;}
    projectileList.SetSelectedWithoutCallback(pick);
    firstBarrel.ClearItems();otherBarrel.ClearItems();int first=-1,second=-1;
    for(size_t i=0;i<spawnPoints.size();++i){auto& n=spawnPoints[i].name;firstBarrel.AddItem(muzzleLabel(n));otherBarrel.AddItem(muzzleLabel(n));if(n==b.launchSocketName)first=int(i);if(n==b.secondSocketName)second=int(i);}
    firstBarrel.AddItem("Player camera");
    if(!shotDetails && spawnPoints.size()<16)firstBarrel.AddItem("Add firepoint...");
    if(first<0){
        first=int(spawnPoints.size());
        if(!b.launchSocketName.empty()){firstBarrel.AddItem("Choose a firepoint...");first=firstBarrel.GetItemCount()-1;}
    }
    firstBarrel.SetSelectedWithoutCallback(first);otherBarrel.SetSelectedWithoutCallback(second);barrelPolicy.SetSelectedWithoutCallback(b.socketPolicy);
    float length=.5f;for(size_t i=0;i<arms.animations.GetCount();++i){auto n=arms.names.GetComponent(arms.animations.GetEntity(i));if(n&&n->name==shotClip())length=arms.animations[i].end-arms.animations[i].start;}
    fireTime.SetRange(0,std::max(.001f,length-.001f));fireTime.SetValue(b.releaseSeconds);
    syncQuickShot();
}
void openFiring(){
    try{
        if(firingOpen){clearShotObjects();firingOpen=false;return;}
        resolveFiringProject();std::string error;projectileLibrary=bridge::ListProjectileAssets(projectRoot.u8string(),firingProject.projectId,error);
        if(!error.empty())throw std::runtime_error(error);
        if(editing)setMode(false);
        selectWeapon(false);surfaceOpen=false;flashPanel=casingPanel=cleanAdvancedOpen=false;
        auto map=bridge::MakeDefaultGameplayInputMap();
        if(!bridge::ReadGameplayInputMap(projectRoot.u8string(),map,error))
            map=bridge::MakeDefaultGameplayInputMap();
        for(const auto& binding:map.bindings)if(binding.action==bridge::GameplayAction::AltFire)
            altKey=!binding.keyboard.empty()?binding.keyboard:!binding.mouse.empty()?binding.mouse:binding.gamepad;
        firingOpen=true;pauseForFit();changeFirePage(FirePage::Primary);
    }catch(const std::exception& ex){status.SetText(ex.what());}
}
void startShotPreview(){
    if(placingPoint)return;
    auto b=firingBinding();
    if(!editingAlt()&&!originalFiring&&firingDraft.is_null()){status.SetText("Choose instant hit or a projectile before testing.");return;}
    if(!b.launchSocketName.empty() && pointIndex(b.launchSocketName)<0){status.SetText("Place a firepoint or choose Player camera.");return;}
    if(b.socketPolicy && (pointIndex(b.secondSocketName)<0 || b.secondSocketName==b.launchSocketName)){
        status.SetText("Choose two different firepoints in Advanced, or use a single barrel.");return;
    }
    if(b.fireMode==bridge::EquipmentFireMode::Projectile && !b.projectileAssetId.empty() &&
       std::none_of(projectileLibrary.begin(),projectileLibrary.end(),[&](auto& p){return p.assetId==b.projectileAssetId;})){
        status.SetText("The projectile is missing. Choose another projectile.");return;
    }
    if(b.fireMode==bridge::EquipmentFireMode::Projectile&&b.projectileAssetId.empty()){status.SetText("Choose a projectile first.");return;}
    if(b.launchSocketName.empty())status.SetText("This shot uses the player camera. Place a firepoint to preview the path.");
    else status.SetText(editingAlt()?"Previewing alt fire.":"Previewing primary fire.");
    clearShotObjects();
    const auto aimed=shotClip(true);
    const auto wanted=!aimed.empty()&&currentClip()==aimed?aimed:shotClip();
    for(size_t i=0;i<arms.animations.GetCount();++i){
        auto n=arms.names.GetComponent(arms.animations.GetEntity(i));if(!n||n->name!=wanted)continue;
        if(b.releaseSeconds>=arms.animations[i].end-arms.animations[i].start){
            status.SetText("The shot release is outside the animation. Set an earlier release in Advanced.");return;
        }
        selectClip(int(i));arms.animations[i].SetLooped(false);scheduledShot=true;trailTime=.35f;
        previewBarrels={b.launchSocketName};
        if(b.socketPolicy==1 && alternatingBarrel%2)previewBarrels[0]=b.secondSocketName;
        if(b.socketPolicy==2)previewBarrels.push_back(b.secondSocketName);
        return;
    }
    status.SetText("Assign a Fire animation to preview the shot.");
}
void updateShotPreview(float dt){
    if(!firingOpen || newProjectile || firePage==FirePage::Magazine || (editingAlt()&&!altEnabled())){
        if(scheduledShot || !shotObjects.empty() || !shotLines.empty() || !shotSimulation.Records().empty())clearShotObjects();
        return;
    }
    auto& a=arms.animations[anim];
    if(!a.IsPlaying() && play.GetText()=="Pause")play.SetText("Play");
    if(!scheduledShot && shotLines.empty() && shotObjects.empty() && shotSimulation.Records().empty())return;
    auto binding=firingBinding();
    if(scheduledShot&&a.timer-a.start+.0001f>=binding.releaseSeconds){
        scheduledShot=false;
        if(binding.socketPolicy==1)++alternatingBarrel;
        for(auto& name:previewBarrels)for(auto& socket:spawnPoints)if(socket.name==name){
            XMFLOAT3 p,d;if(!mountedSocketPose(socket,p,d))continue;trailTime=.35f;
            if(binding.fireMode==bridge::EquipmentFireMode::Hitscan)shotLines.push_back({p,{p.x+d.x*binding.hitscanRangeMetres,p.y+d.y*binding.hitscanRangeMetres,p.z+d.z*binding.hitscanRangeMetres}});
            else for(auto& asset:projectileLibrary)if(asset.assetId==binding.projectileAssetId){
                bridge::ProjectileLaunch l;l.definition=bridge::ProjectileSimulationDefinition(asset);l.source={"preview",asset.assetId,"editor"};l.position={p.x,p.y,p.z};auto v=asset.speedMetresPerSecond;l.velocity={v*d.x,v*d.y,v*d.z};
                uint64_t id;std::string error;if(shotSimulation.Launch(l,id,error))spawnShotObject(id,asset);else status.SetText(error);
            }
        }
    }
    std::vector<bridge::ProjectileImpact> hits;std::string error;
    if(!shotSimulation.Records().empty())shotSimulation.Update(std::clamp(dt,0.f,1.f),[this](const auto&,const auto& from,const auto& to){if(shotLines.size()<500)shotLines.push_back({{from.x,from.y,from.z},{to.x,to.y,to.z}});return bridge::ProjectileQueryResult{};},hits,error);
    positionShotObjects();
    if((trailTime-=dt)<=0){shotLines.clear();return;}
    for(auto& segment:shotLines){wi::renderer::RenderableLine l;l.start=segment.first;l.end=segment.second;l.color_start=l.color_end={1,.7f,.15f,1};wi::renderer::DrawLine(l);}
}
void createFiring(){
    createShotSetup();
    cleanButton(firingButton,"Firing & effects","Place a firepoint (PSP), choose a muzzle flash, sound and projectile and test them together.",[this]{openFiring();});
    cleanButton(saveExisting,"Save changes","Update this library weapon wherever it is equipped.",[this]{saveExistingWeapon();});
    cleanButton(exportCopy,"Export prefab...","Write a portable copy of this weapon for another project.",[this]{exportWeaponCopy();});
    auto combo=[this](auto& c,const char* name){c.Create(name);c.SetText("");c.SetTooltip(name);GetGUI().AddWidget(&c);};
    cleanButton(instantHit,"Use instant hit","Give this firearm a basic shot. Damage, range and timing remain editable.",[this]{
        rememberMarkers();firingDraft={{"mode",int(bridge::EquipmentFireMode::Hitscan)}};
        syncFiring();
    });
    cleanButton(primaryTab,"Primary","Edit the primary trigger.",[this]{changeFirePage(FirePage::Primary);});
    cleanButton(altTab,"Alt fire","Set up a second shot without replacing aim.",[this]{changeFirePage(FirePage::Alternate);});
    cleanButton(magazineTab,"Magazine","Settings shared by both shots.",[this]{changeFirePage(FirePage::Magazine);});
    cleanButton(enableAlt,"Enable alt fire","Toggle the secondary shot. Aim stays separate.",[this]{
        const bool enable=!altEnabled();
        rememberMarkers();altDraft["enabled"]=enable;
        changeFirePage(FirePage::Alternate);
    });
    cleanButton(togglePartial,"Partial reload","Allow reloading before the magazine is empty.",[this]{
        rememberMarkers();magazine.allowPartialReload=!magazine.allowPartialReload;magazineEdited=true;
    });
    cleanButton(triggerToggle,"Trigger","Choose one shot per press or repeat while held.",[this]{
        rememberMarkers();automaticFire=!automaticFire;
    });
    cleanButton(barrelOptions,"Barrels","Choose a muzzle and how to fire a pair.",[this]{barrelsOpen=!barrelsOpen;});
    cleanLabel(fireHint,"");cleanLabel(socketCaption,"");
    fireHint.SetTooltip("The project binding for alt_fire is in Content/Data/GameplayInput.renegade-input.");
    const char* captions[]={"Damage","Range (m)","Capacity","Min. interval (s)"};
    const char* tips[]={"Damage per hit, from 0 to 100000.","Maximum hitscan distance, 0.1 to 5000 metres.",
        "Whole rounds per magazine, 1 to 1000.","Minimum delay, 0 to 60 seconds. The firing clip may take longer."};
    for(int i=0;i<4;++i){
        cleanLabel(numberLabels[i],captions[i]);
        auto& field=shotNumbers[i];field.Create(captions[i]);field.SetTooltip(tips[i]);
        field.OnInputAccepted([this,i](auto& ev){
            char* end=nullptr;
            const float v=std::strtof(ev.sValue.c_str(),&end);
            const float lo[]={0,.1f,1,0},hi[]={100000,5000,1000,60};
            if(!end||end==ev.sValue.c_str()||*end!='\0'||!std::isfinite(v)||v<lo[i]||v>hi[i]||(i==2&&v!=std::floor(v))){
                status.SetText("Check the value and units. Hover the field for its limits.");syncFiring();return;
            }
            rememberMarkers();if(i==0)activeDraft()["damage"]=v;
            if(i==1)activeDraft()["range"]=v;
            if(i==2)magazine.capacity=int(v);
            if(i==3)magazine.minimumShotInterval=v;
            if(i>=2)magazineEdited=true;
            syncFiring();
            status.SetText(linkedItem.empty()?"Setting updated. Save the weapon to keep it.":"Setting updated. Choose Save changes to update the weapon.");
        });
        GetGUI().AddWidget(&field);
    }
    combo(firingMode,"Fire mode");for(auto n:{"Travelling projectile","Hitscan","Channel","Storm"})firingMode.AddItem(n);
    firingMode.OnSelect([this](auto& ev){if(ev.iValue<0 || ev.iValue>1){if(!originalFiring||editingAlt())return;syncFiring();status.SetText("Use Weapon Firing in Starting Equipment for advanced abilities.");return;}rememberMarkers();activeDraft()["mode"]=ev.iValue;if(ev.iValue==1)activeDraft()["projectile"]="";syncFiring();});
    combo(projectileList,"Projectile");projectileList.OnSelect([this](auto& ev){if(ev.iValue<=0)return;rememberMarkers();activeDraft()["mode"]=0;activeDraft()["projectile"]=projectileLibrary.at(ev.iValue-1).assetId;syncFiring();});
    combo(firstBarrel,"Firepoint for this shot");combo(otherBarrel,"Second spawn point");combo(barrelPolicy,"Barrel firing order");
    for(auto n:{"Single barrel","Alternate barrels","Both barrels together"})barrelPolicy.AddItem(n);
    firstBarrel.OnSelect([this](auto& ev){
        const auto index=size_t(ev.iValue);
        if(!shotDetails && index==spawnPoints.size()+1 && spawnPoints.size()<16){
            beginPlacement(true);return;
        }
        if(index>spawnPoints.size())return;
        rememberMarkers();
        if(!shotDetails)defaultFlashRouting();
        if(index<spawnPoints.size() && firingBinding().socketPolicy && spawnPoints[index].name==firingBinding().secondSocketName){
            activeDraft()["second"]=firingBinding().launchSocketName;
        }
        if(index==spawnPoints.size()){
            activeDraft()["socket"]="";
            activeDraft()["policy"]=0;
            activeDraft()["second"]="";
        }else activeDraft()["socket"]=spawnPoints[index].name;
        syncFiring();
    });
    otherBarrel.OnSelect([this](auto& ev){if(size_t(ev.iValue)>=spawnPoints.size())return;rememberMarkers();activeDraft()["second"]=spawnPoints.at(ev.iValue).name;syncFiring();});
    barrelPolicy.OnSelect([this](auto& ev){rememberMarkers();activeDraft()["policy"]=ev.iValue;if(ev.iValue&&firingBinding().secondSocketName.empty())for(auto& s:spawnPoints)if(s.name!=firingBinding().launchSocketName){activeDraft()["second"]=s.name;break;}syncFiring();});
    fireTime.Create(0,1,0,1000,"Fire time (seconds)");fireTime.SetText("");fireTime.SetTooltip("Drag to set the release frame. The flash and sound keep their own timing.");
    fireTime.OnSlide([this](auto& ev){if(!slidingRelease){rememberMarkers();slidingRelease=true;}activeDraft()["time"]=ev.fValue;for(size_t i=0;i<arms.animations.GetCount();++i){auto n=arms.names.GetComponent(arms.animations.GetEntity(i));if(n&&n->name==shotClip()){if(anim!=int(i))selectClip(int(i));pauseForFit();auto& a=arms.animations[i];a.timer=a.start+ev.fValue;a.last_update_time=-1;break;}}});GetGUI().AddWidget(&fireTime);
    cleanLabel(fireCaption,"Fire time (seconds)");
    cleanButton(shotPreview,"Test shot","Play the firing clip, its effects and the projectile path.",[this]{startShotPreview();});
    cleanButton(makeProjectile,"New projectile...","Create a reusable projectile in this project.",[this]{clearShotObjects();newProjectile=true;newName.SetValue("New projectile");});
    combo(newPreset,"Projectile preset");for(int i=0;i<5;++i)newPreset.AddItem(bridge::ProjectilePresetName(static_cast<bridge::ProjectilePreset>(i)));
    newName.Create("Projectile name");GetGUI().AddWidget(&newName);
    cleanButton(cancelProjectile,"Cancel","Return to firing.",[this]{newProjectile=false;});
    cleanButton(createProjectile,"Create and select","Save to Content/Projectiles and bind to this weapon.",[this]{
        auto d=bridge::MakeProjectilePreset(static_cast<bridge::ProjectilePreset>(std::max(0,newPreset.GetSelected())));d.name=newName.GetValue();
        auto result=bridge::SaveProjectileAsset(projectRoot.u8string(),firingProject.projectId,d);if(!result.succeeded){status.SetText(result.error);return;}
        rememberMarkers();projectileLibrary.push_back(result.document);activeDraft()["projectile"]=result.document.assetId;activeDraft()["mode"]=0;newProjectile=false;syncFiring();
    });
}
void layoutFiring(float x,float span,float tx,float tw,float timelineY){
    if(!wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))slidingRelease=false;
    for(auto w:std::initializer_list<wi::gui::Widget*>{&instantHit,&firingButton,&saveExisting,&exportCopy,&firingMode,&firstBarrel,&otherBarrel,&barrelPolicy,&fireTime,&fireCaption,&shotPreview,&projectileList,&newName,&newPreset,&makeProjectile,&createProjectile,&cancelProjectile,&primaryTab,&altTab,&magazineTab,&enableAlt,&togglePartial,&triggerToggle,&barrelOptions,&fireHint,&socketCaption})
        cleanSetVisible(*w,false);
    for(auto& field:shotNumbers)cleanSetVisible(field,false);
    for(auto& label:numberLabels)cleanSetVisible(label,false);
    for(auto w:std::initializer_list<wi::gui::Widget*>{&routeFlash,&placePoint,&chooseShotAudio,&clearShotAudio,&editShotDetails,&quickFlash,&quickProjectile,&shotNote,&moreEffects})
        cleanSetVisible(*w,false);
    for(auto& label:shotLabels)cleanSetVisible(label,false);
    if(!assembled&&(!instance||!hand))return;
    if(editing&&!placingPoint){
        if(!character&&!melee&&!surfaceOpen&&!cleanAdvancedOpen)cleanPlace(firingButton,x,409,span,32);
        return;
    }
    cleanPlace(firingButton,12,512,cleanLeft()-24,32);
    firingButton.font.params.size=15;
    if(!linkedItem.empty()){
        cleanPlace(saveExisting,12,678,cleanLeft()-24,32);
        cleanPlace(exportCopy,12,715,cleanLeft()-24,32);
        publishWeapon.SetText("Save as new weapon...");
    }else publishWeapon.SetText("Save to library...");
    if(!firingOpen||melee||surfaceOpen||flashPanel||casingPanel)return;
    styleControl(firingButton,true);
    for(auto& entry:cleanVisibility)
        if(entry.second&&entry.first->GetPos().x>=x-1&&entry.first!=&fullIKButton)entry.second=false;
    for(auto& event:cleanEvents)cleanSetVisible(event,false);
    cleanPlace(cleanInspector,x,84,span,34);
    cleanInspector.SetText(newProjectile?"New projectile":firePage==FirePage::Magazine?"Magazine":shotDetails?"Advanced firing":"Shot setup");
    if(newProjectile){
        cleanPlace(cleanDescription,x,126,span,42);cleanDescription.SetText("Choose a preset and give it a name.");
        cleanPlace(newPreset,x,182,span,32);cleanPlace(newName,x,222,span,32);
        cleanPlace(createProjectile,x,270,span,32);cleanPlace(cancelProjectile,x,310,span,32);return;
    }
    const float third=(span-12)/3.f;
    auto tab=[&](auto& widget,FirePage page,int i){
        cleanPlace(widget,x+i*(third+6),130,third,31);
        widget.font.params.size=13;
        styleControl(widget,firePage==page);
    };
    tab(primaryTab,FirePage::Primary,0);
    tab(altTab,FirePage::Alternate,1);
    tab(magazineTab,FirePage::Magazine,2);
    const bool alt=editingAlt(), ammo=firePage==FirePage::Magazine;
    const auto b=firingBinding();
    editShotDetails.SetText(shotDetails?"Back to shot setup":"Advanced...");
    if(!ammo&&!shotDetails&&(!alt||altEnabled())){
        float top=170;
        if(alt){
            enableAlt.SetText("Alt fire   /   On   ("+altKey+")");
            cleanPlace(enableAlt,x,top,span,28);styleControl(enableAlt,true);top+=34;
        }
        layoutQuickShot(x,span,top);
        return;
    }
    const auto hint=ammo?std::string("Both shots use this magazine.\nEach trigger uses one round."):
        alt?(altEnabled()?"Press "+altKey+" for a single shot.\nUses the same magazine.":
            "Optional second shot  /  "+altKey+"\nKeeps aiming separate.") :
        std::to_string(magazine.capacity)+" rounds per magazine"+
            (altEnabled()?"\nAlt fire enabled  /  "+altKey:"\nAlt fire is off.");
    cleanPlace(fireHint,x,172,span,48);fireHint.SetText(hint);
    fireHint.font.params.size=14;
    fireHint.font.params.color=theme::Text;
    float y=232;
    auto row=[&](auto& w){cleanPlace(w,x,y,span,30);y+=37;};
    auto number=[&](int i){
        cleanPlace(numberLabels[i],x,y,span*.56f,30);
        cleanPlace(shotNumbers[i],x+span*.59f,y,span*.41f,30);y+=37;
    };
    if(ammo){
        number(2);number(3);
        togglePartial.SetText(magazine.allowPartialReload?"Partial reload   /   On":"Partial reload   /   Off");
        row(togglePartial);styleControl(togglePartial,magazine.allowPartialReload);
        cleanPlace(cleanDescription,x,y+8,span,60);
        cleanDescription.SetText("Minimum interval limits fire rate.\nLonger animations can slow it down.");
        cleanDescription.font.params.size=13;
        return;
    }
    if(shotDetails){
        cleanSetVisible(fireHint,false);
        y=171;
        row(editShotDetails);
    }
    if(alt){
        enableAlt.SetText(altEnabled()?"Alt fire   /   On":"Enable alt fire");
        row(enableAlt);styleControl(enableAlt,altEnabled());
        if(!altEnabled())return;
    }else{
        triggerToggle.SetText(automaticFire?"Trigger   /   Automatic":"Trigger   /   Single shot");
        row(triggerToggle);
    }
    row(firingMode);
    if(!alt&&!originalFiring&&firingDraft.is_null()){
        row(instantHit);styleControl(instantHit,true);
        cleanPlace(socketCaption,x,y,span,50);
        socketCaption.SetText("Select Instant hit for a direct shot\nor choose a travelling projectile.");
        socketCaption.font.params.size=13;
        return;
    }
    if(b.fireMode==bridge::EquipmentFireMode::Projectile){row(projectileList);row(makeProjectile);}
    else if(b.fireMode==bridge::EquipmentFireMode::Hitscan){number(0);number(1);}
    if(spawnPoints.empty()){
        socketCaption.SetText("Launch from player camera");
        socketCaption.font.params.size=13;
        row(socketCaption);
    }else{
        barrelOptions.SetText(barrelsOpen?"Hide barrel settings":"Barrel   /   "+(b.launchSocketName.empty()?std::string("Camera"):muzzleLabel(b.launchSocketName)));
        row(barrelOptions);
        if(barrelsOpen){
            row(firstBarrel);
            if(!b.launchSocketName.empty()&&(spawnPoints.size()>1||b.socketPolicy)){row(barrelPolicy);if(b.socketPolicy)row(otherBarrel);}
        }
    }
    routeFlash.SetText(onlyFiredBarrels.value_or(false)?"Flash   /   Fired barrels only":"Flash   /   All animation cues");
    row(routeFlash);
    if(!weaponGuide.Active())row(moreEffects);
    y+=6;row(shotPreview);styleControl(shotPreview,true);
    cleanPlace(fireCaption,tx,timelineY+108,142,28);
    fireCaption.SetText(alt?"Alt release (s)":"Shot release (s)");
    cleanPlace(fireTime,tx+150,timelineY+108,tw-232,28);
}
