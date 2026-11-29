#include "renegade/bridge/FootstepOverrides.h"
#include "renegade/bridge/FootstepSurface.h"
#include "renegade/bridge/IdentityService.h"
#include <fstream>
#include <set>
#include <iostream>

using namespace renegade::bridge;
namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    const auto stock = fs::u8path(argv[1]) / "Library/Audio/Footsteps";
    std::set<std::string> paths;
    for (const auto& recording : FootstepRecordings) {
        if (!paths.insert(recording.relativePath).second || !fs::is_regular_file(stock / recording.relativePath)) {
            std::cerr << "Missing or duplicate recording: " << recording.relativePath;
            return 2;
        }
    }
    size_t wavFiles = 0;
    for (const auto& entry : fs::recursive_directory_iterator(stock))
        if (entry.path().extension() == ".wav") ++wavFiles;
    if (wavFiles != paths.size()) return 3;

    wi::scene::Scene scene;
    const auto object = scene.Entity_CreateObject("Footstep test floor");
    for (size_t index = 1; index <= std::size(FootstepSurfaces); ++index) {
        SetFootstepSurfaceCommand choose(scene,object,index);
        if (!choose.Execute() || AuthoredFootstepSurface(scene,object) != index) return 4;
        SetFootstepSurfaceCommand automatic(scene,object,0);
        if (!automatic.Execute() || AuthoredFootstepSurface(scene,object) != 0) return 5;
        automatic.Undo();
        if (AuthoredFootstepSurface(scene,object) != index) return 6;
        choose.Undo();
        if (AuthoredFootstepSurface(scene,object) != 0) return 7;
    }

    const auto root = fs::temp_directory_path() / ("RenegadeFootsteps-" + GenerateStableId());
    fs::create_directories(root);
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path,ec); }
    } cleanup{root};
    const auto persisted = root / "footstep-floor.wiscene";
    SetFootstepSurfaceCommand choose(scene,object,6);
    if (!choose.Execute()) return 10;
    {
        wi::Archive archive(persisted.generic_u8string(),false,false);
        scene.Serialize(archive);
        if (!archive.SaveFile(persisted.generic_u8string())) return 11;
    }
    wi::scene::Scene reopened;
    {
        wi::Archive archive(persisted.generic_u8string(),true,false);
        reopened.Serialize(archive);
    }
    if (reopened.objects.GetCount() != 1 || AuthoredFootstepSurface(reopened,reopened.objects.GetEntity(0)) != 6)
        return 12;
    const std::string relative = "Content/Audio/Footsteps/03 Gravel/gravel-walk-1.wav";
    std::vector<std::string> found;
    const auto collect = [&](const std::string& path, const DependencyPathResult& source) {
        if (!fs::is_regular_file(fs::u8path(source.absolutePath))) return false;
        found.push_back(path);
        return true;
    };
    std::string error;
    if (!VisitFootstepOverrides(root.generic_u8string(),collect,error) || !found.empty()) return 8;
    fs::create_directories((root/relative).parent_path());
    fs::copy_file(stock/"03 Gravel/gravel-walk-1.wav",root/relative);
    std::ofstream((root/relative).parent_path()/"unused.wav") << "not a library slot";
    if (!VisitFootstepOverrides(root.generic_u8string(),collect,error) || found != std::vector<std::string>{relative}) return 9;
    std::cout << paths.size() << " recordings; surface selection, undo and override discovery passed.\n";
}
