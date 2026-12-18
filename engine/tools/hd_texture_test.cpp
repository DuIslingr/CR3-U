// HD textures: a replacement's shape checked; an exported PNG upright with its flags; a PNG replacement
// read back in the Image's own order, and one of the wrong shape left out with the reason
#include "assets/hd_texture.hpp"
#include "assets/image.hpp"
#include "stb/stb_image.h"

#include <chrono>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main() {
    namespace fs = std::filesystem;
    int problems = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) ++problems, std::fprintf(stderr, "hd texture FAILED: %s\n", what);
    };
    check(cr3::hdShapeFits(64, 32, 32, 16), "2x");
    check(cr3::hdShapeFits(32, 16, 32, 16), "its own size");
    check(cr3::hdShapeFits(13, 8, 5, 3), "2.5x, each side rounded");
    check(!cr3::hdShapeFits(64, 64, 32, 16), "a square for a 2:1 picture");
    check(!cr3::hdShapeFits(32, 64, 64, 32), "a picture turned on its side");
    check(!cr3::hdShapeFits(16, 8, 32, 16), "smaller than the original");
    check(!cr3::hdShapeFits(16384, 8192, 64, 32), "over 8192");
    const fs::path root = fs::temp_directory_path() /
                          ("cr-hd-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directories(root)) return std::fprintf(stderr, "hd texture: no folder\n"), 1;
    const std::string dir = root.string() + "/";
    cr3::Image original;
    original.width = original.height = 2;
    original.rgba = {1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255};
    original.bottomUp = true; // (the iPad's PVR flip: the first row the picture's bottom)
    cr3::Image big; // (its rows numbered: row r's red r)
    big.width = big.height = 4;
    big.bottomUp = true;
    for (int r = 0; r < 4; ++r)
        for (int x = 0; x < 4; ++x) big.rgba.insert(big.rgba.end(), {uint8_t(r), uint8_t(x), 200, 255});
    const std::string name = cr3::hashName(cr3::imageHash(original));
    check(cr3::savePngImage(dir + name + ".png", big), "a PNG written");
    std::vector<uint8_t> file;
    { // (closed before the file is written again: Windows won't replace an open file)
        std::ifstream in(dir + name + ".png", std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    check(std::string(file.begin(), file.end()).find(std::string("cr-flags") + '\0') != std::string::npos, "the flags in a tEXt chunk");
    int w = 0, h = 0, n = 0;
    stbi_uc* px = file.empty() ? nullptr : stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &n, 4);
    check(px && w == 4 && h == 4 && px[0] == 3, "the PNG upright: the picture's top row first");
    if (px) stbi_image_free(px);
    cr3::Image out;
    std::string why;
    check(cr3::loadHdImage(dir, original, out, &why) && out.width == 4 && out.height == 4 && out.rgba == big.rgba && out.bottomUp,
          "a PNG replacement read in the Image's own order");
    cr3::Image wide = big; // (4 x 2 for a 2 x 2 picture)
    wide.height = 2, wide.rgba.resize(4 * 2 * 4);
    check(cr3::savePngImage(dir + name + ".png", wide), "a second PNG written");
    check(!cr3::loadHdImage(dir, original, out, &why) && why.find("4x2") != std::string::npos, "the wrong shape left out, saying so");
    std::error_code ec;
    fs::remove_all(root, ec);

    // PVR v3 headers the decoder must refuse: a packed layout wider than its one 32-bit word (16 bits a channel
    // overflowed the stack in decodePacked), and PVRTC data shorter than the blocks its twiddled order reads
    // (4 x 64: 2 x 16 blocks, 256 bytes - w x h / 2 is 128)
    auto pvr3 = [](uint32_t layout, uint32_t bits, int w, int h, size_t data) {
        std::vector<uint8_t> f(52 + data, 0);
        std::memcpy(f.data(), "PVR\x03", 4);
        std::memcpy(&f[8], &layout, 4), std::memcpy(&f[12], &bits, 4);
        std::memcpy(&f[0x18], &h, 4), std::memcpy(&f[0x1c], &w, 4);
        return f;
    };
    const uint32_t rgba = uint32_t('r') | uint32_t('g') << 8 | uint32_t('b') << 16 | uint32_t('a') << 24;
    cr3::Image img;
    check(cr3::decodeImg(pvr3(rgba, 0x08080808u, 2, 2, 16), img) && img.width == 2 && img.format == "PVR3 rgba 8.8.8.8", "PVR3 rgba 8888 read");
    check(!cr3::decodeImg(pvr3(rgba, 0x10101010u, 2, 2, 32), img, &why), "PVR3 rgba 16.16.16.16 (64 bits a pixel) refused");
    check(cr3::decodeImg(pvr3(2, 0, 4, 64, 256), img) && img.width == 4 && img.height == 64, "PVRTC 4 x 64 with its 256 bytes read");
    check(!cr3::decodeImg(pvr3(2, 0, 4, 64, 128), img, &why), "PVRTC 4 x 64 with 128 bytes refused");
    std::printf("hd texture: %d problems\n", problems);
    return problems ? 1 : 0;
}
