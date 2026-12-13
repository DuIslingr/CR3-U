// Synthetic exports only. These tests need no game assets or display server.
#include "platform/vita_import_ui.hpp"
#include <cstdlib>
#include <iostream>
#ifdef CR_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

using namespace vitaimport;
void check(bool good, const char *message) {
    if (!good)
        throw Error(message);
}
template <class F> void rejects(F f) {
    bool failed = false;
    try {
        f();
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed, "Invalid input was accepted");
}
void put(Bytes &b, size_t p, uint32_t n, int bytes = 4) {
    for (int k = 0; k < bytes; ++k)
        b.at(p + size_t(k)) = uint8_t(n >> (8 * k));
}
void saveBinary(const fs::path &p, Bytes b) {
    put(b, 2, 0x3f6, 2);
    put(b, 0, crc(b), 2);
    write(p, std::string(reinterpret_cast<const char *>(b.data()), b.size()));
}
std::string content(const fs::path &p) {
    const Bytes b = read(p);
    return {b.begin(), b.end()};
}
// a converted save without its `saved` line: each prepare stamps it with the second it ran in
std::string unstamped(std::string s) {
    const size_t at = s.find("\nsaved ");
    return at == std::string::npos ? s : s.erase(at, s.find('\n', at + 1) - at);
}
std::string zip(const std::string &s) {
    std::string out(compressBound(uLong(s.size())), '\0');
    uLongf n = uLongf(out.size());
    check(compress(reinterpret_cast<Bytef *>(out.data()), &n, reinterpret_cast<const Bytef *>(s.data()),
                   uLong(s.size())) == Z_OK,
          "compress");
    out.resize(n);
    return out;
}
Bytes encoded(const std::string &json, bool compressed) {
    std::string body;
    const std::string key = "mediavision";
    for (unsigned char c : json)
        for (int n : {int(c >> 4), int(c & 15)})
            body += char(((n ^ key[body.size() % key.size()]) - 1) & 255);
    if (compressed) {
        const std::string z = zip(body);
        Bytes prefix(20);
        std::memcpy(prefix.data(), "^q7@#=0TmLx3MC5$", 16);
        put(prefix, 16, uint32_t(z.size()));
        body = std::string(prefix.begin(), prefix.end()) + z;
    }
    Bytes out(4);
    put(out, 0, uint32_t(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return out;
}
#ifdef CR_HAVE_LIBARCHIVE
// an export's archive as a phone's user would pack it: zip or 7z, its entries' names as given (a link's
// data its target)
struct Packed {
    std::string name, data;
    bool link = false;
};
void pack(const fs::path &p, const std::vector<Packed> &entries, bool sevenZip = false) {
    archive *a = archive_write_new();
    check(a && (sevenZip ? archive_write_set_format_7zip(a) : archive_write_set_format_zip(a)) == ARCHIVE_OK, "archive format");
    check(archive_write_open_filename(a, p.u8string().c_str()) == ARCHIVE_OK, "archive open");
    for (const auto &en : entries) {
        archive_entry *e = archive_entry_new();
        archive_entry_set_pathname(e, en.name.c_str());
        archive_entry_set_perm(e, 0644);
        if (en.link) {
            archive_entry_set_filetype(e, AE_IFLNK);
            archive_entry_set_symlink(e, en.data.c_str());
            archive_entry_set_size(e, 0);
        } else {
            archive_entry_set_filetype(e, AE_IFREG);
            archive_entry_set_size(e, la_int64_t(en.data.size()));
        }
        check(archive_write_header(a, e) == ARCHIVE_OK, "archive entry");
        if (!en.link && !en.data.empty())
            check(archive_write_data(a, en.data.data(), en.data.size()) == la_ssize_t(en.data.size()), "archive data");
        archive_entry_free(e);
    }
    check(archive_write_close(a) == ARCHIVE_OK, "archive close");
    archive_write_free(a);
}
// an export whose save comes after `pad` zero bytes in notes.dat (written a MB at a time): what passing over notes.dat
// decodes - all of it, in a solid 7z
void packPadded(const fs::path &p, uint64_t pad, const std::string &save, bool sevenZip) {
    archive *a = archive_write_new();
    check(a && (sevenZip ? archive_write_set_format_7zip(a) : archive_write_set_format_zip(a)) == ARCHIVE_OK, "archive format");
    if (sevenZip) // (one solid folder still; deflate: quicker to make than LZMA)
        check(archive_write_set_format_option(a, "7zip", "compression", "deflate") == ARCHIVE_OK, "archive compression");
    check(archive_write_open_filename(a, p.u8string().c_str()) == ARCHIVE_OK, "archive open");
    const std::string zeros(1u << 20, '\0');
    for (const auto &[name, size] : {std::pair<const char *, uint64_t>{"PCSG00457/notes.dat", pad}, {"PCSG00457/SAVEDATA0031.bin", save.size()}}) {
        archive_entry *e = archive_entry_new();
        archive_entry_set_pathname(e, name);
        archive_entry_set_perm(e, 0644);
        archive_entry_set_filetype(e, AE_IFREG);
        archive_entry_set_size(e, la_int64_t(size));
        check(archive_write_header(a, e) == ARCHIVE_OK, "archive entry");
        if (size == pad)
            for (uint64_t left = pad; left;) {
                const size_t n = size_t(std::min<uint64_t>(left, zeros.size()));
                check(archive_write_data(a, zeros.data(), n) == la_ssize_t(n), "archive data");
                left -= n;
            }
        else
            check(archive_write_data(a, save.data(), save.size()) == la_ssize_t(save.size()), "archive data");
        archive_entry_free(e);
    }
    check(archive_write_close(a) == ARCHIVE_OK, "archive close");
    archive_write_free(a);
}
// an archive import's folders left under the profile's
int leftovers(const fs::path &d) {
    int n = 0;
    for (const auto &f : fs::directory_iterator(d))
        n += f.path().filename().u8string().rfind(".vita-import-archive-", 0) == 0;
    return n;
}
#endif
// An import the app is stopped in: a child run of this test puts `stopAfter` of these in place, then
// ends at once - no rollback, no cleanup -, as a process killed there would
Plan interruptedPlan() {
    Plan p;
    p.slots = 3;
    p.files = {{"save1.txt", "new 1"}, {"save2.txt", "new 2"}, {"save3.txt", "new 3"}, {"vita-slot1.json", "{\"new\":1}"}};
    return p;
}
int interruptedChild(const std::string &dest, int stopAfter) {
    install(interruptedPlan(), dest, [&](size_t placed) {
        if (int(placed) == stopAfter)
            std::_Exit(7);
    });
    return 0;
}
void installStopped(const char *self, const fs::path &dest, int stopAfter) {
    std::string command = "\"" + std::string(self) + "\" --interrupted-install \"" + dest.u8string() + "\" " +
                          std::to_string(stopAfter);
#ifdef _WIN32
    command = "\"" + command + "\""; // (cmd /c: the outer quotes its own)
#endif
    (void)std::system(command.c_str());
}
fs::path only(const fs::path &d, const std::string &prefix) {
    fs::path found;
    for (const auto &f : fs::directory_iterator(d))
        if (f.is_directory() && f.path().filename().u8string().rfind(prefix, 0) == 0)
            found = f.path();
    return found;
}
int main(int argc, char **argv) {
    if (argc == 4 && std::string(argv[1]) == "--interrupted-install")
        return interruptedChild(argv[2], std::atoi(argv[3]));
    const fs::path root = fs::temp_directory_path() / ("vita-import-test-" + unique());
    try {
        fs::create_directories(root);
        for (const auto &title : {"PCSG00497", "PCSG00499", "PCSG00498", "PCSG00457"})
            fs::create_directory(root / title);
        Bytes first(0xc24), omega(0x1558), second(0x910), sys(0x98);
        for (int c = 0; c < 8; ++c)
            put(first, 0x320 + size_t(c) * 0x4c + 0x48, 100, 2);
        first[0xc14] = 1;
        put(first, 4, 36);
        put(first, 8, 195165);
        for (int c = 0; c < 10; ++c)
            put(omega, 0x4a4 + size_t(c) * 0x4c + 0x48, 1, 2);
        omega[0x1546] = omega[0x1547] = omega[0x1548] = 1;
        omega[0x24 + 0x1004 / 8] |= 1 << (0x1004 % 8);
        saveBinary(root / "PCSG00497/SAVEDATA0001.bin", first);
        saveBinary(root / "PCSG00499/SAVEDATA0011.bin", omega);
        write(root / "PCSG00499/SAVEDATA0012.bin", "broken suspend");
        put(second, 0x5f0, 1);
        put(second, 0x5f4, 2);
        put(sys, 0x80, 2);
        saveBinary(root / "PCSG00498/SAVEDATA0020.bin", sys);
        saveBinary(root / "PCSG00498/SAVEDATA0021.bin", second);
        const std::string json =
            R"({"flags":[5],"vipTime":1,"vipTime":2,"name":"\u65e5\u672c\u8a9e \ud83d\ude00","savedata":{"main_parties":[1,2,3,4,5],"field":{"nDungeonNum":9,"nAreaNum":1,"vPosition":[1,2,3],"qRotation":[0,0,0,1]}},"profile":{"teamLevel":139}})";
        for (bool compressed : {false, true}) {
            Bytes b = encoded(json, compressed);
            b.insert(b.end(), {'o', 'l', 'd'}); // stale tail from the original writer is outside its payload
            check(cr3Document(b) == json, "CR3 encoding or payload boundary");
            check(JsonParser(cr3Document(b)).parse()["vipTime"].n() == 2, "Original duplicate JSON fields");
            b.resize(12);
            rejects([&] { cr3Document(b); });
        }
        const Bytes third = encoded(json, true);
        write(root / "PCSG00457/SAVEDATA0031.bin", std::string(third.begin(), third.end()));
        check(prepare(root.u8string(), "cr1").files.at("save1.dat").find("play 129795.165") != std::string::npos,
              "Completed hours lost");
        auto op = prepare(root.u8string(), "omega");
        check(op.slots == 2 && op.warnings.size() == 1, "Optional bad suspend must be skipped");
        check(op.files.at("save1.dat").find("noencounters 1 0 0 0") != std::string::npos, "Omega encounter switch");
        check(op.files.at("save1.dat").find("scenario_genes 1") != std::string::npos, "Omega local genes");
        auto sp = prepare((root / "PCSG00498").u8string(), "cr2");
        check(sp.files.at("system.txt").find("options 2 0 0 0 0") != std::string::npos, "CR2 Vita system options");
        check(sp.files.at("cont.txt") == sp.files.at("save1.txt"), "Manual fallback without suspend");
        check(prepare(root.u8string(), "cr3").files.at("save1.txt").find("area d0502") != std::string::npos,
              "CR3 dungeon mapping");
        for (const std::string game : {"cr1", "omega", "cr2", "cr3"}) {
            const fs::path dest = root / fs::u8path(game + "-profile-\xc3\xa9");
            fs::create_directory(dest);
            const auto plan = prepare(root.u8string(), game);
            for (const auto &[name, data] : plan.files) {
                (void)data;
                write(dest / name, "previous " + name);
            }
            write(dest / "settings.ini", "keep settings");
            Session ui;
            ui.game = game;
            ui.prepareFolder(root.u8string());
            check(ui.state == Session::Confirm && ui.focus == 1, "Confirmation must default to No");
            ui.answer(false, dest.u8string());
            check(!ui.active(), "Cancel must close confirmation");
            for (const auto &[name, data] : plan.files) {
                (void)data;
                check(content(dest / name) == "previous " + name, "Cancel modified saves");
            }
            ui.prepareFolder(root.u8string());
            ui.answer(true, dest.u8string());
            check(ui.state == Session::Result && ui.succeeded, "Import result");
            fs::path backup;
            for (const auto &f : fs::directory_iterator(dest))
                if (f.path().filename().u8string().find("vita-backup-") == 0)
                    backup = f.path();
            check(!backup.empty(), "Missing backup");
            for (const auto &[name, data] : plan.files) {
                check(unstamped(content(dest / name)) == unstamped(data), "Incorrect installed save");
                check(content(backup / name) == "previous " + name, "Backup lost old save");
            }
            check(content(dest / "settings.ini") == "keep settings", "Unrelated profile file changed");
            ui.answer(false, dest.u8string());
            check(!ui.active(), "Result acknowledgement");
            ui.prepareFolder((root / "missing").u8string());
            check(ui.state == Session::Result && !ui.succeeded, "Invalid folder must give an error");
            std::cout << game << ": confirmation, cancel, import, backup, result, invalid folder passed\n";
        }
        // A destination conflict fails before the commit and preserves existing saves.
        const fs::path dest = root / "rollback";
        fs::create_directory(dest);
        write(dest / "save1.txt", "old");
        Plan bad;
        bad.files = {{"save1.txt", "new"}, {"save2.txt", "new2"}};
        fs::create_directory(dest / "save2.txt");
        rejects([&] { install(bad, dest.u8string()); });
        check(content(dest / "save1.txt") == "old", "Failed installation changed saves");
        bad.files = {{"../outside", "invalid"}};
        rejects([&] { install(bad, dest.u8string()); });
        check(!fs::exists(root / "outside"), "Output path escaped profile");
        // An import stopped after some files are in place (the app killed there): the next start finishes it
        // from the stage, the previous saves kept in the backup. A staged file not the one the marker records
        // is never put in place - nor anything else of it -, and the marker stays
        for (int stopAfter : {1, 2, 4}) {
            const fs::path cut = root / ("interrupted-" + std::to_string(stopAfter));
            fs::create_directory(cut);
            for (const char *name : {"save1.txt", "save2.txt", "save3.txt"})
                write(cut / name, std::string("old ") + name);
            installStopped(argv[0], cut, stopAfter);
            check(fs::exists(cut / kPending), "An interrupted import left no marker");
            const fs::path backup = only(cut, "vita-backup-"), stage = only(cut, ".vita-import-");
            check(!backup.empty() && !stage.empty(), "An interrupted import's backup and stage");
            check(content(cut / "save1.txt") == "new 1" && (stopAfter == 4 || content(cut / "save3.txt") == "old save3.txt"),
                  "The interruption came after the files asked for");
            const Resumed r = resume(cut.u8string());
            check(r.outcome == Resumed::Finished, "The next start didn't finish an interrupted import");
            for (const auto &[name, data] : interruptedPlan().files)
                check(content(cut / name) == data, "A finished import's file not the imported one");
            check(!fs::exists(cut / kPending) && !fs::exists(stage), "A finished import's marker or stage left");
            for (const char *name : {"save1.txt", "save2.txt", "save3.txt"})
                check(content(backup / name) == std::string("old ") + name, "A finished import's backup changed");
            check(resume(cut.u8string()).outcome == Resumed::None, "A finished import resumed again");
        }
        {
            const fs::path cut = root / "interrupted-bad-stage";
            fs::create_directory(cut);
            for (const char *name : {"save1.txt", "save2.txt", "save3.txt"})
                write(cut / name, std::string("old ") + name);
            installStopped(argv[0], cut, 1);
            const fs::path backup = only(cut, "vita-backup-"), stage = only(cut, ".vita-import-");
            check(!stage.empty(), "An interrupted import's stage");
            write(stage / "save3.txt", "new"); // (cut short: a stage written partly)
            check(resume(cut.u8string()).outcome == Resumed::Failed, "A partly staged file was taken");
            check(content(cut / "save2.txt") == "old save2.txt" && content(cut / "save3.txt") == "old save3.txt" &&
                      !fs::exists(cut / "vita-slot1.json"),
                  "An unfinishable import put files in place");
            check(fs::exists(cut / kPending) && content(backup / "save2.txt") == "old save2.txt",
                  "An unfinishable import's marker or backup removed");
            write(stage / "save3.txt", "old 3"); // (its size, other bytes)
            check(resume(cut.u8string()).outcome == Resumed::Failed && content(cut / "save2.txt") == "old save2.txt",
                  "A staged file of other bytes was taken");
            fs::remove(stage / "save3.txt");
            check(resume(cut.u8string()).outcome == Resumed::Failed, "A missing staged file was passed over");
            // (the desktop tool's marker: no stage named - left alone)
            const fs::path tool = root / "interrupted-tool";
            fs::create_directory(tool);
            write(tool / "save1.txt", "old");
            write(tool / kPending, "{\"backup\": null, \"outputs\": [\"save1.txt\"]}\n");
            check(resume(tool.u8string()).outcome == Resumed::Failed && fs::exists(tool / kPending) &&
                      content(tool / "save1.txt") == "old",
                  "The desktop tool's marker was acted on");
        }
        std::cout << "interrupted import: finished at the next start, refused from a bad stage passed\n";
        Bytes corrupt = read(root / "PCSG00497/SAVEDATA0001.bin");
        corrupt[100] ^= 1;
        write(root / "PCSG00497/SAVEDATA0001.bin", std::string(corrupt.begin(), corrupt.end()));
        rejects([&] { prepare(root.u8string(), "cr1"); });
        rejects([&] { JsonParser("{\"x\":\"\\ud800\"}").parse(); });
        // CR3 saves the converter refuses rather than narrowing or shifting: an item's counts past an int, an item
        // sheet's _id of no word or two, a map number past an int (4294967305 narrowed to 9), a position not numbers
        const std::string field = R"("savedata":{"main_parties":[1,2,3,4,5],"field":{"nDungeonNum":9,"nAreaNum":1,)";
        const std::string place = R"("vPosition":[1,2,3],"qRotation":[0,0,0,1]}},"profile":{"teamLevel":139})";
        auto cr3Save = [&](const std::string &extra, const std::string &f = "", const std::string &p = "") {
            const std::string json = "{\"flags\":[5]," + (f.empty() ? field : f) + (p.empty() ? place : p) + extra + "}";
            return thirdGame(JsonParser(json).parse());
        };
        check(cr3Save(R"(,"items":[{"masterId":105,"count":3}],"itemsheets":[{"_id":"sheet1","full":0,"items":[1]}])")
                      .find("cr3item 105 3") != std::string::npos,
              "A plain CR3 item and item sheet");
        rejects([&] { cr3Save(R"(,"items":[{"masterId":105,"count":2147483647},{"masterId":105,"count":1}])"); });
        rejects([&] { cr3Save(R"(,"itemsheets":[{"_id":"","full":0,"items":[1]}])"); });
        rejects([&] { cr3Save(R"(,"itemsheets":[{"_id":"a b","full":0,"items":[1]}])"); });
        rejects([&] { cr3Save("", R"("savedata":{"main_parties":[1,2,3,4,5],"field":{"nDungeonNum":4294967305,"nAreaNum":1,)"); });
        rejects([&] { cr3Save("", "", R"("vPosition":["1",2,3],"qRotation":[0,0,0,1]}},"profile":{"teamLevel":139})"); });
        // one node budget for the document: an object holding an array of a million numbers refused
        std::string big = "{\"flags\":[0";
        for (int k = 0; k < 1000000; ++k)
            big += ",0";
        big += "]}";
        rejects([&] { JsonParser(big).parse(); });
        rejects([&] { inflate("corrupt"); });
        check(read(root / "PCSG00457/SAVEDATA0031.bin") == third, "Source save changed");
#ifdef CR_HAVE_LIBARCHIVE
        { // Android's import: the export's folder packed as an archive
            const std::string save(third.begin(), third.end());
            const fs::path zipped = root / "export.zip", sevened = root / "export.7z", unpacked = root / "unpacked";
            pack(zipped, {{"../x/SAVEDATA0031.bin", "escaped"},
                          {"/abs/SAVEDATA0033.bin", "absolute"},
                          {"PCSG00457/notes.txt", "not a save"},
                          {"PCSG00457/SAVEDATA0031.bin.bak", "not a save"},
                          {"PCSG00457/SAVEDATA0032.bin", "/etc/passwd", true},
                          {"PCSG00457/SAVEDATA0031.bin", save}});
            fs::create_directory(unpacked);
            const auto names = unpackSaves(zipped.u8string(), unpacked.u8string());
            check(names == std::vector<std::string>{"SAVEDATA0031.bin"}, "Only the archive's saves unpacked");
            int files = 0;
            for (const auto &f : fs::directory_iterator(unpacked))
                files += f.path().filename() == "SAVEDATA0031.bin" ? 1 : 100;
            check(files == 1 && read(unpacked / "SAVEDATA0031.bin") == third, "Unpacked save flat and whole");
            check(!fs::exists(root / "x") && !fs::exists(root / "SAVEDATA0031.bin"), "Archive entry escaped its folder");
            pack(sevened, {{"SAVEDATA0031.bin", save}}, true);
            fs::remove_all(unpacked);
            fs::create_directory(unpacked);
            check(unpackSaves(sevened.u8string(), unpacked.u8string()).size() == 1 && read(unpacked / "SAVEDATA0031.bin") == third,
                  "A 7z export's save");

            const fs::path profile = root / "archive-profile";
            fs::create_directories(profile / ".vita-import-archive-stale");
            const Plan fromArchive = prepareArchive(zipped.u8string(), profile.u8string(), "cr3");
            check(fromArchive.slots == 1 && fromArchive.files.at("save1.txt").find("area d0502") != std::string::npos,
                  "Archive import prepared");
            check(leftovers(profile) == 0, "Archive import folder left behind");
            Session ui;
            ui.game = "cr3";
            ui.scratch = profile.u8string();
            ui.prepareArchivePick(sevened.u8string());
            check(ui.state == Session::Confirm && ui.plan.slots == 1, "Archive import confirmation");
            ui.cancel();
            const fs::path none = root / "none.zip", broken = root / "broken.zip", twice = root / "twice.zip", large = root / "large.zip";
            pack(none, {{"PCSG00457/notes.txt", "not a save"}});
            ui.prepareArchivePick(none.u8string());
            check(ui.state == Session::Result && ui.message.find("No gameplay saves") != std::string::npos, "Archive without saves");
            write(broken, "not an archive");
            ui.prepareArchivePick(broken.u8string());
            check(ui.state == Session::Result && ui.message.find("The archive can't be read") != std::string::npos, "Broken archive");
            ui.prepareArchivePick((root / "missing.zip").u8string());
            check(ui.state == Session::Result && !ui.succeeded, "Missing archive");
            check(leftovers(profile) == 0, "Failed archive import folder left behind");
            pack(twice, {{"a/SAVEDATA0031.bin", save}, {"b/SAVEDATA0031.bin", save}});
            rejects([&] { prepareArchive(twice.u8string(), profile.u8string(), "cr3"); });
            pack(large, {{"SAVEDATA0031.bin", std::string(9u << 20, '\0')}});
            rejects([&] { prepareArchive(large.u8string(), profile.u8string(), "cr3"); });
            // (what isn't a save, as decoded, bounded too: a small archive's gigabytes of padding before its save refused)
            const fs::path padded = root / "padded.7z";
            packPadded(padded, 1u << 20, save, true);
            fs::remove_all(unpacked);
            fs::create_directory(unpacked);
            check(unpackSaves(padded.u8string(), unpacked.u8string()).size() == 1, "A save after a MB of padding");
            packPadded(padded, (256u << 20) + 1, save, true);
            check(fs::file_size(padded) < (1u << 20), "the padded 7z is small");
            rejects([&] { prepareArchive(padded.u8string(), profile.u8string(), "cr3"); });
            check(leftovers(profile) == 0, "Refused archive import folder left behind");
            std::cout << "archive: saves only, flat, 7z, prepared, folder removed, refusals passed\n";
        }
#endif
        fs::remove_all(root);
        std::cout << "Native Vita import checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << " (fixtures: " << root.u8string() << ")\n";
        fs::remove_all(root);
        return 1;
    }
}
