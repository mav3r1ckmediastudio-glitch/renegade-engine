#include "../EngineBridge/src/PlaceableWaterfallAuthoring.h"
#include "renegade/bridge/CommandService.h"
#include "renegade/bridge/PlaceableWaterfallRenderer.h"
#include "renegade/bridge/RiverWaterwayService.h"
#include "renegade/bridge/RiverFlowRenderer.h"
#include "../cmake/RenegadeFrameScheduling.h"
#include <filesystem>
#include <iostream>
#include <string>
using namespace renegade::bridge;
using namespace renegade::bridge::placeable_waterfall;
static void Assert(bool yes,const char* msg){
    if(!yes)throw std::runtime_error(msg);
}
static void State(const wi::scene::Scene& s,const WaterfallId& id,
    const Definition& expected){
    auto e=FindWaterfallById(s,id);
    Assert(e!=wi::ecs::INVALID_ENTITY,"Stable waterfall identity not resolved");
    AuthoredWaterfall read;std::string error;
    Assert(ReadWaterfall(s,e,read,error),"Authored waterfall metadata unreadable");
    Assert(read.id==id,"Identity changed");
    Assert(read.settings.crest.x==expected.crest.x,"Crest X changed");
    Assert(read.settings.landing.z==expected.landing.z,"Landing Z changed");
    Assert(read.settings.width==expected.width,"Width changed");
    Assert(read.settings.impactSpray==expected.impactSpray,"Impact Spray changed");
    Assert(read.settings.mist==expected.mist,"Mist changed");
    Assert(read.settings.turbulence==expected.turbulence,"Turbulence changed");
    Assert(s.transforms.Contains(e)&&s.names.Contains(e),"Scene anchor missing");
    Assert(!s.objects.Contains(e)&&!s.emitters.Contains(e),"Derived visuals persisted in authoring anchor");
    Assert(EndpointsMatch(expected,BuildGeometry(read.settings)),"Saved handles lost");
    const auto landing=LandingHandle(s,e);Assert(landing!=wi::ecs::INVALID_ENTITY&&WaterfallOwner(s,landing)==e,"Persisted landing handle lost owner");
    const auto* handle=s.transforms.GetComponent(landing);Assert(std::abs(handle->translation_local.y-(expected.landing.y-expected.crest.y))<.001f,"Landing local transform diverges from authored value");

}
static void VerifyWaterIndexLifetime()
{
    using namespace wi::ecs;
    wi::scene::Scene first, second;
    const std::string fall = AuthoredMetadataKey, river = RiverConnectionMetadataKey;
    Assert(renegade::water_index::Mask(fall) == renegade::water_index::Waterfall &&
           renegade::water_index::Mask(river) == renegade::water_index::Connection,
           "The index must recognise both authoring keys");
    auto check = [&](const wi::scene::Scene& scene) {
        bool any = false;
        for (const auto& key : {fall, river}) {
            std::vector<size_t> expected, visited;
            for (size_t i = 0; i < scene.metadatas.GetCount(); ++i)
                if (scene.metadatas[i].string_values.has(key)) expected.push_back(i);
            water_metadata::Visit(scene, renegade::water_index::Mask(key),
                [&](size_t slot, unsigned) { visited.push_back(slot); return true; });
            Assert(visited == expected && water_metadata::Find(scene, key, false) == expected,
                   "Water index diverged from native membership or ECS order");
            any |= !expected.empty();
        }
        Assert(water_metadata::ContainsEither(scene, fall, river) == any,
               "Combined water membership diverged");
    };
    auto& store = first.metadatas;
    const Entity anchor = CreateEntity(), filler = CreateEntity(), both = CreateEntity();
    store.Create(filler).string_values.set("id", "x");
    store.Create(anchor).string_values.set(fall, "a");
    auto& fields = store.Create(both).string_values;
    fields.set(fall, "b");
    fields.set(river, "c");
    fields.set(river, "d");
    check(first);
    Assert(fields.get(river) == "d", "Replacing an indexed value lost the change");
    fields.erase(fall);
    check(first);
    store.Reserve(6000);
    check(first);
    store.MoveItem(2, 0);
    check(first);
    second.metadatas.Copy(store);
    check(second);
    store.GetComponent(anchor)->string_values.erase(fall);
    check(first);
    check(second);
    store.Remove_KeepSorted(filler);
    check(first);
    *store.GetComponent(anchor) = *store.GetComponent(both);
    check(first);
    store.Remove(both);
    check(first);
    store.Clear();
    store.Create(CreateEntity()).string_values.set("id", "replacement");
    check(first);
    store.Merge(second.metadatas);
    check(first);
    check(second);
    store.Clear();
    check(first);
}

