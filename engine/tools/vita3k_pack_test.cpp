// The Vita3K pack converter (assets/vita3k_pack.hpp, assets/dds.hpp): the DDS decoders against Pillow's pixels, damaged
// and crafted headers refused; Pillow's resampling and NumPy's float32 sums to the bit; and a conversion end to end on a
// made-up copy and pack - its pictures written, an unchanged pack not converted again, a changed one converted again
// with what the earlier run wrote and this one doesn't removed (unless changed since), other pictures left alone, and a
// cancelled run leaving no half-written picture, finished by the next
#include "assets/dds.hpp"
#include "assets/hd_texture.hpp"
#include "assets/image.hpp"
#include "assets/vita3k_pack.hpp"
#include "platform/vita3k_pack_archive.hpp"
#include "stb/stb_image.h"

#include <SDL3/SDL.h>

#ifdef CR_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
int problems = 0;
void check(bool ok, const std::string& what) {
    if (!ok) ++problems, std::fprintf(stderr, "vita3k pack FAILED: %s\n", what.c_str());
}

void put32(std::vector<uint8_t>& v, size_t at, uint32_t x) {
    for (int i = 0; i < 4; ++i) v[at + size_t(i)] = uint8_t(x >> (8 * i));
}
// a .dds header: legacy (fourcc "DXT1" ...) or DX10 (dxgi > 0)
std::vector<uint8_t> ddsHeader(int w, int h, const char* fourcc, uint32_t dxgi) {
    std::vector<uint8_t> d(dxgi ? 148 : 128, 0);
    std::memcpy(d.data(), "DDS ", 4);
    put32(d, 4, 124), put32(d, 8, 0x1007), put32(d, 12, uint32_t(h)), put32(d, 16, uint32_t(w)), put32(d, 28, 1);
    put32(d, 76, 32), put32(d, 80, 4);
    std::memcpy(&d[84], dxgi ? "DX10" : fourcc, 4);
    put32(d, 108, 0x1000);
    if (dxgi) put32(d, 128, dxgi), put32(d, 132, 3), put32(d, 140, 1);
    return d;
}
std::vector<uint8_t> dds(int w, int h, const char* fourcc, uint32_t dxgi, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> d = ddsHeader(w, h, fourcc, dxgi);
    d.insert(d.end(), data.begin(), data.end());
    return d;
}
std::vector<uint8_t> px(const cr3::DdsPicture& p, int x, int y) {
    const size_t i = (size_t(y) * size_t(p.width) + size_t(x)) * 4;
    return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

uint64_t fnv(const std::vector<uint8_t>& v) {
    uint64_t h = 1469598103934665603ull;
    for (const uint8_t b : v) h = (h ^ b) * 1099511628211ull;
    return h;
}

void decoders() {
    using cr3::DdsPicture;
    using cr3::decodeDds;
    // BC1: c0 = 0x0800 > c1 = 0: four colours, the thirds rounded down (Pillow: 8, 0, 5, 2); c0 < c1: three and
    // transparent black
    const std::vector<uint8_t> bc1a = {0x00, 0x08, 0x00, 0x00, 0xe4, 0, 0, 0}, bc1b = {0x00, 0x00, 0x00, 0x08, 0xe4, 0, 0, 0};
    DdsPicture p;
    std::string why;
    check(decodeDds(dds(4, 4, "DXT1", 0, bc1a), p, &why) && p.width == 4 && p.height == 4 && !p.oneChannel, "BC1 decoded: " + why);
    check(px(p, 0, 0) == std::vector<uint8_t>{8, 0, 0, 255} && px(p, 1, 0) == std::vector<uint8_t>{0, 0, 0, 255} &&
              px(p, 2, 0) == std::vector<uint8_t>{5, 0, 0, 255} && px(p, 3, 0) == std::vector<uint8_t>{2, 0, 0, 255},
          "BC1's four colours, as Pillow's");
    check(decodeDds(dds(4, 4, "DXT1", 0, bc1b), p) && px(p, 2, 0) == std::vector<uint8_t>{4, 0, 0, 255} &&
              px(p, 3, 0) == std::vector<uint8_t>{0, 0, 0, 0},
          "BC1's three colours and transparent black");
    check(decodeDds(dds(4, 4, nullptr, 71, bc1a), p) && px(p, 2, 0) == std::vector<uint8_t>{5, 0, 0, 255}, "DX10 BC1");
    // BC3: alpha 200 / 13 (eight steps), its colour block four colours always
    std::vector<uint8_t> bc3 = {200, 13, 0x88, 0xc6, 0xfa, 0, 0, 0};
    bc3.insert(bc3.end(), bc1b.begin(), bc1b.end());
    check(decodeDds(dds(4, 4, "DXT5", 0, bc3), p) && px(p, 0, 0) == std::vector<uint8_t>{0, 0, 0, 200} &&
              px(p, 1, 0) == std::vector<uint8_t>{8, 0, 0, 13} && px(p, 2, 0) == std::vector<uint8_t>{2, 0, 0, 173} &&
              px(p, 3, 0) == std::vector<uint8_t>{5, 0, 0, 146} && px(p, 0, 1)[3] == 119 && px(p, 3, 1)[3] == 39,
          "BC3 (DXT5) as Pillow's");
    bc3[0] = 13, bc3[1] = 200; // (six steps, then 0 and 255)
    check(decodeDds(dds(4, 4, nullptr, 77, bc3), p) && px(p, 2, 0)[3] == 50 && px(p, 3, 0)[3] == 87 && px(p, 2, 1)[3] == 0 && px(p, 3, 1)[3] == 255,
          "DX10 BC3's six-step alpha");
    std::vector<uint8_t> bc2(8, 0);
    bc2[0] = 0x1f; // (pixel 0: 15 -> 255, pixel 1: 1 -> 17)
    bc2.insert(bc2.end(), bc1a.begin(), bc1a.end());
    check(decodeDds(dds(4, 4, nullptr, 74, bc2), p) && px(p, 0, 0) == std::vector<uint8_t>{8, 0, 0, 255} && px(p, 1, 0)[3] == 17 &&
              px(p, 2, 0) == std::vector<uint8_t>{5, 0, 0, 0},
          "DX10 BC2's 4-bit alpha");
    // a picture not a multiple of 4: the blocks clipped
    check(decodeDds(dds(5, 3, "DXT1", 0, std::vector<uint8_t>(2 * 1 * 8, 0)), p) && p.rgba.size() == 5 * 3 * 4, "a 5 x 3 BC1");
    // uncompressed
    check(decodeDds(dds(2, 1, nullptr, 61, {7, 250}), p) && p.oneChannel && px(p, 1, 0) == std::vector<uint8_t>{0, 0, 0, 250}, "DX10 R8: its value in alpha");
    check(decodeDds(dds(1, 1, nullptr, 49, {90, 30}), p) && !p.oneChannel && px(p, 0, 0) == std::vector<uint8_t>{90, 90, 90, 30}, "DX10 R8G8: luminance and alpha");
    check(decodeDds(dds(1, 1, nullptr, 28, {1, 2, 3, 4}), p) && px(p, 0, 0) == std::vector<uint8_t>{1, 2, 3, 4}, "DX10 RGBA8");
    check(decodeDds(dds(1, 1, nullptr, 87, {1, 2, 3, 4}), p) && px(p, 0, 0) == std::vector<uint8_t>{3, 2, 1, 4}, "DX10 BGRA8");
    {
        std::vector<uint8_t> l = ddsHeader(2, 1, "\0\0\0\0", 0);
        put32(l, 80, 0x20000), put32(l, 88, 8), put32(l, 92, 0xff);
        l.insert(l.end(), {5, 6});
        check(decodeDds(l, p) && p.oneChannel && px(p, 1, 0) == std::vector<uint8_t>{0, 0, 0, 6}, "legacy 8-bit luminance");
        std::vector<uint8_t> rgba = ddsHeader(1, 1, "\0\0\0\0", 0);
        put32(rgba, 80, 0x41), put32(rgba, 88, 32), put32(rgba, 92, 0xff0000), put32(rgba, 96, 0xff00), put32(rgba, 100, 0xff), put32(rgba, 104, 0xff000000);
        rgba.insert(rgba.end(), {1, 2, 3, 4});
        check(decodeDds(rgba, p) && px(p, 0, 0) == std::vector<uint8_t>{3, 2, 1, 4}, "legacy BGRA by its masks");
        put32(rgba, 92, 0x0ff000); // (a channel not on a byte)
        check(!decodeDds(rgba, p), "legacy masks off a byte refused");
    }
    // damaged and crafted files: refused, never read past their end
    const std::vector<uint8_t> good = dds(8, 8, nullptr, 77, std::vector<uint8_t>(4 * 16, 0x55));
    check(decodeDds(good, p), "the good one");
    for (size_t n = 0; n < good.size(); ++n) // (every truncation: its header, then its data)
        if (decodeDds(good.data(), n, p)) check(false, "a file cut to " + std::to_string(n) + " bytes refused");
    check(!decodeDds(nullptr, 0, p), "nothing refused");
    {
        std::vector<uint8_t> d = good;
        put32(d, 16, 0xffffffffu);
        check(!decodeDds(d, p, &why), "a width of 2^32 - 1 refused");
        put32(d, 16, 16384), put32(d, 12, 16384); // (on its own a size it may be: 256 M pixels over the limit, and no data)
        check(!decodeDds(d, p), "16384 x 16384 refused");
        put32(d, 16, 4096), put32(d, 12, 4096); // (a size it reads, its data not there)
        check(!decodeDds(d, p, &why) && why.find("truncated") != std::string::npos, "a 4096 x 4096 header over 64 bytes refused: " + why);
        put32(d, 16, 0);
        check(!decodeDds(d, p), "a width of 0 refused");
        d = good, put32(d, 4, 120);
        check(!decodeDds(d, p), "a header size not 124 refused");
        d = good, put32(d, 128, 98); // (BC7)
        check(!decodeDds(d, p, &why) && why.find("98") != std::string::npos, "a DX10 format it doesn't read refused");
        d = std::vector<uint8_t>(good.begin(), good.begin() + 140); // (DX10's header cut)
        check(!decodeDds(d, p), "a cut DX10 header refused");
        d = dds(8, 8, "ATI2", 0, std::vector<uint8_t>(64, 0));
        check(!decodeDds(d, p), "a four-CC it doesn't read refused");
        d = good;
        std::memcpy(&d[0], "XXXX", 4);
        check(!decodeDds(d, p), "no DDS magic refused");
        // (random damage anywhere in the header: refused or decoded, never read past the end)
        uint32_t seed = 12345;
        for (int k = 0; k < 4000; ++k) {
            d = good;
            seed = seed * 1103515245u + 12345u;
            const size_t at = (seed >> 8) % 148;
            seed = seed * 1103515245u + 12345u;
            d[at] = uint8_t(seed >> 16);
            seed = seed * 1103515245u + 12345u;
            d.resize(size_t(seed >> 8) % (good.size() + 1));
            if (decodeDds(d, p)) check(p.rgba.size() == size_t(p.width) * size_t(p.height) * 4, "a damaged file decoded whole");
        }
    }
    check(!cr3::loadDds("/no/such/file.dds", p), "a missing file");
}

// Pillow's and NumPy's arithmetic (the values Pillow and NumPy give on the same input: RGBa resized as is)
void arithmetic() {
    namespace vk = cr3::vita3k;
    uint8_t a[8] = {200, 100, 50, 128, 255, 255, 255, 0};
    vk::premultiply(a, 2);
    check(a[0] == 100 && a[1] == 50 && a[2] == 25 && a[3] == 128 && a[4] == 0 && a[7] == 0, "premultiplied as Pillow's RGBa");
    uint8_t b[4] = {100, 50, 25, 128};
    vk::unpremultiply(b, 1);
    check(b[0] == 199 && b[1] == 99 && b[2] == 49 && b[3] == 128, "divided back as Pillow's RGBA");
    // a 7 x 5 picture, (x * 37 + y * 11 + c * 50) & 255, boxed to 3 x 2 and Lanczos'd to 11 x 7 (Pillow's hashes)
    std::vector<uint8_t> img(7 * 5 * 4);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 7; ++x)
            for (int c = 0; c < 4; ++c) img[size_t((y * 7 + x) * 4 + c)] = uint8_t((x * 37 + y * 11 + c * 50) & 255);
    const std::vector<uint8_t> box = vk::resizeBox(img.data(), 7, 5, 3, 2), lan = vk::resizeLanczos(img.data(), 7, 5, 11, 7);
    check(fnv(box) == 0xf6520b8ae3de983dull, "Pillow's BOX resize to the byte");
    check(fnv(lan) == 0xb11a066494168703ull, "Pillow's LANCZOS resize to the byte");
    // 7 x 20 to 6 x 5: the height shrinking by more than twice the width - Pillow's vertical pass first
    std::vector<uint8_t> tall(7 * 20 * 4);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 7; ++x)
            for (int c = 0; c < 4; ++c) tall[size_t((y * 7 + x) * 4 + c)] = uint8_t((x * 37 + y * 11 + c * 50 + x * y * 3) & 255);
    check(fnv(vk::resizeBox(tall.data(), 7, 20, 6, 5)) == 0xa668c6cba059d1abull, "Pillow's BOX resize, down first, to the byte");
    check(fnv(vk::resizeLanczos(tall.data(), 7, 20, 6, 5)) == 0xfdc094b0d4dd1593ull, "Pillow's LANCZOS resize, down first, to the byte");
    // NumPy's pairwise sum: 3000 values, not the running sum's result
    std::vector<float> v(3000);
    for (size_t i = 0; i < v.size(); ++i) v[i] = float(double((i * 7919) % 1000) / 7.0);
    const float s = vk::numpySum(v.data(), v.size());
    uint32_t bits = 0;
    std::memcpy(&bits, &s, 4);
    check(bits == 0x48510ddcu, "NumPy's float32 sum to the bit");
}

