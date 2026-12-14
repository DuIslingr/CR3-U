#include "assets/release.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <system_error>

#ifdef CR3_HAVE_ZLIB
#include <zlib.h>
#endif

namespace cr3 {

namespace {

namespace fs = std::filesystem;

constexpr const char* kAndroidLibrary = "lib/arm64-v8a/libcrx.so";

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

bool endsWith(const std::string& s, const std::string& sfx) {
    return s.size() >= sfx.size() && s.compare(s.size() - sfx.size(), sfx.size(), sfx) == 0;
}

bool readWhole(const std::string& path, std::vector<uint8_t>& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? size_t(n) : 0);
    const bool ok = n > 0 && std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

// the folder an archive path lies in ("." for a bare name)
std::string folderOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

std::vector<std::string> androidPackagesIn(const std::string& dir, int depth) {
    std::vector<std::string> out;
    std::error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (size_t seen = 0; it != end && !ec && seen < 100000; it.increment(ec), ++seen) {
        if (it.depth() >= depth) it.disable_recursion_pending();
        const std::string path = it->path().generic_string();
        std::error_code fileError;
        if ((endsWith(path, ".apk") || endsWith(path, ".apks") || endsWith(path, ".xapk")) && it->is_regular_file(fileError))
            out.push_back(path);
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        const auto depthA = std::count(a.begin(), a.end(), '/'), depthB = std::count(b.begin(), b.end(), '/');
        if (depthA != depthB) return depthA < depthB;
        if (endsWith(a, ".apk") != endsWith(b, ".apk")) return !endsWith(a, ".apk");
        return a < b;
    });
    return out;
}

} // namespace

std::string resolveArchive(const std::string& path) { return path; } // (Database::open finds the release in it)

// a game folder something was put in (the release's own come with a README.txt each - those
// alone, or a dot file, are none; nor the Prequel Trilogy's PCSG00457/ without CR3 in it - the other
// ports' copies, CR1-U's, CRO-U's, CR2-U's, where the game folder is shared: an AppImage's, /Applications - nor what a
// trilogy setup leaves beside it: PCSG00457.lock, the four ports' setup lock, never removed; a carry's PCSG00457.carried
// list; a promote's PCSG00457.old as PCSG00457 - nor a setup's staged copy, any port's (<name>.part, <name>.<tag>.part),
// nor one another port set aside (<name>.<tag>.old; an earlier build's untagged <name>.old but where the name is CR3's
// alone: viewer/setup.hpp's names) - CR3's own set aside (<name>.cr3.old) is its copy, put back by the next setup)
static bool ownOld(const std::string& n) { // (`n` lower-cased, a <name>.old)
    const auto ends = [&](const std::string& s, const char* t) { const size_t k = std::strlen(t); return s.size() >= k && s.compare(s.size() - k, k, t) == 0; };
    if (ends(n, ".cr3.old")) return true;
    const std::string b = n.substr(0, n.size() - 4);
    // (an earlier build's: the Vita id's, the iOS app's, a file of the Android package's - main.cpp's cr3SetupGame)
    return b == "pcsg00500" || (b.compare(0, 11, "chaosrings3") == 0 && ends(b, ".app")) ||
           (b.find("com.square_enix.chaosrings3gp") != std::string::npos && (ends(b, ".obb") || ends(b, ".apk") || ends(b, ".apks") || ends(b, ".xapk")));
}
static bool holdsCopy(const std::string& dir) {
    std::error_code ec;
    for (const fs::directory_entry& e : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        std::string n = e.path().filename().string();
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::error_code fe;
        // (a promote's PCSG00457.old - cut short, PCSG00457 itself gone - read as PCSG00457: a copy where CR3's in it, put back by the next setup)
        if ((n == "pcsg00457" || n == "pcsg00457.old") && e.is_directory(fe) && !fs::exists(e.path() / "CR3", fe) && !fs::exists(e.path() / "CR3.self", fe)) continue;
        if (n == "pcsg00457.lock" || n == "pcsg00457.carried") continue;
        const bool part = n.size() > 5 && n.compare(n.size() - 5, 5, ".part") == 0, old = n.size() > 4 && n.compare(n.size() - 4, 4, ".old") == 0;
        if (part || (old && n != "pcsg00457.old" && !ownOld(n))) continue;
        if (n != "readme.txt" && !n.empty() && n[0] != '.') return true;
    }
    return false;
}

