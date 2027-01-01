// archive_test <file.7z> [folder]: checks every CRC, and unpacks when a folder is given.
#include "../src/core/Archive.hpp"
#include "../src/core/Error.hpp"
#include <cstdio>

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    try {
        Archive a(argv[1]);
        const std::atomic<bool> cancel{false};
        std::uint64_t last = 0;
        a.extract(argc > 2 ? argv[2] : "", cancel, [&](std::uint64_t done, const std::string&) { last = done; });
        if (last != a.unpackedSize()) { std::printf("FAIL size %llu\n", (unsigned long long)last); return 1; }
        std::printf("OK %s entries=%u bytes=%llu\n", a.root().c_str(), a.entries(), (unsigned long long)last);
        return 0;
    } catch (const Error& e) {
        std::printf("FAIL [%s] %s\n", describe(e.code()).title, e.what());
        return 1;
    }
}
