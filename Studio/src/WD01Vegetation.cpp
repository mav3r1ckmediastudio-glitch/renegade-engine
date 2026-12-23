#include "StudioApplication.h"

#include "renegade/bridge/StockGrassBrush.h"
#include "StudioTheme.h"
#include <array>

#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <filesystem>
#include <string>

namespace
{
    constexpr float VegetationTop = 980.0f; // Riverbed tools sit above vegetation.

    enum class SettingField
    {
        Density,
        Length,
        Width,
        Stiffness,
        Drag,
        Gravity,
        Randomness,
        RandomSeed,
        Segments,
        Billboards,
        ViewDistance,
        Uniformity,
    };

    struct StockLabel { const char* tile; const char* name; };
    constexpr StockLabel stockLabels[] = {
        {"Open", "Open meadow"}, {"Full", "Full meadow"}, {"Dense", "Very full meadow"},
        {"Short", "Short grass"}, {"Dry", "Dry grass"}, {"Seeded", "Seedhead grass"},
        {"Clover", "Low clover"}, {"Flowers", "Small wildflowers"}};
    static_assert(std::size(stockLabels) == renegade::bridge::StockGrassPresetCount);

    class GrassPairStart final : public renegade::studio::RenegadeButton
    {
    public:
        GrassPairStart() { SetRenderTextSize(11); }
        const char* GetWidgetTypeName() const override { return "GrassPairStart"; }
    };

    class GrassThumbnail final : public renegade::studio::RenegadeButton
    {
    public:
        std::filesystem::path path;
        wi::Resource preview;
        XMFLOAT4 crop = {};
        const char* caption = nullptr;
        bool selected = false;
        void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const override
        {
            if (!IsVisible()) return;
            RenegadeButton::Render(canvas,cmd);
            const auto x=translation.x, y=translation.y;
            const float space = scale.y - (caption ? 19.f : 8.f);
            if (preview.IsValid() && preview.GetTexture().IsValid())
            {
                const auto& texture=preview.GetTexture();
                const float w=caption ? crop.z : float(texture.desc.width);
                const float h=caption ? crop.w : float(texture.desc.height);
                if (w > 0 && h > 0)
                {
                    const float ratio=std::min((scale.x-6.f)/w,space/h);
                    const float top=caption ? y+3.f+space-h*ratio : y+(scale.y-h*ratio)*.5f;
                    wi::image::Params params(x+(scale.x-w*ratio)*.5f,top,w*ratio,h*ratio,wi::Color::White());
                    if (caption) params.enableDrawRect(crop);
                    wi::image::Draw(&texture,params,cmd);
                }
            }
            if (caption)
            {
                wi::font::Params label(x+scale.x*.5f,y+scale.y-15.f,11);
                label.h_align=wi::font::WIFALIGN_CENTER;
                label.color=selected ? renegade::studio::theme::AccentHover : renegade::studio::theme::Text;
                wi::font::Draw(caption,label,cmd);
            }
            if (selected)
            {
                wi::image::Params mark(x+4,y+4,7,7,renegade::studio::theme::Accent);
                wi::image::Draw(nullptr,mark,cmd);
            }
        }
        const char* GetWidgetTypeName() const override { return "GrassThumbnail"; }
    };



    struct VegetationControls
    {
        wi::gui::Label header;
        wi::gui::Label source;
        GrassPairStart stockTab;
        renegade::studio::SceneInspectorButton customTab;
        renegade::studio::SceneInspectorComboBox editTarget;
        bool stockMode=true;
        std::array<GrassThumbnail,renegade::bridge::StockGrassPresetCount> stock;
        std::array<renegade::bridge::GrassAtlas,renegade::bridge::StockGrassPresetCount> stockAtlases;
        std::vector<unsigned> selectedStock;
        unsigned editPlant=0;
        std::size_t customCount=0;
        std::vector<renegade::bridge::GrassAtlas> strokePlants;
        renegade::studio::SceneInspectorSlider brushSize;
        GrassPairStart paint;
        renegade::studio::SceneInspectorButton erase;
        wi::gui::Label status;
        renegade::studio::SceneInspectorButton importSheet, testInteraction, importSettings;
        bool importOpen=false;
        renegade::studio::SceneInspectorSlider importColumns, importRows;
        unsigned columns=1, rows=1;
        std::string project;
        bool refreshPalette=true, rebuildAtlas=true, interaction=false;
        wi::ecs::Entity force=wi::ecs::INVALID_ENTITY;
        std::vector<std::unique_ptr<GrassThumbnail>> thumbnails;
        size_t entryCount=0;
        renegade::bridge::GrassAtlas atlas;

        renegade::studio::SceneInspectorSlider density;
        renegade::studio::SceneInspectorSlider length;
        renegade::studio::SceneInspectorSlider width;
        renegade::studio::SceneInspectorSlider stiffness;
        renegade::studio::SceneInspectorSlider drag;
        renegade::studio::SceneInspectorSlider gravity;
        renegade::studio::SceneInspectorSlider randomness;
        renegade::studio::SceneInspectorSlider randomSeed;
        renegade::studio::SceneInspectorSlider segments;
        renegade::studio::SceneInspectorSlider billboards;
        renegade::studio::SceneInspectorSlider viewDistance;
        renegade::studio::SceneInspectorSlider uniformity;
        wi::gui::CheckBox cameraBend;

        bool created = false;
        bool brushActive = false;
        renegade::bridge::VegetationBrushMode mode =
            renegade::bridge::VegetationBrushMode::Paint;
        float brushRadius = 12.0f;

        bool settingsDragging = false;
        wi::ecs::Entity settingsTerrain =
            wi::ecs::INVALID_ENTITY;
        renegade::bridge::WickedVegetationSettings settingsBefore;
        renegade::bridge::GrassAtlas settingsAtlas;

