// cr3view: CR3-U's model and field viewer.
//
// Models: a figure (`.geom`) from your copy's archive, its meshes with their materials' textures,
// render states and the game's shading (its generated shaders, as shading.glsl), lit by a map's
// character lights (`<map>c.geom`; d0101c unless --lights says), skinned to its skeleton (`.skel`)
// and playing its animations (`<figure>*.anim`).
//
// Fields (--field <map>): the map's painted layers and 3D figure with a character (--model, c001
// unless given) at one of its points (--at; defaultPos), through the map's camera, scrolling to
// keep the character centred (field/fieldmap.hpp). The maps' table is in the game's executable:
// found beside the iPad's or the Vita's archive, in the APK beside Android's OBB (its
// libChaosRings2.so; assets/release.hpp), or given with --binary. That is Chaos Rings II's table:
// no CR3 release has it, and on CR3's data --field opens the map as CR3's field, --area.
//
// Events (--event <function> --vista <map>): an event's script played by the runtime (event/
// runtime.hpp) in its vista - the map's figure (d0151b for the opening's), the scene's models on
// their locators with their animations, through the scene's camera, under its lights, with the
// screen's fades - 20 updates a second. A message's pages turn on Return or a click (or by
// themselves after --page seconds; 0 never). --time runs the event that far first.
//
// The output: --resolution WxH (up to 3840 x 2160; F1 steps through the window's own size and the
// 16:9 ones) renders frames of that size, shown in the window at their shape (letterboxed; GL
// draws into the window, the resolution's shape letterboxed in it). --upscaler fsr3 (F2 steps
// through its modes) renders the scene smaller - --quality native (AA at full size), quality
// (1.5x), balanced (1.7x), performance (2x), ultra (3x) - and AMD FSR 3.1 resolves it into the
// frame, with --sharpness (0..1, 0.3) for its RCAS pass; Vulkan only.
//
// Frames: 60 a second (--fps; 0 as many as the display shows). The game itself updates 20 times
// a second (its scripts, fades, physics); the frames between show its timelines where they are
// by then - an event's camera, moves, animations and fades - and the field's player between its
// last two updates.
//
// Vulkan by default, OpenGL where Vulkan can't start (or with --renderer opengl).
//
//   cr3view --data <CRDB.ios.mvgl | main.212...obb | CRDB.psp2.mvgl, or a folder holding one:
//           the Vita's PCSG00498, Android's OBB + APK, an unpacked .ipa> [--model <name>]
//           [--anim <name>] [--time s] [--size WxH] [--yaw deg] [--pitch deg]
//           [--lights <figure> | none] [--field <map> [--at <point>] [--binary <file>]
//           [--walk sx,sy,seconds]] [--event <function> [--vista <map>] [--page s]]
//           [--resolution WxH] [--upscaler off|fsr3 [--quality q] [--sharpness s]] [--run s] [--fps n]
//           [--renderer vulkan|opengl] [--movie cNN] [--capture out.bmp]
//
// Models: drag to turn, the wheel to zoom, Left / Right (or PageUp / PageDown) for the archive's
// other models, Up / Down for the figure's animations. Fields: the arrow keys (or WASD) run,
// with Shift walk, on the map's floors and against its walls;
// PageUp / PageDown for the character's animations. Space pauses, Esc quits. --capture draws
// one frame (at --time; --run plays that many seconds more first, 60 frames a second) to a BMP
// and exits.
#include "viewer/viewer.hpp"
#include <random>
#include <SDL3/SDL_main.h>
#include <csignal> // (--prepare's cancel: exit code 3)
#include <mutex>
#include "assets/vita3k_pack.hpp"
#include "platform/vita3k_pack_archive.hpp"
#include <memory>
#if !defined(_WIN32)
#include <unistd.h> // (geteuid: the vita-shared test)
#endif

using namespace cr3_viewer;

namespace {

bool saveBmp(const char* path, const std::vector<uint8_t>& rgba, int w, int h) {
    SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ABGR8888);
    if (!s) return false;
    for (int y = 0; y < h; ++y) std::memcpy(static_cast<uint8_t*>(s->pixels) + size_t(y) * s->pitch, &rgba[size_t(y) * w * 4], size_t(w) * 4);
    const bool ok = SDL_SaveBMP(s, path);
    SDL_DestroySurface(s);
    return ok;
}

std::string upscaleName(const cr3::UpscaleSettings& u) {
    if (u.mode == cr3::Upscaler::Off) return "off";
    std::string q = "x" + std::to_string(u.ratio);
    for (const Quality& k : kQualities)
        if (k.ratio == u.ratio) q = k.name;
    return std::string(u.mode == cr3::Upscaler::Fsr3 ? "FSR 3.1 " : u.mode == cr3::Upscaler::Fsr4 ? "FSR 4 " : u.mode == cr3::Upscaler::MetalFx ? "MetalFX " : "DLSS ") + q;
}

} // namespace

// RecompLauncher's data folder for this game (RECOMPLAUNCHER_DATA), with a slash; "" when the launcher didn't start the
// port. Under the launcher it is the game folder and the profile folder both: what the port writes - the copy the setup
// puts in place, settings.ini, the saves, the log - stays in the game's own folder there, not beside the program (an
// unpacked AppImage's usr/bin, which an update replaces) nor in the system's profile folder
std::string launcherData() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return {};
#else
    const char* d = SDL_getenv("RECOMPLAUNCHER_DATA");
    std::string p = d ? d : "";
    if (!p.empty() && p.back() != '/' && p.back() != '\\') p += '/';
    return p;
#endif
}
// The system's per-user folder (SDL_GetPrefPath: ~/.local/share/DuIslingr/CR3-U/, %APPDATA%\DuIslingr\CR3-U\ ...), with a
// slash: the profile folder before portable installs, and still where one goes when the program's folder can't be written
static std::string perUserFolder() {
    char* pref = SDL_GetPrefPath("DuIslingr", "CR3-U");
    const std::string p = pref ? pref : "";
    SDL_free(pref);
    return p;
}

// --user-dir <folder> / --portable / --per-user (the r/decomps standards' "portable by default"): set from the command line
// before anything reads the profile folder
static std::string userDirArg;
static int userModeArg = 0; // (0 the default, 1 --portable, 2 --per-user)

static bool writableFolder(const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::u8path(dir), ec);
    const std::string probe = dir + ".cr3u-write-test";
    std::FILE* f = std::fopen(probe.c_str(), "wb");
    if (!f) return false;
    std::fclose(f);
    fs::remove(fs::u8path(probe), ec);
    return true;
}

// A first portable start: the per-user install's saves and settings copied over - copied, never moved: the originals stay.
// Top-level .txt and .ini (the saves, system.txt, settings.ini) and its lang/ and translation/; not its log, its pipeline
// cache, nor a copy of the game the setup unpacked there (still found there: dataPlaces looks in the per-user folder too)
static void copyPerUserInto(const std::string& to) {
    namespace fs = std::filesystem;
    const std::string from = perUserFolder();
    std::error_code ec;
    if (from.empty() || !fs::is_directory(fs::u8path(from), ec) || fs::equivalent(fs::u8path(from), fs::u8path(to), ec)) return;
    int copied = 0;
    for (const fs::directory_entry& e : fs::directory_iterator(fs::u8path(from), ec)) {
        const std::string name = e.path().filename().u8string();
        const std::string ext = e.path().extension().u8string();
        if (e.is_regular_file(ec) && (ext == ".txt" || ext == ".ini")) {
            if (fs::copy_file(e.path(), fs::u8path(to + name), fs::copy_options::skip_existing, ec)) ++copied;
        } else if (e.is_directory(ec) && (name == "lang" || name == "translation")) {
            fs::copy(e.path(), fs::u8path(to + name), fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
            ++copied;
        }
    }
    if (copied) std::fprintf(stderr, "profile: %d saves, settings and folders copied from %s (the originals kept)\n", copied, from.c_str());
}

// The profile folder (settings.ini, the saves, the log), with a slash. Portable by default: user/ beside the program -
// deleting the game's folder takes them too - unless that can't be written (an AppImage's mount, a macOS .app, a system
// install): then the per-user folder, as before. RecompLauncher's data folder wins over all; --user-dir, --portable and
// --per-user choose. Phones keep their app folders. Worked out once
std::string profileFolder() {
    static const std::string folder = [] {
        if (std::string d = launcherData(); !d.empty()) return d;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        return perUserFolder();
#else
        std::string dir;
        if (!userDirArg.empty()) {
            dir = userDirArg;
            if (dir.back() != '/' && dir.back() != '\\') dir += '/';
        } else if (userModeArg == 2) return perUserFolder();
        else {
            const char* basePath = SDL_GetBasePath();
            const std::string base = basePath ? basePath : "";
            // (by default not inside an AppImage's mount or a macOS .app: the bundle isn't the program's folder to write in)
            const bool bundled = SDL_getenv("APPIMAGE") || base.find(".app/") != std::string::npos;
            if (base.empty() || (bundled && userModeArg != 1)) return perUserFolder();
            dir = base + "user/";
        }
        namespace fs = std::filesystem;
        std::error_code ec;
        const bool fresh = !fs::exists(fs::u8path(dir), ec);
        if (!writableFolder(dir)) {
            if (!userDirArg.empty()) std::fprintf(stderr, "profile: %s can't be written - the per-user folder instead\n", dir.c_str());
            return perUserFolder();
        }
        if (fresh) copyPerUserInto(dir);
        return dir;
#endif
    }();
    return folder;
}

// Where a copy of the game is looked for without --data: beside the executable (Android: the app's
// folder on the shared storage, reachable over USB - Android/data/local.preservation.chaosrings3/
// files/), beside an AppImage or a macOS .app (their base paths are inside them), the working directory.
// iOS: the app's Documents first - the folder the Files app and Finder show (Info.plist's UIFileSharingEnabled)
std::vector<std::string> dataPlaces() {
    std::vector<std::string> out;
    auto add = [&](std::string p) {
        if (p.empty()) return;
        if (p.back() != '/' && p.back() != '\\') p += '/';
        if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    };
#ifdef SDL_PLATFORM_ANDROID
    if (const char* ext = SDL_GetAndroidExternalStoragePath()) add(ext);
#else
    if (std::string d = launcherData(); !d.empty()) return {d}; // (RecompLauncher's: its data folder alone)
    const char* basePath = SDL_GetBasePath();
    const std::string base = basePath ? basePath : "";
#ifdef SDL_PLATFORM_LINUX
    if (const char* image = SDL_getenv("APPIMAGE")) add(std::string(image).substr(0, std::string(image).rfind('/') + 1));
#endif
#ifdef SDL_PLATFORM_MACOS
    if (const size_t app = base.rfind(".app/"); app != std::string::npos) add(base.substr(0, base.rfind('/', app) + 1));
#endif
#ifdef SDL_PLATFORM_IOS
    // (an iPhone's or iPad's: On My iPhone / iPad > Chaos Rings III in the Files app - not the .app, which can't be written)
    if (const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)) add(docs);
#endif
    add(base);
    if (char* cwd = SDL_GetCurrentDirectory()) add(cwd), SDL_free(cwd);
    add(profileFolder()); // (the profile folder: an .ipa the first start unpacked there)
    add(perUserFolder()); // (the per-user folder too: an older install's unpacked .ipa there, from before user/)
#endif
    return out;
}
// Your own fonts: the .ttf / .otf / .ttc files in a game folder's font/ - the first game folder
// holding one, its files by name; one FreeType can't read said and left out. The first is the
// text's font (after --font / CR3_FONT, before the release's own), the rest fallbacks ahead of the
// system's. None there: nothing changes
std::vector<std::string> ownFonts() {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    for (const std::string& place : dataPlaces()) {
        std::error_code ec;
        std::vector<fs::path> files;
        for (const fs::directory_entry& e : fs::directory_iterator(fs::path(place + "font"), ec)) {
            std::string ext = e.path().extension().string();
            for (char& c : ext) c = char(std::tolower((unsigned char)c));
            if (e.is_regular_file(ec) && (ext == ".ttf" || ext == ".otf" || ext == ".ttc")) files.push_back(e.path());
        }
        if (files.empty()) continue;
        std::sort(files.begin(), files.end());
        for (const fs::path& f : files) {
            cr3::TextRasterizer probe;
            std::string err;
            if (probe.load(f.string(), &err)) out.push_back(f.string());
            else SDL_Log("font/: %s left out (%s)", f.string().c_str(), err.c_str());
        }
        break;
    }
    return out;
}
// The fan translations in a folder - a folder each (translation/en/, translation/es/, a download's
// extracted/ ...), else the folder one itself - over the release, each once (a folder already
// over it, the same one by another way, left). `loud`: a folder that holds none said
void addTranslations(cr3::Database& db, const std::string& dir, bool loud) {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto known = [&](const std::string& p) {
        for (size_t i = 0; i < db.overlayCount(); ++i)
            if (fs::equivalent(db.overlayPath(int(i)), p, ec)) return true;
        return false;
    };
    std::vector<std::string> subs;
    if (fs::is_directory(dir, ec))
        for (const fs::directory_entry& e : fs::directory_iterator(dir, ec)) {
            const std::string n = e.path().filename().string();
            const auto ends = [&](const char* t) { const size_t k = std::strlen(t); return n.size() > k && n.compare(n.size() - k, k, t) == 0; };
            if (e.is_directory(ec) && !n.empty() && n[0] != '.' && !ends(".part") && !ends(".old"))
                subs.push_back(e.path().string()); // (a .part: a copy the setup didn't finish; a .old - <name>.cr3.old -: one it set aside)
        }
    std::sort(subs.begin(), subs.end());
    bool any = false;
    for (const std::string& p : subs) {
        if (known(p)) { any = true; continue; }
        if (db.addOverlay(p)) any = true, SDL_Log("fan translation: %s", p.c_str());
    }
    std::string err;
    if (any || known(dir)) return;
    if (db.addOverlay(dir, &err)) SDL_Log("fan translation: %s", dir.c_str());
    else if (loud) SDL_Log("fan translation: %s", err.c_str());
}

// settings.ini's line `key` (data=, patch= - the first start's setup's: a copy read where it lies, the
// Vita release's fan translation): its value; and set, the other lines kept
static std::string settingsIni() {
    return profileFolder() + "settings.ini";
}
std::string storedSetting(const char* key) {
    std::string out;
    size_t size = 0;
    if (char* text = static_cast<char*>(SDL_LoadFile(settingsIni().c_str(), &size))) {
        const std::string all(text, size);
        SDL_free(text);
        const size_t kl = std::strlen(key);
        for (size_t at = 0; at < all.size();) {
            const size_t e = std::min(all.find('\n', at), all.size());
            if (all.compare(at, kl, key) == 0) out = all.substr(at + kl, e - at - kl);
            at = e + 1;
        }
    }
    while (!out.empty() && (out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return out;
}
// Before the game: the catalogs' folders, and the language settings.ini names - the system's where it names none
void startUiText(const std::vector<std::string>& gameFolders) {
    for (const std::string& g : gameFolders) uitext::addFolder(g + "lang/");
    if (const std::string pref = profileFolder(); !pref.empty()) uitext::addFolder(pref + "lang/");
    std::string want = storedSetting("ui_lang=");
    if (want == "auto") { // (the game text's: settings.ini's language= - cr3::Language + 1 -, else English)
        const int l = std::atoi(storedSetting("language=").c_str()) - 1;
        want = l == int(cr3::Language::Japanese) ? "ja" : l == int(cr3::Language::FanSpanish) ? "es" : "en";
    }
    const char* forced = SDL_getenv("CR_UI_LANG"); // (tests)
    if (forced && *forced) want = forced;
    else if (want.empty()) want = uitext::systemLanguage();
    if (!uitext::setLanguage(want)) uitext::setLanguage("en");
    SDL_Log("menu language: %s", uitext::language().c_str());
}

void storeSetting(const char* key, const std::string& value) {
    size_t size = 0;
    char* text = static_cast<char*>(SDL_LoadFile(settingsIni().c_str(), &size));
    std::string all = text ? std::string(text, size) : std::string(), out;
    SDL_free(text);
    const size_t kl = std::strlen(key);
    for (size_t at = 0; at < all.size();) {
        const size_t e = std::min(all.find('\n', at), all.size());
        if (all.compare(at, kl, key) != 0) out += all.substr(at, e - at) + "\n";
        at = e + 1;
    }
    if (!value.empty()) out += key + value + "\n";
    std::string error;
    if (!crstorage::replaceFile(settingsIni(), out, &error)) SDL_Log("settings: %s", error.c_str());
}

int inputCancelViewerSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    { // (round 32: the Lucky Box's swipe - LuckyBoxMenu::TouchSimplePress / Move / Release, in the touch's units)
        auto swipe = [](float x0, float y0, float x1, float y1, float held) {
            mobile::BoxSwipe s;
            s.press(x0, y0), s.move((x0 + x1) / 2, (y0 + y1) / 2), s.step(held), s.move(x1, y1);
            return s.release(x1, y1);
        };
        float ux = 0, uy = 0;
        mobile::BoxSwipe::units(0.75f, 0.25f, 16.0f / 9.0f, ux, uy);
        const bool unitsOk = std::abs(ux - 568.89f) < 0.1f && std::abs(uy - 320) < 0.01f;
        const bool ok = swipe(0, 0, -100, 10, 0.2f) == -1 && swipe(0, 0, 100, -10, 0.2f) == 1 && swipe(0, 0, 70, 0, 0.2f) == 0 &&
                        swipe(0, 0, 100, 120, 0.2f) == 0 && swipe(0, 0, -100, 0, 0.6f) == 0 && swipe(0, 300, -100, 300, 0.2f) == 0;
        problems += !ok + !unitsOk;
        if (!ok || !unitsOk) std::printf("viewer input cancel FAILED: the Lucky Box's swipe\n");
    }
    {
        Viewer v;
        crinput::CancelWatch watch;
        if (!watch.start(42)) return 1;
        for (Uint32 type : {Uint32(SDL_EVENT_WINDOW_FOCUS_LOST), Uint32(SDL_EVENT_FINGER_CANCELED), Uint32(SDL_EVENT_WILL_ENTER_BACKGROUND)}) {
            v.menuSwipe.begin(0.5f, 0.5f, 1);
            v.areaDrag.on = true;
            v.fastHeld = true, v.fastUntil = 100;
            v.cr3Camp.confirmHeld = true;
            v.iai.stage = v.aim.stage = 2;
            v.keyLock.stage = 1, v.keyLock.pressing = true;
            v.vslash.stage = 1, v.vslash.pressed = true;
            SDL_Event e{};
            e.type = type;
            if (type == SDL_EVENT_FINGER_CANCELED) e.tfinger.windowID = 42;
            else e.window.windowID = 42;
            SDL_PushEvent(&e);
            const bool consumed = v.consumeInputCancel(watch);
            const bool clean = !v.menuSwipe.down && !v.areaDrag.on && !v.fastHeld && v.fastUntil == 0 &&
                               v.iai.stage == 1 && v.aim.stage == 1 && !v.keyLock.pressing && !v.vslash.pressed && !v.cr3Camp.confirmHeld;
            const bool unchanged = v.keyLock.stage == 1 && v.vslash.stage == 1 && v.pointerCancelled;
            problems += !consumed + !clean + !unchanged;
            if (!clean) std::printf("viewer input cancel FAILED: event %u retained an active gesture\n", type);
            const bool heldOver = !v.padHeldOver.live(true) && v.padHeldOver.live(false);
            problems += !heldOver;
            if (!heldOver) std::printf("viewer input cancel FAILED: event %u left a held controller live\n", type);
        }
    }
    SDL_Quit();
    std::printf("viewer input cancellation: %d problems\n", problems);
    return problems ? 1 : 0;
}

int lifecycleClockViewerSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        crtime::LifecycleClock clock;
        const Uint64 second = SDL_NS_PER_SECOND;
        auto frame = [&](Uint64 wall) {
            const float dt = clock.step(wall);
            v.advance(dt, 0, 0, false);
        };
        frame(second);
        frame(second + second/20);
        const float before = v.uiClock;
        SDL_Event event{};
        event.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
        clock.note(event, 2*second);
        problems += !clock.backgrounded() || clock.resumes() != 0; // (the frame loop draws nothing from here)
        event.type = SDL_EVENT_DID_ENTER_BACKGROUND;
        clock.note(event, 3*second);
        event.type = SDL_EVENT_DID_ENTER_FOREGROUND;
        clock.note(event, 3602*second);
        clock.note(event, 3602*second); // (a repeated notice: one return, one surface made anew)
        problems += clock.backgrounded() || clock.resumes() != 1;
        frame(3602*second);
        problems += v.uiClock != before; // no scene/UI catch-up after an hour asleep
        frame(3602*second + second/20);
        problems += std::fabs(v.uiClock - before - 0.05f) > 1e-5f;
        // the materials' Time goes on whatever the leader's figure plays: a motion of one frame wrapped
        // it to 0.05 s, and the maps' water showed the same three pictures over and over (#23)
        v.fig.animLoaded = true; // (an empty motion: no length)
        const float shading = v.shadingTime;
        for (int k = 0; k < 60; ++k) v.tickTime(1.0f / 60.0f), v.wrapMotionTime();
        v.time = 0; // (a new motion)
        problems += std::fabs(v.shadingTime - shading - 1) > 1e-3f;
        v.fig.animLoaded = false;
        std::printf("viewer lifecycle: %.3f seconds before pause, %.3f after resumed frame; %d problems\n", before, v.uiClock, problems);
    }
    SDL_Quit();
    return problems ? 1 : 0;
}

int sceneAudioViewerSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        auto device = cr3::makeGlDevice(); // resetHistory is a no-op; no GL context needed
        Viewer v;
        v.dev = device.get();
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("scene audio FAILED: %s\n", what); }
        };
        v.voiceJobs.push_back({2, 123});
        v.seJobs.push_back({2, 456});
        v.scene.active = true, v.scene.skippable = false, v.scene.hits = true;
        v.scene.start = 0, v.battleClock = 1;
        check(!v.skipScene() && v.voiceJobs.size() == 1 && v.seJobs.size() == 1,
              "a protected scene keeps its pending sounds");
        v.scene.skippable = true;
        check(v.skipScene(), "a permitted scene can be skipped");
        check(v.voiceJobs.empty() && v.seJobs.empty(), "skip cancels pending speech and effects");
        v.audio.log.clear();
        v.battleClock = 3;
        v.updateBattleSounds();
        check(v.audio.log.empty(), "advancing past the skipped cue cannot replay its voice");
        auto seed = [&] {
            v.voiceJobs.push_back({10, 123});
            v.seJobs.push_back({10, 456});
            v.pendingBgm = 15, v.pendingBgmAt = 10;
        };
        seed();
        v.leaveBattle();
        check(v.voiceJobs.empty() && v.seJobs.empty() && v.pendingBgm == 0,
              "abandoning battle cancels pending clips and the delayed result music");
        v.audio.log.clear();
        v.battleClock = 11;
        v.updateBattleSounds();
        check(v.audio.log.empty(), "abandoned battle cannot emit audio later");
        seed();
        v.startTitle();
        check(v.voiceJobs.empty() && v.seJobs.empty() && v.pendingBgm == 0,
              "return to title cancels old scene audio requests");
        v.audio.log.clear();
        v.updateBattleSounds();
        check(v.audio.log.empty(), "old battle cannot replace title music");
    }
    SDL_Quit();
    std::printf("scene audio cancellation: %d problems\n", problems);
    return problems ? 1 : 0;
}

int fieldRestoreSelfTest() {
    Viewer v;
    v.controller = std::make_unique<cr3::CharacterController>(v.field.collision());
    v.controller->setPosition({-9,2,-7});
    std::fill(std::begin(v.playerPrev),std::end(v.playerPrev),-8.0f);
    std::fill(std::begin(v.playerCur),std::end(v.playerCur),-6.0f);
    v.stepClock = 0.01f, v.substep = 2;
    const float saved[3] = {4,5,6};
    v.restoreFieldPosition(saved,0.75f);
    int problems = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) { ++problems; std::printf("field restore FAILED: %s\n",what); }
    };
    auto near = [](float a,float b) { return std::abs(a-b)<0.00001f; };
    const auto at = v.controller->position();
    check(near(at[0],4) && near(at[1],5.02f) && near(at[2],6),"collision controller starts at the saved location");
    check(v.stepClock==0 && v.substep==0,"old interpolation time is discarded");
    check(near(v.heading,0.75f) && near(v.fig.place.m[3],4) && near(v.fig.place.m[7],5) && near(v.fig.place.m[11],6),
          "saved facing and initial render placement are restored");
    v.walk(0.001f,0,0,false); // first displayed frame, before a physics substep
    check(near(v.player[0],4) && near(v.player[1],5) && near(v.player[2],6),"first interpolated frame stays at the save instead of snapping to spawn");
    v.controller->substep(); // an empty world can fall, but horizontal position must stay at the save
    check(near(v.controller->position()[0],4) && near(v.controller->position()[2],6),"physics continues at the restored horizontal location");
    std::printf("field restore: %d problems\n",problems);
    return problems ? 1 : 0;
}

std::shared_ptr<vitaimport::Session::Choice> dirtySessionUiForTest(Viewer& v) {
    v.campOpen = v.mapOpen = v.settingsOpen = v.optionsOpen = v.optionsAsk = true;
    v.saveStage = 1, v.manualStage = 2;
    v.world.stage = v.shop.stage = v.party.stage = v.library.stage = v.pub.stage = 1;
    v.credits.stage = 1;
    v.paused = true;
    v.fieldTabOpen = true;
    v.fieldMode = v.eventMode = true;
    v.script = std::make_unique<cr3::FieldScript>(v.archive, v.game);
    v.event = std::make_unique<cr3::EventRuntime>(v.archive, v.game);
    v.manualEvents = std::make_unique<cr3::EventRuntime>(v.archive, v.game);
    v.menuSwipe.begin(0.5f, 0.5f, 1);
    v.fastHeld = true, v.fastUntil = 100;
    v.keyLock.stage = v.iai.stage = v.aim.stage = v.vslash.stage = 2;
    v.tapRects.push_back({999,0,0,1,1});
    v.game.setFlag(123,true);
    v.settings.fieldSpeed = 3;
    v.saveImport.state = vitaimport::Session::Picking;
    v.saveImport.choice = std::make_shared<vitaimport::Session::Choice>();
    v.cr3Camp.stage = 9;
    v.inputDialog.open = true;
    v.areaMode = v.cr3BattleMode = v.cr3Playing = v.cr3SavePending = true;
    v.areaEvents = std::make_unique<cr3::EventRuntime>(v.archive,v.game);
    v.geneLabWasOpen = true;
    v.town.stage = 3, v.worldSel.wasOpen = true;
    v.myPage.dragging = true;
    v.campOptions.hands = 1;
    return v.saveImport.choice;
}
int checkSessionUiForTest(Viewer& v, const std::shared_ptr<vitaimport::Session::Choice>& picker) {
    int problems = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) { ++problems; std::printf("session UI FAILED: %s\n", what); }
    };
    check(!v.campOpen && !v.mapOpen && !v.settingsOpen && !v.optionsOpen && !v.optionsAsk &&
          v.saveStage == 0 && v.manualStage == 0 && !v.world.stage && !v.shop.stage && !v.party.stage &&
          !v.library.stage && !v.pub.stage && !v.credits.stage && !v.paused && !v.fieldTabOpen,
          "old menus and pause cannot block a new title/session");
    check(!v.script && !v.event && !v.manualEvents && !v.activeEvents(), "old field/tutorial runtimes are detached");
    check(!v.menuSwipe.down && !v.fastHeld && v.fastUntil == 0 && v.tapRects.empty() &&
          !v.keyLock.stage && !v.iai.stage && !v.aim.stage && !v.vslash.stage,
          "old input targets and ability controls are discarded");
    { std::lock_guard<std::mutex> lock(picker->mutex); picker->path = "/no-such-late-import-after-title"; picker->ready = true; }
    v.saveImport.poll();
    check(!v.saveImport.active() && !v.saveImport.choice, "late picker completion cannot reactivate the importer");
    check(v.game.flag(123) && v.settings.fieldSpeed == 3, "progress and preferences are retained until a new game/load is selected");
    check(!v.cr3Camp.stage && !v.inputDialog.open && !v.areaMode && !v.cr3BattleMode &&
          !v.cr3Playing && !v.cr3SavePending && !v.areaEvents && !v.geneLabWasOpen &&
          !v.town.stage && !v.worldSel.wasOpen && !v.myPage.dragging && v.campOptions.hands == 1,
          "native CR3 menus, text input and pending sync are cleared without resetting control preferences");
    v.saveImport.cancel();
    return problems;
}
int sessionUiViewerSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        const auto picker = dirtySessionUiForTest(v);
        v.startTitle();
        problems = checkSessionUiForTest(v,picker);
    }
    SDL_Quit();
    std::printf("viewer session UI: %d problems\n",problems);
    return problems ? 1 : 0;
}

// (a game's saves, CR3's title's too - which has no --play; a capture writes none)
static bool gameSaves(bool played, bool resumed, bool captured) { return (played || resumed) && !captured; }

int newSessionSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        const auto picker = dirtySessionUiForTest(v);
        v.systemRead = v.systemFound = true;
        v.systemFlags = {123}; // global unlocks survive a fresh game
        v.game.setFlag(1500, true);
        v.game.oz = 54321;
        v.game.itemCount[1] = 7;
        v.playSeconds = 987;
        v.voiceJobs.push_back({10,123});
        v.seJobs.push_back({10,456});
        v.pendingBgm = 15, v.pendingBgmAt = 10;
        v.newGame(); // the same entry point used by direct-play restart and title/retry
        problems += checkSessionUiForTest(v,picker);
        if (v.game.flag(1500) || v.game.oz == 54321 || v.game.itemCount[1] != 0 || v.playSeconds != 0) {
            ++problems; std::puts("new session FAILED: old progress or playtime survived");
        }
        if (!v.voiceJobs.empty() || !v.seJobs.empty() || v.pendingBgm || v.pendingBgmAt) {
            ++problems; std::puts("new session FAILED: abandoned scene audio survived");
        }
        // Native CR3 starts with its offline database, without legacy system story flags.
        v.game.setFlag(1500, true);
        v.playSeconds = 456;
        v.cr3Playing = v.cr3SavePending = true;
        v.resetForNewSession();
        if (v.game.flag(1500) || v.playSeconds != 0 || v.cr3Playing || v.cr3SavePending ||
            !v.game.onSync || v.campOptions.hands != 1) {
            ++problems; std::puts("new session FAILED: native CR3 reset or persistent controls");
        }
    }
    if (!gameSaves(true,false,false) || gameSaves(true,false,true) || gameSaves(false,false,false)) {
        ++problems; std::puts("new session FAILED: a game from the title does not save its options");
    }
    {
        struct Entry { uint64_t used = 0; };
        std::map<int, Entry> cache;
        for (int k = 0; k < 20; ++k) cache[k].used = uint64_t(k + 1);
        cache[0].used = 99; // (the oldest, drawn just now)
        int freed = 0;
        cr3::trimLeastUsed(cache, 16, [&](Entry&) { ++freed; });
        if (freed != 8 || cache.size() != 12 || !cache.count(0) || cache.count(1) || !cache.count(19)) {
            ++problems; std::puts("new session FAILED: the text cache's limit");
        }
        cr3::trimLeastUsed(cache, 16, [&](Entry&) { ++freed; });
        if (freed != 8) { ++problems; std::puts("new session FAILED: a cache within its limit was trimmed"); }
    }
    {
        Viewer v;
        cr3::Image picture;
        picture.width = picture.height = 1, picture.rgba = {1, 2, 3, 4};
        v.modelImages["p"] = picture;
        cr3::Texture& held = v.textures["p"];
        held.id = 7;
        std::vector<std::pair<std::string, cr3::Image>> again{{"p", picture}};
        v.takeModelPictures(again);
        const auto it = v.textures.find("p");
        if (it == v.textures.end() || &it->second != &held || held.id != 7) {
            ++problems; std::puts("new session FAILED: an HD model's reload took a texture still held");
        }
    }
    SDL_Quit();
    std::printf("new session: %d problems\n",problems);
    return problems ? 1 : 0;
}

