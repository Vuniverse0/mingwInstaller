#pragma once
#include <stdexcept>
#include <string>

/// Every failure the user can meet has its own code, so the message on screen
/// always names the real problem instead of "check your internet connection".
enum class ErrorCode {
    Cancelled,
    // network
    NoConnection, Timeout, SecureConnection, RateLimited, HttpStatus, BadResponse, NoReleases,
    // downloaded data
    DownloadIncomplete, ChecksumMismatch, ArchiveDamaged, ArchiveUnsupported,
    // file system
    InvalidPath, AccessDenied, DiskFull, FolderInUse, AlreadyInstalled, NotMinGWFolder, WriteFailed,
    // other
    OutOfMemory, Internal
};

class Error : public std::runtime_error {
public:
    Error(ErrorCode code, const std::string& detail) : std::runtime_error(detail), code_(code) {}
    ErrorCode code() const { return code_; }
private:
    ErrorCode code_;
};

struct ErrorText {
    const char* title;   ///< what happened
    const char* advice;  ///< what the user can do about it
};

ErrorText describe(ErrorCode code);