// a folder with a release in it, a few folders down at most: a CRDB.*.mvgl, Android's main.*.mvgl, an OBB or an
// .apk / .apks / .xapk, each a file (an older place's name alone - a "data" folder in the home folder, a
// double-click's working folder - is no copy)
static bool holdsRelease(const std::string& dir) {
    std::error_code ec;
    if (fs::is_regular_file(dir, ec)) return true; // (an archive given by its own name)
    size_t seen = 0;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end && !ec && seen < 20000; it.increment(ec), ++seen) {
        if (it.depth() >= 4) it.disable_recursion_pending();
        std::string n = it->path().filename().string();
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        const auto ends = [&](const char* t) { const size_t k = std::strlen(t); return n.size() >= k && n.compare(n.size() - k, k, t) == 0; };
        std::error_code fe;
        if ((((n.compare(0, 5, "crdb.") == 0 || n.compare(0, 5, "main.") == 0) && ends(".mvgl")) || ends(".obb") || ends(".apks") || ends(".apk") ||
             ends(".xapk")) && it->is_regular_file(fe))
            return true;
    }
    return false;
}

std::string defaultArchive(const std::vector<std::string>& places) {
    std::error_code ec;
    if (const char* env = std::getenv("CR3_DATA"); env && *env) return env;
    // vita/, then android/, then ios/ in each game folder - the first with a copy in it
    // (Database::open finds the release under it, however deep) -, then the older places
    for (const char* kind : {"vita", "android", "ios"})
        for (std::string base : places) {
            if (base.empty()) continue;
            if (base.back() != '/' && base.back() != '\\') base += '/';
            if (fs::is_directory(base + kind, ec) && holdsCopy(base + kind)) return base + kind;
        }
    for (std::string base : places) {
        if (base.empty()) continue;
        if (base.back() != '/' && base.back() != '\\') base += '/';
        for (const char* sub : {"ipad", "PCSG00500", "PCSG00457", "ChaosRings3_FINAL_ENG.app", "Payload", "data"}) {
            const std::string a = base + sub;
            if (fs::exists(a, ec) && holdsRelease(a)) return a;
        }
    }
    return {};
}

std::string defaultArchive(const std::string& baseDir) { return defaultArchive(std::vector<std::string>{baseDir}); }