// utils::StartQuake / QuakeControlTask (OnUpdate 0x00944084, Render 0x009440f8, Start 0x00944188):
// the layer's y offset width x (from .. to) / the display's height, the way flipped at a 60-Hz
// update only after a drawn frame, below-0 frames held, Stop
int quakeSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        cr3::ScriptVM vm;
        v.bindQuakeNatives(vm);
        const char* source = "function start(){Cr3System.StartQuake(10, 0.2, 1.0, 143);} function held(){Cr3System.StartQuake(30, 0.1, 0.3, -10);} "
                             "function stop(){Cr3System.StopQuake();}";
        if (SQ_FAILED(sq_compilebuffer(vm.vm(), source, SQInteger(std::strlen(source)), "quake-fixture", SQTrue)) || !vm.runMain()) return 1;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("quake FAILED: %s\n", what); }
        };
        auto offset = [&]() {
            Mat4 p = cr3::mat4Identity();
            v.applyQuake(p);
            return p[13];
        };
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-6f; };
        vm.call("start");
        check(v.fieldQuake.on && near(v.fieldQuake.seconds, 143.0f / 30.0f), "StartQuake: frames / 30 s");
        check(near(offset(), -10 * 0.2f / 720), "the first frame down by width x from / 720");
        v.stepQuake(1.0f / 60);
        check(near(offset(), 10 * (0.2f + 0.8f * (1.0f / 60) / (143.0f / 30)) / 720), "after a drawn frame's update: up, from .. to by the time");
        v.stepQuake(1.0f / 60), v.stepQuake(1.0f / 60);
        check(v.fieldQuake.parity == 0, "no second flip without another drawn frame");
        v.stepQuake(143.0f / 30);
        check(!v.fieldQuake.on, "off at its frames");
        check(near(offset(), 0), "nothing moved once off");
        vm.call("held");
        v.stepQuake(5.0f);
        check(v.fieldQuake.on && near(std::fabs(offset()), 30 * 0.3f / 720), "below-0 frames: held at `to` past the time");
        vm.call("stop");
        check(!v.fieldQuake.on, "StopQuake");
    }
    SDL_Quit();
    std::printf("quake: %d problems\n", problems);
    return problems ? 1 : 0;
}

// VsColosseumResultMenu::Update (0xb5892c): the panel in 0.6333 s, each bonus line 0.2 s, a tap,
// the bonuses drained over 30 updates (60 a second), a tap, the panel out
int vsScoreSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("vs score FAILED: %s\n", what); }
        };
        v.vs.screen = 6, v.vs.score = 794, v.vs.scoreAt = v.vs.stageAt = v.uiClock;
        v.vs.scoreStage = 0, v.vs.scoreLines = 2, v.vs.lineKind[0] = 0, v.vs.lineKind[1] = 1, v.vs.lineBonus[0] = 63, v.vs.lineBonus[1] = 79;
        auto run = [&](float seconds) {
            for (float t = 0; t < seconds - 1e-4f; t += 1.0f / 60.0f) v.uiClock += 1.0f / 60.0f, v.stepVsScore(1.0f / 60.0f);
        };
        run(0.6f);
        check(v.vs.scoreStage == 0, "the panel still coming in at 0.6 s");
        run(0.05f);
        check(v.vs.scoreStage == 1, "the first bonus line after the panel's 0.6333 s");
        run(0.21f);
        check(v.vs.scoreStage == 2, "the second line 0.2 s later");
        run(0.21f);
        check(v.vs.scoreStage == 4, "two lines: then a tap awaited");
        run(2.0f);
        check(v.vs.scoreStage == 4, "nothing drains without a tap");
        v.tapVsScore();
        check(v.vs.scoreStage == 5, "a tap: the drain");
        run(0.25f);
        check(v.vs.scoreDrain >= 14 && v.vs.scoreDrain <= 16, "half drained at 0.25 s (60 updates a second)");
        run(0.27f);
        check(v.vs.scoreStage == 6 && v.vs.scoreDrain == 30, "all drained after 30 updates");
        v.tapVsScore();
        check(v.vs.scoreStage == 7, "a second tap: the panel out");
        // (on the heap: a Viewer is ~260 KB, and three on the stack pass Windows' 1 MB)
        const auto wp = std::make_unique<Viewer>(), dp = std::make_unique<Viewer>();
        Viewer &w = *wp, &d = *dp;
        w.vs.screen = 6, w.vs.scoreLines = 0, w.vs.scoreStage = 0, w.vs.stageAt = w.uiClock;
        for (int k = 0; k < 40; ++k) w.uiClock += 1.0f / 60.0f, w.stepVsScore(1.0f / 60.0f);
        check(w.vs.scoreStage == 6, "no bonuses: no lines, straight to the closing tap");
        d.vs.screen = 6, d.vs.scoreLines = 1, d.vs.lineBonus[0] = 30, d.vs.scoreStage = 4;
        d.tapVsScore(), d.tapVsScore();
        d.uiClock += 1.0f / 60.0f, d.stepVsScore(1.0f / 60.0f);
        check(d.vs.scoreStage == 6, "a tap while it drains: all of it at once");
    }
    SDL_Quit();
    std::printf("vs score: %d problems\n", problems);
    return problems ? 1 : 0;
}

// F11 / Alt+Enter for this session alone (CRO-U #15): settings.ini's display= stays the Options' Display through a toggle
// and any save after it (another setting changed), fullscreen_kind= too; the Options' Display row sets both, and F11 goes
// back to the kind it chose. (A Viewer without a window or device: applySettings does nothing; settings.ini isn't written)
int fullscreenKeySelfTest() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return 0;
#else
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("fullscreen key FAILED: %s\n", what); }
        };
        auto saved = [&v](const char* key, int value) { return v.settingsText().find(std::string("\n") + key + "=" + std::to_string(value) + "\n") != std::string::npos; };
        Viewer::Settings& s = v.settings;
        s.display = s.savedDisplay = 0, s.fullscreenKind = 2, s.toggleKind = 0;
        v.toggleFullscreen();
        check(s.display == 2 && saved("display", 0) && saved("fullscreen_kind", 2), "F11: borderless for the session, settings.ini's display=0 kept");
        s.vsync = !s.vsync; // (another setting changed: what its save writes)
        check(saved("display", 0), "a later save: display=0 still");
        v.toggleFullscreen();
        check(s.display == 0 && saved("display", 0), "F11 again: windowed");
        std::vector<Viewer::SettingRow> rows = v.settingRows();
        check(!rows.empty() && rows[0].label == tr("Display"), "the Graphics tab's first row: Display");
        if (!rows.empty()) rows[0].change(1); // (the Options: Fullscreen)
        check(s.display == 1 && saved("display", 1) && saved("fullscreen_kind", 1), "the Options' Display: Fullscreen, saved");
        v.toggleFullscreen();
        check(s.display == 0 && saved("display", 1) && saved("fullscreen_kind", 1), "F11: windowed for the session, display=1 still saved");
        s.vsync = !s.vsync;
        check(saved("display", 1), "a later save: display=1 still");
        v.toggleFullscreen();
        check(s.display == 1, "F11 again: the Options' Fullscreen (exclusive)");
    }
    SDL_Quit();
    std::printf("fullscreen key: %d problems\n", problems);
    return problems ? 1 : 0;
#endif
}

// A setting the command line set for this run alone (--set, the window, graphics and play flags): its value as settings.ini
// would write it now (vsync=2 is vsync=1; "" where none is written - a cheat off, the language 0), which settingsText compares
// with the setting's at a save - the file's own line kept while it is still that
static void runOnly(Viewer& v, const std::string& key) {
    std::map<std::string, std::string> keep;
    keep.swap(v.settingsOverride);
    const std::string text = "\n" + v.settingsText();
    v.settingsOverride.swap(keep);
    const size_t at = text.find("\n" + key + "=");
    std::string value;
    if (at != std::string::npos) {
        const size_t from = at + key.size() + 2;
        value = text.substr(from, text.find('\n', from) - from);
    }
    v.settingsOverride[key] = value;
}

// one --set key=value (or a window flag's) over settings.ini for this run: the key tracked as settingLine reads it - spaces
// around it dropped -, and fullscreen_kind with display=, which sets it too (--borderless's pair). False: not key=value
static bool setForRun(Viewer& v, const std::string& kv) {
    const size_t eq = kv.find('=');
    const size_t from = kv.find_first_not_of(" \t\r\n"), to = eq == std::string::npos ? eq : kv.find_last_not_of(" \t\r\n", eq - 1);
    if (eq == std::string::npos || from >= eq || to == std::string::npos || to < from) return false;
    const std::string key = kv.substr(from, to - from + 1);
    v.settingLine(kv.c_str());
    runOnly(v, key);
    if (key == "display") runOnly(v, "fullscreen_kind");
    return true;
}

// --set key=value and the window flags (the r/decomps standards' "a flag for everything"): over settings.ini for one run -
// saveSettings writes the file's own line back while the setting is still at --set's value, the player's change in the
// Options kept; a key the file didn't have stays out of it
int setOverrideSelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("--set FAILED: %s\n", what); }
        };
        auto has = [&v](const char* line) { return v.settingsText().find(std::string("\n") + line + "\n") != std::string::npos; };
        v.settingLine("vsync=1"), v.settingsFileLines["vsync"] = "vsync=1";
        v.settingLine("display=0"), v.settingsFileLines["display"] = "display=0";
        for (const char* kv : {"vsync=0", "display=2", "msaa=4"}) {
            v.settingLine(kv);
            const std::string s = kv;
            v.settingsOverride[s.substr(0, s.find('='))] = s.substr(s.find('=') + 1);
        }
        check(!v.settings.vsync && v.settings.display == 2 && v.settings.msaa == 4, "the run takes --set's values");
        check(has("vsync=1") && !has("vsync=0"), "a save keeps the file's vsync=1");
        check(has("display=0"), "a save keeps the file's display=0 (--borderless for this run)");
        check(v.settingsText().find("\nmsaa=") == std::string::npos, "msaa=4, not in the file before: left out");
        v.settings.vsync = true; // (changed in the Options during the run, away from --set's value)
        check(has("vsync=1"), "the Options' change kept");
        v.settings.msaa = 2;
        check(has("msaa=2"), "the Options' msaa=2 kept");
    }
    { // (the value as the file writes it, and a cheat --set turns off)
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("--set FAILED: %s\n", what); }
        };
        auto has = [&v](const char* line) { return v.settingsText().find(std::string("\n") + line + "\n") != std::string::npos; };
        v.settingLine("vsync=0"), v.settingsFileLines["vsync"] = "vsync=0";
        v.settingLine("cheat_hp=1"), v.settingsFileLines["cheat_hp"] = "cheat_hp=1";
        for (const char* kv : {"vsync=2", "cheat_hp=0"}) {
            v.settingLine(kv);
            const std::string s = kv;
            runOnly(v, s.substr(0, s.find('=')));
        }
        check(v.settings.vsync && !v.settings.cheats.hp, "the run takes vsync=2 (on) and cheat_hp=0");
        check(has("vsync=0") && !has("vsync=1"), "--set vsync=2: a save keeps the file's vsync=0");
        check(has("cheat_hp=1"), "--set cheat_hp=0: a save keeps the file's cheat_hp=1");
        v.settings.cheats.hp = true, v.settings.vsync = false; // (both changed in the Options)
        check(has("cheat_hp=1") && has("vsync=0"), "the Options' changes kept");
        v.settings.cheats.mp = true;
        check(has("cheat_mp=1"), "another cheat turned on in the Options: saved");
    }
    { // (an Options change saved, then back to the run's value: the player's choice from then on; --upscaler's, off where it
      // can't run: settings.ini's own kept. saveSettings writes nothing here - no settingsPersist)
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("--set FAILED: %s\n", what); }
        };
        auto has = [&v](const char* line) { return v.settingsText().find(std::string("\n") + line + "\n") != std::string::npos; };
        v.settingLine("field_speed=1"), v.settingsFileLines["field_speed"] = "field_speed=1";
        v.settingLine("upscaler=1"), v.settingsFileLines["upscaler"] = "upscaler=1";
        for (const char* kv : {"field_speed=2", "upscaler=4"}) {
            v.settingLine(kv);
            const std::string s = kv;
            runOnly(v, s.substr(0, s.find('=')));
        }
        v.settings.upscaler = 0, runOnly(v, "upscaler"); // (main's: --upscaler fsr4 can't run here - off)
        v.saveSettings();
        check(has("field_speed=1") && has("upscaler=1"), "the run's values: a save keeps the file's field_speed=1 and upscaler=1");
        v.settings.fieldSpeed = 3, v.saveSettings();
        check(has("field_speed=3") && has("upscaler=1"), "the Options' field speed 3 saved");
        v.settings.fieldSpeed = 2, v.saveSettings();
        check(has("field_speed=2"), "back to the run's 2 in the Options: 2 saved, not the file's 1");
    }
    { // (a tab's Reset confirmed: its run-only settings reset too - the defaults saved, not settings.ini's lines again; the
      // other tabs' kept for the run)
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("--set FAILED: %s\n", what); }
        };
        auto has = [&v](const char* line) { return v.settingsText().find(std::string("\n") + line + "\n") != std::string::npos; };
        v.settingLine("cheat_hp=1"), v.settingsFileLines["cheat_hp"] = "cheat_hp=1";
        v.settingLine("vsync=0"), v.settingsFileLines["vsync"] = "vsync=0";
        for (const char* kv : {"cheat_hp=0", "vsync=1"}) {
            v.settingLine(kv);
            const std::string s = kv;
            runOnly(v, s.substr(0, s.find('=')));
        }
        v.campOptions.tab = Viewer::kTabCheats, v.cr3OptionsReset();
        check(!v.settings.cheats.hp && !has("cheat_hp=1"), "the Cheats' Reset: all off saved, not the file's cheat_hp=1");
        check(has("vsync=0"), "the Cheats' Reset: --set vsync=1 still for the run alone");
        v.campOptions.tab = Viewer::kTabGraphics, v.cr3OptionsReset();
        check(v.settings.vsync && has("vsync=1") && !has("vsync=0"), "the Graphics' Reset: its default saved, not the file's vsync=0");
    }
    { // (--set's key as settingLine reads it - spaces around it -, and display=, which sets fullscreen_kind too: both for the run)
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("--set FAILED: %s\n", what); }
        };
        auto has = [&v](const char* line) { return v.settingsText().find(std::string("\n") + line + "\n") != std::string::npos; };
        v.settingLine("vsync=1"), v.settingsFileLines["vsync"] = "vsync=1";
        v.settingLine("display=0"), v.settingsFileLines["display"] = "display=0";
        v.settingLine("fullscreen_kind=1"), v.settingsFileLines["fullscreen_kind"] = "fullscreen_kind=1";
        check(setForRun(v, " vsync = 0") && setForRun(v, "display=2"), "' vsync = 0' and display=2 taken");
        check(!v.settings.vsync && v.settings.display == 2 && v.settings.fullscreenKind == 2, "the run takes them");
        check(has("vsync=1") && !has("vsync=0"), "--set ' vsync = 0': a save keeps the file's vsync=1");
        check(has("display=0") && has("fullscreen_kind=1") && !has("fullscreen_kind=2"), "--set display=2: a save keeps the file's fullscreen_kind=1");
        check(!setForRun(v, " =1") && !setForRun(v, "vsync"), "not key=value: refused");
    }
    SDL_Quit();
    std::printf("--set: %d problems\n", problems);
    return problems ? 1 : 0;
}

// CR3-U's Quit (a desktop's, CRO-U #16): the Options' Quit Game row - the Sound tab's last, under the keys' focus after Voice
// - asks "Quit the game?" (No first), Escape answers No and the Options stay; Yes pushes SDL_EVENT_QUIT. The title's Escape
// asks the same, Escape / Back No, Yes quits. Neither on a phone or tablet
int quitSelfTest() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return 0;
#else
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("quit FAILED: %s\n", what); }
        };
        auto quitPushed = []() {
            SDL_PumpEvents();
            return SDL_PeepEvents(nullptr, 0, SDL_PEEKEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT) > 0;
        };
        auto drain = []() { SDL_FlushEvent(SDL_EVENT_QUIT); };
        drain();
        v.openCr3OptionsFrom(1); // (the title's Options: the Sound tab first)
        Viewer::Cr3CampOptions& co = v.campOptions;
        co.quitRow = true; // (the keys' focus on it: Down past Voice - vitaButtons' path, with a game's data)
        v.campOptionsKey(SDLK_RETURN);
        check(co.quitAsk && co.quitFocus == 1, "Return on Quit Game: asked, No first");
        v.campOptionsKey(SDLK_ESCAPE);
        check(!co.quitAsk && v.cr3Camp.stage == 9 && !quitPushed(), "Escape: No - the Options stay, no quit");
        v.campOptionsKey(SDLK_RETURN);
        v.campOptionsKey(SDLK_RETURN); // (No under the cursor)
        check(!co.quitAsk && v.cr3Camp.stage == 9 && !quitPushed(), "Return on No: the Options stay");
        v.chooseCampOptions(Viewer::kTapQuitGame); // (a click on its button)
        v.campOptionsKey(SDLK_LEFT);                // (Yes)
        check(co.quitAsk && co.quitFocus == 0, "a click asks; Left on Yes");
        v.campOptionsKey(SDLK_RETURN);
        check(!co.quitAsk && quitPushed(), "Yes: SDL_EVENT_QUIT");
        drain();
        v.cr3Camp.stage = 0, co.from = 0;
        v.cr3Title.stage = 2; // (the title waiting for its tap)
        check(v.cr3TitleKey(SDLK_ESCAPE) && v.cr3Title.quitAsk && v.cr3Title.quitFocus == 1, "the title's Escape asks, No first");
        check(v.cr3TitleKey(SDLK_ESCAPE) && !v.cr3Title.quitAsk && v.cr3Title.stage == 2 && !quitPushed(), "Escape again: No, the title stays");
        v.cr3TitleQuit(Viewer::kTapTitleQuit); // (its button)
        check(v.cr3TitleKey(SDLK_BACKSPACE) && !v.cr3Title.quitAsk && !quitPushed(), "Back: No");
        v.cr3TitleQuit(Viewer::kTapTitleQuit);
        v.cr3TitleKey(SDLK_LEFT);
        v.cr3TitleKey(SDLK_RETURN);
        check(!v.cr3Title.quitAsk && quitPushed(), "Left and Return: Yes - SDL_EVENT_QUIT");
        drain();
    }
    SDL_Quit();
    std::printf("quit: %d problems\n", problems);
    return problems ? 1 : 0;
#endif
}

int vistaPauseSelfTest() {
    const char* data = SDL_getenv("CR3_VITA_DATA");
    if (!data || !*data) data = SDL_getenv("CR3_DATA");
    if (!data || !*data) return 77;
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        std::string error;
        if (!v.archive.open(data, &error) || !v.vitaButtons()) {
            std::fprintf(stderr, "Vita pause fixture: %s\n", error.c_str());
            return 1;
        }
        v.event = std::make_unique<cr3::EventRuntime>(v.archive, v.game);
        v.eventMode = true;
        cr3::ScriptVM vm;
        v.event->bindNatives(vm);
        const char* source = "function open(){EvtWindow.Open(1);} function show(){EvtWindow.SetVistaPauseButtonEnable(true);} function hide(){EvtWindow.SetVistaPauseButtonEnable(false);} function close(){EvtWindow.Close(1);}";
        if (SQ_FAILED(sq_compilebuffer(vm.vm(), source, SQInteger(std::strlen(source)), "pause-fixture", SQTrue)) || !vm.runMain() || !vm.call("open")) return 1;
        auto check = [&](bool ok, const char* what) {
            if (!ok) { ++problems; std::printf("vista pause FAILED: %s\n", what); }
        };
        check(!v.event->vistaPauseEnabled, "stop button starts hidden");
        check(v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH) && !v.event->vistaPaused && v.vistaControlsUntil > v.uiClock,
              "first triangle reveals controls without requiring script permission");
        check(v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH) && v.event->vistaPaused, "second triangle pauses");
        const int frame = v.event->frame();
        const float eventClock = v.eventClock;
        v.advance(5, 0, 0, false);
        check(v.event->frame() == frame && v.eventClock == eventClock, "paused scene does not advance even past the reveal timeout");
        check(v.vistaPad(SDL_GAMEPAD_BUTTON_EAST) && v.event->vistaPaused, "confirm cannot advance a paused scene");
        vm.call("hide");
        check(v.event->vistaPaused, "hiding the stop button does not resume the scene");
        vm.call("close");
        check(v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH) && !v.event->vistaPaused, "triangle resumes even after the window closes");
        check(!v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH), "closed Vista window does not capture triangle");
        vm.call("open"), vm.call("show");
        check(v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH) && v.event->vistaPaused, "script-shown pause controls are immediately usable");
        v.vistaPad(SDL_GAMEPAD_BUTTON_NORTH);
        v.resetSessionUi();
        check(v.vistaControlsUntil < 0, "new session clears the reveal deadline");
    }
    SDL_Quit();
    std::printf("vista pause: %d problems\n", problems);
    return problems ? 1 : 0;
}

int saveSlotSafetySelfTest() {
    if (!SDL_Init(SDL_INIT_EVENTS)) return 1;
    int problems = 0;
    {
        Viewer v;
        auto check = [&](bool ok, const char* what) { if (!ok) { ++problems; std::printf("save slot FAILED: %s\n",what); } };
        auto& m = v.saveMenu;
        m.slots[0].occupied = true; // an unreadable existing file
        v.chooseSave(Viewer::kTapSaveFile); v.chooseSave(Viewer::kTapSaveFile);
        check(!m.notice.empty() && !m.ask && v.cr3Title.stage != 5,"unreadable slot cannot start a new game");
        m.notice.clear(); m.mode = 2;
        check(!v.saveSlotOn(0),"copy cannot overwrite an unreadable occupied slot");
        m.mode = 5;
        check(!v.saveSlotOn(0),"New Game Plus cannot overwrite an unreadable occupied slot");
        m.mode = 0;
        v.chooseSave(Viewer::kTapSaveDelete);
        check(m.mode == 3 && v.saveSlotOn(0),"unreadable files remain available for explicit deletion");
        v.chooseSave(Viewer::kTapSaveFile); v.chooseSave(Viewer::kTapSaveFile);
        check(m.ask == 3,"deletion requires its first confirmation");
        v.chooseSave(Viewer::kTapSaveYes);
        check(m.ask == 4,"deletion still requires its second confirmation");
        m.ask = 0; m.mode = 0;
        m.slots[1].exists = true;
        for (auto& slot : m.slots) slot.occupied = true;
        v.chooseSave(Viewer::kTapSaveCopy);
        check(m.mode == 0,"copy requires a genuinely empty destination");
        m.slots[2].occupied = false;
        v.chooseSave(Viewer::kTapSaveCopy);
        check(m.mode == 1,"copy remains available with a readable source and empty destination");
    }
    SDL_Quit();
    std::printf("save slot safety: %d problems\n",problems);
    return problems ? 1 : 0;
}

// The game as the setup (viewer/setup.hpp) knows it: the first start's on a PC, a Vita dump copied
// into vita/ on any start
static cr3::SetupGame cr3SetupGame() {
    cr3::SetupGame setup;
    setup.title = "Chaos Rings III", setup.port = "CR3-U", setup.vitaId = "PCSG00500", setup.trilogyDir = "CR3";
    setup.obbHint = N_("asset packs (the .apks has them all)"); // (translated where it is said)
    setup.package = "com.square_enix.chaosrings3gp";
    setup.iosApp = "ChaosRings3"; // (the iPhone / iPad's ChaosRings3_FINAL_ENG.app)
    setup.oneRelease = true; // (one copy is the game)
    auto releaseIs = [](const std::string& p, cr3::Database::Kind kind) {
        cr3::Database db;
        return db.open(p) && db.kind() == kind;
    };
    setup.iosOk = [releaseIs](const std::string& p) { return releaseIs(p, cr3::Database::Kind::Ios); };
    setup.androidOk = [releaseIs](const std::string& p) { return releaseIs(p, cr3::Database::Kind::Android); };
    setup.vitaOk = [releaseIs](const std::string& p) { return releaseIs(p, cr3::Database::Kind::Vita); };
    setup.patchOk = [](const std::string& p) {
        cr3::Database db;
        return db.addOverlay(p);
    };
    setup.patchName = [](const std::string& p) { // (translation/en/, translation/es/: its language's)
        cr3::Database db;
        if (!db.addOverlay(p)) return std::string();
        const std::string key = cr3::languageKey(cr3::overlayLanguage(db, 0)); // ("fan-en", "fan-es")
        return key.compare(0, 4, "fan-") == 0 ? key.substr(4) : key;
    };
    setup.untranslated = [](const std::string& p) { // (a Vita copy without the fan translation installed into it)
        cr3::Database db;
        return db.open(p) && db.kind() == cr3::Database::Kind::Vita && !cr3::fanPatchedInPlace(db);
    };
    return setup;
}

// A start's dropped-file install in game folder `place` (ios/, android/, vita/, translation/ copied into by hand): that
// folder's setup lock (cr3-prepare.lock, as --prepare takes it) taken first, only where `kind` is there to look in - no
// lock file made beside every program. None (not there, or a setup running there now: its folders no leftovers): skipped
static std::unique_ptr<cr3::FileLock> droppedLock(const std::string& place, const char* kind) {
    std::error_code ec;
    if (!std::filesystem::is_directory(std::filesystem::u8path(place + kind), ec)) return nullptr;
    auto lock = std::make_unique<cr3::FileLock>(place + "cr3-prepare.lock", true);
    return lock->held ? std::move(lock) : nullptr;
}

// --selftest-vita-shared: the Prequel Trilogy's vita/PCSG00457/ shared with the other ports (one game folder: an AppImage's,
// /Applications) - a CR3 Vita setup, and --prepare's copy aside, put back and dropped, keep CR1-U's, CRO-U's and CR2-U's
// folders and programs there. Synthetic files alone, in a temp folder; CRU_SETUP_ANSWERS answers the setup (no windows)
static int vitaSharedSelfTest() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return 0;
#else
    namespace fs = std::filesystem;
    int problems = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) ++problems, std::printf("vita shared FAILED: %s\n", what);
    };
    std::error_code ec;
    const fs::path root = fs::temp_directory_path() / ("cr3-vita-shared-" + std::to_string(std::time(nullptr)) + "-" + std::to_string(std::random_device{}()));
    const std::string game = (root / "game").u8string() + "/", dump = (root / "dump").u8string(), v = game + "vita/", t = v + "PCSG00457/";
    const auto put = [&](const std::string& path, const char* text = "x") {
        fs::create_directories(fs::u8path(path).parent_path(), ec);
        if (std::FILE* f = std::fopen(path.c_str(), "wb")) std::fputs(text, f), std::fclose(f);
    };
    const auto has = [](const std::string& path) {
        std::error_code e;
        return fs::exists(fs::symlink_status(fs::u8path(path), e));
    };
    const auto noSlashPath = [](std::string p) { return p.pop_back(), p; };
    cr3::SetupGame g = cr3SetupGame();
    g.vitaOk = [](const std::string& p) { return fs::exists(fs::u8path(p + "synthetic-release.txt")); };
    g.patchOk = {}, g.untranslated = {}; // (no fan translation asked for)
    // the other ports' copies, and CR3's older one, in the shared trilogy folder
    for (const char* f : {"CR1/marker.txt", "CR1.self", "CR1.elf", "CRO/marker.txt", "CR3/old.txt", "sce_sys/old.txt"}) put(t + f);
    // a decrypted trilogy dump: CR3 with another game in it too
    const std::string d = dump + "/app/PCSG00457/";
    for (const char* f : {"CR3/synthetic-release.txt", "CR3.self", "CR1/dump.txt", "sce_sys/param.txt"}) put(d + f);
#ifdef CR_HAVE_LIBARCHIVE
    const std::string once = "3;1;" + dump; // (Vita, a folder, the dump - one release is the game: done once it is in)
#else
    const std::string once = "3;" + dump;
#endif
    // (read once a run: the second setup's - after a lone .old - too; the one an unreadable carried list stops, then Quit;
    // the one the shared folder's lock stops, then Quit; then an Android pick of two base.apk, and Quit; then --prepare's
    // copy aside with what the setup placed: a new base.apk, one that isn't the game and Quit, a renamed .app)
    const std::string pick1 = (root / "pick1" / "base.apk").u8string(), pick2 = (root / "pick2" / "base.apk").u8string();
    const std::string pick3 = (root / "pick3" / "base.apk").u8string(), pick4 = (root / "pick4" / "base.apk").u8string();
    const std::string pick5 = (root / "pick5" / "My Copy.app").u8string(), pick6 = (root / "pick6" / "base.apk").u8string();
    // (then, at the end: the dump once more into a game folder whose trilogy folder is a link - POSIX -, and an Android pick
    // where android/'s list can't be written, then Quit)
#if !defined(_WIN32)
    const std::string linked = ";" + once;
#else
    const std::string linked;
