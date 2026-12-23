#include <set>
#include "renegade/bridge/ScreenPackArtwork.h"
#include "renegade/bridge/WorldNavigationService.h"
#include <fstream>
#include <random>
#include "ScreenCameraFeed.h"
#include "ScreenVideoAudio.h"
#include "renegade/bridge/VideoAssetService.h"
#include <optional>
#include "renegade/bridge/ScreenClickSound.h"
#include "renegade/screen/ScreenRenderer.h"
#include "renegade/screen/ScreenTextLayout.h"
#include "renegade/bridge/ScreenThemeResolver.h"

#include <WickedEngine.h>

#include "ScreenVideoMatteCS.generated.h"
#include "ScreenLiquidCS.generated.h"
#include "ScreenMinimapCS.generated.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    bool VisibleInHierarchy(const renegade::bridge::ScreenDocument& document,
        const renegade::bridge::ScreenWidget& widget)
    {
        if(!widget.visible)return false;
        auto parent=widget.parentId;
        std::size_t remaining=document.widgets.size();
        while(!parent.empty()&&remaining--)
        {
            const auto p=std::find_if(document.widgets.begin(),document.widgets.end(),
                [&](const auto& item){return item.id==parent;});
            if(p==document.widgets.end()||!p->visible)return false;
            parent=p->parentId;
        }
        return parent.empty();
    }

    using renegade::bridge::ScreenColor;
    using renegade::bridge::ScreenHorizontalAlignment;
    using renegade::bridge::ScreenVerticalAlignment;
    using renegade::screen::ScreenInteractionState;

    wi::Color ToWickedColor(const ScreenColor& color, const float opacity)
    {
        return wi::Color(
            color.red,
            color.green,
            color.blue,
            static_cast<std::uint8_t>(std::clamp(
                static_cast<float>(color.alpha) * opacity, 0.0f, 255.0f)));
    }

    const renegade::bridge::ScreenVisualState& SelectVisual(
        const renegade::bridge::ScreenWidgetStyle& style,
        const ScreenInteractionState state)
    {
        switch (state)
        {
        case ScreenInteractionState::Hover: return style.hover;
        case ScreenInteractionState::Pressed: return style.pressed;
        case ScreenInteractionState::Focused: return style.focused;
        case ScreenInteractionState::Disabled: return style.disabled;
        case ScreenInteractionState::Normal:
        default: return style.normal;
        }
    }

    wi::font::Alignment ToWickedAlignment(
        const ScreenHorizontalAlignment alignment)
    {
        switch (alignment)
        {
        case ScreenHorizontalAlignment::Center: return wi::font::WIFALIGN_CENTER;
        case ScreenHorizontalAlignment::Right: return wi::font::WIFALIGN_RIGHT;
        case ScreenHorizontalAlignment::Left:
        default: return wi::font::WIFALIGN_LEFT;
        }
    }

    wi::font::Alignment ToWickedAlignment(
        const ScreenVerticalAlignment alignment)
    {
        switch (alignment)
        {
        case ScreenVerticalAlignment::Center: return wi::font::WIFALIGN_CENTER;
        case ScreenVerticalAlignment::Bottom: return wi::font::WIFALIGN_BOTTOM;
        case ScreenVerticalAlignment::Top:
        default: return wi::font::WIFALIGN_TOP;
        }
    }

    void ApplyRounding(wi::image::Params& params, const float radius)
    {
        if (radius <= 0.0f) return;
        params.enableCornerRounding();
        for (auto& corner : params.corners_rounding)
        {
            corner.radius = radius;
            corner.segments = 18;
        }
    }

    void DrawSurface(
        const wi::Resource* resource,
        const float x,
        const float y,
        const float width,
        const float height,
        const float radius,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        if (width <= 0.0f || height <= 0.0f || color.getA() == 0) return;
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        ApplyRounding(params, std::min(radius, std::min(width, height) * 0.5f));
        const wi::graphics::Texture* texture =
            resource != nullptr && resource->IsValid() ?
                &resource->GetTexture() : nullptr;
        wi::image::Draw(texture, params, cmd);
    }

    struct PackFrame
    {
        wi::Resource high;
        renegade::bridge::ScreenPackArtwork art;
    };

    void DrawPackImage(const wi::Resource& image,const PackFrame& frame,
        const renegade::bridge::ScreenRect& rect,float logicalScale,float dpi,
        wi::Color colour,wi::graphics::CommandList cmd)
    {
        using renegade::bridge::ScreenSliceAxis;
        const auto& base=image.GetTexture().GetDesc();
        const bool hd=frame.high.IsValid() && (rect.width*dpi>base.width || rect.height*dpi>base.height);
        const auto& texture=hd?frame.high.GetTexture():image.GetTexture();
        const auto& e=frame.art.edges;
        const auto& d=texture.GetDesc();
        const float density=hd?2.f:1.f;
        const auto u=ScreenSliceAxis(float(d.width),e[0]*density,e[2]*density);
        const auto v=ScreenSliceAxis(float(d.height),e[1]*density,e[3]*density);
        const auto x=ScreenSliceAxis(rect.width,e[0]*logicalScale,e[2]*logicalScale);
        const auto y=ScreenSliceAxis(rect.height,e[1]*logicalScale,e[3]*logicalScale);
        for (int j=0;j<3;++j) for (int i=0;i<3;++i)
        {
            if (x[i]>=x[i+1] || y[j]>=y[j+1] || u[i]>=u[i+1] || v[j]>=v[j+1]) continue;
            wi::image::Params params(rect.x+x[i],rect.y+y[j],x[i+1]-x[i],y[j+1]-y[j],colour);
            params.enableDrawRect({u[i],v[j],u[i+1]-u[i],v[j+1]-v[j]});
            params.blendFlag=wi::enums::BLENDMODE_ALPHA;
            wi::image::Draw(&texture,params,cmd);
        }
    }

    // Keep native text editing, caret, selection and clipboard mechanics while
    // Renegade supplies the exact authored text/background appearance.
    class ScreenEditableText final : public wi::gui::TextInputField
    {
    public:
        void RenderEditor(const wi::Canvas& canvas,wi::graphics::CommandList cmd,
            wi::font::Params params,const wi::graphics::Rect& clip)
        {
            const auto width=wi::font::TextSize(font_input.GetText().c_str(),
                static_cast<int>(font_input.GetText().size()),params).x;
            if(params.h_align==wi::font::WIFALIGN_CENTER)params.posX-=width*.5f;
            else if(params.h_align==wi::font::WIFALIGN_RIGHT)params.posX-=width;
            params.h_align=wi::font::WIFALIGN_LEFT;
            font_input.params=params;
            const auto previous=scissorRect;
            scissorRect.left=std::max(scissorRect.left,clip.left);
            scissorRect.top=std::max(scissorRect.top,clip.top);
            scissorRect.right=std::min(scissorRect.right,clip.right);
            scissorRect.bottom=std::min(scissorRect.bottom,clip.bottom);
            wi::gui::TextInputField::Render(canvas,cmd);
            scissorRect=previous;
        }
    };

    class ScreenSurface final : public wi::gui::Button
    {
    public:
        renegade::bridge::ScreenWidget authored;
        std::unordered_map<ScreenInteractionState, wi::Resource> resources;
        std::unordered_map<ScreenInteractionState,PackFrame> pack;
        wi::Resource selectedArtwork;
        PackFrame selectedFrame;
        std::string soundRoot, hoverSound, pressSound;
        renegade::bridge::ScreenClickSounds::Key soundKey;
        bool hovering=false;
        const wi::graphics::Texture* cameraTexture=nullptr;
        wi::Resource videoResource;
        wi::video::VideoInstance videoInstance;
        std::unique_ptr<renegade::screen::ScreenVideoAudio> videoAudio;
        wi::graphics::Texture videoFrame;
        wi::graphics::Texture matteFrame;
        renegade::bridge::VideoTransparency transparency=renegade::bridge::VideoTransparency::Opaque;
        int matteDisplayOrder=-1;
        bool hideVideoForCameraOverride=false;
        struct HintDeck
        {
            std::vector<std::string> original, shuffled;
            size_t index=0;
            std::string last;
            std::string Next()
            {
                if (index==shuffled.size())
                {
                    shuffled=original;
                    static thread_local std::mt19937 rng{std::random_device{}()};
                    std::shuffle(shuffled.begin(),shuffled.end(),rng);
                    if (shuffled.size()>1 && shuffled.front()==last) std::swap(shuffled.front(),shuffled.back());
                    index=0;
                }
                return last=shuffled[index++];
            }
        };
        std::shared_ptr<HintDeck> hintDeck;
        std::string displayedHint;
        std::string videoDetails;
        float hintSeconds=0;
        std::vector<wi::Resource> carouselImages;
        std::vector<size_t> carouselOrder;
        size_t carouselPosition=0;
        float carouselSeconds=0;
        std::mt19937 carouselRandom{std::random_device{}()};
        bool emptyCarouselCaption=false;
        std::optional<std::string> carouselCaptionText;

        #include "ScreenNavigationDrawing.inl"
        #include "ScreenMinimapDrawing.inl"
        #include "ScreenHurtDrawing.inl"
        std::optional<renegade::bridge::LocationAnnouncementFrame> locationFrame;
        bool locationReducedMotion=false;

        wi::Resource liquidSound;
        wi::audio::SoundInstance liquidVoice;
        std::string liquidSoundPath;
        bool PlayLiquidSound(const std::string& root,const std::string& clip,std::string& error)
        {
            std::string path;if(!renegade::bridge::ResolveScreenResourcePath(root,clip,path,error))return false;
            if(path!=liquidSoundPath||!liquidSound.IsValid())
            {
                if(!renegade::bridge::ValidateAudioAssetForWicked(path,error))return false;
                auto resource=wi::resourcemanager::Load(path);
                if(!resource.IsValid()||!resource.GetSound().IsValid()){error="Cannot load liquid sound.";return false;}
                liquidSound=std::move(resource);liquidSoundPath=path;
            }
            wi::audio::SoundInstance voice;voice.type=wi::audio::SUBMIX_TYPE_SOUNDEFFECT;voice.SetLooped(false);
            if(!wi::audio::CreateSoundInstance(&liquidSound.GetSound(),&voice)){error="Cannot play liquid sound.";return false;}
            liquidVoice=std::move(voice);wi::audio::Play(&liquidVoice);return true;
        }
        wi::Resource liquidMask;
        wi::graphics::Texture liquidFrame;
        float liquidSeconds=0,liquidLastFill=-1,soundCooldown=0;
        int liquidTick=-1;
        bool fillSampleReceived=false,liquidReduced=false;
        void UpdateLiquid(wi::graphics::Shader& shader,float dt,bool reducedMotion)
        {
            if(!authored.liquid||!IsVisible()||!liquidMask.IsValid())return;
            using namespace wi::graphics;
            const auto& liquid=*authored.liquid;
            soundCooldown=std::max(0.f,soundCooldown-std::max(0.f,dt));
            if(liquid.animated&&!reducedMotion)liquidSeconds=std::fmod(liquidSeconds+std::max(0.f,dt),4.f);
            const int tick=int(liquidSeconds*24);
            if(liquidTick==tick&&liquidLastFill==authored.fill&&liquidReduced==reducedMotion&&liquidFrame.IsValid())return;
            auto* device=GetDevice();
            if(!shader.IsValid()&&!device->CreateShader(ShaderStage::CS,kScreenLiquid,sizeof(kScreenLiquid),&shader))return;
            const auto& mask=liquidMask.GetTexture();
            if(!liquidFrame.IsValid())
            {
                TextureDesc desc;desc.width=mask.GetDesc().width;desc.height=mask.GetDesc().height;
                desc.format=Format::R8G8B8A8_UNORM;desc.bind_flags=BindFlag::SHADER_RESOURCE|BindFlag::UNORDERED_ACCESS;
                if(!device->CreateTexture(&desc,nullptr,&liquidFrame))return;
            }
            const float settings[]={liquid.left,liquid.right,liquid.top,liquid.bottom,authored.fill,
                tick/24.f,reducedMotion||!liquid.animated?0:liquid.wavePixels,
                float((reducedMotion||!liquid.animated?0:liquid.bubbles)+64*static_cast<int>(authored.fillDirection))};
            auto cmd=device->BeginCommandList();
            auto barrier=GPUBarrier::Image(&liquidFrame,ResourceState::SHADER_RESOURCE,ResourceState::UNORDERED_ACCESS);
            device->Barrier(&barrier,1,cmd);device->BindComputeShader(&shader,cmd);
            device->BindResource(&mask,0,cmd);device->BindUAV(&liquidFrame,0,cmd);
            device->PushConstants(settings,sizeof(settings),cmd);
            device->Dispatch((liquidFrame.GetDesc().width+7)/8,(liquidFrame.GetDesc().height+7)/8,1,cmd);
            barrier=GPUBarrier::Image(&liquidFrame,ResourceState::UNORDERED_ACCESS,ResourceState::SHADER_RESOURCE);
            device->Barrier(&barrier,1,cmd);liquidTick=tick;liquidLastFill=authored.fill;liquidReduced=reducedMotion;
        }
        wi::Resource progressFrameImage;
        wi::Resource progressFillImage;
        int fontStyle = 0;
        int locationFontStyle = -1;
        std::string locationFontResource;
        float scaleX = 1.0f;
        float scaleY = 1.0f;
        bool keyboardFocused = false;
        std::optional<ScreenColor> previewColour;
        ScreenInteractionState previewState = ScreenInteractionState::Normal;
        renegade::bridge::ScreenAccessibilitySettings accessibility;
        bool hasClip = false;
        renegade::bridge::ScreenRect clip;

        std::function<bool(const renegade::bridge::GameplayAttributeValue&)> changeControl;
        ScreenEditableText input;
        bool consumedText=false;
        std::string controlDiagnostic;
        mutable std::string wrappedText;
        mutable std::vector<renegade::screen::ScreenTextLine> wrappedLines;
        mutable float wrappedWidth=-1,wrappedMeasuredWidth=-1,wrappedSpacingX=0,wrappedSpacingY=0;
        mutable int wrappedFont=-1,wrappedSize=-1;
        void DrawWrappedText(const std::string& display,wi::font::Params params,
            const renegade::bridge::ScreenRect& content,
            renegade::bridge::ScreenHorizontalAlignment horizontal,
            renegade::bridge::ScreenVerticalAlignment vertical,
            wi::graphics::CommandList cmd,bool measureOnly=false) const
        {
            params.h_wrap=-1;params.h_align=wi::font::WIFALIGN_LEFT;
            params.v_align=wi::font::WIFALIGN_TOP;
            const auto measure=[&](const std::string& value)
                {return wi::font::TextSize(value,params).x;};
            // Font packing is asynchronous; remeasure total advance so newly
            // available glyph metrics invalidate the cached word layout.
            const auto measured=measure(display);
            if(wrappedText!=display||wrappedWidth!=content.width||wrappedMeasuredWidth!=measured||
                wrappedFont!=params.style||wrappedSize!=params.size||
                wrappedSpacingX!=params.spacingX||wrappedSpacingY!=params.spacingY)
            {
                wrappedText=display;wrappedWidth=content.width;wrappedMeasuredWidth=measured;
                wrappedFont=params.style;wrappedSize=params.size;
                wrappedSpacingX=params.spacingX;wrappedSpacingY=params.spacingY;
                wrappedLines=renegade::screen::WrapScreenText(display,content.width,measure);
            }
            const float advance=std::max(1.0f,float(params.size)+params.spacingY);
            const float height=advance*float(wrappedLines.size());
            for(std::size_t i=0;i<wrappedLines.size();++i)
            {
                const auto origin=renegade::screen::ResolveScreenTextLineOrigin(content,
                    wrappedLines[i].width,height,float(i)*advance,horizontal,vertical);
                if(origin.y>=content.y+content.height)break;
                params.posX=origin.x;params.posY=origin.y;
                if(!measureOnly)wi::font::Draw(wrappedLines[i].text,params,cmd);
            }
        }
        void Update(const wi::Canvas& canvas,float dt) override
        {
            if(dt<=0){wi::gui::Widget::Update(canvas,dt);return;}
            consumedText=false;
            if(authored.kind!=renegade::bridge::ScreenWidgetKind::TextInput)
            {
                wi::gui::Button::Update(canvas,dt);
                if (!hoverSound.empty())
                {
                    const bool over=IsEnabled() && IsVisible() &&
                        (GetState()==wi::gui::FOCUS || GetState()==wi::gui::ACTIVE);
                    if (!hovering && over && GetState()==wi::gui::FOCUS)
                    {
                        std::string error;
                        const auto& overrides=renegade::bridge::ProjectClickSounds(soundRoot).buttons;
                        const auto setting=overrides.find(soundKey);
                        if ((setting==overrides.end() || !setting->second.empty()) &&
                            !renegade::bridge::PlayScreenClick(soundRoot,hoverSound,error))
                            wi::backlog::post(error,wi::backlog::LogLevel::Warning);
                    }
                    hovering=over;
                }
                return;
            }
            wi::gui::Widget::Update(canvas,dt);
            const bool before=input.GetState()==wi::gui::ACTIVE;
            if(before)
            {
                const auto draft=input.GetCurrentInputValue();
                if(draft.size()>4096)
                {
                    controlDiagnostic="Text entry exceeds the 4096-byte safety bound.";
                    input.SetValue(std::get<std::string>(authored.control.value));input.Deactivate();
                }
                else if(wi::input::Press(wi::input::KEYBOARD_BUTTON_ENTER))
                {
                    auto candidate=authored.control;candidate.value=draft;
                    if(renegade::bridge::ValidateScreenControl(renegade::bridge::ScreenControlKind::TextInput,
                        candidate,controlDiagnostic))
                    {
                        if(!changeControl||!changeControl(draft))
                            controlDiagnostic="UI value unavailable; previous value retained.";
                        else controlDiagnostic.clear();
                    }
                    // Native editor fields offer arithmetic entry. User-facing text
                    // is always literal: consume Enter before that optional mechanic.
                    input.SetValue(std::get<std::string>(authored.control.value));input.Deactivate();
                }
            }
            input.font.params.style=fontStyle;
            input.font.params.size=std::max(1,static_cast<int>(std::round(authored.style.text.fontSize*accessibility.textScale*std::min(scaleX,scaleY))));
            input.SetVisible(IsVisible());input.SetEnabled(IsEnabled());
            input.SetPos(XMFLOAT2(translation.x,translation.y));input.SetSize(XMFLOAT2(scale.x,scale.y));
            input.force_disable=force_disable;input.Update(canvas,dt);input.force_disable=false;
            state=input.GetState();priority_change=false;
            consumedText=before||state==wi::gui::ACTIVE;
        }
        void PointerControl()
        {
            using namespace renegade::bridge;
            if(!changeControl)return;
            if(authored.kind==ScreenWidgetKind::Slider)
            {
                const auto p=wi::input::GetPointer();const auto& c=authored.control;
                const double ratio=std::clamp(double((p.x-translation.x)/std::max(1.0f,scale.x)),0.0,1.0);
                (void)changeControl(QuantizeScreenSlider(c,c.minimum+ratio*(c.maximum-c.minimum)));
            }
        }
        bool Adjust(int direction)
        {
            using namespace renegade::bridge;
            if(!changeControl)return false;
            const auto& c=authored.control;
            if(authored.kind==ScreenWidgetKind::Slider)
                return changeControl(QuantizeScreenSlider(c,std::get<double>(c.value)+direction*c.step));
            if(authored.kind==ScreenWidgetKind::Selector)
            {
                const auto count=static_cast<int>(c.options.size());
                const int index=(static_cast<int>(std::get<double>(c.value))+direction+count)%count;
                return changeControl(double(index));
            }
            return false;
        }
        bool ActivateValue()
        {
            using namespace renegade::bridge;
            if(authored.kind==ScreenWidgetKind::Toggle)
                return changeControl&&changeControl(!std::get<bool>(authored.control.value));
            if(authored.kind==ScreenWidgetKind::Selector)return Adjust(1);
            if(authored.kind==ScreenWidgetKind::TextInput)
            {input.SetAsActive(false);state=wi::gui::ACTIVE;consumedText=true;return true;}
            return authored.kind==ScreenWidgetKind::Slider;
        }

        void CancelInteraction() noexcept
        {
            // Deactivate means click-release in native Button mechanics.
            // Dormant instances cancel the gesture without emitting an action.
            if(authored.kind==renegade::bridge::ScreenWidgetKind::TextInput)input.Deactivate();consumedText=false;
            state=wi::gui::IDLE;priority_change=false;keyboardFocused=false;hovering=false;
        }

        ScreenInteractionState Interaction() const noexcept
        {
            if (renegade::bridge::IsScreenInteractive(authored.kind) &&
                !authored.enabled)
                return ScreenInteractionState::Disabled;
            if (previewState != ScreenInteractionState::Normal) return previewState;
            if (GetState() == wi::gui::ACTIVE)
                return ScreenInteractionState::Pressed;
            if (GetState() == wi::gui::FOCUS)
                return ScreenInteractionState::Hover;
            if (keyboardFocused) return ScreenInteractionState::Focused;
            return ScreenInteractionState::Normal;
        }

        void Render(
            const wi::Canvas& canvas,
            const wi::graphics::CommandList cmd) const override
        {
            wi::gui::Widget::Render(canvas, cmd);
            if (!IsVisible() || emptyCarouselCaption) return;
            const auto locationSample=locationFrame?renegade::bridge::SampleLocationText(*locationFrame,locationReducedMotion):renegade::bridge::LocationTextSample{};
            if(locationFrame&&!locationSample.visible)return;

            auto clipped = scissorRect;
            if (hasClip)
            {
                clipped.left = std::max(clipped.left, static_cast<int32_t>(std::ceil(clip.x)));
                clipped.top = std::max(clipped.top, static_cast<int32_t>(std::ceil(clip.y)));
                clipped.right = std::min(clipped.right, static_cast<int32_t>(std::floor(clip.x + clip.width)));
                clipped.bottom = std::min(clipped.bottom, static_cast<int32_t>(std::floor(clip.y + clip.height)));
            }
            ApplyScissor(canvas, clipped, cmd);
            const auto interaction = Interaction();
            auto style = renegade::bridge::ResolveAccessibleScreenStyle(authored.style,authored.kind,accessibility);
            if(locationFrame)style.opacity*=locationSample.opacity;
            if(authored.hurt){DrawHurtFeedback(canvas,cmd,style);return;}
            if(authored.navigation&&authored.navigation->minimap){DrawMinimap(canvas,cmd,clipped,style);return;}
            const auto& visual = SelectVisual(style, interaction);
            const float geometryScale = std::min(scaleX, scaleY);
            const float border = std::clamp(
                style.borderWidth * geometryScale,
                0.0f,
                std::min(scale.x, scale.y) * 0.5f);
            const float radius = style.cornerRadius * geometryScale;

            if (border > 0.0f)
            {
                DrawSurface(
                    nullptr, translation.x, translation.y, scale.x, scale.y,
                    radius, ToWickedColor(style.borderColor, style.opacity), cmd);
            }

            const auto resource = resources.find(interaction);
            const wi::Resource* image = (accessibility.contrast!=0 &&
                authored.kind!=renegade::bridge::ScreenWidgetKind::Image) || resource == resources.end() ?
                nullptr : &resource->second;
            const auto variant=pack.find(interaction);
            const auto* frame=variant==pack.end()?nullptr:&variant->second;
            // Selection belongs to persistent controls, never to a momentary button click.
            if (image && selectedArtwork.IsValid() && authored.kind==renegade::bridge::ScreenWidgetKind::Toggle &&
                std::get<bool>(authored.control.value) && !keyboardFocused &&
                (interaction==ScreenInteractionState::Normal || interaction==ScreenInteractionState::Hover))
            {
                image=&selectedArtwork;
                frame=&selectedFrame;
            }
            const auto surfaceColor = previewColour.value_or(image != nullptr && image->IsValid() ?
                visual.imageTint : visual.background);
            renegade::bridge::ScreenRect imageRect{
                translation.x+border,translation.y+border,scale.x-border*2,scale.y-border*2};
            if(image&&image->IsValid()&&authored.kind==renegade::bridge::ScreenWidgetKind::Image) {
                const auto& desc=image->GetTexture().GetDesc();
                imageRect=renegade::bridge::FitScreenImage(imageRect,float(desc.width),float(desc.height),authored.imageFit);
            }
            const auto* mediaTexture = !hideVideoForCameraOverride && videoFrame.IsValid() ? &videoFrame : cameraTexture;
            if(mediaTexture && mediaTexture->IsValid())
            {
                const auto rect=renegade::bridge::FitScreenImage(
                    {translation.x+border,translation.y+border,scale.x-border*2,scale.y-border*2},
                    float(mediaTexture->GetDesc().width),float(mediaTexture->GetDesc().height),authored.imageFit);
                wi::image::Params params(rect.x,rect.y,rect.width,rect.height,ToWickedColor(visual.imageTint,style.opacity));
                ApplyRounding(params,std::max(0.f,radius-border));
                if (authored.video && authored.video->additive)
                    params.blendFlag=wi::enums::BLENDMODE_ADDITIVE;
                wi::image::Draw(mediaTexture,params,cmd);
            }
            else if (frame && image && image->IsValid() && !authored.video)
                DrawPackImage(*image,*frame,imageRect,geometryScale,canvas.GetDPIScaling(),
                    ToWickedColor(surfaceColor,style.opacity),cmd);
            else if (!authored.video || hideVideoForCameraOverride || transparency==renegade::bridge::VideoTransparency::Opaque) DrawSurface(image,imageRect.x,imageRect.y,imageRect.width,imageRect.height,
                std::max(0.0f,radius-border),ToWickedColor(surfaceColor,style.opacity),cmd);

            DrawNavigation(canvas,cmd,clipped,style);

            if (authored.kind == renegade::bridge::ScreenWidgetKind::Progress)
            {
                const auto fillRect = renegade::bridge::ResolveScreenFillRect(
                    {translation.x, translation.y, scale.x, scale.y},
                    authored.fill, authored.fillDirection, border);
                if(authored.liquid)
                {
                    if(liquidFrame.IsValid())
                    {
                        wi::image::Params params(translation.x,translation.y,scale.x,scale.y,
                            ToWickedColor(visual.imageTint,style.opacity));
                        params.blendFlag=wi::enums::BLENDMODE_ALPHA;
                        wi::image::Draw(&liquidFrame,params,cmd);
                    }
                }
                else if (progressFillImage.IsValid())
                {
                    // Clip a full-width textured bar instead of shrinking the artwork.
                    auto fillClip = clipped;
                    fillClip.left = std::max(fillClip.left, static_cast<int32_t>(std::ceil(fillRect.x)));
                    fillClip.top = std::max(fillClip.top, static_cast<int32_t>(std::ceil(fillRect.y)));
                    fillClip.right = std::min(fillClip.right, static_cast<int32_t>(std::floor(fillRect.x + fillRect.width)));
                    fillClip.bottom = std::min(fillClip.bottom, static_cast<int32_t>(std::floor(fillRect.y + fillRect.height)));
                    if (fillClip.right > fillClip.left && fillClip.bottom > fillClip.top)
                    {
                        ApplyScissor(canvas, fillClip, cmd);
                        DrawSurface(&progressFillImage, translation.x + border, translation.y + border,
                            scale.x - border * 2.0f, scale.y - border * 2.0f,
                            std::max(0.0f, radius - border),
                            ToWickedColor(visual.imageTint, style.opacity), cmd);
                        ApplyScissor(canvas, clipped, cmd);
                    }
                }
                else
                    DrawSurface(nullptr, fillRect.x, fillRect.y, fillRect.width, fillRect.height,
                        std::max(0.0f, radius - border),
                        ToWickedColor(visual.foreground, style.opacity), cmd);
                if (progressFrameImage.IsValid())
                    DrawSurface(&progressFrameImage, translation.x, translation.y, scale.x, scale.y,
                        radius, ToWickedColor(visual.imageTint, style.opacity), cmd);
            }

            if(authored.kind==renegade::bridge::ScreenWidgetKind::Slider)
            {
                const auto& c=authored.control;
                const float fraction=float((std::get<double>(c.value)-c.minimum)/(c.maximum-c.minimum));
                const float y=translation.y+scale.y*.78f;
                DrawSurface(nullptr,translation.x+border,y,scale.x-border*2,std::max(3.0f,scale.y*.08f),
                    0,ToWickedColor(visual.background,style.opacity),cmd);
                DrawSurface(nullptr,translation.x+border,y,(scale.x-border*2)*fraction,std::max(3.0f,scale.y*.08f),
                    0,ToWickedColor(visual.foreground,style.opacity),cmd);
                const float knob=std::max(6.0f,scale.y*.15f);
                DrawSurface(nullptr,translation.x+(scale.x-knob)*fraction,y-knob*.3f,knob,knob,
                    knob*.5f,ToWickedColor(visual.foreground,style.opacity),cmd);
            }
            if (authored.kind == renegade::bridge::ScreenWidgetKind::Text ||
                renegade::bridge::IsScreenInteractive(authored.kind))
            {
                wi::font::Params params;
                const auto& text = style.text;
                params.size = std::max(1, static_cast<int>(std::round(
                    text.fontSize * geometryScale)));
                params.style = locationFontStyle>=0?locationFontStyle:fontStyle;
                params.spacingX = text.characterSpacing * geometryScale;
                params.spacingY = text.lineSpacing * geometryScale;
                params.softness = text.softness;
                params.bolden = text.bolden;
                params.shadowColor = ToWickedColor(
                    text.shadowColor, style.opacity);
                params.shadow_offset_x = text.shadowOffsetX * geometryScale;
                params.shadow_offset_y = text.shadowOffsetY * geometryScale;
                params.shadow_softness = text.shadowSoftness;
                params.shadow_bolden = text.shadowBolden;
                params.h_align = ToWickedAlignment(text.horizontalAlignment);
                params.v_align = ToWickedAlignment(text.verticalAlignment);
                params.color = ToWickedColor(visual.foreground, style.opacity);

                const float left = translation.x + border;
                const float top = translation.y + border;
                const float width = std::max(0.0f, scale.x - border * 2.0f);
                const float height = std::max(0.0f, scale.y - border * 2.0f);
                params.posX = text.horizontalAlignment ==
                        ScreenHorizontalAlignment::Center ? left + width * 0.5f :
                    (text.horizontalAlignment == ScreenHorizontalAlignment::Right ?
                        left + width : left);
                params.posY = text.verticalAlignment ==
                        ScreenVerticalAlignment::Center ? top + height * 0.5f :
                    (text.verticalAlignment == ScreenVerticalAlignment::Bottom ?
                        top + height : top);
                params.h_wrap = text.wrap ? width : -1.0f;
                std::string display=carouselCaptionText ? *carouselCaptionText :
                    (displayedHint.empty() ? authored.text : displayedHint);
                if(locationFrame){
                    display=locationFrame->text;
                    params.posX+=locationSample.x*geometryScale;params.posY+=locationSample.y*geometryScale;
                }
                if(renegade::bridge::IsScreenValueControl(authored.kind))
                {
                    using namespace renegade::bridge;
                    const auto value=ScreenControlDisplay(ScreenControlKindFor(authored.kind),authored.control);
                    if(authored.kind==ScreenWidgetKind::TextInput)
                    {
                        display=input.GetState()==wi::gui::ACTIVE?const_cast<ScreenSurface*>(this)->input.GetCurrentInputValue():value;
                        if(input.GetState()!=wi::gui::ACTIVE&&display.empty())display=authored.text;
                    }
                    else display+=(display.empty()?"":" // ")+value;
                }
                auto textClip=clipped;
                textClip.left=std::max(textClip.left,static_cast<int32_t>(std::ceil(left)));
                textClip.top=std::max(textClip.top,static_cast<int32_t>(std::ceil(top)));
                textClip.right=std::min(textClip.right,static_cast<int32_t>(std::floor(left+width)));
                textClip.bottom=std::min(textClip.bottom,static_cast<int32_t>(std::floor(top+height)));
                ApplyScissor(canvas,textClip,cmd);
                const auto drawText=[&](wi::font::Params pass,float dx,float dy) {
                    pass.posX+=dx;pass.posY+=dy;
                    if(text.wrap&&authored.kind!=renegade::bridge::ScreenWidgetKind::TextInput)
                        DrawWrappedText(display,pass,{left+dx,top+dy,width,height},
                            text.horizontalAlignment,text.verticalAlignment,cmd);
                    else wi::font::Draw(display,pass,cmd);
                };
                const float offsetX=locationFrame?locationSample.x*geometryScale:0.f;
                const float offsetY=locationFrame?locationSample.y*geometryScale:0.f;
                // params already contains the unwrapped offset. Give both paths one origin.
                params.posX-=offsetX;params.posY-=offsetY;
                const auto glitch=locationFrame?renegade::bridge::SampleLocationGlitch(*locationFrame,locationReducedMotion):
                    renegade::bridge::LocationGlitchSample{};
                if(authored.kind==renegade::bridge::ScreenWidgetKind::TextInput&&input.GetState()==wi::gui::ACTIVE)
                    const_cast<ScreenSurface*>(this)->input.RenderEditor(canvas,cmd,params,textClip);
                else if(!glitch.active)drawText(params,offsetX,offsetY);
                else {
                    // Prime the same wrapped layout used to draw the label. No alternate font layout.
                    if(text.wrap)DrawWrappedText(display,params,{left,top,width,height},
                        text.horizontalAlignment,text.verticalAlignment,cmd,true);
                    const float blockHeight=text.wrap?
                        std::max(1.f,float(params.size)+params.spacingY)*float(wrappedLines.size()):
                        wi::font::TextSize(display,params).y;
                    const float blockTop=text.verticalAlignment==ScreenVerticalAlignment::Center?top+(height-blockHeight)*.5f:
                        text.verticalAlignment==ScreenVerticalAlignment::Bottom?top+height-blockHeight:top;
                    struct Cut {int top,bottom;float shift;};
                    std::array<Cut,2> cuts;
                    for(size_t i=0;i<cuts.size();++i){
                        const auto& band=glitch.bands[i];
                        cuts[i]={std::clamp(int(std::floor(blockTop+band.start*blockHeight)),textClip.top,textClip.bottom),
                            std::clamp(int(std::ceil(blockTop+(band.start+band.height)*blockHeight)),textClip.top,textClip.bottom),
                            band.offsetX*geometryScale};
                    }
                    auto segment=textClip;
                    for(const auto& cut:cuts){
                        segment.bottom=cut.top;
                        if(segment.bottom>segment.top){ApplyScissor(canvas,segment,cmd);drawText(params,0,0);}
                        segment.top=cut.bottom;
                    }
                    segment.bottom=textClip.bottom;
                    if(segment.bottom>segment.top){ApplyScissor(canvas,segment,cmd);drawText(params,0,0);}
                    for(const auto& cut:cuts)if(cut.bottom>cut.top){
                        auto bandClip=textClip;bandClip.top=cut.top;bandClip.bottom=cut.bottom;ApplyScissor(canvas,bandClip,cmd);
                        auto ghost=params;ghost.shadowColor=wi::Color(0,0,0,0);
                        const auto alpha=uint8_t(float(params.color.getA())*.65f);
                        ghost.color=wi::Color(255,65,125,alpha);
                        drawText(ghost,cut.shift-glitch.separation*geometryScale,0);
                        ghost.color=wi::Color(55,220,255,alpha);
                        drawText(ghost,cut.shift+glitch.separation*geometryScale,0);
                        drawText(params,cut.shift,0);
                    }
                }
                ApplyScissor(canvas,clipped,cmd);
                if(!controlDiagnostic.empty())
                {
                    DrawSurface(nullptr,translation.x,translation.y+std::max(0.0f,scale.y-16.0f),
                        scale.x,std::min(16.0f,scale.y),0,wi::Color(12,16,22,240),cmd);
                    wi::font::Params issue;issue.posX=translation.x+4;issue.posY=translation.y+scale.y-13;
                    issue.size=10;issue.h_wrap=std::max(1.0f,scale.x-8);issue.color=wi::Color(255,100,100,255);
                    wi::font::Draw(controlDiagnostic,issue,cmd);
                }
            }
            // A focused semantic colour alone can be indistinguishable from
            // hover/normal creator styling. Always add a bounded dual-contrast
            // outline for keyboard/gamepad focus. Both strokes remain visible
            // against either light or dark surfaces without recolouring the
            // creator's content, and use the exact shared runtime geometry.
            if(keyboardFocused && IsEnabled() && authored.enabled &&
                renegade::bridge::IsScreenInteractive(authored.kind))
            {
                const float stroke=std::min(std::clamp(accessibility.focusWidth*geometryScale,1.0f,8.0f),
                    std::min(scale.x,scale.y)/6.0f);
                if(scale.x>stroke*5.0f && scale.y>stroke*5.0f)
                {
                    const auto outline=[&](const float inset,const wi::Color colour)
                    {
                        const float x=translation.x+inset,y=translation.y+inset;
                        const float w=scale.x-2.0f*inset,h=scale.y-2.0f*inset;
                        DrawSurface(nullptr,x,y,w,stroke,0,colour,cmd);
                        DrawSurface(nullptr,x,y+h-stroke,w,stroke,0,colour,cmd);
                        DrawSurface(nullptr,x,y+stroke,stroke,h-2.0f*stroke,0,colour,cmd);
                        DrawSurface(nullptr,x+w-stroke,y+stroke,stroke,h-2.0f*stroke,0,colour,cmd);
                    };
                    outline(0.0f,wi::Color(0,0,0,255));
                    outline(stroke,ToWickedColor(renegade::bridge::ScreenAccessibleFocusColor(accessibility),1));
                }
            }
        }

        const char* GetWidgetTypeName() const override
        {
            return "RenegadeScreenSurface";
        }
    };
}

