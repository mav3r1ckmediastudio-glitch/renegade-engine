#include "StudioApplication.h"
#include "InspectorProfile.h"
#include "renegade/bridge/AtmosphereCommand.h"
#include "renegade/bridge/ProjectMaterials.h"
#include <utility>
#include "renegade/bridge/SurfaceMaterialCommand.h"

#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/CreatorTextureWorkflowService.h"
#include "renegade/bridge/FootstepSurface.h"
#include "renegade/bridge/MaterialTextureAssetService.h"

#include <algorithm>
#include <filesystem>
#include "renegade/bridge/ImpactDefaultsService.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <array>
#include <filesystem>
#include <memory>
#include <sstream>
#include <cstdio>

namespace
{
    namespace fs = std::filesystem;
    using renegade::bridge::MaterialTextureSlot;

    constexpr std::array<MaterialTextureSlot, 5> Gate4TextureSlots = {
        MaterialTextureSlot::BaseColor,
        MaterialTextureSlot::Normal,
        MaterialTextureSlot::Surface,
        MaterialTextureSlot::Emissive,
        MaterialTextureSlot::Occlusion,
    };

    // Sliders have no pick ray. Only edit an unambiguous slot on a
    // directly selected object. A group needs a viewport grab first.
    int MappingSlot(const wi::scene::Scene& scene, wi::ecs::Entity owner, wi::ecs::Entity material)
    {
        const auto* object=scene.objects.GetComponent(owner);
        const auto* mesh=object ? scene.meshes.GetComponent(object->meshID) : nullptr;
        if (!mesh || mesh->vertex_uvset_0.empty()) return -1;
        uint32_t first=0, last=0;
        mesh->GetLODSubsetRange(0,first,last);
        int slot=-1;
        for (auto i=first; i<last && i<mesh->subsets.size(); ++i)
        {
            if (mesh->subsets[i].materialID != material || !mesh->subsets[i].indexCount) continue;
            if (slot!=-1) return -1;
            slot=int(i);
        }
        return slot;
    }

    void EndMapping(wi::scene::Scene& scene, renegade::bridge::CommandService& commands,
        std::shared_ptr<renegade::bridge::SurfaceMapping>& draft, bool apply)
    {
        if (draft && draft->Live())
        {
            if (!apply || !commands.RecordExecuted(
                std::make_unique<renegade::bridge::SurfaceMappingCommand>(scene,draft)))
                (void)draft->Restore(scene);
        }
        draft.reset();
    }

    constexpr std::array<const char*, 3> MapNames = {"Albedo", "Normal", "Surface"};

    const char* TextureSlotUiName(const MaterialTextureSlot slot) noexcept
    {
        switch (slot)
        {
        case MaterialTextureSlot::BaseColor: return "BASE COLOUR";
        case MaterialTextureSlot::Normal: return "NORMAL";
        case MaterialTextureSlot::Surface: return "PACKED SURFACE";
        case MaterialTextureSlot::Emissive: return "EMISSIVE";
        case MaterialTextureSlot::Occlusion: return "OCCLUSION / AO";
        }
        return "TEXTURE";
    }

    std::string MaterialDisplayName(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity entity,
        const std::size_t index)
    {
        const auto* name = scene.names.GetComponent(entity);
        if (name != nullptr && !name->name.empty())
            return name->name;
        return "MATERIAL " + std::to_string(index + 1);
    }

    std::string BoundTextureDisplay(
        const wi::scene::Scene& scene,
        const wi::ecs::Entity materialEntity,
        const MaterialTextureSlot slot,
        const renegade::bridge::AssetRegistry* registry,
        std::string& detail)
    {
        detail.clear();
        const auto* material = scene.materials.GetComponent(materialEntity);
        if (material == nullptr)
            return "MISSING MATERIAL";

        const auto* metadata = scene.metadatas.GetComponent(materialEntity);
        if (metadata != nullptr &&
            metadata->string_values.has(
                renegade::bridge::MaterialTextureSlotMetadataKey(slot)))
        {
            const auto assetId = metadata->string_values.get(
                renegade::bridge::MaterialTextureSlotMetadataKey(slot));
            detail = "Governed asset ID: " + assetId;
            if (registry != nullptr)
            {
                const auto found = std::find_if(
                    registry->records.begin(), registry->records.end(),
                    [&assetId](const renegade::bridge::AssetRecord& record)
                    { return record.assetId == assetId; });
                if (found != registry->records.end())
                {
                    detail += "\nProject product: " + found->projectRelativePath;
                    const auto file = fs::u8path(found->projectRelativePath)
                        .filename().generic_u8string();
                    if (!file.empty())
                        return file;
                }
            }
            return assetId.size() > 12 ? assetId.substr(0, 12) + "..." : assetId;
        }

        const auto& texture = material->textures[
            renegade::bridge::WickedTextureSlot(slot)];
        if (!texture.name.empty())
        {
            detail = "Native Wicked texture: " + texture.name;
            return fs::u8path(texture.name).filename().generic_u8string();
        }
        if (texture.resource.IsValid())
        {
            detail = "Live embedded/native Wicked texture resource";
            return "LIVE / EMBEDDED";
        }
        return "EMPTY";
    }
}

namespace renegade::studio
{
    bool MaterialSampleButton::Contains(float x, float y) const noexcept
    {
        if (!IsVisible() || !IsEnabled() || x < translation.x || y < translation.y ||
            x >= translation.x + scale.x || y >= translation.y + scale.y)
            return false;
        // Scrolling can leave the widget over the tab strip but outside its parent.
        for (auto* w = parent; w != nullptr; w = w->parent)
        {
            if (!w->IsVisible() || x < w->scissorRect.left || x >= w->scissorRect.right ||
                y < w->scissorRect.top || y >= w->scissorRect.bottom)
                return false;
        }
        return true;
    }

    void MaterialSampleButton::Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const
    {
        if (!IsVisible()) return;
        ApplyScissor(canvas, scissorRect, cmd);
        const float x = translation.x, y = translation.y, w = scale.x, h = scale.y;
        const auto mouse = wi::input::GetPointer();
        const bool hot = Contains(mouse.x, mouse.y);
        const auto edge = hot ? theme::Accent : theme::Border;
        auto label = [&](const std::string& text, float cx, float cy, int size, wi::Color colour)
        {
            wi::font::Params font(cx, cy, size, wi::font::WIFALIGN_CENTER,
                wi::font::WIFALIGN_CENTER, colour);
            font.bolden = .05f;
            wi::font::Draw(text, font, cmd);
        };
        if (swatch)
        {
            char hex[10];
            std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", int(tint.getR()), int(tint.getG()), int(tint.getB()));
            label(GetText(), x + 38, y + h * .5f, 13, theme::Text);
            theme::ButtonRect(x + 85, y + 2, w - 85, h - 4, edge, cmd);
            theme::ButtonRect(x + 86, y + 3, w - 87, h - 6, theme::Idle, cmd);
            theme::ButtonRect(x + 90, y + 6, w - 164, h - 12, tint, cmd, 2);
            label(hex, x + w - 38, y + h * .5f, 12, theme::Text);
            return;
        }
        const float side = std::min(w, h - 21.f);
        const float left = x + (w - side) * .5f;
        theme::ButtonRect(left, y, side, side, edge, cmd, 5);
        theme::ButtonRect(left + 1, y + 1, side - 2, side - 2, theme::Idle, cmd);
        if (sample.IsValid() && sample.GetTexture().IsValid())
        {
            wi::image::Params p(left + 2, y + 2, side - 4, side - 4);
            p.enableCornerRounding();
            for (auto& corner : p.corners_rounding) { corner.radius = 3; corner.segments = 6; }
            p.blendFlag = wi::enums::BLENDMODE_OPAQUE;
            wi::image::Draw(&sample.GetTexture(), p, cmd);
        }
        else
            icons::Draw("add", x + w * .5f - 10, y + side * .5f - 10, 20, hot ? theme::AccentHover : theme::Muted, cmd);
        label(GetText(), x + w * .5f, y + side + 11, 12, hot ? theme::AccentHover : theme::Text);
    }

#include "StudioSurfaceTools.inl"

