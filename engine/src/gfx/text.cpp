#include "gfx/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef CR3_HAVE_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H
#include FT_ADVANCES_H
#endif

#include <set>
#include <unordered_map>

#ifdef __APPLE__
#include <CoreText/CoreText.h>
#endif

namespace cr3 {

namespace {

// UTF-8 to code points (malformed bytes skipped)
std::vector<uint32_t> codePoints(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        bool trail = n && i + size_t(n) <= s.size(); // (its trailing bytes continuation bytes, else the lead alone skipped)
        for (int k = 1; trail && k < n; ++k) trail = (static_cast<unsigned char>(s[i + size_t(k)]) & 0xc0) == 0x80;
        if (!trail) { ++i; continue; }
        uint32_t cp = n == 1 ? c : n == 2 ? c & 0x1f : n == 3 ? c & 0x0f : c & 0x07;
        for (int k = 1; k < n; ++k) cp = cp << 6 | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3f);
        out.push_back(cp);
        i += size_t(n);
    }
    return out;
}

} // namespace

#ifdef CR3_HAVE_FREETYPE

struct TextRasterizer::Impl {
    FT_Library lib = nullptr;
    FT_Face face = nullptr;
    std::vector<FT_Face> fallbacks;
    FT_Face first = nullptr; // (one of them the text is drawn in before the face - fitTo -; nullptr: the face)
    std::vector<uint8_t> bytes; // (a face from memory reads them while it lives)
    // A TrueType glyph without hinting code of its own in a font that hints the rest - the fan
    // translations' accented letters, added to the Vita's Gothic - is drawn unhinted: the font's
    // control program alone squashes the accent away at small sizes (í a dotless i at 22 px)
    struct Hints {
        std::vector<uint8_t> loca;
        bool longLoca = false, active = false;
        std::unordered_map<FT_UInt, bool> bare;
    };
    std::unordered_map<FT_Face, Hints> hints;
    FT_Int32 loadFlags(FT_Face f, FT_UInt g) {
        auto it = hints.find(f);
        if (it == hints.end()) {
            Hints h;
            FT_ULong fp = 0, pr = 0, n = 0;
            const TT_Header* head = static_cast<const TT_Header*>(FT_Get_Sfnt_Table(f, FT_SFNT_HEAD));
            const bool program = !FT_Load_Sfnt_Table(f, TTAG_fpgm, 0, nullptr, &fp) || !FT_Load_Sfnt_Table(f, TTAG_prep, 0, nullptr, &pr);
            if (head && program && !FT_Load_Sfnt_Table(f, TTAG_loca, 0, nullptr, &n) && n) {
                h.loca.resize(n);
                h.longLoca = head->Index_To_Loc_Format != 0;
                h.active = !FT_Load_Sfnt_Table(f, TTAG_loca, 0, h.loca.data(), &n);
            }
            it = hints.emplace(f, std::move(h)).first;
        }
        Hints& h = it->second;
        if (!h.active) return FT_LOAD_DEFAULT;
        auto known = h.bare.find(g);
        if (known != h.bare.end()) return known->second ? FT_LOAD_NO_HINTING : FT_LOAD_DEFAULT;
        auto at = [&](size_t i) -> FT_ULong {
            const uint8_t* b = h.loca.data();
            if (h.longLoca) return i * 4 + 4 <= h.loca.size() ? FT_ULong(b[i * 4]) << 24 | FT_ULong(b[i * 4 + 1]) << 16 | FT_ULong(b[i * 4 + 2]) << 8 | b[i * 4 + 3] : 0;
            return i * 2 + 2 <= h.loca.size() ? (FT_ULong(b[i * 2]) << 8 | b[i * 2 + 1]) * 2 : 0;
        };
        bool bare = false;
        const FT_ULong from = at(g), to = at(size_t(g) + 1);
        uint8_t hd[10];
        FT_ULong len = sizeof hd;
        if (to > from + sizeof hd && !FT_Load_Sfnt_Table(f, TTAG_glyf, from, hd, &len)) {
            const int contours = int16_t(uint16_t(hd[0] << 8 | hd[1]));
            uint8_t il[2];
            FT_ULong two = 2;
            // (a simple glyph: its end points, then the length of its instructions)
            if (contours > 0 && !FT_Load_Sfnt_Table(f, TTAG_glyf, from + 10 + FT_ULong(contours) * 2, il, &two))
                bare = (il[0] << 8 | il[1]) == 0;
        }
        h.bare.emplace(g, bare);
        return bare ? FT_LOAD_NO_HINTING : FT_LOAD_DEFAULT;
    }
    ~Impl() {
        if (face) FT_Done_Face(face);
        for (FT_Face f : fallbacks) FT_Done_Face(f);
        if (lib) FT_Done_FreeType(lib);
    }
};