namespace renegade::screen
{
    bool BuildScreenRenderItems(
        const bridge::ScreenDocument& document,
        const float outputWidth,
        const float outputHeight,
        const std::unordered_map<bridge::StableId, ScreenInteractionState>&
            interactions,
        std::vector<ScreenRenderItem>& items,
        std::string& error,float layoutWidth)
    {
        bridge::ScreenCanvasTransform canvas;
        if (!bridge::ResolveScreenCanvasTransform(
                document, outputWidth, outputHeight, canvas, error))
        {
            return false;
        }
        const float metricScale = std::min(canvas.scaleX, canvas.scaleY);
        items.clear();
        items.reserve(document.widgets.size());
        std::vector<bridge::ScreenRect> designRects;
        if(!bridge::ResolveScreenWidgetRects(document,designRects,error,layoutWidth==0?outputWidth:layoutWidth))return false;
        std::size_t widgetIndex=0;
        for (const auto& widget : document.widgets)
        {
            const auto& designRect=designRects[widgetIndex++];
            ScreenInteractionState interaction = ScreenInteractionState::Normal;
            const auto requested = interactions.find(widget.id);
            if (requested != interactions.end()) interaction = requested->second;
            if (bridge::IsScreenInteractive(widget.kind) &&
                !widget.enabled)
                interaction = ScreenInteractionState::Disabled;

            ScreenRenderItem item;
            item.widgetId = widget.id;
            item.kind = widget.kind;
            // Hurt effects cover the gameplay viewport, including the bands
            // left by a fitted HUD design. Keep authored partial rectangles
            // editable as proportional viewport regions; ordinary HUD widgets
            // retain their selected Fit/Fill/Stretch transform.
            const float scaleX=widget.hurt?outputWidth/document.designWidth:canvas.scaleX;
            const float scaleY=widget.hurt?outputHeight/document.designHeight:canvas.scaleY;
            const float offsetX=widget.hurt?0:canvas.offsetX;
            const float offsetY=widget.hurt?0:canvas.offsetY;
            item.logicalRect = {
                offsetX + designRect.x * scaleX,
                offsetY + designRect.y * scaleY,
                designRect.width * scaleX,
                designRect.height * scaleY,
            };
            item.scaleX = scaleX;
            item.scaleY = scaleY;
            item.interaction = interaction;
            item.visual = SelectVisual(widget.style, interaction);
            item.borderColor = widget.style.borderColor;
            item.borderWidth = widget.style.borderWidth * metricScale;
            item.cornerRadius = widget.style.cornerRadius * metricScale;
            item.opacity = widget.style.opacity;
            item.fill = widget.fill;
            item.fillDirection = widget.fillDirection;
            if(bridge::IsScreenValueControl(widget.kind))
            {
                if(!bridge::ValidateScreenControl(bridge::ScreenControlKindFor(widget.kind),widget.control,error))
                {items.clear();return false;}
                item.controlValue=widget.control.value;
                if(widget.kind==bridge::ScreenWidgetKind::Slider)
                    item.controlFraction=float((std::get<double>(widget.control.value)-widget.control.minimum)/
                        (widget.control.maximum-widget.control.minimum));
            }
            if (widget.kind == bridge::ScreenWidgetKind::Progress)
                item.fillRect = bridge::ResolveScreenFillRect(
                    item.logicalRect, widget.fill, widget.fillDirection, item.borderWidth);
            item.fontSize = widget.style.text.fontSize * metricScale;
            item.characterSpacing =
                widget.style.text.characterSpacing * metricScale;
            item.lineSpacing = widget.style.text.lineSpacing * metricScale;
            item.shadowOffsetX = widget.style.text.shadowOffsetX * metricScale;
            item.shadowOffsetY = widget.style.text.shadowOffsetY * metricScale;
            item.visible = VisibleInHierarchy(document,widget);
            item.enabled = widget.enabled;
            items.push_back(std::move(item));
        }
        error.clear();
        return true;
    }

