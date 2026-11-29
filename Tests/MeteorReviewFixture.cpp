#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/ScriptLibraryService.h"
#include "renegade/bridge/ScriptMetadataService.h"
#include "renegade/bridge/FlowService.h"
#include <filesystem>
#include <fstream>

#include <iostream>

namespace fs = std::filesystem;
using namespace renegade::bridge;

int main(int argc, char** argv)
{
    if (argc != 3 || fs::exists(fs::u8path(argv[1]))) return 2;
    fs::create_directories(fs::u8path(argv[1]));
    ProjectService projects;
    if (!projects.CreateStoryFlowProject(argv[1], "Meteor Range")) {
        std::cerr << projects.LastError(); return 3;
    }
    const auto project = projects.CurrentProject();
    const auto root = fs::u8path(project.rootPath);
    const std::string scenePath = "Content/Scenes/Starter.wiscene";
    const auto path = (root / scenePath).generic_u8string();
    std::string error;
    auto fail = [&] { std::cerr << error << '\n'; return 1; };
    wi::scene::Scene scene;
    { wi::Archive input(path, true, false); scene.Serialize(input); }
    TransformState spawn;
    spawn.translation = {0, 2, 0};
    CreatePlayerStartCommand player(scene, spawn);
    if (!player.Execute()) return 4;
    const auto cube=[&](const char* name,XMFLOAT3 position,XMFLOAT3 half,XMFLOAT4 colour){
        const auto material=scene.Entity_CreateMaterial(std::string(name)+" material");auto* surface=scene.materials.GetComponent(material);surface->baseColor=colour;surface->roughness=.9f;
        const auto meshId=wi::ecs::CreateEntity();auto& mesh=scene.meshes.Create(meshId);
        mesh.vertex_positions={{-half.x,-half.y,-half.z},{half.x,-half.y,-half.z},{half.x,half.y,-half.z},{-half.x,half.y,-half.z},
            {-half.x,-half.y,half.z},{half.x,-half.y,half.z},{half.x,half.y,half.z},{-half.x,half.y,half.z}};
        mesh.vertex_normals.resize(8,{0,1,0});mesh.indices={0,2,1,0,3,2,4,5,6,4,6,7,0,1,5,0,5,4,3,7,6,3,6,2,0,4,7,0,7,3,1,2,6,1,6,5};
        mesh.subsets.resize(1);mesh.subsets[0].materialID=material;mesh.subsets[0].indexCount=36;
        const auto object=scene.Entity_CreateObject(name);scene.objects.GetComponent(object)->meshID=meshId;
        auto* transform=scene.transforms.GetComponent(object);transform->Translate(position);transform->UpdateTransform();
        auto& body=scene.rigidbodies.Create(object);body.mass=0;body.shape=wi::scene::RigidBodyPhysicsComponent::BOX;body.box.halfextents=half;
        if(!AssignNewPersistentEntityId(scene,object,error))throw std::runtime_error(error);return object;
    };
    cube("Range floor", {0,-.15f,16}, {40,.15f,48}, {.23f,.22f,.19f,1});
    for (float x : {-6.f, 6.f}) {
        for (float z : {8.f,16.f,24.f})
            cube("Range marker", {x,.9f,z}, {.15f,.9f,.15f}, {.75f,.46f,.13f,1});
    }
    const auto landing = scene.Entity_CreateTransform("Meteor landing point");
    scene.transforms.GetComponent(landing)->Translate(XMFLOAT3{-5,.4f,29});
    scene.transforms.GetComponent(landing)->UpdateTransform();
    if (!AssignNewPersistentEntityId(scene, landing, error)) return fail();
    { wi::Archive output(path, false, false); scene.Serialize(output); if (!output.SaveFile(path)) return 5; }

    DocumentEnvelope envelope;
    if (!ReadDocumentEnvelope(path + ".rmeta", envelope, error)) return fail();
    auto doc = CreateScriptDocument(project.projectId, envelope.documentId, scenePath, "meteor-range");
    ScriptLibraryAdoptionResult adoption;
    if (!ScriptLibraryService{}.AdoptEntry(project.rootPath, argv[2], "MeteorStrike.lua", adoption, error)) return fail();
    auto descriptor = EvaluateScriptMetadata(project.rootPath, adoption.projectSourcePath);
    if (!descriptor.succeeded) { std::cerr << "Meteor metadata rejected"; return 6; }
    auto attachment = CreateScriptAttachment(ScriptScope::Entity, PersistentEntityId(scene,landing), adoption.binding);
    if (!ApplyScriptMetadataDefaults(descriptor.descriptor, attachment, error)) return fail();
    // Frame the diagonal approach from player start.
    for (auto& property : attachment.properties) {
        if (property.name == "offset") {
            property.x = 35; property.y = 21; property.z = 21;
        }
    }
    doc.attachments.push_back(attachment);
    ScriptSourceBinding control;
    control.sourceId = GenerateStableId();
    control.sourcePath = "Content/Scripts/MeteorRangeControl.lua";
    std::ofstream(root / control.sourcePath) << R"LUA(
return {
    on_start = function(self) self.delay = 3 end,
    on_update = function(self,dt)
        if self.delay then
            self.delay = self.delay - dt
            if self.delay <= 0 then self.delay = nil; renegade.events.emit("strike","") end
        end
        renegade.ui.show_prompt("Meteor range  |  Press Interact to call a strike")
        if renegade.input.was_pressed("interact") then renegade.events.emit("strike","") end
    end
}
)LUA";
    auto trigger = CreateScriptAttachment(ScriptScope::Level, {}, control);
    trigger.presentation = ScriptPresentation::GlobalScript;
    doc.attachments.push_back(trigger);
    if (!WriteScriptDocument(ScriptDocumentPathForScene(path), doc, error)) return fail();
    FlowDocument flow;
    flow.envelope=CreateDocumentEnvelope(project.projectId,StoryFlowDocumentType,"Content/Flow/MeteorRange.renegade-flow","meteor-range");
    FlowNode start,level,end;
    start.id=GenerateStableId();start.kind=FlowNodeKind::GameStart;start.name="Start";
    level.id=GenerateStableId();level.kind=FlowNodeKind::Level;level.name="Meteor Range";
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
        if(line.rfind("startup_flow =",0)==0) line="startup_flow = "+flow.envelope.pathHint;
        if(line.rfind("startup_flow_id =",0)==0) line="startup_flow_id = "+flow.envelope.documentId;
        updated+=line+"\n";
    }
    input.close();
    std::ofstream(project.descriptorPath,std::ios::trunc)<<updated;
    std::cout<<project.descriptorPath<<'\n';
}
