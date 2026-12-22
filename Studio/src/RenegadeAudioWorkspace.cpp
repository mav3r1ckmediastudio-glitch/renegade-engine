#include "RenegadeAudioWorkspace.h"

#include "RenegadeStudioChrome.h"
#include "StudioTheme.h"
#include "renegade/bridge/AudioClipOverview.h"
#include "renegade/bridge/AudioService.h"
#include "renegade/bridge/StudioSession.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
    namespace palette = renegade::studio::theme;
    using renegade::studio::SceneInspectorButton;
    using renegade::studio::SceneInspectorCheckBox;
    using renegade::studio::SceneInspectorComboBox;
    using renegade::studio::SceneInspectorSlider;

    constexpr float RowGap = 6.f;
    constexpr float Footer = 38.f;
    constexpr wi::Color Error = wi::Color(229, 92, 92, 255);

    void DrawRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        if (width <= 0.0f || height <= 0.0f)
            return;
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    void DrawText(
        const std::string& value,
        const float x,
        const float y,
        const int size,
        const wi::Color color,
        const wi::graphics::CommandList cmd,
        const float bolden = 0.12f)
    {
        wi::font::Params params(
            x,
            y,
            size,
            wi::font::WIFALIGN_LEFT,
            wi::font::WIFALIGN_TOP,
            color,
            wi::Color::Transparent());
        params.bolden = bolden;
        wi::font::Draw(value, params, cmd);
    }

    std::string FitText(const std::string& text, float width, int size)
    {
        wi::font::Params style;
        style.size = size;
        if (wi::font::TextWidth(text, style) <= width) return text;
        auto end = std::min(text.size(), static_cast<std::size_t>(std::max(0.f, width / 3.f)));
        while (end > 0)
        {
            --end;
            if ((static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) continue;
            const auto value = text.substr(0, end) + "...";
            if (wi::font::TextWidth(value, style) <= width) return value;
        }
        return {};
    }

    bool IsInsideProject(
        const fs::path& candidate,
        const fs::path& projectRoot)
    {
        std::error_code ec;
        const auto relative = fs::relative(candidate, projectRoot, ec);
        if (ec || relative.empty())
            return !ec && candidate == projectRoot;
        const std::string value = relative.generic_u8string();
        return value != ".." && value.rfind("../", 0) != 0 && !relative.is_absolute();
    }

    fs::path UniqueAudioDestination(
        const fs::path& folder,
        const fs::path& source)
    {
        fs::path candidate = folder / source.filename();
        if (!fs::exists(candidate))
            return candidate;

        const std::string stem = source.stem().generic_u8string();
        const std::string extension = source.extension().generic_u8string();
        for (int suffix = 2; suffix < 10000; ++suffix)
        {
            candidate = folder / fs::u8path(
                stem + "_" + std::to_string(suffix) + extension);
            if (!fs::exists(candidate))
                return candidate;
        }
        return {};
    }

    const char* ReverbName(const wi::audio::REVERB_PRESET preset) noexcept
    {
        using P = wi::audio::REVERB_PRESET;
        switch (preset)
        {
        case P::REVERB_PRESET_DEFAULT: return "DEFAULT";
        case P::REVERB_PRESET_GENERIC: return "GENERIC";
        case P::REVERB_PRESET_FOREST: return "FOREST";
        case P::REVERB_PRESET_PADDEDCELL: return "PADDED CELL";
        case P::REVERB_PRESET_ROOM: return "ROOM";
        case P::REVERB_PRESET_BATHROOM: return "BATHROOM";
        case P::REVERB_PRESET_LIVINGROOM: return "LIVING ROOM";
        case P::REVERB_PRESET_STONEROOM: return "STONE ROOM";
        case P::REVERB_PRESET_AUDITORIUM: return "AUDITORIUM";
        case P::REVERB_PRESET_CONCERTHALL: return "CONCERT HALL";
        case P::REVERB_PRESET_CAVE: return "CAVE";
        case P::REVERB_PRESET_ARENA: return "ARENA";
        case P::REVERB_PRESET_HANGAR: return "HANGAR";
        case P::REVERB_PRESET_CARPETEDHALLWAY: return "CARPETED HALLWAY";
        case P::REVERB_PRESET_HALLWAY: return "HALLWAY";
        case P::REVERB_PRESET_STONECORRIDOR: return "STONE CORRIDOR";
        case P::REVERB_PRESET_ALLEY: return "ALLEY";
        case P::REVERB_PRESET_CITY: return "CITY";
        case P::REVERB_PRESET_MOUNTAINS: return "MOUNTAINS";
        case P::REVERB_PRESET_QUARRY: return "QUARRY";
        case P::REVERB_PRESET_PLAIN: return "PLAIN";
        case P::REVERB_PRESET_PARKINGLOT: return "PARKING LOT";
        case P::REVERB_PRESET_SEWERPIPE: return "SEWER PIPE";
        case P::REVERB_PRESET_UNDERWATER: return "UNDERWATER";
        case P::REVERB_PRESET_SMALLROOM: return "SMALL ROOM";
        case P::REVERB_PRESET_MEDIUMROOM: return "MEDIUM ROOM";
        case P::REVERB_PRESET_LARGEROOM: return "LARGE ROOM";
        case P::REVERB_PRESET_MEDIUMHALL: return "MEDIUM HALL";
        case P::REVERB_PRESET_LARGEHALL: return "LARGE HALL";
        case P::REVERB_PRESET_PLATE: return "PLATE";
        default: return "DEFAULT";
        }
    }
}