    bool BuildScreenRenderItemsInViewport(
        const bridge::ScreenDocument& document,
        const bridge::ScreenRect& viewport,
        const std::unordered_map<bridge::StableId, ScreenInteractionState>&
            interactions,
        std::vector<ScreenRenderItem>& items,
        std::string& error,float layoutWidth)
    {
        if (!std::isfinite(viewport.x) || !std::isfinite(viewport.y) ||
            !std::isfinite(viewport.width) ||
            !std::isfinite(viewport.height) || viewport.width <= 0.0f ||
            viewport.height <= 0.0f)
        {
            items.clear();
            error = "Screen render viewport must have finite positive geometry.";
            return false;
        }
        if (!BuildScreenRenderItems(
                document, viewport.width, viewport.height, interactions,
                items, error,layoutWidth))
        {
            return false;
        }
        for (auto& item : items)
        {
            item.logicalRect.x += viewport.x;
            item.logicalRect.y += viewport.y;
            if (item.kind == bridge::ScreenWidgetKind::Progress)
            {
                item.fillRect.x += viewport.x;
                item.fillRect.y += viewport.y;
            }
        }
        return true;
    }

    bool BuildAnimatedScreenRenderItems(const bridge::ScreenDocument& document,
        const bridge::ScreenRect& viewport,double seconds,bool reducedMotion,
        const std::unordered_map<bridge::StableId,ScreenInteractionState>& interactions,
        std::vector<ScreenRenderItem>& items,std::string& error,float layoutWidth)
    {
        if(!std::isfinite(seconds)||seconds<0)
        {items.clear();error="Animation clock must be finite and nonnegative.";return false;}
        if(!BuildScreenRenderItemsInViewport(document,viewport,interactions,items,error,layoutWidth))return false;
        const auto base=items;
        std::unordered_map<bridge::StableId,std::size_t> indices;
        for(std::size_t i=0;i<document.widgets.size();++i)indices.emplace(document.widgets[i].id,i);
        for(std::size_t i=0;i<items.size();++i)
        {
            auto& item=items[i];auto index=i;
            for(std::size_t depth=0;depth<=document.widgets.size();++depth)
            {
                const auto& widget=document.widgets[index];
                if(!bridge::ValidateScreenAnimations(widget.animations,
                    widget.kind==bridge::ScreenWidgetKind::Progress,error)){items.clear();return false;}
                float dx=0,dy=0,scale=1,opacity=1;
                for(const auto& track:widget.animations)
                {
                    const float v=bridge::EvaluateScreenAnimation(track,seconds,reducedMotion);
                    switch(track.property)
                    {
                    case bridge::ScreenAnimationProperty::Opacity:opacity=v;break;
                    case bridge::ScreenAnimationProperty::OffsetX:dx=v;break;
                    case bridge::ScreenAnimationProperty::OffsetY:dy=v;break;
                    case bridge::ScreenAnimationProperty::Scale:scale=v;break;
                    case bridge::ScreenAnimationProperty::Fill:if(index==i)item.fill=v;break;
                    }
                }
                const auto& bounds=base[index].logicalRect;
                const float cx=bounds.x+bounds.width*.5f,cy=bounds.y+bounds.height*.5f;
                auto& rect=item.logicalRect;
                rect.x=cx+(rect.x-cx)*scale+dx*base[index].scaleX;
                rect.y=cy+(rect.y-cy)*scale+dy*base[index].scaleY;
                rect.width*=scale;rect.height*=scale;
                item.scaleX*=scale;item.scaleY*=scale;
                item.fontSize*=scale;item.characterSpacing*=scale;item.lineSpacing*=scale;
                item.shadowOffsetX*=scale;item.shadowOffsetY*=scale;
                item.borderWidth*=scale;item.cornerRadius*=scale;item.opacity*=opacity;
                if(widget.parentId.empty())break;
                const auto parent=indices.find(widget.parentId);
                if(parent==indices.end()||depth==document.widgets.size())
                {items.clear();error="Animation parent hierarchy is invalid.";return false;}
                index=parent->second;
            }
            const auto& rect=item.logicalRect;
            if(!std::isfinite(rect.x)||!std::isfinite(rect.y)||!std::isfinite(rect.width)||
                !std::isfinite(rect.height)||!std::isfinite(item.fontSize))
            {items.clear();error="Animated geometry exceeded finite range.";return false;}
            if(item.kind==bridge::ScreenWidgetKind::Progress)
                item.fillRect=bridge::ResolveScreenFillRect(rect,item.fill,item.fillDirection,item.borderWidth);
        }
        error.clear();return true;
    }

