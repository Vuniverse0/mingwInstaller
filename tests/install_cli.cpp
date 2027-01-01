// install_cli <asset name | list> <folder> [replace] [cancel-ms=N]: the real engine without the window.
#include "../src/app/Installer.hpp"
#include <windows.h>
#include <cstdio>
#include <cstdlib>

static int report(const Failure& f)
{
    std::printf("FAILED [%s] %s\n", describe(f.code).title, f.detail.c_str());
    return 1;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    CatalogLoader loader;
    loader.start();
    while (loader.state() == CatalogLoader::State::Loading) Sleep(20);
    if (loader.state() == CatalogLoader::State::Failed) return report(loader.failure());
    const auto builds = loader.takeBuilds();
    std::printf("%u builds\n", unsigned(builds.size()));
    if (argc < 3) return 0;

    InstallOptions options;
    options.directory = argv[2];
    options.desktopShortcut = true;
    int cancelAfter = -1;
    for (int i = 3; i < argc; ++i) {
        if (std::string(argv[i]) == "replace") options.replaceExisting = true;
        if (std::string(argv[i]).rfind("cancel-ms=", 0) == 0) cancelAfter = std::atoi(argv[i] + 10);
    }
    for (auto& b : builds) if (b.name == argv[1]) options.build = b;
    if (options.build.name.empty()) return std::puts("no such build"), 2;

    Installer installer;
    installer.start(options);
    Stage last = Stage::Idle;
    for (int ms = 0; installer.running(); ms += 20, Sleep(20)) {
        const Progress p = installer.progress();
        if (p.stage != last) std::printf("stage %d\n", int(last = p.stage));
        if (cancelAfter >= 0 && ms >= cancelAfter) installer.cancel();
    }
    const Progress p = installer.progress();
    if (p.failure) return report(*p.failure);
    std::printf("INSTALLED %s\n", p.installedPath.c_str());
    for (auto& w : p.warnings) std::printf("warning: %s\n", w.c_str());
    return 0;
}