namespace renegade::studio
{
    struct RenegadeAudioWorkspace::Impl
    {
        bool created = false;
        bool active = false;
        bool pointerConsumed = false;
        bool refreshPending = true;
        XMFLOAT4 bounds = {};
        bridge::StudioSession* session = nullptr;
        wi::ecs::Entity selected = wi::ecs::INVALID_ENTITY;
        std::uint64_t sceneRevision = 0;
        std::uint64_t commandRevision = 0;
        std::size_t soundCount = 0, nativeSoundCount = 0;
        std::string status;
        bool statusError = false;
        std::vector<wi::gui::Widget*> controls;
        std::vector<wi::gui::Widget*> visible;
        enum class Section { None, Advanced, Mixer };
        Section section = Section::None;
        SceneInspectorButton addGlobal, addSource, chooseAudio, previewPlay, previewStop;
        SceneInspectorButton advanced, mixer;
        SceneInspectorComboBox sources;
        bool sourceSelected = false, global = false, ready = false;
        bool rebuildList = true;
        float scroll = 0, maxScroll = 0, cardY = 0, cardHeight = 0, mixY = 0;
        std::string sourceFileDisplay, sourcePath, summary;
        bridge::AudioClipOverview waveform;
        // FileDialog completes on a worker. The dialog owns only the result,
        // never a pointer to a workspace or an editable scene.
        struct FileChoice
        {
            std::mutex mutex;
            std::string path;
            bool finished = false;
        };
        std::shared_ptr<FileChoice> dialog;
        SceneInspectorCheckBox playOnStart;
        SceneInspectorCheckBox looped;
        SceneInspectorCheckBox spatial;
        SceneInspectorCheckBox reverb;
        SceneInspectorSlider sourceVolume;
        SceneInspectorComboBox sourceBus;

        SceneInspectorSlider masterVolume;
        SceneInspectorSlider sfxVolume;
        SceneInspectorSlider musicVolume;
        SceneInspectorSlider ambienceVolume;
        SceneInspectorSlider voiceVolume;
        SceneInspectorComboBox reverbPreset;
        wi::Resource previewResource;
        wi::audio::SoundInstance previewInstance;

        ~Impl()
        {
            StopPreview();
        }

        [[nodiscard]] wi::scene::Scene* Scene() const noexcept
        {
            return session != nullptr ? &session->Scenes().GetScene() : nullptr;
        }

        [[nodiscard]] bool SelectedIsSource() const noexcept
        {
            const auto* scene = Scene();
            return scene != nullptr &&
                bridge::IsRenegadeSoundSource(*scene, selected);
        }

        void SetStatus(std::string value, const bool error = false)
        {
            status = std::move(value);
            statusError = error;
        }

        void StopPreview() noexcept
        {
            if (previewInstance.IsValid())
                wi::audio::Stop(&previewInstance);
            previewInstance = {};
            previewResource = {};
        }

        void ResetSelection()
        {
            StopPreview();
            dialog.reset();
            section = Section::None;
            scroll = 0;
            ready = false;
            sourcePath.clear();
            sourceFileDisplay.clear();
            waveform = {};
            summary.clear();
            refreshPending = true;
            SetStatus({});
        }

        void SelectSource(wi::ecs::Entity entity)
        {
            if (!session || !bridge::IsRenegadeSoundSource(*Scene(), entity)) return;
            ResetSelection();
            selected = entity;
            rebuildList = true;
            session->Selection().Select(entity);
        }

        void Toggle(Section next)
        {
            section = section == next ? Section::None : next;
            if (section == Section::Mixer) StopPreview();
            scroll = 0;
            refreshPending = true;
            if (!previewInstance.IsValid()) SetStatus({});
        }

        void CreateSpatialSound()
        {
            if (session == nullptr)
                session = bridge::StudioSession::Current();
            if (session == nullptr || !session->Projects().HasProject())
            {
                SetStatus("Open a project to add sounds.", true);
                return;
            }

            StopPreview();
            auto& scene = session->Scenes().GetScene();
            const auto& editorCamera = wi::scene::GetCamera();
            bridge::TransformState transform;
            transform.translation = XMFLOAT3{
                editorCamera.Eye.x + editorCamera.At.x * 5.0f,
                editorCamera.Eye.y + editorCamera.At.y * 5.0f,
                editorCamera.Eye.z + editorCamera.At.z * 5.0f};

            bridge::SoundSourceState state;
            state.playOnStart = true;
            state.spatial = true;
            auto command = std::make_unique<bridge::CreateSoundSourceCommand>(
                scene, state, transform);
            auto* createdCommand = command.get();
            if (!session->Commands().Execute(std::move(command)))
            {
                SetStatus("Could not create a 3D sound.", true);
                return;
            }

            SelectSource(createdCommand->CreatedEntity());
            SetStatus("Move the sound with the gizmo. Choose a clip to play.");
        }

