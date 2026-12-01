// Private-art acceptance driver. Run from the Release Studio installation.
// Compile the same weapon editing and baking implementation as the creator UI.
#include "../Studio/src/WeaponEditor/WeaponWorkspace.cpp"
#include "../Studio/src/WindowsGameBuildController.h"
#include "renegade/bridge/CharacterTextureArchive.h"
#include "renegade/bridge/StudioSession.h"
#include "renegade/bridge/PlayerService.h"
#include <iostream>

namespace b = renegade::bridge;
namespace w = renegade::studio::weapons;
namespace fs = std::filesystem;

int main(int argc,char** argv) {
    try {
        if (argc < 4) throw std::runtime_error("Expected author|prefab|build|import, disposable project descriptor and evidence directory.");
        const std::string mode=argv[1];
        const auto descriptor=fs::absolute(fs::u8path(argv[2]));
        const auto evidence=fs::absolute(fs::u8path(argv[3]));
        fs::create_directories(evidence);
        b::StudioSession session;
        w::requirePublish(session.Projects().OpenProject(descriptor.u8string()),session.Projects().LastError());
        w::requirePublish(session.Projects().CommitPendingProject(),session.Projects().LastError());
        const auto project=session.Projects().CurrentProject();
        w::projectRoot=fs::u8path(project.rootPath);
        w::home=fs::current_path()/"Content/WeaponEditor";
        w::editorWindow=CreateWindowExW(0,L"STATIC",L"Character texture acceptance",WS_OVERLAPPEDWINDOW,
            0,0,960,640,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        wi::Application app;
        app.allow_hdr=false;
        app.SetWindow(w::editorWindow);
        wi::initializer::InitializeComponentsImmediate();
        if (mode=="build" || mode=="prefab") {
            std::string id;
            std::ifstream(evidence/"prefab-id.txt") >> id;
            auto fit=b::PrepareCharacterPrefabPlacement(project.rootPath,project.projectId,id);
            w::requirePublish(fit.IsReady(),fit.error);
            auto placed=fit.ReleaseScene();
            auto bindings=b::CharacterTextureEvidence(*placed,true,true);
            std::ofstream(evidence/"relocated-prefab.tsv",std::ios::binary)<<bindings;
            auto reference=w::prefabBytes(evidence/"expected.tsv");
            w::requirePublish(std::string(reference.begin(),reference.end())==bindings,"Relocated prefab material bindings changed.");
            if (mode=="prefab") {
                std::string wristName;
                std::getline(std::ifstream(evidence/"wrist.txt"),wristName);
                const auto wrist=placed->Entity_FindByName(wristName);
                bool verifiedIdle=false;
                for (size_t i=0; i<placed->animations.GetCount() && !verifiedIdle; ++i) {
                    const auto* meta=placed->metadatas.GetComponent(placed->animations.GetEntity(i));
                    if (!meta || !meta->string_values.has(b::CreatorCharacterAnimationActionMetadataKey) ||
                        meta->string_values.get(b::CreatorCharacterAnimationActionMetadataKey)!="Idle") continue;
                    const auto& clip=placed->animations[i];
                    for (const auto& channel : clip.channels) {
                        if (channel.target!=wrist || channel.path!=wi::scene::AnimationComponent::AnimationChannel::Path::ROTATION)
                            continue;
                        const auto* data=placed->animation_datas.GetComponent(clip.samplers[channel.samplerIndex].data);
                        w::requirePublish(data && data->keyframe_data.size()>=4,"Missing Idle wrist keys");
                        const auto& q=placed->transforms.GetComponent(wrist)->rotation_local;
                        const auto& v=data->keyframe_data;
                        w::requirePublish(std::abs(q.x*v[0]+q.y*v[1]+q.z*v[2]+q.w*v[3])>.9999f,
                            "Fitted prefab retained an animation bake frame instead of its Idle placement pose");
                        verifiedIdle=true;
                        break;
                    }
                }
                w::requirePublish(verifiedIdle,"Expected a character with an authored Idle wrist track");
                auto opened=b::PrepareWickedSceneOpen((w::projectRoot/project.startupScene).u8string());
                w::requirePublish(opened.IsReady(),opened.Error());
                auto& scene=*opened.MutablePreparedScene();
                scene.Update(0);
                std::ofstream report(evidence/"placed-bounds.tsv");
                for (size_t i=0; i<scene.objects.GetCount(); ++i) {
                    const auto* name=scene.names.GetComponent(scene.objects.GetEntity(i));
                    const auto& box=scene.aabb_objects[i];
                    report<<(name ? name->name : "")<<'\t'<<box._min.x<<' '<<box._min.y<<' '<<box._min.z
                        <<'\t'<<box._max.x<<' '<<box._max.y<<' '<<box._max.z<<'\n';
                }
            }
            if (mode=="build") {
                auto built=renegade::studio::BuildActiveWindowsGame();
                w::requirePublish(built.succeeded,built.message);
                std::ofstream(evidence/"package.txt") << built.finalOutputPath;
            }
        } else if (mode=="import" && argc==5) {
            std::vector<b::ModelImportTextureRelink> relinks;
            nlohmann::json inputs;
            std::ifstream(evidence/"source-relinks.json") >> inputs;
            for (const auto& row : inputs.at("textures"))
                relinks.push_back({row.at("material_index"),row.at("texture_slot"),row.at("file")});
            b::ModelImportCandidateService importer;
            auto candidate=importer.PrepareModel(argv[4],relinks);
            w::requirePublish(candidate.IsReady(),candidate.Error());
            const std::string clip = inputs.at("clip");
            std::string clipError;
            if (!clip.empty())
                w::requirePublish(importer.AppendExternalAnimations(candidate,clip,clipError),clipError);
            const auto original=b::CharacterTextureEvidence(*candidate.PeekScene(),true);
            w::requirePublish(!original.empty(),"Fresh import has no assigned maps");
            b::ModelImportCommitRequest request;
            request.projectRoot=project.rootPath;
            request.projectId=project.projectId;
            request.assetName="Fresh character import";
            request.characterAsset=true;
            auto saved=b::ModelImportCommitService().CommitModel(request,candidate);
            w::requirePublish(saved.succeeded,saved.error);
            auto model=b::ReusableAssetService().PrepareModelAssetPlacement({project.rootPath,project.projectId,saved.assetId});
            w::requirePublish(model.IsReady(),model.Result().error);
            w::requirePublish(b::CharacterTextureEvidence(*model.PeekScene(),true,true)==original,
                "Newly imported character changed its material bindings");
        } else {
            w::requirePublish(mode=="author" && argc==6,"Expected project-relative character .rasset and a portable weapon.");
            w::requestedArms=w::projectRoot/fs::u8path(argv[4]);
            b::ReusableModelAssetDocument base;
            std::string error;
            w::requirePublish(b::ReadReusableModelAssetDocument(w::requestedArms.u8string(),base,error),error);
            const auto weapon=w::installWeaponPrefab(w::projectRoot,fs::absolute(fs::u8path(argv[5])),true);
            auto preview=std::make_unique<w::Preview>();
            preview->character=true;
            preview->init(app.canvas);
            preview->Load();
            const auto body=b::CharacterTextureEvidence(preview->arms,true);
            w::requirePublish(!body.empty() && body.find("missing\n")==std::string::npos &&
                body.find("gpu-only\n")==std::string::npos,"Character source must have live, verifiable textures.");
            const auto choices=preview->characterWeaponChoices();
            const auto chosen=std::find_if(choices.begin(),choices.end(),[&](const auto& item){return item.equipmentId==weapon;});
            w::requirePublish(chosen!=choices.end(),"Weapon missing from the creator weapon chooser.");
            preview->useCharacterWeapon(*chosen);
            w::requirePublish(preview->hand && preview->instance && preview->arms.hierarchy.GetComponent(preview->instance)->parentID==preview->hand,
                "World weapon did not mount to the character hand.");
            std::ofstream(evidence/"wrist.txt") << preview->arms.names.GetComponent(preview->hand)->name;
            const auto expected=b::CharacterTextureEvidence(preview->arms,true);
            w::requirePublish(expected.size()>body.size(),"The test weapon must contribute a textured world model.");
            std::ofstream(evidence/"expected.tsv",std::ios::binary)<<expected;
            const auto fitted=evidence/"author-fit.wiscene";
            preview->bakeCharacterFit(fitted);

            wi::scene::Scene author;
            auto prepared=b::ReusableAssetService().PrepareModelAssetPlacement({project.rootPath,project.projectId,base.manifest.assetId});
            w::requirePublish(prepared.IsReady(),prepared.Result().error);
            b::PlaceReusableModelCommand place(author,prepared.ReleaseScene(),base.manifest.assetId,{0,0,0},1,"Author character");
            w::requirePublish(place.Execute(),*place.ErrorState());
            b::CharacterPrefabSaveRequest request;
            request.projectRoot=project.rootPath;request.projectId=project.projectId;
            request.scene=&author;request.character=place.PlacedEntity();
            request.prefabName="Character texture acceptance";request.fittedStyle=b::CombatStyle::Ranged;
            request.playerEquipmentId=weapon;request.fittedSceneFile=fitted.u8string();
            auto prefab=b::SaveCharacterPrefab(request);
            w::requirePublish(prefab.succeeded,prefab.error);
            std::ofstream(evidence/"prefab-id.txt")<<prefab.assetId;
            auto fit=b::PrepareCharacterPrefabPlacement(project.rootPath,project.projectId,prefab.assetId);
            w::requirePublish(fit.IsReady(),fit.error);
            auto& level=session.Scenes().GetScene();
            b::CreateEnvironment(level,b::WeatherState{},"Daylight");
            const auto floor=level.Entity_CreateCube("Floor");
            auto* transform=level.transforms.GetComponent(floor);
            transform->Scale(XMFLOAT3{15,.25f,15});transform->Translate(XMFLOAT3{0,-.25f,0});transform->UpdateTransform();
            auto& rb=level.rigidbodies.Create(floor);
            rb.shape=wi::scene::RigidBodyPhysicsComponent::CollisionShape::BOX;rb.mass=0;
            // Keep the view outside the imported physics capsule. The saved
            // camera lets the level editor open directly on the same subject.
            b::TransformState spawn;
            spawn.translation={0,.15f,-2.5f};
            b::CreatePlayerStartCommand start(level,spawn);
            const auto camera=level.Entity_CreateCamera("Fitted character review",1280,720);
            auto* view=level.transforms.GetComponent(camera);
            view->Translate(XMFLOAT3{0,1.4f,-1.3f});
            view->UpdateTransform();
            level.cameras.GetComponent(camera)->TransformCamera(*view);
            level.cameras.GetComponent(camera)->UpdateCamera();
            w::requirePublish(start.Execute(),"Player start");
            const auto document=fit.document;const auto scale=fit.scale;
            b::PlaceCharacterPrefabCommand actor(level,fit.ReleaseScene(),document,{0,0,3.5f},scale,"Texture test character");
            w::requirePublish(actor.Execute(),"Character prefab placement failed.");
            w::requirePublish(session.Documents().Save((w::projectRoot/project.startupScene).u8string()),session.Scenes().LastError());
        }
        while(wi::renderer::IsPipelineCreationActive()) Sleep(10);
        wi::graphics::GetDevice()->WaitForGPU();
        std::cout << "PASS " << mode << std::endl;
        std::_Exit(0);
    } catch(const std::exception& error) {
        std::cerr << error.what() << std::endl;
        std::_Exit(1);
    }
}
