#include "renegade/bridge/ModelImportCandidateService.h"
#include "renegade/bridge/HumanoidRetargetService.h"
#include "renegade/bridge/ModelAnimationPreviewService.h"
#include "renegade/bridge/IdentityService.h"
#include "renegade/bridge/ModelImporterFailureAdapter.h"
#include <ModelImporter.h>
#include "json.hpp"
#include <cstring>
#include <string_view>
#include "renegade/bridge/CreatorModelImportRecipe.h"
#include "renegade/bridge/MatchingRigAnimationService.h"
#define UFBX_REAL_TYPE float
#include <ufbx.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <exception>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <sstream>
#include <iomanip>

namespace
{
    namespace fs = std::filesystem;
    bool ReadBytes(const fs::path& path, std::vector<std::uint8_t>& bytes)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream) return false;
        bytes.assign(std::istreambuf_iterator<char>(stream), {});
        return !stream.bad() && !bytes.empty();
    }
    std::uint64_t Fingerprint(const std::vector<std::uint8_t>& bytes)
    {
        std::uint64_t hash = 1469598103934665603ull;
        for (auto value : bytes) { hash ^= value; hash *= 1099511628211ull; }
        return hash;
    }
    void ApplyEmbeddedParallax(renegade::bridge::ModelImportCandidate& candidate,
        const std::vector<std::uint8_t>& bytes)
    {
        if (bytes.size() < 28) return;
        std::uint32_t jsonLength = 0;
        std::memcpy(&jsonLength, bytes.data() + 12, sizeof(jsonLength));
        if (jsonLength > bytes.size() - 28) return;
        std::string_view header(reinterpret_cast<const char*>(bytes.data() + 20), jsonLength);
        constexpr char extension[] = "RENEGADE_materials_parallax";
        if (header.find(extension) == std::string_view::npos) return;
        const auto document = nlohmann::json::parse(header.begin(), header.end());
        if (!document.contains("materials")) return;
        const auto& materials = document.at("materials");
        auto& scene = *candidate.PeekMutableScene();
        const auto bin = size_t(28) + jsonLength;
        std::map<size_t, std::pair<std::string, wi::Resource>> maps;
        for (size_t i = 0; i < materials.size(); ++i)
        {
            const auto& spec = materials.at(i);
            if (!spec.contains("extensions") || !spec.at("extensions").contains(extension)) continue;
            const auto& settings = spec.at("extensions").at(extension);
            const auto index = settings.at("image").get<size_t>();
            const auto& image = document.at("images").at(index);
            const auto& view = document.at("bufferViews").at(image.at("bufferView").get<size_t>());
            const auto offset = view.value("byteOffset", size_t(0));
            const auto size = view.at("byteLength").get<size_t>();
            const float strength = settings.at("scale").get<float>();
            const float reflectance = settings.at("reflectance").get<float>();
            if (i >= scene.materials.GetCount() || image.at("mimeType") != "image/png" ||
                view.at("buffer") != 0 || offset > bytes.size() - bin || size > bytes.size() - bin - offset ||
                !size || !(strength >= 0 && strength <= 1 && reflectance >= 0 && reflectance <= 1))
                throw std::runtime_error("Invalid embedded parallax material");
            if (!maps.count(index))
            {
                renegade::bridge::ModelImportDependency dep;
                const auto filename = "height_" + std::to_string(index) + ".png";
                dep.retainedRelativePath = "textures/" + filename;
                dep.previewResourceName = (fs::u8path(candidate.SourcePath()).parent_path() / ".__renegade_preview" /
                    renegade::bridge::GenerateStableId() / filename).generic_u8string();
                dep.referenceName = dep.previewResourceName;
                dep.bytes.assign(bytes.begin() + bin + offset, bytes.begin() + bin + offset + size);
                auto resource = wi::resourcemanager::Load(dep.previewResourceName,
                    wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA, dep.bytes.data(), dep.bytes.size());
                if (!resource.IsValid() || !resource.GetTexture().IsValid())
                    throw std::runtime_error("Embedded height map could not be decoded");
                maps.emplace(index, std::make_pair(dep.previewResourceName, resource));
                candidate.RetainMaterialInput(std::move(dep));
            }
            using Material = wi::scene::MaterialComponent;
            auto& mat = scene.materials[i];
            auto& slot = mat.textures[Material::DISPLACEMENTMAP];
            slot.name = maps.at(index).first;
            slot.resource = maps.at(index).second;
            slot.uvset = 0;
            mat.reflectance = reflectance;
            mat.parallaxOcclusionMapping = strength;
            mat.shaderType = Material::SHADERTYPE_PBR_PARALLAXOCCLUSIONMAPPING;
            mat.SetDirty();
        }
    }

    bool Within(const fs::path& path, const fs::path& root)
    {
        return std::mismatch(root.begin(), root.end(), path.begin(), path.end()).first == root.end();
    }
    std::string String(ufbx_string value) { return std::string(value.data, value.length); }
    bool RepairInvalidSkinWeights(wi::scene::Scene& scene, std::vector<std::string>& warnings,
        std::string& error)
    {
        for (size_t i = 0; i < scene.meshes.GetCount(); ++i)
        {
            auto& mesh = scene.meshes[i];
            size_t repaired = 0;
            for (size_t v = 0; v < mesh.vertex_boneweights.size(); ++v)
            {
                auto& primary = mesh.vertex_boneweights[v];
                auto* secondary = v < mesh.vertex_boneweights2.size() ? &mesh.vertex_boneweights2[v] : nullptr;
                float* weights[] = { &primary.x, &primary.y, &primary.z, &primary.w,
                    secondary ? &secondary->x : nullptr, secondary ? &secondary->y : nullptr,
                    secondary ? &secondary->z : nullptr, secondary ? &secondary->w : nullptr };
                bool invalid = false;
                double total = 0;
                for (auto* weight : weights)
                {
                    if (!weight) continue;
                    if (!std::isfinite(*weight) || *weight < 0) invalid = true;
                    else total += *weight;
                }
                if (!invalid) continue;
                if (total == 0)
                {
                    error = "Mesh " + std::to_string(i + 1) + ", vertex " + std::to_string(v) +
                        " has invalid skin weights and no usable bone influence. Repair the weights in the source model.";
                    return false;
                }
                for (auto* weight : weights)
                    if (weight) *weight = std::isfinite(*weight) && *weight > 0 ? float(*weight / total) : 0;
                ++repaired;
            }
            if (repaired)
            {
                mesh.CreateRenderData();
                warnings.push_back("Mesh " + std::to_string(i + 1) + ": recovered skin weights on " +
                    std::to_string(repaired) + " vertices using their remaining bone influences.");
            }
        }
        return true;
    }
    bool SnapshotFbxTextures(const fs::path& source,
        std::vector<renegade::bridge::ModelImportDependency>& dependencies,
        std::string& error, std::vector<std::string>& warnings, const std::set<std::string>* required = nullptr)
    {
        ufbx_load_opts options = {};
        options.ignore_geometry = true;
        options.ignore_animation = true;
        ufbx_error parseError = {};
        const auto name = source.generic_u8string();
        std::unique_ptr<ufbx_scene, decltype(&ufbx_free_scene)> parsed(
            ufbx_load_file(name.c_str(), &options, &parseError), &ufbx_free_scene);
        if (!parsed)
        {
            error = "FBX dependency inspection failed: " + String(parseError.description);
            return false;
        }
        std::set<std::string> destinations;
        for (const auto& file : parsed->texture_files)
        {
            renegade::bridge::ModelImportDependency dependency;
            dependency.referenceName = String(file.filename);
            if(required && !required->count(dependency.referenceName))continue;
            fs::path texturePath = fs::u8path(dependency.referenceName);
            if (texturePath.filename().empty())
            {
                warnings.push_back("An unnamed FBX texture was skipped; assign its map below.");
                continue;
            }
            if (file.content.data != nullptr && file.content.size != 0)
            {
                const auto* first = static_cast<const std::uint8_t*>(file.content.data);
                dependency.bytes.assign(first, first + file.content.size);
                dependency.retainedRelativePath = "embedded/" + std::to_string(file.index) +
                    "/" + texturePath.filename().generic_u8string();
            }
            else
            {
                std::error_code ec;
                if (!texturePath.is_absolute()) texturePath = source.parent_path() / texturePath;
                texturePath = fs::weakly_canonical(texturePath, ec);
                if (ec || !fs::is_regular_file(texturePath, ec) || ec ||
                    !ReadBytes(texturePath, dependency.bytes))
                {
                    // Exporters often keep the author's obsolete absolute path.
                    ec.clear();
                    texturePath = source.parent_path() / fs::u8path(String(file.relative_filename));
                    if (!fs::is_regular_file(texturePath, ec) || ec || !ReadBytes(texturePath, dependency.bytes))
                    {
                        ec.clear();
                        texturePath = source.parent_path() / fs::u8path(dependency.referenceName).filename();
                        if (!fs::is_regular_file(texturePath, ec) || ec || !ReadBytes(texturePath, dependency.bytes))
                        {
                            warnings.push_back("Missing texture: " + dependency.referenceName);
                            continue;
                        }
                    }
                    texturePath = fs::weakly_canonical(texturePath, ec);
                }
                dependency.sourcePath = texturePath.generic_u8string();
                dependency.retainedRelativePath = Within(texturePath, source.parent_path())
                    ? texturePath.lexically_relative(source.parent_path()).generic_u8string()
                    : "external/" + std::to_string(file.index) + "/" + texturePath.filename().generic_u8string();
            }
            if (!destinations.insert(dependency.retainedRelativePath).second)
            {
                dependency.retainedRelativePath = "textures/" + std::to_string(file.index) + "/" + texturePath.filename().generic_u8string();
            }
            dependency.previewResourceName = (source.parent_path() / ".__renegade_preview" /
                renegade::bridge::GenerateStableId() / texturePath.filename()).generic_u8string();
            dependencies.push_back(std::move(dependency));
        }
        return true;
    }
}

