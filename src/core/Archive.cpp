#include "Archive.hpp"
#include "Error.hpp"
#include "Files.hpp"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#endif

extern "C" {
#include "7z.h"
#include "7zAlloc.h"
#include "7zCrc.h"
#include "7zFile.h"
#include "Bra.h"
#include "Delta.h"
#include "Lzma2Dec.h"
#include "LzmaDec.h"
}

namespace fs = std::filesystem;

namespace {
const ISzAlloc kAlloc = {SzAlloc, SzFree};
constexpr std::size_t kInput = 1 << 18;
constexpr std::size_t kChunk = 1 << 20;

constexpr UInt32 kMethodLzma = 0x30101, kMethodLzma2 = 0x21, kMethodDelta = 3, kMethodX86 = 0x3030103;

[[noreturn]] void fail(SRes res, const std::string& where)
{
    const std::string text = where + " (7z error " + std::to_string(res) + ")";
    switch (res) {
    case SZ_ERROR_MEM: throw Error(ErrorCode::OutOfMemory, text);
    case SZ_ERROR_UNSUPPORTED: throw Error(ErrorCode::ArchiveUnsupported, text);
    default: throw Error(ErrorCode::ArchiveDamaged, text);
    }
}
void check(SRes res, const char* where) { if (res != SZ_OK) fail(res, where); }

[[noreturn]] void failSystem(unsigned long code, const std::string& what)
{
    ErrorCode kind = ErrorCode::WriteFailed;
#ifdef _WIN32
    if (code == ERROR_ACCESS_DENIED || code == ERROR_WRITE_PROTECT) kind = ErrorCode::AccessDenied;
    if (code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL) kind = ErrorCode::DiskFull;
#else
    if (code == EACCES || code == EPERM || code == EROFS) kind = ErrorCode::AccessDenied;
    if (code == ENOSPC) kind = ErrorCode::DiskFull;
#endif
    throw Error(kind, what + " (system error " + std::to_string(code) + ")");
}

/// One file being written.
class Output {
public:
    ~Output() { close(); }
    void open(const fs::path& path, const std::string& name)
    {
        name_ = name;
#ifdef _WIN32
        handle_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) failSystem(GetLastError(), "Can't create " + name);
#else
        handle_ = std::fopen(path.c_str(), "wbx");
        if (!handle_) failSystem(errno, "Can't create " + name);
#endif
    }
    void write(const Byte* data, std::size_t size)
    {
#ifdef _WIN32
        DWORD written = 0;
        if (!WriteFile(handle_, data, DWORD(size), &written, nullptr) || written != size)
            failSystem(GetLastError(), "Can't write " + name_);
#else
        if (std::fwrite(data, 1, size, handle_) != size) failSystem(errno, "Can't write " + name_);
#endif
    }
    void finish(const CNtfsFileTime* time)
    {
#ifdef _WIN32
        if (time) {
            const FILETIME t{time->Low, time->High};
            SetFileTime(handle_, nullptr, nullptr, &t);
        }
#else
        (void)time;
#endif
        close();
    }
private:
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    void close() { if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_); handle_ = INVALID_HANDLE_VALUE; }
#else
    std::FILE* handle_ = nullptr;
    void close() { if (handle_) std::fclose(handle_); handle_ = nullptr; }
#endif
    std::string name_;
};

struct Buffer {
    Byte* data = nullptr;
    std::size_t size = 0;
    ~Buffer() { ISzAlloc_Free(&kAlloc, data); }
};

/// LZMA or LZMA2 decoder with one interface.
class Lzma {
public:
    Lzma(bool two, const Byte* props, unsigned size) : two_(two)
    {
        Lzma2Dec_Construct(&dec_);
        if (two_) {
            if (size != 1) throw Error(ErrorCode::ArchiveDamaged, "Bad LZMA2 properties");
            check(Lzma2Dec_Allocate(&dec_, props[0], &kAlloc), "LZMA2 setup");
            Lzma2Dec_Init(&dec_);
        } else {
            check(LzmaDec_Allocate(&dec_.decoder, props, size, &kAlloc), "LZMA setup");
            LzmaDec_Init(&dec_.decoder);
        }
    }
    ~Lzma() { Lzma2Dec_Free(&dec_, &kAlloc); }
    Lzma(const Lzma&) = delete;
    Lzma& operator=(const Lzma&) = delete;

