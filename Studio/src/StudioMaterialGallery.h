#pragma once
#include <WickedEngine.h>
#include <wiShaderCompiler.h>
#include "renegade/bridge/StudioSession.h"
#include "renegade/bridge/MaterialService.h"
#include "StudioButtonVisual.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace renegade::studio
{
    // A preview is a draw call, never a scene object. Only the UI pipeline and
    // navigation state persist. Resource pointers are resolved at draw time.
    struct StudioMaterialGallery
    {
        using Material = wi::scene::MaterialComponent;
        using CommandList = wi::graphics::CommandList;
        wi::graphics::Shader vs, ps;
        wi::graphics::PipelineState pipeline;
        wi::graphics::Sampler sampler;
        bool attempted = false;
        int topRow = 0;
        int hover = -1;
        wi::ecs::Entity pinned = wi::ecs::INVALID_ENTITY;
        uint64_t revision = 0;

        bool Initialize()
        {
            using namespace wi::graphics;
            if (attempted) return pipeline.IsValid();
            attempted = true;
            auto* device = GetDevice();
            auto compile = [&](ShaderStage stage, const char* entry, Shader& shader)
            {
                wi::shadercompiler::CompilerInput in;
                in.format = device->GetShaderFormat();
                in.stage = stage;
                in.minshadermodel = ShaderModel::SM_6_0;
                in.flags = wi::shadercompiler::Flags::STRIP_REFLECTION;
                in.shadersourcefilename = wi::helper::GetCurrentPath() +
                    "/Content/shaders/RenegadeMaterialSphere.hlsl";
                in.entrypoint = entry;
                wi::shadercompiler::CompilerOutput out;
                wi::shadercompiler::Compile(in, out);
                if (!out.IsValid())
                {
                    wi::backlog::post(std::string("Material preview shader: ") + out.error_message);
                    return false;
                }
                return device->CreateShader(stage, out.shaderdata, out.shadersize, &shader);
            };
            if (!compile(ShaderStage::VS, "SphereVS", vs) ||
                !compile(ShaderStage::PS, "SpherePS", ps)) return false;
            SamplerDesc sam;
            sam.filter = Filter::MIN_MAG_MIP_LINEAR;
            sam.address_u = sam.address_v = sam.address_w = TextureAddressMode::WRAP;
            if (!device->CreateSampler(&sam, &sampler)) return false;
            PipelineStateDesc desc;
            desc.vs = &vs;
            desc.ps = &ps;
            desc.dss = wi::renderer::GetDepthStencilState(wi::enums::DSSTYPE_DEPTHDISABLED);
            desc.rs = wi::renderer::GetRasterizerState(wi::enums::RSTYPE_DOUBLESIDED);
            desc.bs = wi::renderer::GetBlendState(wi::enums::BSTYPE_TRANSPARENT);
            desc.pt = PrimitiveTopology::TRIANGLESTRIP;
            return device->CreatePipelineState(&desc, &pipeline);
        }

        void Sphere(const Material& m, float x, float y, float size,
            float width, float height, CommandList cmd) const
        {
            using namespace wi::graphics;
            auto* device = GetDevice();
            device->BindPipelineState(&pipeline, cmd);
            device->BindSampler(&sampler, 0, cmd);
            auto bind = [&](unsigned slot, int map, bool use, bool colour)
            {
                const auto& t = m.textures[map];
                if (use && t.GetGPUResource())
                {
                    const auto& image = t.resource.GetTexture();
                    if (image.GetDesc().array_size == 1 && image.GetDesc().depth == 1)
                    {
                        const int srgb = colour ? t.resource.GetTextureSRGBSubresource() : -1;
                        device->BindResource(&image, slot, cmd, srgb);
                        return true;
                    }
                }
                device->BindResource(wi::texturehelper::getWhite(), slot, cmd);
                return false;
            };
            const bool gloss = m.IsUsingSpecularGlossinessWorkflow();
            bind(0, Material::BASECOLORMAP, true, true);
            const bool normal = bind(1, Material::NORMALMAP, true, false);
            const bool surface = bind(2, Material::SURFACEMAP, true, gloss);
            bind(3, Material::EMISSIVEMAP, true, true);
            bind(4, Material::OCCLUSIONMAP, m.IsOcclusionEnabled_Secondary(), false);
            const auto state = bridge::CaptureMaterial(m);
            const struct
            {
                XMFLOAT4 bounds, tint, uv, emission, properties, options, specular;
            } params = {
                {2*x/width-1, 1-2*y/height, 2*size/width, -2*size/height},
                state.baseColor, state.texMulAdd, m.emissiveColor,
                {state.roughness, state.metalness, state.reflectance,
                    normal ? state.normalMapStrength : 0.f},
                {m.IsOcclusionEnabled_Primary() ? 1.f : 0.f, gloss && surface ? 1.f : 0.f,
                    state.shaderType == Material::SHADERTYPE_UNLIT ? 1.f : 0.f,
                    state.blendMode != wi::enums::BLENDMODE_OPAQUE || m.IsAlphaTestEnabled() ? 1.f : 0.f},
                m.specularColor
            };
            device->BindDynamicConstantBuffer(params, 0, cmd);
            device->Draw(4, 0, cmd);
        }

        struct Grid
        {
            int columns, rows, maxRow;
            float left, top, pitch, line, large;
            Grid(float x, float y, float width, float height, int count)
            {
                const float body = height - 52.f;
                large = width >= 500.f ? std::min(172.f, body) : 0.f;
                left = x + 10.f + (large > 0 ? large + 16.f : 0.f);
                top = y + 45.f;
                const float span = std::max(1.f, x + width - left - 18.f);
                columns = std::max(1, int(span / 103.f));
                rows = std::max(1, int(body / 90.f));
                pitch = span / columns;
                line = body / rows;
                maxRow = std::max(0, (count + columns - 1) / columns - rows);
            }
            int Hit(float x, float y, int row, int count) const
            {
                if (x < left || x >= left + columns*pitch || y < top || y >= top + rows*line)
                    return -1;
                const int i = (row + int((y-top)/line))*columns + int((x-left)/pitch);
                return i < count ? i : -1;
            }
        };

        wi::ecs::Entity largePreview = wi::ecs::INVALID_ENTITY;

        wi::ecs::Entity Update(float left, float top, float w, float h, XMFLOAT4 pointer, bool press)
        {
            auto* session = bridge::StudioSession::Current();
            if (!session || w < 128 || h < 120) return wi::ecs::INVALID_ENTITY;
            const auto& scenes = session->Scenes();
            const auto& list = scenes.GetScene().materials;
            if (revision != scenes.Revision())
            {
                revision = scenes.Revision();
                pinned = largePreview = wi::ecs::INVALID_ENTITY;
                topRow = 0;
            }
            const int count = int(list.GetCount());
            const Grid grid(left, top, w, h, count);
            if (pointer.x >= left && pointer.x < left + w && pointer.y >= top && pointer.y < top+h)
                topRow += pointer.z < -.1f ? 1 : pointer.z > .1f ? -1 : 0;
            topRow = std::clamp(topRow, 0, grid.maxRow);
            hover = grid.Hit(pointer.x, pointer.y, topRow, count);
            if (!press || !pipeline.IsValid()) return wi::ecs::INVALID_ENTITY;
            if (hover >= 0) return pinned = list.GetEntity(hover);
            const float y = grid.top+(grid.rows*grid.line-grid.large)*.5f;
            if (grid.large > 0 && pointer.x >= left+10 && pointer.x < left+10+grid.large &&
                pointer.y >= y && pointer.y < y+grid.large && list.Contains(largePreview))
                return pinned = largePreview;
            return wi::ecs::INVALID_ENTITY;
        }

        void Draw(float left, float top, float w, float h, float width, float height, CommandList cmd)
        {
            auto* session = bridge::StudioSession::Current();
            if (!session || w < 128 || h < 120) return;
            const auto& scene = session->Scenes().GetScene();
            const auto& list = scene.materials;
            const int count = int(list.GetCount());
            const Grid grid(left, top, w, h, count);
            const auto label = [&](const std::string& name, float x, float y, int size,
                wi::Color color, bool center = false)
            {
                wi::font::Params f(x,y,size,center ? wi::font::WIFALIGN_CENTER : wi::font::WIFALIGN_LEFT,
                    wi::font::WIFALIGN_CENTER,color);
                wi::font::Draw(name,f,cmd);
            };
            if (!count || !Initialize())
            {
                label(!count ? "No materials in this scene" : "Material preview shader unavailable",
                    left + 14, top + 68, 14, theme::Muted);
                return;
            }
            const auto title = [&](int i)
            {
                const auto* name = scene.names.GetComponent(list.GetEntity(i));
                return name && !name->name.empty() ? std::string(name->name) :
                    "Material " + std::to_string(i+1);
            };
            const auto shorten = [](std::string s, int n)
            {
                if (int(s.size()) <= n) return s;
                size_t end = size_t(std::max(1,n-3));
                while (end && (s[end] & 0xc0) == 0x80) --end;
                return s.substr(0,end) + "...";
            };
            const int first = std::clamp(topRow,0,grid.maxRow)*grid.columns;
            const int last = std::min(count, first + grid.columns*grid.rows);
            const auto selected = list.GetIndex(pinned);
            int focus = hover >= 0 && hover < count ? hover :
                selected < list.GetCount() ? int(selected) : -1;
            if (focus < 0)
            {
                // Prefer a textured example on opening, without scanning the scene.
                focus = first;
                for (int i = first; i < last; ++i)
                    if (list[i].textures[Material::BASECOLORMAP].GetGPUResource())
                    {
                        focus = i;
                        break;
                    }
            }
            if (w > 400)
            {
                label(shorten(title(focus), int((w-313)/7.5f)), left+155, top+20, 14, theme::Text);
                label(std::to_string(first+1) + " - " + std::to_string(last) + "  /  " +
                    std::to_string(count), left+w-104, top+20, 13, theme::Muted, true);
            }
            if (grid.large > 0)
            {
                largePreview = list.GetEntity(focus);
                const float x = left+10, y = grid.top+(grid.rows*grid.line-grid.large)*.5f;
                theme::ButtonRect(x,y,grid.large,grid.large,wi::Color(37,37,43,255),cmd,9);
                Sphere(list[focus],x,y,grid.large,width,height,cmd);
            }
            for (int i=first;i<last;++i)
            {
                const float x = grid.left + ((i-first)%grid.columns)*grid.pitch;
                const float y = grid.top + ((i-first)/grid.columns)*grid.line;
                const float size = std::min(grid.pitch-8,grid.line-19);
                const float cx = x + grid.pitch*.5f;
                const bool active = i==focus;
                if (active) theme::ButtonRect(cx-size*.5f-1,y-1,size+2,size+2,theme::Accent,cmd,7);
                theme::ButtonRect(cx-size*.5f,y,size,size,active ? wi::Color(53,43,37,255) :
                    wi::Color(38,38,44,255),cmd,6);
                Sphere(list[i],cx-size*.5f,y,size,width,height,cmd);
                auto caption = title(i);
                const auto split = caption.rfind(" | ");
                if (split != std::string::npos) caption.erase(0,split+3);
                const auto slash = caption.rfind(" / ");
                if (slash != std::string::npos) caption.erase(0, slash+3);
                label(shorten(caption,int((grid.pitch-10)/7)),cx,y+size+9,12,
                    active ? theme::AccentHover : theme::Text,true);
            }
            if (grid.maxRow)
            {
                const float track = grid.rows*grid.line;
                const float thumb = std::max(12.f,track*grid.rows/(grid.maxRow+grid.rows));
                theme::ButtonRect(left+w-10,grid.top,4,track,theme::Border,cmd,2);
                theme::ButtonRect(left+w-10,grid.top+(track-thumb)*topRow/grid.maxRow,4,thumb,theme::Muted,cmd,2);
            }
        }
    };
}