        void CreateGlobalSound()
        {
            if (session == nullptr)
                session = bridge::StudioSession::Current();
            if (session == nullptr || !session->Projects().HasProject())
            {
                SetStatus("Open a project to add sounds.", true);
                return;
            }

            StopPreview();

            auto& scene = session->Scenes().GetScene();
            bridge::SoundSourceState state;
            state.playOnStart = true;
            state.looped = true;
            state.spatial = false;
            state.bus = bridge::AudioBus::Ambience;
            bridge::TransformState transform;

            auto command = std::make_unique<bridge::CreateSoundSourceCommand>(
                scene, state, transform);
            auto* createdCommand = command.get();
            if (!session->Commands().Execute(std::move(command)))
            {
                SetStatus("Could not create a global sound.", true);
                return;
            }

            SelectSource(createdCommand->CreatedEntity());
            SetStatus("Choose a clip to play throughout the scene.");
        }

        void StartPreview()
        {
            auto* scene = Scene();
            auto* sound = scene != nullptr && SelectedIsSource()
                ? scene->sounds.GetComponent(selected)
                : nullptr;
            if (sound == nullptr || !sound->soundResource.IsValid() ||
                !sound->soundinstance.IsValid())
            {
                SetStatus("Choose a playable clip first.", true);
                return;
            }

            StopPreview();
            wi::audio::SoundInstance instance;
            instance.type = wi::audio::SUBMIX_TYPE_SOUNDEFFECT;
            instance.SetLooped(false);
            instance.SetEnableReverb(false);
            if (!wi::audio::CreateSoundInstance(
                    &sound->soundResource.GetSound(), &instance))
            {
                SetStatus("Cannot preview this clip. Check the audio output.", true);
                return;
            }

            previewResource = sound->soundResource;
            previewInstance = std::move(instance);
            wi::audio::SetVolume(sound->volume, &previewInstance);
            wi::audio::Play(&previewInstance);
            SetStatus("Playing once in 2D.");
        }

        template <typename Command, typename... Args>
        bool ExecuteCommand(Args&&... args)
        {
            if (session == nullptr)
                return false;
            const bool changed = session->Commands().Execute(
                std::make_unique<Command>(std::forward<Args>(args)...));
            if (changed)
                refreshPending = true;
            return changed;
        }

        template <typename Fn>
        void EditSource(Fn&& edit)
        {
            auto* scene = Scene();
            if (scene == nullptr || !SelectedIsSource())
                return;
            const auto before = bridge::CaptureSoundSource(*scene, selected);
            auto after = before;
            edit(after);
            after = bridge::SanitizeSoundSourceState(after);
            if (ExecuteCommand<bridge::SetSoundSourceCommand>(
                    *scene, selected, before, after))
            {
                rebuildList |= before.spatial != after.spatial;
                if (previewInstance.IsValid())
                    wi::audio::SetVolume(after.volume, &previewInstance);
                SetStatus("Sound settings updated.");
            }
        }

        template <typename Fn>
        void EditMix(Fn&& edit)
        {
            auto* scene = Scene();
            if (scene == nullptr)
                return;
            const auto before = bridge::CaptureSceneAudioMix(*scene);
            auto after = before;
            edit(after);
            after = bridge::SanitizeSceneAudioMixState(after);
            if (ExecuteCommand<bridge::SetSceneAudioMixCommand>(
                    *scene, before, after))
            {
                SetStatus("Scene mix updated.");
            }
        }