namespace {
// a glyph's advance in ems (1: as wide as a CJK font's kana, kanji - and its Cyrillic)
double emWidth(FT_Face f, FT_UInt g) {
    FT_Fixed adv = 0;
    if (FT_Get_Advance(f, g, FT_LOAD_NO_SCALE, &adv) || !f->units_per_EM) return 0;
    return double(adv) / double(f->units_per_EM);
}

// the characters a font has, counted up to `most`
size_t characters(FT_Face f, size_t most) {
    size_t n = 0;
    FT_UInt g = 0;
    for (FT_ULong cp = FT_Get_First_Char(f, &g); g && n < most; cp = FT_Get_Next_Char(f, cp, &g)) ++n;
    return n;
}
} // namespace

TextRasterizer::TextRasterizer() : impl_(std::make_unique<Impl>()) {
    if (FT_Init_FreeType(&impl_->lib)) impl_->lib = nullptr;
}

TextRasterizer::~TextRasterizer() = default;

bool TextRasterizer::load(const std::string& path, std::string* error, int face) {
    if (!impl_->lib) {
        if (error) *error = "FreeType could not start";
        return false;
    }
    FT_Face f = nullptr;
    if (FT_New_Face(impl_->lib, path.c_str(), FT_Long(face), &f)) {
        if (error) *error = path + ": not a font FreeType reads";
        return false;
    }
    if (impl_->face) FT_Done_Face(impl_->face);
    impl_->hints.clear();
    impl_->face = f;
    impl_->bytes.clear();
    path_ = path;
    ++generation_;
    return true;
}

bool TextRasterizer::loadMemory(std::vector<uint8_t> bytes, const std::string& name, std::string* error, int face) {
    if (!impl_->lib) {
        if (error) *error = "FreeType could not start";
        return false;
    }
    FT_Face f = nullptr;
    if (bytes.empty() || FT_New_Memory_Face(impl_->lib, bytes.data(), FT_Long(bytes.size()), FT_Long(face), &f)) {
        if (error) *error = name + ": not a font FreeType reads";
        return false;
    }
    if (face > 0 && characters(f, 95) < 95) { // (not even ASCII: a stand-in - the Chinese translation's second face, two characters)
        FT_Face whole = nullptr;
        if (!FT_New_Memory_Face(impl_->lib, bytes.data(), FT_Long(bytes.size()), 0, &whole)) {
            if (characters(whole, 95) >= 95) std::swap(f, whole);
            FT_Done_Face(whole);
        }
    }
    if (impl_->face) FT_Done_Face(impl_->face);
    impl_->hints.clear();
    impl_->face = f;
    impl_->bytes = std::move(bytes);
    path_ = name;
    ++generation_;
    return true;
}

bool TextRasterizer::loaded() const { return impl_->face != nullptr; }

bool TextRasterizer::covers(const std::string& utf8) const {
    if (!impl_->face) return false;
    for (uint32_t cp : codePoints(utf8))
        if (!FT_Get_Char_Index(impl_->face, cp)) return false;
    return true;
}

bool TextRasterizer::drawable(const std::string& utf8) const {
    if (!impl_->face) return false;
    for (uint32_t cp : codePoints(utf8)) {
        if (cp < 0x20 || FT_Get_Char_Index(impl_->face, cp)) continue; // (a line break: not drawn)
        bool any = false;
        for (FT_Face f : impl_->fallbacks)
            if (FT_Get_Char_Index(f, cp)) {
                any = true;
                break;
            }
        if (!any) return false;
    }
    return true;
}

bool TextRasterizer::fitTo(const std::vector<std::string>& sample, std::string* picked) {
    if (!impl_->face) return false;
    std::set<uint32_t> used;
    for (const std::string& s : sample)
        for (uint32_t cp : codePoints(s))
            if (cp >= 0x2e80) used.insert(cp);
    auto missing = [&used](FT_Face f) {
        size_t n = 0;
        for (uint32_t cp : used) n += FT_Get_Char_Index(f, cp) == 0;
        return n;
    };
    FT_Face first = nullptr;
    if (size_t least = missing(impl_->face); used.size() >= 50 && least * 50 > used.size())
        for (FT_Face f : impl_->fallbacks)
            if (const size_t n = missing(f); n < least || (first && n == least)) first = f, least = n;
    if (picked) *picked = !first ? path_ : FT_Get_Postscript_Name(first) ? FT_Get_Postscript_Name(first) : "a fallback";
    if (first == impl_->first) return false;
    impl_->first = first;
    ++generation_;
    return true;
}

