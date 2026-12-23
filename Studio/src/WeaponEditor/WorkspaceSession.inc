// Called between frames so Studio never renders or updates two workspaces at once.
static std::unique_ptr<Preview> active;
static wi::RenderPath* previousPath = nullptr;
static bool resume = false;
static fs::path lastProject;
struct WorkspaceSelection {
    fs::path project, model, preset, setup, arms;
    bool assembled=false;
    bool character=false;
    PublishCharacterFit publish;
};
static WorkspaceSelection pending;

bool TakePlayerWeaponRequest(PlayerWeaponRequest& request)
{
    if (playerWeapon.equipmentId.empty()) return false;
    request=std::move(playerWeapon);
    playerWeapon={};
    return true;
}

static fs::path weaponHome()
{
    return fs::u8path(wi::helper::GetExecutablePath()).parent_path()/"Content/WeaponEditor";
}

static std::vector<fs::path> armPresets()
{
    std::vector<fs::path> presets;
    std::error_code ec;
    for(const auto& item:fs::directory_iterator(weaponHome()/"Presets",ec))
        if(fs::is_regular_file(item.path()/"preset.json",ec)) presets.push_back(item.path()/"preset.json");
    std::sort(presets.begin(),presets.end());
    return presets;
}

// Keep each menu ID bound to the same setup even if another weapon is
// published between opening the menu and dispatching the selection.
static std::vector<fs::path> libraryChoices;
static constexpr const char* stockNames[] = {"Knife", "Beretta M9", "SG553"};

std::vector<std::pair<int,std::string>> WorkspaceChoices(const fs::path& project)
{
    const auto stock=weaponHome()/"Stock";
    std::vector<std::pair<int,std::string>> options{
        {8,"Import a weapon model and choose hands"},
        {6,"Import one model with arms already attached"},
        {2,"Open an editable weapon (.weapon)"},
        {5,"Add a shared weapon (.weaponprefab)"}};
    if(active && lastProject==project) options.insert(options.begin(),{3,"Resume last edit"});
    std::error_code ec;
    const auto folder=project/"Content/Player/Weapons";
    std::vector<fs::path> setups;
    for(fs::directory_iterator it(folder,ec),end;!ec && it!=end;it.increment(ec)){
        const auto path=it->path()/"setup.weapon";
        if(fs::is_regular_file(path,ec) && !fs::is_regular_file(it->path()/"stock-equipment.id",ec))
            setups.push_back(path);
        ec.clear();
    }
    std::sort(setups.begin(),setups.end());
    for(const auto& path:setups){
        auto found=std::find(libraryChoices.begin(),libraryChoices.end(),path);
        const auto id=firstLibraryChoice+int(found-libraryChoices.begin());
        if(found==libraryChoices.end())libraryChoices.push_back(path);
        options.emplace_back(id,"Project   /   "+path.parent_path().filename().u8string());
    }
    for(int i=0;i<int(std::size(stockNames));++i)
        if(fs::is_regular_file(stock/(std::string(stockNames[i])+".weaponprefab")))
            options.emplace_back(20+i,std::string("Open ready-made ")+stockNames[i]);
    options.emplace_back(4,"Start with my own animated arms");
    options.emplace_back(1,"Place markers only");
    options.emplace_back(7,"Create a map pickup from a library weapon");
    if(fs::is_regular_file(stock/"Rifle Soldier/Soldier.rcharprefab"))
        options.emplace_back(23,"Add SG553 rifle soldier");
    int index=100;
    for(const auto& preset:armPresets()) options.emplace_back(index++,preset.parent_path().filename().u8string());
    return options;
}

