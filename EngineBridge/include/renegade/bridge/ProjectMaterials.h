#pragma once
#include "renegade/bridge/SurfaceMaterialCommand.h"
#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/CharacterTextureArchive.h"
#include "renegade/bridge/ImpactSurface.h"
#include <array>
#include <filesystem>
#include <memory>
#include <string>

namespace renegade::bridge
{
    // A finish changes response, leaving the selected tint, textures and mapping alone.
    inline MaterialState SurfaceFinish(MaterialState s,int preset)
    {
        using M=wi::scene::MaterialComponent;
        if (preset<1 || preset>7) return s;
        s.shaderType=M::SHADERTYPE_PBR;
        s.metalness=0;
        s.roughness=.5f;
        s.emissiveStrength=0;
        s.reflectance=.5f;
        switch (preset)
        {
        case 1: s.roughness=.92f; s.reflectance=.32f; break;
        case 2: s.shaderType=M::SHADERTYPE_PBR_ANISOTROPIC; s.metalness=1;
            s.roughness=.38f; s.anisotropyStrength=.7f; break;
        case 3: s.metalness=1; s.roughness=.16f; break;
        case 4: s.shaderType=M::SHADERTYPE_PBR_CLOTH; s.roughness=.84f;
            s.sheenColor={.35f,.35f,.35f}; s.sheenRoughness=.6f; break;
        case 5: s.shaderType=M::SHADERTYPE_PBR_CLEARCOAT; s.roughness=.32f;
            s.clearcoat=1; s.clearcoatRoughness=.12f; break;
        case 6: s.emissiveColor={s.baseColor.x,s.baseColor.y,s.baseColor.z}; s.emissiveStrength=2; break;
        case 7: s.shaderType=M::SHADERTYPE_UNLIT; break;
        }
        return s;
    }

    inline int SurfaceSlot(const wi::scene::Scene& scene,wi::ecs::Entity owner,wi::ecs::Entity material)
    {
        const auto* o=scene.objects.GetComponent(owner);
        const auto* mesh=o?scene.meshes.GetComponent(o->meshID):nullptr;
        if (!mesh) return -1;
        uint32_t first=0,last=0;
        mesh->GetLODSubsetRange(0,first,last);
        int match=-1;
        for (uint32_t i=first;i<last && i<mesh->subsets.size();++i)
        {
            if (!mesh->subsets[i].indexCount || mesh->subsets[i].materialID!=material) continue;
            if (match>=0) return -1;
            match=int(i);
        }
        return match;
    }

    // Copy material-owned properties only. A primitive may share its entity
    // with a mesh, script, stable ID or other unrelated metadata.
    struct SurfaceSample
    {
        using Scene=wi::scene::Scene;
        using Entity=wi::ecs::Entity;
        using Material=wi::scene::MaterialComponent;
        Material value;
        std::string name, impact;
        static constexpr std::array<MaterialTextureSlot,5> Slots{
            MaterialTextureSlot::BaseColor,MaterialTextureSlot::Normal,
            MaterialTextureSlot::Surface,MaterialTextureSlot::Emissive,MaterialTextureSlot::Occlusion};
        std::array<std::string,Slots.size()> bindings{};

        bool Capture(const Scene& scene,Entity id)
        {
            auto* m=scene.materials.GetComponent(id);
            if (!m || m->GetCustomShaderID()>=0 || m->cameraSource!=wi::ecs::INVALID_ENTITY ||
                IsTerrainOwnedMaterial(scene,id)) return false;
            value=*m;
            value.layerMask=~0u;
            value.cached_wrapSampler=-1;
            value.SetDirty();
            auto* label=scene.names.GetComponent(id);
            name=label ? std::string(label->name) : "";
            if (name.empty()) name="Material";
            impact.clear();
            bindings.fill({});
            if (auto* data=scene.metadatas.GetComponent(id))
            {
                const auto& strings=data->string_values;
                if (strings.has(ImpactSurfaceMetadataKey)) impact=strings.get(ImpactSurfaceMetadataKey);
                for (size_t i=0;i<Slots.size();++i)
                {
                    const char* key=MaterialTextureSlotMetadataKey(Slots[i]);
                    if (strings.has(key)) bindings[i]=strings.get(key);
                }
            }
            return true;
        }

        void Insert(Scene& scene, Entity id) const
        {
            scene.materials.Create(id)=value;
            scene.names.Create(id)=name;
            if (!impact.empty()) scene.metadatas.Create(id).string_values.set(ImpactSurfaceMetadataKey,impact);
            for (size_t i=0;i<Slots.size();++i) if (!bindings[i].empty())
            {
                auto* data=scene.metadatas.GetComponent(id);
                if (!data) data=&scene.metadatas.Create(id);
                data->int_values.set(MaterialTextureAssetBindingVersionMetadataKey,MaterialTextureAssetBindingVersion);
                data->string_values.set(MaterialTextureSlotMetadataKey(Slots[i]),bindings[i]);
            }
        }

        bool Portable() const
        {
            for (int n=0;n<Material::TEXTURESLOT_COUNT;++n)
            {
                const auto& slot=value.textures[n];
                if (!slot.name.empty()) { if (!slot.resource.IsValid()) return false; continue; }
                bool bound=false;
                for (size_t i=0;i<Slots.size();++i)
                    if (n==WickedTextureSlot(Slots[i])) bound=!bindings[i].empty();
                if (bound!=slot.resource.IsValid()) return false;
            }
            return true;
        }
    };

