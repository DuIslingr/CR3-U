#include "assets/mvgl.hpp"
#include "assets/release.hpp"
#ifdef CR3_HAVE_ZLIB
#include <zlib.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <functional>
#include <set>
#include <system_error>

namespace cr3 {

bool gWideAnimations = false;

namespace {

namespace fs = std::filesystem;

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

bool fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}

// (archives past 2 GB: the Android .apks is 2.3 GB)
bool seek64(std::FILE* f, uint64_t at) {
#ifdef _WIN32
    return _fseeki64(f, int64_t(at), SEEK_SET) == 0;
#else
    return fseeko(f, off_t(at), SEEK_SET) == 0;
#endif
}

uint64_t fileSize(std::FILE* f) {
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END);
    return uint64_t(_ftelli64(f));
#else
    fseeko(f, 0, SEEK_END);
    return uint64_t(ftello(f));
#endif
}

bool endsWith(const std::string& s, const char* sfx) {
    const size_t n = std::strlen(sfx);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + i])) != sfx[i]) return false;
    return true;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isMainName(const std::string& name) {
    std::string n = name.substr(name.find_last_of("/\\") == std::string::npos ? 0 : name.find_last_of("/\\") + 1);
    n = lower(n);
    return n.compare(0, 5, "main.") == 0 && endsWith(n, ".android.mvgl");
}

// A zip's entries (`base`: where the zip starts in its host file; the offsets are the data's there)
struct ZipEntry {
    std::string name;
    uint64_t data = 0;
    uint32_t size = 0, packed = 0, crc = 0;
    uint16_t method = 0;
};

bool zipEntries(std::FILE* f, uint64_t base, uint64_t size, std::vector<ZipEntry>& out) {
    out.clear();
    const uint64_t tail = std::min<uint64_t>(size, 0x10000 + 22);
    std::vector<uint8_t> t(static_cast<size_t>(tail));
    if (t.size() < 22 || !seek64(f, base + size - tail) || std::fread(t.data(), 1, t.size(), f) != t.size()) return false;
    size_t end = t.size() - 22 + 1;
    while (end-- > 0)
        if (le32(&t[end]) == 0x06054b50) break;
    if (end == size_t(-1)) return false;
    const uint32_t count = le16(&t[end + 10]), dirSize = le32(&t[end + 12]), dirOffset = le32(&t[end + 16]);
    if (dirOffset > size || dirSize > size - dirOffset) return false; // (the directory past the zip's end: before its room is made)
    std::vector<uint8_t> d(dirSize);
    if (!seek64(f, base + dirOffset) || std::fread(d.data(), 1, d.size(), f) != d.size()) return false;
    for (size_t p = 0, k = 0; k < count && p + 46 <= d.size(); ++k) {
        if (le32(&d[p]) != 0x02014b50) break;
        ZipEntry e;
        e.method = le16(&d[p + 10]);
        e.crc = le32(&d[p + 16]), e.packed = le32(&d[p + 20]), e.size = le32(&d[p + 24]);
        const uint16_t nameLen = le16(&d[p + 28]), extraLen = le16(&d[p + 30]), commentLen = le16(&d[p + 32]);
        const uint32_t local = le32(&d[p + 42]);
        e.name.assign(reinterpret_cast<const char*>(&d[p + 46]), std::min<size_t>(nameLen, d.size() - p - 46));
        p += 46 + size_t(nameLen) + extraLen + commentLen;
        uint8_t h[30];
        if (!seek64(f, base + local) || std::fread(h, 1, sizeof h, f) != sizeof h || le32(h) != 0x04034b50) continue;
        e.data = base + local + 30 + le16(h + 26) + le16(h + 28);
        if (e.data > base + size || e.packed > base + size - e.data) continue; // (its data past the zip's end)
        out.push_back(std::move(e));
    }
    return true;
}

// the .mvgl files a zip holds stored - and those in the zips it holds stored (an .apks: its
// base.apk; an APK: assets/main.*.android.mvgl), as (offset, name, length: its reads kept in the member)
struct Stored {
    uint64_t at, size;
    std::string name;
};
void storedArchives(std::FILE* f, uint64_t base, uint64_t size, int depth, std::vector<Stored>& out) {
    std::vector<ZipEntry> es;
    if (!zipEntries(f, base, size, es)) return;
    for (const ZipEntry& e : es) {
        if (e.method != 0 || e.size != e.packed) continue;
        if (endsWith(e.name, ".mvgl")) {
            // (one too short for an MDB1's header - an empty one - is none: its size 0 would be read as "to the host file's
            // end", and the bytes after it taken for its table)
            if (e.size >= 0x14) out.push_back({e.data, e.size, e.name});
        }
        else if (depth > 0 && (endsWith(e.name, ".apk") || endsWith(e.name, ".zip") || e.name == "data"))
            storedArchives(f, e.data, e.size, depth - 1, out);
    }
}

// the asset packs a zip holds deflated (a repacked .apks: its split APK's stored `data` zip, the
// packs' CRDB{bgm,voice,se,mov}.android.mvgl in it compressed), through the zips it holds stored
void packedArchives(std::FILE* f, uint64_t base, uint64_t size, int depth, std::vector<ZipEntry>& out) {
    std::vector<ZipEntry> es;
    if (!zipEntries(f, base, size, es)) return;
    for (const ZipEntry& e : es) {
        if (e.method == 8 && endsWith(e.name, ".android.mvgl") && !isMainName(e.name)) out.push_back(e);
        else if (e.method == 0 && e.size == e.packed && depth > 0 && (endsWith(e.name, ".apk") || endsWith(e.name, ".zip") || e.name == "data"))
            packedArchives(f, e.data, e.size, depth - 1, out);
    }
}