namespace {
bool seekAt(std::FILE* f, uint64_t at) {
#ifdef _WIN32
    return _fseeki64(f, int64_t(at), SEEK_SET) == 0;
#else
    return fseeko(f, off_t(at), SEEK_SET) == 0;
#endif
}
uint64_t sizeOf(std::FILE* f) {
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END);
    return uint64_t(_ftelli64(f));
#else
    fseeko(f, 0, SEEK_END);
    return uint64_t(ftello(f));
#endif
}
struct ZipItem {
    std::string name;
    uint16_t method = 0;
    uint32_t packed = 0, unpacked = 0, crc = 0;
    uint64_t data = 0; // (in the host file)
};
// the entries of a zip at `base` (`size` long) in its host file - an .apks' APKs are zips stored in it
bool zipItems(std::FILE* f, uint64_t base, uint64_t size, std::vector<ZipItem>& out) {
    out.clear();
    const uint64_t tail = std::min<uint64_t>(size, 0x10000 + 22); // (the end record: its comment at most 65535 bytes)
    std::vector<uint8_t> t(static_cast<size_t>(tail));
    if (t.size() < 22 || !seekAt(f, base + size - tail) || std::fread(t.data(), 1, t.size(), f) != t.size()) return false;
    size_t end = t.size() - 22 + 1;
    while (end-- > 0)
        if (le32(&t[end]) == 0x06054b50) break;
    if (end == size_t(-1)) return false;
    const uint32_t count = le16(&t[end + 10]), dirSize = le32(&t[end + 12]), dirOffset = le32(&t[end + 16]);
    if (dirOffset > size || dirSize > size - dirOffset) return false; // (the directory past the zip's end: before its room is made)
    std::vector<uint8_t> d(dirSize);
    if (!seekAt(f, base + dirOffset) || std::fread(d.data(), 1, d.size(), f) != d.size()) return false;
    for (size_t p = 0, k = 0; k < count && p + 46 <= d.size(); ++k) {
        if (le32(&d[p]) != 0x02014b50) break;
        ZipItem e;
        e.method = le16(&d[p + 10]);
        e.crc = le32(&d[p + 16]), e.packed = le32(&d[p + 20]), e.unpacked = le32(&d[p + 24]);
        const uint16_t nameLen = le16(&d[p + 28]), extraLen = le16(&d[p + 30]), commentLen = le16(&d[p + 32]);
        const uint32_t local = le32(&d[p + 42]);
        e.name.assign(reinterpret_cast<const char*>(&d[p + 46]), std::min<size_t>(nameLen, d.size() - p - 46));
        p += 46 + size_t(nameLen) + extraLen + commentLen;
        uint8_t h[30];
        if (!seekAt(f, base + local) || std::fread(h, 1, sizeof h, f) != sizeof h || le32(h) != 0x04034b50) continue;
        e.data = base + local + 30 + le16(h + 26) + le16(h + 28);
        if (e.data > base + size || e.packed > base + size - e.data) continue; // (its data past the zip's end: readItem's room never made)
        out.push_back(std::move(e));
    }
    return true;
}
bool readItem(std::FILE* f, const ZipItem& e, std::vector<uint8_t>& out, std::string* error) {
    std::vector<uint8_t> raw(e.packed);
    if (!seekAt(f, e.data) || std::fread(raw.data(), 1, raw.size(), f) != raw.size()) return fail(error, e.name + ": truncated");
    if (e.method == 0) return out = std::move(raw), true;
    if (e.method != 8) return fail(error, e.name + ": compressed in a way not read here");
#ifdef CR3_HAVE_ZLIB
    out.assign(e.unpacked, 0);
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return fail(error, "zlib could not start");
    z.next_in = raw.data(), z.avail_in = uInt(raw.size());
    z.next_out = out.data(), z.avail_out = uInt(out.size());
    const int r = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if (r != Z_STREAM_END || z.total_out != e.unpacked) return fail(error, e.name + ": does not inflate");
    return true;
#else
    return fail(error, e.name + ": deflated (built without zlib)");
#endif
}
} // namespace

bool readZipEntry(const std::string& zip, const std::string& name, std::vector<uint8_t>& out, std::string* error) {
    std::FILE* f = std::fopen(zip.c_str(), "rb");
    if (!f) return fail(error, zip + ": cannot open");
    std::vector<ZipItem> items;
    const bool listed = zipItems(f, 0, sizeOf(f), items);
    bool found = false, ok = false;
    for (const ZipItem& e : items)
        if (e.name == name) {
            found = true, ok = readItem(f, e, out, error);
            break;
        }
    std::fclose(f);
    if (!listed) return fail(error, zip + ": not a zip");
    return found ? ok : fail(error, zip + ": no " + name);
}

