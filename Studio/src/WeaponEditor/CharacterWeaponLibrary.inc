    struct CharacterWeaponChoice {
        std::string equipmentId, name;
        fs::path setup, model;
    };

    std::string characterEquipmentId;

    std::vector<CharacterWeaponChoice> characterWeaponChoices(){
        resolveFiringProject();
        std::string error;
        auto items=bridge::ListEquipmentAssets(projectRoot.u8string(),firingProject.projectId,error);
        if(!error.empty())throw std::runtime_error(error);
        std::vector<CharacterWeaponChoice> choices;
        for(const auto& item:items){
            const auto& equipment=item.equipment;
            if(equipment.presentationAssetId.empty() || equipment.handUse==bridge::EquipmentHandUse::OffHandOnly)continue;
            for(const auto& slot:bridge::ReadWeaponSlots(projectRoot,equipment.assetId)){
                if(slot.equipment!=equipment.assetId || slot.setup.empty())continue;
                const auto setupPath=projectRoot/fs::u8path(slot.setup);
                std::ifstream in(setupPath);
                auto setup=json::parse(in,nullptr,false);
                if(!setup.is_object())continue;
                auto disabled = [&](const char* field) {
                    const auto value = setup.find(field);
                    return value != setup.end() && (!value->is_boolean() || value->get<bool>());
                };
                if(disabled("assembled") || disabled("characterRig"))continue;
                const auto model=setup.find("model");
                if(model==setup.end() || !model->is_string())continue;
                auto path=(setupPath.parent_path()/fs::u8path(model->get<std::string>())).lexically_normal();
                std::error_code ec;
                if(fs::is_regular_file(path,ec))
                    choices.push_back({equipment.assetId,equipment.name,setupPath,path});
            }
        }
        return choices;
    }

    void useCharacterWeapon(const CharacterWeaponChoice& choice){
        json setup;std::ifstream(choice.setup)>>setup;
        std::vector<SpawnPoint> sockets,casing;
        std::string error;
        if(setup.contains("launchSockets") && !bridge::ParseLaunchSockets(setup.at("launchSockets").dump(),sockets,error))
            throw std::runtime_error(error);
        if(setup.contains("casingEjectionMarker")){
            const json wrapper={{"schema_version",1},{"sockets",json::array({setup.at("casingEjectionMarker")})}};
            if(!bridge::ParseLaunchSockets(wrapper.dump(),casing,error))throw std::runtime_error(error);
        }
        const auto scale=setup.value("scale",1.f);
        if(!std::isfinite(scale)||scale<=0)throw std::runtime_error("Invalid library weapon scale.");
        decltype(points) contacts{};
        if(setup.contains("markers")){
            for(size_t i=0;i<contacts.size();++i){
                const auto& marker=setup.at("markers").at(i);
                if(marker.is_null())continue;
                const auto v=marker.get<std::array<float,3>>();
                if(!std::all_of(v.begin(),v.end(),[](float n){return std::isfinite(n);}))
                    throw std::runtime_error("Invalid library grip marker.");
                contacts[i]=XMFLOAT3{v[0],v[1],v[2]};
            }
        }
        importWeapon(choice.model);
        characterEquipmentId=choice.equipmentId;
        characterCues.clear();
        for(size_t i=0;i<contacts.size();++i)if(contacts[i])points[i]=contacts[i];
        applyScale(scale);
        spawnPoints=std::move(sockets);
        if(!casing.empty())casingSocket=casing.front();
        refreshMarkerList();
        readMelee(setup);
        if(melee)refreshMeleeClips();
        if(points[0]){hasFit=false;mount();}
        status.SetText("Fitting "+choice.name+" to this character.");
    }

    void pickCharacterWeapon(){
        const auto choices=characterWeaponChoices();
        if(choices.empty()){
            status.SetText("Publish a player weapon with a separate world model to this project's library first.");
            return;
        }
        HMENU menu=CreatePopupMenu();
        if(!menu)return;
        for(size_t i=0;i<choices.size();++i){
            const auto label=fs::u8path(choices[i].name).wstring();
            AppendMenuW(menu,MF_STRING,i+1,label.c_str());
        }
        POINT pointer{};GetCursorPos(&pointer);
        const auto selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pointer.x,pointer.y,0,editorWindow,nullptr);
        DestroyMenu(menu);
        if(selected>0)useCharacterWeapon(choices.at(selected-1));
    }