// one inflated to `to` (by way of to.part: a cut-off unpacking is never taken for a whole one; `checkCrc`:
// nor one whose bytes aren't the member's CRC-32)
bool inflateTo(std::FILE* f, const ZipEntry& e, const fs::path& to, const std::function<void(uint64_t)>& onWritten = {},
               bool checkCrc = false) {
#ifdef CR3_HAVE_ZLIB
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    const fs::path part = to.string() + ".part";
    std::FILE* o = std::fopen(part.string().c_str(), "wb");
    if (!o) return false;
    z_stream s{};
    bool ok = inflateInit2(&s, -MAX_WBITS) == Z_OK && seek64(f, e.data);
    std::vector<uint8_t> in(1 << 20), buf(1 << 20);
    uint64_t left = e.packed, written = 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    int r = Z_OK;
    while (ok && r != Z_STREAM_END) {
        if (s.avail_in == 0 && left > 0) {
            const size_t n = size_t(std::min<uint64_t>(left, in.size()));
            ok = std::fread(in.data(), 1, n, f) == n;
            s.next_in = in.data(), s.avail_in = uInt(n), left -= n;
        }
        s.next_out = buf.data(), s.avail_out = uInt(buf.size());
        r = inflate(&s, Z_NO_FLUSH);
        ok = ok && (r == Z_OK || r == Z_STREAM_END) && !(r == Z_OK && s.avail_in == 0 && left == 0 && s.avail_out != 0);
        const size_t got = buf.size() - s.avail_out;
        ok = ok && got <= e.size - written; // (more than its declared size: not written, never taken)
        ok = ok && std::fwrite(buf.data(), 1, got, o) == got;
        if (checkCrc && got) crc = crc32(crc, buf.data(), uInt(got));
        written += got;
        if (onWritten && got) onWritten(written);
    }
    inflateEnd(&s);
    ok = std::fclose(o) == 0 && ok && written == e.size && (!checkCrc || uint32_t(crc) == e.crc);
    // (the old copy's stamp gone before these bytes take its place - or they don't: a stamp left over them, the
    // stamping after this failing or cut short, would vouch for a member they aren't. With none they are CRC-checked)
    if (ok) fs::remove(to.string() + ".stamp", ec), ok = !ec;
    if (ok) fs::rename(part, to, ec), ok = !ec;
    if (!ok) fs::remove(part, ec);
    return ok;
#else
    (void)f, (void)e, (void)to, (void)onWritten, (void)checkCrc;
    return false;
#endif
}

// the files under `dir` (at most `depth` folders down), sorted
std::vector<std::string> walk(const fs::path& dir, int depth) {
    std::vector<std::string> out;
    std::error_code ec;
    std::function<void(const fs::path&, int)> go = [&](const fs::path& d, int left) {
        for (const fs::directory_entry& e : fs::directory_iterator(d, fs::directory_options::skip_permission_denied, ec)) {
            if (e.is_directory(ec)) {
                if (left > 0) go(e.path(), left - 1);
            } else if (e.is_regular_file(ec)) {
                out.push_back(e.path().string());
            }
            if (out.size() > 100000) return;
        }
    };
    go(dir, depth);
    std::sort(out.begin(), out.end());
    return out;
}

std::string baseName(const std::string& p) { return fs::path(p).filename().string(); }

// Which archive a name in several is read from (Cr3ResourceManager::ResolveDBName, iOS 0x1000e6698 / Vita
// 0x8128d8c2: the first that has it, its list sorted by name backwards - FUN_1000e7dac, strcmp(b, a)): the
// highest name's - CRDBmap_t02's before CRDBboot's, whose t0209, d0304, d0405 and d0704 are the title's (asked for
// with its name: Database::find) and some of the menus' figures older -, the main CRDB last. The name without its suffix, as the game sorts it
std::string archiveRank(const std::string& path) {
    const std::string n = lower(baseName(path));
    return n.substr(0, n.find('.'));
}

// an area's own file's archive ("t0209f.geom": crdbmap_t02; "" not an area's), where the release's one
// archive (Android's) doesn't say
std::string areaArchive(const std::string& key) {
    if (key.size() < 5 || !(key[0] == 'd' || key[0] == 't' || key[0] == 'e')) return "";
    for (size_t i = 1; i < 5; ++i)
        if (key[i] < '0' || key[i] > '9') return "";
    return "crdbmap_" + key.substr(0, 3);
}

// a release's main archive among `files` (opened first: it must open, and says which release)
bool isMain(const std::string& path) {
    const std::string n = lower(baseName(path));
    return n == "crdb.ios.mvgl" || n == "crdb.psp2.mvgl" || (n.compare(0, 5, "main.") == 0 && endsWith(n, ".android.mvgl"));
}