    void decode(Byte* out, SizeT& outSize, const Byte* in, SizeT& inSize)
    {
        ELzmaStatus status;
        check(two_ ? Lzma2Dec_DecodeToBuf(&dec_, out, &outSize, in, &inSize, LZMA_FINISH_ANY, &status)
                   : LzmaDec_DecodeToBuf(&dec_.decoder, out, &outSize, in, &inSize, LZMA_FINISH_ANY, &status),
              "Unpacking");
    }
private:
    bool two_;
    CLzma2Dec dec_;
};
}

struct Archive::Impl {
    CFileInStream file;
    CLookToRead2 look;
    CSzArEx db;
    bool fileOpen = false;

    Impl()
    {
        SzArEx_Init(&db);
        look.buf = nullptr;
    }
    ~Impl()
    {
        SzArEx_Free(&db, &kAlloc);
        ISzAlloc_Free(&kAlloc, look.buf);
        if (fileOpen) File_Close(&file.file);
    }

    std::u16string name(UInt32 i) const
    {
        const std::size_t n = SzArEx_GetFileNameUtf16(&db, i, nullptr);
        std::vector<UInt16> raw(n);
        SzArEx_GetFileNameUtf16(&db, i, raw.data());
        return std::u16string(raw.begin(), raw.end() - 1);
    }

    /// The entry's path below the target folder. Rejects anything that could end up outside it.
    static fs::path relative(const std::u16string& name)
    {
        fs::path out;
        std::u16string part;
        const auto flush = [&] {
            if (part.empty() || part == u"." || part == u"..")
                throw Error(ErrorCode::ArchiveDamaged, "Unsafe path in the archive");
            out /= fs::path(part);
            part.clear();
        };
        for (char16_t c : name) {
            if (c == u'/' || c == u'\\') { flush(); continue; }
            if (c == u':' || c < 32) throw Error(ErrorCode::ArchiveDamaged, "Unsafe path in the archive");
            part += c;
        }
        flush();
        return out;
    }
    static std::string text(const std::u16string& name)
    {
        std::string s;
        for (char16_t c : name) s += c < 128 ? char(c) : '?';
        return s;
    }
};

Archive::Archive(const fs::path& path) : impl_(std::make_unique<Impl>())
{
    static std::once_flag once;
    std::call_once(once, CrcGenerateTable);

    auto& a = *impl_;
    std::memset(&a.file, 0, sizeof a.file);
    File_Construct(&a.file.file);
#ifdef _WIN32
    const WRes opened = InFile_OpenW(&a.file.file, path.c_str());
#else
    const WRes opened = InFile_Open(&a.file.file, path.c_str());
#endif
    if (opened) failSystem(unsigned(opened), "Can't open the downloaded archive");
    a.fileOpen = true;

    FileInStream_CreateVTable(&a.file);
    LookToRead2_CreateVTable(&a.look, False);
    a.look.buf = static_cast<Byte*>(ISzAlloc_Alloc(&kAlloc, kInput));
    if (!a.look.buf) throw Error(ErrorCode::OutOfMemory, "Input buffer");
    a.look.bufSize = kInput;
    a.look.realStream = &a.file.vt;
    LookToRead2_Init(&a.look);
    check(SzArEx_Open(&a.db, &a.look.vt, &kAlloc, &kAlloc), "Reading the archive index");
}

Archive::~Archive() = default;

std::uint64_t Archive::unpackedSize() const
{
    return impl_->db.NumFiles ? impl_->db.UnpackPositions[impl_->db.NumFiles] : 0;
}
std::uint32_t Archive::entries() const { return impl_->db.NumFiles; }