namespace {
bool readFromAndroidApk(const std::string& apk, const std::string& name, std::vector<uint8_t>& out) {
    std::FILE* f = std::fopen(apk.c_str(), "rb");
    if (!f) return false;
    std::vector<ZipItem> entries;
    bool ok = false;
    if (zipItems(f, 0, sizeOf(f), entries) && std::any_of(entries.begin(), entries.end(),
            [](const ZipItem& e) { return e.name == kAndroidLibrary; })) {
        const auto item = std::find_if(entries.begin(), entries.end(), [&](const ZipItem& e) { return e.name == name; });
        if (item != entries.end()) ok = readItem(f, *item, out, nullptr);
    }
    std::fclose(f);
    return ok;
}

// `name` from the game's own APK inside an .apks / .xapk (stored there, as they are): the APK with
// the game's library, its entry read in place. One packed in it (deflated: APKPure's .xapk) is read
// from its copy Database::open unpacked into unpacked/ beside the bundle, if that's whole and that member's
bool readFromBundle(const std::string& bundle, const std::string& name, std::vector<uint8_t>& out) {
    std::FILE* f = std::fopen(bundle.c_str(), "rb");
    if (!f) return false;
    std::vector<ZipItem> apks;
    bool ok = false;
    if (zipItems(f, 0, sizeOf(f), apks))
        for (const ZipItem& a : apks) {
            if (a.name.size() < 4 || a.name.compare(a.name.size() - 4, 4, ".apk") != 0) continue;
            if (a.method != 0 || a.packed != a.unpacked) {
                std::vector<std::string> names;
                for (const ZipItem& m : apks) names.push_back(m.name);
                const std::string in = unpackedApkName(a.name, names), copy = folderOf(bundle) + "/unpacked/" + in;
                if (a.method == 8 && !in.empty() && unpackedCopyMatches(copy, bundle, a.crc, a.packed, a.unpacked) &&
                    readFromAndroidApk(copy, name, out)) {
                    ok = true;
                    break;
                }
                continue;
            }
            std::vector<ZipItem> in;
            if (!zipItems(f, a.data, a.packed, in)) continue;
            const bool game = std::any_of(in.begin(), in.end(), [](const ZipItem& e) { return e.name == kAndroidLibrary; });
            if (!game) continue;
            for (const ZipItem& e : in)
                if (e.name == name) {
                    ok = readItem(f, e, out, nullptr);
                    break;
                }
            if (ok) break;
        }
    std::fclose(f);
    return ok;
}
} // namespace

namespace {
std::string stampText(const std::string& bundle, uint32_t crc, uint64_t packed, uint64_t size) {
    char line[64];
    std::snprintf(line, sizeof line, "%08x %llu %llu\n", unsigned(crc), static_cast<unsigned long long>(packed),
                  static_cast<unsigned long long>(size));
    return std::string("CR3-U unpacked 1\n") + line + fs::u8path(bundle).filename().u8string() + "\n";
}
} // namespace

bool stampUnpackedCopy(const std::string& copy, const std::string& bundle, uint32_t crc, uint64_t packed, uint64_t size) {
    const std::string stamp = copy + ".stamp", part = stamp + ".part", text = stampText(bundle, crc, packed, size);
    std::FILE* o = std::fopen(part.c_str(), "wb");
    if (!o) return false;
    bool ok = std::fwrite(text.data(), 1, text.size(), o) == text.size();
    ok = std::fclose(o) == 0 && ok;
    std::error_code ec;
    if (ok) fs::rename(part, stamp, ec), ok = !ec;
    if (!ok) fs::remove(part, ec);
    return ok;
}