static void VerifyPairedSearch(){
    wi::scene::Scene scene;
    const std::string fall = AuthoredMetadataKey;
    const std::string connection = RiverConnectionMetadataKey;
    auto matches = [&](){ return water_metadata::ContainsEither(scene, fall, connection); };
    Assert(!matches(), "Empty scene reported water metadata");
    for(size_t i=0; i<4353; ++i)
        scene.metadatas.Create(wi::ecs::CreateEntity()).string_values.set("id", "x");
    Assert(!matches(), "Unrelated identity keys reported water metadata");
    for(size_t slot : {0,255,256,4096,4352}){
        auto& fields = scene.metadatas[slot].string_values;
        fields.erase("id");
        fields.set(std::string(fall.size(), 'X'), "another key");
        Assert(!matches(), "Key length accepted without an exact match");
        fields.set(connection, "invalid");
        Assert(matches(), "Multiple keys concealed a river");
        fields.erase(connection);
        fields.erase(std::string(fall.size(), 'X'));
        fields.set(fall, "invalid");
        Assert(matches(), "Missing single authored waterfall");
        fields.erase(fall);
        fields.set(connection, "new");
        Assert(matches(), "Missing single connection after same-count native edit");
        fields.erase(connection);
        fields.set("id","x");
        Assert(!matches(), "Removed water metadata survived");
    }
    // Exercise the actual Runtime call at a fixed revision. An invalid
    // real key must reach the decoder immediately after an empty frame.
    const bool wasRequested = renegade::scheduling::Requested();
    renegade::scheduling::SetRequested(true);
    RiverFlowRenderer rivers;
    PlaceableWaterfallRenderer falls;
    std::chrono::steady_clock::time_point split;
    auto prepare = [&](){ rivers.PrepareRuntime(scene, 7, 0.016f, falls, split); };
    prepare();
    prepare();
    const auto before = falls.Status();
    auto& changed = scene.metadatas[255].string_values;
    changed.erase("id");
    changed.set(fall, "invalid");
    prepare();
    Assert(falls.Status() != before, "Paired preparation missed native waterfall edit");
    changed.erase(fall);
    changed.set("id", "x");
    prepare();
    Assert(!matches() && falls.ActiveCount() == 0 && rivers.ActiveCount() == 0,
        "Unexpected water after deleting the key");
    renegade::scheduling::SetRequested(wasRequested);
    scene.metadatas[4352].string_values.set(connection, "new");
    scene.metadatas.Remove(scene.metadatas.GetEntity(11));
    Assert(matches(), "Compaction lost a connection");
    scene.metadatas.Clear();
    Assert(!matches(), "Stale result after clear");
}
static void VerifyWaterDiscovery(wi::scene::Scene& scene){
    wi::jobsystem::Initialize(4);
    VerifyWaterIndexLifetime();
    VerifyPairedSearch();
    constexpr size_t count=4353;
    std::vector<wi::ecs::Entity> filler;
    for(size_t i=0;i<count;++i){
        auto e=wi::ecs::CreateEntity();
        filler.push_back(e);
        scene.metadatas.Create(e).string_values.set("unrelated","value");
    }
    const std::string key=RiverConnectionMetadataKey;
    auto check=[&](){
        std::vector<size_t> expected;
        for(size_t i=0;i<scene.metadatas.GetCount();++i)
            if(scene.metadatas[i].string_values.has(key))expected.push_back(i);
        for(bool workers:{false,true})
            Assert(water_metadata::Find(scene,key,workers)==expected,"Live river membership or ECS order changed");
    };
    check();
    for(auto i:{4096,256,255,0,4352}){
        auto& values=scene.metadatas.GetComponent(filler[i])->string_values;
        values.erase("unrelated");
        values.set(key,"A");
    }
    check();
    // Swap a key to another entity without changing component or key counts.
    auto& old=scene.metadatas.GetComponent(filler[256])->string_values;
    auto& next=scene.metadatas.GetComponent(filler[257])->string_values;
    old.erase(key);old.set("unrelated","value");
    next.erase("unrelated");next.set(key,"B");
    check();
    scene.metadatas.Remove(filler[1]);
    scene.metadatas.Create(filler[1]).string_values.set(key,"C");
    check();

    std::string error;
    std::vector<AuthoredWaterfall> serial,parallel;
    Assert(EnumerateWaterfalls(scene,serial,error) && serial.size()==2,"Missing authored waterfalls");
    Assert(EnumerateWaterfalls(scene,parallel,error,true) && parallel.size()==serial.size(),
           "Parallel waterfall enumeration failed");
    for(size_t i=0;i<serial.size();++i)
        Assert(serial[i].id==parallel[i].id && serial[i].entity==parallel[i].entity,
               "Waterfall identity or order changed");
    auto& values=scene.metadatas.GetComponent(serial.back().entity)->string_values;
    auto original=values.get(AuthoredMetadataKey);
    values.set(AuthoredMetadataKey,"unsupported");
    Assert(!EnumerateWaterfalls(scene,parallel,error,true) && parallel.size()==2,
           "Invalid edit escaped live validation or replaced caller data");
    values.erase(AuthoredMetadataKey);
    Assert(EnumerateWaterfalls(scene,parallel,error,true) && parallel.size()==1,
           "Deleted waterfall persisted");
    values.set(AuthoredMetadataKey,original);
    Assert(EnumerateWaterfalls(scene,parallel,error,true) && parallel.size()==2,
           "Restored waterfall missing");
}
int main(int argc,char** argv){
 try{
    const auto destination=argc>1?std::filesystem::u8path(argv[1]):
        (std::filesystem::temp_directory_path()/"renegade-g13d-authoring-test.wiscene");
    std::filesystem::create_directories(destination.parent_path());
    if(argc>2&&std::string(argv[2])=="--read"){
        wi::Archive disk(destination.generic_string(),true);
        Assert(disk.IsOpen(),"Saved WISCENE archive absent");
        wi::scene::Scene loaded;
        loaded.Serialize(disk);
        std::vector<AuthoredWaterfall> fromDisk;std::string err;
        Assert(EnumerateWaterfalls(loaded,fromDisk,err)&&fromDisk.size()==2,
              "Separate-process WISCENE record enumeration failed");
        bool editedFound=false,originalFound=false;
        for(const auto& record:fromDisk){
            if(record.settings.width==8.25f&&record.settings.impactSpray==2.f
               &&record.settings.landing.z==-2.25f)editedFound=true;
            if(record.settings.width==5.7f&&record.settings.impactSpray==1.35f
               &&record.settings.crest.x==-3.f)originalFound=true;
        }
        Assert(editedFound&&originalFound,"Native file lost waterfall edits");
        std::cout<<"G13D_WATERFALL_SEPARATE_PROCESS_REOPEN_PASS instances=2 "
                   "native_wiscene=1"<<std::endl;
        return 0;
    }
    wi::scene::Scene scene;
    auto transient=scene.Entity_CreateTransform("__renegade_internal_waterfall_test");scene.metadatas.Create(transient).string_values.set("renegade.waterfall.generated.v1","test");
    auto unrelated=scene.Entity_CreateTransform("Unrelated");RemoveGeneratedWaterfallVisuals(scene);Assert(!scene.transforms.Contains(transient)&&scene.transforms.Contains(unrelated),"Generated cleanup damaged scene ownership");
    CommandService commands;
    Definition initial;
    initial.crest={-3,14,7};initial.landing={4,0,8};
    initial.width=5.7f;initial.mist=.8f;initial.impactSpray=1.35f;
    auto create=MakeCreateWaterfallCommand(scene,initial);
    const auto id=create->Id();
    Assert(commands.Execute(std::move(create)),"Create waterfall failed");
    State(scene,id,initial);
    std::vector<AuthoredWaterfall> list;std::string error;
    Assert(EnumerateWaterfalls(scene,list,error)&&list.size()==1,"Waterfall enumeration failed");
    Definition edited=initial;
    edited.crest.x=8.5f;edited.landing.z=-2.25f;
    edited.width=8.25f;edited.impactSpray=2.f;edited.mist=.5f;
    edited.turbulence=1.5f;
    Assert(commands.Execute(MakeEditWaterfallCommand(scene,id,edited)),
           "Editing selected waterfall failed");
    State(scene,id,edited);
    Assert(commands.Undo(),"Undo edit failed");
    State(scene,id,initial);
    Assert(commands.Redo(),"Redo edit failed");
    State(scene,id,edited);
    Definition invalid=edited;invalid.impactSpray=10.f;
    Assert(!commands.Execute(MakeEditWaterfallCommand(scene,id,invalid)),
           "Invalid edit should fail without altering stored state");
    State(scene,id,edited);
    Assert(commands.Execute(MakeRemoveWaterfallCommand(scene,id)),
           "Deleting waterfall failed");
    Assert(FindWaterfallById(scene,id)==wi::ecs::INVALID_ENTITY,"Remove leaves hidden waterfall");
    Assert(commands.Undo(),"Undo delete failed");
    State(scene,id,edited);
    Assert(commands.Redo(),"Redo delete failed");
    Assert(FindWaterfallById(scene,id)==wi::ecs::INVALID_ENTITY,"Redo delete failed");
    Assert(commands.Undo(),"Final restore failed");
    State(scene,id,edited);
    auto another=MakeCreateWaterfallCommand(scene,initial);
    auto anotherId=another->Id();
    Assert(anotherId!=id&&commands.Execute(std::move(another)),"Second independent waterfall failed");
    Assert(EnumerateWaterfalls(scene,list,error)&&list.size()==2,"Multiple waterfalls not enumerated");
    // Both independent records are in ordinary WISCENE metadata and transforms,
    // NOT a separate unsynchronised editor sidecar.
    // Exercise native in-memory archive before writing a real file; no rendering
    // context is needed for the editor's metadata-only transform anchor.
    wi::Archive memory;
    scene.Serialize(memory);
    Assert(memory.SaveFile(destination.generic_string()),"Unable to persist WISCENE archive");
    wi::scene::Scene fresh;
    memory.SetReadModeAndResetPos(true);
    fresh.Serialize(memory);
    // No GPU/device is attached to this headless archive test: authoring
    // metadata is validated before runtime scene hydration.
    State(fresh,id,edited);
    wi::scene::Scene diskScene;
    {wi::Archive disk(destination.generic_string(),true);
       Assert(disk.IsOpen(),"Unable to reopen native WISCENE from disk");
       diskScene.Serialize(disk);}
    State(diskScene,id,edited);
    State(diskScene,anotherId,initial);
    State(fresh,anotherId,initial);
    // The in-memory command history should not be reused for a newly loaded scene.
    CommandService reopenedCommands;
    auto reopenedEdit=edited;reopenedEdit.impactSpray=0;
    Assert(reopenedCommands.Execute(MakeEditWaterfallCommand(fresh,id,reopenedEdit)),
           "Freshly reopened waterfall cannot be edited");
    State(fresh,id,reopenedEdit);
    Assert(reopenedCommands.Undo(),"Fresh-scene Undo failed");
    State(fresh,id,edited);
    // Check unsupported future schema is rejected without corrupting caller.
    auto entity=FindWaterfallById(fresh,id);
    auto* m=fresh.metadatas.GetComponent(entity);
    const auto original=m->string_values.get(AuthoredMetadataKey);
    m->string_values.set(AuthoredMetadataKey,"RENEGADE_WATERFALL_V2 1 2 3");
    AuthoredWaterfall record;
    Assert(!ReadWaterfall(fresh,entity,record,error),"Unknown version silently accepted");
    m->string_values.set(AuthoredMetadataKey,original);
    Assert(EnumerateWaterfalls(fresh,list,error)&&list.size()==2,"Schema rejection corrupted records");
    // No duplicate persistent identifiers or render-derived components.
    wi::ecs::Entity duplicate=wi::ecs::INVALID_ENTITY;
    Assert(!CreateWaterfall(fresh,edited,id,duplicate,error),"Duplicate scene ID allowed");
    VerifyWaterDiscovery(fresh);
    std::cout<<"G13D_WATERFALL_AUTHORING_PASS create=1 edit=1 delete=1 undo=1 redo=1 "
      <<"native_scene_save_reopen=1 handles=2 impact_slider=1 instances=2 "
      <<"no_sidecar=1 no_derived_gpu_assets=1"<<std::endl;
    return 0;
 }catch(const std::exception& ex){
    std::cerr<<"G13D_WATERFALL_AUTHORING_FAIL "<<ex.what()<<std::endl;
    return 1;
 }
}
