#include "renegade/bridge/CharacterTextureArchive.h"
#include <set>
#include <unordered_set>
#include "renegade/bridge/TerrainPropCollisionWorld.h"
#include "renegade/bridge/ParticleEffectService.h"
#include "../../EngineBridge/src/PlaceableWaterfallAuthoring.h"
#include <cstdlib>
#include <fstream>
#include <cmath>
#include <filesystem>
#include "RuntimeApplication.h"
#include <ctime>
#include <iomanip>
#include "json.hpp"
#include "renegade/bridge/WeaponSurface.h"
#include "renegade/bridge/ZoneService.h"
#include "RuntimeVehiclePrototype.h"
#include "TerrainPropViewOrigin.h"
#include "RuntimeSingleLevelSavePolicy.h"
#include "RuntimeWeatherDiagnostic.h"
#include "renegade/bridge/StoryFlowScreenReferenceService.h"
#include "InventoryUiInputPolicy.h"
#include "RuntimeInventoryItemUse.h"
#include "renegade/bridge/CharacterPrefabService.h"
#include "renegade/bridge/ScreenLiveBinding.h"
#include "renegade/bridge/ScreenThemeResolver.h"
#include "renegade/bridge/InventoryScreenAssignmentService.h"
#include "RuntimeProjectileAim.h"
#include "RuntimeGrenadeExplosion.h"
#include "RuntimeThrownHeldVisual.h"
#include "renegade/bridge/LaunchSocketService.h"

#include "renegade/bridge/PhysicsLuaService.h"
#include "renegade/bridge/PhysicsGameplayService.h"
#include "renegade/bridge/ScreenService.h"
#include "renegade/bridge/PrecipitationService.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <map>
#include <sstream>
#include <utility>

namespace renegade::runtime
{
    // Held particles share the native first-person depth range. World particles
    // cannot overlap foreground arms in the ordinary world-depth particle pass.
    // Airborne effects remain on their ordinary native world path.
    void RuntimeRenderPath::RenderTransparents(wi::graphics::CommandList cmd) const
    {
        RenderWaterfallTransparents(cmd);
        if(!scene->emitters.Contains(heldFireballParticles_[0]))return;
        auto* device=wi::graphics::GetDevice();
        using namespace wi::graphics;
        RenderPassImage rp[3];uint32_t count=0;
        rp[count++]=RenderPassImage::RenderTarget(&rtMain_render,RenderPassImage::LoadOp::LOAD);
        if(getMSAASampleCount()>1)rp[count++]=RenderPassImage::Resolve(&rtMain);
        rp[count++]=RenderPassImage::DepthStencil(&depthBuffer_Main,RenderPassImage::LoadOp::LOAD,
            RenderPassImage::StoreOp::STORE,ResourceState::DEPTHSTENCIL,ResourceState::DEPTHSTENCIL,ResourceState::DEPTHSTENCIL);
        device->RenderPassBegin(rp,count,cmd);
        Viewport vp;vp.width=float(depthBuffer_Main.desc.width);vp.height=float(depthBuffer_Main.desc.height);
        vp.min_depth=.99f;vp.max_depth=1;
        device->BindViewports(1,&vp,cmd);
        wi::renderer::BindCommonResources(cmd);
        auto heldCamera=*camera;heldCamera.texture_depth_index=-1;
        wi::renderer::BindCameraCB(heldCamera,camera_previous,camera_reflection,cmd);
        for(const auto entity:heldFireballParticles_) {
            const auto* emitter=scene->emitters.GetComponent(entity);
            const auto* material=scene->materials.GetComponent(entity);
            if(emitter && material)emitter->Draw(*material,cmd);
        }
        wi::renderer::BindCameraCB(*camera,camera_previous,camera_reflection,cmd);
        device->RenderPassEnd(cmd);
        vp.min_depth=0;device->BindViewports(1,&vp,cmd);
        wi::renderer::Postprocess_Downsample4x(rtMain,rtSceneCopy,cmd);
    }

    void RuntimeRenderPath::BindScene(
        bridge::SceneService& scenes,
        std::string projectRoot) noexcept
    {
        scenes_ = &scenes;
        projectRoot_ = std::move(projectRoot);
        scene = &scenes.GetScene();
        sceneUpdated_ = false;
        renderSettingsInitialized_ = false;
        renderSettingsSceneRevision_ = 0;
    }

    void RuntimeRenderPath::SetPaused(const bool paused) noexcept
    {
        paused_ = paused;
    }

    void RuntimeRenderPath::SetInterfaceDeltaTime(const float dt) noexcept
    {
        interfaceDeltaTime_=std::isfinite(dt) && dt>0?dt:0;
    }

    void RuntimeRenderPath::SetInteractionPrompt(std::string prompt) noexcept
    {
        interactionPrompt_ = std::move(prompt);
    }

    void RuntimeRenderPath::SyncRenderSettings(
        const bool resizeBuffersForMSAA)
    {
        if (scenes_ == nullptr)
            return;

        auto& activeScene = scenes_->GetScene();
        if (!projectRoot_.empty())
        {
            std::string ignored;
            (void)bridge::RefreshColorGradingLutResource(
                activeScene, projectRoot_, ignored);
        }
        const auto authored =
            bridge::CaptureRenderSettings(activeScene);
        renderSettingsSceneRevision_ = scenes_->Revision();
        if (renderSettingsInitialized_ &&
            renderSettings_.verticalSyncEnabled == authored.verticalSyncEnabled &&
            bridge::RenderSettingsMatchPath(*this, authored))
        {
            renderSettings_ = authored;
            renderSettingsInitialized_ = true;
            return;
        }

        if (!renderSettingsInitialized_ ||
            renderSettings_.verticalSyncEnabled != authored.verticalSyncEnabled)
        {
            bridge::ApplyVerticalSync(authored.verticalSyncEnabled);
        }
        bridge::ApplyRenderSettingsToPath(
            *this,
            authored,
            resizeBuffersForMSAA);
        renderSettings_ = authored;
        renderSettingsInitialized_ = true;
    }

    void RuntimeRenderPath::Load()
    {
        // Gate 6 owns reflections/GI. Gate 5 replaces the former hardcoded
        // FXAA reset with the level's shared persisted image-quality state.
        setSSREnabled(false);
        setReflectionsEnabled(true);
        SyncRenderSettings(false);

        wi::scene::TransformComponent cameraTransform;
        cameraTransform.Translate(XMFLOAT3(0.0f, 1.5f, -4.0f));
        cameraTransform.UpdateTransform();
        camera->TransformCamera(cameraTransform);

        RenderPath3D::Load();
    }

    void RuntimeRenderPath::Update(const float dt)
    {
        RestoreHurtCamera();
        // Story Flow can replace the active WISCENE without recreating this
        // render path. SceneService exposes that lifecycle explicitly, so a
        // normal frame performs only an O(1) revision check and never repeats
        // LUT filesystem validation or full render-state capture.
        if (scenes_ != nullptr &&
            (!renderSettingsInitialized_ ||
                renderSettingsSceneRevision_ != scenes_->Revision()))
        {
            SyncRenderSettings(true);
        }
        if (!paused_ && std::isfinite(dt) && dt > 0)
            hitConfirmSeconds_ = std::max(0.0f, hitConfirmSeconds_ - dt);
        const auto flowStart=std::chrono::steady_clock::now();
        auto afterWaterfall=flowStart;
        if(scenes_)riverFlow_.PrepareRuntime(*scene,scenes_->Revision(),paused_?0.f:dt,
            waterfallRenderer_,afterWaterfall);
        const auto afterRiver=std::chrono::steady_clock::now();
        bridge::CaptureCharacterReviewFrame(GetRenderResult3D());
        if(const char* screenshot=std::getenv("RENEGADE_G13E14_PLAYER_CAPTURE")){
            static int frame=0;
            if(++frame==60){
                const bool saved=wi::helper::saveTextureToFile(
                    GetRenderResult3D(),screenshot);
                std::ofstream result(std::string(screenshot)+".status.txt");
                result<<"G13E14_ACTUAL_PLAYER_CAMERA_CAPTURE success="<<saved
                      <<" waterfall_active="<<waterfallRenderer_.ActiveCount()
                      <<" river_active="<<riverFlow_.ActiveCount()
                      <<" emitters="<<scene->emitters.GetCount()<<"\n";
            }
        }
        riverFlowPrepareMilliseconds_=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now()-flowStart).count();
        // Explicit diagnostic mode only; ordinary player/camera ownership is unchanged.
        if(const char* proof=std::getenv("RENEGADE_WATERFALL_RUNTIME_PROOF")){
            static uint64_t frame=0;++frame;
            std::vector<bridge::placeable_waterfall::AuthoredWaterfall> records;std::string error;
            if(bridge::placeable_waterfall::EnumerateWaterfalls(*scene,records,error)&&!records.empty()){
                auto a=records.front().settings.crest,b=records.front().settings.landing;
                auto target=XMVectorSet((a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f,1);
                // Explicit opt-in only for the isolated G13E13 moving-camera
                // benchmark. The previously approved G13C camera and actual
                // gameplay camera path are unchanged.
                float cameraX=20.f,cameraY=2.f,cameraZ=-13.f;
                if(std::getenv("RENEGADE_G13E13_CAMERA_MOTION")){
                    const float phase=float(frame)*.014f;
                    cameraX+=3.5f*std::sin(phase);
                    cameraY+=1.0f*std::sin(phase*.6f);
                    cameraZ+=2.5f*(std::cos(phase)-1.f);
                }
                wi::scene::TransformComponent pose;pose.MatrixTransform(XMMatrixInverse(nullptr,XMMatrixLookAtLH(target+XMVectorSet(cameraX,cameraY,cameraZ,0),target,XMVectorSet(0,1,0,0))));pose.UpdateTransform();camera->TransformCamera(pose);camera->UpdateCamera();
                if(frame==240 && !std::getenv("RENEGADE_G13E13_NO_SCREENSHOT")){
                    auto capture=std::filesystem::path(proof);capture.replace_extension(".png");bool saved=wi::helper::saveTextureToFile(GetRenderResult3D(),capture.generic_string());
                    std::ofstream log(proof);log<<"RUNTIME_WATERFALL_PROOF authored="<<records.size()<<" active="<<waterfallRenderer_.ActiveCount()<<" emitters="<<scene->emitters.GetCount()<<" capture="<<saved<<" status="<<waterfallRenderer_.Status()<<std::endl;
                    for(const auto& record:records)log<<"id="<<record.id<<" width="<<record.settings.width<<" impact="<<record.settings.impactSpray<<std::endl;
                    for(size_t i=0;i<scene->materials.GetCount();++i){auto& m=scene->materials[i];auto* md=scene->metadatas.GetComponent(scene->materials.GetEntity(i));if(md&&md->string_values.has("renegade.waterfall.generated.v1"))continue;for(int slot=0;slot<wi::scene::MaterialComponent::TEXTURESLOT_COUNT;++slot)if(!m.textures[slot].name.empty())log<<"texture="<<m.textures[slot].name<<" valid="<<m.textures[slot].resource.IsValid()<<std::endl;}
                }
            }
        }
        if(scene)ConfigureWeatherDiagnostic(*scene);
        // G4 opt-in in-cloud sheet-lightning visual review. Native volumetric
        // cloud scattering illuminates density; there is NO lightning geometry.
        // The scheduler receives paused game time and transient light entities
        // never belong to the authored WISCENE.
        if (scenes_ != nullptr && camera != nullptr && scene != nullptr)
            ThunderAudio().OnSceneRevision(scenes_->Revision());
        if (scenes_ != nullptr && camera != nullptr && scene != nullptr)
            sheetLightning_.Update(*scene, scenes_->Revision(),
                camera->Eye, camera->At, paused_ ? 0.0f : dt);
        if (scenes_ != nullptr && camera != nullptr && scene != nullptr)
            forkLightning_.Update(*scene, scenes_->Revision(),
                camera->Eye, camera->At, paused_ ? 0.0f : dt);
        if (camera != nullptr)
            ThunderAudio().Update(paused_ ? 0.0f : dt, camera->Eye, camera->At);
        if(scene)RecordWeatherDiagnostic(*scene,dt);
        const auto nativeBegin=std::chrono::steady_clock::now();
        {auto riverBindings=riverFlow_.Bind();bridge::UpdateParticleEffectSprites(*scene,paused_?0.0f:dt);
            RenderPath3D::Update(dt);}
        if(const char* trace=std::getenv("RENEGADE_G13E14_STAGE_TRACE")){
            static std::uint64_t frame=0;
            if(++frame<=20 || frame%10==0){
                const auto end=std::chrono::steady_clock::now();
                auto ms=[](auto a,auto b){
                    return std::chrono::duration<double,std::milli>(b-a).count();};
                std::ofstream out(trace,std::ios::app);
                out<<"RENDER_UPDATE frame="<<frame
                   <<" waterfall_ms="<<ms(flowStart,afterWaterfall)
                   <<" river_ms="<<ms(afterWaterfall,afterRiver)
                   <<" native_update_ms="<<ms(nativeBegin,end)
                   <<" terrain_chunks="<<(scene->terrains.GetCount()?
                        scene->terrains[0].chunks.size():0);
                if(scene->splines.GetCount()){
                    bridge::RiverFlowDiagnostics diag;
                    std::string why;
                    const auto river=scene->splines.GetEntity(0);
                    if(riverFlow_.Diagnostics(river,diag,why))
                        out<<" river_rebuilds="<<diag.rebuilds
                           <<" last_rebuild_ms="<<diag.lastBuildMilliseconds;
                    else
                        out<<" river_error="<<why;
                }
                out<<"\n";
            }
        }
        updatedSceneRevision_ = scenes_ != nullptr ? scenes_->Revision() : 0;
        sceneUpdated_ = scenes_ != nullptr;
        // Wicked disables native button input at dt=0. World pause must not
        // disable the menu that owns that pause. The base zero-time GUI pass
        // performs no input; advance the native GUI once with real UI time.
        if(paused_ && interfaceDeltaTime_>0) GetGUI().Update(*this,interfaceDeltaTime_);
    }

    void RuntimeRenderPath::Render() const
    {
        // A late Story Flow/input/script transition must not dispatch work on
        // a scene whose GPU resources have never been prepared. Keep the last
        // completed frame until the normal Update runs for the new revision.
        if (!SceneReadyForRender()) return;
        auto riverBindings=riverFlow_.Bind();
        riverFlow_.Dispatch();
        wi::RenderPath3D::Render();
    }

    void RuntimeRenderPath::WriteRiverFlowDiagnostics(bridge::DiagnosticService& diagnostics) const
    {
        std::uint64_t rebuilds=0;double lastBuild=0;
        if(scene)for(size_t n=0;n<scene->splines.GetCount();++n)
        {
            bridge::RiverFlowDiagnostics state;std::string error;
            if(riverFlow_.Diagnostics(scene->splines.GetEntity(n),state,error))
            {
                rebuilds+=state.rebuilds;
                lastBuild=std::max(lastBuild,state.lastBuildMilliseconds);
            }
        }
        diagnostics.SetState("waterfall",{{"active",static_cast<std::uint64_t>(waterfallRenderer_.ActiveCount())},{"status",waterfallRenderer_.Status()}});
        diagnostics.SetState("river_flow",{
            {"active",static_cast<std::uint64_t>(riverFlow_.ActiveCount())},
            {"submitted_frames",static_cast<std::uint64_t>(wi::graphics::GetDevice()->GetFrameCount())},
            {"rebuilds",rebuilds},
            {"prepare_cpu_ms",std::to_string(riverFlowPrepareMilliseconds_)},
            {"last_build_ms",std::to_string(lastBuild)}});
    }

    void RuntimeRenderPath::PreRender()
    {
        if (!SceneReadyForRender()) return;
        // The player/vehicle camera is sampled after the scene's physics step.
        // Add presentation shake only now, after aiming/gameplay has finished,
        // and before visibility and render constants consume the final camera.
        RestoreHurtCamera();
        if(!paused_&&camera&&(hurtShake_.x!=0||hurtShake_.y!=0)){
            hurtCameraPose_=camera->InvView;auto pose=camera->GetInvView();
            pose.r[3]+=XMVector3TransformNormal(XMVectorSet(hurtShake_.x,hurtShake_.y,0,0),pose);
            camera->TransformCamera(pose);camera->UpdateCamera();hurtCameraApplied_=true;
        }
        riverUnderwater_.Update(*this);
        auto riverBindings=riverFlow_.Bind();
        wi::RenderPath3D::PreRender();
    }

    void RuntimeRenderPath::Compose(
        const wi::graphics::CommandList cmd) const
    {
        RenderPath3D::Compose(cmd);
        const float width = std::max(1.0f, GetLogicalWidth());
        const float height = std::max(1.0f, GetLogicalHeight());
        if (!paused_ && projectileAim_ && !bastionAim_ && !bastionBarrel_) {
            wi::font::Params aim(width*0.5f,height*0.5f,18,
                wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,
                wi::Color(245,245,245,220),wi::Color(0,0,0,160));
            wi::font::Draw("+",aim,cmd);
        }
        if (!paused_ && !zoneMessage_.empty()) {
            wi::font::Params text(width*.5f,height*.18f,24,wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,
                wi::Color(255,255,255,255),wi::Color(0,0,0,220));
            wi::font::Draw(zoneMessage_,text,cmd);
        }
        if (!paused_ && !inventoryVisible_) {
            const auto marker = [&](const std::optional<XMFLOAT2>& p, const char* glyph, wi::Color color, int size) {
                if (!p) return;
                wi::font::Params style(p->x * width, p->y * height, size, wi::font::WIFALIGN_CENTER,
                    wi::font::WIFALIGN_CENTER, color, wi::Color(0, 0, 0, 190));
                wi::font::Draw(glyph, style, cmd);
            };
            marker(bastionAim_, "+", wi::Color(245, 245, 245, 235), 18);
            marker(bastionBarrel_, "o", wi::Color(255, 187, 76, 255), 24);
        }
        if (!paused_ && hitConfirmSeconds_ > 0) {
            wi::font::Params confirm(width*0.5f,height*0.5f,24,
                wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,
                wi::Color(255,245,245,255),wi::Color(0,0,0,200));
            wi::font::Draw("x",confirm,cmd);
        }
        for (const auto& contact : projectileContacts_) {
            wi::font::Params marker(contact.x,contact.y,24,
                wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,
                wi::Color(255,105,25,255),wi::Color(0,0,0,200));
            wi::font::Draw("x",marker,cmd);
        }
        if(!paused_ && !meleePrompt_.empty()) {
            wi::font::Params hint(width*0.5f,height*0.55f,18,
                wi::font::WIFALIGN_CENTER,wi::font::WIFALIGN_CENTER,
                wi::Color(245,245,245,255),wi::Color(0,0,0,180));
            wi::font::Draw(meleePrompt_,hint,cmd);
        }
        if (!paused_)
        {
            // G4-A temporary retained inventory presentation over the normal
            // game scene. Gameplay stays in InventoryService and can also
            // be driven by creator-authored Screen/UI Designer assets.
            if (!inventoryView_.panels.empty())
            {
                if (!inventoryVisible_)
                {
                    wi::font::Params hint(width-22.0f,42.0f,14,
                        wi::font::WIFALIGN_RIGHT,wi::font::WIFALIGN_CENTER,
                        wi::Color(202,214,225,220),wi::Color(0,0,0,175));
                    wi::font::Draw("I  INVENTORY",hint,cmd);
                }
                else
                {
                    const float outerWidth=std::min(952.0f,std::max(320.0f,width-36.0f));
                    const float originX=(width-outerWidth)*0.5f;
                    const float top=std::max(32.0f,(height-534.0f)*0.5f);
                    const float panelHeight=std::min(526.0f,height-76.0f);
                    auto rectangle=[&](float x,float y,float w,float h,wi::Color fill)
                    {
                        wi::image::Params p(x,y,w,h,fill);
                        p.blendFlag=wi::enums::BLENDMODE_ALPHA;
                        wi::image::Draw(nullptr,p,cmd);
                    };
                    auto type=[&](const std::string& content,float x,float y,
                                 int size,wi::Color color)
                    {
                        wi::font::Params p(x,y,size,
                            wi::font::WIFALIGN_LEFT,wi::font::WIFALIGN_CENTER,
                            color,wi::Color(0,0,0,165));
                        wi::font::Draw(content,p,cmd);
                    };
                    rectangle(originX,top,outerWidth,panelHeight,wi::Color(9,14,22,236));
                    rectangle(originX,top,outerWidth,3,wi::Color(84,149,186,255));
                    type("INVENTORY",originX+22,top+34,24,wi::Color(238,246,255,255));
                    type("I  CLOSE",originX+outerWidth-112,top+34,13,
                        wi::Color(189,202,212,255));
                    const float gap=14.0f;
                    const float colW=(outerWidth-48.0f-gap)*0.5f;
                    for (std::size_t j=0;j<inventoryView_.panels.size()&&j<2;++j)
                    {
                        const auto& c=inventoryView_.panels[j];
                        const float x=originX+24.0f+static_cast<float>(j)*(colW+gap);
                        const float panelTop=top+68.0f;
                        rectangle(x,panelTop,colW,panelHeight-126.0f,
                            wi::Color(18,27,38,250));
                        rectangle(x,panelTop,colW,44,wi::Color(33,48,62,255));
                        type(c.title,x+14,panelTop+22,19,
                            wi::Color(237,245,252,255));
                        std::string slots=std::to_string(c.usedSlots);
                        if(c.maxSlots>0) slots+="/"+std::to_string(c.maxSlots);
                        slots+=" SLOTS";
                        type(slots,x+12,panelTop+66,13,
                            wi::Color(182,201,217,255));
                        const int count=static_cast<int>(std::min<std::size_t>(c.rows.size(),8));
                        for(int k=0;k<count;++k)
                        {
                            const auto& item=c.rows[static_cast<std::size_t>(k)];
                            const float rowY=panelTop+96.0f+static_cast<float>(k)*31.0f;
                            const bool selected=
                                inventorySelectedPanel_==static_cast<int>(j) &&
                                inventorySelectedRow_==k;
                            rectangle(x+8,rowY-12,colW-16,28,
                                selected?wi::Color(57,88,111,255):
                                (k%2)==0?wi::Color(33,46,60,255):
                                           wi::Color(26,38,51,255));
                            if (selected)
                                rectangle(x+8,rowY-12,3,28,
                                    wi::Color(126,204,240,255));
                            const auto name=item.itemName.size()>27?
                                item.itemName.substr(0,26)+"...":item.itemName;
                            type(name,x+20,rowY,14,wi::Color(238,241,246,255));
                            type("x"+std::to_string(item.quantity),
                                 x+colW-61,rowY,14,wi::Color(140,211,242,255));
                        }
                        if(c.rows.empty())
                            type("No items",x+20,panelTop+108,15,
                                wi::Color(156,177,190,255));
                        else if(c.truncated)
                            type("More items not shown",x+20,panelTop+366,12,
                                wi::Color(173,195,207,255));
                        std::ostringstream weightText;
                        weightText<<std::fixed<<std::setprecision(1)
                            <<"Weight: "<<c.usedWeight;
                        if(c.maxWeight>0) weightText<<" / "<<c.maxWeight;
                        const auto weight=weightText.str();
                        type(weight,x+14,panelTop+panelHeight-153,13,
                            wi::Color(188,205,218,255));
                    }
                    type(inventoryStatus_.empty()?
                             "UP/DOWN SELECT  TAB SWITCH  ENTER MOVE  E SCRIPT  I CLOSE":
                             inventoryStatus_,
                        originX+24,top+panelHeight-30,14,
                        wi::Color(188,207,224,255));
                }
            }
            // The inventory overview has its own keyboard-help footer.
            // Avoid drawing a second creator-script prompt over that footer.
            // Keep its text intact: closing the overview restores the original
            // in-world prompt on the next normal frame.
            if (!inventoryVisible_ && !interactionPrompt_.empty())
            {
                const float panelWidth = std::max(
                    1.0f,
                    std::min(560.0f, width - 32.0f));
                wi::image::Params panel(
                    width * 0.5f - panelWidth * 0.5f,
                    height - 104.0f,
                    panelWidth,
                    44.0f,
                    wi::Color(4, 8, 10, 210));
                panel.blendFlag = wi::enums::BLENDMODE_ALPHA;
                wi::image::Draw(nullptr, panel, cmd);

                wi::font::Params prompt(
                    width * 0.5f,
                    height - 82.0f,
                    16,
                    wi::font::WIFALIGN_CENTER,
                    wi::font::WIFALIGN_CENTER,
                    wi::Color(245, 245, 245, 255),
                    wi::Color::Transparent());
                prompt.bolden = 0.08f;
                wi::font::Draw(interactionPrompt_, prompt, cmd);
            }
            return;
        }

        if(!pauseOverlayVisible_ && !levelComplete_) return;
        wi::image::Params shade(0.0f, 0.0f, width, height,
            wi::Color(0, 0, 0, 145));
        shade.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, shade, cmd);

        wi::font::Params title(
            width * 0.5f,
            height * 0.5f - 22.0f,
            28,
            wi::font::WIFALIGN_CENTER,
            wi::font::WIFALIGN_CENTER,
            wi::Color(245, 245, 245, 255),
            wi::Color::Transparent());
        title.bolden = 0.12f;
        wi::font::Draw(levelComplete_ ? "LEVEL COMPLETE" : "PAUSED", title, cmd);

