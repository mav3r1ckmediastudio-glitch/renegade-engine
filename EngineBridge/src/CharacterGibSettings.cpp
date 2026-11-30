#include "renegade/bridge/CharacterGibSettings.h"
#include "renegade/bridge/CharacterService.h"
#include "json.hpp"
#include <cmath>
#include <set>
namespace renegade::bridge {
namespace {
bool Valid(const CharacterGibSettings& s,std::string& error) {
    if (!std::isfinite(s.scatter) || s.scatter<0 || s.scatter>10 ||
        !std::isfinite(s.lifetime) || s.lifetime<=0 || s.collectionName.size()>128 ||
        (!s.particle.empty() && !IsValidStableId(s.particle))) {
        error="Invalid gib settings. Choose a scatter from 0 to 10 and a positive lifetime.";
        return false;
    }
    std::set<StableId> ids;
    for (const auto& id:s.models) if (!IsValidStableId(id) || !ids.insert(id).second) {
        error="Gib collections require distinct model assets.";return false;
    }
    error.clear();return true;
}
}
std::string EncodeCharacterGibs(const CharacterGibSettings& s) {
    return nlohmann::json{{"version",1},{"enabled",s.enabled},{"scatter",s.scatter},
        {"lifetime",s.lifetime},{"collection",s.collectionName},{"models",s.models},{"particle",s.particle}}.dump();
}
bool DecodeCharacterGibs(const std::string& text,CharacterGibSettings& out,std::string& error) {
    if (text.empty()) {out={};error.clear();return true;}
    try {
        auto doc=nlohmann::json::parse(text);
        if (doc.at("version")!=1) {error="Unsupported character gib settings version.";return false;}
        CharacterGibSettings s;
        doc.at("enabled").get_to(s.enabled);doc.at("scatter").get_to(s.scatter);
        doc.at("lifetime").get_to(s.lifetime);doc.at("models").get_to(s.models);
        doc.at("collection").get_to(s.collectionName);doc.at("particle").get_to(s.particle);
        if (!Valid(s,error)) return false;
        out=std::move(s);return true;
    } catch (const std::exception& ex) {error=ex.what();return false;}
}
bool ReadCharacterGibs(const wi::scene::Scene& scene,wi::ecs::Entity e,CharacterGibSettings& out,std::string& error) {
    auto* m=scene.metadatas.GetComponent(e);
    return DecodeCharacterGibs(m && m->string_values.has(CharacterGibsKey)?m->string_values.get(CharacterGibsKey):std::string{},out,error);
}
bool SetCharacterGibs(wi::scene::Scene& scene,wi::ecs::Entity e,const CharacterGibSettings& s,std::string& error) {
    if (!IsRenegadeCharacter(scene,e)) {error="Select a Character to configure gibs.";return false;}
    if (!Valid(s,error))return false;
    scene.metadatas.GetComponent(e)->string_values.set(CharacterGibsKey,EncodeCharacterGibs(s));return true;
}
}