namespace renegade::bridge
{
#include "MappedClipBake.inc"
    bool ModelImportCandidateService::AppendExternalAnimations(
        ModelImportCandidate& candidate, const std::string& sourcePath,
        std::string& error) const
    {
        return AppendExternalAnimations(candidate,sourcePath,error,false);
    }

    bool ModelImportCandidateService::AppendExternalAnimations(ModelImportCandidate& candidate,
        const std::string& sourcePath, std::string& error, bool objectClip) const
    {
        error.clear();
        if (!candidate.IsReady() || (!objectClip && (candidate.evidence_.skinnedMeshes == 0 ||
            candidate.evidence_.armatureBones == 0)))
        { error = "External animations require a ready rigged Character."; return false; }
        const auto sourceKind = ClassifyHumanoidAnimationSource(sourcePath);
        if (sourceKind != HumanoidAnimationSourceFormat::Fbx && !(objectClip && ImportService::ClassifyModelSourceFormat(sourcePath)==ModelSourceFormat::Glb))
        { error = "External animation import currently accepts FBX only."; return false; }
        std::vector<std::uint8_t> before, after;
        if (!ReadBytes(fs::u8path(sourcePath), before) || before.empty())
        { error = "External animation source could not be read."; return false; }
        auto prepared = wi::allocator::make_shared_single<wi::scene::Scene>();
        try
        {
            wi::Archive clone;
            candidate.scene_->Serialize(clone);
            clone.SetReadModeAndResetPos(true);
            prepared->Serialize(clone);
            const auto first = prepared->animations.GetCount();
            std::vector<wi::ecs::Entity> created;
            const bool matchingRig=ImportMatchingRigAnimations(*prepared,sourcePath,created,error);
            if(!matchingRig && objectClip) return false;
            if(!matchingRig) {
            bool alreadyMapped = false;
            for (std::size_t i = 0; i < prepared->humanoids.GetCount(); ++i)
                alreadyMapped = alreadyMapped || prepared->humanoids[i].IsValid();
            if (!alreadyMapped && !EnsureHumanoidAnimationSourceMapping(*prepared, error)) return false;
            (void)DisableDefaultHumanoidLookAt(*prepared);
            wi::ecs::Entity destination = wi::ecs::INVALID_ENTITY;
            for (std::size_t i = 0; i < prepared->humanoids.GetCount(); ++i)
                if (prepared->humanoids[i].IsValid())
                {
                    if (destination != wi::ecs::INVALID_ENTITY)
                    { error = "External animation import requires exactly one humanoid rig."; return false; }
                    destination = prepared->humanoids.GetEntity(i);
                }
            if (destination == wi::ecs::INVALID_ENTITY)
            { error = "Character humanoid mapping is incomplete."; return false; }
            ClearWickedModelImporterFailureDiagnostic();
            RetargetHumanoidAnimationsCommand retarget(*prepared, destination, sourcePath, true);
            const bool succeeded = retarget.Execute();
            const auto importerFailure = ConsumeWickedModelImporterFailureDiagnostic();
            if (!succeeded || !importerFailure.empty())
            { error = importerFailure.empty() ? retarget.Result().error : importerFailure; return false; }
            created.assign(retarget.Result().createdAnimations.begin(),retarget.Result().createdAnimations.end());
            const auto& result = retarget.Result();
            if (result.createdAnimations.size() != result.sourceAnimationCount)
            { error = "Not every source clip could be retargeted; nothing was added."; return false; }

            }
            if (!ReadBytes(fs::u8path(sourcePath), after) || after != before)
            { error = "External animation source changed during conversion."; return false; }
            (void)DisableDefaultHumanoidLookAt(*prepared);
            PauseImportedModelAnimations(*prepared);
            // FBX exporters often call every clip "Unreal Take". Retain the
            // source file identity in the authored clip name and reimport recipe.
            const auto sourceName = fs::u8path(sourcePath).stem().generic_u8string();
            for (auto entity : created) {
                auto* name = prepared->names.GetComponent(entity);
                if (!name) name = &prepared->names.Create(entity);
                name->name = created.size() == 1 ? sourceName : sourceName + " / " + name->name;
            }
            ModelImportDependency source;
            source.sourcePath = fs::absolute(fs::u8path(sourcePath)).generic_u8string();
            source.retainedRelativePath = GenerateStableId() + "/" +
                fs::u8path(sourcePath).filename().generic_u8string();
            source.bytes = std::move(before);
            candidate.externalAnimations_.reserve(candidate.externalAnimations_.size() + 1);
            candidate.dependencies_.reserve(candidate.dependencies_.size() + 1);
            candidate.externalAnimations_.push_back({candidate.dependencies_.size(), first,
                created.size(), matchingRig});
            candidate.dependencies_.push_back(std::move(source));
            candidate.scene_ = std::move(prepared);
            PruneUnusedTextureDependencies(candidate);
            candidate.summary_ = ImportService::Summarize(*candidate.scene_);
            candidate.evidence_ = ImportService::SummarizeModelEvidence(*candidate.scene_);
            error.clear();
            return true;
        }
        catch (const std::exception& exception) { error = exception.what(); }
        catch (...) { error = "External animation conversion failed."; }
        return false;
    }