bool TextRasterizer::addFallback(const std::string& path, std::string* error, int face) {
    FT_Face f = nullptr;
    if (!impl_->lib || FT_New_Face(impl_->lib, path.c_str(), FT_Long(face), &f)) {
        if (error) *error = path + ": not a font FreeType reads";
        return false;
    }
    impl_->fallbacks.push_back(f);
    ++generation_;
    return true;
}

int TextRasterizer::faceNamed(const std::string& path, const char* postScriptName) {
    FT_Library lib = nullptr;
    if (FT_Init_FreeType(&lib)) return -1;
    int found = -1;
    FT_Face f = nullptr;
    if (!FT_New_Face(lib, path.c_str(), -1, &f)) {
        const FT_Long n = std::max<FT_Long>(f->num_faces, 1);
        FT_Done_Face(f);
        for (FT_Long i = 0; i < n && found < 0; ++i) {
            if (FT_New_Face(lib, path.c_str(), i, &f)) continue;
            const char* ps = FT_Get_Postscript_Name(f);
            if (ps && std::strcmp(ps, postScriptName) == 0) found = int(i);
            FT_Done_Face(f);
        }
    }
    FT_Done_FreeType(lib);
    return found;
}

Image TextRasterizer::render(const std::string& utf8, int sizePx, int& width, int& height, std::vector<float>* penX) {
    Image img;
    width = height = 0;
    if (penX) penX->clear();
    FT_Face f = impl_->face;
    if (!f || sizePx <= 0) return img;
    FT_Set_Pixel_Sizes(f, 0, FT_UInt(sizePx));
    for (FT_Face b : impl_->fallbacks) FT_Set_Pixel_Sizes(b, 0, FT_UInt(sizePx));
    // Paint's FontMetrics top / bottom: the font's extremes at this size
    const float scale = float(f->size->metrics.y_ppem) / float(f->units_per_EM ? f->units_per_EM : 1000);
    const float top = std::fabs(float(f->bbox.yMax) * scale), bottom = std::fabs(float(f->bbox.yMin) * scale);
    // measureText: the advances (kerning as the font has it)
    const std::vector<uint32_t> cps = codePoints(utf8);
    float advance = 0;
    FT_UInt prev = 0;
    FT_Face prevFace = nullptr;
    struct Glyph {
        FT_Face face;
        FT_UInt index;
        float pen;
    };
    std::vector<Glyph> glyphs;
    FT_Pos lowest = 0; // (the glyphs' own reach below the baseline, 1/64 pixel: a fallback's isn't in the loaded font's extremes)
    for (uint32_t cp : cps) {
        if (cp < 0x20) { // (a control character - the \r of a message not parsed -: nothing drawn)
            if (penX) penX->push_back(advance);
            continue;
        }
        FT_Face gf = impl_->first ? impl_->first : f; // (fitTo's: the language's)
        FT_UInt g = FT_Get_Char_Index(gf, cp);
        if (!g && gf != f) gf = f, g = FT_Get_Char_Index(f, cp);
        for (size_t k = 0; !g && k < impl_->fallbacks.size(); ++k) // (the first font without it: a fallback's)
            if (FT_UInt h = FT_Get_Char_Index(impl_->fallbacks[k], cp)) gf = impl_->fallbacks[k], g = h;
        // (Cyrillic - CR3-U's own text in Russian; the game's text has none -: a Japanese font has it full-width, as kana, spaced
        // out; a fallback's proportional ones where it has them)
        if (const double em = g && gf == f && cp >= 0x400 && cp < 0x530 ? emWidth(f, g) : 0; em >= 0.85)
            for (FT_Face b : impl_->fallbacks)
                if (FT_UInt h = FT_Get_Char_Index(b, cp); h && emWidth(b, h) < em * 0.95) {
                    gf = b, g = h;
                    break;
                }
        if (!g) gf = f; // (none has it: the first's missing glyph)
        if (prev && g && gf == prevFace && FT_HAS_KERNING(gf)) {
            FT_Vector k;
            if (!FT_Get_Kerning(gf, prev, g, FT_KERNING_DEFAULT, &k)) advance += float(k.x) / 64.0f;
        }
        glyphs.push_back({gf, g, advance});
        if (penX) penX->push_back(advance);
        // (outlines only: an embedded bitmap strike - mono, or colour - isn't the 8-bit coverage drawn below)
        if (!FT_Load_Glyph(gf, g, impl_->loadFlags(gf, g) | FT_LOAD_NO_BITMAP)) {
            advance += float(gf->glyph->advance.x) / 64.0f;
            lowest = std::max(lowest, gf->glyph->metrics.height - gf->glyph->metrics.horiBearingY);
        }
        prev = g, prevFace = gf;
    }
    if (penX) penX->push_back(advance);
    width = int(advance + 0.5f);
    height = int(top + bottom + 0.5f);
    if (width <= 0 || height <= 0) return img;
    const int baseline = sizePx - 1; // (Text2Bitmap: drawText at y = size - 1)
    img.width = width;
    img.height = std::max(height, baseline + 1 + std::max(int(std::ceil(bottom)), int((lowest + 63) / 64))); // (the descenders whole below `height`: CR3's Gothic reaches lower than its top leaves room for)
    img.rgba.assign(size_t(width) * size_t(img.height) * 4, 0);
    for (size_t p = 0; p < img.rgba.size(); p += 4) img.rgba[p] = img.rgba[p + 1] = img.rgba[p + 2] = 255;
    for (const Glyph& gl : glyphs) {
        FT_Face gf = gl.face;
        if (FT_Load_Glyph(gf, gl.index, impl_->loadFlags(gf, gl.index) | FT_LOAD_NO_BITMAP) || FT_Render_Glyph(gf->glyph, FT_RENDER_MODE_NORMAL) ||
            gf->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY)
            continue;
        const FT_Bitmap& b = gf->glyph->bitmap;
        const int ox = int(std::floor(gl.pen)) + gf->glyph->bitmap_left, oy = baseline - gf->glyph->bitmap_top;
        for (unsigned y = 0; y < b.rows; ++y)
            for (unsigned x = 0; x < b.width; ++x) {
                const int px = ox + int(x), py = oy + int(y);
                if (px < 0 || py < 0 || px >= width || py >= img.height) continue;
                uint8_t& a = img.rgba[(size_t(py) * size_t(width) + size_t(px)) * 4 + 3];
                a = std::max<uint8_t>(a, b.buffer[size_t(y) * size_t(std::abs(b.pitch)) + x]);
            }
    }
    return img;
}

