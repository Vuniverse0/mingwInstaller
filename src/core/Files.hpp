#pragma once
#include <filesystem>

/// Creates the folder and its parents. Returns 0 or the system error code.
/// std::filesystem::create_directories is not used because libstdc++ fails on \\?\ paths.
unsigned long createDirectories(const std::filesystem::path& path);