        void CreateControls()
        {
            sources.Create("Scene sounds");
            sources.SetMaxVisibleItemCount(7);
            sources.SetRenderTextSize(12);
            sources.SetTooltip("Select a global or positional sound in this scene.");
            sources.OnSelect([this](const wi::gui::EventArgs& args)
            {
                if (args.userdata != wi::ecs::INVALID_ENTITY) SelectSource(args.userdata);
            });
            advanced.Create("Advanced sound settings");
            advanced.OnClick([this](const wi::gui::EventArgs&) { Toggle(Section::Advanced); });
            mixer.Create("Scene mix");
            mixer.OnClick([this](const wi::gui::EventArgs&) { Toggle(Section::Mixer); });
            addGlobal.Create("Gate 3 Add Global Sound");
            addGlobal.SetText("Add global sound");
            addGlobal.SetRenderTextSize(12);
            addGlobal.SetTooltip(
                "Add music or ambience heard throughout the scene.");
            addGlobal.OnClick([this](const wi::gui::EventArgs&)
            {
                CreateGlobalSound();
            });

            addSource.Create("Gate 3 Add Sound Source");
            addSource.SetText("Add 3D sound");
            addSource.SetRenderTextSize(12);
            addSource.SetTooltip(
                "Place a sound five metres ahead. Move it with the gizmo.");
            addSource.OnClick([this](const wi::gui::EventArgs&)
            {
                CreateSpatialSound();
            });

            chooseAudio.Create("Gate 3 Choose Audio");
            chooseAudio.SetText("Choose clip");
            chooseAudio.SetRenderTextSize(11);
            chooseAudio.OnClick([this](const wi::gui::EventArgs&)
            {
                ChooseAudio();
            });

            previewPlay.Create("Gate 3 Audio Preview Play");
            previewPlay.SetText("Preview");
            previewPlay.SetRenderTextSize(12);
            previewPlay.OnClick([this](const wi::gui::EventArgs&)
            {
                StartPreview();
            });

            previewStop.Create("Gate 3 Audio Preview Stop");
            previewStop.SetText("Stop");
            previewStop.SetRenderTextSize(12);
            previewStop.OnClick([this](const wi::gui::EventArgs&)
            {
                StopPreview();
                SetStatus("Preview stopped.");
            });

            playOnStart.Create("Play on start");
            playOnStart.OnClick([this](const wi::gui::EventArgs& args)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.playOnStart = args.bValue; });
            });
            looped.Create("Loop");
            looped.OnClick([this](const wi::gui::EventArgs& args)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.looped = args.bValue; });
            });
            spatial.Create("Spatial 3D");
            spatial.OnClick([this](const wi::gui::EventArgs& args)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.spatial = args.bValue; });
            });
            reverb.Create("Reverb");
            reverb.OnClick([this](const wi::gui::EventArgs& args)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.reverb = args.bValue; });
            });

            sourceVolume.Create(0.0f, 1.0f, 1.0f, 1000.0f,
                "Gate 3 Source Volume", "Volume");
            sourceVolume.OnValuePreview([this](float value)
            {
                if (previewInstance.IsValid()) wi::audio::SetVolume(value, &previewInstance);
            });
            sourceVolume.OnValueCommitted([this](const float value)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.volume = value; });
            });

            sourceBus.Create("Gate 3 Audio Bus");
            sourceBus.AddItem("Output   /   Effects", static_cast<std::uint64_t>(bridge::AudioBus::SoundEffect));
            sourceBus.AddItem("Output   /   Music", static_cast<std::uint64_t>(bridge::AudioBus::Music));
            sourceBus.AddItem("Output   /   Ambience", static_cast<std::uint64_t>(bridge::AudioBus::Ambience));
            sourceBus.AddItem("Output   /   Voice", static_cast<std::uint64_t>(bridge::AudioBus::Voice));
            sourceBus.OnSelect([this](const wi::gui::EventArgs& args)
            {
                EditSource([&](bridge::SoundSourceState& state)
                { state.bus = static_cast<bridge::AudioBus>(args.userdata); });
            });

            const auto makeMixSlider = [this](
                SceneInspectorSlider& slider,
                const char* name,
                const char* label,
                std::function<void(bridge::SceneAudioMixState&, float)> edit)
            {
                slider.Create(0.0f, 1.0f, 1.0f, 1000.0f, name, label);
                slider.OnValueCommitted(
                    [this, edit = std::move(edit)](const float value)
                    {
                        EditMix([&](bridge::SceneAudioMixState& state)
                        { edit(state, value); });
                    });
            };
            makeMixSlider(masterVolume, "Gate 3 Master Volume", "Master",
                [](bridge::SceneAudioMixState& s, float v) { s.masterVolume = v; });
            makeMixSlider(sfxVolume, "Gate 3 SFX Volume", "Effects",
                [](bridge::SceneAudioMixState& s, float v) { s.soundEffectVolume = v; });
            makeMixSlider(musicVolume, "Gate 3 Music Volume", "Music",
                [](bridge::SceneAudioMixState& s, float v) { s.musicVolume = v; });
            makeMixSlider(ambienceVolume, "Gate 3 Ambience Volume", "Ambience",
                [](bridge::SceneAudioMixState& s, float v) { s.ambienceVolume = v; });
            makeMixSlider(voiceVolume, "Gate 3 Voice Volume", "Voice",
                [](bridge::SceneAudioMixState& s, float v) { s.voiceVolume = v; });

            reverbPreset.Create("Gate 3 Reverb Preset");
            for (int value = static_cast<int>(wi::audio::REVERB_PRESET_DEFAULT);
                value <= static_cast<int>(wi::audio::REVERB_PRESET_PLATE);
                ++value)
            {
                const auto preset = static_cast<wi::audio::REVERB_PRESET>(value);
                reverbPreset.AddItem(std::string("Reverb  /  ") + ReverbName(preset), static_cast<std::uint64_t>(value));
            }
            reverbPreset.OnSelect([this](const wi::gui::EventArgs& args)
            {
                EditMix([&](bridge::SceneAudioMixState& state)
                {
                    state.reverbPreset =
                        static_cast<wi::audio::REVERB_PRESET>(args.userdata);
                });
            });

            sourceBus.SetTooltip("Choose which slider in Scene mix controls this sound.");
            reverb.SetTooltip("Send this sound to the room preset in Scene mix.");
            reverbPreset.SetTooltip("Shared room preset for all sounds with Reverb enabled.");
            reverbPreset.SetMaxVisibleItemCount(6);
            previewPlay.SetTooltip("Listen once in 2D. Use Test Game to check the sound in the scene.");
            chooseAudio.SetTooltip("Choose a WAV or OGG. External clips are copied into Content/Audio.");
            controls = {
                &addGlobal, &addSource, &sources, &advanced, &mixer,
                &chooseAudio, &previewPlay, &previewStop,
                &playOnStart, &looped, &spatial, &reverb,
                &sourceVolume, &sourceBus,
                &masterVolume, &sfxVolume, &musicVolume,
                &ambienceVolume, &voiceVolume, &reverbPreset,
            };
            for (auto* control : controls)
                control->SetVisible(false);
            created = true;
        }

        void ChooseAudio()
        {
            if (session == nullptr || !session->Projects().HasProject())
            {
                SetStatus("Open a project to add sounds.", true);
                return;
            }

            wi::helper::FileDialogParams params;
            params.type = wi::helper::FileDialogParams::OPEN;
            params.extensions = {"wav", "ogg"};
            dialog = std::make_shared<FileChoice>();
            wi::helper::FileDialog(params, [choice = dialog](const std::string& path)
            {
                std::lock_guard<std::mutex> lock(choice->mutex);
                choice->path = path;
                choice->finished = true;
            });
        }

        void FinishDialog()
        {
            auto choice = dialog;
            if (!choice) return;
            std::string path;
            {
                std::lock_guard<std::mutex> lock(choice->mutex);
                if (!choice->finished) return;
                path = std::move(choice->path);
            }
            dialog.reset();
            if (!path.empty() && SelectedIsSource()) ImportAudio(path);
        }

        bool ResolveProjectAudioPath(
            const std::string& selectedPath,
            std::string& projectAudioPath,
            std::string& error)
        {
            projectAudioPath.clear();
            if (session == nullptr || selectedPath.empty())
            {
                error = "No audio file was selected.";
                return false;
            }
            const auto& project = session->Projects().CurrentProject();
            if (project.rootPath.empty())
            {
                error = "The active project has no root path.";
                return false;
            }

            std::error_code ec;
            const fs::path source = fs::weakly_canonical(fs::u8path(selectedPath), ec);
            if (ec || !fs::is_regular_file(source, ec) || ec)
            {
                error = "The selected audio file is not readable.";
                return false;
            }
            if (!bridge::ValidateAudioAssetForWicked(
                    source.generic_u8string(), error))
            {
                return false;
            }
            const fs::path root = fs::weakly_canonical(fs::u8path(project.rootPath), ec);
            if (ec)
            {
                error = "The project root could not be resolved.";
                return false;
            }

            if (IsInsideProject(source, root))
            {
                projectAudioPath = source.generic_u8string();
                error.clear();
                return true;
            }

            const fs::path folder = root / "Content" / "Audio";
            fs::create_directories(folder, ec);
            if (ec)
            {
                error = "Content/Audio could not be created.";
                return false;
            }
            const fs::path destination = UniqueAudioDestination(folder, source);
            if (destination.empty())
            {
                error = "A unique project audio filename could not be chosen.";
                return false;
            }
            fs::copy_file(source, destination, fs::copy_options::none, ec);
            if (ec)
            {
                error = "The audio file could not be copied into Content/Audio.";
                return false;
            }
            projectAudioPath = destination.generic_u8string();
            error.clear();
            return true;
        }

        void ImportAudio(const std::string& selectedPath)
        {
            if (session == nullptr)
                session = bridge::StudioSession::Current();
            if (session == nullptr)
                return;

            if (!SelectedIsSource()) return;
            StopPreview();
            std::string audioPath;
            std::string error;
            if (!ResolveProjectAudioPath(selectedPath, audioPath, error))
            {
                SetStatus(error, true);
                return;
            }

            auto& scene = session->Scenes().GetScene();
            const auto before = bridge::CaptureSoundSource(scene, selected);
            auto after = before;
            after.filename = audioPath;
            if (ExecuteCommand<bridge::SetSoundSourceCommand>(
                    scene, selected, before, after))
            {
                rebuildList = true;
                SetStatus("Clip assigned. Preview plays once in 2D.");
            }
            else if (audioPath != before.filename)
                SetStatus("Could not assign the clip. The original is unchanged.", true);
        }

        void ListSources()
        {
            sources.ClearItems();
            soundCount = 0;
            auto* scene = Scene();
            nativeSoundCount = scene ? scene->sounds.GetCount() : 0;
            if (scene)
            {
                for (std::size_t i = 0; i < nativeSoundCount; ++i)
                {
                    const auto id = scene->sounds.GetEntity(i);
                    if (!bridge::IsRenegadeSoundSource(*scene, id)) continue;
                    const auto& sound = scene->sounds[i];
                    const auto* name = scene->names.GetComponent(id);
                    const auto title = sound.filename.empty()
                        ? (name ? name->name : std::string("Unassigned"))
                        : fs::u8path(sound.filename).stem().generic_u8string();
                    const char* type = !scene->transforms.Contains(id) ? "Global" :
                        sound.IsDisable3D() ? "2D" : "3D";
                    sources.AddItem(std::to_string(++soundCount) + ". " + type + " / " + title, id);
                }
            }
            rebuildList = false;
        }

        void Refresh()
        {
            sourceSelected = SelectedIsSource();
            if (rebuildList) ListSources();
            sources.SetSelectedWithoutCallback(-1);
            if (sourceSelected) sources.SetSelectedByUserdataWithoutCallback(selected);
            if (sourceSelected)
            {
                const auto source = bridge::CaptureSoundSource(*Scene(), selected);
                global = !Scene()->transforms.Contains(selected);
                const auto& sound = *Scene()->sounds.GetComponent(selected);
                const bool playable = sound.soundResource.IsValid() &&
                    sound.soundResource.GetSound().IsValid() && sound.soundinstance.IsValid();
                if (sourcePath != source.filename || playable != ready)
                {
                    sourcePath = source.filename;
                    ready = playable;
                    sourceFileDisplay = fs::u8path(source.filename).filename().generic_u8string();
                    waveform = ready ? bridge::DescribeAudioClip(sound.soundResource, source.filename) :
                        bridge::AudioClipOverview{};
                    summary.clear();
                    if (waveform.frames)
                    {
                        char details[96];
                        const auto channels = waveform.channels == 1 ? std::string("Mono") :
                            waveform.channels == 2 ? std::string("Stereo") : std::to_string(waveform.channels) + " ch";
                        std::snprintf(details, sizeof(details), "%.2f s    /    %s    /    %g kHz",
                            waveform.Seconds(), channels.c_str(), waveform.sampleRate / 1000.);
                        summary = details;
                    }
                }
                chooseAudio.SetText(sourcePath.empty() ? "Choose clip" : "Replace clip");
                chooseAudio.SetAccentOutlineStyle(!ready);
                playOnStart.SetCheck(source.playOnStart);
                looped.SetCheck(source.looped);
                spatial.SetCheck(source.spatial);
                reverb.SetCheck(source.reverb);
                sourceVolume.SetValue(source.volume);
                sourceBus.SetSelectedWithoutCallback(static_cast<int>(source.bus));
                previewPlay.SetEnabled(ready);
            }
            if (session && section == Section::Mixer)
            {
                const auto mix = bridge::CaptureSceneAudioMix(*Scene());
                masterVolume.SetValue(mix.masterVolume);
                sfxVolume.SetValue(mix.soundEffectVolume);
                musicVolume.SetValue(mix.musicVolume);
                ambienceVolume.SetValue(mix.ambienceVolume);
                voiceVolume.SetValue(mix.voiceVolume);
                reverbPreset.SetSelectedWithoutCallback(static_cast<int>(mix.reverbPreset));
            }
            advanced.SetText(section == Section::Advanced ? "-  Advanced" : "+  Advanced");
            mixer.SetText(section == Section::Mixer ? "-  Scene mix" : "+  Scene mix");
            refreshPending = false;
        }

        void Layout()
        {
            // Keep the title and message bar fixed. Only fully visible controls
            // accept input when a short dock needs scrolling.
            const float x = bounds.x + 12.f;
            const float w = std::max(1.f, bounds.z - 24.f);
            const float start = bounds.y + 40.f;
            const float bottom = bounds.y + bounds.w - Footer;
            const bool mix = section == Section::Mixer;
            float y = start - scroll;
            visible.clear();
            const auto place = [&](wi::gui::Widget& control, float left, float width, float h)
            {
                if (y < start - .1f || y + h > bottom + .1f) return;
                visible.push_back(&control);
                control.SetPos({left, y});
                control.SetSize({width, h});
            };
            const auto row = [&](wi::gui::Widget& control, float h = 28.f)
            {
                place(control, x, w, h);
                y += h + RowGap;
            };
            const auto pair = [&](wi::gui::Widget& left, wi::gui::Widget& right, float h = 28.f)
            {
                const float half = (w - RowGap) / 2;
                place(left, x, half, h);
                place(right, x + half + RowGap, half, h);
                y += h + RowGap;
            };
            pair(addGlobal, addSource, 30);
            if (soundCount) row(sources);
            y += 4;
            cardY = y;
            cardHeight = 0;
            if (!mix)
            {
                cardHeight = !sourceSelected ? 114.f : ready && waveform.frames ? 106.f : 75.f;
                y += cardHeight + 8;
                if (sourceSelected)
                {
                    const float choose = std::floor(w * .41f);
                    const float play = std::floor(w * .31f);
                    place(chooseAudio, x, choose, 29);
                    place(previewPlay, x + choose + RowGap, play, 29);
                    place(previewStop, x + choose + play + 2 * RowGap, w - choose - play - 2 * RowGap, 29);
                    y += 41;
                    row(sourceVolume, 32);
                    pair(playOnStart, looped, 24);
                    y += 3;
                }
            }
            if (sourceSelected)
            {
                row(advanced);
                if (section == Section::Advanced)
                {
                    if (global) row(reverb, 24);
                    else pair(spatial, reverb, 24);
                    row(sourceBus);
                    y += 4;
                }
            }
            row(mixer);
            mixY = y;
            if (mix)
            {
                y += 24;
                for (auto* fader : {&masterVolume, &sfxVolume, &musicVolume, &ambienceVolume, &voiceVolume})
                    row(*fader, 32);
                y += 6;
                row(reverbPreset);
            }
            maxScroll = std::max(0.f, y + scroll - bottom);
            if (scroll > maxScroll)
            {
                scroll = maxScroll;
                Layout();
                return;
            }
            for (auto* control : controls)
            {
                const bool show = active && std::find(visible.begin(), visible.end(), control) != visible.end();
                if (control->IsVisible() != show) control->SetVisible(show);
            }
        }

        void DrawCard(wi::graphics::CommandList cmd) const
        {
            if (!cardHeight) return;
            const float x = bounds.x + 12, y = cardY, w = bounds.z - 24;
            DrawRect(x, y, w, cardHeight, palette::Idle, cmd);
            const float left = x + 10;
            if (!sourceSelected)
            {
                DrawText("Global sound", left, y + 9, 13, palette::Text, cmd);
                DrawText("Music or ambience heard everywhere.", left, y + 29, 12, palette::Muted, cmd);
                DrawRect(left, y + 55, w - 20, 1, palette::Border, cmd);
                DrawText("3D sound", left, y + 65, 13, palette::Text, cmd);
                DrawText("Place a sound in the scene with the gizmo.", left, y + 85, 12, palette::Muted, cmd);
                return;
            }
            DrawText(FitText(sourcePath.empty() ? "Choose a WAV or OGG file" : sourceFileDisplay, w - 20, 14),
                left, y + 9, 14, palette::Text, cmd);
            if (!waveform.frames)
            {
                const auto hint = ready ? "Ready to preview in 2D." :
                    !sourcePath.empty() ? "Clip unavailable. Choose a replacement." :
                    global ? "Heard throughout the scene." : "Move the sound with the gizmo.";
                DrawText(FitText(hint, w - 20, 12), left, y + 38, 12, palette::Muted, cmd);
                return;
            }
            const auto played = previewInstance.IsValid() ?
                wi::audio::GetTotalSamplesPlayed(&previewInstance) : 0;
            const float progress = std::min(1.f, float(played) / float(waveform.frames));
            const float width = w - 20;
            const float step = width / float(waveform.peaks.size());
            const float centre = y + 54.f;
            for (std::size_t i = 0; i < waveform.peaks.size(); ++i)
            {
                const float height = std::max(1.f, 42.f * std::sqrt(waveform.peaks[i]));
                const float offset = i * step;
                DrawRect(left + offset, centre - height * .5f, std::max(1.f, step - .7f), height,
                    offset < progress * width ? palette::AccentHover : palette::Muted, cmd);
            }
            if (previewInstance.IsValid())
                DrawRect(left + width * progress, centre - 22, 1.5f, 44, palette::Accent, cmd);
            DrawText(summary, left, y + 81, 12, palette::Muted, cmd);
        }
    };

    RenegadeAudioWorkspace::RenegadeAudioWorkspace()
        : impl_(std::make_unique<Impl>())
    {
    }

    RenegadeAudioWorkspace::~RenegadeAudioWorkspace() = default;

    void RenegadeAudioWorkspace::Create()
    {
        if (!impl_->created)
        {
            SetName("Gate 3 Audio Workspace");
            wi::gui::Widget::SetVisible(false);
            impl_->CreateControls();
        }
    }

    void RenegadeAudioWorkspace::SetActive(const bool active)
    {
        if (impl_->active == active) return;
        impl_->ResetSelection();
        impl_->rebuildList = true;
        impl_->active = active;
        impl_->refreshPending = true;
        wi::gui::Widget::SetVisible(active);
        if (!active)
        {
            impl_->pointerConsumed = false;
            for (auto* control : impl_->controls)
                control->SetVisible(false);
        }
    }

    bool RenegadeAudioWorkspace::IsActive() const noexcept
    {
        return impl_->active;
    }

    void RenegadeAudioWorkspace::SetBounds(const XMFLOAT4& bounds)
    {
        const auto& old = impl_->bounds;
        if (old.x == bounds.x && old.y == bounds.y && old.z == bounds.z && old.w == bounds.w) return;
        impl_->bounds = bounds;
        SetPos(XMFLOAT2(bounds.x, bounds.y));
        SetSize(XMFLOAT2(bounds.z, bounds.w));
        if (impl_->created)
            impl_->Layout();
    }

    bool RenegadeAudioWorkspace::ContainsPointer(
        const XMFLOAT4& pointer) const noexcept
    {
        const auto& b = impl_->bounds;
        return impl_->active && pointer.x >= b.x && pointer.x < b.x + b.z &&
            pointer.y >= b.y && pointer.y < b.y + b.w;
    }

    bool RenegadeAudioWorkspace::ConsumedPointerThisFrame() const noexcept
    {
        return impl_->pointerConsumed;
    }

    bool RenegadeAudioWorkspace::HasSelectedSoundSource() const noexcept
    {
        return impl_->SelectedIsSource();
    }

    void RenegadeAudioWorkspace::CreateSoundSource()
    {
        impl_->CreateSpatialSound();
    }

    void RenegadeAudioWorkspace::Update(
        const wi::Canvas& canvas,
        const float dt)
    {
        impl_->pointerConsumed = false;
        if (!impl_->created || !impl_->active)
            return;

        wi::gui::Widget::Update(canvas, dt);

        auto* currentSession = bridge::StudioSession::Current();
        const wi::ecs::Entity currentSelection =
            currentSession != nullptr && currentSession->Selection().HasSelection()
                ? currentSession->Selection().SelectedEntity()
                : wi::ecs::INVALID_ENTITY;
        const std::uint64_t currentRevision = currentSession != nullptr
            ? currentSession->Scenes().Revision()
            : 0;
        auto& m = *impl_;
        const auto history = currentSession ? currentSession->Commands().Revision() : 0;
        const bool changedScene = currentSession != m.session || currentRevision != m.sceneRevision;
        const bool changedSource = currentSelection != m.selected;
        if (changedScene || changedSource)
        {
            m.ResetSelection();
            m.session = currentSession;
            m.selected = currentSelection;
            m.sceneRevision = currentRevision;
        }
        const auto* scene = m.Scene();
        const bool countChanged = scene && scene->sounds.GetCount() != m.nativeSoundCount;
        const bool historyChanged = history != m.commandRevision;
        if (changedScene || countChanged || historyChanged || changedSource)
        {
            if (!m.refreshPending) m.StopPreview();
            m.commandRevision = history;
            m.rebuildList |= changedScene || countChanged || changedSource;
            m.refreshPending = true;
        }
        // A file replacement or a switch to 2D changes the list entry.
        // Volume, mix, gizmo and unrelated commands need no list rebuild.
        const auto* sound = scene ? scene->sounds.GetComponent(m.selected) : nullptr;
        if (m.sourceSelected != m.SelectedIsSource() ||
            (m.sourceSelected && sound && (m.sourcePath != sound->filename ||
                m.global != !scene->transforms.Contains(m.selected) ||
                m.spatial.GetCheck() != !sound->IsDisable3D())))
        {
            m.rebuildList = true;
            m.refreshPending = true;
        }
        m.FinishDialog();
        if (m.refreshPending)
        {
            m.Refresh();
            m.Layout();
        }
        if (m.previewInstance.IsValid() && wi::audio::IsEnded(&m.previewInstance))
        {
            m.StopPreview();
            m.SetStatus("Preview finished.");
        }
        m.previewStop.SetEnabled(m.previewInstance.IsValid());
        m.previewPlay.SetAccentOutlineStyle(m.ready);

        const XMFLOAT4 pointer = wi::input::GetPointer();
        const bool inspectorConsumed = ContainsPointer(pointer);
        // Open dropdowns own the dismissal click, including outside the dock.
        for (auto* popup : {&m.sources, &m.sourceBus, &m.reverbPreset})
        {
            if (!popup->IsVisible() || popup->GetState() != wi::gui::ACTIVE) continue;
            m.pointerConsumed = true;
            Activate();
            popup->Update(canvas, dt);
            return;
        }
        m.pointerConsumed = inspectorConsumed;
        if (inspectorConsumed)
        {
            Activate();
            if (pointer.z != 0 && m.maxScroll > 0)
            {
                m.scroll = std::clamp(m.scroll - pointer.z * 36.f, 0.f, m.maxScroll);
                m.Layout();
            }
        }
        else state = wi::gui::IDLE;
        for (auto* control : m.visible)
        {
            control->Update(canvas, dt);
            // Opening the picker is also an explicit refresh for edits to
            // other sounds (including undo while another source is selected).
            if (control == &m.sources && control->GetState() == wi::gui::ACTIVE)
            {
                m.rebuildList = true;
                m.refreshPending = true;
            }
            if (m.refreshPending) break;
        }
    }

    void RenegadeAudioWorkspace::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        const auto& m = *impl_;
        if (!m.created || !m.active) return;
        const auto& b = m.bounds;
        const float x = b.x + 12.f;
        const float w = b.z - 24.f;
        const float bottom = b.y + b.w;
        const float footer = bottom - Footer;
        const auto clip = [&](float from, float to)
        {
            wi::graphics::Rect rect{};
            rect.left = int(b.x);
            rect.right = int(b.x + b.z);
            rect.top = int(from);
            rect.bottom = int(std::max(from, to));
            ApplyScissor(canvas, rect, cmd, false);
        };
        clip(b.y, bottom);
        DrawRect(b.x, b.y, b.z, b.w, palette::Panel, cmd);
        DrawRect(b.x, b.y, b.z, 1, palette::Border, cmd);
        DrawRect(x, b.y + 12, 3, 15, palette::Accent, cmd);
        DrawText("Audio", x + 11, b.y + 10, 15, palette::Text, cmd);
        const auto count = std::to_string(m.soundCount) + (m.soundCount == 1 ? " sound" : " sounds");
        DrawText(count, x + w - 62, b.y + 12, 12, palette::Muted, cmd);
        clip(b.y + 40, footer);
        m.DrawCard(cmd);
        if (m.section == Impl::Section::Mixer)
            DrawText("Applies to all sounds in this scene", x + 2, m.mixY + 3, 12, palette::Muted, cmd);
        if (m.maxScroll > 0)
        {
            const float room = footer - b.y - 40;
            const float ratio = room / (room + m.maxScroll);
            DrawRect(b.x + b.z - 5, b.y + 40 + m.scroll * ratio, 3, room * ratio, palette::Muted, cmd);
        }
        clip(b.y, bottom);
        DrawRect(b.x, footer, b.z, Footer, palette::Canvas, cmd);
        const auto message = m.status.empty() ?
            (m.section == Impl::Section::Mixer ? "Reverb affects sources with Reverb enabled." :
            m.sourceSelected ? "Preview plays once in 2D." : "Add a sound or select one from the scene.") : m.status;
        const auto line = FitText(message, w, 12);
        const auto tint = m.statusError ? Error : palette::Muted;
        if (line == message || line.size() < 3)
            DrawText(line, x, footer + 11, 12, tint, cmd);
        else
        {
            const auto end = line.size() - 3;
            const auto space = message.rfind(' ', end);
            const bool wrap = space != std::string::npos && space > 0;
            DrawText(message.substr(0, wrap ? space : end), x, footer + 3, 12, tint, cmd);
            DrawText(FitText(message.substr(wrap ? space + 1 : end), w, 12), x, footer + 19, 12, tint, cmd);
        }
        // Sliders leave their own scissor active. Restore the dock for each
        // sibling and render the open combo last, above the other rows.
        const wi::gui::Widget* popup = nullptr;
        for (auto* control : m.visible)
        {
            if (dynamic_cast<SceneInspectorComboBox*>(control) && control->GetState() == wi::gui::ACTIVE)
            {
                popup = control;
                continue;
            }
            clip(b.y, bottom);
            control->Render(canvas, cmd);
        }
        clip(b.y, bottom);
        if (popup) popup->Render(canvas, cmd);
        wi::graphics::Rect full{};
        full.right = int(canvas.GetLogicalWidth());
        full.bottom = int(canvas.GetLogicalHeight());
        ApplyScissor(canvas, full, cmd, false);
        if (!popup)
            for (auto* control : m.visible) control->RenderTooltip(canvas, cmd);
    }
}
