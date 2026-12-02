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

static constexpr const char* stockNames[] = {"Knife", "Beretta M9", "SG553"};

std::vector<std::pair<int,std::string>> WorkspaceChoices(const fs::path& project)
{
    const auto stock=weaponHome()/"Stock";
    std::vector<std::pair<int,std::string>> options;
    for(int i=0;i<int(std::size(stockNames));++i)
        if(fs::is_regular_file(stock/(std::string(stockNames[i])+".weaponprefab")))
            options.emplace_back(20+i,stockNames[i]);
    if(active && lastProject==project) options.emplace_back(3,"Resume last edit");
    for(const auto& option : std::vector<std::pair<int,std::string>>{
        {1,"Weapon only"}, {6,"Use assembled arms and weapon"}, {4,"Use my arms model"},
        {2,"Open saved setup"}, {5,"Import custom weapon prefab"}, {7,"Create map pickup from published weapon"}})
        options.push_back(option);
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
    fs::path selectedPreset,setup,selectedArms;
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
        try{installWeaponPrefab(project,file);MessageBoxW(editorWindow,L"Weapon added to the Asset Library. Choose it under Player Start > Starting Equipment.",L"Weapon prefab",MB_OK);}
        catch(const std::exception& ex){MessageBoxA(editorWindow,ex.what(),"Import weapon prefab",MB_OK);}return;
    }
    if(choice==2){
        setup=choose(false,L"Weapon setup\0*.weapon\0\0",L"weapon",project);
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
    if(!resume)pending={project,useAsArms?fs::path{}:model,selectedPreset,setup,selectedArms,choice==6,character};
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

bool Run(wi::Application& app)
{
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
                next->Load();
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
}
} // namespace renegade::studio::weapons