std::string unpackedApkName(const std::string& member, const std::vector<std::string>& members) {
    auto fileName = [](const std::string& n) {
        const size_t slash = n.find_last_of("/\\");
        return slash == std::string::npos ? n : n.substr(slash + 1);
    };
    auto lowered = [](std::string n) {
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return n;
    };
    const std::string own = lowered(fileName(member));
    size_t sharing = 0; // (APKs of that file name - a case-blind file system's copy is one for "Base.apk" and "base.apk")
    for (const std::string& m : members) {
        const std::string n = lowered(fileName(m));
        sharing += n == own && n.size() >= 4 && n.compare(n.size() - 4, 4, ".apk") == 0;
    }
    if (sharing <= 1) { // (its file name alone - a drive's "C:base.apk" too would leave unpacked/: none)
        const std::string n = fileName(member);
        return n.empty() || n == "." || n == ".." || n.find(':') != std::string::npos ? std::string() : n;
    }
    std::string path;
    for (size_t from = 0;;) {
        const size_t to = member.find_first_of("/\\", from);
        const std::string part = member.substr(from, to == std::string::npos ? std::string::npos : to - from);
        if (part.empty() || part == "." || part == ".." || part.find(':') != std::string::npos) return {};
        path += (path.empty() ? "" : "/") + part;
        if (to == std::string::npos) return path;
        from = to + 1;
    }
}

