#include "renegade/bridge/EquipmentAssetService.h"
#include "renegade/bridge/ProjectileAssetService.h"
#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/ReusableAssetService.h"
#include "json.hpp"
#include "renegade/bridge/WeaponSetupResources.h"
#include "renegade/bridge/FirstPersonAssemblyService.h"
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iomanip>
#include <sstream>
namespace renegade::bridge {
namespace {
using json=nlohmann::json;
namespace fs=std::filesystem;
constexpr const char* HandNames[]={"PrimaryOnly","OffHandOnly","EitherHand","TwoHanded","PrimaryWithSupport"};
constexpr const char* ActionNames[]={"Equip","Unequip","PrimaryUse","AlternateUse","Reload","Charge","Release","Block","Parry","Cast","Use","Inspect"};
constexpr const char* FireModeNames[]={"Projectile","Hitscan","Channel","Storm"};
template<size_t N> unsigned Index(const std::string& value,const char* const (&names)[N]) {
    for(unsigned i=0;i<N;++i)if(value==names[i])return i;
    throw std::runtime_error("Unknown equipment semantic.");
}
const AssetRecord* Find(const AssetRegistry& registry,const StableId& id) {
    auto it=std::find_if(registry.records.begin(),registry.records.end(),[&](const auto& r){return r.assetId==id;});
    return it==registry.records.end()?nullptr:&*it;
}
bool Valid(const EquipmentAssetDocument& d,std::string& error) {
    if(!IsValidStableId(d.projectId)||!IsValidStableId(d.equipment.assetId)||
       (!d.equipment.presentationAssetId.empty()&&!IsValidStableId(d.equipment.presentationAssetId))||
       d.equipment.name.size()>96||!ValidateEquipmentDefinition(d.equipment)) {
        error="Invalid equipment identity, name or action definition.";return false;
    }
    for(const auto& a:d.equipment.actions)if(a.animationAction.size()>96) {
        error="Equipment semantic animation action is too long.";return false;
    }
    for(const auto& binding:d.equipment.projectiles)
        if(binding.fireMode==EquipmentFireMode::Projectile&&!IsValidStableId(binding.projectileAssetId)) {
            error="Equipment projectile identity is invalid.";return false;
        }
    error.clear();return true;
}
std::vector<StableId> EquipmentDependencies(const EquipmentDefinition& item) {
    std::vector<StableId> result;
    if(!item.presentationAssetId.empty())result.push_back(item.presentationAssetId);
    for(const auto& binding:item.projectiles)
        if(binding.fireMode==EquipmentFireMode::Projectile &&
           std::find(result.begin(),result.end(),binding.projectileAssetId)==result.end())
            result.push_back(binding.projectileAssetId);
    std::sort(result.begin(),result.end());
    return result;
}
bool ProjectilesAvailable(const std::string& root,const StableId& project,
    const EquipmentDefinition& item,std::string& error) {
    FirstPersonAssemblySettings presentation;
    const bool needsSocket=std::any_of(item.projectiles.begin(),item.projectiles.end(),[](const auto& b){return !b.launchSocketName.empty() || !b.secondSocketName.empty();});
    const bool needsStages=!item.presentationAssetId.empty() && std::any_of(item.actions.begin(),item.actions.end(),[](const auto& a){return !a.stages.empty();});
    if((needsSocket||needsStages)&&!FirstPersonAssemblyService().ReadSettings(root,project,item.presentationAssetId,presentation,error))return false;
    if(needsStages) {
        if(presentation.IndependentHands()){error="Staged reload requires a paired weapon presentation.";return false;}
        for(const auto& action:item.actions)for(const auto& stage:action.stages)
            if(std::none_of(presentation.pairs.begin(),presentation.pairs.end(),[&](const auto& pair){return pair.action==stage.animationAction;})) {
                error="Reload stage has no authored paired animation.";return false;
            }
    }
    for(const auto& binding:item.projectiles) {
        if(!binding.launchSocketName.empty()&&std::none_of(presentation.launchSockets.begin(),presentation.launchSockets.end(),
           [&](const auto& socket){return socket.name==binding.launchSocketName;})) {
            error="Assigned launch socket does not exist in the weapon assembly.";return false;
        }
        if(!binding.secondSocketName.empty()&&std::none_of(presentation.launchSockets.begin(),presentation.launchSockets.end(),
           [&](const auto& socket){return socket.name==binding.secondSocketName;})) {
            error="Second PSP does not exist in the weapon assembly.";return false;
        }
        if((binding.fireMode==EquipmentFireMode::Channel || binding.fireMode==EquipmentFireMode::Storm) &&
           (!presentation.spellPresentation || std::none_of(presentation.pairs.begin(),presentation.pairs.end(),[](const auto& p){return p.action=="Charge";}) ||
            std::none_of(presentation.pairs.begin(),presentation.pairs.end(),[](const auto& p){return p.action=="Release";}))) {
            error="Channel ability requires arms-only start/hold/end presentation.";return false;
        }
        if(binding.fireMode==EquipmentFireMode::Projectile) {
            ProjectileAssetDocument projectile;
            if(!LoadProjectileAsset(root,project,binding.projectileAssetId,projectile,error))return false;
        }
    }
    return true;
}
bool PresentationAvailable(const std::string& root,const AssetRegistry& registry,
    const StableId& id,std::string& error) {
    if(id.empty())return true;
    const auto* record=Find(registry,id);
    if(!record||!record->sourceAvailable||record->dependencyClass!=DependencyClass::ImportedContent||
       fs::u8path(record->projectRelativePath).extension()!=ReusableAssetExtension) {
        error="Equipment presentation must resolve to an available project .rasset.";return false;
    }
    const auto path=ResolveDependencyPath(root,record->projectRelativePath);
    if(!path.accepted||!path.exists){error="Equipment presentation file is missing or outside the project.";return false;}
    return true;
}
std::string Hash(const std::string& text) {
    uint64_t value=1469598103934665603ull;
    for(unsigned char c:text){value^=c;value*=1099511628211ull;}
    std::ostringstream out;out<<"fnv1a64:"<<std::hex<<std::setfill('0')<<std::setw(16)<<value;return out.str();
}
}
bool SerializeEquipmentAsset(const EquipmentAssetDocument& d,std::string& text,std::string& error) {
    if(!Valid(d,error))return false;
    json actions=json::array();
    for(const auto& a:d.equipment.actions)actions.push_back({
        {"action",ActionNames[unsigned(a.action)]},{"animation_action",a.animationAction},
        {"prepare_seconds",a.prepareSeconds},{"windup_seconds",a.windupSeconds},
        {"active_seconds",a.activeSeconds},{"recovery_seconds",a.recoverySeconds},
        {"hold_until_release",a.holdUntilRelease},{"cancellable_before_active",a.cancellableBeforeActive}});
    for(size_t i=0;i<d.equipment.actions.size();++i)
        if(d.equipment.actions[i].activeWhileHeld)actions[i]["active_while_held"]=true;
    const bool staged=std::any_of(d.equipment.actions.begin(),d.equipment.actions.end(),[](const auto& a){return !a.stages.empty();});
    for(size_t i=0;i<d.equipment.actions.size();++i)if(!d.equipment.actions[i].stages.empty()) {
        actions[i]["resume_stages"]=d.equipment.actions[i].resumeStages;
        actions[i]["stages"]=json::array();
        for(const auto& stage:d.equipment.actions[i].stages)actions[i]["stages"].push_back({
            {"name",stage.name},{"animation_action",stage.animationAction},{"active_seconds",stage.activeSeconds},{"refill_ammo",stage.refillAmmo}});
    }
    const bool extended=staged || std::any_of(d.equipment.projectiles.begin(),d.equipment.projectiles.end(),
        [](const auto& binding){return binding.fireMode!=EquipmentFireMode::Projectile;});
    const bool storm=std::any_of(d.equipment.projectiles.begin(),d.equipment.projectiles.end(),
        [](const auto& b){return b.fireMode==EquipmentFireMode::Storm;});
    const bool channel=std::any_of(d.equipment.projectiles.begin(),d.equipment.projectiles.end(),
        [](const auto& b){return b.fireMode==EquipmentFireMode::Channel;});
    auto document=json{{"format","renegade-equipment"},{"schema_version",storm?6:channel?5:staged?4:(d.equipment.projectiles.empty()?1:(extended?3:2))},{"project_id",d.projectId},
        {"asset_id",d.equipment.assetId},{"name",d.equipment.name},
        {"presentation_asset_id",d.equipment.presentationAssetId},
        {"hand_use",HandNames[unsigned(d.equipment.handUse)]},{"actions",actions}};
    if(!d.equipment.projectiles.empty()) {
        document["projectiles"]=json::array();
        for(const auto& binding:d.equipment.projectiles) {
            json row={{"action",ActionNames[unsigned(binding.action)]},
                {"projectile_asset_id",binding.projectileAssetId},{"launch_socket",binding.launchSocketName},
                {"release_seconds",binding.releaseSeconds},{"socket_policy",binding.socketPolicy},
                {"second_socket",binding.secondSocketName}};
            if(extended) {
                row["fire_mode"]=FireModeNames[unsigned(binding.fireMode)];
                row["hitscan_range_metres"]=binding.hitscanRangeMetres;
                row["hitscan_damage"]=binding.hitscanDamage;
            }
            if(channel)row["channel_damage_per_second"]=binding.channelDamagePerSecond;
            if(storm) {row["storm_radius_metres"]=binding.stormRadiusMetres;
                row["storm_duration_seconds"]=binding.stormDurationSeconds;
                row["storm_strike_damage"]=binding.stormStrikeDamage;
                row["storm_strike_count"]=binding.stormStrikeCount;}
            document["projectiles"].push_back(std::move(row));
        }
    }
    text=document.dump(2);
    return true;
}
bool DeserializeEquipmentAsset(const std::string& text,EquipmentAssetDocument& out,std::string& error) {
    try {
        const auto j=json::parse(text);
        if(!j.is_object()||j.at("format")!="renegade-equipment"||
           !j.at("schema_version").is_number_integer())
            throw std::runtime_error("Unsupported equipment schema.");
        const auto schema=j.at("schema_version").get<int>();
        if(!((schema==1&&j.size()==8&&!j.contains("projectiles"))||
             ((schema==2||schema==3)&&j.size()==9&&j.contains("projectiles")) ||
             ((schema==4 || schema==5 || schema==6) && j.size()==(j.contains("projectiles")?9:8))))
            throw std::runtime_error("Unsupported equipment schema.");
        EquipmentAssetDocument d;
        d.projectId=j.at("project_id").get<std::string>();
        auto& item=d.equipment;
        item.assetId=j.at("asset_id").get<std::string>();item.name=j.at("name").get<std::string>();
        item.presentationAssetId=j.at("presentation_asset_id").get<std::string>();
        item.handUse=static_cast<EquipmentHandUse>(Index(j.at("hand_use").get<std::string>(),HandNames));
        const auto& actions=j.at("actions");
        if(!actions.is_array()||actions.empty()||actions.size()>32)throw std::runtime_error("Invalid equipment action list.");
        for(const auto& v:actions) {
            if(!v.is_object() || (v.contains("stages") && schema<4) ||
               v.size()!=8+(v.contains("active_while_held")?1:0)+(v.contains("stages")?2:0))throw std::runtime_error("Incomplete equipment action.");
            EquipmentActionDefinition a;
            a.action=static_cast<EquipmentAction>(Index(v.at("action").get<std::string>(),ActionNames));
            a.animationAction=v.at("animation_action").get<std::string>();
            for(const char* key:{"prepare_seconds","windup_seconds","active_seconds","recovery_seconds"})
                if(!v.at(key).is_number())throw std::runtime_error("Action duration must be numeric.");
            a.prepareSeconds=v.at("prepare_seconds").get<float>();a.windupSeconds=v.at("windup_seconds").get<float>();
            a.activeSeconds=v.at("active_seconds").get<float>();a.recoverySeconds=v.at("recovery_seconds").get<float>();
            a.holdUntilRelease=v.at("hold_until_release").get<bool>();
            a.cancellableBeforeActive=v.at("cancellable_before_active").get<bool>();
            if(v.contains("active_while_held"))a.activeWhileHeld=v.at("active_while_held").get<bool>();
            if(v.contains("stages")) {
                a.resumeStages=v.at("resume_stages").get<bool>();
                const auto& stages=v.at("stages");
                if(!stages.is_array() || stages.empty() || stages.size()>16)throw std::runtime_error("Invalid reload stage list.");
                for(const auto& stage:stages) {
                    if(!stage.is_object()||stage.size()!=4||!stage.at("active_seconds").is_number())throw std::runtime_error("Invalid reload stage.");
                    a.stages.push_back({stage.at("name").get<std::string>(),stage.at("animation_action").get<std::string>(),
                        stage.at("active_seconds").get<float>(),stage.at("refill_ammo").get<bool>()});
                }
            }
            item.actions.push_back(a);
        }
        if(j.contains("projectiles")) {
            const auto& bindings=j.at("projectiles");
            if(!bindings.is_array()||bindings.empty()||bindings.size()>5)
                throw std::runtime_error("Invalid equipment projectile list.");
            for(const auto& binding:bindings) {
                const bool legacy=binding.is_object()&&(binding.size()==2 ||
                    (binding.size()==3&&binding.contains("launch_socket")) ||
                    (binding.size()==6&&binding.contains("launch_socket")&&binding.contains("release_seconds")&&
                     binding.contains("socket_policy")&&binding.contains("second_socket")));
                const bool modern=binding.is_object()&&binding.size()==(schema==6?13:schema==5?10:9)&&
                    binding.contains("launch_socket")&&binding.contains("release_seconds")&&
                    binding.contains("socket_policy")&&binding.contains("second_socket")&&
                    binding.contains("fire_mode")&&binding.contains("hitscan_range_metres")&&
                    binding.contains("hitscan_damage");
                if((schema==2&&!legacy)||(schema>=3&&!modern))
                    throw std::runtime_error("Invalid equipment projectile binding.");
                EquipmentProjectileBinding parsedBinding;
                parsedBinding.action=static_cast<EquipmentAction>(
                    Index(binding.at("action").get<std::string>(),ActionNames));
                parsedBinding.projectileAssetId=binding.at("projectile_asset_id").get<std::string>();
                parsedBinding.launchSocketName=binding.value("launch_socket",std::string{});
                parsedBinding.releaseSeconds=binding.value("release_seconds",0.0f);
                parsedBinding.socketPolicy=binding.value("socket_policy",0u);
                parsedBinding.secondSocketName=binding.value("second_socket",std::string{});
                if(schema>=3) {
                    parsedBinding.fireMode=static_cast<EquipmentFireMode>(
                        Index(binding.at("fire_mode").get<std::string>(),FireModeNames));
                    parsedBinding.hitscanRangeMetres=binding.at("hitscan_range_metres").get<float>();
                    parsedBinding.hitscanDamage=binding.at("hitscan_damage").get<float>();
                }
                if(schema==5)parsedBinding.channelDamagePerSecond=binding.at("channel_damage_per_second").get<float>();
                if(schema==6){parsedBinding.stormRadiusMetres=binding.at("storm_radius_metres").get<float>();
                    parsedBinding.stormDurationSeconds=binding.at("storm_duration_seconds").get<float>();
                    parsedBinding.stormStrikeDamage=binding.at("storm_strike_damage").get<float>();
                    parsedBinding.stormStrikeCount=binding.at("storm_strike_count").get<unsigned>();}
                if(schema<6 && parsedBinding.fireMode==EquipmentFireMode::Storm)
                    throw std::runtime_error("Storm requires equipment schema 6.");
                if(schema<5 && parsedBinding.fireMode==EquipmentFireMode::Channel)
                    throw std::runtime_error("Channel requires equipment schema 5.");
                item.projectiles.push_back(std::move(parsedBinding));
            }
        }
        if(!Valid(d,error))return false;
        out=std::move(d);error.clear();return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool ReadEquipmentAssetFile(const std::string& path,EquipmentAssetDocument& d,std::string& error) {
    std::ifstream in(fs::u8path(path),std::ios::binary);
    if(!in){error="Cannot read equipment asset.";return false;}
    const std::string text((std::istreambuf_iterator<char>(in)),{});
    if(in.bad()){error="Cannot read complete equipment asset.";return false;}
    return DeserializeEquipmentAsset(text,d,error);
}
bool LoadEquipmentAsset(const std::string& root,const StableId& project,const StableId& id,
    EquipmentAssetDocument& out,std::string& error) {
    AssetRegistry registry;if(!ReadAssetRegistry(root,project,registry,error))return false;
    const auto* record=Find(registry,id);
    if(!record||!record->sourceAvailable||record->dependencyClass!=DependencyClass::Data||
       (record->provider!="renegade.equipment" && record->provider!="lp07.rasset")||fs::u8path(record->projectRelativePath).extension()!=EquipmentAssetExtension) {
        error="Equipment asset is missing from the project registry.";return false;
    }
    const auto path=ResolveDependencyPath(root,record->projectRelativePath);
    EquipmentAssetDocument d;
    if(!path.accepted||!path.exists){error="Equipment asset file is missing or outside the project.";return false;}
    if(!ReadEquipmentAssetFile(path.absolutePath,d,error))return false;
    if(d.projectId!=project||d.equipment.assetId!=id){error="Equipment identity does not match its project registry.";return false;}
    const auto expected=EquipmentDependencies(d.equipment);
    if (record->dependencyAssetIds != expected) {
        // Build Game adds the published loadout, setup and its resources as direct
        // dependencies. Creator registries can contain just the semantic assets.
        std::set<fs::path> files;
        if (record->provider != "lp07.rasset" ||
            !CollectPublishedWeaponFiles(fs::u8path(root), id, files, error)) {
            if (error.empty()) error="Equipment dependencies do not match its registry.";
            return false;
        }
        auto packaged = expected;
        for (const auto& file : files) {
            const auto path = file.lexically_normal().generic_u8string();
            const auto entry = std::find_if(registry.records.begin(), registry.records.end(),
                [&](const AssetRecord& asset) { return asset.projectRelativePath == path; });
            if (entry == registry.records.end() || !entry->sourceAvailable) {
                error = "Published weapon resource is missing from the registry: " + path;
                return false;
            }
            packaged.push_back(entry->assetId);
        }
        std::sort(packaged.begin(), packaged.end());
        if (record->dependencyAssetIds != packaged) {
            error = "Published equipment dependencies do not match its registry.";
            return false;
        }
    }
    if(!PresentationAvailable(root,registry,d.equipment.presentationAssetId,error)||
       !ProjectilesAvailable(root,project,d.equipment,error))return false;
    out=std::move(d);error.clear();return true;
}
static EquipmentAssetSaveResult WriteEquipmentAsset(const std::string& root,const StableId& project,
    EquipmentDefinition item,ProjectDocumentTransactionHook hook,const std::string& expected,std::vector<ProjectDocumentWrite> writes) {
    EquipmentAssetSaveResult r;AssetRegistry registry;
    if(!ReadAssetRegistry(root,project,registry,r.error)||
       !PresentationAvailable(root,registry,item.presentationAssetId,r.error)||
       !ProjectilesAvailable(root,project,item,r.error))return r;
    if(expected.empty())item.assetId=GenerateStableId();
    else {
        auto current=Find(registry,item.assetId);
        if(!current||current->contentHash!=expected){r.error="Equipment changed. Reopen it before saving.";return r;}
        EquipmentAssetDocument persisted;if(!LoadEquipmentAsset(root,project,item.assetId,persisted,r.error))return r;
    }
    r.document={project,std::move(item)};
    std::string text;if(!SerializeEquipmentAsset(r.document,text,r.error))return r;
    r.projectRelativePath="Content/Player/Equipment/"+r.document.equipment.assetId+EquipmentAssetExtension;
    std::error_code ec;const auto canonical=fs::weakly_canonical(fs::u8path(root),ec);
    if(ec||!fs::is_directory(canonical)){r.error="Equipment project root is unavailable.";return r;}
    const auto destination=canonical/fs::u8path(r.projectRelativePath);
    const auto admitted=ResolveDependencyPath(canonical.generic_u8string(),r.projectRelativePath);
    if(!admitted.accepted){r.error=admitted.error;return r;}
    fs::create_directories(destination.parent_path(),ec);
    if(ec){r.error="Cannot create equipment directory.";return r;}
    AssetRecord record;record.assetId=r.document.equipment.assetId;
    record.dependencyNodeId="equipment:"+record.assetId;record.projectRelativePath=r.projectRelativePath;
    record.provider="renegade.equipment";record.contentHash=Hash(text);
    record.dependencyAssetIds=EquipmentDependencies(r.document.equipment);
    if(expected.empty())registry.records.push_back(record);else *std::find_if(registry.records.begin(),registry.records.end(),[&](auto& v){return v.assetId==record.assetId;})=record;
    std::string registryText,registryPath;
    if(!SerializeAssetRegistry(registry,registryText,r.error)||
       !ResolveAssetRegistryDocumentPath(canonical.generic_u8string(),registryPath,r.error))return r;
    ProjectDocumentWrite asset{destination.generic_u8string(),{text.begin(),text.end()},
        [text](const std::string& path,std::string& error) {
            EquipmentAssetDocument d;std::string serialized;
            return ReadEquipmentAssetFile(path,d,error)&&SerializeEquipmentAsset(d,serialized,error)&&serialized==text;
        }};
    ProjectDocumentWrite index{registryPath,{registryText.begin(),registryText.end()},
        [project,id=record.assetId](const std::string& path,std::string& error) {
            std::ifstream in(fs::u8path(path),std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(in)),{});AssetRegistry parsed;
            return DeserializeAssetRegistry(text,parsed,error)&&parsed.projectId==project&&Find(parsed,id);
        }};
    ProjectDocumentTransactionOptions options;options.allowedRoot=canonical.generic_u8string();
    options.journalDirectory=(canonical/"Intermediate/Transactions").generic_u8string();options.operationHook=std::move(hook);
    writes.push_back(std::move(asset));writes.push_back(std::move(index));r.transaction=ProjectDocumentTransaction().Execute(std::move(writes),options);
    r.succeeded=r.transaction.success;if(!r.succeeded)r.error=r.transaction.message;return r;
}
EquipmentAssetSaveResult SaveEquipmentAsset(const std::string& root,const StableId& project,
    EquipmentDefinition item,ProjectDocumentTransactionHook hook){
    return WriteEquipmentAsset(root,project,std::move(item),std::move(hook),{},{});
}
EquipmentAssetSaveResult UpdateEquipmentAsset(const std::string& root,const StableId& project,
    EquipmentDefinition item,const std::string& expected,std::vector<ProjectDocumentWrite> writes){
    if(expected.empty()){EquipmentAssetSaveResult r;r.error="Missing equipment revision.";return r;}
    return WriteEquipmentAsset(root,project,std::move(item),{},expected,std::move(writes));
}
std::vector<EquipmentAssetDocument> ListEquipmentAssets(const std::string& root,const StableId& project,std::string& error) {
    AssetRegistry registry;std::vector<EquipmentAssetDocument> result;
    if(!ReadAssetRegistry(root,project,registry,error))return result;
    for(const auto& record:registry.records)if(fs::u8path(record.projectRelativePath).extension()==EquipmentAssetExtension) {
        EquipmentAssetDocument d;if(!LoadEquipmentAsset(root,project,record.assetId,d,error))return {};
        result.push_back(std::move(d));
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){
        return a.equipment.name==b.equipment.name?a.equipment.assetId<b.equipment.assetId:a.equipment.name<b.equipment.name;
    });error.clear();return result;
}
bool PrepareEquipmentFromAssembly(const std::string& root,const StableId& project,
    const StableId& presentation,const std::string& name,EquipmentHandUse handUse,
    EquipmentDefinition& out,std::string& error) {
    FirstPersonAssemblySettings settings;
    if(!FirstPersonAssemblyService().ReadSettings(root,project,presentation,settings,error))return false;
    auto prepared=ReusableAssetService().PrepareModelAssetPlacement({root,project,presentation});
    if(!prepared.IsReady()){error=prepared.Result().error;return false;}
    const auto& scene=*prepared.PeekScene();
    EquipmentDefinition item;item.assetId=GenerateStableId();item.name=name;
    item.presentationAssetId=presentation;item.handUse=handUse;
    struct Binding {EquipmentAction action;const char* semantic;};
    constexpr Binding bindings[]={
        {EquipmentAction::Equip,"Equip"},{EquipmentAction::Unequip,"Unequip"},
        {EquipmentAction::PrimaryUse,"Attack"},{EquipmentAction::AlternateUse,"AimIn"},
        {EquipmentAction::Reload,"Reload"},{EquipmentAction::Charge,"Charge"},
        {EquipmentAction::Release,"Release"}};
    for(const auto& binding:bindings) {
        float duration=0;unsigned count=0;
        for(size_t i=0;i<scene.animations.GetCount();++i) {
            const auto* m=scene.metadatas.GetComponent(scene.animations.GetEntity(i));
            if(!m||!m->string_values.has(CreatorCharacterAnimationActionMetadataKey)||
               m->string_values.get(CreatorCharacterAnimationActionMetadataKey)!=binding.semantic)continue;
            const float clipDuration=scene.animations[i].end-scene.animations[i].start;
            if(!std::isfinite(clipDuration)||clipDuration<0) {
                error="Assembly action has invalid native timing.";return false;
            }
            duration=std::max(duration,clipDuration);++count;
        }
        if(count==((settings.spellPresentation||settings.integratedWeaponPresentation)?1u:2u))item.actions.push_back({binding.action,binding.semantic,0,0,duration,0,
            binding.action==EquipmentAction::Charge,true});
        else if(count!=0){error="Assembly action does not have exactly two presentation tracks.";return false;}
    }
    EquipmentAssetDocument d{project,item};
    if(!Valid(d,error))return false;
    out=std::move(item);error.clear();return true;
}
bool ValidateStartingEquipment(const std::string& root,const StableId& project,const StableId& primary,
    const StableId& offHand,std::string& error) {
    EquipmentAssetDocument p,o;
    if(!primary.empty()&&!LoadEquipmentAsset(root,project,primary,p,error))return false;
    if(!offHand.empty()&&!LoadEquipmentAsset(root,project,offHand,o,error))return false;
    if(!primary.empty()&&p.equipment.handUse==EquipmentHandUse::OffHandOnly) {
        error="Primary slot cannot use an off-hand-only item.";return false;
    }
    if(!offHand.empty()&&o.equipment.handUse!=EquipmentHandUse::OffHandOnly&&
       o.equipment.handUse!=EquipmentHandUse::EitherHand) {
        error="Off-hand slot requires OffHandOnly or EitherHand.";return false;
    }
    if(!primary.empty()&&!offHand.empty()&&(p.equipment.handUse==EquipmentHandUse::TwoHanded||
       p.equipment.handUse==EquipmentHandUse::PrimaryWithSupport)) {
        error="Two-handed/support equipment reserves both hands.";return false;
    }
    error.clear();return true;
}
}