    bool ApplyScreenTransitionFrame(const bridge::ScreenDocument& document,
        const bridge::ScreenRect& viewport,const bridge::ScreenTransitionFrame& frame,
        std::vector<ScreenRenderItem>& items,std::string& error)
    {
        if(!std::isfinite(frame.opacity)||frame.opacity<0||frame.opacity>1||
            !std::isfinite(frame.scale)||frame.scale<=0||frame.scale>64||
            !std::isfinite(frame.offsetX)||!std::isfinite(frame.offsetY)||
            std::abs(frame.offsetX)>32768||std::abs(frame.offsetY)>32768)
        {error="Invalid Screen transition frame.";return false;}
        bridge::ScreenCanvasTransform canvas;
        if(!bridge::ResolveScreenCanvasTransform(document,viewport.width,viewport.height,canvas,error))return false;
        if(frame.opacity==1&&frame.scale==1&&frame.offsetX==0&&frame.offsetY==0)
        {error.clear();return true;} // exact legacy geometry; no active-frame transform work
        const float cx=viewport.x+viewport.width*.5f,cy=viewport.y+viewport.height*.5f;
        for(auto& item:items)
        {
            auto& rect=item.logicalRect;
            rect.x=cx+(rect.x-cx)*frame.scale+frame.offsetX*canvas.scaleX;
            rect.y=cy+(rect.y-cy)*frame.scale+frame.offsetY*canvas.scaleY;
            rect.width*=frame.scale;rect.height*=frame.scale;
            item.scaleX*=frame.scale;item.scaleY*=frame.scale;
            item.opacity*=frame.opacity;item.fontSize*=frame.scale;
            item.characterSpacing*=frame.scale;item.lineSpacing*=frame.scale;
            item.shadowOffsetX*=frame.scale;item.shadowOffsetY*=frame.scale;
            item.borderWidth*=frame.scale;item.cornerRadius*=frame.scale;
            if(item.kind==bridge::ScreenWidgetKind::Progress)
                item.fillRect=bridge::ResolveScreenFillRect(rect,item.fill,item.fillDirection,item.borderWidth);
        }
        error.clear();return true;
    }

    // One native GUI root per Screen instance. Native focus must never
    // reorder authored surfaces or interleave widgets from different Screens.
    class ScreenInstanceRoot final : public wi::gui::Widget
    {
    public:
        std::vector<ScreenSurface*> surfaces;
        void Update(const wi::Canvas& canvas,float dt) override
        {
            Widget::Update(canvas,dt);
            state=wi::gui::IDLE;priority_change=false;
            if(!IsVisible())return;
            const auto pointer=wi::input::GetPointer();
            const auto clip=parent?parent->scissorRect:scissorRect;
            const bool outside=parent && (pointer.x<clip.left || pointer.x>=clip.right || pointer.y<clip.top || pointer.y>=clip.bottom);
            bool blocked=force_disable || outside;
            for(auto it=surfaces.rbegin();it!=surfaces.rend();++it)
            {
                auto* surface=*it;
                surface->force_disable=blocked;
                surface->Update(canvas,dt);
                surface->force_disable=false;
                if(parent)
                {
                    auto& r=surface->scissorRect;
                    r.left=std::max(r.left,clip.left);r.right=std::min(r.right,clip.right);
                    r.top=std::max(r.top,clip.top);r.bottom=std::min(r.bottom,clip.bottom);
                }
                surface->priority_change=false;
                if(surface->IsVisible() && surface->IsEnabled() && surface->GetState()>wi::gui::IDLE)
                {blocked=true;state=wi::gui::FOCUS;}
            }
        }
        void Render(const wi::Canvas& canvas,wi::graphics::CommandList cmd) const override
        {
            if(!IsVisible())return;
            for(const auto* surface:surfaces)surface->Render(canvas,cmd);
        }
    };

    bool BuildAccessibleScreenRenderItems(const bridge::ScreenDocument& document,
        const bridge::ScreenRect& viewport,const bridge::ScreenAccessibilitySettings& settings,
        const bridge::ScreenAnimationPreview& animation,const bridge::ScreenTransitionFrame& transition,
        const std::unordered_map<bridge::StableId,ScreenInteractionState>& interactions,
        std::vector<ScreenRenderItem>& items,std::string& error,float layoutWidth)
    {
        if(!bridge::ValidateScreenAccessibilitySettings(settings))
        {error="Invalid accessibility geometry settings.";return false;}
        // The common/default path does not copy documents.
        bridge::ScreenDocument scaled;
        const bridge::ScreenDocument* layout=&document;
        if(settings.uiScale!=1)
        {
            scaled=document;
            scaled.designWidth/=settings.uiScale;scaled.designHeight/=settings.uiScale;
            scaled.safeArea.left/=settings.uiScale;scaled.safeArea.right/=settings.uiScale;
            scaled.safeArea.top/=settings.uiScale;scaled.safeArea.bottom/=settings.uiScale;
            layout=&scaled;
        }
        const float logicalWidth=(layoutWidth>0?layoutWidth:viewport.width)/settings.uiScale;
        const bool built=animation.active?
            BuildAnimatedScreenRenderItems(*layout,viewport,animation.seconds,animation.reducedMotion,
                interactions,items,error,logicalWidth):
            BuildScreenRenderItemsInViewport(*layout,viewport,interactions,items,error,logicalWidth);
        if(!built)return false;
        for(auto& item:items)
        {
            if(!bridge::IsScreenInteractive(item.kind)||settings.minimumTargetSize==0)continue;
            // Grow the visible surface and input surface together; never create
            // an invisible overlapping hit slop region. Ordering stays authored.
            const auto width=std::max(item.logicalRect.width,settings.minimumTargetSize);
            const auto height=std::max(item.logicalRect.height,settings.minimumTargetSize);
            item.logicalRect.x-=(width-item.logicalRect.width)*.5f;
            item.logicalRect.y-=(height-item.logicalRect.height)*.5f;
            item.logicalRect.width=width;item.logicalRect.height=height;
        }
        return ApplyScreenTransitionFrame(*layout,viewport,transition,items,error);
    }

    struct ScreenRenderer::Impl
    {
        bridge::ScreenDocument document;
        std::string projectRoot;
        ActivateSink activateSink;
        ControlSink controlSink;
        DragSink dragSink;
        ScreenInstanceRoot root;
        wi::graphics::Shader videoMatteShader,liquidShader,minimapShader;
        std::unique_ptr<ScreenCameraFeed> feed;
        ScreenSurface* cameraSurface=nullptr;
        bool feedAttempted=false;
        std::uint64_t cameraRevision=0;
        bool attached=false;
        wi::gui::Window* embeddedParent=nullptr;
        std::vector<std::unique_ptr<ScreenSurface>> surfaces;
        std::unordered_map<bridge::StableId, ScreenSurface*> byId;
        std::map<bridge::StableId,bridge::ScreenWidget> navigationOriginal;
        std::map<bridge::StableId,bool> navigationVisibility,navigationBindingVisibility;
        std::set<bridge::StableId> navigationDynamic,hurtDynamic;
        std::uint64_t hurtRevision=UINT64_MAX;
        std::set<std::string> navigationGlobalArtwork;
        std::uint64_t navigationRevision=UINT64_MAX;

        std::unordered_map<bridge::StableId, bridge::ScreenRect> logicalRects;
        struct ScrollThumb {bridge::StableId trackId;float position=0;float fraction=1;};
        std::unordered_map<bridge::StableId,ScrollThumb> scrollThumbs;
        bridge::ScreenRect viewport;
        bool hasViewport = false;
        bridge::ScreenRect clip;
        bool hasClip = false;
        bool inputEnabled = true;
        bool loaded = false;
        // Static Screen geometry is stable between authored edits and viewport
        // changes. Avoid rebuilding hundreds of slot rects every editor frame.
        bool layoutDirty = true;
        float lastLayoutWidth = -1, lastLayoutHeight = -1;
        bridge::ScreenAnimationPreview animation;
        bridge::ScreenTransitionFrame transition;
        bridge::ScreenAccessibilitySettings accessibility;
    };

    ScreenRenderer::ScreenRenderer() : impl_(std::make_unique<Impl>()) {}
    ScreenRenderer::~ScreenRenderer() = default;
    ScreenRenderer::ScreenRenderer(ScreenRenderer&&) noexcept = default;
    ScreenRenderer& ScreenRenderer::operator=(ScreenRenderer&&) noexcept = default;