    bool ModelImportCandidateService::ExportStaticPose(const ModelImportCandidate& candidate,
        int clipIndex, float time, const CreatorModelTransformRecipe& transform, const StableId& projectId, const std::string& outputPath, std::string& error) const
    {
        const auto target = fs::u8path(outputPath);
        if (ImportService::ClassifyModelSourceFormat(outputPath)!=ModelSourceFormat::Glb ||
            !candidate.IsReady() || fs::absolute(target).lexically_normal()==
                fs::absolute(fs::u8path(candidate.SourcePath())).lexically_normal()) {
            error="Choose a new GLB file for the static pose.";return false;
        }
        const auto temporary=target.parent_path()/fs::u8path(GenerateStableId()+".glb");
        struct Cleanup { fs::path path; ~Cleanup(){std::error_code ec;fs::remove(path,ec);} } cleanup{temporary};
        try {
            std::error_code ec;
            if (fs::exists(target,ec)) {error="Choose a new filename to keep the original asset.";return false;}
            auto original=candidate.CaptureBakeState();
            wi::Archive snapshot;
            {
                wi::scene::Scene scene;
                wi::Archive archive;
                original.PeekMutableScene()->Serialize(archive);
                archive.SetReadModeAndResetPos(true);
                scene.Serialize(archive);
                for (size_t m=0;m<scene.materials.GetCount();++m)
                    for (size_t slot=0;slot<wi::scene::MaterialComponent::TEXTURESLOT_COUNT;++slot)
                        scene.materials[m].textures[slot]=original.PeekScene()->materials[m].textures[slot];
                CreatorModelImportRecipe correction;
                correction.transform=transform;
                if (!ApplyCreatorModelImportRecipe(scene,{},projectId,correction,error)) return false;
                ModelAnimationPreviewService pose;
                pose.Prepare(scene);
                if (!pose.Select(clipIndex) || (clipIndex>=0 && !pose.Scrub(time))) {
                    error="Select a source pose or an animation frame first.";return false;
                }
                scene.Update(0);
                for (size_t i=0;i<scene.meshes.GetCount();++i) {
                    auto& mesh=scene.meshes[i];
                    const bool morphed=!mesh.morph_targets.empty();
                    for (const auto& morph : mesh.morph_targets) {
                        if (morph.weight==0) continue;
                        auto accumulate=[&](auto& vertices,const auto& deltas,const auto& indices) {
                            if (!indices.empty() && indices.size()!=deltas.size()) return false;
                            for (size_t n=0;n<deltas.size();++n) {
                                const auto v=indices.empty()?n:size_t(indices[n]);
                                if (v>=vertices.size()) return false;
                                XMStoreFloat3(&vertices[v],XMVectorMultiplyAdd(XMLoadFloat3(&deltas[n]),
                                    XMVectorReplicate(morph.weight),XMLoadFloat3(&vertices[v])));
                            }
                            return true;
                        };
                        if (!accumulate(mesh.vertex_positions,morph.vertex_positions,morph.sparse_indices_positions) ||
                            !accumulate(mesh.vertex_normals,morph.vertex_normals,morph.sparse_indices_normals)) {
                            error="The mesh contains an invalid morph target.";return false;
                        }
                    }
                    mesh.morph_targets.clear();
                    if (!mesh.IsSkinned()) {
                        if (morphed) {
                            for (auto& normal : mesh.vertex_normals)
                                XMStoreFloat3(&normal,XMVector3Normalize(XMLoadFloat3(&normal)));
                            mesh.vertex_tangents.clear();
                        }
                        continue;
                    }
                    const auto* rig=scene.armatures.GetComponent(mesh.armatureID);
                    if (!rig || rig->boneData.empty()) {error="The mesh has no evaluated skeleton.";return false;}
                    const bool normals=mesh.vertex_normals.size()==mesh.vertex_positions.size();
                    for(size_t v=0;v<mesh.vertex_positions.size();++v) {
                        XMVECTOR n;
                        const auto point=wi::scene::SkinVertex(mesh,*rig,uint32_t(v),normals?&n:nullptr);
                        XMStoreFloat3(&mesh.vertex_positions[v],point);
                        if(normals) XMStoreFloat3(&mesh.vertex_normals[v],n);
                    }
                    mesh.armatureID=wi::ecs::INVALID_ENTITY;
                    mesh.vertex_boneindices.clear();mesh.vertex_boneweights.clear();
                    mesh.vertex_boneindices2.clear();mesh.vertex_boneweights2.clear();
                    mesh.vertex_tangents.clear();
                }
                scene.animations.Clear();scene.animation_datas.Clear();scene.armatures.Clear();scene.humanoids.Clear();
                scene.Serialize(snapshot);
            }
            {
                // Recreate render resources from the baked geometry. A mesh that
                // was sampled with morphs or skinning now has static vertex data.
                wi::scene::Scene frozen;
                snapshot.SetReadModeAndResetPos(true);
                frozen.Serialize(snapshot);
                for (size_t m=0;m<frozen.materials.GetCount();++m)
                    for (size_t slot=0;slot<wi::scene::MaterialComponent::TEXTURESLOT_COUNT;++slot)
                        frozen.materials[m].textures[slot]=original.PeekScene()->materials[m].textures[slot];
                ExportModel_GLTF(temporary.u8string(),frozen);
            }
            auto reopened=PrepareGlb(temporary.u8string());
            if(!reopened.IsReady() || reopened.Evidence().HasRigOrAnimationPayload() ||
                reopened.Summary().objects!=candidate.Summary().objects) {
                error="The extracted pose did not reopen as a complete static model.";return false;
            }
            fs::copy_file(temporary,target,fs::copy_options::none);
            return true;
        } catch(const std::exception& ex) {error=ex.what();return false;}
    }

