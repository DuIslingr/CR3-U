#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX // (archive.h brings <windows.h>: its min / max macros would take std::min)
#endif
#include "viewer/setup.hpp"
#include "platform/atomic_file.hpp"
#include "platform/dialogs.hpp"
#include "platform/ui_text.hpp"
#include "gfx/text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <functional>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include <filesystem>
#include <memory>
#include <sstream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#ifdef CR_HAVE_VITA_DECRYPT
#include "assets/vita_pfs.hpp"
#include "crypto/crypto.hpp"
#endif
#ifdef CR_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

#if defined(CR_HAVE_ZLIB) || defined(CR3_HAVE_ZLIB)
#include <zlib.h>
#endif

namespace cr3 {

namespace {

using uitext::tr;
using uitext::trf;

std::string withSlash(std::string p) {
    if (!p.empty() && p.back() != '/' && p.back() != '\\') p += '/';
    return p;
}
bool isDir(const std::string& p) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(p.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}
std::string parentOf(std::string p) {
    while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    const size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? std::string() : p.substr(0, s + 1);
}
std::string baseName(std::string p) {
    while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    const size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}
bool endsWith(const std::string& s, const char* tail) {
    const size_t n = std::strlen(tail);
    if (s.size() < n) return false;
    for (size_t k = 0; k < n; ++k)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + k])) != tail[k]) return false;
    return true;
}

bool exists(const std::string& p) { return SDL_GetPathInfo(p.c_str(), nullptr); }
std::filesystem::path fsPath(const std::string& s) { // (UTF-8, as SDL's paths are)
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
    return std::filesystem::u8path(s);
#endif
}

// ---- the port's own names in the shared folders (setup.hpp, kOwnTag)

// ".cr3.<role>": a hidden one's whole name (".cr3.unpack"), a staged or set-aside one's tail ("<name>.cr3.part")
std::string ownName(const char* role) { return std::string(".") + kOwnTag + "." + role; }
// (the trilogy's vita/PCSG00457/: the four ports' one folder - its .part and .old are the shared protocol's, untagged)
bool trilogyShared(const std::string& done) { return baseName(done) == "PCSG00457"; }
// `done`'s staged copy and the one set aside (a folder's keep its separator)
std::string tailed(const std::string& done, const char* role) {
    std::string d = done;
    const bool slash = !d.empty() && (d.back() == '/' || d.back() == '\\');
    while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
    return d + (trilogyShared(d) ? "." + std::string(role) : ownName(role)) + (slash ? "/" : "");
}
std::string partOf(const std::string& done) { return tailed(done, "part"); }
std::string oldOf(const std::string& done) { return tailed(done, "old"); }

// A phone (Android): no folder dialog - a folder is copied in over USB, then found where it was
// put -, and the picker's files are content:// URIs, copied into the game folder before they're
// read. (CRU_SETUP_PHONE: a test's, on a PC)
bool phone() {
#ifdef SDL_PLATFORM_ANDROID
    return true;
#else
    static const bool on = SDL_getenv("CRU_SETUP_PHONE") != nullptr;
    return on;
#endif
}
// An iPhone or iPad: not a phone() - its document picker (platform/ios_picker.mm) opens folders too,
// read in place with their whole tree, and its files are paths: the desktop's flow (a Vita dump's folder,
// Vita3K's, the fan translation's chosen, not copied in first) -, but its game folder is the app's
// Documents, which the Files app copies into: found with Look again, as a phone's over USB. A file the
// picker opens is that file alone (its security scope), not the unpacked .app around it: the .app
// itself is chosen, or copied into ios/
bool ios() {
#ifdef SDL_PLATFORM_IOS
    return true;
#else
    return false;
#endif
}

// the folder and what's under it, gone (the port's own unpacking, when it turns out not the game). A symlink - the
// folder itself (a .part or .picked left pointing out of the game folder) or one in it - goes as a link: what it points to
// is never entered (std::filesystem::remove_all; the trailing slash dropped first, or "link/" would be its target)
void removeTree(const std::string& dir) {
    std::string d = dir;
    while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::u8path(d), ec);
}

// `from` put in `to`'s place (a rename), the folder there before kept aside as <to>.cr3.old (oldOf; the trilogy's shared
// PCSG00457.old) until the new one is in: put back where it can't be (nothing lost when the rename fails), removed where
// it is. One a run cut short left with no <to>: put back first (where it can't be, nothing is done: that .old is the only copy)
bool promote(const std::string& from, const std::string& to) {
    std::string d = to;
    while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
    const std::string old = oldOf(d);
    if (exists(old) && !exists(d) && !SDL_RenamePath(old.c_str(), d.c_str())) return false;
    if (exists(old)) removeTree(old);
    const bool had = exists(d);
    if (had && !SDL_RenamePath(d.c_str(), old.c_str())) return false;
    if (SDL_RenamePath(from.c_str(), d.c_str())) {
        if (had) removeTree(old);
        return true;
    }
    if (had) SDL_RenamePath(old.c_str(), d.c_str());
    return false;
}

// ---- copying, its bytes counted (the progress bar's)

uint64_t fileBytes(const std::string& p) {
    SDL_PathInfo info{};
    return SDL_GetPathInfo(p.c_str(), &info) ? info.size : 0;
}
uint64_t treeBytes(const std::string& dir) {
    uint64_t total = 0;
    SDL_EnumerateDirectory(
        dir.c_str(),
        [](void* user, const char* parent, const char* name) -> SDL_EnumerationResult {
            const std::string p = std::string(parent) + name;
            *static_cast<uint64_t*>(user) += isDir(p) ? treeBytes(withSlash(p)) : fileBytes(p);
            return SDL_ENUM_CONTINUE;
        },
        &total);
    return total;
}
struct Copier {
    std::function<void(double)> progress;
    uint64_t total = 0, done = 0;
    bool file(const std::string& from, const std::string& to) {
        std::FILE* in = std::fopen(from.c_str(), "rb");
        if (!in) return false;
        std::FILE* out = std::fopen(to.c_str(), "wb");
        if (!out) return std::fclose(in), false;
        std::vector<uint8_t> buf(1 << 20);
        bool ok = true;
        for (size_t n; ok && (n = std::fread(buf.data(), 1, buf.size(), in)) > 0;) {
            ok = std::fwrite(buf.data(), 1, n, out) == n;
            done += n;
            if (progress && total) progress(double(done) / double(total));
        }
        ok = ok && !std::ferror(in);
        std::fclose(in);
        ok = std::fclose(out) == 0 && ok;
        if (!ok) SDL_RemovePath(to.c_str());
        return ok;
    }
    bool tree(const std::string& from, const std::string& to) {
        if (!isDir(to) && !SDL_CreateDirectory(to.c_str())) return false;
        struct Ctx {
            Copier* c;
            std::string to;
            bool ok = true;
        } ctx{this, withSlash(to)};
        const bool listed = SDL_EnumerateDirectory( // (false: `from` can't be listed - not copied, though nothing in it failed)
            from.c_str(),
            [](void* user, const char* parent, const char* name) -> SDL_EnumerationResult {
                Ctx& x = *static_cast<Ctx*>(user);
                const std::string p = std::string(parent) + name;
                x.ok = isDir(p) ? x.c->tree(withSlash(p), x.to + name) : x.c->file(p, x.to + name);
                return x.ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
            },
            &ctx);
        return listed && ctx.ok;
    }
};

// what the last failure was - the callers that try the next folder when one can't be written tell it
// by this, not by its message (translated)
enum class Failed { Other, CantBe, CantBeWritten, NotInIt };
Failed& lastFailed() {
    static Failed f = Failed::Other;
    return f;
}
bool fail(std::string* error, const std::string& why, Failed kind = Failed::Other) {
    lastFailed() = kind;
    if (error) *error = why;
    return false;
}
// (a size in GB, as the messages give it)
std::string gb(double bytes) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", bytes / 1e9);
    return text;
}

// ---- a test's answers (CRU_SETUP_ANSWERS: no windows), else the system's dialogs, waited for
// (they answer on their own threads)

struct Script {
    bool on = false;
    std::vector<std::string> left;
};
Script& script() {
    static Script s = [] {
        Script x;
        if (const char* a = SDL_getenv("CRU_SETUP_ANSWERS")) {
            x.on = true;
            std::string all = a;
            for (size_t at = 0; at <= all.size();) {
                const size_t e = std::min(all.find(';', at), all.size());
                if (e > at) x.left.push_back(all.substr(at, e - at));
                at = e + 1;
            }
        }
        return x;
    }();
    return s;
}

bool& headless() { // (setSetupHeadless: no window, the notes logged alone)
    static bool on = false;
    return on;
}
std::string answer(const std::string& asked) {
    Script& s = script();
    if (s.left.empty()) {
        SDL_Log("setup (scripted): %s - no answer left: Quit", asked.c_str());
        return {};
    }
    std::string a = s.left.front();
    s.left.erase(s.left.begin());
    SDL_Log("setup (scripted): %s -> %s", asked.c_str(), a.c_str());
    return a;
}

struct Answer {
    std::mutex m;
    std::atomic<bool> done{false};
    std::vector<std::string> paths;
};
void SDLCALL answered(void* user, const char* const* list, int) {
    Answer& a = *static_cast<Answer*>(user);
    {
        std::lock_guard<std::mutex> lock(a.m);
        if (list)
            for (int k = 0; list[k]; ++k) a.paths.push_back(list[k]);
    }
    a.done = true;
}
std::vector<std::string> waitFor(Answer& a) {
    while (!a.done) {
        SDL_PumpEvents();
        SDL_Delay(15);
    }
    std::lock_guard<std::mutex> lock(a.m);
    return a.paths;
}
std::vector<std::string> localize(const SetupGame& g, const std::vector<std::string>& picked); // (below)
std::vector<std::string> pickFiles(const SetupGame& g, const SDL_DialogFileFilter* filters, int n, bool many) {
    if (script().on) {
        std::vector<std::string> out;
        const std::string a = answer("files");
        for (size_t at = 0; at < a.size();) {
            const size_t e = std::min(a.find('|', at), a.size());
            if (e > at) out.push_back(a.substr(at, e - at));
            at = e + 1;
        }
        return localize(g, out);
    }
    const SDL_DialogFileFilter any[] = {{tr("Any file"), "*"}};
    if (phone()) { // (Android's picker filters by MIME type, and an .ipa, an .obb, an .apks have none: every file shown)
        filters = any, n = 1;
    }
    Answer a;
    crShowOpenFileDialog(answered, &a, nullptr, filters, n, nullptr, many);
    return localize(g, waitFor(a));
}
std::string pickFolder() {
    if (script().on) return answer("a folder");
    Answer a;
    crShowOpenFolderDialog(answered, &a, nullptr, nullptr, false);
    const std::vector<std::string> p = waitFor(a);
    return p.empty() ? std::string() : p.front();
}

// ---- the setup's own screen (a desktop's: Linux, Windows, macOS): its progress and its questions in a
// window of its own, answered with the mouse, the keys or a gamepad - a system message box takes the
// mouse alone, and in a Steam Deck's Gaming Mode (gamescope: every window full screen) the pad had no
// way past it. The text in a system font through FreeType, sized to the window (gamescope stretches a
// small window: SDL's 8x8 debug font, which the progress window drew in, came out a blur); SDL's
// debug font, scaled up whole, only where no font file is found. Phones keep the system's boxes
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
#define CR_SETUP_SCREEN 1
#endif

#ifdef CR_SETUP_SCREEN
TextRasterizer& setupFont() { // (loaded once, the first window's)
    static TextRasterizer font;
    static bool tried = false;
    if (!tried) {
        tried = true;
        const char* windir = SDL_getenv("WINDIR");
        const std::string win = std::string(windir ? windir : "C:/Windows") + "/Fonts/";
        for (const std::string& path : {std::string("/usr/share/fonts/noto/NotoSans-Regular.ttf"), std::string("/usr/share/fonts/TTF/DejaVuSans.ttf"),
                                        std::string("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"), std::string("/usr/share/fonts/dejavu/DejaVuSans.ttf"),
                                        std::string("/usr/share/fonts/liberation/LiberationSans-Regular.ttf"), std::string("/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"),
                                        std::string("/usr/share/fonts/google-noto/NotoSans-Regular.ttf"), win + "segoeui.ttf", win + "arial.ttf",
                                        std::string("/System/Library/Fonts/Supplemental/Arial.ttf"), std::string("/System/Library/Fonts/Helvetica.ttc")})
            if (font.load(path)) break;
        if (font.loaded()) // (the menus' Japanese, Chinese, Korean, Cyrillic: a CJK font after it)
            for (const std::string& path : {std::string("/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"), std::string("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"),
                                            std::string("/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc"), win + "meiryo.ttc", win + "msgothic.ttc",
                                            std::string("/System/Library/Fonts/Hiragino Sans GB.ttc")})
                if (font.addFallback(path)) break;
        SDL_Log("setup: its text in %s", font.loaded() ? font.path().c_str() : "SDL's debug font (no font file found)");
    }
    return font;
}

class Screen {
public:
    explicit Screen(const char* title, int w, int h) {
        SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD); // (before the game's window: SDL may not be up yet)
        // (gamescope - a Steam Deck's Gaming Mode -: the whole screen, its text sized to it; gamescope showed a
        // resizable window as it was, small in a corner)
        const bool gamescope = SDL_getenv("GAMESCOPE_WAYLAND_DISPLAY") != nullptr;
        const SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | (gamescope ? SDL_WINDOW_FULLSCREEN : SDL_WINDOW_RESIZABLE);
        if (!SDL_CreateWindowAndRenderer(title, w, h, flags, &win_, &r_)) {
            SDL_Log("setup: no window (%s)", SDL_GetError());
            return;
        }
        SDL_SetRenderVSync(r_, 1);
        SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
        int n = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
            for (int k = 0; k < n; ++k)
                if (SDL_Gamepad* p = SDL_OpenGamepad(ids[k])) pads_.push_back(p);
            SDL_free(ids);
        }
    }
    ~Screen() {
        if (quit_) { // (seen here, swallowed with the rest: handed on)
            SDL_Event q{};
            q.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&q);
        }
        for (auto& [key, t] : cache_) SDL_DestroyTexture(t.tex);
        for (SDL_Gamepad* p : pads_) SDL_CloseGamepad(p);
        if (r_) SDL_DestroyRenderer(r_);
        if (win_) SDL_DestroyWindow(win_);
    }
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;
    bool ok() const { return r_ != nullptr; }

    // the bar: `label` over it, `f` 0 .. 1 of it; `notes` (what the setup told meanwhile) under it
    void progress(const std::string& label, double f, const std::vector<std::string>& notes) {
        if (!r_) return;
        pump();
        begin();
        const float u = unit(), x = pad(), wid = width() - 2 * x;
        float y = height() * 0.30f;
        y = paragraph(label, x, y, wid, 1.15f) + 0.6f * u;
        const SDL_FRect track{x, y, wid, 0.9f * u}, bar{x, y, float(wid * std::clamp(f, 0.0, 1.0)), 0.9f * u};
        SDL_SetRenderDrawColor(r_, 50, 60, 72, 255);
        SDL_RenderFillRect(r_, &track);
        SDL_SetRenderDrawColor(r_, 90, 200, 200, 255);
        SDL_RenderFillRect(r_, &bar);
        y += 2.0f * u;
        for (const std::string& n : notes) y = paragraph(n, x, y, wid, 0.8f, 170) + 0.4f * u;
        SDL_RenderPresent(r_);
    }

    // the bar with a button under it (`cancel`'s label): true once it is pressed - a click, Return, Space, Escape, a
    // gamepad's A, B or Start, Android's back -, or the window is closed. The program asked to end (SIGTERM, a logout):
    // pressed too, and the request handed on as the screen goes
    bool progressCancel(const std::string& label, double f, const std::string& cancel) {
        if (!r_) return false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: quit_ = cancel_ = true; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: cancel_ = true; break;
            case SDL_EVENT_KEY_DOWN:
                if (!e.key.repeat && (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_AC_BACK || e.key.key == SDLK_RETURN ||
                                      e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE))
                    cancel_ = true;
                break;
            case SDL_EVENT_GAMEPAD_ADDED:
                if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(p);
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
                const auto b = SDL_GamepadButton(e.gbutton.button);
                if (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_EAST || b == SDL_GAMEPAD_BUTTON_START || b == SDL_GAMEPAD_BUTTON_BACK) cancel_ = true;
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                float px = e.button.x, py = e.button.y;
                SDL_RenderCoordinatesFromWindow(r_, e.button.x, e.button.y, &px, &py);
                const SDL_FRect& b = cancelRect_;
                if (e.button.button == SDL_BUTTON_LEFT && px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h) cancel_ = true;
                break;
            }
            default:
                break;
            }
        }
        begin();
        const float u = unit(), x = pad(), wid = width() - 2 * x;
        float y = height() * 0.25f;
        y = paragraph(label, x, y, wid, 1.0f) + 0.6f * u;
        const SDL_FRect track{x, y, wid, 0.9f * u}, bar{x, y, float(wid * std::clamp(f, 0.0, 1.0)), 0.9f * u};
        SDL_SetRenderDrawColor(r_, 50, 60, 72, 255);
        SDL_RenderFillRect(r_, &track);
        SDL_SetRenderDrawColor(r_, 90, 200, 200, 255);
        SDL_RenderFillRect(r_, &bar);
        const float bh = 1.9f * u, bw = std::max(5.5f * u, lineWidth(cancel, 1.0f) + 2 * u);
        cancelRect_ = {width() - x - bw, height() - pad() - bh, bw, bh};
        SDL_SetRenderDrawColor(r_, cancel_ ? 52 : 90, cancel_ ? 60 : 200, cancel_ ? 72 : 200, 255);
        SDL_RenderFillRect(r_, &cancelRect_);
        line(cancel, cancelRect_.x + (bw - lineWidth(cancel, 1.0f)) / 2, cancelRect_.y + (bh - u) / 2, 1.0f, cancel_ ? 230 : 16);
        SDL_RenderPresent(r_);
        return cancel_;
    }

    // the question: `text`, the buttons (id, label) along its foot; the first focused. Left / right (the
    // d-pad, the stick, the arrows, Tab) move, A or B / Return or Space press the one focused, a click
    // one under it; Escape (or the window closed) the button with id `escape` (none: -1, nothing)
    int ask(const std::string& text, const std::vector<std::pair<int, std::string>>& buttons, int escape) {
        if (!r_ || buttons.empty()) return -1;
        SDL_RaiseWindow(win_);
        size_t focus = 0;
        bool stickHeld = false;
        for (;;) {
            std::vector<SDL_FRect> rects;
            begin();
            const float u = unit(), x = pad(), wid = width() - 2 * x;
            // (the text shrunk to fit above the buttons: a long list of folders)
            float scale = 1.0f, bottom = 0;
            for (; scale > 0.45f; scale *= 0.88f)
                if ((bottom = measure(text, wid, scale)) <= height() - 4.6f * u - pad()) break;
            paragraph(text, x, pad(), wid, scale);
            const float bh = 1.9f * u, gap = 0.6f * u;
            float bw = 5.5f * u;
            for (const auto& b : buttons) bw = std::max(bw, lineWidth(b.second, 1.0f) + 2 * u);
            bw = std::min(bw, (wid - gap * float(buttons.size() - 1)) / float(buttons.size()));
            float bx = width() - x - (bw * float(buttons.size()) + gap * float(buttons.size() - 1));
            const float by = height() - pad() - bh;
            for (size_t k = 0; k < buttons.size(); ++k, bx += bw + gap) {
                const SDL_FRect rc{bx, by, bw, bh};
                rects.push_back(rc);
                const bool on = k == focus;
                SDL_SetRenderDrawColor(r_, on ? 90 : 52, on ? 200 : 60, on ? 200 : 72, 255);
                SDL_RenderFillRect(r_, &rc);
                const float lw = lineWidth(buttons[k].second, 1.0f);
                line(buttons[k].second, bx + (bw - lw) / 2, by + (bh - u) / 2, 1.0f, on ? 16 : 230);
            }
            SDL_RenderPresent(r_);

            SDL_Event e;
            if (!SDL_WaitEventTimeout(&e, 250)) continue;
            int pick = -2;
            int move = 0;
            do {
                switch (e.type) {
                case SDL_EVENT_QUIT: // (the program asked to end - SIGTERM, a logout -: the question left, the
                    // request kept for the game's own loop, which ends on it)
                    quit_ = true;
                    pick = escape >= 0 ? escape : -1;
                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    if (escape >= 0) pick = escape;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.key == SDLK_LEFT || e.key.key == SDLK_UP || (e.key.key == SDLK_TAB && (e.key.mod & SDL_KMOD_SHIFT))) move = -1;
                    else if (e.key.key == SDLK_RIGHT || e.key.key == SDLK_DOWN || e.key.key == SDLK_TAB) move = 1;
                    else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE) pick = buttons[focus].first;
                    else if (e.key.key == SDLK_ESCAPE && escape >= 0) pick = escape;
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(p);
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
                    // (A or B, × or ○ - which confirms differs by region, and nothing here can't be undone:
                    // each presses the button focused)
                    const auto b = SDL_GamepadButton(e.gbutton.button);
                    if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_UP) move = -1;
                    else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) move = 1;
                    else if (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_EAST || b == SDL_GAMEPAD_BUTTON_START) pick = buttons[focus].first;
                    break;
                }
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
                        const bool out = std::abs(int(e.gaxis.value)) > 20000;
                        if (out && !stickHeld) move = e.gaxis.value < 0 ? -1 : 1;
                        stickHeld = out;
                    }
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    const float mx = e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.x : e.button.x, my = e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.y : e.button.y;
                    float px = mx, py = my;
                    SDL_RenderCoordinatesFromWindow(r_, mx, my, &px, &py);
                    for (size_t k = 0; k < rects.size(); ++k)
                        if (px >= rects[k].x && px <= rects[k].x + rects[k].w && py >= rects[k].y && py <= rects[k].y + rects[k].h) {
                            focus = k;
                            if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) pick = buttons[k].first;
                        }
                    break;
                }
                default:
                    break;
                }
                // (each move at once: a Return queued after a Right presses the button Right went to)
                if (move) focus = (focus + buttons.size() + size_t(move + int(buttons.size()))) % buttons.size(), move = 0;
            } while (pick == -2 && SDL_PollEvent(&e));
            if (pick != -2) return pick;
        }
    }

