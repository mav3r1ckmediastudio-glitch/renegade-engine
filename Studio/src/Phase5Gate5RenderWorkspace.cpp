#include "StudioApplication.h"
#include "renegade/bridge/StaticObjectService.h"
#include "StudioTheme.h"
#include <filesystem>

#include <algorithm>
#include <cmath>
#include <memory>

namespace renegade::studio
{
    void StudioRenderPath::CreateRenderWorkspace()
    {
        renderWorkspacePanel_.Create(
            "Render Workspace",
            wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        renderWorkspacePanel_.SetShadowRadius(0.0f);
        renderWorkspacePanel_.SetColor(wi::Color::Transparent());
        renderWorkspacePanel_.SetColor(
            theme::Canvas,
            wi::gui::WIDGET_ID_WINDOW_BASE);
        renderWorkspacePanel_.scrollbar_vertical.SetVisible(true);
        GetGUI().AddWidget(&renderWorkspacePanel_);

        renderWorkspaceTitle_.Create("Render Workspace Title");
        renderWorkspaceTitle_.SetText("RENDER SETTINGS");
        renderWorkspaceTitle_.font.params.size = theme::HeadingSize;
        renderWorkspaceTitle_.font.params.h_align = wi::font::WIFALIGN_LEFT;
        renderWorkspaceTitle_.SetColor(wi::Color::Transparent());
        renderWorkspacePanel_.AddWidget(&renderWorkspaceTitle_);

        const auto createSection = [this](
            wi::gui::Label& label,
            const char* name,
            const char* text)
        {
            label.Create(name);
            label.SetText(std::string("  ")+text);
            label.font.params.size = theme::CaptionSize;
            label.font.params.color = theme::AccentHover;
            label.font.params.h_align = wi::font::WIFALIGN_LEFT;
            label.SetColor(theme::Panel);
            renderWorkspacePanel_.AddWidget(&label);
        };

        renderVerticalSync_.Create("VSync: ");
        renderVerticalSync_.SetTooltip("On synchronises rendering to your display. Off uncaps rendering and may show tearing. Saved with the level and used in Test Game.");
        renderVerticalSync_.OnClick([this](const wi::gui::EventArgs& args)
        {
            ApplyRenderToggle(RenderToggle::VerticalSync, args.bValue);
        });
        renderWorkspacePanel_.AddWidget(&renderVerticalSync_);

        renderParallelRendering_.Create("Parallel rendering: ");
        renderParallelRendering_.SetTooltip(
            "Share shadow and river work across CPU cores in large levels. "
            "Prepare water and reflection shaders earlier when possible. "
            "Test Game also chooses a worker count on supported hybrid CPUs. "
            "Untick for compatibility. Quality and VSync stay unchanged. Saved with the level.");
        renderParallelRendering_.OnClick([this](const wi::gui::EventArgs& args)
        {
            ApplyRenderToggle(RenderToggle::ParallelRendering, args.bValue);
        });
        renderWorkspacePanel_.AddWidget(&renderParallelRendering_);
        detectStaticObjects_.Create("Detect Static Objects");
        detectStaticObjects_.SetText("Detect Static Objects");
        detectStaticObjects_.SetTooltip("Mark eligible unclassified scenery in this level. Existing choices are kept. Undo reverses the entire operation.");
        detectStaticObjects_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (!session_) return;
            auto cmd = std::make_unique<bridge::StaticObjectCommand>(session_->Scenes().GetScene());
            const auto count = cmd->Count();
            if (!count) studioChrome_.SetStatusText("No new static objects detected");
            else if (session_->Commands().Execute(std::move(cmd)))
                studioChrome_.SetStatusText("Marked " + std::to_string(count) + " static objects. Undo to revert.");
        });
        renderWorkspacePanel_.AddWidget(&detectStaticObjects_);