        bool strokeActive = false;
        bool strokeChanged = false;
        wi::ecs::Entity strokeTerrain =
            wi::ecs::INVALID_ENTITY;
        renegade::bridge::VegetationStrokeState strokeBefore;
    };

    std::unique_ptr<VegetationControls> controls;

    VegetationControls& Controls()
    {
        if (!controls)
            controls = std::make_unique<VegetationControls>();
        return *controls;
    }

    renegade::bridge::GrassAtlas SelectedAtlas()
    {
        const auto& state=Controls();
        if (!state.stockMode || state.selectedStock.empty()) return {};
        return state.stockAtlases[state.editPlant];
    }

    void ShowBrushCount(VegetationControls& s)
    {
        const auto count=s.stockMode ? s.selectedStock.size() : s.customCount;
        if (count)
            s.status.SetText(std::to_string(count)+(count==1 ? " plant in brush" : " plants in brush"));
        else
            s.status.SetText(s.stockMode ? "Click one or more plants to mix" :
                s.entryCount ? "Choose custom plants to mix" : "Import a PNG to add a plant");
    }

    void RefreshBrushSelection(VegetationControls& s)
    {
        s.stockTab.SetAccentOutlineStyle(s.stockMode);
        s.customTab.SetAccentOutlineStyle(!s.stockMode);
        s.editTarget.ClearItems();
        int current=0;
        if (!s.stockMode || s.selectedStock.empty())
            s.editTarget.AddItem(s.stockMode ? "No plant selected" : "Custom mix settings");
        for (std::size_t i=0;s.stockMode && i<s.selectedStock.size();++i)
        {
            const auto index=s.selectedStock[i];
            s.editTarget.AddItem(std::string("Edit   /   ")+stockLabels[index].tile);
            if (index==s.editPlant) current=int(i);
        }
        s.editTarget.SetSelectedWithoutCallback(current);
        for (auto& tile:s.stock) tile.SetAccentOutlineStyle(tile.selected);
        ShowBrushCount(s);
    }



    wi::terrain::Terrain* CurrentTerrain(
        renegade::bridge::StudioSession* session,
        wi::ecs::Entity* entity = nullptr)
    {
        if (session == nullptr)
            return nullptr;
        auto& scene = session->Scenes().GetScene();
        if (scene.terrains.GetCount() == 0)
            return nullptr;
        const auto terrainEntity = scene.terrains.GetEntity(0);
        if (entity != nullptr)
            *entity = terrainEntity;
        return scene.terrains.GetComponent(terrainEntity);
    }

    void SetField(
        renegade::bridge::WickedVegetationSettings& settings,
        const SettingField field,
        const float value)
    {
        switch (field)
        {
        case SettingField::Density:
            settings.density = value;
            break;
        case SettingField::Length:
            settings.length = value;
            break;
        case SettingField::Width:
            settings.width = value;
            break;
        case SettingField::Stiffness:
            settings.stiffness = value;
            break;
        case SettingField::Drag:
            settings.drag = value;
            break;
        case SettingField::Gravity:
            settings.gravityPower = value;
            break;
        case SettingField::Randomness:
            settings.randomness = value;
            break;
        case SettingField::RandomSeed:
            settings.randomSeed = static_cast<std::uint32_t>(
                std::max(1l, std::lround(value)));
            break;
        case SettingField::Segments:
            settings.segmentCount = static_cast<std::uint32_t>(
                std::max(1l, std::lround(value)));
            break;
        case SettingField::Billboards:
            settings.billboardCount = static_cast<std::uint32_t>(
                std::max(1l, std::lround(value)));
            break;
        case SettingField::ViewDistance:
            settings.viewDistance = value;
            break;
        case SettingField::Uniformity:
            settings.uniformity = value;
            break;
        }
    }

    void StyleLabel(wi::gui::Label& label)
    {
        label.SetColor(wi::Color::Transparent());
        label.font.params.size = 12;
        label.font.params.color = wi::Color(178, 178, 176, 255);
        label.font.params.h_align = wi::font::WIFALIGN_LEFT;
    }
}

