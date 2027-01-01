#include "Catalog.hpp"
#include "Error.hpp"
#include "Json.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::vector<std::string> split(std::string_view s, char sep)
{
    std::vector<std::string> out;
    for (std::size_t from = 0;;) {
        const auto to = s.find(sep, from);
        out.emplace_back(s.substr(from, to == s.npos ? s.npos : to - from));
        if (to == s.npos) return out;
        from = to + 1;
    }
}

bool startsWith(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

/// Newest first; compares runs of digits as numbers, so 9.1 < 10.1 and rev9 < rev10.
bool newer(const std::string& a, const std::string& b)
{
    std::size_t i = 0, j = 0;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            unsigned long long x = 0, y = 0;
            while (i < a.size() && digit(a[i])) x = x * 10 + unsigned(a[i++] - '0');
            while (j < b.size() && digit(b[j])) y = y * 10 + unsigned(b[j++] - '0');
            if (x != y) return x > y;
        } else {
            if (a[i] != b[j]) return a[i] > b[j];
            ++i; ++j;
        }
    }
    return a.size() - i > b.size() - j;
}

/// Preferred order, also used to pick the default. Values that are not listed go last.
const std::vector<std::string>& known(Field f, bool prefer64)
{
    static const std::vector<std::string> none, arch64{"x86_64", "i686"}, arch32{"i686"},
        threads{"posix", "win32", "mcf"}, exceptions{"seh", "dwarf", "sjlj"}, runtime{"ucrt", "msvcrt", ""};
    switch (f) {
    case Field::Arch: return prefer64 ? arch64 : arch32;
    case Field::Threads: return threads;
    case Field::Exceptions: return exceptions;
    case Field::Runtime: return runtime;
    default: return none;
    }
}
}

std::string Build::folder() const
{
    const std::string& arch = (*this)[Field::Arch];
    return arch == "x86_64" ? "mingw64" : arch == "i686" ? "mingw32" : "mingw-" + arch;
}

std::optional<Build> parseBuildName(std::string_view name)
{
    constexpr std::string_view ext = ".7z";
    if (name.size() <= ext.size() || name.substr(name.size() - ext.size()) != ext) return {};
    const auto t = split(name.substr(0, name.size() - ext.size()), '-');

    // arch - version - release - threads - exceptions [- runtime] - rt_vN - revN
    if (t.size() < 7) return {};
    const std::string& rt = t[t.size() - 2];
    const std::string& rev = t.back();
    if (!startsWith(rt, "rt_") || !startsWith(rev, "rev") || t[1].empty() || !std::isdigit((unsigned char)t[1][0]))
        return {};
    for (auto& token : t) if (token.empty()) return {};

    Build b;
    b.name = std::string(name);
    const auto set = [&](Field f, std::string v) { b.fields[static_cast<std::size_t>(f)] = std::move(v); };
    set(Field::Arch, t[0]);
    set(Field::Version, t[1]);
    set(Field::Threads, t[3]);
    set(Field::Exceptions, t[4]);
    std::string runtime;
    for (std::size_t i = 5; i + 2 < t.size(); ++i) runtime += (runtime.empty() ? "" : "-") + t[i];
    set(Field::Runtime, runtime);
    set(Field::Revision, rt + "-" + rev);  // both: a GCC version can be rebuilt with a newer runtime from rev0
    return b;
}

std::size_t appendReleases(std::string_view source, std::vector<Build>& builds)
{
    const Json root = Json::parse(source);
    if (!root.isArray())
        throw Error(ErrorCode::BadResponse, "GitHub: " + (root.string("message").empty() ? "not a list" : root.string("message")));
    for (auto& release : root.items) {
        const Json* assets = release.find("assets");
        if (!assets || !assets->isArray()) continue;
        for (auto& asset : assets->items) {
            auto b = parseBuildName(asset.string("name"));
            if (!b) continue;
            const std::string state = asset.string("state");
            if (!state.empty() && state != "uploaded") continue;  // upload still in progress
            b->url = asset.string("browser_download_url");
            b->size = asset.number("size");
            const std::string digest = asset.string("digest");
            if (startsWith(digest, "sha256:")) b->sha256 = digest.substr(7);
            if (!b->url.empty()) builds.push_back(std::move(*b));
        }
    }
    return root.items.size();
}

