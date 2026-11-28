// Geometry for the visible body at the head of the stock meteor trail.
#pragma once

#include <cmath>
#include <vector>

namespace renegade::bridge
{
    inline void AttachMeteorBody(wi::scene::Scene& scene, wi::ecs::Entity trail)
    {
        // Stagger the rings and warp the radius to give the rock a broken silhouette.
        constexpr int sectors = 11, rings = 6;
        constexpr float pi = 3.14159265f;
        auto point = [&](int ring, int sector) -> XMFLOAT3 {
            if (ring == 0) return {.17f, 2.6f, -.15f};
            if (ring == rings) return {-.28f, -2.22f, .08f};
            sector %= sectors;
            const float latitude = pi * ring / rings;
            const float theta = 2 * pi * (sector + .45f * (ring % 2)) / sectors;
            const float r = std::sin(latitude) * (2.1f + .32f * std::sin(3*theta + ring)
                + .16f * std::cos(5*theta - 2*ring));
            return {r * std::cos(theta) + .2f * std::cos(latitude),
                2.4f * std::cos(latitude) + .16f * std::sin(2*theta + ring),
                .87f * r * std::sin(theta)};
        };
        std::vector<XMFLOAT3> crust, molten;
        auto fault = [](const XMFLOAT3& p) {
            return p.x + .42f*p.z + .47f*std::sin(2.4f*p.y + p.z)
                + .24f*std::sin(3.f*p.z - p.y);
        };
        auto facet = [&](XMFLOAT3 a, XMFLOAT3 b, XMFLOAT3 c) {
            const XMFLOAT3 vertices[] = {a,b,c};
            for (auto p : vertices) molten.push_back({p.x*.98f,p.y*.98f,p.z*.98f});
            // Cut the same winding fault through adjacent faces, keeping their common edges closed.
            for (float side : {-1.f, 1.f}) {
                XMFLOAT3 polygon[4];
                int count = 0;
                for (int i=0; i<3; ++i) {
                    const auto& p = vertices[i];
                    const auto& q = vertices[(i+1)%3];
                    const float d = side*fault(p) - .055f;
                    const float e = side*fault(q) - .055f;
                    if (d >= 0) polygon[count++] = p;
                    if ((d >= 0) != (e >= 0)) {
                        const float t = d / (d-e);
                        polygon[count++] = {p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t,p.z+(q.z-p.z)*t};
                    }
                }
                for (int i=2; i<count; ++i)
                    crust.insert(crust.end(),{polygon[0],polygon[i-1],polygon[i]});
            }
        };
        for (int r=0; r<rings; ++r) {
            for (int i=0; i<sectors; ++i) {
                const int j = i + (r % 2);
                if (r != 0) facet(point(r,i),point(r,i+1),point(r+1,j));
                if (r != rings-1) facet(point(r,i+1-r%2),point(r+1,i+1),point(r+1,i));
            }
        }
        auto makeSurface = [&](const char* name,const std::vector<XMFLOAT3>& vertices) {
            std::vector<uint32_t> indices(vertices.size());
            for (size_t i=0; i<indices.size(); ++i) indices[i]=static_cast<uint32_t>(i);
            return scene.Entity_CreateMeshFromData(name,indices.size(),indices.data(),vertices.size(),vertices.data());
        };
        const auto body = makeSurface("Meteor basalt crust",crust);
        scene.Component_Attach(body,trail,true);
        auto& rock = *scene.materials.GetComponent(body);
        rock.baseColor = {.095f,.057f,.041f,1};
        rock.roughness = .92f;
        rock.SetDoubleSided(true);
        const auto interior = makeSurface("Meteor incandescent fractures",molten);
        scene.Component_Attach(interior,body,true);
        auto& heat = *scene.materials.GetComponent(interior);
        heat.baseColor = {.65f,.093f,.005f,1};
        heat.emissiveColor = {1.f,.16f,.008f,3.3f};
        heat.SetDoubleSided(true);
    }
}