std::string AdoptStockPickup(const fs::path& project,const fs::path& stock,const fs::path& file,std::string& relative)
{
    if (file==stock/"Rifle Soldier/Soldier.rcharprefab")
    {
        installStockSoldier(project,stock);
        relative="Content/Prefabs/SG553 Rifle Soldier.rcharprefab";
        CharacterPrefabDocument doc;
        const auto bytes=prefabBytes(project/fs::u8path(relative));
        std::string error;
        requirePublish(DeserializeCharacterPrefab({bytes.begin(),bytes.end()},doc,error),error);
        return doc.assetId;
    }
    const auto name=file.stem();
    requirePublish(file.parent_path()==stock && file.extension()==".weaponprefab","Unknown stock weapon.");
    ensureStockWeapon(project,stock,name);
    relative=(fs::path("Content/Prefabs")/(name.u8string()+" Pickup.rasset")).generic_u8string();
    ReusableModelAssetDocument doc;
    std::string error;
    requirePublish(ReadReusableModelAssetDocument((project/fs::u8path(relative)).u8string(),doc,error),error);
    return doc.manifest.assetId;
}

static void ChooseWorkspace(const fs::path& project,const fs::path& model,bool useAsArms,bool assembled,bool character,int action=0)
{
    home=weaponHome();
    editorWindow=GetActiveWindow();
    const auto stock=home/"Stock";
    const int choice=assembled?6:useAsArms?4:!model.empty()?1:action;
    if(!choice)return;
    fs::path selectedPreset,setup,selectedArms,selectedModel=model;
    if (choice==8) {
        selectedModel=choose(false,L"Weapon model or library asset\0*.rasset;*.glb;*.gltf;*.fbx;*.obj\0\0",nullptr,project);
        if(selectedModel.empty())return;
    }
    if (choice>=20 && choice<20+int(std::size(stockNames))) {
        try {
            const auto name=fs::u8path(stockNames[choice-20]);
            ensureStockWeapon(project,stock,name);
            const auto parts=project/"Content/Player/Weapons"/name;
            setup=parts/"setup.weapon";
            selectedPreset=parts/"preset.json";
        } catch (const std::exception& e) { MessageBoxA(editorWindow,e.what(),"Stock weapon",MB_OK|MB_ICONERROR); return; }
    }
    if (choice==23) {
        try {
            installStockSoldier(project,stock);
            MessageBoxW(editorWindow,L"Drag SG553 Rifle Soldier from Content/Prefabs onto your map.",
                L"Stock rifle soldier",MB_OK);
        } catch (const std::exception& e) { MessageBoxA(editorWindow,e.what(),"Stock rifle soldier",MB_OK|MB_ICONERROR); }
        return;
    }
    if(choice==7){
        try { chooseExistingWeaponPickup(project); }
        catch(const std::exception& e){MessageBoxA(editorWindow,e.what(),"Weapon pickup",MB_OK);}
        return;
    }
    if(choice==5){
        auto file=choose(false,L"Weapon prefab\0*.weaponprefab\0\0",L"weaponprefab",project);if(file.empty())return;
        try{
            auto id=installWeaponPrefab(project,file);
            auto slots=ReadWeaponSlots(project,id);
            requirePublish(!slots.empty(),"Weapon added. Reopen it from the project list.");
            setup=project/fs::u8path(slots.front().setup);
        }catch(const std::exception& ex){MessageBoxA(editorWindow,ex.what(),"Import weapon prefab",MB_OK);return;}
    }
    if(choice>=firstLibraryChoice){
        const size_t index=size_t(choice-firstLibraryChoice);
        if(index>=libraryChoices.size())return;
        setup=libraryChoices[index];
        if(setup.parent_path().parent_path()!=project/"Content/Player/Weapons")return;
    }
    if(choice==2 || choice==5 || choice>=firstLibraryChoice){
        if(choice==2)setup=choose(false,L"Weapon setup\0*.weapon\0\0",L"weapon",project);
        if(setup.empty())return;
        try{
            json doc;std::ifstream(setup)>>doc;
            if(doc.contains("armsModel"))selectedArms=(setup.parent_path()/fs::u8path(doc.at("armsModel").get<std::string>())).lexically_normal();
            if(doc.contains("localArmsPreset"))selectedPreset=(setup.parent_path()/fs::u8path(doc.at("localArmsPreset").get<std::string>())).lexically_normal();
            else if(doc.contains("armsPreset"))selectedPreset=home/fs::u8path(doc.at("armsPreset").get<std::string>());
            if(doc.contains("fitTransform") && selectedArms.empty() && selectedPreset.empty()){
                selectedArms=choose(false,L"Original arms rig for this setup\0*.glb;*.gltf;*.fbx\0\0",nullptr);
                if(selectedArms.empty())return;
            }
        }catch(const std::exception& e){MessageBoxA(editorWindow,e.what(),"Open weapon setup",MB_OK);return;}
    }else if(choice==6){
        selectedArms=model.empty()?choose(false,L"Assembled model or library asset\0*.rasset;*.fbx;*.glb;*.gltf\0\0",nullptr,project):model;
        if(selectedArms.empty())return;
    }else if(choice==4){
        selectedArms=useAsArms?model:choose(false,L"Arms model\0*.glb;*.gltf;*.fbx\0\0",nullptr);
        if(selectedArms.empty())return;
    }else if(choice>=100){
        const auto presets=armPresets();
        if(size_t(choice-100)>=presets.size()) return;
        selectedPreset=presets[choice-100];
    }
    if(active && choice!=3 && active->unsaved()){
        int action=MessageBoxW(editorWindow,L"Save the previous weapon edit before opening another?",L"Weapon editor",MB_YESNOCANCEL);
        if(action==IDCANCEL)return;
        if(action==IDYES){
            auto dest=choose(true,L"Weapon setup\0*.weapon\0\0",L"weapon");if(dest.empty())return;
            try{active->setupFile(true,dest);}catch(const std::exception& e){MessageBoxA(editorWindow,e.what(),"Save weapon setup",MB_OK);return;}
        }
    }
    resume=choice==3;
    if(!resume)pending={project,useAsArms?fs::path{}:selectedModel,selectedPreset,setup,selectedArms,choice==6,character};
    enterRequested=true;
}