std::string displayName(Field f, const std::string& v)
{
    if (f == Field::Arch) return v == "x86_64" ? "64-bit" : v == "i686" ? "32-bit" : v;
    if (f == Field::Exceptions) return v == "seh" ? "SEH" : v == "dwarf" ? "DWARF" : v == "sjlj" ? "SJLJ" : v;
    if (f == Field::Threads) return v == "posix" ? "POSIX" : v == "win32" ? "Win32" : v == "mcf" ? "MCF" : v;
    if (f == Field::Runtime) return v == "ucrt" ? "UCRT" : v == "msvcrt" || v.empty() ? "MSVCRT" : v;
    if (f == Field::Version) return "GCC " + v;
    const auto dash = v.rfind("-rev");  // rt_v14-rev1
    if (f == Field::Revision && startsWith(v, "rt_") && dash != v.npos)
        return "Revision " + v.substr(dash + 4) + "  (MinGW-W64 " + v.substr(3, dash - 3) + ")";
    return v;
}

const char* explain(Field f, const std::string& v)
{
    if (f == Field::Arch) {
        if (v == "x86_64") return "Builds programs for 64-bit Windows.";
        if (v == "i686") return "Builds 32-bit programs that run on any Windows.";
    } else if (f == Field::Threads) {
        if (v == "posix") return "Full C++ std::thread support. The safe choice.";
        if (v == "win32") return "Native Windows threads, no winpthreads dependency.";
        if (v == "mcf") return "Newer, faster thread library. Needs mcfgthread.";
    } else if (f == Field::Exceptions) {
        if (v == "seh") return "Native 64-bit exceptions with no run-time cost.";
        if (v == "dwarf") return "Fast 32-bit exceptions.";
        if (v == "sjlj") return "Compatible with everything, but slower.";
    } else if (f == Field::Runtime) {
        if (v == "ucrt") return "Modern runtime, built into Windows 10 and later.";
        if (v == "msvcrt" || v.empty()) return "Legacy runtime, present on every Windows.";
    }
    return "";
}

Selection::Selection(std::vector<Build> builds, bool prefer64) : builds_(std::move(builds)), prefer64_(prefer64)
{
    if (builds_.empty()) throw Error(ErrorCode::NoReleases, "The release list has no build archives");
    std::vector<const Build*> every;
    for (auto& b : builds_) every.push_back(&b);
    for (std::size_t i = 0; i < kFieldCount; ++i) all_[i] = valuesIn(every, static_cast<Field>(i));
    resolve();
}

void Selection::choose(Field f, const std::string& value)
{
    wanted_[static_cast<std::size_t>(f)] = value;
    if (f == Field::Version) wanted_[static_cast<std::size_t>(Field::Revision)].reset();  // newest for that version
    resolve();
}

std::vector<std::string> Selection::valuesIn(const std::vector<const Build*>& builds, Field f) const
{
    std::vector<std::string> values;
    for (auto* b : builds)
        if (std::find(values.begin(), values.end(), (*b)[f]) == values.end()) values.push_back((*b)[f]);

    if (f == Field::Version || f == Field::Revision) {
        std::sort(values.begin(), values.end(), newer);
    } else {
        const auto& order = known(f, prefer64_);
        const auto rank = [&](const std::string& v) { return std::find(order.begin(), order.end(), v) - order.begin(); };
        std::sort(values.begin(), values.end(), [&](auto& a, auto& b) {
            return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
        });
    }
    return values;
}

void Selection::resolve()
{
    std::vector<const Build*> left;
    for (auto& b : builds_) left.push_back(&b);

    for (std::size_t i = 0; i < kFieldCount; ++i) {
        options_[i] = valuesIn(left, static_cast<Field>(i));
        const auto& values = options_[i];
        std::string pick = values.front();
        if (wanted_[i] && std::find(values.begin(), values.end(), *wanted_[i]) != values.end()) pick = *wanted_[i];
        left.erase(std::remove_if(left.begin(), left.end(), [&](auto* b) { return b->fields[i] != pick; }), left.end());
    }
    build_ = left.front();
}
