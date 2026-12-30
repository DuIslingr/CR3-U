#include "assets/language.hpp"

#include "assets/text.hpp"

namespace cr3 {

namespace {

// a text's letters by script, in bytes of ASCII and in characters of the others
struct Scripts {
    size_t ascii = 0, all = 0, han = 0, hiragana = 0;
    void add(const std::string& m) {
        all += m.size();
        for (size_t i = 0; i < m.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(m[i]), d = i + 1 < m.size() ? static_cast<unsigned char>(m[i + 1]) : 0;
            ascii += c < 0x80;
            han += c >= 0xe4 && c <= 0xe9; // (U+4000 .. U+9FFF)
            hiragana += c == 0xe3 && (d == 0x81 || d == 0x82); // (U+3040 .. U+30BF: katakana's first half too)
        }
    }
    // (Japanese has more kana than kanji - 27 for 10 -; the Chinese translation one for 240, in what it left)
    bool chinese() const { return han >= 20 && han > hiragana * 8 && han * 3 > ascii; }
};

// slot 0 of the release's own interface text (never an overlay's)
Scripts slot0(const Database& db) {
    const Database::Entry* e = nullptr;
    for (const Database::Entry& x : db.entries())
        if (Database::key(x.name) == "message\\texts.dat") e = &x;
    std::vector<uint8_t> d;
    TextData t;
    Scripts out;
    if (!e || !db.read(*e, d) || !t.parse(d)) return out;
    for (int n = 1; n <= t.count(); ++n) out.add(t.message(n, 0));
    return out;
}

// a fan translation's slot 0 (the release's own copies, or an overlay's): Chinese by its characters, Spanish where its text
// has Spanish's letters - ñ, á é í ó ú ü, ¿ ¡ (UTF-8) - at all often, else English. `text`: it
// has any message text at all (an overlay of pictures or fixes alone has none to tell by)
Language fanTextLanguage(const Database& db, int overlay, bool* text = nullptr) {
    static const char* const kSpanish[] = {"\xc3\xb1", "\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb3", "\xc3\xba", "\xc3\xbc", "\xc2\xbf", "\xc2\xa1"};
    size_t letters = 0, spanish = 0, files = 0;
    Scripts scripts;
    for (const Database::Entry& e : overlay >= 0 ? db.overlayEntries(size_t(overlay)) : db.entries()) {
        const std::string k = Database::key(e.name);
        if (k.compare(0, 8, "message\\") != 0 || k.size() < 4 || k.compare(k.size() - 4, 4, ".dat") != 0) continue;
        std::vector<uint8_t> d;
        TextData t;
        if (!db.read(e, d) || !t.parse(d)) continue;
        for (int n = 1; n <= t.count(); ++n) {
            const std::string m = t.message(n, 0);
            letters += m.size(), scripts.add(m);
            for (const char* sp : kSpanish)
                for (size_t at = m.find(sp); at != std::string::npos; at = m.find(sp, at + 2)) ++spanish;
        }
        if (++files >= 40 && letters > 20000) break; // (enough to tell)
    }
    if (text) *text = letters > 0;
    if (scripts.chinese()) return Language::FanChinese;
    return letters && double(spanish) / double(letters) > 0.001 ? Language::FanSpanish : Language::FanEnglish;
}
const char* fanLabel(Language l) {
    return l == Language::FanChinese ? "Chinese (fan translation)" : l == Language::FanSpanish ? "Spanish (fan translation)" : "English (fan translation)";
}

} // namespace

bool fanLanguage(Language l) { return l == Language::FanEnglish || l == Language::FanSpanish || l == Language::FanChinese; }

Language overlayLanguage(const Database& db, size_t overlay) { return fanTextLanguage(db, int(overlay)); }

int pictureSlot(Language l) { return l == Language::Japanese ? 0 : l == Language::FanSpanish ? 4 : l == Language::FanChinese ? 5 : 1; }

bool fanPatchedInPlace(const Database& db) {
    if (db.kind() != Database::Kind::Vita) return false;
    const Scripts s = slot0(db); // (Japanese: almost no ASCII)
    return s.all && (double(s.ascii) / double(s.all) > 0.9 || s.chinese());
}

std::vector<LanguageChoice> releaseLanguages(const Database& db) {
    std::vector<LanguageChoice> out;
    if (db.kind() == Database::Kind::Vita) {
        if (fanPatchedInPlace(db)) {
            const Language l = fanTextLanguage(db, -1);
            out.push_back({l, fanLabel(l), 0, -1});
        }
        else out.push_back({Language::Japanese, "Japanese", 0, -1});
    } else {
        out.push_back({Language::Japanese, "Japanese", 0, -1});
        out.push_back({Language::English, "English", 1, -1});
    }
    // each fan translation over it whose language it hasn't yet (two of one: the first). Over a
    // copy patched in place (its slot 0 not Japanese) the overlays' text would only stand for its own.
    // An overlay with no message text is no translation (not "English" by default): not offered
    for (size_t i = 0; i < db.overlayCount() && !fanLanguage(out.front().id); ++i) {
        bool text = false;
        const Language l = fanTextLanguage(db, int(i), &text);
        if (!text) continue;
        bool have = false;
        for (const LanguageChoice& c : out) have = have || c.id == l;
        if (!have) out.push_back({l, fanLabel(l), 0, int(i)});
    }
    return out;
}

LanguageChoice applyLanguage(Database& db, Language want) {
    const std::vector<LanguageChoice> all = releaseLanguages(db);
    LanguageChoice pick = all.front();
    for (const LanguageChoice& c : all)
        if (c.id == want) pick = c;
    // (a translation asked for where only another is - the release's English, a fan translation: the
    // first of those, the list's order - not the last, which put Spanish before a fan English)
    if (pick.id != want && want != Language::Japanese)
        for (const LanguageChoice& c : all)
            if (c.id == Language::English || fanLanguage(c.id)) {
                pick = c;
                break;
            }
    db.setActiveOverlay(pick.overlay);
    return pick;
}

const char* uiLanguage(Language l) {
    switch (l) {
    case Language::Japanese: return "ja";
    case Language::FanSpanish: return "es";
    case Language::FanChinese: return "zh-Hans";
    default: return "en";
    }
}

const char* languageKey(Language l) {
    switch (l) {
    case Language::Japanese: return "ja";
    case Language::English: return "en";
    case Language::FanSpanish: return "fan-es";
    case Language::FanChinese: return "fan-zh";
    default: return "fan-en";
    }
}

bool parseLanguage(const std::string& key, Language& out) {
    if (key == "ja" || key == "jp" || key == "japanese") return out = Language::Japanese, true;
    if (key == "en" || key == "english") return out = Language::English, true;
    if (key == "fan-en" || key == "fan" || key == "fan-english") return out = Language::FanEnglish, true;
    if (key == "fan-es" || key == "es" || key == "spanish" || key == "fan-spanish") return out = Language::FanSpanish, true;
    if (key == "fan-zh" || key == "zh" || key == "chinese" || key == "fan-chinese") return out = Language::FanChinese, true;
    return false;
}

} // namespace cr3
