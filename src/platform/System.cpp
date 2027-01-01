#include "System.hpp"
#include "../core/Error.hpp"
#include "../core/Files.hpp"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>

namespace fs = std::filesystem;

namespace {
std::string code(DWORD error) { return " (system error " + std::to_string(error) + ")"; }

[[noreturn]] void failSystem(DWORD error, const std::string& what)
{
    ErrorCode kind = ErrorCode::WriteFailed;
    switch (error) {
    case ERROR_ACCESS_DENIED: case ERROR_WRITE_PROTECT: case ERROR_PRIVILEGE_NOT_HELD: kind = ErrorCode::AccessDenied; break;
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: kind = ErrorCode::DiskFull; break;
    case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_NAME: case ERROR_BAD_PATHNAME: case ERROR_INVALID_DRIVE:
    case ERROR_NOT_READY: case ERROR_BAD_NETPATH: case ERROR_BAD_NET_NAME: case ERROR_DIRECTORY: kind = ErrorCode::InvalidPath; break;
    default: break;
    }
    throw Error(kind, what + code(error));
}

fs::path knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR text = nullptr;
    fs::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &text))) result = text;
    CoTaskMemFree(text);
    return result;
}

bool plainAscii(const std::wstring& s)
{
    return std::all_of(s.begin(), s.end(), [](wchar_t c) { return c > 32 && c < 127; });
}

std::wstring trimmed(std::wstring s)
{
    const auto junk = [](wchar_t c) { return c == L' ' || c == L'"' || c == L'\t'; };
    while (!s.empty() && junk(s.back())) s.pop_back();
    while (!s.empty() && junk(s.front())) s.erase(s.begin());
    return s;
}

/// Removes "..", doubled separators and trailing dots the way Windows does. Has to happen before longPath(),
/// because extended-length paths are taken literally.
fs::path normalised(const fs::path& path)
{
    const DWORD size = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    std::wstring full(size, L'\0');
    full.resize(size ? GetFullPathNameW(path.c_str(), size, full.data(), nullptr) : 0);
    return full;
}

bool present(const fs::path& p) { return GetFileAttributesW(longPath(p).c_str()) != INVALID_FILE_ATTRIBUTES; }

/// COM for the current scope.
struct Com {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Com() { if (SUCCEEDED(hr)) CoUninitialize(); }
};
template <class T> struct ComPtr {
    T* p = nullptr;
    ~ComPtr() { if (p) p->Release(); }
    T* operator->() const { return p; }
};
}

fs::path pathFromUtf8(const std::string& text)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring wide(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), n);
    return fs::path(wide).make_preferred();
}

std::string utf8(const fs::path& path)
{
    const std::wstring wide = fs::path(path).make_preferred().wstring();
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string text(std::size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), text.data(), n, nullptr, nullptr);
    return text;
}

bool is64BitWindows()
{
#ifdef _WIN64
    return true;
#else
    BOOL wow = FALSE;
    return IsWow64Process(GetCurrentProcess(), &wow) && wow;
#endif
}

std::string defaultInstallDirectory()
{
    // Many build tools break on spaces and national letters, so such a user name is avoided.
    const fs::path home = knownFolder(FOLDERID_Profile);
    if (!home.empty() && plainAscii(home.wstring())) return utf8(home);
    wchar_t windows[MAX_PATH] = L"C:\\";
    GetWindowsDirectoryW(windows, MAX_PATH);
    return utf8(fs::path(windows).root_path());
}

Target inspectTarget(const std::string& directory, const Build& build)
{
    Target t;
    t.neededBytes = std::max<std::uint64_t>(build.size * 9, 800ull << 20);

    fs::path dir = trimmed(pathFromUtf8(directory).wstring());
    if (dir.empty()) return t;
    if (dir.is_absolute()) dir = normalised(dir);
    const fs::path target = dir / build.folder();
    t.path = utf8(target);
    const bool badChar = dir.relative_path().wstring().find_first_of(L"<>:\"|?*") != std::wstring::npos;
    if (!dir.is_absolute() || badChar || GetFileAttributesW(dir.root_path().c_str()) == INVALID_FILE_ATTRIBUTES) return t;
    t.valid = true;

    t.freeBytes = freeSpace(dir);
    t.exists = present(target);
    t.isMinGW = t.exists && present(target / "bin" / "gcc.exe");

    const std::wstring w = target.wstring();
    if (std::any_of(w.begin(), w.end(), [](wchar_t c) { return c > 126; }))
        t.warning = "The path contains non-Latin letters. Some build tools can't work with it.";
    else if (w.find(L' ') != std::wstring::npos)
        t.warning = "The path contains spaces. Some build tools, such as make, can't work with it.";
    else if (w.size() > 110)
        t.warning = "The path is long. The compiler may not find some of its files.";
    return t;
}

