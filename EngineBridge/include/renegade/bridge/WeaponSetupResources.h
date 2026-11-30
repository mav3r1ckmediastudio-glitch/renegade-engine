#pragma once
#include "json.hpp"
#include "renegade/bridge/WeaponLoadout.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
namespace renegade::bridge {
inline bool HasPublishedWorldModel(const nlohmann::json& setup) {
    return setup.value("model",std::string{}) == "weapon.wiscene" &&
        !setup.value("assembled",false) && !setup.value("characterRig",false);
}

inline bool CollectWeaponSetupResources(const std::filesystem::path& root,const std::filesystem::path& path,
        std::set<std::filesystem::path>& shotResources,std::string& error,bool includeWorldModel=false){
    namespace fs=std::filesystem;
    try {
        std::ifstream input(root/path);
        auto doc=nlohmann::json::parse(input,nullptr,false);if(!doc.is_object()){error="Invalid weapon setup: "+path.generic_u8string();return false;}
        if (includeWorldModel && HasPublishedWorldModel(doc)) shotResources.insert(path.parent_path() / "weapon.wiscene");
        if(doc.contains("barrelEffects"))for(auto& effect:doc["barrelEffects"])if(effect.contains("file")&&effect["file"].is_string())shotResources.insert(fs::u8path(effect["file"].get<std::string>()));
        auto sound=doc.value("shotSound",std::string{});if(!sound.empty())shotResources.insert(fs::u8path(sound));
        if(doc.contains("animationSounds"))for(auto& clip:doc["animationSounds"])
            for(auto& cue:clip)if(cue.is_array()&&cue.size()==2&&cue[1].is_string())shotResources.insert(fs::u8path(cue[1].get<std::string>()));
        if(doc.contains("casingPreview")){auto m=doc["casingPreview"].value("model",std::string{});if(!m.empty())shotResources.insert((path.parent_path()/fs::u8path(m)).lexically_normal());}
        if(doc.contains("muzzleFlashPreview")){
            const char* flash[]={"Compact.png","Star.png","Long.png"};auto texture=fs::path("Content/Player/WeaponFX")/flash[std::clamp(doc["muzzleFlashPreview"].value("style",0),0,2)];
            auto custom=doc["muzzleFlashPreview"].value("texture",std::string{});
            if(!custom.empty())shotResources.insert(fs::u8path(custom));
            else if(fs::exists(root/texture))shotResources.insert(texture);
        }
    }catch(const std::exception& ex){error="Invalid weapon setup: "+std::string(ex.what());return false;}
    return true;
}

inline bool CollectPublishedWeaponFiles(const std::filesystem::path& root, const StableId& equipmentId,
        std::set<std::filesystem::path>& files, std::string& error) {
    const auto loadout = WeaponLoadoutPath(equipmentId);
    if (std::filesystem::is_regular_file(root / loadout)) files.insert(loadout);
    for (const auto& slot : ReadWeaponSlots(root, equipmentId)) {
        if (slot.equipment != equipmentId || slot.setup.empty()) continue;
        const auto setup = std::filesystem::u8path(slot.setup);
        files.insert(setup);
        if (!CollectWeaponSetupResources(root, setup, files, error)) return false;
    }
    return true;
}
}