// under another game's folder of the Prequel Trilogy (its PCSG00457 holds CR1/, CRO/, CR2/ beside
// CR3/; the add-ons DIESEL1000ADDCON, DIESELOM00ADDCON, DIESEL2000ADDCON are theirs) - its own
// CRDB.psp2.mvgl too, never this game's. Only the folders below `dir`, the one searched, count
bool otherGame(const std::string& path, const std::string& dir) {
    for (const fs::path& part : fs::path(path).lexically_relative(dir).parent_path()) {
        const std::string n = lower(part.string());
        if (n == "cr1" || n == "cro" || n == "cr2" || n == "diesel1000addcon" || n == "dieselom00addcon" || n == "diesel2000addcon")
            return true;
    }
    return false;
}

} // namespace

bool undoboz(const uint8_t* in, size_t inSize, std::vector<uint8_t>& out) {
    if (inSize < 3) return false;
    const unsigned attr = in[0];
    const unsigned width = ((attr >> 3) & 7) + 1; // the size fields' bytes: 1, 2, 4
    if (width > 4 || inSize < 1 + 2 * width) return false;
    uint32_t size = 0, packed = 0;
    for (unsigned i = 0; i < width; ++i) size |= uint32_t(in[1 + i]) << (8 * i), packed |= uint32_t(in[1 + width + i]) << (8 * i);
    if (packed > inSize) return false;
    size_t p = 1 + 2 * width;
    out.clear();
    if (attr & 0x80) { // stored
        if (p + size > inSize) return false;
        out.assign(in + p, in + p + size);
        return true;
    }
    out.reserve(std::min<size_t>(size, inSize * 65)); // (a header's size, not trusted past what the data can make: 258 bytes a 4-byte match)
    // match forms by the word's low 3 bits: mask, offset shift, length mask, length shift, bytes
    static const struct { uint32_t mask; uint8_t offShift, lenMask, lenShift, bytes; } kMatch[8] = {
        {0xff, 2, 0, 0, 1}, {0xffff, 2, 0, 0, 2}, {0xffff, 6, 15, 2, 2}, {0xffffff, 8, 31, 3, 3},
        {0xff, 2, 0, 0, 1}, {0xffff, 2, 0, 0, 2}, {0xffff, 6, 15, 2, 2}, {0xffffffff, 11, 255, 3, 4},
    };
    uint32_t control = 1;
    while (out.size() < size) {
        if (control == 1) { // 31 flags a word; the top set bit marks its end
            if (p + 4 > inSize) return false;
            control = le32(in + p);
            p += 4;
        }
        if ((control & 1) == 0) {
            if (p >= inSize) return false;
            out.push_back(in[p++]);
        } else {
            uint8_t w4[4] = {};
            std::memcpy(w4, in + p, std::min<size_t>(4, inSize - p));
            const uint32_t w = le32(w4);
            const auto& m = kMatch[w & 7];
            const size_t back = (w & m.mask) >> m.offShift; // from the output's end (no - 1)
            const size_t length = ((w >> m.lenShift) & m.lenMask) + 3;
            p += m.bytes;
            if (p > inSize || back == 0 || back > out.size()) return false; // (0: no byte to copy - out[out.size()])
            const size_t src = out.size() - back;
            for (size_t k = 0; k < length; ++k) out.push_back(out[src + k]); // (may overlap itself)
        }
        control >>= 1;
    }
    out.resize(size);
    return true;
}

// ---- MvglFile

MvglFile::~MvglFile() { close(); }

void MvglFile::close() {
    if (file_) std::fclose(file_);
    file_ = nullptr;
    entries_.clear();
    path_.clear();
}

bool MvglFile::open(const std::string& path, std::string* error, uint64_t base, uint64_t size) {
    close();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return fail(error, path + ": cannot open");
    // (its end: the zip member's, else the file's - the table and the entries' bytes inside it)
    const uint64_t hostEnd = fileSize(f);
    const uint64_t end = size && base <= hostEnd && size <= hostEnd - base ? base + size : hostEnd;
    uint8_t h[0x14];
    if (!seek64(f, base) || std::fread(h, 1, sizeof h, f) != sizeof h || std::memcmp(h, "MDB1", 4) != 0) {
        std::fclose(f);
        return fail(error, path + ": not an MDB1 archive (an encrypted Vita dump? install it first)");
    }
    const uint32_t trees = le16(h + 4), names = le16(h + 6), datas = le32(h + 8), dataStart = le32(h + 12);
    const uint64_t tableSize = uint64_t(trees) * 8 + uint64_t(names) * 64 + uint64_t(datas) * 12;
    if (base > end || end - base < sizeof h || tableSize > end - base - sizeof h) { // (before its room is made: a count no archive has)
        std::fclose(f);
        return fail(error, path + ": truncated table");
    }
    std::vector<uint8_t> t(static_cast<size_t>(tableSize));
    if (std::fread(t.data(), 1, t.size(), f) != t.size()) {
        std::fclose(f);
        return fail(error, path + ": truncated table");
    }
    const uint8_t* tree = t.data();
    const uint8_t* nameTab = tree + size_t(trees) * 8;
    const uint8_t* dataTab = nameTab + size_t(names) * 64;
    for (uint32_t i = 0; i < trees && i < names; ++i) {
        const uint16_t id = le16(tree + 8 * i + 2);
        if (id == 0xffff || id >= datas) continue; // the trie's root
        const char* ext = reinterpret_cast<const char*>(nameTab + 64 * i);
        const char* nm = ext + 4;
        std::string e(ext, strnlen(ext, 4)), n(nm, strnlen(nm, 60));
        while (!e.empty() && e.back() == ' ') e.pop_back(); // ("img ", "nut ")
        Entry en;
        en.name = e.empty() ? n : n + "." + e;
        en.offset = base + dataStart + le32(dataTab + 12 * id);
        en.size = le32(dataTab + 12 * id + 4);
        en.stored = le32(dataTab + 12 * id + 8);
        entries_.push_back(std::move(en));
    }
    file_ = f;
    path_ = path;
    end_ = end;
    return true;
}