#endif
    const std::string answers = once + ";" + once + ";" + once + ";0;" + once + ";0;2;" + pick1 + "|" + pick2 + ";0;2;" + pick3 + ";2;" + pick4 +
                                ";0;1;" + pick5 + linked + ";2;" + pick6 + ";0";
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "CRU_SETUP_ANSWERS", answers.c_str(), true);
    cr3::SetupResult out;
    check(cr3::runSetup(g, game, "", out), "the Vita setup from the dump");
    check(out.vita == t + "CR3/", "this game's folder in the trilogy's");
    check(has(t + "CR3/synthetic-release.txt") && !has(t + "CR3/old.txt"), "CR3's own copy replaced");
    check(has(t + "CR1/marker.txt") && has(t + "CR1.self") && has(t + "CR1.elf") && has(t + "CRO/marker.txt"),
          "CR1's and CRO's folders and programs kept");
    check(!has(t + "CR1/dump.txt"), "the dump's other games not copied in");
    check(!has(v + "PCSG00457.part") && !has(v + "PCSG00457.old") && !has(v + "PCSG00457.carried"), "nothing staged left");
    // --prepare: CR3's part aside, a new setup's cleared, the one before put back
    check(cr3::vitaAside(g, game), "aside");
    check(!has(t + "CR3") && !has(t + "CR3.self") && has(game + "vita.cr3.old/PCSG00457/CR3/synthetic-release.txt"), "CR3's part aside");
    check(has(t + "CR1/marker.txt") && has(t + "CRO/marker.txt") && has(t + "sce_sys/param.txt"), "aside: the others where they were");
    put(t + "CR3/new.txt");
    cr3::vitaClear(g, game);
    check(!has(t + "CR3") && has(t + "CR1/marker.txt"), "clear: CR3's alone");
    cr3::vitaRestore(g, game);
    check(has(t + "CR3/synthetic-release.txt") && has(t + "CR3.self") && !has(game + "vita.cr3.old"), "put back");
    check(has(t + "CR1/marker.txt") && has(t + "CR1.elf") && has(t + "CRO/marker.txt"), "put back: the others kept");
    // a copy of another kind set up: CR3's Vita part dropped alone, and the shared vita/ not taken for CR3's copy
    check(cr3::vitaAside(g, game) && cr3::vitaDropOld(g, game), "aside, then dropped");
    check(!has(t + "CR3") && !has(game + "vita.cr3.old") && has(t + "CR1/marker.txt") && has(t + "CRO/marker.txt"), "dropped: CR3's alone");
    put(game + "android/synthetic.apks");
    SDL_unsetenv_unsafe("CR3_DATA");
    check(cr3::defaultArchive(std::vector<std::string>{game}) == game + "android", "the other games' trilogy folder isn't CR3's copy");
    // (what any port's trilogy setup leaves beside the shared folder - its lock, a carry list, a staged copy, a promote's
    // .old - isn't CR3's copy either)
    put(v + "PCSG00457.carried", "CR1\n"), put(v + "PCSG00457.part/CR1/staged.txt"), put(v + "PCSG00457.old/CR1/staged.txt");
    check(has(v + "PCSG00457.lock") && cr3::defaultArchive(std::vector<std::string>{game}) == game + "android",
          "the shared lock, a carry list, a .part or a .old beside it isn't CR3's copy either");
    fs::remove(fs::u8path(v + "PCSG00457.carried"), ec), fs::remove_all(fs::u8path(v + "PCSG00457.part"), ec);
    fs::remove_all(fs::u8path(v + "PCSG00457.old"), ec);
    // (a promote's .old holding CR3's - PCSG00457 itself gone -: CR3's copy, as PCSG00457 would be)
    fs::rename(fs::u8path(noSlashPath(t)), fs::u8path(v + "PCSG00457.old"), ec);
    put(v + "PCSG00457.old/CR3/staged.txt");
    check(cr3::defaultArchive(std::vector<std::string>{game}) == game + "vita", "a lone .old holding CR3's is CR3's copy");
    fs::remove_all(fs::u8path(v + "PCSG00457.old/CR3"), ec);
    fs::rename(fs::u8path(v + "PCSG00457.old"), fs::u8path(noSlashPath(t)), ec);
    // an earlier build's untagged vita.old/ (its whole vita/ aside): CR3's entries in it put back or dropped - its PCSG00500/
    // and its trilogy folder and programs -, the other games' parts handed back where vita/ lacks them, the rest left in it
    put(game + "vita.old/PCSG00457/CR2/marker.txt"), put(game + "vita.old/PCSG00457/CR3/legacy.txt"), put(game + "vita.old/PCSG00457/CR3.self");
    put(game + "vita.old/PCSG00457/CR1/old.txt"); // (CR1 there already: left in vita.old)
    put(game + "vita.old/PCSG00457/sce_sys/legacy.txt"), put(game + "vita.old/PCSG00500/legacy.txt"), put(game + "vita.old/PCSG00502/x");
    check(cr3::vitaRestore(g, game) && has(t + "CR3/legacy.txt") && has(t + "CR3.self") && has(v + "PCSG00500/legacy.txt"),
          "an earlier build's vita.old: CR3's entries put back");
    check(has(t + "CR2/marker.txt") && !has(game + "vita.old/PCSG00457/CR2") && has(t + "CR1/marker.txt") && !has(t + "CR1/old.txt"),
          "an earlier build's vita.old: the other games' parts vita/ lacks handed back, CR1's there kept");
    check(has(game + "vita.old/PCSG00457/CR1/old.txt") && has(game + "vita.old/PCSG00457/sce_sys/legacy.txt") && has(game + "vita.old/PCSG00502/x") &&
              !has(game + "vita.old/PCSG00457/CR3") && !has(game + "vita.old/PCSG00500"),
          "an earlier build's vita.old: the rest left in it");
    for (const char* e : {"CR3", "CR3.self", "CR2"}) fs::rename(fs::u8path(t + e), fs::u8path(game + "vita.old/PCSG00457/" + e), ec);
    fs::rename(fs::u8path(v + "PCSG00500"), fs::u8path(game + "vita.old/PCSG00500"), ec);
    check(cr3::vitaDropOld(g, game) && !has(game + "vita.old/PCSG00457/CR3") && !has(game + "vita.old/PCSG00457/CR3.self") &&
              !has(game + "vita.old/PCSG00500") && has(game + "vita.old/PCSG00502/x") && !has(t + "CR3") && has(t + "CR2/marker.txt") &&
              !has(game + "vita.old/PCSG00457/CR2"),
          "an earlier build's vita.old dropped: CR3's entries gone, the other games' parts back");
    fs::remove_all(fs::u8path(game + "vita.old/PCSG00457/CR1"), ec), fs::remove_all(fs::u8path(game + "vita.old/PCSG00457/sce_sys"), ec);
    fs::remove_all(fs::u8path(game + "vita.old/PCSG00502"), ec);
    check(cr3::vitaDropOld(g, game) && !has(game + "vita.old"), "an earlier build's vita.old: gone once nothing is left in it");
    // a trilogy setup cut short with the others carried into its staged copy: put back before the sweep
    fs::create_directories(fs::u8path(v + "PCSG00457.part"), ec);
    fs::rename(fs::u8path(t + "CRO"), fs::u8path(v + "PCSG00457.part/CRO"), ec);
    put(v + "PCSG00457.carried", "CRO\n"); // (its list, as the carry writes it before the first goes)
    check(cr3::vitaUncarry(g, game) && has(t + "CRO/marker.txt"), "carried parts put back");
    // a carried list left with no .part (its removal failed): stale - gone, nothing moved by it
    put(v + "PCSG00457.carried", "CRO\n");
    check(cr3::vitaUncarry(g, game) && !has(v + "PCSG00457.carried") && has(t + "CRO/marker.txt"), "a stale carried list dropped");
    // another port's setup cut short after carrying CR3's parts into its .part (its list names them): CR3's put back,
    // that port's own staged copy (not named) dropped
    fs::create_directories(fs::u8path(v + "PCSG00457.part/CR2"), ec);
    put(v + "PCSG00457.part/CR2/staged.txt");
    fs::rename(fs::u8path(t + "CRO"), fs::u8path(v + "PCSG00457.part/CRO"), ec);
    put(v + "PCSG00457.part/CR3/mine.txt"), put(v + "PCSG00457.part/CR3.self");
    put(v + "PCSG00457.carried", "CR3\nCR3.self\nCRO\n");
    fs::remove_all(fs::u8path(t + "CR2"), ec); // (a first CR2 setup: nothing of CR2's there before)
    check(cr3::vitaUncarry(g, game) && has(t + "CR3/mine.txt") && has(t + "CR3.self") && has(t + "CRO/marker.txt"),
          "another port's cut-short carry: CR3's and CRO's back");
    check(!has(t + "CR2") && !has(v + "PCSG00457.carried"), "its own staged copy not put in place; the list gone");
    fs::remove_all(fs::u8path(v + "PCSG00457.part"), ec), fs::remove_all(fs::u8path(t + "CR3"), ec), fs::remove(fs::u8path(t + "CR3.self"), ec);
    put(t + "CR2/marker.txt");
    // a setup cut short between its promote's two renames: a lone PCSG00457.old holding the others - put back, then carried
    fs::rename(fs::u8path(noSlashPath(t)), fs::u8path(v + "PCSG00457.old"), ec);
    check(cr3::runSetup(g, game, "", out) && has(t + "CR3/synthetic-release.txt"), "the setup after a lone .old");
    check(has(t + "CR1/marker.txt") && has(t + "CR2/marker.txt") && has(t + "CRO/marker.txt") && !has(v + "PCSG00457.old"),
          "a lone .old: the others kept");
    const auto text = [](const std::string& path) {
        std::string out;
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            char buf[256];
            for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
            std::fclose(f);
        }
        return out;
    };
    // --prepare cut short in a trilogy setup's promote - CR3's part aside in vita.cr3.old, CR1's carried into the .part, the live
    // folder renamed PCSG00457.old -: the next run's recovery puts the live folder back before the copy aside, CR1 in it
    check(cr3::vitaAside(g, game), "aside before a cut-short promote");
    fs::create_directories(fs::u8path(v + "PCSG00457.part/CR3"), ec);
    put(v + "PCSG00457.part/CR3/staged.txt");
    for (const char* e : {"CR1", "CR1.self", "CR1.elf"}) fs::rename(fs::u8path(t + e), fs::u8path(v + "PCSG00457.part/" + e), ec);
    put(v + "PCSG00457.carried", "CR1\nCR1.self\nCR1.elf\n");
    fs::rename(fs::u8path(noSlashPath(t)), fs::u8path(v + "PCSG00457.old"), ec);
    check(cr3::vitaUncarry(g, game) && !has(v + "PCSG00457.old") && has(t + "CR1/marker.txt") && has(t + "CR1.self") && has(t + "CR2/marker.txt"),
          "a cut-short promote: the live folder back, CR1 in it");
    fs::remove_all(fs::u8path(v + "PCSG00457.part"), ec); // (--prepare's sweep)
    cr3::vitaClear(g, game);
    check(cr3::vitaRestore(g, game) && has(t + "CR3/synthetic-release.txt") && has(t + "CR1/marker.txt") && has(t + "CRO/marker.txt") &&
              !has(v + "PCSG00457.old") && !has(game + "vita.cr3.old"),
          "a cut-short promote: CR3's copy aside back beside CR1's");
#if !defined(_WIN32)
    if (geteuid() != 0) { // (a folder that won't take an entry: its mode - not for root, which it doesn't stop)
        const auto writable = [&](bool on) { fs::permissions(fs::u8path(noSlashPath(t)), on ? fs::perms::owner_all : fs::perms::owner_read | fs::perms::owner_exec, ec); };
        // --prepare's copy aside not all put back: kept in vita.cr3.old, put back by the next try
        check(cr3::vitaAside(g, game), "aside before a restore that can't finish");
        writable(false);
        check(!cr3::vitaRestore(g, game) && has(game + "vita.cr3.old/PCSG00457/CR3/synthetic-release.txt"), "a restore that can't finish: vita.cr3.old kept");
        writable(true);
        check(cr3::vitaRestore(g, game) && has(t + "CR3/synthetic-release.txt") && !has(game + "vita.cr3.old"), "the next restore: CR3 back");
        // an earlier build's vita.old whose CR3 can't go back (the trilogy's folder won't take it): kept, CR3's there too
        put(game + "vita.old/PCSG00457/CR3/legacy.txt"), put(game + "vita.old/PCSG00457/CR2.self");
        writable(false);
        check(!cr3::vitaRestore(g, game) && has(game + "vita.old/PCSG00457/CR3/legacy.txt") && has(t + "CR3"),
              "an earlier build's vita.old that can't go back: kept");
        writable(true);
        check(cr3::vitaRestore(g, game) && has(t + "CR3/legacy.txt") && !has(t + "CR3/synthetic-release.txt") && has(t + "CR2.self") &&
                  !has(game + "vita.old") && has(t + "CR2/marker.txt"),
              "once it can: CR3's back, the other game's handed back");
        fs::remove(fs::u8path(t + "CR2.self"), ec), put(t + "CR3/synthetic-release.txt");
        // an earlier build's vita.old with another game's part that can't go back: kept, not dropped
        fs::create_directories(fs::u8path(game + "vita.old/PCSG00457"), ec);
        fs::rename(fs::u8path(t + "CR2"), fs::u8path(game + "vita.old/PCSG00457/CR2"), ec);
        writable(false);
        check(!cr3::vitaDropOld(g, game) && has(game + "vita.old/PCSG00457/CR2/marker.txt"), "an earlier build's vita.old's CR2 that can't go back: kept");
        writable(true);
        check(cr3::vitaDropOld(g, game) && has(t + "CR2/marker.txt") && !has(game + "vita.old"), "dropped once CR2 is back");
        // a new setup's CR3 that can't all be removed for the copy aside: nothing merged into it, vita.cr3.old kept whole
        check(cr3::vitaAside(g, game), "aside before a restore whose new CR3 can't be removed");
        put(game + "vita.cr3.old/PCSG00457/CR3/locked/save.txt", "aside");
        put(t + "CR3/locked/save.txt", "new");
        const auto lockedDir = [&](bool on) { fs::permissions(fs::u8path(t + "CR3/locked"), on ? fs::perms::owner_all : fs::perms::owner_read | fs::perms::owner_exec, ec); };
        lockedDir(false);
        check(!cr3::vitaRestore(g, game) && text(game + "vita.cr3.old/PCSG00457/CR3/locked/save.txt") == "aside" &&
                  has(game + "vita.cr3.old/PCSG00457/CR3/synthetic-release.txt"),
              "a new CR3 that can't be removed: vita.cr3.old kept whole");
        lockedDir(true);
        check(cr3::vitaRestore(g, game) && text(t + "CR3/locked/save.txt") == "aside" && has(t + "CR3/synthetic-release.txt") && !has(game + "vita.cr3.old"),
              "once it can be removed: the copy aside back");
        fs::remove_all(fs::u8path(t + "CR3/locked"), ec);
    }
#endif
    // a carried list there that can't be read (a folder in its place here): what was carried unknown - the .part and the
    // list kept, not dropped; the next setup stops before them (no list still means nothing was carried)
    fs::create_directories(fs::u8path(v + "PCSG00457.carried"), ec), fs::create_directories(fs::u8path(v + "PCSG00457.part"), ec);
    fs::rename(fs::u8path(t + "CR1"), fs::u8path(v + "PCSG00457.part/CR1"), ec);
    put(t + "CR3/kept.txt"); // (CR3's copy there: not replaced by a setup that stops)
    check(!cr3::vitaUncarry(g, game) && has(v + "PCSG00457.part/CR1/marker.txt") && has(v + "PCSG00457.carried"),
          "an unreadable list: the .part kept");
    check(!cr3::runSetup(g, game, "", out) && has(v + "PCSG00457.part/CR1/marker.txt") && has(v + "PCSG00457.carried") &&
              has(t + "CR3/kept.txt"),
          "an unreadable list: the next setup stops before it");
    fs::remove_all(fs::u8path(v + "PCSG00457.carried"), ec), put(v + "PCSG00457.carried", "CR1\n");
    // another port's setup or recovery in the shared folder now (vita/PCSG00457.lock held): its .part no leftover - kept,
    // and no setup here; recovered once the lock is free (the file kept: the four ports take the same one)
    {
        const cr3::FileLock busy(v + "PCSG00457.lock");
        check(busy.held, "the shared folder's lock taken");
        const cr3::FileLock again(v + "PCSG00457.lock");
        check(!again.held && again.busy, "the shared folder's lock: busy while held");
        check(!cr3::vitaUncarry(g, game) && has(v + "PCSG00457.part/CR1/marker.txt") && has(v + "PCSG00457.carried"),
              "a running setup's .part left to it");
        check(!cr3::runSetup(g, game, "", out) && has(v + "PCSG00457.part/CR1/marker.txt") && has(t + "CR3/kept.txt"),
              "no setup while another port's runs");
        // --prepare's moves in the shared folder wait for it too: nothing set aside, cleared, put back or dropped
        check(!cr3::vitaAside(g, game) && has(t + "CR3/kept.txt") && !has(game + "vita.cr3.old"), "no copy aside while another port's setup runs");
        cr3::vitaClear(g, game);
        check(has(t + "CR3/kept.txt"), "no clear while another port's setup runs");
        put(game + "vita.cr3.old/PCSG00457/CR3/aside.txt"), put(game + "vita.old/PCSG00457/CR3.elf"), put(game + "vita.old/PCSG00457/CR2.elf");
        check(!cr3::vitaRestore(g, game) && has(t + "CR3/kept.txt") && !has(t + "CR3/aside.txt") && !has(t + "CR3.elf") && !has(t + "CR2.elf") &&
                  has(game + "vita.cr3.old/PCSG00457/CR3/aside.txt") && has(game + "vita.old/PCSG00457/CR3.elf"),
              "no put back while another port's setup runs: vita.cr3.old and an earlier build's vita.old kept");
        // (a drop: CR3's aside gone - it doesn't touch the shared folder -; an earlier build's vita.old, whose CR2 part goes
        // back into it, kept whole)
        check(!cr3::vitaDropOld(g, game) && !has(game + "vita.cr3.old") && has(game + "vita.old/PCSG00457/CR3.elf") &&
                  has(game + "vita.old/PCSG00457/CR2.elf") && !has(t + "CR2.elf") && has(t + "CR3/kept.txt"),
              "a drop while another port's setup runs: CR3's aside gone, vita.old kept whole");
        check(has(v + "PCSG00457.part/CR1/marker.txt") && has(v + "PCSG00457.carried"), "the running setup's .part still left to it");
        fs::remove_all(fs::u8path(game + "vita.old"), ec);
    }
    check(cr3::vitaUncarry(g, game) && has(t + "CR1/marker.txt") && !has(v + "PCSG00457.carried"), "once it is done, recovered");
    // --prepare's sweep holding the shared lock itself: vitaUncarry told so recovers under it (a second take, on a file of
    // its own, finds it busy - flock's locks are the open file's, one process or two)
    fs::create_directories(fs::u8path(v + "PCSG00457.part"), ec);
    fs::rename(fs::u8path(t + "CR1"), fs::u8path(v + "PCSG00457.part/CR1"), ec);
    put(v + "PCSG00457.carried", "CR1\n");
    {
        const cr3::FileLock sweep(v + "PCSG00457.lock");
        check(sweep.held && cr3::vitaUncarry(g, game, true) && has(t + "CR1/marker.txt") && !has(v + "PCSG00457.carried"),
              "the lock held by the caller: recovered under it");
    }
    check(has(v + "PCSG00457.lock"), "the shared lock file kept");
    {
        const cr3::FileLock none((root / "no-such-folder" / "x.lock").u8string());
        check(!none.held && !none.busy, "a lock file that can't be made: not taken, not busy");
    }
    fs::remove_all(fs::u8path(v + "PCSG00457.part"), ec); // (the start's sweep's part)
    // a start's dropped-file installs: the game folder's setup lock first - none made where the drop folder isn't there; a
    // folder a setup holds skipped
    check(!droppedLock(game, "translation") && !has(game + "cr3-prepare.lock"), "no drop folder: no lock taken or made");
    {
        const cr3::FileLock setupRunning(game + "cr3-prepare.lock", true);
        check(setupRunning.held && !droppedLock(game, "vita"), "a folder a setup holds: its dropped installs skipped");
    }
    check(droppedLock(game, "vita") != nullptr, "a folder no setup holds: its dropped installs run");
    // an Android pick of two files of one name (base.apk from two folders), neither the game: the APK there before kept
    g.androidOk = [](const std::string& a) { return fs::exists(fs::u8path(a + "synthetic-good.txt")); };
    put(game + "android/base.apk", "original"), put(pick1, "pick1"), put(pick2, "pick2");
    check(!cr3::runSetup(g, game, "", out), "two picks of one name, neither the game: not set up");
    check(text(game + "android/base.apk") == "original" && !has(game + "android/base.apk.cr3.old") && !has(game + "android/base.apk.old"),
          "two picks of one name: the APK before kept");
    check(!has(game + "android/.cr3.placed"), "two picks of one name: no list of what the setup placed, as there was none");
    // a copy staged or set aside in vita/ (viewer/setup.hpp's names): any port's staged one, and another's set aside, isn't
    // CR3's copy; CR3's own set aside is (put back by the next setup)
    {
        const std::string o = (root / "other").u8string() + "/";
        put(o + "android/synthetic.apks"), put(o + "vita/PCSG00499.part/eboot.bin"), put(o + "vita/PCSG00499.cro.old/eboot.bin");
        put(o + "vita/PCSG00502.old/eboot.bin");
        check(cr3::defaultArchive(std::vector<std::string>{o}) == o + "android", "another port's staged or set-aside copy isn't CR3's");
        put(o + "vita/PCSG00500.cr3.part/eboot.bin");
        check(cr3::defaultArchive(std::vector<std::string>{o}) == o + "android", "nor CR3's own staged one");
        put(o + "vita/PCSG00500.cr3.old/eboot.bin");
        check(cr3::defaultArchive(std::vector<std::string>{o}) == o + "vita", "CR3's copy set aside is");
    }
    // the start's sweep (--prepare's; viewer/setup.hpp's names) in a game folder the other ports share: their leftovers -
    // and an earlier build's untagged ones that could be theirs - left as they are; CR3's own, tagged or of a name only
    // CR3's, cleaned
    {
        const std::string s = (root / "swept").u8string() + "/";
        const std::string app = "ChaosRings3_FINAL_ENG.app", apks = "com.square_enix.chaosrings3gp.apks";
        const char* const theirs[] = {".picked/picked1.ipa", ".cro.picked/picked1.ipa", "ios/ChaosRings.app.part/x", "ios/ChaosRings.app.old/x",
                                      "ios/ChaosRingsHD.app.cr1.part/x", "ios/.unpacked", "android/base.apk.part", "android/base.apk.old/x",
                                      "android/main.1.com.square_enix.chaosrings2.obb.part", "vita/.unpack/x", "vita/.addon.part/x", "vita/.cro.addon.part/x",
                                      "vita/.unpacked", "vita/PCSG00499.part/x", "vita/PCSG00499.old/x", "vita/PCSG00499.cro.old/x", "translation/en.part/x",
                                      "translation/en.old/x", "translation/.unpack/x", "translation/.unpacked", "translation/PCSG00499.cro.part/x"};
        for (const char* f : theirs) put(s + f);
        const std::string mine[] = {".cr3.picked", "ios/" + app + ".cr3.part", "ios/" + app + ".part", "android/" + apks + ".cr3.part",
                                    "android/base.apk.cr3.part", "android/com.square_enix.chaosrings3gp.apk.part", "vita/.cr3.unpack",
                                    "vita/.cr3.addon.part", "vita/PCSG00500.cr3.part", "vita/PCSG00500.part", "translation/.cr3.unpack",
                                    "translation/en.cr3.part", "translation/PCSG00500.part"};
        for (const std::string& f : mine) put(s + f + "/x");
        // (set aside: put back where nothing took the place - a folder, android/'s file -, else gone)
        put(s + "vita/PCSG00500.cr3.old/eboot.bin"), put(s + "translation/en/new.txt"), put(s + "translation/en.cr3.old/old.txt");
        put(s + "android/" + apks + ".cr3.old"), put(s + "ios/" + app + ".old/old.txt");
        put(s + "vita/.cr3.unpacked"), put(s + "ios/.cr3.unpacked"); // (records: kept)
        check(cr3::sweepLeftovers(g, s), "the sweep");
        bool kept = true;
        for (const char* f : theirs) kept = kept && has(s + f);
        check(kept, "the other ports' leftovers, and untagged ones that could be theirs, kept");
        bool gone = true;
        for (const std::string& f : mine) gone = gone && !has(s + f);
        check(gone, "CR3's own leftovers swept, tagged and an earlier build's of CR3's names");
        check(has(s + "vita/PCSG00500/eboot.bin") && !has(s + "vita/PCSG00500.cr3.old"), "CR3's copy set aside put back");
        check(has(s + "translation/en/new.txt") && !has(s + "translation/en/old.txt") && !has(s + "translation/en.cr3.old"),
              "one set aside beside its new copy gone");
        check(has(s + "android/" + apks) && !has(s + "android/" + apks + ".cr3.old"), "android/'s file set aside put back");
        check(has(s + "ios/" + app + "/old.txt") && !has(s + "ios/" + app + ".old"), "an earlier build's untagged one of CR3's app put back");
        check(has(s + "vita/.cr3.unpacked") && has(s + "ios/.cr3.unpacked"), "the records kept");
        // the trilogy's shared PCSG00457.part / .old: as ever - swept, put back -, but not while another port's setup holds
        // it: vita/ left as it is then, the rest swept
        put(s + "vita/PCSG00457.part/CR1.self"), put(s + "vita/PCSG00457.old/CR1/marker.txt"), put(s + "vita/PCSG00500.cr3.part/x");
        put(s + "ios/" + app + ".cr3.part/x");
        {
            const cr3::FileLock busy(s + "vita/PCSG00457.lock");
            check(busy.held && cr3::sweepLeftovers(g, s), "the sweep while another port's setup runs");
            check(has(s + "vita/PCSG00457.part/CR1.self") && has(s + "vita/PCSG00457.old/CR1/marker.txt") && has(s + "vita/PCSG00500.cr3.part/x"),
                  "a running setup's trilogy files left to it, vita/ not swept");
            check(!has(s + "ios/" + app + ".cr3.part"), "the rest swept while vita/ waits");
        }
        check(cr3::sweepLeftovers(g, s), "the sweep once the lock is free");
        check(!has(s + "vita/PCSG00457.part") && has(s + "vita/PCSG00457/CR1/marker.txt") && !has(s + "vita/PCSG00457.old") &&
                  !has(s + "vita/PCSG00500.cr3.part"),
              "the trilogy's .part swept, its .old put back");
    }
    // --prepare's copy aside in ios/ and android/ in a game folder the other ports share: CR3's own alone - its app, its
    // package's files - set aside in <kind>.cr3.old/, cleared, put back and dropped; the others' and the names that could be
    // theirs (base.apk) never moved or removed
    {
        const std::string s = (root / "phones").u8string() + "/", app = "ios/ChaosRings3_FINAL_ENG.app/", apks = "android/com.square_enix.chaosrings3gp.apks";
        const char* const theirs[] = {"ios/ChaosRingsOmega.app/x", "ios/.cr3.unpacked", "ios/other.ipa", "android/base.apk",
                                      "android/main.1.com.square_enix.chaosrings2.obb"};
        const auto theirsKept = [&] {
            bool kept = true;
            for (const char* f : theirs) kept = kept && has(s + f);
            return kept;
        };
        for (const char* f : theirs) put(s + f);
        put(s + app + "old.txt"), put(s + apks, "old");
        put(s + "android/.cr3.placed", "com.square_enix.chaosrings3gp.apks\n"); // (what the setup placed: base.apk not - another's)
        check(cr3::phoneAside(g, s) && !has(s + app) && !has(s + apks) && has(s + "ios.cr3.old/ChaosRings3_FINAL_ENG.app/old.txt") &&
                  text(s + "android.cr3.old/com.square_enix.chaosrings3gp.apks") == "old",
              "phones aside: CR3's app and package file in <kind>.cr3.old");
        check(theirsKept() && !has(s + "ios.old") && !has(s + "android.old"), "phones aside: the others' and base.apk where they were");
        put(s + app + "new.txt"), put(s + apks, "new"), put(s + "ios/ChaosRingsHD.app/x"); // (the new setup's; another port's meanwhile)
        cr3::phoneClear(g, s);
        check(!has(s + app) && !has(s + apks) && theirsKept() && has(s + "ios/ChaosRingsHD.app/x"), "phones clear: CR3's alone");
        check(cr3::phoneRestore(g, s) && has(s + app + "old.txt") && text(s + apks) == "old" && !has(s + "ios.cr3.old") && !has(s + "android.cr3.old"),
              "phones put back");
        check(theirsKept() && has(s + "ios/ChaosRingsHD.app/x"), "phones put back: the others kept");
        // (not cleared first - a run cut short in its aside -: the copy aside takes CR3's place)
        check(cr3::phoneAside(g, s), "phones aside again");
        put(s + app + "new.txt");
        check(cr3::phoneRestore(g, s) && has(s + app + "old.txt") && !has(s + app + "new.txt"), "phones put back over CR3's own");
        check(cr3::phoneAside(g, s) && cr3::phoneDropOld(g, s) && !has(s + "ios.cr3.old") && !has(s + "android.cr3.old") && !has(s + app) &&
                  theirsKept(),
              "phones dropped: CR3's alone");
        // an earlier build's whole ios.old / android.old (untagged, no list): CR3's copy in it put back alone - its names, and
        // the one cr3-prepared.txt says it was set up from (a base.apk here) -, the rest left in it (a generic split it doesn't
        // name too)
        put(s + "cr3-prepared.txt", "/elsewhere/base.apk");
        put(s + "ios.old/ChaosRings3_FINAL_ENG.app/legacy.txt"), put(s + "ios.old/ChaosRingsHD.app/y");
        put(s + "android.old/com.square_enix.chaosrings3gp.apks", "legacy"), put(s + "android.old/split_config.arm64_v8a.apk", "legacy");
        put(s + "android.old/notes.txt", "legacy");
        put(s + app + "new.txt");
        check(cr3::phoneRestore(g, s) && has(s + app + "legacy.txt") && !has(s + app + "new.txt") && text(s + apks) == "legacy",
              "an earlier build's .old: CR3's copy put back");
        check(has(s + "ios.old/ChaosRingsHD.app/y") && text(s + "android.old/notes.txt") == "legacy" &&
                  text(s + "android.old/split_config.arm64_v8a.apk") == "legacy" && !has(s + "android/split_config.arm64_v8a.apk") &&
                  !has(s + "ios.old/ChaosRings3_FINAL_ENG.app") && text(s + "android/base.apk") == "x",
              "an earlier build's .old: the rest left in it, a generic split cr3-prepared.txt doesn't name too");
        check(text(s + "android/.cr3.placed").find("com.square_enix.chaosrings3gp.apks\n") != std::string::npos &&
                  text(s + "android/.cr3.placed").find("split_config") == std::string::npos,
              "what came back from it listed");
        // (one by a name there that isn't CR3's - base.apk, not listed -: not put over it, both kept)
        put(s + "android.old/base.apk", "legacy");
        check(!cr3::phoneRestore(g, s) && text(s + "android/base.apk") == "x" && text(s + "android.old/base.apk") == "legacy",
              "an earlier build's .old: not put back over a file that isn't CR3's");
        put(s + "ios.old/ChaosRings3_FINAL_ENG.app/legacy.txt");
        check(cr3::phoneDropOld(g, s) && !has(s + "ios.old/ChaosRings3_FINAL_ENG.app") && has(s + "ios.old/ChaosRingsHD.app/y") &&
                  has(s + app + "legacy.txt") && !has(s + "android.old/base.apk") && has(s + "android.old/notes.txt") &&
                  has(s + "android.old/split_config.arm64_v8a.apk") && text(s + "android/base.apk") == "x",
              "an earlier build's .old dropped: CR3's copy in it alone");
#if !defined(_WIN32)
        if (geteuid() != 0) { // (a new copy that can't be removed: nothing moved over it, the copy aside kept)
            check(cr3::phoneAside(g, s), "phones aside before a put-back that can't finish");
            put(s + app + "locked/new.txt");
            fs::permissions(fs::u8path(s + app + "locked"), fs::perms::owner_read | fs::perms::owner_exec, ec);
            check(!cr3::phoneRestore(g, s) && has(s + "ios.cr3.old/ChaosRings3_FINAL_ENG.app/legacy.txt") && text(s + apks) == "legacy",
                  "a new app that can't be removed: ios.cr3.old kept, android's back");
            fs::permissions(fs::u8path(s + app + "locked"), fs::perms::owner_all, ec);
            check(cr3::phoneRestore(g, s) && has(s + app + "legacy.txt") && !has(s + app + "locked") && !has(s + "ios.cr3.old"),
                  "once it can be removed: put back");
        }
#endif
    }
    // what the setup placed in android/ and ios/ - their .cr3.placed -: --prepare's copy aside takes it, whatever its names
    // (a base.apk, a renamed .app); with no list (an earlier build's setup) the one cr3-prepared.txt says it was set up from,
    // no other generic name; another port's never, listed or not. A failed --prepare's put-back gives the listed ones back, listed
    {
        const std::string s = (root / "placed").u8string() + "/", a = s + "android/";
        const char* const others[] = {"main.212.com.square_enix.chaosrings2gp.obb", "main.110.com.square_enix.chaosringsomega.googleplay.obb",
                                      "05818-chaos-rings-1.1.1.apk", "Chaos Rings II.apk"};
        const auto othersKept = [&] {
            bool kept = true;
            for (const char* f : others) kept = kept && text(a + f) == "theirs";
            return kept && has(s + "ios/ChaosRings2enHD.app/x");
        };
        // (no list - an earlier build's setup - and no other port's named file there: the copy cr3-prepared.txt says this game
        // was set up from is CR3's - an .apks under its own name, then an .app under its folder's -; a generic base.apk it
        // doesn't name is left alone, and no record names nothing)
        put(a + "base.apk", "older"), put(a + "Chaos Rings III_1.1.2.apks", "older");
        {
            const std::string n = (root / "unrecorded").u8string() + "/";
            put(n + "android/base.apk", "theirs"), put(n + "android/Chaos Rings III_1.1.2.apks", "theirs"), put(n + "ios/My CR3.app/x");
            check(cr3::phoneAside(g, n) && text(n + "android/base.apk") == "theirs" && text(n + "android/Chaos Rings III_1.1.2.apks") == "theirs" &&
                      has(n + "ios/My CR3.app/x") && !has(n + "android.cr3.old") && !has(n + "ios.cr3.old"),
                  "no list, no cr3-prepared.txt: no generic file or app moved");
        }
        put(s + "cr3-prepared.txt", "/elsewhere/Chaos Rings III_1.1.2.apks");
        check(cr3::phoneAside(g, s) && text(s + "android.cr3.old/Chaos Rings III_1.1.2.apks") == "older" && text(a + "base.apk") == "older" &&
                  !has(s + "android.cr3.old/base.apk"),
              "no list: the .apks cr3-prepared.txt names aside, a generic base.apk it doesn't name left");
        check(has(a + ".cr3.placed") && text(a + ".cr3.placed").empty(), "no list: one written, naming nothing there now");
        check(cr3::phoneRestore(g, s) && text(a + "Chaos Rings III_1.1.2.apks") == "older" && !has(s + "android.cr3.old") &&
                  text(a + ".cr3.placed") == "Chaos Rings III_1.1.2.apks\n",
              "no list: put back, and listed - the base.apk not");
        put(s + "ios/My CR3.app/x"), put(s + "cr3-prepared.txt", "/elsewhere/My CR3.app/");
        check(cr3::phoneAside(g, s) && has(s + "ios.cr3.old/My CR3.app/x") && !has(s + "ios/My CR3.app"), "no list: the .app cr3-prepared.txt names aside");
        check(cr3::phoneRestore(g, s) && has(s + "ios/My CR3.app/x") && text(s + "ios/.cr3.placed") == "My CR3.app\n" && text(a + "base.apk") == "older",
              "no list: the .app put back, and listed");
        for (const char* f : others) put(a + f, "theirs");
        put(s + "ios/ChaosRings2enHD.app/x");
        // (no list, but another port's named file there - CR1's OBB, CR2's app -: a generic base.apk or app beside it is
        // that port's, never moved; CR3's own names still are)
        {
            const std::string c = (root / "claimed").u8string() + "/";
            put(c + "android/main.100.com.square_enix.chaosrings.googleplay.obb", "theirs"), put(c + "android/base.apk", "theirs");
            put(c + "android/com.square_enix.chaosrings3gp.apks", "mine"), put(c + "ios/ChaosRingsHD.app/x"), put(c + "ios/Chaos.app/x");
            put(c + "cr3-prepared.txt", "/elsewhere/base.apk"); // (even the copy it names: beside another port's file, not CR3's)
            check(cr3::phoneAside(g, c) && text(c + "android/base.apk") == "theirs" && has(c + "ios/Chaos.app/x") &&
                      text(c + "android/main.100.com.square_enix.chaosrings.googleplay.obb") == "theirs" && has(c + "ios/ChaosRingsHD.app/x") &&
                      text(c + "android.cr3.old/com.square_enix.chaosrings3gp.apks") == "mine" && !has(c + "android.cr3.old/base.apk"),
                  "no list, another port's OBB beside it: a generic base.apk not moved");
            check(cr3::phoneDropOld(g, c) && text(c + "android/base.apk") == "theirs" && has(c + "android/.cr3.placed") && !has(c + "android.cr3.old"),
                  "and not dropped; a list written there");
        }
        // (a list: what it names, a generic base.apk too, moves; a generic file it doesn't name stays - and another port's
        // file, named in it or not, never moves)
        put(a + ".cr3.placed", "base.apk\nmain.212.com.square_enix.chaosrings2gp.obb\nChaos Rings III_1.1.2.apks\n"), put(a + "other.apk", "theirs");
        check(cr3::phoneAside(g, s) && text(s + "android.cr3.old/base.apk") == "older" && text(s + "android.cr3.old/Chaos Rings III_1.1.2.apks") == "older",
              "a list: the generic base.apk it names aside");
        check(othersKept() && text(a + "other.apk") == "theirs" && !has(s + "android.cr3.old/other.apk") &&
                  !has(s + "android.cr3.old/main.212.com.square_enix.chaosrings2gp.obb"),
              "a list: one it doesn't name, and another port's it names, left");
        // (--prepare's new setup: a new base.apk placed and listed; a pick that isn't the game leaves the list as it was)
        g.androidOk = [](const std::string& dir) {
            std::string t;
            if (std::FILE* f = std::fopen((dir + "base.apk").c_str(), "rb")) {
                char buf[16];
                t.assign(buf, std::fread(buf, 1, sizeof buf, f)), std::fclose(f);
            }
            return t.compare(0, 4, "good") == 0;
        };
        put(pick3, "good-new"), put(pick4, "bad");
        check(cr3::runSetup(g, s, "", out) && text(a + "base.apk") == "good-new" && text(a + ".cr3.placed") == "base.apk\n", "a new setup's base.apk listed");
        check(!cr3::runSetup(g, s, "", out) && text(a + "base.apk") == "good-new" && text(a + ".cr3.placed") == "base.apk\n",
              "a pick that isn't the game: the list as it was");
        // (the setup failed - --prepare's putBack(true) -: the new one cleared, the listed ones before back and listed)
        cr3::phoneClear(g, s);
        check(!has(a + "base.apk") && othersKept() && text(a + "other.apk") == "theirs", "a failed --prepare: the new base.apk cleared alone");
        check(cr3::phoneRestore(g, s) && text(a + "base.apk") == "older" && text(a + "Chaos Rings III_1.1.2.apks") == "older" &&
                  !has(s + "android.cr3.old") && text(a + ".cr3.placed").find("base.apk\n") != std::string::npos &&
                  text(a + ".cr3.placed").find("Chaos Rings III_1.1.2.apks\n") != std::string::npos &&
                  text(a + ".cr3.placed").find("main.212") == std::string::npos && othersKept(),
              "a failed --prepare: the listed files before put back, listed");
        // (an .app copied in under its own name: listed, and so set aside)
        g.iosOk = [](const std::string& p) { return fs::exists(fs::u8path(p) / "synthetic-ios.txt"); };
        put(pick5 + "/synthetic-ios.txt");
        check(cr3::runSetup(g, s, "", out) && has(s + "ios/My Copy.app/synthetic-ios.txt") &&
                  text(s + "ios/.cr3.placed").find("My Copy.app\n") != std::string::npos,
              "an .app copied in under its own name listed");
        check(cr3::phoneAside(g, s) && has(s + "ios.cr3.old/My Copy.app/synthetic-ios.txt") && has(s + "ios.cr3.old/My CR3.app/x") && othersKept(),
              "a listed app aside, the other port's left");
        check(cr3::phoneDropOld(g, s) && !has(s + "ios.cr3.old") && !has(s + "android.cr3.old") && othersKept() && text(a + "other.apk") == "theirs",
              "dropped: CR3's alone");
    }
    // the records of files dropped in: this port's own (.cr3.unpacked); the untagged .unpacked - any port's - honoured
    // alone where CR3's copy of that kind is in place, never written
    {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen"); // (the progress window: none to be seen)
        const std::string s = (root / "records").u8string() + "/";
        // (another port listed an .ipa - CR3's, say - as not its game: no CR3 copy here, so it is looked at once more)
        put(s + "ios/other.ipa"), put(s + "ios/.unpacked", "other.ipa 1\n");
        check(!cr3::installDroppedIpa(g, s, true), "a .ipa that isn't CR3's not put in");
        check(text(s + "ios/.cr3.unpacked") == "other.ipa 1\n", "another port's record ignored with no copy in place: tried, listed in CR3's own");
        check(text(s + "ios/.unpacked") == "other.ipa 1\n", "the untagged record left as it was");
        cr3::installDroppedIpa(g, s, true);
        check(text(s + "ios/.cr3.unpacked") == "other.ipa 1\n", "tried once");
#ifdef CR_HAVE_LIBARCHIVE
        // (vita/: the untagged record never read - an archive dropped there is looked for alone where no copy is)
        static std::string logged;
        SDL_LogOutputFunction was = nullptr;
        void* wasData = nullptr;
        SDL_GetLogOutputFunction(&was, &wasData);
        SDL_SetLogOutputFunction([](void*, int, SDL_LogPriority, const char* m) { if (m) logged += std::string(m) + "\n"; }, nullptr);
        put(s + "vita/other.zip"), put(s + "vita/.unpacked", "other.zip 1\n");
        cr3::SetupResult dropped;
        cr3::installDroppedVita(g, s, dropped, true);
        SDL_SetLogOutputFunction(was, wasData);
        check(logged.find("archive other.zip") != std::string::npos && text(s + "vita/.unpacked") == "other.zip 1\n",
              "an archive another port listed in vita/ still tried");
        g.patchOk = [](const std::string& p) { return fs::exists(fs::u8path(p + "sys.evt")); };
        put(s + "translation/old.zip"), put(s + "translation/.unpacked", "old.zip 1\n");
        put(s + "translation/en.cr3.part/sys.evt"); // (a staged one: no translation in place)
        cr3::installDroppedPatch(g, s, true);
        check(text(s + "translation/.cr3.unpacked") == "old.zip 1\n", "no translation in place: an archive another build listed tried");
        fs::remove(fs::u8path(s + "translation/.cr3.unpacked"), ec);
        put(s + "translation/en/sys.evt"); // (CR3's translation in place)
        check(!cr3::installDroppedPatch(g, s, true) && !has(s + "translation/.cr3.unpacked"),
              "an earlier build's record honoured with CR3's translation in place: not unpacked again");
        put(s + "translation/new.zip");
        cr3::installDroppedPatch(g, s, true);
        check(text(s + "translation/.cr3.unpacked") == "new.zip 1\n" && text(s + "translation/.unpacked") == "old.zip 1\n",
              "one not listed tried, listed in CR3's own record alone");
        g.patchOk = {};
#endif
    }
