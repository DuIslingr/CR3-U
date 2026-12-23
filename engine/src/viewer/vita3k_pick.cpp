#include "viewer/vita3k_pick.hpp"

#include "assets/mvgl.hpp"
#include "platform/dialogs.hpp"
#include "platform/ui_text.hpp"
#include "platform/vita3k_pack_archive.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <vector>

#ifdef CR_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

namespace cr3 {

using uitext::tr;
using uitext::trf;

namespace {
namespace fs = std::filesystem;

fs::path pathOf(const std::string& s) {
#if defined(_WIN32)
    return fs::u8path(s);
#else
    return fs::path(s);
#endif
}

// the archive's kind by its first bytes (a content:// URI has no name to go by): its extension, "" none of the three
const char* kindOf(const uint8_t* head, size_t n) {
    if (n >= 6 && std::memcmp(head, "7z\xbc\xaf\x27\x1c", 6) == 0) return ".7z";
    if (n >= 6 && std::memcmp(head, "Rar!\x1a\x07", 6) == 0) return ".rar";
    if (n >= 4 && std::memcmp(head, "PK\x03\x04", 4) == 0) return ".zip";
    return "";
}
} // namespace

Vita3kPick::~Vita3kPick() {
    if (shared_) shared_->cancel = true;
    join();
}

void Vita3kPick::join() {
    if (worker_.joinable()) worker_.join();
}

void Vita3kPick::configure(std::string packDir, std::string outDir, OpenCopy open, std::function<Language()> language) {
    packDir_ = std::move(packDir), outDir_ = std::move(outDir), open_ = std::move(open), language_ = std::move(language);
    if (!packDir_.empty() && packDir_.back() != '/' && packDir_.back() != '\\') packDir_ += '/';
}

void Vita3kPick::press(SDL_Window* window) {
    if (working()) { // (pressed again while it works: cancelled - a pick already on screen is the system's)
        if (shared_ && state_ != State::Picking) shared_->cancel = true;
        return;
    }
    if (!configured()) return;
    join();
    shared_ = std::make_shared<Shared>();
    state_ = State::Picking;
    message_.clear();
    if (const char* test = SDL_getenv("CR_TEST_VITA3K_PICK")) { // (a test's pick: its path, no picker)
        std::lock_guard<std::mutex> l(shared_->m);
        shared_->path = test, shared_->picked = true;
        return;
    }
    auto* holder = new std::shared_ptr<Shared>(shared_);
    const SDL_DialogFileCallback picked = [](void* data, const char* const* list, int) {
        std::unique_ptr<std::shared_ptr<Shared>> keep(static_cast<std::shared_ptr<Shared>*>(data));
        std::lock_guard<std::mutex> l((*keep)->m);
        if (!list) (*keep)->pickError = SDL_GetError();
        else if (list[0]) (*keep)->path = list[0];
        (*keep)->picked = true;
    };
    // (SDL keeps the filters until it answers: static. Android's picker goes by MIME type - "*" too, for one it doesn't know)
    static const SDL_DialogFileFilter kArchives[] = {{".zip, .7z, .rar", "zip;7z;rar"}, {"*", "*"}};
    crShowOpenFileDialog(picked, holder, window, kArchives, 2, nullptr, false);
}

void Vita3kPick::start(const std::string& picked) {
    state_ = State::Copying;
    std::shared_ptr<Shared> sh = shared_;
    const std::string packDir = packDir_, outDir = outDir_;
    const OpenCopy open = open_;
    const Language language = language_ ? language_() : Language::FanEnglish;
    worker_ = std::thread([sh, picked, packDir, outDir, open, language] {
        // (the message's English and its arguments: translated on the game's thread, in poll() - the table isn't the
        // worker's to read while the game may change the language)
        const auto fail = [&](const char* pattern, std::vector<std::string> args = {}) {
            {
                std::lock_guard<std::mutex> l(sh->m);
                sh->outcome = vita3k::Outcome::Failed, sh->errorPattern = pattern, sh->errorArgs = std::move(args);
            }
            sh->finished = true;
        };
        // 1. the pick copied into textures/vita3k/ - unless it is there already (a desktop's pick in the folder)
        {
            std::error_code ec;
            fs::create_directories(pathOf(packDir), ec);
            const bool there = picked.compare(0, 10, "content://") != 0 && fs::equivalent(pathOf(picked).parent_path(), pathOf(packDir), ec);
            if (!there) {
                std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> in(SDL_IOFromFile(picked.c_str(), "rb"), &SDL_CloseIO);
                if (!in) return fail(N_("The file picked can't be read ({0})."), {SDL_GetError()});
                const Sint64 size = SDL_GetIOSize(in.get());
                uint8_t head[8] = {};
                const size_t got = SDL_ReadIO(in.get(), head, sizeof head);
                const std::string ext = kindOf(head, got);
                if (ext.empty()) return fail(N_("The file picked isn't a .zip, .7z or .rar."));
                const fs::space_info room = fs::space(pathOf(packDir), ec);
                if (!ec && size > 0 && room.available < uint64_t(size) + (64u << 20))
                    return fail(N_("The pack needs {0} MB free in {1}."), {std::to_string(size >> 20), packDir});
                const std::string to = packDir + "picked-pack" + ext, part = to + ".part";
                std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> out(SDL_IOFromFile(part.c_str(), "wb"), &SDL_CloseIO);
                if (!out) return fail(N_("The pack can't be copied into {0} ({1})."), {packDir, SDL_GetError()});
                bool ok = SDL_WriteIO(out.get(), head, got) == got;
                std::vector<uint8_t> buf(size_t(1) << 20);
                uint64_t total = got;
                for (size_t n; ok && (n = SDL_ReadIO(in.get(), buf.data(), buf.size())) > 0;) {
                    if (sh->cancel) break;
                    ok = SDL_WriteIO(out.get(), buf.data(), n) == n;
                    total += n;
                    if (size > 0) sh->percent = int(total * 100 / uint64_t(size));
                }
                ok = ok && SDL_GetIOStatus(in.get()) != SDL_IO_STATUS_ERROR;
                ok = SDL_CloseIO(out.release()) && ok;
                if (sh->cancel || !ok) {
                    const std::string why = SDL_GetError();
                    SDL_RemovePath(part.c_str());
                    if (sh->cancel) return (void)(sh->outcome = vita3k::Outcome::Cancelled, sh->copyCancelled = true, sh->finished = true);
                    return fail(N_("The pack can't be copied into {0} ({1})."), {packDir, why});
                }
                // (a pack's archive - it opens, it holds .dds files - before it takes the place of the one picked before:
                // the next start converts what is there)
                {
                    std::string why;
                    std::vector<vita3k::ArchiveEntry> entries;
                    const std::unique_ptr<vita3k::ArchiveReader> r = vita3k::packArchiveOpener()(part, why);
                    if (!r || !r->list(entries, why) || entries.empty()) {
                        SDL_RemovePath(part.c_str());
                        if (why.empty()) why = "no .dds files in it";
                        SDL_Log("vita3k pack: %s isn't a pack: %s", picked.c_str(), why.c_str());
                        return fail(N_("The file picked isn't a Vita3K texture pack ({0})."), {why});
                    }
                }
                if (!SDL_RenamePath(part.c_str(), to.c_str())) {
                    const std::string why = SDL_GetError();
                    SDL_RemovePath(part.c_str());
                    return fail(N_("The pack can't be copied into {0} ({1})."), {packDir, why});
                }
                for (const char* other : {".zip", ".7z", ".rar"}) // (the pack picked before: this one in its place now)
                    if (ext != other) SDL_RemovePath((packDir + "picked-pack" + other).c_str());
                SDL_Log("vita3k pack: %s copied into %s (%llu bytes)", picked.c_str(), to.c_str(), (unsigned long long)total);
            }
        }
        // 2. converted: every pack in the folder, from a copy of the game's data of its own
        sh->stage = int(vita3k::Stage::Originals), sh->percent = 0;
        std::string why;
        std::unique_ptr<Database> db = open ? open(language, why) : nullptr;
        if (!db) return fail(N_("The game's data can't be read ({0})."), {why});
        const vita3k::Originals originals = vita3k::gamePictures(*db);
        vita3k::Options options;
        options.openArchive = vita3k::packArchiveOpener();
        vita3k::Summary sum;
        const vita3k::Outcome r = vita3k::convert(
            packDir, outDir, originals, options,
            [sh](const vita3k::Progress& p) {
                sh->stage = int(p.stage), sh->percent = int(p.fraction * 100);
                return !sh->cancel;
            },
            sum);
        {
            std::lock_guard<std::mutex> l(sh->m);
            sh->outcome = r, sh->summary = sum;
        }
        sh->finished = true;
    });
}

bool Vita3kPick::poll() {
    if (!shared_) return false;
    if (state_ == State::Picking) {
        std::string path, error;
        {
            std::lock_guard<std::mutex> l(shared_->m);
            if (!shared_->picked) return false;
            path = shared_->path, error = shared_->pickError;
        }
        if (!error.empty()) {
            state_ = State::Done, message_ = trf("The file picker can't be opened: {0}", {error});
            return false;
        }
        if (path.empty()) return (void)(state_ = State::Idle), false;
        SDL_Log("vita3k pack: picked %s", path.c_str());
        start(path);
        return false;
    }
    if (state_ == State::Copying && shared_->stage >= 0) state_ = State::Converting;
    if ((state_ != State::Copying && state_ != State::Converting) || !shared_->finished) return false;
    join();
    state_ = State::Done;
    vita3k::Outcome r;
    vita3k::Summary sum;
    std::string error;
    {
        std::lock_guard<std::mutex> l(shared_->m);
        r = shared_->outcome, sum = shared_->summary;
        if (shared_->errorPattern) error = trf(shared_->errorPattern, shared_->errorArgs);
    }
    switch (r) {
    case vita3k::Outcome::Converted:
        message_ = trf("{0} HD textures made from the pack ({1} of the game's {2} pictures matched).",
                       {std::to_string(sum.written), std::to_string(sum.matched), std::to_string(sum.originals)});
        SDL_Log("vita3k pack: converted in the game - %zu written", sum.written);
        return true;
    case vita3k::Outcome::UpToDate: message_ = tr("The pack is converted already."); return true;
    case vita3k::Outcome::Cancelled: // (while it copied: the copy gone, nothing for the next start to carry on with)
        message_ = shared_->copyCancelled ? tr("Cancelled. Nothing was copied: pick the pack again to convert it.") : tr("Cancelled. The next start carries on.");
        break;
    case vita3k::Outcome::NoPack: message_ = tr("No pack in textures/vita3k/."); break;
    case vita3k::Outcome::Failed:
        message_ = error.empty() ? trf("The pack can't be converted: {0}", {sum.error}) : error;
        SDL_Log("vita3k pack: %s", message_.c_str());
        break;
    }
    return false;
}

std::string Vita3kPick::value() const {
    const int pct = shared_ ? int(shared_->percent) : 0;
    switch (state_) {
    case State::Idle: return tr("Pick");
    case State::Picking: return tr("Picking");
    case State::Copying: return trf("Copying {0}%", {std::to_string(pct)});
    case State::Converting: return std::to_string(pct) + "%";
    case State::Done: return tr("Pick");
    }
    return {};
}

std::string Vita3kPick::help() const {
    switch (state_) {
    case State::Idle:
    case State::Picking: return tr("A Vita3K texture pack's .zip, .7z or .rar: copied into textures/vita3k/ and made into HD textures");
    case State::Copying: return tr("Copying the pack into textures/vita3k/ - press to cancel");
    case State::Converting: {
        static const char* const kStage[] = {N_("Reading the game's pictures - press to cancel"), N_("Matching the pack's pictures - press to cancel"),
                                             N_("Telling look-alikes apart - press to cancel"), N_("Writing HD textures - press to cancel")};
        const int s = shared_ ? int(shared_->stage) : 0;
        return tr(kStage[s >= 0 && s < 4 ? s : 0]);
    }
    case State::Done: return message_;
    }
    return {};
}

int vita3kPickSelfTest() {
#ifndef CR_HAVE_LIBARCHIVE
    return 77;
#else
    const char* data = SDL_getenv("CR3_DATA");
    if (!data || !*data) return 77;
    int problems = 0;
    const auto check = [&](bool ok, const std::string& what) {
        if (!ok) ++problems, std::printf("vita3k pick FAILED: %s\n", what.c_str());
    };
    const fs::path root = fs::temp_directory_path() / ("cr-vita3k-pick-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string pack = (root / "game" / "textures" / "vita3k").string() + "/", out = (root / "game" / "textures" / "hd").string() + "/";
    // one of the game's pictures, twice its size, as a pack's .dds (RGBA8, DX10), in a .zip under a folder
    Database db;
    std::string why;
    if (!db.open(data, &why)) return std::printf("vita3k pick: %s\n", why.c_str()), 1;
    const vita3k::Originals game = vita3k::gamePictures(db);
    Image pic;
    std::string picName;
    const std::vector<std::string> names = vita3k::gameTextureNames(db);
    for (size_t i = 0; i < game.count && picName.empty(); ++i) {
        Image im;
        if (!game.decode(i, im) || im.alphaOnly || im.width < 64 || im.height < 64 || im.width > 256 || im.height > 256) continue;
        std::vector<uint32_t> seen; // (a picture with something in it: many colours, opaque)
        for (size_t p = 0; p < im.rgba.size(); p += 4 * 37)
            if (im.rgba[p + 3] == 255) seen.push_back(uint32_t(im.rgba[p]) << 16 | uint32_t(im.rgba[p + 1]) << 8 | im.rgba[p + 2]);
        std::sort(seen.begin(), seen.end());
        if (size_t(std::unique(seen.begin(), seen.end()) - seen.begin()) > 200) pic = im, picName = names[i];
    }
    if (picName.empty()) return std::printf("vita3k pick: no picture to try\n"), 1;
    const int W = pic.width * 2, H = pic.height * 2;
    std::vector<uint8_t> dds(148, 0);
    const auto put32 = [&](size_t at, uint32_t x) {
        for (int k = 0; k < 4; ++k) dds[at + size_t(k)] = uint8_t(x >> (8 * k));
    };
    std::memcpy(dds.data(), "DDS ", 4);
    put32(4, 124), put32(8, 0x1007), put32(12, uint32_t(H)), put32(16, uint32_t(W)), put32(28, 1), put32(76, 32), put32(80, 4);
    std::memcpy(&dds[84], "DX10", 4);
    put32(108, 0x1000), put32(128, 28), put32(132, 3), put32(140, 1);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const uint8_t* p = &pic.rgba[(size_t(y / 2) * size_t(pic.width) + size_t(x / 2)) * 4];
            dds.insert(dds.end(), p, p + 4);
        }
    fs::create_directories(root / "downloads");
    const std::string zip = (root / "downloads" / "Some HD Pack.zip").string();
    {
        archive* a = archive_write_new();
        archive_write_set_format_zip(a);
        bool ok = archive_write_open_filename(a, zip.c_str()) == ARCHIVE_OK;
        archive_entry* e = archive_entry_new();
        archive_entry_set_pathname(e, "PCSG00500/Some/picture.dds");
        archive_entry_set_filetype(e, AE_IFREG), archive_entry_set_perm(e, 0644), archive_entry_set_size(e, la_int64_t(dds.size()));
        ok = ok && archive_write_header(a, e) == ARCHIVE_OK && archive_write_data(a, dds.data(), dds.size()) == la_ssize_t(dds.size());
        archive_entry_free(e);
        ok = archive_write_close(a) == ARCHIVE_OK && ok;
        archive_write_free(a);
        if (!ok) return std::printf("vita3k pick: the .zip can't be written\n"), 1;
    }
    const std::string junk = (root / "downloads" / "notes.txt").string();
    std::ofstream(junk) << "not a pack";
    const auto run = [&](Vita3kPick& pick, const std::string& picked, bool cancel = false) {
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "CR_TEST_VITA3K_PICK", picked.c_str(), true);
        pick.press(nullptr);
        bool wrote = false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(5);
        while (pick.working() && std::chrono::steady_clock::now() < until) {
            wrote = pick.poll() || wrote;
            if (cancel && pick.state() == Vita3kPick::State::Converting) pick.press(nullptr), cancel = false;
            SDL_Delay(20);
        }
        return wrote;
    };
    Vita3kPick pick;
    pick.configure(
        pack, out,
        [&](Language lang, std::string& err) -> std::unique_ptr<Database> {
            auto d = std::make_unique<Database>();
            if (!d->open(data, &err)) return nullptr;
            applyLanguage(*d, lang);
            return d;
        },
        [] { return Language::English; });
    check(pick.configured() && pick.state() == Vita3kPick::State::Idle && !pick.value().empty() && !pick.help().empty(), "set up, idle");
    // not an archive: said so, nothing copied
    check(!run(pick, junk) && pick.state() == Vita3kPick::State::Done && pick.help().find(".zip") != std::string::npos, "not an archive: " + pick.help());
    check(!fs::exists(pack + "picked-pack.zip") && !fs::exists(pack + "picked-pack.zip.part"), "nothing copied");
    // the .zip: copied in, converted, the picture written
    const bool wrote = run(pick, zip);
    check(wrote && pick.state() == Vita3kPick::State::Done, "the pack converted: " + pick.help());
    check(fs::exists(pack + "picked-pack.zip") && fs::file_size(pack + "picked-pack.zip") == fs::file_size(zip), "copied into textures/vita3k/");
    check(fs::exists(out + "vita3k_pack.csv"), "its record written");
    size_t pngs = 0;
    for (const auto& e : fs::directory_iterator(out)) pngs += e.path().extension() == ".png";
    check(pngs == 1, "the picture written (" + std::to_string(pngs) + " pictures; " + picName + ")");
    // the same file picked again, from the folder itself: not copied, converted already
    check(run(pick, pack + "picked-pack.zip") && pick.help().find("already") != std::string::npos, "picked again: " + pick.help());
    // a .7z that holds no pack: refused before it takes the place of the pack picked before
    {
        const std::string notPack = (root / "downloads" / "photos.7z").string();
        archive* a = archive_write_new();
        archive_write_set_format_7zip(a);
        bool ok = archive_write_open_filename(a, notPack.c_str()) == ARCHIVE_OK;
        archive_entry* e = archive_entry_new();
        archive_entry_set_pathname(e, "notes.txt");
        archive_entry_set_filetype(e, AE_IFREG), archive_entry_set_perm(e, 0644), archive_entry_set_size(e, 2);
        ok = ok && archive_write_header(a, e) == ARCHIVE_OK && archive_write_data(a, "hi", 2) == 2;
        archive_entry_free(e);
        ok = archive_write_close(a) == ARCHIVE_OK && ok;
        archive_write_free(a);
        check(ok, "a .7z without a pack written");
        check(!run(pick, notPack) && pick.help().find("isn't a Vita3K texture pack") != std::string::npos, "no pack in it: refused - " + pick.help());
        check(fs::exists(pack + "picked-pack.zip") && fs::file_size(pack + "picked-pack.zip") == fs::file_size(zip) && !fs::exists(pack + "picked-pack.7z") &&
                  !fs::exists(pack + "picked-pack.7z.part"),
              "the pack picked before kept, nothing of it left");
    }
    std::error_code ec;
    fs::remove_all(root, ec);
    std::printf(problems ? "vita3k pick: %d problems\n" : "vita3k pick: all good\n", problems);
    return problems ? 1 : 0;
#endif
}

} // namespace cr3