bool MvglFile::read(const Entry& e, std::vector<uint8_t>& out, std::string* error) const {
    if (!file_) return fail(error, "no archive");
    if (e.offset > end_ || e.stored > end_ - e.offset) return fail(error, e.name + ": past the archive's end"); // (another member's bytes, or none)
    std::vector<uint8_t> raw(e.stored);
    if (!seek64(file_, e.offset) || std::fread(raw.data(), 1, raw.size(), file_) != raw.size())
        return fail(error, e.name + ": cannot read");
    if (e.stored == e.size) {
        out = std::move(raw);
        return true;
    }
    if (!undoboz(raw.data(), raw.size(), out) || out.size() != e.size) return fail(error, e.name + ": bad doboz data");
    return true;
}

// ---- Database

std::string Database::key(const std::string& name) {
    std::string k = name;
    for (char& c : k) c = c == '/' ? '\\' : char(std::tolower(static_cast<unsigned char>(c)));
    return k;
}

const char* Database::kindName() const {
    switch (kind_) {
    case Kind::Ios: return "iOS";
    case Kind::Android: return "Android";
    case Kind::Vita: return "Vita";
    default: return "none";
    }
}

void Database::close() {
    if (setWide_) gWideAnimations = wideBefore_, setWide_ = false;
    aliases_.clear();
    kind_ = Kind::None;
    path_.clear(), root_.clear();
    files_.clear();
    loose_.clear(), unpackFailed_.clear();
    entries_.clear(), overlays_.clear();
    hidden_.clear(), hiddenByName_.clear();
    byName_.clear();
    edits_.clear();
    activeOverlay_ = -1;
}

bool Database::addArchive(const std::string& path, uint64_t base, bool overlay, std::string* error, uint64_t size) {
    auto f = std::make_unique<MvglFile>();
    if (!f->open(path, error, base, size)) return false;
    const int16_t index = int16_t(files_.size());
    if (overlay && overlays_.empty()) return false;
    auto& list = overlay ? overlays_.back().entries : entries_;
    auto& names = overlay ? overlays_.back().byName : byName_;
    const std::string rank = archiveRank(path);
    for (const MvglFile::Entry& e : f->entries()) {
        const std::string k = key(e.name);
        auto hide = [&] { // (kept by its archive's name. Over Android's one archive too: a Vita translation's title cameras are for its CRDBboot's maps)
            auto& hidden = overlay ? overlays_.back().hidden : hidden_;
            (overlay ? overlays_.back().hiddenByName : hiddenByName_).emplace(rank + "\\" + k, hidden.size());
            hidden.push_back({e.name, e.offset, e.size, e.stored, index, overlay});
        };
        if (names.count(k)) { // (the first archive's: they're added in the game's order - archiveRank)
            hide();
            continue;
        }
        if (overlay) { // (a translation's archives stand in for the release's of their names: a file the release has in one
                       // the game looks in before - and the translation leaves alone - is that one's, not CRDBboot's)
            const auto it = byName_.find(k);
            const int16_t from = it == byName_.end() ? int16_t(-1) : entries_[it->second].file;
            if (from >= 0) {
                const std::string home = kind_ == Kind::Android ? areaArchive(k) : archiveRank(files_[size_t(from)]->path());
                if (home > rank && !overlays_.back().archives.count(home)) {
                    hide();
                    continue;
                }
            }
        }
        names[k] = list.size();
        list.push_back({e.name, e.offset, e.size, e.stored, index, overlay});
    }
    files_.push_back(std::move(f));
    return true;
}

void Database::addLoose(const std::string& path, const std::string& name, bool overlay) {
    std::error_code ec;
    const uint64_t size = fs::file_size(path, ec);
    if (ec || size > 0xffffffffu || (overlay && overlays_.empty())) return;
    auto& list = overlay ? overlays_.back().entries : entries_;
    auto& names = overlay ? overlays_.back().byName : byName_;
    const std::string k = key(name);
    if (names.count(k)) return;
    names[k] = list.size();
    list.push_back({name, loose_.size(), uint32_t(size), uint32_t(size), -1, overlay});
    loose_.push_back(path);
}