#if !defined(_WIN32)
    // a game folder whose trilogy folder is a link (to an install shared some other way): the setup replaces the link alone -
    // nothing carried out of what it points to, the other games' parts there left where they are
    {
        const std::string lk = (root / "linked").u8string() + "/", sh = (root / "linked-trilogy").u8string() + "/";
        put(sh + "CR1/marker.txt"), put(sh + "CR1.self"), put(sh + "CR3/old.txt");
        fs::create_directories(fs::u8path(lk + "vita"), ec);
        fs::create_directory_symlink(fs::u8path(noSlashPath(sh)), fs::u8path(lk + "vita/PCSG00457"), ec);
        check(!ec && cr3::runSetup(g, lk, "", out) && has(lk + "vita/PCSG00457/CR3/synthetic-release.txt") &&
                  !fs::is_symlink(fs::u8path(lk + "vita/PCSG00457")),
              "a linked trilogy folder: the setup's copy in the link's place");
        check(has(sh + "CR1/marker.txt") && has(sh + "CR1.self") && has(sh + "CR3/old.txt") && !has(lk + "vita/PCSG00457/CR1") &&
                  !has(lk + "vita/PCSG00457.carried"),
              "a linked trilogy folder: nothing carried out of what it points to");
    }
    // an earlier build's vita.old that is a link (its vita/ was one): put back as one where vita/ isn't there, never over a
    // vita/ holding another's; dropped as a link. A link in vita.cr3.old the same
    {
        const std::string ll = (root / "legacy-link").u8string() + "/", lt = (root / "legacy-target").u8string() + "/";
        put(lt + "PCSG00457/CR3/x");
        fs::create_directories(fs::u8path(ll), ec);
        fs::create_directory_symlink(fs::u8path(noSlashPath(lt)), fs::u8path(ll + "vita.old"), ec);
        check(!ec && cr3::vitaRestore(g, ll) && fs::is_symlink(fs::u8path(ll + "vita")) && has(ll + "vita/PCSG00457/CR3/x") && !has(ll + "vita.old"),
              "an earlier build's vita.old link: back as vita/");
        fs::rename(fs::u8path(ll + "vita"), fs::u8path(ll + "vita.old"), ec);
        put(ll + "vita/PCSG00457/CR1/marker.txt"); // (another port's vita/ there now)
        check(!cr3::vitaRestore(g, ll) && fs::is_symlink(fs::u8path(ll + "vita.old")) && has(ll + "vita/PCSG00457/CR1/marker.txt"),
              "an earlier build's vita.old link: not put back over another's vita/, both kept");
        fs::remove_all(fs::u8path(ll + "vita/PCSG00457"), ec); // (the lock file alone left in vita/)
        check(cr3::vitaRestore(g, ll) && fs::is_symlink(fs::u8path(ll + "vita")) && !has(ll + "vita.old"),
              "an earlier build's vita.old link: back once vita/ holds nothing of another's");
        fs::rename(fs::u8path(ll + "vita"), fs::u8path(ll + "vita.old"), ec);
        check(cr3::vitaDropOld(g, ll) && !has(ll + "vita.old") && has(lt + "PCSG00457/CR3/x"), "an earlier build's vita.old link dropped: the link alone");
        fs::create_directory_symlink(fs::u8path(noSlashPath(lt)), fs::u8path(ll + "vita.cr3.old"), ec);
        put(ll + "vita/PCSG00457/CR2/marker.txt");
        check(!cr3::vitaRestore(g, ll) && fs::is_symlink(fs::u8path(ll + "vita.cr3.old")) && has(ll + "vita/PCSG00457/CR2/marker.txt"),
              "a link in vita.cr3.old: not put back over another's vita/, both kept");
        fs::remove_all(fs::u8path(ll + "vita/PCSG00457"), ec);
        check(cr3::vitaRestore(g, ll) && fs::is_symlink(fs::u8path(ll + "vita")) && !has(ll + "vita.cr3.old") && has(lt + "PCSG00457/CR3/x"),
              "a link in vita.cr3.old: back once vita/ holds nothing of another's");
    }
#endif
    // an Android pick where android/'s list of what the setup placed can't be written (a folder in its place): nothing put in
    {
        const std::string pl = (root / "list-unwritable").u8string() + "/";
        fs::create_directories(fs::u8path(pl + "android/.cr3.placed"), ec);
        put(pick6, "good-6");
        check(!cr3::runSetup(g, pl, "", out) && !has(pl + "android/base.apk") && text(pick6) == "good-6",
              "a list that can't be written: the pick not put in");
    }
    fs::remove_all(root, ec);
    std::printf("vita shared: %d problems\n", problems);
    return problems ? 1 : 0;
#endif
}

// (the message where no copy is found: the game folder's places, each said)
static std::string copyPlaces() {
    return "\n  ios/      " + std::string(tr("the iOS release's .ipa (unpacked when it is found), or its ChaosRings3_FINAL_ENG.app")) +
           "\n  android/  " + tr("the Android release's .apks (or its base.apk with the asset packs)") +
           "\n  vita/     " + tr("the Vita's PCSG00500 folder (or the Prequel Trilogy's PCSG00457), or a NoNpDrm dump - its folder, or packed as "
                                ".zip, .rar, .7z or .vpk (unpacked and decrypted when it is found)");
}

// --time, --run, --walk's seconds (tests, captures): a number, a day at most - their loops count up to them a frame at a time
static float flagSeconds(const char* flag, double seconds) {
    if (std::isfinite(seconds) && std::abs(seconds) <= 86400.0) return float(seconds);
    std::fprintf(stderr, "%s: %g seconds? (a day at most) - %s\n", flag, seconds, std::isfinite(seconds) ? "a day taken" : "0 taken");
    return std::isfinite(seconds) ? float(std::copysign(86400.0, seconds)) : 0.0f;
}

// --help: the player's flags (the r/decomps standards' "a flag for everything"); the developer's exist too, listed by
// name - docs/ and the source say what each does
static int printHelp() {
    std::printf(
        "CR3-U - Chaos Rings III, from your own copy.\n"
        "Usage: cr3view [flags]   (with none: the game - its first start asks for your copy)\n"
        "\n"
        "Your copy\n"
        "  --data <copy>, --game <copy>, --game=<copy>\n"
        "                     play this copy: the Android .apks / .xapk, the iPhone / iPad .ipa or its .app, a Vita folder or\n"
        "                     archive - else the game folder's (beside the program), or the one the first start set up\n"
        "  --prepare [--game=<copy>]\n"
        "                     set the copy up without a window (for launchers), printing 'progress <0..1> <text>' lines.\n"
        "                     Exit codes: 0 set up (or already), 1 the setup failed, 2 bad arguments, 3 cancelled\n"
        "  --patch <folder>   a fan translation over the Vita release (else translation/ in the game folder)\n"
        "  --language ja|en|fan-en|fan-es\n"
        "                     the game text's language\n"
        "\n"
        "HD textures\n"
        "  --convert-vita3k [<pack folder or archive>]\n"
        "                     convert a Vita3K texture pack - its .dds files, or the .zip / .7z / .rar it came in - (else\n"
        "                     the one in textures/vita3k/ in the game folder) into\n"
        "                     textures/hd/ without a window, as a start does by itself, printing 'progress <0..1> <text>'\n"
        "                     lines. Exit codes: 0 converted (or already), 1 the conversion failed, 2 bad arguments (no\n"
        "                     pack there), 3 cancelled\n"
        "\n"
        "Where saves, settings.ini and the log go (portable by default)\n"
        "  (default)          user/ beside the program; the per-user folder where that can't be written (an AppImage,\n"
        "                     a macOS .app, a system install). A first portable start copies the per-user install's saves\n"
        "                     and settings there - the originals stay. Under RecompLauncher: its data folder\n"
        "  --portable         user/ beside the program, even in an AppImage or a .app\n"
        "  --per-user         the system's per-user folder (~/.local/share/DuIslingr/CR3-U, %%APPDATA%%\\DuIslingr\\CR3-U ...)\n"
        "  --user-dir <folder>\n"
        "                     that folder\n"
        "\n"
        "Window and graphics (each for this run; Options > Graphics keeps them)\n"
        "  --fullscreen, --borderless, --windowed\n"
        "  --width <px>, --height <px>, --size <w>x<h>\n"
        "                     the window's size\n"
        "  --resolution <w>x<h>  the frames' size (1280x720 ... 3840x2160)\n"
        "  --fps <n>          frames a second at most (0: as the display takes)\n"
        "  --renderer vulkan|opengl\n"
        "  --upscaler off|fsr3|fsr4|metalfx   --quality native|quality|balanced|performance|ultra   --sharpness <0..1>\n"
        "  --hd-textures, --no-hd-textures, --hd-models, --smooth-models 0|2|3, --original-art\n"
        "  --set <key>=<value>\n"
        "                     any settings.ini setting for this run (vsync=0, msaa=4, anisotropy=16, sharp_textures=1,\n"
        "                     clean_text_outline=0, pad_swap=1, field_speed=3 ...); may be given more than once\n"
        "\n"
        "Play\n"
        "  --field-speed <1..5>, --battle-speed <1..5>\n"
        "                     the field and the battles that many times as fast\n"
        "  --cheats <list>    Options' Cheats for this run, comma-separated (hp, mp, onehit, exp<N>, firststrike,\n"
        "                     nobattles, money, full, gauge, coop, drops, cheer)\n"
        "  --mute             no sound\n"
        "  --help, -h         this list\n"
        "\n"
        "Developer flags (tests, captures, exports, viewers): --area, --event, --field, --battle, --model, --capture, --time,\n"
        "--run, --input, --export-textures, --export-models, --selftest-* and others - docs/DEVELOPMENT.md\n"
        "and docs/ describe them; none is needed to play.\n");
    return 0;
}

// --prepare [--game=<your copy>]: a launcher's setup step (RecompLauncher's Easy Setup), without a window - the first
// start's setup, answered from the command line as a test's CRU_SETUP_ANSWERS answers it: the copy put in the game folder
// (RECOMPLAUNCHER_DATA's under the launcher) as the setup's window would, with `progress <0..1> <text>` lines on stdout.
// A game folder set up already - by the same copy, or with none given -: done at once. One run at a time (a lock file
// the system holds, let go however the run ends); what a run cut short left half-copied (<name>.cr3.part, an archive's
// .cr3.unpack/ - this port's alone: cr3::sweepLeftovers) cleared first. Another copy: checked first, the one set up before kept aside until the new one reads,
// put back where it doesn't. 0: set up; 1: not, the reason the last line
static int prepareGame(int argc, char** argv) {
    namespace fs = std::filesystem;
    // (a launcher's cancel - SIGINT, SIGTERM -: exit code 3 at once; what the run left half-copied, and the copy before it
    // kept aside, the next run clears and puts back)
    for (const int sig : {SIGINT, SIGTERM}) std::signal(sig, [](int) { std::_Exit(3); });
    std::string game;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if ((a == "--game" || a == "--data") && i + 1 < argc) game = argv[++i];
        else if (a.compare(0, 7, "--game=") == 0) game = a.substr(7);
    }
    static std::string told; // (what the setup said last: the reason, where it fails)
    SDL_SetLogOutputFunction(
        [](void*, int, SDL_LogPriority, const char* m) {
            if (!m) return;
            const std::string s = m;
            if (s.compare(0, 13, "setup tells: ") == 0) told = s.substr(13);
            if (s.compare(0, 7, "setup: ") == 0) std::printf("progress 0.5 %s\n", m + 7); // (a step's own label: its progress window's)
            else std::printf("%s\n", m);
            std::fflush(stdout);
        },
        nullptr);
    const auto progress = [](double f, const std::string& text) { std::printf("progress %.2f %s\n", f, text.c_str()), std::fflush(stdout); };
    const auto failWith = [](const std::string& why) { return std::printf("%s\n", why.c_str()), std::fflush(stdout), 1; };
    const std::vector<std::string> places = dataPlaces();
    if (places.empty()) return failWith("No game folder.");
    const std::string folder = places.front();
    startUiText(places);
    std::error_code ec;
    fs::create_directories(fs::u8path(folder), ec);
    // (one run at a time: held by the system while this runs - deleted with it on Windows -, let go however it ends)
    const cr3::FileLock lock(folder + "cr3-prepare.lock", true);
    if (!lock.held) return failWith("Another setup of the game is running, or its folder can't be written: " + folder);
    const cr3::SetupGame setup = cr3SetupGame();
    // (what a run cut short left - half-copied <name>.cr3.part folders and files, an archive's .cr3.unpack/, the picks'
    // .cr3.picked/, a copy set aside -: this port's alone, the game folder can be the other ports' too - viewer/setup.hpp's
    // names. The trilogy's shared vita/ under the four ports' lock, left while another port's setup holds it)
    // (not put back - a lone PCSG00457.old, or a part carried into the .part -: stopped here, before the copy set up
    // before is put back beside them - the next run tries again)
    if (!cr3::sweepLeftovers(setup, folder))
        return failWith("What a setup cut short left in " + folder + "vita/ (PCSG00457.old, PCSG00457.part) can't be put back: is a game running?");
    // (the copy this set up from, written once it's in place: a later run from the same copy - every new release's - has nothing to do)
    const std::string marker = folder + cr3::kPreparedRecord;
    // (a run from another copy: the one set up before kept aside - this game's copy in ios/ and android/ (what their
    // .cr3.placed lists, and its names) in ios.cr3.old, android.cr3.old, this game's part of vita/ in vita.cr3.old, then the marker as cr3-prepared.txt.old - while the new one is
    // set up; put back where it doesn't read. The folders can be shared - the other ports' copies in ios/, android/ and the
    // Prequel Trilogy's PCSG00457/, the game folder one: an AppImage's, /Applications -, so theirs are never moved aside or
    // removed: cr3::phoneAside, cr3::vitaAside and the rest)
    const fs::path markerOld = fs::u8path(marker + ".old");
    // (false: vita.cr3.old/ not all back - kept, with what is left in it, for the next run's putBack: the marker is back, so it
    // does that first. A marker that can't be put back: nothing put back - the copy aside kept whole, as the marker still says
    // it is: put back, the next run would take it for the new setup's and clear it)
    const auto putBack = [&](bool clear) { // (clear: what the new setup put of this game's in ios/, android/ and vita/ taken out first)
        if (clear) {
            cr3::phoneClear(setup, folder);
            cr3::vitaClear(setup, folder);
        }
        if (fs::exists(markerOld, ec)) {
            fs::rename(markerOld, fs::u8path(marker), ec);
            if (ec || fs::exists(markerOld, ec)) return SDL_Log("%s: not put back as %s - the copy aside kept", markerOld.u8string().c_str(), marker.c_str()), false;
        }
        const bool phone = cr3::phoneRestore(setup, folder);
        return cr3::vitaRestore(setup, folder) && phone;
    };
    const std::string notBack = "The copy set up before can't all be put back in " + folder + " (is a game running?) - what is left of it is "
                                "kept in vita.cr3.old/, ios.cr3.old/ or android.cr3.old/, put back by the next run.";
    // (the copy before gone, the new one in place: its .old folders, then its marker last - only once every folder is
    // gone, so a run that can't remove one - a file the system holds - leaves the marker and its .old both, and the next
    // run removes them again rather than put a half-removed copy back)
    // (false: some of it left - the marker's .old with it -, so no other copy is set aside beside it: a put-back would bring
    // both back)
    const auto dropOld = [&] {
        const bool phone = cr3::phoneDropOld(setup, folder);
        if (cr3::vitaDropOld(setup, folder) && phone) fs::remove(markerOld, ec);
        return !fs::exists(markerOld, ec);
    };
    const std::string notGone = "The copy set up before can't all be removed from " + folder + " (is a game running?) - what is left of it "
                                "is in vita.cr3.old/, ios.cr3.old/ or android.cr3.old/, removed by the next run.";
    // (a run cut short there: the new copy marked set up - the marker and its .old both -, the .old folders go; else the
    // copy before is put back, as a failed setup puts it, so a run killed while it sets up never loses the copy that
    // played. The marker is moved aside last and put back first: cr3-prepared.txt.old alone, the folders are all aside)
    bool stale = false; // (the copy before the one set up still partly there: no other copy set up beside it this run)
    if (fs::exists(fs::u8path(marker), ec) && fs::exists(markerOld, ec)) stale = !dropOld();
    else if (!putBack(fs::exists(markerOld, ec))) return failWith(notBack);
    std::string madeFrom;
    const bool marked = [&] {
        size_t n = 0;
        char* t = static_cast<char*>(SDL_LoadFile(marker.c_str(), &n));
        if (t) madeFrom.assign(t, n), SDL_free(t);
        return t != nullptr;
    }();
    const auto inPlace = [&] { // (a copy in the game folder that reads - a repacked .apks' asset packs unpacked by it, once)
        const std::string d = cr3::resolveArchive(cr3::defaultArchive(places));
        if (d.empty()) return false;
        cr3::MvglArchive db;
        db.setUnpackProgress([&](const std::string& item, double f) { progress(0.9 + 0.1 * f, "Unpacking " + item); });
        return db.open(d);
    };
    if ((game.empty() || (marked && game == madeFrom)) && inPlace()) return progress(1, "Already set up"), 0;
    if (game.empty())
        return failWith("No copy of the game is set up yet: choose yours - the Android .apks, the iPhone / iPad .ipa, or a Vita dump."), 2;
    // the setup's answers: the button for the copy's kind, the copy, no fan translation asked for, then Quit
    if (game.find_first_of(";|") != std::string::npos)
        return failWith("wrong-input game The setup can't take a path with ; or | in it: rename the file or its folder."), 2;
    const fs::path p = fs::u8path(game);
    std::string ext = p.extension().u8string();
    for (char& c : ext) c = char(std::tolower((unsigned char)c));
#ifdef CR_HAVE_LIBARCHIVE
    const bool archives = true; // (the setup asks a Vita copy's way - a folder or an archive - only with these)
#else
    const bool archives = false;
#endif
    std::string answers;
    if (fs::is_directory(p, ec)) {
        // (iOS: the .app itself to the setup - it looks for the .app up from the pick -: the folder, or the first in it or its Payload/)
        std::string app = ext == ".app" ? game : std::string();
        for (const fs::path& in : {p, p / "Payload"})
            for (const fs::directory_entry& e : fs::directory_iterator(in, ec))
                if (app.empty() && e.is_directory(ec) && e.path().extension() == ".app") app = e.path().u8string();
        answers = !app.empty() ? "1;" + app : std::string("3;") + (archives ? "1;" : "") + game;
    } else if (ext == ".ipa") answers = "1;" + game;
    else if (ext == ".apks" || ext == ".xapk" || ext == ".apk") answers = "2;" + game;
    else if (archives && (ext == ".vpk" || ext == ".zip" || ext == ".rar" || ext == ".7z")) answers = "3;2;" + game;
    else return failWith("wrong-input game Choose the Android .apks (or .xapk), the iPhone / iPad .ipa, or a Vita dump: its folder, or a .vpk, .zip, .rar or .7z."), 2;
    answers += ";0;0";
    // (another copy: the one set up before aside - the first of vita/, android/, ios/ is the game -, the player's own untouched)
    if (marked) {
        if (stale) return failWith(notGone);
        bool aside = cr3::phoneAside(setup, folder); // (this game's copy in ios/ and android/ alone)
        if (aside) aside = cr3::vitaAside(setup, folder); // (this game's part of vita/ alone)
        if (aside) fs::rename(fs::u8path(marker), markerOld, ec), aside = !ec;
        if (!aside) return putBack(false), failWith("The copy set up before can't be moved aside in " + folder + ": is the game running?");
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "CRU_SETUP_ANSWERS", answers.c_str(), true);
    progress(0.05, "Setting up " + p.filename().u8string());
    cr3::SetupResult got;
    // (the copy given set up - not another the game folder or the profile folder holds, which inPlace() would find too)
    const bool setUp = cr3::runSetup(setup, folder, profileFolder(), got);
    // (as a start does: a dump put in place decrypted, an .ipa unpacked - this run holds its own folder's lock already, the
    // others' are taken as a start takes them)
    const auto placeLock = [&](const std::string& place, const char* kind) { return place == folder ? nullptr : droppedLock(place, kind); };
    for (const std::string& place : places) {
        cr3::SetupResult dropped;
        if (auto l = placeLock(place, "vita"); (l || place == folder) && cr3::installDroppedVita(setup, place, dropped, true)) break;
    }
    for (const std::string& place : places)
        if (auto l = placeLock(place, "ios"); (l || place == folder) && cr3::installDroppedIpa(setup, place, true)) break;
    if (!setUp || !inPlace()) {
        const bool back = !marked || putBack(true); // (the copy set up before back as it was)
        const std::string why = told.empty() ? "Your copy couldn't be set up: the log above says why." : told;
        return failWith(back ? why : why + " " + notBack); // (one line: the launcher shows the last)
    }
    std::string error;
    if (!crstorage::replaceFile(marker, game, &error)) { // (the marker is the setup's commit: without it the next run would put the copy before back)
        SDL_Log("%s: %s", marker.c_str(), error.c_str());
        if (marked)
            return failWith(putBack(true) ? "The setup can't be recorded in " + folder + " (" + error + "): the copy set up before is back."
                                          : "The setup can't be recorded in " + folder + " (" + error + "). " + notBack);
        return progress(1, "Set up"), 0; // (none before it: the copy reads, and the next run sets it up again)
    }
    if (!dropOld()) failWith(notGone); // (the copy before: gone now - else told, the new one set up all the same)
    return progress(1, "Set up"), 0;
}

// The copy's pictures, as --export-textures exports them and a Vita3K pack is matched against (assets/vita3k_pack.hpp)
static std::vector<std::string> textureNames(const cr3::Database& db) { return cr3::vita3k::gameTextureNames(db); }

// A Vita3K texture pack (assets/vita3k_pack.hpp) into the HD textures' folder: once a pack and copy, before the title -
// or --convert-vita3k's. The copy's pictures read from its archive (one read at a time, decoded on the workers).
// `window`: a progress window the player can cancel; else `progress <0..1> <text>` lines, `stop` (a signal) cancelling
static cr3::vita3k::Outcome convertVita3kPack(const cr3::Database& db, const std::string& packDir, const std::string& outDir, bool window,
                                              const volatile std::sig_atomic_t* stop, cr3::vita3k::Summary& summary) {
    namespace vk = cr3::vita3k;
    const vk::Originals originals = vk::gamePictures(db);
    std::function<bool(const std::string&, double)> shown;
    if (window) shown = cr3::cancellableProgressWindow(cr3SetupGame());
    int lastLine = -1; // (a line a stage and a percent: not one a tick)
    const auto progress = [&](const vk::Progress& p) {
        const std::string done = std::to_string(p.done), total = std::to_string(p.total);
        std::string label;
        switch (p.stage) {
        case vk::Stage::Originals: label = trf("Vita3K texture pack: reading the game's pictures ({0} of {1})", {done, total}); break;
        case vk::Stage::Matching: label = trf("Vita3K texture pack: matching its pictures ({0} of {1})", {done, total}); break;
        case vk::Stage::Settling: label = trf("Vita3K texture pack: telling look-alikes apart ({0} of {1})", {done, total}); break;
        case vk::Stage::Writing: label = trf("Vita3K texture pack: writing HD textures ({0} of {1})", {done, total}); break;
        }
        if (window) return shown(label, p.fraction);
        const int at = int(p.stage) * 1000 + int(p.fraction * 100);
        if (at != lastLine) lastLine = at, std::printf("progress %.2f %s\n", p.fraction, label.c_str()), std::fflush(stdout);
        return !(stop && *stop);
    };
    vk::Options options;
    if (const char* log = SDL_getenv("CR3_VITA3K_MATCHES")) options.matchesLog = log; // (developers: the comparisons, as the tool's _matches.jsonl)
    if (const char* t = SDL_getenv("CR3_VITA3K_THREADS")) options.threads = std::atoi(t);
    options.openArchive = cr3::vita3k::packArchiveOpener(); // (the pack as downloaded: a .zip, .7z or .rar)
    return vk::convert(packDir, outDir, originals, options, progress, summary);
}

static volatile std::sig_atomic_t vita3kStop = 0; // (--convert-vita3k's SIGINT / SIGTERM: cancelled, as the window's button)