private:
    struct Tex {
        SDL_Texture* tex = nullptr;
        float w = 0, h = 0;
    };
    SDL_Window* win_ = nullptr;
    SDL_Renderer* r_ = nullptr;
    std::vector<SDL_Gamepad*> pads_;
    std::vector<std::pair<std::string, Tex>> cache_; // (lines drawn: their size in the key)
    int ow_ = 0, oh_ = 0;
    bool quit_ = false; // (SDL_EVENT_QUIT seen: pushed again as the screen goes)
    bool cancel_ = false; // (progressCancel's button pressed)
    SDL_FRect cancelRect_{0, 0, 0, 0};

    void pump() {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT) quit_ = true;
            else if (e.type == SDL_EVENT_GAMEPAD_ADDED)
                if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(p);
    }
    void begin() {
        SDL_GetCurrentRenderOutputSize(r_, &ow_, &oh_);
        SDL_SetRenderDrawColor(r_, 18, 22, 30, 255);
        SDL_RenderClear(r_);
    }
    float width() const { return float(ow_); }
    float height() const { return float(oh_); }
    // the text's line height at scale 1: a 720-line screen's 30 px, never under 18
    float unit() const { return std::max(18.0f, std::min(float(ow_) / 1280.0f, float(oh_) / 720.0f) * 30.0f); }
    float pad() const { return unit() * 1.2f; }
    int px(float scale) const { return std::max(10, int(unit() * 0.78f * scale)); }

    const Tex* text(const std::string& s, float scale) {
        if (s.empty()) return nullptr;
        TextRasterizer& f = setupFont();
        if (!f.loaded()) return nullptr;
        const std::string key = std::to_string(px(scale)) + "|" + s;
        for (auto& [k, t] : cache_)
            if (k == key) return &t;
        int w = 0, h = 0;
        const Image img = f.render(s, px(scale), w, h);
        Tex t;
        if (img.width > 0 && img.height > 0) {
            if (SDL_Surface* surf = SDL_CreateSurfaceFrom(img.width, img.height, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(img.rgba.data()), img.width * 4)) {
                t.tex = SDL_CreateTextureFromSurface(r_, surf);
                SDL_DestroySurface(surf);
            }
            t.w = float(img.width), t.h = float(img.height);
        }
        if (cache_.size() > 400) {
            for (auto& [k, old] : cache_) SDL_DestroyTexture(old.tex);
            cache_.clear();
        }
        cache_.push_back({key, t});
        return &cache_.back().second;
    }
    float lineWidth(const std::string& s, float scale) {
        if (const Tex* t = text(s, scale)) return t->w;
        if (setupFont().loaded()) return 0;
        return float(s.size()) * 8.0f * debugScale(scale);
    }
    float debugScale(float scale) const { return std::max(1.0f, std::floor(unit() * 0.78f * scale / 8.0f)); }
    void line(const std::string& s, float x, float y, float scale, Uint8 grey = 225) {
        if (const Tex* t = text(s, scale)) {
            if (!t->tex) return;
            SDL_SetTextureColorMod(t->tex, grey, Uint8(std::min(255, grey + 10)), Uint8(std::min(255, grey + 15)));
            const SDL_FRect dst{std::floor(x), std::floor(y), t->w, t->h};
            SDL_RenderTexture(r_, t->tex, nullptr, &dst);
        } else if (!setupFont().loaded()) {
            const float k = debugScale(scale);
            SDL_SetRenderScale(r_, k, k);
            SDL_SetRenderDrawColor(r_, grey, grey, grey, 255);
            SDL_RenderDebugText(r_, x / k, y / k, s.c_str());
            SDL_SetRenderScale(r_, 1, 1);
        }
    }
    // the text's lines, each paragraph's words wrapped to `wid`
    std::vector<std::string> wrap(const std::string& all, float wid, float scale) {
        std::vector<std::string> out;
        size_t at = 0;
        for (;;) {
            const size_t nl = all.find('\n', at);
            const std::string para = all.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
            std::string cur;
            size_t w = 0;
            while (w <= para.size()) {
                size_t e = para.find(' ', w);
                if (e == std::string::npos) e = para.size();
                const std::string word = para.substr(w, e - w);
                const std::string tryLine = cur.empty() ? word : cur + " " + word;
                if (!cur.empty() && lineWidth(tryLine, scale) > wid) out.push_back(cur), cur = word;
                else cur = tryLine;
                w = e + 1;
            }
            out.push_back(cur);
            if (nl == std::string::npos) break;
            at = nl + 1;
        }
        return out;
    }
    float measure(const std::string& s, float wid, float scale) { return pad() + float(wrap(s, wid, scale).size()) * unit() * scale; }
    float paragraph(const std::string& s, float x, float y, float wid, float scale, Uint8 grey = 225) {
        for (const std::string& l : wrap(s, wid, scale)) line(l, x, y, scale, grey), y += unit() * scale;
        return y;
    }
};

// what the setup told while it worked (an archive unpacked, "it can be deleted"): on the bar of what
// follows - not a box to close, the next step (the .ipa's unpacking) left waiting behind it -, and all of
// it in the next question, or once the setup is through (showSetupNotes)
std::vector<std::string>& pendingNotes() {
    static std::vector<std::string> n;
    return n;
}
#endif

int ask(const SetupGame& g, const std::string& text, const std::vector<std::pair<int, const char*>>& buttons, SDL_MessageBoxFlags flags) {
    if (script().on) {
        std::string shown = text + "\n  [";
        for (const auto& [id, label] : buttons) shown += " " + std::to_string(id) + " " + label + " ";
        SDL_Log("setup asks:\n%s]", shown.c_str());
        const std::string a = answer("the choice");
        return a.empty() ? 0 : std::atoi(a.c_str());
    }
#ifdef CR_SETUP_SCREEN
    {
        std::string all;
        for (const std::string& n : pendingNotes()) all += n + "\n\n";
        pendingNotes().clear();
        std::vector<std::pair<int, std::string>> b;
        int escape = -1;
        for (const auto& [id, label] : buttons) {
            b.push_back({id, label});
            if (id == 0) escape = 0; // (Quit, No, Cancel)
        }
        Screen screen(g.title, 900, 560);
        if (screen.ok()) return screen.ask(all + text, b, escape);
        (void)flags;
        return -1;
    }
#else
    std::vector<SDL_MessageBoxButtonData> b;
    for (const auto& [id, label] : buttons) b.push_back({0, id, label});
    SDL_MessageBoxData box{};
    box.flags = flags | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
    box.title = g.title;
    box.message = text.c_str();
    box.numbuttons = int(b.size());
    box.buttons = b.data();
    int hit = -1;
    if (!SDL_ShowMessageBox(&box, &hit)) return -1;
    return hit;
#endif
}
void tell(const SetupGame& g, const std::string& text) {
    if (script().on) return (void)SDL_Log("setup tells: %s", text.c_str());
#ifdef CR_SETUP_SCREEN
    ask(g, text, {{0, tr("OK")}}, SDL_MESSAGEBOX_WARNING); // (id 0: Escape, the window closed, too)
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, g.title, text.c_str(), nullptr);
#endif
}

// ---- the .ipa (a zip): its central directory, then Payload/<name>.app/'s files

uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8 | p[2] << 16) | uint32_t(p[3]) << 24; }
uint64_t u64(const uint8_t* p) { return uint64_t(u32(p)) | uint64_t(u32(p + 4)) << 32; }

struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint64_t packed = 0, size = 0, local = 0;
};

bool seek(std::FILE* f, uint64_t at) {
#if defined(_WIN32)
    return _fseeki64(f, int64_t(at), SEEK_SET) == 0;
#else
    return fseeko(f, off_t(at), SEEK_SET) == 0;
#endif
}
bool readAt(std::FILE* f, uint64_t at, void* out, size_t n) { return seek(f, at) && std::fread(out, 1, n, f) == n; }

// an .ipa's app (Payload/<name>.app/): its name one folder's name - none of a folder separator (a backslash is one on
// Windows) nor a drive's colon -, as a folder in ios/ is made of it
bool appNameOk(const std::string& n) { return endsWith(n, ".app") && n.find_first_of("/\\:") == std::string::npos; }

bool zipEntries(std::FILE* f, uint64_t fileSize, std::vector<ZipEntry>& out, std::string* error) {
    // (a file shorter than the end record is no zip: the search below starts 22 bytes from its end)
    if (fileSize < 22) return fail(error, tr("not a zip (no central directory) - an .ipa is one"));
    const uint64_t tail = std::min<uint64_t>(fileSize, 0x10000 + 22);
    std::vector<uint8_t> t(static_cast<size_t>(tail));
    if (!readAt(f, fileSize - tail, t.data(), t.size())) return fail(error, tr("can't be read"), Failed::CantBe);
    size_t eocd = std::string::npos;
    for (size_t k = t.size() - 22 + 1; k-- > 0;)
        if (u32(&t[k]) == 0x06054b50) { eocd = k; break; }
    if (eocd == std::string::npos) return fail(error, tr("not a zip (no central directory) - an .ipa is one"));
    uint64_t count = u16(&t[eocd + 10]), cdSize = u32(&t[eocd + 12]), cdAt = u32(&t[eocd + 16]);
    if (eocd >= 20 && u32(&t[eocd - 20]) == 0x07064b50) { // (zip64: its own end record)
        uint8_t z[56];
        if (readAt(f, u64(&t[eocd - 12]), z, sizeof z) && u32(z) == 0x06064b50) count = u64(z + 32), cdSize = u64(z + 40), cdAt = u64(z + 48);
    }
    if (cdAt > fileSize || cdSize > fileSize - cdAt) return fail(error, tr("its directory is past its end")); // (before its room is made)
    std::vector<uint8_t> cd(static_cast<size_t>(cdSize));
    if (!readAt(f, cdAt, cd.data(), cd.size())) return fail(error, tr("its directory is past its end"));
    for (size_t p = 0, k = 0; k < count && p + 46 <= cd.size(); ++k) {
        if (u32(&cd[p]) != 0x02014b50) return fail(error, tr("a broken directory entry"));
        ZipEntry e;
        e.method = u16(&cd[p + 10]);
        e.packed = u32(&cd[p + 20]), e.size = u32(&cd[p + 24]), e.local = u32(&cd[p + 42]);
        const size_t nl = u16(&cd[p + 28]), xl = u16(&cd[p + 30]), cl = u16(&cd[p + 32]);
        if (p + 46 + nl + xl + cl > cd.size()) return fail(error, tr("a broken directory entry")); // (one past the directory: not a part of it read)
        e.name.assign(reinterpret_cast<const char*>(&cd[p + 46]), nl);
        for (size_t x = p + 46 + nl; x + 4 <= p + 46 + nl + xl;) { // (zip64's sizes and offset, where the plain ones are full)
            const uint16_t id = u16(&cd[x]), len = u16(&cd[x + 2]);
            if (x + 4 + len > p + 46 + nl + xl) break; // (a field longer than the entry's extra: broken, read no further)
            if (id == 1) {
                size_t q = x + 4;
                if (e.size == 0xffffffffu && q + 8 <= x + 4 + len) e.size = u64(&cd[q]), q += 8;
                if (e.packed == 0xffffffffu && q + 8 <= x + 4 + len) e.packed = u64(&cd[q]), q += 8;
                if (e.local == 0xffffffffu && q + 8 <= x + 4 + len) e.local = u64(&cd[q]);
            }
            x += 4 + len;
        }
        out.push_back(std::move(e));
        p += 46 + nl + xl + cl;
    }
    if (out.size() < count) return fail(error, tr("a broken directory entry")); // (fewer than it says: the rest past its end)
    return true;
}

bool unpackEntry(std::FILE* f, const ZipEntry& e, const std::string& path, std::string* error) {
    uint8_t h[30];
    if (!readAt(f, e.local, h, sizeof h) || u32(h) != 0x04034b50) return fail(error, trf("{0}: no local header", {e.name}));
    const uint64_t data = e.local + 30 + u16(h + 26) + u16(h + 28);
    std::FILE* o = std::fopen(path.c_str(), "wb");
    if (!o) return fail(error, trf("{0}: can't be written", {path}), Failed::CantBeWritten);
    std::vector<uint8_t> in(1 << 16), buf(1 << 16);
    bool ok = seek(f, data), written = true; // (written: false - the file out couldn't take it, not the .ipa)
    if (e.method == 0) {
        for (uint64_t left = e.size; ok && left > 0;) {
            const size_t n = size_t(std::min<uint64_t>(left, in.size()));
            ok = std::fread(in.data(), 1, n, f) == n && (written = std::fwrite(in.data(), 1, n, o) == n);
            left -= n;
        }
    } else if (e.method == 8) {
#if defined(CR_HAVE_ZLIB) || defined(CR3_HAVE_ZLIB)
        z_stream s{};
        ok = ok && inflateInit2(&s, -MAX_WBITS) == Z_OK;
        int r = Z_OK;
        for (uint64_t left = e.packed; ok && r != Z_STREAM_END;) {
            if (s.avail_in == 0) {
                const size_t n = size_t(std::min<uint64_t>(left, in.size()));
                if (n == 0) break;
                ok = std::fread(in.data(), 1, n, f) == n;
                s.next_in = in.data(), s.avail_in = uInt(n), left -= n;
            }
            s.next_out = buf.data(), s.avail_out = uInt(buf.size());
            r = inflate(&s, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END) ok = false;
            const size_t got = buf.size() - s.avail_out;
            ok = ok && (written = std::fwrite(buf.data(), 1, got, o) == got);
        }
        inflateEnd(&s);
        ok = ok && r == Z_STREAM_END;
#else
        ok = false;
#endif
    } else {
        ok = false;
    }
    written = std::fclose(o) == 0 && written; // (its last bytes written as it closes: a full disk says so there)
    if (!written) return fail(error, trf("{0}: can't be written", {path}), Failed::CantBeWritten);
    return ok || fail(error, trf("{0}: can't be unpacked", {e.name}), Failed::CantBe);
}

// a window over the unpacking: what is unpacked, a bar (a desktop's: the setup's own screen, what the
// setup told meanwhile under it; a phone's: SDL's debug font, the screen its own)
struct Progress {
#ifdef CR_SETUP_SCREEN
    std::unique_ptr<Screen> screen;
#else
    SDL_Window* win = nullptr;
    SDL_Renderer* r = nullptr;
    SDL_FRect cancelRect{0, 0, 0, 0};
    bool quit = false; // (SDL_EVENT_QUIT seen while cancellable: pushed again as the window goes)
    std::vector<SDL_Gamepad*> pads; // (cancellable: a gamepad's A, B, Start or Back presses the button too)
#endif
    std::string label;
    std::string cancel; // (a Cancel button's label: "" none)
    bool cancelled = false;
    Uint64 last = 0;
    Progress(const char* title, const std::string& what, const std::string& cancelLabel = {}) : label(what), cancel(cancelLabel) {
        if (script().on || headless()) { // (a test's, a command's: no window)
            SDL_Log("setup: %s", what.c_str());
            return;
        }
#ifdef CR_SETUP_SCREEN
        screen = std::make_unique<Screen>(title, 760, cancel.empty() ? 300 : 360);
        show(0, true);
#else
        if (!cancel.empty() && SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            int n = 0;
            if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
                for (int k = 0; k < n; ++k)
                    if (SDL_Gamepad* p = SDL_OpenGamepad(ids[k])) pads.push_back(p);
                SDL_free(ids);
            }
        }
        if (SDL_CreateWindowAndRenderer(title, 520, cancel.empty() ? 120 : 170, 0, &win, &r)) show(0, true);
#endif
    }
#ifndef CR_SETUP_SCREEN
    ~Progress() {
        for (SDL_Gamepad* p : pads) SDL_CloseGamepad(p);
        if (r) SDL_DestroyRenderer(r);
        if (win) SDL_DestroyWindow(win);
        if (quit) {
            SDL_Event q{};
            q.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&q);
        }
    }
#endif
    void show(double f, bool now = false) {
#ifdef CR_SETUP_SCREEN
        if (!screen) return;
        const Uint64 t = SDL_GetTicks();
        if (!now && t - last < 50) return;
        last = t;
        if (!cancel.empty()) cancelled = screen->progressCancel(label, f, cancel);
        else screen->progress(label, f, pendingNotes());
#else
        if (!r) return;
        const Uint64 t = SDL_GetTicks();
        if (!now && t - last < 50) return;
        last = t;
        if (cancel.empty()) SDL_PumpEvents();
        else { // (the button: a tap or a click on it, Android's back, the program asked to end)
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_TERMINATING) quit = cancelled = true;
                else if (e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_AC_BACK || e.key.key == SDLK_ESCAPE)) cancelled = true;
                else if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                    if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) pads.push_back(p);
                } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    const auto b = SDL_GamepadButton(e.gbutton.button);
                    if (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_EAST || b == SDL_GAMEPAD_BUTTON_START || b == SDL_GAMEPAD_BUTTON_BACK) cancelled = true;
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    float px = e.button.x, py = e.button.y;
                    SDL_RenderCoordinatesFromWindow(r, e.button.x, e.button.y, &px, &py);
                    const SDL_FRect& b = cancelRect;
                    if (px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h) cancelled = true;
                }
            }
        }
        // (520 x 120 - 170 with the button -, centred and scaled up to the window: a phone's is the whole screen)
        const float lh = cancel.empty() ? 120.0f : 170.0f;
        int ow = 520, oh = int(lh);
        SDL_GetCurrentRenderOutputSize(r, &ow, &oh);
        const float k = std::max(1.0f, std::min(float(ow) / 560.0f, float(oh) / (lh + 40.0f)));
        SDL_SetRenderScale(r, k, k);
        const float x = std::max(0.0f, (float(ow) / k - 520) / 2), y = std::max(0.0f, (float(oh) / k - lh) / 2);
        SDL_SetRenderDrawColor(r, 18, 22, 30, 255);
        SDL_RenderClear(r);
        SDL_SetRenderDrawColor(r, 220, 230, 240, 255);
        SDL_RenderDebugText(r, x + 20, y + 24, label.c_str());
        const SDL_FRect track{x + 20, y + 60, 480, 22}, bar{x + 20, y + 60, float(480 * std::clamp(f, 0.0, 1.0)), 22};
        SDL_SetRenderDrawColor(r, 50, 60, 72, 255);
        SDL_RenderFillRect(r, &track);
        SDL_SetRenderDrawColor(r, 90, 200, 200, 255);
        SDL_RenderFillRect(r, &bar);
        if (!cancel.empty()) {
            const float bw = std::max(120.0f, 8.0f * float(cancel.size()) + 32.0f);
            cancelRect = {x + 500 - bw, y + 100, bw, 40};
            SDL_SetRenderDrawColor(r, cancelled ? 52 : 90, cancelled ? 60 : 200, cancelled ? 72 : 200, 255);
            SDL_RenderFillRect(r, &cancelRect);
            SDL_SetRenderDrawColor(r, cancelled ? 230 : 16, cancelled ? 230 : 16, cancelled ? 230 : 16, 255);
            SDL_RenderDebugText(r, cancelRect.x + (bw - 8.0f * float(cancel.size())) / 2, cancelRect.y + 16, cancel.c_str());
        }
        SDL_RenderPresent(r);
#endif
    }
};

// a message: (a desktop's) kept for the next step's bar and the next question - the setup carries on -,
// (a phone's) shown; or (`quiet`, a test's) logged alone
void note(const SetupGame& g, const std::string& text, bool quiet) {
    SDL_Log("setup: %s", text.c_str());
    if (script().on) tell(g, text);
#ifdef CR_SETUP_SCREEN
    else if (!quiet && !headless()) pendingNotes().push_back(text);
#else
    else if (!quiet && !headless()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, g.title, text.c_str(), nullptr);
#endif
}

// ---- a picked file the system hands over as a content:// URI (Android's document picker): copied
// into the game folder's .cr3.picked/ first - the unpacking reads files -, named by what it is, as the
// URI has no name of its own: an .ipa (its app's name), an .apks, an APK (the package's name), a
// .rar / .7z / .zip, an asset pack (.android.mvgl), else the OBB (its name, setup.obbHint)

std::string& staging() { // (runSetup's: <game folder>/.cr3.picked/)
    static std::string s;
    return s;
}
bool staged(const std::string& p) { return !staging().empty() && p.compare(0, staging().size(), staging()) == 0; }