    static void ConfigureScreenMedia(ScreenSurface& surface,const bridge::ScreenWidget& widget,
        const std::string& projectRoot,const bridge::StableId& projectId)
    {
        surface.videoAudio.reset();
        surface.videoFrame={};
        surface.matteFrame={};
        surface.matteDisplayOrder=-1;
        surface.transparency=bridge::VideoTransparency::Opaque;
        surface.videoInstance={};
        surface.videoResource={};
        surface.hintDeck.reset();
        surface.displayedHint.clear();
        surface.hintSeconds=0;
        surface.videoDetails.clear();
            if (!widget.hintListPath.empty())
            {
                std::string file,diagnostic;
                if (bridge::ResolveScreenResourcePath(projectRoot,widget.hintListPath,file,diagnostic))
                {
                    std::ifstream input(std::filesystem::u8path(file));
                    std::vector<std::string> hints;
                    for (std::string line;std::getline(input,line);)
                    {
                        if (!line.empty() && line.back()=='\r') line.pop_back();
                        if (line.find_first_not_of(" \t")!=std::string::npos) hints.push_back(line);
                    }
                    if (!hints.empty())
                    {
                        static std::map<std::string,std::shared_ptr<ScreenSurface::HintDeck>> decks;
                        auto& deck=decks[file];
                        if (!deck || deck->original!=hints)
                        {
                            deck=std::make_shared<ScreenSurface::HintDeck>();
                            deck->original=std::move(hints);
                        }
                        surface.hintDeck=deck;
                        surface.displayedHint=deck->Next();
                    }
                }
            }
            if (widget.video && !widget.video->assetId.empty())
            {
                bridge::PreparedVideoAsset prepared;
                std::string diagnostic;
                if (bridge::PrepareVideoAsset(projectRoot,projectId,widget.video->assetId,prepared,diagnostic) ||
                    bridge::PreparePackagedVideo(projectRoot,projectId,widget.video->assetId,prepared,diagnostic))
                    surface.videoResource=bridge::LoadPreparedVideoAsset(prepared,diagnostic);
                if (surface.videoResource.IsValid() && wi::video::CreateVideoInstance(
                    &surface.videoResource.GetVideo(), &surface.videoInstance))
                {
                    surface.transparency=widget.video->transparency;
                    if (surface.transparency==bridge::VideoTransparency::Auto)
                    {
                        // Content identity also recognises previously imported stock clips.
                        if (prepared.payloadHash=="fnv1a64:b01c7fbba36f62e0") surface.transparency=bridge::VideoTransparency::RemoveBlack;
                        else if (prepared.payloadHash=="fnv1a64:d4a973200ee74894") surface.transparency=bridge::VideoTransparency::SoftSmoke;
                        else surface.transparency=bridge::VideoTransparency::Opaque;
                    }
                    const auto& video=surface.videoResource.GetVideo();
                    surface.videoDetails=std::to_string(video.width)+" x "+std::to_string(video.height)+" / "+
                        std::to_string(static_cast<int>(std::round(video.average_frames_per_second)))+" fps / "+
                        std::to_string((prepared.payload.size()+1023)/1024)+" KiB";
                    surface.videoInstance.flags |= wi::video::VideoInstance::Flags::Playing;
                    if (!widget.video->mute && prepared.sourceFormat==bridge::ResourceSourceFormat::Mp4)
                    {
                        surface.videoAudio=std::make_unique<ScreenVideoAudio>();
                        if (!surface.videoAudio->Open(prepared.payload)) surface.videoAudio.reset();
                    }
                    if (widget.video->loop) surface.videoInstance.flags |= wi::video::VideoInstance::Flags::Looped;
                }
                else wi::backlog::post("Screen video unavailable: "+diagnostic,wi::backlog::LogLevel::Warning);
            }
    }

    void ScreenRenderer::SetWidgetMedia(const bridge::StableId& id,
        const std::optional<bridge::ScreenVideoPanel>& video,const std::string& hints)
    {
        const auto it=impl_->byId.find(id);
        if (it==impl_->byId.end()) return;
        auto& surface=*it->second;
        surface.authored.video=video;
        surface.authored.hintListPath=hints;
        ConfigureScreenMedia(surface,surface.authored,impl_->projectRoot,impl_->document.envelope.projectId);
    }

    bool ScreenRenderer::Load(
        const bridge::ScreenDocument& authoredDocument,
        const std::string& projectRoot,
        wi::RenderPath2D& renderPath,
        ActivateSink activateSink,
        std::string& error, ControlSink controlSink,DragSink dragSink)
    {
        return LoadResources(authoredDocument,projectRoot,renderPath,std::move(activateSink),
            error,std::move(controlSink),std::move(dragSink),nullptr);
    }

    bool ScreenRenderer::LoadPackPreview(const bridge::ScreenDocument& doc,
        const std::string& root,wi::RenderPath2D& path,
        const std::unordered_map<std::string,std::string>& files,std::string& error)
    {
        return LoadResources(doc,root,path,{},error,{},{},&files);
    }

    bool ScreenRenderer::LoadResources(const bridge::ScreenDocument& authoredDocument,
        const std::string& projectRoot,wi::RenderPath2D& renderPath,
        ActivateSink activateSink,std::string& error,ControlSink controlSink,DragSink dragSink,
        const std::unordered_map<std::string,std::string>* files)
    {
        bridge::ScreenDocument document;
        if(!bridge::ResolveScreenTheme(projectRoot,authoredDocument,document,error))return false;
        Reset(renderPath);
        if (!bridge::ValidateScreenDocument(
                document, document.envelope.projectId, error))
        {
            return false;
        }

        impl_->document = document;
        impl_->projectRoot = projectRoot;
        impl_->activateSink = std::move(activateSink);
        impl_->controlSink=std::move(controlSink);
        impl_->dragSink=std::move(dragSink);

        // A grid can reference identical artwork hundreds of times across
        // normal/hover/pressed/focused/disabled states. Resolve/load once per
        // preview reload, then share the retained Wicked resource handles.
        std::unordered_map<std::string, wi::Resource> resourceCache;
        resourceCache.reserve(32);
        const auto loadResource = [&projectRoot, &error, &resourceCache, files](
            const std::string& resourcePath, wi::Resource& resource)
        {
            if (resourcePath.empty()) return true;
            const auto cached = resourceCache.find(resourcePath);
            if (cached != resourceCache.end()) {
                resource = cached->second;
                return true;
            }
            std::string resolved;
            if (files && files->count(resourcePath)) resolved=files->at(resourcePath);
            else if (!bridge::ResolveScreenResourcePath(
                    projectRoot, resourcePath, resolved, error))
                return false;
            resource = wi::resourcemanager::Load(resolved);
            if (!resource.IsValid())
            {
                error = "Wicked could not load Screen resource: " + resolved;
                return false;
            }
            resourceCache.emplace(resourcePath, resource);
            return true;
        };

        // Wicked renders GUI storage in reverse. Reverse insertion preserves
        // authored back-to-front order without mutating the Screen document.
        for (auto iterator = document.widgets.begin();
             iterator != document.widgets.end(); ++iterator)
        {
            const auto& widget = *iterator;
            auto surface = std::make_unique<ScreenSurface>();
            surface->Create(widget.name + "#" + widget.id);
            surface->authored = widget;
            surface->SetVisible(VisibleInHierarchy(document,widget));
            surface->SetEnabled(
                impl_->inputEnabled &&
                bridge::IsScreenInteractive(widget.kind) && widget.enabled);
            surface->SetText(widget.text);
            if(widget.hurt&&!surface->LoadHurtArtwork(projectRoot,error)){Reset(renderPath);return false;}
            if(widget.navigation){impl_->navigationOriginal[widget.id]=widget;if(!surface->LoadNavigationArtwork(projectRoot,error)){Reset(renderPath);return false;}}
            ConfigureScreenMedia(*surface,widget,projectRoot,document.envelope.projectId);
            surface->SetShadowRadius(0.0f);
            if (widget.kind == bridge::ScreenWidgetKind::Progress)
            {
                if (!loadResource(widget.progressFrameResourcePath, surface->progressFrameImage) ||
                    !loadResource(widget.progressFillResourcePath, surface->progressFillImage))
                { Reset(renderPath); return false; }
            }

            if(widget.liquid&&!loadResource(widget.liquid->mask,surface->liquidMask))
            {Reset(renderPath);return false;}
            if(widget.carousel)
            {
                for(const auto& slide:widget.carousel->entries)
                {
                    wi::Resource image;
                    if(!loadResource(slide.image,image)){Reset(renderPath);return false;}
                    surface->carouselOrder.push_back(surface->carouselImages.size());
                    surface->carouselImages.push_back(std::move(image));
                }
                if(widget.carousel->shuffle)
                    std::shuffle(surface->carouselOrder.begin(),surface->carouselOrder.end(),surface->carouselRandom);
            }
            std::string primary = widget.style.normal.imageResourcePath;
            if (primary.empty() && widget.kind == bridge::ScreenWidgetKind::Image)
                primary = widget.resourcePath;
            for (const auto interaction : {
                    ScreenInteractionState::Normal,
                    ScreenInteractionState::Hover,
                    ScreenInteractionState::Pressed,
                    ScreenInteractionState::Focused,
                    ScreenInteractionState::Disabled})
            {
                const auto& visual = SelectVisual(widget.style, interaction);
                const std::string path = visual.imageResourcePath.empty() ?
                    primary : visual.imageResourcePath;
                wi::Resource resource;
                if (!loadResource(path, resource))
                {
                    Reset(renderPath);
                    return false;
                }
                bridge::ScreenPackArtwork art;
                if (bridge::ScreenPackArtwork::Parse(path,art))
                {
                    auto& frame=surface->pack[interaction];
                    frame.art=art;
                    if (!loadResource(bridge::ScreenPackArtwork::High(path),frame.high))
                    { Reset(renderPath); return false; }
                    if (interaction==ScreenInteractionState::Normal && art.button)
                    {
                        if (widget.kind==bridge::ScreenWidgetKind::Toggle)
                        {
                            surface->selectedFrame.art=art;
                            if (!loadResource(art.Texture("selected"),surface->selectedArtwork) ||
                                !loadResource(art.Texture("selected",true),surface->selectedFrame.high))
                            { Reset(renderPath);return false; }
                        }
                        if (!files)
                        {
                            surface->soundRoot=projectRoot;
                            surface->soundKey={document.envelope.documentId,widget.id};
                            surface->pressSound=art.folder+"button_press.wav";
                            surface->hoverSound=art.folder+"hover.wav";
                        }
                    }
                }
                surface->resources.emplace(interaction, std::move(resource));
            }

            if (widget.navigation || widget.kind == bridge::ScreenWidgetKind::Text ||
                bridge::IsScreenInteractive(widget.kind))
            {
                if (widget.style.text.fontResource == bridge::BuiltinScreenFont)
                {
                    surface->fontStyle = 0;
                }
                else
                {
                    std::string fontPath;
                    if (!bridge::ResolveScreenResourcePath(
                            projectRoot, widget.style.text.fontResource,
                            fontPath, error))
                    {
                        Reset(renderPath);
                        return false;
                    }
                    surface->fontStyle = wi::font::AddFontStyle(fontPath);
                    if (surface->fontStyle < 0)
                    {
                        error = "Wicked could not load Screen font: " + fontPath;
                        Reset(renderPath);
                        return false;
                    }
                    // ScreenSurface draws through wi::font directly, so the
                    // inherited SpriteFont must not reset the authored style.
                    surface->font.SetDisableUpdate(true);
                }
            }

            if(bridge::IsScreenValueControl(widget.kind))
            {
                const auto id=widget.id;auto* rawSurface=surface.get();
                surface->changeControl=[this,id](const bridge::GameplayAttributeValue& value){
                    if (!IsWidgetInteractive(id) || !impl_->controlSink || !impl_->controlSink(id,value)) return false;
                    if (std::holds_alternative<bool>(value)) PlayButtonClick(id);
                    return true;
                };
                if(widget.kind==bridge::ScreenWidgetKind::TextInput)
                {
                    surface->input.Create("Screen text value "+id);
                    surface->input.SetValue(std::get<std::string>(widget.control.value));
                    surface->input.SetCancelInputEnabled(true);
                    surface->input.SetShadowRadius(0);surface->input.SetDescription("");
                    surface->input.SetColor(wi::Color::Transparent());
                }
                else
                {
                    surface->OnClick([rawSurface](const wi::gui::EventArgs&){
                        // Native Button can revisit DEACTIVATING while held.
                        // Value changes are one release gesture, not frame repeats.
                        if(wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))return;
                        if(rawSurface->authored.kind==bridge::ScreenWidgetKind::Slider)rawSurface->PointerControl();
                        else (void)rawSurface->ActivateValue();
                    });
                    if(widget.kind==bridge::ScreenWidgetKind::Slider)
                    {
                        surface->OnDragStart([rawSurface](const wi::gui::EventArgs&){rawSurface->PointerControl();});
                        surface->OnDrag([rawSurface](const wi::gui::EventArgs&){rawSurface->PointerControl();});
                    }
                }
            }
            if (widget.kind == bridge::ScreenWidgetKind::Button)
            {
                const auto widgetId = widget.id;
                const bool inventorySlot =
                    widget.actionId.rfind("inventory.slot.",0)==0 ||
                  widget.actionId.rfind("inventory.paged.",0)==0;
                if (inventorySlot) {
                    surface->OnDragStart([this,widgetId](
                        const wi::gui::EventArgs& args) {
                        if (impl_->dragSink)
                            impl_->dragSink(widgetId,true,
                                args.startPos.x,args.startPos.y);
                    });
                    surface->OnDragEnd([this,widgetId](
                        const wi::gui::EventArgs& args) {
                        if (impl_->dragSink)
                            impl_->dragSink(widgetId,false,
                                args.clickPos.x,args.clickPos.y);
                    });
                }
                surface->OnClick([this, widgetId, inventorySlot](
                    const wi::gui::EventArgs&)
                {
                    // Wicked Button::Update invokes OnClick on release after
                    // DEACTIVATING, so this is a single gesture. The legacy
                    // held-button guard can discard that event on the same
                    // input frame. Exempt only the opt-in inventory slot
                    // callbacks; all existing UI actions retain their guard.
                    if(!inventorySlot &&
                       wi::input::Down(wi::input::MOUSE_BUTTON_LEFT))return;
                    if (impl_->activateSink) impl_->activateSink(widgetId);
                });
            }

            auto* raw = surface.get();
            impl_->root.surfaces.push_back(raw);
            if(widget.cameraSource && widget.visible) impl_->cameraSurface=raw;
            impl_->byId.emplace(widget.id, raw);
            impl_->surfaces.push_back(std::move(surface));
        }

