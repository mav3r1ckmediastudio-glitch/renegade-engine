#include "StockUiGraphicPicker.h"

#include <filesystem>
#include <thread>
#ifdef _WIN32
#include <shobjidl.h>
#include <wrl/client.h>
#endif

namespace renegade::studio
{
    void ChooseStockOrCustomUiGraphic(const wi::helper::FileDialogParams& params,
        const std::function<void(std::string)>& selected)
    {
#ifdef _WIN32
        namespace fs = std::filesystem;
        const auto root = fs::u8path(wi::helper::GetExecutablePath()).parent_path()
            / "Content" / "UI" / "GenrePacks";
        std::error_code ec;
        if (fs::is_directory(root, ec))
        {
            std::thread([root, params, selected] {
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
                dialog->SetDefaultFolder(folder.Get());
                dialog->SetTitle(L"Choose stock or custom UI artwork");
                const COMDLG_FILTERSPEC types[] = {{L"UI images", L"*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.dds;*.hdr"}};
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
}
