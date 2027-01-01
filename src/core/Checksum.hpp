#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

/// Lower-case hex SHA-256 of a file. Throws Error, including Cancelled.
std::string sha256File(const std::filesystem::path& file, const std::atomic<bool>& cancel,
                       const std::function<void(std::uint64_t done)>& progress);
