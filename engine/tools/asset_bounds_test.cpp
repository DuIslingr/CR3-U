// The release's parsers on malformed input (CodeRabbit parts 5a and 5b): doboz, an MDB1 inside a zip
// member, an MP4's video and sound tables, CAF packet tables, ATRAC9 configs, Spark effects and EA04
// animations, a PVRTC texture; a Vita effect's SXD and the Field table's rows. Synthetic files built here; no game assets.
#include <algorithm>
#include "assets/image.hpp"
#include "assets/language.hpp"
#include "assets/mbe.hpp"
#include "assets/movie.hpp"
#include "assets/mvgl.hpp"
#include "assets/release.hpp"
#include "assets/skeleton.hpp"
#include "assets/spark.hpp"
#include "audio/sounddata.hpp"
#include "field/cr3field.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>
#ifdef CR3_HAVE_ZLIB
#include <zlib.h>
#endif

namespace {

using Bytes = std::vector<uint8_t>;
int problems = 0;
void check(bool ok, const char* what) {
    if (!ok) ++problems, std::fprintf(stderr, "asset bounds FAILED: %s\n", what);
}

void le16(Bytes& b, size_t at, uint32_t v) { b[at] = uint8_t(v), b[at + 1] = uint8_t(v >> 8); }
void le32(Bytes& b, size_t at, uint32_t v) {
    for (int k = 0; k < 4; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}
void addBe16(Bytes& b, uint32_t v) { b.push_back(uint8_t(v >> 8)), b.push_back(uint8_t(v)); }
void addBe32(Bytes& b, uint32_t v) {
    for (int k = 3; k >= 0; --k) b.push_back(uint8_t(v >> (8 * k)));
}
void addBe64(Bytes& b, uint64_t v) { addBe32(b, uint32_t(v >> 32)), addBe32(b, uint32_t(v)); }
void add(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }
void add(Bytes& b, const char* text) { b.insert(b.end(), text, text + std::strlen(text)); }
Bytes zeros(size_t n) { return Bytes(n, 0); }

// ---- MP4: boxes and the sample tables both readers take

Bytes box(const char* type, std::initializer_list<Bytes> parts) {
    Bytes body;
    for (const Bytes& p : parts) add(body, p);
    Bytes out;
    addBe32(out, uint32_t(8 + body.size()));
    add(out, type);
    add(out, body);
    return out;
}
Bytes fullBox(const char* type, std::initializer_list<uint32_t> words) { // (version / flags 0, then the words)
    Bytes body = zeros(4);
    for (uint32_t w : words) addBe32(body, w);
    return box(type, {body});
}
// stsc: runs of (first chunk - from 1 -, samples a chunk, description 1)
Bytes stsc(std::initializer_list<std::pair<uint32_t, uint32_t>> runs) {
    Bytes body = zeros(4);
    addBe32(body, uint32_t(runs.size()));
    for (const auto& [first, per] : runs) addBe32(body, first), addBe32(body, per), addBe32(body, 1);
    return box("stsc", {body});
}
Bytes co64(std::initializer_list<uint64_t> offsets) {
    Bytes body = zeros(4);
    addBe32(body, uint32_t(offsets.size()));
    for (uint64_t o : offsets) addBe64(body, o);
    return box("co64", {body});
}
Bytes mdhd() { // (version 0: the time scale at +12)
    Bytes body = zeros(24);
    body[15] = 30; // (30 a second)
    return box("mdhd", {body});
}
Bytes hdlr(const char* kind) {
    Bytes body = zeros(8);
    add(body, kind);
    add(body, zeros(12));
    return box("hdlr", {body});
}
// an mdat of 64 bytes first: the samples from offset 8
Bytes mdat() { return box("mdat", {Bytes(64, 0x11)}); }

// a video track's stsd: one avc1 entry - its 78 bytes of fields, an avcC with one SPS and one PPS
Bytes avcStsd() {
    Bytes avcC{1, 0x42, 0, 0x1e, 0xff, 0xe1};
    addBe16(avcC, 4), add(avcC, Bytes{0x67, 0x42, 0, 0x1e});
    avcC.push_back(1);
    addBe16(avcC, 2), add(avcC, Bytes{0x68, 0xce});
    Bytes entry;
    const Bytes config = box("avcC", {avcC});
    addBe32(entry, uint32_t(8 + 78 + config.size()));
    add(entry, "avc1");
    Bytes fields = zeros(78);
    fields[24] = 0, fields[25] = 16, fields[26] = 0, fields[27] = 16; // (16 x 16)
    add(entry, fields);
    add(entry, config);
    Bytes body = zeros(4);
    addBe32(body, 1);
    add(body, entry);
    return box("stsd", {body});
}
Bytes movie(const Bytes& stbl) {
    const Bytes trak = box("trak", {box("mdia", {mdhd(), hdlr("vide"), box("minf", {stbl})})});
    Bytes f = mdat();
    add(f, box("moov", {trak}));
    return f;
}

// a sound track's stsd: one mp4a entry (36 bytes of its own) and its esds - ES, DecoderConfig, the
// AudioSpecificConfig (AAC LC, 44.1 kHz, stereo)
Bytes aacStsd() {
    Bytes esds = zeros(4);
    add(esds, Bytes{3, 22, 0, 1, 0, 4, 17});
    add(esds, zeros(13));
    add(esds, Bytes{5, 2, 0x12, 0x10});
    const Bytes es = box("esds", {esds});
    Bytes entry;
    addBe32(entry, uint32_t(36 + es.size()));
    add(entry, "mp4a");
    Bytes fields = zeros(28);
    fields[17] = 2; // (+16 from the fields' start: its channels)
    add(entry, fields);
    add(entry, es);
    Bytes body = zeros(4);
    addBe32(body, 1);
    add(body, entry);
    return box("stsd", {body});
}
Bytes sound(const Bytes& stbl, const Bytes& moovTail = {}, const Bytes& after = {}) {
    const Bytes trak = box("trak", {box("mdia", {mdhd(), hdlr("soun"), box("minf", {stbl})})});
    Bytes f = mdat();
    add(f, box("moov", {trak, moovTail}));
    add(f, after);
    return f;
}

// ---- CAF

Bytes cafChunk(const char* type, const Bytes& body) {
    Bytes out;
    add(out, type);
    addBe64(out, body.size());
    add(out, body);
    return out;
}
// one with these packet sizes (the pakt's 7-bit runs) over 8 bytes of data
Bytes caf(std::initializer_list<uint64_t> sizes) {
    Bytes f;
    add(f, "caff");
    add(f, Bytes{0, 1, 0, 0});
    Bytes desc;
    double rate = 44100;
    uint64_t bits;
    std::memcpy(&bits, &rate, 8);
    addBe64(desc, bits);
    add(desc, "aac ");
    addBe32(desc, 0), addBe32(desc, 0), addBe32(desc, 1024), addBe32(desc, 2), addBe32(desc, 0);
    add(f, cafChunk("desc", desc));
    add(f, cafChunk("kuki", Bytes{0x12, 0x10}));
    Bytes pakt;
    addBe64(pakt, sizes.size()), addBe64(pakt, sizes.size() * 1024), addBe32(pakt, 0), addBe32(pakt, 0);
    for (uint64_t s : sizes) {
        int groups = 1;
        while (groups < 10 && (s >> (7 * groups))) ++groups;
        for (int g = groups - 1; g >= 0; --g) pakt.push_back(uint8_t(((s >> (7 * g)) & 0x7f) | (g ? 0x80 : 0)));
    }
    add(f, cafChunk("pakt", pakt));
    Bytes data = zeros(4);
    add(data, Bytes(8, 0x22));
    add(f, cafChunk("data", data));
    return f;
}

// ---- Spark

void nodeChunk(Bytes& f, int type, uint32_t id, uint32_t children, uint32_t childCount) {
    const size_t o = f.size(), size = 0x1ac; // (a plain node's 0x19c bytes of data)
    f.resize(o + size, 0);
    std::memcpy(&f[o], "NODE", 4);
    le32(f, o + 4, uint32_t(size));
    const size_t nd = o + 0x10;
    le16(f, nd, uint32_t(type));
    le32(f, nd + 4, id);
    le32(f, nd + 0x188, children);
    le32(f, nd + 0x190, childCount);
}
void listChunk(Bytes& f, std::initializer_list<uint32_t> ids) {
    const size_t o = f.size();
    f.resize(o + 0x10 + 4 * ids.size(), 0);
    std::memcpy(&f[o], "NLST", 4);
    le32(f, o + 4, uint32_t(0x10 + 4 * ids.size()));
    size_t p = o + 0x10;
    for (uint32_t id : ids) le32(f, p, id), p += 4;
}
// an ANIM chunk of `curves` curves, each at `offsets[k]` past the table; one curve stored there,
// saying it has `count` keys, with room for `room` of them
void animChunk(Bytes& f, std::initializer_list<uint32_t> offsets, int count, int room) {
    const size_t o = f.size(), n = offsets.size(), table = o + 0x20;
    const size_t curve = table + n * 8, size = curve - o + 0x10 + size_t(room) * 0x18;
    f.resize(o + size, 0);
    std::memcpy(&f[o], "ANIM", 4);
    le32(f, o + 4, uint32_t(size));
    le16(f, o + 0x10, uint32_t(n));
    size_t k = 0;
    for (uint32_t off : offsets) le32(f, table + 8 * k++, off);
    le16(f, curve, 7);           // (its channel)
    le16(f, curve + 4, uint32_t(count));
    for (int j = 0; j < room; ++j) le16(f, curve + 0x10 + size_t(j) * 0x18, uint32_t(j * 10));
}
Bytes spark() {
    Bytes f(0x18, 0);
    std::memcpy(f.data(), "SPAK", 4);
    f[0x10] = 30;
    return f;
}
void term(Bytes& f) {
    const size_t o = f.size();
    f.resize(o + 8, 0);
    std::memcpy(&f[o], "TERM", 4);
    le32(f, o + 4, 8);
}

} // namespace

int main() {
    namespace fs = std::filesystem;

    // doboz: a match 0 bytes back has nothing to copy (it read out[out.size()] onwards); one byte back repeats it
    {
        auto doboz = [](uint8_t match) { // ('A', then a 3-byte match of the 1-byte form: 4 bytes in all)
            return Bytes{0x00, 4, 9, 0x06, 0, 0, 0, 'A', match};
        };
        Bytes out;
        const Bytes good = doboz(1 << 2);
        check(cr3::undoboz(good.data(), good.size(), out) && out == Bytes{'A', 'A', 'A', 'A'}, "doboz: a match one byte back repeats it");
        const Bytes zero = doboz(0);
        check(!cr3::undoboz(zero.data(), zero.size(), out), "doboz: a match distance of 0 refused");
    }

    // an MDB1 stored in a zip member: its table and its entries inside the member, not the next one's bytes
    const fs::path root = fs::temp_directory_path() /
                          ("cr-asset-bounds-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    {
        Bytes m(0x14, 0);
        std::memcpy(m.data(), "MDB1", 4);
        const uint32_t trees = 3, names = 3, datas = 2, dataStart = 0x14 + trees * 8 + names * 64 + datas * 12;
        le16(m, 4, trees), le16(m, 6, names), le32(m, 8, datas), le32(m, 12, dataStart);
        m.resize(dataStart, 0);
        const size_t tree = 0x14, nameTab = tree + trees * 8, dataTab = nameTab + names * 64;
        le16(m, tree + 2, 0xffff), le16(m, tree + 8 + 2, 0), le16(m, tree + 16 + 2, 1);
        std::memcpy(&m[nameTab + 64], "bin a", 5), std::memcpy(&m[nameTab + 128], "bin b", 5);
        le32(m, dataTab, 0), le32(m, dataTab + 4, 4), le32(m, dataTab + 8, 4);          // (a: 4 bytes, in the member)
        le32(m, dataTab + 12, 4), le32(m, dataTab + 16, 16), le32(m, dataTab + 20, 16); // (b: 16 from its last 4)
        add(m, Bytes{'A', 'A', 'A', 'A', 'B', 'B', 'B', 'B'});
        Bytes host;
        add(host, "a zip's headers.");
        const uint64_t base = host.size(), size = m.size();
        add(host, m);
        add(host, "the next member's bytes, not the archive's");
        const std::string path = (root / "host.apk").string();
        { std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(host.data()), std::streamsize(host.size())); }
        cr3::MvglFile f;
        std::string why;
        check(f.open(path, &why, base, size) && f.entries().size() == 2, "MDB1 in a member: opened, its two entries listed");
        Bytes out;
        if (f.entries().size() == 2) {
            check(f.read(f.entries()[0], out) && out == Bytes{'A', 'A', 'A', 'A'}, "MDB1 in a member: an entry inside it read");
            check(!f.read(f.entries()[1], out, &why), "MDB1 in a member: an entry running past the member refused");
        }
        f.close();
        // a table bigger than the member: refused before its room is made (4G entries of 12 bytes)
        Bytes huge(0x20, 0);
        std::memcpy(huge.data(), "MDB1", 4);
        le32(huge, 8, 0xffffffffu);
        const std::string hugePath = (root / "huge.mvgl").string();
        { std::ofstream(hugePath, std::ios::binary).write(reinterpret_cast<const char*>(huge.data()), std::streamsize(huge.size())); }
        check(!f.open(hugePath, &why), "MDB1: a table past the file's end refused");
    }
    // a name in several of a release's archives: the game's order - by name backwards, the main one last -, and a
    // translation's archives each in the place of the release's of its name
    {
        const auto archiveOf = [](std::initializer_list<std::pair<const char*, const char*>> files) { // ("geomt0209f": its bytes)
            const uint32_t datas = uint32_t(files.size()), nodes = datas + 1, dataStart = 0x14 + nodes * 8 + nodes * 64 + datas * 12;
            Bytes m(dataStart, 0);
            std::memcpy(m.data(), "MDB1", 4);
            le16(m, 4, nodes), le16(m, 6, nodes), le32(m, 8, datas), le32(m, 12, dataStart);
            le16(m, 0x14 + 2, 0xffff);
            uint32_t k = 0;
            for (const auto& [name, data] : files) {
                const size_t row = 0x14 + nodes * 8 + nodes * 64 + k * 12;
                const uint32_t size = uint32_t(std::strlen(data));
                le32(m, row, uint32_t(m.size() - dataStart)), le32(m, row + 4, size), le32(m, row + 8, size);
                ++k;
                le16(m, 0x14 + k * 8 + 2, k - 1);
                std::memcpy(&m[0x14 + nodes * 8 + k * 64], name, std::strlen(name));
                add(m, data);
            }
            return m;
        };
        const auto write = [](const fs::path& path, const Bytes& b) {
            fs::create_directories(path.parent_path());
            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        };
        const auto text = [](const cr3::Database& db, const char* name) {
            Bytes b;
            return db.read(name, b) ? std::string(b.begin(), b.end()) : std::string("none");
        };
        const fs::path game = root / "order", patch = root / "order-patch", all = root / "order-patch-all";
        write(game / "CRDB.psp2.mvgl", archiveOf({{"dat common", "main"}}));
        write(game / "CRDBboot.psp2.mvgl", archiveOf({{"geomt0209f", "draft"}, {"geomcamtop", "draft"}, {"dat boot", "boot"}}));
        write(game / "CRDBmap_t02.psp2.mvgl", archiveOf({{"geomt0209f", "area"}}));
        write(game / "CRDBui01.psp2.mvgl", archiveOf({{"geomcamtop", "menu"}}));
        write(patch / "CRDBboot.psp2.mvgl", archiveOf({{"geomt0209f", "draft, translated"}, {"dat boot", "boot, translated"}}));
        write(all / "CRDBboot.psp2.mvgl", archiveOf({{"geomt0209f", "draft, translated"}}));
        write(all / "CRDBmap_t02.psp2.mvgl", archiveOf({{"geomt0209f", "area, translated"}}));
        cr3::Database db;
        std::string why;
        check(db.open(game.string(), &why), "archive order: a release of four archives opened");
        check(text(db, "t0209f.geom") == "area", "archive order: an area's file from its own archive, not CRDBboot's");
        check(text(db, "CRDBboot/t0209f.geom") == "draft", "archive order: CRDBboot's own by its name (the title's map)");
        check(text(db, "CRDBboot/common.dat") == "main", "archive order: by an archive's name, a file it hasn't: as by the name alone");
        check(text(db, "camtop.geom") == "menu", "archive order: a menu's figure from CRDBui01, not CRDBboot's draft");
        check(text(db, "boot.dat") == "boot" && text(db, "common.dat") == "main", "archive order: the names in one archive alone");
        check(db.addOverlay(patch.string(), &why), "archive order: a translation of CRDBboot opened");
        db.setActiveOverlay(0);
        check(text(db, "boot.dat") == "boot, translated", "archive order: the translation's file over the release's");
        check(text(db, "t0209f.geom") == "area", "archive order: the translated CRDBboot's draft not over the area's own file");
        check(text(db, "CRDBboot/t0209f.geom") == "draft, translated", "archive order: the translated CRDBboot's own by its name");
        cr3::Database whole;
        check(whole.open(game.string(), &why) && whole.addOverlay(all.string(), &why), "archive order: a translation of the area's archive too");
        whole.setActiveOverlay(0);
        check(text(whole, "t0209f.geom") == "area, translated", "archive order: the area's file from the translation's archive of it");
        check(text(whole, "CRDBboot/t0209f.geom") == "draft, translated", "archive order: and CRDBboot's own of that translation");
    }
    // an .xapk's deflated base.apk unpacked into unpacked/ beside it: taken again only when its size and its
    // stamp are that member's. With no stamp or another's, the copy's CRC-32 decides once: stamped if it is
    // the member, unpacked again if not
#ifdef CR3_HAVE_ZLIB
    {
        Bytes apk(200000);
        for (size_t k = 0; k < apk.size(); ++k) apk[k] = uint8_t((k * 7 + k / 251) & 0xff);
        Bytes packed(compressBound(uLong(apk.size())) + 64);
        z_stream z{};
        deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        z.next_in = apk.data(), z.avail_in = uInt(apk.size()), z.next_out = packed.data(), z.avail_out = uInt(packed.size());
        deflate(&z, Z_FINISH);
        packed.resize(z.total_out);
        deflateEnd(&z);
        const uint32_t crc = uint32_t(crc32(0L, apk.data(), uInt(apk.size())));
        const char name[] = "base.apk";
        const uint32_t nameLen = sizeof name - 1;
        Bytes zip(30, 0); // (the local header, the member, the central directory, its end)
        le32(zip, 0, 0x04034b50), le16(zip, 8, 8), le32(zip, 14, crc), le32(zip, 18, uint32_t(packed.size()));
        le32(zip, 22, uint32_t(apk.size())), le16(zip, 26, nameLen);
        add(zip, name), add(zip, packed);
        const size_t dir = zip.size();
        zip.resize(dir + 46, 0);
        le32(zip, dir, 0x02014b50), le16(zip, dir + 10, 8), le32(zip, dir + 16, crc), le32(zip, dir + 20, uint32_t(packed.size()));
        le32(zip, dir + 24, uint32_t(apk.size())), le16(zip, dir + 28, nameLen);
        add(zip, name);
        const size_t end = zip.size();
        zip.resize(end + 22, 0);
        le32(zip, end, 0x06054b50), le16(zip, end + 8, 1), le16(zip, end + 10, 1);
        le32(zip, end + 12, uint32_t(end - dir)), le32(zip, end + 16, uint32_t(dir));
        const fs::path folder = root / "bundle";
        fs::create_directories(folder);
        const std::string bundle = (folder / "game.xapk").string(), copy = (folder / "unpacked" / "base.apk").string();
        { std::ofstream(bundle, std::ios::binary).write(reinterpret_cast<const char*>(zip.data()), std::streamsize(zip.size())); }
        auto bytes = [](const std::string& p) {
            std::ifstream in(p, std::ios::binary);
            return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        auto put = [](const std::string& p, const Bytes& b) {
            std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        };
        auto unpack = [&] { // (Database::open: the copy made or taken; no release in it, so the open itself fails)
            cr3::Database db;
            db.open(bundle);
        };
        Bytes other = apk;
        other[1000] ^= 0x5a; // (its size, other bytes)
        unpack();
        check(bytes(copy) == apk && fs::exists(copy + ".stamp"), "unpacked APK: unpacked whole and stamped");
        const Bytes stamp = bytes(copy + ".stamp");
        check(cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()), "unpacked APK: its stamp taken");
        check(!cr3::unpackedCopyMatches(copy, bundle, crc ^ 1, packed.size(), apk.size()),
              "unpacked APK: a stamp of another CRC, a copy not of it, refused");
        // a mismatched stamp (another bundle's) over a wrong copy: unpacked again
        put(copy, other);
        check(cr3::stampUnpackedCopy(copy, (folder / "another.xapk").string(), crc ^ 1, packed.size(), apk.size()),
              "unpacked APK: a stamp written");
        check(!cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()), "unpacked APK: another's stamp, a wrong copy refused");
        unpack();
        check(bytes(copy) == apk && bytes(copy + ".stamp") == stamp, "unpacked APK: another's stamp - unpacked again, stamped");
        // a mismatched stamp over the right copy: its CRC-32 checked, stamped, kept
        cr3::stampUnpackedCopy(copy, (folder / "another.xapk").string(), crc, packed.size(), apk.size());
        check(cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()) && bytes(copy + ".stamp") == stamp,
              "unpacked APK: another's stamp over the right copy - checked once, stamped");
        // no stamp, the right copy: checked once, stamped, taken
        fs::remove(copy + ".stamp");
        unpack();
        check(bytes(copy) == apk && bytes(copy + ".stamp") == stamp, "unpacked APK: no stamp, the right copy - checked, stamped");
        // no stamp, a wrong copy of its size: refused, unpacked again
        put(copy, other);
        fs::remove(copy + ".stamp");
        check(!cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()) && !fs::exists(copy + ".stamp"),
              "unpacked APK: no stamp, a wrong copy refused and not stamped");
        unpack();
        check(bytes(copy) == apk && bytes(copy + ".stamp") == stamp, "unpacked APK: no stamp, a wrong copy - unpacked again");
        // a copy of another size: refused whatever its stamp says
        put(copy, Bytes(apk.begin(), apk.end() - 1));
        check(!cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()), "unpacked APK: a copy of another size refused");

        // an .apks' deflated asset pack unpacked into assetpacks/ beside it: the same stamp - a copy of its size that isn't
        // this bundle's member (another bundle's, side by side) unpacked again, not taken
        struct Member {
            const char* name;
            uint16_t method;
            Bytes data;
            uint32_t crc, size;
        };
        const auto zipOf = [](const std::vector<Member>& ms) {
            Bytes z, central;
            for (const Member& m : ms) {
                const uint32_t at = uint32_t(z.size()), nameLen = uint32_t(std::strlen(m.name));
                z.resize(at + 30, 0);
                le32(z, at, 0x04034b50), le16(z, at + 8, m.method), le32(z, at + 14, m.crc), le32(z, at + 18, uint32_t(m.data.size()));
                le32(z, at + 22, m.size), le16(z, at + 26, nameLen);
                add(z, m.name), add(z, m.data);
                const size_t c = central.size();
                central.resize(c + 46, 0);
                le32(central, c, 0x02014b50), le16(central, c + 10, m.method), le32(central, c + 16, m.crc);
                le32(central, c + 20, uint32_t(m.data.size())), le32(central, c + 24, m.size), le16(central, c + 28, nameLen);
                le32(central, c + 42, at);
                add(central, m.name);
            }
            const size_t dirAt = z.size();
            add(z, central);
            const size_t endAt = z.size();
            z.resize(endAt + 22, 0);
            le32(z, endAt, 0x06054b50), le16(z, endAt + 8, uint32_t(ms.size())), le16(z, endAt + 10, uint32_t(ms.size()));
            le32(z, endAt + 12, uint32_t(central.size())), le32(z, endAt + 16, uint32_t(dirAt));
            return z;
        };
        const Bytes mainData(64, 0x11); // (the main archive, stored: the .apks is the game's - its open fails past the unpacking)
        const fs::path packs = root / "packs";
        fs::create_directories(packs);
        const std::string apks = (packs / "game.apks").string(), pack = (packs / "assetpacks" / "CRDBbgm.android.mvgl").string();
        put(apks, zipOf({{"main.1.com.square_enix.chaosrings3.android.mvgl", 0, mainData,
                          uint32_t(crc32(0L, mainData.data(), uInt(mainData.size()))), uint32_t(mainData.size())},
                         {"CRDBbgm.android.mvgl", 8, packed, crc, uint32_t(apk.size())}}));
        const auto openPacks = [&] {
            cr3::Database db;
            db.open(apks);
        };
        openPacks();
        check(bytes(pack) == apk && fs::exists(pack + ".stamp"), "asset pack: unpacked whole and stamped");
        const Bytes packStamp = bytes(pack + ".stamp");
        // another bundle's copy of its size, its stamp that bundle's: unpacked again
        put(pack, other);
        cr3::stampUnpackedCopy(pack, (packs / "another.apks").string(), crc ^ 1, packed.size(), apk.size());
        openPacks();
        check(bytes(pack) == apk && bytes(pack + ".stamp") == packStamp, "asset pack: another bundle's copy of its size - unpacked again");
        // no stamp, the right copy: checked once, stamped, taken
        fs::remove(pack + ".stamp");
        openPacks();
        check(bytes(pack) == apk && bytes(pack + ".stamp") == packStamp, "asset pack: no stamp, the right copy - checked, stamped");
        // no stamp, a wrong copy of its size: unpacked again
        put(pack, other);
        fs::remove(pack + ".stamp");
        openPacks();
        check(bytes(pack) == apk && bytes(pack + ".stamp") == packStamp, "asset pack: no stamp, a wrong copy - unpacked again");

        const auto deflated = [](const Bytes& in) {
            Bytes out(compressBound(uLong(in.size())) + 64);
            z_stream s{};
            deflateInit2(&s, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            s.next_in = const_cast<uint8_t*>(in.data()), s.avail_in = uInt(in.size()), s.next_out = out.data(), s.avail_out = uInt(out.size());
            deflate(&s, Z_FINISH);
            out.resize(s.total_out);
            deflateEnd(&s);
            return out;
        };
        const Bytes otherPacked = deflated(other);
        const uint32_t otherCrc = uint32_t(crc32(0L, other.data(), uInt(other.size())));
        // a copy replaced by another bundle's member of that name (unpacked/ shared side by side), its stamping failing (the
        // stamp's .part a folder): the first bundle's stamp went before the new bytes came, so they're CRC-checked, not taken
        {
            const std::string second = (folder / "second.xapk").string();
            put(second, zipOf({{"base.apk", 8, otherPacked, otherCrc, uint32_t(other.size())}}));
            put(copy, apk);
            cr3::stampUnpackedCopy(copy, bundle, crc, packed.size(), apk.size());
            fs::create_directories(copy + ".stamp.part");
            {
                cr3::Database db;
                db.open(second);
            }
            check(bytes(copy) == other, "unpacked APK: another bundle's member unpacked over the copy");
            check(!cr3::unpackedCopyMatches(copy, bundle, crc, packed.size(), apk.size()),
                  "unpacked APK: replaced, its new stamp not written - the old stamp vouched for the new bytes");
            fs::remove_all(copy + ".stamp.part");
        }
        // two APKs of one file name in a bundle (a/base.apk, b/base.apk): each its own copy, both kept when opened again
        {
            const fs::path two = root / "two";
            fs::create_directories(two);
            const std::string twoBundle = (two / "game.xapk").string(), a = (two / "unpacked" / "a" / "base.apk").string(),
                              b = (two / "unpacked" / "b" / "base.apk").string();
            put(twoBundle, zipOf({{"a/base.apk", 8, packed, crc, uint32_t(apk.size())},
                                  {"b/base.apk", 8, otherPacked, otherCrc, uint32_t(other.size())}}));
            for (int k = 0; k < 2; ++k) {
                cr3::Database db;
                db.open(twoBundle);
                check(bytes(a) == apk && bytes(b) == other && db.unpackFailed().empty(),
                      "unpacked APKs of one file name: each its own copy");
                check(cr3::unpackedCopyMatches(a, twoBundle, crc, packed.size(), apk.size()) &&
                          cr3::unpackedCopyMatches(b, twoBundle, otherCrc, otherPacked.size(), other.size()),
                      "unpacked APKs of one file name: each stamped as its member");
            }
            check(cr3::unpackedApkName("x/base.apk", {"x/base.apk"}) == "base.apk" &&
                      cr3::unpackedApkName("../base.apk", {"../base.apk", "base.apk"}).empty() &&
                      cr3::unpackedApkName("c:/base.apk", {"c:/base.apk", "base.apk"}).empty(),
                  "unpacked APK names: a lone one by its file name, none leaving unpacked/");
            check(cr3::unpackedApkName("C:base.apk", {"C:base.apk"}).empty() && cr3::unpackedApkName("x/..", {"x/.."}).empty(),
                  "unpacked APK names: a lone one's drive-relative name (C:base.apk) leaving unpacked/");
        }
        // a folder opened (the walk finds what's under it): an APK an earlier layout left in unpacked/ - two same-named APKs'
        // one copy, unpacked/base.apk, before each had its own - isn't taken as the release's; the bundle's own copy is
        {
            const char mainName[] = "main.1.com.square_enix.chaosrings3.android.mvgl";
            const Bytes oldMain(64, 0x22);
            const Bytes inner = zipOf({{mainName, 0, mainData, uint32_t(crc32(0L, mainData.data(), uInt(mainData.size()))),
                                        uint32_t(mainData.size())}});
            const Bytes stale = zipOf({{mainName, 0, oldMain, uint32_t(crc32(0L, oldMain.data(), uInt(oldMain.size()))),
                                        uint32_t(oldMain.size())}});
            const fs::path left = root / "left";
            fs::create_directories(left / "unpacked");
            put((left / "game.xapk").string(),
                zipOf({{"x/base.apk", 8, deflated(inner), uint32_t(crc32(0L, inner.data(), uInt(inner.size()))), uint32_t(inner.size())},
                       {"y/base.apk", 8, otherPacked, otherCrc, uint32_t(other.size())}}));
            put((left / "unpacked" / "base.apk").string(), stale);
            cr3::Database db;
            std::string why; // (no release in either: the open fails on the main archive it took - named in the error)
            const bool opened = db.open(left.string(), &why);
            std::replace(why.begin(), why.end(), '\\', '/'); // (Windows names the path with backslashes)
            check(!opened && why.find("unpacked/x/base.apk") != std::string::npos,
                  "unpacked APKs: a copy an earlier layout left in unpacked/ taken as the release's");
        }
        // an empty main archive in a .zip, MDB1 bytes after it: no release (its size 0 isn't "to the file's end")
        {
            const char mainName[] = "main.1.com.square_enix.chaosrings3.android.mvgl";
            Bytes z = zipOf({{mainName, 0, {}, 0, 0}});
            Bytes header(0x14, 0);
            std::memcpy(header.data(), "MDB1", 4);
            const size_t after = 30 + sizeof mainName - 1; // (its local header and name: its data, none, ends there)
            z.insert(z.begin() + std::ptrdiff_t(after), header.begin(), header.end());
            le32(z, z.size() - 22 + 16, uint32_t(after + header.size())); // (the directory, moved on by them)
            const std::string empty = (root / "empty-main.zip").string();
            put(empty, z);
            cr3::Database db;
            check(!db.open(empty), "an empty main archive in a .zip: the bytes after it read as its table");
        }
    }