        wi::font::Params hint(
            width * 0.5f,
            height * 0.5f + 24.0f,
            14,
            wi::font::WIFALIGN_CENTER,
            wi::font::WIFALIGN_CENTER,
            wi::Color(220, 220, 220, 255),
            wi::Color::Transparent());
        wi::font::Draw(levelComplete_ ? "ENTER TO FINISH" : "ESC RESUME   //   R RESET", hint, cmd);
    }

    void RuntimeApplication::SetBootstrapResult(RuntimeBootstrapResult result)
    {
        initialBootstrapResult_ = result;
        startupResult_ = std::move(result);
    }

    void RuntimeApplication::SetSmokeOptions(
        const bool autoPlay,
        const bool exitOnComplete) noexcept
    {
        smokeAutoPlay_ = autoPlay;
        smokeExitOnComplete_ = exitOnComplete;
    }

    bool RuntimeApplication::ConfigureUiAccessibilityPreferences(
        std::string path,std::string& error)
    {
        RuntimeUiAccessibilityPreferences loaded;
        if(!RuntimeUiAccessibilityPreferences::Load(
            std::filesystem::u8path(path),loaded,error))return false;
        uiAccessibilityPath_=std::move(path);
        uiAccessibility_=loaded;
        screenPresenter_->SetReducedMotion(uiAccessibility_.reducedMotion);
        screenPresenter_->SetAccessibilitySettings(uiAccessibility_.presentation);
        if(hudSession_.IsLoaded())
            hudSession_.Presenter()->SetReducedMotion(uiAccessibility_.reducedMotion);
        error.clear();return true;
    }

    bool RuntimeApplication::ChangeUiAccessibility(const RuntimeUiAccessibilityPreferences& settings,std::string& error)
    {
        if(uiAccessibilityPath_.empty())
        {error="Player UI accessibility preferences are unavailable on this computer.";return false;}
        if(!settings.Save(std::filesystem::u8path(uiAccessibilityPath_),error))return false;
        uiAccessibility_=settings;
        screenPresenter_->SetReducedMotion(settings.reducedMotion);
        screenPresenter_->SetAccessibilitySettings(settings.presentation);
        if(hudSession_.IsLoaded())
        {
            hudSession_.Presenter()->SetReducedMotion(settings.reducedMotion);
            hudSession_.Presenter()->SetAccessibilitySettings(settings.presentation);
        }
        error.clear();return true;
    }

    bool RuntimeApplication::ChangeReducedMotion(bool enabled,std::string& error)
    {
        if(uiAccessibilityPath_.empty())
        {error="Player UI accessibility preferences are unavailable on this computer.";return false;}
        if(uiAccessibility_.reducedMotion==enabled){error.clear();return true;}
        auto updated=uiAccessibility_;
        updated.reducedMotion=enabled;
        return ChangeUiAccessibility(updated,error);
    }

    void RuntimeApplication::SetGraphicsRuntimeEvidence(
        std::string actualBackend,
        std::string capability)
    {
        startupResult_.graphicsBackend = actualBackend;
        startupResult_.graphicsCapability = capability;
        initialBootstrapResult_.graphicsBackend = std::move(actualBackend);
        initialBootstrapResult_.graphicsCapability = std::move(capability);
        ++evidenceRevision_;
    }

    bool RuntimeApplication::StartupFinished() const noexcept
    {
        return startupFinished_;
    }

    const RuntimeBootstrapResult& RuntimeApplication::StartupResult() const noexcept
    {
        return startupResult_;
    }

    bool RuntimeApplication::QuitRequested() const noexcept
    {
        return quitRequested_;
    }

    int RuntimeApplication::ExitCode() const noexcept
    {
        return exitCode_;
    }

    std::uint64_t RuntimeApplication::EvidenceRevision() const noexcept
    {
        return evidenceRevision_;
    }

    void RuntimeApplication::ShutdownForProcessExit() noexcept
    {
        propModels_.FinishPreparations();
        dialogue_.Close(renderer_);
        hudSession_.Reset(renderer_);locationOverlay_.Reset(renderer_);
        diagnosticService_.StopLocalEndpoint();
        StopCreatorScripts();
        playerEquipment_ = {};
        pendingProjectileShots_.clear();
        impactAudio_.StopVoices();
        heldFireball_.Reset(scenes_.GetScene());
        channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
        projectileVisuals_.Reset(scenes_.GetScene());
        projectiles_.Reset();
        burning_.Reset(scenes_.GetScene());
        ResetRuntimePlayerViewAnimations(
            scenes_.GetScene(), playerViewAnimation_);
        DespawnRuntimePlayerViewRig(scenes_.GetScene(), playerViewRig_);
        for(auto& slot:preparedWeapons_)
            for(auto entity:slot.entities)scenes_.GetScene().Entity_Remove(entity,false);
        weaponEffects_={};
        preparedWeapons_.clear();
        creatorScripts_.Shutdown();
        scriptSceneRevision_ = 0;
        reportedScriptDiagnostics_ = 0;
    }

    void RuntimeApplication::Initialize()
    {
        uiBindingCpuTiming_.Reset();
        scenes_.EnableCoarseTerrainPropModels(true);
        wi::Application::Initialize();
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
            "runtime", "runtime.initialized", "Runtime initialized");
        diagnosticService_.Identify("runtime");
        diagnosticService_.StartLocalEndpoint(38742);
        creatorScripts_.SetGameplayEventObserver([this](const bridge::GameplayEvent& event)
        { OnZoneScriptEvent(event); OnGovernedHudGameplayEvent(event); });

        // This is retained for existing engine-internal/unsafe Wicked Lua
        // integrations. Creator S3 scripts never borrow that global VM: their
        // RuntimeScriptRuntime owns a separate governed lua_State.
        if (!bridge::BindPhysicsLua(scenes_.GetScene()))
        {
            wi::backlog::post(
                "Renegade Runtime: renegade.physics could not bind to Wicked Lua after application initialization.",
                wi::backlog::LogLevel::Error);
        }

        infoDisplay.active = true;
        infoDisplay.watermark = false;
        infoDisplay.device_name = true;
        infoDisplay.resolution = true;
        infoDisplay.logical_size = true;
        infoDisplay.colorspace = true;
        infoDisplay.fpsinfo = true;

        std::string inputError;
        if (!LoadGameplayInput(inputError))
        {
            startupResult_.succeeded = false;
            startupResult_.code = RuntimeBootstrapCode::ProjectRejected;
            startupResult_.message =
                "Could not load project gameplay input map: " + inputError;
            startupFinished_ = true;
            ++evidenceRevision_;
            return;
        }

        if(!bridge::ReadScreenPerformanceBudget(startupResult_.project.rootPath,
            startupResult_.project.projectId,uiBudget_,uiBudgetDiagnostic_))
        {
            uiBudget_={};
            wi::backlog::post("UI performance settings unavailable; using advisory defaults: "+uiBudgetDiagnostic_,
                wi::backlog::LogLevel::Warning);
        }
        (void)uiBindingCpuTiming_.SetBudgetUs(uiBudget_.bindingCpuUs);
        if(!LoadGameplayAttributes(inputError))
        {
            startupResult_.succeeded=false;startupResult_.code=RuntimeBootstrapCode::ProjectRejected;
            startupResult_.message="Could not load gameplay attribute module: "+inputError;
            startupFinished_=true;++evidenceRevision_;return;
        }

        renderer_.BindScene(scenes_, startupResult_.project.rootPath);
        renderer_.init(canvas);

        // Governed Runtime actions must exist for BOTH boot shapes. A direct
        // StoryFlow/Level start may still host a clickable HUD or Screen; the
        // former startup-Screen-only registration silently made such actions
        // unknown in native Runtime.
        {
            std::string error;
            if (!ConfigureActions(error))
            {
                startupResult_.succeeded=false;
                startupResult_.code=RuntimeBootstrapCode::ScreenLoadFailed;
                startupResult_.message="Could not initialize Runtime actions: "+error;
                startupFinished_=true;
                ++evidenceRevision_;
                return;
            }
        }

        // LP03 compatibility path: an explicitly declared project startup
        // screen still appears before Story Flow. Gate 2 additionally allows
        // Story Flow itself to enter Screen destinations after play.
        if (!startupResult_.startupScreenPath.empty())
        {
            std::string error;
            if (!LoadStartupScreen(error))
            {
                startupResult_.succeeded = false;
                startupResult_.code = RuntimeBootstrapCode::ScreenLoadFailed;
                startupResult_.message =
                    "Could not load project Runtime screen: " + error;
                startupFinished_ = true;
                ++evidenceRevision_;
                return;
            }

            renderer_.Load();
            ActivatePath(&renderer_);
            startupResult_.succeeded = true;
            startupResult_.code = RuntimeBootstrapCode::Success;
            startupResult_.screenLoaded = true;
            startupResult_.screenWasLoaded = true;
            startupResult_.message =
                "Loaded project Runtime screen: " +
                startupResult_.startupScreenPath;
            startupFinished_ = true;
            ++evidenceRevision_;

            if (smokeAutoPlay_)
            {
                const auto* focused = screenController_->FocusedWidget();
                QueueAction(RuntimeActionRequest{
                    bridge::RuntimeScreenPlayAction,
                    focused == nullptr ? std::string{} : focused->id,
                    RuntimeInputSource::Test,
                    1,
                });
            }
            return;
        }

        if (!startupResult_.startupFlowPath.empty())
        {
            startupResult_ = LoadRuntimeProjectFlow(
                scenes_,
                flow_,
                std::move(startupResult_));
            flowStarted_ = startupResult_.succeeded;
        }
        else
        {
            startupResult_ =
                LoadRuntimeProjectScene(scenes_, std::move(startupResult_));
        }
        startupFinished_ = true;
        ++evidenceRevision_;
        if (!startupResult_.succeeded)
        {
            return;
        }

        if (flowStarted_)
        {
            const auto* current = flow_.CurrentNode();
            if (current != nullptr &&
                current->kind == bridge::FlowNodeKind::Screen)
            {
                std::string error;
                if (!LoadCurrentFlowScreen(error))
                {
                    startupResult_.succeeded = false;
                    startupResult_.code = RuntimeBootstrapCode::ScreenLoadFailed;
                    startupResult_.message =
                        "Could not load Story Flow Runtime screen: " + error;
                    ++evidenceRevision_;
                    return;
                }
            }
        }

        // Gate 10 Flow-native standalone smoke: unlike the retained LP03
        // compatibility path above, a modern project has no project-level
        // startup Screen whose Play action can drive smoke completion. The
        // build supplies the exact authored Story Flow outcomes on the command
        // line, so once bootstrap has consumed them the terminal Flow state is
        // already authoritative evidence. Record PASS/FAIL here and exit
        // instead of waiting for a legacy Play action that will never arrive.
        if (smokeAutoPlay_ && flowStarted_)
        {
            const bool complete =
                startupResult_.flowTerminalAction ==
                    bridge::FlowTerminalAction::CompleteGame;
            startupResult_.smokeStatus = complete ? "PASS" : "FAIL";
            startupResult_.smokeQuitReason = complete
                ? "smoke_complete"
                : "flow_not_complete";
            exitCode_ = complete
                ? 0
                : static_cast<int>(RuntimeBootstrapCode::FlowExecutionFailed);
            if (smokeExitOnComplete_)
                quitRequested_ = true;
            ++evidenceRevision_;
        }

        renderer_.Load();
        ActivatePath(&renderer_);
    }

    void RuntimeApplication::Update(const float dt)
    {
        if (pendingLevelLoad_) { UpdateLoadingScreen(dt); return; }
        if (directLevelWon_ && wi::input::Press(wi::input::KEYBOARD_BUTTON_ENTER))
            quitRequested_ = true;
        renderer_.RestoreHurtCamera();
        SyncPlayerForScene();
        static RuntimeVehicleTrial vehicleTrial;
        vehicleTrial.RestoreCockpitProjection(renderer_.camera);
        vehicleTrial.Sync(scenes_.GetScene(), scenes_.Revision());
        {
            const auto* camera = renderer_.camera ? &renderer_.camera->Eye : nullptr;
            const auto player = player_.IsSpawned() ? player_.entity : wi::ecs::INVALID_ENTITY;
            const auto origin = TerrainPropViewOrigin(scenes_.GetScene(), vehicleTrial.current, player, camera);
            if (origin) {
                const auto& position = *origin;
                static const bool experimentalCellThinning = std::getenv("RENEGADE_P4_CELL_RESIDENCY") != nullptr;
                if (experimentalCellThinning)
                    propVisuals_.Update(scenes_.GetScene(), scenes_.Revision(), position);
                propModels_.Update(scenes_.GetScene(),scenes_.Revision(),scenes_.TerrainPropCollisions().get(),
                    startupResult_.project.rootPath,startupResult_.project.projectId,position,camera,dt);
            }
        }
        TickTerrainPropCollisionProof();
        const auto collisionWorld=scenes_.TerrainPropCollisions();
        bool collisionReady=!collisionWorld||collisionWorld->Ready();
        SyncLevelHud();
        RefreshUiComposition();
        UpdateLiveDiagnostics();
        SyncAudioForScene();
        bridge::RefreshPrecipitationVisual(scenes_.GetScene());

        const bool typingInOtherUi=renderer_.GetGUI().IsTyping();
        const bool exchangeOpen=weaponExchange_.pickup!=wi::ecs::INVALID_ENTITY;
        if (exchangeOpen && !paused_ && !typingInOtherUi && !uiComposition_.Resolve().gameplayInputBlocked)
            UpdateWeaponExchange();
        const bool gameplayInputAllowed =
            !exchangeOpen && !worldMapOpen_ && !uiComposition_.Resolve().gameplayInputBlocked && !typingInOtherUi && !dialogue_.Active() && collisionReady;
        const bool gameplayFrame = !scenes_.CurrentPath().empty();
        // G13E14 one-level verification uses the exact regular controller and
        // Jolt/scene movement path; synthetic input is gated to the developer
        // benchmark environment, never active for real players.
        const char* g13e14Trace=std::getenv("RENEGADE_G13E14_PLAYER_TRACE");
        static std::uint64_t g13e14Frame=0;
        if (!gameplayFrame) footsteps_.Suspend();
        if(g13e14Trace && gameplayFrame) ++g13e14Frame;
        bridge::WorldPickupFrame pickupFrame;
        // The inventory Screen owns input while open, even if ordinary
        // gameplay input is suppressed by UI composition. Its E/Interact
        // signal belongs exclusively to inventory slot activation; world
        // pickup and creator script interaction are gated below.
        const bool inventoryInteractionAllowed = InventoryInteractHasFocus(
            gameplayFrame,inventoryOverlayOpen_,
            inventoryScreenPresenter_->IsLoaded(),paused_,typingInOtherUi);
        if(worldMapOpen_&&worldMapCloseRequested_){std::string error;SetWorldMapOpen(false,error);}
        if (gameplayFrame)
        {
            const auto mapInput=bridge::CaptureGameplayInput(inputMap_,dt);
            if(!typingInOtherUi&&((worldMapOpen_&&(mapInput.mapPressed||mapInput.pausePressed))||
                (!worldMapOpen_&&!inventoryOverlayOpen_&&gameplayInputAllowed&&!paused_&&mapInput.mapPressed))){
                std::string error;if(!SetWorldMapOpen(!worldMapOpen_,error))wi::backlog::post("World map: "+error,wi::backlog::LogLevel::Warning);
            }
            // Feed current input into the one authoritative Player before
            // Wicked advances physics. The View Rig is parented to that Player,
            // so the normal physics -> hierarchy -> object update carries the
            // first-person presentation to the same post-physics position.
            gameplayInput_ = (!worldMapOpen_&&(gameplayInputAllowed || inventoryInteractionAllowed))
                ? bridge::CaptureGameplayInput(inputMap_, dt) : bridge::GameplayInputFrame{};
            CheckInventoryWeaponOwnership();
            if(gameplayInputAllowed && !paused_ && !inventoryOverlayOpen_)
                for(size_t i=0;i<numberedWeapons_.size();++i)if(wi::input::Press(static_cast<wi::input::BUTTON>('1'+i)))SelectNumberedWeapon(i);
            dialogue_.SetAccessibilitySettings(uiAccessibility_.presentation);
            dialogue_.SetItemQuery([this](const std::string& item,int count){
                const auto* inventory=inventorySession_.Inventory();
                const auto* container=inventory?inventory->FindContainer("player"):nullptr;
                if(!container)return false;std::uint64_t total=0;
                for(const auto& stack:container->stacks)if(stack.definitionId==item)total+=stack.quantity;
                return total>=static_cast<std::uint64_t>(count);
            });
            dialogue_.SetEventSink([this](const std::vector<bridge::DialogueAction>& batch,std::string& error){
                if(batch.size()!=1){error="Use one gameplay event per outcome for atomic dispatch.";return false;}
                bridge::GameplayEvent event;event.name="dialogue.action";
                event.payload=batch[0].key+":"+std::to_string(batch[0].value);
                return creatorScripts_.EnqueueGameplayEvent(std::move(event),error);
            });
            dialogue_.SetInteractBinding(inputMap_.bindings[static_cast<std::size_t>(bridge::GameplayAction::Interact)]);
            if(dialogue_.Update(scenes_.GetScene(),scenes_.Revision(),startupResult_.project.rootPath,
                    startupResult_.project.projectId,renderer_,player_.entity,gameplayInput_,
                    !paused_&&!typingInOtherUi&&!inventoryOverlayOpen_&&
                    !uiComposition_.Resolve().gameplayInputBlocked))gameplayInput_={};
            if (inventoryOverlayOpen_) {
                // G5G modal focus: inventory navigation and E must not
                // also move/aim/fire/interact with the world Player.
                // Esc/Pause remains available.
                gameplayInput_ = GateWorldInputForInventory(
                    gameplayInput_,inventoryOverlayOpen_);
                // Esc closes only the transient item menu first. A second
                // Esc can still open the normal pause menu.
                if(gameplayInput_.pausePressed &&
                   !inventoryContext_.sourceInstanceId.empty()) {
                    CloseInventoryContextMenu();
                    gameplayInput_.pausePressed=false;
                }
            }
            // Dedicated disposable health-potion QA: H applies native combat
            // damage, never synthetic UI-only health. Prevent lethal damage
            // so the player can always test subsequent potion healing.
            // Opt-in through --renegade-inventory-health-proof ONLY.
            if(inventoryHealthTestMode_ && gameplayInputAllowed && !paused_ &&
               !inventoryOverlayOpen_ && player_.IsSpawned() &&
               !combatState_.playerDead &&
               wi::input::Press(static_cast<wi::input::BUTTON>('H'))) {
                const float damage=std::min(25.0f,
                    std::max(0.0f,combatState_.playerHealth-1.0f));
                bool died=false;
                if(damage>0.0f && ApplyCombatDamage(scenes_.GetScene(),
                        combatState_,RuntimePlayerKnowledgeId,damage,died))
                    wi::backlog::post("G5 HEALTH TEST: damage="+
                        std::to_string(damage)+" HP="+
                        std::to_string(combatState_.playerHealth));
            }
            const auto& gameplayInput = gameplayInput_;
            creatorScripts_.SetGameplayState(&player_, &gameplayInput_);
            if (gameplayInput.pausePressed)
            {
                const auto* current=flowStarted_?flow_.CurrentNode():nullptr;
                bool authoredPause=false;
                if(current&&current->kind==bridge::FlowNodeKind::Level)
                    for(const auto& route:flow_.Document().routes)
                        authoredPause=authoredPause||(route.sourceNodeId==current->id&&route.outcome=="ui.pause");
                if(authoredPause)pendingActions_.push_back({"ui.pause",{},RuntimeInputSource::Gameplay,
                    startupResult_.lastActionSequence+1});
                else SetPaused(!paused_); // Retain legacy projects' manual pause.
            }

            if (gameplayInput.resetPressed)
            {
                std::string error;
                if (!ResetPlaySession(error))
                {
                    wi::backlog::post(
                        "Renegade Runtime: play-session reset failed: " + error,
                        wi::backlog::LogLevel::Error);
                }
            }

            if (gameplayFrame)
            {
                SyncPlayerForScene();
                vehicleTrial.Sync(scenes_.GetScene(), scenes_.Revision());
                vehicleTrial.Tick(scenes_.GetScene(), player_, gameplayInput_,
                    gameplayInputAllowed && !paused_ && !inventoryOverlayOpen_ && !combatState_.playerDead, dt);
                const auto inspected = vehicleTrial.Active() ? vehicleTrial.current : vehicleTrial.nearby;
                const auto* chassis = scenes_.GetScene().transforms.GetComponent(inspected);
                const auto position = chassis ? chassis->GetPosition() : XMFLOAT3{};
                diagnosticService_.Observe("vehicle", {
                    {"occupied", vehicleTrial.Active()}, {"nearby", vehicleTrial.nearby != wi::ecs::INVALID_ENTITY},
                    {"seats", static_cast<std::uint64_t>(vehicleTrial.seats.size())}, {"prompt", vehicleTrial.prompt},
                    {"position_x", std::to_string(position.x)}, {"position_y", std::to_string(position.y)},
                    {"position_z", std::to_string(position.z)}}, "RuntimeVehiclePrototype.h");
                if (!player_.IsSpawned() || vehicleTrial.Active()) footsteps_.Suspend();
                if (player_.IsSpawned() && !vehicleTrial.Active())
                {
                    if (!paused_)
                    {
                        auto playerInput=collisionReady?gameplayInput.player:bridge::PlayerInputFrame{};
                        if (proofWalkForward_ && collisionReady) {
                            playerInput.moveForward = 1; playerInput.moveRight = 0;
                            playerInput.lookYaw = playerInput.lookPitch = 0;
                            playerInput.sprintDown = true;
                        }
                        if(g13e14Trace){
                            const auto phase=g13e14Frame%960;
                            playerInput.moveForward=phase<320?0.75f:(phase<640?-0.65f:0.25f);
                            playerInput.moveRight=phase<320?0.20f:(phase<640?0.35f:-0.40f);
                            playerInput.lookYaw=0.0f;
                            playerInput.lookPitch=0.0f;
                            playerInput.sprintDown=false;
                        }
                        if(playerViewAnimation_.handLayers.directional && gameplayInput.fireDown)
                            playerInput.lookYaw=playerInput.lookPitch=0;
                        (void)bridge::UpdateRuntimePlayer(
                            scenes_.GetScene(),
                            player_,
                            playerInput,
                            playerSettings_);
                    }
                    (void)PoseRuntimePlayerViewRig(
                        scenes_.GetScene(),
                        playerViewRig_,
                        player_.yaw,
                        player_.pitch);
                    UpdateRuntimePlayerViewRigPresentation(
                        scenes_.GetScene(),
                        playerViewRig_,
                        gameplayInput.player,
                        (paused_||!collisionReady) ? 0.0f : dt);
                    auto* body = scenes_.GetScene().rigidbodies.GetComponent(player_.entity);
                    const bool grounded = body == nullptr || wi::physics::IsCharacterGroundSupported(*body);
                    XMFLOAT3 footstepPosition{};
                    if (gameplayInputAllowed && !paused_ && !inventoryOverlayOpen_ && !combatState_.playerDead &&
                        bridge::GetPhysicsPosition(scenes_.GetScene(), player_.entity, footstepPosition)) {
                        const auto& movement = gameplayInput.player;
                        const bool moving = proofWalkForward_ || g13e14Trace ||
                            movement.moveForward != 0.f || movement.moveRight != 0.f;
                        footsteps_.Update(scenes_.GetScene(), player_.entity,
                            std::filesystem::u8path(startupResult_.project.rootPath), footstepPosition, moving,
                            (proofWalkForward_ || movement.sprintDown), movement.jumpPressed, playerSettings_.walkSpeed, dt);
                    } else footsteps_.Suspend();
                    auto triggerInput=gameplayInput;
                    if(activeWeaponSlot_<preparedWeapons_.size())triggerInput.firePressed=RuntimeWeaponEffects::Trigger(
                        gameplayInput.firePressed,gameplayInput.fireDown,preparedWeapons_[activeWeaponSlot_].shotProfile,playerViewAnimation_.loadedShells);
                    // A sight pose may be a long idle loop. The trigger can interrupt sight entry.
                    if(!paused_ && collisionReady)
                        InterruptSightEntryForShot(playerViewAnimation_,triggerInput.aimDown,
                            triggerInput.firePressed || playerEquipment_.WantsAlternateShot(triggerInput));
                    const bool presentationBusy = playerViewAnimation_.oneShotPlaying ||
                        (playerViewAnimation_.equipped && (playerViewAnimation_.jumpCycleActive ||
                            playerViewAnimation_.takeoffPending || playerViewAnimation_.landingPending ||
                            (playerViewAnimation_.groundKnown && playerViewAnimation_.wasGrounded != grounded)));
                    const auto& melee=playerViewAnimation_.handLayers;
                    const auto* strike=scenes_.GetScene().animations.GetComponent(melee.right);
                    const bool chainWindow=melee.directional && melee.attacking && strike &&
                        strike->end-strike->start-melee.rightTime<=melee.chainWindowSeconds;
                    const auto equipmentInput =
                        playerEquipment_.RouteStaged(triggerInput, playerViewAnimation_.equipped,
                            presentationBusy, (paused_||!collisionReady) ? 0.0f : dt, playerViewAnimation_.aiming,
                            !playerViewAnimation_.clips[PlayerViewActionIndex(PlayerViewAction::Charge)].empty() &&
                            !playerViewAnimation_.clips[PlayerViewActionIndex(PlayerViewAction::Release)].empty(),
                            playerViewAnimation_.handLayers.enabled &&
                            !playerEquipment_.offHand.equipment.assetId.empty() &&
                            playerEquipment_.offHand.equipment.presentationAssetId == playerViewRig_.viewModelAssetId,
                            melee.directional, chainWindow, melee.direction, melee.fullChargeSeconds, melee.queuedReleaseSeconds,
                            playerViewAnimation_.loadedShells < playerViewAnimation_.firearm.capacity);
                    if(playerEquipment_.chainedChargeStarted) {
                        auto& hand=playerViewAnimation_.handLayers;
                        hand.direction=playerEquipment_.chainedDirection;
                        hand.chargePhase=1;hand.chargeSeconds=std::max(0.0f,playerEquipment_.chainedSeconds-(playerEquipment_.chargePresentation?dt:0.0f));
                        hand.rightTime=0;hand.gestureX=hand.gestureY=0;
                    }
                    if(!paused_ && playerEquipment_.chainedReleasedCharge)
                        playerViewAnimation_.handLayers.chargeSeconds=std::max(0.0f,playerEquipment_.chainedSeconds-(playerEquipment_.chargePresentation?dt:0.0f));
                    // Natural Lightning is an instant placed AoE, not a sustained
                    // channel: after the storm starts, complete casting/recovery
                    // without waiting for physical LMB release.
                    const bool naturalStormEquipped=playerEquipment_.StormBinding() &&
                        playerEquipment_.primary.equipment.name=="Lightning Storm - Natural Playground";
                    const auto stormAnimation=ResolveStormOneShotAnimation(
                        naturalStormEquipped,lightningStormCastLatch_,playerViewAnimation_.spellPhase,
                        playerEquipment_.chargePresentation,playerEquipment_.releasePresentation);
                    UpdateRuntimePlayerViewAnimations(
                        scenes_.GetScene(),
                        playerViewAnimation_,
                        playerViewRig_.action,
                        (paused_||!collisionReady) ? 0.0f : dt,
                        !paused_ && equipmentInput.firePressed,
                        !paused_ && equipmentInput.reloadPressed,
                        playerViewAnimation_.meleeWeapon ? gameplayInput.aimDown : equipmentInput.aimDown,
                        !paused_ && equipmentInput.toggleEquipmentPressed,
                        grounded, stormAnimation.chargeHeld, stormAnimation.releasePressed,
                        playerEquipment_.offHandBlockPresentation, gameplayInput.player.lookYaw, gameplayInput.player.lookPitch, equipmentInput.cancelEquipmentPressed,
                        &playerEquipment_.reloadStageRequest, !paused_ && gameplayInput.fireDown,
                        !paused_ && playerEquipment_.authored && equipmentInput.firePressed && equipmentInput.altFirePressed);
                    // Re-arm only on a real mouse-up edge, after the native
                    // animation has consumed this frame's input.
                    if(!paused_ && !gameplayInput.fireDown && naturalStormEquipped)
                        lightningStormCastLatch_=false;
                    if(!paused_ && collisionReady && activeWeaponSlot_<preparedWeapons_.size())
                        weaponEffects_.AnimationFrame(scenes_.GetScene(),preparedWeapons_[activeWeaponSlot_].shotProfile,
                            playerViewAnimation_.activeClip,playerViewAnimation_.shotAccepted || playerViewAnimation_.meleeStarted || playerViewAnimation_.reloadStageAccepted);
                    const auto firstLaunch=playerEquipment_.scheduledProjectiles.size();
                    if(!paused_)playerEquipment_.AfterNativePresentation(playerViewAnimation_);
                    for (auto& request : playerEquipment_.TakeProjectileRequests()) {
                        // Native firearm acceptance includes ammunition, cooldown,
                        // equipped state and successfully resolved paired clips.
                        const bool firearmShot = request.action == bridge::EquipmentAction::PrimaryUse ||
                            request.action == bridge::EquipmentAction::AlternateUse;
                        const bool accepted = firearmShot
                            ? playerViewAnimation_.shotAccepted
                            : request.action == bridge::EquipmentAction::Release &&
                              (playerViewAnimation_.spellReleaseAccepted || (playerViewAnimation_.pairedAssembly && playerViewAnimation_.oneShotPlaying)) &&
                              playerViewAnimation_.activeAction == PlayerViewAction::Release;
                        if (!paused_ && accepted)
                            playerEquipment_.ScheduleProjectile(std::move(request),playerViewAnimation_.activeClip);
                    }
                    if(!paused_ && playerViewAnimation_.shotAccepted && activeWeaponSlot_<preparedWeapons_.size()){
                        // Use the resolved launches for this shot. The scheduler already
                        // selected the correct trigger, alternate barrel or barrel pair.
                        const auto& launches=playerEquipment_.scheduledProjectiles;
                        weaponEffects_.Shot(preparedWeapons_[activeWeaponSlot_].shotProfile,
                            playerViewAnimation_.activeAction==PlayerViewAction::AimAttack,
                            [&](const std::string& point){
                                if(launches.size()==firstLaunch)return true;
                                for(size_t i=firstLaunch;i<launches.size();++i)
                                    if(launches[i].request.launchSocketName==point)return true;
                                return false;
                            });
                    }
                    if(playerEquipment_.releasePresentation)playerEquipment_.chainedReleasedCharge=false;
                    const auto& hand=playerViewAnimation_.handLayers;
                    const char* directions[]={"LEFT","RIGHT","DOWN","STAB"};
                    renderer_.SetMeleePrompt(hand.directional?
                        std::string(directions[hand.direction])+"  "+(playerEquipment_.queuedStrike.pending?
                            std::string("NEXT ")+directions[playerEquipment_.queuedStrike.direction]+" "+
                                (playerEquipment_.queuedStrike.released?"QUEUED":"CHARGING"):
                            hand.chargePhase?
                            "CHARGE "+std::to_string(static_cast<int>(hand.chargeSeconds/hand.fullChargeSeconds*100))+"%":
                            hand.attacking?(playerEquipment_.chainInputWindow?"STRIKE; PREPARE NEXT":"STRIKE"):"HOLD LMB + MOVE; RELEASE TO STRIKE"):"");
                }
            }
        }

        // Transient visual creation/removal must precede Wicked's GPU instance
        // upload. Erasing a sheet afterwards can move a droplet into its CPU slot
        // while the GPU still holds the sheet's metre-scale transform.
        // Sample the current completed scene for aiming, then refresh the camera
        // again after physics below for the rendered view.
        const bool keepFiringSound=gameplayFrame && !paused_ && collisionReady && gameplayInputAllowed &&
            !inventoryOverlayOpen_ && gameplayInput_.fireDown && playerViewAnimation_.equipped &&
            (playerViewAnimation_.shotAccepted || playerViewAnimation_.loadedShells>0) &&
            playerViewAnimation_.activeAction!=PlayerViewAction::FireStop &&
            playerViewAnimation_.activeAction!=PlayerViewAction::Reload &&
            playerViewAnimation_.activeAction!=PlayerViewAction::ReloadPartial &&
            activeWeaponSlot_<preparedWeapons_.size();
        weaponEffects_.KeepFiringSound(keepFiringSound?&preparedWeapons_[activeWeaponSlot_].shotProfile:nullptr);
        if (gameplayFrame)
        {
            if (player_.IsSpawned() && renderer_.camera != nullptr && !vehicleTrial.Active())
                bridge::ApplyRuntimePlayerCamera(scenes_.GetScene(), player_,
                    *renderer_.camera, playerSettings_);
            const CombatEventEmitter burnEvents=[this](bridge::GameplayEvent event,std::string& error) {
                diagnosticService_.Record(bridge::DiagnosticSeverity::Info,"runtime.combat",event.name,event.payload);
                return creatorScripts_.EnqueueGameplayEvent(std::move(event),error);
            };
            weaponEffects_.Update(scenes_.GetScene(),(paused_||!collisionReady)?0.f:dt);
            burning_.Update(scenes_.GetScene(),characterAiState_,characterPerceptionState_,combatState_,(paused_||!collisionReady)?0.f:dt,burnEvents);
            if (!paused_ && collisionReady && vehicleTrial.bastionShot)
            {
                const auto& shot = *vehicleTrial.bastionShot;
                auto asset = bridge::MakeProjectilePreset(bridge::ProjectilePreset::Bullet);
                asset.projectId = startupResult_.project.projectId;
                asset.assetId = RuntimeProjectileVisuals::BastionRoundId;
                asset.name = "Bastion range round";
                asset.gravityScale = 0.f;
                asset.lifetimeSeconds = 2.5f;
                bridge::ProjectileSource source;
                source.ownerSubjectId = RuntimePlayerKnowledgeId;
                source.sourceAssetId = asset.assetId;
                source.factionId = "Player";
                source.knownPosition = ProjectileBridgeVector(shot.origin);
                std::uint64_t shotId = 0;
                if (projectiles_.Launch(asset, source, shot.origin, shot.direction, shotId, shot.chassis))
                {
                    projectileVisuals_.SpawnBastionShot(scenes_.GetScene(), projectiles_, shotId, shot.origin, shot.direction);
                    projectiles_.lastLaunchSocket = "Barrel_Elevation";
                    diagnosticService_.Record(bridge::DiagnosticSeverity::Info, "runtime.projectile",
                        "bastion.round_launched", "projectile=" + std::to_string(shotId));
                }
                else
                    diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "runtime.projectile",
                        "bastion.launch_failed", projectiles_.lastError);
            }
            UpdatePlayerProjectiles((paused_||!collisionReady) ? 0.0f : dt);
        }

        // Wicked owns the actual Jolt step, hierarchy propagation and GPU
        // instance update. A paused session still refreshes the device while
        // advancing the active 3D path with zero simulation time.
        // Publish one coherent gameplay-boundary UI snapshot before native GUI
        // input. A button disabled/hidden by this snapshot cannot activate using
        // the previous frame's presentation state.
        UpdateGameplayAttributes(dt);
        if (gameplayFrame && !paused_ && collisionReady) {
            auto& scene=scenes_.GetScene();
            worldPickups_.UpdateWeaponDrops(scene);
            characterGibs_.Update(scene,dt,startupResult_.project.rootPath,startupResult_.project.projectId,
                startupResult_.packageRelativeLaunch ? startupResult_.packageRootPath : std::string{});
        }
        // G5 collection must remove scene meshes before Wicked's physics/GPU
        // upload. The player pose used here is the last completed frame.
        if (gameplayFrame && !paused_ && gameplayInputAllowed &&
            !inventoryOverlayOpen_ && player_.IsSpawned() &&
            inventoryUiGateway_ && inventorySession_.Enabled()) {
            if (const auto* transform=scenes_.GetScene().transforms.GetComponent(player_.entity)) {
                const auto playerPosition=transform->GetPosition();
                pickupFrame=worldPickups_.Update(scenes_.GetScene(),
                    playerPosition,gameplayInput_.interactPressed,
                    true,*inventoryUiGateway_,[this](const auto& candidate){return RequestWeaponExchange(candidate);});
                if (pickupFrame.collected) {
                    const auto* bag=inventorySession_.Inventory()->FindContainer("player");
                    if (bag && !bag->stacks.empty() && bag->stacks.back().definitionId==pickupFrame.collectedItem &&
                        pickupFrame.loadedRounds>=0)
                        inventoryWeaponAmmo_[bag->stacks.back().instanceId]=pickupFrame.loadedRounds;
                    CheckInventoryWeaponOwnership();
                    if (CurrentNumberedWeapon()==numberedWeapons_.size() && bag && !bag->stacks.empty()) {
                        const auto* stack=FindPlayerWeaponStack(bag->stacks.back().instanceId);
                        if (stack && stack->definitionId==pickupFrame.collectedItem) EquipInventoryWeapon(*stack);
                    }
                }
                if (!weaponExchange_.pickup) UpdateLootSources(pickupFrame,playerPosition);
                if (pickupFrame.consumedInteract)
                    gameplayInput_.interactPressed=false;
            }
        }
        const auto bindingStart=std::chrono::steady_clock::now();
        UpdateUiBindings();
        UpdateWorldNavigation(dt);
        UpdateHurtFeedback(dt);
        if(screenPresenter_->IsLoaded()||hudSession_.IsLoaded())
        {
            const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-bindingStart).count();
            uiBindingCpuTiming_.Observe(static_cast<std::uint64_t>(std::max<std::int64_t>(0,elapsed)));
        }
        RefreshUiComposition();
        // Creator Lua can spawn/delete effects and recreate particle counter
        // buffers. Run it before Wicked prepares visibility and GPU uploads.
        // Like pickup removal above, these are scene mutations for this frame.
        if (gameplayFrame)
        {
            SyncCreatorScriptsForScene();
            if (!paused_ && collisionReady && gameplayInputAllowed && !inventoryOverlayOpen_)
                UpdateZones(dt);
            if (!paused_&&collisionReady)
            {
                creatorScripts_.SetScriptedFlightFrame(vehicleTrial.scriptedFlight);
                creatorScripts_.Update(dt);
                creatorScripts_.SetScriptedFlightFrame({});
            }
        }
        renderer_.SetInterfaceDeltaTime(dt);
        // Recheck script-spawned/moved interests before Wicked's single step.
        // A saturated/pending collision set holds simulation at its completed pose.
        const auto activeCollision=scenes_.TerrainPropCollisions();
        collisionReady=!activeCollision||activeCollision->UpdateSceneInterests(
            paused_?0.f:std::clamp(dt,0.f,1.f));
        if(!collisionReady)
        {
            const auto diagnostic=activeCollision->Stats().diagnostic;
            if(diagnostic!=terrainCollisionDiagnostic_)
                wi::backlog::post("Terrain props: "+diagnostic,wi::backlog::LogLevel::Warning);
            terrainCollisionDiagnostic_=diagnostic;
        }
        else terrainCollisionDiagnostic_.clear();
        if (gameplayFrame && !paused_ && collisionReady)
        {
            auto& scene = scenes_.GetScene();
            std::vector<XMFLOAT3> blasts;
            bridge::StepDestructibles(scene, dt, &blasts);
            for (const auto& position : blasts)
                projectileVisuals_.PresentBlast(scene, position, 5.f, 1.55f, .20f, 18.f, "Explosive prop flash");
        }
        wi::Application::Update((paused_||!collisionReady) ? 0.0f : dt);
        // Current-pose marks must reach decal visibility/render upload after
        // native skinning, while transient entity mutation remains before it.
        if (gameplayFrame && g13e14Trace && player_.IsSpawned()) {
            // Post-native-physics, not a fabricated camera path: record actual
            // player transform/trajectory from the ordinary runtime controller.
            auto* transform=scenes_.GetScene().transforms.GetComponent(player_.entity);
            if(transform){
                const XMFLOAT3 pos=transform->GetPosition();
                static bool tracking=false;
                static XMFLOAT3 original{},previous{};
                static double distance=0;
                if(!tracking){
                    original=previous=pos;tracking=true;
                    std::ofstream out(g13e14Trace,std::ios::trunc);
                    out<<"frame,x,y,z,horizontal_distance_from_start_m,travelled_m\n";
                }
                const double dx=pos.x-previous.x,dz=pos.z-previous.z;
                distance+=std::sqrt(dx*dx+dz*dz);
                previous=pos;
                if(g13e14Frame%120==0){
                    const double fx=pos.x-original.x,fz=pos.z-original.z;
                    std::ofstream out(g13e14Trace,std::ios::app);
                    out<<g13e14Frame<<","<<pos.x<<","<<pos.y<<","<<pos.z<<","
                       <<std::sqrt(fx*fx+fz*fz)<<","<<distance<<"\n";
                }
            }
        }
        if (gameplayFrame) {
            heldFireball_.RefreshEmissionFrame(scenes_.GetScene(),renderer_.camera?&renderer_.camera->Eye:nullptr);
            renderer_.SetHeldFireballParticles(heldFireball_.particles);
            projectileVisuals_.RefreshImpactMarkPose(scenes_.GetScene());
            burning_.RefreshAppearance(scenes_.GetScene());
        }


        renderer_.SetBastionReticles({}, {});
        if (gameplayFrame)
        {
            if (player_.IsSpawned())
            {
                if (renderer_.camera != nullptr && !vehicleTrial.ApplyCamera(scenes_.GetScene(), *renderer_.camera))
                {
                    // Camera samples the same post-physics Player position that
                    // the parented View Rig inherited during Scene::Update.
                    bridge::ApplyRuntimePlayerCamera(
                        scenes_.GetScene(),
                        player_,
                        *renderer_.camera,
                        playerSettings_);
                }
                if (!paused_ && gameplayInputAllowed && !inventoryOverlayOpen_ && renderer_.camera)
                {
                    if (const auto* turret = vehicleTrial.ActiveTurret())
                    {
                        const auto vp = renderer_.camera->GetViewProjection();
                        const auto project = [&](XMVECTOR point) -> std::optional<XMFLOAT2> {
                            XMFLOAT4 clip;
                            XMStoreFloat4(&clip, XMVector4Transform(XMVectorSetW(point, 1), vp));
                            if (clip.w <= 0.f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w)
                                return {};
                            return XMFLOAT2(.5f + .5f * clip.x / clip.w, .5f - .5f * clip.y / clip.w);
                        };
                        const auto aim = XMLoadFloat3(&turret->aimPoint);
                        std::optional<XMFLOAT2> bore;
                        BastionTurretShot muzzle;
                        if (turret->Muzzle(scenes_.GetScene(), vehicleTrial.current, muzzle))
                        {
                            const auto position = XMLoadFloat3(&muzzle.origin);
                            const auto distance = std::max(1.f, XMVectorGetX(XMVector3Length(aim - position)));
                            bore = project(position + XMLoadFloat3(&muzzle.direction) * distance);
                        }
                        renderer_.SetBastionReticles(project(aim), bore);
                    }
                }
                wi::input::HidePointer(!paused_ &&
                    !dialogue_.Active() && !(inventoryOverlayOpen_ && inventoryScreenPresenter_->IsLoaded()));
            }
            else
            {
                wi::input::HidePointer(false);
            }

            // Collection already ran before Wicked's scene upload. Publish
            // its result after gameplay scripts have seen gated input.
            if (pickupFrame.collected ||
                pickupFrame.result!=bridge::InventoryResult::Success) {
                worldPickupFeedback_=pickupFrame.prompt;
                worldPickupFeedbackSeconds_=2.0f;
            }
            if (worldPickupFeedbackSeconds_>0.0f) {
                worldPickupFeedbackSeconds_=std::max(0.0f,worldPickupFeedbackSeconds_-dt);
                if (worldPickupFeedbackSeconds_==0.0f)
                    worldPickupFeedback_.clear();
            }
            if (weaponExchange_.pickup) renderer_.SetZoneMessage({});
            renderer_.SetInteractionPrompt(weaponExchange_.pickup?weaponExchange_.prompt:dialogue_.Active()?std::string{}:!dialogue_.Prompt().empty()?dialogue_.Prompt():!worldPickupFeedback_.empty()
                ? worldPickupFeedback_ : !vehicleTrial.prompt.empty() ? vehicleTrial.prompt : !pickupFrame.prompt.empty()
                    ? pickupFrame.prompt : creatorScripts_.CurrentPrompt());
            RefreshInventoryOverlay(true,
                gameplayInputAllowed || inventoryInteractionAllowed);
            ReportCreatorScriptDiagnostics();
        }
        else
        {
            impactAudio_.StopVoices();
            if (!projectiles_.simulation.Records().empty() || !projectiles_.markers.empty() ||
                !projectileVisuals_.roots.empty() || projectileVisuals_.EffectCount()>0) {
                impactAudio_.StopVoices();
                heldFireball_.Reset(scenes_.GetScene());
        channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
        projectileVisuals_.Reset(scenes_.GetScene());
                projectiles_.Reset();
        burning_.Reset(scenes_.GetScene());
            }
            channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
            pendingProjectileShots_.clear();
            playerEquipment_.scheduledProjectiles.clear();
            renderer_.SetProjectileAim(false);
            renderer_.SetProjectileContacts({});
            renderer_.ClearHitConfirmation();
            renderer_.SetInteractionPrompt({});
            RefreshInventoryOverlay(false,false);
            StopCreatorScripts();
            wi::input::HidePointer(false);

        }

        const auto inputComposition=uiComposition_.Resolve();
        if (screenPresenter_->IsLoaded())
            screenPresenter_->UpdateInput(renderer_, *screenController_,
                inputComposition.keyboardFocusOwner==uiComposition_.PrimaryIdentity(),dt);
        screenPresenter_->SetAccessibilitySettings(uiAccessibility_.presentation);
        if(hudSession_.IsLoaded())hudSession_.Presenter()->SetAccessibilitySettings(uiAccessibility_.presentation);
        if(hudSession_.IsLoaded() && uiComposition_.IsHudVisible())
        {
            hudSession_.Presenter()->SetReducedMotion(uiAccessibility_.reducedMotion);
            hudSession_.Presenter()->UpdateInput(renderer_,*hudSession_.Controller(),
                inputComposition.keyboardFocusOwner==uiComposition_.HudIdentity(),dt);
        }
        if (gameplayFrame && inventoryOverlayOpen_ &&
            inventoryScreenPresenter_->IsLoaded())
            // The inventory uses its own explicit, single-owner keyboard and
            // pointer dispatch, avoiding duplicate Enter/E and Button Clicks.
            // The presenter still performs layout and pointer focus.
            inventoryScreenPresenter_->UpdateInput(
                renderer_,*inventoryScreenController_,false,dt);
        ProcessHudActions();
        ProcessPendingActions();
        SyncLevelHud();
        RefreshUiComposition();
        // G5D native quick-save: only when gameplay owns the keyboard, never
        // while editing a Screen, dragging inventory or using a text field.
        if (!scenes_.CurrentPath().empty() && !paused_ &&
            !inventoryOverlayOpen_ && !renderer_.GetGUI().IsTyping() &&
            !uiComposition_.Resolve().gameplayInputBlocked) {
            const bool save=wi::input::Press(wi::input::KEYBOARD_BUTTON_F5);
            const bool load=wi::input::Press(wi::input::KEYBOARD_BUTTON_F9);
            if (save || load) {
                std::string saveError;
                const bool successful=save
                    ? SaveQuickGame(saveError):LoadQuickGame(saveError);
                const std::string status=successful
                    ? (save?"QUICK SAVE COMPLETE":"QUICK LOAD COMPLETE")
                    : (save?"QUICK SAVE FAILED: ":"QUICK LOAD FAILED: ")+saveError;
                wi::backlog::post("Renegade Runtime: "+status,successful
                    ? wi::backlog::LogLevel::Default
                    : wi::backlog::LogLevel::Warning);
                worldPickupFeedback_=status;
                worldPickupFeedbackSeconds_=successful?2.5f:4.0f;
            }
        }
        if (scenes_.CurrentPath().empty())
            StopCreatorScripts();
    }

    void RuntimeApplication::SyncLevelHud()
    {
        if(!startupResult_.succeeded)return;
        std::string error;
        const auto cancelExit=[&]()
        {
            if(hudSession_.IsLoaded()&&
                (hudExitRequested_||hudSession_.Presenter()->TransitionPhase()==bridge::ScreenTransitionPhase::Exiting||
                 hudSession_.Presenter()->TransitionPhase()==bridge::ScreenTransitionPhase::Exited))
            {
                // Empty/reduced-motion exits complete immediately, so recovery
                // cannot depend only on the asynchronous waiting flag.
                hudSession_.Presenter()->CancelExit();
                std::string ignored;(void)uiComposition_.CancelHudExit(ignored);
            }
            hudExitRequested_=false;
        };
        const auto* level=flowStarted_?flow_.CurrentNode():nullptr;
        if(flowStarted_&&(!level||level->kind!=bridge::FlowNodeKind::Level))
        {
            // A destination Screen may retain its Level HUD as a dormant
            // underlay. It must not inherit a half-finished context switch.
            cancelExit();pendingHudSwitch_.reset();return;
        }
        if(!flowStarted_&&startupResult_.startupScenePath.empty())return;
        const auto key=(level?level->id:std::string("legacy-scene"))+":"+std::to_string(scenes_.Revision());
        const bool changedLevel=key!=hudLevelKey_;
        if(changedLevel)
        {
            cancelExit();pendingHudSwitch_.reset();hudFailedRevision_.reset();hudTransitionError_.clear();
            std::optional<bridge::HudReference> project;
            if(!startupResult_.project.defaultHudId.empty())
                project=bridge::HudReference{startupResult_.project.defaultHudId,startupResult_.project.defaultHud};
            if(!hudSelection_.EnterLevel(++hudLevelSession_,project,level?level->levelHud:bridge::LevelHudSelection{},error))
            {wi::backlog::post("Renegade Runtime HUD selection: "+error,wi::backlog::LogLevel::Error);return;}
            if(!hudContextEvents_.Configure(level?level->hudContextRules:std::vector<bridge::HudContextEventRule>{},error))
            {wi::backlog::post("Renegade Runtime HUD event rules: "+error,wi::backlog::LogLevel::Error);return;}
            hudContextEvents_.BeginLevel(hudLevelSession_);hudLevelKey_=key;
        }
        const auto revision=hudSelection_.Revision();
        if(!changedLevel&&!pendingHudSwitch_&&hudAppliedSelectionRevision_==revision)return;
        if(!changedLevel&&hudFailedRevision_&&*hudFailedRevision_==revision)return;
        if(!pendingHudSwitch_||pendingHudSwitch_->revision!=revision)
        {
            // Resolve/parse at most once per selector revision, never once per
            // animation frame while waiting for the outgoing HUD to finish.
            std::map<bridge::StableId,bridge::ScreenDocument> documents;
            const auto selected=hudSelection_.Resolve([&](const bridge::HudReference& reference)
            {
                std::string path;bridge::ScreenDocument document;
                if(!bridge::ResolveRuntimeScreenDocumentPath(startupResult_.project.rootPath,startupResult_.project.projectId,
                    reference.documentId,reference.pathHint,path,error)||
                    !bridge::ReadScreenDocument(path,startupResult_.project.projectId,document,error)||
                    !document.enabledInGame||document.usage!=bridge::ScreenUsage::Hud)
                {
                    wi::backlog::post("Renegade Runtime HUD unavailable: "+reference.documentId+" // "+error,
                        wi::backlog::LogLevel::Warning);return false;
                }
                documents.emplace(reference.documentId,std::move(document));return true;
            });
            PendingHudSwitch pending;pending.revision=revision;
            if(selected)pending.destination=std::move(documents.at(selected->documentId));
            pendingHudSwitch_=std::move(pending);
        }
        auto& pending=*pendingHudSwitch_;
        if(!changedLevel&&pending.destination&&hudSession_.IsLoaded()&&
            hudSession_.Controller()->AuthoredDocument().envelope.documentId==pending.destination->envelope.documentId&&
            hudSession_.Controller()->AuthoredDocument().envelope.pathHint==pending.destination->envelope.pathHint)
        {
            // A context popped back before exit completed: retain instance,
            // focus and local values instead of replacing it with a duplicate.
            cancelExit();hudAppliedSelectionRevision_=revision;pendingHudSwitch_.reset();
            hudFailedRevision_.reset();hudTransitionError_.clear();RefreshUiComposition();return;
        }
        if(hudExitRequested_&&!uiComposition_.IsHudVisible())cancelExit();
        if(!changedLevel&&hudSession_.IsLoaded()&&uiComposition_.IsHudVisible()&&!hudExitRequested_)
        {
            if(!hudSession_.Presenter()->BeginExit(nullptr,error))
            {hudTransitionError_=error;hudFailedRevision_=revision;pendingHudSwitch_.reset();return;}
            if(!hudSession_.Presenter()->ExitComplete())
            {
                hudExitRequested_=true;(void)uiComposition_.BeginHudExit(error);
                RefreshUiComposition();return;
            }
        }
        if(hudExitRequested_&&!hudSession_.Presenter()->ExitComplete())return;
        if(!pending.destination)
        {
            hudSession_.Reset(renderer_);locationOverlay_.Reset(renderer_);uiComposition_.ClearHud();
            hudExitRequested_=false;hudAppliedSelectionRevision_=revision;pendingHudSwitch_.reset();
            hudFailedRevision_.reset();hudTransitionError_.clear();
            pendingHudActions_.clear();RefreshUiComposition();RefreshUiBindingSources();return;
        }
        const auto& document=*pending.destination;
        auto composition=uiComposition_;
        const bool focusable=std::any_of(document.widgets.begin(),document.widgets.end(),[](const auto& w)
            {return bridge::IsScreenInteractive(w.kind)&&w.visible&&w.enabled;});
        if(!composition.ReplaceHud(document,focusable,error)||
            !hudSession_.Load(document,startupResult_.project.rootPath,renderer_,
                [this](RuntimeActionRequest request)
                {pendingHudActions_.emplace_back(uiComposition_.HudIdentity(),std::move(request));},
                error,uiAccessibility_.reducedMotion,uiAccessibility_.presentation))
        {
            hudTransitionError_=error;cancelExit();hudFailedRevision_=revision;
            pendingHudSwitch_.reset();RefreshUiComposition();
            wi::backlog::post("Renegade Runtime HUD prepare failed: "+error,wi::backlog::LogLevel::Error);return;
        }
        const auto identity=document.envelope.documentId;
        uiComposition_=std::move(composition);pendingHudActions_.clear();
        hudExitRequested_=false;hudAppliedSelectionRevision_=revision;pendingHudSwitch_.reset();
        hudFailedRevision_.reset();hudTransitionError_.clear();
        RefreshUiComposition();RefreshUiBindingSources();
        wi::backlog::post("Renegade Runtime: HUD attached "+identity+" without replacing the Level.");
    }

    void RuntimeApplication::OnGovernedHudGameplayEvent(const bridge::GameplayEvent& event)
    {
        if(hudContextEvents_.RuleCount()==0||!hudSelection_.LevelSession())return;
        bool matched=false;std::string error;
        if(!hudContextEvents_.Handle(event,hudLevelSession_,hudSelection_,matched,error))
            diagnosticService_.Record(bridge::DiagnosticSeverity::Warning,
                "runtime.ui","hud.event.rejected",error);
        // Actual selection happens in SyncLevelHud() at the end of the same
        // gameplay frame, preserving scene, Flow and creator script lifetimes.
    }

    void RuntimeApplication::ProcessHudActions()
    {
        std::vector<std::pair<std::uint64_t,RuntimeActionRequest>> pending;pending.swap(pendingHudActions_);
        for(const auto& item:pending)
        {
            if(item.first!=uiComposition_.HudIdentity() || !uiComposition_.HudAcceptsInput())continue;
            // HUD commands use governed Runtime handlers; they are not outcomes
            // of whichever unrelated destination Screen happens to be open.
            RecordAction(actions_.Dispatch(item.second));
        }
    }

    void RuntimeApplication::RefreshUiBindingSources()
    {
        uiBindingSources_.clear();
        std::set<std::tuple<int,bridge::StableId,std::string>> seen;
        const auto add = [&](const bridge::ScreenBindingSource& source)
        {
            if (seen.emplace(static_cast<int>(source.scope),source.targetId,source.attributeId).second)
                uiBindingSources_.push_back(source);
        };
        const auto collect=[&](const RuntimeScreenController& controller)
        {
            for(const auto& widget:controller.AuthoredDocument().widgets)
                for(const auto& binding:widget.bindings)
                {add(binding.source);if(binding.operation==bridge::ScreenBindingOperation::Ratio)add(binding.denominator);}
        };
        if(screenPresenter_->IsLoaded())collect(*screenController_);
        if(hudSession_.IsLoaded() && uiComposition_.IsHudVisible())collect(*hudSession_.Controller());
        uiBindingDiagnostic_.clear();
    }

    bool RuntimeApplication::LoadGameplayAttributes(std::string& error)
    {
        const auto& project=startupResult_.project;
        if(project.attributeDocumentId.empty())
        {gameplayAttributes_.Clear();attributeDocument_.reset();attributeDiagnostic_.clear();error.clear();return true;}
        std::string path;bridge::GameplayAttributeDocument document;RuntimeGameplayAttributeWorld candidate;
        if(!bridge::ResolveGameplayAttributeDocumentPath(project.rootPath,project.projectId,project.attributeDocumentId,
            project.attributeDocument,path,error)||!bridge::ReadGameplayAttributeDocument(path,project.projectId,document,error)||
            !candidate.Configure(document,true,error))return false;
        gameplayAttributes_=std::move(candidate);attributeDocument_=std::move(document);attributeDiagnostic_.clear();
        error.clear();return true;
    }
    void RuntimeApplication::UpdateGameplayAttributes(float dt)
    {
        if(!attributeDocument_)return;
        const auto& scene=scenes_.GetScene();const auto generation=scenes_.CurrentPath().empty()?0:scenes_.Revision();
        std::vector<GameplayAttributeActorLifetime> actors;
        if(characterSceneRevision_==generation&&!characterSceneSyncFailed_)
            for(const auto& actor:characterAiState_.characters)
                if(scene.characters.Contains(actor.entity)&&scene.transforms.Contains(actor.entity))
                    actors.push_back({actor.stableEntityId,static_cast<std::uint64_t>(actor.entity)});
        std::uint64_t playerEntity=0;
        if(player_.IsSpawned()&&playerSceneRevision_==generation)
        {
            const auto* body=scene.rigidbodies.GetComponent(player_.entity);
            if(body&&body->IsCharacterPhysics()&&scene.transforms.Contains(player_.entity))
                playerEntity=static_cast<std::uint64_t>(player_.entity);
        }
        std::string error;
        if(!gameplayAttributes_.SyncActors(generation,playerEntity,actors,error)||
            !gameplayAttributes_.Tick(dt,paused_,error))
        {
            if(error!=attributeDiagnostic_)wi::backlog::post("Gameplay attribute module: "+error,wi::backlog::LogLevel::Warning);
            attributeDiagnostic_=error;return;
        }
        attributeDiagnostic_.clear();
    }

    void RuntimeApplication::UpdateWorldNavigation(float dt)
    {
        std::string error;
        auto& navigation=creatorScripts_.Navigation();
        std::set<bridge::StableId> activeNavigationViews;
        const auto collectNavigation=[&](const RuntimeScreenController& controller){for(const auto& w:controller.AuthoredDocument().widgets)if(w.navigation)activeNavigationViews.insert(w.id);};
        if(screenPresenter_->IsLoaded())collectNavigation(*screenController_);
        if(hudSession_.IsLoaded())collectNavigation(*hudSession_.Controller());
        if(worldMapOverlay_.IsLoaded())collectNavigation(*worldMapOverlay_.Controller());
        navigation.RetainAuthoredViews(activeNavigationViews);
        bridge::NavigationObserver navCamera,navPlayer;
        if(renderer_.camera)
        {
            const auto& eye=renderer_.camera->Eye;const auto& at=renderer_.camera->At;
            navCamera={true,{eye.x,eye.y,eye.z},float(std::atan2(at.x,at.z)*180/3.141592653589793)};
        }
        if(player_.IsSpawned())
            if(const auto* transform=scenes_.GetScene().transforms.GetComponent(player_.entity))
            {const auto p=transform->GetPosition();navPlayer={true,{p.x,p.y,p.z},float(player_.yaw*180/3.141592653589793)};}
        navigation.SetObservers(navCamera,navPlayer);
        auto& locations=creatorScripts_.Locations();
        for(const auto& [id,visit]:locations.All()){
            const auto key="location:"+id;const auto& l=visit.location;
            if(l.profile.showOnCompass&&(!l.profile.onlyAfterDiscovery||visit.discovered)){
                bridge::NavigationTarget target{key,l.name,l.profile.type,"",l.position,0,true};target.icon=l.profile.icon;
                navigation.PutTarget(std::move(target),error);
            }else if(navigation.Target(key))navigation.RemoveTarget(key,error);
        }
        std::vector<std::string> retiredLocations;
        for(const auto& target:navigation.Snapshot().targets)if(target.id.rfind("location:",0)==0&&!locations.Get(target.id.substr(9)))retiredLocations.push_back(target.id);
        for(const auto& id:retiredLocations)navigation.RemoveTarget(id,error);

        // Character records are already owned/indexed by the gameplay system.
        // Read transforms directly; no scene-wide discovery or marker entity scan.
        struct ActorMarker {const RuntimeCharacterRecord* actor;bridge::NavigationPoint position;float distance;};
        std::vector<ActorMarker> candidates;
        const bool wantEnemies=std::any_of(navigation.Snapshot().views.begin(),navigation.Snapshot().views.end(),[](const auto& item){
            const auto& w=item.second.widget;return w.visible&&w.navigation&&w.navigation->minimap&&w.navigation->minimap->showEnemies;});
        if(navPlayer.available&&wantEnemies)for(const auto& actor:characterAiState_.characters){
            const auto* body=scenes_.GetScene().characters.GetComponent(actor.entity);
            const auto* pose=scenes_.GetScene().transforms.GetComponent(actor.entity);
            const auto* combat=FindCharacterCombat(combatState_,actor.stableEntityId);
            if(!body||!pose||(combat&&combat->dead)||bridge::DefaultFactionRelationship("Player",actor.authoring.factionId)!=bridge::FactionRelationship::Hostile)continue;
            const auto p=pose->GetPosition();const float distance=std::hypot(p.x-navPlayer.position.x,p.z-navPlayer.position.z);
            if(std::isfinite(distance))candidates.push_back({&actor,{p.x,p.y,p.z},distance});
        }
        const size_t count=std::min<size_t>(128,candidates.size());
        std::partial_sort(candidates.begin(),candidates.begin()+count,candidates.end(),[](const auto& a,const auto& b){
            if(a.distance!=b.distance)return a.distance<b.distance;return a.actor->stableEntityId<b.actor->stableEntityId;});
        std::set<std::string> activeActors;
        for(size_t i=0;i<count;++i){const auto& actor=*candidates[i].actor;const auto key="actor:"+actor.stableEntityId;
            const auto* name=scenes_.GetScene().names.GetComponent(actor.entity);
            bridge::NavigationTarget t{key,name?name->name.substr(0,160):"Enemy","enemy","",candidates[i].position,5,true};t.minimapOnly=true;
            if(navigation.PutTarget(std::move(t),error))activeActors.insert(key);
        }
        for(const auto& old:actorNavigationTargets_)if(!activeActors.count(old)&&navigation.Target(old))navigation.RemoveTarget(old,error);
        actorNavigationTargets_=std::move(activeActors);
        creatorScripts_.ResolveNavigationEntities();
        const auto apply=[&](RuntimeScreenController& controller,RuntimeScreenPresenter& presenter)
        {
            presenter.SetMinimapTextureProvider([this](const bridge::StableId& id){return minimapCameras_.Texture(scenes_.GetScene(),id);});
            bridge::ScreenDocument navigationPrototypes;
            for(const auto& w:controller.AuthoredDocument().widgets)if(w.navigation&&!navigation.View(w.id))
            {
                const auto* prototype=presenter.NavigationPrototype(w.id);
                auto copy=prototype?*prototype:w;copy.visible=w.visible;copy.enabled=w.enabled;
                navigationPrototypes.widgets.push_back(std::move(copy));
            }
            if(!navigation.ObserveDocument(navigationPrototypes,error)||
                !presenter.SetNavigationState(navigation.Snapshot(),controller.AuthoredDocument().usage==bridge::ScreenUsage::Hud && &controller!=worldMapOverlay_.Controller(),error))
            {return false;}
            return true;
        };
        if(hudSession_.IsLoaded()){
            if(locationOverlay_.IsLoaded())locationOverlay_.Reset(renderer_);
            hudSession_.Presenter()->SetLocationAnnouncement(locations.Announcement());
        }else{
            const auto* node=flowStarted_?flow_.CurrentNode():nullptr;
            const bool gameplay=(!node||node->kind==bridge::FlowNodeKind::Level)&&!paused_&&!scenes_.CurrentPath().empty();
            const auto frame=gameplay?locations.Announcement():std::optional<bridge::LocationAnnouncementFrame>{};
            if(frame&&!locationOverlay_.IsLoaded()){
                bridge::ScreenDocument doc;doc.usage=bridge::ScreenUsage::Hud;
                doc.envelope=bridge::CreateDocumentEnvelope(startupResult_.project.projectId,bridge::RuntimeScreenDocumentType,"Content/UI/LocationAnnouncement.renegade-screen","runtime-location-overlay");
                doc.widgets={bridge::MakeLocationAnnouncementWidget()};
                locationOverlay_.Load(doc,startupResult_.project.rootPath,renderer_,{},error);
            }
            if(locationOverlay_.IsLoaded()){locationOverlay_.SetAnimationPreview({false,false,uiAccessibility_.reducedMotion,0});locationOverlay_.SetLocationAnnouncement(frame);locationOverlay_.ApplyLayout(renderer_);}
        }
        if ((screenPresenter_->IsLoaded()&&!apply(*screenController_,*screenPresenter_)) ||
            (hudSession_.IsLoaded()&&uiComposition_.IsHudVisible()&&!apply(*hudSession_.Controller(),*hudSession_.Presenter())))
            wi::backlog::post("Renegade Runtime navigation: "+error,wi::backlog::LogLevel::Warning);
        if(worldMapOverlay_.IsLoaded()){
            apply(*worldMapOverlay_.Controller(),*worldMapOverlay_.Presenter());
            worldMapOverlay_.Presenter()->UpdateInput(renderer_,*worldMapOverlay_.Controller(),true,dt);
        }
        std::set<bridge::StableId> visible;
        if(!worldMapOpen_){
            const auto addVisible=[&](const RuntimeScreenController& controller){for(const auto& w:controller.Document().widgets)
                if(w.navigation&&w.visible){const auto* view=navigation.View(w.id);if(view&&view->widget.visible)visible.insert(w.id);}};
            if(screenPresenter_->IsLoaded())addVisible(*screenController_);
            if(hudSession_.IsLoaded()&&uiComposition_.IsHudVisible())addVisible(*hudSession_.Controller());
            if(hudSession_.IsLoaded()&&uiComposition_.IsHudVisible())for(const auto& [id,view]:navigation.Snapshot().views)if(!view.authored&&view.widget.visible)visible.insert(id);
        }
        minimapCameras_.Update(scenes_.GetScene(),scenes_.Revision(),navigation.Snapshot(),visible);
    }

    void RuntimeApplication::UpdateUiBindings()
    {
        if (uiBindingSources_.empty())
        { diagnosticService_.SetState("ui_live_binding",{{"available",false}}); return; }
        std::string error;
        const auto report = [&](const std::string& message)
        {
            if (message == uiBindingDiagnostic_) return;
            uiBindingDiagnostic_ = message;
            wi::backlog::post("Renegade Runtime UI bindings: " + message,
                wi::backlog::LogLevel::Warning);
        };
        if (!uiPublisherStarted_)
        {
            if (!uiSnapshotPublisher_.BeginSession(++uiSessionIdentity_,error))
            { report(error); return; }
            uiPublisherStarted_ = true;
        }
        RuntimeUiGameplaySources sources;
        sources.projectAttributes=gameplayAttributes_.Project();
        sources.playerAttributes=gameplayAttributes_.Player();
        sources.characterAttributes=&gameplayAttributes_.Characters();
        sources.player = &player_;
        sources.scene = &scenes_.GetScene();
        sources.combat = &combatState_;
        sources.characters = &characterAiState_;
        sources.playerView = &playerViewAnimation_;
        if(activeWeaponSlot_<slotNames_.size()){
            sources.weaponName=slotNames_[activeWeaponSlot_];
            const auto current=CurrentNumberedWeapon();
            sources.weaponSlot=current<numberedWeapons_.size()?unsigned(current+1):0;
            for(size_t i=0;i<numberedWeapons_.size();++i){
                if (numberedWeapons_[i].equipment.empty()) continue;
                if(!sources.weaponSlots.empty())sources.weaponSlots+="    ";
                auto label=std::to_string(i+1)+" "+numberedWeapons_[i].name;
                sources.weaponSlots+=i==current?"["+label+"]":label;
            }
        }
        sources.sceneGeneration = scenes_.Revision();
        sources.combatReady = characterSceneRevision_ != 0 &&
            characterSceneRevision_ == scenes_.Revision() && !characterSceneSyncFailed_;
        bridge::ScreenBindingSnapshot snapshot;
        bridge::ScreenBindingContext context;
        if (!uiSnapshotPublisher_.Publish(uiBindingSources_,++uiGameplayRevision_,sources,snapshot,context,error))
        {diagnosticService_.SetState("ui_live_binding",{{"available",false}});report(error);return;}
        const auto liveNow=diagnosticService_.ElapsedMs();
        if(!uiLivePublishedMs_||liveNow-uiLivePublishedMs_>=100)
        {
            uiLivePublishedMs_=liveNow;
            std::string wire,wireError;
            bridge::DiagnosticState live;
            const bool available=bridge::EncodeScreenLiveBinding({snapshot,context},wire,wireError);
            live["available"]=available;
            live["published_elapsed_ms"]=liveNow;
            if(available)
            {
                const auto count=(wire.size()+959)/960;
                live["chunk_count"]=std::uint64_t(count);
                for(std::size_t i=0;i<count;++i)
                    live["chunk_"+std::to_string(i)]=wire.substr(i*960,960);
            }
            diagnosticService_.SetState("ui_live_binding",std::move(live));
        }
        std::string diagnostic;
        const auto apply=[&](RuntimeScreenController& controller,RuntimeScreenPresenter& presenter)
        {
            if(!controller.ApplyBindings(snapshot,context,error)){report(error);return false;}
            presenter.RefreshVisualFocus(controller);
            for(const auto& issue:controller.BindingFrame().issues)
                diagnostic+=controller.AuthoredDocument().envelope.documentId+":"+issue.widgetId+":"+
                    std::to_string(static_cast<int>(issue.property))+":"+issue.message+"; ";
            return true;
        };
        if(screenPresenter_->IsLoaded() && !apply(*screenController_,*screenPresenter_))return;
        if(hudSession_.IsLoaded() && uiComposition_.IsHudVisible() &&
            !apply(*hudSession_.Controller(),*hudSession_.Presenter()))return;
        if (!diagnostic.empty()) report(diagnostic);
        else if (!uiBindingDiagnostic_.empty())
        {
            uiBindingDiagnostic_.clear();
            wi::backlog::post("Renegade Runtime UI bindings: all requested sources resolved.");
        }
    }

    void RuntimeApplication::UpdatePlayerProjectiles(const float dt)
    {
        auto& scene = scenes_.GetScene();
        if (!player_.IsSpawned() || playerSceneRevision_ != scenes_.Revision() ||
            renderer_.camera == nullptr) {
            pendingProjectileShots_.clear();
            channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
            projectileVisuals_.TickTimedEffects(scene, dt);
            renderer_.SetProjectileContacts({});
            return;
        }
        // Private visual approval fixture only: a persistent, easily inspected
        // single column. Do not enter the rejected Storm renderer or issue damage.
        if(playerEquipment_.primary.equipment.name=="Lightning Column - Strip Review") {
            const auto folder=(std::filesystem::u8path(startupResult_.project.rootPath)/
                "Content/Effects/LightningColumn").generic_u8string();
            const bool previouslyFailed=lightningColumnReview_.failed;
            if(lightningColumnReview_.Create(scene,folder))
                lightningColumnReview_.Update(scene,{0,0,6},dt);
            else if(!previouslyFailed)
                wi::backlog::post("Lightning column: could not load all eleven supplied frames.",
                    wi::backlog::LogLevel::Error);
            pendingProjectileShots_.clear();
            projectileVisuals_.TickTimedEffects(scene, dt);
            renderer_.SetProjectileContacts({});
            return;
        }
        // Same named hand socket and native pose hierarchy as the authoritative release.
        // Parenting follows completed native skin/hand transforms; particle velocities are world-space.
        const auto chargeBinding=std::find_if(playerEquipment_.resolvedProjectiles.begin(),playerEquipment_.resolvedProjectiles.end(),
            [&](const auto& request){return request.equipmentId==playerEquipment_.primary.equipment.assetId &&
                request.action==bridge::EquipmentAction::Release && request.projectile.fireballPresentation;});
        const bool holding=playerViewAnimation_.spellPresentation && playerViewAnimation_.equipped &&
            (playerViewAnimation_.spellPhase==1 || playerViewAnimation_.spellPhase==2);
        if(chargeBinding!=playerEquipment_.resolvedProjectiles.end() && holding) {
            if(!heldFireball_.Ready() && dt>0) {
                std::string error;const auto parent=bridge::FindLaunchSocketEntity(scene,playerViewRig_.viewModelRoot,chargeBinding->launchSocketName,error);
                if(parent!=wi::ecs::INVALID_ENTITY)heldFireball_.Create(scene,parent);
            }
            if(heldFireball_.Ready()) {
                const float limit=chargeBinding->projectile.fullChargeSeconds;
                if(dt>0 && limit>0)heldFireball_.charge=std::clamp(playerEquipment_.projectileChargeSeconds/limit,0.f,1.f);
                heldFireball_.Hand(scene,dt,limit<=0);
            }
        } else if(heldFireball_.Ready()) {
            if(playerViewAnimation_.spellPresentation && playerViewAnimation_.equipped && playerViewAnimation_.spellPhase==3)
                heldFireball_.Hand(scene,dt,false); // keep energy in the palm until the release marker
            else heldFireball_.Reset(scene);
        }
        wi::audio::SoundInstance3D impactListener;
        impactListener.listenerPos = renderer_.camera->Eye;
        impactListener.listenerFront = renderer_.camera->At;
        impactListener.listenerUp = renderer_.camera->Up;
        impactAudio_.Update(dt, impactListener);
        const auto presentImpactAudio = [&](const bridge::ProjectileImpact& impact)
        {
            bridge::StableId played;
            if (impactAudio_.Play(impact.contact.surfaceType,
                ProjectileNativeVector(impact.contact.position), impactListener, played))
                diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
                    "runtime.audio", "impact.audio.played",
                    "surface_type=" + std::string(bridge::ImpactSurfaceTypeToken(impact.contact.surfaceType)) +
                    ";asset=" + played + ";voices=" + std::to_string(impactAudio_.VoiceCount()));
        };
        if(dt>0) {
            const auto* clip=scene.animations.GetComponent(playerViewAnimation_.activeClip);
            const float time=(playerViewAnimation_.pairedAssembly || playerViewAnimation_.spellPresentation) ? playerViewAnimation_.pairedTime :
                clip ? clip->timer-clip->start : 0;
            auto due=playerEquipment_.ReleaseProjectiles(playerViewAnimation_.activeClip,time,!playerViewAnimation_.equipped);
            pendingProjectileShots_.insert(pendingProjectileShots_.end(),
                std::make_move_iterator(due.begin()),std::make_move_iterator(due.end()));
        }
        // This one thrown reference holds a grenade in the palm until its
        // authored release point, then hides the held mesh while the separate
        // physical projectile travels. Restore it on recovery/next ready.
        if(playerEquipment_.primary.equipment.name=="Thrown Grenade P3 Playground" &&
           playerViewRig_.viewModelRoot!=wi::ecs::INVALID_ENTITY) {
            const bool released=playerViewAnimation_.spellPhase==3 &&
                playerViewAnimation_.pairedTime>=.64f;
            SetHeldGrenadeBodyVisible(scene,playerViewRig_.viewModelRoot,!released);
        }
        auto excludedVisuals=projectileVisuals_.roots;
        if(channelVisual_.root!=wi::ecs::INVALID_ENTITY)excludedVisuals.push_back(channelVisual_.root);
        if(lightningStorm_.root!=wi::ecs::INVALID_ENTITY)excludedVisuals.push_back(lightningStorm_.root);
        const ProjectileOwnerBinding owner{RuntimePlayerKnowledgeId, player_.entity, &excludedVisuals};
        auto& hands = playerViewAnimation_.handLayers;
        if (std::exchange(hands.attackContact, false) && dt > 0.f)
        {
            const float damage = 12.f + (hands.directional ? 8.f * hands.chargeStrength : 0.f);
            (void)TraceBreakableMelee(scene, characterAiState_, owner,
                renderer_.camera->Eye, renderer_.camera->At, damage);
        }
        const auto emit = [this](bridge::GameplayEvent event, std::string& error) {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
                "runtime.projectile", event.name, event.payload);
            // Governed queue remains the shared script/event boundary.
            return creatorScripts_.EnqueueGameplayEvent(std::move(event), error);
        };
        if(std::exchange(playerViewAnimation_.meleeContact,false)&&dt>0&&renderer_.camera){
            bridge::ProjectileSource source;source.ownerSubjectId=owner.subjectId;source.sourceAssetId=playerEquipment_.primary.equipment.assetId;source.factionId="Player";
            wi::ecs::Entity hit=wi::ecs::INVALID_ENTITY;
            auto query=[&](const auto& record,const auto& from,const auto& to){return QueryProjectileSceneSegment(scene,characterAiState_,owner,record,from,to,~0u,&hit);};
            bridge::ProjectileQueryResult contact;std::string error;
            if(QueryHitscan(source,renderer_.camera->Eye,renderer_.camera->At,playerViewAnimation_.strike.reach,query,contact,error)&&contact.status==bridge::ProjectileQueryStatus::Hit){
                bridge::ProjectileImpact impact;impact.source=source;impact.contact=contact.contact;impact.damage=playerViewAnimation_.strike.damage;impact.incomingVelocity=ProjectileBridgeVector(renderer_.camera->At);
                (void)bridge::DamageDestructible(scene,hit,owner.root,impact.damage,renderer_.camera->At);
                if(ApplyProjectileCharacterImpact(scene,characterAiState_,characterPerceptionState_,combatState_,impact,emit).damageApplied)renderer_.ConfirmTargetHit();
                (void)emit({0,"melee.contact","equipment="+source.sourceAssetId,source.ownerSubjectId,contact.contact.targetSubjectId},error);
            }
        }
        if(std::isfinite(dt) && dt>0) {
            const auto applyChannel=[&](const bridge::ProjectileImpact& impact) {
                const auto damage=ApplyProjectileCharacterImpact(scene,characterAiState_,
                    characterPerceptionState_,combatState_,impact,emit);
                if(damage.damageApplied)renderer_.ConfirmTargetHit();
                std::string ignored;
                (void)emit({0,"ability.channel.tick","damage="+std::to_string(impact.damage),
                    impact.source.ownerSubjectId,impact.contact.targetSubjectId},ignored);
            };
            const auto* binding=playerEquipment_.ChannelBinding();
            const bool casting=binding && playerEquipment_.channelActive && playerViewAnimation_.equipped &&
                playerViewAnimation_.spellPresentation &&
                (playerViewAnimation_.spellPhase==1 || playerViewAnimation_.spellPhase==2);
            if(casting) {
                bridge::ProjectileSource source;
                source.ownerSubjectId=owner.subjectId;source.sourceAssetId=binding->equipmentId;source.factionId="Player";
                if(const auto* transform=scene.transforms.GetComponent(player_.entity))
                    source.knownPosition=ProjectileBridgeVector(transform->GetPosition());
                XMFLOAT3 velocity{};(void)bridge::GetLinearVelocity(scene,player_.entity,velocity);
                source.knownVelocity=ProjectileBridgeVector(velocity);
                auto origin=renderer_.camera->Eye,direction=renderer_.camera->At;
                XMFLOAT3 palm{},palmForward{};std::string error;
                wi::ecs::Entity channelHitEntity=wi::ecs::INVALID_ENTITY;
                const auto channelQuery=[&](const auto& record,const auto& from,const auto& to){
                    wi::ecs::Entity hit=wi::ecs::INVALID_ENTITY;
                    auto result=QueryProjectileSceneSegment(scene,characterAiState_,owner,record,from,to,~0u,&hit);
                    channelHitEntity=result.status==bridge::ProjectileQueryStatus::Hit?hit:wi::ecs::INVALID_ENTITY;
                    return result;
                };
                bridge::ProjectileQueryResult contact;
                const bool aimed=bridge::ReadLaunchSocketPose(scene,playerViewRig_.viewModelRoot,
                    binding->launchSocketName,palm,palmForward,error) &&
                    ResolveMuzzleAim(source,binding->hitscanRangeMetres,origin,direction,palm,palmForward,
                        channelQuery,origin,direction,error);
                // The earlier cover/aim probes must never masquerade as the
                // actual beam receiver when it comes time to paint a scorch.
                channelHitEntity=wi::ecs::INVALID_ENTITY;
                const bool valid=aimed &&
                    QueryHitscan(source,origin,direction,binding->hitscanRangeMetres,channelQuery,contact,error);
                if(valid) {
                    if(!channel_.active){std::string ignored;(void)emit({0,"ability.channel.started",
                        "equipment="+binding->equipmentId,owner.subjectId,{}},ignored);}
                    channel_.Update(dt,source,contact,binding->channelDamagePerSecond,applyChannel);
                    XMFLOAT3 end;
                    XMStoreFloat3(&end,XMLoadFloat3(&origin)+XMVector3Normalize(XMLoadFloat3(&direction))*binding->hitscanRangeMetres);
                    if(contact.status==bridge::ProjectileQueryStatus::Hit)end=ProjectileNativeVector(contact.contact.position);
                    const bool contacted=contact.status==bridge::ProjectileQueryStatus::Hit;
                    channelVisual_.Update(scene,origin,end,contacted,dt,
                        contacted?ProjectileNativeVector(contact.contact.normal):XMFLOAT3{});
                    channelScorchTrail_.Update(contact,channelHitEntity,
                        [&](const XMFLOAT3& point,const XMFLOAT3& normal,wi::ecs::Entity receiver){
                            bridge::ProjectileImpact impact;
                            impact.source=source;impact.contact=contact.contact;
                            impact.contact.position=ProjectileBridgeVector(point);
                            impact.contact.normal=ProjectileBridgeVector(normal);
                            impact.damage=20.f;
                            projectileVisuals_.PresentChannelScorch(scene,impact,receiver);
                        });
                } else {
                    channel_.Stop(applyChannel);channelVisual_.Reset(scene);channelScorchTrail_.Reset();
                    projectiles_.lastError=error;
                }
            } else {
                if(channel_.active){std::string ignored;(void)emit({0,"ability.channel.stopped","",owner.subjectId,{}},ignored);}
                channel_.Stop(applyChannel);channelVisual_.Reset(scene);channelScorchTrail_.Reset();
            }
            // P8 area ability: the targeting circle follows the crosshair;
            // a single accepted Cast starts an independent timed storm.
            // Releasing LMB ends the arms cast but not the placed storm.
            const auto* stormBinding=playerEquipment_.StormBinding();
            const bool stormEquipped=stormBinding && playerViewAnimation_.equipped &&
                playerViewAnimation_.spellPresentation && renderer_.camera;
            // Opt-in solely for the isolated Stage 3 approval playground.
            // All previously-authored Storm assets retain the V14 rendering.
            if(stormEquipped){
                const auto& stormName=playerEquipment_.primary.equipment.name;
                lightningStorm_.UseStage3(scene,stormName=="Lightning Storm - Stage 3 Playground");
                lightningStorm_.UseNatural(scene,stormName=="Lightning Storm - Natural Playground");
                if(lightningStorm_.naturalEnabled && !lightningStorm_.active) {
                    lightningStorm_.natural.refinement3.Warmup(scene,6);
                    projectileVisuals_.PrewarmLightningScorch();
                }
            }
            XMFLOAT3 ground{};bool groundValid=false;
            bridge::ProjectileSource stormSource;
            if(stormEquipped) {
                stormSource.ownerSubjectId=owner.subjectId;
                stormSource.sourceAssetId=stormBinding->equipmentId;
                stormSource.factionId="Player";
                if(const auto* playerT=scene.transforms.GetComponent(player_.entity))
                    stormSource.knownPosition=ProjectileBridgeVector(playerT->GetPosition());
                std::string aimError;bridge::ProjectileQueryResult hit;
                const auto probe=[&](const auto& record,const auto& a,const auto& b) {
                    return QueryProjectileSceneSegment(scene,characterAiState_,owner,record,a,b);
                };
                groundValid=QueryHitscan(stormSource,renderer_.camera->Eye,
                    renderer_.camera->At,stormBinding->hitscanRangeMetres,probe,hit,aimError) &&
                    hit.status==bridge::ProjectileQueryStatus::Hit;
                if(groundValid) {
                    if(hit.contact.surfaceType==bridge::ImpactSurfaceType::Character){
                        const auto* victim=FindCharacterCombat(combatState_,hit.contact.targetSubjectId);
                        const auto* position=victim?scene.transforms.GetComponent(victim->entity):nullptr;
                        if(position)ground=position->GetPosition();else groundValid=false;
                    } else if(hit.contact.surfaceType!=bridge::ImpactSurfaceType::Water &&
                              hit.contact.normal.y>.62f)
                        ground=ProjectileNativeVector(hit.contact.position);
                    else groundValid=false;
                }
            }
            const bool pressed=stormEquipped && playerEquipment_.channelActive &&
                (playerViewAnimation_.spellPhase==1 || playerViewAnimation_.spellPhase==2);
            if(!pressed && (!stormEquipped || !lightningStorm_.naturalEnabled))
                lightningStormCastLatch_=false;
            if(stormEquipped && groundValid && !lightningStorm_.active && !pressed)
                lightningStorm_.SetMarker(scene,ground,stormBinding->stormRadiusMetres,true);
            else if(!lightningStorm_.active && lightningStorm_.root!=wi::ecs::INVALID_ENTITY && !pressed)
                lightningStorm_.SetMarker(scene,lightningStorm_.center,lightningStorm_.radius,false);
            if(pressed && !lightningStormCastLatch_ && !lightningStorm_.active) {
                lightningStormCastLatch_=true;
                if(groundValid) {
                    lightningStorm_.Begin(scene,stormSource,ground,
                        stormBinding->stormRadiusMetres,stormBinding->stormDurationSeconds,
                        stormBinding->stormStrikeCount,stormBinding->stormStrikeDamage);
                    std::string ignored;
                    (void)emit({0,"ability.storm.started","radius="+std::to_string(stormBinding->stormRadiusMetres),
                        owner.subjectId,{}},ignored);
                }
            }
            if(lightningStorm_.active) {
                lightningStorm_.Tick(scene,dt,[&](XMFLOAT3& strike,unsigned index){
                    // V11: never snap strikes onto targets. Each governed
                    // impact stays at the moving leader's arrival point, so
                    // the centre-first/outward-shell choreography remains
                    // truthful while NPCs are hit by the actual contact zone.
                    (void)index;
                    for(const auto& victim:combatState_.characters) {
                        if(victim.dead)continue;
                        const auto* t=scene.transforms.GetComponent(victim.entity);
                        if(!t)continue;
                        const auto p=t->GetPosition();
                        if(!RuntimeLightningStorm::Within(p.x,p.z,lightningStorm_.center,lightningStorm_.radius) ||
                           !RuntimeLightningStorm::Within(p.x,p.z,strike,1.55f))continue;
                        bridge::ProjectileImpact hit;
                        hit.source=lightningStorm_.source;
                        hit.contact.targetSubjectId=victim.characterId;
                        hit.contact.surfaceType=bridge::ImpactSurfaceType::Character;
                        hit.contact.position=ProjectileBridgeVector(p);
                        hit.contact.normal={0,1,0};
                        hit.incomingVelocity={0,-1,0};
                        hit.damage=lightningStorm_.strikeDamage;
                        const auto result=ApplyProjectileCharacterImpact(scene,characterAiState_,
                            characterPerceptionState_,combatState_,hit,emit);
                        if(result.damageApplied)renderer_.ConfirmTargetHit();
                    }
                    // Contact soot follows the hit normal. Natural Lightning uses
                    // round, irregular marks, not the continuous-beam tile canvas.
                    wi::vector<wi::scene::Scene::RayIntersectionResult> floorHits;
                    scene.IntersectsAll(floorHits,
                        wi::primitive::Ray(XMFLOAT3{strike.x,strike.y+1.4f,strike.z},XMFLOAT3{0,-1,0},0,2.5f),
                        wi::enums::FILTER_OPAQUE|wi::enums::FILTER_TERRAIN);
                    for(const auto& landed:floorHits) {
                        if(landed.entity==wi::ecs::INVALID_ENTITY||landed.normal.y<.75f ||
                           std::abs(landed.position.y-strike.y)>.9f)continue;
                        bridge::ProjectileImpact mark;
                        mark.source=lightningStorm_.source;
                        mark.contact.position=ProjectileBridgeVector(landed.position);
                        mark.contact.normal=ProjectileBridgeVector(landed.normal);
                        mark.contact.surfaceType=bridge::ImpactSurfaceType::Concrete;
                        mark.damage=lightningStorm_.strikeDamage;
                        if(lightningStorm_.naturalEnabled)
                            projectileVisuals_.PresentLightningScorch(scene,mark,landed.entity);
                        else
                            projectileVisuals_.PresentChannelScorch(scene,mark,landed.entity);
                        break;
                    }
                    std::string ignored;
                    (void)emit({0,"ability.storm.strike","index="+std::to_string(index),
                        owner.subjectId,{}},ignored);
                });
            } else if(lightningStorm_.root!=wi::ecs::INVALID_ENTITY) {
                // Inactive targeting still needs to age/retire the last strike
                // particles; visual lifetimes are not gameplay lifetimes.
                lightningStorm_.Tick(scene,dt,[](XMFLOAT3&,unsigned){});
            }
        }
        if (std::isfinite(dt) && dt > 0) {
            XMFLOAT3 position{}, velocity{};
            const auto* transform = scene.transforms.GetComponent(player_.entity);
            if (transform) position = transform->GetPosition();
            (void)bridge::GetLinearVelocity(scene, player_.entity, velocity);
            for (const auto& request : pendingProjectileShots_) {
                bridge::ProjectileSource source;
                source.ownerSubjectId = owner.subjectId;
                source.sourceAssetId = request.equipmentId;
                source.factionId = "Player";
                source.knownPosition = ProjectileBridgeVector(position);
                source.knownVelocity = ProjectileBridgeVector(velocity);
                XMFLOAT3 origin=renderer_.camera->Eye,direction=renderer_.camera->At;
                wi::ecs::Entity queryHitEntity = wi::ecs::INVALID_ENTITY;
                const auto query=[&](const auto& record,const auto& from,const auto& to){
                    wi::ecs::Entity hitEntity = wi::ecs::INVALID_ENTITY;
                    auto result = QueryProjectileSceneSegment(
                        scene,characterAiState_,owner,record,from,to,~0u,&hitEntity);
                    if (result.status == bridge::ProjectileQueryStatus::Hit)
                        queryHitEntity = hitEntity;
                    return result;
                };
                if(!request.launchSocketName.empty()) {
                    XMFLOAT3 muzzle,forward;std::string error;
                    const bool aimed = bridge::ReadLaunchSocketPose(scene,playerViewRig_.viewModelRoot,
                            request.launchSocketName,muzzle,forward,error) &&
                        (request.fireMode==bridge::EquipmentFireMode::Hitscan
                            ? ResolveMuzzleAim(source,request.hitscanRangeMetres,origin,direction,
                                muzzle,forward,query,origin,direction,error)
                            : ResolveProjectileMuzzleAim(request.projectile,source,origin,direction,
                                muzzle,forward,query,origin,direction,error));
                    if(!aimed) {
                        projectiles_.lastError=error;
                        diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                            "runtime.projectile",
                            request.fireMode==bridge::EquipmentFireMode::Hitscan?
                                "hitscan.socket_failed":"projectile.socket_failed",error);
                        continue;
                    }
                }
                if(request.fireMode==bridge::EquipmentFireMode::Hitscan) {
                    bridge::ProjectileQueryResult contact;std::string error;
                    queryHitEntity = wi::ecs::INVALID_ENTITY;
                    if(!QueryHitscan(source,origin,direction,request.hitscanRangeMetres,query,contact,error)) {
                        diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                            "runtime.projectile","hitscan.query_failed",error);
                        continue;
                    }
                    std::string ignored;
                    (void)emit({0,"hitscan.fired",
                        "equipment="+request.equipmentId+
                        ";range="+std::to_string(request.hitscanRangeMetres),
                        owner.subjectId,{}},ignored);
                    if(contact.status==bridge::ProjectileQueryStatus::Hit) {
                        bridge::ProjectileImpact impact;
                        impact.source=source;impact.contact=contact.contact;
                        impact.damage=request.hitscanDamage;
                        impact.incomingVelocity=ProjectileBridgeVector(direction);
                        (void)ApplyBreakableShot(scene, queryHitEntity, owner.root, impact);
                        const auto& p=contact.contact.position;
                        (void)emit({0,"hitscan.impact",
                            "equipment="+request.equipmentId+
                            ";surface="+contact.contact.surfaceId+
                            ";surface_type="+std::string(
                                bridge::ImpactSurfaceTypeToken(contact.contact.surfaceType))+
                            ";x="+std::to_string(p.x)+";y="+std::to_string(p.y)+
                            ";z="+std::to_string(p.z),
                            owner.subjectId,contact.contact.targetSubjectId},ignored);
                        projectileVisuals_.PresentSurfaceImpact(
                            scene, impact, queryHitEntity);
                        presentImpactAudio(impact);
                        const auto damage=ApplyProjectileCharacterImpact(scene,characterAiState_,
                            characterPerceptionState_,combatState_,impact,emit);
                        if(damage.characterContact)renderer_.ConfirmTargetHit();
                    }
                    continue;
                }
                std::uint64_t id = 0;
                if (projectiles_.Launch(request.projectile, source,origin,direction,id)) {
                    projectiles_.lastLaunchSocket=request.launchSocketName;
                    if(!projectileVisuals_.Spawn(scene,request.projectile.assetId,id,!request.projectile.meshAssetId.empty(),
                        request.projectile.fireballPresentation?&heldFireball_:nullptr))
                        diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                            "runtime.projectile","projectile.visual_failed",projectileVisuals_.error);
                    std::string ignored;
                    (void)emit({0, "projectile.launched",
                        "projectile=" + std::to_string(id) +
                        ";asset=" + request.projectile.assetId +
                        ";equipment=" + request.equipmentId + ";damage=" + std::to_string(request.projectile.damage),
                        owner.subjectId, {}}, ignored);
                } else {
                    diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                        "runtime.projectile", "projectile.launch_failed", projectiles_.lastError);
                }
            }
        }
        pendingProjectileShots_.clear();
        std::vector<bridge::ProjectileImpact> impacts;
        std::map<std::uint64_t,wi::ecs::Entity> impactParents;
        const auto query = [&](const bridge::ProjectileRecord& record,
                               const bridge::ProjectileVector& from,
                               const bridge::ProjectileVector& to) {
            wi::ecs::Entity hit=wi::ecs::INVALID_ENTITY;
            auto shotOwner = owner;
            const auto chassis = projectiles_.excludedChassis.find(record.id);
            if (chassis != projectiles_.excludedChassis.end()) shotOwner.additionalExcludedRoot = chassis->second;
            auto result=QueryProjectileSceneSegment(scene, characterAiState_, shotOwner, record, from, to,~0u,&hit);
            if(result.status==bridge::ProjectileQueryStatus::Hit)impactParents[record.id]=hit;
            return result;
        };
        if (!projectiles_.Update(dt, query, impacts)) {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                "runtime.projectile", "projectile.update_failed", projectiles_.lastError);
        }
        for (const auto& impact : impacts) {
            const auto parent = impactParents[impact.projectileId];
            (void)ApplyBreakableShot(scene, parent, owner.root, impact);
            projectileVisuals_.PresentSurfaceImpact(scene,impact,parent);
            if (impact.source.sourceAssetId == RuntimeProjectileVisuals::BastionRoundId)
                projectileVisuals_.PresentBastionImpact(scene, impact.contact);
            presentImpactAudio(impact);
            projectileVisuals_.Impact(scene,impact,parent);
            std::string ignored;
            const auto& p = impact.contact.position;
            (void)emit({0, "projectile.impact",
                "projectile=" + std::to_string(impact.projectileId) +
                ";surface=" + impact.contact.surfaceId +
                ";surface_type=" + std::string(
                    bridge::ImpactSurfaceTypeToken(impact.contact.surfaceType)) +
                ";x=" + std::to_string(p.x) + ";y=" + std::to_string(p.y) +
                ";z=" + std::to_string(p.z),
                impact.source.ownerSubjectId, impact.contact.targetSubjectId}, ignored);
            if (impact.damage > 0 && parent != wi::ecs::INVALID_ENTITY) {
                const auto id=bridge::PersistentEntityId(scene,parent);
                if (!id.empty())
                    (void)emit({0,"damage",std::to_string(impact.damage),impact.source.ownerSubjectId,id},ignored);
            }
            // Existing damage integration seam; contacts/effects work independently
            // of usable Player/NPC health authoring.
            const auto damage = ApplyProjectileCharacterImpact(
                scene, characterAiState_, characterPerceptionState_,
                combatState_, impact, emit);
            if(damage.damageApplied)burning_.Ignite(scene,characterAiState_,characterPerceptionState_,combatState_,impact,true,emit);
            if (damage.characterContact)
                renderer_.ConfirmTargetHit();
        }
        // Grenades use an authoritative fuse, not damage on bounce.
        // No explosion events are produced by ordinary hitscan/physical spells.
        for(const auto& bounce:projectiles_.grenadeBounces) {
            std::string ignored;
            (void)emit({0,"projectile.grenade.bounce",
                "projectile="+std::to_string(bounce.projectileId)+
                ";surface="+bounce.contact.surfaceId,
                bounce.source.ownerSubjectId,bounce.contact.targetSubjectId},ignored);
        }
        for(const auto& explosion:projectiles_.grenadeExplosions) {
            projectileVisuals_.PresentGrenadeExplosion(scene,explosion);
            const auto count=ApplyGrenadeBlastToCharacters(scene,characterAiState_,
                characterPerceptionState_,combatState_,owner,explosion,emit);
            if(count)renderer_.ConfirmTargetHit();
            std::string ignored;
            const auto& p=explosion.position;
            (void)emit({0,"projectile.grenade.explode",
                "projectile="+std::to_string(explosion.projectileId)+
                ";x="+std::to_string(p.x)+";y="+std::to_string(p.y)+
                ";z="+std::to_string(p.z)+";radius="+std::to_string(explosion.radius)+
                ";characters_hit="+std::to_string(count),
                explosion.source.ownerSubjectId,{}},ignored);
        }
        projectileVisuals_.Sync(scene,projectiles_.simulation,dt);
        // Basic flight/contact feedback uses Wicked's bounded native primitives.
        // Runtime defaults debug drawing off; these confirmed contacts opt in.
        if (!playerEquipment_.resolvedProjectiles.empty())
            wi::renderer::SetDebugDrawEnabled(true);
        projectiles_.Draw();
        // Surface VFX/decals own world-impact presentation. Keep target-hit HUD feedback.
        renderer_.SetProjectileContacts({});
    }

