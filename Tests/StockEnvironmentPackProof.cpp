#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/CommandService.h"
#include "renegade/bridge/CollisionService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/StockVehiclePrefab.h"
#include "renegade/bridge/VehiclePhysicsService.h"
#include "renegade/bridge/FlightVehicleService.h"
#include "renegade/bridge/SceneAssemblyService.h"
#include "renegade/bridge/SceneDocumentService.h"
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace renegade::bridge;
namespace fs = std::filesystem;

static void Check(bool ok, const std::string& detail)
{
    if (!ok) throw std::runtime_error(detail);
}

static void Save(wi::scene::Scene& scene, const std::string& path)
{
    wi::Archive archive(path, false, false);
    scene.Serialize(archive);
    Check(archive.SaveFile(path), "Could not save scene.");
}

static void VerifyVehicles(const fs::path& root, const fs::path& library, const std::string& seed)
{
    const std::vector<std::pair<std::string,PlayerVehicleMode>> vehicles = {
        {"Workshop Van",PlayerVehicleMode::Ground}, {"Kestrel",PlayerVehicleMode::FixedWing},
        {"Bastion",PlayerVehicleMode::Tracked}, {"Merlin",PlayerVehicleMode::Helicopter},
        {"Oriole",PlayerVehicleMode::Spacecraft}, {"Vesper",PlayerVehicleMode::PhysicalVTOL}};
    for (const auto& [name,mode] : vehicles) {
        ProjectService projects;
        Check(projects.CreateProject(root.generic_u8string(), name, seed), projects.LastError());
        const auto project = projects.CurrentProject();
        const auto selection = library / (name + ".rvehicle");
        const auto first = AdoptStockVehiclePrefab(library, selection, project.rootPath, project.projectId);
        Check(first.succeeded && first.committed, name + ": " + first.error);
        const auto repeat = AdoptStockVehiclePrefab(library, selection, project.rootPath, project.projectId);
        Check(repeat.succeeded && !repeat.committed && repeat.assetId == first.assetId, name + ": repeat adoption");
        wi::scene::Scene scene;
        wi::Archive input(seed, true);
        scene.Serialize(input);
        CreatorAssetWorkflowService workflow;
        for (int i = 0; i < 2; ++i) {
            auto prepared = workflow.PrepareModelPlacement(project.rootPath, project.projectId, first.assetId);
            Check(prepared.IsReady(), prepared.Result().error);
            const auto* payload = prepared.PeekScene();
            Check(payload->rigidbodies.GetCount() == 1 && payload->objects.GetCount() > 0, name + ": unexpected scenery");
            PlaceReusableModelCommand place(scene, prepared.ReleaseScene(), first.assetId,
                {11.f + 14.f*i, 0, 9.f}, 1, name);
            Check(place.Execute(), name + ": placement");
            place.Undo();
            Check(place.Execute(), name + ": redo");
        }
        Save(scene, projects.StartupScenePath());
        if (mode == PlayerVehicleMode::Ground) {
            const auto start = ResolvePlayerStart(scene);
            auto* view = scene.transforms.GetComponent(start.start.entity);
            Check(view != nullptr,"Van side view needs a player start");
            view->ClearTransform();
            view->RotateRollPitchYaw(XMFLOAT3(0,-2.05f,0));
            view->Translate(XMFLOAT3(16.8f,.1f,12.f));
            view->UpdateTransform();
            Save(scene,(fs::u8path(projects.StartupScenePath()).parent_path()/"VanSideView.wiscene").generic_u8string());
        }
        auto opened = PrepareWickedSceneOpen(projects.StartupScenePath());
        Check(opened.IsReady(), opened.Error());
        auto& reopened = *opened.MutablePreparedScene();
        std::set<int> positions;
        for (size_t i = 0; i < reopened.rigidbodies.GetCount(); ++i) {
            const auto chassis = reopened.rigidbodies.GetEntity(i);
            if (GetPlayerVehicleMode(reopened, chassis) != mode) continue;
            const auto world = AssemblyWorldMatrix(reopened, chassis);
            positions.insert(int(std::round(XMVectorGetX(world.r[3]))));
            Check(XMVectorGetY(world.r[3]) > .1f, name + ": ride height");
            if (mode == PlayerVehicleMode::Ground) {
                const auto& car = reopened.rigidbodies[i].vehicle;
                for (auto wheel : {car.wheel_entity_front_left, car.wheel_entity_front_right,
                                   car.wheel_entity_rear_left, car.wheel_entity_rear_right})
                    Check(reopened.Entity_IsDescendant(wheel, chassis), name + ": wheel bound to wrong instance");
            }
        }
        Check(positions == std::set<int>{11,25}, name + ": independent chassis after reopen");
        // Repeat the Studio Save Prefab path and place the result on a raised floor.
        const auto chassisFor = [&](const wi::scene::Scene& s) {
            for (size_t i = 0; i < s.rigidbodies.GetCount(); ++i) {
                const auto entity = s.rigidbodies.GetEntity(i);
                if (GetPlayerVehicleMode(s, entity) == mode) return entity;
            }
            return wi::ecs::INVALID_ENTITY;
        };
        const auto original = chassisFor(reopened);
        const float clearance = XMVectorGetY(AssemblyWorldMatrix(reopened, original).r[3]);
        StableId savedId;
        std::string saveError;
        const bool savedOk = SaveSceneAssemblyPrefab(project.rootPath, project.projectId, reopened, {original},
            "Creator Vehicle", savedId, saveError);
        Check(savedOk, name + ": " + saveError);
        auto saved = workflow.PrepareModelPlacement(project.rootPath, project.projectId, savedId);
        Check(saved.IsReady(), saved.Result().error);
        wi::scene::Scene raised;
        PlaceReusableModelCommand placeRaised(raised, saved.ReleaseScene(), savedId, {2,7,3}, 1, "Creator Vehicle");
        Check(placeRaised.Execute(), name + ": saved vehicle could not be placed");
        const auto raisedBody = chassisFor(raised);
        Check(raisedBody != wi::ecs::INVALID_ENTITY &&
            std::abs(XMVectorGetY(AssemblyWorldMatrix(raised, raisedBody).r[3]) - (7.f + clearance)) < .005f,
            name + ": resaving changed the ground clearance");

        wi::physics::SetSimulationEnabled(true);
        for (int frame=0; frame<90; ++frame) reopened.Update(1.f/60.f);
        for (size_t i=0; i<reopened.rigidbodies.GetCount(); ++i) {
            const auto e = reopened.rigidbodies.GetEntity(i);
            if (GetPlayerVehicleMode(reopened,e) != mode) continue;
            auto& body = reopened.rigidbodies[i];
            Check(body.physicsobject != nullptr, name + ": no live chassis");
            const auto world = reopened.transforms.GetComponent(e)->GetPosition();
            const auto physics = wi::physics::GetPosition(body);
            std::cout << name << " parked visual (" << world.x << "," << world.y << "," << world.z
                      << ") physics (" << physics.x << "," << physics.y << "," << physics.z << ")" << std::endl;
            Check(std::min(std::abs(world.x-11),std::abs(world.x-25)) < 1 && std::abs(world.z-9) < 1 &&
                  std::abs(world.x-physics.x) < .3f && std::abs(world.z-physics.z) < .3f, name + ": displaced live chassis");
        }
        if (mode == PlayerVehicleMode::Ground) {
            auto chassis = reopened.Entity_FindByName("Workshop Van Chassis");
            auto* body = reopened.rigidbodies.GetComponent(chassis);
            Check(body && body->IsVehicle(), "Van lost its driveable chassis on normal scene open");
            const auto& car = body->vehicle;
            const auto measure = [&](const char* label) {
                float maxOffset = 0;
                for (const auto wheel : {car.wheel_entity_front_left,car.wheel_entity_front_right,
                                         car.wheel_entity_rear_left,car.wheel_entity_rear_right}) {
                    const auto* wheelPose = reopened.transforms.GetComponent(wheel);
                    const auto mount = AssemblyWorldMatrix(reopened,wheel).r[3];
                    const auto delta = wheelPose->GetPositionV() - mount;
                    maxOffset = std::max(maxOffset, XMVectorGetX(XMVector3Length(delta)));
                }
                std::cout << "Van " << label << " largest axle-to-mount distance " << maxOffset << std::endl;
                Check(maxOffset < .18f, "Van wheels visibly outside their authored arches");
            };
            measure("parked");
            for (int frame=0;frame<150;++frame) {
                Check(DrivePhysicsVehicle(reopened,chassis,1.f,0.f,0.f,0.f),"Van drive input");
                reopened.Update(1.f/60.f);
            }
            measure("driving");
        }
        std::cout << name << ": two editable vehicle placements reopened" << std::endl;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4) return 2;
    const std::string mode = argc == 4 ? argv[3] : "canopy";
    const bool docks = mode == "docks", fullCastle = mode == "castle-full";
    const bool castle = mode == "castle" || fullCastle;
    const bool vehicles = mode == "vehicles";
    const bool profile = mode == "profile-project";
    const bool house = mode == "round-house";
    if (!vehicles && !docks && !castle && !house && !profile && mode != "canopy") return 2;
    const std::string pack = castle ? "Moonlit Ruins" : docks ? "Medieval Docks" : "Canopy Village";
    const auto root = fs::absolute(fs::u8path(argv[1]));
    const auto library = fs::absolute(fs::u8path(argv[2]));
    try
    {
        fs::create_directories(root);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"RenegadeStockModelProof";
        RegisterClassW(&wc);
        auto window = CreateWindowW(wc.lpszClassName, L"Environment pack verification",
            WS_OVERLAPPEDWINDOW, 0, 0, 96, 96, nullptr, nullptr, wc.hInstance, nullptr);
        wi::Application app;
        app.allow_hdr = false;
        app.SetWindow(window);
        wi::initializer::InitializeComponentsImmediate();
        struct Drain { ~Drain(){ while(wi::renderer::IsPipelineCreationActive()) Sleep(10);
            wi::graphics::GetDevice()->WaitForGPU(); } } drain;
        if (profile)
        {
            ProjectMetadata project;
            std::string error;
            Check(ProjectService().InspectProject(library.u8string(),project,error),error);
            CreatorAssetWorkflowService workflow;
            for (int i=0;i<3;++i)
            {
                const auto begin=std::chrono::steady_clock::now();
                AssetCatalogue catalog;
                Check(workflow.BuildCatalogueSnapshot(project.rootPath,project.projectId,catalog,error),error);
                auto end=std::chrono::steady_clock::now();
                const auto ms=[](auto d){return std::chrono::duration<double,std::milli>(d).count();};
                auto file=std::find_if(catalog.entries.begin(),catalog.entries.end(),[](const auto& entry){
                    return fs::u8path(entry.projectRelativePath).filename()=="P03_Two_Storey_Round_House.rasset";});
                Check(file!=catalog.entries.end(),"round house unavailable");
                auto ready=workflow.PrepareModelPlacement(project.rootPath,project.projectId,file->assetId);
                Check(ready.IsReady(),ready.Result().error);
                std::cout<<"sample "<<i<<" catalogue_ms="<<ms(end-begin)<<" placement_ms="<<ms(std::chrono::steady_clock::now()-end)
                         <<" entries="<<catalog.entries.size()<<" collision_bodies="<<ready.PeekScene()->rigidbodies.GetCount()<<std::endl;
            }
            return 0;
        }
        wi::scene::Scene scene;
        Check(CreateEnvironment(scene, WeatherState{}, "Environment") != wi::ecs::INVALID_ENTITY, "Missing sky");
        if (vehicles) {
            auto& sky = scene.weathers[0];
            sky.SetRealisticSky(false);
            sky.ambient = {.23f,.24f,.26f};
            sky.horizon = {.68f,.76f,.82f};
            sky.zenith = {.23f,.42f,.64f};
        }
        const auto sun = scene.Entity_CreateLight("Sun", {0,8,0}, {1,.94f,.85f}, vehicles ? 2.4f : 3.f, 100,
            wi::scene::LightComponent::DIRECTIONAL);
        scene.transforms.GetComponent(sun)->RotateRollPitchYaw(XMFLOAT3(.85f,-.4f,0));
        scene.transforms.GetComponent(sun)->UpdateTransform();
        const auto cam = scene.Entity_CreateCamera("Canopy view", 1280, 720);
        auto* pose = scene.transforms.GetComponent(cam);
        pose->MatrixTransform(XMMatrixInverse(nullptr, XMMatrixLookAtLH(XMVectorSet(23,13,-28,1),
            XMVectorSet(0,8,0,1), XMVectorSet(0,1,0,0))));
        pose->UpdateTransform();
        scene.cameras.GetComponent(cam)->TransformCamera(*pose);
        const auto seed = (root / "Seed.wiscene").generic_u8string();
        if (castle || vehicles)
        {
            const auto floor = scene.Entity_CreateCube("Doorway test floor");
            if (vehicles) scene.materials.GetComponent(floor)->SetBaseColor({.16f,.18f,.2f,1});
            auto& pose = *scene.transforms.GetComponent(floor);
            pose.Scale(vehicles ? XMFLOAT3(250,.5f,250) : XMFLOAT3(30,.5f,30));
            pose.Translate(XMFLOAT3(0,-.5f,0));
            pose.UpdateTransform();
            auto& body = scene.rigidbodies.Create(floor);
            body.mass = 0;
            body.shape = wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
        }
        if (docks || castle || vehicles || house)
        {
            TransformState start;
            start.translation = house ? XMFLOAT3(2.7f,.15f,0) : vehicles ? XMFLOAT3(13.8f,.15f,9) : castle ? XMFLOAT3(0,.15f,-2) : XMFLOAT3(1,.10f,.65f);
            CreatePlayerStartCommand marker(scene, start);
            Check(marker.Execute(), "Could not place the walkthrough start");
        }
        Save(scene, seed);
        if (vehicles) { VerifyVehicles(root, library, seed); return 0; }
        ProjectService projects;
        projects.Initialize((root / "recents.json").generic_u8string());
        Check(projects.CreateProject(root.generic_u8string(), castle ? "CastleReview" : docks ? "DockReview" : "CanopyReview", seed), projects.LastError());
        const auto project = projects.CurrentProject();
        using Layout = std::vector<std::pair<std::string,XMFLOAT3>>;
        const Layout entries = house ? Layout{{"Buildings/P03_Two_Storey_Round_House",{0,0,0}}} : fullCastle ? Layout{{"Assemblies/Ashenward Castle", {0,0,0}}} : castle ? Layout{
            {"Modules/Portal SixMetre Intact", {0,0,0}},
            {"Modules/Wall SixMetre Intact", {5.5f,0,0}},
            {"Assemblies/West watchtower", {-18,0,22}},
            {"Assemblies/Ruined Chapel", {18,0,27}},
            {"Assemblies/Bailey Ascent", {0,0,12}}
        } : docks ? Layout{
            {"Modules/Deck 2x4", {0,0,0}}, {"Modules/Deck 2x2", {0,0,4}},
            {"Modules/Cargo Crate Small", {-3,0,4}},
            {"Assemblies/Enterable Warehouse 4x6", {5,0,3}},
            {"Assemblies/Headland Windmill with Machinery", {-9,0,14}}
        } : Layout{
            {"Modules/CV_Access_RusticRamp90_Rise150", {11,0,-6}},
            {"Buildings/P01_Cottage", {-13,0,-3}},
            {"Trees/T04_Towering_Conifer_D", {-12,0,11}},
            {"Treehouses/I01_Round_Lodge_on_Porch_Oak", {2,0,0}}
        };
        std::set<StableId> ids;
        std::string error;
        CreatorAssetWorkflowService workflow;
        for (const auto& [relative, position] : entries)
        {
            const auto recipe = library / pack / (relative + ".rmodel");
            auto first = AdoptStockEnvironmentModel(library, recipe, project.rootPath, project.projectId);
            Check(first.succeeded, relative + ": " + first.error);
            auto again = AdoptStockEnvironmentModel(library, recipe, project.rootPath, project.projectId);
            Check(again.succeeded && again.assetId == first.assetId && !again.committed, "Repeat adoption: " + again.error);
            AssetCatalogue catalogue;
            Check(workflow.BuildCatalogueSnapshot(project.rootPath, project.projectId, catalogue, error), error);
            auto card = std::find_if(catalogue.entries.begin(), catalogue.entries.end(),
                [&](const auto& item){ return item.assetId == first.assetId; });
            Check(card != catalogue.entries.end() && CanPlaceCreatorModelAsset(*card), "Missing placeable browser card");
            auto prepared = workflow.PrepareModelPlacement(project.rootPath, project.projectId, first.assetId);
            Check(prepared.IsReady(), prepared.Result().error);
            auto* model = prepared.PeekScene();
            if (docks && relative != "Assemblies/Headland Windmill with Machinery")
                Check(model->rigidbodies.GetCount() > 0, "Missing collision on " + relative);
            if (docks && relative == "Assemblies/Headland Windmill with Machinery")
                Check(model->animations.GetCount() > 0, "Lost windmill animation");
            if (castle)
            {
                bool parallax = false, hiddenRamp = false;
                for (size_t i = 0; i < model->materials.GetCount(); ++i)
                {
                    const auto& material = model->materials[i];
                    if (material.shaderType == wi::scene::MaterialComponent::SHADERTYPE_PBR_PARALLAXOCCLUSIONMAPPING)
                        parallax |= material.textures[wi::scene::MaterialComponent::DISPLACEMENTMAP].resource.IsValid();
                }
                for (size_t i = 0; i < model->objects.GetCount(); ++i)
                    hiddenRamp |= !model->objects[i].IsRenderable() && model->rigidbodies.Contains(model->objects.GetEntity(i));
                Check(model->rigidbodies.GetCount() > 0, "Missing castle collision: " + relative);
                if (relative.find("Bailey Ascent") == std::string::npos)
                    Check(parallax, "Missing original masonry height map: " + relative);
                if (fullCastle || relative.find("watchtower") != std::string::npos || relative.find("Bailey Ascent") != std::string::npos)
                    Check(hiddenRamp, "Missing hidden stair collider: " + relative);
            }
            size_t textures = 0;
            for (size_t i=0; i<model->materials.GetCount(); ++i)
                for (const auto& t : model->materials[i].textures)
                    if (!t.name.empty())
                    {
                        Check(t.resource.IsValid() && t.resource.GetTexture().IsValid(), "Texture: " + t.name);
                        Check(fs::is_regular_file(fs::u8path(t.name)), "Missing portable texture: " + t.name);
                        ++textures;
                    }
            Check(textures && model->objects.GetCount(), "No textured objects in " + relative);
            std::cout << relative << " objects=" << model->objects.GetCount() << " bound_maps=" << textures << std::endl;
            PlaceReusableModelCommand place(scene, prepared.ReleaseScene(), first.assetId, position, 1, recipe.stem().u8string());
            Check(place.Execute(), "Initial placement failed");
            place.Undo();
            Check(place.Execute(), "Redo placement failed");
            ids.insert(first.assetId);
        }
        Save(scene, projects.StartupScenePath());
        wi::scene::Scene reopened;
        wi::Archive reopenedArchive(projects.StartupScenePath(), true);
        reopened.Serialize(reopenedArchive);
        std::vector<ReusableAssetInstanceRecord> instances;
        Check(InspectReusableAssetInstances(reopened, instances, error), error);
        Check(instances.size() == ids.size(), "Unexpected instance count after reopen");
        for (const auto& i : instances) Check(ids.erase(i.assetId) == 1, "Unexpected asset ID");
        Check(ids.empty(), "Lost placed asset");
        if (house)
        {
            wi::physics::SetSimulationEnabled(true);
            for (int frame=0;frame<8;++frame) reopened.Update(1.f/60.f);
            size_t walls=0, floors=0, stairs=0, openings=0;
            XMFLOAT3 floorPoint{}, wallDirection{}, exteriorDirection{};
            float exteriorWallRadius=0;
            const auto hitName=[&](const XMFLOAT3& origin,const XMFLOAT3& dir,float distance) {
                auto hit=wi::physics::Intersects(reopened,wi::primitive::Ray(origin,dir,0,distance));
                const auto* name=reopened.names.GetComponent(hit.entity);
                return name ? name->name : std::string{};
            };
            for (int n=0;n<72;++n)
            {
                const auto angle=n*DirectX::XM_2PI/72.f;
                const float x=std::cos(angle), z=std::sin(angle);
                const auto wall=hitName({5*x,1.3f,5*z},{-x,0,-z},2.2f);
                if (wall.find("Wall")!=std::string::npos) { ++walls; wallDirection={x,0,z}; }
                if (!exteriorWallRadius)
                {
                    const auto hit=wi::physics::Intersects(reopened,wi::primitive::Ray(
                        XMFLOAT3(8*x,1.25f,8*z),XMFLOAT3(-x,0,-z),0,5.3f));
                    const auto* target=reopened.names.GetComponent(hit.entity);
                    if (target && target->name.find("Wall")!=std::string::npos &&
                        hitName({8*x,.45f,8*z},{-x,0,-z},5.3f).find("Wall")!=std::string::npos)
                    {
                        exteriorWallRadius=hit.position.x*x+hit.position.z*z;
                        exteriorDirection={x,0,z};
                    }
                }
                if (wall.empty()) ++openings;
                const auto floor=hitName({2.8f*x,3.8f,2.8f*z},{0,-1,0},1.2f);
                if (floor.find("Floor")!=std::string::npos) { ++floors; floorPoint={2.8f*x,3.4f,2.8f*z}; }
            }
            // Probe the actual tread positions on each of the three curved stair
            // modules. A ray from above the eaves can hit the roof or decking first.
            for (size_t i=0;i<reopened.objects.GetCount();++i)
            {
                const auto entity=reopened.objects.GetEntity(i);
                const auto* name=reopened.names.GetComponent(entity);
                if (!name || name->name.find("Stair")==std::string::npos) continue;
                const auto* mesh=reopened.meshes.GetComponent(reopened.objects[i].meshID);
                const auto world=reopened.transforms.GetComponent(entity)->GetWorldMatrix();
                for (size_t j=0;mesh && j+2<mesh->indices.size();j+=3)
                {
                    const auto vertex=[&](size_t k) {
                        return XMVector3TransformCoord(XMLoadFloat3(&mesh->vertex_positions[mesh->indices[j+k]]),world);
                    };
                    const auto a=vertex(0), b=vertex(1), c=vertex(2);
                    const auto normal=XMVector3Normalize(XMVector3Cross(b-a,c-a));
                    if (std::abs(XMVectorGetY(normal))<.85f) continue;
                    XMFLOAT3 sample;
                    XMStoreFloat3(&sample,(a+b+c)/3.f);
                    sample.y+=.07f;
                    if (hitName(sample,{0,-1,0},.14f)==name->name) {++stairs;break;}
                }
            }
            std::cout<<"round house Jolt queries: walls="<<walls<<" upper floor="<<floors
                     <<" stairs="<<stairs<<" openings="<<openings<<std::endl;
            Check(walls && floors && stairs==3 && openings && exteriorWallRadius>0,"Round house lacks playable triangle geometry after save/reopen.");

            const auto verifyPlayer = [&](wi::scene::Scene& testScene) {
                auto start = ResolvePlayerStart(testScene).start;
                if (!start.IsValid())
                {
                    CreatePlayerStartCommand createStart(testScene, {});
                    Check(createStart.Execute(), "Could not create player start");
                    start = ResolvePlayerStart(testScene).start;
                }
                start.transform.translation = floorPoint;
                RuntimePlayerState player;
                Check(SpawnRuntimePlayer(testScene,start,player,error),error);
                for (int frame=0; frame<90; ++frame) testScene.Update(1.f/60.f);
                auto* body=testScene.rigidbodies.GetComponent(player.entity);
                const auto pos=testScene.transforms.GetComponent(player.entity)->GetPosition();
                std::cout<<"Player on upper floor y="<<pos.y<<std::endl;
                Check(body && wi::physics::IsCharacterGroundSupported(*body) && pos.y>2.8f && pos.y<3.5f,
                      "Runtime player fell through upper floor");
                DespawnRuntimePlayer(testScene,player);
                start.transform.translation = {2.65f*wallDirection.x,0.35f,2.65f*wallDirection.z};
                Check(SpawnRuntimePlayer(testScene,start,player,error),error);
                for (int frame=0; frame<35; ++frame) testScene.Update(1.f/60.f);
                player.yaw = std::atan2(wallDirection.x,wallDirection.z);
                PlayerInputFrame input;
                input.moveForward = 1;
                for (int frame=0; frame<90; ++frame)
                {
                    Check(UpdateRuntimePlayer(testScene,player,input),"Runtime player movement failed");
                    testScene.Update(1.f/60.f);
                }
                const auto stopped=testScene.transforms.GetComponent(player.entity)->GetPosition();
                const auto radius=stopped.x*wallDirection.x+stopped.z*wallDirection.z;
                std::cout<<"Player after 1.5 s walking at wall: radius="<<radius<<" y="<<stopped.y<<std::endl;
                Check(radius>2.7f && radius<3.9f && stopped.y>-.4f && stopped.y<1.2f,
                      "Runtime player crossed the wall or failed to approach it");
                DespawnRuntimePlayer(testScene,player);

                const auto ground=testScene.Entity_CreateCube("QA approach ground");
                auto& groundTransform=*testScene.transforms.GetComponent(ground);
                groundTransform.Scale(XMFLOAT3(12,.5f,12));
                groundTransform.Translate(XMFLOAT3(0,-.56f,0));
                groundTransform.UpdateTransform();
                auto& groundBody=testScene.rigidbodies.Create(ground);
                groundBody.mass=0;
                groundBody.shape=wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
                start.transform.translation={7.5f*exteriorDirection.x,.15f,7.5f*exteriorDirection.z};
                Check(SpawnRuntimePlayer(testScene,start,player,error),error);
                for (int frame=0; frame<35; ++frame) testScene.Update(1.f/60.f);
                player.yaw=std::atan2(-exteriorDirection.x,-exteriorDirection.z);
                for (int frame=0;frame<90;++frame)
                {
                    Check(UpdateRuntimePlayer(testScene,player,input),"Runtime player could not approach from outside");
                    testScene.Update(1.f/60.f);
                }
                const auto outside=testScene.transforms.GetComponent(player.entity)->GetPosition();
                const auto exteriorRadius=outside.x*exteriorDirection.x+outside.z*exteriorDirection.z;
                std::cout<<"Player approaching from outside: radius="<<exteriorRadius<<" wall="<<exteriorWallRadius<<" y="<<outside.y<<std::endl;
                Check(exteriorRadius>exteriorWallRadius-.1f && exteriorRadius<exteriorWallRadius+1.2f && outside.y>-.4f,
                      "Exterior wall failed to stop the incoming player");
                DespawnRuntimePlayer(testScene,player);
                testScene.Entity_Remove(ground);
            };
            verifyPlayer(reopened);

            // Recreate the alpha product with no child bodies and author a
            // triangle through the same prefab-root command as the inspector.
            const auto rootEntity = instances.front().instanceRoot;
            CollisionState triangle;
            triangle.shape = wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
            triangle.mass = 0;
            const size_t defaults = reopened.rigidbodies.GetCount();
            CreateCollisionCommand replaceDefaults(reopened,rootEntity,triangle);
            Check(replaceDefaults.Execute() && reopened.rigidbodies.GetCount()==1,
                  "Explicit root collision retained duplicate generated child bodies");
            replaceDefaults.Undo();
            Check(reopened.rigidbodies.GetCount()==defaults,"Undo failed to restore stock collisions");
            reopened.rigidbodies.Clear();
            CreateCollisionCommand author(reopened,rootEntity,triangle);
            Check(author.Execute(),"Triangle Mesh on the whole house was refused");
            author.Undo();
            Check(!reopened.objects.Contains(rootEntity),"Undo retained generated root geometry");
            Check(author.Execute(),"Redo whole-house Triangle Mesh failed");
            RemoveCollisionCommand remove(reopened,rootEntity);
            Check(remove.Execute() && !reopened.objects.Contains(rootEntity),"Remove retained triangle proxy");
            remove.Undo();
            const auto explicitSave=(root/"AuthoredHouse.wiscene").u8string();
            Save(reopened,explicitSave);
            wi::scene::Scene authored;
            wi::Archive authoredArchive(explicitSave,true);
            authored.Serialize(authoredArchive);
            for (int frame=0;frame<8;++frame) authored.Update(1.f/60.f);
            auto wall=wi::physics::Intersects(authored,wi::primitive::Ray(
                XMFLOAT3(5*wallDirection.x,1.3f,5*wallDirection.z),XMFLOAT3(-wallDirection.x,0,-wallDirection.z),0,2.2f));
            Check(wall.entity!=wi::ecs::INVALID_ENTITY,"Explicit triangle mesh lost exterior wall");
            verifyPlayer(authored);
        }
        std::cout << "PASS native project placement, repeat adoption, undo/redo and save/reopen" << std::endl;
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << std::endl; return 1; }
}