std::string Archive::root() const
{
    std::u16string root;
    for (UInt32 i = 0; i < impl_->db.NumFiles; ++i) {
        const auto name = impl_->name(i);
        const auto top = name.substr(0, name.find(u'/'));
        if (root.empty()) root = top;
        if (top != root || (name == top && !SzArEx_IsDir(&impl_->db, i)))
            throw Error(ErrorCode::ArchiveUnsupported, "The archive must contain a single folder");
    }
    if (root.empty()) throw Error(ErrorCode::ArchiveDamaged, "The archive is empty");
    return Impl::text(root);
}

void Archive::extract(const fs::path& into, const std::atomic<bool>& cancel, const ProgressFn& progress)
{
    auto& a = *impl_;
    const CSzArEx& db = a.db;
    const bool write = !into.empty();
    std::uint64_t total = 0;

    const auto stop = [&] { if (cancel) throw Error(ErrorCode::Cancelled, "Cancelled"); };
    const auto makeDirectory = [&](const fs::path& dir) {
        if (const unsigned long error = createDirectories(dir)) failSystem(error, "Can't create a folder");
    };

    // Folders and empty files are not part of any compressed block.
    fs::path lastParent;
    const auto prepare = [&](const fs::path& path) {
        if (path.parent_path() != lastParent) { lastParent = path.parent_path(); makeDirectory(lastParent); }
    };
    for (UInt32 i = 0; i < db.NumFiles; ++i) {
        if (db.FileToFolder[i] != UInt32(-1)) continue;
        stop();
        const auto name = a.name(i);
        const fs::path path = into / Impl::relative(name);
        if (!write) continue;
        if (SzArEx_IsDir(&db, i)) { makeDirectory(path); continue; }
        prepare(path);
        Output out;
        out.open(path, Impl::text(name));
        out.finish(SzBitWithVals_Check(&db.MTime, i) ? &db.MTime.Vals[i] : nullptr);
    }

    /// Receives the decoded bytes of one block and cuts them into files.
    struct Sink {
        UInt32 index, end;
        std::uint64_t left = 0;
        UInt32 crc = 0;
        Output out;
        std::string name;
        bool open = false;
    };

    for (UInt32 folder = 0; folder < db.db.NumFolders; ++folder) {
        Sink sink;
        sink.index = db.FolderToFile[folder];
        sink.end = db.FolderToFile[folder + 1];

        const auto next = [&] {  // opens the next file that has data
            while (sink.index < sink.end && db.FileToFolder[sink.index] != folder) ++sink.index;
            if (sink.index >= sink.end) return false;
            const auto name = a.name(sink.index);
            const fs::path rel = Impl::relative(name);
            sink.name = Impl::text(name);
            sink.left = SzArEx_GetFileSize(&db, sink.index);
            sink.crc = CRC_INIT_VAL;
            if (write) { prepare(into / rel); sink.out.open(into / rel, sink.name); }
            return sink.open = true;
        };
        const auto close = [&] {
            if (SzBitWithVals_Check(&db.CRCs, sink.index) && CRC_GET_DIGEST(sink.crc) != db.CRCs.Vals[sink.index])
                throw Error(ErrorCode::ArchiveDamaged, "Wrong checksum: " + sink.name);
            if (write) sink.out.finish(SzBitWithVals_Check(&db.MTime, sink.index) ? &db.MTime.Vals[sink.index] : nullptr);
            sink.open = false;
            ++sink.index;
        };
        const auto consume = [&](const Byte* data, std::size_t size) {
            while (size) {
                if (!sink.open && !next()) throw Error(ErrorCode::ArchiveDamaged, "Extra data in a block");
                const std::size_t n = std::size_t(std::min<std::uint64_t>(size, sink.left));
                sink.crc = CrcUpdate(sink.crc, data, n);
                if (write && n) sink.out.write(data, n);
                sink.left -= n; data += n; size -= n; total += n;
                if (!sink.left) { progress(total, sink.name); close(); }
            }
        };

        // How is this block packed?
        const Byte* props = db.db.CodersData + db.db.FoCodersOffsets[folder];
        CSzData sd{props, db.db.FoCodersOffsets[folder + 1] - db.db.FoCodersOffsets[folder]};
        CSzFolder f;
        check(SzGetNextFolderItem(&f, &sd), "Reading a block header");
        const std::uint64_t blockSize = SzAr_GetFolderUnpackSize(&db.db, folder);

        const UInt32 main = f.Coders[0].MethodID;
        const UInt32 filter = f.NumCoders == 2 ? f.Coders[1].MethodID : 0;
        const bool streamable = f.NumPackStreams == 1 && (main == kMethodLzma || main == kMethodLzma2) &&
            (f.NumCoders == 1 ||
             (f.NumCoders == 2 && f.NumBonds == 1 && f.Bonds[0].InIndex == 1 && f.Bonds[0].OutIndex == 0 &&
              ((filter == kMethodDelta && f.Coders[1].PropsSize == 1) || (filter == kMethodX86 && f.Coders[1].PropsSize == 0))));

        if (!streamable) {  // rare methods: let the SDK decode the whole block in memory
            Buffer out;
            if (blockSize > std::size_t(-1) / 2) throw Error(ErrorCode::OutOfMemory, "Block is too large");
            out.size = std::size_t(blockSize);
            out.data = static_cast<Byte*>(ISzAlloc_Alloc(&kAlloc, out.size));
            if (!out.data) throw Error(ErrorCode::OutOfMemory, "Block of " + std::to_string(blockSize) + " bytes");
            check(SzAr_DecodeFolder(&db.db, folder, &a.look.vt, db.dataPos, out.data, out.size, &kAlloc), "Unpacking");
            for (std::size_t pos = 0; pos < out.size; pos += kChunk) {
                stop();
                consume(out.data + pos, std::min(kChunk, out.size - pos));
            }
        } else {
            Lzma decoder(main == kMethodLzma2, props + f.Coders[0].PropsOffset, f.Coders[0].PropsSize);
            const UInt64* packs = db.db.PackPositions + db.db.FoStartPackStreamIndex[folder];
            std::uint64_t packLeft = packs[1] - packs[0], outLeft = blockSize;
            check(LookInStream_SeekTo(&a.look.vt, db.dataPos + packs[0]), "Seeking");

            std::vector<Byte> buffer(kChunk);
            std::size_t held = 0;  // bytes the x86 filter can't convert before it sees what follows
            UInt32 x86State, x86Pos = 0;
            x86_Convert_Init(x86State);
            Byte deltaState[DELTA_STATE_SIZE];
            Delta_Init(deltaState);

            while (outLeft) {
                stop();
                const void* in = nullptr;
                std::size_t inSize = std::size_t(std::min<std::uint64_t>(kInput, packLeft));
                if (inSize) check(ILookInStream_Look(&a.look.vt, &in, &inSize), "Reading the archive");
                SizeT used = inSize;
                SizeT made = SizeT(std::min<std::uint64_t>(buffer.size() - held, outLeft));
                decoder.decode(buffer.data() + held, made, static_cast<const Byte*>(in), used);
                if (!made && !used) throw Error(ErrorCode::ArchiveDamaged, "Unexpected end of a block");
                check(ILookInStream_Skip(&a.look.vt, used), "Reading the archive");
                packLeft -= used;
                outLeft -= made;

                std::size_t ready = held + made;
                if (filter == kMethodDelta) {
                    Delta_Decode(deltaState, unsigned(props[f.Coders[1].PropsOffset]) + 1, buffer.data(), ready);
                } else if (filter == kMethodX86) {
                    const std::size_t have = ready;
                    ready = x86_Convert(buffer.data(), have, x86Pos, &x86State, 0);
                    x86Pos += UInt32(ready);
                    if (!outLeft) ready = have;  // the last few bytes stay as they are
                    held = have - ready;
                }
                consume(buffer.data(), ready);
                if (held) std::memmove(buffer.data(), buffer.data() + ready, held);
            }
        }
        while (!sink.open && next()) {  // files without data at the end of the block
            if (sink.left) throw Error(ErrorCode::ArchiveDamaged, "Block is shorter than its files");
            close();
        }
        if (sink.open) throw Error(ErrorCode::ArchiveDamaged, "Block is shorter than its files");
    }
}