int main(int argc, char** argv) {
    // (before anything reads the profile folder: --user-dir / --portable / --per-user; --help)
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") return printHelp();
        if (a == "--portable") userModeArg = 1;
        else if (a == "--per-user") userModeArg = 2;
        else if (a == "--user-dir" && i + 1 < argc) userDirArg = argv[++i];
        else if (a.compare(0, 11, "--user-dir=") == 0) userDirArg = a.substr(11);
    }
    if (argc>1 && std::strcmp(argv[1],"--selftest-vista-pause")==0) return vistaPauseSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-quake") == 0) return quakeSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-vs-score") == 0) return vsScoreSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-fullscreen-key") == 0) return fullscreenKeySelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-set") == 0) return setOverrideSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-quit") == 0) return quitSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-vita-shared") == 0) return vitaSharedSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-vita3k-pick") == 0) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        return SDL_Init(0) ? cr3::vita3kPickSelfTest() : 1;
    }
    if (argc>1 && std::strcmp(argv[1],"--selftest-save-slots")==0) return saveSlotSafetySelfTest();
    if (argc>1 && std::strcmp(argv[1],"--selftest-new-session")==0) return newSessionSelfTest();
    if (argc>1 && std::strcmp(argv[1],"--selftest-field-restore")==0) return fieldRestoreSelfTest();
    if (argc>1 && std::strcmp(argv[1],"--selftest-session-ui")==0) return sessionUiViewerSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-scene-audio") == 0) return sceneAudioViewerSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-lifecycle-clock") == 0) return lifecycleClockViewerSelfTest();
    if (argc > 1 && std::strcmp(argv[1], "--selftest-input-cancel") == 0) return inputCancelViewerSelfTest();
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--prepare") == 0) return prepareGame(argc, argv); // (a launcher's setup step: no window)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    std::string data, model, capture, animName, renderer = "vulkan", lights = "d0101c", fieldName, at = "defaultPos", binary;
    // --patch: a fan translation over the release (Database::addOverlay; once for each); --language ja | en | fan-en | fan-es
    std::vector<std::string> patches; // (--patch, each; else translation/'s)
    std::string languageArg;
    std::string bgmArg, seArg, voiceArg; // --bgm m01, --se bt_001, --voice <name>: played at the start
    float walkX = 0, walkY = 0, walkSeconds = 0; // --walk: the field's character runs first (captures)
    bool tapAfter = false, mute = false, forceAudio = false;
    int originalArtArg = -1;
    std::string originalArtSource;
    int hdArg = -1;        // --hd-textures / --no-hd-textures (-1: the settings')
    int speedArg[2] = {0, 0}; // --field-speed / --battle-speed n (0: the settings')
    int smoothArg = -1;       // --smooth-models 0 | 2 | 3 (-1: the settings')
    bool hdModelsArg = false; // --hd-models (on whatever the settings say)
    std::string exportDir; // --export-textures [dir]: every image as <hash>.png (upright), for tools/hd_textures.py (textures/export/ in the game folder without one)
    bool exportTextures = false;
    bool exportModels = false; // --export-models [dir]: every figure as <figure>.glb (models/export/ in the game folder without one)
    bool convertVita3k = false; // --convert-vita3k [pack]: a Vita3K texture pack into the HD textures, no window (textures/vita3k/ without one)
    std::string vita3kPackArg;
    std::string exportModelsDir;
    bool exportAnimations = true; // --no-animations: --export-models without them (they are for previewing; a character's run to hundreds of MB)
    std::string eventName, vista = "null", fontPath, playFrom, callEntry = "evt000";
    std::string areaName, areaPlayerArg; // --area <area> [--player <model>]: CR3's field
    std::string chapterJumpArg;
    int creditsArg = -1;
    int fightMode = 0;
    std::string inputArg; // (--input: the commands chosen, as tokens)
    std::vector<int> flagsArg;
    std::vector<std::pair<int, int>> genesArg; // (--gene id[:level]: a gene held to begin with - tests)
    int goldArg = -1, coinsArg = -1, vipDaysArg = -1; // (--vip-days n: the VIP days left - tests)
    int teamLevelArg = 0;
    std::vector<std::string> presentsArg; // (--present item:count | g<gene>:level: in the presents box - tests)
    bool continueSave = false;
    std::string gameSavePath;
    bool titleScreen = false; // (--title: the game's title screen first)
    std::vector<std::pair<int, int>> itemArg;
    std::vector<int> cr3PartyArg;
    std::vector<std::pair<int, int>> cr3ItemArgs; // (--cr3-item id:count - an item's full id -, tests)
    std::vector<std::array<int, 4>> cr3GeneArgs; // (--cr3-gene ch:gene[:exp[:skill]]: worn - its slots learnt, a skill added in slot 7 -, tests)
    std::vector<std::array<int, 3>> sheetArg; // (--cr3-sheet sheet:entry[:new] - entry -1 its prize)
    std::vector<std::tuple<int, int, int>> equipArg;
    int chargeArg = -1, difficultyArg = -1, membersArg[2] = {-2, -2}, ozArg = -1, gaugeArg = 0, foeEffectArg = 0;
    std::string cheatsArg; // --cheats hp,mp,onehit,...: Options' Cheats on for one run
    std::vector<std::string> workArgs;
    std::vector<std::pair<int, int>> stateArg;
    std::vector<std::pair<int, int>> sopiaArg;
    bool skipBattlesOpt = false;
    uint32_t fightSeed = 1;
    int battleLevelArg = 0;
    int battleId = 0, battleParty[2] = {1, 2}; // (--battle: Darwin and Orlando unless --party)
    int battleFieldArg = 44; // (CR3's --battle-field: battle_field.mbe's; d1251b, the first battle's, unless given)
    float page = 3.0f;
    int width = 0, height = 0;    // the window (--size; else the resolution's, fitted to the display)
    std::vector<std::string> setArgs; // --set key=value (settings.ini's, for this run), the window flags' among them
    int resW = 0, resH = 0;       // --resolution: the output frames (else the window's)
    std::string upscaler = "off", quality = "quality";
    float sharpness = 0.3f;
    float runSeconds = 0; // --run: a capture plays this long first, 60 frames a second
    std::string movieArg; // --movie cNN: that movie played at once (as Cr3System.PlayMovie)
    int fps = 60;         // --fps: the frame rate the window aims at (0: as fast as the display shows them)
    float yaw = 30, pitch = 15, startTime = 0;
    // no arguments (a double-click, Android's launcher): the game, from its title screen
    if (argc <= 1) titleScreen = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* next = i + 1 < argc ? argv[i + 1] : nullptr;
        if ((a == "--data" || a == "--game") && next) data = next, ++i;
        else if (a.compare(0, 7, "--game=") == 0) data = a.substr(7); // (a launcher's: the flag and the copy one argument)
        else if (a == "--patch" && next) patches.push_back(next), ++i;
        else if (a == "--bgm" && next) bgmArg = next, ++i;
        else if (a == "--se" && next) seArg = next, ++i;
        else if (a == "--voice" && next) voiceArg = next, ++i;
        else if (a == "--language" && next) languageArg = next, ++i;
        else if (a == "--model" && next) model = next, ++i;
        else if (a == "--capture" && next) capture = next, ++i;
        else if (a == "--anim" && next) animName = next, ++i;
        else if (a == "--time" && next) startTime = flagSeconds("--time", std::atof(next)), ++i;
        else if (a == "--size" && next) std::sscanf(next, "%dx%d", &width, &height), ++i;
        else if (a == "--width" && next) width = std::max(std::atoi(next), 0), ++i;
        else if (a == "--height" && next) height = std::max(std::atoi(next), 0), ++i;
        else if (a == "--set" && next) setArgs.push_back(next), ++i;
        else if (a.compare(0, 6, "--set=") == 0) setArgs.push_back(a.substr(6));
        else if (a == "--windowed") setArgs.push_back("display=0");
        else if (a == "--fullscreen") setArgs.push_back("display=1"), setArgs.push_back("fullscreen_kind=1");
        else if (a == "--borderless") setArgs.push_back("display=2"), setArgs.push_back("fullscreen_kind=2");
        else if ((a == "--user-dir") && next) ++i; // (main's first look took it)
        else if (a == "--yaw" && next) yaw = float(std::atof(next)), ++i;
        else if (a == "--pitch" && next) pitch = float(std::atof(next)), ++i;
        else if (a == "--renderer" && next) renderer = next, ++i;
        else if (a == "--lights" && next) lights = next, ++i;
        else if (a == "--field" && next) fieldName = next, ++i;
        else if (a == "--at" && next) at = next, ++i;
        else if (a == "--binary" && next) binary = next, ++i;
        else if (a == "--walk" && next) {
            std::sscanf(next, "%f,%f,%f", &walkX, &walkY, &walkSeconds), ++i;
            if (!std::isfinite(walkX) || !std::isfinite(walkY)) walkX = walkY = 0;
            walkSeconds = flagSeconds("--walk", walkSeconds);
        }
        else if (a == "--event" && next) eventName = next, ++i;
        else if (a == "--area" && next) areaName = next, ++i;
        else if (a == "--chapter-jump" && next) chapterJumpArg = next, ++i; // (the game's own chapter_jump_<x_y> on a new game, then saved: tests)
        else if (a == "--player" && next) areaPlayerArg = next, ++i;
        else if (a == "--battle" && next) battleId = std::atoi(next), ++i;
        else if (a == "--battle-field" && next) battleFieldArg = std::atoi(next), ++i;
        else if (a == "--battle-level" && next) battleLevelArg = std::atoi(next), ++i; // (the monsters' level - Battle.Set's third: tests)
        else if (a == "--skip-battles") skipBattlesOpt = true;
        else if (a == "--fight" && next) fightMode = !std::strcmp(next, "pair") ? 2 : !std::strcmp(next, "manual") ? 3 : 1, ++i;
        else if (a == "--input" && next) inputArg = next, ++i;
        else if (a == "--flag" && next) flagsArg.push_back(std::atoi(next)), ++i; // (a story flag set to begin with: tests)
        else if (a == "--gene" && next) { // (a gene held to begin with, at its level: tests)
            const char* colon = std::strchr(next, ':');
            genesArg.push_back({std::atoi(next), colon ? std::atoi(colon + 1) : 1}), ++i;
        } else if (a == "--team-level" && next)
            teamLevelArg = std::atoi(next), ++i;
        else if (a == "--present" && next)
            presentsArg.push_back(next), ++i;
        else if (a == "--gold" && next)
            goldArg = std::atoi(next), ++i;
        else if (a == "--vip-days" && next)
            vipDaysArg = std::atoi(next), ++i;
        else if (a == "--coins" && next)
            coinsArg = std::atoi(next), ++i;
        else if (a == "--sopia" && next) { // (a sopia's level: id:level, tests)
            int id = 0, level = 0;
            if (std::sscanf(next, "%d:%d", &id, &level) == 2) sopiaArg.push_back({id, level});
            ++i;
        }
        else if (a == "--seed" && next) fightSeed = uint32_t(std::atoi(next)), ++i;
        else if (a == "--state" && next) { // (a state a fighter has to begin with: fighter:state, tests)
            int f = 0, id = 0;
            if (std::sscanf(next, "%d:%d", &f, &id) == 2) stateArg.push_back({f, id});
            ++i;
        }
        else if (a == "--charge" && next) chargeArg = std::atoi(next), ++i; // (the charge gauge to begin with: tests)
        else if (a == "--gauge" && next) gaugeArg = std::atoi(next), ++i; // (the break gauge to begin with, -4..4: tests)
        else if (a == "--foe-effect" && next) foeEffectArg = std::atoi(next), ++i; // (a status effect every monster holds for good: tests)
        else if (a == "--cheats" && next) cheatsArg = next, ++i;
        else if (a == "--difficulty" && next) difficultyArg = std::atoi(next), ++i; // (the world select's level - 1: tests)
        else if (a == "--oz" && next) ozArg = std::atoi(next), ++i; // (the Oz to begin with: tests)
        else if (a == "--work" && next) workArgs.push_back(next), ++i; // (n:v - Cr3UtilGlobalWork n to begin with: tests)
        else if (a == "--members" && next) std::sscanf(next, "%d,%d", &membersArg[0], &membersArg[1]), ++i; // (the field's two, from 0: tests)
        else if (a == "--item" && next) { // (an item's count to begin with: id:count, tests)
            int id = 0, n = 0;
            if (std::sscanf(next, "%d:%d", &id, &n) == 2) itemArg.push_back({id, n});
            ++i;
        }
        else if (a == "--equip" && next) { // (a character's equipment slot: character:slot:id - 3..7 its sopia; tests)
            int c = 0, slot = 0, item = 0;
            if (std::sscanf(next, "%d:%d:%d", &c, &slot, &item) == 3) equipArg.push_back({c, slot, item});
            ++i;
        }
        else if (a == "--party" && next) std::sscanf(next, "%d,%d", &battleParty[0], &battleParty[1]), ++i;
        else if (a == "--cr3-sheet" && next) { // (an item sheet's entry won - sheet:entry, :1 new too; tests)
            int sh = 0, e = 0, fresh = 0;
            if (std::sscanf(next, "%d:%d:%d", &sh, &e, &fresh) >= 2) sheetArg.push_back({sh, e, fresh});
            ++i;
        }
        else if (a == "--cr3-party" && next) { // (CR3's party: up to five char_para ids, tests)
            int p[5] = {};
            std::sscanf(next, "%d,%d,%d,%d,%d", &p[0], &p[1], &p[2], &p[3], &p[4]);
            cr3PartyArg.assign(std::begin(p), std::end(p));
            ++i;
        }
        else if (a == "--cr3-item" && next) {
            int id = 0, n = 1;
            std::sscanf(next, "%d:%d", &id, &n);
            cr3ItemArgs.push_back({id, n});
            ++i;
        }
        else if (a == "--cr3-gene" && next) {
            std::array<int, 4> g{0, 0, 0, 0};
            std::sscanf(next, "%d:%d:%d:%d", &g[0], &g[1], &g[2], &g[3]);
            cr3GeneArgs.push_back(g);
            ++i;
        }
        else if (a == "--vista" && next) vista = next, ++i;
        else if (a == "--page" && next) page = float(std::atof(next)), ++i;
        else if (a == "--font" && next) fontPath = next, ++i;
        else if (a == "--tap") tapAfter = true;
        else if (a == "--mute") mute = true;
        else if (a == "--original-art") originalArtArg = 1;
        else if (a == "--release-art") originalArtArg = 0;
        else if (a == "--original-art-source" && next) originalArtSource = next, ++i;
        else if (a == "--hd-textures") hdArg = 1;
        else if (a == "--no-hd-textures") hdArg = 0;
        else if (a == "--field-speed" && next) speedArg[0] = std::clamp(std::atoi(next), 1, 5), ++i;
        else if (a == "--smooth-models" && next) smoothArg = std::atoi(next) == 2 || std::atoi(next) == 3 ? std::atoi(next) : 0, ++i;
        else if (a == "--hd-models") hdModelsArg = true;
        else if (a == "--battle-speed" && next) speedArg[1] = std::clamp(std::atoi(next), 1, 5), ++i;
        else if (a == "--export-textures") {
            exportTextures = true;
            if (next && next[0] != '-') exportDir = next, ++i;
        }
        else if (a == "--convert-vita3k") {
            convertVita3k = true;
            if (next && next[0] != '-') vita3kPackArg = next, ++i;
        }
        else if (a == "--export-models") {
            exportModels = true;
            if (next && next[0] != '-') exportModelsDir = next, ++i;
        }
        else if (a == "--no-animations") exportAnimations = false;
        else if (a == "--audio") forceAudio = true; // (the device even under --capture: tests, SDL_AUDIO_DRIVER=dummy)
        else if (a == "--call" && next) callEntry = argv[++i]; // (--play: the map's event function, not its evt000)
        else if (a == "--credits" && next) creditsArg = std::atoi(argv[++i]); // (the staff roll n at once: --play's, for tests)
        else if (a == "--play") playFrom = next && next[0] != '-' ? (++i, next) : "d1020";
        else if (a == "--continue") continueSave = true; // (--play from the save the field's Save wrote)
        else if (a == "--game-save" && next) gameSavePath = next, ++i; // (--play from the game's own game.dat / cont.dat)
        else if (a == "--title") titleScreen = true;
        else if (a == "--resolution" && next) std::sscanf(next, "%dx%d", &resW, &resH), ++i;
        else if (a == "--upscaler" && next) upscaler = next, ++i;
        else if (a == "--quality" && next) quality = next, ++i;
        else if (a == "--fps" && next) fps = std::clamp(std::atoi(next), 0, 1000), ++i;
        else if (a == "--run" && next) runSeconds = flagSeconds("--run", std::atof(next)), ++i;
        else if (a == "--movie" && next) movieArg = next, ++i;
        else if (a == "--sharpness" && next) sharpness = std::clamp(float(std::atof(next)), 0.0f, 1.0f), ++i;
    }
#if !defined(SDL_PLATFORM_ANDROID)
    // the log, also into cr3view.log in the profile folder (the last start's kept as cr3view.prev.log): the Windows
    // build has no console, so a report can come with it. Not for captures, exports or a test's virtual controller.
    // iOS's in the app's Documents - its game folder, seen in the Files app and over USB -: no console there either
    if (capture.empty() && !exportTextures && !exportModels && !convertVita3k && !std::getenv("CR3_PAD_SCRIPT")) {
        static std::FILE* logFile = nullptr;
#ifdef SDL_PLATFORM_IOS
        const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
        const std::string dir = docs ? std::string(docs) + (*docs && docs[std::strlen(docs) - 1] == '/' ? "" : "/") : Viewer::savePath("");
        const std::string path = dir + "cr3view.log", prev = dir + "cr3view.prev.log";
#else
        const std::string path = Viewer::savePath("cr3view.log"), prev = Viewer::savePath("cr3view.prev.log");
#endif
        std::remove(prev.c_str());
        std::rename(path.c_str(), prev.c_str());
        if ((logFile = std::fopen(path.c_str(), "w"))) {
            static SDL_LogOutputFunction toConsole = nullptr;
            static void* toConsoleData = nullptr;
            SDL_GetLogOutputFunction(&toConsole, &toConsoleData);
            SDL_SetLogOutputFunction(
                [](void*, int category, SDL_LogPriority priority, const char* message) {
                    if (logFile && message) std::fprintf(logFile, "%s\n", message), std::fflush(logFile);
                    if (toConsole) toConsole(toConsoleData, category, priority, message);
                },
                nullptr);
            SDL_Log("CR3-U, logged to %s", path.c_str());
        }
    }
#endif
    // an import of Vita saves the app was stopped in (Options' Import, Android's picker): finished from its stage before
    // any save is read - or, if it can't be, left as it is (its backup holds the previous saves). One left half done -
    // some of its saves in place, the others the previous ones - is told to the player too (below, once the setup's
    // window can show it)
    const vitaimport::Resumed resumed = vitaimport::resume(std::filesystem::path(Viewer::savePath()).parent_path().u8string());
    switch (resumed.outcome) {
    case vitaimport::Resumed::Finished: SDL_Log("vita import: an interrupted import finished: %s", resumed.detail.c_str()); break;
    case vitaimport::Resumed::Partial:
        SDL_Log("vita import: an interrupted import can't be finished now, %zu of its files in place; its marker, stage and backup "
                "kept: %s", resumed.placed, resumed.detail.c_str());
        break;
    case vitaimport::Resumed::Failed:
        SDL_Log("vita import: an interrupted import can't be finished now, none of its files in place; its marker, stage and "
                "backup kept: %s", resumed.detail.c_str());
        break;
    case vitaimport::Resumed::MarkerLeft: SDL_Log("vita import: an interrupted import finished, but %s", resumed.detail.c_str()); break;
    case vitaimport::Resumed::None: break;
    }
    if (resW || resH) {
        if (resW < 320 || resH < 180 || resW > kMaxResW || resH > kMaxResH)
            return std::fprintf(stderr, "--resolution: 320x180 up to %dx%d\n", kMaxResW, kMaxResH), 2;
    }
    cr3::UpscaleSettings upscale;
    upscale.sharpness = sharpness;
    if (upscaler == "fsr3" || upscaler == "fsr") upscale.mode = cr3::Upscaler::Fsr3;
    else if (upscaler == "dlss") upscale.mode = cr3::Upscaler::Dlss;
    else if (upscaler == "metalfx") upscale.mode = cr3::Upscaler::MetalFx;
    else if (upscaler == "fsr4") upscale.mode = cr3::Upscaler::Fsr4;
    else if (upscaler != "off") return std::fprintf(stderr, "--upscaler: off, fsr3, fsr4, dlss or metalfx\n"), 2;
    {
        const auto q = std::find_if(std::begin(kQualities), std::end(kQualities), [&](const Quality& k) { return quality == k.name; });
        if (q == std::end(kQualities)) return std::fprintf(stderr, "--quality: native, quality, balanced, performance or ultra\n"), 2;
        upscale.ratio = q->ratio;
    }
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    { // the game folder's places made on every start - to be seen and filled over USB, an iPhone's in the Files app
      // (Info.plist's UIFileSharingEnabled / LSSupportsOpeningDocumentsInPlace share its Documents; Files shows an
      // app's folder only once there is something in it)
        const std::vector<std::string> g = dataPlaces();
        if (!g.empty())
            for (const char* f : {"ios", "android", "vita", "font", "translation", "textures", "textures/vita3k"}) SDL_CreateDirectory((g.front() + f).c_str());
    }
#endif
    startUiText(dataPlaces()); // (the setup's messages, its progress windows in the player's language)
    // (a capture's, an export's, --convert-vita3k's: no setup window - a copy dropped in unpacked all the same, told in the log)
    cr3::setSetupHeadless(!capture.empty() || exportTextures || exportModels || convertVita3k);
    std::vector<std::string> searched; // (where a copy was looked for: the message if none)
    if (data.empty()) { // (CR3_DATA, else a copy in a game folder: vita/, android/, ios/ ...)
        searched = dataPlaces();
        // (each in a game folder whose setup lock it takes first - one a setup holds now skipped: droppedLock)
        for (const std::string& place : searched) { // (a Vita dump copied into vita/ - a phone's way -, its files encrypted: decrypted into place)
            cr3::SetupResult got;
            if (auto lock = droppedLock(place, "vita"); lock && cr3::installDroppedVita(cr3SetupGame(), place, got, !capture.empty())) break;
        }
        for (const std::string& place : searched) // (an .ipa copied into ios/ by hand - an iPhone's in the Files app -: its .app unpacked there, as the setup would)
            if (auto lock = droppedLock(place, "ios"); lock && cr3::installDroppedIpa(cr3SetupGame(), place, !capture.empty())) break;
        data = cr3::defaultArchive(searched);
        if (data.empty()) data = storedSetting("data="); // (an older setup's: an Android or Vita copy where it lay)
    }
    data = cr3::resolveArchive(data); // (a folder: the OBB or the CRDB.*.mvgl in it, a Vita copy's PCSG00498 ...)
    if (data.empty() && (argc <= 1 || cr3::setupScripted()) && !std::getenv("CR3_DATA")) { // the first start without a copy: where is it? (viewer/setup.hpp - a phone's too, an iPhone's)
        SDL_Init(SDL_INIT_VIDEO); // (its message boxes and the system's dialogs - iOS: its document picker, platform/ios_picker.mm)
        const cr3::SetupGame setup = cr3SetupGame();
        std::string profile;
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS) // (a phone's game folder, Documents on iOS, always its own: its places made at the start)
        profile = profileFolder(); // (the profile folder: where the game folder can't be written)