bool Database::open(const std::string& path, std::string* error) {
    close();
    std::error_code ec;
    if (!fs::exists(path, ec)) return fail(error, path + ": not found");
    path_ = path;

    // an .apk / .apks: its stored archives in place (the asset packs inside an .apks are deflated:
    // those need unpacking - a folder with them beside the .apk)
    const bool zip = fs::is_regular_file(path, ec) &&
                     (endsWith(path, ".apk") || endsWith(path, ".apks") || endsWith(path, ".xapk") || endsWith(path, ".zip"));
    std::string dir = zip || fs::is_regular_file(path, ec) ? fs::path(path).parent_path().string() : path;
    if (dir.empty()) dir = ".";

    struct Archive {
        std::string path;
        uint64_t base = 0, size = 0; // (a zip member's: where, how long; 0, 0 a file of its own)
    };
    std::vector<Archive> archives;
    std::vector<std::string> files = walk(dir, zip ? 0 : 8);
    if (zip) files = {path};
    files.erase(std::remove_if(files.begin(), files.end(), [&](const std::string& f) { return otherGame(f, dir); }), files.end());
    // an .apks / .xapk that holds its APKs compressed (as some tools pack one - APKPure's .xapk): nothing
    // in them can be read in place, so each is unpacked once into unpacked/ beside it (about 2.3 GB for
    // the 1.1.3 release) and read as APKs beside it are - the base.apk the main archive's, a split's
    // the asset packs
    {
        std::vector<std::string> unpacked;
        // (a bundle's unpacked/ listed as its own copies alone - those taken or unpacked now -: an APK left there by an
        // earlier layout - two same-named APKs' one copy, unpacked/base.apk, before each had its own -, by another
        // bundle once there, or a copy whose unpacking failed, isn't found by the walk as if it were the release's)
        auto norm = [](const fs::path& p) { return p.lexically_normal().generic_string(); };
        std::vector<std::string> ownedDirs;
        std::set<std::string> owned;
        for (const std::string& f : files) {
            if (!(endsWith(f, ".apks") || endsWith(f, ".xapk"))) continue;
            std::FILE* zf = std::fopen(f.c_str(), "rb");
            if (!zf) continue;
            std::vector<ZipEntry> es;
            if (zipEntries(zf, 0, fileSize(zf), es)) {
                // (each APK its own copy - two of one file name in the bundle, a/base.apk and b/base.apk, under their
                // paths: unpackedApkName, as release.cpp's reads find them -, so what's found there before any is unpacked
                // still holds when it's used. One whose path would leave unpacked/ isn't unpacked)
                std::vector<std::string> names;
                for (const ZipEntry& e : es) names.push_back(e.name);
                std::vector<fs::path> target(es.size());
                std::set<std::string> taken; // (a name listed twice: its first entry's)
                for (size_t k = 0; k < es.size(); ++k) {
                    const std::string in = unpackedApkName(es[k].name, names);
                    if (es[k].method == 8 && endsWith(es[k].name, ".apk") && !in.empty() && taken.insert(lower(in)).second)
                        target[k] = fs::path(f).parent_path() / "unpacked" / fs::path(in);
                }
                if (std::any_of(target.begin(), target.end(), [](const fs::path& t) { return !t.empty(); }))
                    ownedDirs.push_back(norm(fs::path(f).parent_path() / "unpacked") + "/");
                // (a copy there is taken only if it is this member: its size and its stamp - or, with none or
                // another's, its CRC-32 once -; unpackedCopyMatches, release.cpp's reads' too)
                std::vector<char> have(es.size(), 0);
                uint64_t total = 0, done = 0; // (the progress: of the APKs still to unpack)
                for (size_t k = 0; k < es.size(); ++k)
                    if (!target[k].empty() && !(have[k] = unpackedCopyMatches(target[k].string(), f, es[k].crc, es[k].packed, es[k].size)))
                        total += es[k].size;
                for (size_t k = 0; k < es.size(); ++k) {
                    const ZipEntry& e = es[k];
                    if (target[k].empty()) continue;
                    const fs::path to = target[k];
                    if (!have[k]) {
                        const std::string name = baseName(e.name);
                        auto told = [&](uint64_t n) {
                            if (unpackProgress_ && total) unpackProgress_(name, double(done + n) / double(total));
                        };
                        told(0);
                        const bool ok = inflateTo(zf, e, to, told, true);
                        done += e.size;
                        if (!ok) {
                            unpackFailed_.push_back(name);
                            continue;
                        }
                        stampUnpackedCopy(to.string(), f, e.crc, e.packed, e.size); // (if it can't be: CRC-checked next time)
                    }
                    owned.insert(norm(to));
                    if (std::find(files.begin(), files.end(), to.string()) == files.end()) unpacked.push_back(to.string());
                }
            }
            std::fclose(zf);
        }
        files.erase(std::remove_if(files.begin(), files.end(),
                                   [&](const std::string& f) {
                                       const std::string n = norm(f);
                                       return endsWith(f, ".apk") && !owned.count(n) &&
                                              std::any_of(ownedDirs.begin(), ownedDirs.end(),
                                                          [&](const std::string& d) { return n.compare(0, d.size(), d) == 0; });
                                   }),
                    files.end());
        files.insert(files.end(), unpacked.begin(), unpacked.end());
    }
    // which release: the main archive found nearest the top decides
    std::string main;
    size_t mainDepth = size_t(-1);
    for (const std::string& f : files) {
        if (!isMain(f)) continue;
        const size_t depth = size_t(std::count(f.begin(), f.end(), '/') + std::count(f.begin(), f.end(), '\\'));
        if (depth < mainDepth) main = f, mainDepth = depth;
    }
    std::vector<Stored> inZip;
    std::string zipPath;
    if (main.empty()) { // (an .apk / .apks given - a .zip given by its own name too -, or beside the asset packs)
        for (const std::string& f : files) {
            if (!(endsWith(f, ".apk") || endsWith(f, ".apks") || endsWith(f, ".xapk") || (zip && endsWith(f, ".zip")))) continue;
            std::FILE* zf = std::fopen(f.c_str(), "rb");
            if (!zf) continue;
            std::vector<Stored> found;
            storedArchives(zf, 0, fileSize(zf), 2, found);
            std::fclose(zf);
            for (const Stored& st : found)
                if (isMain(st.name)) {
                    inZip = found, zipPath = f;
                    break;
                }
            if (!zipPath.empty()) break;
        }
        if (zipPath.empty()) return fail(error, path + ": no Chaos Rings III data (CRDB.ios.mvgl, CRDB.psp2.mvgl, main.*.android.mvgl) found");
    }

    const std::string mainName = lower(baseName(main.empty() ? std::string("main.android.mvgl") : main));
    if (endsWith(mainName, ".ios.mvgl")) kind_ = Kind::Ios;
    else if (endsWith(mainName, ".psp2.mvgl")) kind_ = Kind::Vita;
    else kind_ = Kind::Android;

    if (!main.empty()) {
        // iOS / Vita: the main archive's folder is the release's (the Vita's subfolders bgm/, se/,
        // voice/<x>/ in it); Android: the folder given, its asset packs anywhere under it
        root_ = kind_ == Kind::Android ? dir : fs::path(main).parent_path().string();
        const char* suffix = kind_ == Kind::Ios ? ".ios.mvgl" : kind_ == Kind::Vita ? ".psp2.mvgl" : ".android.mvgl";
        archives.push_back({main, 0, 0});
        for (const std::string& f : kind_ == Kind::Android ? files : walk(root_, 3))
            if (f != main && endsWith(f, suffix)) archives.push_back({f, 0, 0});
    } else {
        root_ = dir;
        for (const Stored& st : inZip)
            if (isMain(st.name)) archives.insert(archives.begin(), Archive{zipPath, st.at, st.size});
            else archives.push_back({zipPath, st.at, st.size});
        // the other APKs beside it - an unpacked bundle's split -: the asset packs they hold stored
        std::vector<std::string> bundles{zipPath};
        for (const std::string& f : files) {
            if (f == zipPath || !(endsWith(f, ".apk") || endsWith(f, ".apks") || endsWith(f, ".xapk"))) continue;
            bundles.push_back(f);
            std::FILE* zf = std::fopen(f.c_str(), "rb");
            if (!zf) continue;
            std::vector<Stored> found;
            storedArchives(zf, 0, fileSize(zf), 2, found);
            std::fclose(zf);
            for (const Stored& st : found)
                if (!isMain(st.name)) archives.push_back({f, st.at, st.size});
        }
        // and those any of them holds deflated: unpacked once into assetpacks/ beside it, then read as
        // unpacked ones (sound, voices, the movies and the windows' figures are theirs)
        // (the ones still to unpack first, so the progress is of them all. A copy there is taken only if it is
        // this bundle's member - its size and its stamp, or with none or another's its CRC-32 once: unpackedCopyMatches,
        // as unpacked/'s APKs are -; two bundles side by side share assetpacks/)
        struct Pending {
            std::string bundle;
            ZipEntry entry;
            fs::path to;
        };
        std::vector<Pending> pending;
        uint64_t total = 0, done = 0;
        for (const std::string& b : bundles) {
            std::FILE* zf = std::fopen(b.c_str(), "rb");
            if (!zf) continue;
            std::vector<ZipEntry> packed;
            packedArchives(zf, 0, fileSize(zf), 2, packed);
            std::fclose(zf);
            for (const ZipEntry& e : packed) {
                const fs::path to = fs::path(zipPath).parent_path() / "assetpacks" / baseName(e.name);
                if (unpackedCopyMatches(to.string(), b, e.crc, e.packed, e.size)) continue; // (unpacked before: walk below finds it)
                pending.push_back({b, e, to}), total += e.size;
            }
        }
        for (const Pending& p : pending) {
            std::FILE* zf = std::fopen(p.bundle.c_str(), "rb");
            const std::string name = baseName(p.entry.name);
            auto told = [&](uint64_t n) {
                if (unpackProgress_ && total) unpackProgress_(name, double(done + n) / double(total));
            };
            told(0);
            if (!zf || !inflateTo(zf, p.entry, p.to, told, true)) unpackFailed_.push_back(name);
            else stampUnpackedCopy(p.to.string(), p.bundle, p.entry.crc, p.entry.packed, p.entry.size); // (if it can't be: CRC-checked next time)
            if (zf) std::fclose(zf);
            done += p.entry.size;
        }
        for (const std::string& f : walk(dir, 8)) // (asset packs unpacked beside it)
            if (endsWith(f, ".android.mvgl") && !isMain(f)) archives.push_back({f, 0, 0});
    }
    // (the CRDB*'s of an iOS / Vita release, in the game's order: archiveRank. The main one stays first - no other
    // archive has a different file of a name it has -; Android's packs hold no name twice)
    if (kind_ != Kind::Android)
        std::stable_sort(archives.begin() + 1, archives.end(),
                         [](const Archive& a, const Archive& b) { return archiveRank(a.path) > archiveRank(b.path); });
    for (const Archive& a : archives) {
        std::string why;
        if (!addArchive(a.path, a.base, false, &why, a.size)) {
            if (files_.empty()) return close(), fail(error, why); // (the main one must open)
        }
    }

    // loose files: movies, subtitles, fonts
    for (const std::string& f : walk(root_, kind_ == Kind::Android ? 3 : 1)) {
        const std::string n = baseName(f), l = lower(n);
        const std::string parent = lower(fs::path(f).parent_path().filename().string());
        const bool movie = endsWith(l, ".mp4") || endsWith(l, ".srt");
        const bool font = (l.compare(0, 5, "f0001") == 0 || l.compare(0, 5, "f0002") == 0) && endsWith(l, ".bin");
        const bool vitaFont = parent == "font" && (endsWith(l, ".ttc") || endsWith(l, ".ttf") || endsWith(l, ".otf"));
        if (movie || font || vitaFont) addLoose(f, vitaFont ? "font\\" + n : n, false);
    }
    // (the layout, once it has opened: a failed open leaves the one in use)
    wideBefore_ = gWideAnimations, setWide_ = true;
    gWideAnimations = kind_ != Kind::Vita;
    return true;
}

