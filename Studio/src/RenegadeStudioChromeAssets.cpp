#include "RenegadeStudioChrome.h"

#include "renegade/bridge/CreatorAssetActionPolicy.h"
#include "renegade/bridge/CreatorTextureWorkflowService.h"
#include "renegade/bridge/MaterialService.h"
#include "renegade/bridge/MaterialTextureAssetService.h"
#include "renegade/bridge/ResourceAssetService.h"
#include "renegade/bridge/ReusableAssetInstanceService.h"
#include "renegade/bridge/StudioSession.h"

#include "renegade/bridge/AssetRegistryService.h"
#include <unordered_map>
#ifdef _WIN32
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "windowscodecs.lib")
#endif
#include <chrono>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

namespace
{
    namespace fs = std::filesystem;

    bool IsBrowserTexture(const renegade::bridge::AssetCatalogueEntry& entry)
    {
        using namespace renegade::bridge;
        if (entry.registered)
            return entry.importedProduct && entry.productAvailable &&
                entry.state == AssetCatalogueState::Current &&
                entry.dependencyClass == DependencyClass::Texture && IsValidStableId(entry.assetId);
        if (entry.state != AssetCatalogueState::Unregistered) return false;
        const auto format = DetectResourceSourceFormat(entry.projectRelativePath);
        return format != ResourceSourceFormat::Unknown &&
            ClassifyResourceSourceFormat(format) == ResourceClass::Texture;
    }

    constexpr float BottomTabsHeight = 32.0f;
    constexpr float StatusBarHeight = 28.0f;

    void DrawSolidRect(
        const float x,
        const float y,
        const float width,
        const float height,
        const wi::Color color,
        const wi::graphics::CommandList cmd)
    {
        wi::image::Params params(x, y, width, height, color);
        params.blendFlag = wi::enums::BLENDMODE_ALPHA;
        wi::image::Draw(nullptr, params, cmd);
    }

    std::string UpperAscii(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(),
            [](const unsigned char c)
            {
                return static_cast<char>(std::toupper(c));
            });
        return value;
    }

    std::string Trim(std::string value)
    {
        const auto whitespace = [](const unsigned char c)
        {
            return std::isspace(c) != 0;
        };
        while (!value.empty() && whitespace(value.front()))
            value.erase(value.begin());
        while (!value.empty() && whitespace(value.back()))
            value.pop_back();
        return value;
    }

    std::string InputValue(const renegade::studio::RenegadeTextInputField& input)
    {
        return const_cast<renegade::studio::RenegadeTextInputField&>(input).GetValue();
    }

    std::string ParentPath(const std::string& relativePath)
    {
        return fs::u8path(relativePath).parent_path().lexically_normal().generic_u8string();
    }

    std::string JoinTags(const std::vector<std::string>& tags)
    {
        std::ostringstream stream;
        for (std::size_t i = 0; i < tags.size(); ++i)
        {
            if (i != 0)
                stream << ", ";
            stream << tags[i];
        }
        return stream.str();
    }

    renegade::studio::RenegadeStudioChrome::HierarchyCategory MapCategory(
        const renegade::bridge::SceneEntityCategory category)
    {
        using Source = renegade::bridge::SceneEntityCategory;
        using Target = renegade::studio::RenegadeStudioChrome::HierarchyCategory;
        switch (category)
        {
        case Source::Lights: return Target::Lights;
        case Source::Models: return Target::Models;
        case Source::Characters: return Target::Characters;
        case Source::Cameras: return Target::Cameras;
        case Source::Terrain: return Target::Terrain;
        case Source::Effects: return Target::Effects;
        case Source::Audio: return Target::Audio;
        default: return Target::Other;
        }
    }
}

namespace renegade::studio
{
    // The worker owns only decoded pixels. It never touches the live catalogue,
    // editor widgets or graphics device. Keep one bounded decode in flight.
    struct TexturePreviewQueue
    {
        struct Image
        {
            std::string path;
            std::size_t index = 0;
            unsigned width = 0, height = 0;
            std::vector<unsigned char> pixels;
        };
        wi::jobsystem::context work;
        std::shared_ptr<Image> pending;
        std::size_t first = 0, end = 0;
        ~TexturePreviewQueue() { wi::jobsystem::Wait(work); }

