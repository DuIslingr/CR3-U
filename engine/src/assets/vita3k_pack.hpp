#pragma once
// A Vita3K texture pack (a folder of .dds files named by Vita3K's own hashes, assets/dds.hpp) to HD textures
// (<hash>.png, named by the hash of the original's pixels: assets/hd_texture.hpp) - in the game, from the copy's
// own pictures in memory: tools/vita3k_pack.py's matching, its defaults, its decisions. Each original (as
// --export-textures writes it: upright) takes the pack's pictures of its shape as candidates, boxed down to an
// 8 x 8 fingerprint, then the closest to its full size; the RMS error over premultiplied RGBA, both row orders,
// look-alikes told apart where they differ, ambiguous ones left out. The arithmetic is Pillow's and NumPy's (8-bit
// resampling, float32 sums in their order), so the two tools reach the same decisions and write the same pixels.
//
// What a run writes in the out folder, as the Python tool does: <hash>.png (staged as <hash>.png.part, then
// renamed - never a half-written picture), vita3k_pack.csv (every original and pack file, its match),
// vita3k_pack_written.json (the pictures written: {"out", "files": {name: [size, mtime_ns]}} - a later run removes
// those its own decision no longer writes, unless changed since; while a run writes, "planned" too, and each
// picture's stamp in vita3k_pack_written.journal before it takes its name: a run cut short anyhow leaves no picture
// it can't tell its own from one changed since) and vita3k_pack.json (the totals, and the game's "state": the pack's
// listing and the copy it was converted for - an unchanged pack isn't converted again; removed before a run writes,
// recorded once it is through). Every other picture in the folder is left alone, one of the same name too. A
// cancelled or failed run removes nothing and records what it wrote: the next run finishes it - as does one that
// couldn't read a picture it might read another time (out of memory, a file that couldn't be opened): its matches
// unknown, nothing removed on their account. One conversion into a folder at a time (vita3k_pack.lock).

