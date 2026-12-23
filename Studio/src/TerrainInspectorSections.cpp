#include "StudioApplication.h"
#include "TerrainBrushGuidance.h"
#include "TerrainInspectorEntity.h"
#include "StudioTheme.h"
#include <iomanip>
#include <sstream>
#include "InspectorSectionFramework.h"
#include "renegade/bridge/RiverTerrainLayerService.h"
#include "renegade/bridge/RiverWaterwayService.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace renegade::studio
{
namespace
{
    constexpr int TerrainParents[16]={-1,0,0,-1,-1,4,4,4,4,4,4,-1,11,11,11,-1};
    constexpr const char* TerrainTitles[16]={"Terrain","Size & height range","Sculpt","Ground painting",
        "Rivers","Draw river","Riverbed & banks","Flow & direction","Water colour & clarity","Waterfalls","Advanced",
        "Grass","Paint grass","Appearance","Simulation & detail","Terrain props"};
    void Place(wi::gui::Widget& widget,float x,float y,float width,float height=28)
    {widget.SetPos(XMFLOAT2(x,y));widget.SetSize(XMFLOAT2(std::max(1.f,width),height));}
}
void StudioRenderPath::LayoutTerrainSections()
{
    const bool active=session_ && terrainWorkspaceActive_ && !renderWorkspaceActive_ && !projectHubVisible_;
    const bool hasTerrain=active && session_->Scenes().GetScene().terrains.GetCount()>0;
    const auto selectedRiver = session_ ? InspectorRiver(session_->Scenes().GetScene(),
        session_->Selection().SelectedEntity()) : wi::ecs::INVALID_ENTITY;
    // SELECT exposes the properties of the selected river directly. Terrain
    // continues to show all creation/painting tools and retains its own folds.
    const bool selectedMode=session_ && selectedRiver!=wi::ecs::INVALID_ENTITY &&
        !terrainWorkspaceActive_ && !environmentWorkspaceActive_ &&
        !renderWorkspaceActive_ && !projectHubVisible_;
    selectedRiverInspectorActive_=selectedMode;
    if(active || selectedMode)
    {
        for(auto* label:{&terrainRiverStatus_,&terrainSizeReadout_,&terrainBrushReadout_,&terrainStrokeDiagnostic_})
        {
            label->font.params.size=12;
            label->font.params.bolden=.05f;
            label->font.params.color=theme::Muted;
            label->SetWrapEnabled(true);
            label->SetColor(theme::Idle);
        }
    }
    const float width=ui::InspectorContentWidth(inspectorPanel_.GetSize().x,inspectorPanel_.GetControlSize());
    std::array<std::vector<wi::gui::Widget*>,16> rows;
    rows[1]={&terrainSizeReadout_,&expandTerrainButton_,&terrainChunkScale_,&terrainMinimumHeight_,&terrainMaximumHeight_,&terrainLodBias_};
    rows[2]={&terrainSculptMode_,&terrainBrushRadius_,&terrainBrushStrength_,&terrainBrushFalloff_,&terrainBrushReadout_,&terrainStrokeDiagnostic_};
    rows[3]={&terrainMaterialPreset_,&terrainTextureScale_,&terrainLowAltitudeBlend_,&terrainBaseBlend_,&terrainSlopeBlend_,&terrainApplyDefaultGrassButton_,&terrainReloadMaterialButton_};
    auto ground=GroundPaintWidgets();rows[3].insert(rows[3].begin(),ground.begin(),ground.end());
    rows[4]={&terrainRiverStatus_};
    rows[5]={&terrainRiverBrushButton_,&terrainRiverWidth_};
    rows[6]={&terrainRiverCarveDepth_, &terrainRiverCarveBank_, &terrainRiverCarveButton_,
        &terrainRiverSoftenButton_, &terrainRiverUnlinkButton_, &terrainRiverFitButton_,
        &terrainRiverRockyBedButton_, &terrainRiverReflectionAlignButton_};
    if(selectedMode) rows[6].insert(rows[6].begin(),&terrainRiverStatus_);
    rows[7]={&terrainRiverFlowDirection_,&terrainRiverFlowSpeed_,&terrainRiverFlowSlowerButton_,&terrainRiverFlowFasterButton_,&terrainRiverFlowReverseButton_};
    SyncRiverFlowV2(selectedRiver);
    bridge::RiverFlowProfile v2;std::string v2Error;
    if(session_){bridge::RiverWaterwayControls waterControls;
        if(bridge::ReadRiverWaterwayControls(session_->Scenes().GetScene(),selectedRiver,waterControls,v2Error))
            bridge::ReadRiverFlowProfile(session_->Scenes().GetScene(),waterControls.owner,v2,v2Error);
    }
    auto legacyFlow=rows[7];
    rows[7]={&riverDrawTributary_,&riverFlowEnable_,&riverFlowArrows_,&riverFlowStatus_,
        &riverFlowStartHere_,&riverConnect_,&riverDisconnect_,&riverConnectCancel_};
    if(v2.enabled){
        rows[7].insert(rows[7].end(),{&riverFlowFoam_,&riverFlowRapids_,&riverFlowReverse_,
            &riverFlowStartFoam_,&riverFlowReset_});
        // Width is always at the top of selected river properties, not buried
        // among flow settings; source whitewater belongs in this flow section.
        for(std::size_t k=0;k<riverFlowSliders_.size();++k)
            if(k!=6)rows[7].push_back(&riverFlowSliders_[k]);
        for(auto* widget:legacyFlow)widget->SetVisible(false);
    }else rows[7].insert(rows[7].end(),legacyFlow.begin(),legacyFlow.end());
    rows[8]={&terrainRiverAppearance_[0],&terrainRiverAppearance_[1],&terrainRiverAppearance_[2],&terrainRiverAppearance_[3],&terrainRiverFogDensity_,&terrainRiverAppearance_[4]};
    rows[9]={&addWaterfallButton_};
    rows[10]={&terrainRiverExtendFloorButton_};
    std::vector<std::size_t> pairedRows;
    rows[15]=TerrainPropWidgets(&pairedRows);
    rows[11]=TerrainVegetationWidgets(3);rows[12]=TerrainVegetationWidgets(0);rows[13]=TerrainVegetationWidgets(1);rows[14]=TerrainVegetationWidgets(2);
    // Keep the per-river material controls synchronized with whichever water
    // spline or child control point is selected. Do not fight an active drag.
    if(active || selectedMode)
    {
        auto& scene=session_->Scenes().GetScene();
        const auto* material=scene.materials.GetComponent(selectedRiver);
        const bool isRiver=material!=nullptr && selectedRiver!=wi::ecs::INVALID_ENTITY;
        terrainRiverFlowSpeed_.SetEnabled(isRiver);
        terrainRiverFlowDirection_.SetEnabled(isRiver);
        // The bed sliders belong to the selected persistent river, not to
        // whichever river the user edited previously. Re-read on selection or
        // history transitions; avoid parser/GPU work on every UI frame.
        const auto terrainEntity=scene.terrains.GetCount()==1
            ? scene.terrains.GetEntity(0):wi::ecs::INVALID_ENTITY;
        const auto undoCount=session_->Commands().UndoCount();
        const auto redoCount=session_->Commands().RedoCount();
        const bool syncWater=selectedRiver!=terrainRiverInspectorEntity_ ||
            terrainEntity!=terrainRiverInspectorTerrain_ ||
            undoCount!=terrainRiverInspectorUndoCount_ || redoCount!=terrainRiverInspectorRedoCount_;
        if(syncWater)
        {
            terrainRiverInspectorEntity_=selectedRiver;
            terrainRiverInspectorTerrain_=terrainEntity;
            terrainRiverInspectorUndoCount_=undoCount;
            terrainRiverInspectorRedoCount_=redoCount;
            terrainRiverInspectorLinked_=false;
            terrainRiverInspectorMetadataValid_=false;
            bridge::RiverTerrainLayerSettings settings;
            std::string error;
            const bool valid=isRiver && terrainEntity!=wi::ecs::INVALID_ENTITY &&
                bridge::ReadRiverTerrainLayerSettings(scene,terrainEntity,
                    selectedRiver,settings,error);
            terrainRiverInspectorMetadataValid_=valid;
            if(valid)
            {
                terrainRiverInspectorLinked_=settings.linked;
                if(!terrainRiverCarveDepth_.IsDragging())
                {
                    terrainRiverCarveDepthValue_=settings.depthMeters;
                    terrainRiverCarveDepth_.SetValue(settings.depthMeters);
                }
                if(!terrainRiverCarveBank_.IsDragging())
                {
                    terrainRiverCarveBankValue_=settings.bankWidthMeters;
                    terrainRiverCarveBank_.SetValue(settings.bankWidthMeters);
                }
            }
            terrainRiverStatus_.SetText(!isRiver ? "Select a river to edit its banks"
                : terrainEntity==wi::ecs::INVALID_ENTITY ? "One terrain is required"
                : !valid ? "Could not read the riverbed"
                : settings.linked ? "Riverbed linked   /   Undo ready"
                : "Link a bed to carve the terrain");
            terrainRiverStatus_.SetTooltip(error);
        }
        const bool editableBed=isRiver && terrainRiverInspectorMetadataValid_;
        BankGuide guide;
        if (editableBed && terrainRiverInspectorLinked_)
        {
            if (const auto* spline = scene.splines.GetComponent(selectedRiver))
                guide = GuideRiverBank(scene.terrains[0].chunk_scale, spline->width,
                    terrainRiverCarveDepthValue_, terrainRiverCarveBankValue_);
        }
        terrainRiverSoftenButton_.SetEnabled(guide.canSoften);
        terrainRiverSoftenButton_.SetAccentOutlineStyle(guide.canSoften);
        if (guide.canSoften)
        {
            std::ostringstream caption;
            caption << "Soften banks to " << std::fixed << std::setprecision(2) << guide.width << " m";
            terrainRiverSoftenButton_.SetText(caption.str());
        }
        else
            terrainRiverSoftenButton_.SetText(guide.narrow ? "Widen river for softer banks" :
                terrainRiverInspectorLinked_ ? "Banks at suggested width" : "Link bed to soften banks");
        terrainRiverCarveDepth_.SetEnabled(editableBed);
        terrainRiverCarveBank_.SetEnabled(editableBed);
        terrainRiverCarveButton_.SetEnabled(editableBed);
        terrainRiverFitButton_.SetEnabled(editableBed);
        terrainRiverReflectionAlignButton_.SetEnabled(isRiver);
        terrainRiverRockyBedButton_.SetEnabled(editableBed && terrainRiverInspectorLinked_);
        terrainRiverRockyBedButton_.SetText(terrainRiverInspectorLinked_
            ? "Paint rocky bed (test)" : "Link bed to paint rocks");
        terrainRiverUnlinkButton_.SetEnabled(editableBed && terrainRiverInspectorLinked_);
        terrainRiverCarveButton_.SetText(terrainRiverInspectorLinked_ ? "Update linked bed" : "Link riverbed");
        for(auto& slider:terrainRiverAppearance_)slider.SetEnabled(isRiver);
        terrainRiverFogDensity_.SetEnabled(isRiver);
        for(auto* button:{&terrainRiverFlowSlowerButton_,&terrainRiverFlowFasterButton_,&terrainRiverFlowReverseButton_})
            button->SetEnabled(isRiver);
        if(isRiver && syncWater)
        {
            const std::array<float,5> channels={
                material->baseColor.x,material->baseColor.y,
                material->baseColor.z,material->baseColor.w,material->normalMapStrength};
            for(std::size_t i=0;i<channels.size();++i)
                if(!terrainRiverAppearance_[i].IsDragging())
                    terrainRiverAppearance_[i].SetValue(i == 3 ? std::clamp(1.0f-channels[i],0.0f,1.0f) : channels[i]);
            if(!terrainRiverFogDensity_.IsDragging())
                terrainRiverFogDensity_.SetValue(std::clamp(material->baseColor.w,0.f,16.f));
            if(!terrainRiverFlowDirection_.IsDragging())
            {
                float degrees=DirectX::XMConvertToDegrees(std::atan2(-material->texAnimDirection.x,-material->texAnimDirection.y));
                if(degrees<0)degrees+=360;
                terrainRiverFlowDirection_.SetValue(degrees);
            }
            if(!terrainRiverFlowSpeed_.IsDragging())
                terrainRiverFlowSpeed_.SetValue(std::clamp(std::hypot(material->texAnimDirection.x,material->texAnimDirection.y),0.00025f,0.01f));
        }
    }
    if(!terrainSectionsCreated_)
    {
        for(size_t i=0;i<terrainSectionHeaders_.size();++i)
        {
            auto& header=terrainSectionHeaders_[i];header.Create(std::string("Terrain disclosure ")+TerrainTitles[i]);
            header.SetTooltip("Expand or collapse this group. Tool settings and active brushes are preserved.");
            header.OnClick([this,i](const wi::gui::EventArgs&){
                if(selectedRiverInspectorActive_ && (i==4 || (i>=6 && i<=8)))
                {
                    if(i==4) selectedRiverInspectorExpanded_=!selectedRiverInspectorExpanded_;
                    else selectedRiverSubsectionExpanded_[i-6]=!selectedRiverSubsectionExpanded_[i-6];
                }
                else
                {
                    terrainSectionExpanded_[i]=!terrainSectionExpanded_[i];
                }
                QueueInspectorRefresh();
            });
            inspectorPanel_.AddWidget(&header);
        }
        terrainSectionsCreated_=true;
    }
    terrainLabel_.SetVisible(false);terrainMaterialLabel_.SetVisible(false);terrainSculptLabel_.SetVisible(false);terrainRiverLabel_.SetVisible(false);
    // Resolve each row visibility once. Hide/show cycling clears native ACTIVE drag state.
    createTerrainButton_.SetVisible(active&&!hasTerrain);
    float y = active || selectedMode ? LayoutInspectorActionsRow(width, 44.f) : 44.f;
    if (active && !hasTerrain)
    {
        Place(createTerrainButton_, 12, y, width);
        y += 40.f;
    }
    // These controls sit directly under the selected river header and
    // are outside the nested flow rows below.
    if (!selectedMode || !selectedRiverInspectorExpanded_)
    {
        riverFlowSliders_[6].SetVisible(false);
        riverNodeWidth_.SetVisible(false);
        riverNodeWidthReset_.SetVisible(false);
    }
    constexpr size_t sectionOrder[] = {0,1,2,4,5,6,7,8,9,10,11,12,13,14,3,15};
    for(size_t i : sectionOrder)
    {
        const int parent=TerrainParents[i];
        const bool visible=selectedMode
            ? (i==4 || (i>=6 && i<=8 && selectedRiverInspectorExpanded_))
            : active && ((i == 3 || i >= 11) == vegetationWorkspace_) && (hasTerrain||i==4||i==9)&&(parent<0||terrainSectionExpanded_[parent]);
        const bool expanded=selectedMode
            ? (i==4 ? selectedRiverInspectorExpanded_
                : (i>=6 && i<=8 && selectedRiverSubsectionExpanded_[i-6]))
            : terrainSectionExpanded_[i];
        const bool rowsVisible=visible && expanded && !(selectedMode && i==4);
        for(auto* widget:rows[i])widget->SetVisible(rowsVisible);
        auto& header=terrainSectionHeaders_[i];header.SetVisible(visible);
        std::string title=selectedMode && i==4 ? "RIVER // SELECTED PROPERTIES" : TerrainTitles[i];
        // Render-pipeline identity belongs in the visible inspector, not
        // just a startup log. The launch flag alone is not proof of binding.
        // Show the actual selected river material's shader state.
        if(selectedMode && i==4)
        {
            const auto* water=session_->Scenes().GetScene().materials.GetComponent(selectedRiver);
            const char* requested=std::getenv("RENEGADE_RIVER_LOCAL_DEPTH_TEST");
            const bool wantTest=requested && requested[0]=='1' && requested[1]==0;
            title = v2.enabled ? "RIVER // SPLINE FLOW" : !wantTest ? "RIVER // NATIVE WATER"
                : water && water->IsCustomShader()
                    ? "RIVER // LOCAL DEPTH ACTIVE"
                    : "RIVER // TEST NOT BOUND";
        }
        if(i==4&&terrainRiverBrushActive_&&!selectedMode)title+=" (DRAW ACTIVE)";
        if(i==11&&IsWd01VegetationBrushActive())title+=" (BRUSH ACTIVE)";
        header.SetText(std::string(expanded?"-  ":"+  ")+title);
        if(!visible)continue;
        const float x=parent<0?12.f:24.f;
        Place(header,x,y,width-(x-12));y+=34;
        if(!expanded)continue;
        if(selectedMode && i==4){
            // Width editing is a fundamental spline property, NOT a Flow
            // advanced control. Display both whole-river and selected-point
            // sliders immediately under the selected river heading.
            auto& scene=session_->Scenes().GetScene();
            const auto* spline=scene.splines.GetComponent(selectedRiver);
            const auto node=session_->Selection().SelectedEntity();
            const bool selectedNode=spline &&
                std::find(spline->spline_node_entities.begin(),
                    spline->spline_node_entities.end(),node)!=spline->spline_node_entities.end();
            riverFlowSliders_[6].SetVisible(true);
            Place(riverFlowSliders_[6],24,y,width-12);y+=34;
            riverNodeWidth_.SetVisible(selectedNode);
            riverNodeWidthReset_.SetVisible(selectedNode);
            if(selectedNode){
                Place(riverNodeWidth_,24,y,width-12);y+=34;
                Place(riverNodeWidthReset_,24,y,width-12);y+=38;
            }
            y+=8;
            continue;
        }
        size_t tile=0, pair=0;
        for(std::size_t row=0;row<rows[i].size();++row)
        {
            auto* widget=rows[i][row];
            if (i==15 && pair<pairedRows.size() && row==pairedRows[pair])
            {
                const float half=(width-30)/2;
                Place(*widget,36,y,half);
                Place(*rows[i][++row],42+half,y,half);
                ++pair;
                y+=34;
                continue;
            }
            if (std::string_view(widget->GetWidgetTypeName())=="GrassThumbnail" || std::string_view(widget->GetWidgetTypeName())=="GroundThumbnail")
            {
                const float tileWidth=(width-24-18)/4;
                Place(*widget,36+(tile%4)*(tileWidth+6),y,tileWidth,58);
                if (++tile%4==0) y+=64;
                continue;
            }
            if (tile%4) y+=64;
            tile=0;
            if (i==12 && row+1<rows[i].size() &&
                std::string_view(widget->GetWidgetTypeName())=="GrassPairStart")
            {
                const float half=(width-30)/2;
                Place(*widget,36,y,half);
                Place(*rows[i][++row],42+half,y,half);
                y+=34;
                continue;
            }
            const float height=(widget==&riverFlowStatus_||widget==&terrainRiverStatus_||widget==&terrainStrokeDiagnostic_||(i==11 && row==0))?40.f:(i==15 && widget==rows[15].back()?54.f:28.f);
            Place(*widget,36,y,width-24,height);y+=height+6;
        }
        if(tile%4)y+=64;
        if(!rows[i].empty())y+=4;
    }
    if(active || selectedMode)
    {

        focusButton_.SetVisible(false);duplicateButton_.SetVisible(false);deleteButton_.SetVisible(false);
        const float half=(width-8)/2,third=(width-16)/3;
        Place(undoButton_,12,y+10,half);Place(redoButton_,20+half,y+10,half);
        std::array<wi::gui::Widget*,3> saves={&saveButton_,&saveAsButton_,&reopenButton_};
        for(size_t i=0;i<saves.size();++i)Place(*saves[i],12+i*(third+8),y+48,third);
    }
}
float StudioRenderPath::LayoutOceanSubsections(float top,float width,bool visible)
{
    constexpr const char* titles[4]={"SURFACE & QUALITY","WAVES & ANIMATION","WIND","COLOUR & VISIBILITY"};
    const std::array<std::vector<wi::gui::Widget*>,4> rows={{
        {&oceanEnabled_,&oceanPreset_,&oceanWaterHeight_,&oceanPatchLength_,&oceanResolution_,&oceanSurfaceDetail_,&oceanDisplacementTolerance_},
        {&oceanWaveAmplitude_,&oceanChoppyScale_,&oceanTimeScale_},
        {&oceanWindAzimuth_,&oceanWindSpeed_,&oceanWindDependency_},
        {&oceanWaterRed_,&oceanWaterGreen_,&oceanWaterBlue_,&oceanWaterOpacity_,&oceanExtinctionRed_,&oceanExtinctionGreen_,&oceanExtinctionBlue_}
    }};
    if(!oceanSubsectionsCreated_)
    {
        for(size_t i=0;i<rows.size();++i)
        {
            auto& header=oceanSubsectionHeaders_[i];header.Create(std::string("Ocean disclosure ")+titles[i]);
            header.SetTooltip("Expand or collapse these Ocean settings.");
            header.OnClick([this,i](const wi::gui::EventArgs&){
                oceanSubsectionExpanded_[i]=!oceanSubsectionExpanded_[i];
                QueueInspectorRefresh();
            });
            inspectorPanel_.AddWidget(&header);
        }
        oceanSubsectionsCreated_=true;
    }
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto& header=oceanSubsectionHeaders_[i];header.SetVisible(visible);
        header.SetText(std::string(oceanSubsectionExpanded_[i]?"-  ":"+  ")+titles[i]);
        if(visible){Place(header,24,top,width-12);top+=34;}
        for(auto* widget:rows[i])
        {
            const bool show=visible&&oceanSubsectionExpanded_[i];widget->SetVisible(show);
            if(show){Place(*widget,36,top,width-24);top+=34;}
        }
    }
    return top;
}
}
