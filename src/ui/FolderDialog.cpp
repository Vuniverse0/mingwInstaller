#include "FolderDialog.hpp"
#include "../platform/System.hpp"

#include <FL/Fl_Window.H>
#include <FL/platform.H>
#include <shobjidl.h>

#include <memory>
#include <system_error>

namespace {
struct Release {
    void operator()(IUnknown* object) const { object->Release(); }
};
template <class T>
using ComPtr = std::unique_ptr<T, Release>;

ComPtr<IShellItem> nearestExistingFolder(std::filesystem::path folder)
{
    std::error_code ignored;
    while (!folder.empty() && !std::filesystem::is_directory(folder, ignored) && folder.has_relative_path())
        folder = folder.parent_path();
    IShellItem* item = nullptr;
    SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item));
    return ComPtr<IShellItem>(item);
}
}

std::optional<std::string> chooseFolder(Fl_Window* owner, const std::string& folder)
{
    IFileOpenDialog* created = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&created))))
        return std::nullopt;
    const ComPtr<IFileOpenDialog> dialog(created);
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    dialog->SetTitle(L"Choose a folder for MinGW-W64");
    if (const auto start = nearestExistingFolder(pathFromUtf8(folder))) dialog->SetFolder(start.get());
    if (FAILED(dialog->Show(fl_xid(owner)))) return std::nullopt;

    IShellItem* chosen = nullptr;
    if (FAILED(dialog->GetResult(&chosen))) return std::nullopt;
    const ComPtr<IShellItem> item(chosen);
    PWSTR name = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) return std::nullopt;
    const std::string result = utf8(std::filesystem::path(name));
    CoTaskMemFree(name);
    return result;
}