        impl_->root.SetName("Renegade Screen instance");
        impl_->root.SetSize(XMFLOAT2(0,0));
        impl_->root.SetVisible(true);
        impl_->root.priority_change=false;
        impl_->loaded = true;
        AttachPresentation(renderPath);
        RefreshCarouselPresentation();
        ApplyLayout(renderPath);
        error.clear();
        return true;
    }

    void ScreenRenderer::SetViewport(
        const bridge::ScreenRect& viewport) noexcept
    {
        impl_->layoutDirty = true;
        impl_->viewport = viewport;
        impl_->hasViewport = std::isfinite(viewport.x) &&
            std::isfinite(viewport.y) && std::isfinite(viewport.width) &&
            std::isfinite(viewport.height) && viewport.width > 0.0f &&
            viewport.height > 0.0f;
    }

    void ScreenRenderer::ClearViewport() noexcept
    {
        impl_->layoutDirty = true;
        impl_->viewport = {};
        impl_->hasViewport = false;
    }

    void ScreenRenderer::SetClipViewport(const bridge::ScreenRect& clip) noexcept
    {
        impl_->layoutDirty = true;
        impl_->clip = clip;
        impl_->hasClip = std::isfinite(clip.x) && std::isfinite(clip.y) &&
            std::isfinite(clip.width) && std::isfinite(clip.height) &&
            clip.width > 0 && clip.height > 0;
    }

    void ScreenRenderer::ClearClipViewport() noexcept
    {
        impl_->layoutDirty = true;
        impl_->clip = {};
        impl_->hasClip = false;
    }

    void ScreenRenderer::ApplyLayout(wi::RenderPath2D& renderPath)
    {
        if (!impl_->loaded) return;
        const float width=renderPath.GetLogicalWidth(), height=renderPath.GetLogicalHeight();
        if (!impl_->layoutDirty && !impl_->animation.active &&
            impl_->lastLayoutWidth==width && impl_->lastLayoutHeight==height) return;
        std::unordered_map<bridge::StableId, ScreenInteractionState> states;
        for (const auto& [id, surface] : impl_->byId)
            states.emplace(id, surface->Interaction());
        std::vector<ScreenRenderItem> items;
        std::string error;
        const bridge::ScreenRect animationViewport=impl_->hasViewport?impl_->viewport:
            bridge::ScreenRect{0,0,renderPath.GetLogicalWidth(),renderPath.GetLogicalHeight()};
        if(!BuildAccessibleScreenRenderItems(impl_->document,animationViewport,impl_->accessibility,
            impl_->animation,impl_->transition,states,items,error,
            impl_->hasViewport?impl_->document.designWidth:animationViewport.width))return;

        // Thumb location follows the resolved track, including responsive
        // design scaling and accessibility. Its saved Screen rect stays intact.
        for(auto& item:items) {
            const auto override=impl_->scrollThumbs.find(item.widgetId);
            if(override==impl_->scrollThumbs.end())continue;
            const auto track=std::find_if(items.begin(),items.end(),
                [&](const auto& candidate){
                    return candidate.widgetId==override->second.trackId;});
            if(track==items.end()||track->logicalRect.height<=0)continue;
            const float minThumb=std::min(track->logicalRect.height,
                std::max(14.0f,track->logicalRect.width*1.5f));
            const float thumbHeight=std::clamp(
                track->logicalRect.height*override->second.fraction,
                minThumb,track->logicalRect.height);
            item.logicalRect.height=thumbHeight;
            item.logicalRect.y=track->logicalRect.y+
                (track->logicalRect.height-thumbHeight)*override->second.position;
        }
        impl_->logicalRects.clear();
        for (const auto& item : items)
        {
            const auto found = impl_->byId.find(item.widgetId);
            if (found == impl_->byId.end()) continue;
            auto* surface = found->second;
            surface->SetPos(XMFLOAT2(
                item.logicalRect.x, item.logicalRect.y));
            surface->SetSize(XMFLOAT2(
                item.logicalRect.width, item.logicalRect.height));
            surface->accessibility = impl_->accessibility;
            surface->hasClip = impl_->hasClip;
            surface->clip = impl_->clip;
            surface->scaleX = item.scaleX;
            surface->scaleY = item.scaleY;
            surface->authored.style.opacity=item.opacity;
            surface->authored.fill=item.fill;
            // Each frame uses resolved hierarchy visibility; otherwise a
            // child can reappear when a dynamic binding hides its Group.
            if(surface->IsVisible()!=item.visible)surface->SetVisible(item.visible);
            surface->SetEnabled(impl_->inputEnabled&&item.enabled&&item.visible&&item.opacity>0.001f&&
                bridge::IsScreenInteractive(item.kind));
            impl_->logicalRects.emplace(item.widgetId, item.logicalRect);
        }
        impl_->layoutDirty = false;
        impl_->lastLayoutWidth=width;
        impl_->lastLayoutHeight=height;
    }

    bool ScreenRenderer::SetWidgetControlValue(const bridge::StableId& id,const bridge::GameplayAttributeValue& value)
    {
        const auto it=impl_->byId.find(id);
        if(it==impl_->byId.end()||!bridge::IsScreenValueControl(it->second->authored.kind))return false;
        auto control=it->second->authored.control;control.value=value;std::string error;
        if(!bridge::ValidateScreenControl(bridge::ScreenControlKindFor(it->second->authored.kind),control,error))return false;
        const bool changed=it->second->authored.control.value!=value;it->second->authored.control=control;
        if(changed)impl_->layoutDirty=true;
        if(changed&&it->second->authored.kind==bridge::ScreenWidgetKind::TextInput)
            it->second->input.SetValue(std::get<std::string>(value));
        for(auto& w:impl_->document.widgets)if(w.id==id){w.control=control;break;}
        return true;
    }
    bool ScreenRenderer::ActivateControl(const bridge::StableId& id)
    {
        const auto it=impl_->byId.find(id);
        return IsWidgetInteractive(id)&&it!=impl_->byId.end()&&it->second->ActivateValue();
    }
    bool ScreenRenderer::AdjustControl(const bridge::StableId& id,int direction)
    {
        const auto it=impl_->byId.find(id);
        return (direction==-1||direction==1)&&IsWidgetInteractive(id)&&it!=impl_->byId.end()&&it->second->Adjust(direction);
    }
    bool ScreenRenderer::ConsumesTextInput() const noexcept
    {
        for(const auto& entry:impl_->byId)if(entry.second->consumedText)return true;
        return false;
    }

    void ScreenRenderer::SetAccessibilitySettings(bridge::ScreenAccessibilitySettings settings) noexcept
    {
        if(!bridge::ValidateScreenAccessibilitySettings(settings))return;
        impl_->accessibility=settings;
        impl_->layoutDirty=true;
        for(auto& surface:impl_->surfaces)surface->accessibility=settings;
    }

    void ScreenRenderer::SetTransitionFrame(bridge::ScreenTransitionFrame frame) noexcept
    {
        const auto& previous=impl_->transition;
        if(previous.opacity!=frame.opacity || previous.scale!=frame.scale ||
           previous.offsetX!=frame.offsetX || previous.offsetY!=frame.offsetY)
            impl_->layoutDirty=true;
        impl_->transition=frame;
    }

    void ScreenRenderer::SetAnimationPreview(bridge::ScreenAnimationPreview preview) noexcept
    {
        if(impl_->animation.active || preview.active)impl_->layoutDirty=true;
        impl_->animation=preview;
    }
    bool ScreenRenderer::IsWidgetInteractive(const bridge::StableId& id) const noexcept
    {
        const auto it=impl_->byId.find(id);
        return impl_->inputEnabled&&it!=impl_->byId.end()&&impl_->root.IsVisible()&&
            it->second->IsVisible()&&it->second->IsEnabled()&&it->second->authored.enabled&&it->second->authored.style.opacity>0.001f;
    }

    void ScreenRenderer::SetInputEnabled(const bool enabled) noexcept
    {
        impl_->inputEnabled = enabled;
        for (const auto& [id, surface] : impl_->byId)
        {
            surface->SetEnabled(
                enabled &&
                bridge::IsScreenInteractive(surface->authored.kind) &&
                surface->authored.enabled);
        }
    }

    void ScreenRenderer::SetPresentationVisible(const bool visible) noexcept
    {
        if(impl_->root.IsVisible()==visible)return;
        impl_->root.SetVisible(visible);
        if(!visible)for(auto* surface:impl_->root.surfaces)
        {surface->CancelInteraction(); if (surface->videoAudio) surface->videoAudio->Update(0,false);}
    }
    void ScreenRenderer::AttachPresentation(wi::RenderPath2D& renderPath)
    {
        if(!impl_->loaded || impl_->attached)return;
        impl_->root.priority_change=false;
        renderPath.GetGUI().AddWidget(&impl_->root);impl_->attached=true;
    }
    void ScreenRenderer::EmbedInWindow(wi::RenderPath2D& renderPath,wi::gui::Window& parent)
    {
        if(!impl_->loaded)return;
        DetachPresentation(renderPath);
        parent.AddWidget(&impl_->root,wi::gui::Window::AttachmentOptions::NONE);
        impl_->embeddedParent=&parent;impl_->attached=true;
    }
    void ScreenRenderer::DetachPresentation(wi::RenderPath2D& renderPath) noexcept
    {
        if(!impl_->attached)return;
        if(impl_->embeddedParent)impl_->embeddedParent->RemoveWidget(&impl_->root);
        else renderPath.GetGUI().RemoveWidget(&impl_->root);
        impl_->embeddedParent=nullptr;impl_->attached=false;
    }

    bool ScreenRenderer::IsInputEnabled() const noexcept
    {
        return impl_->inputEnabled;
    }

    void ScreenRenderer::PlayButtonClick(const bridge::StableId& id)
    {
        const auto found=impl_->byId.find(id);
        if(found==impl_->byId.end()) return;
        const auto kind=found->second->authored.kind;
        if (kind!=bridge::ScreenWidgetKind::Button &&
            !(kind==bridge::ScreenWidgetKind::Toggle && !found->second->pressSound.empty())) return;
        const auto& sounds=bridge::ProjectClickSounds(impl_->projectRoot);
        std::string error;
        const bridge::ScreenClickSounds::Key key{impl_->document.envelope.documentId,id};
        const auto clip=sounds.buttons.count(key) || !sounds.projectDefault.empty() ?
            sounds.Resolve(key) : found->second->pressSound;
        if(!bridge::PlayScreenClick(impl_->projectRoot,clip,error))
            wi::backlog::post("UI click sound: "+error,wi::backlog::LogLevel::Warning);
    }

    void ScreenRenderer::PreviewWidgetAppearance(const bridge::StableId& widgetId, ScreenInteractionState state, const bridge::ScreenColor* colour)
    {
        if (const auto found = impl_->byId.find(widgetId); found != impl_->byId.end())
        {
            found->second->previewState = state;
            if (colour) found->second->previewColour = *colour;
            else found->second->previewColour.reset();
        }
    }

    void ScreenRenderer::SetFocusedWidget(const bridge::StableId& widgetId)
    {
        for (const auto& [id, surface] : impl_->byId)
            surface->keyboardFocused = !widgetId.empty() && id == widgetId;
    }

    void ScreenRenderer::SetWidgetState(
        const bridge::StableId& widgetId,
        const bool visible,
        const bool enabled)
    {
        const auto found = impl_->byId.find(widgetId);
        if (found == impl_->byId.end()) return;
        if(found->second->authored.navigation)impl_->navigationBindingVisibility[widgetId]=visible;
        const auto navVisible=impl_->navigationVisibility.find(widgetId);
        const bool effectiveVisible=visible&&(navVisible==impl_->navigationVisibility.end()||navVisible->second);

        if(found->second->authored.visible!=effectiveVisible ||
           found->second->authored.enabled!=enabled)impl_->layoutDirty=true;
        // This document is the renderer instance's transient layout source.
        // Keep it in sync, or ApplyLayout re-disables initially-disabled UP
        // buttons every frame and destroys their release-click state.
        for(auto& widget:impl_->document.widgets)if(widget.id==widgetId) {
            widget.visible=effectiveVisible;widget.enabled=enabled;break;
        }
        found->second->authored.visible = effectiveVisible;
        found->second->authored.enabled = enabled;
        found->second->SetVisible(effectiveVisible);
        found->second->SetEnabled(
            impl_->inputEnabled &&
            bridge::IsScreenInteractive(found->second->authored.kind) &&
            enabled);
    }

    void ScreenRenderer::SetScrollbarThumb(const bridge::StableId& thumbId,
        const bridge::StableId& trackId,float position,float fraction)
    {
        if(!impl_->loaded || !std::isfinite(position) || !std::isfinite(fraction) ||
           impl_->byId.find(thumbId)==impl_->byId.end() ||
           impl_->byId.find(trackId)==impl_->byId.end())return;
        impl_->layoutDirty=true;
        impl_->scrollThumbs[thumbId]={
            trackId,std::clamp(position,0.0f,1.0f),std::clamp(fraction,0.0f,1.0f)};
    }

    void ScreenRenderer::SetWidgetFill(const bridge::StableId& widgetId, const float fill)
    {
        if (!std::isfinite(fill)) return;
        const auto found = impl_->byId.find(widgetId);
        if (found == impl_->byId.end() ||
            found->second->authored.kind != bridge::ScreenWidgetKind::Progress) return;
        const float value = std::clamp(fill, 0.0f, 1.0f);
        auto& surface=*found->second;
        if(surface.authored.liquid&&surface.fillSampleReceived&&surface.authored.fill!=value&&
            surface.soundCooldown<=0&&surface.IsVisible()&&impl_->root.IsVisible())
        {
            const auto& liquid=*surface.authored.liquid;
            const auto& clip=value<surface.authored.fill?liquid.decreaseSound:liquid.increaseSound;
            std::string error;
            if(!clip.empty())
            {
                surface.PlayLiquidSound(impl_->projectRoot,clip,error);surface.soundCooldown=.15f;
                if(!error.empty())wi::backlog::post("Liquid sound: "+error,wi::backlog::LogLevel::Warning);
            }
        }
        surface.fillSampleReceived=true;
        if(found->second->authored.fill!=value)impl_->layoutDirty=true;
        if(!impl_->animation.active)found->second->authored.fill = value;
        for (auto& widget : impl_->document.widgets)
            if (widget.id == widgetId) { widget.fill = value; break; }
    }

    void ScreenRenderer::PreviewLiquidWidget(const bridge::StableId& id,bridge::ScreenColor colour,float fill)
    {
        const auto found=impl_->byId.find(id);
        if(found==impl_->byId.end()||!found->second->authored.liquid)return;
        auto& style=found->second->authored.style;
        for(auto* v:{&style.normal,&style.hover,&style.pressed,&style.focused,&style.disabled})v->imageTint=colour;
        SetWidgetFill(id,fill);
    }

    bool ScreenRenderer::PreviewLiquidDraft(const bridge::StableId& id,
        const std::optional<bridge::ScreenLiquid>& liquid,bridge::ScreenFillDirection direction,
        bridge::ScreenColor colour,float fill,std::string& error)
    {
        const auto found=impl_->byId.find(id);
        if(found==impl_->byId.end()||found->second->authored.kind!=bridge::ScreenWidgetKind::Progress)
        {error="Choose a Progress layer.";return false;}
        auto& surface=*found->second;
        if(liquid)
        {
            if(!bridge::ValidateScreenLiquidNumbers(*liquid)){error="Invalid liquid area or animation values.";return false;}
            if(!surface.authored.liquid||surface.authored.liquid->mask!=liquid->mask)
            {
                std::string absolute;if(!bridge::ResolveScreenResourcePath(impl_->projectRoot,liquid->mask,absolute,error))return false;
                auto mask=wi::resourcemanager::Load(absolute);
                if(!mask.IsValid()||!mask.GetTexture().IsValid()){error="Cannot preview this mask image.";return false;}
                surface.liquidMask=std::move(mask);surface.liquidFrame={};
            }
        }
        surface.authored.liquid=liquid;surface.authored.fillDirection=direction;surface.liquidTick=-1;
        for(auto* v:{&surface.authored.style.normal,&surface.authored.style.hover,&surface.authored.style.pressed,
            &surface.authored.style.focused,&surface.authored.style.disabled})v->imageTint=colour;
        SetWidgetFill(id,fill);impl_->layoutDirty=true;error.clear();return true;
    }

    void ScreenRenderer::SetWidgetText(const bridge::StableId& widgetId, const std::string& text)
    {
        const auto found = impl_->byId.find(widgetId);
        if (found == impl_->byId.end() ||
            (found->second->authored.kind != bridge::ScreenWidgetKind::Text &&
             !bridge::IsScreenInteractive(found->second->authored.kind))) return;
        if (found->second->authored.text == text) return;
        // Keep the authored document as the validated layout/resource baseline.
        // Dynamic empty text is a valid transient presentation value.
        found->second->authored.text = text;
        found->second->SetText(text);
    }

    bool ScreenRenderer::SetWidgetImageResource(
        const bridge::StableId& widgetId,
        const std::string& resourcePath,std::string& error)
    {
        const auto it=impl_->byId.find(widgetId);
        if(!impl_->loaded||it==impl_->byId.end()||
           it->second->authored.kind!=bridge::ScreenWidgetKind::Image) {
            error="Runtime Screen icon target is not a loaded Image widget.";
            return false;
        }
        if(it->second->authored.resourcePath==resourcePath) {
            error.clear();return true;
        }
        std::string resolved;
        if(!bridge::ResolveScreenResourcePath(
                impl_->projectRoot,resourcePath,resolved,error))return false;
        auto resource=wi::resourcemanager::Load(resolved);
        if(!resource.IsValid()) {
            error="Inventory icon resource unavailable: "+resourcePath;
            return false;
        }
        // UI icons have no alternate interaction-image states; changing a
        // transient icon never modifies a creator-authored layout or item.
        const auto& style=it->second->authored.style;
        if(!style.normal.imageResourcePath.empty()||
           !style.hover.imageResourcePath.empty()||
           !style.pressed.imageResourcePath.empty()||
           !style.focused.imageResourcePath.empty()||
           !style.disabled.imageResourcePath.empty()) {
            error="State-owned Screen image must not be overridden.";
            return false;
        }
        for(const auto state:{ScreenInteractionState::Normal,
                ScreenInteractionState::Hover,ScreenInteractionState::Pressed,
                ScreenInteractionState::Focused,ScreenInteractionState::Disabled})
            it->second->resources[state]=resource;
        it->second->authored.resourcePath=resourcePath;
        for(auto& widget:impl_->document.widgets)
            if(widget.id==widgetId) {
                widget.resourcePath=resourcePath;break;
            }
        error.clear();return true;
    }

    std::string ScreenRenderer::VideoInfo(const bridge::StableId& id) const
    {
        const auto found=impl_->byId.find(id);
        return found==impl_->byId.end() ? std::string{} : found->second->videoDetails;
    }

    std::uint64_t ScreenRenderer::BackgroundCameraRevision() const {return impl_->cameraRevision;}

    void ScreenRenderer::SetBackgroundCamera(const bridge::StableId& widget,std::optional<bridge::ScreenCameraSource> source,std::uint64_t revision,bool useAuthoredMedia)
    {
        impl_->cameraRevision=revision;
        const auto found=impl_->byId.find(widget);
        if(found==impl_->byId.end())return;
        if(impl_->cameraSurface)impl_->cameraSurface->cameraTexture=nullptr;
        impl_->feed.reset();
        impl_->feedAttempted=false;
        auto* surface=found->second;
        surface->hideVideoForCameraOverride=!useAuthoredMedia;
        surface->authored.cameraSource=std::move(source);
        impl_->cameraSurface=surface->authored.cameraSource && surface->authored.visible ? surface : nullptr;
    }

    void ScreenRenderer::RefreshCarouselPresentation()
    {
        for(const auto& surface:impl_->surfaces) if(surface->authored.carousel)
        {
            const auto& deck=*surface->authored.carousel;
            const bool hasEntry=!surface->carouselOrder.empty();
            const size_t index=hasEntry?surface->carouselOrder[surface->carouselPosition]:0;
            if(hasEntry)
                for(auto& state:surface->resources) state.second=surface->carouselImages[index];
            for(const auto& child:impl_->surfaces)
                if(child->authored.carouselCaption && child->authored.parentId==surface->authored.id)
                {
                    // The normal controller refresh restores authored Text each frame.
                    // Carousel content is transient media, independent of that baseline.
                    child->carouselCaptionText=hasEntry?deck.entries[index].caption:std::string{};
                    child->emptyCarouselCaption=child->carouselCaptionText->find_first_not_of(" \t\r\n")==std::string::npos;
                }
        }
    }

    bool ScreenRenderer::PreviewCarouselEntry(const bridge::StableId& id,size_t entry)
    {
        const auto it=impl_->byId.find(id);
        if(it==impl_->byId.end() || entry>=it->second->carouselOrder.size())return false;
        auto& surface=*it->second;
        const auto found=std::find(surface.carouselOrder.begin(),surface.carouselOrder.end(),entry);
        surface.carouselPosition=static_cast<size_t>(found-surface.carouselOrder.begin());
        surface.carouselSeconds=0;
        RefreshCarouselPresentation();
        return true;
    }

    void ScreenRenderer::UpdateCameraFeed(float dt)
    {
        if (!impl_->root.IsVisible()) return;
        for (const auto& surface : impl_->surfaces)
        {
            surface->MinimapInput(impl_->inputEnabled);
            surface->UpdateMinimap(impl_->minimapShader);
            surface->UpdateLiquid(impl_->liquidShader,dt,impl_->animation.reducedMotion);
            if(surface->IsVisible() && surface->authored.carousel && surface->carouselOrder.size()>1 &&
                std::isfinite(dt) && dt>0)
            {
                surface->carouselSeconds+=dt;
                const auto& deck=*surface->authored.carousel;
                if(surface->carouselSeconds>=deck.seconds)
                {
                    surface->carouselSeconds=std::fmod(surface->carouselSeconds,deck.seconds);
                    const auto last=surface->carouselOrder[surface->carouselPosition];
                    if(++surface->carouselPosition==surface->carouselOrder.size())
                    {
                        surface->carouselPosition=0;
                        if(deck.shuffle)
                        {
                            std::shuffle(surface->carouselOrder.begin(),surface->carouselOrder.end(),surface->carouselRandom);
                            if(surface->carouselOrder.front()==last)
                                std::swap(surface->carouselOrder.front(),surface->carouselOrder.back());
                        }
                    }
                    RefreshCarouselPresentation();
                }
            }
            if (surface->IsVisible() && surface->hintDeck && surface->hintDeck->original.size()>1)
            {
                surface->hintSeconds+=dt;
                if (surface->hintSeconds>=7)
                {
                    surface->hintSeconds=0;
                    surface->displayedHint=surface->hintDeck->Next();
                }
            }
            auto& instance=surface->videoInstance;
            if (surface->videoAudio)
                surface->videoAudio->Update(instance.current_time,!surface->hideVideoForCameraOverride && surface->IsVisible() &&
                    has_flag(instance.flags,wi::video::VideoInstance::Flags::Playing));
            if (!instance.IsValid() || !surface->IsVisible() || surface->hideVideoForCameraOverride) continue;
            wi::video::UpdateVideo(&instance,dt);
            if (wi::video::IsDecodingRequired(&instance))
            {
                auto* device=wi::graphics::GetDevice();
                auto decode=device->BeginCommandList(wi::graphics::QUEUE_VIDEO_DECODE);
                wi::video::DecodeVideo(&instance,decode);
                auto resolve=device->BeginCommandList();
                device->WaitCommandList(resolve,decode);
                wi::video::ResolveVideoToRGB(&instance,resolve);
            }
            const auto source=instance.GetCurrentFrameTexture();
            if (!source.IsValid() || surface->transparency==bridge::VideoTransparency::Opaque)
            {
                surface->videoFrame=source;
                continue;
            }
            if (surface->matteDisplayOrder==instance.output.display_order && surface->matteFrame.IsValid()) continue;
            using namespace wi::graphics;
            auto* device=GetDevice();
            if (!impl_->videoMatteShader.IsValid() && !device->CreateShader(ShaderStage::CS,kScreenVideoMatte,
                sizeof(kScreenVideoMatte),&impl_->videoMatteShader)) continue;
            if (!surface->matteFrame.IsValid())
            {
                TextureDesc desc;
                desc.width=source.GetDesc().width;
                desc.height=source.GetDesc().height;
                desc.format=Format::R8G8B8A8_UNORM;
                desc.bind_flags=BindFlag::SHADER_RESOURCE|BindFlag::UNORDERED_ACCESS;
                if (!device->CreateTexture(&desc,nullptr,&surface->matteFrame)) continue;
            }
            auto cmd=device->BeginCommandList();
            auto& target=surface->matteFrame;
            auto barrier=GPUBarrier::Image(&target,ResourceState::SHADER_RESOURCE,ResourceState::UNORDERED_ACCESS);
            device->Barrier(&barrier,1,cmd);
            device->BindComputeShader(&impl_->videoMatteShader,cmd);
            device->BindResource(&source,0,cmd);
            device->BindUAV(&target,0,cmd);
            const uint32_t soft=surface->transparency==bridge::VideoTransparency::SoftSmoke;
            device->PushConstants(&soft,sizeof(soft),cmd);
            device->Dispatch((target.GetDesc().width+7)/8,(target.GetDesc().height+7)/8,1,cmd);
            barrier=GPUBarrier::Image(&target,ResourceState::UNORDERED_ACCESS,ResourceState::SHADER_RESOURCE);
            device->Barrier(&barrier,1,cmd);
            surface->matteDisplayOrder=instance.output.display_order;
            surface->videoFrame=target;
        }
        auto* target=impl_->cameraSurface;
        if(!target || !impl_->root.IsVisible())return;
        if(!impl_->feedAttempted)
        {
            impl_->feedAttempted=true;
            auto feed=std::make_unique<ScreenCameraFeed>();
            std::string error;
            if(feed->Open(impl_->projectRoot,impl_->document.envelope.projectId,*target->authored.cameraSource,error))
                impl_->feed=std::move(feed);
            else wi::backlog::post("Screen camera background: "+error,wi::backlog::LogLevel::Warning);
        }
        if(impl_->feed)target->cameraTexture=impl_->feed->Tick(dt);
    }

    void ScreenRenderer::SetMinimapTextureProvider(MinimapTextureProvider provider)
    {for(auto& surface:impl_->surfaces)surface->minimapProvider=provider;}

    void ScreenRenderer::Reset(wi::RenderPath2D& renderPath) noexcept
    {
        DetachPresentation(renderPath);
        for(auto& surface:impl_->surfaces)surface->CancelInteraction();
        impl_->root.surfaces.clear();
        impl_->cameraSurface=nullptr;
        impl_->feed.reset();
        impl_->feedAttempted=false;
        impl_->surfaces.clear();
        impl_->byId.clear();
        impl_->navigationVisibility.clear();impl_->navigationBindingVisibility.clear();
        impl_->hurtDynamic.clear();impl_->hurtRevision=UINT64_MAX;
        impl_->navigationOriginal.clear();impl_->navigationDynamic.clear();impl_->navigationGlobalArtwork.clear();impl_->navigationRevision=UINT64_MAX;
        impl_->logicalRects.clear();
        impl_->scrollThumbs.clear();
        impl_->activateSink = {};
        impl_->controlSink={};
        impl_->dragSink={};
        impl_->cameraRevision=0;
        impl_->document = {};
        impl_->projectRoot.clear();
        impl_->loaded = false;
        impl_->layoutDirty = true;
        impl_->animation={};impl_->transition={};
    }

    const bridge::ScreenRect* ScreenRenderer::LogicalRect(
        const bridge::StableId& widgetId) const noexcept
    {
        const auto found = impl_->logicalRects.find(widgetId);
        return found == impl_->logicalRects.end() ? nullptr : &found->second;
    }

    bool ScreenRenderer::IsLoaded() const noexcept
    {
        return impl_->loaded;
    }
}

