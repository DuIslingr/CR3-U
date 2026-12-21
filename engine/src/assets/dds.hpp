#pragma once
// DirectDraw Surface (.dds) pictures - a Vita3K texture pack's (assets/vita3k_pack.hpp) - to 8-bit RGBA, the
// largest level, the rows as stored (Vita3K's: the top first). The formats such a pack holds: BC1 / BC2 / BC3
// (DXT1 / DXT3 / DXT5, the legacy header's or DX10's, sRGB or not), and uncompressed R8, R8G8, R8G8B8A8 and
// B8G8R8A8 (DX10), 32- and 24-bit RGB(A) and 8-bit luminance (the legacy header's). Decoded as Pillow decodes
// them (tools/vita3k_pack.py reads them with it): a BC colour block's thirds rounded down, a one-channel picture
// (R8, luminance) as its value alone - `oneChannel`, (0, 0, 0, value) in `rgba` - and R8G8 as luminance and alpha.
// Every header field is checked against the file's size before it is used: a damaged or crafted file is refused,
// never read past its end.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cr3 {

struct DdsPicture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba; // width * height * 4, the first row the file's
    bool oneChannel = false;   // R8 / 8-bit luminance: the value in alpha, the colour black
    std::string format;        // "BC3", "DX10 R8", ... (logs)
};

// The largest side either may have, and the most pixels: a pack's largest picture is 4096 x 4096
inline constexpr int kDdsMaxSide = 16384;
inline constexpr uint64_t kDdsMaxPixels = uint64_t(8192) * 8192;

bool decodeDds(const uint8_t* data, size_t size, DdsPicture& out, std::string* error = nullptr);
bool decodeDds(const std::vector<uint8_t>& file, DdsPicture& out, std::string* error = nullptr);
// The file (a UTF-8 path) read and decoded
bool loadDds(const std::string& path, DdsPicture& out, std::string* error = nullptr);

} // namespace cr3
