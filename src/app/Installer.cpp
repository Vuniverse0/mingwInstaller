#include "Installer.hpp"
#include "../core/Archive.hpp"
#include "../core/Checksum.hpp"
#include "../platform/Http.hpp"
#include "../platform/System.hpp"
#include "../ui/icon.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <new>

namespace fs = std::filesystem;

namespace {
/// Goes to the console of the debug build; the release build has no log.
void log([[maybe_unused]] const std::string& text)
{
#ifndef NDEBUG
    std::fprintf(stderr, "[installer] %s\n", text.c_str());
#endif
}

const char* stageName(Stage s)
{
    switch (s) {
    case Stage::Idle: return "idle";
    case Stage::Preparing: return "preparing";
    case Stage::Downloading: return "downloading";
    case Stage::Verifying: return "verifying";
    case Stage::Extracting: return "extracting";
    case Stage::Finishing: return "finishing";
    case Stage::Done: return "done";
    case Stage::Failed: return "failed";
    }
    return "?";
}

/// Runs the body and turns whatever it throws into a Failure.
template <class Body> std::optional<Failure> guarded(Body&& body)
{
    try {
        body();
        return {};
    } catch (const Error& e) {
        return Failure{e.code(), e.what()};
    } catch (const std::bad_alloc&) {
        return Failure{ErrorCode::OutOfMemory, "Memory allocation failed"};
    } catch (const std::exception& e) {
        return Failure{ErrorCode::Internal, e.what()};
    }
}

/// Removes a file or folder at the end of the scope, however it ends.
struct Cleanup {
    fs::path path;
    ~Cleanup() { if (!path.empty()) removeTree(path); }
};

std::string megabytes(std::uint64_t bytes) { return std::to_string(bytes >> 20) + " MB"; }

void requireSpace(const fs::path& dir, std::uint64_t needed)
{
    const std::uint64_t available = freeSpace(dir);
    if (available < needed)
        throw Error(ErrorCode::DiskFull, "Needed on " + utf8(dir.root_path()) + " " + megabytes(needed) + ", available " + megabytes(available));
}

void writeFile(const fs::path& path, const void* data, std::size_t size)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char*>(data), std::streamsize(size));
    out.close();
    if (!out) throw Error(ErrorCode::WriteFailed, "Can't write " + utf8(path.filename()));
}
}

// ---- CatalogLoader -------------------------------------------------------------------------------

CatalogLoader::~CatalogLoader()
{
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
}

void CatalogLoader::start()
{
    if (state_ == State::Loading) return;
    if (thread_.joinable()) thread_.join();
    state_ = State::Loading;
    thread_ = std::thread([this] {
        std::vector<Build> builds;
        const auto failure = guarded([&] {
            constexpr std::size_t kPage = 100;
            for (int page = 1; page <= 20; ++page) {
                const std::string body = http::get(std::string(INSTALLER_API_URL) + "?per_page=" + std::to_string(kPage) +
                                                   "&page=" + std::to_string(page), cancel_);
                if (appendReleases(body, builds) < kPage) break;
            }
            if (builds.empty()) throw Error(ErrorCode::NoReleases, "The release list has no build archives");
        });
        log(failure ? "release list failed: " + failure->detail : "release list: " + std::to_string(builds.size()) + " builds");
        if (failure) failure_ = *failure;
        else builds_ = std::move(builds);
        state_ = failure ? State::Failed : State::Ready;
    });
}

std::vector<Build> CatalogLoader::takeBuilds() { return std::move(builds_); }
Failure CatalogLoader::failure() const { return failure_; }

// ---- Installer -----------------------------------------------------------------------------------

Installer::~Installer()
{
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
}

bool Installer::running() const
{
    const Stage s = progress().stage;
    return s != Stage::Idle && s != Stage::Done && s != Stage::Failed;
}

Progress Installer::progress() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return progress_;
}

void Installer::stage(Stage s, std::uint64_t total)
{
    log(std::string("stage: ") + stageName(s));
    std::lock_guard<std::mutex> lock(mutex_);
    progress_.stage = s;
    progress_.done = 0;
    progress_.total = total;
    progress_.bytesPerSecond = 0;
    progress_.item.clear();
}

void Installer::start(InstallOptions options)
{
    if (running()) return;
    if (thread_.joinable()) thread_.join();
    cancel_ = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        progress_ = {};
        progress_.stage = Stage::Preparing;
    }
    thread_ = std::thread([this, options = std::move(options)] {
        log("install " + options.build.name + " into " + options.directory);
        const auto failure = guarded([&] { run(options); });
        log(failure ? "failed: " + std::string(describe(failure->code).title) + ": " + failure->detail : "done");
        std::lock_guard<std::mutex> lock(mutex_);
        progress_.failure = failure;
        progress_.stage = failure ? Stage::Failed : Stage::Done;
    });
}

