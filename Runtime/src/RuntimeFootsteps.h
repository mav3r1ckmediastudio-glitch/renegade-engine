#pragma once
#include "renegade/bridge/FootstepLibrary.h"
#include "renegade/bridge/FootstepSurface.h"
#include "renegade/bridge/CharacterPhysicsService.h"
#include <filesystem>
#include <unordered_map>
#include <random>
#include <cctype>
#include <fstream>

namespace renegade::runtime
{
    class RuntimeFootsteps
    {
        struct Clip { wi::audio::Sound sound; float begin = 0; };
        std::unordered_map<std::string, Clip> clips;
        std::unordered_map<std::string, int> previous;
        std::minstd_rand random{8071};
        std::array<wi::audio::SoundInstance, 6> voices{};
        size_t nextVoice = 0;
        XMFLOAT3 last{};
        bool known = false, supported = false, jumped = false;
        float stride = 0, airborne = 0, peakHeight = 0, takeoffHeight = 0;


    public:
        static size_t SurfaceAt(wi::scene::Scene& scene, XMFLOAT3 contact)
        {
            contact.y += 0.15f;
            const wi::primitive::Ray ray(contact,{0,-1,0},0,0.4f);
            const auto hit = scene.Intersects(ray,wi::enums::FILTER_OPAQUE | wi::enums::FILTER_TERRAIN);
            auto entity = hit.entity;
            if (entity == wi::ecs::INVALID_ENTITY) entity = wi::physics::Intersects(scene,ray).entity;
            auto ancestor = entity;
            for (size_t remaining = scene.hierarchy.GetCount()+1; ancestor != wi::ecs::INVALID_ENTITY && remaining; --remaining) {
                const size_t choice = bridge::AuthoredFootstepSurface(scene,ancestor);
                if (choice) return choice-1;
                const auto* parent = scene.hierarchy.GetComponent(ancestor);
                ancestor = parent ? parent->parentID : wi::ecs::INVALID_ENTITY;
            }
            constexpr size_t unknown = std::size(bridge::FootstepSurfaces);
            auto classify = [](std::string name) -> size_t {
                for(auto& ch:name) ch=char(std::tolower(static_cast<unsigned char>(ch)));
                for(size_t i=0;i<std::size(bridge::FootstepSurfaces);++i)
                    if(name.find(bridge::FootstepSurfaces[i].keyword)!=std::string::npos) return i;
                for(auto key:{"plank","timber","boardwalk"," oak","oak ","oak_","_oak"}) if(name.find(key)!=std::string::npos) return 7;
                for(auto key:{"rock","concrete","cobble","brick"}) if(name.find(key)!=std::string::npos) return 8;
                if(name=="oak") return 7;
                if(name.find("leaves")!=std::string::npos) return 11;
                return std::size(bridge::FootstepSurfaces);
            };
            auto profile = [&](wi::ecs::Entity id) -> size_t {
                if(auto choice=bridge::AuthoredFootstepSurface(scene,id)) return choice-1;
                if(auto m=scene.materials.GetComponent(id)){
                    const auto& tex=m->textures[wi::scene::MaterialComponent::BASECOLORMAP].name;
                    auto result=classify(tex.substr(tex.find_last_of("/\\")+1));
                    if(result!=unknown) return result;
                }
                auto name=scene.names.GetComponent(id);
                return name?classify(name->name):unknown;
            };
            for(size_t t=0;t<scene.terrains.GetCount();++t){
                const auto& land=scene.terrains[t];
                for(const auto& item:land.chunks){
                    const auto& chunk=item.second;
                    if(entity==wi::ecs::INVALID_ENTITY || chunk.entity!=entity || land.materialEntities.empty()) continue;
                    if(auto choice=bridge::AuthoredFootstepSurface(scene,scene.terrains.GetEntity(t))) return choice-1;
                    // Paint layers composite over the opaque base, newest first.
                    float remaining=1.f, best=0.f;
                    size_t layer=0;
                    for(size_t k=chunk.blendmap_layers.size();k>1;){
                        --k;
                        if(k>=land.materialEntities.size()) continue;
                        const auto& pixels=chunk.blendmap_layers[k].pixels;
                        auto sample=[&](int i){return size_t(i)<pixels.size()?pixels[i]/255.f:0.f;};
                        float alpha=sample(hit.vertexID0)*(1-hit.bary.x-hit.bary.y)
                            +sample(hit.vertexID1)*hit.bary.x+sample(hit.vertexID2)*hit.bary.y;
                        if(remaining*alpha>best){best=remaining*alpha;layer=k;}
                        remaining*=1-alpha;
                    }
                    auto selected=profile(land.materialEntities[remaining>best?0:layer]);
                    if(selected!=unknown) return selected;
                }
            }
            const auto impact = bridge::ResolveObjectImpactSurface(scene,entity,hit.subsetIndex);
            switch (impact) {
                case bridge::ImpactSurfaceType::Metal: return 9;
                case bridge::ImpactSurfaceType::Wood: return 7;
                case bridge::ImpactSurfaceType::Water: return 5;
                case bridge::ImpactSurfaceType::Dirt: return 1;
                case bridge::ImpactSurfaceType::Default: break;
                default: return 8;
            }
            const auto* object = scene.objects.GetComponent(entity);
            const auto* mesh = object ? scene.meshes.GetComponent(object->meshID) : nullptr;
            auto material = wi::ecs::INVALID_ENTITY;
            if (mesh && hit.subsetIndex >= 0 && size_t(hit.subsetIndex) < mesh->subsets.size())
                material = mesh->subsets[hit.subsetIndex].materialID;
            for(auto id:{material,entity}) if(auto result=profile(id);result!=unknown) return result;
            return 8;
        }

