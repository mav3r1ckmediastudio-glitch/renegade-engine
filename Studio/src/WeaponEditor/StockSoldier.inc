// Adoption uses the same import, placement and equipped-character save services as the editor.
namespace {
StableId ensureStockWeapon(const fs::path& project, const fs::path& stock, const fs::path& name) {
    const auto setup = project/"Content/Player/Weapons"/name/"setup.weapon";
    const auto receipt = setup.parent_path()/"stock-equipment.id";
    if (!fs::is_regular_file(receipt)) {
        requirePublish(!fs::exists(setup.parent_path()), "A weapon with this name already exists in the project.");
        return installWeaponPrefab(project, stock/(name.wstring()+L".weaponprefab"), true);
    }
    std::string id;
    std::ifstream(receipt) >> id;
    requirePublish(IsValidStableId(id), "Invalid stock equipment identity.");
    const auto slots = ReadWeaponSlots(project,id);
    requirePublish(fs::is_regular_file(setup) && std::any_of(slots.begin(),slots.end(),[&](const auto& slot) {
        return slot.equipment==id && (project/fs::u8path(slot.setup)).lexically_normal()==setup.lexically_normal();
    }), "The installed stock weapon's loadout or setup is missing.");
    return id;
}

StableId stockSoldierBase(const ProjectMetadata& project, const fs::path& source) {
    const auto relative = "Content/Models/Stock Characters/Rifle Soldier.rasset";
    const auto asset = fs::u8path(project.rootPath)/relative;
    std::string error;
    if (fs::exists(asset)) {
        ReusableModelAssetDocument base;
        requirePublish(ReadReusableModelAssetDocument(asset.u8string(),base,error),error);
        AssetCatalogueMetadataDocument catalogue;
        requirePublish(ReadAssetCatalogueMetadata(project.rootPath,project.projectId,catalogue,error),error);
        for (const auto& row : catalogue.records)
            if (row.assetId==base.manifest.assetId && std::find(row.creatorTags.begin(),row.creatorTags.end(),
                    "stock rifle soldier")!=row.creatorTags.end()) return row.assetId;
        throw std::runtime_error("A different character already uses the Rifle Soldier model path.");
    }
    auto model=ModelImportCandidateService().PrepareModel(source.u8string());
    requirePublish(model.IsReady(),model.Error());
    ModelImportCommitRequest request;
    request.projectRoot=project.rootPath;
    request.projectId=project.projectId;
    request.assetName="Rifle Soldier";
    request.destinationFolder="Content/Models/Stock Characters";
    request.characterAsset=true;
    request.creatorTags={"stock rifle soldier"};
    const auto& scene=*model.PeekScene();
    for (size_t i=0;i<scene.animations.GetCount();++i) {
        const auto* name=scene.names.GetComponent(scene.animations.GetEntity(i));
        requirePublish(name && (name->name=="Idle" || name->name=="Fire"),"Unexpected stock soldier clip.");
        request.animationActions.push_back(name->name);
    }
    auto imported=ModelImportCommitService().CommitModel(request,model);
    requirePublish(imported.succeeded,imported.error);
    return imported.assetId;
}

// Ordinary project scenes reference material files when embedding is disabled.
// Back every fitted texture with project-owned bytes so moving a scene, closing
// Studio or removing the installed stock pack cannot lose the soldier's materials.
void installSoldierTextures(Scene& fit, const fs::path& fittings) {
    const auto destination=fittings/"SG553 Rifle Soldier Images";
    struct StagedImages {
        fs::path path;
        ~StagedImages() { std::error_code ignored; fs::remove_all(path,ignored); }
    } staged{fittings/fs::u8path(GenerateStableId()+".staging")};
    std::map<std::string,fs::path> images;
    for (size_t i=0;i<fit.materials.GetCount();++i) {
        for (auto& slot:fit.materials[i].textures) {
            if (slot.name.empty()) continue;
            const auto image=fs::u8path(slot.name).filename();
            requirePublish(image.extension()==".png" && image.u8string().rfind("gltfimport_",0)==0,
                "Unexpected stock soldier material image.");
            const auto file=destination/image;
            if (images.emplace(slot.name,file).second) {
                requirePublish(slot.resource.IsValid(),"Unresolved stock soldier material: "+image.u8string());
                const auto& data=slot.resource.GetFileData();
                requirePublish(!data.empty(),"Missing stock soldier texture: "+image.u8string());
                const std::vector<uint8_t> bytes(data.begin(),data.end());
                if (fs::exists(destination)) {
                    requirePublish(prefabBytes(file)==bytes,"The stock soldier texture folder contains different images.");
                } else {
                    writePrefabBytes(staged.path/image,bytes);
                }
            }
            slot.name=file.generic_u8string();
        }
    }
    requirePublish(images.size()==10,"The stock soldier needs ten material images.");
    if (!fs::exists(destination)) fs::rename(staged.path,destination);
}

void installStockSoldier(const fs::path& root,const fs::path& stock) {
    const auto folder=stock/"Rifle Soldier";
    const auto source=folder/"Soldier.glb";
    const auto baked=folder/"Fit.wiscene";
    const auto preset=folder/"Soldier.rcharprefab";
    requirePublish(fs::is_regular_file(source) && fs::is_regular_file(baked) && fs::is_regular_file(preset),
        "The stock rifle soldier is missing from this installation.");
    std::string error;
    ProjectMetadata project;
    for (const auto& p:fs::directory_iterator(root))
        if (p.path().extension()==".renegade" && ProjectService().InspectProject(p.path().u8string(),project,error)) break;
    requirePublish(!project.projectId.empty(),"Open a project before adding a stock character.");
    const auto bytes=prefabBytes(preset);
    CharacterPrefabDocument author;
    requirePublish(DeserializeCharacterPrefab({bytes.begin(),bytes.end()},author,error),error);
    const auto rifle=ensureStockWeapon(root,stock,"SG553");
    const auto output=root/"Content/Prefabs/SG553 Rifle Soldier.rcharprefab";
    if (fs::exists(output)) {
        const auto saved=prefabBytes(output);
        CharacterPrefabDocument installed;
        requirePublish(DeserializeCharacterPrefab({saved.begin(),saved.end()},installed,error),error);
        requirePublish(installed.projectId==project.projectId && installed.playerEquipmentId==rifle,
            "A different character already uses the SG553 Rifle Soldier prefab path.");
        auto prepared=PrepareCharacterPrefabPlacement(project.rootPath,project.projectId,installed.assetId);
        requirePublish(prepared.IsReady(),prepared.error);
        return;
    }

    // Only the equipment ID is project-local. Keep the stock fit and its authored clip cues.
    const auto fittings=output.parent_path()/"Fittings";
    fs::create_directories(fittings);
    const auto fitted=fittings/fs::u8path(GenerateStableId()+".staging.wiscene");
    struct RemoveStagedFit {
        fs::path path;
        ~RemoveStagedFit() { std::error_code ignored; fs::remove(path,ignored); }
    } cleanup{fitted};
    {
        Scene fit;
        readModel(baked,fit);
        size_t rebound=0;
        for (size_t i=0;i<fit.metadatas.GetCount();++i) {
            auto& values=fit.metadatas[i].string_values;
            if (values.has(FittedWeaponEquipmentKey) && values.get(FittedWeaponEquipmentKey)==author.playerEquipmentId) {
                values.set(FittedWeaponEquipmentKey,rifle);
                ++rebound;
            }
        }
        requirePublish(rebound==1,"The stock soldier must have one fitted rifle.");
        installSoldierTextures(fit,fittings);
        saveNativePart(fit,fitted);
    }
    const auto base=stockSoldierBase(project,source);
    auto model=ReusableAssetService().PrepareModelAssetPlacement({project.rootPath,project.projectId,base});
    requirePublish(model.IsReady(),model.Result().error);
    Scene preview;
    PlaceReusableModelCommand place(preview,model.ReleaseScene(),base,{0,0,0},1,"Rifle Soldier");
    requirePublish(place.Execute(),*place.ErrorState());
    const auto character=place.PlacedEntity();
    requirePublish(CaptureCharacterSettings(preview,character)==author.settings ||
        SetCharacterSettingsCommand(preview,character,author.settings).Execute(),"Could not apply the stock character settings.");
    CharacterPrefabSaveRequest request;
    request.projectRoot=project.rootPath;
    request.projectId=project.projectId;
    request.scene=&preview;
    request.character=character;
    request.prefabName="SG553 Rifle Soldier";
    request.playerEquipmentId=rifle;
    request.fittedStyle=author.settings.combatStyle;
    request.fittedSceneFile=fitted.u8string();
    auto saved=SaveCharacterPrefab(request);
    requirePublish(saved.succeeded,saved.error);
}
}
