#pragma once

// Small text files that must never end up half written (settings_file.cpp): read whole or not at all, replaced through a
// new file beside them. The settings files of the games and of the launcher, and the game modes' files. Only the
// standard library, so tests/settings_file_test.cpp needs nothing else.

#include <filesystem>
#include <optional>
#include <string>

namespace coreoflight {

// The whole file, or nothing when it isn't there or can't be read to its end.
std::optional<std::string> ReadFileText(const std::filesystem::path& path);

// Writes `text` into <path>.new, onto the disk, and puts that in the file's place: a full disk or a power cut leaves the
// old file whole. Makes the folder when it isn't there. A link stays a link (the file it points to is replaced), a
// write-protected file stays as it is (false).
bool ReplaceFileText(const std::filesystem::path& path, const std::string& text);

// Writes one setting into a TOML settings file without touching the rest of it: replaces the line of `name`, or adds it
// under its [category] header, or adds the header at the end (as the games' own menu does, skylanders-portal
// settings_file.cpp). `type` decides the quoting. All other lines, their order and their line ends stay. A file that ends
// in .ini is a 3DS game's (ds3_settings.h): plain "name=value" lines, on and off as 1 and 0, no headers; made with its
// folder when it isn't there yet.
// False with the file as it was: it is there but can't be read, can't be replaced, or `value` is none. An empty value is
// one only for a "string" in TOML (the window size's "Automatic", written as "").
bool WriteGameSetting(const std::filesystem::path& file, const std::string& category, const std::string& name,
                      const std::string& type, const std::string& value);

}  // namespace coreoflight