namespace renegade::screen
{
    bool ScreenRenderer::PreviewNavigationDraft(const bridge::StableId& id,const bridge::ScreenNavigation& config,
        float heading,std::string& error,const bridge::ScreenWidget* appearance)
    {
        const auto found=impl_->byId.find(id);
        if(found==impl_->byId.end()||!found->second->authored.navigation||!bridge::ValidateScreenNavigation(config,error))return false;
        auto& surface=*found->second;const auto before=surface.authored;
        if(appearance){surface.authored.style=appearance->style;surface.authored.resourcePath=appearance->resourcePath;}
        surface.authored.navigation=config;
        if(!surface.LoadNavigationArtwork(impl_->projectRoot,error)){surface.authored=before;return false;}
        if(appearance)
        {
            if(surface.authored.style.text.fontResource==bridge::BuiltinScreenFont)surface.fontStyle=0;
            else {std::string absolute;if(!bridge::ResolveScreenResourcePath(impl_->projectRoot,surface.authored.style.text.fontResource,absolute,error)){surface.authored=before;return false;}surface.fontStyle=wi::font::AddFontStyle(absolute);}
            std::map<ScreenInteractionState,wi::Resource> loaded;
            for(auto interaction:{ScreenInteractionState::Normal,ScreenInteractionState::Hover,ScreenInteractionState::Pressed,ScreenInteractionState::Focused,ScreenInteractionState::Disabled})
            {
                const auto& visual=SelectVisual(surface.authored.style,interaction);const auto& path=visual.imageResourcePath.empty()?surface.authored.resourcePath:visual.imageResourcePath;wi::Resource resource;
                if(!path.empty()){std::string absolute;if(!bridge::ResolveScreenResourcePath(impl_->projectRoot,path,absolute,error)){surface.authored=before;return false;}resource=wi::resourcemanager::Load(absolute);
                    if(!resource.IsValid()||!resource.GetTexture().IsValid()){surface.authored=before;error="Cannot preview navigation backing.";return false;}}
                loaded.emplace(interaction,std::move(resource));
            }
            surface.resources.clear();for(auto& item:loaded)surface.resources.emplace(item.first,std::move(item.second));
        }
        if(config.headingSource==bridge::NavigationHeadingSource::Manual)surface.authored.navigation->manualHeading=heading;
        auto state=std::make_shared<bridge::WorldNavigationSnapshot>();
        state->camera={true,{},heading};state->player=state->camera;
        if(config.targets.empty()){
            if(config.minimap){const float range=config.minimap->range;state->targets={{"sample-enemy","Enemy","enemy","",{range*.25f,0,range*.3f},5,true},{"sample-questgiver","Quest giver","questgiver","",{-range*.25f,0,range*.3f},10,true},{"sample-vendor","Vendor","vendor","",{-range*.35f,0,-range*.25f},0,true}};}
            else state->targets={{"sample-quest","Quest","quest","",{15,0,40},10,true},{"sample-town","Town","town","",{-25,0,60},0,true}};
        }
        surface.navigationSnapshot=std::move(state);surface.navigationPreview=true;error.clear();return true;
    }
    bool ScreenRenderer::SetNavigationState(const bridge::WorldNavigationSnapshot& state,bool includeCreated,std::string& error)
    {
        if(!impl_->loaded)return true;
        if(impl_->navigationRevision!=state.revision)
        {
            std::set<std::string> liveArtwork;for(const auto& t:state.targets)if(!t.icon.empty())liveArtwork.insert(t.icon);
            std::map<bridge::StableId,std::unique_ptr<ScreenSurface>> prepared;
            for(const auto& [id,view]:state.views)
            {
                const auto old=impl_->byId.find(id);
                if(view.authored&&old==impl_->byId.end())continue;
                if(!view.authored&&!includeCreated)continue;
                auto surface=std::make_unique<ScreenSurface>();surface->Create(view.widget.name+"#"+id);
                surface->authored=view.widget;surface->SetVisible(view.widget.visible);surface->SetEnabled(false);surface->SetShadowRadius(0);
                bool reuse=old!=impl_->byId.end()&&old->second->authored.navigation.has_value()&&liveArtwork==impl_->navigationGlobalArtwork;
                if(reuse)
                {
                    const auto& a=old->second->authored;const auto& b=view.widget;
                    reuse=a.resourcePath==b.resourcePath&&a.style.text.fontResource==b.style.text.fontResource&&
                        a.navigation->bearingStrip==b.navigation->bearingStrip&&a.navigation->pointerImage==b.navigation->pointerImage&&a.navigation->icons==b.navigation->icons&&
                        a.style.normal.imageResourcePath==b.style.normal.imageResourcePath&&a.style.hover.imageResourcePath==b.style.hover.imageResourcePath&&
                        a.style.pressed.imageResourcePath==b.style.pressed.imageResourcePath&&a.style.focused.imageResourcePath==b.style.focused.imageResourcePath&&a.style.disabled.imageResourcePath==b.style.disabled.imageResourcePath;
                }
                if(reuse){surface->navigationArtwork=old->second->navigationArtwork;surface->resources=old->second->resources;surface->fontStyle=old->second->fontStyle;}
                else
                {
                if(!surface->LoadNavigationArtwork(impl_->projectRoot,error,&state.targets))return false;
                for(auto interaction:{ScreenInteractionState::Normal,ScreenInteractionState::Hover,ScreenInteractionState::Pressed,ScreenInteractionState::Focused,ScreenInteractionState::Disabled})
                {
                    const auto& visual=SelectVisual(view.widget.style,interaction);const auto& path=visual.imageResourcePath.empty()?view.widget.resourcePath:visual.imageResourcePath;
                    wi::Resource resource;if(!path.empty()){std::string absolute;if(!bridge::ResolveScreenResourcePath(impl_->projectRoot,path,absolute,error))return false;
                        resource=wi::resourcemanager::Load(absolute);if(!resource.IsValid()||!resource.GetTexture().IsValid()){error="Cannot load navigation background.";return false;}}
                    surface->resources.emplace(interaction,std::move(resource));
                }
                if(view.widget.style.text.fontResource!=bridge::BuiltinScreenFont)
                {std::string absolute;if(!bridge::ResolveScreenResourcePath(impl_->projectRoot,view.widget.style.text.fontResource,absolute,error))return false;
                    surface->fontStyle=wi::font::AddFontStyle(absolute);if(surface->fontStyle<0){error="Cannot load navigation font.";return false;}}
                }
                prepared.emplace(id,std::move(surface));
            }
            std::vector<bridge::StableId> removed;
            for(const auto& id:impl_->navigationDynamic)if(!prepared.count(id))removed.push_back(id);
            for(const auto& id:removed)
            {
                auto* ptr=impl_->byId.at(id);auto& roots=impl_->root.surfaces;roots.erase(std::remove(roots.begin(),roots.end(),ptr),roots.end());
                impl_->surfaces.erase(std::remove_if(impl_->surfaces.begin(),impl_->surfaces.end(),[&](const auto& p){return p.get()==ptr;}),impl_->surfaces.end());
                auto& widgets=impl_->document.widgets;widgets.erase(std::remove_if(widgets.begin(),widgets.end(),[&](const auto& w){return w.id==id;}),widgets.end());
                impl_->byId.erase(id);impl_->logicalRects.erase(id);impl_->navigationDynamic.erase(id);
            }
            for(auto& [id,surface]:prepared)
            {
                const auto old=impl_->byId.find(id);
                if(old!=impl_->byId.end())
                {
                    old->second->authored=surface->authored;old->second->resources=std::move(surface->resources);
                    old->second->navigationArtwork=std::move(surface->navigationArtwork);old->second->fontStyle=surface->fontStyle;
                    for(auto& w:impl_->document.widgets)if(w.id==id){w=old->second->authored;break;}
                }
                else
                {
                    impl_->document.widgets.push_back(surface->authored);auto* ptr=surface.get();
                    impl_->root.surfaces.push_back(ptr);impl_->byId[id]=ptr;impl_->navigationDynamic.insert(id);
                    impl_->surfaces.push_back(std::move(surface));
                }
            }
            impl_->navigationVisibility.clear();
            for(const auto& [id,view]:state.views)if(impl_->byId.count(id))impl_->navigationVisibility[id]=view.widget.visible;
            impl_->navigationGlobalArtwork=std::move(liveArtwork);impl_->navigationRevision=state.revision;impl_->layoutDirty=true;
        }
        auto snapshot=std::make_shared<bridge::WorldNavigationSnapshot>(state);snapshot->views.clear();
        for(auto& surface:impl_->surfaces)if(surface->authored.navigation)
        {
            surface->navigationSnapshot=snapshot;surface->navigationPreview=false;
            const auto view=state.views.find(surface->authored.id);if(view==state.views.end())continue;
            const auto& id=surface->authored.id;
            const auto binding=impl_->navigationBindingVisibility.find(id);
            const bool visible=view->second.widget.visible&&(!view->second.authored||binding==impl_->navigationBindingVisibility.end()||binding->second);
            if(surface->authored.visible!=visible){surface->authored.visible=visible;for(auto& w:impl_->document.widgets)if(w.id==id){w.visible=visible;break;}impl_->layoutDirty=true;}
            surface->SetVisible(visible);
        }
        error.clear();return true;
    }
}