std::string kindName(const SetupGame& g, const std::string& path, int index) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    uint8_t head[8] = {};
    const size_t got = std::fread(head, 1, sizeof head, f);
    std::string name = "picked" + std::to_string(index);
    if (got >= 6 && std::memcmp(head, "Rar!\x1a\x07", 6) == 0) name += ".rar";
    else if (got >= 6 && std::memcmp(head, "7z\xbc\xaf\x27\x1c", 6) == 0) name += ".7z";
    else if (got >= 4 && std::memcmp(head, "MDB1", 4) == 0) // (an archive: CR2's OBB is one; CR3's asset packs, which have no OBB)
        name = endsWith(g.obbHint, ".obb") ? std::string(g.obbHint) : name + ".android.mvgl";
    else if (got >= 4 && std::memcmp(head, "PK\x03\x04", 4) == 0) {
        std::vector<ZipEntry> all;
        std::string why, app;
        zipEntries(f, fileBytes(path), all, &why);
        bool apks = false, apk = false;
        for (const ZipEntry& e : all) {
            if (app.empty() && e.name.compare(0, 8, "Payload/") == 0)
                if (const size_t at = e.name.find('/', 8); at != std::string::npos && appNameOk(e.name.substr(8, at - 8))) app = e.name.substr(8, at - 12);
            if (e.name.find('/') == std::string::npos && endsWith(e.name, ".apk")) apks = true;
            if (e.name == "AndroidManifest.xml") apk = true;
        }
        const std::string pkg = *g.package ? g.package : "game";
        // (APKs - the base and its asset packs, picked at once -: each a name of its own, all carrying the package's)
        name = !app.empty() ? app + ".ipa" : apks ? pkg + ".apks" : apk ? pkg + (index > 1 ? "-" + std::to_string(index) : std::string()) + ".apk" : name + ".zip";
    } else name = endsWith(g.obbHint, ".obb") ? std::string(g.obbHint) : name + ".bin";
    std::fclose(f);
    return name;
}

// the picks as files: a URI (content://; a test's copy:<path>) copied into staging(), the rest as they are
std::vector<std::string> localize(const SetupGame& g, const std::vector<std::string>& picked) {
    std::vector<std::string> out;
    int index = 0;
    for (const std::string& p : picked) {
        const bool uri = p.compare(0, 10, "content://") == 0, test = script().on && p.compare(0, 5, "copy:") == 0;
        if (!uri && !test) {
            out.push_back(p);
            continue;
        }
        const std::string from = test ? p.substr(5) : p;
        SDL_IOStream* in = SDL_IOFromFile(from.c_str(), "rb");
        if (!in) {
            tell(g, trf("A file picked can't be read ({0}).", {SDL_GetError()}));
            continue;
        }
        const Sint64 size = SDL_GetIOSize(in);
        SDL_CreateDirectory(staging().c_str());
        std::error_code ec;
        const std::filesystem::space_info room = std::filesystem::space(fsPath(staging()), ec);
        if (!ec && size > 0 && room.available < uint64_t(size) * 2 + (64u << 20)) { // (the copy, and what it unpacks to)
            SDL_CloseIO(in);
            tell(g, trf("A file picked ({0} GB) needs about {1} GB free in {2} - the copy and what it unpacks to -, and there is {3} GB.",
                        {gb(double(size)), gb(double(size) * 2), staging(), gb(double(room.available))}));
            continue;
        }
        const std::string part = staging() + "picking" + std::to_string(++index);
        std::FILE* o = std::fopen(part.c_str(), "wb");
        bool ok = o != nullptr;
        {
            Progress bar(g.title, picked.size() > 1 ? trf("Copying the file picked ({0} of {1}) ...", {std::to_string(index), std::to_string(picked.size())})
                                                    : std::string(tr("Copying the file picked ...")));
            std::vector<uint8_t> buf(1 << 20);
            uint64_t done = 0;
            for (size_t n; ok && (n = SDL_ReadIO(in, buf.data(), buf.size())) > 0;) {
                ok = std::fwrite(buf.data(), 1, n, o) == n;
                done += n;
                if (size > 0) bar.show(double(done) / double(size));
            }
            ok = ok && SDL_GetIOStatus(in) != SDL_IO_STATUS_ERROR;
        }
        SDL_CloseIO(in);
        if (o) ok = std::fclose(o) == 0 && ok;
        const std::string name = ok ? kindName(g, part, index) : std::string();
        const std::string to = staging() + name;
        if (!ok || name.empty() || (exists(to) && !SDL_RemovePath(to.c_str())) || !SDL_RenamePath(part.c_str(), to.c_str())) {
            SDL_RemovePath(part.c_str());
            tell(g, trf("A file picked can't be copied into {0}", {staging()}));
            continue;
        }
        SDL_Log("setup: picked %s - %s", from.c_str(), name.c_str());
        out.push_back(to);
    }
    return out;
}

} // namespace

bool unpackIpa(const std::string& ipa, const std::string& folder, std::string& app, std::string* error,
               const std::function<void(double)>& progress, const std::function<bool(const std::string&)>& accept) {
    std::FILE* f = std::fopen(ipa.c_str(), "rb");
    if (!f) return fail(error, tr("can't be opened"), Failed::CantBe);
    SDL_PathInfo info{};
    SDL_GetPathInfo(ipa.c_str(), &info);
    std::vector<ZipEntry> all;
    if (!zipEntries(f, info.size, all, error)) return std::fclose(f), false;
    // (Payload/<name>.app/...: the first .app's)
    std::string appName;
    for (const ZipEntry& e : all)
        if (e.name.compare(0, 8, "Payload/") == 0)
            if (const size_t s = e.name.find('/', 8); s != std::string::npos && appNameOk(e.name.substr(8, s - 8))) {
                appName = e.name.substr(8, s - 8);
                break;
            }
    if (appName.empty()) return std::fclose(f), fail(error, tr("no Payload/<name>.app in it - not an iOS app"));
    const std::string prefix = "Payload/" + appName + "/";
    const std::string done = withSlash(folder) + appName + "/", part = partOf(done);
    if (isDir(part)) removeTree(part);
    if (!SDL_CreateDirectory(part.c_str())) return std::fclose(f), fail(error, trf("{0}: can't be written", {folder}), Failed::CantBeWritten);
    uint64_t total = 0, written = 0;
    for (const ZipEntry& e : all)
        if (e.name.compare(0, prefix.size(), prefix) == 0) total += e.size;
    bool ok = true;
    for (const ZipEntry& e : all) {
        if (e.name.compare(0, prefix.size(), prefix) != 0 || e.name.size() == prefix.size()) continue;
        const std::string rel = e.name.substr(prefix.size());
        if (rel.find("..") != std::string::npos || rel[0] == '/' || rel[0] == '\\') continue; // (nothing outside the folder)
        const std::string path = part + rel;
        if (rel.back() == '/') {
            SDL_CreateDirectory(path.c_str());
            continue;
        }
        SDL_CreateDirectory(parentOf(path).c_str());
        if (!(ok = unpackEntry(f, e, path, error))) break;
        written += e.size;
        if (progress && total) progress(double(written) / double(total));
    }
    std::fclose(f);
    if (!ok) return removeTree(part), false;
    if (accept && !accept(part)) return removeTree(part), fail(error, std::string(), Failed::NotInIt); // (not the game: one there before kept)
    if (!promote(part, done)) // (an earlier unpacking of the same: replaced. Not: the folder can't take it - tried again, not the .ipa's fault)
        return removeTree(part), fail(error, trf("{0}: can't be made", {done}), Failed::CantBeWritten);
    app = done;
    return true;
}

std::string findVitaGame(const std::string& picked, const SetupGame& g) {
    const std::string p = withSlash(picked);
    std::vector<std::string> tries; // (the game's own folders first, the folder chosen last - a reader that looks deep would take any game under it)
    const std::string id = g.vitaId, tri = g.trilogyDir;
    for (const std::string& top : {p, p + "app/", p + "ux0/app/"}) {
        tries.push_back(top + id + "/");
        if (!tri.empty()) tries.push_back(top + "PCSG00457/" + tri + "/");
    }
    if (!tri.empty()) tries.push_back(p + tri + "/"); // (the trilogy's own folder chosen)
    tries.push_back(p);
    for (const std::string& t : tries)
        if (isDir(t) && g.vitaOk(t)) return t;
    // (Vita3K's own folder: its config.yml's pref-path, where its ux0 is)
    size_t size = 0;
    if (char* text = static_cast<char*>(SDL_LoadFile((p + "config.yml").c_str(), &size))) {
        const std::string all(text, size);
        SDL_free(text);
        const size_t at = all.find("pref-path:");
        if (at != std::string::npos) {
            std::string pref = all.substr(at + 10, all.find('\n', at) - at - 10);
            pref.erase(0, pref.find_first_not_of(" \t'\""));
            while (!pref.empty() && (pref.back() == '\r' || pref.back() == ' ' || pref.back() == '\'' || pref.back() == '"')) pref.pop_back();
            if (!pref.empty() && withSlash(pref) != p) return findVitaGame(pref, g);
        }
    }
    return {};
}

bool setupScripted() { return script().on; }
void setSetupHeadless(bool on) { headless() = on; }

int setupAsk(const SetupGame& g, const std::string& text, const std::vector<std::pair<int, const char*>>& buttons) {
    return ask(g, text, buttons, SDL_MESSAGEBOX_INFORMATION);
}
void setupTell(const SetupGame& g, const std::string& text) { tell(g, text); }
void showSetupNotes(const SetupGame& g) {
#ifdef CR_SETUP_SCREEN
    if (pendingNotes().empty()) return;
    std::string all;
    for (const std::string& n : pendingNotes()) all += (all.empty() ? "" : "\n\n") + n;
    pendingNotes().clear();
    ask(g, all, {{0, tr("OK")}}, SDL_MESSAGEBOX_INFORMATION);
#else
    (void)g;
#endif
}

std::function<void(const std::string&, double)> progressWindow(const SetupGame& g, const std::string& what) {
    // (opened at the first call - nothing to do, no window -, closed with the last copy of the function)
    auto bar = std::make_shared<std::unique_ptr<Progress>>();
    auto shown = std::make_shared<std::string>();
    return [g, what, bar, shown](const std::string& item, double f) {
        if (!*bar) {
            if (!script().on) SDL_InitSubSystem(SDL_INIT_VIDEO); // (before the game's window: SDL may not be up yet; a test's - --prepare's - has no window)
            *bar = std::make_unique<Progress>(g.title, what);
        }
        if (item != *shown) { // (each item named: logged, and on the bar)
            *shown = item;
            SDL_Log("setup: %s %s", what.c_str(), item.c_str());
            (*bar)->label = what + " " + item;
            (*bar)->show(f, true);
        } else
            (*bar)->show(f);
    };
}

std::function<bool(const std::string&, double)> cancellableProgressWindow(const SetupGame& g) {
    auto bar = std::make_shared<std::unique_ptr<Progress>>();
    auto logged = std::make_shared<Uint64>(0);
    return [g, bar, logged](const std::string& label, double f) {
        if (!*bar) {
            if (!script().on) SDL_InitSubSystem(SDL_INIT_VIDEO); // (before the game's window: SDL may not be up yet)
            *bar = std::make_unique<Progress>(g.title, label, tr("Cancel"));
        }
        Progress& p = **bar;
        const Uint64 t = SDL_GetTicks();
        if (t - *logged >= 10000) *logged = t, SDL_Log("setup: %s", label.c_str()); // (its text changes all the time: logged now and then)
        p.label = label;
        p.show(f);
        return !p.cancelled;
    };
}

