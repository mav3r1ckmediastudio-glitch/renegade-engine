#pragma once
#include "renegade/bridge/CharacterGibSettings.h"
#include "renegade/bridge/CharacterService.h"
#include <wiLua.h>
namespace renegade::bridge {
inline int CharacterGibsLua(lua_State* L,wi::scene::Scene& scene,wi::ecs::Entity entity,bool write) {
    auto fail=[&](const std::string& msg) {
        if(write)lua_pushboolean(L,false);else lua_pushnil(L);
        lua_pushlstring(L,msg.data(),msg.size());return 2;
    };
    CharacterGibSettings s;std::string error;
    if(!IsRenegadeCharacter(scene,entity))return fail("Expected a Character.");
    if(!ReadCharacterGibs(scene,entity,s,error))return fail(error);
    if(!write) {
        lua_newtable(L);
        lua_pushboolean(L,s.enabled);lua_setfield(L,-2,"enabled");
        lua_pushnumber(L,s.scatter);lua_setfield(L,-2,"scatter");
        lua_pushnumber(L,s.lifetime);lua_setfield(L,-2,"lifetime");
        lua_pushstring(L,s.collectionName.c_str());lua_setfield(L,-2,"collection");
        lua_pushstring(L,s.particle.c_str());lua_setfield(L,-2,"particle");
        lua_newtable(L);int index=1;
        for(const auto& id:s.models){lua_pushstring(L,id.c_str());lua_rawseti(L,-2,index++);}
        lua_setfield(L,-2,"models");return 1;
    }
    if(!lua_istable(L,2))return fail("Expected gib settings as a table.");
    lua_getfield(L,2,"enabled");
    if(!lua_isnil(L,-1)){if(!lua_isboolean(L,-1))return fail("enabled must be a boolean.");s.enabled=lua_toboolean(L,-1)!=0;}
    lua_pop(L,1);
    for(auto field:{"scatter","lifetime"}){
        lua_getfield(L,2,field);
        if(!lua_isnil(L,-1)){
            if(lua_type(L,-1)!=LUA_TNUMBER)return fail("Expected a numeric scatter or lifetime.");
            (field[0]=='s'?s.scatter:s.lifetime)=static_cast<float>(lua_tonumber(L,-1));
        }
        lua_pop(L,1);
    }
    for(auto field:{"collection","particle"}){
        lua_getfield(L,2,field);
        if(!lua_isnil(L,-1)){
            if(lua_type(L,-1)!=LUA_TSTRING)return fail("Expected a collection name or particle asset ID.");
            (field[0]=='c'?s.collectionName:s.particle)=lua_tostring(L,-1);
        }
        lua_pop(L,1);
    }
    lua_getfield(L,2,"models");
    if(!lua_isnil(L,-1)){
        if(!lua_istable(L,-1))return fail("models must be a list of project asset IDs.");
        s.models.clear();
        for(size_t i=1;i<=lua_rawlen(L,-1);++i){
            lua_rawgeti(L,-1,i);
            if(lua_type(L,-1)!=LUA_TSTRING)return fail("Expected a model asset ID.");
            s.models.emplace_back(lua_tostring(L,-1));lua_pop(L,1);
        }
    }
    lua_pop(L,1);
    if(!SetCharacterGibs(scene,entity,s,error))return fail(error);
    lua_pushboolean(L,1);return 1;
}
}
