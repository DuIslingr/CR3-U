#pragma once
// The languages a release can show. CR3's messages hold two (message\*.dat: slot 0 Japanese,
// slot 1 English); the iPhone/Android releases have both. The Vita's is Japanese alone (its slot
// 1: placeholders), but the fan translation (gbatemp's "Chaos Rings III Translation Project", a
// rePatch for PCSG00500) puts the iPhone's English in slot 0 of its own copies of CRDB.psp2.mvgl
// and four more archives, with the UI's textures, names, scripts and the movies' subtitles
// translated. Given over an unpatched Vita release as an overlay (Database::addOverlay), it is a
// language of its own - "English (fan translation)" - and Japanese stays; a Vita release with the
// patch already installed over it has that English alone.

#include <string>
#include <vector>

#include "assets/mvgl.hpp"

namespace cr3 {

// A fan translation - an overlay, or patched into the release in place - is told apart by its
// text: Chinese (Simplified, its own font) where its slot 0 is Chinese characters with next to no
// kana, Spanish (Joseas's "Traducción al español", its own font with á, ñ, ¿, ¡ ...) where it has
// Spanish's letters, else English (gbatemp's Translation Project). (Kept in settings.ini by its number: new ones last)
enum class Language { Japanese, English, FanEnglish, FanSpanish, FanChinese };
bool fanLanguage(Language l); // (FanEnglish, FanSpanish, FanChinese)
// an overlay's language (its slot 0's: FanChinese, FanSpanish or FanEnglish)
Language overlayLanguage(const Database& db, size_t overlay);
// the options' language picture for it (circlebtn_fr's languages in the messages' order: 0
// Japanese, 1 English, 4 Spanish, 5 Simplified Chinese)
int pictureSlot(Language l);

struct LanguageChoice {
    Language id;
    const char* label; // "Japanese", "English", "English (fan translation)", "Spanish (fan translation)", "Chinese (fan translation)"
    int slot;          // the messages' slot
    int overlay;       // the overlay on for it (Database::setActiveOverlay), -1 none
};

// the release's languages (its own, then each overlay's)
std::vector<LanguageChoice> releaseLanguages(const Database& db);
// the release's own text is the fan translation (patched in place: slot 0 not Japanese)
bool fanPatchedInPlace(const Database& db);
// `want` if the release has it; else, a translation wanted, the first English or fan translation it
// has; else its first. Its overlay on (or none). The slot it reads
LanguageChoice applyLanguage(Database& db, Language want);

// a language's code as the port's own text has it (platform/ui_text): "ja", "en", "es", "zh-Hans"
const char* uiLanguage(Language l);
const char* languageKey(Language l); // "ja", "en", "fan-en", "fan-es", "fan-zh" (settings, --language)
bool parseLanguage(const std::string& key, Language& out);

} // namespace cr3
