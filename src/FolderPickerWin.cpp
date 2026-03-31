#include "FolderPickerWin.h"

#ifdef _WIN32
#include <shobjidl.h>

std::optional<std::string> PickFolderDialog() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(hr);

    IFileDialog* dialog = nullptr;
    hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog));
    if (FAILED(hr) || !dialog) {
        if (needUninit) {
            CoUninitialize();
        }
        return std::nullopt;
    }

    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);

    std::optional<std::string> result;
    if (SUCCEEDED(dialog->Show(nullptr))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr);
                if (sizeNeeded > 1) {
                    std::string utf8;
                    utf8.resize(static_cast<size_t>(sizeNeeded - 1));
                    WideCharToMultiByte(
                        CP_UTF8, 0, path, -1, utf8.data(), sizeNeeded, nullptr, nullptr
                    );
                    result = utf8;
                }
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }

    dialog->Release();
    if (needUninit) {
        CoUninitialize();
    }
    return result;
}

#else

std::optional<std::string> PickFolderDialog() {
    return std::nullopt;
}

#endif
