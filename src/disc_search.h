#pragma once

// Looking for the owner's discs (disc_search.cpp): every .iso of 100 MB and more, every folder
// with a default.xex in it (an unpacked disc) and every game installed on an Xbox 360 (a package
// file with its .data folder, xiso.h) in Downloads, Desktop and Documents (four folder
// levels down) and on the fixed and removable drives (two levels), each read like a disc being set
// up: its default.xex, known by its SHA-256. On a thread of its own; the file browser's "Discs
// suchen" (Y) and the first-run setup use it.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "xiso.h"

namespace coreoflight {

// A disc the search found: the game (an index of AllGames(), -1 for another disc or another
// version of one of them) and the disc (an ISO or the folder of an unpacked one); `languages`:
// Imaginators' PS3 disc, which brings its languages (language_import.h) rather than being set up;
// `bytes`: its files without its system update, for the setup's room.
struct FoundDisc {
  int game;
  std::filesystem::path disc;
  bool languages = false;
  uint64_t bytes = 0;
  bool unreadable = false;  // a disc chosen by hand that couldn't be read (no default.xex)
  NotADisc why = NotADisc::kOther;  // then: what it is instead
  uint32_t title_id = 0;  // of a disc that was read
};

struct DiscSearch {
  std::atomic<bool> stop{false}, done{false};
  std::atomic<int> folders{0}, isos{0}, unpacked{0};
  std::mutex mutex;
  std::vector<FoundDisc> found;
};

// Starts a search; `stop` ends it early, `done` says it has finished.
std::shared_ptr<DiscSearch> StartDiscSearch();
// The same over the given folders only, each `depth` folder levels down (the setup's look next to
// a disc chosen by hand: its folder and the one above). `discs` are read first, before the
// folders look at them, so a disc chosen by hand is inspected once, on this worker rather than the
// UI's thread; one that can't be read comes back with `unreadable` set.
std::shared_ptr<DiscSearch> StartDiscSearch(std::vector<std::pair<std::filesystem::path, int>> roots);
std::shared_ptr<DiscSearch> StartDiscSearch(std::vector<std::pair<std::filesystem::path, int>> roots,
                                            std::vector<std::filesystem::path> discs);

}  // namespace coreoflight
