#include "assets/dds.hpp"

#include <SDL3/SDL.h>

#include <cstring>
#include <memory>

namespace cr3 {

namespace {

uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

bool fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}

// RGB 565 -> 8-bit, by bit replication
void colour565(uint16_t c, int* o) {
    const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    o[0] = r << 3 | r >> 2, o[1] = g << 2 | g >> 4, o[2] = b << 3 | b >> 2;
}

// A BC1 colour block (BC2's and BC3's always four colours), Pillow's way: the thirds and the half rounded down
void colourBlock(const uint8_t* b, bool alwaysFour, uint8_t (*px)[4]) {
    const uint16_t c0 = rd16(b), c1 = rd16(b + 2);
    int p0[3], p1[3];
    colour565(c0, p0);
    colour565(c1, p1);
    uint8_t pal[4][4];
    for (int k = 0; k < 3; ++k) {
        pal[0][k] = uint8_t(p0[k]), pal[1][k] = uint8_t(p1[k]);
        if (c0 > c1 || alwaysFour) pal[2][k] = uint8_t((2 * p0[k] + p1[k]) / 3), pal[3][k] = uint8_t((p0[k] + 2 * p1[k]) / 3);
        else pal[2][k] = uint8_t((p0[k] + p1[k]) / 2), pal[3][k] = 0;
    }
    pal[0][3] = pal[1][3] = pal[2][3] = 255;
    pal[3][3] = c0 > c1 || alwaysFour ? 255 : 0;
    const uint32_t idx = rd32(b + 4);
    for (int i = 0; i < 16; ++i) std::memcpy(px[i], pal[(idx >> (2 * i)) & 3], 4);
}

void decodeBlocks(const uint8_t* src, int w, int h, int bc, uint8_t* out) {
    const int bw = (w + 3) / 4, bh = (h + 3) / 4, bytes = bc == 1 ? 8 : 16;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* b = src + (size_t(by) * size_t(bw) + size_t(bx)) * size_t(bytes);
            uint8_t px[16][4];
            colourBlock(bc == 1 ? b : b + 8, bc != 1, px);
            if (bc == 2) { // explicit 4-bit alpha
                for (int i = 0; i < 16; ++i) px[i][3] = uint8_t(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else if (bc == 3) { // interpolated alpha
                const int a0 = b[0], a1 = b[1];
                int pal[8] = {a0, a1};
                for (int k = 2; k < 8; ++k)
                    pal[k] = a0 > a1 ? ((8 - k) * a0 + (k - 1) * a1) / 7 : k < 6 ? ((6 - k) * a0 + (k - 1) * a1) / 5 : k == 6 ? 0 : 255;
                uint64_t bits = 0;
                for (int k = 0; k < 6; ++k) bits |= uint64_t(b[2 + k]) << (8 * k);
                for (int i = 0; i < 16; ++i) px[i][3] = uint8_t(pal[(bits >> (3 * i)) & 7]);
            }
            for (int i = 0; i < 16; ++i) {
                const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < w && y < h) std::memcpy(out + (size_t(y) * size_t(w) + size_t(x)) * 4, px[i], 4);
            }
        }
}

// an uncompressed layout: bytes a pixel, and each of R G B A's byte in it (-1: none - alpha 255, a colour 0)
struct Plain {
    int bytes;
    int at[4];
    bool luminance; // one value for R, G and B (at[0])
    bool single;    // the value alone: (0, 0, 0, value)
};

void decodePlain(const uint8_t* src, int w, int h, const Plain& p, uint8_t* out) {
    for (size_t i = 0, n = size_t(w) * size_t(h); i < n; ++i) {
        const uint8_t* s = src + i * size_t(p.bytes);
        uint8_t* o = out + i * 4;
        if (p.single) {
            o[0] = o[1] = o[2] = 0, o[3] = s[p.at[0]];
            continue;
        }
        for (int c = 0; c < 3; ++c) o[c] = p.at[p.luminance ? 0 : c] >= 0 ? s[p.at[p.luminance ? 0 : c]] : 0;
        o[3] = p.at[3] >= 0 ? s[p.at[3]] : 255;
    }
}

// a legacy header's channel mask -> its byte in a pixel of `bytes` (-1: no such channel, -2: not a whole byte)
int maskByte(uint32_t mask, int bytes) {
    if (!mask) return -1;
    for (int k = 0; k < bytes; ++k)
        if (mask == 0xffu << (8 * k)) return k;
    return -2;
}

} // namespace