    // Creation and assignment are one undo record. Retain resources in the
    // command for redo even if the library file is moved or deleted.
    class CopySurfaceCommand final : public ICommand
    {
        using Entity=wi::ecs::Entity;
        wi::scene::Scene& scene_;
        Entity id_=wi::ecs::CreateEntity();
        SurfaceSample sample_;
        SurfaceMaterialCommand assign_;
        bool applied_=false;
        void Remove()
        {
            scene_.materials.Remove(id_);
            scene_.metadatas.Remove(id_);
            scene_.names.Remove(id_);
        }
    public:
        CopySurfaceCommand(wi::scene::Scene& scene,Entity owner,int slot,SurfaceSample sample)
            :scene_(scene),sample_(std::move(sample)),assign_(scene,owner,slot,id_) {}
        Entity MaterialID() const {return id_;}
        bool Execute() override
        {
            if (applied_ || scene_.materials.Contains(id_) || scene_.metadatas.Contains(id_) ||
                scene_.names.Contains(id_)) return false;
            sample_.Insert(scene_,id_);
            if (!assign_.Execute()) {Remove(); return false;}
            applied_=true;
            return true;
        }
        bool TryUndo() override
        {
            if (!applied_ || !scene_.materials.Contains(id_) || !assign_.TryUndo()) return false;
            Remove();
            applied_=false;
            return true;
        }
        void Undo() override { (void)TryUndo(); }
    };

    namespace project_materials
    {
        namespace fs=std::filesystem;
        inline fs::path Folder(const std::string& root) {return fs::u8path(root)/"Materials";}
        inline bool ValidName(const std::string& s)
        {
            if (s.empty() || s.size()>80 || s.front()==' ' || s.back()==' ' || s.back()=='.' ||
                s.find_first_of("\\/:*?\"<>|")!=std::string::npos) return false;
            return std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;});
        }
        inline std::vector<std::string> List(const std::string& root)
        {
            std::vector<std::string> result;
            std::error_code ec;
            if (root.empty()) return result;
            for (fs::directory_iterator it(Folder(root),ec),end;!ec && it!=end;it.increment(ec))
            {
                const auto& p=it->path();
                if (p.extension()==".rgmat" && ValidName(p.stem().u8string()) &&
                    !it->is_symlink(ec) && it->is_regular_file(ec)) result.push_back(p.stem().u8string());
            }
            std::sort(result.begin(),result.end());
            return result;
        }

        // Private one-material archive. Use the existing content-addressed
        // image writer for native maps and stable IDs for project textures.
        inline bool Save(const std::string& root, const SurfaceSample& sample, std::string& error)
        {
            if (root.empty() || !ValidName(sample.name)) {error="Enter a valid material name (1-80 bytes).";return false;}
            if (!sample.Portable()) {error="This material has missing or transient textures.";return false;}
            const auto folder=Folder(root), file=folder/fs::u8path(sample.name+".rgmat");
            std::error_code ec;
            fs::create_directories(folder,ec);
            if (ec) {error="Cannot create the Materials folder.";return false;}
            if (fs::exists(file,ec)) {error="That name is taken. Choose a new name.";return false;}
            const auto temp=folder/(std::to_string(wi::ecs::CreateEntity())+".rgmat.tmp");
            if (fs::exists(temp,ec) || ec) {error="Cannot allocate a temporary file.";return false;}
            struct Cleanup {fs::path p; ~Cleanup(){std::error_code ec;fs::remove(p,ec);}} cleanup{temp};
            auto one=std::make_unique<wi::scene::Scene>();
            sample.Insert(*one,wi::ecs::CreateEntity());
            wi::Archive archive;
            archive.SetCompressionEnabled(true);
            if (!SerializeCharacterTextures(*one,archive,true,error)) return false;
            if (!archive.SaveFile(temp.generic_u8string()) || fs::file_size(temp,ec)==0 || ec)
            {error="Could not write the material.";return false;}
            // Publish without replacing a previously saved entry.
            fs::copy_file(temp,file,fs::copy_options::none,ec);
            if (ec) {error="Could not publish the material. Check space and filename.";return false;}
            return true;
        }

        inline bool Load(const std::string& root,const StableId& project,const std::string& name,
            SurfaceSample& sample,std::string& error)
        {
            error="Cannot read the selected project material.";
            if (root.empty() || !ValidName(name)) return false;
            const auto file=Folder(root)/fs::u8path(name+".rgmat");
            std::error_code ec;
            if (fs::is_symlink(file,ec) || !fs::is_regular_file(file,ec) || ec) return false;
            auto one=std::make_unique<wi::scene::Scene>();
            wi::Archive archive(file.generic_u8string(),true,false);
            if (!archive.IsOpen()) return false;
            one->Serialize(archive);
            if (one->materials.GetCount()!=1 || one->objects.GetCount()!=0) return false;
            const auto result=RestoreMaterialTextureBindings(*one,root,project);
            if (!result.succeeded) {error=result.error;return false;}
            if (!sample.Capture(*one,one->materials.GetEntity(0)) || !sample.Portable()) return false;
            sample.name=name;
            error.clear();
            return true;
        }
    }
}
