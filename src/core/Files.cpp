#include "Files.hpp"

#ifdef _WIN32
#include <windows.h>

unsigned long createDirectories(const std::filesystem::path& path)
{
    const auto create = [&]() -> unsigned long {
        if (CreateDirectoryW(path.c_str(), nullptr)) return 0;
        const DWORD error = GetLastError();
        const DWORD attributes = GetFileAttributesW(path.c_str());  // a drive root reports odd errors
        if (attributes == INVALID_FILE_ATTRIBUTES) return error;
        return attributes & FILE_ATTRIBUTE_DIRECTORY ? 0 : ERROR_DIRECTORY;
    };
    const unsigned long error = create();
    if (error != ERROR_PATH_NOT_FOUND) return error;
    const auto parent = path.parent_path();
    if (parent.empty() || parent == path) return error;
    if (const unsigned long parentError = createDirectories(parent)) return parentError;
    return create();
}
#else
unsigned long createDirectories(const std::filesystem::path& path)
{
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return static_cast<unsigned long>(ec.value());
}
#endif