namespace renegade::screen
{
    const bridge::ScreenWidget* ScreenRenderer::NavigationPrototype(const bridge::StableId& id)const
    {
        const auto found=impl_->navigationOriginal.find(id);
        return found==impl_->navigationOriginal.end()?nullptr:&found->second;
    }
}

namespace renegade::screen
{
    void ScreenRenderer::SetLocationAnnouncement(const std::optional<bridge::LocationAnnouncementFrame>& frame)
    {
        if(!impl_->loaded)return;
        const bool found=std::any_of(impl_->surfaces.begin(),impl_->surfaces.end(),
            [](const auto& surface){return surface->authored.locationAnnouncement;});
        if(!found&&frame){
            auto widget=bridge::MakeLocationAnnouncementWidget();
            widget.rect.x=impl_->document.designWidth*.125f;widget.rect.y=impl_->document.designHeight*.21f;
            widget.rect.width=impl_->document.designWidth*.75f;widget.rect.height=impl_->document.designHeight*.14f;
            auto surface=std::make_unique<ScreenSurface>();surface->Create(widget.name+"#"+widget.id);
            surface->authored=widget;surface->SetText(widget.text);surface->SetEnabled(false);surface->SetShadowRadius(0);
            impl_->document.widgets.push_back(widget);impl_->root.surfaces.push_back(surface.get());impl_->byId[widget.id]=surface.get();
            impl_->surfaces.push_back(std::move(surface));impl_->layoutDirty=true;
        }
        for(auto& surface:impl_->surfaces)if(surface->authored.locationAnnouncement){
            surface->locationFrame=frame.value_or(bridge::LocationAnnouncementFrame{});
            surface->locationReducedMotion=impl_->animation.reducedMotion;
            const auto font=frame?frame->settings.font:std::string{};
            if(surface->locationFontResource!=font){
                surface->locationFontResource=font;surface->locationFontStyle=-1;
                if(font==bridge::BuiltinScreenFont)surface->locationFontStyle=0;
                else if(!font.empty()){
                    std::string absolute,error;
                    if(bridge::ResolveScreenResourcePath(impl_->projectRoot,font,absolute,error))
                        surface->locationFontStyle=wi::font::AddFontStyle(absolute);
                }
            }
        }
    }
}

namespace renegade::screen
{
    void ScreenRenderer::PreviewHurtFeedback(const bridge::StableId& id,const bridge::HurtFeedbackFrame& frame,bool audio)
    {
        const auto i=impl_->byId.find(id);if(i!=impl_->byId.end()){i->second->hurtReduced=impl_->animation.reducedMotion;i->second->SetHurtFrame(frame,impl_->projectRoot,audio);}
    }
    bool ScreenRenderer::SetHurtFeedbackState(const bridge::HurtFeedbackSnapshot& state,bool includeCreated,bool allowAudio,std::string& error)
    {
        if(!impl_->loaded)return true;
        if(impl_->hurtRevision!=state.revision){
        std::vector<bridge::StableId> retired;for(const auto& id:impl_->hurtDynamic)if(!state.views.count(id)||!includeCreated)retired.push_back(id);
        for(const auto& id:retired){
            auto* ptr=impl_->byId.at(id);auto& roots=impl_->root.surfaces;roots.erase(std::remove(roots.begin(),roots.end(),ptr),roots.end());
            impl_->surfaces.erase(std::remove_if(impl_->surfaces.begin(),impl_->surfaces.end(),[&](const auto& p){return p.get()==ptr;}),impl_->surfaces.end());
            auto& widgets=impl_->document.widgets;widgets.erase(std::remove_if(widgets.begin(),widgets.end(),[&](const auto& w){return w.id==id;}),widgets.end());
            impl_->byId.erase(id);impl_->logicalRects.erase(id);impl_->hurtDynamic.erase(id);impl_->layoutDirty=true;
        }
        for(const auto& [id,view]:state.views){
            auto old=impl_->byId.find(id);
            if(view.authored&&old==impl_->byId.end())continue;
            if(!view.authored&&!includeCreated)continue;
            if(old==impl_->byId.end()){
                auto surface=std::make_unique<ScreenSurface>();surface->Create(view.widget.name+"#"+id);surface->authored=view.widget;
                surface->SetShadowRadius(0);surface->SetEnabled(false);surface->SetVisible(view.widget.visible);
                if(!surface->LoadHurtArtwork(impl_->projectRoot,error))return false;
                auto* ptr=surface.get();impl_->document.widgets.push_back(surface->authored);impl_->root.surfaces.push_back(ptr);
                impl_->byId[id]=ptr;impl_->hurtDynamic.insert(id);impl_->surfaces.push_back(std::move(surface));impl_->layoutDirty=true;old=impl_->byId.find(id);
            }
            auto& surface=*old->second;
            auto before=surface.authored.hurt;surface.authored.hurt=view.widget.hurt;
            if(!surface.LoadHurtArtwork(impl_->projectRoot,error)){surface.authored.hurt=before;return false;}
            surface.authored.rect=view.widget.rect;surface.authored.style.opacity=view.widget.style.opacity;
            for(auto& widget:impl_->document.widgets)if(widget.id==id){widget.hurt=surface.authored.hurt;widget.rect=surface.authored.rect;widget.style.opacity=surface.authored.style.opacity;break;}
            impl_->layoutDirty=true;
        }
        impl_->hurtRevision=state.revision;
        }
        for(auto& surface:impl_->surfaces)if(surface->authored.hurt){
            surface->hurtReduced=impl_->animation.reducedMotion;
            const auto view=state.views.find(surface->authored.id);
            if(view==state.views.end()){auto empty=state.frame;empty.available=false;surface->SetHurtFrame(empty,impl_->projectRoot,false);continue;}
            surface->SetHurtFrame(state.frame,impl_->projectRoot,allowAudio);
        }
        error.clear();return true;
    }
}
