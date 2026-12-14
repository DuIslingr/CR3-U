#pragma once
// A release's files around its archive. `--data` may be a folder: the Android release's
// main.<version>.com.square_enix.chaosrings3gp.obb (an MDB1 archive itself) or a CRDB.*.mvgl in
// it. The Android release keeps what the archive lacks in its APK, beside the OBB: the maps'
// table in lib/armeabi-v7a/libChaosRings2.so, the fonts as assets/00000 (Bold) and 00001
// (Regular) - read out of the APK (a zip), or from an unpacked copy of it.

#include <cstdint>
#include <string>
#include <vector>

#include "assets/maptable.hpp"

namespace cr3 {

// the archive `path` names: itself, or the one in that folder (the OBB first) - or in the
// release's own place under it: a Vita copy's PCSG00498 folder (CR3/resources/CRDB.psp2.mvgl, or
// its CR3 folder), an unpacked .ipa (Payload/ChaosRings3_FINAL_ENG.app/CRDB.ios.mvgl)
std::string resolveArchive(const std::string& path);

// With no --data: CR3_DATA, else the first copy found in one of `places` (the game folders: beside
// the executable, the .app or the AppImage, the working directory) - its vita/, then android/, then
// ios/ (Database::open finds the release however deep in it: vita/PCSG00500,
// ios/Payload/ChaosRings3_FINAL_ENG.app); then the older places: ipad/, a release's own folder
// there (PCSG00500, PCSG00457, ChaosRings3_FINAL_ENG.app, Payload, data). Empty: none found. The
// layout is the same in all four ports (CR1:U's platform/paths.hpp)
std::string defaultArchive(const std::vector<std::string>& places);
std::string defaultArchive(const std::string& baseDir);

// a zip's entry (stored, or deflated: with zlib)
bool readZipEntry(const std::string& zip, const std::string& name, std::vector<uint8_t>& out, std::string* error = nullptr);

// An .apks / .xapk's deflated APK unpacked into unpacked/ beside it, or a bundle's deflated asset pack into
// assetpacks/ (Database::open's), taken as the bundle member it is to be only when its size and its stamp (<copy>.stamp: the bundle's file name, the
// member's CRC-32 from the bundle's central directory, its compressed and uncompressed sizes) match that
// member - the 2.3 GB copy not read on every start. A copy with no stamp, or another's, is CRC-checked
// once: stamped if it is that member, refused if not (to be unpacked again). stampUnpackedCopy: the stamp
// written (whole or not at all) after a successful unpacking; an unpacking removes the old copy's stamp before its
// bytes take the copy's place
bool unpackedCopyMatches(const std::string& copy, const std::string& bundle, uint32_t crc, uint64_t packed, uint64_t size);
bool stampUnpackedCopy(const std::string& copy, const std::string& bundle, uint32_t crc, uint64_t packed, uint64_t size);
// Where in unpacked/ a bundle's deflated APK `member` goes (`members`: all the bundle's names): its file name - or, when
// another APK of the bundle has that file name too (a/base.apk, b/base.apk), its path in the bundle, so each has a copy of
// its own. "" when that path would leave unpacked/ (a "..", "." or empty part, a drive)
std::string unpackedApkName(const std::string& member, const std::vector<std::string>& members);

// `name` (a path inside the APK) of the Android release beside `archivePath`: from an unpacked
// APK in its folder (the file itself, or under extracted/), else from the game's APK or split
// bundle in the release directory. `from`: where it was found
bool androidFile(const std::string& archivePath, const std::string& name, std::vector<uint8_t>& out, std::string* from = nullptr);

// The maps' table for the archive's release: `binary` if given, else the iPad's executable or
// the Vita's eboot.bin beside the archive (mapTableCandidates), else the Android release's library
bool releaseMapTable(const std::string& archivePath, const std::string& binary, std::vector<MapInfo>& table,
                     std::string* from = nullptr);

// The staff roll's lines (StaffrollMenu::AllTextTextureGeneration's table: 544 strings, then the
// four endings' figure names end2_BG, end1_BG, end3_BG, end4_BG) from the release's executable -
// found by those four names' pointers, whatever the executable's layout; false: not found
bool releaseStaffRoll(const std::string& archivePath, const std::string& binary, std::vector<std::string>& lines,
                      std::string figures[4] = nullptr);

} // namespace cr3