void openFolder(const std::string& path)
{
    ShellExecuteW(nullptr, L"open", pathFromUtf8(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void openTerminal(const std::string& installedPath)
{
    ShellExecuteW(nullptr, L"open", (pathFromUtf8(installedPath) / "mingw.bat").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void openUrl(const char* url)
{
    ShellExecuteW(nullptr, L"open", fs::path(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

fs::path longPath(const fs::path& path)
{
    std::wstring w = fs::path(path).make_preferred().wstring();
    if (w.rfind(L"\\\\?\\", 0) == 0) return w;
    if (w.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + w.substr(2);
    return L"\\\\?\\" + w;
}

std::uint64_t freeSpace(const fs::path& directory)
{
    for (fs::path p = directory;; p = p.parent_path()) {
        ULARGE_INTEGER available;
        if (GetDiskFreeSpaceExW(p.c_str(), &available, nullptr, nullptr)) return available.QuadPart;
        if (p == p.parent_path() || p.empty()) return 0;
    }
}

void ensureWritableDirectory(const fs::path& directory)
{
    const fs::path dir = longPath(directory);
    if (const unsigned long error = createDirectories(dir)) failSystem(error, "Can't create " + utf8(directory));

    // Permissions can only be known by trying. The installer needs to create folders with files in them.
    const fs::path probe = dir / (L".mingw-probe-" + std::to_wstring(GetCurrentProcessId()));
    if (!CreateDirectoryW(probe.c_str(), nullptr)) failSystem(GetLastError(), "Can't write to " + utf8(directory));
    const HANDLE file = CreateFileW((probe / "test").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    const DWORD error = GetLastError();
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    RemoveDirectoryW(probe.c_str());
    if (file == INVALID_HANDLE_VALUE) failSystem(error, "Can't write to " + utf8(directory));
}

void renameWithRetry(const fs::path& from, const fs::path& to, ErrorCode whenBusy)
{
    // An antivirus often holds freshly written files for a moment.
    for (int attempt = 0;; ++attempt) {
        if (MoveFileExW(longPath(from).c_str(), longPath(to).c_str(), 0)) return;
        const DWORD error = GetLastError();
        const bool busy = error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION;
        if (!busy) failSystem(error, "Can't rename " + utf8(from));
        if (attempt == 40) throw Error(whenBusy, "Can't rename " + utf8(from) + code(error));
        Sleep(250);
    }
}

static bool removeLongTree(const fs::path& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return true;
    if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), attributes & ~DWORD(FILE_ATTRIBUTE_READONLY));
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return DeleteFileW(path.c_str());

    bool clean = true;
    if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {  // a junction is removed itself, its target is left alone
        WIN32_FIND_DATAW data;
        const HANDLE find = FindFirstFileW((path / L"*").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                const std::wstring name = data.cFileName;
                if (name != L"." && name != L"..") clean &= removeLongTree(path / name);
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
    }
    return RemoveDirectoryW(path.c_str()) && clean;
}

bool removeTree(const fs::path& path) noexcept
{
    try { return removeLongTree(longPath(path)); } catch (...) { return false; }
}

void createShortcut(ShortcutPlace place, const std::string& name, const fs::path& target, const fs::path& icon)
{
    const auto check = [](HRESULT hr, const char* step) {
        if (FAILED(hr)) throw Error(ErrorCode::WriteFailed, std::string(step) + " (HRESULT " + std::to_string(hr) + ")");
    };
    fs::path dir = knownFolder(place == ShortcutPlace::StartMenu ? FOLDERID_Programs : FOLDERID_Desktop);
    if (dir.empty()) throw Error(ErrorCode::WriteFailed, "The shortcut folder was not found");
    if (place == ShortcutPlace::StartMenu) {
        dir /= "MinGW-W64";
        CreateDirectoryW(dir.c_str(), nullptr);
    }

    Com com;
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    check(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link.p)), "Creating a shortcut");
    check(link->SetPath(target.c_str()), "Setting the shortcut target");
    link->SetDescription(L"Command prompt with the MinGW-W64 compiler");
    link->SetIconLocation(icon.c_str(), 0);
    link->SetWorkingDirectory(knownFolder(FOLDERID_Profile).c_str());
    check(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file.p)), "Creating a shortcut");
    check(file->Save((dir / (name + ".lnk")).c_str(), TRUE), "Saving the shortcut");
}
