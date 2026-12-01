#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/CommandService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/StockVehiclePrefab.h"
#include "renegade/bridge/VehiclePhysicsService.h"
#include "renegade/bridge/FlightVehicleService.h"
#include "renegade/bridge/SceneAssemblyService.h"
#include "renegade/bridge/SceneDocumentService.h"
#include <Windows.h>
#include <algorithm>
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
    if (!vehicles && !docks && !castle && mode != "canopy") return 2;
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
        if (docks || castle || vehicles)
        {
            TransformState start;
            start.translation = vehicles ? XMFLOAT3(13.8f,.15f,9) : castle ? XMFLOAT3(0,.15f,-2) : XMFLOAT3(1,.10f,.65f);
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
        const Layout entries = fullCastle ? Layout{{"Assemblies/Ashenward Castle", {0,0,0}}} : castle ? Layout{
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
        std::cout << "PASS native project placement, repeat adoption, undo/redo and save/reopen" << std::endl;
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << std::endl; return 1; }
}
