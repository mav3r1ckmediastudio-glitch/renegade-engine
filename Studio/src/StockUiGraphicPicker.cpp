#include "StockUiGraphicPicker.h"

#include <filesystem>
#include <thread>
#ifdef _WIN32
#include <shobjidl.h>
#include <wrl/client.h>
#endif

namespace renegade::studio
{
    static void ChooseInstalledFile(const wi::helper::FileDialogParams& params,
        const char* installedFolder, const wchar_t* title, const wchar_t* pattern,
        bool startInLibrary, const std::function<void(std::string)>& selected)
    {
#ifdef _WIN32
        namespace fs = std::filesystem;
        auto root = fs::u8path(wi::helper::GetExecutablePath()).parent_path() / installedFolder;
        root.make_preferred(); // The Windows shell parses native path separators.
        std::error_code ec;
        if (fs::is_directory(root, ec))
        {
            std::thread([root, params, selected, title, pattern, startInLibrary] {
                using Microsoft::WRL::ComPtr;
                const auto init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                if (FAILED(init)) { wi::helper::FileDialog(params, selected); return; }
                struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;
                ComPtr<IFileOpenDialog> dialog;
                ComPtr<IShellItem> folder;
                if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                        IID_PPV_ARGS(dialog.GetAddressOf()))) ||
                    FAILED(SHCreateItemFromParsingName(root.c_str(), nullptr, IID_PPV_ARGS(folder.GetAddressOf()))))
                {
                    wi::helper::FileDialog(params, selected);
                    return;
                }
                dialog->AddPlace(folder.Get(), FDAP_TOP);
                if (startInLibrary) dialog->SetFolder(folder.Get());
                else dialog->SetDefaultFolder(folder.Get());
                dialog->SetTitle(title);
                const COMDLG_FILTERSPEC types[] = {{title, pattern}};
                dialog->SetFileTypes(1, types);
                if (FAILED(dialog->Show(nullptr))) return;
                ComPtr<IShellItem> result;
                PWSTR path = nullptr;
                if (SUCCEEDED(dialog->GetResult(result.GetAddressOf())) &&
                    SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)))
                {
                    const auto filename = fs::path(path).u8string();
                    CoTaskMemFree(path);
                    selected(filename);
                }
            }).detach();
            return;
        }
#endif
        wi::helper::FileDialog(params, selected);
    }

    void ChooseStockOrCustomUiGraphic(const wi::helper::FileDialogParams& params,
        const std::function<void(std::string)>& selected)
    {
        ChooseInstalledFile(params, "Content/UI/GenrePacks", L"Choose stock or custom UI artwork",
            L"*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.dds;*.hdr", false, selected);
    }

    void ChooseStockVehiclePrefab(const std::function<void(std::string)>& selected)
    {
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Place a driveable vehicle";
        params.extensions = {"rvehicle"};
        ChooseInstalledFile(params, "Content/Vehicles", L"Place a driveable vehicle",
            L"*.rvehicle", true, selected);
    }

    void ChooseStockEnvironmentModel(const std::function<void(std::string)>& selected)
    {
        wi::helper::FileDialogParams params;
        params.type = wi::helper::FileDialogParams::OPEN;
        params.description = "Place an environment model";
        params.extensions = {"rmodel"};
        ChooseInstalledFile(params, "Content/EnvironmentPacks", L"Place an environment model",
            L"*.rmodel", true, selected);
    }
}