#endif
        cr3::SetupResult got;
        if (!cr3::runSetup(setup, searched.empty() ? profile : searched.front(), profile, got)) return 0;
        // (copied into the game folder - ios/, android/, vita/, translation/ -: found as on any start; a dump copied in meanwhile decrypted)
        for (const std::string& place : dataPlaces()) {
            cr3::SetupResult dropped;
            if (auto lock = droppedLock(place, "vita"); lock && cr3::installDroppedVita(setup, place, dropped, !capture.empty())) break;
        }
        for (const std::string& place : dataPlaces())
            if (auto lock = droppedLock(place, "ios"); lock && cr3::installDroppedIpa(setup, place, !capture.empty())) break;
        data = cr3::resolveArchive(cr3::defaultArchive(dataPlaces()));
        SDL_Log("setup: iOS %s, Android %s, Vita %s, its translation %s - the game: %s", got.ios.c_str(), got.android.c_str(), got.vita.c_str(),
                got.patch.c_str(), data.c_str());
        if (cr3::setupScripted()) return data.empty() ? 1 : 0; // (a test's: the setup alone)
    }
    while (data.empty() && argc <= 1) { // (opened with nothing: a window, not the terminal's usage)
#ifdef SDL_PLATFORM_IOS
        // (the game folder: the app's Documents - an .ipa unpacked there, a Vita dump or its archive decrypted, as anywhere)
        std::string msg = std::string(tr("Could not find your copy of the game.")) + "\n\n" +
                          tr("Put any one of these in the app's folder - in the Files app, On My iPhone (or iPad) > Chaos Rings III; or in Finder "
                             "with the device connected, its Files - then choose Look again:") +
                          "\n";
        msg += copyPlaces();
        msg += std::string("\n\n") + tr("The README's \"Your copy\" has the details.");
#else
        std::string msg = std::string(tr("Could not find your copy of the game.")) + "\n\n" +
                          tr("Put any one of these in the folder here, then choose Look again:") + "\n";
        msg += searched.empty() ? std::string(tr("(no folder)")) : searched.front();
        msg += "\n" + copyPlaces() + "\n\n" + tr("Also looked in:");
        for (size_t k = 1; k < searched.size(); ++k) msg += "\n" + searched[k];
        msg += std::string("\n\n") + tr("The README's \"Your copy\" has the details.");
#endif
        if (cr3::setupAsk(cr3SetupGame(), msg, {{1, tr("Look again")}, {0, tr("Quit")}}) != 1) return 2; // (a gamepad answers it too)
        // (Look again: what was put in meanwhile decrypted / unpacked and found - no restart)
        searched = dataPlaces();
        for (const std::string& place : searched) {
            cr3::SetupResult got;
            if (auto lock = droppedLock(place, "vita"); lock && cr3::installDroppedVita(cr3SetupGame(), place, got)) break;
        }
        for (const std::string& place : searched)
            if (auto lock = droppedLock(place, "ios"); lock && cr3::installDroppedIpa(cr3SetupGame(), place)) break;
        data = cr3::resolveArchive(cr3::defaultArchive(searched));
        SDL_Log("look again: the game %s", data.empty() ? "still not found" : data.c_str());
    }
    if (data.empty()) {
        std::fprintf(stderr, "cr3view --data <archive> [--model name] [--anim name] [--time s] [--size WxH] [--yaw deg] "
                             "[--pitch deg] [--lights figure|none] [--field map [--at point] [--binary file]] "
                             "[--event function [--vista map] [--page s]] [--resolution WxH] [--upscaler off|fsr3|dlss "
                             "[--quality native|quality|balanced|performance|ultra] [--sharpness 0..1]] "
                             "[--renderer vulkan|opengl] [--capture out.bmp]\n");
        return 2;
    }
    // the game folder (textures/, translation/ go there) and its HD textures: textures/hd/ - on, unless
    // settings.ini says otherwise, when it is there (CR3_HD_TEXTURES elsewhere; the older hd-textures/
    // beside the executable or in the profile folder while there is no textures/hd/)
    const std::string gameFolder = searched.empty() ? dataPlaces().front() : searched.front();
    std::string hdFolder;
    bool hdBundled = true, patchFound = false;
    {
        auto isDir = [](const std::string& p) {
            SDL_PathInfo info;
            return !p.empty() && SDL_GetPathInfo(p.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
        };
        const char* env = SDL_getenv("CR3_HD_TEXTURES");
        const char* base = SDL_GetBasePath();
        const std::string hd = gameFolder + "textures/hd/", beside = base ? std::string(base) + "hd-textures" : std::string();
        if (env && *env) hdFolder = env, hdBundled = false;
        else if (isDir(hd)) hdFolder = hd;
        else if (isDir(beside)) hdFolder = beside;
        else if (isDir(Viewer::savePath("hd-textures"))) hdFolder = Viewer::savePath("hd-textures"), hdBundled = false;
        else hdFolder = hd, hdBundled = false;
        if (!hdFolder.empty() && hdFolder.back() != '/' && hdFolder.back() != '\\') hdFolder += '/';
        // the fan translation (--patch, else translation/ in the game folder: its rePatch/ or PCSG00500/ - for the Vita release)
        // (each in a folder of its own there - en/, es/ -: the English one and the Spanish one both)
        if (patches.empty()) // (a .rar / .zip / .7z copied into translation/: unpacked - not while a setup holds the game folder)
            if (auto lock = droppedLock(gameFolder, "translation")) cr3::installDroppedPatch(cr3SetupGame(), gameFolder, !capture.empty());
        if (patches.empty()) {
            if (isDir(gameFolder + "translation")) patches.push_back(gameFolder + "translation");
            if (isDir(Viewer::savePath("translation"))) patches.push_back(Viewer::savePath("translation")); // (the profile folder's: the setup's, where the game folder can't be written)
            const std::string stored = storedSetting("patch="); // (the first start's setup's)
            if (!stored.empty()) patches.push_back(stored);
            patchFound = !patches.empty();
        }
    }
    Viewer v;
    { // CR3-U's settings (settings.ini; not for captures and exports), the command line's flags over them
        auto given = [&](const char* flag) {
            for (int i = 1; i < argc; ++i)
                if (std::strcmp(argv[i], flag) == 0) return true;
            return false;
        };
        Viewer::Settings& s = v.settings;
        if (capture.empty() && !exportTextures && !exportModels && !convertVita3k) {
            v.settingsPersist = true;
            v.loadSettings();
        } else if (convertVita3k)
            v.loadSettings(); // (read alone: the language the game would start in - the pictures it matches against)
        for (const std::string& kv : setArgs) // (--set and the window flags: over settings.ini, for this run)
            if (!setForRun(v, kv)) std::fprintf(stderr, "--set %s: key=value (a settings.ini line)\n", kv.c_str());
        if (capture.empty() && !exportTextures && !exportModels && !convertVita3k) {
            if (!given("--page")) page = 0; // (played: a page waits for a tap, as the game's - --page n turns them by themselves, its voice heard out)
            if (!given("--renderer")) renderer = s.renderer ? "opengl" : "vulkan";
            if (!given("--fps")) fps = s.fps;
            if (!given("--resolution")) resW = kResolutions[s.resolution][0], resH = kResolutions[s.resolution][1];
            if (!given("--upscaler")) upscale.mode = cr3::Upscaler(s.upscaler);
            if (!given("--quality")) upscale.ratio = kQualities[s.quality].ratio;
            if (!given("--sharpness")) upscale.sharpness = float(s.sharpness) / 100.0f;
            if (hdArg < 0) hdArg = s.hdSet ? (s.hdTextures ? 1 : 0) : hdBundled ? 1 : 0;
        }
        if (originalArtArg >= 0) s.originalCardArt = originalArtArg != 0;
        // (what runs, as the list shows it)
        s.renderer = renderer == "opengl" ? 1 : 0;
        s.fps = fps;
        s.resolution = -1;
        for (size_t k = 0; k < std::size(kResolutions); ++k)
            if (kResolutions[k][0] == resW && kResolutions[k][1] == resH) s.resolution = int(k);
        s.upscaler = int(upscale.mode);
        for (size_t k = 0; k < std::size(kQualities); ++k)
            if (kQualities[k].ratio == upscale.ratio) s.quality = int(k);
        s.sharpness = int(std::lround(upscale.sharpness * 100.0f));
        s.hdTextures = hdArg == 1;
    }
    cr3::showSetupNotes(cr3SetupGame()); // (what the setup told on its way - an archive it unpacked can go -: once, now it is through)
    if (resumed.outcome == vitaimport::Resumed::Partial && capture.empty() && !exportTextures && !exportModels && !convertVita3k &&
        !std::getenv("CR3_PAD_SCRIPT")) // (before the title: its slots are a mix of the import's and the previous saves)
        cr3::setupTell(cr3SetupGame(), tr("An import of Vita/iOS saves was cut short and could only be partly finished: some saves are "
                                          "the imported ones, the others are still the ones from before. The game tries to finish "
                                          "it at the next start.") +
                                           (resumed.backup.empty() ? std::string()
                                                                   : "\n\n" + trf("The saves from before the import are in\n{0}", {resumed.backup})));
    std::string err;
    // (a repacked .apks: its asset packs - ~1.3 GB - unpacked on the first start before any window; a progress
    // window over it, else the game seems to hang - GitHub issue 6. Not for captures and exports: logged)
    if (capture.empty() && !exportTextures && !exportModels && !convertVita3k)
        v.archive.setUnpackProgress(cr3::progressWindow(cr3SetupGame(), tr("First start - unpacking")));
    const bool opened = v.archive.open(data, &err);
    v.archive.setUnpackProgress({}); // (its window closed)
    if (!opened) {
        std::fprintf(stderr, "%s\n", err.c_str());
        if (argc <= 1) // (opened with nothing - a double-click -: said in a window, not only to a terminal)
            cr3::setupTell(cr3SetupGame(), trf("The copy of the game in\n{0}\ncan't be read: {1}", {data, err}));
        return 1;
    }
    SDL_Log("data: %s", data.c_str());
    if (patchFound && v.archive.kind() != cr3::MvglArchive::Kind::Vita) patches.clear(); // (the others are in English already)
    for (const std::string& p : patches) addTranslations(v.archive, p, !patchFound);
    { // the add-ons: models/addons/ in the game folder (CR3_ADDONS elsewhere) - before anything reads the tables
        const char* env = SDL_getenv("CR3_ADDONS");
        std::string dir = env && *env ? std::string(env) : gameFolder + "models/addons/";
        v.addons.load(v.archive, dir);
        for (const cr3::Cr3Addon& a : v.addons.list())
            SDL_Log("add-on: %s %d \"%s\" for %s (item %d, %s)", a.weapon ? "weapon" : "outfit", a.id, a.name.c_str(), a.wearer.c_str(), a.item, a.figure.c_str());
        for (const std::string& p : v.addons.problems()) SDL_Log("add-on left out: %s", p.c_str());
    }
    if (v.offlineDb.load(v.archive, &err)) {
        v.addons.addGoods(v.offlineDb);
        SDL_Log("database: offline, %zu server tables, %zu item sheets", v.offlineDb.tables().size(), v.offlineDb.itemSheets().size());
    } else if (v.archive.kind() != cr3::Database::Kind::None)
        SDL_Log("database: %s", err.c_str());
    v.resetGame();
    {
        // the language: --language, else English where the release has one (the iPhone's, Android's,
        // the fan translation's), else Japanese
        // (else the one the options last picked)
        cr3::Language want = cr3::Language::FanEnglish;
        if (!languageArg.empty() && !cr3::parseLanguage(languageArg, want)) SDL_Log("--language %s: ja, en, fan-en or fan-es", languageArg.c_str());
        else if (languageArg.empty() && v.settings.language > 0) want = cr3::Language(v.settings.language - 1);
        else if (!languageArg.empty()) { // (README: for a run - not the saves' options)
            // (what the saves' options are written with until a save or system.txt says: the language without --language - a
            // fresh profile's first save not given the run's)
            v.languageForRun = true;
            v.languageSaved = cr3::applyLanguage(v.archive, v.settings.language > 0 ? cr3::Language(v.settings.language - 1) : cr3::Language::FanEnglish).slot;
        }
        const cr3::LanguageChoice l = cr3::applyLanguage(v.archive, want);
        v.languages = cr3::releaseLanguages(v.archive);
        for (size_t i = 0; i < v.languages.size(); ++i)
            if (v.languages[i].id == l.id) v.useLanguage(i, false);
        v.englishTextures = l.slot == 1; // (the release's own English: its images_eng)
        std::string offered;
        for (const cr3::LanguageChoice& c : v.languages) offered += (offered.empty() ? "" : ", ") + std::string(c.label);
        if (v.languages.size() > 1) SDL_Log("languages: %s", offered.c_str());
        SDL_Log("%s release, %s (messages' slot %d)%s", v.archive.kindName(), l.label, l.slot,
                l.overlay >= 0 ? (" over " + v.archive.overlayPath(l.overlay)).c_str() : "");
    }
    if (!v.archive.unpackFailed().empty()) { // (an .apks' asset packs that couldn't be unpacked beside it: no room, no access)
        std::string names;
        for (const std::string& n : v.archive.unpackFailed()) names += (names.empty() ? "" : ", ") + n;
        SDL_Log("asset packs not unpacked: %s", names.c_str());
        if (capture.empty() && !convertVita3k)
            cr3::setupTell(cr3SetupGame(), (trf("Couldn't unpack the game's asset packs from the .apks ({0}) into the assetpacks folder beside it - is "
                                          "there about 1.3 GB free?",
                                          {names}) +
                                      "\n\n" + tr("The game will run without its sound, voices and movies.")));
    }
    {
        std::vector<std::string> sources;
        if (!originalArtSource.empty()) sources.push_back(originalArtSource);
        if (const char* env = SDL_getenv("CR3_ORIGINAL_ART"); env && *env) sources.push_back(env);
        for (const auto& place : dataPlaces())
            for (const char* sub : {"artwork/", "vita/", "ios/", "ipad/"}) sources.push_back(place + sub);
        v.cardArtwork.configure(v.archive, std::move(sources));
        v.cardArtwork.setEnabled(v.settings.originalCardArt);
    }
    // a Vita3K texture pack in textures/vita3k/: converted into textures/hd/ (CR3_HD_TEXTURES's folder if set) - at a
    // start, once a pack and copy, before the title, in a window the player can cancel (tried again at the next start);
    // or --convert-vita3k's, without a window. A pack converted already, or none: nothing to do
    if (convertVita3k || (capture.empty() && !exportTextures && !exportModels && !std::getenv("CR3_PAD_SCRIPT"))) {
        namespace vk = cr3::vita3k;
        const char* env = SDL_getenv("CR3_HD_TEXTURES");
        const std::string outDir = env && *env ? std::string(env) : gameFolder + "textures/hd/";
        const std::string packDir = vita3kPackArg.empty() ? gameFolder + "textures/vita3k/" : vita3kPackArg;
        if (convertVita3k)
            for (const int sig : {SIGINT, SIGTERM}) std::signal(sig, [](int) { vita3kStop = 1; });
        vk::Summary sum;
        const vk::Outcome outcome = convertVita3kPack(v.archive, packDir, outDir, !convertVita3k, convertVita3k ? &vita3kStop : nullptr, sum);
        switch (outcome) {
        case vk::Outcome::NoPack: break;
        case vk::Outcome::UpToDate: SDL_Log("vita3k pack: %s converted already", packDir.c_str()); break;
        case vk::Outcome::Cancelled: SDL_Log("vita3k pack: cancelled - converted at the next start"); break;
        case vk::Outcome::Failed:
            SDL_Log("vita3k pack: %s", sum.error.c_str());
            if (!convertVita3k) cr3::setupTell(cr3SetupGame(), trf("The Vita3K texture pack in\n{0}\ncan't be converted: {1}", {packDir, sum.error}));
            break;
        case vk::Outcome::Converted:
            if (env && *env) break;
            // (textures/hd/ new with it: read, and HD Textures on unless the settings or the command line say otherwise)
            hdFolder = outDir;
            if (!v.settings.hdSet && !std::any_of(argv + 1, argv + argc, [](const char* a) { return !std::strcmp(a, "--hd-textures") || !std::strcmp(a, "--no-hd-textures"); }))
                hdArg = 1, v.settings.hdTextures = true;
            break;
        }
        if (convertVita3k) {
            const auto line = [](const std::string& t) { std::printf("%s\n", t.c_str()), std::fflush(stdout); };
            switch (outcome) {
            case vk::Outcome::NoPack: return line("No Vita3K texture pack (.dds files, or a .zip, .7z or .rar of them) in " + packDir), 2;
            case vk::Outcome::UpToDate: return line("progress 1 Converted already"), 0;
            case vk::Outcome::Cancelled: return line("Cancelled"), 3;
            case vk::Outcome::Failed: return line(sum.error), 1;
            case vk::Outcome::Converted:
                line("progress 1 Converted: " + std::to_string(sum.matched) + " of " + std::to_string(sum.originals) + " pictures matched, " +
                     std::to_string(sum.written) + " written, " + std::to_string(sum.removed) + " removed, " + std::to_string(sum.kept) + " kept, in " +
                     std::to_string(int(sum.seconds + 0.5)) + " s");
                return 0;
            }
        }
    }
    v.hdDir = hdFolder;
    // (Options' Vita3K Texture Pack: picked in the game - an archive, so not in a build that can't open one)
    if (capture.empty() && !exportTextures && !exportModels && !convertVita3k && cr3::vita3k::packArchivesSupported()) {
        const char* env = SDL_getenv("CR3_HD_TEXTURES");
        v.vita3kOut = env && *env ? std::string(env) : gameFolder + "textures/hd/";
        if (v.vita3kOut.back() != '/' && v.vita3kOut.back() != '\\') v.vita3kOut += '/'; // (as hdDir: the pictures' names put after it)
        const std::vector<std::string> copyPatches = patches;
        Viewer* vp = &v;
        v.vita3kPick.configure(
            gameFolder + "textures/vita3k/", v.vita3kOut,
            [data, copyPatches](cr3::Language lang, std::string& err) -> std::unique_ptr<cr3::Database> {
                // (the game's data again, for the conversion's thread alone, in the language the game shows - its pictures)
                auto db = std::make_unique<cr3::Database>();
                if (!db->open(data, &err)) return nullptr;
                for (const std::string& p : copyPatches) addTranslations(*db, p, false);
                cr3::applyLanguage(*db, lang);
                return db;
            },
            [vp] { return vp->languages.empty() ? cr3::Language::FanEnglish : vp->languages[std::min(vp->languageIndex, vp->languages.size() - 1)].id; });
    }
    { // (movies/: cNN.mp4 the release lacks - the iPad's c04..c11 - from another; CR3_MOVIES elsewhere)
        const char* env = SDL_getenv("CR3_MOVIES");
        v.moviesDir = env && *env ? std::string(env) : gameFolder + "movies";
    }
    if (hdArg >= 0) v.hdTextures = hdArg == 1;
    { // the HD models: models/hd/ in the game folder (CR3_HD_MODELS elsewhere)
        const char* env = SDL_getenv("CR3_HD_MODELS");
        v.modelsDir = env && *env ? std::string(env) : gameFolder + "models/hd/";
        if (!v.modelsDir.empty() && v.modelsDir.back() != '/' && v.modelsDir.back() != '\\') v.modelsDir += '/';
        if (hdModelsArg) v.settings.hdModels = true;
        v.hdModels = v.settings.hdModels;
    }
    if (smoothArg >= 0) v.settings.smoothModels = smoothArg;
    if (speedArg[0]) v.settings.fieldSpeed = speedArg[0];
    if (speedArg[1]) v.settings.battleSpeed = speedArg[1];
    for (size_t at = 0; at < cheatsArg.size();) { // (--cheats: Options' Cheats by name, comma-separated - expN the EXP's N x)
        const size_t end = std::min(cheatsArg.find(',', at), cheatsArg.size());
        const std::string c = cheatsArg.substr(at, end - at);
        Viewer::Settings::Cheats& h = v.settings.cheats;
        if (c == "hp") h.hp = true;
        else if (c == "mp") h.mp = true;
        else if (c == "onehit") h.oneHit = true;
        else if (c == "firststrike") h.firstStrike = true;
        else if (c == "nobattles") h.noBattles = true;
        else if (c == "money") h.money = true;
        else if (c == "full") h.fullOutside = true;
        else if (c == "gauge") h.gauge = true;
        else if (c == "coop") h.coop = true;
        else if (c == "drops") h.drops = true;
        else if (c == "cheer") h.cheer = true;
        else if (c.compare(0, 3, "exp") == 0) h.exp = std::clamp(std::atoi(c.c_str() + 3), 1, 10);
        else return std::fprintf(stderr, "--cheats: %s? (hp, mp, onehit, firststrike, nobattles, money, full, gauge, coop, drops, cheer, expN)\n", c.c_str()), 2;
        at = end + 1;
    }
    if (v.settingsPersist) { // (the graphics and play flags, as --set's: for this run alone - settings.ini keeps its own lines unless the Options change them)
        static const std::pair<const char*, const char*> kFlags[] = {
            {"--renderer", "renderer"},        {"--fps", "fps"},                   {"--resolution", "resolution"},
            {"--upscaler", "upscaler"},        {"--quality", "quality"},           {"--sharpness", "sharpness"},
            {"--hd-textures", "hd_textures"},  {"--no-hd-textures", "hd_textures"}, {"--hd-models", "hd_models"},
            {"--smooth-models", "smooth_models"}, {"--field-speed", "field_speed"}, {"--battle-speed", "battle_speed"},
            {"--original-art", "original_card_art"}, {"--release-art", "original_card_art"}};
        for (const auto& [flag, key] : kFlags)
            for (int i = 1; i < argc; ++i)
                if (std::strcmp(argv[i], flag) == 0) {
                    runOnly(v, key);
                    break;
                }
        if (!cheatsArg.empty())
            for (const char* key : {"cheat_hp", "cheat_mp", "cheat_one_hit", "cheat_exp", "cheat_first_strike", "cheat_no_battles", "cheat_money",
                                    "cheat_full_outside", "cheat_gauge", "cheat_coop", "cheat_drops", "cheat_cheer"})
                runOnly(v, key);
    }
    if (exportModels) { // every figure as glTF (assets/gltf_figure.hpp): its skeleton, meshes, materials, pictures, animations
        std::string dir = exportModelsDir.empty() ? gameFolder + "models/export/" : exportModelsDir;
        if (dir.back() != '/' && dir.back() != '\\') dir += '/';
        if (!SDL_CreateDirectory(dir.c_str()) && exportModelsDir.empty()) dir = Viewer::savePath("models/export/"), SDL_CreateDirectory(dir.c_str());
        std::printf("exporting to %s\n", dir.c_str());
        cr3::ShaderLibrary shaders(v.archive);
        int written = 0, failed = 0, empty = 0;
        size_t bytes = 0;
        for (const auto& e : v.archive.entries()) {
            if (e.name.size() < 6 || e.name.compare(e.name.size() - 5, 5, ".geom") != 0) continue;
            const std::string base = e.name.substr(0, e.name.size() - 5);
            if (v.addons.byFigure(base)) continue; // (an add-on's: its base's under another name)
            std::vector<uint8_t> d;
            cr3::Geom g;
            cr3::Skeleton sk;
            std::string why;
            if (!v.archive.read(e.name, d, &why) || !cr3::parseGeom(d, g, &why)) { std::printf("  %s: %s\n", e.name.c_str(), why.c_str()); ++failed; continue; }
            if (v.archive.read(base + ".skel", d)) cr3::parseSkeleton(d, sk);
            for (cr3::GeomMesh& m : g.meshes) // (the joints as MatrixPalette's rows, as loadFigure resolves them)
                if (m.material < g.materials.size()) {
                    const std::array<uint32_t, 4>& key = g.materials[m.material].shaderKey;
                    const bool builtIn = !key[0] && !key[1] && !key[2] && !key[3];
                    m.resolveJoints(builtIn ? (g.version == 0x3c ? 3.0f : 1.0f) : shaders.jointScale(key));
                }
            cr3::FigureExport fe;
            fe.geom = &g, fe.skeleton = &sk;
            if (v.archive.read(base + ".name", d)) fe.jointNames = cr3::parseJointNames(d), fe.materialNames = cr3::parseMaterialNames(d);
            {
                std::vector<uint32_t> hashes;
                for (const cr3::GeomMaterial& m : g.materials) hashes.push_back(m.hash);
                if (!fe.materialNames.empty()) fe.materialNames = cr3::orderNamesByHash(fe.materialNames, hashes);
            }
            for (const cr3::GeomMaterial& m : g.materials)
                for (const auto& [id, picture] : m.textures) {
                    const std::string& img = picture; // (a lambda can't take a structured binding before C++20 - Apple's clang)
                    if (img.empty() || std::any_of(fe.images.begin(), fe.images.end(), [&](const auto& p) { return p.first == img; })) continue;
                    cr3::Image im;
                    if (v.decode(img, im)) fe.images.emplace_back(img, std::move(im));
                }
            std::vector<std::unique_ptr<cr3::Animation>> anims;
            for (const auto& a : v.archive.entries()) // (<figure>*.anim: c217.anim, c217e080.anim, ...)
                if (exportAnimations && a.name.size() > 5 && a.name.compare(0, base.size(), base) == 0 && a.name.compare(a.name.size() - 5, 5, ".anim") == 0) {
                    auto an = std::make_unique<cr3::Animation>();
                    if (v.archive.read(a.name, d) && an->parse(d) && an->joints() == int(sk.basePose.size()))
                        fe.anims.emplace_back(a.name.substr(0, a.name.size() - 5), an.get()), anims.push_back(std::move(an));
                }
            // (a character's or a monster's motions move over the base pose; a map's or an object's own replace it)
            fe.absolute = !(base.size() > 1 && (base[0] == 'c' || base[0] == 'm' || base[0] == 'v') && std::isdigit(static_cast<unsigned char>(base[1])));
            cr3::GltfStats st;
            if (cr3::exportFigureGlb(fe, dir + base + ".glb", &why, &st)) {
                ++written, bytes += st.bytes;
                if (SDL_getenv("CR3_EXPORT_VERBOSE"))
                    std::printf("  %s: %d meshes, %d triangles, %d pictures, %d animations (%d channels), %zu KB\n", base.c_str(), st.meshes,
                                st.triangles, st.images, st.animations, st.channels, st.bytes / 1024);
            } else if (why == "no meshes") {
                ++empty; // (a figure of lights, cameras or anchors only)
            } else {
                std::printf("  %s: %s\n", base.c_str(), why.c_str());
                ++failed;
            }
        }
        std::printf("%d figures written (%zu MB), %d without meshes, %d failed\n", written, bytes >> 20, empty, failed);
        return failed && !written ? 1 : 0;
    }
    if (exportTextures) { // (the archive's every image, once each by its pixels: tools/hd_textures.py's input)
        if (exportDir.empty()) exportDir = gameFolder + "textures/export/"; // (else the profile folder's, if that can't be written)
        if (exportDir.back() != '/' && exportDir.back() != '\\') exportDir += '/';
        if (!SDL_CreateDirectory(exportDir.c_str())) exportDir = Viewer::savePath("textures/export/"), SDL_CreateDirectory(exportDir.c_str());
        std::printf("exporting to %s\n", exportDir.c_str());
        std::set<uint64_t> seen;
        int written = 0, failed = 0, dupes = 0, kinds[4] = {0, 0, 0, 0};
        for (const std::string& name : textureNames(v.archive)) {
            std::vector<uint8_t> file;
            cr3::Image img;
            if (!v.archive.read(name, file) || !cr3::decodeImg(file, img)) { ++failed; continue; }
            const uint64_t h = cr3::imageHash(img);
            if (!seen.insert(h).second) { ++dupes; continue; }
            const std::string path = exportDir + cr3::hashName(h) + ".png";
            if (SDL_GetPathInfo(path.c_str(), nullptr)) continue; // (already there)
            if (cr3::savePngImage(path, img)) ++written, ++kinds[cr3::imageStorage(img)];
            else ++failed;
        }
        std::printf("exported %d pictures to %s (%d lossless, %d block-compressed, %d 16-bit, %d unknown); %d alike, %d failed\n",
                    written, exportDir.c_str(), kinds[1], kinds[2], kinds[3], kinds[0], dupes, failed);
        return failed ? 1 : 0;
    }
    // the sound: played unless captured (or --mute) - then silent, its state kept all the same
    const bool device = (capture.empty() || forceAudio) && !mute;
    // CR3's (audio/cr3sound.hpp: data\bgm.csv's tracks, sound\*), else CR2-U's numbered banks
    static cr3::Cr3Sound cr3sound;
    if (cr3sound.open(v.archive, &err)) {
        v.audio.openCr3(cr3sound, device, &err);
        SDL_Log("sound: %zu tracks, %zu effects, %zu voices%s", cr3sound.tracks().size(), cr3sound.effects().size(), cr3sound.voices().size(),
                device ? "" : " (silent)");
        if (!bgmArg.empty()) v.audio.playBgm(bgmArg, 0);
        if (!seArg.empty()) v.audio.playSe(seArg, false);
        if (!voiceArg.empty()) v.audio.playVoice(voiceArg);
    } else if (!v.audio.open(data, device, &err)) SDL_Log("sound: %s", err.c_str());
    else SDL_Log("sound: on%s%s", device ? "" : " (silent)", err.empty() ? "" : (" - " + err).c_str());
    for (const auto& e : v.archive.entries())
        if (e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, ".geom") == 0) v.models.push_back(e.name);
    std::sort(v.models.begin(), v.models.end());
    if (v.models.empty()) return std::fprintf(stderr, "no models in %s\n", data.c_str()), 1;
    // --field is the painted maps' viewer (FldMap: a table of 0x18-byte rows in the executable - Chaos
    // Rings II's lineage); no CR3 release has that table (the iPad's, the iPhone's and Android's executables
    // keep Fld2TaskMap's 12-byte rows), so on CR3's data it opens the map as CR3's own field, --area (GitHub issue 8)
    if (!fieldName.empty() && playFrom.empty() && areaName.empty() && !continueSave && v.archive.contains("ttlLogoMenu.geom")) {
        SDL_Log("--field %s: CR3's maps are its 3D areas - opened as --area %s%s", fieldName.c_str(), fieldName.c_str(),
                at != "defaultPos" || !binary.empty() ? " (--at and --binary aren't used)" : "");
        areaName = fieldName, fieldName.clear();
    }
    const bool cr3Continue = continueSave && !v.cr3SavedArea().empty();
    const bool leaderDefaulted = model.empty() && (!fieldName.empty() || !playFrom.empty() || (continueSave && !cr3Continue));
    if (leaderDefaulted) model = "c001"; // (the leader: Darwin - then the field's, refreshLeader)
    size_t start = 0;
    if (!model.empty()) {
        const std::string want = model.size() > 5 && model.compare(model.size() - 5, 5, ".geom") == 0 ? model : model + ".geom";
        const auto it = std::find(v.models.begin(), v.models.end(), want);
        if (it == v.models.end()) return std::fprintf(stderr, "%s: not in the archive\n", want.c_str()), 1;
        start = size_t(it - v.models.begin());
    }
    v.yaw = yaw, v.pitch = pitch;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return std::fprintf(stderr, "SDL: %s\n", SDL_GetError()), 1;
    // The window: --size, else a capture's the resolution itself, else the resolution's shape
    // fitted to 90% of the display (the frames stay the resolution, scaled into it)
    if ((!width) != (!height)) { // (--width or --height alone: the other by the resolution's shape)
        const double shape = resW > 0 && resH > 0 ? double(resH) / double(resW) : 800.0 / 1280.0;
        if (width) height = std::max(int(std::lround(double(width) * shape)), 1);
        else width = std::max(int(std::lround(double(height) / shape)), 1);
    }
    if (!width || !height) {
        width = resW ? resW : 1280, height = resW ? resH : 800;
        SDL_Rect usable{};
        if (capture.empty() && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) && usable.w > 0 && usable.h > 0) {
            const float fit = std::min({1.0f, 0.9f * float(usable.w) / float(width), 0.9f * float(usable.h) / float(height)});
            width = std::max(int(float(width) * fit), 320), height = std::max(int(float(height) * fit), 180);
        }
    }
    // The device: Vulkan unless asked otherwise or it can't start, then OpenGL
    cr3::useBundledVulkan(); // (macOS: the .app's own loader)
#ifdef CR_HAVE_VULKAN
    { // FSR 4's files (AMD's DLLs, Linux's ffx-vk-linux): fsr4/ in the game folder, beside the executable, CR3_FSR4_DIR
        const char* env = SDL_getenv("CR3_FSR4_DIR");
        const char* base = SDL_GetBasePath();
        cr3::setFsr4Dirs({env && *env ? std::string(env) : std::string(), gameFolder + "fsr4/", base ? std::string(base) + "fsr4/" : std::string()});
    }
#endif
    // (the Vulkan pipelines compiled in earlier runs: the profile's, as the settings are kept - not
    // a capture's or an export's; CR3_PIPELINE_CACHE names another file, "" none)
    if (const char* pc = SDL_getenv("CR3_PIPELINE_CACHE")) cr3::setPipelineCacheFile(pc);
    else if (v.settingsPersist) {
        const std::string d = launcherData(); // (RecompLauncher's: in its data folder's cache/, which save backups leave out)
        if (!d.empty()) SDL_CreateDirectory((d + "cache").c_str());
        cr3::setPipelineCacheFile(d.empty() ? Viewer::savePath("vulkan-pipelines.bin") : d + "cache/vulkan-pipelines.bin");
    }
    std::unique_ptr<cr3::RenderDevice> dev;
    SDL_Window* win = nullptr;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    const SDL_WindowFlags shown = capture.empty() ? SDL_WINDOW_FULLSCREEN : SDL_WINDOW_HIDDEN; // (the system's bars hidden from the start)
#else
    // (a game run's window hidden until settings.ini's Display is set on it - applySettings below -, then shown black: no
    // window first, decorated, before fullscreen - CRO-U #13; settings.ini was read above, not for captures and exports)
    const SDL_WindowFlags shown = capture.empty() ? SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN : SDL_WINDOW_HIDDEN;
#endif
    for (const cr3::Backend b : {cr3::Backend::Vulkan, cr3::Backend::OpenGL}) {
        if (b == cr3::Backend::Vulkan && renderer != "vulkan") continue;
        std::unique_ptr<cr3::RenderDevice> d = b == cr3::Backend::Vulkan ? cr3::makeVkDevice() : cr3::makeGlDevice();
        if (!d) continue;
        win = SDL_CreateWindow(titleScreen ? "Chaos Rings III" : "CR3-U viewer", width, height, SDL_WindowFlags(d->windowFlags()) | shown);
        if (win && d->init(win)) {
            dev = std::move(d);
            SDL_Log("renderer: %s", dev->description().c_str());
            break;
        }
        SDL_Log("%s: could not start (%s)%s", cr3::backendName(b), SDL_GetError(), b == cr3::Backend::Vulkan ? ", trying OpenGL" : "");
        if (d) d->shutdown();
        if (win) SDL_DestroyWindow(win);
        win = nullptr;
    }
    if (!dev) return std::fprintf(stderr, "no renderer could start\n"), 1;
    v.dev = dev.get();
    v.resW = resW, v.resH = resH;
    if (upscale.mode != cr3::Upscaler::Off) {
        const std::string why = dev->upscalerProblem(upscale.mode);
        if (!why.empty()) SDL_Log("upscaler %s: %s - off", upscaler.c_str(), why.c_str()), upscale.mode = cr3::Upscaler::Off;
    }
    v.upscale = upscale;
    dev->setUpscaler(upscale);
    v.window = capture.empty() ? win : nullptr; // (a capture's hidden window stays as it is)
    v.rendererInUse = dev->offscreen() ? 0 : 1;
    v.settings.upscaler = int(upscale.mode); // (one that can't run here: off)
    // (--upscaler's for this run, off here: off taken as the run's - the next save keeps settings.ini's upscaler line, not Off)
    if (v.settingsOverride.count("upscaler")) runOnly(v, "upscaler");
    v.applySettings();
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
    if (capture.empty()) { // (now in its display mode: shown, black - not whatever the window held - while the game loads)
        SDL_ShowWindow(win);
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        dev->beginFrame(std::max(pw, 1), std::max(ph, 1));
        dev->endFrame(true);
    }