bool unpackedCopyMatches(const std::string& copy, const std::string& bundle, uint32_t crc, uint64_t packed, uint64_t size) {
    std::error_code ec;
    if (!fs::is_regular_file(copy, ec) || fs::file_size(copy, ec) != size || ec) return false;
    const std::string want = stampText(bundle, crc, packed, size);
    if (std::FILE* s = std::fopen((copy + ".stamp").c_str(), "rb")) {
        char buf[1024];
        const size_t n = std::fread(buf, 1, sizeof buf, s);
        std::fclose(s);
        if (std::string(buf, n) == want) return true;
    }
#ifdef CR3_HAVE_ZLIB
    // (no stamp, or another's - an older start's copy, another bundle's of that name -: the copy's own bytes, once)
    std::FILE* f = std::fopen(copy.c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> buf(1 << 20);
    uLong c = crc32(0L, Z_NULL, 0);
    uint64_t total = 0;
    for (size_t n; (n = std::fread(buf.data(), 1, buf.size(), f)) > 0; total += n) c = crc32(c, buf.data(), uInt(n));
    const bool read = !std::ferror(f);
    std::fclose(f);
    if (!read || total != size || uint32_t(c) != crc) return false;
    stampUnpackedCopy(copy, bundle, crc, packed, size); // (if it can't be written: checked again next time)
    return true;
#else
    return false;
#endif
}

bool androidFile(const std::string& archivePath, const std::string& name, std::vector<uint8_t>& out, std::string* from) {
    // (the folder given - android/, as a start finds it -, else the given file's)
    std::error_code ec;
    std::string dir = resolveArchive(archivePath);
    const bool isDirectory = fs::is_directory(dir, ec);
    if (isDirectory) {
        while (dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    } else dir = folderOf(dir);
    for (const std::string& p : {dir + "/" + name, dir + "/extracted/" + name})
        if (readWhole(p, out)) {
            if (from) *from = p;
            return true;
        }
    auto readPackage = [&](const std::string& path) {
        const bool ok = endsWith(path, ".apk") ? readFromAndroidApk(path, name, out) : readFromBundle(path, name, out);
        if (ok && from) *from = path + ":" + name;
        return ok;
    };
    if (!isDirectory && (endsWith(archivePath, ".apk") || endsWith(archivePath, ".apks") || endsWith(archivePath, ".xapk")) &&
        readPackage(archivePath)) return true;
    // (a bundle given by its name holds the release's APKs itself: never another bundle's library
    // instead. An .apk given may be a base.apk whose library is in a split beside it - those looked at)
    if (!isDirectory && (endsWith(archivePath, ".apks") || endsWith(archivePath, ".xapk"))) return false;
    // Database::open also finds packages below the release folder, including unpacked split APKs.
    for (const std::string& path : androidPackagesIn(dir, isDirectory ? 8 : 1))
        if (path != archivePath && readPackage(path)) return true;
    return false;
}

namespace {
// the table in a 32-bit executable: its four figure names' strings, then four words pointing at
// them (the same distances apart: the pointers' base less the file's, the delta), the 544
// pointers before them the lines
bool findStaffRoll(const std::vector<uint8_t>& b, std::vector<std::string>& lines, std::string* figures) {
    static const char* const kNames[4] = {"end2_BG", "end1_BG", "end3_BG", "end4_BG"};
    auto find = [&](const char* s) -> int64_t {
        const size_t n = std::strlen(s) + 1;
        for (size_t o = 0; o + n <= b.size(); ++o)
            if (std::memcmp(&b[o], s, n) == 0 && (o == 0 || b[o - 1] == 0)) return int64_t(o);
        return -1;
    };
    int64_t at[4];
    for (int k = 0; k < 4; ++k)
        if ((at[k] = find(kNames[k])) < 0) return false;
    auto word = [&](size_t o) { return uint32_t(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | uint32_t(b[o + 3]) << 24); };
    for (size_t o = 544 * 4; o + 16 <= b.size(); o += 4) {
        const int64_t delta = int64_t(word(o)) - at[0];
        bool ok = true;
        for (int k = 1; k < 4 && ok; ++k) ok = int64_t(word(o + 4 * size_t(k))) - at[k] == delta;
        if (!ok) continue;
        // (a run of words that only looks so: not every one a string - each one ended by a 0 inside
        // the binary, a line no longer than a credit's, the whole roll no more than one; the lines
        // kept from an earlier run untouched until one has passed)
        constexpr size_t kLine = 1024, kRoll = 1 << 20;
        std::vector<std::string> found;
        size_t total = 0;
        for (size_t i = 0; i < 544 && ok; ++i) {
            const int64_t s = int64_t(word(o - 544 * 4 + 4 * i)) - delta;
            if (s < 0 || size_t(s) >= b.size()) {
                ok = false;
                break;
            }
            const uint8_t* at = &b[size_t(s)];
            const void* nul = std::memchr(at, 0, std::min(b.size() - size_t(s), kLine + 1));
            const size_t len = nul ? size_t(static_cast<const uint8_t*>(nul) - at) : kLine + 1;
            if (len > kLine || (total += len) > kRoll) {
                ok = false;
                break;
            }
            found.emplace_back(reinterpret_cast<const char*>(at), len);
        }
        if (!ok) continue;
        lines = std::move(found);
        if (figures)
            for (int k = 0; k < 4; ++k) figures[k] = kNames[k];
        return true;
    }
    return false;
}
} // namespace

bool releaseStaffRoll(const std::string& archivePath, const std::string& binary, std::vector<std::string>& lines, std::string figures[4]) {
    const std::string archive = resolveArchive(archivePath);
    std::vector<std::string> candidates;
    if (!binary.empty()) candidates.push_back(binary);
    for (const std::string& c : mapTableCandidates(archive)) candidates.push_back(c);
    std::vector<uint8_t> bytes;
    for (const std::string& c : candidates)
        if (readWhole(c, bytes) && findStaffRoll(bytes, lines, figures)) return true;
    return androidFile(archive, kAndroidLibrary, bytes) && findStaffRoll(bytes, lines, figures);
}

bool releaseMapTable(const std::string& archivePath, const std::string& binary, std::vector<MapInfo>& table, std::string* from) {
    const std::string archive = resolveArchive(archivePath);
    std::vector<std::string> candidates;
    if (!binary.empty()) candidates.push_back(binary);
    for (const std::string& c : mapTableCandidates(archive)) candidates.push_back(c);
    std::vector<uint8_t> bytes;
    for (const std::string& c : candidates)
        if (readWhole(c, bytes) && findMapTable(bytes, table)) {
            if (from) *from = c;
            return true;
        }
    std::string where;
    if (androidFile(archive, kAndroidLibrary, bytes, &where) && findMapTable(bytes, table)) {
        if (from) *from = where;
        return true;
    }
    return false;
}

} // namespace cr3