namespace {

// A fan translation's files loose in its folder - its archives' entries taken out of them: the message files (the text the
// overlay is chosen for) directly in it, or by their folders as the archives name them (message/, images/, script/, data/,
// shaders/), a figure's files at the top. Each as (its entry's name - "message\\texts.dat" -, its path)
std::vector<std::pair<std::string, std::string>> looseOverlayFiles(const std::string& dir) {
    static const char* const kFolders[] = {"message", "images", "script", "data", "shaders"};
    static const char* const kTop[] = {".geom", ".skel", ".anim", ".name", ".sprk", ".bson"};
    std::vector<std::pair<std::string, std::string>> out; // (name, path)
    for (const std::string& f : walk(dir, 0)) { // (at the top: a message file - its text checked: a .dat that isn't one left)
        const std::string n = baseName(f);
        if (endsWith(n, ".dat")) {
            std::vector<uint8_t> head(12);
            std::FILE* in = std::fopen(f.c_str(), "rb");
            const bool read = in && std::fread(head.data(), 1, head.size(), in) == head.size();
            std::error_code ec;
            const uint64_t size = fs::file_size(f, ec);
            if (in) std::fclose(in);
            const uint32_t records = read ? le32(head.data()) : 0, strings = read ? le32(head.data() + 4) : 0, count = read ? le32(head.data() + 8) : 0;
            // (TextData's header: the records, then a u32 per language each, then the strings)
            const bool text = read && !ec && records >= 12 && strings >= records && strings <= size &&
                              (count == 0 ? strings == records // (an empty one: s450_d15_00501.dat)
                                          : (strings - records) % (4 * uint64_t(count)) == 0 && (strings - records) / (4 * uint64_t(count)) <= 8);
            if (text) out.emplace_back("message\\" + n, f);
        } else {
            for (const char* ext : kTop)
                if (endsWith(n, ext)) out.emplace_back(n, f);
        }
    }
    for (const char* folder : kFolders) {
        const fs::path sub = fs::path(dir) / folder;
        std::error_code ec;
        if (!fs::is_directory(sub, ec)) continue;
        for (const std::string& f : walk(sub, 2)) {
            std::string rel = fs::path(f).lexically_relative(dir).generic_string(); // ("message/texts.dat")
            std::replace(rel.begin(), rel.end(), '/', '\\');
            out.emplace_back(rel, f);
        }
    }
    return out;
}

} // namespace