#endif
    v.shaders = std::make_unique<cr3::ShaderLibrary>(v.archive);
    // (nothing asked for - the release's own launch -: the title)
    if (model.empty() && animName.empty() && fieldName.empty() && eventName.empty() && areaName.empty() && battleId <= 0 && !continueSave &&
        gameSavePath.empty() && playFrom.empty() && creditsArg < 0 && bgmArg.empty() && seArg.empty() && voiceArg.empty()) {
        titleScreen = true;
        if (win) SDL_SetWindowTitle(win, "Chaos Rings III"); // (made as the viewer's: the game's now)
    }
    const bool cr3Title = titleScreen && v.archive.contains("ttlLogoMenu.geom"); // (CR3's title: its own flow, into the prologue)
    if (titleScreen && playFrom.empty() && !cr3Title) playFrom = "d1020"; // (the title's New Game: --play's start)
    if (!playFrom.empty()) fieldName = playFrom, v.playMode = true;
    v.scriptSaves = gameSaves(!playFrom.empty() || cr3Title, continueSave, !capture.empty());
    if (continueSave && !cr3Continue && fieldName.empty()) fieldName = "d1020"; // (the windows and fonts set up for the field)
    v.skipBattles = skipBattlesOpt; // (a new game: every flag clear)
    if (!fieldName.empty() || !eventName.empty() || battleId > 0 || cr3Title || cr3Continue || !areaName.empty()) {
        // the font: --font, CR3_FONT, the game folder's font/ (ownFonts: its others the first
        // fallbacks), the Vita's beside its archive, the Android release's APK beside its OBB
        // (assets/00001: the Regular face it draws English in), else the system's
        std::string dataDir = data.substr(0, data.find_last_of("/\\") == std::string::npos ? 0 : data.find_last_of("/\\") + 1);
        const char* envFont = SDL_getenv("CR3_FONT");
        std::vector<std::string> own = ownFonts();
        std::string fp = cr3::TextRasterizer::firstFont({fontPath, envFont ? envFont : ""});
        if (fp.empty() && !own.empty()) fp = own.front(), own.erase(own.begin()), SDL_Log("font/: %s", fp.c_str());
        for (const std::string& f : own) SDL_Log("font/: %s (a fallback)", f.c_str());
        if (fp.empty()) fp = cr3::TextRasterizer::firstFont({dataDir + "font/TBGoPro-Bold.otf"});
        std::vector<uint8_t> apkFont;
        std::string apkFontFrom;
        // CR3: the release's own (Database: F0001.bin - iOS, Android -, the Vita's font\TBGB_0KP.TTC):
        // TB Gothic B, its proportional face (1) the English's
        int fontFace = 0;
        if (fp.empty())
            for (const char* f : {"F0001.bin", "font\\TBGB_0KP.TTC"})
                if (v.archive.read(f, apkFont)) {
                    apkFontFrom = v.archive.sourceOf(f), fontFace = 1;
                    v.archiveFont = f, v.archiveFontFrom = apkFontFrom; // (a language changed: its translation's own, if it has one)
                    break;
                }
        if (fp.empty() && apkFont.empty() && cr3::androidFile(data, "assets/F0001.bin", apkFont, &apkFontFrom))
            fontFace = 1; // (the APK's own, an .apks' too: TB Gothic B, its proportional face)
        v.loadMessageWindow(fp, std::move(apkFont), apkFontFrom, fontFace, own);
        v.initEventDrawing();
        v.pageSeconds = page;
    }
    v.newGame();
    // (the test's story flags and sopia levels: before the field's entry or the battle runs)
    for (int f : flagsArg) v.game.setFlag(f, true);
    if (v.game.cr3Db) { // (utils::GetGene's: its level's EXP, its own commands and skills)
        for (const auto& [id, lv] : genesArg) {
            cr3::Cr3Gene g(id, v.game.cr3Db->geneExp(id, std::max(lv, 1)));
            v.game.cr3Db->initGene(g);
            v.game.cr3Genes.push_back(g);
            v.game.cr3GeneBook.insert(id);
        }
        if (goldArg >= 0) v.game.cr3Money = goldArg;
        if (vipDaysArg >= 0) v.game.cr3VipDays = vipDaysArg;
        if (teamLevelArg > 0) v.game.cr3TeamLevel = teamLevelArg;
        if (coinsArg >= 0) v.game.cr3Coins = coinsArg;
        for (const std::string& a : presentsArg) {
            cr3::Cr3Present p;
            const size_t colon = a.find(':');
            const int n = colon == std::string::npos ? 1 : std::atoi(a.c_str() + colon + 1);
            if (!a.empty() && a[0] == 'g') p.gene = true, p.geneData = cr3::Cr3Gene(std::atoi(a.c_str() + 1), v.game.cr3Db->geneExp(std::atoi(a.c_str() + 1), std::max(n, 1)));
            else p.item = std::atoi(a.c_str()), p.count = std::max(n, 1);
            p.from = v.game.cr3Db->constant("PRESENT_FROM_SERVICE");
            v.game.cr3Db->sendPresent(v.game, p);
        }
    }
    for (const auto& [id, level] : sopiaArg)
        if (id >= 0 && id < 32) v.game.sopiaLevel[id] = static_cast<signed char>(level);
    for (size_t k = 0; k < cr3PartyArg.size() && k < 5; ++k) v.game.cr3Party[k] = cr3PartyArg[k];
    for (const auto& [id, n] : cr3ItemArgs) v.game.cr3Items[id] = n;
    for (const auto& [ch, gene, exp, skill] : cr3GeneArgs) {
        v.game.cr3Genes.emplace_back(gene, exp);
        if (v.game.cr3Db) v.game.cr3Db->initGene(v.game.cr3Genes.back());
        if (skill > 0) v.game.cr3Genes.back().slots[6][0] = 1, v.game.cr3Genes.back().slots[6][1] = skill;
        v.game.cr3GeneOf[ch] = v.game.geneUid(v.game.cr3Genes.back());
    }
    for (const auto& [sh, e, fresh] : sheetArg) {
        if (!v.game.cr3Db || sh < 0 || size_t(sh) >= v.game.cr3Db->itemSheets().size()) continue;
        const cr3::Cr3ItemSheet& sheet = v.game.cr3Db->itemSheets()[size_t(sh)];
        cr3::Cr3SheetProgress& pr = v.game.cr3Sheets[sheet.id];
        pr.opened.resize(sheet.entries.size()), pr.mark.resize(sheet.entries.size());
        if (e == -1) { // (sheet:-1[:1] - its prize won, new)
            pr.completed = std::max(pr.completed, 1), pr.completedNew = fresh != 0;
            continue;
        }
        if (e < 0 || size_t(e) >= sheet.entries.size()) continue;
        pr.opened[size_t(e)] = std::max(pr.opened[size_t(e)], 1), pr.mark[size_t(e)] = fresh != 0;
    }
    for (const auto& [id, n] : itemArg) {
        if (id > 0 && id < 300) v.game.itemCount[id] = static_cast<short>(n);
        if (id > 0) v.game.cr3Items[id] = n; // (CR3's: by the full id)
    }
    for (const auto& [c, slot, item] : equipArg)
        if (c >= 1 && c <= 9 && slot >= 0 && slot < 8) v.game.equip[c - 1][slot] = static_cast<short>(item);
    if (difficultyArg >= 0) v.game.difficulty = difficultyArg;
    if (ozArg >= 0) v.game.oz = ozArg;
    for (const std::string& w : workArgs) {
        const size_t c = w.find(':');
        const int n = std::atoi(w.c_str()), val = c == std::string::npos ? 0 : std::atoi(w.c_str() + c + 1);
        if (n >= 0 && n < int(std::size(v.game.globalWork))) v.game.globalWork[size_t(n)] = val;
    }
    if (membersArg[0] > -2) v.game.party[0] = membersArg[0], v.game.party[1] = membersArg[1];
    if (cr3Title) {
        std::shared_ptr<vitaimport::Session::Choice> sessionPicker;
        if (SDL_getenv("CR_SELFTEST_SESSION_UI")) sessionPicker = dirtySessionUiForTest(v);
        int oldEffect = -1;
        const bool checkAudio = SDL_getenv("CR_SELFTEST_SCENE_AUDIO") != nullptr;
        if (checkAudio) {
            if (cr3sound.voices().empty() || cr3sound.effects().empty())
                return std::fprintf(stderr,"scene audio test needs the sound asset packs\n"),1;
            if (v.audio.playVoice(cr3sound.voices().front()) < 0) return 1;
            oldEffect = v.audio.playSe(cr3sound.effects().front(), true);
            if (oldEffect < 0) return 1;
            v.voiceJobs.push_back({10,123});
            v.seJobs.push_back({10,456});
            v.pendingBgm = 15, v.pendingBgmAt = 10;
        }
        // (the boot logos first - not under the self-tests, which check the title itself)
        const bool selftest = checkAudio || sessionPicker || SDL_getenv("CR_SELFTEST_BAD_SAVE") || SDL_getenv("CR_SELFTEST_NEW_SESSION");
        if (!v.startCr3Title(!selftest)) return 1;
        if (SDL_getenv("CR_SELFTEST_BAD_SAVE")) {
            const std::string path = v.savePath(v.cr3SaveFile().c_str());
            if (std::filesystem::exists(std::filesystem::u8path(path))) return 1;
            const std::string broken = "CR3-U save 1\narea missing_area_fixture\n";
            if (!crstorage::replaceFile(path, broken)) return 1;
            v.cr3Title.stage = 5, v.cr3Title.stageClock = 0.5f;
            v.updateCr3Title(0.1f);
            if (v.cr3SavePending && v.cr3Playing) v.writeCr3Save(); // any unintended new-game autosave
            const bool safe = v.readSaveText() == broken && !v.cr3Playing && !v.cr3SavePending &&
                              v.cr3Title.stage == 4 && !v.saveMenu.notice.empty();
            SDL_RemovePath(path.c_str()); // this test's own synthetic file only
            SDL_Log("bad save: original bytes preserved, returned to file menu %s", safe ? "yes" : "NO");
            return safe ? 0 : 1;
        }
        if (SDL_getenv("CR_SELFTEST_NEW_SESSION")) {
            v.playSeconds = 456;
            v.game.setFlag(1500, true);
            v.cr3Title.stage = 5, v.cr3Title.stageClock = 0.5f;
            v.updateCr3Title(0.1f); // actual native title -> selected empty file -> prologue
            const bool clean = v.playSeconds == 0 && !v.game.flag(1500) && v.cr3Playing && v.areaMode;
            SDL_Log("native new session: fresh progress, zero playtime, prologue entered %s", clean ? "yes" : "NO");
            if (!clean) return 1;
            if (SDL_getenv("CR_SELFTEST_STORAGE")) {
                // Only an empty, isolated test profile may supply this fixture.
                const std::filesystem::path path = std::filesystem::u8path(v.savePath(v.cr3SaveFile().c_str()));
                std::error_code ec;
                if (!std::filesystem::create_directory(path, ec)) return 1;
                const bool rejected = !v.writeCr3Save() && v.cr3SavePending && v.cr3SaveRetryAt > v.uiClock &&
                                      std::filesystem::is_directory(path);
                if (!std::filesystem::remove(path, ec)) return 1;
                const bool recovered = v.writeCr3Save() && !v.cr3SavePending && v.cr3SaveRetryAt == 0;
                cr3::GameState loaded;
                const bool valid = loaded.load(v.readSaveText());
                std::filesystem::remove(path, ec);
                SDL_Log("native save storage: rejected write preserved destination, retry recovered %s", rejected && recovered && valid ? "yes" : "NO");
                return rejected && recovered && valid ? 0 : 1;
            }
            return 0;
        }
        if (sessionPicker) {
            const int problems = checkSessionUiForTest(v,sessionPicker);
            SDL_Log("native CR3 title session UI: %d problems",problems);
            if (problems) return 1;
        }
        if (checkAudio) {
            const bool clean = !v.audio.voicePlaying() && !v.audio.playing(oldEffect) &&
                               v.voiceJobs.empty() && v.seJobs.empty() && v.pendingBgm == 0 && v.audio.bgmTrack() == 33;
            SDL_Log("native CR3 title audio: old voice/effect and delayed cues cleared, title music selected %s",clean?"yes":"NO");
            if (!clean) return 1;
        }
    } else if (titleScreen) {
        v.playMode = true;
        v.startTitle();
    } else if (!gameSavePath.empty()) {
        v.playMode = true;
        if (!v.loadGameSave(gameSavePath, binary, data)) return 1;
    } else if (continueSave) {
        v.playMode = true;
        if (!v.cr3SavedArea().empty()) {
            if (!v.loadCr3Save()) return 1;
        } else if (!v.continueSave(binary, data)) return 1;
    } else if (!fieldName.empty()) {
        if (!v.loadField(fieldName, at, binary, data, callEntry)) return 1;
        if (creditsArg >= 0) v.returnMap = fieldName, v.startCredits(creditsArg);
    } else if (lights != "none") {
        if (v.loadLights(lights)) SDL_Log("lights: %s", lights.c_str());
        else SDL_Log("lights: %s has none (the engine's defaults)", lights.c_str());
    }
    v.load(start);
    if (!areaName.empty() && !v.loadArea(areaName, areaPlayerArg)) return 1;
    // (--chapter-jump x_y: script\\chapter_jump.nut's chapter_jump_<x_y> - the debug jump: its
    // FlgSet_Chapter_x_y's flags, party and goods, then ppJump - run on the new game, that place
    // entered and CR3-U's save1.txt written there, the title's tap to take it up)
    if (!chapterJumpArg.empty()) {
        cr3::EventRuntime jump(v.archive, v.game);
        v.game.next = cr3::GameState::Next();
        if (!jump.start("chapter_jump", "chapter_jump_" + chapterJumpArg)) {
            SDL_Log("chapter jump %s: %s", chapterJumpArg.c_str(), jump.error().c_str());
            return 1;
        }
        for (int k = 0; k < 600 && jump.running(); ++k) jump.tick();
        for (int f : flagsArg) v.game.setFlag(f, true); // (the jump's own flag reset undone for the test's)
        const std::string pop = v.game.next.popPoint;
        v.game.next = cr3::GameState::Next();
        SDL_Log("chapter jump %s: to %s", chapterJumpArg.c_str(), pop.c_str());
        v.cr3Playing = v.playMode = true;
        if (pop.size() <= 5 || !v.enterPopPoint(pop) || !v.writeCr3Save()) return 1;
        return 0;
    }
    if (model == "c001" && leaderDefaulted) v.leaderFollows = true, v.refreshLeader();
    v.stateArg = stateArg;
    v.chargeArg = chargeArg, v.gaugeArg = gaugeArg, v.foeEffectArg = foeEffectArg;
    if (battleId > 0 && v.archive.contains("data\\battle_field.mbe")) { // (CR3's: battle/cr3battle.hpp)
        if (battleLevelArg > 0) v.game.next.battleLevel = battleLevelArg;
        if (!v.startCr3Battle(battleId, battleFieldArg)) return 1;
    } else if (battleId > 0 && !v.startBattle(battleId, battleParty)) return 1;
    // the commands: chosen on the screen in a window (--fight manual, or --play), or given (--input)
    v.manualCommands = fightMode == 3 || !inputArg.empty() || (capture.empty() && !playFrom.empty());
    for (size_t p = 0; p < inputArg.size();) {
        const size_t e = inputArg.find_first_of(" ,", p);
        if (e != p) v.inputScript.push_back(inputArg.substr(p, e == std::string::npos ? std::string::npos : e - p));
        if (e == std::string::npos) break;
        p = e + 1;
    }
    if (battleId > 0 && fightMode) v.startFight(fightMode == 3 ? 2 : fightMode, fightSeed);
    if (!eventName.empty()) {
        if (!v.startEvent(eventName, vista, page)) return 1;
        for (float t = 0; t + cr3::EventRuntime::kTick * 0.5f < startTime; t += cr3::EventRuntime::kTick) {
            v.stepEvent();
            v.audio.update(cr3::EventRuntime::kTick);
        }
        startTime = 0;
    }
    if (!movieArg.empty()) v.game.movieRequest = movieArg, v.game.moviePlaying = true;
    if (!animName.empty()) {
        const std::string want = animName.size() > 5 && animName.compare(animName.size() - 5, 5, ".anim") == 0 ? animName : animName + ".anim";
        const auto it = std::find(v.fig.anims.begin(), v.fig.anims.end(), want);
        if (it == v.fig.anims.end()) return std::fprintf(stderr, "%s: not one of the figure's animations\n", want.c_str()), 1;
        v.loadAnim(v.fig, size_t(it - v.fig.anims.begin()));
    }
    if (v.fieldMode && animName.empty()) v.playMotion(v.fig, "fn01");
    // the title's choice: a new game, the save, the continue data (false: it failed)
    auto takeTitle = [&]() {
        if (v.titleMenu.stage != 0 || !v.titleMenu.action) return true;
        const int act = v.titleMenu.action;
        v.titleMenu.action = 0;
        v.newGame();
        if (act == 4) v.carryOver();
        const bool ok = act == 1 || act == 4 ? v.loadField(fieldName, at, binary, data, callEntry)
                                             : v.continueSave(binary, data, act == 2 ? "save1.txt" : "cont.txt");
        SDL_Log("title: %s", act == 1 ? "a new game" : act == 4 ? "a new game with the clear data" : act == 2 ? "the save loaded" : "the continue data");
        return ok;
    };
    auto frameSize = [&](int& w, int& h) {
        SDL_GetWindowSizeInPixels(win, &w, &h);
        if (dev->offscreen() && v.resW > 0 && v.resH > 0) w = v.resW, h = v.resH;
    };
    auto catchGlass = [&]() { // (frames not drawn: drawn as the screen breaks, to catch it)
        if (!v.glassPending && !v.cr3BattleRequest.active) return;
        int w = 0, h = 0;
        frameSize(w, h);
        v.draw(w, h);
        dev->endFrame(false);
    };
    if (v.playMode) { // --time: the game played that long first (60 frames a second), then --walk
        for (float t = 0; t + 0.5f / 60.0f < startTime; t += 1.0f / 60.0f) {
            v.advance(1.0f / 60.0f, 0, 0, false);
            catchGlass();
            if (!takeTitle()) return 1;
        }
        for (float t = 0; t < walkSeconds; t += 1.0f / 60.0f) v.advance(1.0f / 60.0f, walkX, walkY, true);
        if (tapAfter) v.tap(); // (--tap: then a tap, before --run)
        if (const char* row = SDL_getenv("CR3_CAPTURE_SETTINGS")) { // (tests: as below, before --run)
            if (v.areaMode) { // (CR3's camp: Options, its Other tab; -1 that alone)
                v.openCr3Camp();
                v.openCampOptions();
                v.campOptions.tab = 2;
            } else {
                v.optionsOpen = true, v.campOpen = !v.battleMode;
            }
            if (std::atoi(row) >= 0) v.openSettings(), v.settingsCursor = std::atoi(row);
        }
        for (float t = 0; t < runSeconds; t += 1.0f / 60.0f) v.advance(1.0f / 60.0f, 0, 0, false), catchGlass(); // (--run: on after the walk)
        runSeconds = 0;
        SDL_Log("play: after %.2f s (+ %.2f s walking) %s, %d battles skipped", startTime, walkSeconds,
                v.eventMode ? ("in the vista " + v.status).c_str() : ("on " + v.field.info().name).c_str(), v.battlesSkipped);
        startTime = 0;
    } else {
        for (float t = 0; v.fieldMode && t < walkSeconds; t += 1.0f / 60.0f) v.walk(1.0f / 60.0f, walkX, walkY, true);
    }
    if (v.fieldMode && walkSeconds > 0) SDL_Log("after --walk: %s at (%.3f %.3f %.3f)", v.field.info().name.c_str(), v.player[0], v.player[1], v.player[2]);
    v.time = v.shadingTime = startTime;
    v.pose();
    SDL_Log("%s%s", v.status.c_str(), v.animStatus().c_str());

    // a frame's size: the resolution where the device draws offscreen, else the window's
    auto describe = [&]() {
        int w = 0, h = 0;
        frameSize(w, h);
        // (the device's sceneSize follows the mode it last ran: this is the one set)
        const float r = v.upscale.mode == cr3::Upscaler::Off ? 1.0f : std::clamp(v.upscale.ratio, 1.0f, 3.0f);
        const int rw = std::max(int(float(w) / r), 1), rh = std::max(int(float(h) / r), 1);
        char buf[160];
        std::snprintf(buf, sizeof buf, "%dx%d%s, upscaler %s (scene %dx%d)", w, h, v.resW ? "" : " (the window's)", upscaleName(v.upscale).c_str(), rw, rh);
        return std::string(buf);
    };
    SDL_Log("output: %s", describe().c_str());

    int code = 0;
    if (!capture.empty()) { // one frame to a file
        int w = 0, h = 0;
        frameSize(w, h);
        // (a temporal upscaler first gathers a still frame's history: its jitter's phases)
        const int warmup = v.upscale.mode != cr3::Upscaler::Off ? 32 : 0;
        for (int k = 0; k < warmup; ++k) {
            v.draw(w, h);
            dev->endFrame(false);
        }
        // --run: frames as the window would show them, the event and animations going on
        if (v.battleMode && !v.playMode) { // (--time: that far into the battle, played at 60 a second)
            for (float t = 0; t + 0.5f / 60.0f < startTime; t += 1.0f / 60.0f) {
                v.advance(1.0f / 60.0f, 0, 0, false), v.pose();
                catchGlass(); // (the screen caught as it breaks)
                if (!takeTitle()) return 1; // (a game over's "try again": its save loaded)
            }
        }
        if (v.cr3Title.stage && !v.playMode) { // (CR3's title: --time that long on it, --tap then a tap, then --run)
            for (float t = 0; t + 0.5f / 60.0f < startTime; t += 1.0f / 60.0f) v.advance(1.0f / 60.0f, 0, 0, false), v.pose();
            if (tapAfter) v.tap();
        }
        if (const char* row = SDL_getenv("CR3_CAPTURE_SETTINGS"); row && !v.settingsOpen) { // (tests: the settings, that row in focus)
            if (v.areaMode) { // (CR3's camp: Options, its Graphics tab; -1 the Other tab)
                v.openCr3Camp();
                v.openCampOptions();
                v.campOptions.tab = std::atoi(row) >= 0 ? Viewer::kTabGraphics : 2;
                v.settingsCursor = std::max(std::atoi(row), 0);
            } else {
                v.optionsOpen = true, v.campOpen = !v.battleMode;
                if (std::atoi(row) >= 0) v.openSettings(), v.settingsCursor = std::atoi(row);
            }
        }
        for (int k = 0; k < int(runSeconds * 60.0f + 0.5f); ++k) {
            v.tickTime(1.0f / 60.0f);
            // (the field on in --walk's direction; a CR3 area's only for --walk's seconds)
            const bool walking = areaName.empty() || k < int(walkSeconds * 60.0f);
            float sx = walking ? walkX : 0.0f, sy = walking ? walkY : 0.0f;
            bool run = true;
            if (v.areaDrag.on) v.areaDrag.held += 1.0f / 60.0f;
            if (v.areaCam.on) v.areaCam.held += 1.0f / 60.0f;
            v.areaDragStick(sx, sy, run); // (--input drag:..: a finger's drag)
            v.advance(1.0f / 60.0f, sx, sy, run);
            v.pose();
            v.draw(w, h);
            dev->endFrame(false);
        }
        if (v.areaMode && v.areaWalker && walkSeconds > 0) {
            const cr3::Vec3 p = v.areaWalker->position();
            SDL_Log("after --walk: %s at (%.3f %.3f %.3f)", v.area.name.c_str(), p[0], p[1], p[2]);
        }
        if ((v.areaMode || v.cr3BattleMode) && tapAfter && !v.cr3Title.stage) { // (CR3's field or battle: --tap after --run, then 4 s on)
            v.tap();
            for (int k = 0; k < 240; ++k) v.tickTime(1.0f / 60.0f), v.advance(1.0f / 60.0f, 0, 0, false), v.pose();
        }
        v.draw(w, h);
        dev->endFrame(false);
        std::vector<uint8_t> px;
        bool recoveryOk = true;
        if (SDL_getenv("CR_SELFTEST_GRAPHICS")) {
            dev->readPixels(px, w, h);
            const auto before = px;
            size_t visible = 0;
            for (size_t i = 0; i + 3 < before.size(); i += 4)
                visible += int(before[i]) + before[i + 1] + before[i + 2] > 32;
            recoveryOk = visible >= before.size() / 4 / 10;
            SDL_Log("graphics recovery: visible scene pixels %zu (%s)", visible, recoveryOk ? "enough" : "FAILED");
            for (int cycle = 0; cycle < 3; ++cycle) {
                SDL_GL_DestroyContext(SDL_GL_GetCurrentContext());
                if (!SDL_GL_CreateContext(win) || !dev->restoreAfterContextLoss()) {
                    recoveryOk = false;
                    break;
                }
                v.draw(w, h);
                dev->endFrame(false);
                dev->readPixels(px, w, h);
                const bool sameFrame = !before.empty() && before == px && dev->takeErrors() == 0;
                recoveryOk &= sameFrame;
                SDL_Log("graphics recovery: cycle %d, identical scene frame %s", cycle + 1, sameFrame ? "yes" : "NO");
            }
        }
        const bool ok = recoveryOk && dev->readPixels(px, w, h) && saveBmp(capture.c_str(), px, w, h);
        SDL_Log("capture %s: %s", capture.c_str(), ok ? "written" : SDL_GetError());
        if (v.hdTextures) SDL_Log("hd textures: %d replaced, %d without one (%s)", v.hdLoaded, v.hdMissing, v.hdDir.c_str());
        code = ok ? 0 : 1;
    } else {
        bool running = true, dragging = false;
        // A controller, as the Vita's buttons (its own code - docs/CONTROLS.md): by position, ○ the right
        // button and × the bottom one (the settings' Swap ○ and × the other way); its presses as the
        // keys the menus take - ○ Return, × Backspace, the d-pad (or the left stick pushed all the way)
        // the arrows, repeating as InputEquipment's do (after 0.6 s, then every 0.08 s), L / R a list's
        // page, START the title's "Please Touch", □ held the fast-forward; △ (the port's own: the Vita's is
        // a touch) the field's tab. On the field the left stick walks, a long push running
        SDL_Gamepad* pad = nullptr;
        // The other controllers connected, open too: SDL sends a controller's buttons and sticks only once it's open, and
        // one pad can come as two (CRO-U #4: a Flydigi Vader 4 Pro listed twice as "Xbox 360 Controller", its input on the
        // second while the first was taken). A button on one of these, or a stick or trigger past half way, makes it `pad`
        std::vector<SDL_Gamepad*> morePads;
        SDL_Keycode padDir = 0;
        Uint64 padDirNext = 0;
        crinput::CancelWatch inputCancel;
        inputCancel.start(SDL_GetWindowID(win));
        crtime::LifecycleClock frameClock;
        if (!frameClock.start()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "lifecycle clock: %s", SDL_GetError());
            return 1;
        }
        auto consumeInputCancel = [&] {
            if (v.consumeInputCancel(inputCancel)) dragging = false, padDir = 0, padDirNext = 0;
        };
        auto pushKey = [](SDL_Keycode key) {
            SDL_Event k{};
            k.type = SDL_EVENT_KEY_DOWN;
            k.key.key = key;
            k.key.down = true;
            SDL_PushEvent(&k);
        };
        // CR3_PAD_SCRIPT (tests): a virtual controller, its buttons and stick set at their times - "1.5:east
        // 2:down 3:lx=1 4:lx=0" (a button is held 0.1 s; east / south / north / west, up / down / left /
        // right, l / r, start, back; lx / ly the left stick, rx / ry the right, -1 .. 1, y up positive; blur the window's focus
        // lost; plug another controller connected (pressed from then), unplug the first taken out (with
        // another left); use=<n> the n-th still connected pressed from then; foreign one not the run's own connected (ignored); key=<name> a key, alt+ with Alt; tap=<fx>:<fy> a finger's tap
        // there (the UI screen's fractions); shot=<file.bmp> the frame then; until=<text> the
        // later steps held till a log line has it - '_' a space -, their times from then; quit the end).
        // Each press of a held direction is logged
        struct PadStep {
            float at;
            std::string what;
        };
        std::vector<PadStep> padScript;
        std::string padShot;
        // (until=<text>: the steps after it wait for a log line with that text - '_' a space - and
        // their times count from then)
        struct PadWait {
            std::string text;
            bool seen = false;
            SDL_LogOutputFunction next = nullptr;
            void* nextData = nullptr;
        };
        static PadWait padWait;
        float padShift = 0;
        SDL_Joystick* testPad = nullptr;
        std::vector<SDL_Joystick*> testPads; // (plug's: the virtual controllers attached, the first the one at the start)
        SDL_VirtualJoystickDesc testDesc;
        SDL_INIT_INTERFACE(&testDesc);
        testDesc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        testDesc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        testDesc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        testDesc.name = "CR3-U test controller";
        if (const char* ps = SDL_getenv("CR3_PAD_SCRIPT")) {
            if (const SDL_JoystickID id = SDL_AttachVirtualJoystick(&testDesc)) testPad = SDL_OpenJoystick(id), testPads.push_back(testPad);
            SDL_GetLogOutputFunction(&padWait.next, &padWait.nextData);
            SDL_SetLogOutputFunction(
                [](void*, int category, SDL_LogPriority priority, const char* message) {
                    if (!padWait.text.empty() && message && std::strstr(message, padWait.text.c_str())) padWait.seen = true;
                    if (padWait.next) padWait.next(padWait.nextData, category, priority, message);
                },
                nullptr);
            std::string all = ps;
            for (size_t at = 0; at < all.size();) {
                const size_t sp = std::min(all.find(' ', at), all.size());
                const std::string t = all.substr(at, sp - at);
                if (const size_t c = t.find(':'); c != std::string::npos) padScript.push_back({float(std::atof(t.c_str())), t.substr(c + 1)});
                at = sp + 1;
            }
        }
        std::vector<std::pair<Uint64, SDL_GamepadButton>> testReleases;
        // (a test run - CR3_PAD_SCRIPT -: only its own virtual controllers, the test controller and plug's, opened and listened
        // to, by the IDs SDL gave them - any other gamepad connected, a real one or another program's, called "Xbox 360
        // Controller" or anything, left out, for nothing outside to press a test)
        const bool padTest = SDL_getenv("CR3_PAD_SCRIPT") != nullptr;
        auto padOwn = [&](SDL_JoystickID id) {
            return !padTest || std::any_of(testPads.begin(), testPads.end(), [&](SDL_Joystick* j) { return SDL_GetJoystickID(j) == id; });
        };
        auto padStick = [&](float& x, float& y) { // (the left stick, up positive; the Vita's 0.25 dead zone)
            x = pad ? float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f : 0.0f;
            y = pad ? -float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f : 0.0f;
            if (std::hypot(x, y) < 0.25f) x = y = 0;
        };
        auto takePad = [&](SDL_JoystickID which) { // (one of morePads pressed or pushed: it in use, the one before kept open)
            if (pad && SDL_GetGamepadID(pad) == which) return;
            for (size_t k = 0; k < morePads.size(); ++k)
                if (SDL_GetGamepadID(morePads[k]) == which) {
                    SDL_Gamepad* now = morePads[k];
                    morePads.erase(morePads.begin() + std::ptrdiff_t(k));
                    if (pad) morePads.push_back(pad);
                    pad = now, padDir = 0;
                    SDL_Log("controller: now %s", SDL_GetGamepadName(pad));
                    return;
                }
        };
        // (the window's point on the game's screen, letterboxed in the window at its own shape: its fractions)
        auto screenFraction = [&](float wx, float wy, float& fx, float& fy) {
            int ww = 1, wh = 1, pw = 1, ph = 1;
            SDL_GetWindowSize(win, &ww, &wh);
            SDL_GetWindowSizeInPixels(win, &pw, &ph);
            const float px = wx * float(pw) / float(std::max(ww, 1)), py = wy * float(ph) / float(std::max(wh, 1));
            const float sw = float(v.screenW), sh = float(v.screenH);
            // (the UI's screen: inside the frame - an offscreen device's scaled into the window to fit,
            // centred; GL's in the window's own pixels -, centred in it too)
            const float k = v.dev->offscreen() ? std::min(float(pw) / float(v.frameW), float(ph) / float(v.frameH)) : 1.0f;
            const float ox = (float(pw) - sw * k) * 0.5f, oy = (float(ph) - sh * k) * 0.5f;
            fx = (px - ox) / (sw * k), fy = (py - oy) / (sh * k);
        };
        const Uint64 firstFrame = SDL_GetTicksNS();
        // --fps (the settings' Frame Rate): each frame starts no sooner than its slot (the display's
        // vsync may hold it longer)
        Uint64 nextFrame = firstFrame, fpsSince = firstFrame;
        int fpsFrames = 0, totalFrames = 0;
        float measured = 0;
        const Uint64 started = firstFrame;
        Uint64 seenResumes = 0; // (frameClock.resumes() last seen: the surface made anew after each)
        while (running) {
            SDL_Event e;
            v.vita3kPickPoll();
            if (v.window && v.inputDialogShown() != SDL_TextInputActive(v.window)) { // (the text entry's typing: a phone's keyboard up with it)
                if (v.inputDialogShown()) SDL_StartTextInput(v.window);
                else SDL_StopTextInput(v.window);
            }
            while (SDL_PollEvent(&e)) {
                const bool cancelled = inputCancel.note(e);
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_ANDROID)
                // (a phone's keyboard, its view's size, its app's comings and goings: logged - GitHub issue 9, the screen
                // black from the name entry's keyboard on an iPhone SE: what happened then, from the player's cr3view.log)
                switch (e.type) {
                case SDL_EVENT_SCREEN_KEYBOARD_SHOWN: SDL_Log("phone: the keyboard shown"); break;
                case SDL_EVENT_SCREEN_KEYBOARD_HIDDEN: SDL_Log("phone: the keyboard hidden"); break;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: SDL_Log("phone: the view %dx%d px", e.window.data1, e.window.data2); break;
                case SDL_EVENT_WINDOW_METAL_VIEW_RESIZED: SDL_Log("phone: the Metal view resized"); break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: SDL_Log("phone: focus lost"); break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED: SDL_Log("phone: focus back"); break;
                case SDL_EVENT_WILL_ENTER_BACKGROUND: SDL_Log("lifecycle: going into the background"); break;
                case SDL_EVENT_DID_ENTER_FOREGROUND: SDL_Log("lifecycle: in front again"); break;
                default: break;
                }
#endif
                consumeInputCancel();
                if (cancelled) continue;
                if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && v.vs.screen == 11) { // (the Lucky Box's swipe: TouchSimpleMove)
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.spBoxPointer(fx, fy, 1);
                }
                if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && v.areaMode) { // (the goods' swipe: FieldGoodsMenu::TouchSimpleMove)
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.goodsPointer(fx, fy, 1);
                }
                if (e.type == SDL_EVENT_RENDER_DEVICE_RESET) {
                    if (e.render.windowID == SDL_GetWindowID(win) && !dev->restoreAfterContextLoss()) {
                        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "Unable to restore the OpenGL context");
                        code = 1;
                        running = false;
                        break;
                    }
                    continue;
                }
                if (e.type == SDL_EVENT_QUIT) running = false;
                else if (e.type == SDL_EVENT_TEXT_INPUT) v.typeInputDialog(e.text.text);
                else if (e.type == SDL_EVENT_KEY_DOWN) {
                    // (Android's Back: the menus' back, as Backspace)
                    const SDL_Keycode k = e.key.key == SDLK_AC_BACK ? SDLK_BACKSPACE : e.key.key;
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
                    if (k == SDLK_F11 || ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && (e.key.mod & SDL_KMOD_ALT))) {
                        if (!e.key.repeat) v.toggleFullscreen(); // (windowed <-> fullscreen: the Options' Display; anywhere, a held key once)
                        continue;
                    }