namespace renegade::studio
{
    void StudioRenderPath::CreateWd01VegetationControls()
    {
        auto& state = Controls();
        if (state.created)
            return;
        state.created = true;
        CreateGroundPanel();

        state.header.Create("WD01 Wicked Vegetation Header");
        state.header.SetText("VEGETATION // WICKED GRASS");
        StyleLabel(state.header);
        inspectorPanel_.AddWidget(&state.header);

        state.source.Create("WD01 Wicked Vegetation Source");
        state.source.SetText("NATIVE TERRAIN HAIRPARTICLE SYSTEM");
        state.source.SetTooltip(
            "Pinned Wicked grass.wiscene, native GPU simulation, culling, wind and collider response.");
        StyleLabel(state.source);
        inspectorPanel_.AddWidget(&state.source);

        state.stockTab.Create("Stock vegetation");
        state.stockTab.SetText("Stock");
        state.customTab.Create("Custom vegetation");
        state.customTab.SetText("Custom");
        auto choosePalette=[this](bool stock){
            auto& s=Controls();
            if (s.strokeActive || s.settingsDragging || s.stockMode==stock) return;
            DisableWd01VegetationBrush();
            s.stockMode=stock;
            RefreshBrushSelection(s);
            QueueInspectorRefresh();
        };
        state.stockTab.OnClick([choosePalette](const auto&){choosePalette(true);});
        state.customTab.OnClick([choosePalette](const auto&){choosePalette(false);});
        inspectorPanel_.AddWidget(&state.stockTab);
        inspectorPanel_.AddWidget(&state.customTab);
        state.editTarget.Create("Plant settings target");
        state.editTarget.SetMaxVisibleItemCount(int(bridge::StockGrassPresetCount));
        state.editTarget.SetTooltip("Choose which selected plant to edit. Every highlighted plant stays in the brush.");
        state.editTarget.OnSelect([this](const wi::gui::EventArgs& args){
            auto& s=Controls();
            if (!s.stockMode || s.settingsDragging || args.iValue<0 ||
                std::size_t(args.iValue)>=s.selectedStock.size()) return;
            s.editPlant=s.selectedStock[args.iValue];
            ShowBrushCount(s);
            QueueInspectorRefresh();
        });
        inspectorPanel_.AddWidget(&state.editTarget);
        for (unsigned i=0;i<state.stock.size();++i)
        {
            auto& tile=state.stock[i];
            tile.Create(std::string("Stock grass ")+stockLabels[i].name);
            tile.SetText("");
            tile.caption=stockLabels[i].tile;
            tile.SetTooltip(std::string(stockLabels[i].name)+
                ". Click to add or remove. Use Edit to change just this plant's settings.");
            tile.OnClick([this,i](const wi::gui::EventArgs&){
                auto& s=Controls();
                if (!s.stockMode || s.settingsDragging || s.strokeActive ||
                    !session_ || !session_->Projects().HasProject() || !CurrentTerrain(session_)) return;
                auto& item=s.stock[i];
                if (!item.selected)
                {
                    std::string error;
                    if (!bridge::BuildStockGrassAtlas(
                        std::filesystem::u8path(session_->Projects().CurrentProject().rootPath),
                        static_cast<bridge::StockGrassPreset>(i),s.stockAtlases[i],error))
                    {
                        s.status.SetText(error);
                        return;
                    }
                    s.selectedStock.push_back(i);
                    s.editPlant=i;
                }
                else
                {
                    auto& selected=s.selectedStock;
                    selected.erase(std::remove(selected.begin(),selected.end(),i),selected.end());
                    if (s.editPlant==i && !selected.empty()) s.editPlant=selected.back();
                }
                item.selected=!item.selected;
                if (s.selectedStock.empty() && s.brushActive && s.mode==bridge::VegetationBrushMode::Paint)
                    DisableWd01VegetationBrush();
                RefreshBrushSelection(s);
                QueueInspectorRefresh();
            });
            inspectorPanel_.AddWidget(&tile);
        }



        state.brushSize.Create(
            1.0f, 100.0f, state.brushRadius, 990.0f,
            "WD01 Grass Brush Size", "Radius (m)");
        state.brushSize.SetTooltip(
            "World-space radius. A single stroke can cross any number of terrain chunks.");
        const auto updateBrush = [](const float value)
        {
            Controls().brushRadius =
                std::clamp(value, 1.0f, 100.0f);
        };
        state.brushSize.OnValuePreview(updateBrush);
        state.brushSize.OnValueCommitted(updateBrush);
        inspectorPanel_.AddWidget(&state.brushSize);

        auto gridSize=[this](SceneInspectorSlider& slider,const char* name,const char* label,unsigned& value)
        {
            slider.Create(1,64,1,63,name,label);
            slider.SetTooltip("Grid dimensions for the next PNG import. Use 1 by 1 for a single cutout.");
            slider.OnValueCommitted([&value](float v){value=static_cast<unsigned>(std::lround(v));});
            inspectorPanel_.AddWidget(&slider);
        };
        gridSize(state.importColumns,"Grass sheet columns","Columns",state.columns);
        gridSize(state.importRows,"Grass sheet rows","Rows",state.rows);
        state.importSettings.Create("Grass import settings");
        state.importSettings.SetText("+  Import plant texture");
        state.importSettings.SetTooltip("Add your own PNG. Leave the grid at 1 by 1 for a single plant.");
        state.importSettings.OnClick([this](const wi::gui::EventArgs&){
            auto& s=Controls();
            s.importOpen=!s.importOpen;
            s.importSettings.SetText(s.importOpen?"-  Import plant texture":"+  Import plant texture");
            QueueInspectorRefresh();
        });
        inspectorPanel_.AddWidget(&state.importSettings);
        state.importSheet.Create("Import grass PNG");
        state.importSheet.SetText("Choose PNG...");
        state.importSheet.SetTooltip("Add a transparent PNG to Custom. Each occupied sheet cell becomes a selectable plant.");
        state.importSheet.OnClick([this](const wi::gui::EventArgs&)
        {
            if (!session_ || !session_->Projects().HasProject()) return;
            const auto project=session_->Projects().CurrentProject();
            const unsigned cols=Controls().columns, rows=Controls().rows;
            wi::helper::FileDialogParams dialog;
            dialog.type=wi::helper::FileDialogParams::OPEN;
            dialog.extensions={"png"};
            dialog.description="Plant cutout or sprite sheet";
            wi::helper::FileDialog(dialog,[this,project,cols,rows](const std::string& path)
            {
                wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                    [this,project,cols,rows,path](uint64_t)
                {
                    if (path.empty() || !session_ || !session_->Projects().HasProject() ||
                        session_->Projects().CurrentProject().projectId!=project.projectId) return;
                    std::string error;
                    const bool imported=bridge::ImportGrassSheet(std::filesystem::u8path(project.rootPath),
                        std::filesystem::u8path(path),cols,rows,error);
                    if (imported)
                    {
                        Controls().stockMode = false;
                    }
                    Controls().refreshPalette=true;
                    Controls().status.SetText(imported ? "Plant texture added to Custom." : error);
                    QueueInspectorRefresh();
                });
            });
        });
        inspectorPanel_.AddWidget(&state.importSheet);
        state.testInteraction.Create("Test grass interaction");
        state.testInteraction.SetText("Test interaction");
        state.testInteraction.SetTooltip("Hold the left mouse button over the terrain to bend grass.");
        state.testInteraction.OnClick([this](const wi::gui::EventArgs&)
        {
            DisableTerrainPropBrush();
            DisableWd01VegetationBrush();
            auto& s=Controls(); s.interaction=true; s.brushActive=true;
            s.testInteraction.SetAccentOutlineStyle(true);
            s.status.SetText("Hold left mouse over grass to test bending.");
        });
        inspectorPanel_.AddWidget(&state.testInteraction);
        state.paint.Create("WD01 Paint Grass");
        state.paint.SetText("Paint");
        state.paint.SetTooltip(
            "Paint Wicked grass using native per-chunk HairParticle masks.");
        state.paint.OnClick([this](const wi::gui::EventArgs&)
        {
            DisableWd01VegetationBrush();
            auto& value = Controls();
            terrainRiverBrushActive_ = false;
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverBrushButton_.SetText("DRAW RIVER");
            terrainRiverStatus_.SetText("RIVER // READY");
            DisableTerrainPropBrush();
            value.brushActive = true;
            value.mode = bridge::VegetationBrushMode::Paint;
            value.paint.SetAccentOutlineStyle(true);
            value.status.SetText("Drag on the ground to paint");
            RefreshStatus();
        });
        inspectorPanel_.AddWidget(&state.paint);