void Installer::run(const InstallOptions& options)
{
    const Build& build = options.build;
    const auto stopIfCancelled = [&] { if (cancel_) throw Error(ErrorCode::Cancelled, "Cancelled"); };

    // 1. Find out about every problem that can be found out before downloading 100 MB.
    const Target target = inspectTarget(options.directory, build);
    if (!target.valid) throw Error(ErrorCode::InvalidPath, "Folder: " + options.directory);
    const fs::path destination = pathFromUtf8(target.path);
    const fs::path directory = destination.parent_path();
    if (target.exists && !target.isMinGW) throw Error(ErrorCode::NotMinGWFolder, target.path);
    if (target.exists && !options.replaceExisting) throw Error(ErrorCode::AlreadyInstalled, target.path);
    ensureWritableDirectory(directory);
    requireSpace(directory, build.size * 6);

    // 2. Download into a working folder next to the final place. The system temporary folder is not used:
    // it is often on another, smaller drive.
    const std::wstring tag = std::to_wstring(std::chrono::system_clock::now().time_since_epoch().count() / 10000);
    Cleanup staging{directory / (L".mingw-" + tag)};
    ensureWritableDirectory(staging.path);
    Cleanup archiveFile{staging.path / "download.7z"};
    stage(Stage::Downloading, build.size);
    using Clock = std::chrono::steady_clock;
    auto markTime = Clock::now();
    std::uint64_t markBytes = 0;
    double speed = 0;
    http::download(build.url, longPath(archiveFile.path), build.size, cancel_, [&](std::uint64_t done, std::uint64_t total) {
        const double seconds = std::chrono::duration<double>(Clock::now() - markTime).count();
        if (seconds > 0.5) {
            const double now = done > markBytes ? double(done - markBytes) / seconds : 0;
            speed = speed > 0 ? speed * 0.7 + now * 0.3 : now;
            markTime = Clock::now();
            markBytes = done;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        progress_.done = done;
        progress_.total = total;
        progress_.bytesPerSecond = speed;
    });

    // 3. Check that this is the file GitHub published. Releases before mid-2025 have no digest;
    // for them the CRC of every unpacked file is still checked below.
    if (!build.sha256.empty()) {
        stage(Stage::Verifying, build.size);
        const std::string actual = sha256File(longPath(archiveFile.path), cancel_, [&](std::uint64_t done) {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.done = done;
        });
        if (actual != build.sha256) throw Error(ErrorCode::ChecksumMismatch, "Expected " + build.sha256 + ", got " + actual);
    }

    // 4. Unpack. The old installation stays untouched until this succeeds.
    const fs::path unpacked = staging.path / "unpacked";
    std::string root;
    {
        Archive archive(longPath(archiveFile.path));
        root = archive.root();
        requireSpace(directory, archive.unpackedSize() + (64u << 20));
        stage(Stage::Extracting, archive.unpackedSize());
        ensureWritableDirectory(unpacked);
        archive.extract(longPath(unpacked), cancel_, [&](std::uint64_t done, const std::string& item) {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.done = done;
            progress_.item = item;
        });
    }
    stopIfCancelled();

    // 5. Put it in place. From here on it is too short to cancel.
    stage(Stage::Finishing);
    const fs::path fresh = unpacked / root;
    const fs::path gcc = fresh / "bin" / "gcc.exe";
    std::error_code ec;
    if (!fs::exists(longPath(gcc), ec)) throw Error(ErrorCode::ArchiveUnsupported, "The archive has no bin/gcc.exe");

    // %~dp0 is the folder of the script itself, so it works for any path and even after moving the folder.
    const std::string script =
        "@echo off\r\n"
        "title MinGW-W64 GCC " + build[Field::Version] + "\r\n"
        "set \"PATH=%~dp0bin;%PATH%\"\r\n"
        "cd /d \"%USERPROFILE%\"\r\n"
        "\"%ComSpec%\"\r\n";
    writeFile(longPath(fresh / "mingw.bat"), script.data(), script.size());
    writeFile(longPath(fresh / "icon.ico"), getIcon().pointer, getIcon().size);

    std::vector<std::string> warnings;
    if (target.exists) {
        const fs::path old = directory / (destination.filename().wstring() + L".old-" + tag);
        renameWithRetry(destination, old, ErrorCode::FolderInUse);
        try {
            renameWithRetry(fresh, destination, ErrorCode::WriteFailed);
        } catch (...) {
            renameWithRetry(old, destination, ErrorCode::FolderInUse);
            throw;
        }
        if (!removeTree(old))
            warnings.push_back("Some files of the previous installation could not be deleted: " + utf8(old));
    } else {
        renameWithRetry(fresh, destination, ErrorCode::WriteFailed);
    }

    // 6. Shortcuts. A failure here does not undo a working installation.
    const std::string name = build[Field::Arch] == "i686" ? "MinGW-W64-32bit" : "MinGW-W64-64bit";
    const auto shortcut = [&](ShortcutPlace place, const char* where) {
        if (const auto failure = guarded([&] { createShortcut(place, name, destination / "mingw.bat", destination / "icon.ico"); }))
            warnings.push_back(std::string("The ") + where + " shortcut was not created: " + failure->detail);
    };
    if (options.startMenuShortcut) shortcut(ShortcutPlace::StartMenu, "Start menu");
    if (options.desktopShortcut) shortcut(ShortcutPlace::Desktop, "desktop");

    std::lock_guard<std::mutex> lock(mutex_);
    progress_.installedPath = utf8(destination);
    progress_.warnings = std::move(warnings);
}