// ---- a conversion end to end

// a made-up original: w x h, its pixels from (x, y) by `seed`; or a mask (alpha only)
cr3::Image original(int w, int h, int seed, bool mask) {
    cr3::Image im;
    im.width = w, im.height = h, im.alphaOnly = mask;
    im.rgba.resize(size_t(w) * size_t(h) * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &im.rgba[(size_t(y) * size_t(w) + size_t(x)) * 4];
            if (mask) p[0] = p[1] = p[2] = 0, p[3] = uint8_t((x * 16 + y * 5 * seed) & 255);
            else p[0] = uint8_t(y * 15 + seed * 40), p[1] = uint8_t((x * 13) ^ (seed * 77)), p[2] = uint8_t((x + y) * 7 + seed * 9), p[3] = 255;
        }
    return im;
}
// its upscale (nearest, s times), as a pack's .dds: RGBA8, or R8 for a mask
std::vector<uint8_t> upscaleDds(const cr3::Image& im, int s) {
    const int W = im.width * s, H = im.height * s;
    std::vector<uint8_t> data;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const uint8_t* p = &im.rgba[(size_t(y / s) * size_t(im.width) + size_t(x / s)) * 4];
            if (im.alphaOnly) data.push_back(p[3]);
            else data.insert(data.end(), p, p + 4);
        }
    return dds(W, H, nullptr, im.alphaOnly ? 61 : 28, data);
}
void save(const fs::path& p, const std::vector<uint8_t>& d) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}
std::vector<uint8_t> load(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
// a PNG read whole (stb): its size and pixels; false if it isn't one
bool png(const fs::path& p, int& w, int& h, std::vector<uint8_t>* out = nullptr) {
    const std::vector<uint8_t> f = load(p);
    int n = 0;
    stbi_uc* d = f.empty() ? nullptr : stbi_load_from_memory(f.data(), int(f.size()), &w, &h, &n, 4);
    if (!d) return false;
    if (out) out->assign(d, d + size_t(w) * size_t(h) * 4);
    stbi_image_free(d);
    return true;
}

void conversion() {
    namespace vk = cr3::vita3k;
    const fs::path root = fs::temp_directory_path() / ("cr-vita3k-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path pack = root / "textures" / "vita3k", out = root / "textures" / "hd";
    std::vector<cr3::Image> pics = {original(16, 16, 1, false), original(16, 16, 2, false), original(32, 16, 3, false), original(16, 16, 4, true),
                                    original(16, 16, 1, false)}; // (the last the first again: one export)
    pics[1].bottomUp = true; // (stored bottom-up, as a Vita GXT: compared and written upright)
    std::vector<std::string> names;
    for (const cr3::Image& im : pics) names.push_back(cr3::hashName(cr3::imageHash(im)));
    // the pack: each upscaled 4x (the second from its upright rows), in folders, one name in capitals
    std::vector<fs::path> files = {pack / "a" / "one.dds", pack / "b" / "Two.DDS", pack / "three.dds", pack / "mask.dds"};
    for (size_t i = 0; i < 4; ++i) {
        cr3::Image up = pics[i];
        if (up.bottomUp) {
            const size_t row = size_t(up.width) * 4;
            for (int y = 0; y < up.height / 2; ++y)
                std::swap_ranges(up.rgba.begin() + std::ptrdiff_t(row * size_t(y)), up.rgba.begin() + std::ptrdiff_t(row * size_t(y + 1)),
                                 up.rgba.begin() + std::ptrdiff_t(row * size_t(up.height - 1 - y)));
        }
        save(files[i], upscaleDds(up, 4));
    }
    save(pack / "readme.txt", {'h', 'i'});
    const std::vector<vk::PackFile> listed = vk::listPack(pack.string());
    check(listed.size() == 4 && listed[0].rel == "a/one.dds" && listed[1].rel == "b/Two.DDS" && listed[2].rel == "mask.dds", "the pack's .dds listed, sorted");
    // the copy: decoded from memory, as the game's archive would give them
    vk::Originals o;
    o.count = pics.size();
    o.key = "test copy";
    o.decode = [&](size_t i, cr3::Image& im) { return im = pics[i], true; };
    vk::Options opt;
    opt.threads = 2;
    // other pictures in the folder: an upscale of the player's own (another name), and one under the name a match takes
    fs::create_directories(out);
    save(out / "0123456789abcdef.png", {1, 2, 3});
    save(out / (names[2] + ".png"), {4, 5, 6});
    vk::Summary sum;
    std::vector<double> seen;
    const auto progress = [&](const vk::Progress& p) { return seen.push_back(p.fraction), true; };
    vk::Outcome r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::Converted, "converted: " + sum.error);
    check(sum.originals == 4 && sum.matched == 4 && sum.written == 3 && sum.kept == 1, "4 pictures, 4 matched, 3 written, 1 kept: " +
          std::to_string(sum.originals) + " " + std::to_string(sum.matched) + " " + std::to_string(sum.written) + " " + std::to_string(sum.kept));
    check(!seen.empty() && seen.back() == 1.0, "its progress to the end");
    int w = 0, h = 0;
    std::vector<uint8_t> got;
    check(png(out / (names[0] + ".png"), w, h, &got) && w == 64 && h == 64, "the first written, the pack's size");
    {
        cr3::DdsPicture d;
        check(cr3::loadDds(files[0].string(), d) && got == d.rgba, "its pixels the pack's");
    }
    check(png(out / (names[1] + ".png"), w, h, &got) && w == 64 && got[0] == pics[1].rgba[size_t(15 * 16) * 4], "a bottom-up original's upright");
    check(png(out / (names[3] + ".png"), w, h, &got) && w == 64 && got[0] == 0 && got[3] == pics[3].rgba[3], "a mask's in alpha");
    check(load(out / (names[2] + ".png")) == std::vector<uint8_t>{4, 5, 6}, "another picture under a match's name left alone");
    check(load(out / "0123456789abcdef.png") == std::vector<uint8_t>{1, 2, 3}, "another picture left alone");
    for (const char* f : {"vita3k_pack.json", "vita3k_pack_written.json", "vita3k_pack.csv"}) check(fs::exists(out / f), std::string(f) + " written");
    {
        const std::vector<uint8_t> j = load(out / "vita3k_pack_written.json");
        const std::string t(j.begin(), j.end());
        check(t.find(names[0]) != std::string::npos && t.find(names[2]) == std::string::npos && t.find("0123456789abcdef") == std::string::npos,
              "the written list: its own pictures alone");
    }
    // unchanged: not converted again
    r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::UpToDate, "an unchanged pack not converted again");
    o.key = "another copy";
    check(!vk::upToDate(out.string(), vk::stateKey(vk::listPack(pack.string()), o.key)), "another copy: converted again");
    o.key = "test copy";
    // changed: the second's file gone, the mask's written over by the player - both no longer matched
    fs::remove(files[1]);
    fs::remove(files[3]);
    save(out / (names[3] + ".png"), {7, 7, 7, 7});
    r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::Converted && sum.written == 1 && sum.removed == 1, "a changed pack converted again, one written, one removed: " +
          std::to_string(sum.written) + " written, " + std::to_string(sum.removed) + " removed");
    check(!fs::exists(out / (names[1] + ".png")), "what the earlier run wrote and this one doesn't removed");
    check(load(out / (names[3] + ".png")) == std::vector<uint8_t>{7, 7, 7, 7}, "one changed since kept");
    check(fs::exists(out / (names[0] + ".png")) && load(out / "0123456789abcdef.png") == std::vector<uint8_t>{1, 2, 3}, "the rest as they were");
    // cancelled while it writes: no half-written picture, nothing removed, finished by the next run
    const std::string keyBefore = vk::stateKey(vk::listPack(pack.string()), o.key); // (converted: the folder's state)
    check(vk::upToDate(out.string(), keyBefore), "the converted pack's state recorded");
    save(files[1], upscaleDds(original(16, 16, 2, false), 4)); // (pics[1] upright: its own)
    {
        cr3::Image up = pics[1];
        up.bottomUp = false;
        const size_t row = 64;
        for (int y = 0; y < 8; ++y)
            std::swap_ranges(up.rgba.begin() + std::ptrdiff_t(row * size_t(y)), up.rgba.begin() + std::ptrdiff_t(row * size_t(y + 1)),
                             up.rgba.begin() + std::ptrdiff_t(row * size_t(15 - y)));
        save(files[1], upscaleDds(up, 4));
    }
    for (int k = 0; k < 6; ++k) { // (more to write, each a while - 512 x 512 -: copies of the first, each its own picture by a pixel)
        cr3::Image extra = original(16, 16, 1, false);
        extra.rgba[0] = uint8_t(100 + k * 20), extra.rgba[4] = uint8_t(k * 30);
        pics.push_back(extra);
        names.push_back(cr3::hashName(cr3::imageHash(extra)));
        save(pack / ("extra" + std::to_string(k) + ".dds"), upscaleDds(extra, 32));
    }
    o.count = pics.size();
    opt.threads = 1;
    bool writing = false;
    const auto cancelWriting = [&](const vk::Progress& p) { // (cancelled with two more written, the worker going on meanwhile)
        if (p.stage != vk::Stage::Writing) return true;
        writing = true;
        for (int waited = 0; waited < 10000; ++waited) {
            size_t n = 0;
            for (const auto& e : fs::directory_iterator(out)) n += e.path().extension() == ".png";
            if (n >= 4 + 2) break; // (the 4 there before)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    r = vk::convert(pack.string(), out.string(), o, opt, cancelWriting, sum);
    check(writing && r == vk::Outcome::Cancelled, "cancelled while it writes");
    size_t pngs = 0;
    for (const auto& e : fs::directory_iterator(out)) {
        const std::string n = e.path().filename().string();
        check(n.find(".part") == std::string::npos, "no half-written picture left: " + n);
        if (n.size() == 20 && n.compare(16, 4, ".png") == 0 && n != names[2] + ".png" && n != names[3] + ".png" && n != "0123456789abcdef.png")
            check(png(e.path(), w, h) && (w == 64 || w == 512), "a whole picture: " + n), ++pngs;
    }
    check(pngs >= 3 && pngs < 9, "cut short: some written, not all - " + std::to_string(pngs)); // (the first there before)
    check(!vk::upToDate(out.string(), vk::stateKey(vk::listPack(pack.string()), o.key)), "cut short: not marked converted");
    check(!vk::upToDate(out.string(), keyBefore), "cut short: the pack converted before no longer marked converted either - the folder holds this run's");
    save(out / (names[5] + ".png.part"), {1}); // (as a run stopped dead - the power gone - leaves one)
    r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::Converted && sum.removed == 0, "the next run finishes it");
    check(!fs::exists(out / (names[5] + ".png.part")), "a half-written picture's leftover cleared");
    for (size_t i : {size_t(0), size_t(1), size_t(5), size_t(6), size_t(10)}) check(png(out / (names[i] + ".png"), w, h), "written: " + names[i]);
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::UpToDate, "then converted");
    // no pack: nothing
    check(vk::convert((root / "none").string(), out.string(), o, opt, progress, sum) == vk::Outcome::NoPack, "no pack");
    std::error_code ec;
    fs::remove_all(root, ec);
}