#include "RuntimeWeaponSlots.inc"
    void RuntimeApplication::SyncPlayerForScene(const XMFLOAT3* savedPosition)
    {
        if (playerSceneRevision_ == scenes_.Revision())
            return;

        footsteps_.Reset();
        combatState_.hurt.Reset();renderer_.SetHurtCameraShake({});
        player_ = {};
        playerViewRig_ = {};
        playerViewAnimation_ = {};
        playerEquipment_ = {};
        pendingProjectileShots_.clear();
        impactAudio_.StopVoices();
        heldFireball_.Reset(scenes_.GetScene());
        channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
        projectileVisuals_.Reset(scenes_.GetScene());
        projectiles_.Reset();
        burning_.Reset(scenes_.GetScene());
        renderer_.SetProjectileAim(false);
        renderer_.SetProjectileContacts({});
        renderer_.ClearHitConfirmation();
        characterGibs_.Reset();
        playerSceneRevision_ = scenes_.Revision();
        auto& scene = scenes_.GetScene();
        auto* view = renderer_.camera;
        if (view && priorToSceneCamera_)
        {
            view->TransformCamera(XMLoadFloat4x4(&priorToSceneCamera_->world));
            bridge::ApplyCamera(*view, priorToSceneCamera_->projection);
            priorToSceneCamera_.reset();
        }
        const auto resolved = bridge::ResolvePlayerStart(scene);
        if (resolved.resolution == bridge::PlayerStartResolution::Missing)
        {
            // Non-player levels can frame gameplay with a camera placed in Studio.
            // A camera feeding a screen or minimap has a different output.
            for (size_t i = 0; view && i < scene.cameras.GetCount(); ++i)
            {
                const auto& authored = scene.cameras[i];
                const auto size = authored.render_to_texture.resolution;
                if (size.x && size.y) continue;
                const auto entity = scene.cameras.GetEntity(i);
                const auto* pose = scene.transforms.GetComponent(entity);
                if (!pose) continue;
                priorToSceneCamera_ = PreviousGameplayCamera{view->InvView, bridge::CaptureCamera(*view)};
                view->TransformCamera(pose->GetLocalMatrix() * scene.ComputeParentMatrixRecursive(entity));
                bridge::ApplyCamera(*view, bridge::CaptureCamera(authored));
                const auto* name = scene.names.GetComponent(entity);
                const std::string label = name ? name->name : "unnamed";
                diagnosticService_.Record(bridge::DiagnosticSeverity::Info, "RuntimeApplication.cpp:SyncPlayerForScene",
                    "camera.scene.selected", "Using authored scene camera: " + label);
                wi::backlog::post("Renegade Runtime: Using authored scene camera: " + label);
                return;
            }
            diagnosticService_.Record(bridge::DiagnosticSeverity::Info, "RuntimeApplication.cpp:SyncPlayerForScene",
                "player.start.missing", "No Player Start; spectator camera retained");
            wi::backlog::post(
                "Renegade Runtime: Level has no Player Start; retaining the legacy spectator camera.",
                wi::backlog::LogLevel::Default);
            return;
        }
        if (resolved.resolution != bridge::PlayerStartResolution::Success)
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "RuntimeApplication.cpp:SyncPlayerForScene",
                "player.start.invalid", resolved.message);
            wi::backlog::post(
                "Renegade Runtime: " + resolved.message,
                wi::backlog::LogLevel::Error);
            return;
        }

        auto start = resolved.start;
        if (savedPosition) start.transform.translation = *savedPosition;
        propModels_.PreloadSpawn(scenes_.GetScene(),scenes_.Revision(),scenes_.TerrainPropCollisions().get(),
            startupResult_.project.rootPath,startupResult_.project.projectId,start.transform.translation);
        playerSettings_ = resolved.start.settings;
        weaponSlots_=bridge::ReadWeaponSlots(std::filesystem::u8path(startupResult_.project.rootPath),playerSettings_.primaryEquipmentAssetId);
        weaponEffects_={};
        preparedWeapons_.clear();
        preparedWeapons_.resize(weaponSlots_.size());
        authoredWeaponSlots_=weaponSlots_.size();inventoryWeaponInstance_.clear();inventoryWeaponAmmo_.clear();
        weaponExchange_={};
        numberedWeapons_={};
        checkedInventoryRevision_=0;
        activeWeaponSlot_=0;slotNames_.clear();slotAmmo_.assign(weaponSlots_.size(),-1);
        for(size_t i=0;i<weaponSlots_.size();++i){
            bridge::EquipmentAssetDocument doc;std::string error;
            const auto& id=weaponSlots_[i].equipment;
            if(id==playerSettings_.primaryEquipmentAssetId)activeWeaponSlot_=i;
            slotNames_.push_back(bridge::LoadEquipmentAsset(startupResult_.project.rootPath,startupResult_.project.projectId,id,doc,error)?doc.equipment.name:"");
            numberedWeapons_[i]={id,{},slotNames_.back()};
        }
        if (!playerEquipment_.Load(startupResult_.project.rootPath,
                startupResult_.project.projectId, playerSettings_))
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                "runtime.player.equipment", "player.equipment.load_failed", playerEquipment_.error);
        }
        for(const auto& request:playerEquipment_.resolvedProjectiles)
            if(request.fireMode==bridge::EquipmentFireMode::Projectile &&
               !projectileVisuals_.Prepare(startupResult_.project.rootPath,
                    startupResult_.packageRelativeLaunch?startupResult_.packageRootPath:"",
                    startupResult_.project.projectId,request.projectile))
                diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                    "runtime.projectile","projectile.visual_prepare_failed",projectileVisuals_.error);
        renderer_.SetProjectileAim(playerEquipment_.ready && !playerEquipment_.resolvedProjectiles.empty());
        // Authored equipment owns its presentation. Keep the original WISCENE
        // settings intact; this resolved copy belongs only to Runtime.
        playerSettings_.firstPersonArmsAssetId =
            playerEquipment_.Presentation(playerSettings_.firstPersonArmsAssetId);


        std::string error;
        if (!bridge::SpawnRuntimePlayer(
                scenes_.GetScene(),
                start,
                player_,
                error,
                playerSettings_))
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "RuntimeApplication.cpp:SyncPlayerForScene",
                "player.spawn.failed", error);
            wi::backlog::post(
                "Renegade Runtime: could not possess Player Start: " + error,
                wi::backlog::LogLevel::Error);
            return;
        }
        player_.spawnPosition = resolved.start.transform.translation;
        // G5 demonstration only: begin below full health so the player can
        // test one 50HP potion immediately. Use real combat damage to change
        // the same authoritative player health observed by UI and saves.
        // No adjustment is made in normal packaged or Studio gameplay.
        if(inventoryHealthTestMode_ && !combatState_.playerDead &&
           combatState_.playerHealth>=combatState_.playerMaxHealth &&
           combatState_.playerMaxHealth>=60.0f) {
            bool died=false;
            const float damage=combatState_.playerMaxHealth*0.5f;
            if(ApplyCombatDamage(scenes_.GetScene(),combatState_,
                    RuntimePlayerKnowledgeId,damage,died))
                wi::backlog::post("G5 HEALTH TEST: spawned at "+
                    std::to_string(combatState_.playerHealth)+"/"+
                    std::to_string(combatState_.playerMaxHealth));
        }
        if (!SpawnRuntimePlayerViewRig(
                scenes_.GetScene(),
                playerViewRig_,
                player_.entity,
                playerSettings_.eyeHeight,
                error))
        {
            diagnosticService_.Record(
                bridge::DiagnosticSeverity::Error,
                "runtime.player.view_rig",
                "player.view_rig.spawn.failed",
                error);
            wi::backlog::post(
                "Renegade Runtime: Player spawned but the first-person View Rig could not be created: " +
                    error,
                wi::backlog::LogLevel::Error);
        }
        else
        {
            diagnosticService_.Record(
                bridge::DiagnosticSeverity::Info,
                "runtime.player.view_rig",
                "player.view_rig.spawned",
                "First-person primary/off-hand View Rig spawned on Wicked foreground rendering.");

            if (!playerSettings_.firstPersonArmsAssetId.empty())
            {
                std::string armsError;
                wi::unordered_set<wi::ecs::Entity> beforeView;scenes_.GetScene().FindAllEntities(beforeView);
                const bool loaded = startupResult_.packageRelativeLaunch
                    ? LoadPackagedRuntimePlayerViewAsset(
                        scenes_.GetScene(),
                        playerViewRig_,
                        startupResult_.packageRootPath,
                        startupResult_.project.projectId,
                        playerSettings_.firstPersonArmsAssetId,
                        armsError)
                    : LoadRuntimePlayerViewAsset(
                        scenes_.GetScene(),
                        playerViewRig_,
                        startupResult_.project.rootPath,
                        startupResult_.project.projectId,
                        playerSettings_.firstPersonArmsAssetId,
                        armsError);

                if (!loaded)
                {
                    diagnosticService_.Record(
                        bridge::DiagnosticSeverity::Error,
                        "runtime.player.view_rig",
                        "player.view_rig.asset_failed",
                        armsError);
                    wi::backlog::post(
                        "Renegade Runtime: first-person arms asset could not be loaded: " +
                            armsError,
                        wi::backlog::LogLevel::Error);
                }
                else
                {
                    diagnosticService_.Record(
                        bridge::DiagnosticSeverity::Info,
                        "runtime.player.view_rig",
                        "player.view_rig.asset_loaded",
                        "Governed first-person arms asset loaded: " +
                            playerSettings_.firstPersonArmsAssetId);

                    ownedViewEntities_.clear();scenes_.GetScene().FindAllEntities(ownedViewEntities_);
                    for(auto entity:beforeView)ownedViewEntities_.erase(entity);
                    if(activeWeaponSlot_<weaponSlots_.size())ApplyWeaponMaterials(weaponSlots_[activeWeaponSlot_].setup);
                    std::string animationError;
                    if (!InitializeRuntimePlayerViewAnimations(
                            scenes_.GetScene(),
                            playerViewRig_,
                            playerViewAnimation_,
                            animationError))
                    {
                        diagnosticService_.Record(
                            bridge::DiagnosticSeverity::Error,
                            "runtime.player.view_rig",
                            "player.view_rig.animation_failed",
                            animationError);
                    }
                    else
                    {
                        (void)RequestRuntimePlayerViewAnimation(
                            scenes_.GetScene(),
                            playerViewAnimation_,
                            PlayerViewAction::Idle);
                        if(activeWeaponSlot_<preparedWeapons_.size()){
                            const size_t startingSlot=activeWeaponSlot_;
                            auto& first=preparedWeapons_[startingSlot];
                            first.rig=playerViewRig_;
                            first.animation=playerViewAnimation_;
                            first.entities=std::move(ownedViewEntities_);
                            weaponEffects_.Prepare(scenes_.GetScene(),first.rig.viewModelRoot,std::filesystem::u8path(startupResult_.project.rootPath),weaponSlots_[startingSlot].setup,first.shotProfile);
                            first.ready=true;
                            for(size_t index=0;index<preparedWeapons_.size();++index)SelectWeaponSlot(index);
                            SelectWeaponSlot(startingSlot);
                        }
                        diagnosticService_.Record(
                            bridge::DiagnosticSeverity::Info,
                            "runtime.player.view_rig",
                            "player.view_rig.animation_ready",
                            "First-person arms native animation binding is ready.");
                    }

                    wi::backlog::post(
                        "Renegade Runtime: loaded governed first-person arms asset.",
                        wi::backlog::LogLevel::Default);
                }
            }
        }

        wi::backlog::post(
            "Renegade Runtime: possessed Player Start with the Wicked character controller.",
            wi::backlog::LogLevel::Default);
    }

    void RuntimeApplication::SyncAudioForScene()
    {
        if (audioSceneRevision_ == scenes_.Revision())
            return;

        audioPauseState_ = {};
        std::string impactAudioError;
        if (!impactAudio_.Prepare(startupResult_.project.rootPath,
                startupResult_.packageRelativeLaunch ? startupResult_.packageRootPath : "",
                startupResult_.project.projectId, impactAudioError, true))
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                "runtime.audio", "impact.audio.prepare_failed", impactAudioError);
        else
            diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
                "runtime.audio", "impact.audio.ready", "clips=" + std::to_string(impactAudio_.ClipCount()));
        impactAudio_.SetPaused(paused_);
        bridge::ActivateSceneAudio(scenes_.GetScene());
        if (paused_)
        {
            bridge::SetSceneAudioPaused(
                scenes_.GetScene(), true, audioPauseState_);
        }
        audioSceneRevision_ = scenes_.Revision();
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
            "runtime.audio", "audio.scene.synced",
            "Authored scene audio synchronized");
        wi::backlog::post(
            "Renegade Runtime: applied authored Scene audio mix and Play On Start sources.",
            wi::backlog::LogLevel::Default);
    }

    void RuntimeApplication::ResetInventoryAuthoredScreen() noexcept
    {
        inventoryScreenPresenter_->Reset(renderer_);
        inventoryAuthoredScreen_={};
        inventoryHoverDetails_.clear();
        inventoryDrag_.Cancel();
        inventoryPagedDrag_={};
        inventoryScrollbarCapture_=false;
        inventoryScrollbarWasDown_=false;
        inventoryScrollbarThumbDrag_=false;
        inventoryPagedPreview_=false;
        inventoryPagedDirty_=false;
        inventoryPagedTopRows_[0]=inventoryPagedTopRows_[1]=0;
        inventoryPagedPages_[0]={};
        inventoryPagedPages_[1]={};
        inventoryPointerGesture_.Reset();
        inventoryContext_={};
        inventoryContextWidgetIds_.clear();
    }

    bool RuntimeApplication::TryUseInventoryStack(const std::string& instanceId)
    {
        if (!inventoryOverlayOpen_ || paused_ || !player_.IsSpawned() ||
            !inventoryUiGateway_ || !inventorySession_.Enabled() ||
            !inventorySession_.Inventory())
            return false;
        if (const auto* stack=FindPlayerWeaponStack(instanceId)) {
            const bool equipped=EquipInventoryWeapon(*stack);
            SetInventoryContextStatus(equipped?"WEAPON EQUIPPED":"COULD NOT LOAD PLAYER WEAPON");
            return equipped;
        }
        const auto result=runtimeItemCatalogueLoaded_
            ? UseHealthPotion(*inventorySession_.Inventory(),*inventoryUiGateway_,
                              runtimeItemCatalogue_,instanceId,combatState_)
            : InventoryItemUseResult::NotConsumable;
        inventoryUiStatus_=runtimeItemCatalogueLoaded_
            ? InventoryUseStatus(result)
            : "ITEM EFFECT NOT CONFIGURED";
        if(result==InventoryItemUseResult::Used) {
            inventoryOverlayRevision_=0;
            inventoryPagedDirty_=true;
        }
        std::string error;
        for (const auto& widget:inventoryScreenController_->Document().widgets) {
            if (widget.name!="Inventory Transfer Status") continue;
            if (inventoryScreenController_->SetWidgetDisplayText(
                    widget.id,inventoryUiStatus_,error))
                inventoryScreenPresenter_->RefreshVisualFocus(
                    *inventoryScreenController_);
            break;
        }
        return result==InventoryItemUseResult::Used;
    }

    void RuntimeApplication::SetInventoryContextStatus(const std::string& status)
    {
        inventoryUiStatus_=status;
        if(!inventoryScreenPresenter_->IsLoaded())return;
        std::string error;
        for(const auto& widget:inventoryScreenController_->Document().widgets) {
            if(widget.name!="Inventory Transfer Status")continue;
            (void)inventoryScreenController_->SetWidgetDisplayText(
                widget.id,status,error);
            inventoryScreenPresenter_->RefreshVisualFocus(*inventoryScreenController_);
            break;
        }
    }
    void RuntimeApplication::CloseInventoryContextMenu()
    {
        inventoryContext_={};
        if(inventoryContextWidgetIds_.empty())return;
        std::string error;
        for(const auto& id:inventoryContextWidgetIds_)
            (void)inventoryScreenController_->SetWidgetState(id,false,false,error);
        if(inventoryScreenPresenter_->IsLoaded())
            inventoryScreenPresenter_->RefreshVisualFocus(*inventoryScreenController_);
    }
    void RuntimeApplication::OpenInventoryContextMenu(const std::string& hit)
    {
        CloseInventoryContextMenu();
        if(!inventoryOverlayOpen_ || paused_ || !player_.IsSpawned() ||
           !inventorySession_.Inventory() || !runtimeItemCatalogueLoaded_ ||
           !inventoryUiGateway_)return;
        std::size_t panel=0,row=0;
        std::uint32_t cell=0;
        std::string stackId,containerId;
        if(inventoryPagedPreview_ &&
           bridge::ParseInventoryPagedGridSlotAction(hit,panel,cell) &&
           panel<2 && cell<inventoryPagedPages_[panel].cells.size()) {
            stackId=inventoryPagedPages_[panel].cells[cell].instanceId;
            containerId=panel==0?"player":"chest";
        } else if(!inventoryPagedPreview_ &&
                  bridge::ParseInventoryScreenSlotAction(hit,panel,row) &&
                  panel<inventoryOverlayCache_.panels.size() &&
                  row<inventoryOverlayCache_.panels[panel].rows.size()) {
            stackId=inventoryOverlayCache_.panels[panel].rows[row].instanceId;
            containerId=inventoryOverlayCache_.panels[panel].containerId;
        }
        if(stackId.empty())return;
        inventoryContext_=bridge::DescribeInventoryItemActions(
            *inventorySession_.Inventory(),runtimeItemCatalogue_,containerId,
            stackId,true);
        if(inventoryContext_.options.empty())return;
        std::string error;
        for(std::size_t i=0;i<inventoryContextWidgetIds_.size();++i) {
            const auto action=static_cast<bridge::InventoryItemContextAction>(i);
            const auto option=std::find_if(inventoryContext_.options.begin(),
                inventoryContext_.options.end(),[&](const auto& o){return o.action==action;});
            if(option==inventoryContext_.options.end())continue;
            (void)inventoryScreenController_->SetWidgetState(
                inventoryContextWidgetIds_[i],true,option->enabled,error);
            (void)inventoryScreenController_->SetWidgetDisplayText(
                inventoryContextWidgetIds_[i],option->title,error);
        }
        for(std::size_t i=0;i<inventoryContextWidgetIds_.size();++i)
            if(inventoryScreenController_->FocusWidget(inventoryContextWidgetIds_[i]))
                break;
        inventoryScreenPresenter_->RefreshVisualFocus(*inventoryScreenController_);
        SetInventoryContextStatus("ITEM OPTIONS: "+inventoryContext_.displayName+
            "  -  SELECT USE / DROP / TAKE");
    }
    void RuntimeApplication::RunInventoryContextAction(const std::string& action)
    {
        static const char* ids[]={"inventory.context.use","inventory.context.drop_one",
            "inventory.context.drop_stack","inventory.context.take_one",
            "inventory.context.take_stack"};
        if(inventoryContext_.sourceInstanceId.empty() ||
           !inventoryOverlayOpen_ || paused_ || !player_.IsSpawned() ||
           !inventorySession_.Inventory() || !inventoryUiGateway_ ||
           !runtimeItemCatalogueLoaded_)return;
        const auto it=std::find_if(std::begin(ids),std::end(ids),
            [&](const char* id){return action==id;});
        if(it==std::end(ids))return;
        const auto index=static_cast<std::size_t>(it-std::begin(ids));
        const auto type=static_cast<bridge::InventoryItemContextAction>(index);
        const auto valid=bridge::DescribeInventoryItemActions(
            *inventorySession_.Inventory(),runtimeItemCatalogue_,
            inventoryContext_.sourceContainerId,
            inventoryContext_.sourceInstanceId,true);
        const auto option=std::find_if(valid.options.begin(),valid.options.end(),
            [&](const auto& o){return o.action==type && o.enabled;});
        if(option==valid.options.end()) {
            CloseInventoryContextMenu();
            SetInventoryContextStatus("ITEM OPTION UNAVAILABLE");
            return;
        }
        const auto stackId=inventoryContext_.sourceInstanceId;
        CloseInventoryContextMenu();
        if(type==bridge::InventoryItemContextAction::Use) {
            (void)TryUseInventoryStack(stackId);
            return;
        }
        if(type==bridge::InventoryItemContextAction::TakeOne ||
           type==bridge::InventoryItemContextAction::TakeStack) {
            const auto count=type==bridge::InventoryItemContextAction::TakeOne
                ? 1u:valid.quantity;
            const auto result=inventoryUiGateway_->Transfer(
                "chest","player",stackId,count);
            if(result==bridge::InventoryResult::Success) {
                inventoryOverlayRevision_=0;
                inventoryPagedDirty_=true;
            }
            SetInventoryContextStatus(result==bridge::InventoryResult::Success
                ? (count==1?"TOOK ONE ITEM":"TOOK STACK")
                : "CANNOT TAKE ITEM - CHECK CAPACITY");
            return;
        }
        const auto* transform=scenes_.GetScene().transforms.GetComponent(player_.entity);
        if(!transform) {
            SetInventoryContextStatus("CANNOT DROP: PLAYER POSITION UNAVAILABLE");
            return;
        }
        const auto p=transform->GetPosition();
        const XMFLOAT3 groundProbe{p.x+std::sin(player_.yaw)*1.35f,
                                   p.y+2.0f,p.z+std::cos(player_.yaw)*1.35f};
        const auto ground=scenes_.GetScene().Intersects(
            wi::primitive::Ray(groundProbe,{0,-1,0},0,4.0f),
            wi::enums::FILTER_OPAQUE|wi::enums::FILTER_TERRAIN);
        if(ground.entity==wi::ecs::INVALID_ENTITY || ground.normal.y<0.65f ||
           std::fabs(ground.position.y-p.y)>1.5f) {
            SetInventoryContextStatus("CANNOT DROP: NO SAFE GROUND AHEAD");
            return;
        }
        const auto pos=XMFLOAT3{ground.position.x,ground.position.y+0.24f,
                                 ground.position.z};
        std::string error;
        RememberWeaponRounds();
        const auto rounds=inventoryWeaponAmmo_.find(stackId);
        const auto result=worldPickups_.DropFromPlayer(
            scenes_.GetScene(),*inventorySession_.Inventory(),*inventoryUiGateway_,
            stackId,type==bridge::InventoryItemContextAction::DropOne
                ? 1u:valid.quantity,pos,error,rounds==inventoryWeaponAmmo_.end()?-1:rounds->second);
        if(result==bridge::InventoryResult::Success) {
            inventoryOverlayRevision_=0;
            inventoryPagedDirty_=true;
        }
        SetInventoryContextStatus(result==bridge::InventoryResult::Success
            ? (type==bridge::InventoryItemContextAction::DropOne
                ? "DROPPED ONE ITEM - PRESS E TO COLLECT"
                : "DROPPED STACK - PRESS E TO COLLECT")
            : "DROP CANCELLED: "+error);
    }

    void RuntimeApplication::OnInventoryScreenAction(RuntimeActionRequest request)
    {
        if(request.actionId.rfind("inventory.context.",0)==0) {
            RunInventoryContextAction(request.actionId);
            return;
        }
        // Wicked can emit a release Click after a completed native Button
        // drag. Pointer gestures already routed one authorised Drop, so
        // discard that secondary mouse Click, never keyboard/controller.
        if(request.inputSource==RuntimeInputSource::Mouse &&
           inventoryPointerGesture_.ConsumeNativeMouseClick(request.actionId))
            return;
        // Never trust a Screen action string as authorisation. Verify the
        // active overlay and dispatch a scoped command against live state.
        if (!inventoryOverlayOpen_ || !inventoryScreenPresenter_->IsLoaded() ||
            !inventoryUiGateway_ || paused_) {
            wi::backlog::post(
                "Inventory action ignored: overlay inactive or gateway absent",
                wi::backlog::LogLevel::Warning);
            return;
        }
        bridge::InventoryResult result=bridge::InventoryResult::InvalidArgument;
        if(inventoryPagedPreview_) {
            std::size_t panel=0;
            int direction=0;
            std::uint32_t index=0;
            if(bridge::ParseInventoryPagedGridScrollAction(
                    request.actionId,panel,direction)) {
                const auto& current=inventoryPagedPages_[panel].viewport;
                const auto desired=bridge::InventoryGridRowAfterWheel(
                    current,direction);
                if(desired!=inventoryPagedTopRows_[panel]) {
                    inventoryPagedTopRows_[panel]=desired;
                    inventoryPagedDirty_=true;
                    inventoryPagedDrag_={};
                    inventoryPointerGesture_.Reset();
                    inventoryUiStatus_="SCROLLED INVENTORY";
                }
                return;
            }
            if(bridge::ParseInventoryPagedGridSlotAction(
                    request.actionId,panel,index)) {
                const auto other=1-panel;
                result=bridge::ExecuteInventoryGridCellAction(
                    bridge::InventoryGridCellActionId(index),
                    inventoryPagedPages_[panel],inventoryPagedPages_[other],
                    0,false,*inventoryUiGateway_);
            }
        } else
            result=bridge::ExecuteInventoryScreenSlotAction(
                request.actionId,inventoryOverlayCache_,
                inventorySelection_,*inventoryUiGateway_);
        if(result==bridge::InventoryResult::Success)
        {
            inventoryUiStatus_="MOVED ONE ITEM";
            inventoryOverlayRevision_=0;
        }
        else if(result==bridge::InventoryResult::CapacityExceeded)
            inventoryUiStatus_="DESTINATION IS FULL";
        else if(result==bridge::InventoryResult::PermissionDenied)
            inventoryUiStatus_="CONTAINER ACCESS DENIED";
        else if(result==bridge::InventoryResult::NotFound ||
                result==bridge::InventoryResult::InsufficientQuantity)
            inventoryUiStatus_="SELECT A CURRENT ITEM";
        else
            inventoryUiStatus_="ITEM TRANSFER UNAVAILABLE";
        wi::backlog::post(
            "Inventory Screen action "+request.actionId+": "+inventoryUiStatus_,
            result==bridge::InventoryResult::Success?
                wi::backlog::LogLevel::Default:
                wi::backlog::LogLevel::Warning);
        std::string error;
        for(const auto& widget:inventoryScreenController_->Document().widgets) {
            if(widget.name!="Inventory Transfer Status")continue;
            if(!inventoryScreenController_->SetWidgetDisplayText(
                    widget.id,inventoryUiStatus_,error))
                wi::backlog::post("Inventory status UI: "+error,
                                 wi::backlog::LogLevel::Warning);
            else
                inventoryScreenPresenter_->RefreshVisualFocus(
                    *inventoryScreenController_);
            break;
        }
    }

    void RuntimeApplication::OnInventoryScreenPointerDrag(
        const bridge::StableId& widgetId,bool begin,float x,float y,
        bool fullStack)
    {
        if(!inventoryOverlayOpen_ || paused_ ||
           !inventoryUiGateway_ || !inventoryScreenPresenter_->IsLoaded()) {
            inventoryDrag_.Cancel();return;
        }
        const auto* widget=inventoryScreenController_->FindWidget(widgetId);
        if(inventoryPagedPreview_) {
            if(begin) {
                inventoryPagedDrag_={};
                std::size_t panel=0;
                std::uint32_t cell=0;
                if(widget && bridge::ParseInventoryPagedGridSlotAction(
                       widget->actionId,panel,cell))
                    (void)bridge::BeginInventoryPagedTransfer(
                        inventoryPagedPages_[panel],cell,fullStack,
                        inventoryPagedDrag_);
                return;
            }
            if(!inventoryPagedDrag_.valid)return;
            const auto action=inventoryScreenPresenter_->InventorySlotAt(x,y);
            std::size_t panel=0;std::uint32_t cell=0;
            const auto pending=inventoryPagedDrag_;
            inventoryPagedDrag_={};
            if(!bridge::ParseInventoryPagedGridSlotAction(action,panel,cell))
                return;
            bridge::InventoryGridPage player,chest;
            std::string error;
            const auto one=bridge::ReadInventoryGridPage(*inventoryUiGateway_,
                "player",inventoryPagedLayout_,inventoryPagedTopRows_[0],
                player,error);
            const auto two=bridge::ReadInventoryGridPage(*inventoryUiGateway_,
                "chest",inventoryPagedLayout_,inventoryPagedTopRows_[1],
                chest,error);
            if(one!=bridge::InventoryResult::Success ||
               two!=bridge::InventoryResult::Success)return;
            const auto& source=pending.sourceContainerId=="player"?player:chest;
            const auto& destination=panel==0?player:chest;
            const auto result=bridge::CommitInventoryPagedTransfer(
                pending,source,destination,cell,*inventoryUiGateway_);
            inventoryUiStatus_=result==bridge::InventoryResult::Success?
                (pending.quantity>1?"MOVED STACK":"MOVED ONE ITEM"):
                "DRAG DENIED OR ITEMS CHANGED";
            if(result==bridge::InventoryResult::Success) {
                inventoryOverlayRevision_=0;
                inventoryPagedDirty_=true;
            }
            std::string messageError;
            for(const auto& label:inventoryScreenController_->Document().widgets)
                if(label.name=="Inventory Transfer Status") {
                    (void)inventoryScreenController_->SetWidgetDisplayText(
                        label.id,inventoryUiStatus_,messageError);
                    inventoryScreenPresenter_->RefreshVisualFocus(
                        *inventoryScreenController_);
                    break;
                }
            return;
        }
        if(begin) {
            inventoryDrag_.Cancel();
            // Shift is captured at the initial physical pointer press,
            // not inferred from a delayed native Button callback.
            if(widget && inventoryDrag_.Begin(
                    inventoryOverlayCache_,widget->actionId,fullStack)) {
                inventoryDragStartX_=x;inventoryDragStartY_=y;
            }
            return;
        }
        if(!inventoryDrag_.Active())return;
        const float deltaX=x-inventoryDragStartX_;
        const float deltaY=y-inventoryDragStartY_;
        if(deltaX*deltaX+deltaY*deltaY<144.0f) {
            inventoryDrag_.Cancel();return; // ordinary click still moves one.
        }
        const std::string dropAction=inventoryScreenPresenter_->InventorySlotAt(x,y);
        if(dropAction.empty()) {
            inventoryDrag_.Cancel();return; // dropping outside cancels.
        }
        // Lua can mutate the container between pointer down and release.
        // Read live authority and let the gesture fail closed on revision drift.
        auto* inventory=inventorySession_.Inventory();
        if(!inventory) {inventoryDrag_.Cancel();return;}
        const auto latest=bridge::BuildInventoryOverlayView(*inventory,
            {{"player","PLAYER BACKPACK"},{"chest","STORAGE CHEST"}},8);
        const auto requestedQuantity=inventoryDrag_.Quantity();
        const auto result=inventoryDrag_.Drop(
            latest,dropAction,*inventoryUiGateway_);
        if(result==bridge::InventoryResult::Success) {
            inventoryUiStatus_=requestedQuantity>1?
                "MOVED STACK":"MOVED ONE ITEM";
            inventoryOverlayRevision_=0;
        }
        else if(result==bridge::InventoryResult::CapacityExceeded)
            inventoryUiStatus_="DESTINATION IS FULL";
        else if(result==bridge::InventoryResult::PermissionDenied)
            inventoryUiStatus_="CONTAINER ACCESS DENIED";
        else
            inventoryUiStatus_="DRAG CANCELLED - ITEMS CHANGED";
        std::string error;
        for(const auto& target:inventoryScreenController_->Document().widgets)
            if(target.name=="Inventory Transfer Status") {
                if(inventoryScreenController_->SetWidgetDisplayText(
                    target.id,inventoryUiStatus_,error))
                    inventoryScreenPresenter_->RefreshVisualFocus(
                        *inventoryScreenController_);
                break;
            }
    }

    void RuntimeApplication::PollInventoryKeyboardInput()
    {
        // The inventory owns keyboard navigation while visible. The generic
        // Screen presenter's navigation remains disabled for this instance so
        // one key cannot move focus or transfer twice.
        if(!inventoryOverlayOpen_ || paused_ ||
           !inventoryScreenPresenter_->IsLoaded() || !inventoryUiGateway_)
            return;
        const bool previous=wi::input::Press(wi::input::KEYBOARD_BUTTON_UP) ||
            wi::input::Press(wi::input::KEYBOARD_BUTTON_LEFT) ||
            (wi::input::Press(wi::input::KEYBOARD_BUTTON_TAB) &&
             (wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
              wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT))) ||
            wi::input::Press(wi::input::GAMEPAD_BUTTON_UP) ||
            wi::input::Press(wi::input::GAMEPAD_BUTTON_LEFT);
        const bool next=wi::input::Press(wi::input::KEYBOARD_BUTTON_DOWN) ||
            wi::input::Press(wi::input::KEYBOARD_BUTTON_RIGHT) ||
            (wi::input::Press(wi::input::KEYBOARD_BUTTON_TAB) &&
             !wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) &&
             !wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT)) ||
            wi::input::Press(wi::input::GAMEPAD_BUTTON_DOWN) ||
            wi::input::Press(wi::input::GAMEPAD_BUTTON_RIGHT);
        if(previous || next) {
            const bool moved=previous
                ? inventoryScreenController_->FocusPrevious()
                : inventoryScreenController_->FocusNext();
            if(moved)inventoryScreenPresenter_->RefreshVisualFocus(
                *inventoryScreenController_);
            return;
        }
        const bool use=wi::input::Press(static_cast<wi::input::BUTTON>('E')) ||
            wi::input::Press(wi::input::KEYBOARD_BUTTON_ENTER) ||
            wi::input::Press(wi::input::KEYBOARD_BUTTON_SPACE) ||
            wi::input::Press(wi::input::GAMEPAD_BUTTON_2);
        if(!use)return;
        const auto* focused=inventoryScreenController_->FocusedWidget();
        if(!focused || focused->kind!=bridge::ScreenWidgetKind::Button ||
           !focused->visible || !focused->enabled)return;
        std::size_t panel=0,row=0;
        std::uint32_t cell=0;
        const bool slot=bridge::ParseInventoryScreenSlotAction(
                focused->actionId,panel,row) ||
            bridge::ParseInventoryPagedGridSlotAction(focused->actionId,panel,cell);
        if(!slot && (inventoryContext_.sourceInstanceId.empty() ||
            focused->actionId.rfind("inventory.context.",0)!=0))
            return; // No arbitrary Screen actions from inventory keys.
        OnInventoryScreenAction({focused->actionId,focused->id,
            RuntimeInputSource::Keyboard,0});
    }

    void RuntimeApplication::PollInventoryPointerInput()
    {
        if(!inventoryOverlayOpen_ || paused_ ||
           !inventoryScreenPresenter_->IsLoaded() || !inventoryUiGateway_) {
            inventoryPointerGesture_.Reset();
            inventoryDrag_.Cancel();
            inventoryScrollbarCapture_=false;
            inventoryScrollbarWasDown_=false;
            return;
        }
        const auto pointer=wi::input::GetPointer();
        const bool down=wi::input::Down(wi::input::MOUSE_BUTTON_LEFT);
        const bool pressedNow=down && !inventoryScrollbarWasDown_;
        inventoryScrollbarWasDown_=down;
        if(inventoryPagedPreview_) {
            auto inside=[](const bridge::ScreenRect& r,float x,float y){
                return x>=r.x && x<=r.x+r.width &&
                    y>=r.y && y<=r.y+r.height;
            };
            if(pressedNow && !inventoryScrollbarCapture_) {
                for(std::size_t panel=0;panel<2;++panel) {
                    bridge::ScreenRect track,thumb;
                    if(!inventoryScreenPresenter_->PagedScrollbarGeometry(
                            panel,track,thumb) ||
                       !inside(track,pointer.x,pointer.y))continue;
                    inventoryScrollbarCapture_=true;
                    inventoryScrollbarPanel_=panel;
                    inventoryScrollbarThumbDrag_=inside(thumb,pointer.x,pointer.y);
                    inventoryScrollbarGrabY_=inventoryScrollbarThumbDrag_?
                        std::clamp(pointer.y-thumb.y,0.0f,thumb.height):
                        thumb.height*.5f;
                    inventoryPointerGesture_.Reset();
                    inventoryPagedDrag_={};
                    inventoryDrag_.Cancel();
                    // Clicking the unoccupied track pages toward the click.
                    if(!inventoryScrollbarThumbDrag_) {
                        const auto& vp=inventoryPagedPages_[panel].viewport;
                        const int step=static_cast<int>(inventoryPagedLayout_.visibleRows);
                        const int target=static_cast<int>(inventoryPagedTopRows_[panel])+
                            (pointer.y<thumb.y?-step:step);
                        inventoryPagedTopRows_[panel]=static_cast<std::uint32_t>(
                            std::clamp(target,0,static_cast<int>(vp.maximumTopRow)));
                        inventoryPagedDirty_=true;
                    }
                    break;
                }
            }
            if(inventoryScrollbarCapture_) {
                if(down && inventoryScrollbarThumbDrag_) {
                    bridge::ScreenRect track,thumb;
                    const auto panel=inventoryScrollbarPanel_;
                    if(inventoryScreenPresenter_->PagedScrollbarGeometry(
                            panel,track,thumb)) {
                        const float travel=track.height-thumb.height;
                        const double fraction=travel>0?
                            std::clamp(double((pointer.y-inventoryScrollbarGrabY_-
                                              track.y)/travel),0.0,1.0):0.0;
                        const auto target=bridge::InventoryGridRowAtScrollbar(
                            inventoryPagedPages_[panel].viewport,fraction);
                        if(target!=inventoryPagedTopRows_[panel]) {
                            inventoryPagedTopRows_[panel]=target;
                            inventoryPagedDirty_=true;
                        }
                    }
                }
                if(!down) {
                    inventoryScrollbarCapture_=false;
                    inventoryScrollbarThumbDrag_=false;
                }
                inventoryPointerGesture_.Reset();
                return; // Never treat scrollbar gestures as item transfers.
            }
        }
        if(inventoryPagedPreview_ && !down && !inventoryPagedDrag_.valid &&
           std::isfinite(pointer.z) && std::fabs(pointer.z)>0.001f) {
            const auto action=inventoryScreenPresenter_->InventorySlotAt(
                pointer.x,pointer.y);
            std::size_t hoveredPanel=0;
            std::uint32_t hoveredCell=0;
            bool overGrid=bridge::ParseInventoryPagedGridSlotAction(
                action,hoveredPanel,hoveredCell);
            if(!overGrid) {
                for(std::size_t panel=0;panel<2;++panel) {
                    bridge::ScreenRect track,thumb;
                    if(inventoryScreenPresenter_->PagedScrollbarGeometry(
                            panel,track,thumb) &&
                       pointer.x>=track.x && pointer.x<=track.x+track.width &&
                       pointer.y>=track.y && pointer.y<=track.y+track.height) {
                        hoveredPanel=panel;overGrid=true;break;
                    }
                }
            }
            if(overGrid) {
                const int direction=pointer.z>0?-1:1;
                const auto desired=bridge::InventoryGridRowAfterWheel(
                    inventoryPagedPages_[hoveredPanel].viewport,direction);
                if(desired!=inventoryPagedTopRows_[hoveredPanel]) {
                    inventoryPagedTopRows_[hoveredPanel]=desired;
                    inventoryPagedDirty_=true;
                    inventoryPointerGesture_.Reset();
                }
            }
        }
        const bool shift=wi::input::Down(wi::input::KEYBOARD_BUTTON_LSHIFT) ||
                         wi::input::Down(wi::input::KEYBOARD_BUTTON_RSHIFT);
        // This hit-test resolves the authored slot bounds even if visual
        // Image/Text decoration overlaps the native Button surface.
        const std::string hit=inventoryScreenPresenter_->InventorySlotAt(
            pointer.x,pointer.y);
        // Context actions belong to the currently selected live stack.
        // Right-click never consumes an item directly.
        if(!down && !inventoryScrollbarCapture_ &&
           wi::input::Press(wi::input::MOUSE_BUTTON_RIGHT)) {
            OpenInventoryContextMenu(hit);
            return;
        }
        if(pressedNow && !inventoryContext_.sourceInstanceId.empty() &&
           inventoryScreenPresenter_->InventoryContextAt(
               pointer.x,pointer.y).empty())
            CloseInventoryContextMenu();
        const auto event=inventoryPointerGesture_.Step(
            down,shift,pointer.x,pointer.y,hit);
        if(event.kind==InventoryPointerGesture::Kind::None)return;
        if(event.kind==InventoryPointerGesture::Kind::ClickReleased) {
            inventoryDrag_.Cancel();
            // A native Button release is not reliable under authored icon and
            // quantity artwork. Resolve the same actual slot hit-test that
            // drives drag/drop, and dispatch exactly once on release.
            if(!InventoryPointerGesture::ConfirmedSlotClick(event,hit))
                return; // Released outside the source.
            for(const auto& widget:inventoryScreenController_->Document().widgets) {
                if(widget.kind!=bridge::ScreenWidgetKind::Button ||
                   widget.actionId!=event.sourceAction ||
                   !widget.visible || !widget.enabled)continue;
                (void)inventoryScreenController_->FocusWidget(widget.id);
                inventoryScreenPresenter_->RefreshVisualFocus(*inventoryScreenController_);
                OnInventoryScreenAction({widget.actionId,widget.id,RuntimeInputSource::Mouse,0});
                break;
            }
            return;
        }
        for(const auto& widget:inventoryScreenController_->Document().widgets) {
            if(widget.kind!=bridge::ScreenWidgetKind::Button ||
               widget.actionId!=event.sourceAction)continue;
            if(event.kind==InventoryPointerGesture::Kind::Began)
                OnInventoryScreenPointerDrag(widget.id,true,
                    pointer.x,pointer.y,event.fullStack);
            else if(event.kind==InventoryPointerGesture::Kind::DragReleased)
                OnInventoryScreenPointerDrag(widget.id,false,
                    pointer.x,pointer.y,event.fullStack);
            break;
        }
    }

    void RuntimeApplication::LoadInventoryAuthoredScreen()
    {
        ResetInventoryAuthoredScreen();
        if (!inventorySession_.Enabled() ||
            startupResult_.project.rootPath.empty()) return;
        namespace fs=std::filesystem;
        std::error_code ec;
        const auto root=fs::weakly_canonical(
            fs::u8path(startupResult_.project.rootPath),ec);
        if(ec)return;
        // An explicit project assignment is the only route for shipping an
        // editable inventory Screen. Legacy .rinvui preview markers continue
        // to work in Test Game only; they never silently enter a package.
        const auto bindingPath=root/fs::u8path(
            bridge::InventoryScreenAssignmentPath);
        const bool explicitBinding=fs::is_regular_file(bindingPath,ec) && !ec;
        bool paged=false;
        fs::path file;
        if(explicitBinding) {
            bridge::InventoryScreenAssignment binding;
            std::string bindingError;
            if(!bridge::ReadInventoryScreenAssignment(root.generic_u8string(),
                    startupResult_.project.projectId,binding,bindingError)) {
                wi::backlog::post("Inventory Screen assignment rejected: "+
                    bindingError,wi::backlog::LogLevel::Warning);
                return;
            }
            paged=binding.paged;
            file=fs::weakly_canonical(root/fs::u8path(binding.screenPath),ec);
            if(ec)return;
        } else {
            if(startupResult_.packageRelativeLaunch)return;
            paged=fs::is_regular_file(root/fs::u8path(
                    "Content/UI/InventoryG4B3C1BGrid.rinvui")) &&
                fs::is_regular_file(root/fs::u8path(
                    "Content/UI/InventoryG4B3C1BGrid.renegade-screen"));
            file=fs::weakly_canonical(root/fs::u8path(paged?
                "Content/UI/InventoryG4B3C1BGrid.renegade-screen":
                "Content/UI/InventoryG4B3B2Grid.renegade-screen"),ec);
            if(ec || !fs::is_regular_file(file))return;
            const auto marker=root/fs::u8path(paged?
                "Content/UI/InventoryG4B3C1BGrid.rinvui":
                "Content/UI/InventoryG4B3B2Grid.rinvui");
            if(!fs::is_regular_file(marker))return;
            std::ifstream markerFile(marker,std::ios::binary);
            std::string markerHeader;
            if(!std::getline(markerFile,markerHeader)||
               markerHeader!="RENEGADE_INVENTORY_UI_PREVIEW 1")return;
        }
        // Prefer the real Story Flow Screen, resolved by stable identity, over the old
        // preview template. Never copy it to a second authoring asset.
        if(paged && !explicitBinding) {
            bridge::StoryFlowScreenReferenceService references;
            std::string selected;
            for(const auto& node:flow_.Document().nodes) {
                if(node.kind!=bridge::FlowNodeKind::Screen)continue;
                const auto resolved=references.ResolveScreen(root.generic_u8string(),
                    startupResult_.project.projectId,flow_.Document(),node.id);
                if(!resolved.succeeded)continue;
                bridge::ScreenDocument candidate;std::string why;
                if(!bridge::ReadScreenDocument(resolved.resolvedPath,
                    startupResult_.project.projectId,candidate,why))continue;
                const bool inventory=std::any_of(candidate.widgets.begin(),candidate.widgets.end(),
                    [](const auto& w){return bridge::IsInventoryPagedLocalAction(w.actionId);});
                if(!inventory)continue;
                if(!selected.empty()) {
                    wi::backlog::post("Inventory has multiple Story Flow Screens; no implicit choice was made.",
                        wi::backlog::LogLevel::Warning);return;
                }
                selected=resolved.resolvedPath;
            }
            if(!selected.empty())file=fs::u8path(selected);
        }
        // Do not let a project-side symlink redirect screen loading outside
        // the approved project root; match the inventory companion boundary.
        const auto relative=fs::relative(file,root,ec);
        if(ec||relative.empty()||relative.is_absolute())return;
        for(const auto& part:relative)if(part=="..")return;

        bridge::ScreenDocument doc;
        std::string error;
        if(!bridge::ReadScreenDocument(file.generic_u8string(),
                startupResult_.project.projectId,doc,error)||
            doc.usage!=bridge::ScreenUsage::Overlay)
        {
            wi::backlog::post("Inventory Screen ignored: "+
                (error.empty()?"not an Overlay Screen":error),
                wi::backlog::LogLevel::Warning);
            return;
        }
        if(doc.enabledInGame) {
            wi::backlog::post(
                "Inventory preview Screen must stay disabled in StoryFlow; "
                "use the explicit module preview marker.",
                wi::backlog::LogLevel::Warning);
            return;
        }
        // The authored library Screen remains disabled; a separate gameplay
        // opt-in activates only the transient Runtime presentation copy.
        doc.enabledInGame=true;
        bridge::InventoryOverlayView source=bridge::BuildInventoryOverlayView(
            *inventorySession_.Inventory(),
            {{"player","PLAYER BACKPACK"},{"chest","STORAGE CHEST"}},8);
        bridge::ScreenDocument projected;
        bridge::InventoryGridPage pendingPages[2];
        if(paged) {
            // The saved Screen is the authority for visible grid dimensions.
            // Each panel uses consecutive row-major slot actions.
            bridge::ScreenRect cells[2][100]{};
            bool present[2][100]{};
            std::uint32_t counts[2]{};
            for(const auto& w:doc.widgets) {
                if(w.kind!=bridge::ScreenWidgetKind::Button)continue;
                std::size_t panel=0;std::uint32_t index=0;
                if(!bridge::ParseInventoryPagedGridSlotAction(
                        w.actionId,panel,index))continue;
                if(index>=100 || present[panel][index]) {
                    error="Duplicate or excessive inventory grid slot.";
                    break;
                }
                present[panel][index]=true;
                cells[panel][index]=w.rect;
                ++counts[panel];
            }
            if(error.empty() &&
               (counts[0]==0 || counts[0]!=counts[1]))
                error="Inventory panels require matching slot counts.";
            std::uint32_t cols=0;
            if(error.empty()) {
                const float top=cells[0][0].y;
                while(cols<counts[0] && present[0][cols] &&
                      std::fabs(cells[0][cols].y-top)<0.5f)++cols;
                if(cols==0 || counts[0]%cols!=0)
                    error="Inventory slot layout has incomplete rows.";
                if(cols>0 && error.empty())
                    for(int panel=0;panel<2 && error.empty();++panel)
                        for(std::uint32_t i=0;i<counts[panel];++i) {
                            const auto& cell=cells[panel][i];
                            const auto& first=cells[panel][0];
                            const float stepX=cols>1?
                                cells[panel][1].x-first.x:0;
                            const float stepY=counts[panel]>cols?
                                cells[panel][cols].y-first.y:0;
                            if(!present[panel][i] ||
                               std::fabs(cell.x-(first.x+(i%cols)*stepX))>0.5f ||
                               std::fabs(cell.y-(first.y+(i/cols)*stepY))>0.5f ||
                               std::fabs(cell.width-first.width)>0.5f ||
                               std::fabs(cell.height-first.height)>0.5f) {
                                error="Inventory grid slots must form a regular grid.";
                                break;
                            }
                        }
                for(int panel=0;panel<2 && error.empty();++panel)
                    for(std::uint32_t i=0;i<counts[panel];++i)
                        if(!present[panel][i] ||
                           std::fabs(cells[panel][i].y-
                             cells[panel][(i/cols)*cols].y)>0.5f)
                            error="Inventory grid actions are not row-major.";
            }
            if(!error.empty()) {
                wi::backlog::post("Inventory layout rejected: "+error,
                    wi::backlog::LogLevel::Warning);
                return;
            }
            if(!bridge::ReadInventoryPagedGridLayout(doc,inventoryPagedLayout_,error)) {
                wi::backlog::post("Inventory layout invalid: "+error,wi::backlog::LogLevel::Warning);
                return;
            }
            const auto a=bridge::ReadInventoryGridPage(
                *inventoryUiGateway_,"player",inventoryPagedLayout_,0,
                pendingPages[0],error);
            const auto b=bridge::ReadInventoryGridPage(
                *inventoryUiGateway_,"chest",inventoryPagedLayout_,0,
                pendingPages[1],error);
            if(a!=bridge::InventoryResult::Success ||
               b!=bridge::InventoryResult::Success ||
               !bridge::ProjectPagedInventoryIntoScreen(
                    doc,pendingPages[0],pendingPages[1],projected,error)) {
                wi::backlog::post("Paged Inventory Screen rejected: "+error,
                    wi::backlog::LogLevel::Warning);
                return;
            }
        } else if(!bridge::ProjectInventoryIntoScreen(
                     doc,source,projected,error)) {
            wi::backlog::post("Inventory Screen projection rejected: "+error,
                             wi::backlog::LogLevel::Warning);
            return;
        }
        // G5H: native inventory-only action palette, not an authored Screen edit.
        std::vector<std::string> contextIds;
        const char* names[]={"use","drop_one","drop_stack","take_one","take_stack"};
        const char* labels[]={"USE","DROP ONE","DROP STACK","TAKE ONE","TAKE STACK"};
        for(std::size_t i=0;i<5;++i) {
            bridge::ScreenWidget button;
            button.id=bridge::GenerateStableId();
            button.kind=bridge::ScreenWidgetKind::Button;
            button.name=std::string("Inventory Context ")+labels[i];
            button.text=labels[i];
            button.actionId=std::string("inventory.context.")+names[i];
            // Chest Take options reuse the first two menu rows. The two
            // container menus are mutually exclusive, so no overlap occurs.
            button.rect={973.f,172.f+42.f*(i>=3?i-3:i),232.f,38.f};
            button.style=bridge::MakeScreenWidgetStyleTemplate(
                bridge::ScreenWidgetKind::Button,38.f);
            button.style.text.fontSize=16;
            button.style.normal.background={28,39,52,245};
            button.style.hover.background={53,72,88,255};
            button.style.focused.background={62,91,111,255};
            button.visible=false;button.enabled=false;
            projected.actions.push_back({button.actionId});
            projected.focusOrder.push_back(button.id);
            contextIds.push_back(button.id);
            projected.widgets.push_back(std::move(button));
        }
        auto controller=std::make_unique<RuntimeScreenController>();
        auto presenter=std::make_unique<RuntimeScreenPresenter>();
        if(!controller->Initialize(projected,error) ||
           !presenter->Load(projected,startupResult_.project.rootPath,renderer_,
               *controller,[this](RuntimeActionRequest request) {
                   OnInventoryScreenAction(std::move(request));
               },error,{},true)) {
            presenter->Reset(renderer_);
            wi::backlog::post("Inventory authored Screen unavailable: "+error,
                             wi::backlog::LogLevel::Warning);
            return;
        }
        presenter->SetPresentationVisible(false);
        presenter->SetInputEnabled(false);
        inventoryAuthoredScreen_=std::move(doc);
        inventoryPagedPreview_=paged;
        inventoryPagedDirty_=false;
        inventoryPagedTopRows_[0]=inventoryPagedTopRows_[1]=0;
        if(paged) {
            inventoryPagedPages_[0]=std::move(pendingPages[0]);
            inventoryPagedPages_[1]=std::move(pendingPages[1]);
        }
        inventoryScreenController_=std::move(controller);
        inventoryScreenPresenter_=std::move(presenter);
        inventoryContextWidgetIds_=std::move(contextIds);
        inventoryContext_={};
        if(paged)for(std::size_t panel=0;panel<2;++panel) {
            const auto& v=inventoryPagedPages_[panel].viewport;
            inventoryScreenPresenter_->SetPagedScrollbar(panel,
                static_cast<float>(v.scrollbarFraction),
                static_cast<float>(v.scrollbarThumbFraction));
        }
        inventoryOverlayCache_=std::move(source);
        inventoryOverlayRevision_=inventorySession_.Inventory()->Revision();
        wi::backlog::post(
            "Renegade Runtime: enabled editable InventoryStarter Screen overlay.",
            wi::backlog::LogLevel::Default);
    }

    void RuntimeApplication::RefreshPagedInventoryScreen()
    {
        if(!inventoryPagedPreview_ || !inventoryUiGateway_ ||
           !inventoryScreenPresenter_->IsLoaded())return;
        bridge::InventoryGridPage next[2];
        std::string error;
        if(bridge::ReadInventoryGridPage(*inventoryUiGateway_,
               "player",inventoryPagedLayout_,inventoryPagedTopRows_[0],
               next[0],error)!=bridge::InventoryResult::Success ||
           bridge::ReadInventoryGridPage(*inventoryUiGateway_,
               "chest",inventoryPagedLayout_,inventoryPagedTopRows_[1],
               next[1],error)!=bridge::InventoryResult::Success) {
            wi::backlog::post("Paged inventory read denied: "+error,
                wi::backlog::LogLevel::Warning);
            return;
        }
        bridge::ScreenDocument projected;
        if(!bridge::ProjectPagedInventoryIntoScreen(
                inventoryAuthoredScreen_,next[0],next[1],projected,error)) {
            wi::backlog::post("Paged Screen binding rejected: "+error,
                wi::backlog::LogLevel::Warning);
            return;
        }
        for(const auto& widget:projected.widgets) {
            const bool pagedButton=widget.kind==bridge::ScreenWidgetKind::Button &&
                widget.actionId.rfind("inventory.paged.",0)==0;
            const bool pagedIcon=widget.kind==bridge::ScreenWidgetKind::Image &&
                widget.name.rfind("Paged Icon ",0)==0;
            const bool pagedBar=widget.kind==bridge::ScreenWidgetKind::Image &&
                (widget.name.rfind("Paged Scroll Track ",0)==0 ||
                 widget.name.rfind("Paged Scroll Thumb ",0)==0);
            const bool pagedText=widget.kind==bridge::ScreenWidgetKind::Text &&
                (widget.name.rfind("Paged Count ",0)==0 ||
                 widget.name.rfind("Paged Range ",0)==0 ||
                 widget.name=="Inventory Transfer Status");
            if(!pagedButton && !pagedIcon && !pagedText && !pagedBar)continue;
            const bool visible=widget.visible;
            const bool enabled=pagedButton?widget.enabled:false;
            if(!inventoryScreenController_->SetWidgetState(
                    widget.id,visible,enabled,error)) {
                wi::backlog::post("Paged widget update: "+error,
                    wi::backlog::LogLevel::Warning);
                return;
            }
            if(pagedIcon) {
                std::string iconResource=widget.resourcePath;
                unsigned panel=0,cell=0;
                if(runtimeItemCatalogueLoaded_ &&
                   std::sscanf(widget.name.c_str(),"Paged Icon %u:%u",
                               &panel,&cell)==2 &&
                   panel<2 && cell<next[panel].cells.size()) {
                    const auto& slot=next[panel].cells[cell];
                    if(slot.Occupied()) {
                        if(const auto* authored=bridge::FindInventoryAuthoringItem(
                               runtimeItemCatalogue_,slot.definitionId);
                           authored && !authored->iconProjectRelativePath.empty())
                            iconResource=authored->iconProjectRelativePath;
                    }
                }
                if(!inventoryScreenPresenter_->SetVisualImageResource(
                        widget.id,iconResource,error)) {
                    wi::backlog::post("Paged icon update: "+error,
                        wi::backlog::LogLevel::Warning);
                    return;
                }
            } else if(!pagedBar) {
                const auto text=widget.name=="Inventory Transfer Status" &&
                    !inventoryUiStatus_.empty()?inventoryUiStatus_:widget.text;
                if(!inventoryScreenController_->SetWidgetDisplayText(
                        widget.id,text,error)) {
                    wi::backlog::post("Paged caption update: "+error,
                        wi::backlog::LogLevel::Warning);
                    return;
                }
            }
        }
        inventoryPagedPages_[0]=std::move(next[0]);
        inventoryPagedPages_[1]=std::move(next[1]);
        inventoryPagedTopRows_[0]=inventoryPagedPages_[0].viewport.topRow;
        inventoryPagedTopRows_[1]=inventoryPagedPages_[1].viewport.topRow;
        inventoryPagedDirty_=false;
        for(std::size_t panel=0;panel<2;++panel) {
            const auto& v=inventoryPagedPages_[panel].viewport;
            inventoryScreenPresenter_->SetPagedScrollbar(panel,
                static_cast<float>(v.scrollbarFraction),
                static_cast<float>(v.scrollbarThumbFraction));
        }
        inventoryScreenPresenter_->RefreshVisualFocus(
            *inventoryScreenController_);
    }

    void RuntimeApplication::RefreshInventoryOverlay(
        bool gameplayFrame, bool acceptsKeyboard)
    {
        if (!gameplayFrame || !inventorySession_.Enabled()) {
            CloseInventoryContextMenu();
            inventoryScreenPresenter_->SetPresentationVisible(false);
            inventoryScreenPresenter_->SetInputEnabled(false);
            inventoryOverlayOpen_=false;
            inventoryOverlayRevision_=0;
            inventoryOverlayCache_={};
            inventorySelection_.Reset();
            inventoryUiStatus_.clear();
            renderer_.SetInventoryOverlay({},false);
            return;
        }
        const bool interactive=acceptsKeyboard && !paused_;
        if (interactive &&
            wi::input::Press(static_cast<wi::input::BUTTON>('I'))) {
            inventoryOverlayOpen_=!inventoryOverlayOpen_;
            CloseInventoryContextMenu();
            inventoryDrag_.Cancel();
            inventoryPagedDrag_={};
            inventoryPointerGesture_.Reset();
            inventoryUiStatus_.clear();
            // A status update is stored as a transient Screen text override.
            // Reopening the same inventory does not rebuild its item view,
            // so explicitly restore the developer's authored instructions;
            // otherwise a previous "HEALTH FULL" / transfer error lingers.
            if(inventoryOverlayOpen_ && inventoryScreenPresenter_->IsLoaded()) {
                for(const auto& widget:inventoryAuthoredScreen_.widgets) {
                    if(widget.kind!=bridge::ScreenWidgetKind::Text ||
                       widget.name!="Inventory Transfer Status")continue;
                    std::string statusError;
                    if(inventoryScreenController_->SetWidgetDisplayText(
                           widget.id,widget.text,statusError))
                        inventoryScreenPresenter_->RefreshVisualFocus(
                            *inventoryScreenController_);
                    else
                        wi::backlog::post("Inventory status restore: "+statusError,
                            wi::backlog::LogLevel::Warning);
                    break;
                }
            }
        }
        const auto* inventory=inventorySession_.Inventory();
        const bool changed=inventory &&
            (inventoryOverlayCache_.panels.empty() ||
             inventoryOverlayRevision_!=inventory->Revision());
        if (changed) {
            inventoryOverlayCache_=bridge::BuildInventoryOverlayView(*inventory,
                {{"player","PLAYER BACKPACK"},{"chest","STORAGE CHEST"}},8);
            inventoryOverlayRevision_=inventory->Revision();
            inventorySelection_.Reconcile(inventoryOverlayCache_);
        }
        if (inventoryScreenPresenter_->IsLoaded()) {
            if(inventoryPagedPreview_ && (changed || inventoryPagedDirty_))
                RefreshPagedInventoryScreen();
            if (changed && !inventoryPagedPreview_) {
                bridge::ScreenDocument projected;
                std::string error;
                if (bridge::ProjectInventoryIntoScreen(
                        inventoryAuthoredScreen_,inventoryOverlayCache_,projected,error)) {
                    for(const auto& widget:projected.widgets) {
                        if(widget.kind==bridge::ScreenWidgetKind::Text &&
                           widget.name=="Inventory Transfer Status") {
                            const auto status=inventoryUiStatus_.empty()?
                                widget.text:inventoryUiStatus_;
                            if(!inventoryScreenController_->SetWidgetDisplayText(
                                    widget.id,status,error)) {
                                wi::backlog::post("Inventory status UI: "+error,
                                                 wi::backlog::LogLevel::Warning);
                                break;
                            }
                            continue;
                        }
                        if(widget.kind==bridge::ScreenWidgetKind::Text &&
                           widget.name.rfind("Inventory Slot Count ",0)==0) {
                            if(!inventoryScreenController_->SetWidgetState(
                                   widget.id,widget.visible,false,error) ||
                               !inventoryScreenController_->SetWidgetDisplayText(
                                   widget.id,widget.text,error)) {
                                wi::backlog::post("Inventory count update: "+error,
                                                 wi::backlog::LogLevel::Warning);
                                break;
                            }
                            continue;
                        }
                        if(widget.kind==bridge::ScreenWidgetKind::Image &&
                           widget.name.rfind("Inventory Slot Icon ",0)==0) {
                            std::string iconResource=widget.resourcePath;
                            unsigned panel=0,row=0;
                            if(runtimeItemCatalogueLoaded_ &&
                               std::sscanf(widget.name.c_str(),
                                   "Inventory Slot Icon %u:%u",&panel,&row)==2 &&
                               panel<inventoryOverlayCache_.panels.size() &&
                               row<inventoryOverlayCache_.panels[panel].rows.size()) {
                                const auto& item=inventoryOverlayCache_.panels[panel].rows[row];
                                if(const auto* authored=bridge::FindInventoryAuthoringItem(
                                       runtimeItemCatalogue_,item.definitionId);
                                   authored && !authored->iconProjectRelativePath.empty())
                                    iconResource=authored->iconProjectRelativePath;
                            }
                            if(!inventoryScreenController_->SetWidgetState(
                                   widget.id,widget.visible,false,error) ||
                               !inventoryScreenPresenter_->SetVisualImageResource(
                                   widget.id,iconResource,error)) {
                                wi::backlog::post("Inventory icon update: "+error,
                                                 wi::backlog::LogLevel::Warning);
                                break;
                            }
                            continue;
                        }
                        if(widget.kind!=bridge::ScreenWidgetKind::Button ||
                           widget.actionId.find("inventory.slot.")!=0)
                            continue;
                        if(!inventoryScreenController_->SetWidgetState(
                               widget.id,widget.visible,widget.enabled,error) ||
                           !inventoryScreenController_->SetWidgetDisplayText(
                               widget.id,widget.text,error)) {
                            wi::backlog::post("Inventory Screen update: "+error,
                                             wi::backlog::LogLevel::Warning);
                            break;
                        }
                    }
                    inventoryScreenPresenter_->RefreshVisualFocus(
                        *inventoryScreenController_);
                } else
                    wi::backlog::post("Inventory Screen projection: "+error,
                                     wi::backlog::LogLevel::Warning);
            }
            inventoryScreenPresenter_->SetPresentationVisible(inventoryOverlayOpen_);
            inventoryScreenPresenter_->SetInputEnabled(
                inventoryOverlayOpen_ && interactive);
            if(inventoryOverlayOpen_ && interactive) {
                PollInventoryKeyboardInput();
                PollInventoryPointerInput();
            } else {
                inventoryPointerGesture_.Reset();
                inventoryDrag_.Cancel();
            }
            // Only refresh hovered item details when the resolved pointer
            // target or underlying item count changes. Tooltip text is
            // presentation-only; do not capture or modify item authority.
            std::string details="HOVER OVER AN ITEM FOR DETAILS";
            if(inventoryOverlayOpen_ && interactive) {
                const auto pointer=wi::input::GetPointer();
                const auto action=inventoryScreenPresenter_->InventorySlotAt(
                    pointer.x,pointer.y);
                std::size_t panel=0,row=0;
                std::uint32_t pagedIndex=0;
                if(inventoryPagedPreview_ &&
                   bridge::ParseInventoryPagedGridSlotAction(
                       action,panel,pagedIndex) && panel<2) {
                    const auto& page=inventoryPagedPages_[panel];
                    if(pagedIndex<page.cells.size() &&
                       page.cells[pagedIndex].Occupied()) {
                        const auto& cell=page.cells[pagedIndex];
                        const auto* definition=runtimeItemCatalogueLoaded_
                            ? bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,cell.definitionId)
                            : nullptr;
                        details=(definition?definition->name:cell.definitionId)+
                            "  |  Qty: "+std::to_string(cell.quantity)+
                            "  |  Position: "+std::to_string(cell.absoluteSlot+1);
                        if(panel==0 && definition &&
                           definition->effect==bridge::InventoryItemEffect::RestoreHealth)
                            details+="  |  RIGHT-CLICK FOR OPTIONS";
                    } else details="EMPTY SLOT  |  Drop an item here";
                } else if(!inventoryPagedPreview_ &&
                   bridge::ParseInventoryScreenSlotAction(action,panel,row) &&
                   panel<inventoryOverlayCache_.panels.size()) {
                    const auto& rows=inventoryOverlayCache_.panels[panel].rows;
                    if(row<rows.size()) {
                        const auto& item=rows[row];
                        details=item.itemName+"  |  Qty: "+
                            std::to_string(item.quantity)+"  |  Stack max: "+
                            std::to_string(item.maxStack);
                        if(panel<inventoryOverlayCache_.panels.size() &&
                           inventoryOverlayCache_.panels[panel].containerId=="player" &&
                           runtimeItemCatalogueLoaded_) {
                            const auto* definition=bridge::FindInventoryAuthoringItem(
                                runtimeItemCatalogue_,item.definitionId);
                            if(definition && definition->effect==
                               bridge::InventoryItemEffect::RestoreHealth)
                                details+="  |  RIGHT-CLICK FOR OPTIONS";
                        }
                    } else
                        details="EMPTY SLOT  |  Drop an item here to transfer";
                }
            }
            if(details!=inventoryHoverDetails_) {
                inventoryHoverDetails_=details;
                std::string error;
                for(const auto& widget:
                    inventoryScreenController_->Document().widgets) {
                    if(widget.name!="Inventory Hover Details")continue;
                    if(inventoryScreenController_->SetWidgetDisplayText(
                            widget.id,details,error))
                        inventoryScreenPresenter_->RefreshVisualFocus(
                            *inventoryScreenController_);
                    else
                        wi::backlog::post("Inventory tooltip: "+error,
                            wi::backlog::LogLevel::Warning);
                    break;
                }
            }
            // The editable standard Screen replaces the hard-coded prototype.
            renderer_.SetInventoryOverlay({},false);
            return;
        }
        if (inventoryOverlayOpen_ && interactive) {
            const auto& view=inventoryOverlayCache_;
            bool navigated=false;
            if (wi::input::Press(wi::input::KEYBOARD_BUTTON_UP))
                navigated=inventorySelection_.Move(view,-1);
            else if (wi::input::Press(wi::input::KEYBOARD_BUTTON_DOWN))
                navigated=inventorySelection_.Move(view,1);
            else if (wi::input::Press(wi::input::KEYBOARD_BUTTON_TAB))
                navigated=inventorySelection_.SwitchContainer(view);
            if (navigated) inventoryUiStatus_.clear();
            const auto panel=inventorySelection_.SelectedPanel();
            const auto row=inventorySelection_.SelectedRow();
            if (panel<view.panels.size() && view.panels[panel].containerId=="player" && row<view.panels[panel].rows.size()) {
                const auto& stackId=view.panels[panel].rows[row].instanceId;
                if (FindPlayerWeaponStack(stackId)) {
                    if (wi::input::Press(wi::input::KEYBOARD_BUTTON_SPACE)) (void)TryUseInventoryStack(stackId);
                    else if (inventoryUiStatus_.empty()) inventoryUiStatus_="SPACE TO EQUIP";
                }
            }

            if (wi::input::Press(wi::input::KEYBOARD_BUTTON_ENTER) &&
                inventoryUiGateway_) {
                const auto result=inventorySelection_.TransferSelected(
                    view,*inventoryUiGateway_,1);
                switch (result) {
                case bridge::InventoryResult::Success:
                    inventoryUiStatus_="MOVED ONE ITEM";
                    break;
                case bridge::InventoryResult::CapacityExceeded:
                    inventoryUiStatus_="DESTINATION IS FULL";
                    break;
                case bridge::InventoryResult::PermissionDenied:
                    inventoryUiStatus_="CONTAINER ACCESS DENIED";
                    break;
                case bridge::InventoryResult::InsufficientQuantity:
                case bridge::InventoryResult::NotFound:
                    inventoryUiStatus_="SELECT AN AVAILABLE ITEM";
                    break;
                default:
                    inventoryUiStatus_="ITEM TRANSFER UNAVAILABLE";
                    break;
                }
                // Rebuild from the authoritative service immediately so the
                // highlighted row and quantities cannot lag a frame.
                if (result==bridge::InventoryResult::Success && inventory) {
                    inventoryOverlayCache_=bridge::BuildInventoryOverlayView(
                        *inventory,{{"player","PLAYER BACKPACK"},
                                    {"chest","STORAGE CHEST"}},8);
                    inventoryOverlayRevision_=inventory->Revision();
                    inventorySelection_.Reconcile(inventoryOverlayCache_);
                }
            }
        }
        renderer_.SetInventoryOverlay(inventoryOverlayCache_,inventoryOverlayOpen_,
            inventorySelection_.SelectedPanel(),
            inventorySelection_.SelectedRow(),inventoryUiStatus_);
    }

    void RuntimeApplication::OpenLootSources() {
        lootSources_.clear();
        auto& scene=scenes_.GetScene();
        std::map<std::string,size_t> ids;
        for (size_t i=0;i<scene.metadatas.GetCount();++i) {
            if (!scene.metadatas[i].string_values.has(bridge::InventoryLootTableKey)) continue;
            const auto entity=scene.metadatas.GetEntity(i);
            const auto id=bridge::PersistentEntityId(scene,entity);
            bridge::InventoryLootTable table;
            std::string error;
            if (!scene.transforms.Contains(entity) || !bridge::IsValidStableId(id) ||
                !bridge::ReadInventoryLootTable(scene,entity,table,error) ||
                (table.source==bridge::LootSource::CharacterDeath && !scene.characters.Contains(entity))) {
                wi::backlog::post("Invalid loot source "+id+" "+error,wi::backlog::LogLevel::Warning);
                continue;
            }
            if (!ids.emplace(id,lootSources_.size()).second) {
                lootSources_[ids.at(id)].exhausted=true;
                wi::backlog::post("Duplicate loot source "+id,wi::backlog::LogLevel::Warning);
                continue;
            }
            const auto* name=scene.names.GetComponent(entity);
            lootSources_.push_back({entity,"loot:"+id,name?name->name:"Container",std::move(table)});
        }
    }

    void RuntimeApplication::UpdateLootSources(bridge::WorldPickupFrame& interaction,const XMFLOAT3& position) {
        auto* inventory=inventorySession_.Inventory();
        if (lootSources_.empty() || !inventory) return;
        auto& scene=scenes_.GetScene();
        LootSourceInstance* nearest=nullptr;
        float best=2.5f*2.5f;
        for (auto& source:lootSources_) {
            if (source.table.source!=bridge::LootSource::Container) continue;
            const auto* transform=scene.transforms.GetComponent(source.entity);
            if (!transform) continue;
            const auto delta=transform->GetPositionV()-XMLoadFloat3(&position);
            const auto distance=XMVectorGetX(XMVector3LengthSq(delta));
            if (distance<=best) {best=distance;nearest=&source;}
        }
        for (auto& source:lootSources_) {
            const auto* transform=scene.transforms.GetComponent(source.entity);
            if (!transform) continue;
            const auto* container=inventory->FindContainer(source.container);
            bool open=false;
            if (&source==nearest && interaction.prompt.empty() && !interaction.consumedInteract) {
                open=gameplayInput_.interactPressed;
                interaction.prompt=container && container->stacks.empty()?source.name+" is empty":"Press E to search "+source.name;
                if (open) interaction.consumedInteract=true;
            }
            if (source.exhausted) continue;
            if (!container) {
                if (source.table.source==bridge::LootSource::Container && !open) continue;
                if (source.table.source==bridge::LootSource::CharacterDeath) {
                    const auto* actor=scene.characters.GetComponent(source.entity);
                    if (!actor || actor->health>0) continue;
                }
                std::string error;
                if (bridge::RollLootContainer(*inventory,source.container,source.table,lootRandom_,error)!=bridge::InventoryResult::Success) {
                    wi::backlog::post("Loot roll failed for "+source.name+": "+error,wi::backlog::LogLevel::Warning);
                    source.exhausted=true;continue;
                }
                container=inventory->FindContainer(source.container);
            }
            if (container->stacks.empty()) {source.exhausted=true;continue;}
            // Each successful world spawn withdraws its stock in the same frame. Both
            // the residual container and the dropped instances are in the level save.
            const auto stack=container->stacks.front();
            auto point=transform->GetPosition();
            const auto hash=CombatStableHash(stack.instanceId,0);
            const float angle=float(hash%360u)*DirectX::XM_PI/180.f;
            point.x+=.65f*std::cos(angle);point.y+=.28f;point.z+=.65f*std::sin(angle);
            bridge::InventoryGameplayGateway gateway(*inventory);
            gateway.Grant(source.container,{true,false,true});
            std::string error;
            const auto result=worldPickups_.DropFromContainer(scene,*inventory,gateway,
                source.container,stack.instanceId,stack.quantity,point,error);
            if (result!=bridge::InventoryResult::Success) {
                wi::backlog::post("Loot spawn failed for "+source.name+": "+error,wi::backlog::LogLevel::Warning);
                source.exhausted=true;
            }
        }
    }

    void RuntimeApplication::SyncCreatorScriptsForScene()
    {
        if (scriptSceneRevision_ == scenes_.Revision())
            return;

        if (creatorScripts_.IsRunning())
            creatorScripts_.StopScene();
        ReportCreatorScriptDiagnostics();

        // Stop Lua callbacks before disposing gateways they might reference.
        ResetInventoryAuthoredScreen();
        inventoryUiGateway_.reset();
        inventorySelection_.Reset();
        inventoryUiStatus_.clear();
        inventorySession_.Reset();
        zoneContacts_.clear();
        zoneEffects_={};
        renderer_.SetZoneMessage({});
        directLevelWon_ = false;
        auto& activeScene = scenes_.GetScene();
        for (size_t index = 0; index < activeScene.metadatas.GetCount(); ++index)
        {
            const auto id = activeScene.metadatas.GetEntity(index);
            if (bridge::zones::IsZone(activeScene, id)) zoneContacts_.push_back({id});
        }
        characterGibs_.Preload(activeScene,startupResult_.project.rootPath,startupResult_.project.projectId,
            startupResult_.packageRelativeLaunch ? startupResult_.packageRootPath : std::string{});
        std::vector<wi::ecs::Entity> fittedWeapons;
        bool hasWeaponPickup = false;
        for (size_t i=0; i<activeScene.metadatas.GetCount(); ++i) {
            const auto& values = activeScene.metadatas[i].string_values;
            if (values.has(bridge::FittedWeaponEquipmentKey))
                fittedWeapons.push_back(activeScene.metadatas.GetEntity(i));
            if (values.has(bridge::WeaponPickupEquipmentKey)) hasWeaponPickup = true;
        }
        worldPickups_.Reset();
        OpenLootSources();
        runtimeItemCatalogue_={};
        runtimeItemCatalogueLoaded_=false;
        worldPickupFeedback_.clear();
        worldPickupFeedbackSeconds_=0.0f;
        inventoryOverlayOpen_=false;
        inventoryOverlayRevision_=0;
        inventoryOverlayCache_={};
        renderer_.SetInventoryOverlay({},false);
        creatorScripts_.SetInventoryGatewayProvider({});
        creatorScripts_.SetDialogueApi({});creatorScripts_.SetWorldMapApi({},{});
        creatorScripts_.SetWeaponAmmoProvider({});
        dialogue_.SetLifecycleSink({});

        scriptSceneRevision_ = scenes_.Revision();
        bridge::PrepareDestructibles(scenes_.GetScene());
        if (startupResult_.startupScenePath.empty())
            return;

        std::string error;
        if (!inventorySession_.OpenForScene(
                startupResult_.project.rootPath,
                startupResult_.startupScenePath, error))
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error,
                "RuntimeApplication.cpp:SyncCreatorScriptsForScene",
                "inventory.scene.invalid", error);
            wi::backlog::post(
                "Renegade Runtime: inventory companion rejected: " + error,
                wi::backlog::LogLevel::Error);
            return;
        }
        if ((!lootSources_.empty() || hasWeaponPickup || !fittedWeapons.empty() || !departingLevel_.empty() || restoringBackpack_) && !inventorySession_.EnableWeaponLootInventory(error)) {
            wi::backlog::post(error, wi::backlog::LogLevel::Error);
            return;
        }
        if (inventorySession_.Enabled())
        {
            // G5: resolve shared creator item definitions before binding any
            // world pickup, Screen or creator-Lua gateway. Validate an isolated
            // inventory copy first: invalid catalogue data must not leave a
            // partially mutated inventory.
            bool catalogueReady = true;
            const auto cataloguePath = std::filesystem::u8path(
                startupResult_.project.rootPath) / "Content" / "Gameplay" /
                "Inventory.renegade-items";
            std::error_code catalogueEc;
            if (std::filesystem::exists(cataloguePath,catalogueEc) && !catalogueEc) {
                catalogueReady = bridge::ReadInventoryItemCatalogue(
                    cataloguePath.generic_u8string(),startupResult_.project.projectId,
                    runtimeItemCatalogue_,error);
                if (catalogueReady) {
                    bridge::InventoryService verified;
                    const auto snapshot=inventorySession_.Inventory()->SerializeSnapshot();
                    catalogueReady=verified.RestoreSnapshot(snapshot)==bridge::InventoryResult::Success;
                    if (!catalogueReady) error="Inventory snapshot failed item-catalogue validation.";
                    for (const auto& authored:runtimeItemCatalogue_.items) {
                        if (!catalogueReady) break;
                        const auto definition=bridge::MakeRuntimeInventoryDefinition(authored);
                        const auto result=verified.FindDefinition(definition.id)
                            ? verified.UpdateItemDefinition(definition)
                            : verified.RegisterItem(definition);
                        if (result!=bridge::InventoryResult::Success) {
                            error="Item definition would conflict with saved inventory: "+definition.name;
                            catalogueReady=false;
                        }
                    }
                    if (catalogueReady)
                        catalogueReady=inventorySession_.RestoreRuntimeState(
                            verified.SerializeSnapshot(),error);
                    runtimeItemCatalogueLoaded_=catalogueReady;
                }
                if (!catalogueReady)
                    wi::backlog::post("Renegade Runtime: item catalogue rejected: "+error,
                        wi::backlog::LogLevel::Error);
            } else if (catalogueEc) {
                catalogueReady=false;
                wi::backlog::post("Renegade Runtime: item catalogue path unavailable.",
                    wi::backlog::LogLevel::Error);
            }
            if (catalogueReady) {
                std::vector<std::string> pickupDiagnostics;
                worldPickups_.OpenForScene(scenes_.GetScene(),
                    *inventorySession_.Inventory(),pickupDiagnostics,startupResult_.project.rootPath);
                auto& inventory=*inventorySession_.Inventory();
                for (auto weapon : fittedWeapons) {
                    const auto id=activeScene.metadatas.GetComponent(weapon)->string_values.get(bridge::FittedWeaponEquipmentKey);
                    auto owner=weapon;
                    while (owner && !activeScene.characters.Contains(owner)) {
                        auto* parent=activeScene.hierarchy.GetComponent(owner);
                        owner=parent?parent->parentID:wi::ecs::INVALID_ENTITY;
                    }
                    if (!owner || bridge::CaptureCharacterSettings(activeScene,owner).weaponEntityId !=
                            bridge::PersistentEntityId(activeScene,weapon)) continue;
                    auto found=std::find_if(runtimeItemCatalogue_.items.begin(),runtimeItemCatalogue_.items.end(),
                        [&](const auto& item){return item.kind==bridge::InventoryItemKind::Equipment && item.equipmentAssetId==id;});
                    if (found==runtimeItemCatalogue_.items.end()) {
                        bridge::EquipmentAssetDocument equipment;
                        if (!bridge::LoadEquipmentAsset(startupResult_.project.rootPath,startupResult_.project.projectId,
                                id,equipment,error)) {pickupDiagnostics.push_back(error);continue;}
                        bridge::InventoryAuthoringItem item;
                        item.id=id;item.name=equipment.equipment.name;item.maximumStack=1;
                        item.kind=bridge::InventoryItemKind::Equipment;item.equipmentAssetId=id;
                        if (inventory.RegisterItem(bridge::MakeRuntimeInventoryDefinition(item))!=bridge::InventoryResult::Success) {
                            pickupDiagnostics.push_back("Cannot register weapon pickup: "+item.name);continue;
                        }
                        runtimeItemCatalogue_.items.push_back(std::move(item));found=std::prev(runtimeItemCatalogue_.items.end());
                    }
                    const auto* definition=inventory.FindDefinition(found->id);
                    if (!definition || !worldPickups_.RegisterEquippedWeapon(activeScene,owner,weapon,*definition,error)) {
                        pickupDiagnostics.push_back(error);continue;
                    }
                    const auto ownerId=bridge::PersistentEntityId(activeScene,owner);
                    const auto* weaponMetadata=activeScene.metadatas.GetComponent(weapon);
                    if(weaponMetadata->string_values.has("renegade.character.weapon.cues")){
                        auto cues=nlohmann::json::parse(weaponMetadata->string_values.get("renegade.character.weapon.cues"),nullptr,false);
                        RuntimeWeaponEffects::ActorCues playback;
                        playback.weaponId=bridge::PersistentEntityId(activeScene,weapon);
                        if(cues.is_object())for(const auto& group:cues.items()){
                            if(!group.value().is_array())continue;
                            for(const auto& row:group.value()){
                                if(!row.is_object()||!row.contains("event")||!row["event"].is_string()||
                                   !row.contains("seconds")||!row["seconds"].is_number())continue;
                                const float seconds=row["seconds"].get<float>();
                                const auto target=row.find("target");
                                if(std::isfinite(seconds)&&seconds>=0 && (target==row.end()||target->is_string()))
                                    playback.clips[group.key()].push_back({seconds,row["event"].get<std::string>(),
                                        target==row.end()?std::string{}:target->get<std::string>()});
                            }
                        }
                        if(!playback.clips.empty())weaponEffects_.actorCues.emplace(ownerId,std::move(playback));
                    }
                    bridge::EquipmentAssetDocument playerWeapon;
                    const auto root=std::filesystem::u8path(startupResult_.project.rootPath);
                    if (bridge::LoadEquipmentAsset(root.u8string(),startupResult_.project.projectId,id,playerWeapon,error)) {
                        for (const auto& binding:playerWeapon.equipment.projectiles) {
                            if (binding.action!=bridge::EquipmentAction::PrimaryUse ||
                                binding.fireMode!=bridge::EquipmentFireMode::Hitscan) continue;
                            const auto muzzle=bridge::FindLaunchSocketEntity(activeScene,owner,binding.launchSocketName,error);
                            if (!muzzle) break;
                            auto& profile=weaponEffects_.npcProfiles[bridge::PersistentEntityId(activeScene,owner)];
                            profile.muzzle=muzzle;profile.policy=binding.socketPolicy;
                            if (!binding.secondSocketName.empty())
                                profile.otherMuzzle=bridge::FindLaunchSocketEntity(activeScene,owner,binding.secondSocketName,error);
                            for(const auto& slot:bridge::ReadWeaponSlots(root,id)) if(slot.equipment==id) {
                                weaponEffects_.Prepare(activeScene,owner,root,slot.setup,profile.effects,true);
                                break;
                            }
                            break;
                        }
                    }
                    runtimeItemCatalogueLoaded_=true;
                }
                for (const auto& detail:pickupDiagnostics)
                    wi::backlog::post("Renegade Runtime: "+detail,
                        wi::backlog::LogLevel::Warning);
            }
            if (!departingLevel_.empty() && flow_.CurrentNode() &&
                flow_.CurrentNode()->kind==bridge::FlowNodeKind::Level) {
                if (!RestoreCampaignArrival(flow_.CurrentNode()->sceneAssetId,error)) {
                    diagnosticService_.Record(bridge::DiagnosticSeverity::Error,"Campaign restore",
                        "campaign.restore.failed",error);
                    wi::backlog::post(error,wi::backlog::LogLevel::Error);
                    SetPaused(true); return;
                }
                departingLevel_.clear();
            }
            // Trusted native UI gets only the two authored presentation
            // containers. It cannot grant access to arbitrary world storage.
            inventoryUiGateway_ =
                std::make_unique<bridge::InventoryGameplayGateway>(
                    *inventorySession_.Inventory());
            for (const auto* container:{"player","chest"})
                if (inventorySession_.Inventory()->FindContainer(container))
                    inventoryUiGateway_->Grant(container,{true,true,true});
            creatorScripts_.SetInventoryGatewayProvider(
                [this](const bridge::StableId& scriptInstanceId,
                       const bridge::StableId& ownerEntityId)
                {
                    return inventorySession_.GatewayForScript(
                        scriptInstanceId, ownerEntityId);
                });
        }
        // Prepare the same session used by NPC interaction before on_start can
        // call dialogue.start(). No second Lua VM or independent memory store.
        dialogue_.PrepareScene(scenes_.GetScene(), scenes_.Revision(),
            startupResult_.project.rootPath, startupResult_.project.projectId,
            renderer_, player_.entity);
        dialogue_.SetLifecycleSink([this](const std::string& name,
            const std::string& asset, const std::string& npc, std::string& error) {
            bridge::GameplayEvent event;
            event.name = name;
            event.payload = asset;
            event.senderEntityId = npc;
            return creatorScripts_.EnqueueGameplayEvent(std::move(event), error);
        });
        creatorScripts_.SetDialogueApi(dialogue_.ScriptApi(scenes_.GetScene(), renderer_));
        creatorScripts_.SetGroundImpact([this, sound=wi::audio::Sound{}, voice=wi::audio::SoundInstance{}]
            (XMFLOAT3 position,float radius,bool audible) mutable {
            auto& scene=scenes_.GetScene();
            const auto ground=wi::physics::Intersects(scene,wi::primitive::Ray(
                XMFLOAT3(position.x,position.y+1,position.z),XMFLOAT3(0,-1,0),0,4));
            if (ground.IsValid()) {
                bridge::ProjectileImpact mark{};
                mark.contact.position=ProjectileBridgeVector(ground.position);
                mark.contact.normal=ProjectileBridgeVector(ground.normal);
                mark.contact.surfaceType=bridge::ImpactSurfaceType::Concrete;
                projectileVisuals_.PresentScorch(scene,mark,ground.entity,"Meteor scorch",radius);
            }
            if (!audible || !renderer_.camera) return;
            const float distance=wi::math::Distance(renderer_.camera->Eye,position);
            const float volume=std::clamp(1.f-distance/110.f,0.f,1.f);
            if (volume<=0) return;
            if (!sound.IsValid()) {
                const auto file=std::filesystem::u8path(wi::helper::GetExecutablePath()).parent_path() /
                    "Content/weather/thunder/default3d/thunder_booming_01.wav";
                if (!wi::audio::CreateSound(file.generic_u8string(),&sound)) return;
            }
            if (wi::audio::CreateSoundInstance(&sound,&voice)) {
                wi::audio::SetVolume(volume,&voice);
                wi::audio::Play(&voice);
            }
        });
        creatorScripts_.SetAmmoPickup([this](int count) {
            auto& v=playerViewAnimation_;
            auto ammo=CapturePlayerWeaponAmmo(&v,{},0);
            if (!ammo.available || ammo.reloading || v.loadedShells>=v.firearm.capacity) return false;
            v.loadedShells=std::min<int>(v.firearm.capacity,v.loadedShells+count);
            return true;
        });
        creatorScripts_.SetPlayerHealthChange([this](float amount) {
            if (!player_.IsSpawned() || combatState_.playerDead) return false;
            ApplyZoneHealth(amount);
            return true;
        });
        creatorScripts_.SetHurtFeedbackApi([this](float amount,std::optional<float> bearing,std::string& error){
            if(!player_.IsSpawned()||combatState_.playerDead){error="No live player for hurt feedback.";return false;}
            combatState_.hurt.Damage(amount,combatState_.playerMaxHealth,bearing);return true;
        },[this]{combatState_.hurt.Reset();});
        creatorScripts_.SetWorldMapApi([this](bool open,std::string& error){return SetWorldMapOpen(open,error);},[this]{return worldMapOpen_;});
        creatorScripts_.SetWeaponAmmoProvider([this]{
            if(!player_.IsSpawned())return bridge::PlayerWeaponAmmo{};
            return CapturePlayerWeaponAmmo(&playerViewAnimation_,
                activeWeaponSlot_<slotNames_.size()?slotNames_[activeWeaponSlot_]:std::string{},
                CurrentNumberedWeapon()<numberedWeapons_.size()?unsigned(CurrentNumberedWeapon()+1):0);
        });
        LoadInventoryAuthoredScreen();
        if (!creatorScripts_.StartSceneFromCompanion(
                startupResult_.startupScenePath,
                startupResult_.project.projectId,
                scenes_.GetScene(),
                startupResult_.project.rootPath,
                error))
        {
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error, "RuntimeApplication.cpp:SyncCreatorScriptsForScene",
                "script.start.failed", error);
            wi::backlog::post(
                "Renegade Runtime: governed creator scripts could not start: " +
                    error,
                wi::backlog::LogLevel::Error);
            return;
        }

        if (!zoneContacts_.empty() && !zoneEffects_.identities.Build(activeScene,error))
            diagnosticService_.Record(bridge::DiagnosticSeverity::Error,"runtime.zone","zone.identity",error);
        std::unordered_map<bridge::StableId, std::vector<std::string>> owners;
        for (const auto& preset : bridge::zones::Presets)
            for (const auto& owner : creatorScripts_.EntityOwnersForSource(preset.source))
                owners[owner].push_back(preset.source);
        for (auto& contact : zoneContacts_)
        {
            bridge::zones::Definition zone;
            if (!bridge::zones::Read(activeScene,contact.id,zone)) continue;
            const auto it=owners.find(bridge::PersistentEntityId(activeScene,contact.id));
            if (it!=owners.end())
                contact.scripted=std::find(it->second.begin(),it->second.end(),bridge::zones::ScriptPath(zone.behaviour))!=it->second.end();
            if (contact.scripted && zone.behaviour==bridge::zones::Behaviour::Encounter)
            {
                const auto group=zoneEffects_.identities.Resolve(zone.target);
                if (group!=wi::ecs::INVALID_ENTITY)
                    for (size_t i=0; i<activeScene.characters.GetCount(); ++i) {
                        const auto npc=activeScene.characters.GetEntity(i);
                        if (npc!=player_.entity && (npc==group || activeScene.Entity_IsDescendant(npc,group)))
                            activeScene.characters[i].SetActive(false);
                    }
            }
        }
        if (!zoneArrivalMarker_.empty()) {
            const auto marker=activeScene.Entity_FindByName(zoneArrivalMarker_);
            const auto* t=activeScene.transforms.GetComponent(marker);
            if (!t) error="Arrival marker missing: "+zoneArrivalMarker_;
            else {
                XMFLOAT3 forward;
                XMStoreFloat3(&forward,XMVector3Rotate(XMVectorSet(0,0,1,0),t->GetRotationV()));
                MovePlayerToZone({t->GetPosition(),std::atan2(forward.x,forward.z)},error);
            }
            if (!error.empty()) diagnosticService_.Record(bridge::DiagnosticSeverity::Warning,"runtime.zone","zone.arrival",error);
            zoneArrivalMarker_.clear();
        }

        // StartScene/BeginScene intentionally clears diagnostics for the new
        // Level generation. Reset the publication cursor only after that
        // successful transition so every new instance failure is surfaced.
        reportedScriptDiagnostics_ = 0;
        if (paused_)
            creatorScripts_.Pause();

        ReportCreatorScriptDiagnostics();
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info,
            "runtime.script", "script.scene.started",
            "Governed creator Lua started " +
                std::to_string(creatorScripts_.ActiveInstanceCount()) +
                " script instance(s)");
        wi::backlog::post(
            "Renegade Runtime: governed creator Lua started " +
                std::to_string(creatorScripts_.ActiveInstanceCount()) +
                " script instance(s) for the active Level.",
            wi::backlog::LogLevel::Default);
    }

    void RuntimeApplication::StopCreatorScripts() noexcept
    {
        creatorScripts_.SetGroundImpact({});
        creatorScripts_.SetAmmoPickup({});
        creatorScripts_.SetPlayerHealthChange({});
        creatorScripts_.SetHurtFeedbackApi({},{});
        worldMapOverlay_.Reset(renderer_);worldMapOpen_=false;worldMapCloseRequested_=false;
        minimapCameras_.Reset(scenes_.GetScene());actorNavigationTargets_.clear();
        if (creatorScripts_.IsRunning())
            creatorScripts_.StopScene();
        // Release all live script bindings before destroying inventory authority.
        ResetInventoryAuthoredScreen();
        inventoryUiGateway_.reset();
        inventorySelection_.Reset();
        inventoryUiStatus_.clear();
        inventorySession_.Reset();
        creatorScripts_.SetInventoryGatewayProvider({});
        creatorScripts_.SetDialogueApi({});creatorScripts_.SetWorldMapApi({},{});
        creatorScripts_.SetWeaponAmmoProvider({});
        dialogue_.SetLifecycleSink({});
        renderer_.SetInteractionPrompt({});
        ReportCreatorScriptDiagnostics();
        scriptSceneRevision_ = 0;
    }

    void RuntimeApplication::ReportCreatorScriptDiagnostics()
    {
        const auto& diagnostics = creatorScripts_.Diagnostics();
        while (reportedScriptDiagnostics_ < diagnostics.size())
        {
            const auto& diagnostic =
                diagnostics[reportedScriptDiagnostics_++];
            std::string message =
                "Renegade creator Lua [" + diagnostic.scriptInstanceId + "] ";
            if (!diagnostic.sourcePath.empty())
                message += diagnostic.sourcePath + " ";
            if (!diagnostic.callback.empty())
                message += "(" + diagnostic.callback + ") ";
            message += diagnostic.message;
            diagnosticService_.Record(
                diagnostic.disabledInstance
                    ? bridge::DiagnosticSeverity::Error
                    : bridge::DiagnosticSeverity::Info,
                "runtime.script", diagnostic.callback.empty()
                    ? "script.diagnostic" : "script." + diagnostic.callback,
                message);
            wi::backlog::post(
                message,
                diagnostic.disabledInstance
                    ? wi::backlog::LogLevel::Error
                    : wi::backlog::LogLevel::Default);
        }
    }

    bool RuntimeApplication::LoadGameplayInput(std::string& error)
    {
        if (bridge::ReadGameplayInputMap(
                startupResult_.project.rootPath, inputMap_, error))
        {
            error.clear();
            return true;
        }

        if (startupResult_.packageRelativeLaunch)
        {
            const std::string declaration =
                "data:" +
                std::string(bridge::GameplayInputDocumentRelativePath);
            const bool governedInputMap =
                std::find(
                    startupResult_.project.alwaysInclude.begin(),
                    startupResult_.project.alwaysInclude.end(),
                    declaration) != startupResult_.project.alwaysInclude.end();

            if (governedInputMap)
            {
                error = "Packaged Runtime requires '" +
                    std::string(bridge::GameplayInputDocumentRelativePath) +
                    "' in the dependency closure. " + error;
                return false;
            }

            inputMap_ = bridge::MakeDefaultGameplayInputMap();
            wi::backlog::post(
                "Renegade Runtime: legacy packaged project has no gameplay input-map declaration; using the accepted Gate 1 defaults.",
                wi::backlog::LogLevel::Default);
            error.clear();
            return true;
        }

        bool created = false;
        if (!bridge::EnsureGameplayInputMap(
                startupResult_.project.rootPath,
                inputMap_,
                created,
                error))
        {
            return false;
        }
        if (created)
        {
            wi::backlog::post(
                "Renegade Runtime: created the project gameplay input-map with Gate 1 defaults.",
                wi::backlog::LogLevel::Default);
        }
        error.clear();
        return true;
    }

    void RuntimeApplication::SetPaused(const bool paused) noexcept
    {
        manualPauseRequested_ = paused;
        RefreshEffectivePause();
    }

    void RuntimeApplication::RefreshUiComposition()
    {
        if (!screenPresenter_->IsLoaded()) uiComposition_.ClearPrimary();
        if(!hudSession_.IsLoaded())uiComposition_.ClearHud();
        const bool wasHudVisible=uiComposition_.IsHudVisible();
        std::string error;
        (void)uiComposition_.RefreshFocusAvailability(screenPresenter_->IsLoaded() && screenController_->HasFocus(),
            hudSession_.IsLoaded() && hudSession_.Controller()->HasFocus(),error);
        if(!uiComposition_.SetHudUnderlayAllowed(uiComposition_.Resolve().hudUnderlayAllowed,error))
            wi::backlog::post("Renegade Runtime HUD composition: "+error,wi::backlog::LogLevel::Error);
        const auto state = uiComposition_.Resolve();
        uiPauseRequested_ = state.gameplayPauseRequested;
        const bool inventoryOwnsInput=inventoryOverlayOpen_ &&
            inventoryScreenPresenter_->IsLoaded();
        screenPresenter_->SetInputEnabled(
            !worldMapOpen_ && !inventoryOwnsInput && uiComposition_.PrimaryAcceptsInput());
        if(hudSession_.IsLoaded())
        {
            hudSession_.Presenter()->SetInputEnabled(
                !worldMapOpen_ && !inventoryOwnsInput && uiComposition_.HudAcceptsInput());
            hudSession_.Presenter()->SetPresentationVisible(!worldMapOpen_ && uiComposition_.IsHudVisible());
        }
        if(wasHudVisible!=uiComposition_.IsHudVisible())RefreshUiBindingSources();
        if(uiDrawOrder_!=state.drawOrder)
        {
            screenPresenter_->DetachPresentation(renderer_);
            if(hudSession_.IsLoaded())hudSession_.Presenter()->DetachPresentation(renderer_);
            for(auto item=state.drawOrder.rbegin();item!=state.drawOrder.rend();++item)
            {
                if(*item==uiComposition_.PrimaryIdentity())screenPresenter_->AttachPresentation(renderer_);
                else if(*item==uiComposition_.HudIdentity() && hudSession_.IsLoaded())
                    hudSession_.Presenter()->AttachPresentation(renderer_);
            }
            uiDrawOrder_=state.drawOrder;
            RefreshUiBindingSources();
        }
        RefreshEffectivePause();
        if (worldMapOpen_ || dialogue_.Active() || inventoryOwnsInput) wi::input::HidePointer(false);
        else if (state.cursor == bridge::ScreenCursorPolicy::Show) wi::input::HidePointer(false);
        else if (state.cursor == bridge::ScreenCursorPolicy::Hide) wi::input::HidePointer(true);
    }

    void RuntimeApplication::RefreshEffectivePause() noexcept
    {
        renderer_.SetPauseOverlayVisible(manualPauseRequested_ && !uiPauseRequested_ && !worldMapOpen_);
        renderer_.SetLevelComplete(directLevelWon_);
        const bool paused = directLevelWon_ || manualPauseRequested_ || uiPauseRequested_;
        if (paused_ == paused)
            return;

        if (paused)
        {
            physicsSimulationBeforePause_ = wi::physics::IsSimulationEnabled();
            wi::physics::SetSimulationEnabled(false);
        }
        else
        {
            wi::physics::SetSimulationEnabled(physicsSimulationBeforePause_);
        }
        paused_ = paused;
        impactAudio_.SetPaused(paused_);
        renderer_.SetPaused(paused_);
        bridge::SetSceneAudioPaused(
            scenes_.GetScene(), paused_, audioPauseState_);
        if (paused_)
            creatorScripts_.Pause();
        else
            creatorScripts_.Resume();
        ReportCreatorScriptDiagnostics();
        wi::backlog::post(
            paused_
                ? "Renegade Runtime: play session paused."
                : "Renegade Runtime: play session resumed.",
            wi::backlog::LogLevel::Default);
        ++evidenceRevision_;
    }


    bool RuntimeApplication::ResolveQuickSaveSceneId(
        std::string& sceneId,std::string& error) const
    {
        sceneId.clear();
        const auto& playable=pausedSaveFlow_ ? *pausedSaveFlow_ : flow_;
        const auto* node=playable.CurrentNode();
        const bool canSaveLevel=startupResult_.startupFlowPath.empty() ||
            (flowStarted_ && node && node->kind==bridge::FlowNodeKind::Level);
        if (gameSaveLocalAppData_.empty() ||
            !player_.IsSpawned() || !canSaveLevel ||
            startupResult_.startupScenePath.empty() ||
            scenes_.CurrentPath().empty()) {
            error="Save requires an active playable level.";
            return false;
        }
        std::error_code ec;
        if (!std::filesystem::equivalent(
                std::filesystem::u8path(startupResult_.startupScenePath),
                std::filesystem::u8path(scenes_.CurrentPath()),ec) || ec) {
            error="Quick save cannot cross scene changes.";
            return false;
        }
        const auto metadataPath=startupResult_.startupScenePath+".rmeta";
        bridge::DocumentEnvelope metadata;
        if (!bridge::ReadDocumentEnvelope(metadataPath,metadata,error) ||
            metadata.documentType!="scene" ||
            metadata.projectId!=startupResult_.project.projectId ||
            !bridge::IsValidStableId(metadata.documentId)) {
            if (error.empty())error="The active scene has no valid scene identity.";
            return false;
        }
        if (node && node->kind==bridge::FlowNodeKind::Level && node->sceneAssetId!=metadata.documentId) {
            error="Player and saved Story Flow level differ.";
            return false;
        }
        sceneId=metadata.documentId;
        error.clear();
        return true;
    }
    void RuntimeApplication::RestoreEquipmentCatalogue(const bridge::InventoryService& inventory)
    {
        for (const auto& [id,definition]:inventory.ItemDefinitions()) {
            if (definition.equipmentAssetId.empty() || bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,id)) continue;
            bridge::InventoryAuthoringItem item;
            item.id=id;item.name=definition.name;item.kind=bridge::InventoryItemKind::Equipment;
            item.equipmentAssetId=definition.equipmentAssetId;item.maximumStack=definition.maximumStack;
            item.weightPerUnit=definition.weightPerUnit;
            runtimeItemCatalogue_.items.push_back(std::move(item));
            runtimeItemCatalogueLoaded_=true;
        }
    }

    void RuntimeApplication::RestoreCampaignCombat(const RuntimeGameSaveState& saved)
    {
        // A Load action may run between frames, before the new level has its combat records.
        SyncCharacterCombatForScene();
        const auto& scene = scenes_.GetScene();
        for (auto& actor : combatState_.characters) {
            const auto* character = scene.characters.GetComponent(actor.entity);
            if (character && character->health <= 0) {
                actor.health = 0;
                actor.dead = true;
            }
        }
        combatState_.hurt.Reset();
        combatState_.playerMaxHealth = saved.playerMaxHealth;
        combatState_.playerHealth = saved.playerHealth;
        combatState_.playerDead = saved.playerDead;
    }

    bool RuntimeApplication::RestoreCampaignArrival(const std::string& sceneId,std::string& error)
    {
        const auto& prior=visitedLevels_.at(departingLevel_);
        bridge::InventoryService carried;
        if (carried.RestoreSnapshot(prior.inventoryBytes)!=bridge::InventoryResult::Success) {
            error="Cannot open the departing player inventory.";return false;
        }
        auto* live=inventorySession_.Inventory();
        auto destination=*live;
        const auto visit=visitedLevels_.find(sceneId);
        if (visit!=visitedLevels_.end() && destination.RestoreSnapshot(visit->second.inventoryBytes)!=
                bridge::InventoryResult::Success) {error="Cannot restore this level's inventory.";return false;}
        std::map<std::string,std::string> renamed;
        if (destination.RestoreCampaignPlayer(carried,renamed)!=bridge::InventoryResult::Success) {
            error="Backpack and destination inventory are incompatible.";return false;
        }
        std::map<std::string,int> ammo;
        auto copyAmmo=[&](const RuntimeGameSaveState& state,const bridge::InventoryContainer* bag,bool player) {
            if (!bag || state.inventoryEquipmentBytes.empty()) return;
            const auto equipment=nlohmann::json::parse(state.inventoryEquipmentBytes);
            const auto& counts=equipment.at("ammo");
            for (const auto& stack:bag->stacks) {
                if (!counts.contains(stack.instanceId)) continue;
                const auto count=counts.at(stack.instanceId).get<int>();
                if (count<0 || count>100000) throw std::runtime_error("Invalid saved ammunition.");
                const auto moved=renamed.find(stack.instanceId);
                ammo[player || moved==renamed.end()?stack.instanceId:moved->second]=count;
            }
        };
        try {
            copyAmmo(prior,carried.FindContainer("player"),true);
            if (visit!=visitedLevels_.end()) {
                bridge::InventoryService archived;
                if (archived.RestoreSnapshot(visit->second.inventoryBytes)!=bridge::InventoryResult::Success)
                    return false;
                for (const auto& [id,local]:archived.AllContainers())
                    if (id!="player") copyAmmo(visit->second,&local,false);
            }
        } catch (const std::exception& e) {error=e.what();return false;}
        if (visit!=visitedLevels_.end() && !worldPickups_.RestoreRuntimeState(scenes_.GetScene(),
                startupResult_.project.projectId,sceneId,visit->second.retiredWorldBytes,error,false,&destination))
            return false;
        if (!inventorySession_.RestoreRuntimeState(destination.SerializeSnapshot(),error)) return false;
        characterGibs_.RestoreDeadCharacters(scenes_.GetScene());
        RestoreEquipmentCatalogue(destination);
        inventoryWeaponAmmo_=std::move(ammo);
        if (!RestoreNumberedWeapons(prior,error)) return false;
        RestoreCampaignCombat(prior);
        return true;
    }

    bool RuntimeApplication::RestoreNumberedWeapons(const RuntimeGameSaveState& saved,std::string& error)
    {
        checkedInventoryRevision_=0;
        if (saved.inventoryEquipmentBytes.empty()) {
            CheckInventoryWeaponOwnership();
            return true;
        }
        try {
            const auto doc=nlohmann::json::parse(saved.inventoryEquipmentBytes);
            if (!doc.contains("numbered")) {
                CheckInventoryWeaponOwnership();
                const auto active=doc.at("active").get<std::string>();
                if (active.empty()) return true;
                const auto* stack=FindPlayerWeaponStack(active);
                if (stack && EquipInventoryWeapon(*stack)) return true;
                error="Cannot equip the saved weapon.";return false;
            }
            decltype(numberedWeapons_) restored{};
            const auto& rows=doc.at("numbered");
            if (!rows.is_array() || rows.size()!=restored.size())
                throw std::runtime_error("Invalid saved weapon slots.");
            const auto selected=doc.at("selected").get<unsigned>();
            std::set<std::string> tokens;
            for (size_t i=0;i<restored.size();++i) {
                if (rows[i].is_null()) continue;
                auto& slot=restored[i];
                slot.equipment=rows[i].at("equipment").get<std::string>();
                slot.instance=rows[i].at("instance").get<std::string>();
                slot.name=rows[i].at("name").get<std::string>();
                slot.rounds=rows[i].at("rounds").get<int>();
                if (!bridge::IsValidStableId(slot.equipment) || slot.rounds < -1 || slot.rounds>100000 ||
                    !tokens.insert(slot.Token()).second) throw std::runtime_error("Invalid saved weapon slot.");
                if (!slot.instance.empty()) {
                    const auto* stack=FindPlayerWeaponStack(slot.instance);
                    const auto* item=stack?bridge::FindInventoryAuthoringItem(runtimeItemCatalogue_,stack->definitionId):nullptr;
                    if (!item || item->equipmentAssetId!=slot.equipment)
                        throw std::runtime_error("Weapon slot does not match its backpack item.");
                }
            }
            if (selected>restored.size() || (selected && restored[selected-1].equipment.empty()))
                throw std::runtime_error("Invalid active weapon slot.");
            numberedWeapons_=restored;
            if (selected) {
                if (!SelectNumberedWeapon(selected-1))
                    throw std::runtime_error("Cannot equip the saved numbered weapon.");
                const auto rounds=restored[selected-1].rounds;
                if (rounds>=0) playerViewAnimation_.loadedShells=std::min(rounds,int(playerViewAnimation_.firearm.capacity));
            }
            if (!selected) SelectUnarmed();
            numberedWeapons_=std::move(restored);
            return true;
        } catch (const std::exception& ex) {error=ex.what();return false;}
    }

    bool RuntimeApplication::SaveQuickGame(std::string& error,unsigned slot)
    {
        std::string sceneId;
        if (!ResolveQuickSaveSceneId(sceneId,error))return false;
        RuntimeGameSaveState state;
        if (!CaptureLevelProgress(sceneId,state,error)) return false;
        const auto& playable=pausedSaveFlow_ ? *pausedSaveFlow_ : flow_;
        if (flowStarted_ && playable.CurrentNode()) {
            auto levels=nlohmann::json::object();
            for (const auto& [id,visit]:visitedLevels_) {
                if (id!=sceneId) levels[id]={{"inventory",visit.inventoryBytes},{"world",visit.retiredWorldBytes},
                    {"equipment",visit.inventoryEquipmentBytes}};
            }
            state.campaignBytes=nlohmann::json{{"flow",playable.Document().envelope.documentId},
                {"node",playable.CurrentNode()->id},{"state",playable.State()},{"levels",std::move(levels)},
                {"level",playable.CurrentNode()->name},{"time",std::time(nullptr)}}.dump();
        }
        const auto saveId=startupResult_.saveDataId.empty()
            ? state.projectId:startupResult_.saveDataId;
        return RuntimeGameSaveSlot::WriteQuick(gameSaveLocalAppData_,
            saveId,state,error,slot);
    }
    bool RuntimeApplication::CaptureLevelProgress(const std::string& sceneId,RuntimeGameSaveState& state,
        std::string& error)
    {
        const auto* transform=scenes_.GetScene().transforms.GetComponent(player_.entity);
        if (!transform) {error="Player transform is unavailable.";return false;}
        state.projectId=startupResult_.project.projectId;
        state.sceneId=sceneId;
        state.dialogueBytes=bridge::EncodeDialogueMemory(dialogue_.Memory());
        if (!inventorySession_.Enabled())state.inventoryBytes=bridge::InventoryService{}.SerializeSnapshot();
        if ((inventorySession_.Enabled() && !inventorySession_.CaptureRuntimeState(state.inventoryBytes,error)) ||
            !worldPickups_.CaptureRuntimeState(state.projectId,sceneId,
                                              state.retiredWorldBytes,error,&scenes_.GetScene()))
            return false;
        CheckInventoryWeaponOwnership();
        RememberWeaponRounds();
        if (authoredWeaponSlots_ || !inventoryWeaponInstance_.empty() || !inventoryWeaponAmmo_.empty() ||
            std::any_of(numberedWeapons_.begin(),numberedWeapons_.end(),[](const auto& item){return !item.equipment.empty();})) {
            const auto index=std::max<std::size_t>(1,authoredWeaponSlots_);
            auto ammo=inventoryWeaponAmmo_;
            if (index<slotAmmo_.size() && !inventoryWeaponInstance_.empty())
                ammo[inventoryWeaponInstance_]=activeWeaponSlot_==index?playerViewAnimation_.loadedShells:slotAmmo_[index];
            nlohmann::json stored=nlohmann::json::object();
            const auto* inv=inventorySession_.Inventory();
            if (inv) for (const auto& [id,bag]:inv->AllContainers()) {
                for (const auto& stack:bag.stacks) {
                    auto it=ammo.find(stack.instanceId);
                    if (it!=ammo.end() && it->second>=0) stored[stack.instanceId]=it->second;
                }
            }
            const auto current=CurrentNumberedWeapon();
            const auto selected=current<numberedWeapons_.size()?current+1:0;
            auto numbered=nlohmann::json::array();
            for (const auto& slot:numberedWeapons_) {
                if (slot.equipment.empty()) numbered.push_back(nullptr);
                else numbered.push_back({{"equipment",slot.equipment},{"instance",slot.instance},
                    {"rounds",slot.rounds},{"name",slot.name}});
            }
            state.inventoryEquipmentBytes=nlohmann::json{{"ammo",stored},
                {"active",selected?numberedWeapons_[current].instance:std::string{}},
                {"numbered",std::move(numbered)},{"selected",selected}}.dump();
        }
        state.playerHealth=combatState_.playerHealth;
        state.playerMaxHealth=combatState_.playerMaxHealth;
        state.playerDead=combatState_.playerDead;
        const auto position=transform->GetPosition();
        state.playerX=position.x;state.playerY=position.y;state.playerZ=position.z;
        state.playerYaw=player_.yaw;state.playerPitch=player_.pitch;
        return true;
    }
    bool RuntimeApplication::LoadQuickGame(std::string& error,unsigned slot)
    {
        std::string sceneId;
        const auto projectId=startupResult_.project.projectId;
        const auto saveId=startupResult_.saveDataId.empty()
            ? projectId:startupResult_.saveDataId;
        RuntimeGameSaveState state;
        if (!RuntimeGameSaveSlot::ReadProjectQuick(gameSaveLocalAppData_,saveId,projectId,state,error,slot))
            return false;
        std::map<std::string,RuntimeGameSaveState> visits;
        RuntimeFlowController savedFlow;
        bridge::FlowStepResult savedStep;
        if (!state.campaignBytes.empty()) {
            if (!savedFlow.Initialize(initialBootstrapResult_,error)) return false;
            try {
                const auto campaign=nlohmann::json::parse(state.campaignBytes);
                if (campaign.at("flow").get<std::string>()!=savedFlow.Document().envelope.documentId) {
                    error="This save belongs to a different Story Flow.";
                    return false;
                }
                const auto levels=campaign.value("levels",nlohmann::json::object());
                if (!levels.is_object()) {error="Invalid saved level history.";return false;}
                for (const auto& entry:levels.items()) {
                    auto& visit=visits[entry.key()];
                    visit.projectId=projectId;visit.sceneId=entry.key();
                    visit.inventoryBytes=entry.value().at("inventory").get<std::string>();
                    visit.retiredWorldBytes=entry.value().at("world").get<std::string>();
                    visit.inventoryEquipmentBytes=entry.value().at("equipment").get<std::string>();
                    bridge::InventoryService check;
                    if (!ValidateRuntimeGameSaveState(visit,error) ||
                        check.RestoreSnapshot(visit.inventoryBytes)!=bridge::InventoryResult::Success) {
                        error="A saved level has invalid campaign inventory or world data.";
                        return false;
                    }
                }
                savedStep=savedFlow.RestoreLevel(campaign.at("node").get<std::string>(),state.sceneId,
                    campaign.at("state").get<std::unordered_map<std::string,std::string>>());
                if (!savedStep.succeeded) {error=savedStep.message;return false;}
            } catch (const std::exception& ex) {error=ex.what();return false;}
            sceneId=state.sceneId;
        } else if (!ResolveQuickSaveSceneId(sceneId,error) || sceneId!=state.sceneId ||
                   (!startupResult_.startupFlowPath.empty() &&
                    !SupportsSingleLevelQuickSave(flow_.Document(),flow_.CurrentNode()))) {
            error="This legacy save must be opened from its original level.";
            return false;
        }
        bridge::DialogueMemory restoredDialogue;
        if(!state.dialogueBytes.empty()&&!bridge::DecodeDialogueMemory(state.dialogueBytes,restoredDialogue,error))return false;
        // Verify all inventory bytes without touching the gameplay inventory
        // or invalidating any script-gateway pointers.
        bridge::InventoryService validation;
        if(validation.RestoreSnapshot(state.inventoryBytes)!=
                bridge::InventoryResult::Success) {
            error="Quick save inventory snapshot cannot be restored.";
            return false;
        }
        std::map<std::string,int> savedAmmo;
        std::string activeInventoryWeapon;
        if (!state.inventoryEquipmentBytes.empty()) {
            try {
                const auto doc=nlohmann::json::parse(state.inventoryEquipmentBytes);
                savedAmmo=doc.at("ammo").get<decltype(savedAmmo)>();
                activeInventoryWeapon=doc.at("active").get<std::string>();
                std::set<std::string> valid;
                bool activeOwned=activeInventoryWeapon.empty();
                for (const auto& [id,bag]:validation.AllContainers()) {
                    for (const auto& stack:bag.stacks) {
                        const auto* item=validation.FindDefinition(stack.definitionId);
                        if (!item || !bridge::IsValidStableId(item->equipmentAssetId)) continue;
                        valid.insert(stack.instanceId);
                        if (id=="player" && stack.instanceId==activeInventoryWeapon) activeOwned=true;
                    }
                }
                if (!activeOwned) throw std::runtime_error("Equipped stack is missing from the saved backpack.");
                for (const auto& [id,count]:savedAmmo)
                    if (!valid.count(id) || count<0 || count>100000) throw std::runtime_error("Invalid saved weapon ammunition.");
                if (!activeInventoryWeapon.empty() && !savedAmmo.count(activeInventoryWeapon))
                    throw std::runtime_error("Saved weapon is missing ammunition state.");
            } catch (const std::exception& ex) {error=ex.what();return false;}
        }
        // Reload the authored scene first: an earlier quick save can legitimately
        // include pickups that were collected after the save was written.
        const XMFLOAT3 savedPosition(state.playerX,state.playerY,state.playerZ);
        restoringBackpack_=validation.FindContainer("player")!=nullptr;
        const bool reopened=ResetPlaySession(error,&savedPosition,savedStep.succeeded?&savedFlow:nullptr,
                                            savedStep.succeeded?&savedStep:nullptr);
        restoringBackpack_=false;
        if (!reopened) return false;
        if((!inventorySession_.Enabled() && state.inventoryBytes!=bridge::InventoryService{}.SerializeSnapshot()) || !player_.IsSpawned()) {
            error="Quick load could not reopen the saved inventory/Player.";
            return false;
        }
        if(!worldPickups_.RestoreRuntimeState(scenes_.GetScene(),
                projectId,sceneId,state.retiredWorldBytes,error,true,
                &validation))
            return false; // no world changes if saved object IDs conflict
        // World recreation may require GPU allocation; perform that part
        // first after a dry-run, while inventory is still untouched. Only
        // commit inventory after the complete saved world has been restored.
        if(!worldPickups_.RestoreRuntimeState(scenes_.GetScene(),
                projectId,sceneId,state.retiredWorldBytes,error,false,
                &validation))
            return false;
        if(inventorySession_.Enabled() && !inventorySession_.RestoreRuntimeState(state.inventoryBytes,error))
            return false;
        characterGibs_.RestoreDeadCharacters(scenes_.GetScene());
        visitedLevels_=std::move(visits);
        RestoreEquipmentCatalogue(validation);
        inventoryWeaponAmmo_=std::move(savedAmmo);
        if (!RestoreNumberedWeapons(state,error)) return false;
        player_.yaw=state.playerYaw;player_.pitch=state.playerPitch;
        dialogue_.Memory()=std::move(restoredDialogue);
        RestoreCampaignCombat(state);
        inventoryOverlayRevision_=0;
        inventoryPagedDirty_=true;
        error.clear();
        return true;
    }

    bool RuntimeApplication::ResetPlaySession(std::string& error, const XMFLOAT3* savedPosition,
        RuntimeFlowController* savedFlow, const bridge::FlowStepResult* savedStep)
    {
        pausedSaveFlow_.reset();visitedLevels_.clear();departingLevel_.clear();
        dialogue_.Reset(renderer_);
        if(!LoadGameplayAttributes(error))return false;
        uiComposition_.ClearPrimary();
        uiComposition_.ClearHud();hudSession_.Reset(renderer_);locationOverlay_.Reset(renderer_);hudSelection_.LeaveLevel();
        hudContextEvents_.LeaveLevel();
        hudLevelKey_.clear();hudAppliedSelectionRevision_=0;
        uiDrawOrder_.clear();pendingHudActions_.clear();pendingActions_.clear();
        pendingScreenExit_.reset();pendingEnterOverride_.reset();
        pendingHudSwitch_.reset();hudFailedRevision_.reset();hudExitRequested_=false;hudTransitionError_.clear();
        uiPauseRequested_ = false;
        uiSnapshotPublisher_.Stop();
        uiLivePublishedMs_=0;
        diagnosticService_.SetState("ui_live_binding",{{"available",false}});
        uiPublisherStarted_ = false;
        uiGameplayRevision_ = 0;
        uiBindingCpuTiming_.Reset();
        uiBindingSources_.clear();
        uiBindingDiagnostic_.clear();
        if (creatorScripts_.IsRunning())
            creatorScripts_.ResetScene();
        ReportCreatorScriptDiagnostics();
        scriptSceneRevision_ = 0;
        SetPaused(false);
        DespawnRuntimePlayerViewRig(scenes_.GetScene(), playerViewRig_);
        for(auto& slot:preparedWeapons_)
            for(auto entity:slot.entities)scenes_.GetScene().Entity_Remove(entity,false);
        weaponEffects_={};
        preparedWeapons_.clear();
        bridge::DespawnRuntimePlayer(scenes_.GetScene(), player_);
        player_ = {};
        playerSettings_ = {};
        playerEquipment_ = {};
        pendingProjectileShots_.clear();
        impactAudio_.StopVoices();
        heldFireball_.Reset(scenes_.GetScene());
        channelVisual_.Reset(scenes_.GetScene());channel_.Reset();channelScorchTrail_.Reset();lightningStorm_.Reset(scenes_.GetScene());lightningColumnReview_.Reset(scenes_.GetScene());lightningStormCastLatch_=false;
        projectileVisuals_.Reset(scenes_.GetScene());
        projectiles_.Reset();
        burning_.Reset(scenes_.GetScene());
        playerSceneRevision_ = 0;
        audioSceneRevision_ = 0;
        audioPauseState_ = {};
        pendingActions_.clear();
        screenPresenter_->Reset(renderer_);
        flow_ = RuntimeFlowController{};
        flowStarted_ = false;

        startupResult_ = initialBootstrapResult_;
        startupResult_.lastActionId.clear();
        startupResult_.lastActionWidgetId.clear();
        startupResult_.lastActionInput.clear();
        startupResult_.lastActionCode.clear();
        startupResult_.lastActionMessage.clear();
        startupResult_.lastActionSequence = 0;
        startupResult_.screenLoaded = false;
        startupResult_.screenWasLoaded = false;
        startupResult_.flowTrace.clear();
        startupResult_.flowNodeId.clear();
        startupResult_.flowNodeName.clear();
        startupResult_.flowEntry.clear();
        startupResult_.flowTerminalAction = bridge::FlowTerminalAction::None;

        // On every reset restore governed action registration irrespective of
        // whether the project enters through a legacy startup Screen or Flow.
        if (!ConfigureActions(error))
        {
            startupResult_.succeeded=false;
            startupResult_.code=RuntimeBootstrapCode::ScreenLoadFailed;
            startupResult_.message="Could not reset Runtime actions: "+error;
            ++evidenceRevision_;
            return false;
        }
        if (savedFlow && savedStep) {
            flow_=std::move(*savedFlow);
            startupResult_.flowDocumentId=flow_.Document().envelope.documentId;
            if (!flow_.ApplyStep(scenes_,startupResult_,*savedStep,error)) return false;
            flowStarted_=true;
        }
        else if (!startupResult_.startupScreenPath.empty())
        {
            if (!LoadStartupScreen(error))
            {
                startupResult_.succeeded = false;
                startupResult_.code = RuntimeBootstrapCode::ScreenLoadFailed;
                startupResult_.message =
                    "Could not reset project Runtime screen: " + error;
                ++evidenceRevision_;
                return false;
            }
            startupResult_.succeeded = true;
            startupResult_.code = RuntimeBootstrapCode::Success;
            startupResult_.screenLoaded = true;
            startupResult_.screenWasLoaded = true;
            startupResult_.message = "Reset Runtime to the project startup screen.";
        }
        else if (!startupResult_.startupFlowPath.empty())
        {
            startupResult_ = LoadRuntimeProjectFlow(
                scenes_, flow_, std::move(startupResult_));
            flowStarted_ = startupResult_.succeeded;
            if (!startupResult_.succeeded)
            {
                error = startupResult_.message;
                ++evidenceRevision_;
                return false;
            }
            const auto* current = flow_.CurrentNode();
            if (current != nullptr && current->kind == bridge::FlowNodeKind::Screen)
            {
                if (!LoadCurrentFlowScreen(error))
                {
                    startupResult_.succeeded = false;
                    startupResult_.code = RuntimeBootstrapCode::ScreenLoadFailed;
                    startupResult_.message =
                        "Could not reset Story Flow Runtime screen: " + error;
                    ++evidenceRevision_;
                    return false;
                }
            }
        }
        else
        {
            startupResult_ =
                LoadRuntimeProjectScene(scenes_, std::move(startupResult_));
            if (!startupResult_.succeeded)
            {
                error = startupResult_.message;
                ++evidenceRevision_;
                return false;
            }
        }

        // Reset can load a Level after this frame's Character discovery.
        // Seed inactive native controllers before Wicked writes their pose back;
        // full governed Character/AI initialization still owns the next frame.
        for(const auto entity:bridge::CollectCharacters(scenes_.GetScene()))
            bridge::SyncNativeCharacterPoseFromTransform(scenes_.GetScene(),entity);
        SyncPlayerForScene(savedPosition);
        SyncAudioForScene();
        if (!screenPresenter_->IsLoaded())
            SyncCreatorScriptsForScene();
        wi::backlog::post(
            "Renegade Runtime: play session reset to its authored startup state.",
            wi::backlog::LogLevel::Default);
        error.clear();
        ++evidenceRevision_;
        return true;
    }

    bool RuntimeApplication::ConfigureActions(std::string& error)
    {
        actions_.Clear();
        if (!actions_.Register(
                bridge::RuntimeScreenPlayAction,
                [this](const RuntimeActionRequest& request)
                {
                    if (flowStarted_)
                    {
                        return RuntimeActionResult{
                            false,
                            RuntimeActionCode::AlreadyStarted,
                            request,
                            "The project Story Flow has already started.",
                        };
                    }
                    if (startupResult_.startupFlowPath.empty())
                    {
                        return RuntimeActionResult{
                            false,
                            RuntimeActionCode::ActionUnavailable,
                            request,
                            "The project does not declare a startup Story Flow.",
                        };
                    }

                    RuntimeBootstrapResult executed = LoadRuntimeProjectFlow(
                        scenes_,
                        flow_,
                        startupResult_);
                    if (!executed.succeeded)
                    {
                        return RuntimeActionResult{
                            false,
                            RuntimeActionCode::FlowStartFailed,
                            request,
                            executed.message,
                        };
                    }

                    startupResult_ = std::move(executed);
                    flowStarted_ = true;
                    return RuntimeActionResult{
                        true,
                        RuntimeActionCode::Success,
                        request,
                        "Runtime action play entered the project Story Flow.",
                    };
                },
                error))
        {
            return false;
        }

        if (!actions_.Register(
                bridge::RuntimeScreenQuitAction,
                [this](const RuntimeActionRequest& request)
                {
                    quitRequested_ = true;
                    return RuntimeActionResult{
                        true,
                        RuntimeActionCode::QuitRequested,
                        request,
                        "Runtime action quit requested normal window shutdown.",
                    };
                },
                error))
        {
            return false;
        }

        // Built-in player accessibility actions are handled by Runtime, not
        // routed as StoryFlow outcomes. They work for modal Screens and HUDs,
        // with per-user persistence shared across project launches.
        for(const auto& entry:std::initializer_list<std::pair<const char*,int>>{
            {bridge::RuntimeUiReducedMotionToggleAction,0},
            {bridge::RuntimeUiReducedMotionOnAction,1},
            {bridge::RuntimeUiReducedMotionOffAction,2}})
        {
            const int mode=entry.second;
            if(!actions_.Register(entry.first,[this,mode](const RuntimeActionRequest& request)
            {
                const bool next=mode==0?!uiAccessibility_.reducedMotion:mode==1;
                std::string failure;
                if(!ChangeReducedMotion(next,failure))
                    return RuntimeActionResult{false,RuntimeActionCode::ActionUnavailable,
                        request,"Player reduced-motion setting not saved: "+failure};
                return RuntimeActionResult{true,RuntimeActionCode::Success,request,
                    next?"Player UI reduced motion enabled.":"Player UI reduced motion disabled."};
            },error))return false;
        }
        for(const auto& entry:std::initializer_list<std::pair<const char*,int>>{
            {bridge::RuntimeUiTextScaleIncreaseAction,0},
            {bridge::RuntimeUiTextScaleDecreaseAction,1},
            {bridge::RuntimeUiTextScaleResetAction,2},
            {bridge::RuntimeUiContrastCycleAction,3},
            {bridge::RuntimeUiFocusColorCycleAction,4},
            {bridge::RuntimeUiFocusWidthCycleAction,5},
            {bridge::RuntimeUiScaleIncreaseAction,6},{bridge::RuntimeUiScaleDecreaseAction,7},
            {bridge::RuntimeUiScaleResetAction,8},{bridge::RuntimeUiTargetSizeCycleAction,9}})
        {
            const int mode=entry.second;
            if(!actions_.Register(entry.first,[this,mode](const RuntimeActionRequest& request)
            {
                auto settings=uiAccessibility_;
                auto& p=settings.presentation;
                switch(mode)
                {
                case 0:p.textScale=std::min(2.0f,p.textScale+0.25f);break;
                case 1:p.textScale=std::max(1.0f,p.textScale-0.25f);break;
                case 2:p.textScale=1;break;
                case 3:p.contrast=(p.contrast+1)%4;break;
                case 4:p.focusStyle=(p.focusStyle+1)%3;break;
                case 5:p.focusWidth=p.focusWidth>=6?1:std::min(6.0f,std::floor(p.focusWidth)+1);break;
                case 6:p.uiScale=std::min(2.0f,p.uiScale+0.25f);break;
                case 7:p.uiScale=std::max(1.0f,p.uiScale-0.25f);break;
                case 8:p.uiScale=1;break;
                case 9:p.minimumTargetSize=p.minimumTargetSize<32?32:
                    p.minimumTargetSize<44?44:p.minimumTargetSize<56?56:0;break;
                }
                std::string failure;
                if(!ChangeUiAccessibility(settings,failure))
                    return RuntimeActionResult{false,RuntimeActionCode::ActionUnavailable,request,
                        "Player UI accessibility setting not saved: "+failure};
                return RuntimeActionResult{true,RuntimeActionCode::Success,request,
                    "Player UI accessibility setting saved."};
            },error))return false;
        }
        error.clear();
        return true;
    }

    bool RuntimeApplication::LoadPrimaryScreenDocument(const bridge::ScreenDocument& authored,std::string& error)
    {
        auto document=authored;
        for (auto& widget:document.widgets) {
            const int slot=bridge::RuntimeSaveSlotIndex(widget.actionId);
            if (widget.kind!=bridge::ScreenWidgetKind::Button || slot<0) continue;
            const bool write=widget.actionId.compare(0,10,"game.save.")==0;
            const auto& projectId=startupResult_.project.projectId;
            const auto& saveId=startupResult_.saveDataId.empty()?projectId:startupResult_.saveDataId;
            RuntimeGameSaveState saved;
            std::string detail;
            const bool occupied=RuntimeGameSaveSlot::ReadProjectQuick(gameSaveLocalAppData_,
                saveId,projectId,saved,detail,static_cast<unsigned>(slot));
            if (occupied) {
                const auto campaign=nlohmann::json::parse(saved.campaignBytes,nullptr,false);
                std::string level=saved.sceneId;
                if (campaign.is_object() && campaign.contains("level") && campaign["level"].is_string())
                    level=campaign["level"].get<std::string>();
                widget.text+="  "+level;
                if (campaign.is_object() && campaign.contains("time") && campaign["time"].is_number_integer()) {
                    const auto stamp=campaign["time"].get<std::time_t>();
                    std::tm local{};
                    if (localtime_s(&local,&stamp)==0) {
                        std::ostringstream date;date<<std::put_time(&local,"  %Y-%m-%d %H:%M");
                        widget.text+=date.str();
                    }
                }
            } else widget.text+=(detail=="No readable quick save exists for this game."?"  (empty)":"  (unavailable)");
            if ((write && !pausedSaveFlow_ && !startupResult_.startupScreenPath.empty()) || (!write && !occupied)) {
                widget.enabled=false;
                // Focus traversal skips disabled controls in their authored order.
            }
        }
        if(!document.enabledInGame){error="Story Flow targets a disabled Screen.";return false;}
        bridge::ScreenDocument effective;
        auto controller=std::make_unique<RuntimeScreenController>();
        auto presenter=std::make_unique<RuntimeScreenPresenter>();
        if(!bridge::ResolveScreenTheme(startupResult_.project.rootPath,document,effective,error)||
            !controller->Initialize(effective,error))return false;
        presenter->SetReducedMotion(uiAccessibility_.reducedMotion);
        presenter->SetAccessibilitySettings(uiAccessibility_.presentation);
        if(!presenter->Load(document,startupResult_.project.rootPath,renderer_,*controller,
            [this](RuntimeActionRequest request){QueueAction(std::move(request));},error))
        {presenter->Reset(renderer_);return false;}
        if(pendingEnterOverride_&&!presenter->OverrideEnterTransition(*pendingEnterOverride_,renderer_,error))
        {presenter->Reset(renderer_);return false;}
        if(!uiComposition_.ReplacePrimary(document,controller->HasFocus(),error))
        {presenter->Reset(renderer_);return false;}
        // Both candidate addresses stay stable after ownership transfer.
        screenPresenter_->Reset(renderer_);
        screenController_=std::move(controller);screenPresenter_=std::move(presenter);
        pendingEnterOverride_.reset();
        RefreshUiComposition();error.clear();return true;
    }

    void RuntimeApplication::CancelScreenExit()
    {
        pendingScreenExit_.reset();pendingEnterOverride_.reset();
        screenPresenter_->CancelExit();
        std::string ignored;(void)uiComposition_.CancelPrimaryExit(ignored);
        RefreshUiComposition();
    }

    bool RuntimeApplication::LoadStartupScreen(std::string& error)
    {
        if (startupResult_.startupFlowPath.empty())
        {
            error = "LP03 requires play to enter a project startup Story Flow.";
            return false;
        }

        bridge::ScreenDocument document;
        if (!bridge::ReadScreenDocument(
                startupResult_.startupScreenPath,
                startupResult_.project.projectId,
                document,
                error))
        {
            return false;
        }
        if (document.envelope.documentId !=
            startupResult_.project.startupScreenId)
        {
            error = "Resolved Runtime screen document ID does not match the project manifest.";
            return false;
        }
        if(!LoadPrimaryScreenDocument(document,error))return false;
        startupResult_.screenDocumentId = document.envelope.documentId;
        const auto* focused = screenController_->FocusedWidget();
        startupResult_.screenFocusedWidgetId =
            focused == nullptr ? std::string{} : focused->id;
        error.clear();
        return true;
    }

    bool RuntimeApplication::LoadCurrentFlowScreen(std::string& error)
    {
        const auto* current = flow_.CurrentNode();
        if (!flowStarted_ || current == nullptr ||
            current->kind != bridge::FlowNodeKind::Screen)
        {
            error = "Story Flow is not currently positioned on a Screen destination.";
            return false;
        }
        if (startupResult_.startupScreenPath.empty() ||
            startupResult_.screenDocumentId != current->screenDocumentId)
        {
            error = "Story Flow Screen destination has not been resolved into Runtime state.";
            return false;
        }

        bridge::ScreenDocument document;
        if (!bridge::ReadScreenDocument(
                startupResult_.startupScreenPath,
                startupResult_.project.projectId,
                document,
                error))
        {
            return false;
        }
        if (document.envelope.documentId != current->screenDocumentId)
        {
            error = "Resolved Runtime screen document ID does not match the current Story Flow node.";
            return false;
        }
        if(!LoadPrimaryScreenDocument(document,error))return false;
        startupResult_.screenDocumentId = document.envelope.documentId;
        const auto* focused = screenController_->FocusedWidget();
        startupResult_.screenFocusedWidgetId =
            focused == nullptr ? std::string{} : focused->id;
        startupResult_.screenLoaded = true;
        startupResult_.screenWasLoaded = true;
        error.clear();
        return true;
    }

    bool RuntimeApplication::MovePlayerToZone(const ZonePose& pose, std::string& error)
    {
        auto& scene=scenes_.GetScene();
        auto* transform=scene.transforms.GetComponent(player_.entity);
        if (!transform) { error="Player has no transform."; return false; }
        if (!bridge::RequireTerrainPropDestination(scene,player_.entity,pose.position,1,error)) return false;
        transform->ClearTransform();
        transform->Translate(pose.position);
        transform->UpdateTransform();
        if (auto* body=scene.rigidbodies.GetComponent(player_.entity); body && body->physicsobject) {
            wi::physics::SetPosition(*body,pose.position);
            wi::physics::SetLinearVelocity(*body,{0,0,0});
        }
        player_.yaw=pose.yaw; player_.pitch=0;
        for (auto& c : zoneContacts_) {
            bridge::zones::Definition z;
            const auto* t=scene.transforms.GetComponent(c.id);
            if (t && bridge::zones::Read(scene,c.id,z) &&
                (z.behaviour==bridge::zones::Behaviour::Teleport || z.behaviour==bridge::zones::Behaviour::Kill) &&
                bridge::zones::Contains(z,XMLoadFloat4x4(&t->world),pose.position))
                c.suppressArrival=true;
        }
        error.clear(); return true;
    }

    void RuntimeApplication::ApplyZoneHealth(float amount)
    {
        if (combatState_.playerDead || !std::isfinite(amount)) return;
        if (amount>=0) combatState_.playerHealth=std::min(combatState_.playerMaxHealth,combatState_.playerHealth+amount);
        else { bool died=false; (void)ApplyCombatDamage(scenes_.GetScene(),combatState_,RuntimePlayerKnowledgeId,-amount,died); }
    }

    void RuntimeApplication::ApplyZoneEffect(ZoneContact& c, const bridge::zones::Definition& z, bool enter, const std::string& payload)
    {
        using B=bridge::zones::Behaviour;
        auto& effects=zoneEffects_;
        auto& scene=scenes_.GetScene();
        const auto owner=bridge::PersistentEntityId(scene,c.id);
        const auto target=effects.identities.Resolve(z.target);
        std::string error;
        auto say=[&](std::string text,float seconds) {
            auto& msgs=effects.messages;
            msgs.erase(std::remove_if(msgs.begin(),msgs.end(),[&](const auto& m){return m.owner==c.id;}),msgs.end());
            if (!text.empty()) msgs.push_back({c.id,std::move(text),seconds});
        };
        auto send=[&](std::string name,std::string info,const bridge::StableId& recipient) {
            bridge::GameplayEvent e; e.name=std::move(name); e.payload=std::move(info);
            e.senderEntityId=owner; e.targetEntityId=recipient;
            (void)creatorScripts_.EnqueueGameplayEvent(std::move(e),error);
        };
        auto markerPose=[&](wi::ecs::Entity entity,ZonePose& pose) {
            auto* t=scene.transforms.GetComponent(entity);
            if (!t) { error="Choose a destination with a transform."; return false; }
            XMFLOAT3 forward; XMStoreFloat3(&forward,XMVector3Rotate(XMVectorSet(0,0,1,0),t->GetRotationV()));
            pose={t->GetPosition(),std::atan2(forward.x,forward.z)}; return true;
        };
        switch(z.behaviour) {
        case B::Message:
            if (enter) say(payload,z.mode==1 ? -1.f : z.seconds);
            else if (z.mode==1) say("",0);
            break;
        case B::Objective:
            if (enter && !payload.empty()) {
                auto [it,fresh]=effects.objectives.emplace(payload,0);
                if (it->second<0 || (!fresh && z.mode==0)) return;
                if (z.mode==1) ++it->second;
                if (z.mode==2) it->second=-1;
                const char* status=z.mode==2 ? "complete" : z.mode==1 ? "advanced" : "started";
                say("Objective "+std::string(status)+": "+payload,4);
                send("objective."+std::string(status),payload,{});
            }
            break;
        case B::Checkpoint:
            if (enter) {
                ZonePose p;
                if (markerPose(z.target.empty()?c.id:target,p)) {
                    effects.checkpoint=p; say("Checkpoint reached",2); send("checkpoint.activated",owner,{});
                }
            }
            break;
        case B::Transition:
            if (enter) {
                const auto* node=flowStarted_ ? flow_.CurrentNode() : nullptr;
                bool route=false;
                if (node) for (const auto& link : flow_.Document().routes)
                    if (link.sourceNodeId==node->id && link.outcome==payload) route=true;
                if (!route) { error="No Story Flow route for outcome '"+payload+"'."; break; }
                if (!zoneOutcome_.empty()) return;
                zoneOutcome_=payload; zoneArrivalMarker_=z.secondary;
                QueueAction({payload,{},RuntimeInputSource::Gameplay,startupResult_.lastActionSequence+1});
            }
            break;
        case B::Teleport:
            if (enter && !c.suppressArrival) {
                ZonePose p; if (markerPose(target,p)) MovePlayerToZone(p,error);
            }
            break;
        case B::Health:
            if (z.mode>=2) c.healthRunning=enter;
            else if (enter) ApplyZoneHealth(z.mode==1 ? z.amount : -z.amount);
            break;
        case B::Kill:
            if (enter && !c.suppressArrival) {
                if (z.mode==1) ApplyZoneHealth(-combatState_.playerHealth);
                else if (MovePlayerToZone(effects.checkpoint.value_or(ZonePose{player_.spawnPosition,0}),error)) {
                    combatState_.hurt.Reset();combatState_.playerDead=false; combatState_.playerHealth=combatState_.playerMaxHealth;
                }
            }
            break;
        case B::Encounter:
            if (enter) {
                if (target==wi::ecs::INVALID_ENTITY) { error="Choose a placed enemy group or scripted spawner."; break; }
                for (size_t i=0; i<scene.characters.GetCount(); ++i) {
                    const auto npc=scene.characters.GetEntity(i);
                    if (npc!=player_.entity && (npc==target || scene.Entity_IsDescendant(npc,target))) scene.characters[i].SetActive(true);
                }
                if (!payload.empty()) send(payload,"",z.target);
            }
            break;
        case B::Dialogue:
            if (enter) {
                if (!z.target.empty() && target==wi::ecs::INVALID_ENTITY) { error="Dialogue speaker is missing."; break; }
                (void)dialogue_.ScriptApi(scene,renderer_).start(target,payload,z.secondary,error);
            }
            break;
        case B::Ambience:
        {
            auto* sound=scene.sounds.GetComponent(target);
            if (!sound || !sound->soundResource.IsValid() || !sound->soundinstance.IsValid()) {
                error="Choose a playable Sound Source."; break;
            }
            auto& stack=effects.cues;
            const auto bus=sound->soundinstance.type;
            // A local music or ambience cue can temporarily take over an existing
            // cue on the same bus. Keep its playback position throughout the fade.
            const auto authoredBus=bridge::CaptureSoundSource(scene,target).bus;
            if (enter && (authoredBus==bridge::AudioBus::Ambience || authoredBus==bridge::AudioBus::Music)) {
                for (size_t i=0; i<scene.sounds.GetCount(); ++i) {
                    const auto id=scene.sounds.GetEntity(i);
                    const auto& prior=scene.sounds[i];
                    if (id==target || prior.soundinstance.type!=bus || !prior.IsPlaying()) continue;
                    auto added=effects.fades.try_emplace(id);
                    if (added.second) {
                        added.first->second.volume=prior.volume;
                        added.first->second.originallyPlaying=true;
                    }
                }
            }
            stack.erase(std::remove_if(stack.begin(),stack.end(),[&](const auto& q){return q.owner==c.id;}),stack.end());
            if (enter) {
                auto result=effects.fades.try_emplace(target);
                if (result.second) {
                    auto& f=result.first->second; f.volume=sound->volume; f.originallyPlaying=sound->IsPlaying();
                    if (!f.originallyPlaying) sound->volume=0;
                }
                stack.push_back({c.id,target});
            }
            for (auto& item:effects.fades) {
                auto& f=item.second;
                auto* source=scene.sounds.GetComponent(item.first); if (!source) continue;
                if (source->soundinstance.type!=bus) continue;
                const auto current=std::find_if(stack.rbegin(),stack.rend(),[&](const auto& q){
                    const auto* candidate=scene.sounds.GetComponent(q.source);
                    return candidate && candidate->soundinstance.type==bus;
                });
                const bool hasZone=current!=stack.rend();
                const bool owned=std::any_of(stack.begin(),stack.end(),[&](const auto& q){return q.source==item.first;});
                f.release=!hasZone || (!owned && !f.originallyPlaying);
                const bool audible=hasZone ? current->source==item.first : f.originallyPlaying;
                f.from=source->volume; f.to=audible ? f.volume : 0; f.duration=z.seconds; f.elapsed=0;
                if (audible) source->Play();
            }
            break;
        }
        case B::Environment:
        {
            auto& stack=effects.weather;
            auto& component=scene.weathers.GetCount()?scene.weathers[0]:scene.weather;
            const auto current=bridge::CaptureWeather(component);
            if (!effects.outsideWeather) effects.outsideWeather=current;
            stack.erase(std::remove_if(stack.begin(),stack.end(),[&](const auto& q){return q.owner==c.id;}),stack.end());
            if (enter) stack.push_back({c.id,z.mode});
            const auto to=stack.empty() ? *effects.outsideWeather : bridge::MakeWeatherPreset(*effects.outsideWeather,
                bridge::WeatherPreset(std::clamp(stack.back().preset,0,3)));
            (void)effects.weatherBlend.Start(current,to,z.seconds);
            bridge::ApplyWeather(component,effects.weatherBlend.Current());
            if (scene.weathers.GetCount()) scene.weather=component;
            break;
        }
        default: return;
        }
        const std::string code=bridge::zones::EdgeEvent(z.behaviour,enter);
        diagnosticService_.Record(error.empty()?bridge::DiagnosticSeverity::Info:bridge::DiagnosticSeverity::Warning,
            "runtime.zone",code,error.empty()?owner:error);
    }

    void RuntimeApplication::StepZoneEffects(float dt)
    {
        auto& e=zoneEffects_;
        auto& scene=scenes_.GetScene();
        if (combatState_.playerDead && e.checkpoint) {
            std::string error;
            if (MovePlayerToZone(*e.checkpoint,error)) {
                combatState_.playerHealth=combatState_.playerMaxHealth;
                combatState_.hurt.Reset();combatState_.playerDead=false;
            }
        }
        e.messages.erase(std::remove_if(e.messages.begin(),e.messages.end(),[&](auto& m){
            if (m.remaining<0) return false;
            m.remaining-=dt; return m.remaining<=0;
        }),e.messages.end());
        renderer_.SetZoneMessage(e.messages.empty()?std::string{}:e.messages.back().text);
        for (auto it=e.fades.begin();it!=e.fades.end();) {
            auto& f=it->second; auto* source=scene.sounds.GetComponent(it->first);
            if (!source) { it=e.fades.erase(it); continue; }
            f.elapsed+=dt;
            const float t=f.duration>0 ? std::min(1.f,f.elapsed/f.duration) : 1.f;
            source->volume=f.from+(f.to-f.from)*t;
            if (t>=1 && f.release) {
                if (!f.originallyPlaying) source->Stop();
                source->volume=f.volume;
                if (f.originallyPlaying)
                    diagnosticService_.Record(bridge::DiagnosticSeverity::Info,"runtime.zone","zone.ambience.restored",
                        bridge::PersistentEntityId(scene,it->first)+" volume="+std::to_string(source->volume));
                it=e.fades.erase(it);
            } else ++it;
        }
        if (e.weatherBlend.IsActive()) {
            e.weatherBlend.Advance(dt);
            auto& component=scene.weathers.GetCount()?scene.weathers[0]:scene.weather;
            bridge::ApplyWeather(component,e.weatherBlend.Current());
            if (scene.weathers.GetCount()) scene.weather=component;
        }
        if (e.weather.empty() && !e.weatherBlend.IsActive()) e.outsideWeather.reset();
    }

    void RuntimeApplication::CompleteZone(ZoneContact& contact)
    {
        if (contact.won) return;
        contact.won = true;
        if (flowStarted_ && flow_.CurrentNode())
            QueueAction({"level.complete", {}, RuntimeInputSource::Gameplay, startupResult_.lastActionSequence + 1});
        else
            directLevelWon_ = true;
        diagnosticService_.Record(bridge::DiagnosticSeverity::Info, "runtime.zone", "level.complete",
            bridge::PersistentEntityId(scenes_.GetScene(), contact.id));
    }

    void RuntimeApplication::OnZoneScriptEvent(const bridge::GameplayEvent& event)
    {
        const bool complete = event.name == "zone.complete";
        const bool effect = event.name.rfind("zone.apply.",0)==0;
        if ((!effect && !complete && event.name != "zone.forward.enter" && event.name != "zone.forward.exit") ||
            event.targetEntityId.empty() || event.senderEntityId != event.targetEntityId) return;
        const auto& scene = scenes_.GetScene();
        for (auto& contact : zoneContacts_)
        {
            if (!contact.scripted || bridge::PersistentEntityId(scene, contact.id) != event.targetEntityId) continue;
            bridge::zones::Definition zone;
            if (!bridge::zones::Read(scene, contact.id, zone)) return;
            if (effect) {
                const std::string expected=std::string("zone.apply.")+ (bridge::zones::EdgeEvent(zone.behaviour,true)+5);
                const std::string exit=std::string("zone.apply.")+ (bridge::zones::EdgeEvent(zone.behaviour,false)+5);
                if (event.name==expected || event.name==exit)
                    ApplyZoneEffect(contact,zone,event.name==expected,event.payload);
                return;
            }
            if (complete && zone.behaviour == bridge::zones::Behaviour::Win) CompleteZone(contact);
            else if (!complete && zone.behaviour == bridge::zones::Behaviour::Trigger && !event.payload.empty())
            {
                bridge::GameplayEvent forwarded;
                forwarded.name = event.payload;
                forwarded.targetEntityId = zone.target;
                forwarded.senderEntityId = event.senderEntityId;
                std::string error;
                if (!creatorScripts_.EnqueueGameplayEvent(std::move(forwarded), error))
                    wi::backlog::post("Zone script: " + error, wi::backlog::LogLevel::Warning);
            }
            return;
        }
    }

    void RuntimeApplication::UpdateZones(float dt)
    {
        if (!player_.IsSpawned()) return;
        StepZoneEffects(dt);
        const auto* level = flowStarted_ ? flow_.CurrentNode() : nullptr;
        if (level && level->kind != bridge::FlowNodeKind::Level) return;
        const auto& scene = scenes_.GetScene();
        const auto* player = scene.transforms.GetComponent(player_.entity);
        if (!player) return;
        for (auto& contact : zoneContacts_)
        {
            bridge::zones::Definition zone;
            const auto* transform = scene.transforms.GetComponent(contact.id);
            if (!transform || !bridge::zones::Read(scene, contact.id, zone)){
                if(!contact.locationId.empty()){std::string error;creatorScripts_.Locations().Remove(contact.locationId,error);contact.locationId.clear();}
                continue;
            }
            if(zone.behaviour==bridge::zones::Behaviour::Location){
                if(contact.locationId.empty())contact.locationId=bridge::PersistentEntityId(scene,contact.id);
                const auto* name=scene.names.GetComponent(contact.id);const auto point=transform->GetPosition();std::string error;
                bridge::WorldLocation location{contact.locationId,name?name->name:"Location",{point.x,point.y,point.z},zone.location};
                creatorScripts_.Locations().SyncNative(std::move(location),error);
                const auto* known=creatorScripts_.Locations().Get(contact.locationId);
                if(known&&!known->discovered&&bridge::zones::Contains(zone,XMLoadFloat4x4(&transform->world),player->GetPosition())){
                    creatorScripts_.Locations().Discover(contact.locationId,error);
                    bridge::GameplayEvent event;event.name="location.discovered";event.senderEntityId=contact.locationId;event.payload=name?name->name:"Location";
                    creatorScripts_.EnqueueGameplayEvent(std::move(event),error);
                }
            }else if(!contact.locationId.empty()){std::string error;creatorScripts_.Locations().Remove(contact.locationId,error);contact.locationId.clear();}

            const bool inside = bridge::zones::Contains(zone, XMLoadFloat4x4(&transform->world), player->GetPosition());
            if (inside && contact.healthRunning && zone.behaviour==bridge::zones::Behaviour::Health)
                ApplyZoneHealth((zone.mode==3 ? zone.amount : -zone.amount)*dt);
            if (inside && zone.activation==1 && !contact.active && !(zone.repeat==1 && contact.fired) &&
                contact.cooldown<=0 && zoneEffects_.messages.empty()) {
                const auto& binding=inputMap_.bindings[size_t(bridge::GameplayAction::Interact)];
                renderer_.SetZoneMessage("Press "+binding.keyboard+" to interact");
            }
            const auto edge=SampleZone(contact,zone,inside,gameplayInput_.interactPressed,dt);
            if (edge==ZoneEdge::None) continue;
            if (edge==ZoneEdge::Enter && zone.activation==1) gameplayInput_.interactPressed=false;
            bridge::GameplayEvent event;
            event.senderEntityId = bridge::PersistentEntityId(scene, contact.id);
            if (contact.scripted)
            {
                event.name = bridge::zones::EdgeEvent(zone.behaviour, inside);
                event.payload = zone.behaviour==bridge::zones::Behaviour::Trigger ? (inside ? zone.enter : zone.exit) :
                    (inside ? zone.primary : zone.secondary);
                event.targetEntityId = event.senderEntityId;
            }
            else if (zone.behaviour == bridge::zones::Behaviour::Win)
            {
                if (!inside || contact.won) continue;
                CompleteZone(contact);
                return;
            }
            else if (zone.behaviour==bridge::zones::Behaviour::Trigger)
            {
                event.name = inside ? zone.enter : zone.exit;
                if (event.name.empty()) continue;
                event.targetEntityId = zone.target;
            }
            else continue;
            std::string error;
            if (!creatorScripts_.EnqueueGameplayEvent(std::move(event), error))
                wi::backlog::post("Zone event: " + error, wi::backlog::LogLevel::Warning);
        }
        const auto position=player->GetPosition();creatorScripts_.Locations().Tick(dt,bridge::NavigationPoint{position.x,position.y,position.z});
    }

    void RuntimeApplication::QueueAction(RuntimeActionRequest request)
    {
        pendingActions_.push_back(std::move(request));
    }

    void RuntimeApplication::UpdateLoadingScreen(float dt)
    {
        auto& load=*pendingLevelLoad_;
        pendingActions_.clear();
        screenPresenter_->UpdateInput(renderer_,*screenController_,false,dt);
        wi::Application::Update(0);
        if (++load.frames==1) return;
        if (load.prepared.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        RuntimeActionResult result;
        result.request=load.request;
        auto next=startupResult_;
        std::string error;
        try
        {
            auto prepared=load.prepared.get();
            result.succeeded=load.nextFlow.ApplyStep(scenes_,next,load.step,error,&prepared);
        }
        catch (const std::exception& failure) { error=failure.what(); }
        if (result.succeeded)
        {
            startupResult_=std::move(next);
            flow_=std::move(load.nextFlow);
            pausedSaveFlow_.reset();
            screenPresenter_->Reset(renderer_);
            uiComposition_.ClearPrimary();
            pendingEnterOverride_.reset();
            result.code=RuntimeActionCode::Success;
            result.message="Loaded "+startupResult_.flowNodeName;
            wi::backlog::post("Loading screen: "+std::to_string(load.frames)+" updates before level handoff.");
        }
        else
        {
            result.code=RuntimeActionCode::FlowStartFailed;
            result.message=error;
            CancelScreenExit();
            std::string restoreError;
            if (!LoadCurrentFlowScreen(restoreError)) result.message+="; "+restoreError;
        }
        pendingLevelLoad_.reset();
        RecordAction(result);
    }

    void RuntimeApplication::ProcessPendingActions()
    {
        bool completedExit=false;
        if(pendingScreenExit_)
        {
            pendingActions_.clear();
            if(!screenPresenter_->ExitComplete())return;
            pendingActions_.push_back(*pendingScreenExit_);
            pendingScreenExit_.reset();completedExit=true;
        }
        std::vector<RuntimeActionRequest> pending;pending.swap(pendingActions_);
        for(const auto& request:pending)
        {
            const auto slot=bridge::RuntimeSaveSlotIndex(request.actionId);
            if (slot>=0) {
                const bool write=request.actionId.compare(0,10,"game.save.")==0;
                std::string message;
                bool ok=write ? SaveQuickGame(message,slot) : LoadQuickGame(message,slot);
                if (write && ok) ok=LoadCurrentFlowScreen(message);
                RecordAction({ok,ok?RuntimeActionCode::Success:RuntimeActionCode::ActionUnavailable,
                    request,ok?(write?"Game saved":"Game loaded"):message});
                return;
            }
            if(bridge::IsRuntimeUiAccessibilityAction(request.actionId))
            {RecordAction(actions_.Dispatch(request));continue;}
            const auto* current=flowStarted_?flow_.CurrentNode():nullptr;
            const bool flowScreen=current&&current->kind==bridge::FlowNodeKind::Screen;
            const bool navigation=flowScreen||request.actionId==bridge::RuntimeScreenPlayAction||
                request.actionId==bridge::RuntimeScreenQuitAction;
            if(navigation&&screenPresenter_->IsLoaded()&&!completedExit)
            {
                const auto* widget=screenController_->FindWidget(request.widgetId);
                const auto* overridePolicy=widget&&widget->transitionOverride?&*widget->transitionOverride:nullptr;
                pendingEnterOverride_=overridePolicy?
                    std::optional<std::vector<bridge::ScreenAnimationTrack>>(overridePolicy->enter):std::nullopt;
                std::string failure;
                if(!screenPresenter_->BeginExit(overridePolicy?&overridePolicy->exit:nullptr,failure))
                {RecordAction({false,RuntimeActionCode::ActionUnavailable,request,failure});CancelScreenExit();return;}
                if(!screenPresenter_->ExitComplete())
                {
                    pendingScreenExit_=request;
                    (void)uiComposition_.BeginPrimaryExit(failure);
                    RefreshUiComposition();return;
                }
            }
            const bool levelOutcome = current && current->kind == bridge::FlowNodeKind::Level &&
                (request.actionId == "ui.pause" || request.actionId == "level.complete" ||
                 (!zoneOutcome_.empty() && request.inputSource==RuntimeInputSource::Gameplay && request.actionId==zoneOutcome_));
            if (levelOutcome) zoneOutcome_.clear();
            if(flowScreen||levelOutcome)
            {
                const auto oldFlow=flow_;
                const auto oldBootstrap=startupResult_;
                RuntimeActionResult result;result.request=request;
                auto step=flow_.EmitOutcome(request.actionId);
                std::string error;
                if (step.succeeded && oldFlow.CurrentNode() &&
                    oldFlow.CurrentNode()->kind==bridge::FlowNodeKind::Level &&
                    request.actionId!="ui.pause" && player_.IsSpawned()) {
                    RuntimeGameSaveState visit;
                    const auto& id=oldFlow.CurrentNode()->sceneAssetId;
                    if (!CaptureLevelProgress(id,visit,error)) {
                        flow_=oldFlow;CancelScreenExit();
                        RecordAction({false,RuntimeActionCode::ActionUnavailable,request,error});return;
                    }
                    visitedLevels_[id]=std::move(visit);
                    departingLevel_=id;
                }
                if (step.succeeded && (request.actionId=="new_game" || request.actionId=="main_menu" ||
                    request.actionId=="retry")) {
                    departingLevel_.clear();visitedLevels_.clear();
                }
                if (step.succeeded && step.currentNodeKind==bridge::FlowNodeKind::Level &&
                    step.destinationEntry!="renegade.ui.resume")
                {
                    const auto& project=startupResult_.project;
                    std::string loadingPath,scenePath;
                    bridge::ScreenDocument loading;
                    if (bridge::ResolveScreenResourcePath(project.rootPath,"Content/Screens/Loading.renegade-screen",loadingPath,error) &&
                        bridge::ReadScreenDocument(loadingPath,project.projectId,loading,error) && loading.enabledInGame &&
                        bridge::ResolveSceneDocumentPath(project.rootPath,project.projectId,step.sceneAssetId,step.scenePathHint,scenePath,error) &&
                        LoadPrimaryScreenDocument(loading,error))
                    {
                        PendingLevelLoad load;
                        load.nextFlow=flow_;
                        flow_=oldFlow;
                        load.step=step;
                        load.request=request;
                        load.prepared=std::async(std::launch::async,[scenePath] { return bridge::PrepareWickedSceneOpen(scenePath); });
                        pendingLevelLoad_.emplace(std::move(load));
                        return;
                    }
                }
                if(!step.succeeded||!flow_.ApplyStep(scenes_,startupResult_,step,error))
                {
                    zoneArrivalMarker_.clear(); flow_=oldFlow;startupResult_=oldBootstrap;CancelScreenExit();
                    result.code=RuntimeActionCode::FlowStartFailed;
                    result.message=step.succeeded?error:step.message;
                    RecordAction(result);return;
                }
                const auto* destination=flow_.CurrentNode();
                if(destination&&destination->kind==bridge::FlowNodeKind::Screen)
                {
                    if(!LoadCurrentFlowScreen(error))
                    {
                        zoneArrivalMarker_.clear(); flow_=oldFlow;startupResult_=oldBootstrap;CancelScreenExit();
                        result.code=RuntimeActionCode::FlowStartFailed;result.message=error;
                        RecordAction(result);return;
                    }
                }
                else
                {
                    screenPresenter_->Reset(renderer_);uiComposition_.ClearPrimary();
                    startupResult_.screenLoaded=false;pendingEnterOverride_.reset();
                }
                if (request.actionId=="ui.pause" && oldFlow.CurrentNode() &&
                    oldFlow.CurrentNode()->kind==bridge::FlowNodeKind::Level && destination &&
                    destination->kind==bridge::FlowNodeKind::Screen) pausedSaveFlow_=oldFlow;
                else if (!destination || destination->kind!=bridge::FlowNodeKind::Screen ||
                         request.actionId=="main_menu") pausedSaveFlow_.reset();
                if(startupResult_.flowTerminalAction==bridge::FlowTerminalAction::Quit)quitRequested_=true;
                if (request.actionId == "level.complete" &&
                    startupResult_.flowTerminalAction == bridge::FlowTerminalAction::CompleteGame)
                    directLevelWon_ = true;
                result.succeeded=true;result.code=RuntimeActionCode::Success;
                result.message="Runtime Screen action advanced Story Flow to '"+startupResult_.flowNodeName+"'.";
                RecordAction(result);return; // drop additional source-instance requests
            }
            const auto oldFlow=flow_;const auto oldBootstrap=startupResult_;
            RuntimeActionResult result=actions_.Dispatch(request);
            if(result.succeeded&&request.actionId==bridge::RuntimeScreenPlayAction)
            {
                const auto* destination=flow_.CurrentNode();
                if(destination&&destination->kind==bridge::FlowNodeKind::Screen)
                {
                    std::string error;
                    if(!LoadCurrentFlowScreen(error))
                    {
                        flow_=oldFlow;startupResult_=oldBootstrap;flowStarted_=false;CancelScreenExit();
                        result.succeeded=false;result.code=RuntimeActionCode::FlowStartFailed;result.message=error;
                    }
                }
                else
                {
                    screenPresenter_->Reset(renderer_);uiComposition_.ClearPrimary();
                    startupResult_.screenLoaded=false;pendingEnterOverride_.reset();
                }
            }
            if(!result.succeeded&&navigation)CancelScreenExit();
            RecordAction(result);
            if(navigation)return;
        }
    }

    void RuntimeApplication::RecordAction(const RuntimeActionResult& result)
    {
        startupResult_.lastActionId = result.request.actionId;
        startupResult_.lastActionWidgetId = result.request.widgetId;
        startupResult_.lastActionInput =
            RuntimeInputSourceName(result.request.inputSource);
        startupResult_.lastActionCode = RuntimeActionCodeName(result.code);
        startupResult_.lastActionMessage = result.message;
        startupResult_.lastActionSequence = result.request.sequence;
        const auto* focused = screenController_->FocusedWidget();
        startupResult_.screenFocusedWidgetId =
            focused == nullptr ? std::string{} : focused->id;

        if (smokeAutoPlay_ &&
            result.request.actionId == bridge::RuntimeScreenPlayAction)
        {
            const bool complete = result.succeeded &&
                startupResult_.flowTerminalAction ==
                    bridge::FlowTerminalAction::CompleteGame;
            if (complete)
            {
                startupResult_.smokeStatus = "PASS";
                startupResult_.smokeQuitReason = "smoke_complete";
                exitCode_ = 0;
                if (smokeExitOnComplete_)
                    quitRequested_ = true;
            }
            else
            {
                startupResult_.smokeStatus = "FAIL";
                startupResult_.smokeQuitReason = result.succeeded
                    ? "flow_not_complete"
                    : "play_action_failed";
                exitCode_ = static_cast<int>(
                    RuntimeBootstrapCode::FlowExecutionFailed);
                if (smokeExitOnComplete_)
                    quitRequested_ = true;
            }
        }

        ++evidenceRevision_;
    }
}