namespace {

// ---- the Vita release: as Vita3K installs it (ux0/app/<id>/, the Prequel Trilogy's add-ons in
// ux0/addcont/PCSG00457/), or a NoNpDrm dump of it - its files in the Vita's PFS, encrypted, their
// key in sce_sys/package/work.bin (+0x50: the klicensee) - decrypted as Vita3K's install does
// (assets/vita_pfs), or such a dump packed in an archive (libarchive)


// the fan translation's own folder - rePatch's <id>/ - wherever it is in what was chosen (a download's
// folder: its .rar beside an extracted/rePatch/<id>/), not the folders around it nor the archive
std::string patchFolder(const std::string& from, const std::string& id) {
    std::error_code ec;
    std::string best;
    int bestDepth = 99;
    std::filesystem::recursive_directory_iterator it(fsPath(from), std::filesystem::directory_options::skip_permission_denied, ec), end;
    for (; it != end && !ec; it.increment(ec)) {
        if (it.depth() >= 6) it.disable_recursion_pending();
        if (it.depth() < bestDepth && it->is_directory(ec) && it->path().filename() == fsPath(id)) {
            const auto u = it->path().u8string(); // (UTF-8: std::string, or C++20's std::u8string)
            best = withSlash(std::string(u.begin(), u.end())), bestDepth = it.depth();
        }
    }
    return best.empty() ? from : best;
}
bool encryptedVita(const std::string& dir) { return exists(withSlash(dir) + "sce_sys/package/work.bin") && isDir(withSlash(dir) + "sce_pfs"); }

bool decryptVita(const std::string& from, const std::string& to, std::string* error, const std::function<void(double)>& progress) {
#ifdef CR_HAVE_VITA_DECRYPT
    uint8_t key[16];
    SDL_IOStream* w = SDL_IOFromFile((withSlash(from) + "sce_sys/package/work.bin").c_str(), "rb");
    const bool read = w && SDL_SeekIO(w, 0x50, SDL_IO_SEEK_SET) == 0x50 && SDL_ReadIO(w, key, 16) == 16;
    if (w) SDL_CloseIO(w);
    if (!read) return fail(error, tr("no work.bin (its licence) to decrypt it with"));
    vitapfs::Image image;
    vitapfs::Failure f = image.mount(fsPath(from), key);
    if (f == vitapfs::Failure::None)
        f = image.decryptAll(fsPath(to), [&](uint64_t done, uint64_t total, const std::string&) {
            if (progress && total) progress(double(done) / double(total));
        });
    if (f == vitapfs::Failure::None) return true;
    SDL_Log("setup: %s: %s - %s", from.c_str(), vitapfs::failureName(f), image.detail().c_str());
    // (where it goes - no room, no access -: the folder's, not the dump's - a dropped dump's tried again, not listed as done)
    if (f == vitapfs::Failure::WriteError) return fail(error, trf("{0}: can't be written", {to}), Failed::CantBeWritten);
    // (a damaged file, or one that can't be read: the files; else the image itself - a wrong key, a part of it missing)
    if (f == vitapfs::Failure::Damaged || f == vitapfs::Failure::IoError) return fail(error, tr("its files don't decrypt (a part of the dump missing or damaged?)"));
    return fail(error, tr("its files can't be read with its own work.bin - not a whole NoNpDrm dump"));
#else
    (void)from, (void)to, (void)progress;
    return fail(error, tr("this build can't decrypt the Vita's files - install the dump in Vita3K, then choose Vita3K's folder"));
#endif
}

#ifdef CR_HAVE_LIBARCHIVE
constexpr bool kArchives = true;
#else
constexpr bool kArchives = false;
#endif

// an archive's entries `want` takes (its paths with '/'), unpacked into `to`; `progress` by the bytes read
bool unpackArchive(const std::string& path, const std::string& to, const std::function<bool(const std::string&)>& want, std::string* error,
                   const std::function<void(double)>& progress) {
#ifdef CR_HAVE_LIBARCHIVE
    archive* a = archive_read_new();
    archive_read_support_format_all(a);
    archive_read_support_filter_all(a);
    if (archive_read_open_filename(a, path.c_str(), 1 << 20) != ARCHIVE_OK) {
        const bool cant = !archive_error_string(a);
        const std::string why = !cant ? archive_error_string(a) : tr("can't be opened");
        archive_read_free(a);
        return fail(error, why, cant ? Failed::CantBe : Failed::Other);
    }
    const uint64_t total = fileBytes(path);
    archive_entry* e = nullptr;
    bool ok = true;
    std::vector<char> buf(1 << 20);
    int r;
    std::string lastName; // (the entry before one it can't read: the message)
    while (ok && (r = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
        const char* n = archive_entry_pathname_utf8(e);
        if (!n) n = archive_entry_pathname(e);
        std::string name = n ? n : "";
        lastName = name;
        std::replace(name.begin(), name.end(), '\\', '/');
        const bool unsafe = name.empty() || name[0] == '/' || name.find(':') != std::string::npos || ("/" + name + "/").find("/../") != std::string::npos;
        if (unsafe || !want(name)) {
            archive_read_data_skip(a);
            continue;
        }
        const std::string out = withSlash(to) + name;
        if (archive_entry_filetype(e) == AE_IFDIR) {
            SDL_CreateDirectory(out.c_str());
            continue;
        }
        if (archive_entry_filetype(e) != AE_IFREG) {
            archive_read_data_skip(a);
            continue;
        }
        SDL_CreateDirectory(parentOf(out).c_str());
        SDL_IOStream* f = SDL_IOFromFile(out.c_str(), "wb");
        if (!f) {
            ok = false, fail(error, trf("{0}: can't be written", {out}), Failed::CantBeWritten);
            break;
        }
        for (la_ssize_t got; (got = archive_read_data(a, buf.data(), buf.size())) != 0;) {
            if (got < 0 || SDL_WriteIO(f, buf.data(), size_t(got)) != size_t(got)) {
                if (got >= 0) ok = false, fail(error, trf("{0}: can't be written", {out}), Failed::CantBeWritten);
                else if (archive_error_string(a)) ok = false, fail(error, trf("{0}: {1}", {name, archive_error_string(a)}));
                else ok = false, fail(error, trf("{0}: {1}", {name, tr("can't be read")}), Failed::CantBe);
                break;
            }
            if (progress && total) progress(double(archive_filter_bytes(a, -1)) / double(total));
        }
        if (!SDL_CloseIO(f) && ok) ok = false, fail(error, trf("{0}: can't be written", {out}), Failed::CantBeWritten); // (its last bytes, written as it closes)
    }
    if (ok && r != ARCHIVE_EOF)
        ok = false, fail(error, archive_error_string(a) ? std::string(archive_error_string(a))
                                : lastName.empty()      ? std::string(tr("an entry it can't read (after the start)"))
                                                        : trf("an entry it can't read (after {0})", {lastName}));
    archive_read_free(a);
    return ok;
#else
    (void)path, (void)to, (void)want, (void)progress;
    return fail(error, tr("this build can't open archives - unpack it first, then choose its folder"));
#endif
}

// a fan translation's archive (the .rar / .zip it comes in) unpacked, its <id>/ kept as `t`<id>/ (`t`:
// the game folder's translation/): that folder; "" not (`error` why)
// a fan translation's own folder in translation/: its language's (en/, es/ - the English one and the
// Spanish one both kept), else the Vita id's
std::string patchDir(const SetupGame& g, const std::string& patch) {
    const std::string n = g.patchName ? g.patchName(patch) : std::string();
    return n.empty() ? std::string(g.vitaId) : n;
}

std::string unpackPatch(const SetupGame& g, const std::string& archive, const std::string& t, std::string* error,
                        const std::function<void(double)>& progress) {
    const std::string u = t + ownName("unpack") + "/";
    if ((!isDir(t) && !SDL_CreateDirectory(t.c_str())) || (isDir(u) && (removeTree(u), false)) || !SDL_CreateDirectory(u.c_str()))
        return fail(error, trf("{0}: can't be written", {t}), Failed::CantBeWritten), std::string();
    if (!unpackArchive(archive, u, [](const std::string&) { return true; }, error, progress)) return removeTree(u), std::string();
    const std::string own = patchFolder(u, g.vitaId);
    if (!g.patchOk(own)) return removeTree(u), fail(error, trf("no fan translation in it (its rePatch/{0}/)", {g.vitaId})), std::string();
    const std::string named = patchDir(g, own), done = t + named + "/", older = t + g.vitaId + "/";
    const bool moved = promote(own, done); // (the one there before kept until this is in its place)
    if (isDir(u)) removeTree(u);
    if (!moved) return fail(error, trf("{0}: can't be made", {done}), Failed::CantBeWritten), std::string(); // (the folder's fault, not the archive's)
    if (named != g.vitaId && isDir(older) && patchDir(g, older) == named) removeTree(older); // (an earlier version's translation/<id>/ of this one's language)
    return done;
}

// a folder's entries moved into another, their folders merged (an add-on's into its game's)
bool mergeInto(const std::string& from, const std::string& to) {
    struct Ctx {
        std::string to;
        bool ok = true;
    } ctx{withSlash(to)};
    const bool listed = SDL_EnumerateDirectory( // (false: `from` can't be listed - nothing merged)
        from.c_str(),
        [](void* user, const char* parent, const char* name) -> SDL_EnumerationResult {
            Ctx& c = *static_cast<Ctx*>(user);
            const std::string p = std::string(parent) + name, t = c.to + name;
            std::error_code ec; // (a symlink where a folder is merged in: replaced, not merged into - its target is outside)
            if (isDir(p) && isDir(t) && !std::filesystem::is_symlink(std::filesystem::u8path(t), ec)) c.ok = mergeInto(withSlash(p), t);
            else {
                if (exists(t)) SDL_RemovePath(t.c_str());
                c.ok = SDL_RenamePath(p.c_str(), t.c_str());
            }
            return c.ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
        },
        &ctx);
    return listed && ctx.ok;
}

// ---- a Vita program (a SELF) decrypted to its ELF, as Vita3K does when it loads one (its
// packages/sce_utils.cpp, GPL-2.0): the segments' keys in its metadata - for an app, under the
// NPDRM key and its klicensee, then the metadata key (Vita3K's retail app keys, by the SELF's key
// revision and system version) -, each segment AES-128-CTR, some deflated

struct SelfKey {
    int revision;
    const char* key; // (AES-256)
    const char* iv;
    uint64_t minVersion, maxVersion;
};
const SelfKey kAppMetadataKeys[] = {
    {0, "AAA508FA5E85EAEE597ED2B27804D22287CFADF1DF32EDC7A7C58E8C9AA8BB36", "CD1BD3A59200CC67A3B804808DC2AE73", 0x00000000000, 0x16920000000},
    {0, "5661E5FB20CFD1D1DFF50C1E59A6EA977D0AA5C5770F53B9CDD4E9451FFF55CB", "23D02FF79BF430E2D123869BF0CACAA0", 0x18000000000, ~uint64_t(0)},
    {1, "4181B2DF5F5D94D3C80B7D86EACF1928533A49BA58EDE2B43CDEE7E572568BD4", "B1678C0543B6C1997B63A6F4F3C8FD33", 0, ~uint64_t(0)},
    {2, "5282582F17F068F89A260AAFB71C58928F45A8D08C681376B07FF9EAB1114226", "29672DF43E426F41AF46D42E8437D449", 0, ~uint64_t(0)},
    {3, "270CBA370061B87077672ADB5142D18844AAED352A9CCEE63602B0D740594334", "1CF2454FBF47D76221B91AFC3B608C28", 0, ~uint64_t(0)},
    {4, "A782BC5A9EDDFC49A513FF3E592C4677A8C8920F23C9F11F2558FB9D99A43868", "559B5E658559EB65EBF892C274E098A9", 0, ~uint64_t(0)},
    {5, "12D64D0172495226010A687DE245A73DE028B3561E25E69BABC325636F3CAE0A", "F149EED1757E5A915B24309795BFC380", 0, ~uint64_t(0)},
};
const char* const kNpdrmKeys[2] = {"C10368BF3D2943BC6E5BD05E46A9A7B6", "16419DD3BFBE8BDC596929B72CE237CD"}; // (key revision < 2, 2 on)

std::vector<uint8_t> hexBytes(const char* hex) {
    std::vector<uint8_t> out;
    for (size_t k = 0; hex[k] && hex[k + 1]; k += 2) out.push_back(uint8_t(std::stoi(std::string(hex + k, 2), nullptr, 16)));
    return out;
}
uint32_t le32At(const std::vector<uint8_t>& f, uint64_t at) { return at + 4 <= f.size() ? u32(&f[size_t(at)]) : 0; }
uint64_t le64At(const std::vector<uint8_t>& f, uint64_t at) { return at + 8 <= f.size() ? u64(&f[size_t(at)]) : 0; }

// whether a program's segments are encrypted (its first's "plaintext" no)
bool selfEncrypted(const std::vector<uint8_t>& f) {
    if (f.size() < 0x80 || std::memcmp(f.data(), "SCE\0", 4) != 0) return false;
    return le32At(f, le64At(f, 32 + 56) + 24) == 1;
}

bool decryptSelf(const std::vector<uint8_t>& f, const uint8_t* klic, std::vector<uint8_t>& elf, std::string* error) {
#ifdef CR_HAVE_VITA_DECRYPT
    if (f.size() < 0x80 || std::memcmp(f.data(), "SCE\0", 4) != 0 || (f[10] | f[11] << 8) != 1) return fail(error, tr("not a SELF"));
    const int keyRevision = f[9];
    const uint64_t metadataAt = le32At(f, 12), headerLength = le64At(f, 16);
    const uint64_t appInfo = le64At(f, 32 + 24), elfAt = le64At(f, 32 + 32), phdrAt = le64At(f, 32 + 40), segAt = le64At(f, 32 + 56);
    const uint32_t selfType = le32At(f, appInfo + 12);
    const uint64_t sysVersion = le64At(f, appInfo + 16);
    if (headerLength > f.size() || metadataAt + 48 + 64 > headerLength || elfAt + 52 > f.size()) return fail(error, tr("a broken SELF"));
    const int phnum = f[size_t(elfAt) + 44] | f[size_t(elfAt) + 45] << 8;
    struct Segment {
        uint64_t offset, size;
        bool compressed, encrypted;
        uint32_t fileOffset, fileSize;
    };
    std::vector<Segment> segs;
    bool any = false;
    for (int i = 0; i < phnum; ++i) {
        const uint64_t s = segAt + uint64_t(i) * 32, p = phdrAt + uint64_t(i) * 32;
        segs.push_back({le64At(f, s), le64At(f, s + 8), le32At(f, s + 16) == 2, le32At(f, s + 24) == 1, le32At(f, p + 4), le32At(f, p + 16)});
        any = any || segs.back().encrypted;
        if (segs.back().offset + segs.back().size > f.size()) return fail(error, tr("a broken SELF (a segment past its end)"));
    }
    struct Keyed {
        int idx;
        std::vector<uint8_t> key, iv;
    };
    std::vector<Keyed> keyed; // (the encrypted segments, in the metadata's order)
    if (any) {
        const SelfKey* mk = nullptr;
        for (const SelfKey& k : kAppMetadataKeys)
            if (k.revision == keyRevision && sysVersion >= k.minVersion && sysVersion <= k.maxVersion) mk = &k;
        if (selfType != 8 || !mk) return fail(error, tr("a SELF of a kind (or key revision) the port has no key for"));
        std::vector<uint8_t> dat(f.begin() + long(metadataAt + 48), f.begin() + long(headerLength));
        uint8_t in[64], info[64], zero[16] = {}, iv[16] = {};
        std::memcpy(in, dat.data(), 64);
        { // (an app's: the metadata's first block under the klicensee, itself under the NPDRM key)
            const std::vector<uint8_t> np = hexBytes(kNpdrmKeys[keyRevision >= 2 ? 1 : 0]);
            uint8_t klicKey[16];
            std::memcpy(iv, zero, 16);
            crypto::aesCbcDecrypt(klic, klicKey, 16, np.data(), 128, iv);
            std::memcpy(iv, zero, 16);
            crypto::aesCbcDecrypt(dat.data(), in, 64, klicKey, 128, iv);
        }
        const std::vector<uint8_t> key = hexBytes(mk->key), kiv = hexBytes(mk->iv);
        std::memcpy(iv, kiv.data(), 16);
        crypto::aesCbcDecrypt(in, info, 64, key.data(), 256, iv);
        for (int k = 16; k < 32; ++k)
            if (info[k] || info[k + 32]) return fail(error, tr("its key doesn't open it (its licence isn't its own?)"));
        std::vector<uint8_t> meta((dat.size() - 64) / 16 * 16);
        std::memcpy(iv, info + 32, 16);
        crypto::aesCbcDecrypt(dat.data() + 64, meta.data(), meta.size(), info, 128, iv);
        if (meta.size() < 32) return fail(error, tr("a broken SELF (no metadata)"));
        const uint32_t sections = le32At(meta, 12), keys = le32At(meta, 16);
        const uint64_t vault = 32 + uint64_t(sections) * 48;
        if (vault + uint64_t(keys) * 16 > meta.size()) return fail(error, tr("a broken SELF (its metadata)"));
        for (uint32_t k = 0; k < sections; ++k) {
            const uint64_t m = 32 + uint64_t(k) * 48;
            const int segIdx = int(le32At(meta, m + 20)), keyIdx = int(le32At(meta, m + 36)), ivIdx = int(le32At(meta, m + 40));
            if (le32At(meta, m + 32) != 3) continue; // (AES-128-CTR)
            if (keyIdx < 0 || ivIdx < 0 || uint32_t(keyIdx) >= keys || uint32_t(ivIdx) >= keys || segIdx < 0 || segIdx >= phnum)
                return fail(error, tr("a broken SELF (its keys)"));
            keyed.push_back({segIdx, std::vector<uint8_t>(meta.begin() + long(vault + 16 * uint64_t(keyIdx)), meta.begin() + long(vault + 16 * uint64_t(keyIdx) + 16)),
                             std::vector<uint8_t>(meta.begin() + long(vault + 16 * uint64_t(ivIdx)), meta.begin() + long(vault + 16 * uint64_t(ivIdx) + 16))});
        }
    }
    // the ELF: its header and program headers, each segment at its p_offset
    elf.assign(f.begin() + long(elfAt), f.begin() + long(elfAt + 52));
    for (int i = 0; i < phnum; ++i) elf.insert(elf.end(), f.begin() + long(phdrAt + uint64_t(i) * 32), f.begin() + long(phdrAt + uint64_t(i) * 32 + 32));
    for (int i = 0; i < phnum; ++i) {
        const int idx = keyed.empty() ? i : i < int(keyed.size()) ? keyed[size_t(i)].idx : -1;
        if (idx < 0) break;
        const Segment& s = segs[size_t(idx)];
        if (s.fileSize == 0) continue;
        if (s.fileOffset > elf.size()) elf.resize(s.fileOffset);
        std::vector<uint8_t> data(f.begin() + long(s.offset), f.begin() + long(s.offset + s.size));
        if (s.encrypted) {
            if (keyed.empty()) return fail(error, tr("a broken SELF (an encrypted segment without its key)"));
            std::vector<uint8_t> iv = keyed[size_t(i)].iv;
            std::vector<uint8_t> plain(data.size());
            crypto::aesCtr(data.data(), plain.data(), data.size(), keyed[size_t(i)].key.data(), 128, iv.data());
            data.swap(plain);
        }
        if (s.compressed) {
#if defined(CR_HAVE_ZLIB) || defined(CR3_HAVE_ZLIB)
            std::vector<uint8_t> out(size_t(s.fileSize));
            uLongf n = uLongf(out.size());
            if (uncompress(out.data(), &n, data.data(), uLong(data.size())) != Z_OK) return fail(error, tr("a segment doesn't inflate"));
            out.resize(n);
            data.swap(out);
#else
            return fail(error, tr("built without zlib"));
#endif
        }
        if (elf.size() > s.fileOffset) elf.resize(s.fileOffset); // (at its offset, over what came before)
        elf.insert(elf.end(), data.begin(), data.end());
    }
    return true;
#else
    (void)f, (void)klic, (void)elf;
    return fail(error, tr("this build can't decrypt the Vita's programs"));
#endif
}

// a licence's klicensee: the dump's sce_sys/package/work.bin, else Vita3K's ux0/license/<id>/*.rif (+0x50)
bool klicenseeOf(const std::string& root, const std::string& id, uint8_t* key) {
    std::vector<std::string> tries = {withSlash(root) + "sce_sys/package/work.bin"};
    const std::string lic = parentOf(parentOf(withSlash(root))) + "license/" + id + "/";
    int count = 0;
    char** names = SDL_GlobDirectory(lic.c_str(), "*.rif", SDL_GLOB_CASEINSENSITIVE, &count);
    for (int k = 0; names && k < count; ++k) tries.push_back(lic + names[k]);
    SDL_free(names);
    for (const std::string& t : tries) {
        SDL_IOStream* w = SDL_IOFromFile(t.c_str(), "rb");
        const bool got = w && SDL_SeekIO(w, 0x50, SDL_IO_SEEK_SET) == 0x50 && SDL_ReadIO(w, key, 16) == 16;
        if (w) SDL_CloseIO(w);
        if (got) return true;
    }
    return false;
}

// The game as installed: <id>/ - or the Prequel Trilogy's PCSG00457/ with this game's folder in it
// (CR1-U, CRO-U and CR2-U's games' data in its add-ons, ux0/addcont/PCSG00457/<addon>/) -, found
// from Vita3K's folder (its own, or the pref path its config.yml names), ux0, ux0/app, a dump's
// folder (its app/; an archive's "<title> (JPN)/app/<id>/" a folder or two down), the install
// or the game's folder itself
struct VitaInstall {
    std::string root;  // <id>/ or PCSG00457/
    bool trilogy = false;
    std::string addon; // (the trilogy's: its add-on's folder, "" none)
};
std::string addonOf(const SetupGame& g, const std::string& root) {
    if (!*g.trilogyAddon) return {};
    const std::string a = parentOf(parentOf(root)) + "addcont/PCSG00457/" + g.trilogyAddon + "/";
    return isDir(a) ? a : std::string();
}
bool findVitaInstall(const std::string& picked, const SetupGame& g, VitaInstall& out, int depth = 0) {
    const std::string p = withSlash(picked), id = g.vitaId, tri = g.trilogyDir;
    std::vector<std::string> tops = {p, p + "app/", p + "ux0/app/", parentOf(p), parentOf(parentOf(p))};
    if (depth == 0) // (a dump's own folder or an archive's: the app/ a folder or two down)
        for (const std::string& top : {p, p + "app/"}) {
            int count = 0;
            char** names = SDL_GlobDirectory(top.c_str(), "*", 0, &count);
            for (int k = 0; names && k < count; ++k)
                if (isDir(top + names[k])) tops.push_back(withSlash(top + names[k])), tops.push_back(withSlash(top + names[k]) + "app/");
            SDL_free(names);
        }
    auto usable = [&](const std::string& root, bool trilogy) {
        if (!isDir(root)) return false;
        if (!trilogy) return encryptedVita(root) || g.vitaOk(root);
        return isDir(root + tri) && (encryptedVita(root) || g.vitaOk(root + tri + "/") || !addonOf(g, root).empty());
    };
    std::string lacking; // (the trilogy without this game's add-on: said so)
    for (const std::string& top : tops) {
        if (top.empty()) continue;
        for (const std::string& root : {top + id + "/", baseName(top) == id ? top : std::string()})
            if (!root.empty() && usable(root, false)) return out = {root, false, {}}, true;
        if (tri.empty()) continue;
        for (const std::string& root : {top + "PCSG00457/", baseName(top) == "PCSG00457" ? top : std::string()}) {
            if (!root.empty() && usable(root, true)) return out = {root, true, addonOf(g, root)}, true;
            if (!root.empty() && isDir(root + tri) && lacking.empty()) lacking = root;
        }
    }
    if (!lacking.empty()) out = {lacking, true, {}};
    // (Vita3K's own folder: its config.yml's pref-path, where its ux0 is)
    size_t size = 0;
    if (char* text = static_cast<char*>(SDL_LoadFile((p + "config.yml").c_str(), &size))) {
        const std::string all(text, size);
        SDL_free(text);
        const size_t at = all.find("pref-path:");
        if (at != std::string::npos && depth < 2) {
            std::string pref = all.substr(at + 10, all.find('\n', at) - at - 10);
            pref.erase(0, pref.find_first_not_of(" \t'\""));
            while (!pref.empty() && (pref.back() == '\r' || pref.back() == ' ' || pref.back() == '\'' || pref.back() == '"')) pref.pop_back();
            if (pref.rfind("./", 0) == 0 || pref.rfind(".\\", 0) == 0 || pref == ".") pref = p + pref.substr(std::min<size_t>(pref.size(), 2)); // (relative: Vita3K's folder's)
            if (!pref.empty() && withSlash(pref) != p) return findVitaInstall(pref, g, out, depth + 1);
        }
    }
    return false;
}

// A Vita dump's archive's entries this game's: those under its title id - the trilogy's PCSG00457 and
// its add-on, not the other games' (the setup's pick, one copied into vita/)
std::function<bool(const std::string&)> vitaParts(const SetupGame& g) {
    return [id = std::string(g.vitaId), addon = std::string(g.trilogyAddon), trilogy = *g.trilogyDir != 0](const std::string& n) {
        const std::string s = "/" + n + "/";
        if (s.find("/" + id + "/") != std::string::npos) return true;
        if (!trilogy || s.find("/PCSG00457/") == std::string::npos) return false;
        return s.find("/addcont/") == std::string::npos || (!addon.empty() && s.find("/" + addon + "/") != std::string::npos);
    };
}

// (the Prequel Trilogy's games: their folders and programs side by side in its PCSG00457/ - CR3 itself too)
const char* const kGames[] = {"CR1", "CRO", "CR2", "CR3"};
// a trilogy game's own entries in PCSG00457/: its folder, its program, the program decrypted beside it
std::vector<std::string> trilogyEntries(const std::string& game) { return {game, game + ".self", game + ".elf"}; }
std::vector<std::string> otherTrilogyEntries(const std::string& tri) { // (the other games')
    std::vector<std::string> out;
    for (const char* other : kGames)
        if (tri != other)
            for (const std::string& e : trilogyEntries(other)) out.push_back(e);
    return out;
}
std::string noSlash(std::string p) { // (a link's own path: "link/" would be its target)
    while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    return p;
}
bool present(const std::string& p) { // (there - a link too, never followed)
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::symlink_status(fsPath(noSlash(p)), ec));
}
bool realDir(const std::string& p) { // (a folder, not a link to one)
    std::error_code ec;
    return std::filesystem::is_directory(std::filesystem::symlink_status(fsPath(noSlash(p)), ec));
}
// The other games' entries a trilogy setup carried into its staged copy (`part`) put back: into `done` - its .old where a
// promote couldn't put that back -, made anew where neither is there. False: one couldn't go back (`part` is then kept, not
// removed: nothing lost). `anyPort` (recovering a .part a run cut short - maybe another port's, whose own game isn't this
// one's): the entries its PCSG00457.carried names, any game's - one whose place in `done` (or its .old) is empty goes back;
// one whose place is taken, or not named, is that run's staged copy, dropped with the .part
// (<v>PCSG00457.carried, beside it: the entries a setup is carrying, written before the first goes - a run cut short says
// what it took; gone once they're in the new copy's place or back)
std::string carriedList(const std::string& done) { return noSlash(done) + ".carried"; }
bool putCarriedBack(const std::string& part, const std::string& done, const std::string& tri, bool anyPort = false) {
    const std::string old = noSlash(done) + ".old/", list = carriedList(done);
    std::vector<std::string> left;
    if (anyPort) {
        std::vector<std::string> named; // (the list's; none: nothing was carried - the .part is the staged copy alone,
        // maybe cut short mid-copy: never put in place)
        if (present(list)) {
            // (a list there that can't be read - not a file, or its read fails -: what was carried unknown, so nothing is
            // put back or dropped - the .part and the list kept, the next setup stopped before them)
            SDL_PathInfo info{};
            SDL_IOStream* f = SDL_GetPathInfo(list.c_str(), &info) && info.type == SDL_PATHTYPE_FILE ? SDL_IOFromFile(list.c_str(), "rb") : nullptr;
            std::string text, line;
            bool read = f != nullptr;
            if (f) {
                char buf[512];
                for (size_t n; (n = SDL_ReadIO(f, buf, sizeof buf)) > 0;) text.append(buf, n);
                read = SDL_GetIOStatus(f) != SDL_IO_STATUS_ERROR;
                SDL_CloseIO(f);
            }
            if (!read) {
                SDL_Log("setup: %s can't be read - %s kept as it is", list.c_str(), part.c_str());
                return false;
            }
            for (char c : text + "\n")
                if (c == '\n' || c == '\r') {
                    for (const char* game : kGames)
                        for (const std::string& e : trilogyEntries(game))
                            if (line == e) named.push_back(e);
                    line.clear();
                } else line += c;
        }
        for (const std::string& e : named)
            if (present(part + e) && !present(done + e) && !present(old + e)) left.push_back(e);
    } else
        for (const std::string& e : otherTrilogyEntries(tri))
            if (present(part + e)) left.push_back(e);
    if (left.empty()) return SDL_RemovePath(list.c_str()), true;
    std::string to = done;
    if (!realDir(done)) {
        if (realDir(old)) to = old;
        else if (present(done) || !SDL_CreateDirectory(done.c_str())) to.clear();
    }
    bool all = !to.empty();
    for (const std::string& e : left)
        all = all && !present(to + e) && SDL_RenamePath((part + e).c_str(), (to + e).c_str());
    if (!all) SDL_Log("setup: the other games' parts carried into %s couldn't all go back to %s - kept there", part.c_str(), done.c_str());
    else SDL_RemovePath(list.c_str());
    return all;
}

// The Vita release found (`in`) installed into <r>vita/<id>/ - the trilogy's PCSG00457/: a dump's
// decrypted, else copied (the trilogy's own files and this game's folder, not the other games'), the
// trilogy's add-on (this game's data) merged into this game's folder, its program decrypted beside it
// (vitaProgram). 1 done (`dest` this game's folder), 0 can't be written there, -1 not usable (`why`
// says, else `notGame`: not the game as the port reads it)
// (installVita's `why` where another port's setup or recovery holds the trilogy's shared folder now)
std::string trilogyBusy() { return tr("Another Chaos Rings port is setting up the Vita trilogy in this folder. Let it finish, then try again."); }
int installVita(const SetupGame& g, const VitaInstall& in, const std::string& r, std::string& dest, std::string& why, bool& notGame) {
    const std::string tri = g.trilogyDir, name = in.trilogy ? "PCSG00457" : g.vitaId;
    const std::string v = r + "vita/", done = v + name + "/", part = partOf(done); // (PCSG00457.part/; else <id>.cr3.part/)
    if (!isDir(v) && !SDL_CreateDirectory(v.c_str())) return 0;
    // (the trilogy's folder is shared: another port's setup or recovery in it now - its .part no leftover - waited for;
    // held to the end, through the carry and the promote. A lock file that can't be made: vita/ can't be written - the next folder)
    std::unique_ptr<FileLock> shared;
    if (in.trilogy) {
        shared = std::make_unique<FileLock>(v + "PCSG00457.lock");
        if (!shared->held) return shared->busy ? (why = trilogyBusy(), -1) : 0;
    }
    if (isDir(part)) { // (one a run cut short left: the other games' parts carried into it back first)
        if (in.trilogy && realDir(part) && !putCarriedBack(part, done, tri, true)) return 0;
        removeTree(part);
    }
    // (no .part: a carried list left is stale - its removal failed - and never speaks for this run's, cut short before its carry)
    if (in.trilogy && !present(part)) SDL_RemovePath(carriedList(done).c_str());
    if (in.trilogy) { // (a lone PCSG00457.old a run cut short left - the other games' parts in it: put back first, or the
        // carry below would find nothing and the promote would drop that .old with them)
        const std::string old = noSlash(done) + ".old";
        if (realDir(old) && !present(done) && !SDL_RenamePath(old.c_str(), noSlash(done).c_str())) return 0;
    }
    { // (room for it: the decrypted copy - the add-on's too - beside what it is decrypted from)
        const uint64_t need = treeBytes(in.root) + (in.addon.empty() ? 0 : treeBytes(in.addon));
        std::error_code ec;
        const std::filesystem::space_info room = std::filesystem::space(fsPath(v), ec);
        if (!ec && room.available < need + (64u << 20)) {
            why = trf("it needs about {0} GB free in {1}, and there is {2} GB", {gb(double(need)), v, gb(double(room.available))});
            lastFailed() = Failed::CantBeWritten; // (the room, not the dump: a dropped dump's tried again - installDroppedVita)
            return notGame = true, -1;
        }
    }
    bool good;
    if (encryptedVita(in.root)) {
        {
            Progress bar(g.title, tr("Decrypting the Vita release ..."));
            good = decryptVita(in.root, part, &why, [&](double x) { bar.show(x); });
        }
        if (!good) return removeTree(part), lastFailed() == Failed::CantBeWritten ? 0 : (notGame = true, -1);
        if (in.trilogy)
            for (const std::string& e : otherTrilogyEntries(tri)) removeTree(part + e);
    } else {
        Progress bar(g.title, tr("Copying the Vita release ..."));
        Copier copy{[&](double x) { bar.show(x); }, treeBytes(in.root)}; // (the trilogy's other games left: the bar ends short)
        good = SDL_CreateDirectory(part.c_str());
        struct Ctx {
            Copier* c;
            std::string part, only;
            bool ok = true;
        } ctx{&copy, part, in.trilogy ? tri : std::string()};
        if (good)
            good = SDL_EnumerateDirectory( // (false: the release's folder can't be listed - not copied)
                in.root.c_str(),
                [](void* user, const char* parent, const char* n) -> SDL_EnumerationResult {
                    Ctx& x = *static_cast<Ctx*>(user);
                    const std::string p = std::string(parent) + n, s = n;
                    if (!x.only.empty())
                        for (const std::string& e : otherTrilogyEntries(x.only))
                            if (s == e) return SDL_ENUM_CONTINUE;
                    x.ok = isDir(p) ? x.c->tree(withSlash(p), x.part + s) : x.c->file(p, x.part + s);
                    return x.ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
                },
                &ctx);
        good = good && ctx.ok;
        if (!good) return removeTree(part), 0;
    }
    if (!in.addon.empty()) { // (the trilogy's add-on: this game's data, into its folder)
        const std::string a = v + ownName("addon.part") + "/";
        if (isDir(a)) removeTree(a);
        bool lacking = false; // (an add-on without this game's folder: not the game's, as before the merge was checked)
        if (encryptedVita(in.addon)) {
            {
                Progress bar(g.title, tr("Decrypting the game's add-on ..."));
                good = decryptVita(in.addon, a, &why, [&](double x) { bar.show(x); });
            }
            lacking = good && !isDir(a + tri);
            good = good && !lacking && mergeInto(a + tri + "/", part + tri + "/");
        } else if ((lacking = !isDir(in.addon + tri))) {
            good = false;
        } else {
            Progress bar(g.title, tr("Copying the game's add-on ..."));
            Copier copy{[&](double x) { bar.show(x); }, treeBytes(in.addon + tri + "/")};
            good = copy.tree(in.addon + tri + "/", part + tri);
        }
        removeTree(a);
        if (!good) return removeTree(part), lacking ? (notGame = true, -1) : why.empty() || lastFailed() == Failed::CantBeWritten ? 0 : (notGame = true, -1);
    }
    if (g.vitaProgram) { // (its program, encrypted: decrypted beside it - <name>.elf)
        const std::string program = in.trilogy ? tri + ".self" : std::string("eboot.bin");
        size_t size = 0;
        std::vector<uint8_t> self;
        if (void* d = SDL_LoadFile((part + program).c_str(), &size)) self.assign(static_cast<uint8_t*>(d), static_cast<uint8_t*>(d) + size), SDL_free(d);
        const std::string elfName = part + program.substr(0, program.rfind('.')) + ".elf";
        if (selfEncrypted(self) && !exists(elfName)) { // (a copy an earlier setup made has it decrypted beside it already)
            uint8_t klic[16];
            std::vector<uint8_t> elf;
            if (!klicenseeOf(in.root, name, klic)) why = trf("{0}: no licence to decrypt it with (the dump's work.bin, Vita3K's ux0/license)", {program});
            else if (decryptSelf(self, klic, elf, &why)) {
                const std::string to = part + program.substr(0, program.rfind('.')) + ".elf";
                SDL_IOStream* o = SDL_IOFromFile(to.c_str(), "wb");
                const bool wrote = o && SDL_WriteIO(o, elf.data(), elf.size()) == elf.size();
                if (o) SDL_CloseIO(o);
                if (!wrote) return removeTree(part), 0;
            } else why = trf("{0}: {1}", {program, why});
            if (!why.empty()) return removeTree(part), notGame = true, -1;
        }
    }
    // (checked before it takes the place of the copy there: one that doesn't read leaves that one as it was)
    if (!g.vitaOk(in.trilogy ? part + tri + "/" : part) && !g.vitaOk(part)) return removeTree(part), notGame = true, -1;
    // (the trilogy's folder can be shared: CR1-U, CRO-U and CR2-U set theirs up in the same <r>vita/PCSG00457/ when the
    // game folders are one - an AppImage's folder, /Applications. Their games and programs go along into the new copy, and
    // back if it doesn't take the place. A link there is replaced as a link: what it points to is left as it is)
    bool carried = true;
    if (in.trilogy) {
        // (what goes, said first: a run cut short in the middle leaves it for the next to put back. A link there: nothing
        // carried out of what it points to - listed or moved -, the link replaced alone)
        const bool shared = realDir(done);
        std::string names;
        if (shared)
            for (const std::string& e : otherTrilogyEntries(tri))
                if (present(done + e)) names += e + "\n";
        if (names.empty()) // (one a run left - its removal failed - never speaks for this run's .part)
            carried = SDL_RemovePath(carriedList(done).c_str()) || !present(carriedList(done));
        else {
            SDL_IOStream* f = SDL_IOFromFile(carriedList(done).c_str(), "wb");
            carried = f && SDL_WriteIO(f, names.data(), names.size()) == names.size();
            if (f) carried = SDL_CloseIO(f) && carried;
        }
        for (const std::string& e : otherTrilogyEntries(tri))
            if (carried && shared && present(done + e)) {
                if (present(part + e)) removeTree(part + e); // (never the dump's: the copy set up there is that game's)
                carried = SDL_RenamePath((done + e).c_str(), (part + e).c_str());
            }
    }
    if (!carried || !promote(part, done)) {
        if (!in.trilogy || putCarriedBack(part, done, tri)) removeTree(part);
        return 0;
    }
    if (in.trilogy) SDL_RemovePath(carriedList(done).c_str()); // (they're in the new copy's place)
    dest = in.trilogy ? done + tri + "/" : done;
    return 1;
}

// a job done in the game folder, else - it can't be written there - in the profile folder: `job`
// returns 1 done, 0 not (the next folder tried), -1 not and no use trying again
bool inGameFolder(const std::vector<std::string>& roots, const std::function<int(const std::string&)>& job) {
    for (const std::string& r : roots) {
        bool had[4];
        static const char* const kKinds[4] = {"ios", "android", "vita", "translation"};
        for (int k = 0; k < 4; ++k) had[k] = isDir(r + kKinds[k]);
        const int got = job(r);
        if (got <= 0) // (a folder it made for nothing: gone again - SDL_RemovePath takes an empty one alone)
            for (int k = 0; k < 4; ++k)
                if (!had[k]) SDL_RemovePath((r + kKinds[k]).c_str());
        if (got != 0) return got > 0;
    }
    return false;
}

// the Android files: those picked that are packages, and beside them the OBB of its name and the
// APKs carrying its package (not every APK in a downloads folder - another game's)
// (one a name: each is copied into android/ by its name, so two of one name - base.apk from two folders - would have the
// second take the first's place and its backup's, and the APK there before lost where neither is the game: the first kept.
// Case aside, as a Windows or macOS folder takes them)
std::vector<std::string> androidFiles(const SetupGame& g, const std::vector<std::string>& picked) {
    std::vector<std::string> files;
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    auto add = [&](const std::string& f) {
        const std::string n = lower(baseName(f));
        if (std::none_of(files.begin(), files.end(), [&](const std::string& h) { return lower(baseName(h)) == n; })) files.push_back(f);
    };
    bool obb = false, apk = false;
    for (const std::string& f : picked) {
        if (endsWith(f, ".apks") || endsWith(f, ".xapk")) add(f), obb = apk = true;
        else if (endsWith(f, ".obb")) add(f), obb = true;
        else if (endsWith(f, ".apk")) add(f), apk = true;
    }
    std::vector<std::string> dirs;
    for (const std::string& f : picked)
        if (const std::string d = parentOf(f); !d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d);
    std::string pkg = g.package;
    for (char& c : pkg) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const std::string& d : dirs) {
        int count = 0;
        char** names = SDL_GlobDirectory(d.c_str(), "*", 0, &count);
        for (int k = 0; names && k < count; ++k) {
            const std::string n = names[k];
            std::string low = n;
            for (char& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (!obb && n == g.obbHint) add(d + n);
            if (!apk && !pkg.empty() && endsWith(low, ".apk") && low.find(pkg) != std::string::npos) add(d + n);
        }
        SDL_free(names);
    }
    return files;
}

// this game's part of a game folder's vita/ (`v`), relative to it: vita/<id>/, and in the trilogy's PCSG00457/ its folder and
// programs - the whole PCSG00457/ where no other game's are in it (a link there: moved or removed as a link, never entered)
std::vector<std::string> ownVitaParts(const SetupGame& g, const std::string& v) {
    std::vector<std::string> own;
    if (*g.vitaId) own.push_back(g.vitaId);
    if (*g.trilogyDir) {
        const std::string t = v + "PCSG00457/";
        bool others = false;
        if (realDir(t))
            for (const std::string& e : otherTrilogyEntries(g.trilogyDir)) others = others || present(t + e);
        if (!others) own.push_back("PCSG00457");
        else
            for (const std::string& e : trilogyEntries(g.trilogyDir)) own.push_back("PCSG00457/" + e);
    }
    return own;
}

// `from`'s entries moved into `to` where `to` has none of that name; real folders on both sides merged (a link never
// entered). What `to` has already stays; what is left in `from` the caller removes - only where this returns true: false, an
// entry couldn't be moved (or `from` listed), and is still in `from`
bool mergeBack(const std::filesystem::path& from, const std::filesystem::path& to) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> items; // (listed first: moved out of the folder while it is listed, one could be skipped)
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) items.push_back(it->path());
    bool all = !ec;
    for (const fs::path& p : items) {
        const fs::path t = to / p.filename();
        if (!fs::exists(fs::symlink_status(t, ec))) {
            fs::rename(p, t, ec);
            all = all && !ec;
        } else if (fs::is_directory(fs::symlink_status(p, ec)) && fs::is_directory(fs::symlink_status(t, ec))) all = mergeBack(p, t) && all;
    }
    return all;
}

