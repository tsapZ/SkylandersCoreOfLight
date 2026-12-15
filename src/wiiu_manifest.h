#pragma once

// The manifest.json SkyP4tcher's converters keep in their backup folder (wiiu_figures.h; their install.py: Installer.put
// records each file before writing it, "path" relative to the game folder with '/', its SHA-256 before ("old": it was
// there, and a copy is in the backup folder under the same path) and after ("new", once written)). Read for
// "Check game files" (ImaginatorsRecomp #19: the files the Wii U figures option replaced looked wrong to it). Python's
// json.dumps output, so a reader for exactly that: the "files" array's objects and their string fields. No game data.

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace coreoflight {

struct WiiuChangedFile {
  std::string path;        // relative to the disc folder (rom\), '/' between folders
  bool added = false;      // not on the disc: the tool added it
  std::string new_sha256;  // what the tool wrote (lowercase hex); empty if the install stopped before writing it
  std::filesystem::path original;  // the disc's file kept by the tool (when not added)
};

// Adds the disc files ("rom/...") of one tool's manifest `text` to `files`; `backup` is that tool's backup folder. A
// file written twice stays one entry: whether the disc had it from the first, what is there now from the last.
void ParseWiiuManifest(std::string_view text, const std::filesystem::path& backup, std::vector<WiiuChangedFile>& files);

}  // namespace coreoflight
