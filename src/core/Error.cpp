#include "Error.hpp"

ErrorText describe(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Cancelled:
        return {"Installation cancelled", "Nothing was changed on your computer."};
    case ErrorCode::NoConnection:
        return {"Can't reach GitHub",
                "Check your internet connection. If other sites open normally, a firewall, proxy or "
                "antivirus may be blocking github.com."};
    case ErrorCode::Timeout:
        return {"GitHub is not responding",
                "The connection was too slow or was interrupted. Try again in a minute."};
    case ErrorCode::SecureConnection:
        return {"Secure connection failed",
                "The identity of the server could not be verified. Check the date and time on this computer. "
                "An antivirus or proxy that inspects HTTPS traffic can also cause this."};
    case ErrorCode::RateLimited:
        return {"GitHub request limit reached",
                "GitHub limits how often its release list can be requested from one network address. "
                "Your connection is fine. Try again later."};
    case ErrorCode::HttpStatus:
        return {"GitHub returned an error",
                "The file may have been removed, or GitHub may have a temporary problem. Try again later or "
                "choose another build."};
    case ErrorCode::BadResponse:
        return {"Unexpected answer from GitHub",
                "The release list could not be read. A proxy or a network sign-in page may have replaced it."};
    case ErrorCode::NoReleases:
        return {"No builds found", "GitHub answered, but the list contains no builds that can be installed."};
    case ErrorCode::DownloadIncomplete:
        return {"Download is incomplete", "The connection broke before the whole file arrived. Try again."};
    case ErrorCode::ChecksumMismatch:
        return {"Downloaded file is damaged",
                "Its checksum does not match the one published on GitHub, so it was not installed. Try again."};
    case ErrorCode::ArchiveDamaged:
        return {"Archive is damaged",
                "The archive did not pass its integrity check. Try again to download a fresh copy."};
    case ErrorCode::ArchiveUnsupported:
        return {"Archive format is not supported",
                "This build is packed in a way this installer version can't read. Check for a newer installer."};
    case ErrorCode::InvalidPath:
        return {"This folder can't be used",
                "Enter a full path on an available drive, for example C:\\Tools."};
    case ErrorCode::AccessDenied:
        return {"No permission to write to this folder",
                "Choose a folder you own, such as one in your user profile, or close the installer and run it "
                "as administrator."};
    case ErrorCode::DiskFull:
        return {"Not enough disk space", "Free up some space or choose a folder on another drive."};
    case ErrorCode::FolderInUse:
        return {"The existing installation is in use",
                "Close terminals, editors and programs that use this compiler, then try again. "
                "Your existing installation was not changed."};
    case ErrorCode::AlreadyInstalled:
        return {"MinGW is already installed here", "Allow replacing it, or choose another location."};
    case ErrorCode::NotMinGWFolder:
        return {"A folder with this name already exists",
                "It doesn't look like a MinGW installation, so the installer won't replace it. "
                "Choose another location, or rename that folder."};
    case ErrorCode::WriteFailed:
        return {"Can't write files",
                "Windows refused to write to the folder. An antivirus may be blocking it, or the drive may have "
                "been disconnected."};
    case ErrorCode::OutOfMemory:
        return {"Not enough memory", "Close some programs and try again."};
    case ErrorCode::Internal:
        break;
    }
    return {"Something went wrong in the installer", "Please report this on GitHub together with the details below."};
}
