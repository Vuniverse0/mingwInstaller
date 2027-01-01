#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

/// Reads a .7z file. Data is decoded as a stream, so memory use depends on the dictionary (64 MB),
/// not on the size of the solid blocks, which reach several hundred MB in the MinGW builds.
class Archive {
public:
    explicit Archive(const std::filesystem::path& file);  ///< throws Error
    ~Archive();
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;

    std::uint64_t unpackedSize() const;
    std::uint32_t entries() const;
    /// Name of the only top-level folder. Throws Error when the layout is different.
    std::string root() const;

    using ProgressFn = std::function<void(std::uint64_t done, const std::string& item)>;
    /// Unpacks everything into the (existing) folder, checking the CRC of every file.
    /// With an empty path the archive is only tested.
    void extract(const std::filesystem::path& into, const std::atomic<bool>& cancel, const ProgressFn& progress);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
