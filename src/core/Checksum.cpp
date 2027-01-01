#include "Checksum.hpp"
#include "Error.hpp"

#include <fstream>
#include <mutex>
#include <vector>

extern "C" {
#include "Sha256.h"
}

std::string sha256File(const std::filesystem::path& file, const std::atomic<bool>& cancel,
                       const std::function<void(std::uint64_t)>& progress)
{
    static std::once_flag once;
    std::call_once(once, Sha256Prepare);

    std::ifstream in(file, std::ios::binary);
    if (!in) throw Error(ErrorCode::WriteFailed, "Can't open the downloaded file");

    alignas(16) CSha256 hash;
    Sha256_Init(&hash);
    std::vector<char> buffer(1 << 20);
    std::uint64_t done = 0;
    for (;;) {
        if (cancel) throw Error(ErrorCode::Cancelled, "Cancelled");
        in.read(buffer.data(), std::streamsize(buffer.size()));
        const auto n = in.gcount();
        if (n <= 0) break;
        Sha256_Update(&hash, reinterpret_cast<const Byte*>(buffer.data()), std::size_t(n));
        progress(done += std::uint64_t(n));
    }
    if (in.bad()) throw Error(ErrorCode::WriteFailed, "Can't read the downloaded file");

    Byte digest[SHA256_DIGEST_SIZE];
    Sha256_Final(&hash, digest);
    std::string hex;
    for (Byte b : digest) { hex += "0123456789abcdef"[b >> 4]; hex += "0123456789abcdef"[b & 15]; }
    return hex;
}