namespace renegade::runtime
{
    bool RuntimeApplication::SetWorldMapOpen(bool open,std::string& error)
    {
        if(open==worldMapOpen_){error.clear();return true;}
        if(!open){worldMapOverlay_.Reset(renderer_);worldMapOpen_=false;worldMapCloseRequested_=false;SetPaused(worldMapWasPaused_);error.clear();return true;}
        if(!player_.IsSpawned()){error="A world map requires an active player.";return false;}
        auto map=bridge::MakeWorldMinimapWidget();
        for(const auto& [id,view]:creatorScripts_.Navigation().Snapshot().views)
            if(view.widget.navigation&&view.widget.navigation->minimap&&!view.widget.navigation->minimap->fullMap){map=view.widget;break;}
        auto& c=*map.navigation;auto& m=*c.minimap;
        if(!m.mapKeyEnabled){error="Full map is disabled in the minimap settings.";return false;}
        map.id=bridge::GenerateStableId();map.parentId.clear();map.component.reset();map.animations.clear();map.layoutMode=bridge::ScreenLayoutMode::Absolute;
        map.rect={80,76,1120,564};map.name="World map artwork";c.headingSource=bridge::NavigationHeadingSource::Player;
        if(!m.worldMapImage.empty())m.image=m.worldMapImage;else if(m.live)m.image.clear();
        m.live=false;m.fullMap=true;m.rotate=false;m.round=false;m.clampEdges=false;m.resolution=2048;
        m.range=std::max(m.north-m.south,(m.east-m.west)/(1120.f/564.f))*.5f;
        c.showNames=true;c.showDistance=false;map.style.cornerRadius=6;map.style.opacity=1;
        bridge::ScreenDocument doc;doc.usage=bridge::ScreenUsage::Hud;
        doc.envelope=bridge::CreateDocumentEnvelope(startupResult_.project.projectId,bridge::RuntimeScreenDocumentType,"Content/UI/RuntimeWorldMap.renegade-screen","runtime-world-map");
        bridge::ScreenWidget backing;backing.id=bridge::GenerateStableId();backing.name="World map backing";backing.kind=bridge::ScreenWidgetKind::Image;backing.enabled=false;backing.rect={0,0,1280,720};backing.style=bridge::MakeScreenWidgetStyleTemplate(backing.kind,720);
        for(auto* v:{&backing.style.normal,&backing.style.hover,&backing.style.pressed,&backing.style.focused,&backing.style.disabled})v->background={12,16,22,245};
        bridge::ScreenWidget title;title.id=bridge::GenerateStableId();title.name="Map title";title.kind=bridge::ScreenWidgetKind::Text;title.text="WORLD MAP";title.enabled=false;title.rect={80,20,500,40};title.style=bridge::MakeScreenWidgetStyleTemplate(title.kind,40);title.style.text.fontSize=24;
        bridge::ScreenWidget close;close.id=bridge::GenerateStableId();close.name="Close map";close.kind=bridge::ScreenWidgetKind::Button;close.text="CLOSE";close.actionId="ui.map.close";close.rect={1100,20,100,40};close.style=bridge::MakeScreenWidgetStyleTemplate(close.kind,40);
        doc.widgets={backing,map,title,close};doc.actions.push_back({close.actionId});doc.focusOrder={close.id};
        if(!worldMapOverlay_.Load(doc,startupResult_.project.rootPath,renderer_,[this](RuntimeActionRequest request){if(request.actionId=="ui.map.close")worldMapCloseRequested_=true;},error,uiAccessibility_.reducedMotion,uiAccessibility_.presentation))return false;
        worldMapWasPaused_=manualPauseRequested_;worldMapOpen_=true;worldMapCloseRequested_=false;SetPaused(true);wi::input::HidePointer(false);error.clear();return true;
    }
}

