#pragma once
#include "renegade/bridge/CommandService.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace renegade::bridge
{
    // A mapping belongs to one object and one material slot. Nothing is
    // allocated in the scene until a real edit. CPU UV0 and tangent streams
    // are native scene data, so Runtime needs no shader or sidecar changes.
    class SurfaceMapping
    {
        friend class SurfaceMaterialCommand;
        using Entity = wi::ecs::Entity;
        using Mesh = wi::scene::MeshComponent;
        using Scene = wi::scene::Scene;
        struct Corner { uint32_t index, before, after; };
        struct Vertex { uint32_t id, source; XMFLOAT2 uv; XMFLOAT4 tangent; };

        Entity object_ = 0, material_ = 0, original_ = 0, copy_ = 0;
        size_t count_ = 0, indexCount_ = 0, slot_ = 0;
        bool live_ = false, tangents_ = false;
        std::vector<Vertex> vertices_;
        std::vector<Corner> corners_;
        std::vector<uint32_t> seam_, triangles_;
        XMFLOAT4 axes_{1,0,0,1};
        XMFLOAT2 offset_{};

        static bool Shared(const Scene& scene, Entity mesh, Entity owner)
        {
            for (size_t i = 0; i < scene.objects.GetCount(); ++i)
                if (scene.objects[i].meshID == mesh && scene.objects.GetEntity(i) != owner)
                    return true;
            return false;
        }

        // Copy only authoring data. Cloning GPU allocation handles can
        // invalidate the source mesh when the preview is cancelled.
        static Mesh Clone(const Mesh& src)
        {
            Mesh dst;
            dst._flags = src._flags;
            dst.vertex_positions = src.vertex_positions;
            dst.vertex_normals = src.vertex_normals;
            dst.vertex_tangents = src.vertex_tangents;
            dst.vertex_uvset_0 = src.vertex_uvset_0;
            dst.vertex_uvset_1 = src.vertex_uvset_1;
            dst.vertex_atlas = src.vertex_atlas;
            dst.vertex_colors = src.vertex_colors;
            dst.vertex_windweights = src.vertex_windweights;
            dst.indices = src.indices;
            dst.subsets = src.subsets;
            dst.subsets_per_lod = src.subsets_per_lod;
            dst.tessellationFactor = src.tessellationFactor;
            return dst;
        }

        void Seam(Mesh& mesh, bool split) const
        {
            if (seam_.empty()) return;
            const auto resize = [&](auto& stream)
            {
                if (stream.empty()) return;
                stream.resize(count_ + (split ? seam_.size() : 0));
                if (split)
                    for (size_t i=0; i<seam_.size(); ++i)
                        stream[count_ + i] = stream[seam_[i]];
            };
            resize(mesh.vertex_positions);
            resize(mesh.vertex_normals);
            resize(mesh.vertex_tangents);
            resize(mesh.vertex_uvset_0);
            resize(mesh.vertex_uvset_1);
            resize(mesh.vertex_atlas);
            resize(mesh.vertex_colors);
            resize(mesh.vertex_windweights);
            for (const auto& c : corners_) mesh.indices[c.index] = split ? c.after : c.before;
        }

        void Write(Mesh& mesh) const
        {
            // Recompute from the grab baseline, never from the last frame.
            const bool rotate = axes_.y != 0 || axes_.z != 0 || axes_.x < 0;
            for (const auto& v : vertices_)
            {
                mesh.vertex_uvset_0[v.id] = {
                    axes_.x*v.uv.x + axes_.y*v.uv.y + offset_.x,
                    axes_.z*v.uv.x + axes_.w*v.uv.y + offset_.y };
                if (tangents_) mesh.vertex_tangents[v.id] = rotate ? XMFLOAT4(0,0,0,v.tangent.w) : v.tangent;
            }
            if (rotate && tangents_)
            {
                // Rebuild the U direction from the rotated triangles. A
                // positive scale and a turn preserve tangent handedness.
                using namespace DirectX;
                for (auto i : triangles_)
                {
                    const auto a=mesh.indices[i], b=mesh.indices[i+1], c=mesh.indices[i+2];
                    const auto p=XMLoadFloat3(&mesh.vertex_positions[a]);
                    const auto e1=XMLoadFloat3(&mesh.vertex_positions[b])-p;
                    const auto e2=XMLoadFloat3(&mesh.vertex_positions[c])-p;
                    const auto& t=mesh.vertex_uvset_0[a];
                    const auto& s=mesh.vertex_uvset_0[b];
                    const auto& r=mesh.vertex_uvset_0[c];
                    const float det = (s.x-t.x)*(r.y-t.y)-(r.x-t.x)*(s.y-t.y);
                    if (std::abs(det)<1e-16f) continue;
                    const auto dir=XMVector3Normalize(e1*(r.y-t.y)-e2*(s.y-t.y))*(det<0 ? -1.f : 1.f);
                    for (auto id : {a,b,c})
                    {
                        auto& tangent=mesh.vertex_tangents[id];
                        XMStoreFloat4(&tangent,XMLoadFloat4(&tangent)+dir);
                    }
                }
                for (const auto& v : vertices_)
                {
                    auto& t = mesh.vertex_tangents[v.id];
                    const auto n = XMLoadFloat3(&mesh.vertex_normals[v.id]);
                    const auto sum = XMLoadFloat4(&t);
                    const auto tangent = sum - n * XMVector3Dot(n,sum);
                    if (XMVectorGetX(XMVector3LengthSq(tangent)) < 1e-12f) t = v.tangent;
                    else XMStoreFloat4(&t,XMVectorSetW(XMVector3Normalize(tangent),v.tangent.w));
                }
            }
            mesh.CreateRenderData();
        }

        bool Matches(const Mesh& mesh, bool edited) const
        {
            const size_t size = count_ + (edited ? seam_.size() : 0);
            return mesh.vertex_positions.size() == size && mesh.vertex_uvset_0.size() == size &&
                mesh.indices.size() == indexCount_ && slot_ < mesh.subsets.size() &&
                mesh.subsets[slot_].materialID == material_ &&
                (!tangents_ || (mesh.vertex_tangents.size()==size && mesh.vertex_normals.size()==size));
        }

    public:
        static std::shared_ptr<SurfaceMapping> Begin(const Scene& scene, Entity object,
            size_t slot, Entity material)
        {
            const auto* o = scene.objects.GetComponent(object);
            const auto* m = o ? scene.meshes.GetComponent(o->meshID) : nullptr;
            if (!m || m->IsSkinned() || m->IsDynamic() || !m->morph_targets.empty() ||
                !m->vertex_boneindices.empty() || !m->vertex_boneweights.empty() ||
                !m->vertex_boneindices2.empty() || !m->vertex_boneweights2.empty() ||
                scene.softbodies.Contains(o->meshID) || scene.impostors.Contains(o->meshID) ||
                m->indices.empty() || slot >= m->subsets.size() ||
                m->subsets[slot].materialID != material) return {};
            const size_t n = m->vertex_positions.size();
            const auto valid = [n](const auto& stream){return stream.empty() || stream.size()==n;};
            if (!n || m->vertex_uvset_0.size()!=n || !valid(m->vertex_normals) ||
                !valid(m->vertex_tangents) || !valid(m->vertex_uvset_1) || !valid(m->vertex_atlas) ||
                !valid(m->vertex_colors) || !valid(m->vertex_windweights) ||
                (m->vertex_normals.empty() != m->vertex_tangents.empty())) return {};
            const size_t stride = m->subsets_per_lod ? m->subsets_per_lod : m->subsets.size();
            if (m->subsets.size() % stride) return {};
            slot %= stride;
            auto result = std::make_shared<SurfaceMapping>();
            auto& d = *result;
            d.object_=object;
            d.original_=o->meshID;
            d.material_=material;
            d.count_=n;
            d.indexCount_=m->indices.size();
            d.slot_=slot;
            d.tangents_=!m->vertex_tangents.empty();

            // Split only vertices crossing a slot boundary. Keep the
            // corresponding slot on every LOD in the same mapping.
            std::vector<uint8_t> use(n), ranges(d.indexCount_);
            for (size_t j=0; j<m->subsets.size(); ++j)
            {
                const auto& subset=m->subsets[j];
                const bool target=(j % stride)==slot;
                if ((target && subset.materialID != material && subset.indexCount) ||
                    size_t(subset.indexOffset)+subset.indexCount>d.indexCount_ ||
                    subset.indexCount%3) return {};
                for (uint32_t k=0; k<subset.indexCount; ++k)
                {
                    const auto index=subset.indexOffset+k;
                    const auto id=m->indices[index];
                    if (id>=n || ranges[index]++) return {};
                    use[id] |= target ? 1 : 2;
                    if (target && k%3==0) d.triangles_.push_back(index);
                }
            }
            if (d.triangles_.empty()) return {};
            std::vector<uint32_t> split(n);
            for (uint32_t i=0; i<n; ++i)
            {
                if (!(use[i]&1)) continue;
                auto id=i;
                if (use[i]==3)
                {
                    if (!o->vertex_ao.empty() || o->wetmap.IsValid()) return {};
                    split[i]=id=uint32_t(n+d.seam_.size());
                    d.seam_.push_back(i);
                }
                d.vertices_.push_back({id,i,m->vertex_uvset_0[i],
                    d.tangents_ ? m->vertex_tangents[i] : XMFLOAT4{}});
            }
            if (!d.seam_.empty())
                for (auto first : d.triangles_)
                    for (auto k=first; k<first+3; ++k)
                    {
                        const auto id=m->indices[k];
                        if (use[id]==3) d.corners_.push_back({k,id,split[id]});
                    }
            if (Shared(scene,d.original_,object)) d.copy_=wi::ecs::CreateEntity();
            return result;
        }

        // Interpolate the saved coordinates of the exact triangle under
        // the pointer. Inverting last frame's edited UV can feed rounding
        // error back into the next drag, even with a stationary mouse.
        bool BaseUV(uint32_t a, uint32_t b, uint32_t c, XMFLOAT2 bary, XMFLOAT2& uv) const
        {
            const auto lookup = [&](uint32_t id) -> const XMFLOAT2*
            {
                if (id>=count_)
                {
                    if (id-count_>=seam_.size()) return nullptr;
                    id=seam_[id-count_];
                }
                const auto it=std::lower_bound(vertices_.begin(),vertices_.end(),id,
                    [](const Vertex& v, uint32_t key){return v.source<key;});
                return it!=vertices_.end() && it->source==id ? &it->uv : nullptr;
            };
            const auto *p=lookup(a), *q=lookup(b), *r=lookup(c);
            if (!p || !q || !r) return false;
            using namespace DirectX;
            XMStoreFloat2(&uv,XMVectorBaryCentric(XMLoadFloat2(p),XMLoadFloat2(q),XMLoadFloat2(r),
                bary.x,bary.y));
            return std::isfinite(uv.x) && std::isfinite(uv.y);
        }

        bool Preview(Scene& scene, const XMFLOAT4& original, const XMFLOAT4& current, float degrees)
        {
            if (original.x<=0 || original.y<=0 || current.x<=0 || current.y<=0) return false;
            const float angle=degrees*.017453292519943295f;
            const float c=std::cos(angle), s=std::sin(angle);
            XMFLOAT4 axes(c*current.x/original.x,s*current.y/original.x,
                -s*current.x/original.y,c*current.y/original.y);
            XMFLOAT2 offset((current.z-original.z)/original.x,(current.w-original.w)/original.y);
            if (!std::isfinite(axes.x+axes.y+axes.z+axes.w+offset.x+offset.y)) return false;
            if (axes.x==1 && axes.y==0 && axes.z==0 && axes.w==1 &&
                std::abs(offset.x)<1e-7f && std::abs(offset.y)<1e-7f) return Restore(scene);
            if (live_ && axes_.x==axes.x && axes_.y==axes.y && axes_.z==axes.z &&
                axes_.w==axes.w && offset_.x==offset.x && offset_.y==offset.y) return true;
            axes_=axes;
            offset_=offset;
            return Apply(scene);
        }

        XMFLOAT2 Centre() const
        {
            XMFLOAT2 lo=vertices_.front().uv, hi=lo;
            for (const auto& v : vertices_)
            {
                lo.x=std::min(lo.x,v.uv.x);
                lo.y=std::min(lo.y,v.uv.y);
                hi.x=std::max(hi.x,v.uv.x);
                hi.y=std::max(hi.y,v.uv.y);
            }
            return {(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
        }

        bool Live() const { return live_; }

        bool Apply(Scene& scene)
        {
            auto* object=scene.objects.GetComponent(object_);
            const Entity expected=live_ && copy_ ? copy_ : original_;
            auto* mesh=scene.meshes.GetComponent(expected);
            if (!object || object->meshID!=expected || !mesh || !Matches(*mesh,live_)) return false;
            if (!live_)
            {
                if (copy_)
                {
                    if (scene.meshes.Contains(copy_)) return false;
                    auto local=Clone(*mesh);
                    mesh=&scene.meshes.Create(copy_);
                    *mesh=std::move(local);
                    object->meshID=copy_;
                }
                Seam(*mesh,true);
                if (copy_ && mesh->IsBVHEnabled()) mesh->BuildBVH();
            }
            Write(*mesh);
            live_=true;
            return true;
        }

        bool Restore(Scene& scene)
        {
            if (!live_) return true;
            const auto id=copy_ ? copy_ : original_;
            auto* object=scene.objects.GetComponent(object_);
            auto* mesh=scene.meshes.GetComponent(id);
            if (!object || object->meshID!=id || !mesh || !Matches(*mesh,true) ||
                !scene.meshes.Contains(original_)) return false;
            if (copy_)
            {
                object->meshID=original_;
                if (!Shared(scene,copy_,object_)) scene.meshes.Remove(copy_);
            }
            else
            {
                for (const auto& v : vertices_)
                {
                    mesh->vertex_uvset_0[v.source]=v.uv;
                    if (tangents_) mesh->vertex_tangents[v.source]=v.tangent;
                }
                Seam(*mesh,false);
                mesh->CreateRenderData();
            }
            live_=false;
            return true;
        }
    };

    class SurfaceMappingCommand final : public ICommand
    {
        wi::scene::Scene& scene_;
        std::shared_ptr<SurfaceMapping> edit_;
    public:
        SurfaceMappingCommand(wi::scene::Scene& scene, std::shared_ptr<SurfaceMapping> edit)
            : scene_(scene), edit_(std::move(edit)) {}
        bool Execute() override { return edit_->Apply(scene_); }
        bool TryUndo() override { return edit_->Restore(scene_); }
        void Undo() override { (void)TryUndo(); }
    };
}
