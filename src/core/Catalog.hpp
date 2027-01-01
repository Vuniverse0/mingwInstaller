#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// What a build is described by, in the order the user narrows it down.
enum class Field : std::size_t { Version, Revision, Arch, Threads, Exceptions, Runtime };
constexpr std::size_t kFieldCount = 6;

/// One downloadable archive. The fields stay strings on purpose: when upstream adds a new
/// thread model or runtime it shows up in the installer without a code change.
struct Build {
    std::string name;    ///< file name
    std::string url;
    std::string sha256;  ///< lower-case hex, empty for old releases that have no digest
    std::uint64_t size = 0;
    std::array<std::string, kFieldCount> fields;  ///< Runtime is "" for releases that did not name it

    const std::string& operator[](Field f) const { return fields[static_cast<std::size_t>(f)]; }
    std::string folder() const;  ///< mingw64 / mingw32
};

/// "x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1.7z" -> fields; nullopt when it is not a build.
std::optional<Build> parseBuildName(std::string_view name);

/// Adds every build found in one page of the GitHub "releases" API. Returns the number of
/// releases on the page, which tells the caller whether there is another page.
std::size_t appendReleases(std::string_view json, std::vector<Build>& builds);

std::string displayName(Field field, const std::string& value);  ///< "x86_64" -> "64-bit"
const char* explain(Field field, const std::string& value);      ///< one-line help, "" when unknown

/// Keeps the current choice consistent: only combinations that exist can be selected.
class Selection {
public:
    explicit Selection(std::vector<Build> builds, bool prefer64 = true);

    const std::vector<std::string>& options(Field f) const { return options_[static_cast<std::size_t>(f)]; }
    /// Every value found in any release, including those the current version doesn't have.
    const std::vector<std::string>& allValues(Field f) const { return all_[static_cast<std::size_t>(f)]; }
    const std::string& value(Field f) const { return build_->fields[static_cast<std::size_t>(f)]; }
    void choose(Field f, const std::string& value);
    const Build& build() const { return *build_; }
    const std::vector<Build>& builds() const { return builds_; }

private:
    void resolve();
    std::vector<std::string> valuesIn(const std::vector<const Build*>& builds, Field f) const;  ///< sorted
    std::vector<Build> builds_;
    std::array<std::optional<std::string>, kFieldCount> wanted_;
    std::array<std::vector<std::string>, kFieldCount> options_, all_;
    const Build* build_ = nullptr;
    bool prefer64_;
};