#else

struct TextRasterizer::Impl {};
TextRasterizer::TextRasterizer() : impl_(std::make_unique<Impl>()) {}
TextRasterizer::~TextRasterizer() = default;
bool TextRasterizer::load(const std::string& path, std::string* error, int) {
    if (error) *error = path + ": built without FreeType";
    return false;
}
bool TextRasterizer::loadMemory(std::vector<uint8_t>, const std::string& name, std::string* error, int) {
    if (error) *error = name + ": built without FreeType";
    return false;
}
bool TextRasterizer::loaded() const { return false; }
bool TextRasterizer::covers(const std::string&) const { return false; }
bool TextRasterizer::drawable(const std::string&) const { return false; }
bool TextRasterizer::addFallback(const std::string& path, std::string* error, int) {
    if (error) *error = path + ": built without FreeType";
    return false;
}
Image TextRasterizer::render(const std::string&, int, int& width, int& height, std::vector<float>*) {
    width = height = 0;
    return Image();
}
int TextRasterizer::faceNamed(const std::string&, const char*) { return -1; }
bool TextRasterizer::fitTo(const std::vector<std::string>&, std::string*) { return false; }

#endif

std::string TextRasterizer::firstFont(const std::vector<std::string>& candidates) {
    for (const std::string& c : candidates) {
        if (c.empty()) continue;
        if (std::FILE* f = std::fopen(c.c_str(), "rb")) {
            std::fclose(f);
            return c;
        }
    }
    return {};
}

#ifdef __APPLE__
bool TextRasterizer::appleFont(const char* postScriptName, std::string& path, int& face) {
    path.clear(), face = 0;
    CFStringRef name = CFStringCreateWithCString(nullptr, postScriptName, kCFStringEncodingUTF8);
    if (!name) return false;
    std::string file, found;
    if (CTFontDescriptorRef desc = CTFontDescriptorCreateWithNameAndSize(name, 0)) {
        // (CoreText answers an unknown name with a stand-in: its own name checked)
        if (CFStringRef got = static_cast<CFStringRef>(CTFontDescriptorCopyAttribute(desc, kCTFontNameAttribute))) {
            char buf[256];
            if (CFStringGetCString(got, buf, sizeof buf, kCFStringEncodingUTF8)) found = buf;
            CFRelease(got);
        }
        if (CFURLRef url = static_cast<CFURLRef>(CTFontDescriptorCopyAttribute(desc, kCTFontURLAttribute))) {
            char buf[1024];
            if (CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8*>(buf), sizeof buf)) file = buf;
            CFRelease(url);
        }
        CFRelease(desc);
    }
    CFRelease(name);
    if (file.empty() || found != postScriptName) return false;
    const int f = faceNamed(file, postScriptName); // (a collection's: that face; a lone font's own)
    if (f < 0) return false;
    path = file, face = f;
    return true;
}
#else
bool TextRasterizer::appleFont(const char*, std::string& path, int& face) {
    path.clear(), face = 0;
    return false;
}
#endif

} // namespace cr3