// a file's stamp as the converter takes it (SDL's: size, modification time in ns)
std::pair<long long, long long> stampOf(const fs::path& p) {
    SDL_PathInfo info{};
    if (!SDL_GetPathInfo(p.string().c_str(), &info)) return {-1, -1};
    return {(long long)info.size, (long long)info.modify_time};
}

// what it owns, kept apart from what isn't: a run killed while it wrote, the manifest that can't be written, the state
// of a pack it no longer holds, a picture that couldn't be read now, two conversions into one folder at once
void ownership() {
    namespace vk = cr3::vita3k;
    const fs::path root = fs::temp_directory_path() / ("cr-vita3k-own-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path pack = root / "vita3k", out = root / "hd";
    std::vector<cr3::Image> pics = {original(16, 16, 1, false), original(16, 16, 2, false), original(32, 16, 3, false)};
    std::vector<std::string> names;
    for (size_t i = 0; i < pics.size(); ++i) {
        names.push_back(cr3::hashName(cr3::imageHash(pics[i])));
        save(pack / ("p" + std::to_string(i) + ".dds"), upscaleDds(pics[i], 4));
    }
    vk::Originals o;
    o.count = pics.size();
    o.key = "test copy";
    o.decode = [&](size_t i, cr3::Image& im) { return im = pics[i], true; };
    vk::Options opt;
    opt.threads = 2;
    const auto progress = [](const vk::Progress&) { return true; };
    vk::Summary sum;
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written == 3, "converted: " + sum.error);
    // 1. a run killed while it wrote (as it leaves things): all three planned, the journal knowing the first as written;
    // the second the player's since (changed, the journal not knowing it), the third the one of its own there before
    const std::vector<uint8_t> first = load(out / (names[0] + ".png"));
    const auto s0 = stampOf(out / (names[0] + ".png")), s2 = stampOf(out / (names[2] + ".png"));
    save(out / (names[1] + ".png"), {9, 9, 9});
    const auto s1 = stampOf(out / (names[1] + ".png"));
    const auto st = [](std::pair<long long, long long> s) { return "[" + std::to_string(s.first) + ", " + std::to_string(s.second) + "]"; };
    {
        const std::string m = "{\"out\": \"" + out.generic_string() + "\", \"files\": {}, \"planned\": {\"" + names[0] + "\": [-1, -1], \"" + names[1] +
                              "\": [-1, -1], \"" + names[2] + "\": " + st(s2) + "}}";
        save(out / "vita3k_pack_written.json", std::vector<uint8_t>(m.begin(), m.end()));
        const std::string j = names[0] + " " + std::to_string(s0.first) + " " + std::to_string(s0.second) + "\n" + names[1] + " " +
                              std::to_string(s1.first + 1) + " " + std::to_string(s1.second) + "\n";
        save(out / "vita3k_pack_written.journal", std::vector<uint8_t>(j.begin(), j.end()));
        fs::remove(out / "vita3k_pack.json");
    }
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Converted, "after a run killed while it wrote: " + sum.error);
    check(sum.written == 2 && sum.kept == 1, "its own pictures written again, the changed one kept: " + std::to_string(sum.written) + " written, " +
                                                  std::to_string(sum.kept) + " kept");
    check(load(out / (names[1] + ".png")) == std::vector<uint8_t>{9, 9, 9}, "the player's picture under a planned name left alone");
    check(load(out / (names[0] + ".png")) == first, "the one the journal knew: its own");
    check(!fs::exists(out / "vita3k_pack_written.journal"), "the journal gone once all is listed");
    {
        const std::vector<uint8_t> j = load(out / "vita3k_pack_written.json");
        const std::string t(j.begin(), j.end());
        check(t.find(names[1]) == std::string::npos && t.find(names[0]) != std::string::npos && t.find("planned") == std::string::npos,
              "the list: its own alone, nothing planned - " + t);
    }
    // 2. the list can't be written: refused before a picture is written, not marked converted
    fs::remove(out / (names[1] + ".png"));
    save(pack / "p1.dds", upscaleDds(pics[1], 8)); // (changed: converted again)
    const std::vector<uint8_t> list = load(out / "vita3k_pack_written.json");
    fs::remove(out / "vita3k_pack_written.json");
    fs::create_directories(out / "vita3k_pack_written.json" / "in-the-way");
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Failed && sum.error.find("vita3k_pack_written.json") != std::string::npos,
          "the list can't be written: refused - " + sum.error);
    check(!fs::exists(out / (names[1] + ".png")), "nothing written without its record");
    check(!vk::upToDate(out.string(), vk::stateKey(vk::listPack(pack.string()), o.key)), "not marked converted");
    fs::remove_all(out / "vita3k_pack_written.json");
    save(out / "vita3k_pack_written.json", list);
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written == 3, "then converted: " + sum.error);
#ifndef _WIN32
    // 3. a pack file that can't be read now (no permission - as one the system won't give yet): its matches unknown -
    // nothing removed on its account, not marked converted; once it reads, converted
    if (::geteuid() != 0) {
        save(pack / "p2.dds", upscaleDds(pics[2], 8)); // (changed, so converted again)
        fs::permissions(pack / "p2.dds", fs::perms::none);
        check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Failed && sum.error.find("tried again") != std::string::npos,
              "a pack file that can't be read now: a failure, tried again - " + sum.error);
        check(fs::exists(out / (names[2] + ".png")), "its earlier picture not removed");
        check(!vk::upToDate(out.string(), vk::stateKey(vk::listPack(pack.string()), o.key)), "not marked converted");
        fs::permissions(pack / "p2.dds", fs::perms::owner_read | fs::perms::owner_write);
        check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written >= 1, "once it reads: converted - " + sum.error);
    }
    // 4. another conversion into the folder now: refused, nothing touched
    {
        save(pack / "p0.dds", upscaleDds(pics[0], 8));
        const int fd = ::open((out / "vita3k_pack.lock").string().c_str(), O_CREAT | O_RDWR, 0644);
        check(fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0, "the lock taken");
        check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Failed && sum.error.find("another conversion") != std::string::npos,
              "another conversion running: refused - " + sum.error);
        if (fd >= 0) ::close(fd);
        check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::Converted, "let go: converted - " + sum.error);
    }
