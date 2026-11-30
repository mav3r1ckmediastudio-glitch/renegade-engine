#include "renegade/bridge/StockEnvironmentModel.h"
#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorAssetWorkflowService.h"
#include "renegade/bridge/ProjectService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/CommandService.h"
#include "renegade/bridge/PlayerService.h"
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

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4) return 2;
    const std::string mode = argc == 4 ? argv[3] : "canopy";
    const bool docks = mode == "docks", fullCastle = mode == "castle-full";
    const bool castle = mode == "castle" || fullCastle;
    if (!docks && !castle && mode != "canopy") return 2;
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
        const auto sun = scene.Entity_CreateLight("Sun", {0,8,0}, {1,.94f,.85f}, 3, 100,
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
        if (castle)
        {
            const auto floor = scene.Entity_CreateCube("Doorway test floor");
            auto& pose = *scene.transforms.GetComponent(floor);
            pose.Scale(XMFLOAT3(30,.5f,30));
            pose.Translate(XMFLOAT3(0,-.5f,0));
            pose.UpdateTransform();
            auto& body = scene.rigidbodies.Create(floor);
            body.mass = 0;
            body.shape = wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
        }
        if (docks || castle)
        {
            TransformState start;
            start.translation = castle ? XMFLOAT3(0,.15f,-2) : XMFLOAT3(1,.10f,.65f);
            CreatePlayerStartCommand marker(scene, start);
            Check(marker.Execute(), "Could not place the walkthrough start");
        }
        Save(scene, seed);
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