    void StudioRenderPath::CreateMaterialInspector()
    {
        CreateInspectorTools();
        const auto createSection = [this](
            wi::gui::Label& label,
            const char* name,
            const char* text)
        {
            label.Create(name);
            label.SetText(text);
            label.font.params.size = 13;
            label.font.params.color = wi::Color(178, 178, 176, 255);
            label.font.params.h_align = wi::font::WIFALIGN_LEFT;
            label.SetColor(wi::Color::Transparent());
            inspectorPanel_.AddWidget(&label);
        };

        createSection(materialLabel_, "Gate 4 Material Section",
            "MATERIAL // NATIVE WICKED");

        for (std::size_t i = 0; i < materialMapButtons_.size(); ++i)
        {
            auto& tile = materialMapButtons_[i];
            tile.Create(std::string("Material map ") + MapNames[i]);
            tile.SetText(MapNames[i]);
            tile.OnClick([this, i](const wi::gui::EventArgs&) { OpenMaterialMap(i); });
            inspectorPanel_.AddWidget(&tile);
        }
        studioChrome_.materialTextureAction = [this](const bridge::AssetCatalogueEntry* entry, float x, float y)
        {
            return UseBrowserTexture(entry, x, y);
        };

        mappingEdit_.Create("Edit Mapping");
        mappingEdit_.SetTooltip("Adjust the mapping only on the surface you grab.");
        mappingEdit_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (mapping_.active) FinishTextureMapping(true);
            else BeginTextureMapping();
        });
        inspectorPanel_.AddWidget(&mappingEdit_);
        mappingCancel_.Create("Cancel mapping");
        mappingCancel_.SetText("Cancel");
        mappingCancel_.OnClick([this](const wi::gui::EventArgs&) { FinishTextureMapping(false); });
        inspectorPanel_.AddWidget(&mappingCancel_);

        materialAdvanced_.Create("Advanced settings");
        materialAdvanced_.SetCheck(false);
        materialAdvanced_.OnClick([this](const wi::gui::EventArgs&) { QueueInspectorRefresh(); });
        inspectorPanel_.AddWidget(&materialAdvanced_);
        materialColour_.Create("Material base colour");
        materialColour_.SetText("Base colour");
        materialColour_.swatch = true;
        materialColour_.SetTooltip("Tint the albedo. Opacity is independent.");
        materialColour_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (materialWheelOpen_) { FinishMaterialColour(false); return; }
            materialWheel_.SetPickColor(materialColour_.tint);
            materialColourEdited_ = false;
            materialWheelOpen_ = true;
            QueueInspectorRefresh();
        });
        inspectorPanel_.AddWidget(&materialColour_);
        materialWheel_.Create("", wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        materialWheel_.SetControlSize(0);
        materialWheel_.HideFields();
        materialWheel_.OnColorChanged([this](const wi::gui::EventArgs&)
        {
            materialColour_.tint = materialWheel_.GetPickColor();
            materialColourEdited_ = true;
        });
        inspectorPanel_.AddWidget(&materialWheel_);
        materialApply_.Create("Apply material colour");
        materialApply_.SetText("Apply");
        materialApply_.SetAccentOutlineStyle(true);
        materialApply_.OnClick([this](const wi::gui::EventArgs&) { FinishMaterialColour(true); });
        inspectorPanel_.AddWidget(&materialApply_);
        materialCancel_.Create("Cancel material colour");
        materialCancel_.SetText("Cancel");
        materialCancel_.OnClick([this](const wi::gui::EventArgs&) { FinishMaterialColour(false); });
        inspectorPanel_.AddWidget(&materialCancel_);

        materialSelector_.Create("Material Target");
        materialSelector_.SetTooltip(
            "Choose one material referenced by this object/reusable asset. Mesh subset bindings and imported hierarchy remain unchanged.");
        materialSelector_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            materialInspectorEntity_ = static_cast<wi::ecs::Entity>(args.userdata);
            if (session_ != nullptr)
            {
                QueueInspectorRefresh();
                RefreshStatus();
            }
        });
        inspectorPanel_.AddWidget(&materialSelector_);

        materialShaderType_.Create("Material Shader Type");
        using Material = wi::scene::MaterialComponent;
        materialShaderType_.AddItem("Standard PBR", Material::SHADERTYPE_PBR);
        materialShaderType_.AddItem("PBR // PLANAR REFLECTION", Material::SHADERTYPE_PBR_PLANARREFLECTION);
        materialShaderType_.AddItem("PBR // PARALLAX OCCLUSION", Material::SHADERTYPE_PBR_PARALLAXOCCLUSIONMAPPING);
        materialShaderType_.AddItem("PBR // ANISOTROPIC", Material::SHADERTYPE_PBR_ANISOTROPIC);
        materialShaderType_.AddItem("WATER", Material::SHADERTYPE_WATER);
        materialShaderType_.AddItem("CARTOON", Material::SHADERTYPE_CARTOON);
        materialShaderType_.AddItem("UNLIT", Material::SHADERTYPE_UNLIT);
        materialShaderType_.AddItem("PBR // CLOTH", Material::SHADERTYPE_PBR_CLOTH);
        materialShaderType_.AddItem("PBR // CLEARCOAT", Material::SHADERTYPE_PBR_CLEARCOAT);
        materialShaderType_.AddItem("PBR // CLOTH + CLEARCOAT", Material::SHADERTYPE_PBR_CLOTH_CLEARCOAT);
        materialShaderType_.AddItem("PBR // TERRAIN BLENDED", Material::SHADERTYPE_PBR_TERRAINBLENDED);
        materialShaderType_.AddItem("INTERIOR MAPPING", Material::SHADERTYPE_INTERIORMAPPING);
        materialShaderType_.SetTooltip(
            "Native Wicked material shader. Custom SDK shaders remain SDK-owned and are not replaced by Gate 4.");
        materialShaderType_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedMaterialShader(
                static_cast<Material::SHADERTYPE>(args.userdata));
        });
        inspectorPanel_.AddWidget(&materialShaderType_);

        materialBlendMode_.Create("Material Blend Mode");
        materialBlendMode_.AddItem("OPAQUE", wi::enums::BLENDMODE_OPAQUE);
        materialBlendMode_.AddItem("ALPHA", wi::enums::BLENDMODE_ALPHA);
        materialBlendMode_.AddItem("PREMULTIPLIED", wi::enums::BLENDMODE_PREMULTIPLIED);
        materialBlendMode_.AddItem("ADDITIVE", wi::enums::BLENDMODE_ADDITIVE);
        materialBlendMode_.AddItem("MULTIPLY", wi::enums::BLENDMODE_MULTIPLY);
        materialBlendMode_.AddItem("INVERSE", wi::enums::BLENDMODE_INVERSE);
        materialBlendMode_.SetTooltip("Native Wicked material blend mode.");
        materialBlendMode_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedMaterialBlend(
                static_cast<wi::enums::BLENDMODE>(args.userdata));
        });
        inspectorPanel_.AddWidget(&materialBlendMode_);

        objectSurfaceLabel_.Create("Object Surface Type Label");
        objectSurfaceLabel_.SetText("SURFACE TYPE");
        objectSurfaceLabel_.SetVisible(false);
        inspectorPanel_.AddWidget(&objectSurfaceLabel_);
        materialImpactSurface_.Create("Surface Type");
        materialImpactSurface_.SetVisible(false);
        for (const auto type : {
            bridge::ImpactSurfaceType::Default,
            bridge::ImpactSurfaceType::Metal,
            bridge::ImpactSurfaceType::Wood,
            bridge::ImpactSurfaceType::Concrete,
            bridge::ImpactSurfaceType::Stone,
            bridge::ImpactSurfaceType::Dirt,
            bridge::ImpactSurfaceType::Glass,
            bridge::ImpactSurfaceType::Water})
        {
            materialImpactSurface_.AddItem(
                bridge::ImpactSurfaceTypeName(type),
                static_cast<std::uint64_t>(type));
        }
        materialImpactSurface_.SetTooltip(
            "Choose this object's surface. Hitscan and travelling projectiles automatically "
            "use matching impact effects and marks. Other objects are unchanged.");
        materialImpactSurface_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplySelectedMaterialImpactSurface(
                static_cast<bridge::ImpactSurfaceType>(args.userdata));
        });
        inspectorPanel_.AddWidget(&materialImpactSurface_);
        objectFootstepSurface_.Create("Footstep surface");
        objectFootstepSurface_.SetVisible(false);
        objectFootstepSurface_.AddItem("Footsteps: Automatic",0);
        for (size_t i = 0; i < std::size(bridge::FootstepSurfaces); ++i) {
            const auto label = std::string("Footsteps: ") + (bridge::FootstepSurfaces[i].folder + 3);
            objectFootstepSurface_.AddItem(label, i + 1);
        }
        objectFootstepSurface_.SetTooltip("Choose the sound of footsteps on this object and its children.");
        objectFootstepSurface_.OnSelect([this](const wi::gui::EventArgs& args) {
            if (!session_ || !session_->Selection().HasSelection()) return;
            if (session_->Commands().Execute(std::make_unique<bridge::SetFootstepSurfaceCommand>(
                session_->Scenes().GetScene(),session_->Selection().SelectedEntity(),size_t(args.userdata)))) {
                QueueInspectorRefresh();
                RefreshStatus();
            }
        });
        inspectorPanel_.AddWidget(&objectFootstepSurface_);

        createSection(materialCoreLabel_, "Gate 4 Material Core",
            "PBR // CORE PROPERTIES");

        const auto createSlider = [this](
            SceneInspectorSlider& slider,
            const char* name,
            const char* label,
            const char* tooltip,
            const MaterialField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            slider.Create(minimum, maximum, 0.0f, steps, name, label);
            slider.SetTooltip(tooltip);
            slider.OnDragStarted([this, field](const float)
            { BeginMaterialSlider(field); });
            slider.OnValuePreview([this, field](const float value)
            { PreviewMaterialSlider(field, value); });
            slider.OnValueCommitted([this, field](const float value)
            { CommitMaterialSlider(field, value); });
            inspectorPanel_.AddWidget(&slider);
        };

        createSlider(materialBaseColorRed_, "Material Base Red", "BASE COLOUR // R",
            "Native base-colour red channel.", MaterialField::BaseColorRed, 0, 1, 255);
        createSlider(materialBaseColorGreen_, "Material Base Green", "BASE COLOUR // G",
            "Native base-colour green channel.", MaterialField::BaseColorGreen, 0, 1, 255);
        createSlider(materialBaseColorBlue_, "Material Base Blue", "BASE COLOUR // B",
            "Native base-colour blue channel.", MaterialField::BaseColorBlue, 0, 1, 255);
        createSlider(materialOpacity_, "Material Opacity", "OPACITY",
            "Base-colour alpha. Use an appropriate blend mode for translucent rendering.",
            MaterialField::Opacity, 0, 1, 255);
        createSlider(materialMetalness_, "Material Metalness", "METALNESS",
            "Metallic response of the native PBR material.", MaterialField::Metalness, 0, 1, 255);
        createSlider(materialRoughness_, "Material Roughness", "ROUGHNESS",
            "Surface microsurface roughness.", MaterialField::Roughness, 0, 1, 255);
        createSlider(materialReflectance_, "Material Reflectance", "REFLECTANCE",
            "Native dielectric reflectance amount.", MaterialField::Reflectance, 0, 1, 255);
        createSlider(materialNormalStrength_, "Material Normal Strength", "NORMAL MAP // STRENGTH",
            "How strongly the native normal map perturbs the surface normal.",
            MaterialField::NormalMapStrength, 0, 4, 1000);
        createSlider(materialAlphaRef_, "Material Alpha Cutoff", "ALPHA CUTOFF",
            "Native alpha-test reference. Values below 1 enable alpha testing.",
            MaterialField::AlphaRef, 0, 1, 255);
        createSlider(materialEmissiveRed_, "Material Emissive Red", "EMISSIVE // R",
            "Emissive colour red channel.", MaterialField::EmissiveRed, 0, 1, 255);
        createSlider(materialEmissiveGreen_, "Material Emissive Green", "EMISSIVE // G",
            "Emissive colour green channel.", MaterialField::EmissiveGreen, 0, 1, 255);
        createSlider(materialEmissiveBlue_, "Material Emissive Blue", "EMISSIVE // B",
            "Emissive colour blue channel.", MaterialField::EmissiveBlue, 0, 1, 255);
        createSlider(materialEmissiveStrength_, "Material Emissive Strength", "EMISSIVE // STRENGTH",
            "Native emissive intensity.", MaterialField::EmissiveStrength, 0, 100, 2000);

        const auto createToggle = [this](
            SceneInspectorCheckBox& checkbox,
            const char* name,
            const char* tooltip,
            const MaterialToggle toggle)
        {
            checkbox.Create(name);
            checkbox.SetTooltip(tooltip);
            checkbox.OnClick([this, toggle](const wi::gui::EventArgs& args)
            { ApplySelectedMaterialToggle(toggle, args.bValue); });
            inspectorPanel_.AddWidget(&checkbox);
        };
        createToggle(materialReceiveShadow_, "Receive shadow: ",
            "Allow native Wicked lighting shadows to fall on this material.",
            MaterialToggle::ReceiveShadow);
        createToggle(materialCastShadow_, "Cast shadow: ",
            "Allow geometry using this material to cast native Wicked shadows.",
            MaterialToggle::CastShadow);
        createToggle(materialUseVertexColors_, "Vertex colours: ",
            "Multiply/use mesh vertex colour data in this material.",
            MaterialToggle::UseVertexColors);
        createToggle(materialDoubleSided_, "Double sided: ",
            "Render both sides of polygons using this material.",
            MaterialToggle::DoubleSided);

        createSection(materialUvLabel_, "Gate 4 Material UV", "UV // TEXTURE TRANSFORM");
        createSlider(materialTilingU_, "Material Tiling U", "Tiling U",
            "Native Wicked texture-coordinate multiplier U.", MaterialField::TilingU, 0.01f, 10, 1000);
        createSlider(materialTilingV_, "Material Tiling V", "Tiling V",
            "Native Wicked texture-coordinate multiplier V.", MaterialField::TilingV, 0.01f, 10, 1000);
        createSlider(materialOffsetU_, "Material Offset U", "OFFSET // U",
            "Native Wicked texture-coordinate offset U.", MaterialField::OffsetU, -10, 10, 2000);
        createSlider(materialOffsetV_, "Material Offset V", "OFFSET // V",
            "Native Wicked texture-coordinate offset V.", MaterialField::OffsetV, -10, 10, 2000);

        createSection(materialTexturesLabel_, "Gate 4 Material Textures",
            "TEXTURES // GOVERNED PROJECT ASSETS");
        for (std::size_t index = 0; index < Gate4TextureSlots.size(); ++index)
        {
            const auto slot = Gate4TextureSlots[index];
            auto& assign = materialTextureAssign_[index];
            auto& clear = materialTextureClear_[index];
            assign.Create(std::string("Material Texture ") + TextureSlotUiName(slot));
            assign.SetText(std::string(TextureSlotUiName(slot)) + " // SELECT...");
            assign.SetTooltip(slot == MaterialTextureSlot::Surface
                ? "Wicked's native packed SURFACEMAP. This is not a separate roughness/metalness file slot. Select/import a governed local texture."
                : "Select/import a local image through Renegade's governed project texture pipeline.");
            assign.OnClick([this, slot](const wi::gui::EventArgs&)
            { ChooseSelectedMaterialTexture(slot); });
            inspectorPanel_.AddWidget(&assign);

            clear.Create(std::string("Clear Material Texture ") + TextureSlotUiName(slot));
            clear.SetText("CLEAR");
            clear.SetTooltip("Remove this material texture binding. Undo restores the exact prior native texture and governed stable-ID metadata.");
            clear.OnClick([this, slot](const wi::gui::EventArgs&)
            { ClearSelectedMaterialTexture(slot); });
            inspectorPanel_.AddWidget(&clear);
        }

        createSection(materialShaderSpecificLabel_, "Gate 4 Shader Specific",
            "SHADER // NATIVE PARAMETERS");
        createSlider(materialPomStrength_, "Material POM", "POM // STRENGTH",
            "Parallax Occlusion Mapping amount. Used by PBR // PARALLAX OCCLUSION.",
            MaterialField::ParallaxOcclusion, 0, 1, 1000);
        createSlider(materialAnisotropyStrength_, "Material Anisotropy Strength", "ANISOTROPY // STRENGTH",
            "Anisotropic specular strength.", MaterialField::AnisotropyStrength, 0, 1, 1000);
        createSlider(materialAnisotropyRotation_, "Material Anisotropy Rotation", "ANISOTROPY // ROTATION",
            "Anisotropic direction in degrees.", MaterialField::AnisotropyRotation, 0, 360, 360);
        createSlider(materialSheenRed_, "Material Sheen Red", "SHEEN // R",
            "Cloth sheen colour red.", MaterialField::SheenRed, 0, 1, 255);
        createSlider(materialSheenGreen_, "Material Sheen Green", "SHEEN // G",
            "Cloth sheen colour green.", MaterialField::SheenGreen, 0, 1, 255);
        createSlider(materialSheenBlue_, "Material Sheen Blue", "SHEEN // B",
            "Cloth sheen colour blue.", MaterialField::SheenBlue, 0, 1, 255);
        createSlider(materialSheenRoughness_, "Material Sheen Roughness", "SHEEN // ROUGHNESS",
            "Cloth sheen roughness.", MaterialField::SheenRoughness, 0, 1, 1000);
        createSlider(materialClearcoat_, "Material Clearcoat", "CLEARCOAT // STRENGTH",
            "Clearcoat layer factor.", MaterialField::Clearcoat, 0, 1, 1000);
        createSlider(materialClearcoatRoughness_, "Material Clearcoat Roughness", "CLEARCOAT // ROUGHNESS",
            "Clearcoat layer roughness.", MaterialField::ClearcoatRoughness, 0, 1, 1000);
        createSlider(materialTransmission_, "Material Transmission", "TRANSMISSION",
            "Diffuse light transmission amount for the native water-capable material.",
            MaterialField::Transmission, 0, 1, 1000);
        createSlider(materialRefraction_, "Material Refraction", "REFRACTION",
            "Native refraction amount for the water-capable material.",
            MaterialField::Refraction, 0, 1, 1000);
        createSlider(materialTerrainBlendHeight_, "Material Terrain Blend Height", "TERRAIN BLEND // HEIGHT",
            "Blend geometry with terrain height.", MaterialField::BlendWithTerrainHeight, 0, 2, 1000);
        createSlider(materialMeshBlend_, "Material Mesh Blend", "MESH BLEND",
            "Native screen-space mesh blend falloff.", MaterialField::MeshBlend, 0, 2, 1000);
        createSlider(materialInteriorScaleX_, "Interior Scale X", "INTERIOR SCALE // X",
            "Interior mapping cell scale X.", MaterialField::InteriorScaleX, 0.001f, 100, 2000);
        createSlider(materialInteriorScaleY_, "Interior Scale Y", "INTERIOR SCALE // Y",
            "Interior mapping cell scale Y.", MaterialField::InteriorScaleY, 0.001f, 100, 2000);
        createSlider(materialInteriorScaleZ_, "Interior Scale Z", "INTERIOR SCALE // Z",
            "Interior mapping cell scale Z.", MaterialField::InteriorScaleZ, 0.001f, 100, 2000);
        createSlider(materialInteriorOffsetX_, "Interior Offset X", "INTERIOR OFFSET // X",
            "Interior mapping offset X.", MaterialField::InteriorOffsetX, -10, 10, 2000);
        createSlider(materialInteriorOffsetY_, "Interior Offset Y", "INTERIOR OFFSET // Y",
            "Interior mapping offset Y.", MaterialField::InteriorOffsetY, -10, 10, 2000);
        createSlider(materialInteriorOffsetZ_, "Interior Offset Z", "INTERIOR OFFSET // Z",
            "Interior mapping offset Z.", MaterialField::InteriorOffsetZ, -10, 10, 2000);
        createSlider(materialInteriorRotation_, "Interior Rotation", "INTERIOR // ROTATION",
            "Interior mapping horizontal rotation in degrees.", MaterialField::InteriorRotation, 0, 360, 360);
    }

    void StudioRenderPath::LayoutMaterialInspector(const float fieldWidth)
    {
        if (!materialInspectorVisible_)
        {
            materialInspectorBottom_ = 630.0f;
            return;
        }

        float y = 630.0f;
        const auto full = [fieldWidth, &y](wi::gui::Widget& widget, const float height = 28.0f)
        {
            widget.SetPos(XMFLOAT2(12.0f, y));
            widget.SetSize(XMFLOAT2(fieldWidth, height));
            y += height + 6.0f;
        };
        const auto section = [fieldWidth, &y](wi::gui::Widget& widget)
        {
            widget.SetPos(XMFLOAT2(12.0f, y));
            widget.SetSize(XMFLOAT2(fieldWidth, 20.0f));
            y += 24.0f;
        };
        const auto two = [fieldWidth, &y](wi::gui::Widget& a, wi::gui::Widget& b)
        {
            const float width = (fieldWidth - 8.0f) * 0.5f;
            a.SetPos(XMFLOAT2(12.0f, y));
            b.SetPos(XMFLOAT2(20.0f + width, y));
            a.SetSize(XMFLOAT2(width, 28.0f));
            b.SetSize(XMFLOAT2(width, 28.0f));
            y += 34.0f;
        };

        full(materialSelector_);
        full(materialShaderType_);
        LayoutSurfaceTools(fieldWidth,y);
        const float side = std::min(104.f, ui::MaterialTileSide(fieldWidth));
        for (std::size_t i = 0; i < materialMapButtons_.size(); ++i)
        {
            materialMapButtons_[i].SetPos({ui::MaterialTileLeft(fieldWidth, int(i)), y});
            materialMapButtons_[i].SetSize({ui::MaterialTileSide(fieldWidth), side + 21.f});
        }
        y += side + 26.f;
        full(materialColour_, 32.f);
        if (materialWheelOpen_)
        {
            full(materialWheel_, 176.f);
            two(materialCancel_, materialApply_);
        }
        two(materialTilingU_, materialTilingV_);
        if (mapping_.active) two(mappingCancel_,mappingEdit_);
        else full(mappingEdit_);
        full(materialAdvanced_, 25.f);
        if (!materialAdvanced_.GetCheck())
        {
            materialInspectorBottom_ = y;
            return;
        }
        full(materialBlendMode_);
        section(materialCoreLabel_);
        full(materialBaseColorRed_);
        full(materialBaseColorGreen_);
        full(materialBaseColorBlue_);
        full(materialOpacity_);
        full(materialMetalness_);
        full(materialRoughness_);
        full(materialReflectance_);
        full(materialNormalStrength_);
        full(materialAlphaRef_);
        full(materialEmissiveRed_);
        full(materialEmissiveGreen_);
        full(materialEmissiveBlue_);
        full(materialEmissiveStrength_);
        two(materialReceiveShadow_, materialCastShadow_);
        two(materialUseVertexColors_, materialDoubleSided_);

        section(materialUvLabel_);
        full(materialOffsetU_);
        full(materialOffsetV_);

        section(materialTexturesLabel_);
        for (std::size_t index = 0; index < materialTextureAssign_.size(); ++index)
        {
            const float clearWidth = std::min(84.0f, fieldWidth * 0.26f);
            const float assignWidth = fieldWidth - clearWidth - 8.0f;
            materialTextureAssign_[index].SetPos(XMFLOAT2(12.0f, y));
            materialTextureAssign_[index].SetSize(XMFLOAT2(assignWidth, 28.0f));
            materialTextureClear_[index].SetPos(XMFLOAT2(20.0f + assignWidth, y));
            materialTextureClear_[index].SetSize(XMFLOAT2(clearWidth, 28.0f));
            y += 34.0f;
        }

        using Material = wi::scene::MaterialComponent;
        const bool pom = materialInspectorShaderType_ == Material::SHADERTYPE_PBR_PARALLAXOCCLUSIONMAPPING;
        const bool anisotropic = materialInspectorShaderType_ == Material::SHADERTYPE_PBR_ANISOTROPIC;
        const bool cloth = materialInspectorShaderType_ == Material::SHADERTYPE_PBR_CLOTH ||
            materialInspectorShaderType_ == Material::SHADERTYPE_PBR_CLOTH_CLEARCOAT;
        const bool clearcoat = materialInspectorShaderType_ == Material::SHADERTYPE_PBR_CLEARCOAT ||
            materialInspectorShaderType_ == Material::SHADERTYPE_PBR_CLOTH_CLEARCOAT;
        const bool water = materialInspectorShaderType_ == Material::SHADERTYPE_WATER;
        const bool terrain = materialInspectorShaderType_ == Material::SHADERTYPE_PBR_TERRAINBLENDED;
        const bool interior = materialInspectorShaderType_ == Material::SHADERTYPE_INTERIORMAPPING;
        if (pom || anisotropic || cloth || clearcoat || water || terrain || interior)
        {
            section(materialShaderSpecificLabel_);
            if (pom) full(materialPomStrength_);
            if (anisotropic)
            {
                full(materialAnisotropyStrength_);
                full(materialAnisotropyRotation_);
            }
            if (cloth)
            {
                full(materialSheenRed_);
                full(materialSheenGreen_);
                full(materialSheenBlue_);
                full(materialSheenRoughness_);
            }
            if (clearcoat)
            {
                full(materialClearcoat_);
                full(materialClearcoatRoughness_);
            }
            if (water)
            {
                full(materialTransmission_);
                full(materialRefraction_);
            }
            if (terrain)
            {
                full(materialTerrainBlendHeight_);
                full(materialMeshBlend_);
            }
            if (interior)
            {
                full(materialInteriorScaleX_);
                full(materialInteriorScaleY_);
                full(materialInteriorScaleZ_);
                full(materialInteriorOffsetX_);
                full(materialInteriorOffsetY_);
                full(materialInteriorOffsetZ_);
                full(materialInteriorRotation_);
            }
        }
        materialInspectorBottom_ = y;
    }

    void StudioRenderPath::RefreshMaterialInspector(
        const bool candidateVisible,
        const wi::ecs::Entity selectedEntity)
    {
        auto setCommonVisible = [this](const bool visible)
        {
            materialLabel_.SetVisible(false);
            materialShaderType_.SetVisible(visible);
            if (!visible) MoveSurfaceTools(true,0);
            for (auto& tile : materialMapButtons_)
            {
                tile.SetVisible(visible);
                if (!visible) tile.sample = {};
            }
            materialColour_.SetVisible(visible);
            materialAdvanced_.SetVisible(visible);
            mappingEdit_.SetVisible(visible);
            mappingCancel_.SetVisible(visible && mapping_.active);
            mappingEdit_.SetText(mapping_.active ? "Apply" : "Edit Mapping");
            mappingEdit_.SetAccentOutlineStyle(mapping_.active);
            materialTilingU_.SetVisible(visible);
            materialTilingV_.SetVisible(visible);
            materialWheel_.SetVisible(visible && materialWheelOpen_);
            materialWheel_.HideFields();
            materialApply_.SetVisible(visible && materialWheelOpen_);
            materialCancel_.SetVisible(visible && materialWheelOpen_);
            const bool advanced = visible && materialAdvanced_.GetCheck();
            materialBlendMode_.SetVisible(advanced);
            materialCoreLabel_.SetVisible(advanced);
            for (wi::gui::Widget* widget : {
                static_cast<wi::gui::Widget*>(&materialBaseColorRed_),
                static_cast<wi::gui::Widget*>(&materialBaseColorGreen_),
                static_cast<wi::gui::Widget*>(&materialBaseColorBlue_),
                static_cast<wi::gui::Widget*>(&materialOpacity_),
                static_cast<wi::gui::Widget*>(&materialMetalness_),
                static_cast<wi::gui::Widget*>(&materialRoughness_),
                static_cast<wi::gui::Widget*>(&materialReflectance_),
                static_cast<wi::gui::Widget*>(&materialNormalStrength_),
                static_cast<wi::gui::Widget*>(&materialAlphaRef_),
                static_cast<wi::gui::Widget*>(&materialEmissiveRed_),
                static_cast<wi::gui::Widget*>(&materialEmissiveGreen_),
                static_cast<wi::gui::Widget*>(&materialEmissiveBlue_),
                static_cast<wi::gui::Widget*>(&materialEmissiveStrength_),
                static_cast<wi::gui::Widget*>(&materialReceiveShadow_),
                static_cast<wi::gui::Widget*>(&materialCastShadow_),
                static_cast<wi::gui::Widget*>(&materialUseVertexColors_),
                static_cast<wi::gui::Widget*>(&materialDoubleSided_),
                static_cast<wi::gui::Widget*>(&materialUvLabel_),
                static_cast<wi::gui::Widget*>(&materialOffsetU_),
                static_cast<wi::gui::Widget*>(&materialOffsetV_),
                static_cast<wi::gui::Widget*>(&materialTexturesLabel_)})
            {
                widget->SetVisible(advanced);
            }
            for (auto& widget : materialTextureAssign_) widget.SetVisible(advanced);
            for (auto& widget : materialTextureClear_) widget.SetVisible(advanced);
        };
        const auto hideSpecific = [this]()
        {
            materialShaderSpecificLabel_.SetVisible(false);
            for (wi::gui::Widget* widget : {
                static_cast<wi::gui::Widget*>(&materialPomStrength_),
                static_cast<wi::gui::Widget*>(&materialAnisotropyStrength_),
                static_cast<wi::gui::Widget*>(&materialAnisotropyRotation_),
                static_cast<wi::gui::Widget*>(&materialSheenRed_),
                static_cast<wi::gui::Widget*>(&materialSheenGreen_),
                static_cast<wi::gui::Widget*>(&materialSheenBlue_),
                static_cast<wi::gui::Widget*>(&materialSheenRoughness_),
                static_cast<wi::gui::Widget*>(&materialClearcoat_),
                static_cast<wi::gui::Widget*>(&materialClearcoatRoughness_),
                static_cast<wi::gui::Widget*>(&materialTransmission_),
                static_cast<wi::gui::Widget*>(&materialRefraction_),
                static_cast<wi::gui::Widget*>(&materialTerrainBlendHeight_),
                static_cast<wi::gui::Widget*>(&materialMeshBlend_),
                static_cast<wi::gui::Widget*>(&materialInteriorScaleX_),
                static_cast<wi::gui::Widget*>(&materialInteriorScaleY_),
                static_cast<wi::gui::Widget*>(&materialInteriorScaleZ_),
                static_cast<wi::gui::Widget*>(&materialInteriorOffsetX_),
                static_cast<wi::gui::Widget*>(&materialInteriorOffsetY_),
                static_cast<wi::gui::Widget*>(&materialInteriorOffsetZ_),
                static_cast<wi::gui::Widget*>(&materialInteriorRotation_)})
            {
                widget->SetVisible(false);
            }
        };

        hideSpecific();
        if (!candidateVisible || !session_ || materialDraftOwner_ != selectedEntity ||
            materialDraftRevision_ != session_->Scenes().Revision())
            ResetMaterialDrafts();
        materialSelector_.SetVisible(false);
        if (!candidateVisible || session_ == nullptr)
        {
            materialInspectorVisible_ = false;
            materialInspectorMaterialCount_ = 0;
            materialInspectorEntity_ = wi::ecs::INVALID_ENTITY;
            setCommonVisible(false);
            LayoutMaterialInspector(ui::InspectorContentWidth(inspectorPanel_.GetSize().x, inspectorPanel_.GetControlSize()));
            return;
        }

        auto& scene = session_->Scenes().GetScene();
        const auto materials = scene.objects.Contains(selectedEntity) &&
            (scene.materials.Contains(selectedEntity) || scene.meshes.Contains(selectedEntity))
            ? bridge::CollectSurfaceMaterials(scene,selectedEntity)
            : bridge::CollectEditableMaterialEntities(scene, selectedEntity);
        if (materials.empty())
        {
            materialInspectorVisible_ = false;
            materialInspectorMaterialCount_ = 0;
            materialInspectorEntity_ = wi::ecs::INVALID_ENTITY;
            setCommonVisible(false);
            LayoutMaterialInspector(ui::InspectorContentWidth(inspectorPanel_.GetSize().x, inspectorPanel_.GetControlSize()));
            return;
        }

        materialInspectorVisible_ = true;
        materialInspectorMaterialCount_ = materials.size();
        if (std::find(materials.begin(), materials.end(), materialInspectorEntity_) == materials.end())
            materialInspectorEntity_ = materials.front();
        if (materialDraftTarget_ != materialInspectorEntity_)
            ResetMaterialDrafts();
        materialDraftOwner_ = selectedEntity;
        materialDraftTarget_ = materialInspectorEntity_;
        materialDraftRevision_ = session_->Scenes().Revision();
        setCommonVisible(true);

        materialSelector_.ClearItems();
        for (std::size_t index = 0; index < materials.size(); ++index)
        {
            materialSelector_.AddItem(
                MaterialDisplayName(scene, materials[index], index),
                static_cast<std::uint64_t>(materials[index]));
        }
        materialSelector_.SetVisible(true);
        materialSelector_.SetEnabled(materials.size() > 1);
        materialSelector_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(materialInspectorEntity_));

        auto* material = scene.materials.GetComponent(materialInspectorEntity_);
        if (material == nullptr)
        {
            materialInspectorVisible_ = false;
            setCommonVisible(false);
            return;
        }
        const auto state = bridge::CaptureMaterial(*material);
        bool hasUV0 = false;
        for (const auto& texture : material->textures)
            if (texture.uvset == 0 && texture.GetGPUResource()) { hasUV0 = true; break; }
        RefreshSurfaceTools();
        const bool canMap = hasUV0 && material->texAnimFrameRate == 0 &&
            material->texMulAdd.x > 0 && material->texMulAdd.y > 0 &&
            material->GetCustomShaderID() < 0 && !pathTracePreviewActive_;
        mappingEdit_.SetEnabled(canMap || mapping_.active);
        mappingEdit_.SetTooltip(canMap ?
            "Grab one surface. W moves, E rotates and R scales. Other objects keep their mapping." :
            "Select a material with a static UV0 texture in the standard viewport.");
        materialInspectorShaderType_ = state.shaderType;
        materialShaderType_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.shaderType));
        materialBlendMode_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.blendMode));
        const bool customShader = material->GetCustomShaderID() >= 0;
        materialShaderType_.SetEnabled(!customShader);
        materialBlendMode_.SetEnabled(!customShader);
        if (customShader)
        {
            materialShaderType_.SetTooltip(
                "This material uses an SDK-registered custom shader. Gate 4 preserves custom shader ownership and does not replace it from Studio.");
        }

        if (!materialWheelOpen_)
            materialColour_.tint = wi::Color::fromFloat3({state.baseColor.x, state.baseColor.y, state.baseColor.z});
        materialBaseColorRed_.SetValue(state.baseColor.x);
        materialBaseColorGreen_.SetValue(state.baseColor.y);
        materialBaseColorBlue_.SetValue(state.baseColor.z);
        materialOpacity_.SetValue(state.baseColor.w);
        materialMetalness_.SetValue(state.metalness);
        materialRoughness_.SetValue(state.roughness);
        materialReflectance_.SetValue(state.reflectance);
        materialNormalStrength_.SetValue(state.normalMapStrength);
        materialAlphaRef_.SetValue(state.alphaRef);
        materialEmissiveRed_.SetValue(state.emissiveColor.x);
        materialEmissiveGreen_.SetValue(state.emissiveColor.y);
        materialEmissiveBlue_.SetValue(state.emissiveColor.z);
        materialEmissiveStrength_.SetValue(state.emissiveStrength);
        materialReceiveShadow_.SetCheck(state.receiveShadow);
        materialCastShadow_.SetCheck(state.castShadow);
        materialUseVertexColors_.SetCheck(state.useVertexColors);
        materialDoubleSided_.SetCheck(state.doubleSided);
        const bool local = selectedEntity != materialInspectorEntity_ ||
            scene.objects.Contains(selectedEntity);
        const bool direct = !local || (canMap &&
            MappingSlot(scene,selectedEntity,materialInspectorEntity_) >= 0);
        const char* help = !local ? "Shared material mapping. Affects all objects." :
            direct ? "Relative adjustment on this object only. Resets after each edit." :
            "Use Edit Mapping to pick a static surface on the object.";
        for (auto* slider : {&materialTilingU_,&materialTilingV_,&materialOffsetU_,&materialOffsetV_})
        {
            slider->SetEnabled(direct && !mapping_.active);
            slider->SetTooltip(help);
        }
        materialTilingU_.SetValue(local ? 1.f : state.texMulAdd.x);
        materialTilingV_.SetValue(local ? 1.f : state.texMulAdd.y);
        materialOffsetU_.SetValue(local ? 0.f : state.texMulAdd.z);
        materialOffsetV_.SetValue(local ? 0.f : state.texMulAdd.w);

        renegade::bridge::AssetRegistry registry;
        renegade::bridge::AssetRegistry* registryPtr = nullptr;
        if (session_->Projects().HasProject())
        {
            std::string error;
            const auto& project = session_->Projects().CurrentProject();
            if (renegade::bridge::ReadAssetRegistry(
                    project.rootPath, project.projectId, registry, error))
            {
                registryPtr = &registry;
            }
        }
        for (std::size_t index = 0; index < Gate4TextureSlots.size(); ++index)
        {
            const auto slot = Gate4TextureSlots[index];
            std::string detail;
            const auto display = BoundTextureDisplay(
                scene, materialInspectorEntity_, slot, registryPtr, detail);
            materialTextureAssign_[index].SetText(
                std::string(TextureSlotUiName(slot)) + " // " +
                (display == "EMPTY" ? "SELECT..." : display));
            materialTextureAssign_[index].SetTooltip(
                (slot == MaterialTextureSlot::Surface
                    ? std::string("Wicked native PACKED SURFACEMAP. ")
                    : std::string()) +
                (detail.empty() ? "No texture is currently bound." : detail) +
                "\nClick to select/import a replacement through the governed project asset pipeline.");
            const auto& texture = material->textures[bridge::WickedTextureSlot(slot)];
            if (index < materialMapButtons_.size())
            {
                auto& tile = materialMapButtons_[index];
                tile.sample = texture.resource;
                tile.SetTooltip(std::string(MapNames[index]) + "  /  " + display +
                    (slot == MaterialTextureSlot::Surface ? "\nWicked packed surface map." : "") +
                    "\nBrowse project textures or drop an image here. Clear under Advanced settings.");
            }
            const auto* metadata = scene.metadatas.GetComponent(materialInspectorEntity_);
            const bool governed = metadata != nullptr &&
                metadata->string_values.has(bridge::MaterialTextureSlotMetadataKey(slot));
            materialTextureClear_[index].SetEnabled(
                governed || !texture.name.empty() || texture.resource.IsValid());
        }

        using Material = wi::scene::MaterialComponent;
        const bool pom = state.shaderType == Material::SHADERTYPE_PBR_PARALLAXOCCLUSIONMAPPING;
        const bool anisotropic = state.shaderType == Material::SHADERTYPE_PBR_ANISOTROPIC;
        const bool cloth = state.shaderType == Material::SHADERTYPE_PBR_CLOTH ||
            state.shaderType == Material::SHADERTYPE_PBR_CLOTH_CLEARCOAT;
        const bool clearcoat = state.shaderType == Material::SHADERTYPE_PBR_CLEARCOAT ||
            state.shaderType == Material::SHADERTYPE_PBR_CLOTH_CLEARCOAT;
        const bool water = state.shaderType == Material::SHADERTYPE_WATER;
        const bool terrain = state.shaderType == Material::SHADERTYPE_PBR_TERRAINBLENDED;
        const bool interior = state.shaderType == Material::SHADERTYPE_INTERIORMAPPING;
        const bool anySpecific = pom || anisotropic || cloth || clearcoat || water || terrain || interior;
        if (materialAdvanced_.GetCheck())
        {
            materialShaderSpecificLabel_.SetVisible(anySpecific);
            materialPomStrength_.SetVisible(pom);
            materialAnisotropyStrength_.SetVisible(anisotropic);
            materialAnisotropyRotation_.SetVisible(anisotropic);
            materialSheenRed_.SetVisible(cloth);
            materialSheenGreen_.SetVisible(cloth);
            materialSheenBlue_.SetVisible(cloth);
            materialSheenRoughness_.SetVisible(cloth);
            materialClearcoat_.SetVisible(clearcoat);
            materialClearcoatRoughness_.SetVisible(clearcoat);
            materialTransmission_.SetVisible(water);
            materialRefraction_.SetVisible(water);
            materialTerrainBlendHeight_.SetVisible(terrain);
            materialMeshBlend_.SetVisible(terrain);
            materialInteriorScaleX_.SetVisible(interior);
            materialInteriorScaleY_.SetVisible(interior);
            materialInteriorScaleZ_.SetVisible(interior);
            materialInteriorOffsetX_.SetVisible(interior);
            materialInteriorOffsetY_.SetVisible(interior);
            materialInteriorOffsetZ_.SetVisible(interior);
            materialInteriorRotation_.SetVisible(interior);
        }

        materialPomStrength_.SetValue(state.parallaxOcclusionMapping);
        materialAnisotropyStrength_.SetValue(state.anisotropyStrength);
        materialAnisotropyRotation_.SetValue(state.anisotropyRotationDegrees);
        materialSheenRed_.SetValue(state.sheenColor.x);
        materialSheenGreen_.SetValue(state.sheenColor.y);
        materialSheenBlue_.SetValue(state.sheenColor.z);
        materialSheenRoughness_.SetValue(state.sheenRoughness);
        materialClearcoat_.SetValue(state.clearcoat);
        materialClearcoatRoughness_.SetValue(state.clearcoatRoughness);
        materialTransmission_.SetValue(state.transmission);
        materialRefraction_.SetValue(state.refraction);
        materialTerrainBlendHeight_.SetValue(state.blendWithTerrainHeight);
        materialMeshBlend_.SetValue(state.meshBlend);
        materialInteriorScaleX_.SetValue(state.interiorMappingScale.x);
        materialInteriorScaleY_.SetValue(state.interiorMappingScale.y);
        materialInteriorScaleZ_.SetValue(state.interiorMappingScale.z);
        materialInteriorOffsetX_.SetValue(state.interiorMappingOffset.x);
        materialInteriorOffsetY_.SetValue(state.interiorMappingOffset.y);
        materialInteriorOffsetZ_.SetValue(state.interiorMappingOffset.z);
        materialInteriorRotation_.SetValue(state.interiorMappingRotationDegrees);

        LayoutMaterialInspector(ui::InspectorContentWidth(inspectorPanel_.GetSize().x, inspectorPanel_.GetControlSize()));
    }

    bool StudioRenderPath::CommitSelectedMaterial(const bridge::MaterialState& state)
    {
        if (session_ == nullptr || materialInspectorEntity_ == wi::ecs::INVALID_ENTITY)
            return false;
        auto& scene = session_->Scenes().GetScene();
        if (scene.materials.GetComponent(materialInspectorEntity_) == nullptr ||
            bridge::IsTerrainOwnedMaterial(scene, materialInspectorEntity_))
            return false;
        const bool changed = session_->Commands().Execute(
            std::make_unique<bridge::SetMaterialCommand>(
                scene, materialInspectorEntity_, state));
        RefreshInspector();
        RefreshStatus();
        return changed;
    }

    void StudioRenderPath::ApplySelectedMaterialShader(
        const wi::scene::MaterialComponent::SHADERTYPE shaderType)
    {
        if (session_ == nullptr) return;
        auto& scene = session_->Scenes().GetScene();
        const auto* material = scene.materials.GetComponent(materialInspectorEntity_);
        if (material == nullptr || material->GetCustomShaderID() >= 0) return;
        auto state = bridge::CaptureMaterial(*material);
        state.shaderType = shaderType;
        CommitSelectedMaterial(state);
    }

    void StudioRenderPath::ApplySelectedMaterialBlend(const wi::enums::BLENDMODE blendMode)
    {
        if (session_ == nullptr) return;
        auto& scene = session_->Scenes().GetScene();
        const auto* material = scene.materials.GetComponent(materialInspectorEntity_);
        if (material == nullptr || material->GetCustomShaderID() >= 0) return;
        auto state = bridge::CaptureMaterial(*material);
        state.blendMode = blendMode;
        CommitSelectedMaterial(state);
    }

    void StudioRenderPath::ApplySelectedMaterialImpactSurface(
        const bridge::ImpactSurfaceType type)
    {
        if (session_ == nullptr || !session_->Selection().HasSelection())
            return;
        auto& scene = session_->Scenes().GetScene();
        const auto entity = session_->Selection().SelectedEntity();
#ifdef _WIN32
        if(session_->Projects().HasProject()) {
            wchar_t executable[MAX_PATH]{};
            if(GetModuleFileNameW(nullptr,executable,MAX_PATH)) {
                const auto library=std::filesystem::path(executable).parent_path()/
                    "Content/ImpactDefaults/ImpactDefaults.renegade";
                if(std::filesystem::exists(library)) {
                    std::string error;
                    auto defaults=bridge::PrepareImpactDefaults(scene,session_->Projects().CurrentProject(),
                        library.generic_u8string(),error);
                    if(defaults)session_->Commands().Execute(std::move(defaults));
                    else if(!error.empty()) {
                        studioChrome_.SetStatusText("IMPACT SETUP // "+error);
                        return;
                    }
                }
            }
        }
#endif
        if (session_->Commands().Execute(
                std::make_unique<bridge::SetObjectImpactSurfaceCommand>(
                    scene, entity, type)))
        {
            // Keep the native popup active until GUI dispatch finishes.
            // Synchronous relayout would pass this click to a section beneath it.
            QueueInspectorRefresh();
            RefreshStatus();
        }
    }

    void StudioRenderPath::ApplySelectedMaterialToggle(
        const MaterialToggle toggle,
        const bool value)
    {
        if (session_ == nullptr) return;
        const auto* material = session_->Scenes().GetScene().materials.GetComponent(
            materialInspectorEntity_);
        if (material == nullptr) return;
        auto state = bridge::CaptureMaterial(*material);
        switch (toggle)
        {
        case MaterialToggle::ReceiveShadow: state.receiveShadow = value; break;
        case MaterialToggle::CastShadow: state.castShadow = value; break;
        case MaterialToggle::UseVertexColors: state.useVertexColors = value; break;
        case MaterialToggle::DoubleSided: state.doubleSided = value; break;
        }
        CommitSelectedMaterial(state);
    }

    void StudioRenderPath::SetMaterialFieldValue(
        bridge::MaterialState& state,
        const MaterialField field,
        const float value) noexcept
    {
        switch (field)
        {
        case MaterialField::BaseColorRed: state.baseColor.x = value; break;
        case MaterialField::BaseColorGreen: state.baseColor.y = value; break;
        case MaterialField::BaseColorBlue: state.baseColor.z = value; break;
        case MaterialField::Opacity: state.baseColor.w = value; break;
        case MaterialField::Metalness: state.metalness = value; break;
        case MaterialField::Roughness: state.roughness = value; break;
        case MaterialField::Reflectance: state.reflectance = value; break;
        case MaterialField::NormalMapStrength: state.normalMapStrength = value; break;
        case MaterialField::AlphaRef: state.alphaRef = value; break;
        case MaterialField::EmissiveRed: state.emissiveColor.x = value; break;
        case MaterialField::EmissiveGreen: state.emissiveColor.y = value; break;
        case MaterialField::EmissiveBlue: state.emissiveColor.z = value; break;
        case MaterialField::EmissiveStrength: state.emissiveStrength = value; break;
        case MaterialField::TilingU: state.texMulAdd.x = value; break;
        case MaterialField::TilingV: state.texMulAdd.y = value; break;
        case MaterialField::OffsetU: state.texMulAdd.z = value; break;
        case MaterialField::OffsetV: state.texMulAdd.w = value; break;
        case MaterialField::ParallaxOcclusion: state.parallaxOcclusionMapping = value; break;
        case MaterialField::AnisotropyStrength: state.anisotropyStrength = value; break;
        case MaterialField::AnisotropyRotation: state.anisotropyRotationDegrees = value; break;
        case MaterialField::SheenRed: state.sheenColor.x = value; break;
        case MaterialField::SheenGreen: state.sheenColor.y = value; break;
        case MaterialField::SheenBlue: state.sheenColor.z = value; break;
        case MaterialField::SheenRoughness: state.sheenRoughness = value; break;
        case MaterialField::Clearcoat: state.clearcoat = value; break;
        case MaterialField::ClearcoatRoughness: state.clearcoatRoughness = value; break;
        case MaterialField::Transmission: state.transmission = value; break;
        case MaterialField::Refraction: state.refraction = value; break;
        case MaterialField::BlendWithTerrainHeight: state.blendWithTerrainHeight = value; break;
        case MaterialField::MeshBlend: state.meshBlend = value; break;
        case MaterialField::InteriorScaleX: state.interiorMappingScale.x = value; break;
        case MaterialField::InteriorScaleY: state.interiorMappingScale.y = value; break;
        case MaterialField::InteriorScaleZ: state.interiorMappingScale.z = value; break;
        case MaterialField::InteriorOffsetX: state.interiorMappingOffset.x = value; break;
        case MaterialField::InteriorOffsetY: state.interiorMappingOffset.y = value; break;
        case MaterialField::InteriorOffsetZ: state.interiorMappingOffset.z = value; break;
        case MaterialField::InteriorRotation: state.interiorMappingRotationDegrees = value; break;
        }
        state = bridge::SanitizeMaterialState(state);
    }

    void StudioRenderPath::BeginMaterialSlider(const MaterialField field)
    {
        materialSliderActive_ = false;
        if (session_ == nullptr || materialInspectorEntity_ == wi::ecs::INVALID_ENTITY)
            return;
        const auto* material = session_->Scenes().GetScene().materials.GetComponent(
            materialInspectorEntity_);
        if (material == nullptr) return;
        auto& scene = session_->Scenes().GetScene();
        localMappingSlider_ = (field == MaterialField::TilingU || field == MaterialField::TilingV ||
            field == MaterialField::OffsetU || field == MaterialField::OffsetV) &&
            (materialDraftOwner_ != materialInspectorEntity_ || scene.objects.Contains(materialDraftOwner_));
        if (localMappingSlider_)
        {
            if (mapping_.active || materialDraftOwner_ != session_->Selection().SelectedEntity()) return;
            const int slot = MappingSlot(scene,materialDraftOwner_,materialInspectorEntity_);
            if (slot < 0) return;
            sliderMapping_ = bridge::SurfaceMapping::Begin(scene,materialDraftOwner_,slot,materialInspectorEntity_);
            if (!sliderMapping_) return;
        }
        materialSliderActive_ = true;
        materialSliderField_ = field;
        materialSliderEntity_ = materialInspectorEntity_;
        materialSliderBefore_ = bridge::CaptureMaterial(*material);
        materialSliderAfter_ = materialSliderBefore_;
    }

    void StudioRenderPath::PreviewMaterialSlider(
        const MaterialField field,
        const float value)
    {
        if (!materialSliderActive_ || materialSliderField_ != field || session_ == nullptr)
            return;
        if (localMappingSlider_)
        {
            if (!sliderMapping_) return;
            const auto original = materialSliderBefore_.texMulAdd;
            auto t=original;
            if (field==MaterialField::TilingU) t.x*=value;
            if (field==MaterialField::TilingV) t.y*=value;
            if (field==MaterialField::OffsetU) t.z+=value;
            if (field==MaterialField::OffsetV) t.w+=value;
            (void)sliderMapping_->Preview(session_->Scenes().GetScene(),original,t,0);
            return;
        }
        materialSliderAfter_ = materialSliderBefore_;
        SetMaterialFieldValue(materialSliderAfter_, field, value);
        auto* material = session_->Scenes().GetScene().materials.GetComponent(materialSliderEntity_);
        if (material != nullptr)
            bridge::ApplyMaterial(*material, materialSliderAfter_);
    }

    void StudioRenderPath::CommitMaterialSlider(
        const MaterialField field,
        const float value)
    {
        if (!materialSliderActive_ || materialSliderField_ != field || session_ == nullptr)
            return;
        SetMaterialFieldValue(materialSliderAfter_, field, value);
        auto& scene = session_->Scenes().GetScene();
        auto* material = scene.materials.GetComponent(materialSliderEntity_);
        if (localMappingSlider_)
        {
            PreviewMaterialSlider(field,value);
            EndMapping(scene,session_->Commands(),sliderMapping_,
                materialDraftOwner_ == session_->Selection().SelectedEntity() &&
                materialDraftRevision_ == session_->Scenes().Revision());
            localMappingSlider_=false;
        }
        else if (material != nullptr)
        {
            bridge::ApplyMaterial(*material, materialSliderBefore_);
            (void)session_->Commands().Execute(
                std::make_unique<bridge::SetMaterialCommand>(
                    scene, materialSliderEntity_, materialSliderBefore_, materialSliderAfter_));
        }
        materialSliderActive_ = false;
        materialSliderEntity_ = wi::ecs::INVALID_ENTITY;
        RefreshInspector();
        RefreshStatus();
    }

    bool StudioRenderPath::TextureMappingValid() const
    {
        return mapping_.active && session_ && camera && SceneOverlaysVisible() &&
            !pathTracePreviewActive_ && !flyCameraActive_ && !gizmoDragActive_ &&
            !IsTerrainPropBrushActive() && materialInspectorVisible_ &&
            materialInspectorEntity_ == mapping_.material &&
            session_->Scenes().Revision() == mapping_.revision &&
            session_->Selection().SelectedEntity() == mapping_.owner &&
            inspectorSectionRegistry_.IsExpanded("materials") &&
            session_->Scenes().GetScene().materials.Contains(mapping_.material);
    }

    bool StudioRenderPath::UpdateMaterialDrop(const XMFLOAT4& pointer,
        wi::ecs::Entity pressedMaterial, bool held, bool released, bool cancel)
    {
        auto& d=materialDrop_;
        const bool wasActive=d.source!=0;
        if (cancel || !session_ || !camera || !SceneOverlaysVisible() || !GetGUI().IsVisible() ||
            studioChrome_.ActiveBottomTab()!=4 || studioChrome_.HasOpenMenuPopup() ||
            scenePopupInputCaptured_ || pendingAction_!=EditorAction::None || mapping_.active ||
            gizmoDragActive_ || flyCameraActive_ || pathTracePreviewActive_ || IsTerrainPropBrushActive() ||
            materialSliderActive_ || projectHubVisible_ || (!held && !released))
        {
            d={};
            return wasActive;
        }
        auto& scenes=session_->Scenes();
        auto& scene=scenes.GetScene();
        if (pressedMaterial)
        {
            d={};
            if (!scene.materials.Contains(pressedMaterial) ||
                bridge::IsTerrainOwnedMaterial(scene,pressedMaterial)) return true;
            d.source=pressedMaterial;
            d.revision=scenes.Revision();
            d.origin={pointer.x,pointer.y};
            selectionGesture_=selectionBox_=false;
        }
        if (!d.source || d.revision!=scenes.Revision() || !scene.materials.Contains(d.source))
        {
            d={};
            return wasActive;
        }
        d.cursor={pointer.x,pointer.y};
        const float dx=pointer.x-d.origin.x, dy=pointer.y-d.origin.y;
        // Preserve click-to-pin. Also handle a fast flick ending between frames.
        d.dragging=d.dragging || dx*dx+dy*dy>=36.f;
        if (!d.dragging)
        {
            if (released) d={};
            return true;
        }
        wi::input::SetCursor(wi::input::CURSOR_HAND);
        d.target=0;
        d.slot=-1;
        d.unchanged=false;
        XMFLOAT2 pivot{};
        if (IsPointerOverViewport(pointer) && !GetGUI().HasFocus() &&
            !studioChrome_.ConsumedPointerThisFrame())
        {
            auto stable=*camera;
            if (!stable.IsCustomProjectionEnabled())
            {
                stable.jitter={};
                stable.UpdateCamera();
            }
            const auto ray=wi::renderer::GetPickRay(long(pointer.x),long(pointer.y),*this,stable);
            const auto hit=scene.Intersects(ray,wi::enums::FILTER_OBJECT_ALL | wi::enums::FILTER_TERRAIN);
            if (hit.entity && scenes.IsHierarchyVisible(hit.entity) &&
                bridge::SurfaceMaterialCommand::CanAssign(scene,hit.entity,hit.subsetIndex,d.source))
            {
                d.target=hit.entity;
                d.slot=hit.subsetIndex;
                pivot={hit.uv.x,hit.uv.y};
                const auto* object=scene.objects.GetComponent(d.target);
                const auto* mesh=scene.meshes.GetComponent(object->meshID);
                d.unchanged=mesh->subsets[d.slot].materialID==d.source;
                if (!released)
                {
                    // Transient depth-tested colour only. Do not tint the shared
                    // material or change selection while passing over a wall.
                    const auto* transform=scene.transforms.GetComponent(d.target);
                    const auto world=transform ? XMLoadFloat4x4(&transform->world) : XMMatrixIdentity();
                    const auto& slot=mesh->subsets[d.slot];
                    wi::renderer::RenderableTriangle tri;
                    tri.colorA=tri.colorB=tri.colorC=XMFLOAT4(1.f,.245f,.025f,.38f);
                    const auto pos=[&](uint32_t i,XMFLOAT3& dst)
                    {
                        if (i>=mesh->vertex_positions.size()) return false;
                        const auto p=XMVector3TransformCoord(XMLoadFloat3(&mesh->vertex_positions[i]),world);
                        XMStoreFloat3(&dst,p+(stable.GetEye()-p)*.00065f);
                        return true;
                    };
                    if (slot.indexCount<=60000)
                    {
                        for (size_t i=slot.indexOffset;i<size_t(slot.indexOffset)+slot.indexCount;i+=3)
                            if (pos(mesh->indices[i],tri.positionA) && pos(mesh->indices[i+1],tri.positionB) &&
                                pos(mesh->indices[i+2],tri.positionC)) wi::renderer::DrawTriangle(tri);
                    }
                    else
                    {
                        // Bound debug geometry on very dense assets.
                        if (pos(hit.vertexID0,tri.positionA) && pos(hit.vertexID1,tri.positionB) &&
                            pos(hit.vertexID2,tri.positionC)) wi::renderer::DrawTriangle(tri);
                        wi::renderer::DrawBox(mesh->aabb.transform(world),XMFLOAT4(1,.35f,.04f,1));
                    }
                }
            }
        }
        if (!released) return true;
        const auto result=d;
        d={};
        if (!result.target) return true;
        if (!result.unchanged && !session_->Commands().Execute(
            std::make_unique<bridge::SurfaceMaterialCommand>(scene,result.target,result.slot,result.source)))
            return true;

        // Select even on a same-material drop so the user can adjust its
        // mapping. Keep the release UV for keyboard steps before any grab.
        dropPivot_={result.target,result.source,scenes.Revision(),
            session_->Commands().Revision(),result.slot,pivot};
        studioChrome_.SetActiveBottomTab(-1,true);
        if (environmentWorkspaceActive_) SetEnvironmentWorkspaceActive(false);
        if (terrainWorkspaceActive_) SetTerrainWorkspaceActive(false);
        if (renderWorkspaceActive_) SetRenderWorkspaceActive(false);
        session_->Selection().Select(result.target);
        materialInspectorEntity_=result.source;
        RefreshHierarchy();
        RefreshInspector();
        (void)inspectorSectionRegistry_.SetExpanded("materials",true);
        RefreshInspector();
        SyncGizmoSelection();
        SyncSelectionOutline();
        RefreshStatus();
        return true;
    }

    void StudioRenderPath::DrawMaterialDrop(wi::graphics::CommandList cmd) const
    {
        const auto& d=materialDrop_;
        const float x=std::clamp(d.cursor.x+16.f,0.f,std::max(0.f,GetLogicalWidth()-223.f));
        const float y=std::clamp(d.cursor.y+15.f,0.f,std::max(0.f,GetLogicalHeight()-60.f));
        theme::ButtonRect(x,y,218,54,d.target ? theme::Accent : theme::Border,cmd,8);
        theme::ButtonRect(x+1,y+1,216,52,wi::Color(24,24,29,250),cmd,7);
        studioChrome_.DrawMaterialGhost(d.source,x+4,y+4,cmd);
        const auto text=[&](const char* s,float offset,int sz,wi::Color colour)
        {
            wi::font::Params f(x+58,y+offset,sz,wi::font::WIFALIGN_LEFT,wi::font::WIFALIGN_CENTER,colour);
            wi::font::Draw(s,f,cmd);
        };
        text(!d.target ? "Drag onto a surface" :
            d.unchanged ? "Already applied" : "Release to apply",18,13,d.target ? theme::AccentHover : theme::Text);
        char details[64];
        if (d.target) std::snprintf(details,sizeof(details),"Slot %d    /    Esc cancels",d.slot+1);
        text(d.target ? details : "Esc cancels",36,12,theme::Muted);
    }

    bool StudioRenderPath::ApplyMappingPreview(const ui::TextureDrag::Mapping& result)
    {
        const auto& original=mapping_.original;
        if (!mapping_.surface || !mapping_.surface->Preview(session_->Scenes().GetScene(),
            {original.u,original.v,original.x,original.y},
            {result.u,result.v,result.x,result.y},result.degrees))
        {
            FinishTextureMapping(false);
            return false;
        }
        mapping_.preview=result;
        materialOffsetU_.SetValue(result.x-original.x);
        materialOffsetV_.SetValue(result.y-original.y);
        materialTilingU_.SetValue(result.u/original.u);
        materialTilingV_.SetValue(result.v/original.v);
        return true;
    }

    void StudioRenderPath::StepTextureMapping(
        const XMFLOAT4& pointer, int horizontal, int vertical, bool over)
    {
        auto& m=mapping_;
        if (!m.active || m.drag.held || (!horizontal && !vertical)) return;
        if (!m.surface)
        {
            auto& scene=session_->Scenes().GetScene();
            const auto& p=dropPivot_;
            const bool dropped=p.object==m.owner && p.material==m.material &&
                p.revision==m.revision && p.command==session_->Commands().Revision();
            if (over && !dropped) DragTextureMapping(pointer,true,false,true,true);
            if (!m.surface)
            {
                const int slot=dropped ? p.slot : MappingSlot(scene,m.owner,m.material);
                if (slot<0) { m.offSurface=true; return; }
                m.surface=bridge::SurfaceMapping::Begin(scene,m.owner,slot,m.material);
                if (!m.surface) { m.unsupported=true; return; }
                m.object=m.owner;
                m.subset=slot;
                const auto uv=dropped ? p.uv : m.surface->Centre();
                m.drag.u0=uv.x;
                m.drag.v0=uv.y;
            }
        }
        m.offSurface=m.unsupported=false;
        if (!m.stepping || m.stepTool!=m.tool)
        {
            m.keyStart=m.preview;
            m.stepsX=m.stepsY=0;
            m.stepTool=m.tool;
            m.stepping=true;
        }
        const int nextX=m.stepsX+horizontal, nextY=m.stepsY+vertical;
        const auto result=ui::TextureDrag::Step(m.keyStart,m.tool,
            {m.drag.u0,m.drag.v0},m.pixel,nextX,nextY);
        if (m.tool==ui::TextureDrag::Tool::Scale &&
            m.preview.u==result.u && m.preview.v==result.v) return;
        if (!ApplyMappingPreview(result)) return;
        m.stepsX=nextX;
        m.stepsY=nextY;
    }

    void StudioRenderPath::BeginTextureMapping()
    {
        if (!session_ || !SceneOverlaysVisible() || !camera || gizmoDragActive_ ||
            materialSliderActive_ || flyCameraActive_ || pathTracePreviewActive_ ||
            !materialInspectorVisible_ || IsTerrainPropBrushActive() ||
            materialInspectorEntity_ != materialDraftTarget_ ||
            session_->Selection().SelectedEntity() != materialDraftOwner_ ||
            session_->Scenes().Revision() != materialDraftRevision_)
            return;
        const auto& scene = session_->Scenes().GetScene();
        const auto* mat = scene.materials.GetComponent(materialInspectorEntity_);
        if (!mat || bridge::IsTerrainOwnedMaterial(scene, materialInspectorEntity_)) return;
        if (materialWheelOpen_) FinishMaterialColour(false);
        if (studioChrome_.PickingTexture()) studioChrome_.CloseTextureBrowser();
        selectionGesture_ = selectionBox_ = false;
        mapping_ = MappingSession{};
        mapping_.owner = materialDraftOwner_;
        mapping_.material = materialInspectorEntity_;
        mapping_.revision = session_->Scenes().Revision();
        const auto& t=mat->texMulAdd;
        mapping_.original = mapping_.preview = {t.x,t.y,t.z,t.w};
        // Prefer albedo dimensions. If absent use the first bound UV0 map.
        const auto pixelSize=[&](const auto& texture)
        {
            if (texture.uvset!=0 || !texture.GetGPUResource()) return false;
            const auto& desc=texture.resource.GetTexture().GetDesc();
            if (!desc.width || !desc.height) return false;
            mapping_.pixel={1.f/desc.width,1.f/desc.height};
            return true;
        };
        if (!pixelSize(mat->textures[wi::scene::MaterialComponent::BASECOLORMAP]))
            for (const auto& texture : mat->textures) if (pixelSize(texture)) break;
        mapping_.active = true;
        QueueInspectorRefresh();
    }

    void StudioRenderPath::FinishTextureMapping(bool apply)
    {
        if (!mapping_.active) return;
        const bool commit = apply && TextureMappingValid();
        if (session_)
            EndMapping(session_->Scenes().GetScene(),session_->Commands(),mapping_.surface,commit);
        mapping_ = MappingSession{};
        if (commit) RefreshStatus();
        QueueInspectorRefresh();
    }

    void StudioRenderPath::GuardTextureMapping()
    {
        // Roll a draft back before unrelated GUI actions (including Save) run.
        if (!TextureMappingValid() || pendingAction_ != EditorAction::None || scenePopupInputCaptured_)
        {
            FinishTextureMapping(false);
            return;
        }
        const auto p = wi::input::GetPointer();
        if (!wi::input::Press(wi::input::MOUSE_BUTTON_LEFT) || IsPointerOverViewport(p)) return;
        const auto inside = [&](const SceneInspectorButton& button)
        {
            const auto pos = button.GetPos(), size = button.GetSize();
            return button.IsVisible() && p.x >= pos.x && p.y >= pos.y &&
                p.x < pos.x + size.x && p.y < pos.y + size.y;
        };
        if (!inside(mappingEdit_) && !inside(mappingCancel_)) FinishTextureMapping(false);
    }

    bool StudioRenderPath::UpdateTextureMapping(const XMFLOAT4& pointer)
    {
        if (!TextureMappingValid() || pendingAction_ != EditorAction::None)
        {
            FinishTextureMapping(false);
            return false;
        }
        using namespace wi::input;
        if (Press(KEYBOARD_BUTTON_ESCAPE) || Press(MOUSE_BUTTON_RIGHT))
        {
            FinishTextureMapping(false);
            return true;
        }
        if (Press(KEYBOARD_BUTTON_ENTER))
        {
            FinishTextureMapping(true);
            return true;
        }
        const bool over = IsPointerOverViewport(pointer) && !GetGUI().HasFocus() &&
            !studioChrome_.ConsumedPointerThisFrame();
        if (!mapping_.drag.held && !GetGUI().IsTyping() && !Press(MOUSE_BUTTON_LEFT) &&
            !Down(KEYBOARD_BUTTON_LCONTROL) && !Down(KEYBOARD_BUTTON_RCONTROL))
        {
            using Tool = ui::TextureDrag::Tool;
            if (Press(static_cast<BUTTON>('W'))) mapping_.tool = Tool::Move;
            if (Press(static_cast<BUTTON>('E'))) mapping_.tool = Tool::Rotate;
            if (Press(static_cast<BUTTON>('R'))) mapping_.tool = Tool::Scale;
            const int dx=int(Press(KEYBOARD_BUTTON_RIGHT))-int(Press(KEYBOARD_BUTTON_LEFT));
            const int dy=int(Press(KEYBOARD_BUTTON_DOWN))-int(Press(KEYBOARD_BUTTON_UP));
            if (dx || dy)
            {
                StepTextureMapping(pointer,dx,dy,over);
                return true;
            }
        }
        if (over) SetCursor(CURSOR_HAND);
        DragTextureMapping(pointer, Press(MOUSE_BUTTON_LEFT), Down(MOUSE_BUTTON_LEFT),
            Release(MOUSE_BUTTON_LEFT), over);
        return true;
    }

    void StudioRenderPath::DragTextureMapping(
        const XMFLOAT4& pointer, bool pressed, bool held, bool released, bool over)
    {
        auto& drag = mapping_.drag;
        if (!pressed && !drag.held) return;
        if (!over || (!held && !released && !pressed))
        {
            // Never resume an abandoned stroke on a different surface.
            drag.held = false;
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        if (!scene.materials.Contains(mapping_.material)) { FinishTextureMapping(false); return; }
        XMFLOAT2 uv{};
        if (pressed || drag.tool == ui::TextureDrag::Tool::Move)
        {
            // TAA shifts the render projection by a fraction of a pixel each
            // frame. Keep the same cursor position tied to the same UV.
            auto stable = *camera;
            if (!stable.IsCustomProjectionEnabled())
            {
                stable.jitter = {};
                stable.UpdateCamera();
            }
            const auto ray = wi::renderer::GetPickRay(static_cast<long>(pointer.x),
                static_cast<long>(pointer.y), *this, stable);
            const auto hit = scene.Intersects(ray,
                wi::enums::FILTER_OBJECT_ALL | wi::enums::FILTER_TERRAIN);
            const auto* object = scene.objects.GetComponent(hit.entity);
            const auto* mesh = object ? scene.meshes.GetComponent(object->meshID) : nullptr;
            const auto owner = mapping_.owner;
            if (!mesh || mesh->vertex_uvset_0.empty() || hit.subsetIndex < 0 ||
                size_t(hit.subsetIndex) >= mesh->subsets.size() ||
                mesh->subsets[hit.subsetIndex].materialID != mapping_.material ||
                !std::isfinite(hit.uv.x) || !std::isfinite(hit.uv.y) ||
                !session_->Scenes().IsHierarchyVisible(hit.entity) ||
                (owner != hit.entity && mapping_.object != hit.entity &&
                    (scene.objects.Contains(owner) || (owner != object->meshID && owner != mapping_.material)) &&
                    !scene.Entity_IsDescendant(hit.entity,owner)) ||
                (mapping_.surface && (mapping_.object != hit.entity || mapping_.subset != hit.subsetIndex)))
            {
                mapping_.offSurface = true;
                drag.held = false;
                return;
            }
            if (!mapping_.surface)
            {
                mapping_.surface = bridge::SurfaceMapping::Begin(
                    scene,hit.entity,hit.subsetIndex,mapping_.material);
                mapping_.unsupported = !mapping_.surface;
                if (!mapping_.surface) { drag.held=false; return; }
                mapping_.object = hit.entity;
                mapping_.subset = hit.subsetIndex;
            }
            if (!mapping_.surface->BaseUV(hit.vertexID0,hit.vertexID1,hit.vertexID2,hit.bary,uv))
            {
                mapping_.offSurface = true;
                drag.held = false;
                return;
            }
            if (pressed)
            {
                mapping_.offSurface = false;
                mapping_.stepping=false;
                drag.Grab(mapping_.preview,uv.x,uv.y,pointer.x,pointer.y,mapping_.tool);
                if (released || !held) drag.held=false;
                return;
            }
        }
        if (!drag.held || !mapping_.surface) return;
        const bool snap = wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
            wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT);
        const auto result = drag.At(uv.x,uv.y,pointer.x,pointer.y,snap,mapping_.pixel);
        if (!ApplyMappingPreview(result)) return;
        if (released || !held) drag.held = false;
    }

    void StudioRenderPath::DrawTextureMapping(wi::graphics::CommandList cmd) const
    {
        const float width = viewportBounds_.z - viewportBounds_.x;
        if (width < 290.f) return;
        const float middle = (viewportBounds_.x + viewportBounds_.z)*0.5f;
        const float y = viewportBounds_.w - 106.f;
        const float w = std::min(520.f, width - 18.f);
        theme::ButtonRect(middle-w*.5f,y,w,64.f,wi::Color(21,21,25,245),cmd,7.f);
        const auto line = [&](const char* text, float dy, wi::Color colour)
        {
            wi::font::Params f(middle,y+dy,13,wi::font::WIFALIGN_CENTER,
                wi::font::WIFALIGN_CENTER,colour);
            wi::font::Draw(text,f,cmd);
        };
        char status[120];
        const auto& m = mapping_.preview;
        using Tool = ui::TextureDrag::Tool;
        const bool narrow = w < 365;
        if (mapping_.unsupported)
            line("Choose a static UV0 surface",14,theme::AccentHover);
        else if (mapping_.offSurface)
            line("Grab the same surface to continue",14,theme::AccentHover);
        else
        {
            if (mapping_.tool == Tool::Rotate)
                std::snprintf(status,sizeof(status),"Rotate   /   Drag left or right     %.1f deg",m.degrees);
            else if (mapping_.tool == Tool::Scale)
                std::snprintf(status,sizeof(status),"Scale   /   Drag up or down     %.2fx",mapping_.original.u/m.u);
            else
                std::snprintf(status,sizeof(status),"Move   /   U %+.1f    V %+.1f px",
                    (mapping_.original.x-m.x)/mapping_.pixel.x,(mapping_.original.y-m.y)/mapping_.pixel.y);
            line(status,14,theme::AccentHover);
        }
        line(narrow ? "W Move   E Rotate   R Scale" :
            "W Move     E Rotate     R Scale     Enter Apply     Esc Cancel",33,theme::Text);
        const char* hint=mapping_.tool==Tool::Rotate ? "Arrows 22.5 deg    /    Shift-drag 15 deg" :
            mapping_.tool==Tool::Scale ? "Arrows 1%    /    Shift-drag snaps to 1%" :
            "Arrows 1 px    /    Shift-drag snaps to pixels";
        line(narrow ? "Enter Apply    Esc Cancel" : hint,50,theme::Muted);
    }

    void StudioRenderPath::ResetMaterialDrafts()
    {
        if (mapping_.active) FinishTextureMapping(false);
        if (localMappingSlider_)
        {
            if (session_) EndMapping(session_->Scenes().GetScene(),session_->Commands(),sliderMapping_,false);
            sliderMapping_.reset();
            localMappingSlider_=materialSliderActive_=false;
        }
        materialWheelOpen_ = false;
        materialColourEdited_ = false;
        materialDraftOwner_ = materialDraftTarget_ = wi::ecs::INVALID_ENTITY;
        if (studioChrome_.PickingTexture())
            studioChrome_.CloseTextureBrowser();
    }

    void StudioRenderPath::FinishMaterialColour(bool apply)
    {
        if (!materialWheelOpen_) return;
        materialWheelOpen_ = false;
        if (apply && materialColourEdited_ && session_ &&
            materialInspectorEntity_ == materialDraftTarget_ &&
            session_->Selection().SelectedEntity() == materialDraftOwner_ &&
            session_->Scenes().Revision() == materialDraftRevision_)
        {
            const auto* material = session_->Scenes().GetScene().materials.GetComponent(materialInspectorEntity_);
            if (material)
            {
                auto state = bridge::CaptureMaterial(*material);
                const auto rgb = materialColour_.tint.toFloat3();
                state.baseColor = {rgb.x, rgb.y, rgb.z, state.baseColor.w};
                CommitSelectedMaterial(state);
            }
        }
        QueueInspectorRefresh();
    }

    void StudioRenderPath::OpenMaterialMap(std::size_t index)
    {
        if (index >= materialMapButtons_.size() || !session_ || !session_->Projects().HasProject() ||
            !materialMapButtons_[index].IsVisible() || materialInspectorEntity_ == wi::ecs::INVALID_ENTITY)
            return;
        materialMapIndex_ = index;
        studioChrome_.OpenTextureBrowser(MapNames[index]);
    }

    bool StudioRenderPath::UseBrowserTexture(const bridge::AssetCatalogueEntry* entry, float x, float y)
    {
        if (!session_ || !session_->Projects().HasProject() || !materialInspectorVisible_ ||
            !inspectorPanel_.IsVisible() || projectHubVisible_ || testLevelRuntime_.IsActive() ||
            !inspectorSectionRegistry_.IsExpanded("materials") ||
            session_->Selection().SelectedEntity() != materialDraftOwner_ ||
            session_->Scenes().Revision() != materialDraftRevision_ ||
            materialInspectorEntity_ != materialDraftTarget_ || materialInspectorEntity_ == wi::ecs::INVALID_ENTITY)
            return false;
        auto index = materialMapIndex_;
        if (x >= 0.f)
        {
            index = 0;
            while (index < materialMapButtons_.size() && !materialMapButtons_[index].Contains(x, y))
                ++index;
        }
        else if (!studioChrome_.PickingTexture()) return false;
        if (index >= materialMapButtons_.size() || !materialMapButtons_[index].IsVisible())
            return false;
        if (wi::jobsystem::IsBusy(materialTextureImportWorkload_))
        {
            studioChrome_.SetStatusText("A texture is already being imported.");
            return false;
        }
        const auto slot = Gate4TextureSlots[index];
        if (!entry)
        {
            ChooseSelectedMaterialTexture(slot);
            return true;
        }
        auto& scene = session_->Scenes().GetScene();
        if (!scene.materials.GetComponent(materialInspectorEntity_) ||
            bridge::IsTerrainOwnedMaterial(scene, materialInspectorEntity_)) return false;
        const auto& project = session_->Projects().CurrentProject();
        if (!entry->registered && entry->state == bridge::AssetCatalogueState::Unregistered)
        {
            const auto source = fs::u8path(project.rootPath) / fs::u8path(entry->projectRelativePath);
            ImportMaterialMap(slot, source.generic_u8string());
            return true;
        }
        if (!entry->registered || !entry->importedProduct || !entry->productAvailable ||
            entry->state != bridge::AssetCatalogueState::Current ||
            entry->dependencyClass != bridge::DependencyClass::Texture) return false;

        bridge::PreparedMaterialTextureAsset texture;
        std::string error;
        if (!bridge::PrepareMaterialTextureAsset(project.rootPath, project.projectId, entry->assetId, texture, error))
        {
            studioChrome_.SetStatusText("Texture unavailable. " + error);
            return false;
        }
        if (!session_->Commands().Execute(std::make_unique<bridge::SetMaterialTextureAssetCommand>(
                scene, materialInspectorEntity_, slot, std::move(texture))))
        {
            studioChrome_.SetStatusText("Could not bind that texture to the selected material.");
            return false;
        }
        QueueInspectorRefresh();
        studioChrome_.SetStatusText(std::string(MapNames[index]) + " assigned to selected material.");
        return true;
    }

    void StudioRenderPath::ChooseSelectedMaterialTexture(const bridge::MaterialTextureSlot slot)
    {
        if (!session_ || !session_->Projects().HasProject() ||
            materialInspectorEntity_ == wi::ecs::INVALID_ENTITY ||
            wi::jobsystem::IsBusy(materialTextureImportWorkload_)) return;
        const auto materialEntity = materialInspectorEntity_;
        const auto revision = session_->Scenes().Revision();
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = std::string("Material ") + TextureSlotUiName(slot) + " texture";
        params.extensions = {"png", "tga", "dds", "jpg", "jpeg", "bmp", "hdr"};
        wi::helper::FileDialog(params,
            [this, materialEntity, revision, slot](const std::string& sourcePath)
            {
                wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, materialEntity, revision, slot, sourcePath](std::uint64_t)
                    {
                        if (session_ && session_->Scenes().Revision() == revision &&
                            materialInspectorEntity_ == materialEntity)
                            ImportMaterialMap(slot, sourcePath);
                    });
            });
    }

    void StudioRenderPath::ImportMaterialMap(bridge::MaterialTextureSlot slot, const std::string& sourcePath)
    {
        if (sourcePath.empty() || !session_ || !session_->Projects().HasProject() ||
            wi::jobsystem::IsBusy(materialTextureImportWorkload_)) return;
        const auto materialEntity = materialInspectorEntity_;
        auto& scene = session_->Scenes().GetScene();
        if (scene.materials.GetComponent(materialEntity) == nullptr ||
            bridge::IsTerrainOwnedMaterial(scene, materialEntity))
        {
            studioChrome_.SetStatusText("MATERIAL TEXTURE // TARGET NO LONGER EXISTS");
            return;
        }
        const auto format = bridge::DetectResourceSourceFormat(sourcePath);
        if (format == bridge::ResourceSourceFormat::Unknown ||
            bridge::ClassifyResourceSourceFormat(format) != bridge::ResourceClass::Texture)
        {
            studioChrome_.SetStatusText("MATERIAL TEXTURE // UNSUPPORTED IMAGE FORMAT");
            wi::helper::messageBox(
                "Choose a supported image texture (PNG, TGA, DDS, JPG/JPEG, BMP or HDR).",
                "Select Material Texture");
            return;
        }

        struct ImportState
        {
            std::uint64_t sceneRevision = 0;
            std::string projectRoot;
            bridge::StableId projectId;
            wi::ecs::Entity materialEntity = wi::ecs::INVALID_ENTITY;
            bridge::MaterialTextureSlot slot = bridge::MaterialTextureSlot::BaseColor;
            std::string sourcePath;
            std::string semantic;
            bridge::CreatorTextureImportResult imported;
        };
        auto state = std::make_shared<ImportState>();
        const auto& project = session_->Projects().CurrentProject();
        state->sceneRevision = session_->Scenes().Revision();
        state->projectRoot = project.rootPath;
        state->projectId = project.projectId;
        state->materialEntity = materialEntity;
        state->slot = slot;
        state->sourcePath = sourcePath;
        state->semantic = bridge::MaterialTextureSemantic(slot,
            *scene.materials.GetComponent(materialEntity));
        studioChrome_.SetStatusText(
            std::string("MATERIAL TEXTURE // ") + TextureSlotUiName(slot) +
            " // IMPORTING + REGISTERING // " +
            fs::u8path(sourcePath).filename().generic_u8string());

        wi::jobsystem::Execute(materialTextureImportWorkload_,
            [this, state](wi::jobsystem::JobArgs)
            {
                bridge::CreatorTextureWorkflowService workflow;
                state->imported = workflow.ImportTexture(
                    state->projectRoot, state->projectId, state->sourcePath, state->semantic);
                wi::eventhandler::Subscribe_Once(
                    wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this, state](std::uint64_t)
                    {
                        if (!session_ || !session_->Projects().HasProject() ||
                            session_->Projects().CurrentProject().projectId != state->projectId ||
                            session_->Scenes().Revision() != state->sceneRevision) return;
                        if (!state->imported.succeeded)
                        {
                            studioChrome_.SetStatusText(
                                std::string("MATERIAL TEXTURE // IMPORT FAILED // ") +
                                state->imported.error);
                            wi::helper::messageBox(
                                "Could not prepare the selected material texture.\n" +
                                state->imported.error,
                                "Material Texture Import");
                            RefreshAssetBrowser();
                            return;
                        }
                        auto& liveScene = session_->Scenes().GetScene();
                        if (liveScene.materials.GetComponent(state->materialEntity) == nullptr)
                        {
                            studioChrome_.SetStatusText(
                                "MATERIAL TEXTURE // IMPORTED // TARGET NO LONGER EXISTS");
                            RefreshAssetBrowser();
                            return;
                        }
                        bridge::PreparedMaterialTextureAsset prepared;
                        std::string error;
                        if (!bridge::PrepareMaterialTextureAsset(
                                state->projectRoot, state->projectId,
                                state->imported.assetId, prepared, error))
                        {
                            studioChrome_.SetStatusText(
                                "MATERIAL TEXTURE // PREPARE FAILED // " + error);
                            RefreshAssetBrowser();
                            return;
                        }
                        auto command = std::make_unique<bridge::SetMaterialTextureAssetCommand>(
                            liveScene, state->materialEntity, state->slot, std::move(prepared));
                        if (!session_->Commands().Execute(std::move(command)))
                        {
                            studioChrome_.SetStatusText("MATERIAL TEXTURE // ASSIGN FAILED");
                            RefreshAssetBrowser();
                            return;
                        }
                        RefreshAssetBrowser();
                        RefreshInspector();
                        RefreshStatus();
                        studioChrome_.SetStatusText(
                            std::string("MATERIAL TEXTURE // ") + TextureSlotUiName(state->slot) +
                            " // GOVERNED + ASSIGNED // " +
                            fs::u8path(state->sourcePath).filename().generic_u8string());
                    });
            });
    }

    void StudioRenderPath::ClearSelectedMaterialTexture(const bridge::MaterialTextureSlot slot)
    {
        if (session_ == nullptr || materialInspectorEntity_ == wi::ecs::INVALID_ENTITY)
            return;
        auto& scene = session_->Scenes().GetScene();
        if (session_->Commands().Execute(
                std::make_unique<bridge::ClearMaterialTextureAssetCommand>(
                    scene, materialInspectorEntity_, slot)))
        {
            RefreshInspector();
            RefreshStatus();
        }
    }
}
