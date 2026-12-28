#pragma once

// What the language import wrote down before it changed an archive (language_import.h; the same files as the ports'
// tools/add_language.py): {"size": <the archive's length>, "entries": [[<offset>, "<16 bytes as hex>"], ...]} per step, in
// archives\german_text_backup. With them an archive is what the disc had again: these entries back, cut to that length.
// Restore writes that; "Check game files" (disc_contents.h) reads an imported archive that way to compare it with the disc.

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace coreoflight {

struct ImportRecord {
  uint64_t size = 0;
  std::vector<std::pair<uint64_t, std::array<uint8_t, 16>>> entries;
  std::filesystem::path file;  // the record itself
};

bool ParseImportRecord(std::string_view json, ImportRecord& record);

// Every archive's records in the backup folder, the later steps first (their records start from a longer file), so an
// entry two steps changed ends up as the disc has it. `only_step`: that step's alone (<archive>.<step>.json).
std::map<std::string, std::vector<ImportRecord>> ReadImportRecords(const std::filesystem::path& backup,
                                                                   const std::string& only_step = {});

}  // namespace coreoflight
