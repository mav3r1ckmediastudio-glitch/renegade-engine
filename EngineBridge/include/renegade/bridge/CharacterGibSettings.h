#pragma once
#include "renegade/bridge/IdentityService.h"
#include <string>
#include <vector>
namespace renegade::bridge {
struct CharacterGibSettings {
    bool enabled = false;
    float scatter = 5;
    float lifetime = 20;
    std::string collectionName;
    std::vector<StableId> models;
    StableId particle;
};
inline constexpr const char* CharacterGibsKey = "renegade.character.gibs";
bool DecodeCharacterGibs(const std::string&, CharacterGibSettings&, std::string& error);
std::string EncodeCharacterGibs(const CharacterGibSettings&);
bool ReadCharacterGibs(const wi::scene::Scene&,wi::ecs::Entity,CharacterGibSettings&,std::string& error);
bool SetCharacterGibs(wi::scene::Scene&,wi::ecs::Entity,const CharacterGibSettings&,std::string& error);
}
