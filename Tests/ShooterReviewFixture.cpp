// Usage: RenegadeShooterReviewFixture <new project directory> <action manifest> <prepared shooter GLB>
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/ScriptLibraryService.h"
#include "renegade/bridge/ScriptMetadataService.h"
#include "renegade/bridge/FlowService.h"
#include <filesystem>
#include <fstream>
#include "renegade/bridge/TerrainService.h"

#include <iostream>
#include <windows.h>
#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/WeaponCombatService.h"
void ImportModel_GLTF(const std::string&, wi::scene::Scene&);

namespace fs = std::filesystem;
using namespace renegade::bridge;

int main(int argc, char** argv)
{
    if (argc != 4 || fs::exists(fs::u8path(argv[1]))) return 2;
    fs::create_directories(fs::u8path(argv[1]));
    std::cout.setf(std::ios::unitbuf);
    HWND window=CreateWindowExW(0,L"STATIC",L"Shooter scene preparation",WS_OVERLAPPEDWINDOW,0,0,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    wi::Application app; app.allow_hdr=false; app.SetWindow(window);
    wi::initializer::InitializeComponentsImmediate();
    wi::resourcemanager::SetMode(wi::resourcemanager::Mode::EMBED_FILE_DATA);
    ProjectService projects;
    if (!projects.CreateStoryFlowProject(argv[1], "Shooter Range")) {
        std::cerr << projects.LastError(); return 3;
    }
    const auto project = projects.CurrentProject();
    const auto root = fs::u8path(project.rootPath);
    const std::string scenePath = "Content/Scenes/Starter.wiscene";
    const auto path = (root / scenePath).generic_u8string();
    std::string error;
    auto fail = [&] { std::cerr << error << '\n'; return 1; };
    wi::scene::Scene scene;
    auto& weather=scene.weathers.Create(scene.Entity_CreateTransform("Range daylight"));
    weather.ambient={.55f,.58f,.6f};
    weather.horizon={.70f,.78f,.86f};
    weather.zenith={.28f,.52f,.78f};
    const auto sun=scene.Entity_CreateLight("Sun",{0,10,-8},{1,.94f,.85f},3,120,wi::scene::LightComponent::DIRECTIONAL);
    scene.transforms.GetComponent(sun)->RotateRollPitchYaw(XMFLOAT3{.6f,-.4f,0});
    TerrainState ground;
    ground.visibleChunkRadius=1;
    ground.physicsChunkRadius=2;
    ground.propChunkRadius=0;
    const auto terrainId=CreateTerrain(scene,ground,"Shooter range terrain");
    auto* terrain=scene.terrains.GetComponent(terrainId);
    if (!terrain) return 10;
    auto terrainReady=[&] {
        if (terrain->chunks.size()!=9 || terrain->IsGenerationBusy()) return false;
        for (const auto& entry:terrain->chunks)
            if (entry.second.invalidated || !scene.meshes.Contains(entry.second.entity)) return false;
        return true;
    };
    const auto deadline=GetTickCount64()+30000;
    do {
        wi::eventhandler::FireEvent(wi::eventhandler::EVENT_THREAD_SAFE_POINT,0);
        scene.Update(1.f/60);
        while (terrain->IsGenerationBusy() && GetTickCount64()<deadline) Sleep(1);
    } while (!terrainReady() && GetTickCount64()<deadline);
    terrain->Generation_Cancel();
    if (!terrainReady()) { std::cerr<<"Terrain meshes failed to publish"; return 10; }
    std::cout<<"Native terrain chunks "<<terrain->chunks.size()<<"\n";
    TransformState spawn;
    spawn.translation = {0, 2, 0};
    CreatePlayerStartCommand player(scene, spawn);
    if (!player.Execute()) return 4;
    wi::scene::Scene model;
    ImportModel_GLTF(argv[3],model);
    const auto gun=model.Entity_FindByName("SG553_world_mesh"),muzzle=model.Entity_FindByName("NPC_Muzzle");
    if(!gun || !muzzle || model.animations.GetCount()!=2){std::cerr<<"Model import failed "<<gun<<" "<<muzzle<<" "<<model.animations.GetCount();return 8;}
    const auto npc=model.Entity_CreateTransform("Rifle NPC");
    const auto alignment=model.Entity_CreateTransform("Shooter visual alignment");
    for(size_t i=0;i<model.transforms.GetCount();++i){
        const auto e=model.transforms.GetEntity(i);
        if(e!=npc && e!=alignment && !model.hierarchy.Contains(e))model.Component_Attach(e,alignment,true);
    }
    for(size_t i=0;i<model.animations.GetCount();++i){
        const auto e=model.animations.GetEntity(i);
        if(!model.hierarchy.Contains(e))model.Component_Attach(e,npc,true);
        model.animations[i].Stop();
    }
    model.Component_Attach(alignment,npc,true);
    auto* offset=model.transforms.GetComponent(alignment);
    // The prepared rifle pose needs a small yaw correction around the character origin.
    offset->RotateRollPitchYaw(XMFLOAT3{0,.1784f,0});
    // Lowest skinned boot vertex is 2.18 cm below this imported rig origin.
    offset->Translate(XMFLOAT3{0,.022f,0});
    model.transforms.GetComponent(npc)->Translate(XMFLOAT3{0,.05f,4.5f});
    if(!AssignNewPersistentEntityId(model,gun,error)||!AssignNewPersistentEntityId(model,muzzle,error))return fail();
    auto& light=model.lights.Create(muzzle);
    light.SetType(wi::scene::LightComponent::POINT);light.color={1,.65f,.2f};light.intensity=0;light.range=4;
    auto& wm=*model.metadatas.GetComponent(gun);
    wm.string_values.set(WeaponAiMetadataKey,"1");wm.int_values.set(WeaponAiSchemaMetadataKey,WeaponAiSchemaVersion);
    wm.float_values.set(WeaponAiDamageMetadataKey,1.f);wm.float_values.set(WeaponAiFireIntervalMetadataKey,1.4f);
    CharacterAuthoringSettings settings;settings.factionId="Enemy";settings.role=CharacterRole::Soldier;
    settings.combatStyle=CombatStyle::Ranged;settings.canFlee=false;settings.canSurrender=false;settings.weaponEntityId=PersistentEntityId(model,gun);
    MakeCharacterCommand promote(model,npc,settings);if(!promote.Execute()){std::cerr<<"Promotion failed";return 9;}
    scene.Merge(model);
    auto makeEffect=[&](const char* name,bool flash){
        const auto material=scene.Entity_CreateMaterial(std::string(name)+" glow");
        auto& mat=*scene.materials.GetComponent(material);
        mat.shaderType=wi::scene::MaterialComponent::SHADERTYPE_UNLIT;
        mat.baseColor={1,.76f,.31f,1};mat.emissiveColor={1,.52f,.14f,5};mat.SetCastShadow(false);
        const auto id=wi::ecs::CreateEntity();auto& mesh=scene.meshes.Create(id);
        mesh.vertex_positions.push_back({0,0,0});
        for(int i=0;i<14;++i){
            const float angle=i*6.2831853f/14;
            const float radius=flash?(i%2==0?.12f:.041f):.024f;
            mesh.vertex_positions.push_back({radius*cosf(angle),radius*sinf(angle),flash?.09f:.75f});
        }
        mesh.vertex_positions.push_back({0,0,flash?.34f:.98f});
        for(unsigned i=1;i<=14;++i){
            const unsigned j=1+i%14;
            mesh.indices.insert(mesh.indices.end(),{0,i,j,15,j,i});
        }
        mesh.vertex_normals.resize(mesh.vertex_positions.size(),{0,1,0});
        mesh.subsets.resize(1);mesh.subsets[0].materialID=material;mesh.subsets[0].indexCount=(uint32_t)mesh.indices.size();
        mesh.SetDoubleSided(true);mesh.CreateRenderData();
        const auto obj=scene.Entity_CreateObject(name);scene.objects.GetComponent(obj)->meshID=id;
        scene.objects.GetComponent(obj)->SetCastShadow(false);
        scene.transforms.GetComponent(obj)->Scale(XMFLOAT3{.0001f,.0001f,.0001f});
        if(!AssignNewPersistentEntityId(scene,obj,error))throw std::runtime_error(error);
        return obj;
    };
    const auto flash=makeEffect("Rifle muzzle flash",true),tracer=makeEffect("Rifle tracer",false);
    std::cout<<"NPC "<<PersistentEntityId(scene,npc)<<" rifle "<<settings.weaponEntityId<<" clips "<<scene.animations.GetCount()<<"\n";
    { wi::Archive output(path,false,false);scene.Serialize(output);if(!output.SaveFile(path))return 5;}
    DocumentEnvelope envelope;
    if (!ReadDocumentEnvelope(path + ".rmeta", envelope, error)) return fail();
    auto doc=CreateScriptDocument(project.projectId,envelope.documentId,scenePath,"shooter-range");
    ScriptLibraryAdoptionResult adoption;
    if(!ScriptLibraryService{}.AdoptEntry(project.rootPath,argv[2],"NpcMuzzleLight.lua",adoption,error))return fail();
    auto descriptor=EvaluateScriptMetadata(project.rootPath,adoption.projectSourcePath);
    if(!descriptor.succeeded)return 6;
    auto attachment=CreateScriptAttachment(ScriptScope::Entity,PersistentEntityId(scene,muzzle),adoption.binding);
    if(!ApplyScriptMetadataDefaults(descriptor.descriptor,attachment,error))return fail();
    for(auto& p:attachment.properties)if(p.name=="shooter")p.referenceId=PersistentEntityId(scene,npc);
    for(auto& p:attachment.properties){
        if(p.name=="flash")p.referenceId=PersistentEntityId(scene,flash);
        if(p.name=="tracer")p.referenceId=PersistentEntityId(scene,tracer);
    }
    doc.attachments.push_back(attachment);
    if(!WriteScriptDocument(ScriptDocumentPathForScene(path),doc,error))return fail();
    FlowDocument flow;
    flow.envelope=CreateDocumentEnvelope(project.projectId,StoryFlowDocumentType,"Content/Flow/ShooterRange.renegade-flow","shooter-range");
    FlowNode start,level,end;
    start.id=GenerateStableId();start.kind=FlowNodeKind::GameStart;start.name="Start";
    level.id=GenerateStableId();level.kind=FlowNodeKind::Level;level.name="Shooter Range";
    level.sceneAssetId=envelope.documentId;level.scenePathHint=scenePath;
    end.id=GenerateStableId();end.kind=FlowNodeKind::CompleteGame;end.name="Complete";
    flow.startNodeId=start.id;flow.nodes={start,level,end};
    FlowRoute first,last;
    first.id=GenerateStableId();first.sourceNodeId=start.id;first.outcome=GameStartOutcome;
    first.destinationNodeId=level.id;first.destinationEntry="start";
    last.id=GenerateStableId();last.sourceNodeId=level.id;last.outcome="level.complete";last.destinationNodeId=end.id;
    flow.routes={first,last};
    fs::create_directories(root/"Content/Flow");
    if (!WriteFlowDocument((root/flow.envelope.pathHint).generic_u8string(),flow,error)) return fail();
    std::ifstream input(project.descriptorPath);
    std::string line, updated;
    while(std::getline(input,line)) {
        if(line.rfind("startup_flow =",0)==0) line="startup_flow =";
        if(line.rfind("startup_flow_id =",0)==0) line="startup_flow_id =";
        if(line.rfind("startup_screen =",0)==0) line="startup_screen =";
        if(line.rfind("startup_screen_id =",0)==0) line="startup_screen_id =";
        if(line.rfind("startup_scene =",0)==0) line="startup_scene = "+scenePath;
        updated+=line+"\n";
    }
    input.close();
    std::ofstream(project.descriptorPath,std::ios::trunc)<<updated;
    std::cout<<project.descriptorPath<<'\n';
}
