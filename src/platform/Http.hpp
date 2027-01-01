#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

/// HTTPS through WinHTTP: part of Windows, uses the system proxy and certificate store.
/// Certificates are always verified. All functions throw Error.
namespace http {

std::string get(const std::string& url, const std::atomic<bool>& cancel);

/// Downloads to a file and resumes after a broken connection.
/// expectedSize 0 means unknown.
void download(const std::string& url, const std::filesystem::path& file, std::uint64_t expectedSize,
              const std::atomic<bool>& cancel, const std::function<void(std::uint64_t done, std::uint64_t total)>& progress);
}
