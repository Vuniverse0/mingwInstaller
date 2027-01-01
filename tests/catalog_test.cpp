// catalog_test <list of asset names>: every build must be reachable through the selection.
#include "../src/core/Catalog.hpp"
#include "../src/core/Error.hpp"
#include <cstdio>
#include <fstream>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    std::ifstream in(argv[1]);
    std::string json = "[{\"body\":\"text \\\"quoted\\\" \\u00e9 \\ud83d\\ude00 [x](y)\",\"assets\":[", name;
    std::size_t count = 0;
    while (std::getline(in, name)) {
        if (name.empty()) continue;
        json += (count ? "," : "") + std::string("{\"name\":\"") + name +
                "\",\"state\":\"uploaded\",\"size\":5,\"digest\":" + (count % 2 ? "null" : "\"sha256:ab\"") +
                ",\"browser_download_url\":\"https://x/" + name + "\"}";
        ++count;
    }
    json += ",{\"name\":\"notes.txt\",\"browser_download_url\":\"https://x\"}]},{\"assets\":[]}]";

    std::vector<Build> builds;
    CHECK(appendReleases(json, builds) == 2);
    CHECK(builds.size() == count);

    // From any starting point, choosing the fields top to bottom must land exactly on the wanted build.
    for (bool prefer64 : {true, false}) {
        Selection s(builds, prefer64);
        for (auto& b : builds) {
            for (std::size_t f = 0; f < kFieldCount; ++f) s.choose(Field(f), b.fields[f]);
            if (s.build().name != b.name) { std::printf("FAIL wanted %s got %s\n", b.name.c_str(), s.build().name.c_str()); ++failures; }
        }
    }
    Selection s(builds);
    std::printf("%zu builds, default: %s\n", count, s.build().name.c_str());
    CHECK(s.value(Field::Threads) == "posix");
    CHECK(s.options(Field::Version).front() == "16.2.0" && s.options(Field::Version).back() == "8.5.0");
    s.choose(Field::Threads, "mcf");
    CHECK(s.options(Field::Runtime).size() == 1);        // mcf exists only with ucrt
    CHECK(s.allValues(Field::Exceptions).size() == 3);
    s.choose(Field::Version, "8.5.0");
    CHECK(s.value(Field::Threads) == "posix");           // no mcf there
    CHECK(s.options(Field::Exceptions).size() == 2);     // seh and sjlj
    s.choose(Field::Version, "16.2.0");
    CHECK(s.value(Field::Threads) == "mcf");             // the user's choice comes back

    CHECK(!parseBuildName("mingwInstaller.exe"));
    CHECK(!parseBuildName(".7z"));
    CHECK(!parseBuildName("x86_64-16.2.0-release-posix-seh.7z"));
    auto future = parseBuildName("aarch64-17.1.0-release-newthreads-seh-ucrt-rt_v15-rev0.7z");
    CHECK(future && (*future)[Field::Threads] == "newthreads" && future->folder() == "mingw-aarch64");

    for (const char* bad : {"", "{", "[{]", "<html>login</html>", "{\"message\":\"API rate limit exceeded\"}", "[1,2"}) {
        std::vector<Build> none;
        bool thrown = false;
        try { appendReleases(bad, none); } catch (const Error& e) { thrown = e.code() == ErrorCode::BadResponse; }
        CHECK(thrown);
    }
    std::puts(failures ? "FAILED" : "PASSED");
    return failures != 0;
}
