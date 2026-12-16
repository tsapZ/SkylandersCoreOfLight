#pragma once

// Imaginators in another language, from the player's own PS3 disc of the game (the owner's wish,
// 2026-10-25: "nur die PS3-ISO einbinden, der Hub holt sich die Sprachpakete"). The European Xbox
// 360 disc that the port is built for only has Spanish and Italian (another European one French and
// Dutch, Core of Light #82: there French takes the place Spanish has below, and the movies stay, as
// their spoken tracks are known for the Spanish / Italian disc only); the European PS3 disc has ten
// languages. The PS3 disc's archives are the same as the 360's (same paths, same IGA format,
// big-endian), only their platform data differs, so the text, the voices and the movies' spoken
// track can be taken from it, as ImaginatorsRecomp's tools/add_language.py does (this is a C++ port
// of it, so nobody needs Python):
//
//   - text: every 360 archive with Spanish text (`*_es.lng`) gets the PS3 twin's files of the
//     language appended (stored), and its Spanish entries are pointed at them (IGZ platform word
//     6 -> 5). The game falls back to Spanish when its language isn't on the disc, so it shows the
//     imported one;
//   - the licence: the 360 disc has it in every language already (softwareLicense.pak);
//   - the 360's own texts (xenonPlatformStrings_es.lng: title screen, save slots, Xbox Live), which
//     the PS3 disc has as ps3/pcPlatformStrings: a copy made by key where the discs' Spanish agree,
//     a few written here;
//   - the voices (`<bank>_es.pak`): the PS3 banks are MP3, which this game's FMOD can play;
//   - the movies' spoken track (Bink 2, the same audio packets on both discs).
//
// Everything changed can be undone: before an archive is touched, its length and its original
// table of contents entries go into rom\archives\german_text_backup\ (the same files as the Python
// tool, so either can undo the other's run), the original movies into its movies\ folder.
//
// The PS3 disc is read straight from its .iso (its ISO 9660 directory; the image also has UDF),
// or from a folder with its PS3_GAME\USRDIR (or that folder's archives) unpacked.

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace coreoflight {

// Whether `source` (an .iso or a folder) is a PS3 disc of Imaginators.
bool IsImaginatorsPs3Disc(const std::filesystem::path& source);
// Whether `source` (an Xbox 360 .iso or an unpacked folder) is an Xbox 360 disc of SuperChargers,
// and which of the six languages it has ("en", "fr", ...: its voice banks' suffixes).
bool IsSuperChargersDisc(const std::filesystem::path& source, std::vector<std::string>* languages = nullptr);
// The languages of SuperChargers' installed disc folder (`rom`): its two ("es", "it" or "en", "de").
std::vector<std::string> SuperChargersInstallLanguages(const std::filesystem::path& rom);
// The languages of Imaginators' installed disc folder (`rom`), from the same suffixes: "es", "it" on the
// European Spanish / Italian disc; empty when none is found (a disc whose banks carry no language suffix).
std::vector<std::string> ImaginatorsInstallLanguages(const std::filesystem::path& rom);
// The install's language whose place an import into `rom` took ("es"), empty if none (or Imaginators').
std::string ImportedPlace(const std::filesystem::path& rom);
// Whether the file is a PS3 disc image of any game (its volume is "PS3VOLUME").
bool IsPs3Disc(const std::filesystem::path& iso);

// The language imported into Imaginators' disc folder (`rom`): "en", "de", "?" for an import
// without a note (the Python tool's, or one that didn't finish), empty when the disc is as it came.
std::string ImportedLanguage(const std::filesystem::path& rom);
// Bowser's and Donkey Kong's texts (the Wii U figures, Core of Light #124) in the language imported into Imaginators'
// `rom`, from the Wii U files of that language the Wii U figures brought along (WiiuFigures keeps them): how many now
// show it. UndoWiiuText takes that back (before the Wii U figures are converted again or taken out); false when an
// archive couldn't be written (the game running).
int PointWiiuTextAtImport(const std::filesystem::path& rom);
bool UndoWiiuText(const std::filesystem::path& rom);
// The title update's own package list (ImaginatorsRecomp #19, package_list.h): while the Wii U figures are in `rom`,
// update\archives\update.pak beside it gets the entries of rom's list it lacks, else the update's game leaves the Wii U
// characters' files unloaded and refuses their figures; without the Wii U figures it is put back. Run after the Wii U
// figures go in or out and before SuperChargers or Imaginators starts (an update set up later). The entries added (0:
// nothing to do), -1 when an archive couldn't be read or written (the game running). UndoWiiuUpdateList puts the
// update's own list back (before the Wii U figures are converted again); false when it couldn't be written.
int SyncWiiuUpdateList(const std::filesystem::path& rom);
bool UndoWiiuUpdateList(const std::filesystem::path& rom);

class LanguageImport {
 public:
  // The languages offered: their code ("en"), their own name ("Deutsch"), English and German names.
  struct Language {
    const char* code;
    const char* own;
    const char* name_en;
    const char* name_de;
  };
  static const Language* Languages(size_t* count);
  // SuperChargers' six (en, de, es, it, fr, nl), the same layout.
  static const Language* SuperChargersLanguages(size_t* count);

  // Starts on a thread of its own: `source` the PS3 disc (.iso or folder), `rom` the installed
  // Imaginators' disc folder, in place of its Spanish (or French on the French / Dutch disc). An
  // earlier import of another language is undone first.
  void Start(const std::filesystem::path& source, const std::filesystem::path& rom, const std::string& language,
             bool german);
  // SuperChargers (Core of Light #77): `language` from another Xbox 360 disc of the game (`source`,
  // its .iso or unpacked folder) in place of one of the install's two languages: Spanish if it has
  // it, else its other one (`ImportedPlace` says which; the game's F4 > Game > Language picks it by
  // that name). Text, the licence, the voices and the story movies, as SuperChargersRecomp's
  // tools/add_language.py --xbox360 --movies does. An earlier import is undone first.
  void StartSuperChargers(const std::filesystem::path& source, const std::filesystem::path& rom,
                          const std::string& language, bool german);
  // Undoes every import into `rom` (also on a thread of its own); `game` names it in the summary.
  void StartRestore(const std::filesystem::path& rom, bool german, const char* game = "Imaginators");
  bool running() const { return shared_ && !shared_->done; }
  // How far it is, 0..1, and what it does now (for the note at the bottom right).
  float progress() const { return shared_ ? shared_->progress.load() : 0.0f; }
  std::string step() const;
  // What came of it, once, when it is done; else empty.
  std::string TakeSummary();

 private:
  struct Shared {
    std::atomic<bool> done{false};
    std::atomic<float> progress{0.0f};
    std::mutex mutex;
    std::string step;
    std::string summary;
    bool taken = false;
  };
  std::shared_ptr<Shared> shared_;
};

}  // namespace coreoflight