        static void Decode(Image& out)
        {
#ifdef _WIN32
            using Microsoft::WRL::ComPtr;
            const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE) return;
            struct Apartment
            {
                bool owned;
                ~Apartment() { if (owned) CoUninitialize(); }
            } apartment{SUCCEEDED(initialized)};
            ComPtr<IWICImagingFactory> factory;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICBitmapScaler> scaled;
            ComPtr<IWICFormatConverter> rgba;
            UINT w = 0, h = 0;
            const auto path = fs::u8path(out.path);
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                    CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
                FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                    WICDecodeMetadataCacheOnDemand, &decoder)) ||
                FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) ||
                !w || !h || uint64_t(w) * h > 8192ull * 8192ull)
                return;
            const float ratio = std::min(1.f, 128.f / std::max(w, h));
            out.width = std::max(1u, unsigned(w * ratio));
            out.height = std::max(1u, unsigned(h * ratio));
            if (FAILED(factory->CreateBitmapScaler(&scaled)) ||
                FAILED(scaled->Initialize(frame.Get(), out.width, out.height, WICBitmapInterpolationModeLinear)) ||
                FAILED(factory->CreateFormatConverter(&rgba)) ||
                FAILED(rgba->Initialize(scaled.Get(), GUID_WICPixelFormat32bppRGBA,
                    WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
                return;
            out.pixels.resize(out.width * out.height * 4);
            if (FAILED(rgba->CopyPixels(nullptr, out.width * 4, UINT(out.pixels.size()), out.pixels.data())))
                out.pixels.clear();
#endif
        }
    };

    void RenegadeStudioChrome::UpdateTextureSamples()
    {
        if (!texturePreviews_) texturePreviews_ = std::make_shared<TexturePreviewQueue>();
        auto& queue = *texturePreviews_;
        auto& cards = assetBrowserAssets_;
        const float browserWidth=width_-inspectorWidth_-assistantDockWidth_-hierarchyWidth_;
        const float pane=AssetBrowserFoldersVisible()?std::clamp(browserWidth*.28f,190.f,270.f):28.f;
        const float gridWidth=browserWidth-pane-24.f;
        const auto columns = std::size_t(std::max(1, int((gridWidth + 10.f) / 158.f)));
        const auto rows = std::size_t(std::max(1, int((drawerHeight_ - 75.f) / 122.f)));
        const auto first = std::min(cards.size(), assetBrowserAssetScrollRow_ * columns);
        const auto end = std::min(cards.size(), first + columns * rows);
        if (first != queue.first || end != queue.end)
        {
            for (auto i = queue.first; i < std::min(queue.end, cards.size()); ++i)
            {
                if (i >= first && i < end) continue;
                if (cards[i].previewSource.empty()) continue;
                cards[i].thumbnail = {};
                cards[i].previewAttempted = false;
            }
            queue.first = first;
            queue.end = end;
        }
        if (wi::jobsystem::IsBusy(queue.work)) return;
        if (auto image = std::move(queue.pending))
        {
            const auto i = image->index;
            if (i >= first && i < end && cards[i].previewSource == image->path &&
                cards[i].previewAttempted && !image->pixels.empty())
            {
                wi::graphics::Texture texture;
                if (wi::texturehelper::CreateTexture(texture, image->pixels.data(), image->width, image->height))
                    cards[i].thumbnail.SetTexture(texture);
            }
        }
        for (auto i = first; i < end; ++i)
        {
            auto& card = cards[i];
            if (card.thumbnail.IsValid() || card.previewAttempted || card.previewSource.empty()) continue;
            card.previewAttempted = true;
            auto image = std::make_shared<TexturePreviewQueue::Image>();
            image->path = card.previewSource;
            image->index = i;
            queue.pending = image;
            wi::jobsystem::Execute(queue.work, [image](wi::jobsystem::JobArgs)
            {
                TexturePreviewQueue::Decode(*image);
            });
            break;
        }
    }


    void CreatorAssetStudioChrome::Create()
    {
        RenegadeStudioChrome::Create();
        IndexInstalledAssets();
        CreateCreatorAssetControls();
        creatorAssetRefreshPending_ = true;
        creatorAssetCatalogueDirty_ = true;
    }

    void CreatorAssetStudioChrome::IndexInstalledAssets()
    {
        const auto content = fs::u8path(wi::helper::GetExecutablePath()).parent_path() / "Content";
        std::set<std::string> folders;
        for (const auto& library : {"EnvironmentPacks", "Vehicles", "WeaponEditor/Stock"})
        {
            std::error_code ec;
            const auto root = content / library;
            fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
            while (!ec && it != end)
            {
                const auto path = it->path();
                if (it->is_directory(ec) && path.filename() == "Data") it.disable_recursion_pending();
                const auto ext = path.extension();
                if (ext == ".rmodel" || ext == ".rvehicle" || ext == ".weaponprefab" || ext == ".rcharprefab")
                {
                    const auto group = ext == ".rmodel" ? "Environments" : ext == ".rvehicle" ? "Vehicles" : "Weapons";
                    auto key = fs::path("Stock") / group / path.lexically_relative(root);
                    AssetCard card;
                    card.relativePath = key.generic_u8string();
                    card.name = ext == ".rcharprefab" ? "SG553 Rifle Soldier" : path.stem().u8string();
                    card.typeLabel = ext == ".rmodel" ? "MODEL" : ext == ".rvehicle" ? "VEHICLE" : ext == ".rcharprefab" ? "CHARACTER" : "WEAPON PICKUP";
                    installedAssets_.push_back(std::move(card));
                    for (auto folder = key.parent_path(); !folder.empty(); folder = folder.parent_path())
                        folders.insert(folder.generic_u8string());
                }
                it.increment(ec);
            }
        }
        const std::set<fs::path> mediaExtensions = {".png",".jpg",".jpeg",".tga",".dds",".svg",
            ".wav",".ogg",".mp4",".ttf",".lua",".glb",".wiscene"};
        for (const auto& library : {"Audio","UI","ScriptLibrary","Particles","terrain","luts","Models",
                "river","waterfall","weather","WeaponEditor/FlashEffects"})
        {
            std::error_code ec;
            fs::recursive_directory_iterator it(content/library,fs::directory_options::skip_permission_denied,ec), end;
            for (; !ec && it!=end; it.increment(ec))
            {
                const auto& item = *it;
                if (!item.is_regular_file(ec)) continue;
                const auto& source = item.path();
                const bool uiPackage = source.filename()=="renegade-ui-package.json";
                if (!uiPackage && !mediaExtensions.count(source.extension())) continue;
                const auto key = fs::path("Stock/Resources") / source.lexically_relative(content);
                AssetCard card;
                card.relativePath = key.generic_u8string();
                card.name = uiPackage ? source.parent_path().filename().u8string() : source.stem().u8string();
                card.typeLabel = uiPackage ? "UI PREFAB" : UpperAscii(source.extension().u8string().substr(1));
                installedAssets_.push_back(std::move(card));
                for (auto folder=key.parent_path(); !folder.empty(); folder=folder.parent_path())
                    folders.insert(folder.generic_u8string());
            }
        }
        for (const auto& key : folders)
        {
            const auto folder = fs::u8path(key);
            installedFolders_.push_back({key == "Stock" ? "Stock Assets" : folder.filename().u8string(),
                key, static_cast<int>(std::count(key.begin(), key.end(), '/')), false});
        }
        std::sort(installedAssets_.begin(), installedAssets_.end(), [](const auto& a, const auto& b) {
            return a.relativePath < b.relativePath;
        });
    }

    const RenegadeStudioChrome::AssetCard* CreatorAssetStudioChrome::InstalledCard(const std::string& path) const
    {
        const auto it = std::lower_bound(installedAssets_.begin(), installedAssets_.end(), path,
            [](const AssetCard& card, const std::string& key){ return card.relativePath < key; });
        return it != installedAssets_.end() && it->relativePath == path ? &*it : nullptr;
    }

    bool CreatorAssetStudioChrome::BrowseInstalledFolder(const std::string& path)
    {
        installedSelection_.clear();
        if (std::none_of(installedFolders_.begin(), installedFolders_.end(),
            [&](const AssetFolderRow& row){ return row.relativePath == path; }))
        {
            installedFolder_.clear();
            return false;
        }
        installedFolder_ = path;
        creatorAssetRefreshPending_ = true;
        return true;
    }

    void CreatorAssetStudioChrome::SetLayout(const float width, const float height)
    {
        creatorLayoutWidth_ = width;
        creatorLayoutHeight_ = height;
        RenegadeStudioChrome::SetLayout(width, height);
        LayoutCreatorAssetControls();
    }

    void CreatorAssetStudioChrome::SetAssetBrowserData(
        std::vector<AssetFolderRow> folders,
        std::vector<AssetCard> assets,
        std::string currentPath)
    {
        const bool folderChanged = currentPath != creatorCurrentPath_;
        creatorFilesystemFolders_ = folders;
        creatorFilesystemAssets_ = assets;
        creatorCurrentPath_ = currentPath;
        RenegadeStudioChrome::SetAssetBrowserData(
            std::move(folders), std::move(assets), std::move(currentPath));
        creatorAssetCatalogueDirty_ = true;
        if (folderChanged || creatorAssetCatalogue_.entries.empty() || creatorAssetCatalogueDirty_)
            creatorAssetRefreshPending_ = true;
    }

    void CreatorAssetStudioChrome::OpenTextureBrowser(const std::string& label)
    {
        if (!PickingTexture()) previousTextureSearch_ = InputValue(creatorAssetSearch_);
        SetTextureTarget(label);
        installedSelection_.clear();
        creatorSelectedAssetPath_.clear();
        creatorSelectedAssetId_.clear();
        creatorAssetSearch_.SetValue("");
        creatorAssetSearch_.SetPlaceholder("Filter project textures...");
        creatorAssetSaveTagsButton_.SetText("Import...");
        creatorAssetSaveTagsButton_.SetTooltip("Import an image file and assign it to " + label);
        creatorAssetMoveButton_.SetText("Cancel");
        SetActiveBottomTab(0, true);
    }

    void CreatorAssetStudioChrome::CloseTextureBrowser()
    {
        if (!PickingTexture()) return;
        SetTextureTarget("");
        creatorAssetSearch_.SetValue(previousTextureSearch_);
        creatorAssetSearch_.SetPlaceholder("NAME / TAG / STATE / ID...");
        creatorAssetSaveTagsButton_.SetText("SAVE TAGS");
        creatorAssetSaveTagsButton_.SetTooltip("Save creator tags for this asset.");
        creatorAssetMoveButton_.SetText("MOVE");
        creatorAssetPlaceButton_.SetAccentOutlineStyle(false);
        creatorAssetRefreshPending_ = true;
        if (ActiveBottomTab() == 0) SetActiveBottomTab(-1, true);
    }

    void CreatorAssetStudioChrome::SetActiveBottomTab(const int tab, const bool notify)
    {
        RenegadeStudioChrome::SetActiveBottomTab(tab, notify);
        if (tab == 0)
        {
            creatorAssetRefreshPending_ = true;
            creatorAssetCatalogueDirty_ = true;
        }
    }

    void CreatorAssetStudioChrome::OnAction(std::function<void(Action)> callback)
    {
        // ADD > IMPORT MODEL belongs to StudioApplication's guided
        // creator workflow. LP07 previously intercepted this action
        // here and auto-imported/placed the model, bypassing the
        // dedicated import workspace entirely.
        creatorAction_ = std::move(callback);
        RenegadeStudioChrome::OnAction(
            [this](const Action action)
            {
                if (creatorAction_)
                    creatorAction_(action);
            });
    }

    void CreatorAssetStudioChrome::OnAssetBrowserItemSelected(
        std::function<void(const std::string&)> callback)
    {
        RenegadeStudioChrome::OnAssetBrowserItemSelected(
            [this, callback = std::move(callback)](const std::string& path) mutable
            {
                if (const auto* card = InstalledCard(path))
                {
                    installedSelection_ = path;
                    creatorSelectedAssetId_.clear();
                    creatorSelectedAssetPath_.clear();
                    SetStatusText("STOCK ASSET // " + card->name +
                        (path.rfind("Stock/Resources/",0)==0 ? " // USE IN PROJECT" : " // DRAG TO THE SCENE OR CHOOSE PLACE"));
                    return;
                }
                if (path == "Stock" || path.rfind("Stock/", 0) == 0) { BrowseInstalledFolder(path); return; }
                installedSelection_.clear();
                if (!SelectCreatorAsset(path) && callback)
                    callback(path);
            });
    }

    void CreatorAssetStudioChrome::OnCreatorAssetPlaceRequested(
        std::function<void(
            const bridge::StableId&,
            const std::string&)> callback)
    {
        creatorAssetPlaceRequested_ = std::move(callback);
    }

    void CreatorAssetStudioChrome::OnCreatorAssetDropped(
        std::function<void(
            const bridge::StableId&,
            const std::string&,
            float,
            float)> callback)
    {
        creatorAssetDropped_ = std::move(callback);
        RenegadeStudioChrome::OnAssetBrowserItemDropped(
            [this](const std::string& path, const float x, const float y)
            {
                if (InstalledCard(path))
                {
                    if (onInstalledAssetUse) onInstalledAssetUse(path, true, x, y);
                    return;
                }
                if (!SelectCreatorAsset(path)) return;
                // Loose images share an empty ID. Resolve the exact file that was dragged.
                const auto selected = std::find_if(
                    creatorAssetCatalogue_.entries.begin(),
                    creatorAssetCatalogue_.entries.end(),
                    [&path](const bridge::AssetCatalogueEntry& entry)
                    {
                        return entry.projectRelativePath == path;
                    });
                if (selected != creatorAssetCatalogue_.entries.end() && IsBrowserTexture(*selected))
                {
                    if (materialTextureAction && materialTextureAction(&*selected, x, y))
                        CloseTextureBrowser();
                    else
                        SetStatusText("Drop a texture onto Albedo, Normal or Surface in Materials.");
                    return;
                }
                if (!creatorAssetDropped_ || !bridge::IsValidStableId(creatorSelectedAssetId_)) return;
                if (selected == creatorAssetCatalogue_.entries.end() ||
                    !(bridge::CanPlaceCreatorModelAsset(*selected) ||
                      (selected->type == bridge::AssetType::Player && selected->registered &&
                       selected->state == bridge::AssetCatalogueState::Current && selected->productAvailable)))
                {
                    SetStatusText(
                        "PLACE ASSET // DRAG A CURRENT MODEL OR PLAYER PREFAB");
                    return;
                }
                creatorAssetDropped_(
                    creatorSelectedAssetId_,
                    selected->projectRelativePath,
                    x,
                    y);
            });
    }

    bool CreatorAssetStudioChrome::RevealCreatorAsset(
        const bridge::StableId& assetId,
        const std::string& relativePath,
        const bridge::StableId& projectId,
        bridge::AssetCatalogue verifiedCatalogue,
        std::string& error)
    {
        if (!bridge::IsValidStableId(assetId) || relativePath.empty())
        {
            error = "The imported asset did not provide a valid browser identity.";
            return false;
        }

        const std::string normalizedPath =
            fs::u8path(relativePath).lexically_normal().generic_u8string();
        creatorCurrentPath_ = ParentPath(normalizedPath);
        creatorSelectedAssetId_ = assetId;
        creatorSelectedAssetPath_ = normalizedPath;
        creatorAssetSearch_.SetValue("");
        creatorAssetLastSearch_.clear();
        creatorAssetStateFilter_ = 0;
        creatorAssetFormatFilter_ = 0;
        creatorAssetRigFilter_ = 0;
        creatorAssetStateCombo_.SetSelectedWithoutCallback(0);
        creatorAssetFormatCombo_.SetSelectedWithoutCallback(0);
        creatorAssetRigCombo_.SetSelectedWithoutCallback(0);
        // ImportModel already verified this post-commit snapshot. Reuse it for
        // the immediate reveal instead of scanning the same project again.
        creatorAssetCatalogue_ = std::move(verifiedCatalogue);
        if (auto* session = bridge::StudioSession::Current();
            session != nullptr && session->Projects().HasProject())
        {
            creatorCatalogueProjectId_ = projectId;
            creatorAssetCatalogueDirty_ =
                session->Projects().CurrentProject().projectId != projectId;
        }
        else
        {
            creatorAssetCatalogueDirty_ = true;
        }
        creatorAssetRefreshPending_ = false;
        RefreshCreatorAssetBrowser();

        const auto found = std::find_if(
            creatorAssetCatalogue_.entries.begin(),
            creatorAssetCatalogue_.entries.end(),
            [&assetId, &normalizedPath](const bridge::AssetCatalogueEntry& entry)
            {
                return entry.assetId == assetId &&
                    fs::u8path(entry.projectRelativePath)
                        .lexically_normal().generic_u8string() == normalizedPath;
            });
        if (found == creatorAssetCatalogue_.entries.end())
        {
            error = "The governed asset committed, but the Asset Browser catalogue did not expose its stable ID and path.";
            creatorAssetRefreshPending_ = true;
            return false;
        }
        if (!found->registered || !found->importedProduct ||
            !found->productAvailable ||
            !bridge::CanPlaceCreatorModelAsset(*found))
        {
            error = "The governed asset committed, but its Asset Browser entry is not a current placeable model product.";
            creatorAssetRefreshPending_ = true;
            return false;
        }

        const auto visibleCard = std::find_if(
            creatorVisibleAssetPaths_.begin(),
            creatorVisibleAssetPaths_.end(),
            [&normalizedPath](const std::string& card)
            {
                return fs::u8path(card)
                    .lexically_normal().generic_u8string() == normalizedPath;
            });
        if (visibleCard == creatorVisibleAssetPaths_.end())
        {
            error = "The governed asset is registered but its destination folder is not visible in the Asset Browser.";
            creatorAssetRefreshPending_ = true;
            return false;
        }
        // Scene-assembly saves have a valid browser card before a model-import
        // thumbnail exists. Do not turn a successful save/reveal into an error.
        if (!bridge::CanPlaceCreatorScenePrefabAsset(*found) &&
            creatorVisibleThumbnailPaths_.count(normalizedPath) == 0)
        {
            error = "The governed asset card is visible, but its captured thumbnail could not be loaded.";
            creatorAssetRefreshPending_ = true;
            return false;
        }

        SetAssetBrowserSelectedPath(normalizedPath);
        detail::RequestCreatorAssetDragPreparation(assetId, normalizedPath);
        error.clear();
        return true;
    }

    bool CreatorAssetStudioChrome::ConsumedPointerThisFrame() const noexcept
    {
        return creatorAssetControlConsumed_ ||
            RenegadeStudioChrome::ConsumedPointerThisFrame();
    }

    void CreatorAssetStudioChrome::Update(const wi::Canvas& canvas, const float dt)
    {
        const bool menuWasOpen=HasOpenMenuPopup();
        // The move dialog owns input while open. Base chrome otherwise
        // collapses the drawer on a click outside its body, hiding this dialog.
        const bool moving = creatorMovePanel_.IsVisible();
        const auto popupOwnsInput = [](const wi::gui::ComboBox& combo)
        {
            return combo.GetState() == wi::gui::ACTIVE ||
                combo.GetState() == wi::gui::DEACTIVATING;
        };
        // A dropdown selection/dismissal owns the complete click. Base chrome
        // otherwise selects the folder/card underneath before the popup runs.
        const bool filtering = ActiveBottomTab() == 0 &&
            (popupOwnsInput(creatorAssetStateCombo_) ||
             popupOwnsInput(creatorAssetFormatCombo_) ||
             popupOwnsInput(creatorAssetRigCombo_));
        if (!moving && !filtering)
            RenegadeStudioChrome::Update(canvas, dt);
        if (!menuWasOpen && !HasOpenMenuPopup())
            UpdateCreatorAssetControls(canvas, dt);
        if (moving || filtering)
            creatorAssetControlConsumed_ = true;
    }

    void CreatorAssetStudioChrome::Render(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        RenegadeStudioChrome::Render(canvas, cmd);
        RenderCreatorAssetControls(canvas, cmd);
    }

    void CreatorAssetStudioChrome::CreateCreatorAssetControls()
    {
        creatorAssetSearch_.Create("Creator Asset Search");
        creatorAssetSearch_.SetDescription("SEARCH  ");
        creatorAssetSearch_.SetValue("");
        creatorAssetSearch_.SetPlaceholder("NAME / TAG / STATE / ID...");
        creatorAssetSearch_.SetTooltip(
            "Search registered asset name, path, stable ID, source format, importer, state and creator tags.");
        creatorAssetSearch_.SetCancelInputEnabled(false);
        creatorAssetSearch_.OnInput([this](const wi::gui::EventArgs&)
        {
            creatorAssetRefreshPending_ = true;
        });
        creatorAssetSearch_.OnInputAccepted([this](const wi::gui::EventArgs&)
        {
            creatorAssetRefreshPending_ = true;
        });

        creatorAssetTags_.Create("Creator Asset Tags");
        creatorAssetTags_.SetDescription("TAGS  ");
        creatorAssetTags_.SetValue("");
        creatorAssetTags_.SetPlaceholder("hero, gameplay, environment...");
        creatorAssetTags_.SetTooltip(
            "Comma-separated creator-owned tags for the selected registered asset.");
        creatorAssetTags_.SetCancelInputEnabled(false);

        creatorAssetStateCombo_.Create("Creator Asset State Filter");
        creatorAssetStateCombo_.AddItem("ALL", 0);
        creatorAssetStateCombo_.AddItem("CURRENT", 1);
        creatorAssetStateCombo_.AddItem("STALE", 2);
        creatorAssetStateCombo_.AddItem("MISSING", 3);
        creatorAssetStateCombo_.AddItem("MOVED", 4);
        creatorAssetStateCombo_.AddItem("UNREG", 5);
        creatorAssetStateCombo_.SetSelectedWithoutCallback(0);
        creatorAssetStateCombo_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            creatorAssetStateFilter_ = static_cast<int>(args.userdata);
            creatorAssetRefreshPending_ = true;
        });

        creatorAssetFormatCombo_.Create("Creator Asset Format Filter");
        creatorAssetFormatCombo_.AddItem("FORMAT", 0);
        creatorAssetFormatCombo_.AddItem("Textures", 12);
        creatorAssetFormatCombo_.AddItem("Models", 13);
        creatorAssetFormatCombo_.AddItem("FBX", 1);
        creatorAssetFormatCombo_.AddItem("GLTF", 2);
        creatorAssetFormatCombo_.AddItem("GLB", 3);
        creatorAssetFormatCombo_.AddItem("PREFABS", 11);
        creatorAssetFormatCombo_.AddItem("PNG", 4);
        creatorAssetFormatCombo_.AddItem("JPG", 5);
        creatorAssetFormatCombo_.AddItem("JPEG", 6);
        creatorAssetFormatCombo_.AddItem("DDS", 7);
        creatorAssetFormatCombo_.AddItem("TGA", 8);
        creatorAssetFormatCombo_.AddItem("BMP", 9);
        creatorAssetFormatCombo_.AddItem("HDR", 10);
        creatorAssetFormatCombo_.SetSelectedWithoutCallback(0);
        creatorAssetFormatCombo_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            creatorAssetFormatFilter_ = static_cast<int>(args.userdata);
            creatorAssetRefreshPending_ = true;
        });

        creatorAssetRigCombo_.Create("Creator Asset Rig Filter");
        creatorAssetRigCombo_.AddItem("RIG", 0);
        creatorAssetRigCombo_.AddItem("SKINNED", 1);
        creatorAssetRigCombo_.AddItem("ANIMATED", 2);
        creatorAssetRigCombo_.AddItem("STATIC", 3);
        creatorAssetRigCombo_.SetSelectedWithoutCallback(0);
        creatorAssetRigCombo_.OnSelect([this](const wi::gui::EventArgs& args)
        {
            creatorAssetRigFilter_ = static_cast<int>(args.userdata);
            creatorAssetRefreshPending_ = true;
        });

        creatorAssetPlaceButton_.Create("Creator Asset Action");
        creatorAssetPlaceButton_.SetText("PLACE");
        creatorAssetPlaceButton_.SetTooltip(
            "Place the selected registered model .rasset without reconverting its source.");
        creatorAssetPlaceButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (!PickingTexture()) { PlaceSelectedCreatorAsset(); return; }
            const auto selected = std::find_if(creatorAssetCatalogue_.entries.begin(),
                creatorAssetCatalogue_.entries.end(), [this](const auto& entry)
                { return entry.projectRelativePath == creatorSelectedAssetPath_; });
            if (selected != creatorAssetCatalogue_.entries.end() && IsBrowserTexture(*selected) &&
                materialTextureAction && materialTextureAction(&*selected, -1, -1))
                CloseTextureBrowser();
        });

        creatorAssetSaveTagsButton_.Create("Creator Save Asset Tags");
        creatorAssetSaveTagsButton_.SetText("SAVE TAGS");
        creatorAssetSaveTagsButton_.SetTooltip(
            "Persist creator-owned tags without changing system-derived metadata.");
        creatorAssetSaveTagsButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (!PickingTexture()) { SaveSelectedCreatorTags(); return; }
            if (materialTextureAction && materialTextureAction(nullptr, -1, -1))
                CloseTextureBrowser();
        });

        creatorAssetMoveButton_.Create("Move model to folder");creatorAssetMoveButton_.SetText("MOVE");
        creatorAssetMoveButton_.OnClick([this](const wi::gui::EventArgs&)
        {
            if (PickingTexture()) CloseTextureBrowser();
            else OpenCreatorMovePanel();
        });
        creatorMovePanel_.Create("Move model to Content folder");creatorMovePanel_.SetSize({560,240});
        creatorMoveFolderChoices_.Create("Existing folders");creatorMoveFolderChoices_.SetText("Folder: ");
        creatorMoveFolderChoices_.SetPos({110,40});creatorMoveFolderChoices_.SetSize({420,26});
        creatorMoveFolderChoices_.OnSelect([this](const wi::gui::EventArgs& a){creatorMoveFolder_.SetValue(creatorMoveFolderChoices_.GetItemText(a.iValue));});
        creatorMovePanel_.AddWidget(&creatorMoveFolderChoices_);
        creatorMoveFolder_.Create("Move destination");creatorMoveFolder_.SetDescription("Move to: ");
        creatorMoveFolder_.SetCancelInputEnabled(false);creatorMoveFolder_.SetPos({110,80});creatorMoveFolder_.SetSize({420,26});
        creatorMoveFolder_.SetTooltip("Choose an existing folder or type a new Content folder. Source files and asset identity are preserved.");
        creatorMovePanel_.AddWidget(&creatorMoveFolder_);
        creatorMoveApply_.Create("Move selected model");creatorMoveApply_.SetText("MOVE ASSET");
        creatorMoveApply_.SetPos({110,140});creatorMoveApply_.SetSize({180,30});
        creatorMoveApply_.OnClick([this](const wi::gui::EventArgs&){
            const auto folder=InputValue(creatorMoveFolder_);
            const auto projectId=creatorMoveProjectId_,assetId=creatorMoveAssetId_;
            wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,[this,folder,projectId,assetId](uint64_t){
                auto* session=bridge::StudioSession::Current();
                if(!session || !session->Projects().HasProject() || session->Projects().CurrentProject().projectId!=projectId)return;
                std::string path,error;
                if(!creatorAssetWorkflow_.MoveModelAsset(session->Projects().CurrentProject().rootPath,projectId,assetId,folder,path,error)) {
                    SetStatusText("MOVE // "+error);return;
                }
                creatorMovePanel_.SetVisible(false);creatorSelectedAssetPath_=path;
                creatorCurrentPath_=std::filesystem::u8path(path).parent_path().generic_u8string();
                const auto snapshot=bridge::AssetBrowserService().Scan(session->Projects().CurrentProject().rootPath,creatorCurrentPath_);
                if(snapshot.succeeded) {
                    creatorFilesystemFolders_.clear();
                    for(const auto& folder:snapshot.folders) {
                        AssetFolderRow row;row.name=folder.name;row.relativePath=folder.projectRelativePath;
                        row.depth=int(folder.depth);row.selected=folder.selected;creatorFilesystemFolders_.push_back(std::move(row));
                    }
                }
                creatorAssetCatalogueDirty_=creatorAssetRefreshPending_=true;RefreshCreatorAssetBrowser();
                SetStatusText("MOVED // "+path);
            });
        });creatorMovePanel_.AddWidget(&creatorMoveApply_);
        creatorMoveCancel_.Create("Cancel move");creatorMoveCancel_.SetText("CANCEL");
        creatorMoveCancel_.SetPos({310,140});creatorMoveCancel_.SetSize({180,30});
        creatorMoveCancel_.OnClick([this](const wi::gui::EventArgs&){creatorMovePanel_.SetVisible(false);});
        creatorMovePanel_.AddWidget(&creatorMoveCancel_);creatorMovePanel_.SetVisible(false);

        for (wi::gui::Widget* widget : {
            static_cast<wi::gui::Widget*>(&creatorAssetSearch_),
            static_cast<wi::gui::Widget*>(&creatorAssetTags_),
            static_cast<wi::gui::Widget*>(&creatorAssetStateCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetFormatCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetRigCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetPlaceButton_),
            static_cast<wi::gui::Widget*>(&creatorAssetSaveTagsButton_),
            static_cast<wi::gui::Widget*>(&creatorAssetMoveButton_)})
        {
            widget->SetVisible(false);
            widget->SetShadowRadius(0.0f);
        }
        LayoutCreatorAssetControls();
    }

    void CreatorAssetStudioChrome::LayoutCreatorAssetControls()
    {
        // Preserve the base browser's 22px folder-tree toggle at the start of
        // the toolbar; creator filters begin after it and never share its hit
        // target.
        const float left = HierarchyWidth() + 45.0f;
        const float right = creatorLayoutWidth_ - InspectorWidth() - 48.0f;
        const float available = std::max(0.0f, right - left);
        const float drawerTop = creatorLayoutHeight_ - BottomTabsHeight -
            StatusBarHeight - DrawerHeight();

        constexpr float gap = 4.0f;
        constexpr float stateWidth = 70.0f;
        constexpr float formatWidth = 110.0f;
        constexpr float rigWidth = 70.0f;
        constexpr float placeWidth = 80.0f;
        constexpr float saveWidth = 70.0f;

        // Keep the creator actions in the drawer header, away from the legacy
        // breadcrumb / LOCAL CONTENT toolbar. The previous single-row layout
        // put these controls underneath that toolbar at common 16:9 sizes,
        // leaving the backend workflow effectively unreachable to creators.
        const float actionY = drawerTop + 8.0f;
        float actionX = right -
            (placeWidth + saveWidth + 65 + gap * 2);
        const auto placeAction = [&actionX, actionY, gap](
            wi::gui::Widget& widget, const float width)
        {
            widget.SetPos(XMFLOAT2(actionX, actionY));
            widget.SetSize(XMFLOAT2(width, 25.0f));
            actionX += width + gap;
        };
        placeAction(creatorAssetPlaceButton_, placeWidth);
        placeAction(creatorAssetSaveTagsButton_, saveWidth);
        placeAction(creatorAssetMoveButton_, 65);

        const float filterY = drawerTop + 45.0f;
        const float fixed = stateWidth + formatWidth + rigWidth + gap * 4.0f;
        const float flexible = std::max(80.0f, available - fixed);
        const float searchWidth = flexible * 0.5f;
        const float tagsWidth = flexible - searchWidth;

        float x = left;
        const auto placeFilter = [&x, filterY, gap](
            wi::gui::Widget& widget, const float width)
        {
            widget.SetPos(XMFLOAT2(x, filterY));
            widget.SetSize(XMFLOAT2(width, 25.0f));
            x += width + gap;
        };
        placeFilter(creatorAssetStateCombo_, stateWidth);
        placeFilter(creatorAssetFormatCombo_, formatWidth);
        placeFilter(creatorAssetRigCombo_, rigWidth);
        placeFilter(creatorAssetSearch_, searchWidth);
        placeFilter(creatorAssetTags_, tagsWidth);
    }

    bridge::AssetCatalogueQuery CreatorAssetStudioChrome::CreatorAssetQuery() const
    {
        bridge::AssetCatalogueQuery query;
        query.text = InputValue(creatorAssetSearch_);
        if (PickingTexture()) return query;
        switch (creatorAssetStateFilter_)
        {
        case 1: query.state = bridge::AssetCatalogueState::Current; break;
        case 2: query.state = bridge::AssetCatalogueState::Stale; break;
        case 3: query.state = bridge::AssetCatalogueState::Missing; break;
        case 4: query.state = bridge::AssetCatalogueState::Moved; break;
        case 5: query.state = bridge::AssetCatalogueState::Unregistered; break;
        default: break;
        }
        switch (creatorAssetFormatFilter_)
        {
        case 1: query.sourceFormat = "fbx"; break;
        case 2: query.sourceFormat = "gltf"; break;
        case 3: query.sourceFormat = "glb"; break;
        case 11: query.sourceFormat = "scene-assembly"; break;
        case 4: query.sourceFormat = "png"; break;
        case 5: query.sourceFormat = "jpg"; break;
        case 6: query.sourceFormat = "jpeg"; break;
        case 7: query.sourceFormat = "dds"; break;
        case 8: query.sourceFormat = "tga"; break;
        case 9: query.sourceFormat = "bmp"; break;
        case 10: query.sourceFormat = "hdr"; break;
        default: break;
        }
        switch (creatorAssetRigFilter_)
        {
        case 1: query.skinned = true; break;
        case 2: query.animated = true; break;
        case 3: query.staticModelsOnly = true; break;
        default: break;
        }
        return query;
    }

    std::vector<std::string> CreatorAssetStudioChrome::CreatorTagInput() const
    {
        std::vector<std::string> tags;
        std::stringstream stream(InputValue(creatorAssetTags_));
        std::string tag;
        while (std::getline(stream, tag, ','))
        {
            tag = Trim(std::move(tag));
            if (!tag.empty())
                tags.push_back(std::move(tag));
        }
        return tags;
    }

    void CreatorAssetStudioChrome::UpdateCreatorAssetControls(
        const wi::Canvas& canvas,
        const float dt)
    {
        creatorAssetControlConsumed_ = false;
        const bool visible = ActiveBottomTab() == 0;
        for (wi::gui::Widget* widget : {
            static_cast<wi::gui::Widget*>(&creatorAssetSearch_),
            static_cast<wi::gui::Widget*>(&creatorAssetTags_),
            static_cast<wi::gui::Widget*>(&creatorAssetStateCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetFormatCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetRigCombo_),
            static_cast<wi::gui::Widget*>(&creatorAssetPlaceButton_),
            static_cast<wi::gui::Widget*>(&creatorAssetSaveTagsButton_),
            static_cast<wi::gui::Widget*>(&creatorAssetMoveButton_)})
        {
            widget->SetVisible(visible);
        }
        if (!visible)
        {
            if (PickingTexture()) CloseTextureBrowser();
            return;
        }

        LayoutCreatorAssetControls();
        if (PickingTexture())
        {
            creatorAssetTags_.SetVisible(false);
            creatorAssetStateCombo_.SetVisible(false);
            creatorAssetFormatCombo_.SetVisible(false);
            creatorAssetRigCombo_.SetVisible(false);
            creatorAssetSearch_.SetPos({HierarchyWidth() + 16.f,
                creatorLayoutHeight_ - BottomTabsHeight - StatusBarHeight - DrawerHeight() + 45.f});
            creatorAssetSearch_.SetSize({std::max(100.f,
                creatorLayoutWidth_ - InspectorWidth() - HierarchyWidth() - 32.f), 25.f});
        }
        creatorAssetSearch_.Update(canvas, dt);
        creatorAssetTags_.Update(canvas, dt);
        creatorAssetStateCombo_.Update(canvas, dt);
        creatorAssetFormatCombo_.Update(canvas, dt);
        creatorAssetRigCombo_.Update(canvas, dt);

        const auto selected = std::find_if(
            creatorAssetCatalogue_.entries.begin(), creatorAssetCatalogue_.entries.end(),
            [this](const bridge::AssetCatalogueEntry& entry)
            {
                return entry.projectRelativePath == creatorSelectedAssetPath_;
            });
        const bool registered = selected != creatorAssetCatalogue_.entries.end() &&
            selected->registered && bridge::IsValidStableId(selected->assetId);
        const bool modelProduct = registered &&
            (bridge::CanPlaceCreatorModelAsset(*selected) ||
             (selected->type == bridge::AssetType::Player && selected->state == bridge::AssetCatalogueState::Current && selected->productAvailable));
        const bool textureProduct = registered && selected->importedProduct &&
            selected->productAvailable &&
            selected->dependencyClass == bridge::DependencyClass::Texture;

        bool textureAssignable = false;
        if (!PickingTexture() && textureProduct && selected->state == bridge::AssetCatalogueState::Current)
        {
            auto* session = bridge::StudioSession::Current();
            if (session != nullptr && session->Selection().HasSelection())
            {
                textureAssignable = bridge::ResolveEditableMaterialEntity(
                    session->Scenes().GetScene(),
                    session->Selection().SelectedEntity()) != wi::ecs::INVALID_ENTITY;
            }
        }
        if (PickingTexture())
        {
            creatorAssetPlaceButton_.SetText("Apply");
            creatorAssetPlaceButton_.SetAccentOutlineStyle(true);
            creatorAssetPlaceButton_.SetTooltip("Assign the selected texture to this map.");
        }
        else if (installedSelection_.rfind("Stock/Resources/",0)==0)
        {
            creatorAssetPlaceButton_.SetText("USE");
            creatorAssetPlaceButton_.SetTooltip("Use the selected stock resource in this project.");
        }
        else if (textureProduct)
        {
            creatorAssetPlaceButton_.SetText("ASSIGN BASE");
            creatorAssetPlaceButton_.SetTooltip(
                "Assign the selected governed texture to the base-colour slot of the selected object's one editable material.");
        }
        else
        {
            creatorAssetPlaceButton_.SetText("PLACE");
            creatorAssetPlaceButton_.SetTooltip(
                "Place the selected registered model .rasset without reconverting its source.");
        }
        if (PickingTexture())
            creatorAssetPlaceButton_.SetEnabled(selected != creatorAssetCatalogue_.entries.end() &&
                IsBrowserTexture(*selected) && !creatorAssetRefreshPending_);
        else
            creatorAssetPlaceButton_.SetEnabled(!installedSelection_.empty() || modelProduct || textureAssignable);
        creatorAssetSaveTagsButton_.SetEnabled(PickingTexture() || registered);
        creatorAssetMoveButton_.SetEnabled(PickingTexture() || (modelProduct && selected->type != bridge::AssetType::Player));
        creatorAssetMoveButton_.Update(canvas,dt);
        creatorMovePanel_.Update(canvas,dt);

        creatorAssetPlaceButton_.Update(canvas, dt);
        creatorAssetSaveTagsButton_.Update(canvas, dt);

        const std::string search = InputValue(creatorAssetSearch_);
        if (search != creatorAssetLastSearch_)
        {
            creatorAssetLastSearch_ = search;
            creatorAssetRefreshPending_ = true;
        }

        const auto engaged = [](const wi::gui::Widget& widget)
        {
            return widget.GetState() != wi::gui::IDLE;
        };
        creatorAssetControlConsumed_ =
            engaged(creatorAssetSearch_) || engaged(creatorAssetTags_) ||
            engaged(creatorAssetStateCombo_) || engaged(creatorAssetFormatCombo_) ||
            engaged(creatorAssetRigCombo_) ||
            engaged(creatorAssetSaveTagsButton_) || engaged(creatorAssetMoveButton_) || creatorMovePanel_.IsVisible();

        if (creatorAssetRefreshPending_)
            RefreshCreatorAssetBrowser();
    }

    void CreatorAssetStudioChrome::RenderCreatorAssetControls(
        const wi::Canvas& canvas,
        const wi::graphics::CommandList cmd) const
    {
        if (ActiveBottomTab() != 0)
            return;
        // The creator filters own the browser toolbar row. Cover the base
        // chrome's placeholder breadcrumb/search treatment first so two
        // independent toolbars can never render on top of each other.
        const float left = HierarchyWidth() + 38.0f;
        const float right = creatorLayoutWidth_ - InspectorWidth();
        const float drawerTop = creatorLayoutHeight_ - BottomTabsHeight -
            StatusBarHeight - DrawerHeight();
        DrawSolidRect(
            left,
            drawerTop + 42.0f,
            std::max(0.0f, right - left),
            34.0f,
            wi::Color(5, 10, 13, 255),
            cmd);
        // TextInputField leaves a narrow scissor bound. These controls are
        // rendered manually, so restore the canvas clip before each sibling.
        const wi::graphics::Rect clip = {0, 0,
            int(canvas.GetPhysicalWidth()), int(canvas.GetPhysicalHeight())};
        const auto render = [&](const wi::gui::Widget& widget) {
            wi::graphics::GetDevice()->BindScissorRects(1, &clip, cmd);
            widget.Render(canvas, cmd);
        };
        render(creatorAssetSearch_);
        render(creatorAssetTags_);
        render(creatorAssetStateCombo_);
        render(creatorAssetFormatCombo_);
        render(creatorAssetRigCombo_);
        render(creatorAssetPlaceButton_);
        render(creatorAssetSaveTagsButton_);
        render(creatorAssetMoveButton_);
        render(creatorMovePanel_);
    }

    void CreatorAssetStudioChrome::RefreshCreatorAssetBrowser()
    {
        const auto browserStarted = std::chrono::steady_clock::now();
        creatorAssetRefreshPending_ = false;
        auto* session = bridge::StudioSession::Current();
        if (session == nullptr || !session->Projects().HasProject())
        {
            creatorAssetCatalogue_ = {};
            creatorSelectedAssetId_.clear();
            SetStatusText("ASSET BROWSER // OPEN A PROJECT");
            return;
        }

        const auto& project = session->Projects().CurrentProject();
        std::string catalogueWarning;
        if (creatorCatalogueProjectId_ != project.projectId ||
            creatorAssetCatalogueDirty_)
        {
            bridge::AssetCatalogue catalogue;
            std::string error;
            if (!creatorAssetWorkflow_.BuildCatalogueSnapshot(
                    project.rootPath, project.projectId, catalogue, error))
            {
                creatorAssetCatalogueDirty_ = true;
                SetStatusText("ASSET BROWSER // REFRESH FAILED // " + error);
                return;
            }
            wi::backlog::post("[IMPORT-PERF] browser catalogue ms=" + std::to_string(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - browserStarted).count()));
            const auto enrichStarted = std::chrono::steady_clock::now();
            bridge::CreatorTextureWorkflowService textureWorkflow;
            std::string textureWarning;
            (void)textureWorkflow.EnrichTextureCatalogue(
                project.rootPath, project.projectId, catalogue, textureWarning);
            wi::backlog::post("[IMPORT-PERF] browser texture enrich ms=" + std::to_string(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - enrichStarted).count()));
            creatorAssetCatalogue_ = std::move(catalogue);
            creatorCatalogueProjectId_ = project.projectId;
            creatorAssetCatalogueDirty_ = false;
            catalogueWarning = std::move(textureWarning);
        }

        const auto query = CreatorAssetQuery();
        auto matches = bridge::QueryAssetCatalogue(creatorAssetCatalogue_, query);
        const bool images=PickingTexture() || creatorAssetFormatFilter_==12;
        const bool models=!images && creatorAssetFormatFilter_==13;
        if (images)
            matches.erase(std::remove_if(matches.begin(), matches.end(),
                [](const auto& entry) { return !IsBrowserTexture(entry); }), matches.end());
        if (models)
            matches.erase(std::remove_if(matches.begin(),matches.end(),[](const auto& entry)
            {
                const auto fmt=UpperAscii(entry.sourceFormat);
                return !entry.model.known && fmt!="FBX" && fmt!="GLB" && fmt!="GLTF";
            }),matches.end());
        const bool globalSearch = images || models || !query.text.empty();
        std::vector<AssetCard> cards;
        creatorVisibleAssetPaths_.clear();
        creatorVisibleThumbnailPaths_.clear();
        if (!globalSearch && installedFolder_.empty())
        {
            for (const auto& existing : creatorFilesystemAssets_)
            {
                if (existing.directory)
                {
                    cards.push_back(existing);
                    creatorVisibleAssetPaths_.push_back(existing.relativePath);
                }
            }
        }
        std::unordered_map<bridge::StableId, std::string> textureSources;
        if (images || std::any_of(matches.begin(),matches.end(),[](const auto& e)
            {return e.registered && IsBrowserTexture(e);}))
        {
            bridge::AssetRegistry registry;
            std::string error;
            if (bridge::ReadAssetRegistry(project.rootPath, project.projectId, registry, error))
            {
                for (const auto& record : registry.records)
                    if (record.projectRelativePath.rfind("SourceAssets/", 0) == 0)
                        textureSources.emplace(record.assetId, record.projectRelativePath);
            }
        }
        for (const auto& entry : matches)
        {
            if (!globalSearch && !installedFolder_.empty()) continue;
            if (!globalSearch && ParentPath(entry.projectRelativePath) !=
                    fs::u8path(creatorCurrentPath_).lexically_normal().generic_u8string())
                continue;
            AssetCard card;
            const bool scenePrefab=bridge::CanPlaceCreatorScenePrefabAsset(entry);
            card.name = scenePrefab?fs::u8path(entry.name).stem().generic_u8string():entry.name;
            card.relativePath = entry.projectRelativePath;
            card.typeLabel = scenePrefab?"PREFAB":entry.type == bridge::AssetType::Player ? "PLAYER PREFAB" : UpperAscii(bridge::AssetCatalogueStateLabel(entry.state));
            fs::path thumbnailPath =
                fs::u8path(project.rootPath) /
                fs::u8path(entry.projectRelativePath);
            thumbnailPath.replace_extension(".thumbnail.png");
            if (PickingTexture() || (IsBrowserTexture(entry) && !fs::exists(thumbnailPath)))
            {
                std::string source;
                if (!entry.registered) source = entry.projectRelativePath;
                else if (auto found = textureSources.find(entry.sourceAssetId); found != textureSources.end())
                    source = found->second;
                if (!source.empty())
                    card.previewSource = (fs::u8path(project.rootPath) / fs::u8path(source)).generic_u8string();
            }
            else if (fs::exists(thumbnailPath))
            {
                card.thumbnail = wi::resourcemanager::Load(
                    thumbnailPath.generic_u8string());
                if (card.thumbnail.IsValid())
                    creatorVisibleThumbnailPaths_.insert(
                        fs::u8path(card.relativePath)
                            .lexically_normal().generic_u8string());
            }
            if (!scenePrefab && !entry.sourceFormat.empty())
                card.typeLabel += " / " + UpperAscii(entry.sourceFormat);
            if (entry.dependencyClass == bridge::DependencyClass::Texture)
                card.typeLabel += " / TEXTURE";
            if (entry.model.known && entry.model.skinned)
                card.typeLabel += " / SKIN";
            if (entry.model.known && entry.model.animated)
                card.typeLabel += " / ANIM";
            if (PickingTexture()) card.typeLabel = entry.registered ? "TEXTURE" : "IMAGE  /  IMPORT";
            creatorVisibleAssetPaths_.push_back(card.relativePath);
            cards.push_back(std::move(card));
        }
        auto folders = creatorFilesystemFolders_;
        if (!installedFolder_.empty())
            for (auto& folder : folders) folder.selected = false;
        std::vector<AssetFolderRow> stockRows;
        for (auto folder : installedFolders_)
        {
            const auto parent = ParentPath(folder.relativePath);
            if (folder.relativePath != "Stock" && (installedFolder_.empty() ||
                (parent != installedFolder_ && installedFolder_.rfind(parent+"/",0)!=0))) continue;
            folder.selected = folder.relativePath == installedFolder_;
            stockRows.push_back(folder);
            const bool top = folder.relativePath == "Stock" && installedFolder_.empty() && creatorCurrentPath_ == "Content";
            if (!globalSearch && (top || (!installedFolder_.empty() && ParentPath(folder.relativePath) == installedFolder_)))
            {
                AssetCard card;
                card.name = folder.name; card.relativePath = folder.relativePath; card.directory = true;
                cards.insert(cards.begin(), card);
                creatorVisibleAssetPaths_.insert(creatorVisibleAssetPaths_.begin(), card.relativePath);
            }
        }
        folders.insert(folders.begin(), stockRows.begin(), stockRows.end());
        const auto needle = UpperAscii(query.text);
        for (const auto& card : installedAssets_)
        {
            if (PickingTexture()) break;
            if (globalSearch ? UpperAscii(card.relativePath).find(needle) == std::string::npos :
                ParentPath(card.relativePath) != installedFolder_) continue;
            if (creatorAssetStateFilter_>1 || creatorAssetRigFilter_) continue;
            if (images || (models && card.typeLabel!="MODEL" && card.typeLabel!="FBX" &&
                card.typeLabel!="GLB" && card.typeLabel!="GLTF")) continue;
            if (!models && creatorAssetFormatFilter_ && UpperAscii(query.sourceFormat) != card.typeLabel &&
                !(query.sourceFormat=="glb" && card.typeLabel=="MODEL")) continue;
            cards.push_back(card);
            creatorVisibleAssetPaths_.push_back(card.relativePath);
        }
        if (!installedSelection_.empty() && std::find(creatorVisibleAssetPaths_.begin(), creatorVisibleAssetPaths_.end(),
            installedSelection_) == creatorVisibleAssetPaths_.end()) installedSelection_.clear();
        if (PickingTexture()) folders.clear();
        RenegadeStudioChrome::SetAssetBrowserData(folders, std::move(cards),
            installedFolder_.empty() ? creatorCurrentPath_ : installedFolder_);
        wi::backlog::post("[IMPORT-PERF] browser cards and thumbnails ms=" + std::to_string(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - browserStarted).count()));

        // Warm the first visible page worth of placeable model products before
        // the user begins a drag. Imported assets are already primed directly
        // from their in-memory handoff; this closes the cold-start/restart gap
        // for existing browser assets without doing any work in the pointer loop.
        constexpr std::size_t CreatorPlacementWarmLimit = 12;
        std::size_t warmedPlacements = 0;
        const std::string normalizedCurrentPath =
            fs::u8path(creatorCurrentPath_).lexically_normal().generic_u8string();
        for (const auto& entry : matches)
        {
            if (!installedFolder_.empty() || warmedPlacements >= CreatorPlacementWarmLimit)
                break;
            if (!globalSearch &&
                ParentPath(entry.projectRelativePath) != normalizedCurrentPath)
            {
                continue;
            }
            if (!bridge::CanPlaceCreatorModelAsset(entry))
                continue;
            detail::WarmCreatorAssetDragPreparation(
                entry.assetId, entry.projectRelativePath);
            ++warmedPlacements;
        }

        const auto selected = std::find_if(
            creatorAssetCatalogue_.entries.begin(), creatorAssetCatalogue_.entries.end(),
            [this](const bridge::AssetCatalogueEntry& entry)
            {
                return entry.projectRelativePath == creatorSelectedAssetPath_;
            });
        const bool selectedVisible = selected != creatorAssetCatalogue_.entries.end() &&
            std::find(
                creatorVisibleAssetPaths_.begin(),
                creatorVisibleAssetPaths_.end(),
                selected->projectRelativePath) != creatorVisibleAssetPaths_.end();
        if (!selectedVisible)
        {
            creatorSelectedAssetId_.clear();
            creatorSelectedAssetPath_.clear();
            creatorAssetTags_.SetValue("");
        }
        else
        {
            creatorSelectedAssetId_ = selected->assetId;
            SetAssetBrowserSelectedPath(selected->projectRelativePath);
        }

        if (!catalogueWarning.empty())
        {
            SetStatusText("ASSET BROWSER // TEXTURE METADATA WARNING // " +
                catalogueWarning);
        }
        else
        {
            if (PickingTexture())
            {
                SetStatusText(std::to_string(matches.size()) +
                    " textures. Select and Apply, drag to a map, or import an image.");
                return;
            }
            SetStatusText("ASSET BROWSER // " + std::to_string(matches.size()) +
                " CATALOGUE MATCHES // " +
                (globalSearch ? std::string("ALL CONTENT") : creatorCurrentPath_));
        }
    }

    bool CreatorAssetStudioChrome::SelectCreatorAsset(const std::string& relativePath)
    {
        const auto found = std::find_if(
            creatorAssetCatalogue_.entries.begin(), creatorAssetCatalogue_.entries.end(),
            [&relativePath](const bridge::AssetCatalogueEntry& entry)
            {
                return entry.projectRelativePath == relativePath;
            });
        if (found == creatorAssetCatalogue_.entries.end())
            return false;

        creatorSelectedAssetPath_ = found->projectRelativePath;
        creatorSelectedAssetId_ = found->assetId;
        creatorAssetTags_.SetValue(JoinTags(found->creatorTags));

        std::ostringstream status;
        status << "ASSET // " << found->name << " // "
               << UpperAscii(bridge::AssetCatalogueStateLabel(found->state));
        if (!found->sourceFormat.empty())
            status << " // " << UpperAscii(found->sourceFormat);
        if (found->dependencyClass == bridge::DependencyClass::Texture)
            status << " // GOVERNED TEXTURE";
        if (found->model.known)
        {
            status << " // MESH " << found->model.meshCount
                   << " MAT " << found->model.materialCount
                   << " BONE " << found->model.boneCount
                   << " ANIM " << found->model.animationClipCount;
            if (found->model.skinned) status << " // SKINNED";
            if (found->model.animated) status << " // ANIMATED";
        }
        if (!found->creatorTags.empty())
            status << " // TAGS " << JoinTags(found->creatorTags);
        SetStatusText(status.str());
        if (bridge::CanPlaceCreatorModelAsset(*found))
        {
            detail::RequestCreatorAssetDragPreparation(
                found->assetId,
                found->projectRelativePath);
        }
        return true;
    }



    void CreatorAssetStudioChrome::OpenCreatorMovePanel()
    {
        auto* session=bridge::StudioSession::Current();
        if(!session || !session->Projects().HasProject() || creatorSelectedAssetId_.empty())return;
        creatorMoveProjectId_=session->Projects().CurrentProject().projectId;creatorMoveAssetId_=creatorSelectedAssetId_;
        creatorMoveFolderChoices_.ClearItems();
        for(const auto& f:creatorFilesystemFolders_)creatorMoveFolderChoices_.AddItem(f.relativePath);
        creatorMoveFolder_.SetValue(std::filesystem::u8path(creatorSelectedAssetPath_).parent_path().generic_u8string());
        for(size_t i=0;i<creatorMoveFolderChoices_.GetItemCount();++i)
            if(creatorMoveFolderChoices_.GetItemText(int(i))==InputValue(creatorMoveFolder_))creatorMoveFolderChoices_.SetSelected(int(i));
        creatorMovePanel_.SetPos({std::max(10.0f,(creatorLayoutWidth_-560)*0.5f),std::max(90.0f,(creatorLayoutHeight_-240)*0.5f)});
        creatorMovePanel_.SetVisible(true);
    }

    void CreatorAssetStudioChrome::PlaceSelectedCreatorAsset()
    {
        if (!installedSelection_.empty() && onInstalledAssetUse)
        {
            onInstalledAssetUse(installedSelection_, false, 0, 0);
            return;
        }
        auto* session = bridge::StudioSession::Current();
        if (session == nullptr || !session->Projects().HasProject() ||
            !bridge::IsValidStableId(creatorSelectedAssetId_))
            return;

        const auto selected = std::find_if(
            creatorAssetCatalogue_.entries.begin(), creatorAssetCatalogue_.entries.end(),
            [this](const bridge::AssetCatalogueEntry& entry)
            {
                return entry.assetId == creatorSelectedAssetId_;
            });
        if (selected != creatorAssetCatalogue_.entries.end() &&
            selected->dependencyClass == bridge::DependencyClass::Texture)
        {
            if (selected->state != bridge::AssetCatalogueState::Current ||
                !selected->productAvailable)
            {
                SetStatusText("ASSIGN BASE // TEXTURE IS NOT CURRENT");
                return;
            }
            if (!session->Selection().HasSelection())
            {
                SetStatusText("ASSIGN BASE // SELECT AN OBJECT WITH ONE EDITABLE MATERIAL");
                return;
            }
            const wi::ecs::Entity materialEntity =
                bridge::ResolveEditableMaterialEntity(
                    session->Scenes().GetScene(),
                    session->Selection().SelectedEntity());
            if (materialEntity == wi::ecs::INVALID_ENTITY)
            {
                SetStatusText("ASSIGN BASE // MATERIAL TARGET IS MISSING OR AMBIGUOUS");
                return;
            }

            const auto* material = session->Scenes().GetScene().materials.GetComponent(
                materialEntity);
            const auto* metadata = session->Scenes().GetScene().metadatas.GetComponent(
                materialEntity);
            if (material != nullptr && metadata != nullptr &&
                metadata->string_values.has(
                    bridge::MaterialBaseColorTextureAssetIdMetadataKey) &&
                metadata->string_values.get(
                    bridge::MaterialBaseColorTextureAssetIdMetadataKey) ==
                    creatorSelectedAssetId_ &&
                material->textures[
                    wi::scene::MaterialComponent::BASECOLORMAP].resource.IsValid() &&
                material->textures[
                    wi::scene::MaterialComponent::BASECOLORMAP].name.empty())
            {
                SetStatusText("ASSIGN BASE // ALREADY ASSIGNED // NO CHANGE");
                return;
            }

            const auto& project = session->Projects().CurrentProject();
            bridge::PreparedMaterialTextureAsset prepared;
            std::string error;
            if (!bridge::PrepareMaterialTextureAsset(
                    project.rootPath, project.projectId,
                    creatorSelectedAssetId_, prepared, error))
            {
                SetStatusText("ASSIGN BASE // PREPARE FAILED // " + error);
                return;
            }
            auto command =
                std::make_unique<bridge::SetMaterialBaseColorTextureAssetCommand>(
                    session->Scenes().GetScene(), materialEntity,
                    std::move(prepared));
            if (!session->Commands().Execute(std::move(command)))
            {
                SetStatusText("ASSIGN BASE // FAILED");
                return;
            }
            SetSceneDirty(session->Commands().IsDirty());
            SetStatusText("ASSIGN BASE // GOVERNED TEXTURE // STABLE ID " +
                creatorSelectedAssetId_);
            return;
        }

        if (creatorAssetPlaceRequested_)
        {
            creatorAssetPlaceRequested_(
                creatorSelectedAssetId_,
                fs::u8path(creatorSelectedAssetPath_)
                    .filename().generic_u8string());
            SetStatusText("PLACE ASSET // CLICK A SURFACE // ESC TO CANCEL");
        }
    }



    void CreatorAssetStudioChrome::SaveSelectedCreatorTags()
    {
        auto* session = bridge::StudioSession::Current();
        if (session == nullptr || !session->Projects().HasProject() ||
            !bridge::IsValidStableId(creatorSelectedAssetId_))
            return;
        const auto& project = session->Projects().CurrentProject();
        std::string error;
        if (!creatorAssetWorkflow_.SetCreatorTags(
                project.rootPath, project.projectId, creatorSelectedAssetId_,
                CreatorTagInput(), error))
        {
            SetStatusText("SAVE TAGS // FAILED // " + error);
            return;
        }
        creatorAssetCatalogueDirty_ = true;
        creatorAssetRefreshPending_ = true;
        SetStatusText("SAVE TAGS // COMMITTED");
    }

    void CreatorAssetStudioChrome::RefreshCreatorHierarchyRows()
    {
        auto* session = bridge::StudioSession::Current();
        if (session == nullptr)
            return;
        const wi::ecs::Entity selected = session->Selection().SelectedEntity();
        std::vector<HierarchyRow> rows;
        for (const auto& entity : session->Scenes().ListEntities())
        {
            HierarchyRow row;
            row.name = entity.name;
            row.depth = entity.depth;
            row.selected = entity.entity == selected;
            row.entity = static_cast<std::uint64_t>(entity.entity);
            row.logicalAsset = entity.logicalAsset;
            row.category = MapCategory(entity.category);
            rows.push_back(std::move(row));
        }
        SetHierarchyRows(std::move(rows));
    }
}