bool Database::addOverlay(const std::string& path, std::string* error) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return fail(error, path + ": not found");
    const std::string dir = fs::is_regular_file(path, ec) ? fs::path(path).parent_path().string() : path;
    // its archives' folder: the shallowest one holding a .psp2.mvgl
    std::string at;
    size_t best = size_t(-1);
    for (const std::string& f : walk(dir, 8)) { // (8: a download's folder - extracted/rePatch/<id>/CR3/resources/ - too)
        if (!endsWith(f, ".psp2.mvgl")) continue;
        const size_t depth = size_t(std::count(f.begin(), f.end(), '/') + std::count(f.begin(), f.end(), '\\'));
        if (depth < best) best = depth, at = fs::path(f).parent_path().string();
    }
    // (and its files loose in the folder - the message files the archives hold, taken out of them: over the archives' own)
    const std::vector<std::pair<std::string, std::string>> loose = looseOverlayFiles(dir);
    if (at.empty() && loose.empty()) return fail(error, path + ": no translation archives (*.psp2.mvgl), nor its message files, in it");
    overlays_.push_back({path, {}, {}, {}, {}, {}});
    for (const auto& [name, file] : loose) addLoose(file, name, true); // (first: a name the archives have too is the loose file's)
    std::vector<std::string> files = at.empty() ? std::vector<std::string>() : walk(at, 3);
    for (const std::string& f : files)
        if (endsWith(f, ".psp2.mvgl")) overlays_.back().archives.insert(archiveRank(f));
    std::stable_sort(files.begin(), files.end(), [](const std::string& a, const std::string& b) { return archiveRank(a) > archiveRank(b); });
    for (const std::string& f : files) {
        if (endsWith(f, ".psp2.mvgl")) {
            std::string why;
            if (!addArchive(f, 0, true, &why) && error) *error = why;
        } else if (endsWith(f, ".srt") || endsWith(f, ".mp4")) {
            addLoose(f, baseName(f), true);
        } else if (fs::path(f).parent_path().filename() == "font" && (endsWith(lower(f), ".ttc") || endsWith(lower(f), ".ttf") || endsWith(lower(f), ".otf"))) {
            addLoose(f, "font\\" + baseName(f), true); // (its own font - the Spanish one's: TBGB_0KP.TTC with á, ñ, ¿, ¡ ... - over the release's)
        }
    }
    if (at.empty()) // (loose files alone: its own font, its subtitles beside them)
        for (const std::string& f : walk(dir, 1)) {
            if (endsWith(f, ".srt")) addLoose(f, baseName(f), true);
            else if (fs::path(f).parent_path().filename() == "font" && (endsWith(lower(f), ".ttc") || endsWith(lower(f), ".ttf") || endsWith(lower(f), ".otf")))
                addLoose(f, "font\\" + baseName(f), true);
        }
    if (overlays_.back().entries.empty()) {
        overlays_.pop_back();
        return fail(error, path + ": its archives hold nothing");
    }
    // (the add-ons' names made before it: its copy of a file under them too, as addAlias gives an earlier overlay's)
    Overlay& ov = overlays_.back();
    for (const auto& [name, of] : aliases_)
        if (const auto at = ov.byName.find(key(of)); at != ov.byName.end() && !ov.byName.count(key(name))) {
            Entry v = ov.entries[at->second];
            v.name = name;
            ov.byName.emplace(key(name), ov.entries.size());
            ov.entries.push_back(v);
        }
    return true;
}

