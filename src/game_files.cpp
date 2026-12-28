#include "game_files.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "alchemy/case_path.h"
#include "games.h"  // IdentifyXex
#include "hub_log.h"
#include "platform.h"
#include "wiiu_figures.h"  // WiiuFigures::ChangesIn
#include "xiso.h"

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

constexpr char kLanguageBackup[] = "archives/german_text_backup";
// The hashes stand behind the files, in lines a launcher from before 2026-12-27 takes for comments.
constexpr char kHashLine[] = "#sha256\t";

std::string Lower(std::string text) {
  for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

std::string Generic(const fs::path& p) {
  const std::u8string u8 = p.generic_u8string();
  return std::string(u8.begin(), u8.end());
}

fs::path FromGeneric(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

// Whether Imaginators' language import changed the file on purpose: its archives' backup
// (<name>.json, .disc.json, .platform.json) or its movies' (movies\<name>).
bool ChangedByLanguageImport(const fs::path& rom, const std::string& path) {
  const fs::path backup = rom / FromGeneric(kLanguageBackup);
  const fs::path name = FromGeneric(path).filename();
  std::error_code ec;
  for (const char* suffix : {".json", ".disc.json", ".platform.json"}) {
    if (fs::exists(backup / WithPathSuffix(name, suffix), ec)) return true;
  }
  return fs::exists(backup / "movies" / name, ec);
}

}  // namespace

bool WriteDiscFileList(const fs::path& rom, const std::vector<DiscFile>& files) {
  std::ofstream out(rom / kDiscFileList, std::ios::binary | std::ios::trunc);
  out << "# Skylanders: Core of Light: the disc's files as they were set up (path, size), for \"Check game files\"\n";
  for (const DiscFile& f : files) out << f.size << '\t' << f.path << '\n';
  for (const DiscFile& f : files) {
    if (!f.hash.empty()) out << kHashLine << f.hash << '\t' << f.path << '\n';
  }
  return bool(out);
}

GameFilesCheck CheckGameFiles(const fs::path& rom, const std::string& xex_sha256, const DiscList& list) {
  GameFilesCheck check;
  std::error_code ec;
  // default.xex: the supported disc's.
  {
    std::ifstream in(rom / "default.xex", std::ios::binary);
    const std::vector<char> xex((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!xex.empty()) {
      const XexId id = IdentifyXex(xex.data(), xex.size());
      check.xex_ok = XexInList(xex_sha256, id);
      if (check.xex_ok) check.disc = list.DiscOf(id.sha256);
    }
  }
  // What the Wii U figures option changed on purpose (ImaginatorsRecomp #19): empty when they aren't in.
  const WiiuFigures::Changes wiiu = WiiuFigures::ChangesIn(rom);
  std::vector<DiscFile> wanted;
  std::unordered_map<std::string, std::string> hashes;  // by path in lower case: what the import wrote
  {
    std::ifstream in(rom / kDiscFileList, std::ios::binary);
    check.had_list = bool(in);
    for (std::string line; std::getline(in, line);) {
      const std::string_view hash_line = kHashLine;
      if (line.rfind(hash_line, 0) == 0 && line.size() > hash_line.size() + kHashDigits + 1) {
        hashes[Lower(line.substr(hash_line.size() + kHashDigits + 1))] = line.substr(hash_line.size(), kHashDigits);
        continue;
      }
      const size_t tab = line.find('\t');
      if (line.empty() || line[0] == '#' || tab == std::string::npos) continue;
      wanted.push_back({line.substr(tab + 1), std::strtoull(line.c_str(), nullptr, 10), {}});
    }
  }
  if (check.disc >= 0) {
    // A disc the launcher knows: what is on it, whatever was written down here.
    wanted.clear();
    for (const DiscList::File* f : list.FilesOf(check.disc)) wanted.push_back({f->path, f->size, {}});
  }
  if (check.had_list || check.disc >= 0) {
    for (const auto& [path, size, unused] : wanted) {
      ++check.files;
      const fs::path file = skylanders::alchemy::ResolveCasePath(rom / FromGeneric(path));
      if (!fs::is_regular_file(file, ec)) {
        check.missing.push_back(path);
      } else if (fs::file_size(file, ec) != size && !ChangedByLanguageImport(rom, path) &&
                 !wiiu.Wrote(path, file)) {
        check.changed.push_back(path);
      }
    }
  } else if (check.xex_ok) {
    // A disc set up before there was a list: its default.xex is right, so the folder as it is now
    // becomes the list (the language import's backup and this list left out). With the Wii U figures
    // in, the disc's own sizes (the tool's kept copies) and without what the tool added.
    std::vector<DiscFile>& files = wanted;
    for (fs::recursive_directory_iterator it(rom, fs::directory_options::skip_permission_denied, ec), end; it != end;
         it.increment(ec)) {
      if (ec) break;
      const std::string path = Generic(it->path().lexically_relative(rom));
      if (it->is_directory(ec)) {
        // Not the disc's own files: the language import's backup, and the console's system update
        // (a disc import leaves it out).
        if (path == kLanguageBackup || XisoImage::InFolder(path, "$SystemUpdate")) it.disable_recursion_pending();
        continue;
      }
      if (!it->is_regular_file(ec) || path == kDiscFileList || path == kDiscCheckFile) continue;
      const WiiuFigures::Changes::File* changed = wiiu.Find(path);
      if (changed && changed->added) continue;
      uint64_t size = it->file_size(ec);
      if (changed) {
        std::error_code kept_ec;
        const uint64_t kept = fs::file_size(changed->original, kept_ec);
        if (!kept_ec) size = kept;
      }
      files.push_back({path, size, {}});
    }
    check.files = files.size();
    WriteDiscFileList(rom, files);
  }
  for (const DiscFile& f : wanted) {
    const auto hash = hashes.find(Lower(f.path));
    check.contents.push_back({f.path, hash == hashes.end() ? std::string() : hash->second});
  }
  if (!check.xex_ok && std::find(check.missing.begin(), check.missing.end(), "default.xex") == check.missing.end()) {
    // Not in the list's results yet (no list, or the list has it with the right size).
    if (!fs::is_regular_file(rom / "default.xex", ec)) {
      check.missing.insert(check.missing.begin(), "default.xex");
    } else if (std::find(check.changed.begin(), check.changed.end(), "default.xex") == check.changed.end()) {
      check.changed.insert(check.changed.begin(), "default.xex");
    }
  }
  HubLog("game files: " + Generic(rom) + ": " + std::to_string(check.files) + " files" +
         (check.disc >= 0 ? " (" + list.name(check.disc) + ")" : check.had_list ? "" : " (list made now)") + ", " +
         std::to_string(check.missing.size()) + " missing, " +
         std::to_string(check.changed.size()) + " changed, default.xex " + (check.xex_ok ? "right" : "wrong"));
  return check;
}

ContentsJob ContentsJobFor(const fs::path& rom, const GameFilesCheck& check, const DiscList& list) {
  ContentsJob job;
  job.rom = rom;
  job.files = check.contents;
  job.list = &list;
  job.disc = check.disc;
  job.replaced = [wiiu = WiiuFigures::ChangesIn(rom)](const std::string& path, const fs::path& file) {
    return wiiu.Wrote(path, file);
  };
  return job;
}

ContentsResult CompareWritten(const std::vector<DiscFile>& files, const DiscList& list, int disc, double seconds) {
  ContentsResult result;
  result.known = true;
  result.edition = list.name(disc);
  result.seconds = seconds;
  for (const DiscFile& f : files) {
    if (f.hash.empty()) continue;
    ++result.files;
    result.bytes += f.size;
    if (list.Look(f.path, f.hash, disc) != DiscList::Match::kThisDisc) result.damaged.push_back(f.path);
  }
  // As in CheckContents: a good part of the disc different is a pressing we don't have, not damage.
  if (result.files >= 20 && result.damaged.size() > result.files / 4) {
    result.unknown = result.damaged.size();
    result.damaged.clear();
    result.known = false;
    result.edition.clear();
  }
  return result;
}

void NoteContents(const fs::path& rom, const ContentsResult& result, const char* when) {
  const std::string line = std::string(when) + ": " + ContentsLine(result);
  if (result.damaged.empty()) {
    HubLog("disc contents: " + line);
  } else {
    HubWarn("disc contents: " + line);
  }
  if (result.stopped) return;
  const LocalDateTime t = NowLocalDateTime();
  char date[32];
  std::snprintf(date, sizeof(date), "%04d-%02d-%02d %02d:%02d ", t.year, t.month, t.day, t.hour, t.minute);
  std::ofstream(rom / kDiscCheckFile, std::ios::binary | std::ios::trunc) << date << line << '\n';
}

std::string NotedContents(const fs::path& rom) {
  std::ifstream in(rom / kDiscCheckFile, std::ios::binary);
  std::string line;
  std::getline(in, line);
  return line;
}

}  // namespace coreoflight