#endif
    // A fan translation's language by its message files' text (assets/language): the message files loose in a folder
    {
        auto text = [](const std::vector<std::string>& lines) { // (TextData: one language a record)
            Bytes d(16 + lines.size() * 4, 0), strings;
            le32(d, 0, 16), le32(d, 4, uint32_t(d.size())), le32(d, 8, uint32_t(lines.size()));
            for (size_t n = 0; n < lines.size(); ++n) {
                le32(d, 16 + n * 4, uint32_t(strings.size()));
                strings.insert(strings.end(), lines[n].begin(), lines[n].end()), strings.push_back(0);
            }
            d.insert(d.end(), strings.begin(), strings.end()), d.insert(d.end(), 8, 0);
            return d;
        };
        const auto language = [&](const char* name, const std::vector<std::string>& lines) {
            const fs::path dir = root / "translations" / name;
            fs::create_directories(dir);
            const Bytes d = text(lines);
            std::ofstream(dir / "texts.dat", std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
            cr3::Database db;
            std::string why;
            return db.addOverlay(dir.string(), &why) ? cr3::languageKey(cr3::overlayLanguage(db, 0)) : why;
        };
        check(language("a", {"Examine ladders to ascend or descend to different levels.", "New Game 新"}) == "fan-en", "a translation's language: English");
        check(language("b", {"¿Qué es esto?", "Mañana"}) == "fan-es", "a translation's language: Spanish");
        check(language("c", {"[梯子]", "梯子可以让你通往上一层或者下一层。", "通过探测器，找到了打开那扇门的方法！ HP MP Lv"}) == "fan-zh", "a translation's language: Chinese");
        check(language("d", {"フィールドに設置されたハシゴを調べることで", "段差を昇り降りすることができます。", "未成年の方へ あらかじめ保護者の同意を得てから"}) != "fan-zh",
              "a translation's language: Japanese is not Chinese");
        for (const auto l : {cr3::Language::Japanese, cr3::Language::English, cr3::Language::FanEnglish, cr3::Language::FanSpanish, cr3::Language::FanChinese}) {
            cr3::Language back = cr3::Language::Japanese;
            check(cr3::parseLanguage(cr3::languageKey(l), back) && back == l, "a language's key read back");
        }
        check(int(cr3::Language::FanSpanish) == 3 && int(cr3::Language::FanChinese) == 4 && cr3::pictureSlot(cr3::Language::FanChinese) == 5 &&
                  std::string(cr3::uiLanguage(cr3::Language::FanChinese)) == "zh-Hans",
              "Chinese: its number in settings.ini, its picture, the menus' language");
    }
    std::error_code ec;
    fs::remove_all(root, ec);

    // MP4 video (Movie::open): a co64 offset near 2^64 - its sum wrapped back into the file -, sample-to-chunk
    // runs out of order (a chunk's samples twice)
#ifdef CR3_HAVE_OPENH264
    {
        auto stbl = [](const Bytes& offsets, const Bytes& runs, uint32_t samples) {
            return box("stbl", {avcStsd(), fullBox("stsz", {4, samples}), runs, offsets});
        };
        auto opens = [](const Bytes& file, int frames) { // (a Movie of its own each)
            cr3::Movie m;
            return m.open(file) && (frames < 0 || m.frames() == frames);
        };
        check(opens(movie(stbl(fullBox("stco", {1, 8}), stsc({{1, 2}}), 2)), 2), "MP4 video: a good table opens (2 samples)");
        check(opens(movie(stbl(co64({8}), stsc({{1, 2}}), 2)), 2), "MP4 video: co64 offsets read");
        check(!opens(movie(stbl(co64({UINT64_MAX - 1}), stsc({{1, 2}}), 2)), -1), "MP4 video: a co64 offset near 2^64 refused");
        check(opens(movie(stbl(fullBox("stco", {3, 8, 16, 24}), stsc({{1, 1}, {2, 1}}), 3)), 3), "MP4 video: runs in order open");
        check(!opens(movie(stbl(fullBox("stco", {3, 8, 16, 24}), stsc({{1, 1}, {3, 1}, {2, 1}}), 4)), -1),
              "MP4 video: sample-to-chunk runs out of order refused");
        // a Movie opened again starts over: none of the last movie's samples kept
        cr3::Movie again;
        check(again.open(movie(stbl(fullBox("stco", {3, 8, 16, 24}), stsc({{1, 1}}), 3))) &&
                  again.open(movie(stbl(fullBox("stco", {1, 8}), stsc({{1, 2}}), 2))) && again.frames() == 2,
              "MP4 video: a second open keeps nothing of the first movie");
    }
#else
    std::printf("MP4 video: skipped (built without OpenH264)\n");
#endif

    // MP4 sound (parseMp4Aac): an stsz shorter than its own fields (its count read from the next box's head); an
    // iTunSMPB tag in moov's last bytes - its numbers read from past the box
    {
        auto stbl = [](const Bytes& sizes) { return box("stbl", {aacStsd(), stsc({{1, 1}}), fullBox("stco", {1, 8}), sizes}); };
        cr3::CafAac out;
        std::string why;
        check(cr3::parseMp4Aac(sound(stbl(fullBox("stsz", {8, 1}))), out, &why) && out.offset.size() == 1 && out.config.size() == 2,
              "MP4 sound: a good table opens (1 packet)");
        Bytes shortSizes = box("stsz", {zeros(4)});
        addBe32(shortSizes, 8), addBe32(shortSizes, 1); // (an empty box of type 1 after it: read as "8 bytes, 1 sample")
        check(!cr3::parseMp4Aac(sound(stbl(shortSizes)), out, &why), "MP4 sound: an stsz shorter than its fields refused");
        Bytes after = box("free", {zeros(8), Bytes(), Bytes()});
        Bytes text;
        add(text, " 00000000 00000040 00000000 00000100");
        add(after, text);
        after[3] = uint8_t(after.size()); // (the free box holds the text too)
        Bytes tag;
        add(tag, "iTunSMPB");
        check(cr3::parseMp4Aac(sound(stbl(fullBox("stsz", {8, 1})), tag, after), out, &why) && out.priming == 0 && out.validFrames == 1024,
              "MP4 sound: iTunSMPB at moov's end - nothing read from past the box");
    }

    // CAF: a packet size near 2^64 (the running sum wrapped back inside the data)
    {
        cr3::CafAac out;
        std::string why;
        check(cr3::parseCafAac(caf({4, 4}), out, &why) && out.offset.size() == 2, "CAF: two packets of 4 bytes");
        check(!cr3::parseCafAac(caf({4, UINT64_MAX - 1}), out, &why), "CAF: a packet size near 2^64 refused");
    }

    // ATRAC9: a channel configuration of 6 or 7 indexes past LibAtrac9's table of six
#ifdef CR3_HAVE_ATRAC9
    {
        cr3::SxdWave w;
        w.codec = 0x42, w.channels = 1;
        const Bytes data(192, 0); // (one superframe: 4 frames of 48 bytes)
        std::vector<int16_t> pcm;
        const uint8_t mono[4] = {0xfe, 0x70, 0x05, 0xf0};
        std::memcpy(w.config, mono, 4);
        const bool decodes = cr3::decodeSxdWave(w, data.data(), data.size(), pcm);
        std::printf("ATRAC9: a mono superframe of zeros %s\n", decodes ? "decodes" : "doesn't decode");
        for (uint8_t index : {6, 7}) {
            w.config[1] = uint8_t(0x70 | index << 1);
            check(!cr3::decodeSxdWave(w, data.data(), data.size(), pcm), "ATRAC9: a channel configuration past the table refused");
        }
    }
#endif

    // Spark: ANIM curves that share one key range (more keys than the chunk holds) or are cut short, and nodes
    // that are their own children, refused; a plain one read
    {
        cr3::SparkAsset a;
        std::string why;
        Bytes f = spark();
        nodeChunk(f, 0, 1, 0xffffffffu, 0);
        animChunk(f, {0}, 2, 2);
        term(f);
        check(cr3::parseSpark(f, a, &why) && a.anims.size() == 1 && a.anims[0].size() == 1 && a.anims[0][0].keys.size() == 2,
              "Spark: a root and one curve of two keys");
        f = spark();
        nodeChunk(f, 0, 1, 0xffffffffu, 0);
        animChunk(f, {0, 0, 0, 0}, 4, 4);
        term(f);
        check(!cr3::parseSpark(f, a, &why), "Spark: four curves sharing one range of keys refused");
        f = spark();
        nodeChunk(f, 0, 1, 0xffffffffu, 0);
        animChunk(f, {0}, 5, 2);
        term(f);
        check(!cr3::parseSpark(f, a, &why), "Spark: a curve with more keys than its chunk refused");
        f = spark();
        nodeChunk(f, 0, 1, 0, 1);
        listChunk(f, {1});
        term(f);
        check(!cr3::parseSpark(f, a, &why), "Spark: a node its own child refused");
        f = spark();
        nodeChunk(f, 0, 1, 0, 1);
        nodeChunk(f, 1, 2, 1, 1);
        listChunk(f, {2, 1});
        term(f);
        check(!cr3::parseSpark(f, a, &why), "Spark: two nodes each the other's child refused");
    }

    // EA04: a constant table's joint past the header's joint count - left out, not written past the pose
    {
        cr3::gWideAnimations = false;
        Bytes d(0x80, 0);
        std::memcpy(d.data(), "40AE", 4);
        le16(d, 0x0e, 1), le16(d, 0x10, 1); // (1 joint, 1 frame, no frame sets)
        le16(d, 0x16 + 2, 2);              // (2 constant translations)
        le16(d, 0x60, 5), le16(d, 0x62, 0); // (their joints: 5 - none such -, then 0)
        le32(d, 0x40, 0x68 - 0x40);        // (their values, self-relative)
        const float values[6] = {7, 8, 9, 1, 2, 3};
        std::memcpy(&d[0x68], values, sizeof values);
        cr3::Animation anim;
        std::string why;
        check(anim.parse(d, &why) && anim.joints() == 1, "EA04: one joint, two constant translations");
        // (a write past the pose's one joint: for a bounds-checking build to catch - nothing past it read here)
        std::vector<cr3::JointTransform> pose(1);
        anim.evaluate(0, pose);
        check(pose.size() == 1 && pose[0].translation[0] == 1 && pose[0].translation[1] == 2 && pose[0].translation[2] == 3,
              "EA04: joint 0's translation set");
    }
    // EA04: a constant table's offset past the file's end - none, its joint left as it was (not the header)
    {
        cr3::gWideAnimations = false;
        Bytes d(0x80, 0);
        std::memcpy(d.data(), "40AE", 4);
        le16(d, 0x0e, 1), le16(d, 0x10, 1); // (1 joint, 1 frame, no frame sets)
        le16(d, 0x16 + 2, 1);              // (1 constant translation, joint 0)
        le32(d, 0x40, 0x100);              // (its values at 0x140: past the file)
        const float header[2] = {5, 30};   // (the duration and rate the header would give as x and y)
        std::memcpy(&d[4], header, sizeof header);
        cr3::Animation anim;
        std::string why;
        check(anim.parse(d, &why), "EA04: a constant offset past the end still parses");
        std::vector<cr3::JointTransform> pose(1);
        pose[0].translation[0] = 4;
        anim.evaluate(0, pose);
        check(pose[0].translation[0] == 4 && pose[0].translation[1] == 0 && pose[0].translation[2] == 0,
              "EA04: a constant offset past the end leaves the joint as it was");
    }

    // PVR2 PVRTC4 9 x 8: 3 x 2 blocks (pixel 8's own block the third), so 32 bytes (2 x 2) refused
    {
        auto pvr = [](size_t payload) {
            Bytes f(0x34 + payload, 0);
            le32(f, 0, 0x34), le32(f, 4, 8), le32(f, 8, 9), le32(f, 0x10, 0x19);
            std::memcpy(&f[0x2c], "PVR!", 4);
            return f;
        };
        cr3::Image img;
        check(!cr3::decodeImg(pvr(32), img), "PVRTC4 9x8: 32 bytes (a 2 x 2 grid) refused");
        check(cr3::decodeImg(pvr(48), img) && img.width == 9 && img.height == 8 && img.rgba.size() == 9 * 8 * 4,
              "PVRTC4 9x8: 48 bytes (3 x 2 blocks) decoded");
    }

    // a Vita effect (.snd3): its wave flagged streamed, in the SXDS block after the chunks, `at` from that block
    {
        auto snd3 = [](bool block, uint32_t size) {
            Bytes f(0x100, 0);
            std::memcpy(f.data(), "SXDF", 4);
            std::memcpy(&f[0x60], "WAVE", 4), le32(f, 0x64, 0x98), le32(f, 0x6c, 1), le32(f, 0x70, 4); // (one wave, at 0x74)
            le32(f, 0x74, 2), f[0x78] = 0x21, f[0x79] = 1, le32(f, 0x7c, 22050);                      // (streamed; HE-VAG, mono)
            le32(f, 0x8c, 0xffffffffu), le32(f, 0x90, 0xffffffffu), le32(f, 0x94, size), le32(f, 0x98, 0x60);
            if (block) f.resize(0x100 + 0x60 + 32, 0), std::memcpy(&f[0x100], "SXDS", 4);
            return f;
        };
        std::vector<cr3::SxdWave> w;
        check(cr3::parseSxdWaves(snd3(true, 32), w) && w.size() == 1 && !w[0].streamed && w[0].at == 0x160 && w[0].size == 32,
              "SXD: a wave in its own file's SXDS block");
        check(!cr3::parseSxdWaves(snd3(true, 33), w), "SXD: a wave past its SXDS block refused");
        check(cr3::parseSxdWaves(snd3(false, 32), w) && w.size() == 1 && w[0].streamed && w[0].at == 0x60,
              "SXD: a wave streamed from another file");
    }
    // a Field row by its layout, the Vita's (4-byte pointers, packed) and the 64-bit releases' (8, aligned)
    for (const bool wide : {false, true}) {
        cr3::gWideAnimations = wide;
        const size_t ptr = wide ? 8 : 4, names = wide ? 24 : 20, after = names + 2 * ptr, size = wide ? 72 : 56;
        Bytes d{'E', 'X', 'P', 'A'};
        const auto add = [&d](uint32_t v) { d.resize(d.size() + 4), le32(d, d.size() - 4, v); };
        add(1), add(8), d.insert(d.end(), {'F', 'i', 'e', 'l', 'd', 0, 0, 0}), add(uint32_t(size)), add(1);
        if (d.size() % 8 && wide) add(0);
        const size_t row = d.size();
        d.resize(row + size, 0xcc);
        le32(d, row, 3), le32(d, row + 16, 0xffffffffu);
        le32(d, row + after, 1), le32(d, row + after + 4, 1), le32(d, row + after + 8, 4), le32(d, row + after + 12, 0x40000000u);
        le32(d, row + after + 24, 0x00020000u);
        d.insert(d.end(), {'C', 'H', 'N', 'K'}), add(2);
        for (const auto& [at, text] : {std::pair<size_t, const char*>{names, "ragdoll_c115_00"}, {names + ptr, "c115a"}})
            add(uint32_t(row + at)), add(uint32_t(std::strlen(text) + 1)), d.insert(d.end(), text, text + std::strlen(text) + 1);
        cr3::MbeFile f;
        cr3::MbeFile::Row r, toy;
        const bool read = f.parse(d) && f.wide() == wide && f.table("Field") && f.row(*f.table("Field"), 0, cr3::kFieldRow, r) &&
                          f.row(*f.table("Field"), 0, cr3::kFieldRowToy, toy);
        check(read && r.i(0) == 3 && r.i(4) == -1 && r.s(5) == "ragdoll_c115_00" && r.s(6) == "c115a" && r.i(7) == 1 && r.i(8) == 1 &&
                  r.i(9) == 4 && r.f(10) == 2.0f && ((toy.i(13) >> 16) & 0xff) == 2,
              wide ? "Field: a 64-bit release's row" : "Field: a Vita row");
    }

    std::printf("asset bounds: %d problems\n", problems);
    return problems ? 1 : 0;
}