    ModelImportCandidate ModelImportCandidateService::PrepareModel(const std::string& sourcePath) const
    {
        return PrepareStaticModel(sourcePath);
    }
    ModelImportCandidate ModelImportCandidateService::PrepareModel(const std::string& sourcePath,
        const std::vector<ModelImportTextureRelink>& relinks) const
    { return PrepareWithRelinks(sourcePath,relinks); }
    ModelImportCandidate ModelImportCandidateService::PrepareGlb(const std::string& sourcePath) const
    {
        if (ImportService::ClassifyModelSourceFormat(sourcePath) == ModelSourceFormat::Glb)
            return PrepareStaticModel(sourcePath);
        ModelImportCandidate candidate;
        candidate.error_ = "The GLB compatibility entry point accepts GLB files only.";
        return candidate;
    }
    ModelImportCandidate ModelImportCandidateService::PrepareStaticModel(const std::string& sourcePath) const
    { return PrepareWithRelinks(sourcePath,{}); }
    void ModelImportCandidateService::PruneUnusedTextureDependencies(ModelImportCandidate& candidate)
    {
        for (size_t d = candidate.dependencies_.size(); d-- > 0;)
        {
            const auto& dependency = candidate.dependencies_[d];
            // MTL and external animation snapshots have no preview texture key.
            if (dependency.previewResourceName.empty()) continue;
            bool used = false;
            for (size_t i = 0; i < candidate.scene_->materials.GetCount() && !used; ++i)
                for (const auto& texture : candidate.scene_->materials[i].textures)
                    if (texture.name == dependency.previewResourceName) { used = true; break; }
            if (used) continue;
            candidate.dependencies_.erase(candidate.dependencies_.begin() + d);
            for (auto& animation : candidate.externalAnimations_)
                if (animation.dependencyIndex > d) --animation.dependencyIndex;
        }
    }