#endif
    std::error_code ec;
    fs::remove_all(root, ec);
}

// ---- a pack as the archive it was downloaded in
#ifdef CR_HAVE_LIBARCHIVE
struct Member {
    std::string name;
    std::vector<uint8_t> data;
    char kind = 'f'; // f a file, l a symbolic link, h a hard link, d a folder
    std::string target;
};
// written with libarchive's own writer: a .7z (LZMA, solid) or a .zip
bool writeArchive(const fs::path& to, bool sevenZip, const std::vector<Member>& members) {
    archive* a = archive_write_new();
    if (sevenZip) archive_write_set_format_7zip(a);
    else archive_write_set_format_zip(a);
    bool ok = archive_write_open_filename(a, to.string().c_str()) == ARCHIVE_OK;
    for (const Member& m : members) {
        if (!ok) break;
        archive_entry* e = archive_entry_new();
        archive_entry_set_pathname(e, m.name.c_str());
        archive_entry_set_perm(e, 0644);
        archive_entry_set_mtime(e, 1700000000, 0);
        if (m.kind == 'd') archive_entry_set_filetype(e, AE_IFDIR);
        else if (m.kind == 'l') archive_entry_set_filetype(e, AE_IFLNK), archive_entry_set_symlink(e, m.target.c_str());
        else {
            archive_entry_set_filetype(e, AE_IFREG);
            if (m.kind == 'h') archive_entry_set_hardlink(e, m.target.c_str());
            archive_entry_set_size(e, la_int64_t(m.kind == 'h' ? 0 : m.data.size()));
        }
        ok = archive_write_header(a, e) >= ARCHIVE_WARN;
        if (ok && m.kind == 'f' && !m.data.empty()) ok = archive_write_data(a, m.data.data(), m.data.size()) == la_ssize_t(m.data.size());
        archive_entry_free(e);
    }
    ok = archive_write_close(a) == ARCHIVE_OK && ok;
    archive_write_free(a);
    return ok;
}

