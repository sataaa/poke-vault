#include "Unpack.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>

#include "Fs.hpp"

#ifdef _WIN32
#include <share.h>
#endif

// The LZMA SDK's C headers (they declare everything extern "C").
#include "7z.h"
#include "7zCrc.h"
#include "Bcj2.h"
#include "Bra.h"
#include "CpuArch.h"
#include "Lzma2Dec.h"
#include "LzmaDec.h"

namespace pv::platform {

namespace fs = std::filesystem;

namespace {

// The methods of 7z's coders this decoder knows (7zDec.c names the same numbers).
constexpr UInt32 kCopy = 0;
constexpr UInt32 kLzma2 = 0x21;
constexpr UInt32 kLzma = 0x30101;
constexpr UInt32 kBcj = 0x3030103;
constexpr UInt32 kBcj2 = 0x303011B;

std::atomic<size_t> g_buffer_size{1 << 20};
std::atomic<int> g_tick_ms{100};

size_t buffer_size() { return std::max<size_t>(g_buffer_size.load(), 16); }

// Thrown inside, turned into the outcome at the top.
struct Failure {
    std::string detail;
};
struct Stopped {
    bool cancelled;
};

void* sz_alloc(ISzAllocPtr, size_t n) { return std::malloc(n ? n : 1); }
void sz_free(ISzAllocPtr, void* p) { std::free(p); }
const ISzAlloc kAlloc = {sz_alloc, sz_free};

// ---- files ----

#ifdef _WIN32
// Paths past MAX_PATH need the \\?\ form for the C runtime and for directory creation.
fs::path long_form(const fs::path& p) {
    std::wstring w = fs::absolute(p).lexically_normal().wstring();
    std::replace(w.begin(), w.end(), L'/', L'\\');
    if (w.size() < 240 || w.rfind(L"\\\\?\\", 0) == 0) return fs::path(w);
    if (w.rfind(L"\\\\", 0) == 0) return fs::path(L"\\\\?\\UNC\\" + w.substr(2));
    return fs::path(L"\\\\?\\" + w);
}
std::FILE* open_read(const fs::path& p) { return _wfsopen(long_form(p).c_str(), L"rb", _SH_DENYNO); }
std::FILE* open_write(const fs::path& p) { return _wfsopen(long_form(p).c_str(), L"wb", _SH_DENYWR); }
bool seek_to(std::FILE* f, uint64_t pos) { return _fseeki64(f, (long long)pos, SEEK_SET) == 0; }
#else
fs::path long_form(const fs::path& p) { return p; }
std::FILE* open_read(const fs::path& p) { return std::fopen(p.c_str(), "rb"); }
std::FILE* open_write(const fs::path& p) { return std::fopen(p.c_str(), "wb"); }
bool seek_to(std::FILE* f, uint64_t pos) { return fseeko(f, (off_t)pos, SEEK_SET) == 0; }
#endif

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

// The archive, read at any offset by every pack stream in turn.
class ArchiveFile {
public:
    bool open(const fs::path& p) {
        m_f.reset(open_read(p));
        if (!m_f) return false;
        std::error_code ec;
        m_size = (uint64_t)fs::file_size(long_form(p), ec);
        return !ec;
    }
    uint64_t size() const { return m_size; }
    // Up to `n` bytes at `pos`; fewer only at the end of the file.
    size_t read_at(uint64_t pos, void* buf, size_t n) {
        if (pos != m_pos) {
            if (!seek_to(m_f.get(), pos)) throw Failure{"cannot seek in the archive"};
            m_pos = pos;
        }
        const size_t got = std::fread(buf, 1, n, m_f.get());
        if (got < n && std::ferror(m_f.get())) throw Failure{"cannot read the archive"};
        m_pos += got;
        return got;
    }

private:
    FilePtr m_f;
    uint64_t m_size = 0;
    uint64_t m_pos = 0;
};

// The SDK's view of the archive, for reading its headers.
struct HeaderStream {
    ISeekInStream vt;
    ArchiveFile* file;
    uint64_t pos;
};

SRes header_read(ISeekInStreamPtr pp, void* buf, size_t* size) {
    auto* p = const_cast<HeaderStream*>(reinterpret_cast<const HeaderStream*>(pp));
    try {
        *size = p->file->read_at(p->pos, buf, *size);
    } catch (const Failure&) {
        *size = 0;
        return SZ_ERROR_READ;
    }
    p->pos += *size;
    return SZ_OK;
}

SRes header_seek(ISeekInStreamPtr pp, Int64* pos, ESzSeek origin) {
    auto* p = const_cast<HeaderStream*>(reinterpret_cast<const HeaderStream*>(pp));
    int64_t base = origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? (int64_t)p->pos : (int64_t)p->file->size();
    const int64_t at = base + *pos;
    if (at < 0) return SZ_ERROR_PARAM;
    p->pos = (uint64_t)at;
    *pos = at;
    return SZ_OK;
}

// ---- decoding: every coder of a folder is a source that hands out its output in order ----

class Source {
public:
    virtual ~Source() = default;
    // Up to `n` bytes; fewer only at the end of the stream.
    virtual size_t read(uint8_t* out, size_t n) = 0;
};

// One packed stream of the archive.
class PackSource : public Source {
public:
    PackSource(ArchiveFile& file, uint64_t start, uint64_t size) : m_file(file), m_pos(start), m_left(size) {}
    size_t read(uint8_t* out, size_t n) override {
        n = (size_t)std::min<uint64_t>(n, m_left);
        const size_t got = n ? m_file.read_at(m_pos, out, n) : 0;
        if (got < n) throw Failure{"the archive ends early (is it cut short?)"};
        m_pos += got;
        m_left -= got;
        return got;
    }

private:
    ArchiveFile& m_file;
    uint64_t m_pos, m_left;
};

// Copy: the input, `size` bytes of it.
class CopySource : public Source {
public:
    CopySource(Source* in, uint64_t size) : m_in(in), m_left(size) {}
    size_t read(uint8_t* out, size_t n) override {
        n = (size_t)std::min<uint64_t>(n, m_left);
        const size_t got = m_in->read(out, n);
        m_left -= got;
        return got;
    }

private:
    Source* m_in;
    uint64_t m_left;
};

// LZMA or LZMA2 into a dictionary no larger than the coder's output needs.
class LzmaSource : public Source {
public:
    LzmaSource(Source* in, bool lzma2, const Byte* props, unsigned props_size, uint64_t size)
        : m_in(in), m_lzma2(lzma2), m_left(size), m_buf(buffer_size()) {
        SRes r = SZ_ERROR_UNSUPPORTED;
        if (lzma2) {
            Lzma2Dec_CONSTRUCT(&m_dec2);
            if (props_size == 1 && props[0] <= 40) {
                // The smallest dictionary that still covers the whole output.
                auto dict = [](unsigned p) -> uint64_t { return p == 40 ? 0xFFFFFFFFull : (uint64_t)(2 | (p & 1)) << (p / 2 + 11); };
                unsigned p = props[0];
                while (p > 0 && dict(p - 1) >= size) p--;
                r = Lzma2Dec_Allocate(&m_dec2, (Byte)p, &kAlloc);
                if (r == SZ_OK) Lzma2Dec_Init(&m_dec2);
            }
        } else {
            LzmaDec_CONSTRUCT(&m_dec);
            if (props_size == LZMA_PROPS_SIZE) {
                Byte p[LZMA_PROPS_SIZE];
                std::memcpy(p, props, LZMA_PROPS_SIZE);
                const uint64_t dict = std::max<uint64_t>(std::min<uint64_t>(GetUi32(p + 1), size), 1 << 12);
                SetUi32(p + 1, (UInt32)dict);
                r = LzmaDec_Allocate(&m_dec, p, LZMA_PROPS_SIZE, &kAlloc);
                if (r == SZ_OK) LzmaDec_Init(&m_dec);
            }
        }
        if (r == SZ_ERROR_MEM) throw Failure{"not enough memory for the decoder's dictionary"};
        if (r != SZ_OK) throw Failure{lzma2 ? "LZMA2 settings the app cannot unpack" : "LZMA settings the app cannot unpack"};
    }
    ~LzmaSource() override {
        if (m_lzma2)
            Lzma2Dec_Free(&m_dec2, &kAlloc);
        else
            LzmaDec_Free(&m_dec, &kAlloc);
    }