    private:
        void Play(const std::filesystem::path& project, size_t surface, std::string action, int variants)
        {
            auto& profile = bridge::FootstepSurfaces[surface];
            if (variants > 1) {
                int& lastChoice = previous[std::string(profile.prefix)+action];
                const int draw = std::uniform_int_distribution<int>(1,lastChoice ? variants-1 : variants)(random);
                lastChoice = lastChoice && draw >= lastChoice ? draw+1 : draw;
                action += "-" + std::to_string(lastChoice);
            }
            const auto key = std::string(profile.folder)+"/"+profile.prefix+"-"+action+".wav";
            auto [it, inserted] = clips.try_emplace(key);
            auto& clip = it->second;
            if (inserted) {
                namespace fs = std::filesystem;
                auto relative = fs::path("Content/Audio/Footsteps") / key;
                auto path = project / relative;
                std::error_code ec;
                if (!fs::is_regular_file(path,ec)) {
                    path = fs::u8path(wi::helper::GetExecutablePath()).parent_path() / relative;
                    for (const auto& recording : bridge::FootstepRecordings)
                        if (key == recording.relativePath) { clip.begin = recording.leadInMs * 0.001f; break; }
                }
                if (!wi::audio::CreateSound(path.generic_u8string(),&clip.sound)) return;
            }
            if (!clip.sound.IsValid()) return;
            auto& voice = voices[nextVoice++ % voices.size()];
            if (voice.IsValid()) wi::audio::Stop(&voice);
            voice = {}; voice.begin = clip.begin;
            if (!wi::audio::CreateSoundInstance(&clip.sound,&voice)) return;
            wi::audio::SetVolume(0.8f,&voice);
            wi::audio::Play(&voice);
            if (const char* file = std::getenv("RENEGADE_FOOTSTEP_TRACE")) {
                std::ofstream trace(std::filesystem::u8path(file), std::ios::app);
                trace << key << '\n';
            }
        }
    public:
        void Suspend() { known = false; stride = airborne = 0; jumped = false; }
        void Reset() {
            Suspend();
            for (auto& voice : voices) if (voice.IsValid()) wi::audio::Stop(&voice);
            voices = {}; clips.clear(); previous.clear();
        }
        void Update(wi::scene::Scene& scene, wi::ecs::Entity player, const std::filesystem::path& project,
                    const XMFLOAT3& pos, bool moving, bool sprinting, bool jumping, float walkSpeed, float dt)
        {
            bridge::CharacterGroundInfo ground;
            if (!(dt > 0 && dt <= 0.2f) || !bridge::GetCharacterGroundInfo(scene,player,ground)) { Suspend(); return; }
            if (!known) { known = true; last = pos; takeoffHeight = peakHeight = pos.y; supported = ground.supported; return; }
            const float dx = pos.x-last.x-ground.velocity.x*dt, dz = pos.z-last.z-ground.velocity.z*dt;
            const float distance = std::sqrt(dx*dx+dz*dz);
            peakHeight = std::max(peakHeight,pos.y);
            last = pos;
            if (supported && jumping && !jumped) { jumped = true; const auto surface = SurfaceAt(scene,ground.position); Play(project,surface,"jump-off",1); }
            if (!ground.supported) { airborne += dt; }
            else if (!supported && airborne >= 0.12f && (jumped || peakHeight-pos.y >= 0.3f)) {
                const auto surface = SurfaceAt(scene,ground.position);
                Play(project,surface,peakHeight - pos.y > 2.5f && takeoffHeight - pos.y > 1.2f ? "land-heavy" : "land",1);
                stride = 0; airborne = 0;
            } else {
                airborne = 0;
                if (!moving || distance > 2.f) stride = 0;
                else {
                    const bool running = sprinting;
                    const float length = std::max(0.35f,walkSpeed*(running ? 0.64f : 0.51f));
                    stride += distance / length;
                    if (stride >= 1.f) {
                        stride = std::fmod(stride,1.f);
                        const auto surface = SurfaceAt(scene,ground.position);
                        Play(project,surface,running ? "run" : "walk",4);
                    }
                }
            }
            if (ground.supported) { takeoffHeight = peakHeight = pos.y; if (!supported || !jumping) jumped = false; }
            supported = ground.supported;
        }
    };
}