void archives() {
    namespace vk = cr3::vita3k;
    const fs::path root = fs::temp_directory_path() / ("cr-vita3k-archive-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::vector<cr3::Image> pics = {original(16, 16, 1, false), original(16, 16, 2, false), original(32, 16, 3, false), original(16, 16, 4, true)};
    std::vector<std::string> names;
    for (const cr3::Image& im : pics) names.push_back(cr3::hashName(cr3::imageHash(im)));
    vk::Originals o;
    o.count = pics.size();
    o.key = "test copy";
    o.decode = [&](size_t i, cr3::Image& im) { return im = pics[i], true; };
    vk::Options opt;
    opt.threads = 2;
    opt.openArchive = vk::packArchiveOpener();
    opt.queueBytes = 40000; // (less than two files: the reader waits on the workers)
    const auto progress = [](const vk::Progress&) { return true; };
    std::vector<std::vector<uint8_t>> dds;
    for (const cr3::Image& im : pics) dds.push_back(upscaleDds(im, 4));
    // the same pack as loose files, for what the archives must give
    const fs::path loose = root / "loose", looseOut = root / "loose-hd";
    save(loose / "Genes" / "one.dds", dds[0]), save(loose / "Genes" / "two.dds", dds[1]), save(loose / "three.dds", dds[2]), save(loose / "mask.dds", dds[3]);
    vk::Summary sum;
    check(vk::convert(loose.string(), looseOut.string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written == 4, "the loose pack converted");
    const auto sameAsLoose = [&](const fs::path& out, const std::string& what) {
        for (const std::string& n : names) check(load(out / (n + ".png")) == load(looseOut / (n + ".png")), what + ": " + n + " as the loose pack's");
    };
    // 1. a solid 7z in one folder (left out of the names), with what isn't a pack file or leaves the archive among them
    const fs::path game = root / "game", pack = game / "vita3k", out = game / "hd";
    fs::create_directories(pack);
    const fs::path sz = pack / "PCSG00500-pack.7z";
    check(writeArchive(sz, true,
                       {{"PCSG00500/", {}, 'd'},
                        {"PCSG00500/Genes/one.dds", dds[0]},
                        {"PCSG00500/readme.txt", {'h', 'i'}},
                        {"PCSG00500/Genes/two.dds", dds[1]},
                        {"PCSG00500/three.dds", dds[2]},
                        {"PCSG00500/mask.dds", dds[3]},
                        {"PCSG00500/link.dds", {}, 'l', "../../../etc/passwd"},
                        {"PCSG00500/../escaped.dds", dds[0]},
                        {"/absolute.dds", dds[1]},
                        {"C:/drive.dds", dds[2]}}),
          "a .7z written");
    {
        std::string why;
        std::vector<vk::ArchiveEntry> listed;
        auto reader = opt.openArchive(sz.string(), why);
        check(reader && reader->list(listed, why), "the .7z listed: " + why);
        std::vector<std::string> got;
        for (const vk::ArchiveEntry& e : listed) got.push_back(e.name);
        check(got == std::vector<std::string>{"PCSG00500/Genes/one.dds", "PCSG00500/Genes/two.dds", "PCSG00500/three.dds", "PCSG00500/mask.dds"},
              "the .dds inside it alone - not the link, the names leaving it, the other file");
    }
    { // (stopped between entries too - the other files passed over, a solid block decoded to do so -: none read after)
        std::string why;
        auto reader = opt.openArchive(sz.string(), why);
        size_t got = 0, between = 0;
        const bool ok = reader && reader->read(
                                      [&](size_t i) {
                                          if (i == vk::ArchiveReader::kBetween) return ++between, got ? -1 : 0;
                                          return 1;
                                      },
                                      [&](size_t, std::vector<uint8_t>&, const std::string&) { return ++got, true; }, why);
        check(ok && got == 1 && between >= 1, "stopped at the file after the first .dds: " + std::to_string(got) + " read - " + why);
    }
    const std::vector<vk::PackFile> listed = vk::listPack(pack.string());
    check(listed.size() == 1 && listed[0].archive && listed[0].rel == "PCSG00500-pack.7z", "the archive is the pack");
    vk::Outcome r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::Converted && sum.packFiles == 4 && sum.matched == 4 && sum.written == 4, "the .7z converted: " + sum.error);
    sameAsLoose(out, "from the .7z");
    {
        const std::vector<uint8_t> csv = load(out / "vita3k_pack.csv");
        const std::string t(csv.begin(), csv.end());
        check(t.find("pack,Genes/one.dds,") != std::string::npos && t.find("PCSG00500/") == std::string::npos && t.find("escaped") == std::string::npos,
              "its files named as in the folder it holds");
    }
    // unchanged: not converted again; the archive alone given (--convert-vita3k <archive>): the same key
    check(vk::convert(pack.string(), out.string(), o, opt, progress, sum) == vk::Outcome::UpToDate, "an unchanged archive not converted again");
    check(vk::convert(sz.string(), (root / "alone").string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written == 4, "the archive given alone");
    sameAsLoose(root / "alone", "the archive given alone");
    // 2. a .zip beside it and a loose file: one pack, each archive's files under its name
    check(writeArchive(pack / "more.zip", false, {{"three.dds", dds[2]}, {"sub/link.dds", {}, 'l', "three.dds"}}), "a .zip written");
    save(pack / "loose" / "mask.dds", dds[3]);
    r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
    check(r == vk::Outcome::Converted && sum.packFiles == 6, "an archive's change converted again, .7z, .zip and the loose file as one pack: " +
          std::to_string(sum.packFiles) + " files " + sum.error);
    {
        const std::vector<uint8_t> csv = load(out / "vita3k_pack.csv");
        const std::string t(csv.begin(), csv.end());
        check(t.find("pack,PCSG00500-pack.7z/Genes/one.dds,") != std::string::npos && t.find("pack,more.zip/three.dds,") != std::string::npos &&
                  t.find("pack,loose/mask.dds,") != std::string::npos && t.find("link") == std::string::npos,
              "each archive's under its name");
    }
    sameAsLoose(out, "from the archives and the loose file");
    fs::remove(pack / "more.zip");
    fs::remove_all(pack / "loose");
    // 3. a damaged archive: refused with a message, the folder as it was (its state too - converted again once whole)
    {
        std::vector<uint8_t> whole = load(sz);
        const std::vector<uint8_t> before = load(out / "vita3k_pack.json");
        for (const size_t cut : {whole.size() / 2, size_t(40), whole.size() - 7}) {
            save(sz, std::vector<uint8_t>(whole.begin(), whole.begin() + std::ptrdiff_t(cut)));
            r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
            check(r == vk::Outcome::Failed && !sum.error.empty(), "an archive cut to " + std::to_string(cut) + " bytes refused: " + sum.error);
            check(load(out / "vita3k_pack.json") == before, "the state as it was");
        }
        std::vector<uint8_t> garbled = whole; // (its compressed data damaged: refused, or the pictures it holds unreadable)
        for (size_t i = 64; i < garbled.size() - 200; i += 97) garbled[i] ^= 0x5a;
        save(sz, garbled);
        r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
        check(r == vk::Outcome::Failed || (r == vk::Outcome::Converted && sum.written < 4), "a garbled archive: no crash, not taken as whole");
        save(sz, whole);
        for (const auto& e : fs::directory_iterator(out)) check(e.path().extension() != ".part", "no half-written picture");
        // (an archive given that isn't one: refused)
        save(pack / "notreally.zip", {'n', 'o', 'p', 'e'});
        r = vk::convert(pack.string(), out.string(), o, opt, progress, sum);
        check(r == vk::Outcome::Failed && sum.error.find("notreally.zip") != std::string::npos, "not an archive: refused - " + sum.error);
        fs::remove(pack / "notreally.zip");
    }
    // 4. cancelled while it reads the archive: nothing written then, the next run finishes it
    {
        const fs::path out2 = root / "cancelled";
        bool asked = false;
        r = vk::convert(pack.string(), out2.string(), o, opt,
                        [&](const vk::Progress& p) { return p.stage != vk::Stage::Matching || !(asked = true); }, sum);
        check(asked && r == vk::Outcome::Cancelled, "cancelled while it reads the archive");
        check(vk::convert(pack.string(), out2.string(), o, opt, progress, sum) == vk::Outcome::Converted && sum.written == 4, "the next run finishes it");
    }
    // 5. a build without archives: said so
    {
        vk::Options none = opt;
        none.openArchive = nullptr;
        r = vk::convert(pack.string(), (root / "none").string(), o, none, progress, sum);
        check(r == vk::Outcome::Failed && sum.error.find("archives") != std::string::npos, "no reader: said so - " + sum.error);
    }
    std::error_code ec;
    fs::remove_all(root, ec);
}
#else
void archives() { std::printf("vita3k pack: no libarchive - the archive cases skipped\n"); }
#endif

} // namespace

int main() {
    decoders();
    arithmetic();
    conversion();
    ownership();
    archives();
    if (problems) return std::fprintf(stderr, "vita3k pack: %d problems\n", problems), 1;
    std::printf("vita3k pack: all good\n");
    return 0;
}