        state.erase.Create("WD01 Delete Grass");
        state.erase.SetText("Erase");
        state.erase.SetTooltip(
            "Erase all grass species beneath the brush. Undo restores the entire stroke.");
        state.erase.OnClick([this](const wi::gui::EventArgs&)
        {
            DisableWd01VegetationBrush();
            auto& value = Controls();
            terrainRiverBrushActive_ = false;
            terrainRiverStrokeActive_ = false;
            terrainRiverStrokePoints_.clear();
            terrainRiverBrushButton_.SetText("DRAW RIVER");
            terrainRiverStatus_.SetText("RIVER // READY");
            DisableTerrainPropBrush();
            value.brushActive = true;
            value.mode = bridge::VegetationBrushMode::Delete;
            value.erase.SetAccentOutlineStyle(true);
            value.status.SetText("Drag to erase all plants");
            RefreshStatus();
        });
        inspectorPanel_.AddWidget(&state.erase);

        state.status.Create("WD01 Wicked Vegetation Status");
        state.status.SetText("Click one or more plants to mix");
        state.status.SetWrapEnabled(true);
        StyleLabel(state.status);
        inspectorPanel_.AddWidget(&state.status);

        const auto createSetting = [this](
            SceneInspectorSlider& slider,
            const float minimum,
            const float maximum,
            const float initial,
            const float steps,
            const char* name,
            const char* label,
            const char* tooltip,
            const SettingField field)
        {
            slider.Create(
                minimum, maximum, initial, steps, name, label);
            slider.SetTooltip(tooltip);
            slider.OnDragStarted([this](const float)
            {
                auto& value = Controls();
                wi::ecs::Entity terrainEntity =
                    wi::ecs::INVALID_ENTITY;
                auto* terrain =
                    CurrentTerrain(session_, &terrainEntity);
                if (terrain == nullptr || session_ == nullptr)
                    return;
                std::string error;
                if (!bridge::InitializeWickedVegetation(
                        session_->Scenes().GetScene(),
                        *terrain,
                        &error))
                {
                    value.status.SetText(
                        "VEGETATION // " + error);
                    return;
                }
                value.settingsDragging = true;
                value.settingsTerrain = terrainEntity;
                value.settingsAtlas=SelectedAtlas();
                value.settingsBefore = bridge::CaptureWickedVegetationSettings(
                    session_->Scenes().GetScene(),*terrain,value.settingsAtlas);
            });
            slider.OnValuePreview([this, field](const float input)
            {
                auto* terrain = CurrentTerrain(session_);
                if (terrain == nullptr || session_ == nullptr)
                    return;
                auto settings =
                    bridge::CaptureWickedVegetationSettings(
                        session_->Scenes().GetScene(),*terrain,Controls().settingsDragging?Controls().settingsAtlas:SelectedAtlas());
                SetField(settings, field, input);
                bridge::ApplyWickedVegetationSettings(
                    session_->Scenes().GetScene(),
                    *terrain,
                    settings,Controls().settingsDragging?Controls().settingsAtlas:SelectedAtlas());
            });
            slider.OnValueCommitted([this](const float)
            {
                auto& value = Controls();
                if (!value.settingsDragging ||
                    session_ == nullptr)
                {
                    return;
                }
                value.settingsDragging = false;
                auto& scene = session_->Scenes().GetScene();
                auto* terrain = scene.terrains.GetComponent(
                    value.settingsTerrain);
                if (terrain == nullptr)
                    return;
                const auto after =
                    bridge::CaptureWickedVegetationSettings(
                        scene,*terrain,value.settingsAtlas);
                session_->Commands().RecordExecuted(
                    std::make_unique<
                        bridge::SetWickedVegetationSettingsCommand>(
                        scene,
                        value.settingsTerrain,
                        value.settingsBefore,
                        after,value.settingsAtlas));
                value.status.SetText(value.stockMode ? std::string(stockLabels[value.editPlant].name)+" updated" : "Custom mix updated");
                RefreshStatus();
            });
            inspectorPanel_.AddWidget(&slider);
        };