    size_t read(uint8_t* out, size_t n) override {
        n = (size_t)std::min<uint64_t>(n, m_left);
        CLzmaDec& d = m_lzma2 ? m_dec2.decoder : m_dec;
        size_t done = 0;
        while (done < n) {
            if (d.dicPos == d.dicBufSize) d.dicPos = 0;
            if (m_in_pos == m_in_size && !m_in_end) {
                m_in_size = m_in->read(m_buf.data(), m_buf.size());
                m_in_pos = 0;
                if (m_in_size < m_buf.size()) m_in_end = true;
            }
            const SizeT start = d.dicPos;
            const SizeT limit = start + std::min<SizeT>(d.dicBufSize - start, n - done);
            SizeT in_len = m_in_size - m_in_pos;
            ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
            const SRes r = m_lzma2 ? Lzma2Dec_DecodeToDic(&m_dec2, limit, m_buf.data() + m_in_pos, &in_len, LZMA_FINISH_ANY, &status)
                                   : LzmaDec_DecodeToDic(&m_dec, limit, m_buf.data() + m_in_pos, &in_len, LZMA_FINISH_ANY, &status);
            m_in_pos += in_len;
            const size_t got = d.dicPos - start;
            std::memcpy(out + done, d.dic + start, got);
            done += got;
            m_left -= got;
            if (r != SZ_OK) throw Failure{"the archive's data is damaged"};
            if (got == 0 && in_len == 0) {
                if (status == LZMA_STATUS_FINISHED_WITH_MARK) throw Failure{"the archive's data ends before its files do"};
                if (m_in_pos < m_in_size || m_in_end) throw Failure{"the archive's data is damaged or cut short"};
            }
        }
        return done;
    }

private:
    Source* m_in;
    bool m_lzma2;
    uint64_t m_left;
    std::vector<uint8_t> m_buf;
    size_t m_in_pos = 0, m_in_size = 0;
    bool m_in_end = false;
    CLzmaDec m_dec;
    CLzma2Dec m_dec2;
};

// The x86 branch filter (BCJ): converts in place and carries the last bytes of each chunk it
// could not convert yet into the next.
class BcjSource : public Source {
public:
    explicit BcjSource(Source* in) : m_in(in), m_buf(buffer_size()) {}
    size_t read(uint8_t* out, size_t n) override {
        size_t done = 0;
        while (done < n) {
            if (m_start < m_conv) {
                const size_t k = std::min(m_conv - m_start, n - done);
                std::memcpy(out + done, m_buf.data() + m_start, k);
                m_start += k;
                done += k;
                continue;
            }
            if (m_in_end && m_start == m_filled) break;
            std::memmove(m_buf.data(), m_buf.data() + m_start, m_filled - m_start);
            m_filled -= m_start;
            m_start = m_conv = 0;
            if (!m_in_end) {
                const size_t want = m_buf.size() - m_filled;
                const size_t got = m_in->read(m_buf.data() + m_filled, want);
                if (got < want) m_in_end = true;
                m_filled += got;
            }
            Byte* end = z7_BranchConvSt_X86_Dec(m_buf.data(), m_filled, m_pc, &m_state);
            const size_t processed = (size_t)(end - m_buf.data());
            m_pc += (UInt32)processed;
            m_conv = m_in_end ? m_filled : processed; // the stream's last bytes stay as they are
        }
        return done;
    }

private:
    Source* m_in;
    std::vector<uint8_t> m_buf;
    size_t m_start = 0, m_conv = 0, m_filled = 0;
    bool m_in_end = false;
    UInt32 m_pc = 0;
    UInt32 m_state = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
};

// BCJ2: the x86 code from its four streams (main, call, jump and the range coder's).
class Bcj2Source : public Source {
public:
    Bcj2Source(Source* main, Source* call, Source* jump, Source* rc, uint64_t size) : m_in{main, call, jump, rc}, m_left(size) {
        for (unsigned i = 0; i < BCJ2_NUM_STREAMS; i++) {
            size_t n = buffer_size();
            if (BCJ2_IS_32BIT_STREAM(i)) n &= ~(size_t)3; // whole 32-bit values
            m_buf[i].resize(n);
            m_dec.bufs[i] = m_dec.lims[i] = m_buf[i].data();
        }
        Bcj2Dec_Init(&m_dec);
    }
    size_t read(uint8_t* out, size_t n) override {
        n = (size_t)std::min<uint64_t>(n, m_left);
        m_dec.dest = out;
        m_dec.destLim = out + n;
        for (;;) {
            if (Bcj2Dec_Decode(&m_dec) != SZ_OK) throw Failure{"the archive's data is damaged"};
            if (m_dec.dest == m_dec.destLim || m_dec.state >= BCJ2_NUM_STREAMS) break;
            const unsigned s = m_dec.state; // the stream it ran out of
            const size_t got = m_in[s]->read(m_buf[s].data(), m_buf[s].size());
            if (BCJ2_IS_32BIT_STREAM(s) && (got & 3) != 0) throw Failure{"the archive's data is damaged"};
            m_dec.bufs[s] = m_buf[s].data();
            m_dec.lims[s] = m_buf[s].data() + got;
            if (got == 0) break;
        }
        const size_t done = (size_t)(m_dec.dest - out);
        m_left -= done;
        return done;
    }

private:
    Source* m_in[BCJ2_NUM_STREAMS];
    uint64_t m_left;
    std::vector<uint8_t> m_buf[BCJ2_NUM_STREAMS];
    CBcj2Dec m_dec;
};

std::string hex(UInt32 v) {
    char b[16];
    std::snprintf(b, sizeof b, "%X", (unsigned)v);
    return b;
}

// The decoders of one folder (a solid block), wired as its bonds say.
class FolderDecoder {
public:
    FolderDecoder(const CSzArEx& db, UInt32 folder, ArchiveFile& file) : m_db(db), m_folder(folder), m_file(file) {
        const CSzAr& ar = db.db;
        const Byte* data = ar.CodersData + ar.FoCodersOffsets[folder];
        CSzData sd = {data, ar.FoCodersOffsets[folder + 1] - ar.FoCodersOffsets[folder]};
        if (SzGetNextFolderItem(&m_f, &sd) != SZ_OK) throw Failure{"a block of the archive has damaged settings"};
        m_props = data;
        UInt32 first = 0;
        for (UInt32 c = 0; c < m_f.NumCoders; c++) {
            m_first_in[c] = first;
            first += m_f.Coders[c].NumStreams;
        }
        m_top = build(m_f.UnpackStream, 0);
    }
    Source& top() { return *m_top; }

private:
    Source* own(std::unique_ptr<Source> s) {
        m_owned.push_back(std::move(s));
        return m_owned.back().get();
    }

