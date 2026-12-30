#pragma once
// Media.Vision's MDB1 archives (`.mvgl`, docs/FORMATS.md): a table of names and (offset, size,
// stored size); a file stored smaller than its size is doboz-compressed. CR3 splits its data over
// many: the iPhone/iPad's ~170 CRDB*.ios.mvgl, the Android release's main.<version>.android.mvgl
// (in its APK) and asset packs' CRDB{bgm,voice,se,mov}.android.mvgl, the Vita's ~236
// CR3/resources/**/CRDB*.psp2.mvgl. A Database is one release's set, looked up by name.

#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace cr3 {

// doboz (Attila Afra's LZ77 variant): `in` is a whole compressed block, header included; false
// when it is malformed or does not decode to the size its header gives
bool undoboz(const uint8_t* in, size_t inSize, std::vector<uint8_t>& out);

// One .mvgl file - on its own, or stored (uncompressed) inside a zip: `base` its first byte there,
// `size` its length (0: to the host file's end) - its table and every entry's bytes kept inside it
class MvglFile {
public:
    struct Entry {
        std::string name; // as stored, folders with '\', the extension after a '.' ("images\a.img")
        uint64_t offset = 0; // in the host file
        uint32_t size = 0, stored = 0;
    };

    MvglFile() = default;
    MvglFile(const MvglFile&) = delete;
    MvglFile& operator=(const MvglFile&) = delete;
    ~MvglFile();

    bool open(const std::string& path, std::string* error = nullptr, uint64_t base = 0, uint64_t size = 0);
    void close();
    bool isOpen() const { return file_ != nullptr; }
    const std::string& path() const { return path_; }
    const std::vector<Entry>& entries() const { return entries_; }
    bool read(const Entry& e, std::vector<uint8_t>& out, std::string* error = nullptr) const;

private:
    std::string path_;
    std::FILE* file_ = nullptr;
    uint64_t end_ = 0; // (the archive's end in the host file: no entry read past it)
    std::vector<Entry> entries_;
};

// A release's data: every archive of it, plus its loose files (movies, subtitles, fonts), each
// name once - a name in several archives the one's the game reads it from: the last by name, the main
// CRDB after them all (Cr3ResourceManager::ResolveDBName; CRDBboot has other copies of four areas and of some
// menus' figures; the title's four maps are CRDBboot's own, asked for by its name). An overlay (a fan translation's archives: the same names, translated) goes over
// them while it is active, each in its place in that order.
class Database {
public:
    enum class Kind { None, Ios, Android, Vita };
    struct Entry {
        std::string name;     // as stored ("images\a.img"); loose files by their own name ("c01.mp4")
        uint64_t offset = 0;
        uint32_t size = 0, stored = 0;
        int16_t file = -1;    // its archive; -1 a loose file (loose_ index in `offset`)
        bool overlay = false; // the overlay's
    };

    Database() = default;
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    ~Database() { close(); }

    // a release: its folder (an .app or the Payload above it; a Vita PCSG00500 / PCSG00457 folder
    // or its CR3/resources; an unpacked APK or a folder with the APK and the asset packs), one of
    // its archives, or an .apk / .apks (read in place where stored; asset packs it holds deflated - a
    // repacked .apks' - unpacked once into assetpacks/ beside it: unpackFailed() names any that couldn't be)
    bool open(const std::string& path, std::string* error = nullptr);
    void close();
    bool isOpen() const { return !files_.empty(); }
    Kind kind() const { return kind_; }
    const char* kindName() const;
    const std::string& path() const { return path_; } // what open() was given
    const std::string& root() const { return root_; } // the release's own folder (resources/, the .app)
    size_t archiveCount() const { return files_.size(); }
    const std::vector<std::string>& unpackFailed() const { return unpackFailed_; }
    // (before open(): told as a repacked .apks' asset packs are unpacked - the pack's name, 0 .. 1 of all
    // of them -; a first start's long step, ~1.3 GB, that would otherwise show nothing)
    void setUnpackProgress(std::function<void(const std::string&, double)> f) { unpackProgress_ = std::move(f); }
    const MvglFile& archive(size_t i) const { return *files_[i]; }