const std::string& Database::overlayPath(int i) const {
    static const std::string none;
    if (i < 0) i = activeOverlay_ >= 0 ? activeOverlay_ : 0;
    return size_t(i) < overlays_.size() ? overlays_[size_t(i)].path : none;
}

const std::vector<Database::Entry>& Database::overlayEntries(size_t i) const {
    static const std::vector<Entry> none;
    return i < overlays_.size() ? overlays_[i].entries : none;
}

const Database::Entry* Database::find(const std::string& name) const {
    const std::string k = key(name);
    if (const size_t cut = k.compare(0, 4, "crdb") == 0 ? k.find('\\') : std::string::npos; cut != std::string::npos) { // (an archive's own)
        const std::string from = k.substr(0, cut);
        if (activeOverlay_ >= 0) {
            const Overlay& ov = overlays_[size_t(activeOverlay_)];
            if (const auto o = ov.hiddenByName.find(k); o != ov.hiddenByName.end()) return &ov.hidden[o->second];
            const auto o = ov.byName.find(k.substr(cut + 1));
            if (o != ov.byName.end() && ov.entries[o->second].file >= 0 && archiveRank(files_[size_t(ov.entries[o->second].file)]->path()) == from)
                return &ov.entries[o->second];
        }
        if (const auto h = hiddenByName_.find(k); h != hiddenByName_.end()) return &hidden_[h->second];
        return find(k.substr(cut + 1));
    }
    if (activeOverlay_ >= 0) {
        const Overlay& ov = overlays_[size_t(activeOverlay_)];
        const auto o = ov.byName.find(k);
        if (o != ov.byName.end()) return &ov.entries[o->second];
    }
    const auto it = byName_.find(k);
    return it == byName_.end() ? nullptr : &entries_[it->second];
}

bool Database::read(const Entry& e, std::vector<uint8_t>& out, std::string* error) const {
    const auto it = edits_.empty() ? edits_.end() : edits_.find(key(e.name));
    return readStored(e, out, error) && (it == edits_.end() || it->second(out, error));
}

bool Database::readStored(const Entry& e, std::vector<uint8_t>& out, std::string* error) const {
    if (e.file < 0) {
        if (e.offset >= loose_.size()) return fail(error, e.name + ": no such file");
        std::FILE* f = std::fopen(loose_[size_t(e.offset)].c_str(), "rb");
        if (!f) return fail(error, loose_[size_t(e.offset)] + ": cannot open");
        out.resize(e.size);
        const bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
        std::fclose(f);
        return ok || fail(error, e.name + ": cannot read");
    }
    if (size_t(e.file) >= files_.size()) return fail(error, e.name + ": no archive");
    return files_[size_t(e.file)]->read({e.name, e.offset, e.size, e.stored}, out, error);
}

bool Database::read(const std::string& name, std::vector<uint8_t>& out, std::string* error) const {
    const Entry* e = find(name);
    if (!e) return fail(error, name + ": not in the release");
    return read(*e, out, error);
}

std::string Database::sourceOf(const std::string& name) const {
    const Entry* e = find(name);
    if (!e) return {};
    if (e->file < 0) return e->offset < loose_.size() ? loose_[size_t(e->offset)] : std::string();
    return baseName(files_[size_t(e->file)]->path());
}

void Database::setEdit(const std::string& name, Edit edit) {
    if (edit) edits_[key(name)] = std::move(edit);
    else edits_.erase(key(name));
}

bool Database::addAlias(const std::string& name, const std::string& of) {
    const std::string k = key(name), o = key(of);
    if (byName_.count(k)) return false;
    for (const Overlay& ov : overlays_)
        if (ov.byName.count(k)) return false;
    const auto it = byName_.find(o);
    if (it == byName_.end()) return false;
    Entry e = entries_[it->second];
    e.name = name;
    byName_.emplace(k, entries_.size());
    entries_.push_back(e);
    for (Overlay& ov : overlays_)
        if (const auto at = ov.byName.find(o); at != ov.byName.end()) {
            Entry v = ov.entries[at->second];
            v.name = name;
            ov.byName.emplace(k, ov.entries.size());
            ov.entries.push_back(v);
        }
    aliases_.emplace_back(name, of);
    return true;
}

} // namespace cr3
