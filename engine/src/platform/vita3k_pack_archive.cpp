#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX // (archive.h brings <windows.h>: its min / max macros would take std::min)
#endif
#include "platform/vita3k_pack_archive.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <new>

#ifdef CR_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

namespace cr3::vita3k {

#ifdef CR_HAVE_LIBARCHIVE
namespace {

using Handle = std::unique_ptr<archive, decltype(&archive_read_free)>;

std::string why(archive* a) {
    const char* s = archive_error_string(a);
    return s && *s ? s : "unknown error";
}

// a path that stays inside the archive's folder: not absolute, no drive, no ".."
bool inside(const std::string& name) {
    if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos) return false;
    return ("/" + name + "/").find("/../") == std::string::npos;
}

bool ddsName(const std::string& name) {
    if (name.size() < 5) return false;
    std::string ext = name.substr(name.size() - 4);
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".dds";
}

Handle open(const std::string& path, std::string& error) {
    Handle a(archive_read_new(), &archive_read_free);
    if (!a) return error = "out of memory", Handle(nullptr, &archive_read_free);
    // (the formats a pack comes in, none of libarchive's filters: some run an outside program when a library is missing)
    archive_read_support_format_zip(a.get());
    archive_read_support_format_7zip(a.get());
    archive_read_support_format_rar(a.get());
    archive_read_support_format_rar5(a.get());
#ifdef _WIN32
    const int opened = archive_read_open_filename_w(a.get(), std::filesystem::u8path(path).wstring().c_str(), 1 << 20);
#else
    const int opened = archive_read_open_filename(a.get(), path.c_str(), 1 << 20);
#endif
    if (opened != ARCHIVE_OK) return error = why(a.get()), Handle(nullptr, &archive_read_free);
    return a;
}

// each entry in turn: f(the .dds's name and size - "" for any other -, the entry). False: stopped (f's false), or
// `error`
template <class F>
bool entries(archive* a, std::string& error, const F& f) {
    archive_entry* e = nullptr;
    int r;
    size_t listed = 0;
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        const char* n = archive_entry_pathname_utf8(e);
        if (!n) n = archive_entry_pathname(e);
        std::string name = n ? n : "";
        std::replace(name.begin(), name.end(), '\\', '/');
        while (name.compare(0, 2, "./") == 0) name.erase(0, 2);
        // (only a regular file - not a link, hard or symbolic, nor a folder - inside the archive's folder, a .dds)
        const bool dds = inside(name) && ddsName(name) && archive_entry_filetype(e) == AE_IFREG && !archive_entry_hardlink(e) &&
                         !archive_entry_symlink(e);
        if (dds && ++listed > kMaxPackEntries) return error = "it holds too many files", false;
        const int64_t size = archive_entry_size_is_set(e) ? int64_t(archive_entry_size(e)) : -1;
        if (!f(dds ? name : std::string(), size)) return true;
    }
    if (r != ARCHIVE_EOF) return error = why(a), false;
    return true;
}

class LibarchiveReader : public ArchiveReader {
public:
    explicit LibarchiveReader(std::string path) : path_(std::move(path)) {}

    bool list(std::vector<ArchiveEntry>& out, std::string& error) override {
        out.clear();
        Handle a = open(path_, error);
        if (!a) return false;
        // (the headers alone: libarchive passes over the data unread - a solid 7z's not decoded)
        return entries(a.get(), error, [&](const std::string& name, int64_t size) {
            if (!name.empty()) out.push_back({name, size < 0 ? 0 : uint64_t(size)});
            return true;
        });
    }

    bool read(const Want& want, const Got& got, std::string& error) override {
        Handle a = open(path_, error);
        if (!a) return false;
        size_t index = 0;
        bool stopped = false, failed = false;
        std::vector<uint8_t> bytes;
        const bool through = entries(a.get(), error, [&](const std::string& name, int64_t size) {
            if (name.empty()) return want(ArchiveReader::kBetween) >= 0 || !(stopped = true); // (cancelled, or all it wants read: not on through the rest)
            const size_t i = index++;
            const int w = want(i);
            if (w < 0) return !(stopped = true);
            if (w == 0) return true;
            std::string entryError;
            bytes.clear();
            if (size >= 0 && uint64_t(size) > kMaxPackEntry) entryError = "too large for a picture";
            else {
                try {
                    if (size > 0) bytes.reserve(size_t(size));
                    uint8_t buf[1 << 16];
                    for (la_ssize_t n; (n = archive_read_data(a.get(), buf, sizeof buf)) != 0;) {
                        if (n < 0) {
                            entryError = why(a.get());
                            // (past repair - the stream after it can't be read -: the archive's failure; else this entry's)
                            if (n == ARCHIVE_FATAL) return !(failed = true);
                            break;
                        }
                        if (bytes.size() + size_t(n) > kMaxPackEntry) {
                            entryError = "too large for a picture";
                            break;
                        }
                        bytes.insert(bytes.end(), buf, buf + n);
                    }
                } catch (const std::bad_alloc&) {
                    entryError = kEntryOutOfMemory;
                }
            }
            if (!entryError.empty()) bytes = std::vector<uint8_t>();
            if (!got(i, bytes, entryError)) return !(stopped = true);
            return true;
        });
        if (failed) return error = why(a.get()), false;
        return through || stopped;
    }

private:
    std::string path_;
};

} // namespace

ArchiveOpener packArchiveOpener() {
    return [](const std::string& path, std::string& error) -> std::unique_ptr<ArchiveReader> {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(std::filesystem::u8path(path), ec)) return error = "not a file", nullptr;
        return std::make_unique<LibarchiveReader>(path);
    };
}
bool packArchivesSupported() { return true; }

#else

ArchiveOpener packArchiveOpener() {
    return [](const std::string&, std::string& error) -> std::unique_ptr<ArchiveReader> {
        error = "this build can't open archives";
        return nullptr;
    };
}
bool packArchivesSupported() { return false; }

#endif

} // namespace cr3::vita3k