namespace renegade::runtime
{
    void RuntimeRenderPath::RestoreHurtCamera()
    {
        if(hurtCameraApplied_&&camera){camera->TransformCamera(XMLoadFloat4x4(&hurtCameraPose_));camera->UpdateCamera();}
        hurtCameraApplied_=false;
    }
    void RuntimeApplication::UpdateHurtFeedback(float dt)
    {
        const float heading=renderer_.camera?float(std::atan2(renderer_.camera->At.x,renderer_.camera->At.z)*180/3.141592653589793):0;
        combatState_.hurt.Tick(paused_?0:dt,player_.IsSpawned(),!combatState_.playerDead,combatState_.playerHealth,combatState_.playerMaxHealth,heading);
        auto& service=creatorScripts_.HurtFeedback();std::set<bridge::StableId> active;
        const auto observe=[&](const RuntimeScreenController& controller){for(const auto& w:controller.AuthoredDocument().widgets)if(w.hurt)active.insert(w.id);service.Observe(controller.AuthoredDocument());};
        if(screenPresenter_->IsLoaded())observe(*screenController_);
        if(hudSession_.IsLoaded())observe(*hudSession_.Controller());
        service.RetainAuthored(active);service.SetFrame(combatState_.hurt.Frame());
        std::string error;
        if(screenPresenter_->IsLoaded())screenPresenter_->SetHurtFeedbackState(service.Snapshot(),false,!paused_,error);
        if(hudSession_.IsLoaded())hudSession_.Presenter()->SetHurtFeedbackState(service.Snapshot(),true,!paused_&&uiComposition_.IsHudVisible()&&!worldMapOpen_,error);
        float shake=0;
        if(!paused_&&!worldMapOpen_&&uiComposition_.IsHudVisible()&&!uiAccessibility_.reducedMotion)
            for(const auto& [id,view]:service.Snapshot().views)if(view.widget.visible)shake=std::max(shake,bridge::SampleHurtFeedback(*view.widget.hurt,service.Snapshot().frame).shake);
        const auto& feedback=service.Snapshot().frame;
        diagnosticService_.SetState("hurt_feedback",{{"available",feedback.available},{"alive",feedback.alive},
            {"health_fraction",std::to_string(feedback.healthFraction)},{"hit_sequence",feedback.sequence},
            {"last_hit_age",std::to_string(feedback.hits.empty()?-1:feedback.hits.back().age)},
            {"seconds",std::to_string(feedback.seconds)},{"paused",paused_},{"shake",std::to_string(shake)}});
        if (!paused_ && !worldMapOpen_ && !uiAccessibility_.reducedMotion)
            shake = std::max(shake,creatorScripts_.CameraShakeStrength());
        const auto seconds=feedback.seconds;
        renderer_.SetHurtCameraShake({std::sin(seconds*113)*shake,std::sin(seconds*149)*shake*.7f});
    }
}
