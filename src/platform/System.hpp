#pragma once
#include "../core/Catalog.hpp"
#include "../core/Error.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

std::filesystem::path pathFromUtf8(const std::string& text);
std::string utf8(const std::filesystem::path& path);  ///< native separators

bool is64BitWindows();
std::string defaultInstallDirectory();

/// What is going to happen if the build is installed into this folder. Cheap: call it on every edit.
struct Target {
    std::string path;          ///< full resulting path, e.g. C:\Tools\mingw64
    bool valid = false;        ///< absolute path on an existing drive
    bool exists = false;       ///< something is already there
    bool isMinGW = false;      ///< and it is a MinGW that can be replaced
    std::uint64_t freeBytes = 0;
    std::uint64_t neededBytes = 0;  ///< estimate
    std::string warning;       ///< path that some build tools can't handle, "" when fine
};
Target inspectTarget(const std::string& directory, const Build& build);

void openFolder(const std::string& path);
void openTerminal(const std::string& installedPath);  ///< runs mingw.bat
void openUrl(const char* url);

// ---- used by the installer itself ----
std::filesystem::path longPath(const std::filesystem::path& path);  ///< \\?\ form, lifts the 260 char limit
std::uint64_t freeSpace(const std::filesystem::path& directory);    ///< of the nearest existing parent
void ensureWritableDirectory(const std::filesystem::path& directory);  ///< creates it; throws Error
/// Waits up to 10 s while something holds the folder, then throws whenBusy.
void renameWithRetry(const std::filesystem::path& from, const std::filesystem::path& to, ErrorCode whenBusy);
bool removeTree(const std::filesystem::path& path) noexcept;  ///< never follows junctions; false when something is left
enum class ShortcutPlace { StartMenu, Desktop };
void createShortcut(ShortcutPlace place, const std::string& name, const std::filesystem::path& target,
                    const std::filesystem::path& icon);  ///< throws Error