        createSetting(
            state.density, 0.0f, 20.0f, 1.0f, 1000.0f,
            "WD01 Grass Density", "Density",
            "Density of the selected stock plant. Custom edits custom and legacy plants on this terrain.",
            SettingField::Density);
        createSetting(
            state.length, 0.0f, 4.0f, 1.0f, 1000.0f,
            "WD01 Grass Length", "Height (m)",
            "Plant height in metres. Stock choices keep independent heights.",
            SettingField::Length);
        createSetting(
            state.width, 0.0f, 2.0f, 1.0f, 1000.0f,
            "WD01 Grass Width", "Width",
            "Native HairParticle card width.",
            SettingField::Width);
        createSetting(
            state.stiffness, 0.0f, 10.0f, 0.5f, 1000.0f,
            "WD01 Grass Stiffness", "Stiffness",
            "How strongly grass returns to its rest position.",
            SettingField::Stiffness);
        createSetting(
            state.drag, 0.0f, 1.0f, 0.1f, 1000.0f,
            "WD01 Grass Drag", "Drag",
            "How quickly simulated movement loses energy.",
            SettingField::Drag);
        createSetting(
            state.gravity, 0.0f, 1.0f, 0.0f, 1000.0f,
            "WD01 Grass Gravity", "Gravity",
            "Native HairParticle gravity power.",
            SettingField::Gravity);
        createSetting(
            state.randomness, 0.0f, 1.0f, 0.2f, 1000.0f,
            "WD01 Grass Randomness", "Randomness",
            "Native strand-length randomization.",
            SettingField::Randomness);
        createSetting(
            state.randomSeed, 1.0f, 12345.0f, 1.0f, 12344.0f,
            "WD01 Grass Random Seed", "Random seed",
            "Native emitter random seed.",
            SettingField::RandomSeed);
        createSetting(
            state.segments, 1.0f, 10.0f, 1.0f, 9.0f,
            "WD01 Grass Segments", "Segments",
            "Geometry and simulation segments per strand. Higher costs more.",
            SettingField::Segments);
        createSetting(
            state.billboards, 1.0f, 10.0f, 1.0f, 9.0f,
            "WD01 Grass Billboards", "Billboards",
            "Crossed billboards per strand. Higher costs more.",
            SettingField::Billboards);
        createSetting(
            state.viewDistance, 0.0f, 1000.0f, 200.0f, 10000.0f,
            "WD01 Grass View Distance", "View distance",
            "Wicked fade and chunk-generation distance.",
            SettingField::ViewDistance);
        createSetting(
            state.uniformity, 0.01f, 2.0f, 1.0f, 1990.0f,
            "WD01 Grass Uniformity", "Uniformity",
            "Native atlas-selection distribution noise.",
            SettingField::Uniformity);

        state.cameraBend.Create("CAMERA BEND: ");
        state.cameraBend.SetTooltip(
            "Wicked camera-facing bend that reduces the card appearance from above.");
        state.cameraBend.SetCheck(true);
        state.cameraBend.OnClick(
            [this](const wi::gui::EventArgs& args)
        {
            wi::ecs::Entity terrainEntity =
                wi::ecs::INVALID_ENTITY;
            auto* terrain =
                CurrentTerrain(session_, &terrainEntity);
            if (terrain == nullptr || session_ == nullptr)
                return;
            auto& scene = session_->Scenes().GetScene();
            std::string error;
            if (!bridge::InitializeWickedVegetation(
                    scene, *terrain, &error))
            {
                Controls().status.SetText(
                    "VEGETATION // " + error);
                return;
            }
            auto before =
                bridge::CaptureWickedVegetationSettings(
                    scene,*terrain,SelectedAtlas());
            auto after = before;
            after.cameraBend = args.bValue;
            session_->Commands().Execute(
                std::make_unique<
                    bridge::SetWickedVegetationSettingsCommand>(
                    scene,
                    terrainEntity,
                    before,
                    after,SelectedAtlas()));
            Controls().status.SetText("Camera bend updated");
            RefreshStatus();
        });
        inspectorPanel_.AddWidget(&state.cameraBend);

