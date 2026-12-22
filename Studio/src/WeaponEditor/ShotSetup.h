// The quick controls edit the same bindings, sockets and cues as the detailed tools.
// Only the viewport changes during placement. Restore its fitted camera afterwards.
wi::gui::Button routeFlash,placePoint, editShotDetails, chooseShotAudio, clearShotAudio, moreEffects;
wi::gui::ComboBox quickFlash, quickProjectile;
wi::gui::Label shotLabels[4], shotNote;
bool shotDetails=false, placingPoint=false;
struct ShotView { XMFLOAT3 center; float distance,yaw,pitch; bool first; } shotView{};
int pointIndex(const std::string& name) const {
    for(size_t i=0;i<spawnPoints.size();++i)if(spawnPoints[i].name==name)return int(i);
    return -1;
}
bool aimedShot() const {
    auto aimed=shotClip(true);
    return !aimed.empty() && aimed!=shotClip() && currentClip()==aimed;
}
std::string effectClip() const {
    auto clip=shotClip(aimedShot());
    return clip.empty()?(aimedShot()?"ADS Fire":"Fire"):clip;
}
std::string soundClip() const {
    auto clip=effectClip();
    if(audioCues.count(clip))return clip;
    const std::string role=aimedShot()?"AimAttack":"Attack";
    if(audioCues.count(role))return role;
    return aimedShot()?"ADS Fire":"Fire";
}
bool timedSound() const {
    auto cues=audioCues.find(soundClip());
    return cues!=audioCues.end()&&!cues->second.empty();
}
bool hasFlash(const std::string& socket) const {
    auto cues=flashTimes.find(socket);
    return cues!=flashTimes.end() && (cues->second.count(effectClip()) ||
        (mapClips && cues->second.count(aimedShot()?"ADS Fire":"Fire")));
}
void syncQuickEffects(){
    const auto b=firingBinding();
    const bool active=hasFlash(b.launchSocketName);
    quickFlash.ClearItems();
    quickFlash.AddItem("No flash");
    for(auto name:{"Narrow flash","Broad flash","Star flash","Import PNG..."})quickFlash.AddItem(name);
    if(!usesStockFlash())quickFlash.AddItem("Custom PNG");
    quickFlash.SetSelectedWithoutCallback(active?(usesStockFlash()?1+flashStyle:5):0);
    quickFlash.SetTooltip(flashTexture.empty()?"Enable the flash on this firepoint. The style is shared by the weapon.":flashTexture);
}
void syncQuickShot(){
    auto b=firingBinding();
    quickProjectile.ClearItems();
    quickProjectile.AddItem("Instant hit (hitscan)");
    int index=b.fireMode==bridge::EquipmentFireMode::Hitscan?0:-1;
    for(const auto& asset:projectileLibrary){
        quickProjectile.AddItem(asset.name);
        if(b.fireMode==bridge::EquipmentFireMode::Projectile && b.projectileAssetId==asset.assetId)
            index=quickProjectile.GetItemCount()-1;
    }
    if(index<0 || (!editingAlt()&&!originalFiring&&firingDraft.is_null())){
        quickProjectile.AddItem(int(b.fireMode)>1?"Advanced ability":"Choose a shot...");
        index=quickProjectile.GetItemCount()-1;
    }
    quickProjectile.SetSelectedWithoutCallback(index);
    syncQuickEffects();
}
void finishPlacement(bool placed){
    const auto name=placed&&hasSelectedSpawn()?spawnPoints[selectedSpawn].name:std::string{};
    placingPoint=false;
    selectSpawn(-1);
    setMode(false);
    center=shotView.center;distance=shotView.distance;yaw=shotView.yaw;pitch=shotView.pitch;first=shotView.first;
    firingOpen=true;
    if(!name.empty()){
        defaultFlashRouting();
        activeDraft()["socket"]=name;
        status.SetText("Firepoint linked. Choose a flash, sound and projectile, then test the shot.");
    }else status.SetText("Placement cancelled. The previous firepoint is unchanged.");
    syncFiring();
}
void beginPlacement(bool additional=false){
    if(placingPoint){finishPlacement(false);return;}
    const int index=additional?-1:pointIndex(firingBinding().launchSocketName);
    if(index<0 && spawnPoints.size()>=16){status.SetText("Select an existing firepoint. A weapon can have up to 16.");return;}
    pauseForFit();clearShotObjects();
    shotView={center,distance,yaw,pitch,first};
    setMode(true);
    firingOpen=placingPoint=true;
    selectSpawn(index);armMarker(index<0?2:3);
    if(additional){
        int current=pointIndex(firingBinding().launchSocketName);
        firstBarrel.SetSelectedWithoutCallback(current<0?int(spawnPoints.size()):current);
    }
    status.SetText("Click the tip of the barrel. Right-drag to orbit. Esc cancels.");
}
void setQuickFlash(int choice){
    const auto b=firingBinding();
    if(pointIndex(b.launchSocketName)<0 || choice<0 || choice>4){syncQuickEffects();return;}
    std::string texture;
    if(choice==4){
        texture=importEffectFile(choose(false,L"Flash image (*.png)\0*.png\0\0",L"png"),false);
        if(texture.empty()){syncQuickEffects();return;}
    }
    const auto clip=effectClip();
    rememberMarkers();
    defaultFlashRouting();
    auto& cues=flashTimes[b.launchSocketName];
    const std::string alias=aimedShot()?"ADS Fire":"Fire";
    if(choice==0){
        cues.erase(clip);
        if(mapClips)cues.erase(alias);
        if(cues.empty())flashTimes.erase(b.launchSocketName);
        clearFlashPlayback();
    }else{
        // A change of style must never move an authored flash frame.
        if(!hasFlash(b.launchSocketName))cues[mapClips?alias:clip]=b.releaseSeconds;
        resetFlashTexture(texture);
        if(choice!=4)flashStyle=choice-1;
    }
    refreshFlashChoices();syncQuickEffects();
    status.SetText(choice?"Flash enabled. Use Advanced for exact timing and particle effects.":"Flash removed from this firepoint for this shot animation.");
}
void chooseQuickSound(bool clear){
    std::string path;
    if(!clear){
        path=importEffectFile(choose(false,L"Firing audio (*.wav;*.ogg)\0*.wav;*.ogg\0\0",nullptr),true);
        if(path.empty())return;
    }
    rememberMarkers();
    if(timedSound()){
        // Existing clips suppress the default sound. Edit just their first cue.
        auto key=soundClip();
        auto& cues=audioCues.at(key);
        if(clear)cues.erase(cues.begin());else cues.front().second=path;
        if(cues.empty())audioCues.erase(key);
        listedClip.clear();
        status.SetText(clear?"Removed the first timed sound.":"Changed the first timed sound. All cue times are unchanged.");
    }else{
        setShotSound(path);
        status.SetText(clear?"Firing sound cleared.":"Firing sound set. Test shot plays it with the animation.");
    }
}
void createShotSetup(){
    const char* labels[]={"FIREPOINT  (PSP)","MUZZLE FLASH","FIRING SOUND  (SFX)","PROJECTILE"};
    for(int i=0;i<4;++i){cleanLabel(shotLabels[i],labels[i]);shotLabels[i].font.params.size=14;}
    cleanLabel(shotNote,"");shotNote.font.params.size=14;
    cleanButton(routeFlash,"Flash routing","Follow the firing barrels, or play every flash cue on the animation.",[this]{
        rememberMarkers();onlyFiredBarrels=!onlyFiredBarrels.value_or(false);clearFlashPlayback();
    });
    cleanButton(placePoint,"Place firepoint","Click the end of the barrel to set the projectile spawn point (PSP). Moving a shared point moves it for both shots.",[this]{beginPlacement();});
    cleanButton(editShotDetails,"Advanced...","Trigger, damage, range, timing, multiple barrels and effects.",[this]{
        shotDetails=!shotDetails;barrelsOpen=false;syncFiring();
    });
    cleanButton(moreEffects,"Flash, particles & SFX...","Edit individual animation frames, sounds and particle effects.",[this]{
        const auto wanted=effectClip();
        flashIndex=std::max(0,pointIndex(firingBinding().launchSocketName));
        for(size_t i=0;i<arms.animations.GetCount();++i){
            auto name=arms.names.GetComponent(arms.animations.GetEntity(i));
            if(name&&name->name==wanted){selectClip(int(i));break;}
        }
        soundPage=particlePage=false;openFlashPanel();
    });
    cleanButton(chooseShotAudio,"Choose WAV or OGG...","Set the default firing sound shared by both triggers.",[this]{chooseQuickSound(false);});
    cleanButton(clearShotAudio,"Clear","Clear the displayed sound.",[this]{chooseQuickSound(true);});
    auto combo=[this](auto& w,const char* name){
        w.Create(name);w.SetText("");w.SetTooltip(name);w.SetMaxVisibleItemCount(6);GetGUI().AddWidget(&w);
    };
    combo(quickFlash,"Muzzle flash");
    quickFlash.OnSelect([this](auto& ev){setQuickFlash(ev.iValue);});
    combo(quickProjectile,"Select an existing projectile or choose instant hit.");
    quickProjectile.OnSelect([this](auto& ev){
        if(ev.iValue<0 || size_t(ev.iValue)>projectileLibrary.size())return;
        rememberMarkers();
        activeDraft()["mode"]=int(ev.iValue?bridge::EquipmentFireMode::Projectile:bridge::EquipmentFireMode::Hitscan);
        activeDraft()["projectile"]=ev.iValue?projectileLibrary[ev.iValue-1].assetId:std::string{};
        syncFiring();
    });
}
void layoutQuickShot(float x,float span,float y){
    const auto b=firingBinding();
    const bool socket=pointIndex(b.launchSocketName)>=0;
    const bool timed=timedSound();
    const auto sound=timed?audioCues.at(soundClip()).front().second:shotSound;
    const auto room=GetLogicalHeight()-y-38;
    const float h=std::clamp((room-4*23-70)/9.f,24.f,34.f);
    auto row=[&](auto& w){cleanPlace(w,x,y,span,h);y+=h+6;};
    auto title=[&](int i){cleanPlace(shotLabels[i],x,y,span,21);y+=23;};
    title(0);
    if(!spawnPoints.empty())row(firstBarrel);
    placePoint.SetText(placingPoint?"Cancel placement":socket?"Move firepoint":"Place firepoint");
    row(placePoint);styleControl(placePoint,placingPoint||!socket);
    y+=4;title(1);
    quickFlash.SetEnabled(socket&&!placingPoint);
    row(quickFlash);
    y+=4;title(2);
    shotLabels[2].SetText(timed?"SFX  /  FIRST TIMED SOUND":"FIRING SOUND  (SFX)");
    auto label=fs::u8path(sound).filename().u8string();
    if(label.size()>21){
        size_t end=16;
        while(end && (static_cast<unsigned char>(label[end])&0xc0)==0x80)--end;
        label=label.substr(0,end)+"...";
    }
    chooseShotAudio.font.params.size=14;
    chooseShotAudio.SetText(sound.empty()?"Choose WAV or OGG...":label);
    chooseShotAudio.SetTooltip((timed?"Replace only the first cue, keeping its time.":"Shared firing sound for clips without timed cues.")+std::string("\n")+sound);
    if(sound.empty())row(chooseShotAudio);
    else{
        cleanPlace(chooseShotAudio,x,y,span-66,h);cleanPlace(clearShotAudio,x+span-60,y,60,h);y+=h+6;
    }
    y+=4;title(3);row(quickProjectile);row(makeProjectile);
    cleanPlace(shotNote,x,y,span,40);
    shotNote.SetText(placingPoint?"Click the tip of the barrel.\nRight-drag to orbit. Esc cancels.":
        !socket?"Camera launch. Place a firepoint\nto see the flash and shot path.":
        aimedShot()?"Testing the aimed shot.":"Both triggers share the flash style\nand firing sounds.");
    y+=43;
    cleanPlace(shotPreview,x,y,span*.54f,h+3);styleControl(shotPreview,true);
    cleanPlace(editShotDetails,x+span*.54f+6,y,span*.46f-6,h+3);
    shotPreview.SetTooltip(!socket?"Test the animation and sound. Place a firepoint to see a shot path.":"Fire once with the chosen sound, flash and shot path. Use Equip & test to check impacts.");
    for(auto w:std::initializer_list<wi::gui::Widget*>{&firstBarrel,&chooseShotAudio,&clearShotAudio,&quickProjectile,&makeProjectile,&shotPreview,&editShotDetails,&primaryTab,&altTab,&magazineTab,&enableAlt})
        w->SetEnabled(!placingPoint);
}