void OpenWorkspaceChoice(const fs::path& project,int choice) { ChooseWorkspace(project,{},false,false,false,choice); }

void ChooseCharacter(const fs::path& project,const fs::path& model, PublishCharacterFit publish)
{
    ChooseWorkspace(project, model, true, false, true);
    if (enterRequested && pending.character) pending.publish = std::move(publish);
}

void Choose(const fs::path& project,const fs::path& model,bool useAsArms,bool assembled)
{
    ChooseWorkspace(project, model, useAsArms, assembled, false);
}

void Choose(const fs::path& project,const fs::path& model,bool useAsArms){Choose(project,model,useAsArms,false);}

// Copy just the animated arms, never another weapon, pickup or loadout.
// Keep both files in the project so a saved draft reopens without the stock pack.
static fs::path starterArms(int index,json& reference)
{
    const auto name=fs::u8path(stockNames[index]);
    const auto package=json::from_cbor(prefabBytes(weaponHome()/"Stock"/(name.u8string()+".weaponprefab")));
    auto preset=package.at("preset");
    const auto& setup=package.at("setup");
    if(setup.contains("fitTransform") && setup.at("markers").at(0).is_array()){
        reference=setup.at("fitTransform");
        reference["grip"]=setup.at("markers").at(0);
        reference["bone"]=setup.value("mountBone",std::string{});
        reference["rig"]=index;
    }
    preset["model"]="arms.wiscene";
    for(auto key:{"projectSetup","weapon","setup"})preset.erase(key);
    const auto text=preset.dump(2);
    const auto folder=projectRoot/"Content/Player/WeaponArms"/name;
    std::vector<ProjectDocumentWrite> writes;
    auto stage=[&](const fs::path& file,const std::vector<uint8_t>& bytes){
        if(fs::exists(file)) {
            requirePublish(prefabBytes(file)==bytes,"Different arms already exist in "+folder.u8string()+". Choose another rig.");
        } else writes.push_back({file.u8string(),bytes});
    };
    stage(folder/"preset.json",{text.begin(),text.end()});
    stage(folder/"arms.wiscene",package.at("files").at("arms.wiscene").get_binary());
    if(!writes.empty()){
        fs::create_directories(folder);
        ProjectDocumentTransactionOptions options;
        options.allowedRoot=projectRoot.u8string();
        options.journalDirectory=(projectRoot/"Intermediate/Transactions").u8string();
        const auto saved=ProjectDocumentTransaction().Execute(std::move(writes),options);
        requirePublish(saved.success,saved.message);
    }
    return folder/"preset.json";
}