    // The source feeding the coder input `in`: another coder's output, or a packed stream.
    Source* input(UInt32 in, int depth) {
        for (UInt32 b = 0; b < m_f.NumBonds; b++)
            if (m_f.Bonds[b].InIndex == in) return build(m_f.Bonds[b].OutIndex, depth + 1);
        const CSzAr& ar = m_db.db;
        for (UInt32 k = 0; k < m_f.NumPackStreams; k++) {
            if (m_f.PackStreams[k] != in) continue;
            const UInt32 pi = ar.FoStartPackStreamIndex[m_folder] + k;
            const uint64_t start = m_db.dataPos + ar.PackPositions[pi];
            const uint64_t size = ar.PackPositions[pi + 1] - ar.PackPositions[pi];
            return own(std::make_unique<PackSource>(m_file, start, size));
        }
        throw Failure{"a block of the archive has damaged settings"};
    }

    Source* build(UInt32 c, int depth) {
        if (c >= m_f.NumCoders || depth > (int)SZ_NUM_CODERS_IN_FOLDER_MAX) throw Failure{"a block of the archive has damaged settings"};
        const CSzCoderInfo& coder = m_f.Coders[c];
        const uint64_t size = m_db.db.CoderUnpackSizes[m_db.db.FoToCoderUnpackSizes[m_folder] + c];
        const Byte* props = m_props + coder.PropsOffset;
        const UInt32 first = m_first_in[c];
        if (coder.MethodID == kBcj2 && coder.NumStreams == 4) {
            Source* in[4];
            for (UInt32 k = 0; k < 4; k++) in[k] = input(first + k, depth);
            return own(std::make_unique<Bcj2Source>(in[0], in[1], in[2], in[3], size));
        }
        if (coder.NumStreams != 1) throw Failure{"the archive uses a method the app cannot unpack (" + hex(coder.MethodID) + ")"};
        switch (coder.MethodID) {
        case kCopy: return own(std::make_unique<CopySource>(input(first, depth), size));
        case kLzma: return own(std::make_unique<LzmaSource>(input(first, depth), false, props, coder.PropsSize, size));
        case kLzma2: return own(std::make_unique<LzmaSource>(input(first, depth), true, props, coder.PropsSize, size));
        case kBcj:
            if (coder.PropsSize != 0) break;
            return own(std::make_unique<BcjSource>(input(first, depth)));
        default: break;
        }
        throw Failure{"the archive uses a method the app cannot unpack (" + hex(coder.MethodID) + ")"};
    }