// whether vita/ (`v`) holds the trilogy's shared folder, or a setup's staging for it (any port's .part, a promote's .old
// between its two renames): --prepare's moves there take the four ports' lock first
bool trilogyThere(const SetupGame& g, const std::string& v) {
    return *g.trilogyDir && (present(v + "PCSG00457") || present(v + "PCSG00457.old") || present(v + "PCSG00457.part"));
}

// vita/PCSG00457.lock (`v`: vita/) taken into `lock` for --prepare's moves in the shared folder. False: another port's
// setup or recovery holds it now - its folders mid-move, nothing to touch (a lock file that can't be made - vita/ not
// writable - is no other run's: gone on without it, what can't be written failing as it did before the lock)
bool sharedFree(const std::string& v, std::unique_ptr<FileLock>& lock, const char* what) {
    lock = std::make_unique<FileLock>(v + "PCSG00457.lock");
    if (!lock->busy) return true;
    SDL_Log("setup: %sPCSG00457.lock held by another port's setup now - %s left as it is", v.c_str(), what);
    return false;
}

// whether `p` (ownVitaParts') is in the trilogy's shared folder - PCSG00457/ or an entry of it. One that wasn't there when
// --prepare looked, its lock not taken then, is left alone: there now, it is another port's setup's, which holds the lock
bool trilogyPart(const std::string& p) { return p.compare(0, 9, "PCSG00457") == 0; }

std::string lowered(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// whether `name` in the game folder's ios/ or android/ (`kind`) is certainly this game's copy, by its name: its iOS app
// (iosApp's <start>*.app), a file of its Android package's (<..package..>.obb, .apk, .apks, .xapk). Any other - a base.apk,
// another port's app - could be another's
bool ownCopy(const SetupGame& g, const char* kind, const std::string& name) {
    const std::string k = kind, b = lowered(name);
    if (k == "ios") return *g.iosApp && b.compare(0, std::strlen(g.iosApp), lowered(g.iosApp)) == 0 && endsWith(b, ".app");
    if (k == "android")
        return *g.package && b.find(lowered(g.package)) != std::string::npos &&
               (endsWith(b, ".obb") || endsWith(b, ".apk") || endsWith(b, ".apks") || endsWith(b, ".xapk"));
    return false;
}

// whether `name` is another port's game's by its name: the series' "Chaos Rings" in it, however spaced - a package's
// com.square_enix.chaosrings2gp, chaosringsomega.googleplay, chaosrings.googleplay; CR1's 05818-chaos-rings-1.1.1.apk;
// CR2's ChaosRings2enHD.app, CRO's ChaosRingsOmegaHDeng.app - where no mention is this game's: followed by 3 or III
// (chaosrings3gp, "Chaos Rings III_1.1.3.apks", ChaosRings3_FINAL_ENG.app)
bool othersName(const std::string& name) {
    std::string s;
    for (const unsigned char c : name)
        if (std::isalnum(c)) s += char(std::tolower(c));
    bool other = false;
    for (size_t at = s.find("chaosrings"); at != std::string::npos; at = s.find("chaosrings", at + 1)) {
        const size_t rest = at + std::strlen("chaosrings");
        if (s.compare(rest, 1, "3") == 0 || s.compare(rest, 3, "iii") == 0) return false;
        other = true;
    }
    return other;
}
// What the setup put into the game folder's ios/ or android/ - the files copied in under the names they came with (a
// base.apk and its splits, "Chaos Rings III_1.1.3.apks", an .app renamed) - listed in <dir>/.cr3.placed, a name a line,
// for --prepare's copy aside (phoneAside and the rest) to tell them from the other ports' there
std::string placedRecord(const std::string& dir) { return withSlash(dir) + ownName("placed"); }
// the list's text; `listed` false: none there (an earlier build's setup, or none) - one there that can't be read is a list
// with nothing in it, not none
std::string readPlaced(const std::string& dir, bool& listed) {
    std::string text;
    listed = present(placedRecord(dir));
    if (std::FILE* f = std::fopen(placedRecord(dir).c_str(), "rb")) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
        std::fclose(f);
    }
    return text;
}
// the entry in the game folder's `kind`/ (`dir`) that the copy this game was set up from last - cr3-prepared.txt's source,
// --prepare's - was put in as, named as the setup names it: an Android pick (.apk, .apks, .xapk) copied under its own name;
// an .app copied under its own folder's name - the source itself, else the first in it or its Payload/, as --prepare hands
// it over (a source gone: unknown). "" none: no record, one of another kind, an .ipa (unpacked under its own app's name,
// ownCopy's already)
std::string recordedEntry(const char* kind, const std::string& dir) {
    namespace fs = std::filesystem;
    std::string src;
    if (std::FILE* f = std::fopen((fsPath(noSlash(dir)).parent_path() / kPreparedRecord).u8string().c_str(), "rb")) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) src.append(buf, n);
        std::fclose(f);
    }
    while (!src.empty() && (src.back() == '\n' || src.back() == '\r' || src.back() == '/' || src.back() == '\\')) src.pop_back();
    if (src.empty()) return {};
    const fs::path p = fsPath(src);
    const std::string ext = lowered(p.extension().u8string()), k = kind;
    if (k == "android") return ext == ".apk" || ext == ".apks" || ext == ".xapk" ? p.filename().u8string() : std::string();
    if (k != "ios") return {};
    if (ext == ".app") return p.filename().u8string();
    std::error_code ec;
    for (const fs::path& in : {p, p / "Payload"})
        for (const fs::directory_entry& e : fs::directory_iterator(in, ec))
            if (e.is_directory(ec) && e.path().extension() == ".app") return e.path().filename().u8string();
    return {};
}
// this game's copy in the folder `dir` of `kind` (ios, android): its entries' names - ownCopy's, and those its list names
// (no list there - an earlier build's setup -: the one cr3-prepared.txt says this game was set up from, recordedEntry's,
// and only where no other port's named file is there too; no other generic name - a base.apk, an .app - is this game's
// without a list) -, never one another port's name claims
std::vector<std::string> ownIn(const SetupGame& g, const char* kind, const std::string& dir) {
    namespace fs = std::filesystem;
    bool listed = false;
    const std::string list = "\n" + readPlaced(dir, listed) + "\n";
    std::vector<std::string> names, out;
    bool others = false;
    std::error_code ec;
    const std::string recorded = listed ? std::string() : recordedEntry(kind, dir);
    for (const fs::directory_entry& e : fs::directory_iterator(fsPath(noSlash(dir)), ec)) {
        const std::string n = e.path().filename().u8string();
        if (n.empty() || n[0] == '.') continue;
        if (othersName(n)) others = true;
        else names.push_back(n);
    }
    for (const std::string& n : names) {
        const bool inList = listed && (list.find("\n" + n + "\n") != std::string::npos || list.find("\n" + n + "\r\n") != std::string::npos);
        if (ownCopy(g, kind, n) || inList || (!listed && !others && !recorded.empty() && n == recorded)) out.push_back(n);
    }
    return out;
}
// `dir`'s list written anew, whole or not at all: this game's copy there now (ownIn's - where there was none, what the
// earlier build's setup put there counted in) and `added` (names about to be put there too). Not in a link (never entered)
bool notePlaced(const SetupGame& g, const char* kind, const std::string& dir, const std::vector<std::string>& added = {}) {
    if (!realDir(dir)) return false;
    std::vector<std::string> names = ownIn(g, kind, dir);
    for (const std::string& n : added)
        if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    std::string text, why;
    for (const std::string& n : names) text += n + "\n";
    if (crstorage::replaceFile(placedRecord(dir), text, &why)) return true;
    SDL_Log("setup: %s not written: %s", placedRecord(dir).c_str(), why.c_str());
    return false;
}

} // namespace

