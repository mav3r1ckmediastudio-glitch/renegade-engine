#include "renegade/bridge/ScriptLibraryService.h"
#include "../Runtime/src/RuntimeScriptRuntime.h"
#include <wiLua.h>
#include <fstream>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    using namespace renegade::bridge;
    if (argc != 2) return 2;
    const auto source = fs::absolute(argv[1]);
    const auto temporary = fs::temp_directory_path() / ("alpha-actions-" + GenerateStableId());
    const auto installed = temporary / "Content/ScriptLibrary/RenegadeAlphaActions";
    fs::create_directories(installed.parent_path());
    fs::copy(source / "Library/Scripts/RenegadeAlphaActions", installed, fs::copy_options::recursive);
    const auto original = fs::current_path();
    fs::current_path(temporary);
    ScriptLibraryService library;
    std::string error;
    bool passed = true;
    for (const auto& project : {"Existing", "Fresh"}) {
        auto root = temporary / project;
        fs::create_directories(root / "Content/Scripts");
        if (std::string(project) == "Existing") fs::create_directories(root / "Content/Scripts/Custom");
        std::vector<ScriptLibraryEntry> entries;
        std::vector<ScriptMetadataDiagnostic> diagnostics;
        passed &= library.EnumerateEntries(root.string(), ScriptPresentation::Action, entries, diagnostics, error);
        wi::scene::Scene scene;
        auto doc=CreateScriptDocument(GenerateStableId(),GenerateStableId(),"Content/Scenes/Actions.wiscene","alpha-actions-test");
        const auto shooter=scene.Entity_CreateTransform("Test NPC");
        if (!AssignNewPersistentEntityId(scene,shooter,error)) return 3;
        wi::ecs::Entity muzzle=wi::ecs::INVALID_ENTITY;
        size_t count = 0;
        for (const auto& entry : entries) {
            if (entry.packageId != "renegade.alpha.actions") continue;
            ++count;
            ScriptLibraryAdoptionResult adoption;
            if (!library.AdoptEntry(root.string(), entry.manifestPath, entry.entryPath, adoption, error)) {
                std::cerr << entry.entryPath << ": " << error << '\n';
                passed = false;
                continue;
            }
            const auto owner=scene.Entity_CreateTransform(entry.entryPath);
            if(entry.entryPath=="SwitchableLight.lua" || entry.entryPath=="FlickeringLight.lua" || entry.entryPath=="AlarmBeacon.lua") scene.lights.Create(owner);
            if (!AssignNewPersistentEntityId(scene,owner,error)) return 3;
            auto attachment=CreateScriptAttachment(ScriptScope::Entity,PersistentEntityId(scene,owner),adoption.binding);
            if (!ApplyScriptMetadataDefaults(entry.metadata,attachment,error)) return 4;
            if(entry.entryPath=="NpcMuzzleLight.lua") {
                muzzle=owner;
                scene.lights.Create(muzzle).intensity=0;
                for(auto& property:attachment.properties)
                    if(property.name=="shooter") property.referenceId=PersistentEntityId(scene,shooter);
            }
            doc.attachments.push_back(std::move(attachment));
        }
        const auto descriptor = (root/"actions.rscripts").generic_u8string();
        if (!WriteScriptDocument(descriptor,doc,error)) { std::cerr<<error;return 5; }
        ScriptDocument reopened;
        if (!ReadScriptDocument(descriptor,doc.envelope.projectId,doc.sceneDocumentId,reopened,error)) { std::cerr<<error;return 6; }
        renegade::runtime::RuntimeScriptRuntime runtime;
        if (!runtime.StartScene(reopened,scene,root.generic_u8string(),error)) {std::cerr<<error;return 7;}
        runtime.Update(.016f);
        if (muzzle==wi::ecs::INVALID_ENTITY) return 8;
        auto* light=scene.lights.GetComponent(muzzle);
        if(!runtime.EnqueueGameplayEvent({0,"ai.weapon_fired","",PersistentEntityId(scene,muzzle),{}},error)) return 9;
        runtime.Update(.016f);
        passed &= light->intensity==0;
        if(!runtime.EnqueueGameplayEvent({0,"ai.weapon_fired","",PersistentEntityId(scene,shooter),{}},error)) return 9;
        runtime.Update(.016f);
        passed &= light->intensity>0;
        for(int i=0;i<12;++i) runtime.Update(.016f);
        passed &= light->intensity==0;
        for(const auto& diagnostic:runtime.Diagnostics()) std::cerr<<diagnostic.callback<<": "<<diagnostic.message<<'\n';
        passed &= runtime.DisabledInstanceCount()==0 && runtime.Diagnostics().empty();
        runtime.StopScene();
        const auto files = std::count_if(fs::directory_iterator(installed), fs::directory_iterator(),
            [](const auto& e){ return e.path().extension() == ".lua"; });
        passed &= count > 0 && count == files;
        std::cout << project << " project: " << count << " actions discovered\n";
    }
    fs::current_path(source);
    auto* lua = luaL_newstate();
    luaL_openlibs(lua);
    if (luaL_dofile(lua, "Tests/AlphaActionLifecycle.lua") != 0) {
        std::cerr << lua_tostring(lua, -1) << '\n';
        passed = false;
    }
    lua_close(lua);
    fs::current_path(original);
    fs::remove_all(temporary);
    return passed ? 0 : 1;
}