bool decodeDds(const uint8_t* data, size_t size, DdsPicture& out, std::string* error) {
    out = DdsPicture();
    // the header: "DDS ", then 124 bytes (its pixel format at 76 .. 108), then DX10's 20 if its four-CC says so
    if (!data || size < 128 || std::memcmp(data, "DDS ", 4) != 0) return fail(error, "not a .dds");
    if (rd32(data + 4) != 124 || rd32(data + 76) != 32) return fail(error, "a damaged .dds header");
    const uint32_t h = rd32(data + 12), w = rd32(data + 16);
    if (!w || !h || w > uint32_t(kDdsMaxSide) || h > uint32_t(kDdsMaxSide) || uint64_t(w) * h > kDdsMaxPixels)
        return fail(error, "a size it can't be (" + std::to_string(w) + " x " + std::to_string(h) + ")");
    const uint32_t pfFlags = rd32(data + 80);
    const bool dx10 = std::memcmp(data + 84, "DX10", 4) == 0;
    size_t offset = 128;
    int bc = 0;
    Plain plain{0, {-1, -1, -1, -1}, false, false};
    std::string format;
    if (dx10) {
        if (size < 148) return fail(error, "a damaged .dds header (DX10)");
        offset = 148;
        const uint32_t dxgi = rd32(data + 128);
        switch (dxgi) {
        case 71: case 72: bc = 1, format = "DX10 BC1"; break;
        case 74: case 75: bc = 2, format = "DX10 BC2"; break;
        case 77: case 78: bc = 3, format = "DX10 BC3"; break;
        case 61: plain = {1, {0, -1, -1, -1}, false, true}, format = "DX10 R8"; break;
        case 49: plain = {2, {0, -1, -1, 1}, true, false}, format = "DX10 R8G8"; break; // (the Vita's U8U8: luminance, alpha)
        case 28: case 29: plain = {4, {0, 1, 2, 3}, false, false}, format = "DX10 R8G8B8A8"; break;
        case 87: case 91: plain = {4, {2, 1, 0, 3}, false, false}, format = "DX10 B8G8R8A8"; break;
        default: return fail(error, "a DX10 format it doesn't read (" + std::to_string(dxgi) + ")");
        }
    } else if (pfFlags & 0x4) { // (DDPF_FOURCC)
        if (std::memcmp(data + 84, "DXT1", 4) == 0) bc = 1, format = "DXT1";
        else if (std::memcmp(data + 84, "DXT3", 4) == 0) bc = 2, format = "DXT3";
        else if (std::memcmp(data + 84, "DXT5", 4) == 0) bc = 3, format = "DXT5";
        else return fail(error, "a compression it doesn't read (" + std::string(reinterpret_cast<const char*>(data + 84), 4) + ")");
    } else { // (uncompressed: its bits a pixel and the channels' masks)
        const uint32_t bits = rd32(data + 88);
        const uint32_t m[4] = {rd32(data + 92), rd32(data + 96), rd32(data + 100), rd32(data + 104)};
        const bool alpha = pfFlags & 0x1; // (DDPF_ALPHAPIXELS)
        if ((pfFlags & 0x20000) && bits == 8) plain = {1, {maskByte(m[0], 1), -1, -1, -1}, true, true}, format = "L8"; // (DDPF_LUMINANCE)
        else if ((pfFlags & 0x20000) && bits == 16 && alpha) plain = {2, {maskByte(m[0], 2), -1, -1, maskByte(m[3], 2)}, true, false}, format = "L8A8";
        else if ((pfFlags & 0x40) && (bits == 32 || bits == 24)) { // (DDPF_RGB)
            const int bytes = int(bits / 8);
            plain = {bytes, {maskByte(m[0], bytes), maskByte(m[1], bytes), maskByte(m[2], bytes), alpha ? maskByte(m[3], bytes) : -1}, false, false};
            format = bits == 32 ? "RGBA32" : "RGB24";
        } else
            return fail(error, "an uncompressed layout it doesn't read");
        for (int c = 0; c < 4; ++c)
            if (plain.at[c] == -2 || (c == 0 && plain.at[c] < 0)) return fail(error, "channel masks it doesn't read");
    }
    // the largest level: whole, inside the file
    const uint64_t need = bc ? uint64_t((w + 3) / 4) * ((h + 3) / 4) * (bc == 1 ? 8 : 16) : uint64_t(w) * h * uint64_t(plain.bytes);
    if (size - offset < need) return fail(error, "truncated (" + std::to_string(size - offset) + " of " + std::to_string(need) + " bytes)");
    out.width = int(w), out.height = int(h);
    out.format = format;
    out.oneChannel = plain.single;
    out.rgba.assign(size_t(w) * h * 4, 0);
    if (bc) decodeBlocks(data + offset, int(w), int(h), bc, out.rgba.data());
    else decodePlain(data + offset, int(w), int(h), plain, out.rgba.data());
    return true;
}

bool decodeDds(const std::vector<uint8_t>& file, DdsPicture& out, std::string* error) { return decodeDds(file.data(), file.size(), out, error); }

bool loadDds(const std::string& path, DdsPicture& out, std::string* error) {
    out = DdsPicture();
    // (closed however it ends - the allocation below can throw)
    std::unique_ptr<SDL_IOStream, bool (*)(SDL_IOStream*)> f(SDL_IOFromFile(path.c_str(), "rb"), &SDL_CloseIO);
    if (!f) return fail(error, "can't be opened");
    const Sint64 n = SDL_GetIOSize(f.get());
    // (the size first: a file far over the largest picture's - 8192 x 8192, 4 bytes a pixel - is no pack's)
    if (n < 0 || uint64_t(n) > kDdsMaxPixels * 4 + 4096) return fail(error, n < 0 ? "can't be read" : "too large");
    std::vector<uint8_t> file(static_cast<size_t>(n));
    const bool read = SDL_ReadIO(f.get(), file.data(), file.size()) == file.size();
    f.reset();
    if (!read) return fail(error, "can't be read");
    return decodeDds(file, out, error);
}

} // namespace cr3