    bool ModelImportCandidateService::AssignTexture(ModelImportCandidate& candidate,
        const ModelImportTextureRelink& relink, std::string& error) const
    {
        if (!candidate.IsReady() || relink.materialIndex >= candidate.scene_->materials.GetCount() ||
            relink.textureSlot >= wi::scene::MaterialComponent::TEXTURESLOT_COUNT)
        { error = "Select a valid model material and map slot."; return false; }
        std::error_code ec;
        const auto path = fs::weakly_canonical(fs::absolute(fs::u8path(relink.sourcePath), ec), ec);
        ModelImportDependency d;
        if (ec || !fs::is_regular_file(path, ec) || ec || !ReadBytes(path, d.bytes))
        { error = "Selected map is missing or unreadable."; return false; }
        d.sourcePath = path.generic_u8string();
        d.explicitRelink = true;
        d.materialIndex = relink.materialIndex; d.textureSlot = relink.textureSlot;
        d.referenceName = "relink:" + std::to_string(relink.materialIndex) + ":" + std::to_string(relink.textureSlot);
        d.retainedRelativePath = "relinked/" + std::to_string(relink.materialIndex) + "/" +
            std::to_string(relink.textureSlot) + "/" + path.filename().generic_u8string();
        d.previewResourceName = (path.parent_path() / ".__renegade_preview" / GenerateStableId() / path.filename()).generic_u8string();
        const auto resource = wi::resourcemanager::Load(d.previewResourceName,
            wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA, d.bytes.data(), d.bytes.size());
        if (!resource.IsValid() || !resource.GetTexture().IsValid())
        { error = "Selected map could not decode. The previous assignment is unchanged."; return false; }
        auto& material = candidate.scene_->materials[relink.materialIndex];
        auto& texture = material.textures[relink.textureSlot];
        auto existing = std::find_if(candidate.dependencies_.begin(), candidate.dependencies_.end(),
            [&relink](const auto& value){ return value.explicitRelink &&
                value.materialIndex == relink.materialIndex && value.textureSlot == relink.textureSlot; });
        if (existing == candidate.dependencies_.end()) candidate.dependencies_.push_back(d);
        else *existing = d;
        texture.name = d.previewResourceName; texture.resource = resource;
        if (relink.textureSlot == wi::scene::MaterialComponent::NORMALMAP) material.normalMapStrength = 1;
        if (relink.textureSlot == wi::scene::MaterialComponent::OCCLUSIONMAP) material.SetOcclusionEnabled_Secondary(true);
        material.SetDirty();
        PruneUnusedTextureDependencies(candidate);
        error.clear();
        return true;
    }