    const CSzArEx& m_db;
    UInt32 m_folder;
    ArchiveFile& m_file;
    CSzFolder m_f = {};
    const Byte* m_props = nullptr;
    UInt32 m_first_in[SZ_NUM_CODERS_IN_FOLDER_MAX] = {};
    std::vector<std::unique_ptr<Source>> m_owned;
    Source* m_top = nullptr;
};

// ---- names ----

std::string entry_name(const CSzArEx& db, UInt32 i) {
    const size_t len = SzArEx_GetFileNameUtf16(&db, i, nullptr); // with the closing 0
    std::vector<UInt16> w(len ? len : 1);
    SzArEx_GetFileNameUtf16(&db, i, w.data());
    std::string s;
    for (size_t k = 0; k + 1 < len; k++) {
        uint32_t c = w[k];
        if (c >= 0xD800 && c < 0xDC00 && k + 2 < len && w[k + 1] >= 0xDC00 && w[k + 1] < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + (w[k + 1] - 0xDC00);
            k++;
        } else if (c >= 0xD800 && c < 0xE000) {
            c = 0xFFFD;
        }
        if (c < 0x80) {
            s += (char)c;
        } else if (c < 0x800) {
            s += (char)(0xC0 | (c >> 6));
            s += (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            s += (char)(0xE0 | (c >> 12));
            s += (char)(0x80 | ((c >> 6) & 0x3F));
            s += (char)(0x80 | (c & 0x3F));
        } else {
            s += (char)(0xF0 | (c >> 18));
            s += (char)(0x80 | ((c >> 12) & 0x3F));
            s += (char)(0x80 | ((c >> 6) & 0x3F));
            s += (char)(0x80 | (c & 0x3F));
        }
    }
    return s;
}

std::string generic(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

bool reserved_name(const std::string& part) {
    std::string base = part.substr(0, part.find('.'));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    std::transform(base.begin(), base.end(), base.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL" || base == "CONIN$" || base == "CONOUT$") return true;
    return base.size() == 4 && (base.rfind("COM", 0) == 0 || base.rfind("LPT", 0) == 0) && base[3] >= '0' && base[3] <= '9';
}

SRes open_archive(CSzArEx* db, ArchiveFile& file, std::vector<Byte>& look_buf) {
    HeaderStream hs;
    hs.vt.Read = header_read;
    hs.vt.Seek = header_seek;
    hs.file = &file;
    hs.pos = 0;
    CLookToRead2 look;
    LookToRead2_CreateVTable(&look, False);
    look.buf = look_buf.data();
    look.bufSize = look_buf.size();
    look.realStream = &hs.vt;
    LookToRead2_INIT(&look);
    return SzArEx_Open(db, &look.vt, &kAlloc, &kAlloc);
}

std::string open_error(SRes r) {
    switch (r) {
    case SZ_ERROR_NO_ARCHIVE: return "not a 7z archive";
    case SZ_ERROR_UNSUPPORTED: return "the archive uses a format the app cannot unpack";
    case SZ_ERROR_MEM: return "not enough memory to read the archive's list of files";
    case SZ_ERROR_READ: return "cannot read the archive";
    default: return "the archive's list of files is damaged (error " + std::to_string(r) + ")";
    }
}

struct ArchiveDb {
    CSzArEx db;
    ArchiveDb() { SzArEx_Init(&db); }
    ~ArchiveDb() { SzArEx_Free(&db, &kAlloc); }
};

} // namespace

void set_unpack_buffer_size(size_t bytes) { g_buffer_size = bytes ? bytes : (1 << 20); }

void set_unpack_tick_interval(int ms) { g_tick_ms = ms < 0 ? 100 : ms; }

EntryPath archive_entry_path(const std::string& name, int strip, std::string* rel) {
    rel->clear();
    if (name.empty() || name[0] == '/' || name[0] == '\\') return EntryPath::Unsafe;
    std::vector<std::string> parts;
    size_t at = 0;
    for (;;) {
        const size_t end = name.find_first_of("/\\", at);
        parts.push_back(name.substr(at, end == std::string::npos ? std::string::npos : end - at));
        if (end == std::string::npos) break;
        at = end + 1;
    }
    for (const std::string& p : parts) {
        if (p.empty() || p == "." || p == ".." || reserved_name(p)) return EntryPath::Unsafe;
        for (unsigned char c : p)
            if (c < 0x20 || c == ':' || c == '<' || c == '>' || c == '"' || c == '|' || c == '?' || c == '*') return EntryPath::Unsafe;
    }
    if ((int)parts.size() <= std::max(strip, 0)) return EntryPath::Skip;
    for (size_t i = (size_t)std::max(strip, 0); i < parts.size(); i++) {
        if (!rel->empty()) *rel += '/';
        *rel += parts[i];
    }
    return EntryPath::Ok;
}

UnpackOutcome unpack_archive(const fs::path& archive, const fs::path& dest, int strip, const std::vector<std::string>& members,
                             const std::atomic<bool>& cancel, const std::function<void()>& tick, int timeout_seconds) {
    static std::once_flag crc_table;
    std::call_once(crc_table, [] { CrcGenerateTable(); });

    using clock = std::chrono::steady_clock;
    const auto deadline = clock::now() + std::chrono::seconds(std::max(0, timeout_seconds));
    const auto tick_every = std::chrono::milliseconds(g_tick_ms.load());
    auto last_tick = clock::now();
    auto poll = [&] {
        if (cancel) throw Stopped{true};
        const auto now = clock::now();
        if (now >= deadline) throw Stopped{false};
        if (tick && now - last_tick >= tick_every) {
            last_tick = now;
            tick();
        }
    };

    UnpackOutcome out;
    try {
        poll();
        ArchiveFile file;
        if (!file.open(archive)) return {false, false, "cannot open " + path_utf8(archive)};
        ArchiveDb a;
        std::vector<Byte> look_buf(1 << 18);
        const SRes r = open_archive(&a.db, file, look_buf);
        if (r != SZ_OK) return {false, false, path_utf8(archive.filename()) + ": " + open_error(r)};
        const CSzArEx& db = a.db;

        // What goes where, every path checked before anything is written.
        std::vector<std::string> rel(db.NumFiles);
        std::vector<char> wanted(db.NumFiles, 0);
        std::vector<char> found(members.size(), 0);
        for (UInt32 i = 0; i < db.NumFiles; i++) {
            const std::string name = entry_name(db, i);
            const std::string g = generic(name);
            bool take = members.empty();
            for (size_t m = 0; m < members.size(); m++) {
                const std::string mg = generic(members[m]);
                if (g == mg || (g.size() > mg.size() && g.compare(0, mg.size(), mg) == 0 && g[mg.size()] == '/')) {
                    take = true;
                    found[m] = 1;
                }
            }
            if (!take) continue;
            switch (archive_entry_path(name, strip, &rel[i])) {
            case EntryPath::Unsafe: return {false, false, "the archive holds a path that is not safe to unpack: " + name};
            case EntryPath::Skip: break;
            case EntryPath::Ok: wanted[i] = 1; break;
            }
        }
        for (size_t m = 0; m < members.size(); m++)
            if (!found[m]) return {false, false, members[m] + ": not in the archive"};

        std::error_code ec;
        auto make_dirs = [&](const fs::path& d) {
            fs::create_directories(long_form(d), ec);
            if (ec) throw Failure{"cannot create " + path_utf8(d) + ": " + ec.message()};
        };
        auto target = [&](UInt32 i) { return dest / path_from_utf8(rel[i]); };
        auto create = [&](UInt32 i) {
            const fs::path t = target(i);
            make_dirs(t.parent_path());
            FilePtr f(open_write(t));
            if (!f) throw Failure{"cannot create " + path_utf8(t)};
            return f;
        };
        auto finish = [&](FilePtr f, UInt32 i) {
            if (std::fclose(f.release()) != 0) throw Failure{"cannot write " + path_utf8(target(i))};
        };

        // Folders, and the files with no data (they are in no block).
        std::vector<UInt32> last_wanted(db.db.NumFolders, UINT32_MAX);
        for (UInt32 i = 0; i < db.NumFiles; i++) {
            if (!wanted[i]) continue;
            const UInt32 folder = db.FileToFolder[i];
            if (SzArEx_IsDir(&db, i)) {
                make_dirs(target(i));
            } else if (folder == UINT32_MAX) {
                finish(create(i), i);
            } else {
                last_wanted[folder] = i;
            }
        }

        // Each block that holds a wanted file, decoded in order up to its last wanted file.
        std::vector<uint8_t> buf(buffer_size());
        for (UInt32 folder = 0; folder < db.db.NumFolders; folder++) {
            if (last_wanted[folder] == UINT32_MAX) continue;
            poll();
            FolderDecoder dec(db, folder, file);
            for (UInt32 i = db.FolderToFile[folder]; i <= last_wanted[folder]; i++) {
                if (db.FileToFolder[i] != folder) continue; // a folder or an empty file
                uint64_t left = SzArEx_GetFileSize(&db, i);
                FilePtr f;
                if (wanted[i]) f = create(i);
                UInt32 crc = CRC_INIT_VAL;
                while (left > 0) {
                    poll();
                    const size_t n = (size_t)std::min<uint64_t>(left, buf.size());
                    if (dec.top().read(buf.data(), n) != n) throw Failure{"the archive's data ends before its files do"};
                    left -= n;
                    if (!f) continue;
                    crc = CrcUpdate(crc, buf.data(), n);
                    if (std::fwrite(buf.data(), 1, n, f.get()) != n) throw Failure{"cannot write " + path_utf8(target(i))};
                }
                if (!f) continue;
                finish(std::move(f), i);
                if (SzBitWithVals_Check(&db.CRCs, i) && CRC_GET_DIGEST(crc) != db.CRCs.Vals[i])
                    throw Failure{entry_name(db, i) + ": its CRC-32 does not match the archive's (damaged data)"};
            }
        }
        out.ok = true;
    } catch (const Failure& f) {
        out.detail = f.detail;
    } catch (const Stopped& s) {
        if (s.cancelled) {
            out.cancelled = true;
            out.detail = "cancelled";
        } else {
            out.timed_out = true;
            out.detail = "unpacking did not finish within " + std::to_string(timeout_seconds) + " s";
        }
    } catch (const std::bad_alloc&) {
        out.detail = "not enough memory to unpack";
    }
    return out;
}

} // namespace pv::platform
