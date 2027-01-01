#pragma once
#include "../core/Catalog.hpp"
#include "../core/Error.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

// The UI talks only to this header and platform/System.hpp. All work runs on a worker thread; the UI
// polls state()/progress() from a timer. Nothing here calls FLTK. All strings are UTF-8.

struct Failure {
    ErrorCode code = ErrorCode::Internal;
    std::string detail;  ///< technical text for the "Details" area
};

/// Loads the list of builds from GitHub.
class CatalogLoader {
public:
    enum class State { Idle, Loading, Ready, Failed };
    ~CatalogLoader();
    void start();  ///< also used for "Try again"
    State state() const { return state_; }
    std::vector<Build> takeBuilds();     ///< valid once after Ready
    Failure failure() const;             ///< valid after Failed
private:
    std::thread thread_;
    std::atomic<State> state_{State::Idle};
    std::atomic<bool> cancel_{false};
    std::vector<Build> builds_;
    Failure failure_;
};

struct InstallOptions {
    Build build;
    std::string directory;       ///< parent folder; the build goes to directory/mingw64 or directory/mingw32
    bool replaceExisting = false; ///< the user agreed to replace an existing MinGW in that place
    bool startMenuShortcut = true;
    bool desktopShortcut = false;
};

enum class Stage { Idle, Preparing, Downloading, Verifying, Extracting, Finishing, Done, Failed };

struct Progress {
    Stage stage = Stage::Idle;
    std::uint64_t done = 0, total = 0;  ///< bytes in the current stage; total 0 = unknown
    double bytesPerSecond = 0;          ///< while downloading
    std::string item;                   ///< file being unpacked
    std::string installedPath;          ///< after Done, native separators
    std::vector<std::string> warnings;  ///< after Done: things that did not stop the installation
    std::optional<Failure> failure;     ///< after Failed (ErrorCode::Cancelled when the user cancelled)
};

class Installer {
public:
    ~Installer();                      ///< cancels and waits
    void start(InstallOptions options);
    void cancel() { cancel_ = true; }  ///< takes effect shortly; the stage then becomes Failed/Cancelled
    bool running() const;
    Progress progress() const;
private:
    void run(const InstallOptions& options);
    void stage(Stage s, std::uint64_t total = 0);
    std::thread thread_;
    std::atomic<bool> cancel_{false};
    mutable std::mutex mutex_;
    Progress progress_;
};
