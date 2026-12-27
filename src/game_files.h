#pragma once

// "Check game files" in a game's settings (#41, game_files.cpp): whether the disc in its rom folder
// is all there. A disc import leaves the list of the files it wrote, with their sizes, in the rom
// folder ("Core of Light disc files.txt"); the check compares the folder with it. A disc set up
// before there was a list is checked by its default.xex (the SHA-256 its repository pins), and the
// list is made from the folder then, for the next check. Files Imaginators' language import
// changed on purpose (language_import.h, their backup in archives\german_text_backup) only have to
// be there, whatever their size; so do the files the Wii U figures option replaced, as long as they are
// what it wrote (wiiu_figures.h, WiiuFigures::Changes).
//
// For a disc edition the launcher has a list of (disc_contents.h), that list says what has to be there instead of the
// folder's own. After names and sizes the files' contents are compared (ContentsJobFor, a ContentsCheck).

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "disc_contents.h"

namespace coreoflight {

inline constexpr char kDiscFileList[] = "Core of Light disc files.txt";
// What the last look at the contents found, one line, for the problem report.
inline constexpr char kDiscCheckFile[] = "Core of Light disc check.txt";

struct DiscFile {
  std::string path;  // '/' between folders
  uint64_t size = 0;
  std::string hash;  // the first kHashDigits of its SHA-256, or empty
};

// The list of a disc's files, into the rom folder.
bool WriteDiscFileList(const std::filesystem::path& rom, const std::vector<DiscFile>& files);

struct GameFilesCheck {
  bool had_list = false;   // the disc import's list was there (else the list was made now)
  bool xex_ok = false;     // default.xex is there and is the supported disc's
  size_t files = 0;        // files checked
  std::vector<std::string> missing, changed;  // paths in the rom folder
  int disc = -1;                              // the edition in the launcher's list, or -1
  std::vector<ContentsFile> contents;         // what there is to compare
  bool ok() const { return xex_ok && missing.empty() && changed.empty(); }
};

// Names and sizes. `xex_sha256`: the game's supported default.xex hashes (games.h Game::xex_sha256, comma separated);
// `list`: the launcher's for this game (DiscListFor).
GameFilesCheck CheckGameFiles(const std::filesystem::path& rom, const std::string& xex_sha256, const DiscList& list);
// The contents of the files that check found, as a job for CheckContents or a ContentsCheck.
ContentsJob ContentsJobFor(const std::filesystem::path& rom, const GameFilesCheck& check, const DiscList& list);

// The same for files that were hashed while they were written: against edition `disc` of `list`.
ContentsResult CompareWritten(const std::vector<DiscFile>& files, const DiscList& list, int disc, double seconds);

// The result into the log and into the rom folder; the folder's, for a report (empty: never looked).
void NoteContents(const std::filesystem::path& rom, const ContentsResult& result, const char* when);
std::string NotedContents(const std::filesystem::path& rom);

}  // namespace coreoflight