    ModelImportCandidate ModelImportCandidateService::PrepareWithRelinks(const std::string& sourcePath,
        const std::vector<ModelImportTextureRelink>& relinks) const
    {
        ModelImportCandidate candidate;
        std::error_code ec;
        const fs::path source = fs::weakly_canonical(fs::absolute(fs::u8path(sourcePath), ec), ec);
        if (ec || !fs::is_regular_file(source, ec) || ec)
        {
            candidate.error_ = "Selected model source does not exist.";
            return candidate;
        }
        candidate.sourcePath_ = source.generic_u8string();
        candidate.sourceFormat_ = ImportService::ClassifyModelSourceFormat(candidate.sourcePath_);
        if (candidate.sourceFormat_ != ModelSourceFormat::Glb && candidate.sourceFormat_ != ModelSourceFormat::Fbx && candidate.sourceFormat_ != ModelSourceFormat::Obj)
        {
            candidate.error_ = "This model importer accepts GLB, FBX and OBJ files.";
            return candidate;
        }
        if (wi::graphics::GetDevice() == nullptr)
        {
            candidate.error_ = "Model conversion requires an initialized graphics device.";
            return candidate;
        }
        std::vector<std::uint8_t> sourceBytes;
        if (!ReadBytes(source, sourceBytes))
        {
            candidate.error_ = "Selected model source could not be read.";
            return candidate;
        }
        candidate.sourceBytes_ = sourceBytes.size();
        candidate.sourceFingerprint_ = Fingerprint(sourceBytes);
        if (candidate.sourceFormat_ == ModelSourceFormat::Fbx &&
            !SnapshotFbxTextures(source, candidate.dependencies_, candidate.error_, candidate.warnings_)) return candidate;
        if (candidate.sourceFormat_ == ModelSourceFormat::Obj)
        {
            std::ifstream obj(source);
            std::string line;
            std::set<std::string> retained;
            while (std::getline(obj, line))
            {
                std::istringstream fields(line);
                std::string keyword, name;
                fields >> keyword;
                if (keyword != "mtllib") continue;
                while (fields >> std::quoted(name))
                {
                    if (!name.empty() && name[0] == '#') break;
                    std::error_code pathError;
                    auto path = fs::weakly_canonical(source.parent_path() / fs::u8path(name), pathError);
                    ModelImportDependency d;
                    if (pathError || !ReadBytes(path, d.bytes))
                    { candidate.warnings_.push_back("Missing OBJ material library: " + name); continue; }
                    if (!retained.insert(path.generic_u8string()).second) continue;
                    d.sourcePath = path.generic_u8string();
                    d.referenceName = "mtllib:" + name;
                    d.retainedRelativePath = Within(path, source.parent_path())
                        ? path.lexically_relative(source.parent_path()).generic_u8string()
                        : "libraries/" + std::to_string(candidate.dependencies_.size()) + "/" + path.filename().generic_u8string();
                    candidate.dependencies_.push_back(std::move(d));
                }
            }
        }
        candidate.scene_ = wi::allocator::make_shared_single<wi::scene::Scene>();
        ClearWickedModelImporterFailureDiagnostic();
        try
        {
            if (candidate.sourceFormat_ == ModelSourceFormat::Fbx)
                {
                auto& scene=*candidate.scene_;
                ImportModel_FBX(candidate.sourcePath_,scene);
                // FBX camera nodes look along local +X. Wicked cameras look along +Z.
                // Keep the authored transform and animation targets on the parent.
                std::vector<wi::ecs::Entity> nodes;
                for(size_t i=0;i<scene.cameras.GetCount();++i)nodes.push_back(scene.cameras.GetEntity(i));
                for(auto parent:nodes){
                    const auto lens=*scene.cameras.GetComponent(parent);
                    scene.cameras.Remove(parent);
                    auto child=scene.Entity_CreateTransform("FBX camera lens");
                    scene.transforms.GetComponent(child)->RotateRollPitchYaw(DirectX::XMFLOAT3{0,DirectX::XM_PIDIV2,0});
                    scene.Component_Attach(child,parent,true);
                    scene.cameras.Create(child)=lens;
                }
            }
            else if (candidate.sourceFormat_ == ModelSourceFormat::Obj) ImportModel_OBJ(candidate.sourcePath_, *candidate.scene_);
            else
            {
                auto& scene = *candidate.scene_;
                ImportModel_GLTF(candidate.sourcePath_, scene);
                ApplyEmbeddedParallax(candidate, sourceBytes);
                // This stock GLB convention survives project-local source reimport.
                constexpr char solid[] = "Renegade_StaticCollision_";
                constexpr char proxy[] = "Renegade_CollisionOnly_";
                for (size_t i = 0; i < scene.objects.GetCount(); ++i)
                {
                    const auto entity = scene.objects.GetEntity(i);
                    auto* name = scene.names.GetComponent(entity);
                    if (!name) continue;
                    const bool hidden = name->name.compare(0, sizeof(proxy) - 1, proxy) == 0;
                    if (!hidden && name->name.compare(0, sizeof(solid) - 1, solid) != 0) continue;
                    name->name.erase(0, hidden ? sizeof(proxy) - 1 : sizeof(solid) - 1);
                    if (hidden) scene.objects[i].SetRenderable(false);
                    auto& body = scene.rigidbodies.Create(entity);
                    body.shape = wi::scene::RigidBodyPhysicsComponent::TRIANGLE_MESH;
                    body.mass = 0;
                    body.friction = .85f;
                }
            }
            (void)DisableDefaultHumanoidLookAt(*candidate.scene_);
            if (!RepairInvalidSkinWeights(*candidate.scene_, candidate.warnings_, candidate.error_))
            {
                candidate.scene_.reset();
                return candidate;
            }
            // Unique cache keys force the preview to use the exact snapshotted
            // bytes, even when a previous import cached the original filename.
            for (size_t i = 0; i < candidate.scene_->materials.GetCount(); ++i)
            {
                for(size_t slot=0;slot<wi::scene::MaterialComponent::TEXTURESLOT_COUNT;++slot)
                {
                    auto& texture=candidate.scene_->materials[i].textures[slot];
                    if (candidate.sourceFormat_ == ModelSourceFormat::Glb || texture.name.empty()) continue;
                    const std::string reference = texture.name;
                    auto found = std::find_if(candidate.dependencies_.begin(), candidate.dependencies_.end(),
                        [&texture](const auto& d){return d.referenceName == texture.name;});
                    if (found == candidate.dependencies_.end() && candidate.sourceFormat_ == ModelSourceFormat::Obj)
                    {
                        ModelImportDependency d;
                        auto path = fs::weakly_canonical(fs::u8path(reference), ec);
                        if (!ec && ReadBytes(path, d.bytes))
                        {
                            d.referenceName = reference;
                            d.sourcePath = path.generic_u8string();
                            d.retainedRelativePath = Within(path, source.parent_path())
                                ? path.lexically_relative(source.parent_path()).generic_u8string()
                                : "textures/" + std::to_string(candidate.dependencies_.size()) + "/" + path.filename().generic_u8string();
                            d.previewResourceName = (source.parent_path() / ".__renegade_preview" / GenerateStableId() / path.filename()).generic_u8string();
                            candidate.dependencies_.push_back(std::move(d));
                            found = candidate.dependencies_.end() - 1;
                        }
                    }
                    if (found != candidate.dependencies_.end())
                    {
                        auto resource = wi::resourcemanager::Load(found->previewResourceName,
                            wi::resourcemanager::Flags::IMPORT_RETAIN_FILEDATA, found->bytes.data(), found->bytes.size());
                        if (resource.IsValid() && resource.GetTexture().IsValid())
                        { texture.resource = resource; texture.name = found->previewResourceName; continue; }
                    }
                    candidate.warnings_.push_back("Material " + std::to_string(i + 1) + ", map " +
                        std::to_string(slot) + ": unavailable or unreadable texture " + reference);
                    texture.name.clear();
                    texture.resource = {};
                }
                candidate.scene_->materials[i].SetDirty();
            }
        }
        catch (const std::exception& exception) { candidate.error_ = std::string("Model conversion failed: ") + exception.what(); }
        catch (...) { candidate.error_ = "Model conversion failed with an unknown error."; }
        if (candidate.error_.empty())
        {
            std::set<std::pair<std::uint32_t,std::uint32_t>> slots;
            for (const auto& relink : relinks)
            {
                if (!slots.emplace(relink.materialIndex, relink.textureSlot).second ||
                    !AssignTexture(candidate, relink, candidate.error_))
                {
                    if (candidate.error_.empty()) candidate.error_ = "Duplicate texture assignment.";
                    break;
                }
            }
        }
        const auto importerFailure = ConsumeWickedModelImporterFailureDiagnostic();
        if (!importerFailure.empty() && candidate.error_.empty()) candidate.error_ = "Model converter reported: " + importerFailure;
        std::vector<std::uint8_t> after;
        if (candidate.error_.empty() && (!ReadBytes(source, after) || after != sourceBytes))
            candidate.error_ = "Model source changed during conversion.";
        for (const auto& d : candidate.dependencies_)
            if (candidate.error_.empty() && !d.sourcePath.empty() &&
                (!ReadBytes(fs::u8path(d.sourcePath), after) || after != d.bytes))
                candidate.error_ = "FBX texture changed during conversion: " + fs::u8path(d.sourcePath).filename().generic_u8string();
        if (!candidate.error_.empty()) { candidate.scene_.reset(); return candidate; }
        // Only retain maps that actually decoded and are used by the candidate.
        candidate.dependencies_.erase(std::remove_if(candidate.dependencies_.begin(), candidate.dependencies_.end(),
            [&candidate](const auto& d) {
                if (d.previewResourceName.empty() || d.explicitRelink) return false;
                for (size_t i = 0; i < candidate.scene_->materials.GetCount(); ++i)
                    for (const auto& texture : candidate.scene_->materials[i].textures)
                        if (texture.name == d.previewResourceName) return false;
                return true;
            }), candidate.dependencies_.end());
        candidate.summary_ = ImportService::Summarize(*candidate.scene_);
        candidate.evidence_ = ImportService::SummarizeModelEvidence(*candidate.scene_);
        if (candidate.summary_.meshes == 0 || candidate.summary_.objects == 0)
        {
            candidate.error_ = candidate.summary_.meshes == 0 && candidate.summary_.animations != 0
                ? "This file contains animation clips and no mesh. Open the character model first, then use Add Animation FBX."
                : "Model conversion produced no mesh and object content.";
            candidate.scene_.reset();
        }
        return candidate;
    }
}