        RefreshWd01VegetationControls(false);
    }

    void StudioRenderPath::LayoutWd01VegetationControls(
        const float fieldWidth)
    {
        auto& state = Controls();
        if (!state.created)
            return;
        const auto place = [fieldWidth](
            wi::gui::Widget& widget,
            const float y,
            const float height = 28.0f)
        {
            widget.SetPos(XMFLOAT2(12.0f, y));
            widget.SetSize(XMFLOAT2(fieldWidth, height));
        };

        place(state.header, VegetationTop, 20.0f);
        place(state.source, VegetationTop + 22.0f, 20.0f);
        place(state.brushSize, VegetationTop + 48.0f);

        const float buttonWidth = (fieldWidth - 8.0f) * 0.5f;
        state.paint.SetPos(XMFLOAT2(12.0f, VegetationTop + 82.0f));
        state.paint.SetSize(XMFLOAT2(buttonWidth, 28.0f));
        state.erase.SetPos(XMFLOAT2(
            20.0f + buttonWidth, VegetationTop + 82.0f));
        state.erase.SetSize(XMFLOAT2(buttonWidth, 28.0f));
        place(state.status, VegetationTop + 116.0f, 36.0f);

        float y = VegetationTop + 158.0f;
        wi::gui::Widget* rows[] = {
            &state.density,
            &state.length,
            &state.width,
            &state.stiffness,
            &state.drag,
            &state.gravity,
            &state.randomness,
            &state.randomSeed,
            &state.segments,
            &state.billboards,
            &state.viewDistance,
            &state.uniformity,
            &state.cameraBend,
        };
        for (auto* row : rows)
        {
            place(*row, y);
            y += 34.0f;
        }
    }

    std::vector<wi::gui::Widget*> StudioRenderPath::TerrainVegetationWidgets(int group)
    {
        auto& s=Controls();
        if(!s.created)return {};
        if (group==0)
        {
            s.header.SetVisible(false);
            s.source.SetVisible(false);
            std::vector<wi::gui::Widget*> rows{&s.stockTab,&s.customTab};
            for (auto& tile:s.stock)
            {
                if (s.stockMode) rows.push_back(&tile);
                else tile.SetVisible(false);
            }
            for (size_t i=0;i<s.entryCount;++i)
            {
                auto* tile=s.thumbnails[i].get();
                if (!s.stockMode) rows.push_back(tile);
                else tile->SetVisible(false);
            }
            rows.insert(rows.end(),{&s.brushSize,&s.paint,&s.erase,&s.testInteraction});
            if (!s.stockMode) rows.push_back(&s.importSettings);
            else s.importSettings.SetVisible(false);
            if(!s.stockMode && s.importOpen)rows.insert(rows.end(),{&s.importColumns,&s.importRows,&s.importSheet});
            else
            {
                s.importColumns.SetVisible(false);
                s.importRows.SetVisible(false);
                s.importSheet.SetVisible(false);
            }
            return rows;
        }
        // Keep the grid stationary when the first item is added or removed.
        if (group==3) return {&s.status,&s.editTarget};
        if (group==1)
        {
            std::vector<wi::gui::Widget*> rows{&s.density,&s.length,&s.width,&s.randomness,&s.randomSeed};
            if (s.stockMode) s.uniformity.SetVisible(false);
            else rows.push_back(&s.uniformity);
            return rows;
        }
        return {&s.stiffness,&s.drag,&s.gravity,&s.segments,&s.billboards,&s.viewDistance,&s.cameraBend};
    }

    void StudioRenderPath::RefreshWd01VegetationControls(
        const bool hasTerrain)
    {
        auto& state = Controls();
        if (!state.created)
            return;
        const bool visible = terrainWorkspaceActive_ && vegetationWorkspace_;
        const auto project=session_ && session_->Projects().HasProject()
            ? session_->Projects().CurrentProject().rootPath : std::string{};
        if (visible && !project.empty() && (state.refreshPalette || state.project!=project))
        {
            std::vector<std::filesystem::path> selected;
            for (const auto& thumbnail:state.thumbnails)
                if (state.project==project && thumbnail->selected) selected.push_back(thumbnail->path);
            if(state.project!=project)
            {
                state.importOpen=false;
                state.importSettings.SetText("+  Import plant texture");
                state.stockMode=true;
                state.selectedStock.clear();
                state.strokePlants.clear();
                state.stockAtlases={};
                state.atlas={};
                for (auto& tile:state.stock) tile.selected=false;
            }
            state.refreshPalette=false; state.project=project; state.rebuildAtlas=true;
            const auto root = std::filesystem::u8path(project);
            for (unsigned i=0;i<state.stock.size();++i)
            {
                auto& tile=state.stock[i];
                if (tile.preview.IsValid()) continue;
                const auto info=bridge::GetStockGrassPreview(static_cast<bridge::StockGrassPreset>(i));
                tile.crop=info.crop;
                tile.preview=wi::resourcemanager::Load(info.path);
            }
            state.customCount=0;
            // Older projects acquire the drop folder when the palette is first opened.
            std::error_code folderError;
            std::filesystem::create_directories(root / bridge::CustomPlantDirectory,folderError);
            state.entryCount = 0;
            {
                for (const auto& entry : bridge::GrassPaletteEntries(root,bridge::PlantGroup::Custom))
                {
                    const size_t i = state.entryCount++;
                    if (i==state.thumbnails.size())
                    {
                        auto button=std::make_unique<GrassThumbnail>();
                        button->Create("Grass palette "+std::to_string(i));
                        button->SetText("");
                        button->OnClick([this,i](const wi::gui::EventArgs&)
                        {
                            auto& s=Controls();
                            if (s.stockMode || s.strokeActive || i>=s.entryCount) return;
                            auto& t=*s.thumbnails[i];
                            t.selected=!t.selected;
                            t.SetAccentOutlineStyle(t.selected);
                            s.rebuildAtlas=true;
                            if (t.selected) ++s.customCount;
                            else --s.customCount;
                            if (!s.customCount && s.brushActive && s.mode==bridge::VegetationBrushMode::Paint)
                                DisableWd01VegetationBrush();
                            RefreshBrushSelection(s);
                            QueueInspectorRefresh();
                        });
                        inspectorPanel_.AddWidget(button.get());
                        state.thumbnails.push_back(std::move(button));
                    }
                    auto& t=*state.thumbnails[i]; t.path=entry;
                    t.preview=wi::resourcemanager::Load(t.path.generic_u8string());
                    t.selected=std::find(selected.begin(),selected.end(),t.path)!=selected.end();
                    t.SetAccentOutlineStyle(t.selected);
                    if (t.selected) ++state.customCount;
                    t.SetTooltip(t.path.stem().u8string());
                }
            }
            for (size_t i=state.entryCount;i<state.thumbnails.size();++i)
            { state.thumbnails[i]->SetVisible(false); state.thumbnails[i]->selected=false; }
            RefreshBrushSelection(state);
            if (folderError) state.status.SetText("Could not create the Custom plant folder: "+folderError.message());
        }
        wi::gui::Widget* widgets[] = {
            &state.header,
            &state.source,
            &state.stockTab,&state.customTab,&state.editTarget,
            &state.importSettings,&state.importSheet,&state.importRows,&state.importColumns,&state.testInteraction,
            &state.brushSize,
            &state.paint,
            &state.erase,
            &state.status,
            &state.density,
            &state.length,
            &state.width,
            &state.stiffness,
            &state.drag,
            &state.gravity,
            &state.randomness,
            &state.randomSeed,
            &state.segments,
            &state.billboards,
            &state.viewDistance,
            &state.uniformity,
            &state.cameraBend,
        };
        for (auto* widget : widgets)
        {
            widget->SetVisible(visible);
            widget->SetEnabled(hasTerrain);
        }
        for (auto& tile:state.stock) tile.SetEnabled(hasTerrain);
        state.editTarget.SetEnabled(hasTerrain && state.stockMode && !state.selectedStock.empty());
        state.paint.SetEnabled(hasTerrain && (state.stockMode ? !state.selectedStock.empty() : state.customCount!=0));
        state.header.SetEnabled(true);
        state.source.SetEnabled(true);
        state.status.SetEnabled(true);

        constexpr const char* missingTerrain = "VEGETATION // CREATE TERRAIN FIRST";
        if (!hasTerrain)
        {
            state.status.SetText(missingTerrain);
            return;
        }
        if (state.status.GetText() == missingTerrain)
            RefreshBrushSelection(state);
        auto* terrain = CurrentTerrain(session_);
        if (terrain == nullptr || state.settingsDragging)
            return;
        const auto settings =
            bridge::CaptureWickedVegetationSettings(session_->Scenes().GetScene(),*terrain,SelectedAtlas());
        state.density.SetValue(settings.density);
        state.length.SetValue(settings.length);
        state.width.SetValue(settings.width);
        state.stiffness.SetValue(settings.stiffness);
        state.drag.SetValue(settings.drag);
        state.gravity.SetValue(settings.gravityPower);
        state.randomness.SetValue(settings.randomness);
        state.randomSeed.SetValue(
            static_cast<float>(settings.randomSeed));
        state.segments.SetValue(
            static_cast<float>(settings.segmentCount));
        state.billboards.SetValue(
            static_cast<float>(settings.billboardCount));
        state.viewDistance.SetValue(settings.viewDistance);
        state.uniformity.SetValue(settings.uniformity);
        state.uniformity.SetEnabled(!state.stockMode);
        if (state.stockMode && state.selectedStock.empty())
        {
            for (auto* slider:{&state.density,&state.length,&state.width,&state.stiffness,&state.drag,
                &state.gravity,&state.randomness,&state.randomSeed,&state.segments,&state.billboards,&state.viewDistance})
                slider->SetEnabled(false);
            state.cameraBend.SetEnabled(false);
        }
        state.cameraBend.SetCheck(settings.cameraBend);
    }

    void StudioRenderPath::TickWd01Vegetation()
    {
        wi::ecs::Entity terrainEntity = wi::ecs::INVALID_ENTITY;
        auto* terrain = CurrentTerrain(session_, &terrainEntity);
        if (terrain == nullptr || session_ == nullptr)
        {
            wd01SynchronizedTerrainEntity_ = wi::ecs::INVALID_ENTITY;
            wd01SynchronizedChunkCount_ = 0;
            return;
        }
        auto& scene = session_->Scenes().GetScene();
        if (!bridge::IsWickedVegetationInitialized(scene, *terrain))
        {
            wd01SynchronizedTerrainEntity_ = wi::ecs::INVALID_ENTITY;
            wd01SynchronizedChunkCount_ = 0;
            return;
        }

        // Terrain generation and expansion add chunks asynchronously. The
        // native chunk count is the lifecycle signal: unchanged terrain does
        // no traversal, allocation or emitter repair during an idle frame.
        if (wd01SynchronizedTerrainEntity_ == terrainEntity &&
            wd01SynchronizedChunkCount_ == terrain->chunks.size())
        {
            return;
        }

        bool allChunksReady = false;
        bridge::SynchronizeWickedVegetation(scene, *terrain, allChunksReady);
        // A final batch can already be counted while its meshes still belong
        // to the generator scene. Retry until publication; then idle frames
        // retain the existing constant-time identity/count check.
        wd01SynchronizedTerrainEntity_ = allChunksReady
            ? terrainEntity : wi::ecs::INVALID_ENTITY;
        wd01SynchronizedChunkCount_ = allChunksReady ? terrain->chunks.size() : 0;
    }

    void StudioRenderPath::DisableWd01VegetationBrush()
    {
        StopGroundPaint();
        auto& state = Controls();
        if (session_)
        {
            auto& scene = session_->Scenes().GetScene();
            bridge::ClearGrassInteraction(scene,state.force);
            if (state.strokeChanged)
            {
                if (auto* terrain = scene.terrains.GetComponent(state.strokeTerrain))
                {
                    bridge::FinalizeWickedVegetationStroke(scene,*terrain,state.strokeBefore);
                    auto after=bridge::CaptureWickedVegetationAfter(scene,*terrain,state.strokeBefore);
                    if (!after.chunks.empty())
                        session_->Commands().RecordExecuted(std::make_unique<bridge::WickedVegetationStrokeCommand>(
                            scene,state.strokeTerrain,std::move(state.strokeBefore),std::move(after)));
                }
            }
        }
        state.interaction=false;
        state.testInteraction.SetAccentOutlineStyle(false);
        state.brushActive = false;
        state.strokeActive = false;
        state.strokeChanged = false;
        state.strokeBefore = {};
        if (!state.created)
            return;
        state.paint.SetAccentOutlineStyle(false);
        state.erase.SetAccentOutlineStyle(false);
        ShowBrushCount(state);
    }

    bool StudioRenderPath::HandleWd01Vegetation(
        const XMFLOAT4& pointer)
    {
        if(HandleGroundPaint(pointer))return true;
        auto& state = Controls();
        if (state.force!=wi::ecs::INVALID_ENTITY && session_ &&
            (!state.interaction || !terrainWorkspaceActive_ || !vegetationWorkspace_ ||
             !wi::input::Down(wi::input::MOUSE_BUTTON_LEFT) || flyCameraActive_ || GetGUI().HasFocus() ||
             !IsPointerOverViewport(pointer) || camera==nullptr))
            bridge::ClearGrassInteraction(session_->Scenes().GetScene(),state.force);
        if (!state.created || !state.brushActive || !vegetationWorkspace_ ||
            !terrainWorkspaceActive_ || session_ == nullptr)
        {
            return false;
        }

        wi::ecs::Entity terrainEntity =
            wi::ecs::INVALID_ENTITY;
        auto* terrain =
            CurrentTerrain(session_, &terrainEntity);
        if (terrain == nullptr)
            return false;

        auto& scene = session_->Scenes().GetScene();

        // A stroke can begin in the viewport and be released over Renegade's
        // top menu, Inspector or bottom drawer. Complete that release before
        // applying viewport/focus guards so the brush never retains input
        // ownership outside its surface.
        if (state.strokeActive &&
            wi::input::Release(
                wi::input::MOUSE_BUTTON_LEFT))
        {
            state.strokeActive = false;
            auto* strokeTerrain = scene.terrains.GetComponent(
                state.strokeTerrain);
            if (strokeTerrain == nullptr)
                strokeTerrain = terrain;
            if (state.strokeChanged)
            {
                bridge::FinalizeWickedVegetationStroke(
                    scene,
                    *strokeTerrain,
                    state.strokeBefore);
                auto after =
                    bridge::CaptureWickedVegetationAfter(
                        scene, *strokeTerrain,
                        state.strokeBefore);
                if (!after.chunks.empty())
                {
                    session_->Commands().RecordExecuted(
                        std::make_unique<
                            bridge::WickedVegetationStrokeCommand>(
                            scene,
                            state.strokeTerrain,
                            std::move(state.strokeBefore),
                            std::move(after)));
                    std::ostringstream message;
                    if (state.mode==bridge::VegetationBrushMode::Delete)
                        message << "Grass erased";
                    else if (state.strokePlants.empty()) message << "Custom mix painted";
                    else message << state.strokePlants.size() <<
                        (state.strokePlants.size()==1 ? " plant painted" : " plants painted");

                    state.status.SetText(message.str());
                    RefreshStatus();
                }
            }
            state.strokeBefore = {};
            state.strokeChanged = false;
            return IsPointerOverViewport(pointer);
        }

        if (flyCameraActive_ || GetGUI().HasFocus() ||
            !IsPointerOverViewport(pointer) || camera == nullptr)
        {
            return false;
        }

        const auto ray = wi::renderer::GetPickRay(
            static_cast<long>(pointer.x),
            static_cast<long>(pointer.y),
            *this,
            *camera);
        const auto picked = wi::scene::Pick(
            ray,
            wi::enums::FILTER_TERRAIN,
            ~0u,
            scene);
        const bool leftPressed = wi::input::Press(
            wi::input::MOUSE_BUTTON_LEFT);
        const bool leftDown = wi::input::Down(
            wi::input::MOUSE_BUTTON_LEFT);

        if (state.interaction)
        {
            if (leftDown && picked.entity!=wi::ecs::INVALID_ENTITY)
                bridge::UpdateGrassInteraction(scene,state.force,picked.position,picked.normal);
            else
                bridge::ClearGrassInteraction(scene,state.force);
            return leftDown;
        }

        if (picked.entity != wi::ecs::INVALID_ENTITY)
        {
            const XMFLOAT4 colour =
                state.mode ==
                    bridge::VegetationBrushMode::Paint
                ? XMFLOAT4(0.25f, 0.92f, 0.42f, 0.24f)
                : XMFLOAT4(0.95f, 0.28f, 0.18f, 0.24f);
            wi::renderer::DrawSphere(
                wi::primitive::Sphere(
                    picked.position,
                    state.brushRadius),
                colour,
                true);
        }

        if (leftPressed &&
            picked.entity != wi::ecs::INVALID_ENTITY)
        {
            std::string error;
            state.strokePlants.clear();
            if (state.mode==bridge::VegetationBrushMode::Paint && state.stockMode)
            {
                if (state.selectedStock.empty())
                {
                    state.status.SetText("Select a plant to paint");
                    return true;
                }
                for (auto index:state.selectedStock)
                    state.strokePlants.push_back(state.stockAtlases[index]);
            }
            else if (state.mode==bridge::VegetationBrushMode::Paint && state.rebuildAtlas)
            {
                std::vector<std::filesystem::path> selected;
                for (size_t i=0;i<state.entryCount;++i)
                    if (state.thumbnails[i]->selected) selected.push_back(state.thumbnails[i]->path);
                if (selected.empty())
                { state.status.SetText("Choose a custom plant to paint"); return true; }
                if (!bridge::BuildGrassAtlas(std::filesystem::u8path(state.project),selected,state.atlas,error))
                { state.status.SetText(error); return true; }
                state.rebuildAtlas=false;
            }
            if (!bridge::InitializeWickedVegetation(
                    scene, *terrain, &error))
            {
                state.status.SetText(
                    "VEGETATION // " + error);
                return true;
            }
            state.strokeActive = true;
            state.strokeChanged = false;
            state.strokeTerrain = terrainEntity;
            state.strokeBefore = {};
        }

        if (state.strokeActive && leftDown &&
            picked.entity != wi::ecs::INVALID_ENTITY)
        {
            const auto result = !state.strokePlants.empty()
                ? bridge::PaintWickedVegetationMix(scene,*terrain,picked.position,state.brushRadius,
                    state.strokeBefore,state.strokePlants)
                : bridge::PaintWickedVegetation(scene,*terrain,picked.position,state.brushRadius,
                    state.mode,&state.strokeBefore,state.atlas);
            if (!result.error.empty())
            {
                state.status.SetText(
                    "VEGETATION // " + result.error);
                return true;
            }
            state.strokeChanged |= result.changed;
        }

        // An armed vegetation brush owns only left-button painting. Merely
        // hovering the viewport must fall through to Studio navigation so RMB
        // look/pan and keyboard movement remain available between strokes.
        return leftPressed || leftDown || state.strokeActive;
    }

}

namespace renegade::studio
{
    bridge::DiagnosticState StudioRenderPath::CaptureVegetationDiagnostics() const
    {
        return {{"brush_active", controls && controls->brushActive},
            {"stroke_active", controls && controls->strokeActive},
            {"mode", controls && controls->mode == bridge::VegetationBrushMode::Paint ? std::string("paint") : std::string("erase")}};
    }
}

namespace renegade::studio
{
    bool StudioRenderPath::IsWd01VegetationBrushActive() const
    {
        return controls && controls->brushActive;
    }
}
