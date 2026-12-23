#pragma once
// A Vita3K texture pack as it was downloaded - a .zip, .7z or .rar of its .dds files -, read for the converter
// (assets/vita3k_pack.hpp) through libarchive where the build has it: platform/vita3k_pack_archive.cpp. Without it,
// packArchiveOpener() opens nothing and says so (the pack is converted from its files unpacked into the folder).
#include "assets/vita3k_pack.hpp"

namespace cr3::vita3k {
// The reader for Options::openArchive. Bounds, as the Vita save import's (platform/vita_import_archive.cpp): only
// regular files ending in .dds, inside the archive's folder (no absolute path, drive or ".."), no links; an entry
// past kMaxPackEntry is an unreadable pack file, not read; past kMaxPackEntries .dds entries the archive is refused.
// A damaged archive is an error, never more
constexpr uint64_t kMaxPackEntry = 8192ull * 8192 * 4 + 4096; // (the largest picture's .dds, uncompressed RGBA)
constexpr size_t kMaxPackEntries = 200000;
ArchiveOpener packArchiveOpener();
// does this build read archives
bool packArchivesSupported();
} // namespace cr3::vita3k