        createSection(
            renderImageLabel_,
            "Render Image Section",
            "IMAGE AND TONEMAPPING");
        renderTonemap_.Create("Render Tonemap");
        renderTonemap_.AddItem(
            "ACES",
            static_cast<std::uint64_t>(bridge::RenderTonemap::ACES));
        renderTonemap_.AddItem(
            "REINHARD",
            static_cast<std::uint64_t>(bridge::RenderTonemap::Reinhard));
        renderTonemap_.AddItem(
            "UCHIMURA",
            static_cast<std::uint64_t>(bridge::RenderTonemap::Uchimura));
        renderTonemap_.SetTooltip(
            "Native Wicked tonemapper used identically by Studio and Runtime.");
        renderTonemap_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
            state.tonemap = static_cast<bridge::RenderTonemap>(args.userdata);
            CommitRenderSettings(state);
        });
        renderWorkspacePanel_.AddWidget(&renderTonemap_);

        const auto createSlider = [this](
            SceneInspectorSlider& slider,
            const char* name,
            const char* label,
            const char* tooltip,
            const RenderField field,
            const float minimum,
            const float maximum,
            const float steps)
        {
            slider.Create(minimum, maximum, 0.0f, steps, name, label);
            slider.SetTooltip(tooltip);
            slider.OnDragStarted([this, field](const float)
            {
                BeginRenderSlider(field);
            });
            slider.OnValuePreview([this, field](const float value)
            {
                PreviewRenderSlider(field, value);
            });
            slider.OnValueCommitted([this, field](const float value)
            {
                CommitRenderSlider(field, value);
            });
            renderWorkspacePanel_.AddWidget(&slider);
        };

        createSlider(
            renderExposure_, "Render Exposure", "EXPOSURE",
            "Native scene exposure.", RenderField::Exposure,
            0.0f, 3.0f, 10000.0f);
        createSlider(
            renderBrightness_, "Render Brightness", "BRIGHTNESS",
            "Native post-process brightness offset.", RenderField::Brightness,
            -1.0f, 1.0f, 10000.0f);
        createSlider(
            renderContrast_, "Render Contrast", "CONTRAST",
            "Native post-process contrast.", RenderField::Contrast,
            0.0f, 2.0f, 10000.0f);
        createSlider(
            renderSaturation_, "Render Saturation", "SATURATION",
            "Native post-process colour saturation.", RenderField::Saturation,
            0.0f, 2.0f, 10000.0f);
        createSlider(
            renderHdrCalibration_, "Render HDR Calibration", "HDR CALIBRATION",
            "HDR output calibration. This is intentionally subtle/inert while the viewport is running in SDR.",
            RenderField::HdrCalibration, 0.0f, 8.0f, 100.0f);

        createSection(
            renderBloomLabel_,
            "Render Bloom Section",
            "BLOOM // AUTO EXPOSURE");

        const auto createToggle = [this](
            SceneInspectorCheckBox& checkbox,
            const char* name,
            const char* tooltip,
            const RenderToggle toggle)
        {
            checkbox.Create(name);
            checkbox.SetTooltip(tooltip);
            checkbox.OnClick([this, toggle](const wi::gui::EventArgs& args)
            {
                ApplyRenderToggle(toggle, args.bValue);
            });
            renderWorkspacePanel_.AddWidget(&checkbox);
        };

        createSection(
            renderColorGradingLabel_,
            "Render Color Grading Section",
            "COLOR GRADING // LUT");
        createToggle(
            renderColorGradingEnabled_, "Color grading: ",
            "Enable Wicked's native color-grading LUT stage.",
            RenderToggle::ColorGrading);
        renderLutLibrary_.Create("Render LUT Library");
        renderLutLibrary_.SetTooltip(
            "Choose one Renegade built-in or project LUT. The selected LUT is stored inside project Content and previews live.");
        renderLutLibrary_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            ApplyRenderLutChoice(static_cast<std::size_t>(args.userdata));
        });
        renderWorkspacePanel_.AddWidget(&renderLutLibrary_);

        renderLutImport_.Create("Render LUT Import");
        renderLutImport_.SetText("+ IMPORT LUT");
        renderLutImport_.SetTooltip(
            "Add a custom 256x16 RGBA PNG LUT to this project's LUT library.");
        renderLutImport_.OnClick([this](const wi::gui::EventArgs&)
        {
            ImportRenderLut();
        });
        renderWorkspacePanel_.AddWidget(&renderLutImport_);

        renderLutClear_.Create("Render LUT Clear");
        renderLutClear_.SetText("CLEAR");
        renderLutClear_.SetTooltip("Remove the current scene LUT selection.");
        renderLutClear_.OnClick([this](const wi::gui::EventArgs&)
        {
            ClearRenderLut();
        });
        renderWorkspacePanel_.AddWidget(&renderLutClear_);

        createToggle(
            renderBloomEnabled_, "Bloom enabled: ",
            "Run Wicked's native bloom pass.", RenderToggle::Bloom);
        createSlider(
            renderBloomThreshold_, "Render Bloom Threshold", "BLOOM THRESHOLD",
            "Useful mouse range is 0-1 for ordinary scenes. Type a larger value in the numeric field for HDR content.",
            RenderField::BloomThreshold, 0.0f, 1.0f, 1000.0f);
        createToggle(
            renderEyeAdaptationEnabled_, "Auto exposure: ",
            "Enable Wicked eye adaptation. The visible response happens over time while scene luminance changes.",
            RenderToggle::EyeAdaptation);
        createSlider(
            renderEyeAdaptationKey_, "Render Eye Adaptation Key", "AUTO EXPOSURE // KEY",
            "Native luminance key used by Wicked eye adaptation.",
            RenderField::EyeAdaptationKey, 0.01f, 0.5f, 10000.0f);
        createSlider(
            renderEyeAdaptationRate_, "Render Eye Adaptation Rate", "AUTO EXPOSURE // RATE",
            "How quickly eye adaptation responds to luminance changes.",
            RenderField::EyeAdaptationRate, 0.01f, 4.0f, 10000.0f);

        createSection(
            renderAntiAliasingLabel_,
            "Render Anti Aliasing Section",
            "ANTI-ALIASING // NATIVE WICKED");
        renderAntiAliasing_.Create("Render Anti Aliasing");
        renderAntiAliasing_.AddItem("OFF", static_cast<std::uint64_t>(bridge::AntiAliasingMode::Off));
        renderAntiAliasing_.AddItem("FXAA", static_cast<std::uint64_t>(bridge::AntiAliasingMode::FXAA));
        renderAntiAliasing_.AddItem("TAA", static_cast<std::uint64_t>(bridge::AntiAliasingMode::TAA));
        renderAntiAliasing_.AddItem("MSAA 2X", static_cast<std::uint64_t>(bridge::AntiAliasingMode::MSAA2X));
        renderAntiAliasing_.AddItem("MSAA 4X", static_cast<std::uint64_t>(bridge::AntiAliasingMode::MSAA4X));
        renderAntiAliasing_.AddItem("MSAA 8X", static_cast<std::uint64_t>(bridge::AntiAliasingMode::MSAA8X));
        renderAntiAliasing_.SetTooltip(
            "One governed AA mode. Selecting a mode clears incompatible FXAA/TAA/MSAA state.");
        renderAntiAliasing_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
            state.antiAliasing = static_cast<bridge::AntiAliasingMode>(args.userdata);
            CommitRenderSettings(state);
        });
        renderWorkspacePanel_.AddWidget(&renderAntiAliasing_);

        createSection(
            renderPostFxLabel_,
            "Render Post FX Section",
            "CAMERA EFFECTS");
        createToggle(
            renderDepthOfFieldEnabled_, "Depth of field: ",
            "Run Wicked depth of field. It requires the active view camera aperture to be greater than zero; focal distance/aperture are authored on scene cameras.",
            RenderToggle::DepthOfField);
        createSlider(
            renderDepthOfFieldStrength_, "Render DOF Strength", "DEPTH OF FIELD // STRENGTH",
            "Native depth-of-field strength.", RenderField::DepthOfFieldStrength,
            1.0f, 20.0f, 1000.0f);
        createToggle(
            renderMotionBlurEnabled_, "Motion blur: ",
            "Run Wicked's native motion-blur pass. The effect is visible while the camera or scene is moving.", RenderToggle::MotionBlur);
        createSlider(
            renderMotionBlurStrength_, "Render Motion Blur Strength", "MOTION BLUR // STRENGTH",
            "Native motion-blur strength.", RenderField::MotionBlurStrength,
            0.1f, 400.0f, 10000.0f);
        createToggle(
            renderSharpenEnabled_, "Sharpen: ",
            "Run Wicked's native sharpen filter.", RenderToggle::Sharpen);
        createSlider(
            renderSharpenAmount_, "Render Sharpen Amount", "SHARPEN // AMOUNT",
            "Native sharpen filter amount.", RenderField::SharpenAmount,
            0.0f, 4.0f, 800.0f);
        createToggle(
            renderChromaticAberrationEnabled_, "Chromatic aberration: ",
            "Run Wicked's native chromatic-aberration pass.",
            RenderToggle::ChromaticAberration);
        createSlider(
            renderChromaticAberrationAmount_, "Render Chromatic Aberration Amount",
            "CHROMATIC ABERRATION // AMOUNT",
            "Native chromatic-aberration amount.",
            RenderField::ChromaticAberrationAmount, 0.0f, 40.0f, 1000.0f);
        createToggle(
            renderDitherEnabled_, "Dither: ",
            "Enable Wicked's subtle final-image dithering for banding reduction.", RenderToggle::Dither);

        createSection(
            renderAmbientOcclusionLabel_,
            "Render Ambient Occlusion Section",
            "AMBIENT OCCLUSION");
        renderAmbientOcclusion_.Create("Render Ambient Occlusion");
        renderAmbientOcclusion_.AddItem("OFF", static_cast<std::uint64_t>(bridge::RenderAmbientOcclusion::Off));
        renderAmbientOcclusion_.AddItem("SSAO", static_cast<std::uint64_t>(bridge::RenderAmbientOcclusion::SSAO));
        renderAmbientOcclusion_.AddItem("HBAO", static_cast<std::uint64_t>(bridge::RenderAmbientOcclusion::HBAO));
        renderAmbientOcclusion_.AddItem("MSAO", static_cast<std::uint64_t>(bridge::RenderAmbientOcclusion::MSAO));
        if (bridge::IsHardwareRayTracingAvailable())
        {
            renderAmbientOcclusion_.AddItem(
                "RTAO", static_cast<std::uint64_t>(bridge::RenderAmbientOcclusion::RTAO));
        }
        renderAmbientOcclusion_.SetTooltip(
            "Choose Wicked ambient occlusion. RTAO is available on hardware ray-tracing GPUs.");
        renderAmbientOcclusion_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
            state.ambientOcclusion = static_cast<bridge::RenderAmbientOcclusion>(args.userdata);
            CommitRenderSettings(state);
        });
        renderWorkspacePanel_.AddWidget(&renderAmbientOcclusion_);
        createSlider(
            renderAmbientOcclusionPower_, "Render AO Power", "AO // POWER",
            "AO darkness/power. Higher values produce a more pronounced result.",
            RenderField::AmbientOcclusionPower, 0.25f, 8.0f, 1000.0f);
        createSlider(
            renderAmbientOcclusionRange_, "Render AO Range", "AO // RANGE",
            "SSAO ray length. This control is only active for SSAO.",
            RenderField::AmbientOcclusionRange, 1.0f, 100.0f, 1000.0f);
        createSlider(
            renderAmbientOcclusionSampleCount_, "Render AO Samples", "AO // SAMPLES",
            "SSAO ray sample count. This control is only active for SSAO.",
            RenderField::AmbientOcclusionSampleCount, 1.0f, 16.0f, 15.0f);

        createSection(
            renderGlobalIlluminationLabel_,
            "Render Global Illumination Section",
            "GLOBAL ILLUMINATION");
        createToggle(
            renderSsgiEnabled_, "SSGI: ",
            "Enable Wicked screen-space global illumination.", RenderToggle::Ssgi);
        createSlider(
            renderSsgiDepthRejection_, "Render SSGI Depth Rejection",
            "SSGI // DEPTH REJECTION",
            "Depth rejection distance used by Wicked SSGI.",
            RenderField::SsgiDepthRejection, 0.1f, 100.0f, 1000.0f);
        createSlider(
            renderGiBoost_, "Render GI Boost", "GI // BOOST",
            "Global indirect-light multiplier. Values other than 1 diverge from path-traced reference.",
            RenderField::GiBoost, 1.0f, 10.0f, 1000.0f);

        createSection(
            renderReflectionsLabel_,
            "Render Reflections Section",
            "REFLECTIONS // SCREEN + PLANAR");
        createToggle(
            renderPlanarReflectionsEnabled_, "Planar reflections: ",
            "Enable Wicked planar reflections for compatible materials.",
            RenderToggle::PlanarReflections);
        createSlider(
            renderPlanarReflectionResolutionScale_,
            "Render Planar Reflection Resolution",
            "PLANAR // RESOLUTION SCALE",
            "Resolution scale used by Wicked planar reflection rendering.",
            RenderField::PlanarReflectionResolutionScale, 0.25f, 2.0f, 700.0f);
        renderPlanarReflectionMsaa_.Create("Render Planar Reflection MSAA");
        renderPlanarReflectionMsaa_.AddItem("1X", 1);
        renderPlanarReflectionMsaa_.AddItem("2X", 2);
        renderPlanarReflectionMsaa_.AddItem("4X", 4);
        renderPlanarReflectionMsaa_.AddItem("8X", 8);
        renderPlanarReflectionMsaa_.SetTooltip(
            "MSAA used only by planar reflections; independent of the main scene AA mode.");
        renderPlanarReflectionMsaa_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
            state.planarReflectionMsaaSampleCount = static_cast<std::uint32_t>(args.userdata);
            CommitRenderSettings(state);
        });
        renderWorkspacePanel_.AddWidget(&renderPlanarReflectionMsaa_);
        createToggle(
            renderSsrEnabled_, "Screen-space reflections: ",
            "Enable Wicked SSR. Off-screen geometry cannot be reflected.",
            RenderToggle::Ssr);
        renderSsrQuality_.Create("Render SSR Quality");
        renderSsrQuality_.AddItem("LOW", static_cast<std::uint64_t>(bridge::RenderQuality::Low));
        renderSsrQuality_.AddItem("MEDIUM", static_cast<std::uint64_t>(bridge::RenderQuality::Medium));
        renderSsrQuality_.AddItem("HIGH", static_cast<std::uint64_t>(bridge::RenderQuality::High));
        renderSsrQuality_.SetTooltip("Native Wicked SSR render quality.");
        renderSsrQuality_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
            state.ssrQuality = static_cast<bridge::RenderQuality>(args.userdata);
            CommitRenderSettings(state);
        });
        renderWorkspacePanel_.AddWidget(&renderSsrQuality_);
        createSlider(
            renderReflectionRoughnessCutoff_, "Render Reflection Roughness Cutoff",
            "REFLECTIONS // ROUGHNESS CUTOFF",
            "Maximum material roughness that receives screen-space reflections.",
            RenderField::ReflectionRoughnessCutoff, 0.0f, 1.0f, 1000.0f);

        CreateGate7RenderControls();
        CreateGate8BakeControls();
        CreateGate9DiagnosticsControls();

        // Wicked Window::AddWidget() copies Window::IsEnabled() into each child,
        // and IsEnabled() includes the Window's visibility. Hiding this Window
        // before attaching its controls permanently disabled those controls even
        // after the Window became visible again. Attach everything first, then
        // hide the completed workspace. Reassert enabled state defensively before
        // the initial scene refresh applies intentional dependent-control disables.
        expandRender_.Create("Expand all");
        collapseRender_.Create("Collapse all");
        expandRender_.OnClick([this](const auto&){ SetRenderSectionsExpanded(true); });
        collapseRender_.OnClick([this](const auto&){ SetRenderSectionsExpanded(false); });
        renderWorkspacePanel_.AddWidget(&expandRender_);
        renderWorkspacePanel_.AddWidget(&collapseRender_);
        for (size_t i = 0; i < renderHeaders_.size(); ++i)
        {
            auto& header = renderHeaders_[i];
            header.Create("Render group " + std::to_string(i));
            header.OnClick([this, i](const auto&)
            {
                renderExpanded_[i] = !renderExpanded_[i];
                LayoutRenderWorkspace();
            });
            renderWorkspacePanel_.AddWidget(&header);
        }
        renderWorkspacePanel_.SetEnabled(true);
        renderWorkspacePanel_.SetVisible(false);

        RefreshRenderWorkspace();
        LayoutRenderWorkspace();
    }

    void StudioRenderPath::SetRenderSectionsExpanded(bool expanded)
    {
        renderExpanded_.fill(expanded);
        renderWorkspacePanel_.scrollbar_vertical.SetOffset(0);
        LayoutRenderWorkspace();
    }

    bool StudioRenderPath::LayoutRenderSection(
        size_t index, const std::string& title, float width, float& top)
    {
        auto& header = renderHeaders_.at(index);
        const bool open = renderExpanded_[index];
        const auto start = title.find_first_not_of(' ');
        std::string caption = start == std::string::npos ? title : title.substr(start);
        header.SetTooltip(caption);
        const auto detail = caption.find(" // ");
        if (caption.size() > 24 && detail != std::string::npos && caption.substr(0, detail) != "DIAGNOSTICS")
            caption.resize(detail);
        header.SetText(std::string(open ? "-  " : "+  ") + caption);
        header.SetPos({12.f, top});
        header.SetSize({width, 28.f});
        top += 34.f;
        return open;
    }

    void StudioRenderPath::LayoutRenderWorkspace()
    {
        const XMFLOAT4 bounds = studioChrome_.ViewportBounds();
        const float panelWidth = std::max(280.0f, studioChrome_.InspectorWidth());
        const float panelHeight = std::max(120.0f, bounds.w - bounds.y);
        renderWorkspacePanel_.SetPos(XMFLOAT2(bounds.z, bounds.y));
        renderWorkspacePanel_.SetSize(XMFLOAT2(panelWidth, panelHeight));

        const float fieldWidth = ui::InspectorContentWidth(panelWidth, renderWorkspacePanel_.GetControlSize());
        float y = 10.0f;
        const auto title = [fieldWidth, &y](wi::gui::Widget& widget)
        {
            widget.SetPos(XMFLOAT2(12.0f, y));
            widget.SetSize(XMFLOAT2(fieldWidth, 24.0f));
            y += 30.0f;
        };
        bool open = true;
        const auto section = [this, fieldWidth, &y, &open](size_t index, wi::gui::Label& label)
        {
            label.SetVisible(false);
            open = LayoutRenderSection(index, label.GetText(), fieldWidth, y);
        };
        const auto full = [fieldWidth, &y, &open](wi::gui::Widget& widget)
        {
            widget.SetVisible(open);
            if (!open) return;
            widget.SetPos(XMFLOAT2(12.0f, y));
            widget.SetSize(XMFLOAT2(fieldWidth, 28.0f));
            y += 32.0f;
        };
        const auto two = [fieldWidth, &y, &open](wi::gui::Widget& left, wi::gui::Widget& right)
        {
            left.SetVisible(open);
            right.SetVisible(open);
            if (!open) return;
            constexpr float gap = 6.0f;
            const float width = (fieldWidth - gap) * 0.5f;
            left.SetPos(XMFLOAT2(12.0f, y));
            left.SetSize(XMFLOAT2(width, 28.0f));
            right.SetPos(XMFLOAT2(12.0f + width + gap, y));
            right.SetSize(XMFLOAT2(width, 28.0f));
            y += 32.0f;
        };

        title(renderWorkspaceTitle_);
        two(expandRender_, collapseRender_);
        open = LayoutRenderSection(0, "GENERAL", fieldWidth, y);
        full(renderVerticalSync_);
        full(renderParallelRendering_);
        full(detectStaticObjects_);
        section(1, renderImageLabel_);
        full(renderTonemap_);
        full(renderExposure_);
        full(renderBrightness_);
        full(renderContrast_);
        full(renderSaturation_);
        full(renderHdrCalibration_);

        section(2, renderColorGradingLabel_);
        full(renderColorGradingEnabled_);
        full(renderLutLibrary_);
        two(renderLutImport_, renderLutClear_);

        section(3, renderBloomLabel_);
        full(renderBloomEnabled_);
        full(renderBloomThreshold_);
        full(renderEyeAdaptationEnabled_);
        full(renderEyeAdaptationKey_);
        full(renderEyeAdaptationRate_);

        section(4, renderAntiAliasingLabel_);
        full(renderAntiAliasing_);

        section(5, renderPostFxLabel_);
        full(renderDepthOfFieldEnabled_);
        full(renderDepthOfFieldStrength_);
        full(renderMotionBlurEnabled_);
        full(renderMotionBlurStrength_);
        full(renderSharpenEnabled_);
        full(renderSharpenAmount_);
        full(renderChromaticAberrationEnabled_);
        full(renderChromaticAberrationAmount_);
        full(renderDitherEnabled_);

        section(6, renderAmbientOcclusionLabel_);
        full(renderAmbientOcclusion_);
        full(renderAmbientOcclusionPower_);
        full(renderAmbientOcclusionRange_);
        full(renderAmbientOcclusionSampleCount_);

        section(7, renderGlobalIlluminationLabel_);
        full(renderSsgiEnabled_);
        full(renderSsgiDepthRejection_);
        full(renderGiBoost_);

        section(8, renderReflectionsLabel_);
        full(renderPlanarReflectionsEnabled_);
        full(renderPlanarReflectionResolutionScale_);
        full(renderPlanarReflectionMsaa_);
        full(renderSsrEnabled_);
        full(renderSsrQuality_);
        full(renderReflectionRoughnessCutoff_);

        LayoutGate7RenderControls(fieldWidth, y);
        LayoutGate8BakeControls(fieldWidth, y);
        LayoutGate9DiagnosticsControls(fieldWidth, y);
    }

    void StudioRenderPath::RefreshRenderWorkspace()
    {
        if (session_ == nullptr)
            return;

        const auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
        renderVerticalSync_.SetCheck(state.verticalSyncEnabled);
        renderParallelRendering_.SetCheck(state.parallelRenderingEnabled);
        renderTonemap_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.tonemap));
        renderExposure_.SetValue(state.exposure);
        renderBrightness_.SetValue(state.brightness);
        renderContrast_.SetValue(state.contrast);
        renderSaturation_.SetValue(state.saturation);
        renderHdrCalibration_.SetValue(state.hdrCalibration);
        renderColorGradingEnabled_.SetCheck(state.colorGradingEnabled);
        RefreshRenderLutLibrary();
        renderBloomEnabled_.SetCheck(state.bloomEnabled);
        renderBloomThreshold_.SetValue(state.bloomThreshold);
        renderEyeAdaptationEnabled_.SetCheck(state.eyeAdaptationEnabled);
        renderEyeAdaptationKey_.SetValue(state.eyeAdaptationKey);
        renderEyeAdaptationRate_.SetValue(state.eyeAdaptationRate);
        renderAntiAliasing_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.antiAliasing));
        renderDepthOfFieldEnabled_.SetCheck(state.depthOfFieldEnabled);
        renderDepthOfFieldStrength_.SetValue(state.depthOfFieldStrength);
        renderMotionBlurEnabled_.SetCheck(state.motionBlurEnabled);
        renderMotionBlurStrength_.SetValue(state.motionBlurStrength);
        renderSharpenEnabled_.SetCheck(state.sharpenEnabled);
        renderSharpenAmount_.SetValue(state.sharpenAmount);
        renderChromaticAberrationEnabled_.SetCheck(state.chromaticAberrationEnabled);
        renderChromaticAberrationAmount_.SetValue(state.chromaticAberrationAmount);
        renderDitherEnabled_.SetCheck(state.ditherEnabled);
        renderAmbientOcclusion_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.ambientOcclusion));
        renderAmbientOcclusionPower_.SetValue(state.ambientOcclusionPower);
        renderAmbientOcclusionRange_.SetValue(state.ambientOcclusionRange);
        renderAmbientOcclusionSampleCount_.SetValue(
            static_cast<float>(state.ambientOcclusionSampleCount));
        renderSsgiEnabled_.SetCheck(state.ssgiEnabled);
        renderSsgiDepthRejection_.SetValue(state.ssgiDepthRejection);
        renderGiBoost_.SetValue(state.giBoost);
        renderPlanarReflectionsEnabled_.SetCheck(state.planarReflectionsEnabled);
        renderPlanarReflectionResolutionScale_.SetValue(
            state.planarReflectionResolutionScale);
        renderPlanarReflectionMsaa_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.planarReflectionMsaaSampleCount));
        renderSsrEnabled_.SetCheck(state.ssrEnabled);
        renderSsrQuality_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(state.ssrQuality));
        renderReflectionRoughnessCutoff_.SetValue(state.reflectionRoughnessCutoff);
        RefreshGate7RenderControls(state);
        RefreshGate8BakeControls();
        RefreshGate9DiagnosticsControls();

        renderBloomThreshold_.SetEnabled(state.bloomEnabled);
        renderEyeAdaptationKey_.SetEnabled(state.eyeAdaptationEnabled);
        renderEyeAdaptationRate_.SetEnabled(state.eyeAdaptationEnabled);
        renderDepthOfFieldStrength_.SetEnabled(state.depthOfFieldEnabled);
        renderMotionBlurStrength_.SetEnabled(state.motionBlurEnabled);
        renderSharpenAmount_.SetEnabled(state.sharpenEnabled);
        renderChromaticAberrationAmount_.SetEnabled(
            state.chromaticAberrationEnabled);
        const bool ssao =
            state.ambientOcclusion == bridge::RenderAmbientOcclusion::SSAO;
        const bool rtao =
            state.ambientOcclusion == bridge::RenderAmbientOcclusion::RTAO &&
            bridge::IsHardwareRayTracingAvailable();
        renderAmbientOcclusionPower_.SetEnabled(
            state.ambientOcclusion != bridge::RenderAmbientOcclusion::Off);
        renderAmbientOcclusionRange_.SetEnabled(ssao || rtao);
        renderAmbientOcclusionSampleCount_.SetEnabled(ssao);
        renderSsgiDepthRejection_.SetEnabled(state.ssgiEnabled);
        renderPlanarReflectionResolutionScale_.SetEnabled(
            state.planarReflectionsEnabled);
        renderPlanarReflectionMsaa_.SetEnabled(state.planarReflectionsEnabled);
        renderSsrQuality_.SetEnabled(state.ssrEnabled);
        renderReflectionRoughnessCutoff_.SetEnabled(state.ssrEnabled);
    }

    void StudioRenderPath::RefreshRenderLutLibrary()
    {
        renderLutChoices_.clear();
        renderLutLibrary_.ClearItems();

        bridge::ColorGradingLutEntry none;
        none.displayName = "NONE";
        renderLutChoices_.push_back(none);
        for (std::size_t index = 1;
            index <= bridge::BuiltInColorGradingLutCount(); ++index)
        {
            renderLutChoices_.push_back(bridge::BuiltInColorGradingLutEntry(index));
        }

        std::string current;
        bool projectAvailable = false;
        if (session_ != nullptr && session_->Projects().HasProject())
        {
            projectAvailable = true;
            const auto& project = session_->Projects().CurrentProject();
            const auto custom = bridge::ListProjectColorGradingLuts(project.rootPath);
            renderLutChoices_.insert(
                renderLutChoices_.end(), custom.begin(), custom.end());
            const auto& scene = session_->Scenes().GetScene();
            if (scene.weathers.GetCount() > 0)
                current = scene.weathers[0].colorGradingMapName;
        }

        std::size_t selected = 0;
        for (std::size_t index = 0; index < renderLutChoices_.size(); ++index)
        {
            renderLutLibrary_.AddItem(
                renderLutChoices_[index].displayName,
                static_cast<std::uint64_t>(index));
            if (!current.empty() &&
                renderLutChoices_[index].projectRelativePath == current)
            {
                selected = index;
            }
        }
        renderLutLibrary_.SetSelectedByUserdataWithoutCallback(
            static_cast<std::uint64_t>(selected));
        renderLutLibrary_.SetEnabled(projectAvailable);
        renderLutImport_.SetEnabled(projectAvailable);
        renderLutClear_.SetEnabled(projectAvailable && !current.empty());
    }

    void StudioRenderPath::ApplyRenderLutChoice(const std::size_t choiceIndex)
    {
        if (session_ == nullptr || !session_->Projects().HasProject() ||
            choiceIndex >= renderLutChoices_.size())
        {
            return;
        }
        if (choiceIndex == 0)
        {
            ClearRenderLut();
            return;
        }

        auto entry = renderLutChoices_[choiceIndex];
        const auto& project = session_->Projects().CurrentProject();
        std::string path = entry.projectRelativePath;
        std::string error;
        if (entry.builtIn)
        {
            const auto library = (std::filesystem::u8path(wi::helper::GetExecutablePath()).parent_path()
                / "Content" / "luts").generic_u8string();
            if (!bridge::InstallBuiltInColorGradingLut(
                    project.rootPath, library, entry.builtInIndex, path, error))
            {
                studioChrome_.SetStatusText("LUT // BUILT-IN INSTALL FAILED // " + error);
                wi::helper::messageBox(error, "Color Grading LUT");
                RefreshRenderLutLibrary();
                return;
            }
        }

        if (!session_->Commands().Execute(
                std::make_unique<bridge::SetColorGradingLutCommand>(
                    session_->Scenes().GetScene(), project.rootPath, path)))
        {
            RefreshRenderLutLibrary();
            return;
        }
        studioChrome_.SetStatusText("LUT // APPLIED // " + entry.displayName);
        RefreshRenderWorkspace();
        RefreshStatus();
    }

    void StudioRenderPath::ImportRenderLut()
    {
        if (session_ == nullptr || !session_->Projects().HasProject())
            return;
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Import Color Grading LUT";
        params.extensions = {"png"};
        wi::helper::FileDialog(params, [this](const std::string& sourcePath)
        {
            wi::eventhandler::Subscribe_Once(
                wi::eventhandler::EVENT_THREAD_SAFE_POINT,
                [this, sourcePath](std::uint64_t)
                {
                    if (sourcePath.empty() || session_ == nullptr ||
                        !session_->Projects().HasProject())
                    {
                        return;
                    }
                    const auto& project = session_->Projects().CurrentProject();
                    std::string imported;
                    std::string error;
                    if (!bridge::ImportCustomColorGradingLut(
                            project.rootPath, sourcePath, imported, error))
                    {
                        studioChrome_.SetStatusText("LUT // IMPORT FAILED // " + error);
                        wi::helper::messageBox(
                            error + "\n\nUse a lossless 256x16 8-bit RGBA PNG.",
                            "Import Color Grading LUT");
                        return;
                    }
                    if (!session_->Commands().Execute(
                            std::make_unique<bridge::SetColorGradingLutCommand>(
                                session_->Scenes().GetScene(), project.rootPath, imported)))
                    {
                        studioChrome_.SetStatusText("LUT // IMPORTED // ASSIGN FAILED");
                        RefreshRenderLutLibrary();
                        return;
                    }
                    studioChrome_.SetStatusText("LUT // IMPORTED + APPLIED");
                    RefreshRenderWorkspace();
                    RefreshStatus();
                });
        });
    }

    void StudioRenderPath::ClearRenderLut()
    {
        if (session_ == nullptr || !session_->Projects().HasProject())
            return;
        const auto& project = session_->Projects().CurrentProject();
        if (session_->Commands().Execute(
                std::make_unique<bridge::SetColorGradingLutCommand>(
                    session_->Scenes().GetScene(), project.rootPath, std::string{})))
        {
            studioChrome_.SetStatusText("LUT // CLEARED");
            RefreshRenderWorkspace();
            RefreshStatus();
        }
        else
        {
            RefreshRenderLutLibrary();
        }
    }

    void StudioRenderPath::SetRenderWorkspaceActive(const bool active)
    {
        if (renderWorkspaceActive_ == active)
            return;

        renderWorkspaceActive_ = active && session_ != nullptr;
        if (renderWorkspaceActive_)
        {
            if (sunPreviewPlaying_)
                StopSunPreview(true);
            environmentWorkspaceActive_ = false;
            terrainWorkspaceActive_ = false;
            studioChrome_.SetEnvironmentWorkspaceActive(false);
            studioChrome_.SetTerrainWorkspaceActive(false);
            studioChrome_.SetRenderWorkspaceActive(true);
            inspectorPanel_.SetVisible(false);
            renderWorkspacePanel_.SetVisible(!projectHubVisible_);
            renderExpanded_.fill(false);
            renderWorkspacePanel_.scrollbar_vertical.SetOffset(0);
            SyncInspectorDisclosure();
            ClearSelectionOutline();
            RefreshRenderWorkspace();
            LayoutRenderWorkspace();
            studioChrome_.SetStatusText("RENDER SETTINGS");
        }
        else
        {
            if (lightmapBakeSession_.IsActive())
                CancelGate8Bake();
            if (pathTracePreviewActive_)
                SetPathTracePreviewActive(false);
            ResetGate9Diagnostics();
            studioChrome_.SetRenderWorkspaceActive(false);
            renderWorkspacePanel_.SetVisible(false);
            if (!projectHubVisible_)
                inspectorPanel_.SetVisible(true);
            RefreshInspector();
        }
        RefreshStatus();
    }

    void StudioRenderPath::ApplyRenderSettingsState(
        const bridge::RenderSettingsState& state,
        const bool resizeBuffersForMSAA)
    {
        const auto safe = bridge::SanitizeRenderSettings(state);
        if (!appliedRenderSettingsInitialized_ ||
            appliedRenderSettings_.verticalSyncEnabled != safe.verticalSyncEnabled)
        {
            bridge::ApplyVerticalSync(safe.verticalSyncEnabled);
        }
        bridge::ApplyRenderSettingsToPath(*this, safe, resizeBuffersForMSAA);
        appliedRenderSettings_ = safe;
        appliedRenderSettingsInitialized_ = true;
        if (!bridge::RenderSettingsMatchPath(*this, safe))
        {
            wi::backlog::post(
                "Renegade Gate 5: native RenderPath did not retain the authored image-quality state.",
                wi::backlog::LogLevel::Warning);
        }
    }

    void StudioRenderPath::SyncRenderSettingsFromScene(
        const bool resizeBuffersForMSAA)
    {
        if (session_ == nullptr || renderSliderActive_)
            return;
        auto& scene = session_->Scenes().GetScene();
        if (session_->Projects().HasProject())
        {
            std::string ignored;
            (void)bridge::RefreshColorGradingLutResource(
                scene, session_->Projects().CurrentProject().rootPath, ignored);
        }
        const auto authored = bridge::CaptureRenderSettings(scene);
        appliedRenderSettingsSceneRevision_ = session_->Scenes().Revision();
        const bool authoredStateChanged =
            !appliedRenderSettingsInitialized_ ||
            bridge::HasRenderSettingsChange(appliedRenderSettings_, authored);

        if (appliedRenderSettingsInitialized_ &&
            appliedRenderSettings_.verticalSyncEnabled == authored.verticalSyncEnabled &&
            bridge::RenderSettingsMatchPath(*this, authored))
        {
            appliedRenderSettings_ = authored;
            appliedRenderSettingsInitialized_ = true;
        }
        else
        {
            // Renderer drift is repaired silently. Do not rewrite GUI widget state
            // just because some native render value was overwritten elsewhere.
            ApplyRenderSettingsState(authored, resizeBuffersForMSAA);
        }

        // Refresh widgets only when the authored document state actually changes
        // (scene replacement/external command), never on renderer mismatch alone.
        if (renderWorkspaceActive_ && authoredStateChanged)
            RefreshRenderWorkspace();
    }

    bool StudioRenderPath::CommitRenderSettings(
        const bridge::RenderSettingsState& state)
    {
        if (session_ == nullptr)
            return false;
        auto& scene = session_->Scenes().GetScene();
        const auto safe = bridge::SanitizeRenderSettings(state);
        const auto callback = [this](const bridge::RenderSettingsState& applied)
        {
            ApplyRenderSettingsState(applied, true);
            if (renderWorkspaceActive_)
                RefreshRenderWorkspace();
            RefreshStatus();
        };
        return session_->Commands().Execute(
            std::make_unique<bridge::SetRenderSettingsCommand>(
                scene,
                safe,
                callback));
    }

    void StudioRenderPath::ApplyRenderToggle(
        const RenderToggle toggle,
        const bool value)
    {
        if (session_ == nullptr)
            return;
        auto state = bridge::CaptureRenderSettings(session_->Scenes().GetScene());
        switch (toggle)
        {
        case RenderToggle::ParallelRendering:
            state.parallelRenderingEnabled = value;
            break;
        case RenderToggle::VerticalSync:
            state.verticalSyncEnabled = value;
            break;
        case RenderToggle::ColorGrading:
            state.colorGradingEnabled = value;
            break;
        case RenderToggle::Bloom:
            state.bloomEnabled = value;
            break;
        case RenderToggle::EyeAdaptation:
            state.eyeAdaptationEnabled = value;
            break;
        case RenderToggle::DepthOfField:
            state.depthOfFieldEnabled = value;
            break;
        case RenderToggle::MotionBlur:
            state.motionBlurEnabled = value;
            break;
        case RenderToggle::Sharpen:
            state.sharpenEnabled = value;
            break;
        case RenderToggle::ChromaticAberration:
            state.chromaticAberrationEnabled = value;
            break;
        case RenderToggle::Dither:
            state.ditherEnabled = value;
            break;
        case RenderToggle::Ssgi:
            state.ssgiEnabled = value;
            break;
        case RenderToggle::PlanarReflections:
            state.planarReflectionsEnabled = value;
            break;
        case RenderToggle::Ssr:
            state.ssrEnabled = value;
            break;
        }
        CommitRenderSettings(state);
    }

    void StudioRenderPath::BeginRenderSlider(const RenderField field)
    {
        if (session_ == nullptr)
            return;
        renderSliderActive_ = true;
        renderSliderField_ = field;
        renderSliderHadCarrierBefore_ =
            bridge::FindRenderSettingsCarrier(session_->Scenes().GetScene()) !=
            wi::ecs::INVALID_ENTITY;
        renderSliderBefore_ = bridge::CaptureRenderSettings(
            session_->Scenes().GetScene());
        renderSliderAfter_ = renderSliderBefore_;
    }

    void StudioRenderPath::PreviewRenderSlider(
        const RenderField field,
        const float value)
    {
        if (session_ == nullptr)
            return;
        if (!renderSliderActive_ || renderSliderField_ != field)
            BeginRenderSlider(field);
        renderSliderAfter_ = renderSliderBefore_;
        SetRenderFieldValue(renderSliderAfter_, field, value);
        renderSliderAfter_ = bridge::SanitizeRenderSettings(renderSliderAfter_);

        // Live slider preview mirrors Wicked's own GraphicsWindow: change only
        // the exact native RenderPath field being dragged. Do not replay every
        // render setting (and resource-owning toggle) on each mouse movement.
        switch (field)
        {
        case RenderField::Exposure:
            setExposure(renderSliderAfter_.exposure);
            break;
        case RenderField::Brightness:
            setBrightness(renderSliderAfter_.brightness);
            break;
        case RenderField::Contrast:
            setContrast(renderSliderAfter_.contrast);
            break;
        case RenderField::Saturation:
            setSaturation(renderSliderAfter_.saturation);
            break;
        case RenderField::HdrCalibration:
            setHDRCalibration(renderSliderAfter_.hdrCalibration);
            break;
        case RenderField::BloomThreshold:
            setBloomThreshold(renderSliderAfter_.bloomThreshold);
            break;
        case RenderField::EyeAdaptationKey:
            setEyeAdaptionKey(renderSliderAfter_.eyeAdaptationKey);
            break;
        case RenderField::EyeAdaptationRate:
            setEyeAdaptionRate(renderSliderAfter_.eyeAdaptationRate);
            break;
        case RenderField::DepthOfFieldStrength:
            setDepthOfFieldStrength(renderSliderAfter_.depthOfFieldStrength);
            break;
        case RenderField::MotionBlurStrength:
            setMotionBlurStrength(renderSliderAfter_.motionBlurStrength);
            break;
        case RenderField::SharpenAmount:
            setSharpenFilterAmount(renderSliderAfter_.sharpenAmount);
            break;
        case RenderField::ChromaticAberrationAmount:
            setChromaticAberrationAmount(renderSliderAfter_.chromaticAberrationAmount);
            break;
        case RenderField::AmbientOcclusionPower:
            setAOPower(renderSliderAfter_.ambientOcclusionPower);
            break;
        case RenderField::AmbientOcclusionRange:
            setAORange(renderSliderAfter_.ambientOcclusionRange);
            break;
        case RenderField::AmbientOcclusionSampleCount:
            setAOSampleCount(renderSliderAfter_.ambientOcclusionSampleCount);
            break;
        case RenderField::SsgiDepthRejection:
            setSSGIDepthRejection(renderSliderAfter_.ssgiDepthRejection);
            break;
        case RenderField::GiBoost:
            wi::renderer::SetGIBoost(renderSliderAfter_.giBoost);
            break;
        case RenderField::PlanarReflectionResolutionScale:
            setPlanarReflectionQuality(
                renderSliderAfter_.planarReflectionResolutionScale,
                renderSliderAfter_.planarReflectionMsaaSampleCount);
            break;
        case RenderField::ReflectionRoughnessCutoff:
            setReflectionRoughnessCutoff(renderSliderAfter_.reflectionRoughnessCutoff);
            break;
        case RenderField::RaytracedReflectionsRange:
            setRaytracedReflectionsRange(renderSliderAfter_.raytracedReflectionsRange);
            break;
        case RenderField::RaytracedDiffuseRange:
            setRaytracedDiffuseRange(renderSliderAfter_.raytracedDiffuseRange);
            break;
        }
    }

    void StudioRenderPath::CommitRenderSlider(
        const RenderField field,
        const float value)
    {
        if (session_ == nullptr)
            return;
        if (!renderSliderActive_ || renderSliderField_ != field)
            BeginRenderSlider(field);
        SetRenderFieldValue(renderSliderAfter_, field, value);
        renderSliderAfter_ = bridge::SanitizeRenderSettings(renderSliderAfter_);

        auto& scene = session_->Scenes().GetScene();
        const auto before = renderSliderBefore_;
        const auto after = renderSliderAfter_;
        const bool hadCarrierBefore = renderSliderHadCarrierBefore_;
        renderSliderActive_ = false;

        const auto callback = [this](const bridge::RenderSettingsState& applied)
        {
            ApplyRenderSettingsState(applied, true);
            if (renderWorkspaceActive_)
                RefreshRenderWorkspace();
            RefreshStatus();
        };
        (void)session_->Commands().Execute(
            std::make_unique<bridge::SetRenderSettingsCommand>(
                scene,
                before,
                after,
                hadCarrierBefore,
                callback));
        SyncRenderSettingsFromScene(true);
    }

    void StudioRenderPath::SetRenderFieldValue(
        bridge::RenderSettingsState& state,
        const RenderField field,
        const float value) noexcept
    {
        switch (field)
        {
        case RenderField::Exposure:
            state.exposure = value;
            break;
        case RenderField::Brightness:
            state.brightness = value;
            break;
        case RenderField::Contrast:
            state.contrast = value;
            break;
        case RenderField::Saturation:
            state.saturation = value;
            break;
        case RenderField::HdrCalibration:
            state.hdrCalibration = value;
            break;
        case RenderField::BloomThreshold:
            state.bloomThreshold = value;
            break;
        case RenderField::EyeAdaptationKey:
            state.eyeAdaptationKey = value;
            break;
        case RenderField::EyeAdaptationRate:
            state.eyeAdaptationRate = value;
            break;
        case RenderField::DepthOfFieldStrength:
            state.depthOfFieldStrength = value;
            break;
        case RenderField::MotionBlurStrength:
            state.motionBlurStrength = value;
            break;
        case RenderField::SharpenAmount:
            state.sharpenAmount = value;
            break;
        case RenderField::ChromaticAberrationAmount:
            state.chromaticAberrationAmount = value;
            break;
        case RenderField::AmbientOcclusionPower:
            state.ambientOcclusionPower = value;
            break;
        case RenderField::AmbientOcclusionRange:
            state.ambientOcclusionRange = value;
            break;
        case RenderField::AmbientOcclusionSampleCount:
            state.ambientOcclusionSampleCount = static_cast<std::uint32_t>(
                std::lround(value));
            break;
        case RenderField::SsgiDepthRejection:
            state.ssgiDepthRejection = value;
            break;
        case RenderField::GiBoost:
            state.giBoost = value;
            break;
        case RenderField::PlanarReflectionResolutionScale:
            state.planarReflectionResolutionScale = value;
            break;
        case RenderField::ReflectionRoughnessCutoff:
            state.reflectionRoughnessCutoff = value;
            break;
        case RenderField::RaytracedReflectionsRange:
            state.raytracedReflectionsRange = value;
            break;
        case RenderField::RaytracedDiffuseRange:
            state.raytracedDiffuseRange = value;
            break;
        }
    }
}