namespace {
// --prepare's copy aside of vita/: vita.cr3.old/ (oldOf). An earlier build's untagged vita.old/ - its whole vita/ then, the
// other games' parts in the trilogy's folder with it - is read for this game's entries in it alone (legacyVitaParts)
std::string vitaAsideOf(const std::string& folder) { return oldOf(withSlash(folder) + "vita/"); }
std::string vitaLegacyOf(const std::string& folder) { return withSlash(folder) + "vita.old/"; }
// whether a vita/ folder (`v`) holds anything but the four ports' lock file and this port's own records (.cr3.*), or can't be
// listed: a link aside never goes back in its place then - what is in it isn't this game's, its part cleared already
bool vitaHolds(const std::string& v) {
    std::error_code ec;
    const std::string own = std::string(".") + kOwnTag + ".";
    for (const std::filesystem::directory_entry& e : std::filesystem::directory_iterator(fsPath(noSlash(v)), ec)) {
        const std::string n = e.path().filename().u8string();
        if (n != "PCSG00457.lock" && n.compare(0, own.size(), own) != 0) return true;
    }
    return bool(ec);
}
// this game's entries in an earlier build's vita.old/ (`old`), relative to it: its <id>/, and in PCSG00457/ its folder and
// programs - all else there (the other games' parts, the trilogy's sce_sys/) maybe another's, never moved or removed
std::vector<std::string> legacyVitaParts(const SetupGame& g, const std::string& old) {
    std::vector<std::string> own;
    if (*g.vitaId && present(old + g.vitaId)) own.push_back(g.vitaId);
    if (*g.trilogyDir && realDir(old + "PCSG00457/"))
        for (const std::string& e : trilogyEntries(g.trilogyDir))
            if (present(old + "PCSG00457/" + e)) own.push_back("PCSG00457/" + e);
    return own;
}
// an earlier build's vita.old/ (`old`) gone where it holds nothing more (its PCSG00457/ first); else told, left as it is
void dropEmptyLegacy(const std::string& old) {
    std::error_code ec;
    std::filesystem::remove(fsPath(old + "PCSG00457"), ec);
    std::filesystem::remove(fsPath(noSlash(old)), ec);
    if (present(old)) SDL_Log("setup: %s holds what isn't this game's - left as it is", old.c_str());
}
// whether an earlier build's vita.old/ (`old`) holds another trilogy game's part (CR1's, CRO's, CR2's folder or programs)
bool legacyOthers(const SetupGame& g, const std::string& old) {
    if (!*g.trilogyDir || !realDir(old + "PCSG00457/")) return false;
    for (const std::string& e : otherTrilogyEntries(g.trilogyDir))
        if (present(old + "PCSG00457/" + e)) return true;
    return false;
}
// the other trilogy games' parts in an earlier build's vita.old/ (`old`) - its whole vita/ aside took them with this game's -
// back in vita/PCSG00457/ (`v`: vita/), under the shared lock the caller holds: each where vita/ lacks it (one vita/ has
// already left in vita.old/); the whole PCSG00457/ back as it was where vita/ has none and this game's are out of it.
// False: one couldn't go back (kept in vita.old/)
bool handBackOthers(const SetupGame& g, const std::string& v, const std::string& old) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string ot = old + "PCSG00457/", vt = v + "PCSG00457/";
    if (!legacyOthers(g, old)) return true;
    if (!realDir(v)) return false; // (vita/ a link or a file, or not made: nowhere to put them - never entered)
    bool mineLeft = false;
    for (const std::string& e : trilogyEntries(g.trilogyDir)) mineLeft = mineLeft || present(ot + e);
    if (!present(vt) && !mineLeft) return fs::rename(fsPath(noSlash(ot)), fsPath(noSlash(vt)), ec), !ec;
    if (!present(vt)) fs::create_directory(fsPath(noSlash(vt)), ec);
    if (!realDir(vt)) return false;
    bool back = true;
    for (const std::string& e : otherTrilogyEntries(g.trilogyDir))
        if (present(ot + e) && !present(vt + e)) {
            fs::rename(fsPath(ot + e), fsPath(vt + e), ec);
            back = back && !ec;
        }
    if (!back) SDL_Log("setup: the other games' parts in %s couldn't all go back to %s - kept", ot.c_str(), vt.c_str());
    return back;
}
} // namespace

bool vitaAside(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    const std::string v = withSlash(folder) + "vita/", old = vitaAsideOf(folder);
    std::error_code ec;
    if (!present(v)) return true;
    std::unique_ptr<FileLock> shared; // (the trilogy's folder shared: another port's setup in it now - nothing moved)
    if (trilogyThere(g, v) && !sharedFree(v, shared, "this game's part of it, not set aside")) return false;
    if (!realDir(v)) return fs::rename(fsPath(noSlash(v)), fsPath(noSlash(old)), ec), !ec; // (a link: aside as one)
    for (const std::string& p : ownVitaParts(g, v)) {
        if (!present(v + p) || (!shared && trilogyPart(p))) continue;
        fs::create_directories(fsPath(old + p).parent_path(), ec);
        fs::rename(fsPath(v + p), fsPath(old + p), ec);
        if (ec) return false;
    }
    return true;
}

void vitaClear(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    const std::string v = withSlash(folder) + "vita/";
    std::error_code ec;
    if (!present(v)) return;
    std::unique_ptr<FileLock> shared; // (the trilogy's folder shared: another port's setup in it now - nothing removed)
    if (trilogyThere(g, v) && !sharedFree(v, shared, "this game's part of it, not cleared")) return;
    if (!realDir(v)) return removeTree(v); // (a link: removed as one)
    for (const std::string& p : ownVitaParts(g, v))
        if (shared || !trilogyPart(p)) removeTree(v + p);
    fs::remove(fsPath(noSlash(v)), ec); // (empty now: gone too - one with anything else in it stays)
}

bool vitaRestore(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    const std::string v = withSlash(folder) + "vita/", old = vitaAsideOf(folder), legacy = vitaLegacyOf(folder);
    std::error_code ec;
    const std::vector<std::string> mine = realDir(legacy) ? legacyVitaParts(g, legacy) : std::vector<std::string>();
    const bool legacyTrilogy = std::any_of(mine.begin(), mine.end(), [](const std::string& p) { return p.compare(0, 10, "PCSG00457/") == 0; });
    const bool others = realDir(legacy) && legacyOthers(g, legacy); // (the other games' parts an earlier build's took with it)
    const bool legacyLink = fs::is_symlink(fs::symlink_status(fsPath(noSlash(legacy)), ec)); // (an earlier build's vita/ aside, a link)
    if (!present(old) && mine.empty() && !others && !legacyLink) return true;
    if (others && !present(v)) SDL_CreateDirectory(v.c_str()); // (their way back - and the lock's file)
    // (the trilogy's folder shared: another port's setup in it now - nothing put back, vita.cr3.old/ kept for the next run.
    // No vita/ - no lock file can be made there -: none of it to wait for)
    std::unique_ptr<FileLock> shared;
    if (*g.trilogyDir && isDir(v) && (trilogyThere(g, v) || present(old + "PCSG00457") || legacyTrilogy || others) &&
        !sharedFree(v, shared, "vita.cr3.old/ kept, not put back"))
        return false;
    if (present(old)) {
        if (!realDir(old) || !realDir(v)) { // (a link aside, or no folder - a link - where it goes back: the folder back as it was)
            // (a link aside, a folder at vita/ now - this game's part cleared from it, what is left another's -: never removed
            // for it, the link kept aside)
            if (!realDir(old) && realDir(v) && vitaHolds(v)) {
                SDL_Log("setup: %s holds what isn't this game's - %s kept, not put back as it", v.c_str(), old.c_str());
                return false;
            }
            removeTree(v);
            fs::rename(fsPath(noSlash(old)), fsPath(noSlash(v)), ec);
            if (ec) return false;
        } else {
            // (the copy aside takes this game's place: one there - a new setup's - out first; every other game's part stays)
            // (each one there that couldn't be removed: nothing merged, vita.cr3.old/ kept whole - merged, its files would go
            // into the one left, those of a name there skipped and lost with it, and those moved in removed with it by the next
            // run's try)
            bool cleared = true;
            if (*g.vitaId && present(old + g.vitaId)) removeTree(v + g.vitaId), cleared = !present(v + g.vitaId);
            if (*g.trilogyDir && present(old + "PCSG00457")) {
                if (realDir(v + "PCSG00457/")) {
                    for (const std::string& e : trilogyEntries(g.trilogyDir))
                        if (present(old + "PCSG00457/" + e)) removeTree(v + "PCSG00457/" + e), cleared = cleared && !present(v + "PCSG00457/" + e);
                } else if (present(v + "PCSG00457")) cleared = false; // (a link or a file there: the copy aside can't go back into it)
            }
            if (!cleared) {
                SDL_Log("setup: this game's part of %s couldn't be removed for %s's - kept", v.c_str(), old.c_str());
                return false;
            }
            if (!mergeBack(fsPath(noSlash(old)), fsPath(noSlash(v)))) { // (what couldn't go back kept aside: put back by the next run)
                SDL_Log("setup: %s couldn't all be put back in %s - kept", old.c_str(), v.c_str());
                return false;
            }
            removeTree(old);
        }
    }
    if (legacyLink) { // (an earlier build's vita/ aside as a link: back as one where vita/ isn't - never over a vita/ there now, kept then)
        if (realDir(v) && !vitaHolds(v)) removeTree(v);
        if (!present(v)) fs::rename(fsPath(noSlash(legacy)), fsPath(noSlash(v)), ec);
        if (present(legacy)) {
            SDL_Log("setup: %s couldn't be put back as %s - kept", legacy.c_str(), v.c_str());
            return false;
        }
    }
    if (mine.empty() && !others) return true;
    // (an earlier build's whole vita/ aside, untagged: this game's entries in it back, each taking the place of this game's
    // there - nothing moved where one of them can't be removed, or where vita/ or its PCSG00457 is a link or a file, never
    // entered -; the other games' parts back where vita/ lacks them; the rest left in it, gone once that empties it)
    bool cleared = present(v) ? realDir(v) : true;
    if (legacyTrilogy && present(v + "PCSG00457") && !realDir(v + "PCSG00457")) cleared = false;
    for (const std::string& p : mine)
        if (cleared && present(v + p)) removeTree(v + p), cleared = !present(v + p);
    if (!cleared) {
        SDL_Log("setup: this game's part of %s couldn't be removed for %s's - kept", v.c_str(), legacy.c_str());
        return false;
    }
    bool all = true;
    for (const std::string& p : mine) {
        fs::create_directories(fsPath(v + p).parent_path(), ec);
        fs::rename(fsPath(legacy + p), fsPath(v + p), ec);
        all = all && !ec;
    }
    if (!all) SDL_Log("setup: this game's copy in %s couldn't all be put back in %s - kept", legacy.c_str(), v.c_str());
    all = handBackOthers(g, v, legacy) && all;
    dropEmptyLegacy(legacy);
    return all;
}

bool vitaDropOld(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    const std::string old = vitaAsideOf(folder), legacy = vitaLegacyOf(folder);
    std::error_code e;
    if (present(old)) fs::remove_all(fsPath(noSlash(old)), e); // (this game's part alone: vitaAside's, or vita/ as a link)
    bool gone = !present(old);
    if (fs::is_symlink(fs::symlink_status(fsPath(noSlash(legacy)), e))) // (an earlier build's vita/ aside as a link: the link alone)
        fs::remove(fsPath(noSlash(legacy)), e), gone = gone && !present(legacy);
    if (realDir(legacy)) { // (an earlier build's whole vita/: this game's entries in it gone, the other games' parts back, the rest left there)
        // (their parts go back into the shared folder: another port's setup in it now - nothing of vita.old/ touched, kept
        // for the next run. vita/ made first, for the lock's file)
        const std::string v = withSlash(folder) + "vita/";
        const bool others = legacyOthers(g, legacy);
        std::unique_ptr<FileLock> shared;
        if (others && !present(v)) SDL_CreateDirectory(v.c_str());
        if (others && !sharedFree(v, shared, "vita.old/ kept, its other games' parts not put back")) return false;
        for (const std::string& p : legacyVitaParts(g, legacy)) removeTree(legacy + p), gone = gone && !present(legacy + p);
        gone = handBackOthers(g, v, legacy) && gone;
        dropEmptyLegacy(legacy);
    }
    return gone;
}

namespace {
constexpr const char* kPhoneKinds[] = {"ios", "android"};
// `names` in `from` moved into `to` (made where it isn't), each taking the place of this game's of its name there (ownIn's of
// `kind`) - removed first -, their names added to `moved`. Nothing moved where one there can't be removed, or is another's
// (another port's, a name not this game's): false, then, or where a move fails (what is left stays in `from`)
bool moveOwn(const SetupGame& g, const char* kind, const std::vector<std::string>& names, const std::string& from, const std::string& to,
             std::vector<std::string>& moved) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (names.empty()) return true;
    if (!present(to)) fs::create_directories(fsPath(noSlash(to)), ec);
    if (!isDir(to)) return false;
    const std::vector<std::string> mine = ownIn(g, kind, to);
    bool cleared = true;
    for (const std::string& n : names)
        if (present(to + n)) {
            if (std::find(mine.begin(), mine.end(), n) == mine.end()) {
                SDL_Log("setup: %s%s isn't this game's - not replaced by %s%s", to.c_str(), n.c_str(), from.c_str(), n.c_str());
                cleared = false;
            } else removeTree(to + n), cleared = cleared && !present(to + n);
        }
    if (!cleared) return false;
    bool all = true;
    for (const std::string& n : names) {
        fs::rename(fsPath(from + n), fsPath(to + n), ec);
        if (ec) all = false;
        else moved.push_back(n);
    }
    return all;
}
// the folder `dir` gone where nothing is left in it but its list (naming nothing there, then); one with anything else stays
void removeIfEmpty(const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    bool others = false;
    for (const fs::directory_entry& e : fs::directory_iterator(fsPath(noSlash(dir)), ec))
        others = others || e.path().filename().u8string() != ownName("placed");
    if (ec || others) return;
    SDL_RemovePath(placedRecord(dir).c_str());
    fs::remove(fsPath(noSlash(dir)), ec);
}
} // namespace

bool phoneAside(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const char* kind : kPhoneKinds) {
        const std::string k = withSlash(folder) + kind, aside = oldOf(k); // (<kind>.cr3.old)
        if (!present(k)) continue;
        if (!realDir(k)) { // (a link: aside as one, as vita/'s is - never entered)
            if (present(aside)) return false;
            fs::rename(fsPath(k), fsPath(aside), ec);
            if (ec) return false;
            continue;
        }
        const std::vector<std::string> own = ownIn(g, kind, k + "/");
        if (!own.empty() && !present(aside)) fs::create_directories(fsPath(aside), ec);
        for (const std::string& n : own) {
            if (present(aside + "/" + n)) return false; // (never over one aside already)
            fs::rename(fsPath(k + "/" + n), fsPath(aside + "/" + n), ec);
            if (ec) return false;
        }
        // (the list kept, without them: what a new setup puts there is told from the rest by it - an earlier build's folder
        // without one gets one, so a name no other port claims there now isn't taken for this game's)
        notePlaced(g, kind, k + "/");
    }
    return true;
}

void phoneClear(const SetupGame& g, const std::string& folder) {
    for (const char* kind : kPhoneKinds) {
        const std::string k = withSlash(folder) + kind + "/";
        if (!isDir(k)) continue;
        for (const std::string& n : ownIn(g, kind, k)) removeTree(k + n);
        if (!realDir(k)) continue;
        notePlaced(g, kind, k);
        removeIfEmpty(k); // (empty now: gone too, its list with it)
    }
}

bool phoneRestore(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    std::error_code ec;
    bool all = true;
    for (const char* kind : kPhoneKinds) {
        const std::string k = withSlash(folder) + kind, aside = oldOf(k), legacy = k + ".old";
        std::vector<std::string> moved; // (put back: listed with the rest of this game's copy there)
        if (present(aside) && !realDir(aside)) { // (a link set aside: back as one, once this game's copy - a new setup's - is out of its place)
            if (isDir(k)) {
                for (const std::string& n : ownIn(g, kind, k + "/")) removeTree(k + "/" + n);
                if (realDir(k)) removeIfEmpty(k + "/");
            }
            if (!present(k)) fs::rename(fsPath(aside), fsPath(k), ec);
            if (present(aside)) all = false, SDL_Log("setup: %s couldn't be put back as %s - kept", aside.c_str(), k.c_str());
        } else if (present(aside)) {
            std::vector<std::string> names; // (all of it this game's: phoneAside's)
            for (const fs::directory_entry& e : fs::directory_iterator(fsPath(aside), ec)) names.push_back(e.path().filename().u8string());
            if (ec || !moveOwn(g, kind, names, aside + "/", k + "/", moved) || (fs::remove(fsPath(aside), ec), present(aside)))
                all = false, SDL_Log("setup: %s couldn't all be put back in %s - kept", aside.c_str(), k.c_str());
        }
        // (an earlier build's whole <kind>.old - untagged -: this game's copy in it back - by its list there, else the names no
        // other port claims -, the rest left there for the one it is; gone once that empties it)
        if (realDir(legacy)) {
            if (!moveOwn(g, kind, ownIn(g, kind, legacy + "/"), legacy + "/", k + "/", moved))
                all = false, SDL_Log("setup: this game's copy in %s couldn't all be put back in %s - kept", legacy.c_str(), k.c_str());
            else SDL_RemovePath(placedRecord(legacy).c_str()); // (its list - a later build's whole folder's -: what is left isn't this game's)
            fs::remove(fsPath(legacy), ec);
            if (present(legacy)) SDL_Log("setup: %s holds what isn't this game's - left as it is", legacy.c_str());
        }
        if (!moved.empty()) notePlaced(g, kind, k + "/", moved);
    }
    return all;
}

bool phoneDropOld(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    std::error_code ec;
    bool gone = true;
    for (const char* kind : kPhoneKinds) {
        const std::string k = withSlash(folder) + kind, aside = oldOf(k), legacy = k + ".old";
        removeTree(aside);
        gone = gone && !present(aside);
        if (realDir(legacy)) { // (an earlier build's: this game's copy in it alone - by its list there, else the names no other port claims -, the rest left there)
            bool all = true;
            for (const std::string& n : ownIn(g, kind, legacy + "/")) removeTree(legacy + "/" + n), all = all && !present(legacy + "/" + n);
            if (all) SDL_RemovePath(placedRecord(legacy).c_str()); // (its list - a later build's whole folder's -: what is left isn't this game's)
            gone = gone && all;
            fs::remove(fsPath(legacy), ec);
        }
    }
    return gone;
}

FileLock::FileLock(const std::string& path, bool temporary) {
#ifdef _WIN32
    held = _wsopen_s(&fd, fsPath(path).wstring().c_str(), _O_CREAT | _O_RDWR | (temporary ? _O_TEMPORARY : 0), _SH_DENYRW,
                     _S_IREAD | _S_IWRITE) == 0 && fd >= 0;
    busy = !held && _doserrno == 32; // (ERROR_SHARING_VIOLATION: another run has it open)
#else
    (void)temporary;
    fd = ::open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    held = fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0;
    busy = fd >= 0 && !held && errno == EWOULDBLOCK;
#endif
}
FileLock::~FileLock() {
#ifdef _WIN32
    if (fd >= 0) _close(fd);
#else
    if (fd >= 0) ::close(fd);
#endif
}

bool vitaUncarry(const SetupGame& g, const std::string& folder, bool sharedLockHeld) {
    if (!*g.trilogyDir) return true;
    const std::string v = withSlash(folder) + "vita/", part = v + "PCSG00457.part/", done = v + "PCSG00457/";
    const std::string old = noSlash(done) + ".old";
    if (!present(old) && !present(part) && !present(carriedList(done))) return true; // (nothing a run left: no lock file made)
    // (the trilogy's folder is shared: another port's setup or recovery in it now - its .part, its promote's .old, its
    // list no leftovers - kept)
    // (`sharedLockHeld`: this run's caller holds it - a second take here, on a file of its own, would find it busy)
    std::unique_ptr<FileLock> shared;
    if (!sharedLockHeld && !(shared = std::make_unique<FileLock>(v + "PCSG00457.lock"))->held)
        return SDL_Log("setup: %sPCSG00457.lock can't be taken - %s left as it is", v.c_str(), part.c_str()), false;
    // (a lone PCSG00457.old - a run cut short between its promote's two renames, the other games' parts in it: back in
    // its place first, as installVita's start puts it, or --prepare's copy aside would be put back beside it and the next
    // promote would drop that .old with them)
    if (realDir(old) && !present(done) && !SDL_RenamePath(old.c_str(), noSlash(done).c_str())) return false;
    if (!present(part)) return SDL_RemovePath(carriedList(done).c_str()), true; // (a list left with no .part: stale)
    return !realDir(part) || putCarriedBack(part, done, g.trilogyDir, true);
}

namespace {
// whether `name` in the game folder's `kind`/ (ios, android, vita, translation) is this port's staged (`role` "part")
// or set-aside ("old") copy: <name>.cr3.<role>; an earlier build's untagged <name>.<role> where <name> is this game's
// alone - its iOS app's (iosApp), a file of its Android package's, its Vita id - and no other port's could be (a
// language's translation/en.part, the trilogy's PCSG00457.part: left). Its <name> in `base`
bool ownLeftover(const SetupGame& g, const char* kind, const std::string& name, const char* role, std::string& base) {
    const std::string tagged = ownName(role), plain = std::string(".") + role;
    if (endsWith(name, tagged.c_str()) && name.size() > tagged.size()) return base = name.substr(0, name.size() - tagged.size()), true;
    if (!endsWith(name, plain.c_str()) || name.size() <= plain.size()) return false;
    base = name.substr(0, name.size() - plain.size());
    const std::string k = kind;
    if (k == "ios" || k == "android") return ownCopy(g, kind, base);
    return (k == "vita" || k == "translation") && *g.vitaId && base == g.vitaId;
}
} // namespace

