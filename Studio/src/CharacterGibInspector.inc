            void CommitGibs(const bridge::CharacterGibSettings& settings) {
                auto* session=bridge::StudioSession::Current();
                if(!session||!selectedCharacter_)return;
                if(session->Commands().Execute(std::make_unique<GibSettingsCommand>(
                    session->Scenes().GetScene(),selectedCharacter_,settings))){
                    gibs_=settings;RequestRefresh();
                }
            }
            static int ChooseGibMenu(const std::vector<std::string>& labels) {
                auto menu=CreatePopupMenu();if(!menu)return 0;
                for(size_t i=0;i<labels.size();++i){
                    auto label=std::filesystem::u8path(labels[i]).wstring();
                    AppendMenuW(menu,MF_STRING,i+1,label.c_str());
                }
                POINT point{};GetCursorPos(&point);
                const int option=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,GetActiveWindow(),nullptr);
                DestroyMenu(menu);return option;
            }
            static std::filesystem::path ChooseGibFile(const wchar_t* filter,const wchar_t* ext,
                        const std::filesystem::path& folder,bool save=false) {
                wchar_t name[32768]={};
                OPENFILENAMEW d{sizeof(d)};d.hwndOwner=GetActiveWindow();d.lpstrFile=name;
                d.nMaxFile=32768;d.lpstrFilter=filter;d.lpstrDefExt=ext;d.lpstrInitialDir=folder.c_str();
                d.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
                return (save?GetSaveFileNameW(&d):GetOpenFileNameW(&d))?std::filesystem::path(name):std::filesystem::path{};
            }
            std::string EffectName() {
                if(effectId_!=gibs_.particle){
                    effectId_=gibs_.particle;effectName_="Missing preset";
                    const auto& p=bridge::StudioSession::Current()->Projects().CurrentProject();
                    std::string error;
                    for(const auto& fx:bridge::ListParticleEffects(p.rootPath,p.projectId,error))
                        if(fx.id==effectId_){effectName_=fx.name;break;}
                }
                return effectName_;
            }
            void ChooseGibEffect(){
                const auto& p=bridge::StudioSession::Current()->Projects().CurrentProject();
                std::string error;auto presets=bridge::ListParticleEffects(p.rootPath,p.projectId,error);
                if(!error.empty()){SetStatus(error);return;}
                std::vector<std::string> labels{"None"};for(const auto& fx:presets)labels.push_back(fx.name);
                const int choice=ChooseGibMenu(labels);if(!choice)return;
                auto s=gibs_;s.particle=choice==1?"":presets.at(choice-2).id;CommitGibs(s);
            }
            void ChooseGibCollection(){
                namespace fs=std::filesystem;
                const auto& p=bridge::StudioSession::Current()->Projects().CurrentProject();
                const auto root=fs::u8path(p.rootPath);
                std::vector<std::string> entries{"Use stock collection","Add model from library...","Import local mesh...",
                    "Load collection...","Save collection as..."};
                bridge::AssetRegistry registry;std::string error;
                if(!bridge::ReadAssetRegistry(p.rootPath,p.projectId,registry,error)){
                    SetStatus(error);return;
                }
                auto s=gibs_;
                for(const auto& id:s.models){
                    auto record=std::find_if(registry.records.begin(),registry.records.end(),[&](const auto& r){return r.assetId==id;});
                    entries.push_back("Remove "+(record==registry.records.end()?id:fs::u8path(record->projectRelativePath).stem().u8string()));
                }
                const int choice=ChooseGibMenu(entries);if(!choice)return;
                if(choice==1){s.models.clear();s.collectionName.clear();}
                else if(choice==2 || choice==3){
                    const bool library=choice==2;
                    auto file=ChooseGibFile(library?L"Library models (*.rasset)\0*.rasset\0\0":
                        L"Models (*.glb;*.gltf;*.fbx;*.obj)\0*.glb;*.gltf;*.fbx;*.obj\0\0",nullptr,root/"Content/Models");
                    if(file.empty())return;
                    std::string id;
                    if(library){
                        auto rel=file.lexically_relative(root).generic_u8string();
                        auto record=std::find_if(registry.records.begin(),registry.records.end(),[&](const auto& r){return r.projectRelativePath==rel;});
                        if(record==registry.records.end()){SetStatus("Choose a registered model from this project.");return;}
                        id=record->assetId;
                    }else{
                        auto candidate=bridge::ModelImportCandidateService().PrepareModel(file.u8string());
                        if(!candidate.IsReady()){SetStatus(candidate.Error());return;}
                        bridge::ModelImportCommitRequest request;request.projectRoot=p.rootPath;
                        request.projectId=p.projectId;request.assetName=file.stem().u8string();request.destinationFolder="Content/Models/Gibs";
                        auto model=bridge::ModelImportCommitService().CommitStaticModel(request,candidate);
                        if(!model.succeeded){SetStatus(model.error);return;}id=model.assetId;
                    }
                    if(std::find(s.models.begin(),s.models.end(),id)!=s.models.end()){SetStatus("This model is already in the collection.");return;}
                    s.models.push_back(id);s.collectionName.clear();
                }else if(choice==4 || choice==5){
                    auto folder=root/"Content/Gibs";std::error_code ec;fs::create_directories(folder,ec);
                    if(ec){SetStatus(ec.message());return;}
                    const auto file=ChooseGibFile(L"Gib collections (*.rgibs)\0*.rgibs\0\0",L"rgibs",folder,choice==5);
                    if(file.empty())return;
                    if(choice==4){
                        std::ifstream input(file);std::ostringstream bytes;bytes<<input.rdbuf();
                        bridge::CharacterGibSettings loaded;
                        if(!input || bytes.str().empty() || !bridge::DecodeCharacterGibs(bytes.str(),loaded,error)){SetStatus("Cannot load collection: "+error);return;}
                        for(const auto& id:loaded.models){
                            if(std::none_of(registry.records.begin(),registry.records.end(),[&](const auto& r){return r.assetId==id;})){
                                SetStatus("This collection references a missing project model.");return;
                            }
                        }
                        s.models=std::move(loaded.models);
                    }else{
                        bridge::CharacterGibSettings preset;preset.models=s.models;preset.collectionName=file.stem().u8string();
                        std::ofstream output(file);output<<bridge::EncodeCharacterGibs(preset);output.close();
                        if(!output){SetStatus("Could not save gib collection.");return;}
                    }
                    s.collectionName=file.stem().u8string();
                }else{s.models.erase(s.models.begin()+choice-6);s.collectionName.clear();}
                CommitGibs(s);
            }