    // fan translations over the release (the Vita's: a rePatch folder, PCSG00500 or CR3/resources
    // under it, or the archives' folder): each its archives and loose files, kept apart - the two
    // translations ship the same files -, the active one's used in place of the release's own. Or
    // its files taken out of the archives, loose in the folder: its message files directly in it
    // (texts.dat ...), or by the archives' folders (message/, images/, script/, data/, shaders/) -
    // over the archives' entries where it has both
    bool addOverlay(const std::string& path, std::string* error = nullptr);
    bool hasOverlay() const { return !overlays_.empty(); }
    size_t overlayCount() const { return overlays_.size(); }
    void setActiveOverlay(int i) { activeOverlay_ = i >= 0 && size_t(i) < overlays_.size() ? i : -1; }
    int activeOverlay() const { return activeOverlay_; }
    void setOverlayActive(bool on) { setActiveOverlay(on ? 0 : -1); } // (the first)
    bool overlayActive() const { return activeOverlay_ >= 0; }
    // (the given one's, else the active one's, else the first's: "" none)
    const std::string& overlayPath(int i = -1) const;

    // every name once (an overlay's replace, never add)
    const std::vector<Entry>& entries() const { return entries_; }
    const std::vector<Entry>& overlayEntries(size_t i = 0) const; // (an overlay's own, active or not)
    // by name, case-insensitive, '/' or '\' alike - the overlay's first while it is active
    // ("CRDBboot/<name>": that archive's own, as the game asks for the title's maps - Cr3ResourceManager::LoadFigure's
    // third argument -, where another's is the one found by name alone; without one of its own, as by the name)
    const Entry* find(const std::string& name) const;
    bool contains(const std::string& name) const { return find(name) != nullptr; }
    bool read(const Entry& e, std::vector<uint8_t>& out, std::string* error = nullptr) const;
    bool read(const std::string& name, std::vector<uint8_t>& out, std::string* error = nullptr) const;
    // where `name` comes from: its archive's file name, or the loose file's path ("" none)
    std::string sourceOf(const std::string& name) const;

    static std::string key(const std::string& name);

    // CR3-U's add-ons (assets/addons.hpp): a file changed as it is read - the release's or the
    // overlay's (data\\item_para.mbe with the add-ons' rows) -, and a name for another's file
    // (j001b101.geom: j001b02.geom), in entries() like the rest. close() drops them.
    using Edit = std::function<bool(std::vector<uint8_t>& bytes, std::string* error)>;
    void setEdit(const std::string& name, Edit edit);
    bool addAlias(const std::string& name, const std::string& of); // (false: `of` isn't here, or `name` is)

private:
    bool addArchive(const std::string& path, uint64_t base, bool overlay, std::string* error, uint64_t size = 0);
    bool readStored(const Entry& e, std::vector<uint8_t>& out, std::string* error) const;
    void addLoose(const std::string& path, const std::string& name, bool overlay);

    Kind kind_ = Kind::None;
    std::string path_, root_;
    std::vector<std::unique_ptr<MvglFile>> files_;
    std::vector<std::string> loose_; // loose files' paths
    std::vector<std::string> unpackFailed_; // (asset packs an .apks held deflated that couldn't be unpacked)
    std::function<void(const std::string&, double)> unpackProgress_;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, size_t> byName_;
    struct Overlay {
        std::string path;
        std::vector<Entry> entries;
        std::unordered_map<std::string, size_t> byName;
        std::vector<Entry> hidden; // (as the release's hidden_)
        std::unordered_map<std::string, size_t> hiddenByName;
        std::set<std::string> archives; // (the names of the ones it ships, without the suffix, lower case)
    };
    // the files another archive's of the same name come before, by "<archive>\\<name>" (find): not in entries()
    std::vector<Entry> hidden_;
    std::unordered_map<std::string, size_t> hiddenByName_;
    std::vector<Overlay> overlays_; // (addArchive / addLoose's `overlay`: into the last)
    std::unordered_map<std::string, Edit> edits_;
    std::vector<std::pair<std::string, std::string>> aliases_; // (addAlias's: name, of - for overlays added after)
    int activeOverlay_ = -1;
    // gWideAnimations as it was before this one set it (open succeeded), put back by close()
    bool setWide_ = false, wideBefore_ = false;
};

// The release opened last is a 64-bit build's (iOS, Android): its animations' headers (EA04)
// hold their offsets one word earlier (+0x30.. where the Vita's are at +0x34..), and nothing in
// the files tells them apart. Database::open sets it once the release has opened (a failed open
// leaves it as it was), close() - its destructor's too - puts back what it was before (a release
// opened for a check while another is in use leaves that one's); Animation::parse reads it
extern bool gWideAnimations;

// The engine's code takes a release where CR2-U's took its one archive
using MvglArchive = Database;

} // namespace cr3