bool sweepLeftovers(const SetupGame& g, const std::string& folder) {
    namespace fs = std::filesystem;
    const std::string r = withSlash(folder);
    std::error_code ec;
    // what the sweep does with an entry of `kind`/: 1 removed, 2 put back as `base` (else removed), 0 left - anything not
    // this port's (another port's <name>.<tag>.part, an untagged .part, .old, .unpack, .addon.part that could be another's)
    const auto what = [&](const char* kind, const std::string& name, std::string& base) {
        if (name == ownName("unpack") || name == ownName("addon.part") || ownLeftover(g, kind, name, "part", base)) return 1;
        return ownLeftover(g, kind, name, "old", base) ? 2 : 0;
    };
    // (the trilogy's shared vita/PCSG00457/: vita/'s part of the sweep under the four ports' lock, taken only where it has
    // something there to sweep - another port's setup there now, between its renames, has a PCSG00457.part, a
    // PCSG00457.old and a list that are no leftovers: vita/ left to it, the rest swept. vitaUncarry told it is held - a
    // second take, on a file of its own, would find it busy -; let go when this returns, before the setup, whose
    // installVita takes it)
    // (what is decided from the look before the lock - nothing there to sweep - holds only for that look: vita/ is then left
    // whole, as another port's setup starting meanwhile makes its staging there under the lock it now holds - its
    // PCSG00457.part already holding the other games' parts, carried, that a sweep would delete)
    std::unique_ptr<FileLock> shared;
    bool vitaFree = true, staged = false;
    if (*g.trilogyDir) {
        for (const fs::directory_entry& e : fs::directory_iterator(fsPath(r + "vita"), ec)) {
            const std::string n = e.path().filename().u8string();
            std::string base;
            staged = staged || n == "PCSG00457.part" || n == "PCSG00457.old" || n == "PCSG00457.carried" || what("vita", n, base) != 0;
        }
        if (staged) shared = std::make_unique<FileLock>(r + "vita/PCSG00457.lock"), vitaFree = !shared->busy;
    }
    const bool uncarried = !vitaFree || (*g.trilogyDir && !staged) || vitaUncarry(g, r, shared && shared->held);
    for (const char* kind : {"ios", "android", "vita", "translation"}) {
        const bool vita = std::strcmp(kind, "vita") == 0;
        if (vita && (!vitaFree || (*g.trilogyDir && !staged))) continue;
        std::vector<fs::path> gone;
        std::vector<std::pair<fs::path, std::string>> olds; // (each with the name it is put back as)
        for (const fs::directory_entry& e : fs::directory_iterator(fsPath(r + kind), ec)) {
            const std::string name = e.path().filename().u8string();
            std::string base;
            if (vita && name == "PCSG00457.part") { // (the shared protocol's, untagged: its carried parts back first - under the lock)
                if (uncarried && shared && shared->held) gone.push_back(e.path());
            } else if (const int w = what(kind, name, base); w == 1) gone.push_back(e.path());
            else if (w == 2) olds.emplace_back(e.path(), base);
        }
        for (const fs::path& p : gone) fs::remove_all(p, ec);
        for (const auto& [old, name] : olds) {
            const fs::path back = old.parent_path() / fsPath(name);
            if (!fs::exists(fs::symlink_status(back, ec))) fs::rename(old, back, ec);
            else fs::remove_all(old, ec);
        }
    }
    fs::remove_all(fsPath(r + ownName("picked")), ec); // (an earlier build's untagged .picked/: any port's - left)
    if (!vitaFree) SDL_Log("setup: %svita/PCSG00457.lock held by another port's setup now - vita/ not swept", r.c_str());
    return uncarried;
}

bool runSetup(const SetupGame& g, const std::string& folder, const std::string& fallback, SetupResult& out) {
    std::vector<std::string> roots{withSlash(folder)};
    if (!fallback.empty() && withSlash(fallback) != roots[0]) roots.push_back(withSlash(fallback));
    staging() = roots[0] + ownName("picked") + "/"; // (the picks handed over as URIs, copied in: gone when this ends)
    struct Tidy {
        ~Tidy() {
            if (isDir(staging())) removeTree(staging());
        }
    } tidy;
    for (;;) {
        std::string text = trf("{0} plays your own copy of {1}. Choose where it is - any one of them; the files it needs are copied into its folder:",
                               {g.port, g.title}) +
                           "\n\n";
        const bool obb = endsWith(g.obbHint, ".obb"); // (CR3: no OBB - its .apks, or the APK and its asset packs)
        const std::string androidLine = "  " + (obb ? trf("Android - the APK and its {0} (both at once)", {tr(g.obbHint)})
                                                    : std::string(tr("Android - the .apks (or the APK and its asset packs, all at once)"))) + "\n";
        if (phone())
            text += "  " + std::string(tr("iOS - the .ipa (an unpacked .app: copy it into ios/ over USB)")) + "\n" + androidLine + "  " +
                    tr("Vita - a NoNpDrm dump: packed (.zip, .rar, .vpk), or its folder copied in over USB") + "\n\n" +
                    tr("What is copied into its folder over USB is found with Look again.") + "\n\n";
        else if (ios())
            text += "  " + std::string(tr("iOS - the .ipa (or its unpacked .app)")) + "\n" + androidLine + "  " +
                    tr("Vita - a NoNpDrm dump: its folder, or packed (.zip, .rar, .7z, .vpk); or Vita3K's ux0") + "\n\n" +
                    tr("What is copied into its folder in the Files app (On My iPhone > Chaos Rings III) is found with Look again.") + "\n\n";
        else
            text += "  " + std::string(tr("iOS - the .ipa (or a file in its unpacked .app)")) + "\n" + androidLine + "  " +
                    trf("Vita - Vita3K's folder with the game installed (or the game's {0} folder)", {g.vitaId}) + "\n\n";
        text += trf("Its folder: {0}", {roots[0]});
        const bool any = !out.ios.empty() || !out.android.empty() || !out.vita.empty();
        if (any) {
            text += "\n\n" + std::string(tr("In place:"));
            if (!out.ios.empty()) text += "\n  " + trf("iOS: {0}", {out.ios});
            if (!out.android.empty()) text += "\n  " + trf("Android: {0}", {out.android});
            if (!out.vita.empty()) text += "\n  " + trf("Vita: {0}", {out.vita});
            if (!out.patch.empty()) text += "\n  " + trf("Its fan translation: {0}", {out.patch});
            if (!g.oneRelease) text += "\n\n" + std::string(tr("More of them add to it (the Vita's voices and music, Android's art); or Start."));
        }
        std::vector<std::pair<int, const char*>> buttons = {
            {1, tr("iOS (.ipa)...")}, {2, obb ? tr("Android (APK + OBB)...") : tr("Android (.apks)...")}, {3, phone() ? tr("Vita...") : tr("Vita / Vita3K...")}};
        if (any) buttons.push_back({4, tr("Start")});
        else if (phone() || ios()) buttons.push_back({5, tr("Look again")}); // (copied in over USB - the Files app - meanwhile: found as on any start)
        buttons.push_back({0, tr("Quit")});
        const int choice = ask(g, text, buttons, SDL_MESSAGEBOX_INFORMATION);
        if (choice <= 0) return false;
        if (choice == 4 || choice == 5) return true;
        if (choice == 1) { // (the .ipa unpacked into ios/; an unpacked .app copied there)
            const SDL_DialogFileFilter kIpa[] = {{tr("iOS app (.ipa)"), "ipa"}, {tr("Any file (one in an unpacked .app)"), "*"}};
            const std::vector<std::string> picked = pickFiles(g, kIpa, 2, false);
            if (picked.empty()) continue;
            const std::string& f = picked.front();
            if (phone() && !endsWith(f, ".ipa")) {
                tell(g, trf("That isn't an .ipa. Choose the .ipa - or copy the unpacked .app into {0} over USB, then Look again.", {roots[0] + "ios/"}));
                continue;
            }
            if (ios() && !endsWith(f, ".ipa") && !endsWith(f, ".zip") && !isDir(f)) { // (a file in an .app: that file alone can be read)
                tell(g, tr("That isn't an .ipa. Choose the .ipa or the unpacked .app itself - or copy the .app into ios/ in the Files app, then Look again."));
                continue;
            }
            std::string app, why;
            bool ok, notGame = false;
            if (endsWith(f, ".ipa") || endsWith(f, ".zip")) {
                Progress bar(g.title, trf("Unpacking {0} ...", {baseName(f)}));
                ok = inGameFolder(roots, [&](const std::string& r) {
                    SDL_CreateDirectory((r + "ios").c_str());
                    // (checked before it replaces an app there: not the game's, the one there kept)
                    if (unpackIpa(f, r + "ios/", app, &why, [&](double v) { bar.show(v); }, g.iosOk)) return 1;
                    if (lastFailed() == Failed::NotInIt) return notGame = true, -1;
                    return isDir(r + "ios") && lastFailed() != Failed::CantBe && lastFailed() != Failed::CantBeWritten ? -1 : 0; // (a broken .ipa: the same anywhere)
                });
            } else {
                std::string dir = isDir(f) ? withSlash(f) : parentOf(f); // (the .app itself - iOS's picker opens it as one -, or a file in it)
                while (!dir.empty() && !endsWith(dir.substr(0, dir.size() - 1), ".app")) dir = parentOf(dir);
                if (dir.empty()) dir = isDir(f) ? withSlash(f) : parentOf(f);
                if (!g.iosOk(dir)) {
                    tell(g, trf("No {0} data in {1}", {g.title, dir}));
                    continue;
                }
                Progress bar(g.title, trf("Copying {0} ...", {baseName(dir)}));
                Copier copy{[&](double v) { bar.show(v); }, treeBytes(dir)};
                ok = inGameFolder(roots, [&](const std::string& r) {
                    SDL_CreateDirectory((r + "ios").c_str());
                    const std::string done = r + "ios/" + baseName(dir) + "/", part = partOf(done);
                    copy.done = 0;
                    if (!copy.tree(dir, part)) return removeTree(part), 0;
                    if (!promote(part, done)) return removeTree(part), 0; // (the one there before kept until this is in its place)
                    app = done;
                    return 1;
                });
                why = tr("can't be written");
            }
            if (!ok) {
                tell(g, notGame ? trf("{0} isn't {1}'s iOS release.", {baseName(f), g.title}) : trf("{0}: {1}", {baseName(f), why}));
                continue;
            }
            if (!g.iosOk(app)) {
                removeTree(app);
                tell(g, trf("{0} isn't {1}'s iOS release.", {baseName(f), g.title}));
                continue;
            }
            notePlaced(g, "ios", parentOf(app), {baseName(app)}); // (ios/.cr3.placed: its name - a copied .app's can be any - listed)
            out.ios = app;
        } else if (choice == 2) { // (the APK and the OBB - or the .apks - copied into android/)
            const SDL_DialogFileFilter kAndroid[] = {{tr("Android (.apk, .obb, .apks)"), "apk;obb;apks;xapk"}, {tr("Any file"), "*"}};
            const std::vector<std::string> picked = pickFiles(g, kAndroid, 2, true);
            if (picked.empty()) continue;
            const std::vector<std::string> files = androidFiles(g, picked);
            if (files.empty()) {
                tell(g, trf("Choose {0}'s Android release: the APK and its {1}, both at once.", {g.title, tr(g.obbHint)}));
                continue;
            }
            uint64_t total = 0;
            for (const std::string& f : files) total += fileBytes(f);
            Progress bar(g.title, tr("Copying the Android release ..."));
            Copier copy{[&](double v) { bar.show(v); }, total};
            std::string dest;
            bool notGame = false;
            const bool ok = inGameFolder(roots, [&](const std::string& r) {
                const std::string a = r + "android/";
                if (!isDir(a) && !SDL_CreateDirectory(a.c_str())) return 0;
                copy.done = 0;
                // (what this put in android/, and the pick copied in each was moved from - "" a copy: a pick goes back
                // to .cr3.picked/ where it fails, for the profile folder's try)
                std::vector<std::pair<std::string, std::string>> made;
                std::vector<std::string> kept; // (a file there before by a pick's name: aside as <name>.cr3.old till the picks read, then gone)
                // (android/.cr3.placed: the picks' names listed before they go in - a run cut short leaves them told as this
                // game's, for --prepare's copy aside -, the list before written back where they're taken out again)
                bool listedBefore = false;
                const std::string listBefore = readPlaced(a, listedBefore);
                std::vector<std::string> placing;
                for (const std::string& f : files) placing.push_back(baseName(f));
                // (a list that can't be written - its place a folder, no room -: nothing put in, as android/ can't be written. In a
                // link none is kept - never entered -: the link is set aside whole)
                if (!notePlaced(g, "android", a, placing) && realDir(a)) return 0;
                const auto undo = [&] {
                    for (const auto& [m, from] : made)
                        if (from.empty() || !SDL_RenamePath(m.c_str(), from.c_str())) SDL_RemovePath(m.c_str());
                    for (const std::string& k : kept) SDL_RenamePath(oldOf(k).c_str(), k.c_str());
                    if (!listedBefore) SDL_RemovePath(placedRecord(a).c_str());
                    else if (std::string why; !crstorage::replaceFile(placedRecord(a), listBefore, &why))
                        SDL_Log("setup: %s not written: %s", placedRecord(a).c_str(), why.c_str());
                };
                for (const std::string& f : files) {
                    const std::string to = a + baseName(f);
                    // (a pick copied in: moved - copied where it can't be, another disk's profile folder)
                    const std::string part = partOf(to), old = oldOf(to);
                    const bool moved = staged(f) && SDL_RenamePath(f.c_str(), part.c_str());
                    const bool placed = moved || copy.file(f, part);
                    const bool aside = placed && exists(to) && (SDL_RemovePath(old.c_str()), SDL_RenamePath(to.c_str(), old.c_str()));
                    if (aside) kept.push_back(to);
                    if (!placed || exists(to) || !SDL_RenamePath(part.c_str(), to.c_str())) {
                        if (!moved || !SDL_RenamePath(part.c_str(), f.c_str())) SDL_RemovePath(part.c_str());
                        undo();
                        return 0;
                    }
                    made.push_back({to, moved ? f : std::string()});
                }
                // (no APK chosen nor one by its package's name: each APK beside the picks tried in turn -
                // CR1's is named 05818-chaos-rings-1.1.1.apk -, the one that makes it whole kept)
                if (!g.androidOk(a) && std::none_of(files.begin(), files.end(), [](const std::string& f) { return endsWith(f, ".apk") || endsWith(f, ".apks") || endsWith(f, ".xapk"); }))
                    for (const std::string& d : {parentOf(files.front())}) {
                        int count = 0;
                        char** names = SDL_GlobDirectory(d.c_str(), "*.apk", SDL_GLOB_CASEINSENSITIVE, &count);
                        for (int k = 0; names && k < count && !g.androidOk(a); ++k) {
                            const std::string from = d + names[k], to = a + names[k];
                            // (an APK, not a game's data; never over one there - the one before, or a pick -: copied over, it'd be lost)
                            if (exists(to) || fileBytes(from) > (uint64_t(256) << 20) || !copy.file(from, to)) continue;
                            if (g.androidOk(a)) made.push_back({to, std::string()});
                            else SDL_RemovePath(to.c_str());
                        }
                        SDL_free(names);
                    }
                if (!g.androidOk(a)) { // (not the game's: taken out again)
                    undo();
                    notGame = true;
                    return -1;
                }
                std::vector<std::string> names; // (the list: these with what was this game's there before)
                for (const auto& m : made) names.push_back(baseName(m.first));
                if (!notePlaced(g, "android", a, names) && realDir(a)) { // (not written: taken out again, the ones before kept)
                    undo();
                    return 0;
                }
                for (const std::string& k : kept) SDL_RemovePath(oldOf(k).c_str());
                dest = a;
                return 1;
            });
            if (!ok) {
                std::string names;
                for (const std::string& f : files) names += "\n  " + baseName(f);
                tell(g, notGame ? trf("Not {0}'s Android release (or not all of it):", {g.title}) + names + "\n\n" +
                                      trf("Choose the APK and its {0}, both at once.", {tr(g.obbHint)})
                                : trf("The Android release can't be copied into {0} (nor the profile folder's).", {roots[0] + "android/"}));
                continue;
            }
            out.android = dest;
        } else if (choice == 3) { // (the Vita release copied - a NoNpDrm dump's decrypted - into vita/<id>/)
            int how = 1;
            if (phone())
                how = ask(g,
                          std::string(tr("Where is the Vita release?")) + "\n\n  " +
                              trf("A folder - copied into {0} over USB: a NoNpDrm dump's as it was dumped (its app/, and addcont/ for the "
                                  "Prequel Trilogy), Vita3K's ux0, or the game's own folder",
                                  {roots[0] + "vita/"}) +
                              "\n  " + tr("An archive - a NoNpDrm dump packed as .zip, .rar or .vpk (a .7z: unpack it on a PC)"),
                          kArchives ? std::vector<std::pair<int, const char*>>{{1, tr("Copied in...")}, {2, tr("An archive...")}, {0, tr("Back")}}
                                    : std::vector<std::pair<int, const char*>>{{1, tr("Copied in...")}, {0, tr("Back")}},
                          SDL_MESSAGEBOX_INFORMATION);
            else if (kArchives)
                how = ask(g,
                          std::string(tr("Where is the Vita release?")) + "\n\n  " + tr("A folder - Vita3K's (or its ux0), the game's own, or a NoNpDrm dump's") +
                              "\n  " + tr("An archive - a NoNpDrm dump packed as .rar, .7z, .zip or .vpk"),
                          {{1, tr("A folder...")}, {2, tr("An archive...")}, {0, tr("Back")}}, SDL_MESSAGEBOX_INFORMATION);
            if (how <= 0) continue;
            std::string picked, unpacked; // (an archive's: unpacked into vita/.cr3.unpack/, gone after)
            if (how == 2) {
                const SDL_DialogFileFilter kDump[] = {{tr("A Vita dump (.rar, .7z, .zip, .vpk)"), "rar;7z;zip;vpk"}, {tr("Any file"), "*"}};
                const std::vector<std::string> files = pickFiles(g, kDump, 2, false);
                if (files.empty()) continue;
                const std::function<bool(const std::string&)> want = vitaParts(g); // (this game's parts alone)
                Progress bar(g.title, trf("Unpacking {0} ...", {baseName(files.front())}));
                std::string why;
                lastFailed() = Failed::Other; // (as `why`: nothing failed yet - a file that can't be closed fails without saying so)
                const bool ok = inGameFolder(roots, [&](const std::string& r) {
                    const std::string v = r + "vita/", u = v + ownName("unpack") + "/";
                    if (!isDir(v) && !SDL_CreateDirectory(v.c_str())) return 0;
                    if (isDir(u)) removeTree(u);
                    if (!SDL_CreateDirectory(u.c_str())) return 0;
                    if (unpackArchive(files.front(), u, want, &why, [&](double x) { bar.show(x); })) return unpacked = u, 1;
                    removeTree(u);
                    return lastFailed() == Failed::CantBeWritten ? 0 : -1;
                });
                if (!ok) {
                    tell(g, trf("{0}: {1}", {baseName(files.front()), why}));
                    continue;
                }
                picked = unpacked;
            } else if (phone()) { // (no folder dialog: the folder it was copied into)
                const std::string v = roots[0] + "vita/";
                SDL_CreateDirectory(v.c_str());
                if (ask(g,
                        trf("Copy the Vita release's folder into\n  {0}\nover USB from a PC - a NoNpDrm dump's as it was dumped (its app/, and addcont/ "
                            "for the Prequel Trilogy), Vita3K's ux0, or the game's own folder -, then Continue.",
                            {v}),
                        {{1, tr("Continue")}, {0, tr("Back")}}, SDL_MESSAGEBOX_INFORMATION) != 1)
                    continue;
                picked = v;
            } else {
                picked = pickFolder();
                if (picked.empty()) continue;
            }
            VitaInstall in;
            if (!findVitaInstall(picked, g, in)) {
                if (!unpacked.empty()) removeTree(unpacked);
                if (in.trilogy) // (the Prequel Trilogy, this game's data - its add-on - not with it)
                    tell(g, trf("The Prequel Trilogy keeps {0}'s data in its add-on (addcont/PCSG00457/{1}), and it isn't beside {2} - install the add-on in "
                                "Vita3K too, or choose a dump with it.",
                                {g.title, g.trilogyAddon, in.root}));
                else if (unpacked.empty())
                    tell(g, trf("No {0} ({1}) in {2} - choose Vita3K's folder, its ux0, the game's own folder or a NoNpDrm dump of it.", {g.title, g.vitaId, picked}));
                else tell(g, trf("No {0} ({1}) in the archive - choose Vita3K's folder, its ux0, the game's own folder or a NoNpDrm dump of it.", {g.title, g.vitaId}));
                continue;
            }
            // the install, into vita/<id>/: a dump's decrypted, else copied - the trilogy's own files
            // and this game's folder, not the other games' -, then the trilogy's add-on (this game's
            // data) merged into this game's folder
            const std::string tri = g.trilogyDir;
            std::string dest, why;
            bool notGame = false;
            // (copied in decrypted, already where the install would put it: read where it is)
            const std::string placed = roots[0] + "vita/" + (in.trilogy ? std::string("PCSG00457") : std::string(g.vitaId)) + "/",
                              placedGame = in.trilogy ? placed + tri + "/" : placed;
            const bool inPlace = withSlash(in.root) == placed && !encryptedVita(in.root) && in.addon.empty() && g.vitaOk(placedGame);
            const bool ok = inPlace ? (dest = placedGame, true)
                                    : inGameFolder(roots, [&](const std::string& r) { return installVita(g, in, r, dest, why, notGame); });
            if (!ok) {
                if (!unpacked.empty()) removeTree(unpacked);
                if (notGame && !why.empty()) tell(g, trf("The Vita release in {0}: {1}", {in.root, why}));
                else if (notGame && in.trilogy && in.addon.empty())
                    tell(g, trf("The Prequel Trilogy keeps {0}'s data in its add-on (addcont/PCSG00457/{1}), and it isn't beside {2} - install it in Vita3K "
                                "too, or choose the dump with it.",
                                {g.title, g.trilogyAddon, in.root}));
                else if (notGame) tell(g, trf("{0} isn't {1}'s Vita release as the port reads it.", {in.root, g.title}));
                else if (why == trilogyBusy()) tell(g, why); // (another port's setup in the trilogy's folder now)
                else tell(g, trf("The Vita release in {0} can't be copied into {1} (nor the profile folder's).", {in.root, roots[0] + "vita/"}));
                continue;
            }
            out.vita = dest;
            const std::string game = in.trilogy ? in.root + tri + "/" : in.root; // (where its fan translation is looked for)
            if (g.patchOk && (!g.untranslated || g.untranslated(dest))) { // (the fan translation, over an untranslated copy: Vita3K's ux0/rePatch/<id> by itself, else asked for - into translation/<id>/)
                out.patch.clear();
                std::string from;
                const std::string t0 = roots[0] + "translation/";
                const std::string up2 = parentOf(parentOf(game)), up3 = parentOf(up2); // (<ux0>/app/<id>/ - or the trilogy's <id>/CR3/: one more)
                for (const std::string& t : {up2 + "rePatch/" + g.vitaId + "/", up3 + "rePatch/" + g.vitaId + "/"})
                    if (from.empty() && isDir(t) && g.patchOk(t)) from = t;
                while (from.empty() && out.patch.empty()) {
                    std::vector<std::pair<int, const char*>> b = {{1, phone() ? tr("Copied in...") : tr("Choose its folder...")}};
                    if (kArchives) b.push_back({2, tr("Its archive...")});
                    b.push_back({0, tr("Without it")});
                    const int a = ask(g,
                                      trf("This Vita release is in Japanese. A fan translation puts its text over it - gbatemp's English one or "
                                          "Joseas's Spanish one: its rePatch folder ({0}), or the .rar / .zip it comes in. Is one here too?",
                                          {g.vitaId}),
                                      b, SDL_MESSAGEBOX_INFORMATION);
                    if (a == 2) { // (its archive: unpacked, its <id>/ kept as translation/<id>/)
                        const SDL_DialogFileFilter kPatch[] = {{tr("The fan translation (.rar, .zip, .7z)"), "rar;zip;7z"}, {tr("Any file"), "*"}};
                        const std::vector<std::string> files = pickFiles(g, kPatch, 2, false);
                        if (files.empty()) continue;
                        std::string got, why2;
                        {
                            Progress pbar(g.title, tr("Unpacking the fan translation ..."));
                            inGameFolder(roots, [&](const std::string& r) { // (where the Vita release went: the profile folder's if the game folder can't be written)
                                lastFailed() = Failed::Other;
                                got = unpackPatch(g, files.front(), r + "translation/", &why2, [&](double v) { pbar.show(v); });
                                return !got.empty() ? 1 : lastFailed() == Failed::CantBeWritten ? 0 : -1; // (a broken archive: the same anywhere)
                            });
                        }
                        if (got.empty()) tell(g, trf("{0}: {1}", {baseName(files.front()), why2}));
                        else out.patch = got;
                        continue;
                    }
                    if (a != 1) break;
                    std::string chosen;
                    if (phone()) {
                        SDL_CreateDirectory(t0.c_str());
                        if (ask(g, trf("Copy the fan translation's rePatch folder (or the {0} in it) into\n  {1}\nover USB from a PC, then Continue.", {g.vitaId, t0}),
                                {{1, tr("Continue")}, {0, tr("Back")}}, SDL_MESSAGEBOX_INFORMATION) != 1)
                            continue;
                        chosen = t0;
                    } else if ((chosen = pickFolder()).empty()) continue;
                    for (const std::string& t : {withSlash(chosen) + g.vitaId + "/", withSlash(chosen) + "rePatch/" + g.vitaId + "/", withSlash(chosen)}) // (its own first: translation/ may hold another already)
                        if (from.empty() && isDir(t) && g.patchOk(t)) from = t;
                    if (from.empty())
                        tell(g, phone() ? trf("No fan translation in {0} - copy its rePatch folder (or the {1} in it).", {chosen, g.vitaId})
                                        : trf("No fan translation in {0} - choose its rePatch folder (or the {1} in it).", {chosen, g.vitaId}));
                }
                if (!from.empty()) { // (its <id>/ alone, where that is the translation)
                    if (const std::string own = patchFolder(from, g.vitaId); own != from && g.patchOk(own)) from = own;
                }
                const std::string named = from.empty() ? std::string() : patchDir(g, from);
                if (!from.empty() && withSlash(from) == t0 + named + "/") out.patch = withSlash(from); // (copied in where it belongs)
                else if (!from.empty() && !staged(from) && from.compare(0, t0.size(), t0) == 0) { // (copied in elsewhere in translation/: moved to translation/<id>/)
                    const std::string done = t0 + named + "/";
                    if (promote(from, done)) out.patch = done; // (the one there before kept until this is in its place)
                    else tell(g, trf("The fan translation can't be moved to {0}", {done}));
                } else if (!from.empty()) {
                    Progress pbar(g.title, tr("Copying the fan translation ..."));
                    Copier pc{[&](double v) { pbar.show(v); }, treeBytes(from)};
                    std::string to;
                    inGameFolder(roots, [&](const std::string& r) {
                        const std::string t = r + "translation/", done = t + named + "/", part = partOf(done);
                        if (!isDir(t) && !SDL_CreateDirectory(t.c_str())) return 0;
                        if (isDir(part)) removeTree(part);
                        pc.done = 0;
                        if (!pc.tree(from, part)) return removeTree(part), 0;
                        if (!promote(part, done)) return removeTree(part), 0; // (the one there before kept until this is in its place)
                        to = done;
                        return 1;
                    });
                    if (to.empty()) tell(g, trf("The fan translation can't be copied into {0}", {roots[0] + "translation/"}));
                    out.patch = to;
                }
            }
            if (!unpacked.empty()) removeTree(unpacked);
        }
        if (g.oneRelease && (!out.ios.empty() || !out.android.empty() || !out.vita.empty())) return true;
    }
}

