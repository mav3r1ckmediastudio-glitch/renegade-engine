#include "renegade/bridge/CharacterService.h"
#include "renegade/bridge/CharacterTextureArchive.h"
#include "renegade/bridge/DependencyService.h"
#include "renegade/bridge/PayloadDigest.h"
#include "renegade/bridge/StudioSession.h"

#include "../EngineBridge/src/WisceneEmbeddedResources.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <unordered_set>

namespace b = renegade::bridge;
namespace fs = std::filesystem;
using wi::ecs::Entity;

namespace
{
    void Check(bool condition, const std::string& error)
    {
        if (!condition) throw std::runtime_error(error);
    }

    struct Scratch {
        fs::path path = fs::temp_directory_path() / ("Renegade-character-textures-" + b::GenerateStableId());
        ~Scratch() { std::error_code ec; fs::remove_all(path, ec); }
    };

    std::vector<uint8_t> Bytes(const fs::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), {}};
    }

    std::vector<uint8_t> Image(uint8_t color)
    {
        // A 2x2 uncompressed 24-bit TGA, generated independently for each material.
        std::vector<uint8_t> bytes(18 + 12, color);
        std::fill_n(bytes.begin(), 18, 0);
        bytes[2] = 2;
        bytes[12] = bytes[14] = 2;
        bytes[16] = 24;
        return bytes;
    }

    Entity AddMesh(wi::scene::Scene& scene, Entity parent, const fs::path& texture)
    {
        const auto object = scene.Entity_CreateTransform("Part");
        scene.Component_Attach(object, parent, true);
        const auto mesh = wi::ecs::CreateEntity();
        const auto material = wi::ecs::CreateEntity();
        scene.meshes.Create(mesh).subsets.emplace_back().materialID = material;
        scene.objects.Create(object).meshID = mesh;
        scene.materials.Create(material).textures[0].name = texture.generic_u8string();
        return material;
    }

    void CheckEnvironmentArchive(const fs::path& root)
    {
        // No character metadata and no loose fallback files. Look inside
        // each output archive so a resource cache hit cannot hide data loss.
        using namespace wi::resourcemanager;
        const auto prior = GetMode();
        auto scene = std::make_unique<wi::scene::Scene>();
        const auto wall = AddMesh(*scene, scene->Entity_CreateTransform("Building"), "wall.tga");
        auto& albedo = scene->materials.GetComponent(wall)->textures[0];
        const auto pixels = Image(97);
        const std::vector<uint8_t> wav = {
            'R','I','F','F', 40,0,0,0, 'W','A','V','E', 'f','m','t',' ',
            16,0,0,0, 1,0, 1,0, 64,31,0,0, 64,31,0,0, 1,0, 8,0,
            'd','a','t','a', 4,0,0,0, 124,128,132,128 };
        const auto flags = Flags::IMPORT_DELAY | Flags::IMPORT_RETAIN_FILEDATA;
        albedo.resource = Load(albedo.name, flags, pixels.data(), pixels.size());
        auto& sound = scene->sounds.Create(wi::ecs::CreateEntity());
        sound.filename = "bell.wav";
        sound.soundResource = Load(sound.filename, flags, wav.data(), wav.size());
        Check(albedo.resource.IsValid() && sound.soundResource.IsValid(), "Invalid environment fixture");
        for (const auto initial : {Mode::NO_EMBEDDING, Mode::NO_EMBEDDING, Mode::EMBED_FILE_DATA})
        {
            SetMode(initial);
            wi::Archive archive;
            archive.SetCompressionEnabled(true);
            std::string error;
            Check(b::SerializeCharacterTextures(*scene, archive, false, error), error);
            Check(GetMode() == initial, "Level save leaked its resource mode");
            const auto file = (root / "Environment.wiscene").generic_u8string();
            Check(archive.SaveFile(file), "Could not write environment archive");
            wi::Archive reader(file, true, false);
            std::unordered_set<std::string> names;
            Check(reader.IsOpen() && b::ReadWisceneEmbeddedNames(reader.GetData(), reader.GetSize(),
                reader.GetPos(), reader.GetVersion(), "", names), "Invalid environment resource table");
            Check(names.size() == 2 && names.count("wall.tga") && names.count("bell.wav"),
                "Level without characters lost embedded texture or audio");
            const auto begin = reader.GetData(), end = begin + reader.GetSize();
            for (const auto* payload : {&pixels, &wav})
                Check(std::search(begin, end, payload->begin(), payload->end()) != end,
                    "Embedded environment data changed");
        }
        SetMode(prior);
    }
}

