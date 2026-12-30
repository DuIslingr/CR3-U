#pragma once
// The game's text as images (MVGL::Draw::TextRenderer; Android's Text2Bitmap): a line drawn white
// and antialiased in the release's font at a pixel size, into a bitmap the advance's width (plus
// twice the stroke) by the font's top-to-bottom extent, the baseline (size - 1) from its top. The
// fonts are the user's: Android's TypeBank Gothic Pro (assets/00000 Bold for Japanese, 00001
// Regular for English - Text2Bitmap's typefaces 0 and 1 - and the system's for the rest), the
// Vita's CR3/resources/font; the iPad's release uses iOS's own, so a system font stands in.
// FreeType (the system's) draws them; without it there is no text.

#include <memory>
#include <string>
#include <vector>

#include "assets/image.hpp"

namespace cr3 {

class TextRasterizer {
public:
    TextRasterizer();
    ~TextRasterizer();
    TextRasterizer(const TextRasterizer&) = delete;
    TextRasterizer& operator=(const TextRasterizer&) = delete;

    // a font file (OpenType / TrueType; `face` a collection's); false: none could be read
    bool load(const std::string& path, std::string* error = nullptr, int face = 0);
    // the same from memory (the APK's fonts): `name` stands for its path; `face` a collection's
    // (CR3's F0001.bin / TBGB_0KP.TTC: 0 TBGothic-B, 1 TBPGothic-B - proportional). A face with next to no
    // characters - a fan translation's own font in the second's place: the game itself takes the first - gives way to the first
    bool loadMemory(std::vector<uint8_t> bytes, const std::string& name, std::string* error = nullptr, int face = 0);
    bool loaded() const;
    // the loaded font itself (not its fallbacks) has every code point of this UTF-8; false: none loaded
    bool covers(const std::string& utf8) const;
    // the loaded font or one of its fallbacks has each code point of this UTF-8 (render draws it whole)
    bool drawable(const std::string& utf8) const;
    // a count that changes as the fonts do (a load, a fallback added): what was measured against them stale
    int generation() const { return generation_; }
    // a font for the code points the first lacks (as Android's Paint falls back on the system's:
    // Hangul, simplified Chinese), tried in the order added (`face` a collection's); false: none could be read
    bool addFallback(const std::string& path, std::string* error = nullptr, int face = 0);
    // Which font a language's text is drawn in first, by a sample of it (its messages): the loaded one, unless it
    // lacks more than one in fifty of the sample's different characters above the Latin ones (the Vita's Japanese font
    // and Chinese) - then the fallback with the fewest missing (the last added of equals), so that a word isn't drawn in
    // two fonts, of two weights. True when it changed; `picked` (optional): the font's name
    bool fitTo(const std::vector<std::string>& sample, std::string* picked = nullptr);
    const std::string& path() const { return path_; }

    // one line of UTF-8 at `sizePx` (rows top first): white, the coverage in alpha. Empty when the
    // text draws nothing. `width` / `height` the line's (Text2Bitmap's measureText / font metrics) -
    // the bitmap may run lower than `height`: its descenders, to be drawn below the line's box
    // `penX` (optional): each code point's left edge in the bitmap, and the end (size + 1)
    Image render(const std::string& utf8, int sizePx, int& width, int& height, std::vector<float>* penX = nullptr);

    // the first of the candidates that loads (empty ones skipped)
    static std::string firstFont(const std::vector<std::string>& candidates);
    // Apple's (iOS, macOS): the system font of this PostScript name ("AppleSDGothicNeo-Bold",
    // "PingFangSC-Semibold") - its file from CoreText, its face in a collection. iOS keeps its fonts
    // at no path a program can name; false elsewhere, or when the system has no such font
    static bool appleFont(const char* postScriptName, std::string& path, int& face);
    // a font file's face of this PostScript name (a collection's, or a lone font's 0); -1: none has it
    static int faceNamed(const std::string& path, const char* postScriptName);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string path_;
    int generation_ = 0;
};

} // namespace cr3