#include "assets/image.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cr3 {
class Database;
}
namespace cr3::vita3k {

// ---- Pillow's 8-bit pixel arithmetic (tests; the converter's own)
void premultiply(uint8_t* rgba, size_t pixels);   // RGBA -> RGBa
void unpremultiply(uint8_t* rgba, size_t pixels); // RGBa -> RGBA
// Image.resize((ow, oh), BOX / LANCZOS) of 4 channels taken as they are (an "RGBa" image's)
std::vector<uint8_t> resizeBox(const uint8_t* rgba, int w, int h, int ow, int oh);
std::vector<uint8_t> resizeLanczos(const uint8_t* rgba, int w, int h, int ow, int oh);
// NumPy's float32 sum of a contiguous array (pairwise, its blocks of 8 and 128)
float numpySum(const float* a, size_t n);

// ---- the pack
// A pack: a folder of .dds files - in folders of their own or not - and/or the archives (.zip, .7z, .rar) they were
// downloaded in, dropped in as they are; or one archive. Its .dds files are read once to match them and once more to
// write what matched (an archive's in its own order, front to back: a solid 7z can't be read any other way), never
// unpacked to disk. An archive's files are named by their path in it, the one folder they all sit in left out
// ("PCSG00500/Genes/x.dds": "Genes/x.dds"); with more than one archive, or loose files beside one, each archive's
// prefixed with its own name ("pack.7z/Genes/x.dds").
struct PackFile {
    std::string rel; // its path in the pack's folder, '/' between folders (the archive itself: the folder's archive)
    uint64_t size = 0;
    int64_t mtimeNs = 0;
    bool archive = false; // (a .zip, .7z or .rar: its .dds inside)
};
// `path` a folder: every .dds and archive in it and its subfolders (any case), sorted by path; an archive file: it alone
std::vector<PackFile> listPack(const std::string& path);
bool isPackArchive(const std::string& name); // (.zip, .7z, .rar: by its extension)
// The state's key: the pack's files and archives (names, sizes, times) and the copy's pictures (`originalsKey`) - an
// archive's by its own size and time, not opened
std::string stateKey(const std::vector<PackFile>& files, const std::string& originalsKey);
// The pack converted already, for this copy (the out folder's vita3k_pack.json says so)
bool upToDate(const std::string& outDir, const std::string& key);

// An archive's .dds, read through a reader the program supplies (libarchive: platform/vita3k_pack_archive.hpp - the
// core library has none). Entries are counted in the archive's order, the .dds files alone - regular files inside
// the archive's folder: no absolute path, drive or "..", no links
struct ArchiveEntry {
    std::string name; // its path in the archive, '/' between folders
    uint64_t size = 0;
};
class ArchiveReader {
public:
    static constexpr size_t kBetween = size_t(-1); // (`want`'s index between entries - the archive's other files -: -1 stops)
    virtual ~ArchiveReader() = default;
    // the .dds entries; false (and `error`) if the archive can't be read
    virtual bool list(std::vector<ArchiveEntry>& out, std::string& error) = 0;
    // from the front, in order: each entry `want` says 1 to read whole (`bytes`; or an `entryError` - too large,
    // damaged, kEntryOutOfMemory) and hands to `got`, which returns false to stop; 0 passes it over, -1 stops. Between
    // entries - the archive's other files, each passed over (a solid block's decoded) - it is asked too, with kBetween:
    // -1 stops there. False (and `error`) if the archive can't be read through; stopped: true
    using Want = std::function<int(size_t index)>;
    using Got = std::function<bool(size_t index, std::vector<uint8_t>& bytes, const std::string& entryError)>;
    virtual bool read(const Want& want, const Got& got, std::string& error) = 0;
};
inline constexpr const char* kEntryOutOfMemory = "out of memory"; // (an entry's error: it may read another time)
// opens an archive for reading (null: it can't be - `error` says why)
using ArchiveOpener = std::function<std::unique_ptr<ArchiveReader>(const std::string& path, std::string& error)>;

// ---- converting
struct Originals {
    size_t count = 0;
    // the i-th of the copy's pictures, decoded as the game decodes it (assets/image.hpp's decodeImg); false:
    // unreadable. Called from several threads at once
    std::function<bool(size_t, Image&)> decode;
    std::string key; // what tells this copy's pictures from another's (part of the state's key)
};

// The copy's pictures as --export-textures exports them and a pack is matched against: images\*.img and images_eng\*.img
// (the mobile releases' English), by name, each read the game's way (the active language's overlay over the
// release's). Its key: the entries and where they're read from (a loose file's stamp too), not read
Originals gamePictures(const Database& db);
std::vector<std::string> gameTextureNames(const Database& db);

enum class Stage { Originals, Matching, Settling, Writing };
struct Progress {
    Stage stage = Stage::Originals;
    size_t done = 0, total = 0; // in this stage
    double fraction = 0;        // 0 .. 1 of the whole run
};

struct Options {
    int threads = 0;        // 0: defaultThreads()
    size_t cacheBytes = 0;  // the originals' pixels kept between pack files (0: a default for the system)
    std::string matchesLog; // (developers: each pack file's comparisons as JSON lines, as the tool's _matches.jsonl)
    ArchiveOpener openArchive; // (an archive in the pack: read through it; none - this build can't - a Failed)
    size_t queueBytes = 0;     // (an archive's files read ahead of the workers, at most: 0 a default for the system)
};
// A worker per core but one, at most 8; a phone's at most 3, half its cores
int defaultThreads();

struct Summary {
    size_t originals = 0, packFiles = 0, unreadable = 0;
    size_t matched = 0, ambiguous = 0, unmatched = 0, same = 0; // (same: the original itself - not written)
    size_t written = 0, failed = 0, removed = 0, kept = 0;      // (kept: another picture where one would go, or changed since)
    size_t packUsed = 0, packUnmatched = 0;
    bool flipped = false;
    double seconds = 0;
    std::string error; // Failed's reason
};

enum class Outcome { NoPack, UpToDate, Converted, Cancelled, Failed };

// The pack in `packDir` into `outDir` (made if need be). `progress` is called on the calling thread, about every
// 50 ms, as the workers go; false cancels (the workers stop after the file each is on)
Outcome convert(const std::string& packDir, const std::string& outDir, const Originals& originals, const Options& options,
                const std::function<bool(const Progress&)>& progress, Summary& summary);

} // namespace cr3::vita3k