int main()
{
    try {
        Scratch scratch;
        fs::create_directories(scratch.path);
        CheckEnvironmentArchive(scratch.path);
        b::StudioSession session;
        auto& scene = session.Scenes().GetScene();
        const auto actor = scene.Entity_CreateTransform("Test NPC");
        std::string error;
        Check(b::AssignNewPersistentEntityId(scene, actor, error), error);
        b::MakeCharacterCommand promote(scene, actor, {});
        Check(promote.Execute(), "Could not configure NPC");
        const auto hand = scene.Entity_CreateTransform("Hand");
        scene.Component_Attach(hand, actor, true);
        const std::array<fs::path,2> paths = {
            scratch.path / "body" / "color.tga", scratch.path / "weapon" / "color.tga"};
        const std::array<Entity,2> materials = {
            AddMesh(scene, actor, paths[0]), AddMesh(scene, hand, paths[1])};
        for (size_t i = 0; i < paths.size(); ++i) {
            fs::create_directories(paths[i].parent_path());
            const auto bytes = Image(static_cast<uint8_t>(50 + i));
            std::ofstream(paths[i], std::ios::binary).write(
                reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }

        const auto level = scratch.path / "Test.wiscene";
        const auto mode = wi::resourcemanager::GetMode();
        wi::Archive archive;
        archive.SetCompressionEnabled(true);
        Check(b::SerializeCharacterTextures(scene, archive, false, error), error);
        Check(archive.SaveFile(level.u8string()), "Could not write generated test scene");
        const auto saved = Bytes(level);
        Check(!saved.empty(), "Empty level");
        // Inspect the decompressed archive. Both same-named images must be embedded.
        wi::Archive reader(level.u8string(), true, false);
        Check(reader.IsOpen(), "Cannot read saved archive");
        for (size_t i = 0; i < paths.size(); ++i) {
            const auto bytes = Bytes(paths[i]);
            std::string digest;
            Check(b::ComputePayloadSha256(bytes, digest, error), error);
            const auto key = "RenegadeCharacterImages/" + digest + ".tga";
            auto begin = reader.GetData(), end = begin + reader.GetSize();
            Check(std::search(begin, end, key.begin(), key.end()) != end, "Missing " + key);
            Check(std::search(begin, end, bytes.begin(), bytes.end()) != end, "Missing image bytes");
            Check(scene.materials.GetComponent(materials[i])->textures[0].name == paths[i].generic_u8string(),
                "Saving modified the live material");
        }
        reader.Close();

        // Reproduce the dependency walk that the standalone builder runs on a
        // reopened material. An embedded key is evidence only with matching bytes.
        auto& slot = scene.materials.GetComponent(materials[0])->textures[0];
        const auto originalName = slot.name;
        const auto encoded = Bytes(paths[0]);
        std::string bodyHash;
        Check(b::ComputePayloadSha256(encoded, bodyHash, error), error);
        slot.name = (scratch.path / "RenegadeCharacterImages" / (bodyHash + ".tga")).generic_u8string();
        slot.resource = wi::resourcemanager::Load(slot.name,
            wi::resourcemanager::Flags::IMPORT_DELAY | wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA,
            encoded.data(), encoded.size());
        b::WisceneDependencyDocument dependencies;
        b::InspectWisceneDependencies(scene, dependencies);
        Check(dependencies.embeddedGeneratedData.size() == 1 &&
            dependencies.embeddedGeneratedData[0].byteCount == encoded.size(),
            "Packager did not recognize the embedded image");
        slot.name = (scratch.path / "RenegadeCharacterImages" / "wrong.tga").generic_u8string();
        b::InspectWisceneDependencies(scene, dependencies);
        Check(dependencies.embeddedGeneratedData.empty(), "Packager accepted a mismatched image digest");
        slot.name = originalName;
        slot.resource = {};

        fs::remove(paths[1]);
        Check(!session.Documents().Save(level.u8string()), "Allowed a save with a missing weapon texture");
        Check(session.Scenes().LastError().find("color.tga") != std::string::npos, "Missing source diagnostic");
        Check(saved == Bytes(level), "A failed save replaced the last good level");
        Check(wi::resourcemanager::GetMode() == mode, "Save leaked the embedding mode");
        std::cout << "PASS environment texture, audio, NPC and weapon archive regressions\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