#endif
                    if (v.eventMode && v.event && v.event->vistaPaused) continue;
                    if (k == SDLK_BACKSPACE && v.toyCam.on && v.areaMode && v.cr3Camp.stage == 0) { // (the toy camera's back key: latched)
                        v.toyCamHardBack();
                        continue;
                    }
                    if (v.movie.mv && k != SDLK_RETURN && k != SDLK_KP_ENTER && k != SDLK_ESCAPE) continue;
                    if (v.lunchKey(k)) continue;
                    if (v.cr3OptionsOver()) { // (CR3-U's Options over the title or a battle: all its keys)
                        v.cr3CampKey(k);
                        continue;
                    }
                    if (v.saveMenuKey(k)) continue; // (CR3's save files)
                    if (v.cr3TitleKey(k)) continue; // (CR3's boot logos, its mode select)
                    if (v.inputDialogKey(k)) continue; // (CR3's text entry)
                    if (v.cr3Title.stage == 2 && v.cr3Camp.stage == 0 && (k == SDLK_O || k == SDLK_G)) { // (the title's Options)
                        v.openCr3OptionsFrom(1);
                        continue;
                    }
                    if ((k == SDLK_RETURN || k == SDLK_SPACE || k == SDLK_ESCAPE || k == SDLK_BACKSPACE) && v.geneGetTap()) continue; // (the gene obtained window's)
                    if (v.scriptGeneKey(k)) continue; // (an event's gene status / disposal)
                    if (v.geneSelectorKey(k)) continue; // (the VS tutorial's gene cards)
                    if ((k == SDLK_RETURN || k == SDLK_SPACE || k == SDLK_ESCAPE || k == SDLK_BACKSPACE) && v.collectList.open && v.collectList.scripted) {
                        v.chooseCollectList(-1); // (a script's collection: closed)
                        continue;
                    }
                    if (v.geneLabKey(k)) continue; // (the gene lab's keys: its back is Escape too)
                    if (v.spacePortKey(k)) continue; // (the Space Port's)
                    if (v.cr3ShopKey(k)) continue;   // (a CR3 shop's)
                    if (v.worldSelectKey(k)) continue; // (the world select's)
                    if (v.townMoveKey(k)) continue;    // (the town map's)
                    if (v.vsKey(k)) continue;       // (the VS mode's)
                    if (v.cr3CampKey(k)) continue;  // (CR3's camp: C opens it)
                    if (k == SDLK_ESCAPE) running = false;
                    if (k == SDLK_SPACE) v.paused = !v.paused;
                    // F1: the next resolution; F2: the upscaler's next mode (off, FSR 3.1 native
                    // AA .. ultra performance)
                    if (k == SDLK_F1) {
                        size_t i = 0;
                        while (i < std::size(kResolutions) && (kResolutions[i][0] != v.resW || kResolutions[i][1] != v.resH)) ++i;
                        i = (i + 1) % std::size(kResolutions);
                        v.resW = kResolutions[i][0], v.resH = kResolutions[i][1];
                        v.settings.resolution = int(i);
                        v.saveSettings();
                        dev->resetHistory();
                        SDL_Log("output: %s", describe().c_str());
                        continue;
                    }
                    if (k == SDLK_F2) {
                        cr3::UpscaleSettings u = v.upscale;
                        size_t q = 0;
                        while (q < std::size(kQualities) && kQualities[q].ratio != u.ratio) ++q;
                        if (u.mode == cr3::Upscaler::Off) u.mode = cr3::Upscaler::Fsr3, u.ratio = kQualities[0].ratio;
                        else if (q + 1 < std::size(kQualities)) u.ratio = kQualities[q + 1].ratio;
                        else u.mode = cr3::Upscaler::Off;
                        const std::string why = dev->upscalerProblem(u.mode);
                        if (!why.empty()) SDL_Log("upscaler: %s", why.c_str()), u.mode = cr3::Upscaler::Off;
                        v.settings.upscaler = int(u.mode);
                        for (size_t k = 0; k < std::size(kQualities); ++k)
                            if (kQualities[k].ratio == u.ratio) v.settings.quality = int(k);
                        v.applySettings(); // (the upscaler, MSAA and the textures' LOD bias with it)
                        v.saveSettings();
                        SDL_Log("output: %s", describe().c_str());
                        continue;
                    }
                    if (v.cr3BattleMode && v.cr3BattleKey(k)) continue; // (CR3's battle menus)
                    if (v.keyBuy.stage) { // (the gold key shop: Return yes, Backspace no, up / down one more or less)
                        if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_Y) v.chooseKeyBuy(v.kTapKeyYes);
                        else if (k == SDLK_BACKSPACE || k == SDLK_ESCAPE || k == SDLK_N) v.chooseKeyBuy(v.kTapKeyNo);
                        else if (k == SDLK_UP) v.chooseKeyBuy(v.kTapKeyReel + 2);
                        else if (k == SDLK_DOWN) v.chooseKeyBuy(v.kTapKeyReel + 3);
                        continue;
                    }
                    if (v.clearQuestShown()) { // (the cleared quest's detail: Return its OK)
                        if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) v.answerClearQuest();
                        continue;
                    }
                    if (v.choiceShown()) { // (an event's choice: 1, 2 or 3; the Vita's cursor)
                        if (v.choiceKey(k)) {
                        } else if (k >= SDLK_1 && k <= SDLK_3) v.answerChoice(int(k - SDLK_1));
                        else if (k >= SDLK_KP_1 && k <= SDLK_KP_3) v.answerChoice(int(k - SDLK_KP_1));
                        continue;
                    }
                    if (v.yesNoKey(k)) continue;
                    if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && v.listShown()) { // (a list's page: four rows on)
                        for (int r = 0; r < 4; ++r) pushKey(k == SDLK_PAGEUP ? SDLK_UP : SDLK_DOWN);
                        continue;
                    }
                    if (v.focusKey(k)) continue; // (the title's, the shop's and the party's buttons; the field's tab)
                    if (v.battleMode && v.choosing) {
                        v.battleKey(k);
                        continue;
                    }
                    if (v.campOpen) { // (the camp: Up / Down and Return, Backspace back)
                        v.campKey(k);
                        continue;
                    }
                    if (v.party.stage) { // (the party: 1 / 2, Left / Right, Return, Backspace)
                        v.partyKey(k);
                        continue;
                    }
                    if (v.shop.stage) { // (the shop: 1 .. 4 its buttons, Up / Down, Left / Right, Return, Backspace; Y / N)
                        v.shopKey(k);
                        continue;
                    }
                    if (v.world.stage) { // (the world select: Up / Down, Return, Backspace; Y / N its question)
                        v.worldKey(k);
                        continue;
                    }
                    if (v.pub.stage) { // (the pub: Left / Right, Return, Backspace; Y / N)
                        v.pubKey(k);
                        continue;
                    }
                    if (v.library.stage == 1) { // (the library: Up / Down, Return, Backspace)
                        v.libraryKey(k);
                        continue;
                    }
                    if (v.mapOpen) { // (the map: any key closes it)
                        v.audio.playSe(0xb5, false), v.mapOpen = false;
                        continue;
                    }
                    if (v.saveStage) { // (saving: Return yes, Backspace no)
                        if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_Y) v.saveAnswer(true);
                        else if (k == SDLK_BACKSPACE || k == SDLK_N) v.saveAnswer(false);
                        continue;
                    }
                    if (k == SDLK_TAB && v.fieldTabShown()) { // (the field's tab: open or closed; C the camp)
                        v.fieldTabTap(1);
                        continue;
                    }
                    if (k == SDLK_C && v.fieldTabShown()) {
                        v.fieldToken("camp");
                        continue;
                    }
                    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) v.tap();
                    if (v.eventMode || v.areaMode) continue; // (an area walked: the arrows are the player's, not the model browser's below)
                    ViewFigure& f = v.fig;
                    if (v.fieldMode) {
                        if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && !f.anims.empty())
                            v.loadAnim(f, (f.animIndex + (k == SDLK_PAGEDOWN ? 1 : f.anims.size() - 1)) % f.anims.size());
                        continue;
                    }
                    size_t to = v.current;
                    if (k == SDLK_RIGHT || k == SDLK_PAGEDOWN) to = (v.current + (k == SDLK_PAGEDOWN ? 10 : 1)) % v.models.size();
                    else if (k == SDLK_LEFT || k == SDLK_PAGEUP)
                        to = (v.current + v.models.size() * 10 - (k == SDLK_PAGEUP ? 10 : 1)) % v.models.size();
                    if (to != v.current) v.load(to);
                    if ((k == SDLK_UP || k == SDLK_DOWN) && !f.anims.empty())
                        v.loadAnim(f, (f.animIndex + (k == SDLK_DOWN ? 1 : f.anims.size() - 1)) % f.anims.size());
                } else if (e.type == SDL_EVENT_JOYSTICK_ADDED) { // (logged: what SDL found and whether it maps it as a gamepad - a pad that never takes shows here)
                    const SDL_JoystickID id = e.jdevice.which;
                    const char* name = SDL_GetJoystickNameForID(id);
                    SDL_Log("joystick: %s (%04x:%04x, type %d)%s", name ? name : "(unnamed)", unsigned(SDL_GetJoystickVendorForID(id)),
                            unsigned(SDL_GetJoystickProductForID(id)), int(SDL_GetJoystickTypeForID(id)), SDL_IsGamepad(id) ? "" : " - not a gamepad to SDL");
                } else if (e.type == SDL_EVENT_GAMEPAD_ADDED) { // (taken while none is in use - or the one held went quiet: a wireless pad's
                    // receiver keeps a dead handle); any other opened as well, for its input to come (morePads)
                    const SDL_JoystickID id = e.gdevice.which;
                    if (!padOwn(id)) {
                        SDL_Log("controller: %s ignored (test run)", SDL_GetGamepadNameForID(id) ? SDL_GetGamepadNameForID(id) : "(unnamed)");
                        continue;
                    }
                    if (!pad || !SDL_GamepadConnected(pad)) {
                        if (SDL_Gamepad* added = SDL_OpenGamepad(id)) {
                            if (pad) SDL_CloseGamepad(pad), padDir = 0;
                            pad = added;
                            SDL_Log("controller: %s", SDL_GetGamepadName(pad));
                        }
                    } else if (SDL_GetGamepadID(pad) != id && std::none_of(morePads.begin(), morePads.end(), [&](SDL_Gamepad* g) { return SDL_GetGamepadID(g) == id; }))
                        if (SDL_Gamepad* added = SDL_OpenGamepad(id)) {
                            morePads.push_back(added);
                            SDL_Log("controller: %s (also open: it takes over once it's pressed)", SDL_GetGamepadName(added));
                        }
                } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
                    for (size_t k = 0; k < morePads.size(); ++k)
                        if (SDL_GetGamepadID(morePads[k]) == e.gdevice.which) {
                            SDL_CloseGamepad(morePads[k]), morePads.erase(morePads.begin() + std::ptrdiff_t(k));
                            break;
                        }
                    if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
                        SDL_CloseGamepad(pad), pad = nullptr, padDir = 0;
                        if (!morePads.empty()) pad = morePads.front(), morePads.erase(morePads.begin()); // (another open one goes on)
                        int count = 0; // (else another still connected: that one goes on, not none until a new one comes)
                        if (!pad)
                            if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
                                for (int k = 0; k < count && !pad; ++k)
                                    if (ids[k] != e.gdevice.which && padOwn(ids[k])) pad = SDL_OpenGamepad(ids[k]);
                                SDL_free(ids);
                            }
                        SDL_Log("controller: %s", pad ? SDL_GetGamepadName(pad) : "none (taken out)");
                    }
                } else if ((e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && pad && SDL_GetGamepadID(pad) != e.gaxis.which) ||
                           (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && pad && SDL_GetGamepadID(pad) != e.gbutton.which)) {
                    // (a stick or trigger well off its rest on another open pad: that one in use now - a resting or nudged one, or a
                    // button let go, takes nothing; the one in use's sticks are read as they stand, below)
                    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(int(e.gaxis.value)) > 16000) takePad(e.gaxis.which);
                    continue;
                } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad) {
                    takePad(e.gbutton.which); // (a button on another open pad: that one in use now)
                    if (SDL_GetGamepadID(pad) != e.gbutton.which) continue;
                    const SDL_GamepadButton b = SDL_GamepadButton(e.gbutton.button);
                    const SDL_GamepadButton circle = v.settings.padSwap ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST;
                    const SDL_GamepadButton cross = v.settings.padSwap ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH;
                    if (v.moviePad(b) || v.vistaPad(b)) continue;
                    if (v.toyCam.on && v.areaMode && v.cr3FieldIdle()) { // (the toy camera: ○ the shutter, × back - the Vita's PadTrigger indices 7 / 5: codes 0xe / 0xd, the pad table's ○ / ×)
                        if (b == circle || b == cross) v.toyCamPress(b == circle);
                        continue;
                    }
                    if (b == SDL_GAMEPAD_BUTTON_WEST && v.goodsPad(false)) continue;
                    const bool shopList = v.shop.stage >= 3 && v.shop.kind > 0; // (ShopCutInPiupiuMenu: L / R the character)
                    using PP = Viewer::PadPress;
                    const PP press = b == circle ? PP::Confirm : b == cross ? PP::Cancel : b == SDL_GAMEPAD_BUTTON_NORTH ? PP::Triangle
                                   : b == SDL_GAMEPAD_BUTTON_DPAD_UP ? PP::Up : b == SDL_GAMEPAD_BUTTON_DPAD_DOWN ? PP::Down
                                   : b == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? PP::Left : b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? PP::Right : PP::None;
                    if (press != PP::None && v.cr3BarPad(press)) continue; // (the Vita's field buttons under its own)
                    if ((b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && v.cr3Shoulder(b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))
                        continue; // (the Vita's L / R over CR3's menus)
                    SDL_Keycode key = 0;
                    if (b == circle) key = SDLK_RETURN;
                    else if (b == cross) key = SDLK_BACKSPACE;
                    else if (b == SDL_GAMEPAD_BUTTON_NORTH) key = SDLK_TAB;
                    else if (b == SDL_GAMEPAD_BUTTON_WEST && v.vitaButtons() &&
                             (v.inMenu() || v.cr3Camp.stage || v.vs.screen || (v.activeEvents() && v.activeEvents()->geneLab().open))) key = SDLK_X;
                    else if (b == SDL_GAMEPAD_BUTTON_START && v.vitaButtons() && v.activeEvents() && v.activeEvents()->geneLab().open) key = SDLK_O;
                    else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && (v.inMenu() || v.cr3Title.stage == 4)) key = shopList ? SDLK_LEFT : SDLK_PAGEUP;
                    else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && (v.inMenu() || v.cr3Title.stage == 4)) key = shopList ? SDLK_RIGHT : SDLK_PAGEDOWN;
                    else if (b == SDL_GAMEPAD_BUTTON_START && v.titleMenu.stage >= 2 && v.titleMenu.stage <= 3) key = SDLK_RETURN;
                    else if (b == SDL_GAMEPAD_BUTTON_START && v.vitaButtons() && (v.cr3Title.stage == 2 || v.cr3Title.stage == 6)) // (CR3's TitleMenu, 0x81256cde: ○ or START its tap; the logos ended by it)
                        key = SDLK_RETURN, SDL_Log("title: START");
                    if (key) pushKey(key);
                } else if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_MOTION || e.type == SDL_EVENT_FINGER_UP ||
                           e.type == SDL_EVENT_FINGER_CANCELED) { // (the fingers SDL makes no mouse of: the field's second touch)
                    int ww = 1, wh = 1;
                    SDL_GetWindowSize(win, &ww, &wh);
                    float fx, fy;
                    screenFraction(e.tfinger.x * float(ww), e.tfinger.y * float(wh), fx, fy);
                    v.fingerEvent(e.type, e.tfinger.fingerID, fx, fy);
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT && e.button.which != SDL_TOUCH_MOUSEID &&
                           v.areaCamFree()) { // (CR3-U's: the right button's drag turns the field's camera)
                    float fx, fy;
                    screenFraction(e.button.x, e.button.y, fx, fy);
                    if (!v.areaCam.on) v.areaCamStart(fx, fy, true);
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT && v.areaCam.on && v.areaCam.mouse) {
                    v.areaCamEnd();
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && v.areaCam.on && !v.areaCam.own && (v.areaCam.mouse || e.motion.which == SDL_TOUCH_MOUSEID)) {
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.areaCamMove(fx, fy);
                    if (dragging && v.areaDrag.on && !v.areaDrag.own && !v.areaCam.mouse) v.areaDragMove(fx, fy);
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) { // (the left button - a touch's too -: the
                    // other buttons tap nothing, and letting one go doesn't end the left's drag)
                    v.pointerCancelled = false;
                    dragging = true;
                    float fx, fy;
                    screenFraction(e.button.x, e.button.y, fx, fy);
                    v.pointerTouch = e.button.which == SDL_TOUCH_MOUSEID;
                    v.pointerDown(fx, fy);
                    v.pointerTouch = false;
                }
                else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
                    if (e.button.which == SDL_TOUCH_MOUSEID && v.areaCam.on && !v.areaCam.own && !v.areaCam.mouse) {
                        v.areaCamEnd(); // (the camera's half let go)
                        dragging = false;
                        continue;
                    }
                    if (v.pointerCancelled) continue; // an interrupted gesture cannot activate or finish anything
                    float fx, fy;
                    screenFraction(e.button.x, e.button.y, fx, fy);
                    v.spBoxPointer(fx, fy, 2); // (the Lucky Box's swipe: TouchSimpleRelease)
                    if (v.goodsPointer(fx, fy, 2)) { dragging = false; continue; } // (the goods' swipe; its kept tap)
                    if (v.staffListRelease() || v.menuPointerUp(fx, fy)) { dragging = false; continue; }
                    if (!v.areaDrag.own) v.areaDragEnd();
                    v.worldSel.dragging = false; // (the planet let go: spun on)
                    v.town.dragging = false;    // (the town map let go)
                    dragging = false;
                    v.fastHeld = false;
                    if (v.fieldMode && v.keyLock.stage == 1) v.unlockPointer(0, 0, 2);
                    if (v.vslash.stage == 1) {
                        float fx, fy;
                        screenFraction(e.button.x, e.button.y, fx, fy);
                        v.vslashPointer(fx, fy, 2);
                    }
                    if (v.fieldMode && v.aim.stage == 2) {
                        float fx, fy;
                        screenFraction(e.button.x, e.button.y, fx, fy);
                        v.aimPointer(fx, fy, 2);
                    }
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && v.staffList.held) { // (the Options' Credits list dragged)
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.staffListMove(fx, fy);
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && v.menuSwipe.down) {
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.menuPointerMove(fx, fy);
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL && v.menuScroll(e.wheel.y > 0 ? -1 : e.wheel.y < 0 ? 1 : 0)) {
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && v.areaDrag.on && !v.areaDrag.own) {
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    v.areaDragMove(fx, fy);
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && v.fieldMode && (v.keyLock.stage == 1 || v.iai.stage == 2 || v.aim.stage == 2)) {
                    float fx, fy;
                    screenFraction(e.motion.x, e.motion.y, fx, fy);
                    if (v.iai.stage == 2) v.iaiPointer(fx, fy, 1);
                    else if (v.aim.stage == 2) v.aimPointer(fx, fy, 1);
                    else v.unlockPointer(fx, fy, 1);
                }
                else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && [&] { // (the world select's planet turned: in the screen's 960 x 640)
                             int ww = 1, wh = 1;
                             SDL_GetWindowSize(win, &ww, &wh);
                             return v.worldSelectDrag(e.motion.xrel * 960.0f / float(std::max(ww, 1)), e.motion.yrel * 640.0f / float(std::max(wh, 1)));
                         }()) {
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && [&] { // (the town map dragged: in the screen's 960 x 640)
                             int ww = 1, wh = 1;
                             SDL_GetWindowSize(win, &ww, &wh);
                             return v.townMoveDrag(e.motion.xrel * 960.0f / float(std::max(ww, 1)), e.motion.yrel * 640.0f / float(std::max(wh, 1)));
                         }()) {
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && [&] { // (the camp's model turned and sized: in the screen's 960 x 640)
                             int ww = 1, wh = 1;
                             SDL_GetWindowSize(win, &ww, &wh);
                             return v.cr3CampDrag(e.motion.xrel * 960.0f / float(std::max(ww, 1)), e.motion.yrel * 640.0f / float(std::max(wh, 1)));
                         }()) {
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && v.campOpen && v.campLink == 201) { // (the scenarios dragged up and down)
                    int ww = 1, wh = 1;
                    SDL_GetWindowSize(win, &ww, &wh);
                    v.scrollScenarios(-e.motion.yrel / float(std::max(wh, 1)) * 0.64f);
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL && v.settingsOpen) { // (the settings' list: a row up / down)
                    if (e.wheel.y != 0) v.settingsKey(e.wheel.y > 0 ? SDLK_UP : SDLK_DOWN);
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL && v.cr3Camp.stage == 9 && v.campOptions.tab >= Viewer::kTabCheats) { // (CR3's Options' Cheats or Graphics: a row up / down)
                    if (e.wheel.y != 0) v.campOptionsKey(e.wheel.y > 0 ? SDLK_UP : SDLK_DOWN);
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL && v.campOpen && v.campLink == 201) {
                    v.scrollScenarios(e.wheel.y > 0 ? -0.1f : 0.1f);
                } else if (e.type == SDL_EVENT_MOUSE_MOTION && dragging && !v.fieldMode) {
                    v.yaw -= e.motion.xrel * 0.4f;
                    v.pitch = std::clamp(v.pitch + e.motion.yrel * 0.4f, -89.0f, 89.0f);
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL && !v.fieldMode) {
                    v.zoom = std::clamp(v.zoom * (e.wheel.y > 0 ? 0.9f : 1.1f), 0.05f, 20.0f);
                }
            }
            consumeInputCancel();
            if (!running) break;
            // In a phone's background (iOS: from sceneWillResignActive till the scene is active again; Android's
            // event pump blocks there anyway): nothing advanced, nothing drawn - iOS refuses a background app's
            // GPU work, and MoltenVK's swapchain never presents again after it (CR1-U's iPhone: the picture
            // frozen on return, the game running on beneath it). The frame clock is stopped meanwhile. Back in
            // front, the window's Vulkan surface is made anew before the next present
            if (frameClock.backgrounded()) {
                SDL_Delay(20);
                continue;
            }
            if (const Uint64 n = frameClock.resumes(); n != seenResumes) {
                seenResumes = n;
                dev->surfaceChanged();
                SDL_Log("lifecycle: back from the background (%llu), the drawing surface made anew", (unsigned long long)n);
            }
            if (!takeTitle()) running = false;
            if (v.cr3Reboot) { // (GameMain::Reboot: SM_Reboot - the game's sounds and scenes dropped, the title again)
                v.cr3Reboot = false;
                v.leaveBattle();
                if (!v.startCr3Title()) running = false;
            }
            if (v.toTitle) { // (the options' Title Screen, yes: the title screen; --play without it from a new game again; else the end)
                v.toTitle = false;
                if (titleScreen) {
                    v.leaveBattle();
                    v.startTitle();
                } else if (v.playMode) {
                    v.leaveBattle();
                    v.newGame();
                    if (!v.loadField(fieldName, at, binary, data, callEntry)) running = false;
                } else running = false;
            }
            if (const Uint64 period = v.settings.fps > 0 ? Uint64(1000000000) / Uint64(v.settings.fps) : 0) {
                const Uint64 t = SDL_GetTicksNS();
                if (t < nextFrame) SDL_DelayPrecise(nextFrame - t);
                const Uint64 after = SDL_GetTicksNS();
                nextFrame = std::max(nextFrame + period, after > period ? after - period : 0); // (no catching up after a stall)
            }
            const Uint64 now = SDL_GetTicksNS();
            const float dt = frameClock.step();
            if (testPad) { // (CR3_PAD_SCRIPT's steps, by the seconds since the window opened)
                static const std::map<std::string, SDL_GamepadButton> kButtons = {
                    {"east", SDL_GAMEPAD_BUTTON_EAST}, {"south", SDL_GAMEPAD_BUTTON_SOUTH}, {"north", SDL_GAMEPAD_BUTTON_NORTH},
                    {"west", SDL_GAMEPAD_BUTTON_WEST}, {"up", SDL_GAMEPAD_BUTTON_DPAD_UP}, {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
                    {"left", SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {"right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT}, {"l", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
                    {"r", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}, {"start", SDL_GAMEPAD_BUTTON_START}, {"back", SDL_GAMEPAD_BUTTON_BACK}};
                const float since = float(double(now - started) / 1e9);
                if (!padWait.text.empty() && padWait.seen) padWait.text.clear(), padShift = since; // (the awaited line: on from here)
                while (padWait.text.empty() && !padScript.empty() && padScript.front().at + padShift <= since) {
                    const std::string w = padScript.front().what;
                    padScript.erase(padScript.begin());
                    if (w.rfind("until=", 0) == 0) { // (logged before it's awaited: the line itself no match)
                        std::string text = w.substr(6);
                        std::replace(text.begin(), text.end(), '_', ' ');
                        SDL_Log("test controller: until \"%s\"", text.c_str());
                        padWait.text = text, padWait.seen = false;
                        continue;
                    }
                    if (w.rfind("hold=", 0) == 0 || w.rfind("release=", 0) == 0) {
                        const bool hold = w.rfind("hold=", 0) == 0;
                        if (auto b = kButtons.find(w.substr(hold ? 5 : 8)); b != kButtons.end()) {
                            testReleases.erase(std::remove_if(testReleases.begin(), testReleases.end(), [&](const auto& release) { return release.second == b->second; }), testReleases.end());
                            SDL_SetJoystickVirtualButton(testPad, b->second, hold);
                        }
                    }
                    else if (w.rfind("lx=", 0) == 0) SDL_SetJoystickVirtualAxis(testPad, SDL_GAMEPAD_AXIS_LEFTX, Sint16(std::clamp(std::atof(w.c_str() + 3), -1.0, 1.0) * 32767));
                    else if (w.rfind("ly=", 0) == 0) SDL_SetJoystickVirtualAxis(testPad, SDL_GAMEPAD_AXIS_LEFTY, Sint16(-std::clamp(std::atof(w.c_str() + 3), -1.0, 1.0) * 32767));
                    else if (w.rfind("rx=", 0) == 0) SDL_SetJoystickVirtualAxis(testPad, SDL_GAMEPAD_AXIS_RIGHTX, Sint16(std::clamp(std::atof(w.c_str() + 3), -1.0, 1.0) * 32767));
                    else if (w.rfind("ry=", 0) == 0) SDL_SetJoystickVirtualAxis(testPad, SDL_GAMEPAD_AXIS_RIGHTY, Sint16(-std::clamp(std::atof(w.c_str() + 3), -1.0, 1.0) * 32767));
                    else if (w == "blur") {
                        SDL_Event focus{};
                        focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                        focus.window.windowID = SDL_GetWindowID(win);
                        SDL_PushEvent(&focus);
                    } else if (w == "plug") { // (another virtual controller connected; the steps press it from now)
                        if (const SDL_JoystickID id = SDL_AttachVirtualJoystick(&testDesc))
                            if (SDL_Joystick* j = SDL_OpenJoystick(id)) testPads.push_back(j), testPad = j, testReleases.clear();
                    } else if (w == "unplug") { // (the first one still connected taken out - with another left: the steps press the last)
                        if (testPads.size() > 1) {
                            const SDL_JoystickID id = SDL_GetJoystickID(testPads.front());
                            SDL_CloseJoystick(testPads.front()), testPads.erase(testPads.begin());
                            SDL_DetachVirtualJoystick(id);
                            testPad = testPads.back(), testReleases.clear();
                        }
                    } else if (w == "foreign") { // (a virtual controller not the run's own connected: a pad from outside, left out)
                        SDL_AttachVirtualJoystick(&testDesc);
                    } else if (w.rfind("use=", 0) == 0) { // (the steps press the N-th virtual controller still connected from now: use=1)
                        if (const size_t n = size_t(std::atoi(w.c_str() + 4)); n >= 1 && n <= testPads.size()) {
                            for (const auto& release : testReleases) SDL_SetJoystickVirtualButton(testPad, release.second, false);
                            testPad = testPads[n - 1], testReleases.clear();
                        }
                    } else if (w.rfind("key=", 0) == 0) { // (a key pressed: key=F11, key=alt+Return)
                        std::string name = w.substr(4);
                        SDL_Event key{};
                        key.type = SDL_EVENT_KEY_DOWN, key.key.down = true, key.key.windowID = SDL_GetWindowID(win);
                        if (name.rfind("alt+", 0) == 0) key.key.mod = SDL_KMOD_LALT, name = name.substr(4);
                        key.key.key = SDL_GetKeyFromName(name.c_str());
                        SDL_PushEvent(&key);
                    } else if (w.rfind("tap=", 0) == 0) { // (a finger's tap - press and release - at the UI screen's fractions: tap=0.5:0.4)
                        float fx = 0.5f, fy = 0.5f;
                        std::sscanf(w.c_str() + 4, "%f:%f", &fx, &fy);
                        int ww = 1, wh = 1, pw = 1, ph = 1; // (screenFraction's inverse)
                        SDL_GetWindowSize(win, &ww, &wh);
                        SDL_GetWindowSizeInPixels(win, &pw, &ph);
                        const float sw = float(v.screenW), sh = float(v.screenH);
                        const float k = v.dev->offscreen() ? std::min(float(pw) / float(v.frameW), float(ph) / float(v.frameH)) : 1.0f;
                        const float px = (float(pw) - sw * k) * 0.5f + fx * sw * k, py = (float(ph) - sh * k) * 0.5f + fy * sh * k;
                        for (const Uint32 type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                            SDL_Event m{};
                            m.type = type, m.button.windowID = SDL_GetWindowID(win), m.button.which = SDL_TOUCH_MOUSEID;
                            m.button.button = SDL_BUTTON_LEFT, m.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN, m.button.clicks = 1;
                            m.button.x = px * float(ww) / float(std::max(pw, 1)), m.button.y = py * float(wh) / float(std::max(ph, 1));
                            SDL_PushEvent(&m);
                        }
                    } else if (w.rfind("shot=", 0) == 0) {
                        padShot = w.substr(5);
                    } else if (w == "quit") {
                        SDL_Event quit{};
                        quit.type = SDL_EVENT_QUIT;
                        SDL_PushEvent(&quit);
                    } else if (auto b = kButtons.find(w); b != kButtons.end()) {
                        SDL_SetJoystickVirtualButton(testPad, b->second, true);
                        testReleases.push_back({now + 100000000, b->second});
                    }
                    SDL_Log("test controller: %s", w.c_str());
                }
                for (size_t r = 0; r < testReleases.size();)
                    if (testReleases[r].first <= now) SDL_SetJoystickVirtualButton(testPad, testReleases[r].second, false), testReleases.erase(testReleases.begin() + long(r));
                    else ++r;
            }
            SDL_Gamepad* livePad = nullptr;
            if (pad) {
                float ax, ay;
                padStick(ax, ay);
                bool held = ax != 0 || ay != 0 ||
                            std::hypot(float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)), float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY))) >= 0.25f * 32767;
                for (auto button : {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_WEST})
                    held = held || SDL_GetGamepadButton(pad, button);
                held = held || SDL_GetGamepadButton(pad, v.settings.padSwap ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST);
                if (v.padHeldOver.live(held)) livePad = pad;
            }
            v.cr3CampPadHeld(livePad && SDL_GetGamepadButton(pad, v.settings.padSwap ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST));
            if (livePad) { // (the d-pad, or the stick pushed all the way: a direction's press, then its repeats)
                float ax, ay;
                padStick(ax, ay);
                SDL_Keycode d = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)      ? SDLK_UP
                                : SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)  ? SDLK_DOWN
                                : SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)  ? SDLK_LEFT
                                : SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? SDLK_RIGHT
                                                                                           : 0;
                if (!d && std::max(std::abs(ax), std::abs(ay)) >= 0.9f)
                    d = std::abs(ay) >= std::abs(ax) ? (ay > 0 ? SDLK_UP : SDLK_DOWN) : (ax > 0 ? SDLK_RIGHT : SDLK_LEFT);
                auto padPress = [&] {
                    if (v.cr3BarCursorOn()) return; // (the Vita's field buttons: its cursor by the presses alone)
                    pushKey(d);
                    if (testPad) SDL_Log("test controller: pressed %s", SDL_GetKeyName(d));
                };
                if (d != padDir) {
                    padDir = d;
                    if (d) padPress(), padDirNext = now + 600000000;
                } else if (d && now >= padDirNext) {
                    padPress(), padDirNext = now + 80000000;
                }
            }
            ++fpsFrames, ++totalFrames;
            if (now - fpsSince >= 500000000) {
                measured = float(double(fpsFrames) * 1e9 / double(now - fpsSince));
                fpsFrames = 0, fpsSince = now;
            }
            if (!v.paused) v.tickTime(dt);
            if (!v.paused && v.battleMode && !v.fieldMode && !v.eventMode) v.advance(dt, 0, 0, false);
            // (CR3's battles too: one an event or an encounter starts turns the field and the event off,
            // and without this nothing advanced it - the screen's glass held, Battle_Start_Base never run)
            if (!v.paused && (v.eventMode || v.fieldMode || v.areaMode || v.cr3BattleMode || v.credits.stage || v.titleMenu.stage || v.cr3Title.stage)) { // the arrows / WASD run, with Shift walk (the title: its clock)
                const bool* keys = SDL_GetKeyboardState(nullptr);
                if (keys[SDL_SCANCODE_F] || (livePad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST) &&
                    v.cr3Camp.stage == 0 && !v.vs.screen && !v.movie.mv && (!v.cr3FieldIdle() || v.shownGoods().empty()))) v.fastHeld = true;
                else if (!(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK)) v.fastHeld = false;
                float sx = float((keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) - (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]));
                float sy = float((keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) - (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]));
                bool run = !(keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);
                if (livePad && !v.fieldTabOpen) { // (Fld2TaskPlayer::CalcPlayerMoveDir 0x810d60c0: a light tilt walks, further runs)
                    float ax, ay;
                    padStick(ax, ay);
                    const float dx = float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) - float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
                    const float dy = float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) - float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN));
                    if (ax != 0 || ay != 0) sx = ax, sy = ay, run = std::hypot(ax, ay) >= 0.55f;
                    else if ((dx != 0 || dy != 0) && !v.cr3BarCursorOn()) sx = dx, sy = dy, run = true; // (the d-pad the Vita's cursor's while it's up)
                }
                if (v.areaDrag.on) v.areaDrag.held += dt;
                if (v.areaCam.on) v.areaCam.held += dt;
                if (livePad) { // (the right stick: the Vita's camera, its 0.25 dead zone)
                    float rx = float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767.0f, ry = float(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
                    if (std::hypot(rx, ry) < 0.25f) rx = ry = 0;
                    v.myPagePadScroll(ry, dt);
                    v.areaCamStick(rx, ry, dt);
                }
                v.areaDragStick(sx, sy, run); // (a finger's drag: the field's stick)
                v.advance(dt, sx, sy, run);
            }
            v.wrapMotionTime();
            v.pose();
            if (!titleScreen) // (the viewer's: what it shows; the game's own title stays "Chaos Rings III", set once)
                SDL_SetWindowTitle(win, ("CR3-U viewer (" + std::string(cr3::backendName(dev->windowFlags() & SDL_WINDOW_VULKAN ? cr3::Backend::Vulkan : cr3::Backend::OpenGL)) + ", " +
                                         describe() + ", " + std::to_string(int(measured + 0.5f)) + " fps) - " + v.status + v.animStatus()).c_str());
            int w = 0, h = 0;
            frameSize(w, h);
            if (!padShot.empty()) { // (CR3_PAD_SCRIPT's shot=: this frame to a file, as --capture writes one)
                v.draw(w, h);
                dev->endFrame(false);
                std::vector<uint8_t> px;
                const bool ok = dev->readPixels(px, w, h) && saveBmp(padShot.c_str(), px, w, h);
                SDL_Log("test controller: shot %s %s", padShot.c_str(), ok ? "written" : SDL_GetError());
                padShot.clear();
            }
            v.draw(w, h);
            dev->endFrame(true);
        }
        const double secs = double(SDL_GetTicksNS() - started) / 1e9;
        SDL_Log("%d frames in %.1f s: %.1f a second (aiming at %s)", totalFrames, secs, totalFrames / std::max(secs, 1e-3),
                fps ? std::to_string(fps).c_str() : "the display's rate");
    }
    v.unload(v.fig);
    v.unload(v.mapFigure);
    v.unload(v.vistaMap);
    v.unload(v.secondMap);
    v.unload(v.battleMap);
    for (auto& u : v.battleUnits) v.unload(u.fig);
    for (auto* wl : {&v.vistaWindow, &v.vistaName, &v.narrationWindow, &v.conversationWindow, &v.tutorialMenuWindow,
                     &v.helpWindow, &v.annoWindow, &v.announceWindow, &v.announceTopWindow, &v.announceMidWindow,
                     &v.announceBotWindow, &v.systemWindow, &v.itemWindow})
        v.unload(wl->fig), v.unload(wl->positionFig);
    v.unload(v.conversationCursor);
    for (ViewFigure& f : v.cutInFigures) v.unload(f);
    v.unload(v.pageCursor);
    for (auto& c : v.cr3CutIns) v.unload(c.position), v.unload(c.portrait), v.unload(c.menu), v.unload(c.effect);
    v.unload(v.mapNameParts.position), v.unload(v.mapNameParts.menu), v.unload(v.mapNameParts.name);
    for (auto& d : v.mapNameParts.digits) v.unload(d);
    for (auto* p : {&v.messageButton, &v.vistaPageCursor, &v.announcePageCursor, &v.vistaFastButton, &v.vistaStopButton, &v.tutorialMenuPicture})
        v.unload(p->position), v.unload(p->fig);
    for (auto& q : v.textQuads) dev->destroy(q.tex), dev->destroy(q.edge);
    for (auto& q : v.nameQuads) dev->destroy(q.tex), dev->destroy(q.edge);
    for (ViewFigure& g : v.eventFigures) v.unload(g);
    for (ViewFigure& g : v.eventHeads) v.unload(g);
    for (auto& slots : v.eventAttachments)
        for (auto& [slot, att] : slots) v.unload(att.fig);
    if (v.white.id) dev->destroy(v.white);
    if (v.crossFadeTexture.id) dev->destroy(v.crossFadeTexture);
    if (v.cr3GlassTexture.id) dev->destroy(v.cr3GlassTexture);
    if (v.glassTexture.id) dev->destroy(v.glassTexture);
    for (ViewFigure& g : v.gimmicks) v.unload(g);
    for (auto& [k, q] : v.uiTexts) dev->destroy(q.tex), dev->destroy(q.edge);
    for (auto& [k, t] : v.textures) dev->destroy(t);
    dev->shutdown();
    SDL_DestroyWindow(win);
    v.audio.close(); // (its SDL streams and device before SDL goes: the Viewer outlives SDL_Quit)
    SDL_Quit();
    return code;
}