bool Run(wi::Application& app)
{
    // Switch rigs between frames. Keep the live preview until its replacement loads.
    std::unique_ptr<PublishScratch> transfer;
    int armsChoice=-1;
    json reference;
    if(active && app.GetActivePath()==active.get() && active->addHands>=0){
        armsChoice=active->addHands;
        active->addHands=-1;
        try {
            fs::path preset,custom;
            if(armsChoice==3){
                custom=choose(false,L"Animated arms with hand_l and hand_r\0*.glb;*.gltf;*.fbx\0\0",nullptr);
                if(custom.empty())return true;
            }else preset=starterArms(armsChoice,reference);
            transfer=std::make_unique<PublishScratch>();
            const auto draft=transfer->path/"transfer.weapon";
            auto data=active->describeSetup(draft);
            data.erase("gripOrientation"); // calculate the grip against the new wrists
            std::ofstream out(draft);out<<data.dump();out.close();
            requirePublish(bool(out),"Could not prepare the weapon for fitting.");
            pending={projectRoot,{},preset,draft,custom};
            resume=false;
            enterRequested=true;
        }catch(const std::exception& e){active->status.SetText(e.what());return true;}
    }
    if (inEditorPresetChoice)
    {
        const int choice=inEditorPresetChoice;
        inEditorPresetChoice=0;
        if (active && app.GetActivePath()==active.get()) OpenWorkspaceChoice(projectRoot,choice);
    }
    if(enterRequested){
        enterRequested=false;
        auto* returnPath=active && app.GetActivePath()==active.get() ? previousPath : app.GetActivePath();
        std::unique_ptr<Preview> retired;
        WorkspaceSelection last={projectRoot,requestedModel,presetFile,requestedSetup,requestedArms};
        try{
            if(!resume){
                projectRoot=pending.project;
                requestedModel=pending.model;
                presetFile=pending.preset;
                requestedSetup=pending.setup;
                requestedArms=pending.arms;
                auto next=std::make_unique<Preview>();
                next->assembled=pending.assembled;
                next->character=pending.character;
                next->publishCharacterFit=std::move(pending.publish);
                next->init(app.canvas);
                next->starterFit=std::move(reference);
                next->Load();
                if(transfer){
                    requestedSetup.clear();
                    next->setupPath.clear();
                    next->lastSaved=nullptr;
                    next->beginPlayerSetup(armsChoice);
                }else if(next->assembled && requestedSetup.empty())next->beginPlayerSetup(-1);
                retired=std::move(active);
                active=std::move(next);
                lastProject=projectRoot;
            }
            previousPath=returnPath;
            app.ActivatePath(active.get());
        }catch(const std::exception& e){
            projectRoot=last.project;requestedModel=last.model;presetFile=last.preset;
            requestedSetup=last.setup;requestedArms=last.arms;
            MessageBoxA(app.window,e.what(),"Weapon editor",MB_OK|MB_ICONERROR);
        }
    }
    if(!active || app.GetActivePath()!=active.get())return false;
    // Let Studio present a busy frame before baking animation and textures.
    if(active->equipPending){
        active->equipPending=false;
        active->equipAndTest();
    }
    if(leaveRequested){
        leaveRequested=false;
        active->pauseForFit();
        app.ActivatePath(previousPath);
        previousPath=nullptr;
        return false;
    }
    app.Run();
    return true;
}
bool Wheel(HWND window,WPARAM buttons,LPARAM position)
{
    if(!previousPath || !active)return false;
    active->onOrbitWheel(window,buttons,position);
    return true;
}
void Close(wi::Application& app)
{
    if(previousPath && active && app.GetActivePath()==active.get())app.ActivatePath(previousPath);
    previousPath=nullptr;
    active.reset();
    libraryChoices.clear();
    playerWeapon={};
}
} // namespace renegade::studio::weapons