namespace {
// a .unpacked list's (name and size, a line each) line `line` - the whole line: game.ipa isn't backup-game.ipa
bool listed(const std::string& list, const std::string& line) { return ("\n" + list).find("\n" + line) != std::string::npos; }

// <dir>.cr3.unpacked: the files dropped in there that were dealt with ("name size" lines) - said once,
// not at every start; the same file put in again (another size) taken anew
std::string doneRecord(const std::string& dir) { return dir + ownName("unpacked"); }
std::string readDoneList(const std::string& path) {
    std::string list;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) list.append(buf, n);
        std::fclose(f);
    }
    return list;
}
// what to take as dealt with in `dir`: its record, and the untagged <dir>.unpacked earlier builds wrote only where this
// game's copy of that kind is in place (`inPlace`: what is dropped there isn't needed then) - any port's, that one: a
// file another port listed (not its game, or its own unpacked) may be this game's, looked at once more here. Read
// alone, never written nor removed: the other ports read it
std::string doneSoFar(const std::string& dir, bool inPlace) {
    return readDoneList(doneRecord(dir)) + (inPlace ? "\n" + readDoneList(dir + ".unpacked") : std::string());
}
std::string doneLine(const std::string& file) { return baseName(file) + " " + std::to_string(fileBytes(file)) + "\n"; }
void addDone(const std::string& dir, const std::string& lines) { // (this port's record alone, the lines added to it - whole or not at all)
    if (lines.empty()) return;
    std::string why;
    if (!crstorage::replaceFile(doneRecord(dir), readDoneList(doneRecord(dir)) + lines, &why))
        SDL_Log("setup: %s not written: %s", doneRecord(dir).c_str(), why.c_str());
}
// a folder's subfolders (each with its separator) - not the hidden ones, nor any port's staged or set-aside copies
// (<name>.part, <name>.cr3.part, the same .old)
std::vector<std::string> subfoldersOf(const std::string& dir) {
    std::vector<std::string> out;
    int count = 0;
    char** names = SDL_GlobDirectory(dir.c_str(), "*", 0, &count);
    for (int k = 0; names && k < count; ++k) {
        const std::string n = names[k];
        if (!n.empty() && n[0] != '.' && !endsWith(n, ".part") && !endsWith(n, ".old") && isDir(dir + n)) out.push_back(withSlash(dir + n));
    }
    SDL_free(names);
    return out;
}

// A dump's archive copied into vita/ (.zip, .rar, .7z, .vpk - an iPhone's Files app, a phone's USB, a
// desktop's file manager): the first not yet done - vita/.cr3.unpacked lists those (name and size), installDroppedVita
// listing one with `line` - unpacked into vita/.cr3.unpack/, this game's parts alone, a progress window over it; that
// folder ("" none). `archive` its name. One that can't be unpacked: the next tried. `tried`: the lines of those this start
// tried already (not listed - its place couldn't take it -: the next one tried now, that one at the next start)
std::string unpackDroppedVitaArchive(const SetupGame& g, const std::string& v, std::string& archive, std::string& line, bool quiet,
                                     const std::vector<std::string>& tried) {
    if (!kArchives) return {};
    // (looked for alone where no copy of this game is in vita/ - installDroppedVita's findVitaInstall: the untagged
    // record never read)
    const std::string list = doneSoFar(v, false);
    int count = 0;
    std::vector<std::pair<std::string, std::string>> picks; // (each not listed: its path, its line)
    char** names = SDL_GlobDirectory(v.c_str(), "*", 0, &count);
    for (int k = 0; names && k < count; ++k) {
        const std::string n = names[k], p = v + n;
        if (n.empty() || n[0] == '.' || isDir(p)) continue;
        if (!(endsWith(n, ".zip") || endsWith(n, ".rar") || endsWith(n, ".7z") || endsWith(n, ".vpk"))) continue;
        const std::string l = doneLine(p);
        if (!listed(list, l) && std::find(tried.begin(), tried.end(), l) == tried.end()) picks.push_back({p, l});
    }
    SDL_free(names);
    const std::string u = v + ownName("unpack") + "/";
    for (const auto& [pick, l] : picks) {
        if (isDir(u)) removeTree(u);
        if (!SDL_CreateDirectory(u.c_str())) return {};
        archive = baseName(pick);
        SDL_Log("setup: a Vita dump's archive %s in %s, unpacking it", archive.c_str(), v.c_str());
        std::string why;
        bool ok;
        {
            Progress bar(g.title, trf("Unpacking {0} ...", {archive}));
            ok = unpackArchive(pick, u, vitaParts(g), &why, [&](double x) { bar.show(x); });
        }
        if (!ok) { // (not listed: tried again next start - by a build that reads it, or after it's replaced; the next one now)
            SDL_Log("setup: %s can't be unpacked: %s", archive.c_str(), why.c_str());
            note(g, trf("{0} can't be unpacked: {1}", {archive, why}), quiet);
            removeTree(u);
            continue;
        }
        line = l;
        return u;
    }
    return {};
}
// (an archive done: listed, not unpacked again)
void listUnpacked(const std::string& v, const std::string& line) { addDone(v, line); }
} // namespace

bool installDroppedVita(const SetupGame& g, const std::string& folder, SetupResult& out, bool quiet) {
    const std::string v = withSlash(folder) + "vita/";
    if (!isDir(v)) return false;
    // (the archives this start tried that didn't go in - not the game, or unlisted: no room, their place can't be written -:
    // the next one tried after them, so one left for the next start never keeps another - a smaller release, another
    // place - from going in now)
    std::vector<std::string> tried;
    for (;;) {
        VitaInstall in;
        std::string unpacked, archive, line; // (a dump's archive copied in: unpacked first, gone after; its .cr3.unpacked line)
        if (!findVitaInstall(v, g, in)) { // (none; the trilogy without this game's add-on: the message where no copy is found)
            const bool video = SDL_InitSubSystem(SDL_INIT_VIDEO); // (the progress window)
            unpacked = unpackDroppedVitaArchive(g, v, archive, line, quiet, tried);
            if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
            if (unpacked.empty()) return false;
            if (!findVitaInstall(unpacked, g, in)) {
                listUnpacked(v, line); // (not the game: said once)
                note(g, in.trilogy ? trf("The Prequel Trilogy keeps {0}'s data in its add-on (addcont/PCSG00457/{1}), and {2} doesn't hold it - pack the "
                                         "dump's addcont folder in too.",
                                         {g.title, g.trilogyAddon, archive})
                                   : trf("{0} holds no {1} ({2}) as the port reads it.", {archive, g.title, g.vitaId}),
                     quiet);
                removeTree(unpacked);
                tried.push_back(line); // (the next archive now)
                continue;
            }
        }
        struct Gone { // (the unpacked archive's folder: removed however this ends)
            std::string dir;
            ~Gone() {
                if (!dir.empty() && isDir(dir)) removeTree(dir);
            }
        } gone{unpacked};
        const bool encrypted = encryptedVita(in.root) || (!in.addon.empty() && encryptedVita(in.addon));
        if (!encrypted && unpacked.empty()) return false; // (installed, or put there decrypted: read as it is)
        // (an archive of the game decrypted already - Vita3K's ux0/app/<id> packed -: copied in, as the setup's pick is)
        const bool video = SDL_InitSubSystem(SDL_INIT_VIDEO); // (the progress window, the messages)
        SDL_Log("setup: a Vita dump in %s, %s it into %s", in.root.c_str(), encrypted ? "decrypting" : "copying", v.c_str());
        std::string dest, why;
        bool notGame = false;
        lastFailed() = Failed::Other;
        const int got = installVita(g, in, withSlash(folder), dest, why, notGame);
        // (an archive listed once it is installed, or isn't the game; not where the folder couldn't take it - no room, can't
        // be written -: tried again at the next start, the room made meanwhile)
        if (!archive.empty() && (got > 0 || (notGame && lastFailed() != Failed::CantBeWritten))) listUnpacked(v, line);
        auto say = [&](const std::string& text) { note(g, text, quiet); };
        const std::string from = archive.empty() ? in.root : archive; // (what was copied in, as the messages name it)
        if (got > 0) {
            out.vita = dest;
            if (!archive.empty())
                say((encrypted ? trf("The Vita release is unpacked and decrypted into {0}.", {v + (in.trilogy ? "PCSG00457" : g.vitaId) + "/"})
                               : trf("The Vita release is unpacked into {0}.", {v + (in.trilogy ? "PCSG00457" : g.vitaId) + "/"})) +
                    "\n\n" + trf("{0} isn't needed any more - delete it to get the space back.", {archive}));
            else if (withSlash(in.root) != withSlash(v + (in.trilogy ? "PCSG00457" : g.vitaId)))
                say(trf("The Vita release is decrypted into {0}.", {v + (in.trilogy ? "PCSG00457" : g.vitaId) + "/"}) + "\n\n" +
                    (in.addon.empty() ? trf("The dump you copied in ({0}) isn't needed any more - delete it to get the space back.", {in.root})
                                      : trf("The dump you copied in ({0} and {1}) isn't needed any more - delete it to get the space back.", {in.root, in.addon})));
        } else if (notGame && !why.empty()) {
            say(encrypted ? trf("The Vita dump in {0} can't be decrypted: {1}", {from, why}) : trf("The Vita dump in {0} can't be copied: {1}", {from, why}));
        } else if (notGame && in.trilogy && in.addon.empty()) {
            say(trf("The Prequel Trilogy keeps {0}'s data in its add-on (addcont/PCSG00457/{1}), and it isn't beside {2} - copy the dump's addcont folder in "
                    "too, beside its app folder.",
                    {g.title, g.trilogyAddon, from}));
        } else if (notGame) {
            say(trf("{0} isn't {1}'s Vita release as the port reads it.", {from, g.title}));
        } else if (why == trilogyBusy()) {
            say(why); // (another port's setup in the trilogy's folder now: tried again at the next start)
        } else {
            say(trf("The Vita dump can't be decrypted into {0} - it can't be written there.", {v}));
        }
        if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
        if (got > 0 || archive.empty()) return got > 0;
        tried.push_back(line); // (an archive that didn't go in: the next one tried now - this one, unlisted, again at the next start)
    }
}

bool installDroppedIpa(const SetupGame& g, const std::string& folder, bool quiet) {
    const std::string t = withSlash(folder) + "ios/";
    if (!isDir(t)) return false;
    // each .ipa there unpacked once - ios/.cr3.unpacked lists those done (name and size) -, not where an
    // unpacked .app the game reads is there already (put in by hand, or the setup's)
    std::vector<std::string> ipas;
    bool haveApp = false;
    int count = 0;
    char** names = SDL_GlobDirectory(t.c_str(), "*", 0, &count);
    for (int k = 0; names && k < count; ++k) {
        const std::string n = names[k], p = t + n;
        if (n.empty() || n[0] == '.') continue;
        if (isDir(p)) {
            if (endsWith(n, ".app") && (!g.iosOk || g.iosOk(p))) haveApp = true;
            continue;
        }
        if (endsWith(n, ".ipa")) ipas.push_back(p);
    }
    SDL_free(names);
    const std::string list = doneSoFar(t, haveApp);
    ipas.erase(std::remove_if(ipas.begin(), ipas.end(), [&](const std::string& p) { return listed(list, doneLine(p)); }), ipas.end());
    if (ipas.empty() || haveApp) {
        if (!ipas.empty()) SDL_Log("setup: %s in %s left - an unpacked .app is there already", baseName(ipas.front()).c_str(), t.c_str());
        return false;
    }
    const bool video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    bool any = false;
    std::string added;
    for (const std::string& ipa : ipas) {
        SDL_Log("setup: %s in %s, unpacking it", baseName(ipa).c_str(), t.c_str());
        std::string app, why;
        bool ok;
        lastFailed() = Failed::Other;
        {
            Progress bar(g.title, trf("Unpacking {0} ...", {baseName(ipa)}));
            ok = unpackIpa(ipa, t, app, &why, [&](double v) { bar.show(v); }, g.iosOk); // (the game's, checked before it's said the .ipa can go)
        }
        const Failed failed = lastFailed();
        if (!ok && failed == Failed::NotInIt) note(g, trf("{0} isn't {1}'s iOS release.", {baseName(ipa), g.title}), quiet);
        else if (!ok) note(g, trf("{0} can't be unpacked: {1}", {baseName(ipa), why}), quiet);
        else note(g, trf("{0} is unpacked into {1} - the .ipa isn't needed any more: delete it to get the space back.", {baseName(ipa), app}), quiet);
        if (ok) notePlaced(g, "ios", t, {baseName(app)}); // (ios/.cr3.placed: the app's name listed)
        any = any || ok;
        // (listed - said once, not at every start - unless the folder couldn't take it: tried again, the room made meanwhile)
        if (ok || failed != Failed::CantBeWritten) added += doneLine(ipa);
        if (ok) break; // (one release is the game)
    }
    addDone(t, added);
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return any;
}

bool installDroppedPatch(const SetupGame& g, const std::string& folder, bool quiet) {
    if (!g.patchOk) return false;
    const std::string t = withSlash(folder) + "translation/";
    if (!isDir(t)) return false;
    // each .rar / .zip / .7z there unpacked once - translation/.cr3.unpacked lists those done (name and
    // size): the English one's and the Spanish one's both, one dropped in after the other too
    bool inPlace = false; // (a translation of this game's there already - not a staged or set-aside one)
    for (const std::string& d : subfoldersOf(t)) inPlace = inPlace || g.patchOk(d);
    const std::string list = doneSoFar(t, inPlace);
    std::vector<std::string> archives;
    int count = 0;
    char** names = SDL_GlobDirectory(t.c_str(), "*", 0, &count);
    for (int k = 0; names && k < count; ++k) {
        const std::string n = names[k], p = t + n;
        if (n.empty() || n[0] == '.' || isDir(p)) continue;
        if (!(endsWith(n, ".rar") || endsWith(n, ".zip") || endsWith(n, ".7z"))) continue;
        if (!listed(list, doneLine(p))) archives.push_back(p);
    }
    SDL_free(names);
    if (archives.empty()) return false;
    if (!kArchives) {
        note(g, trf("{0} can't be opened by this build - unpack it into {1} first.", {baseName(archives.front()), t}), quiet);
        return false;
    }
    const bool video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    bool any = false;
    std::string added;
    for (const std::string& archive : archives) {
        SDL_Log("setup: the fan translation's %s in %s, unpacking it", baseName(archive).c_str(), t.c_str());
        std::string why, got;
        lastFailed() = Failed::Other;
        {
            Progress bar(g.title, tr("Unpacking the fan translation ..."));
            got = unpackPatch(g, archive, t, &why, [&](double v) { bar.show(v); });
        }
        if (got.empty()) note(g, trf("{0} can't be unpacked: {1}", {baseName(archive), why}), quiet);
        else note(g, trf("The fan translation is unpacked into {0} - {1} isn't needed any more: delete it to get the space back.", {got, baseName(archive)}), quiet);
        any = any || !got.empty();
        if (!got.empty() || lastFailed() != Failed::CantBeWritten) added += doneLine(archive); // (listed - said once, not at every start - unless the folder couldn't take it)
    }
    addDone(t, added);
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return any;
}

} // namespace cr3
