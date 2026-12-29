#include "disc_contents.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <new>
#include <thread>
#include <utility>

#include "alchemy/case_path.h"
#include "archive_check.h"
#include "import_records.h"
#include "launcher_texts.h"
#include "sha256.h"

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

constexpr size_t kPart = size_t(4) << 20;
// An archive larger than this isn't taken into memory to be unpacked.
constexpr uint64_t kMostArchive = 512ull << 20;

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

// The next word of a line, up to a space.
std::string_view Word(std::string_view& line) {
  const size_t space = line.find(' ');
  const std::string_view word = line.substr(0, space);
  line = space == std::string_view::npos ? std::string_view{} : line.substr(space + 1);
  return word;
}

// The archive's bytes at `at`, as the disc had them (the language import's records, import_records.h).
void PutBack(const std::vector<ImportRecord>& records, uint64_t at, std::vector<char>& part, size_t size) {
  for (const ImportRecord& r : records) {
    for (const auto& [offset, entry] : r.entries) {
      for (size_t i = 0; i < entry.size(); ++i) {
        if (offset + i >= at && offset + i < at + size) part[size_t(offset + i - at)] = char(entry[i]);
      }
    }
  }
}

enum class ReadState { kRead, kUnreadable, kStopped };

// One file's hash as on the disc, and its bytes when it is an archive and `keep` is wanted.
ReadState HashFile(const fs::path& path, const std::vector<ImportRecord>* records, bool keep, std::string& hash,
                   std::vector<char>& kept, std::atomic<uint64_t>* done, const std::atomic<bool>* cancel) {
  kept.clear();
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) return ReadState::kUnreadable;
  const std::streamoff end = in.tellg();
  if (end < 0) return ReadState::kUnreadable;
  const uint64_t size = uint64_t(end);
  uint64_t disc_size = size;
  if (records) {
    for (const ImportRecord& r : *records) disc_size = std::min(disc_size, r.size);
  }
  in.seekg(0);
  Sha256 sha;
  std::vector<char> part(size_t(std::min<uint64_t>(size, kPart)));
  for (uint64_t at = 0; at < size;) {
    if (cancel && *cancel) return ReadState::kStopped;
    const size_t n = size_t(std::min<uint64_t>(size - at, part.size()));
    if (!in.read(part.data(), std::streamsize(n))) return ReadState::kUnreadable;
    if (at == 0) {
      keep = keep && size <= kMostArchive && LooksLikeArchive(reinterpret_cast<const uint8_t*>(part.data()), n);
      try {
        if (keep) kept.reserve(size_t(size));
      } catch (const std::bad_alloc&) {
        keep = false;  // too big for the memory that is left: only its hash then
      }
    }
    if (keep) kept.insert(kept.end(), part.begin(), part.begin() + std::ptrdiff_t(n));
    if (at < disc_size) {
      if (records) PutBack(*records, at, part, n);
      sha.Add(part.data(), size_t(std::min<uint64_t>(n, disc_size - at)));
    }
    at += n;
    if (done) *done += n;
  }
  hash = sha.Hex().substr(0, kHashDigits);
  return hash.empty() ? ReadState::kUnreadable : ReadState::kRead;
}

}  // namespace

DiscList::DiscList(std::string_view text) {
  while (!text.empty()) {
    const size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line[0] == '#') continue;
    const std::string_view first = Word(line);
    if (first == "disc") {
      Word(line);  // its number: the lines are in order
      const std::string_view xex = Word(line);
      discs_.push_back({std::string(xex), std::string(line)});
      continue;
    }
    File f;
    f.hash = std::string(first);
    f.size = std::strtoull(std::string(Word(line)).c_str(), nullptr, 10);
    f.discs = uint32_t(std::strtoul(std::string(Word(line)).c_str(), nullptr, 16));
    f.path = std::string(line);
    if (f.hash.size() != kHashDigits || f.path.empty()) continue;
    by_path_.emplace(Lower(f.path), files_.size());
    files_.push_back(std::move(f));
  }
}

int DiscList::DiscOf(std::string_view xex_sha256) const {
  for (size_t i = 0; i < discs_.size() && i < 32; ++i) {
    if (discs_[i].xex.size() == kHashDigits && xex_sha256.substr(0, kHashDigits) == discs_[i].xex) return int(i);
  }
  return -1;
}

std::vector<const DiscList::File*> DiscList::FilesOf(int disc) const {
  std::vector<const File*> out;
  if (disc < 0) return out;
  for (const File& f : files_) {
    if (f.discs >> disc & 1) out.push_back(&f);
  }
  return out;
}

DiscList::Match DiscList::Look(const std::string& path, const std::string& hash, int disc) const {
  Match match = Match::kDiffers;
  const auto [from, to] = by_path_.equal_range(Lower(path));
  for (auto it = from; it != to; ++it) {
    const File& f = files_[it->second];
    if (f.hash != hash) continue;
    if (disc >= 0 && (f.discs >> disc & 1)) return Match::kThisDisc;
    match = Match::kOtherDisc;
  }
  return match;
}

ContentsResult CheckContents(const ContentsJob& job, unsigned threads, std::atomic<uint64_t>* done,
                             const std::atomic<bool>* cancel) {
  static const DiscList kNone;
  const DiscList& list = job.list ? *job.list : kNone;
  const auto began = std::chrono::steady_clock::now();
  ContentsResult out;
  out.known = job.disc >= 0;
  if (out.known) out.edition = list.name(job.disc);
  std::map<std::string, std::vector<ImportRecord>> records;  // archive name in lower case -> its records
  for (auto& [name, steps] : ReadImportRecords(job.rom / "archives" / "german_text_backup")) {
    records[Lower(name)] = std::move(steps);
  }
  struct Bad {
    std::string path;
    bool broken;   // it can't be read, or it is an archive that doesn't unpack
    bool changed;  // not what the import wrote
    bool since_setup;
  };
  std::vector<Bad> bad;
  std::vector<char> kept;
  for (const ContentsFile& f : job.files) {
    if (cancel && *cancel) {
      out.stopped = true;
      break;
    }
    const fs::path file = skylanders::alchemy::ResolveCasePath(job.rom / FromUtf8(f.path));
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) continue;  // missing: said before this began
    ++out.files;
    const uint64_t size = fs::file_size(file, ec);
    if (!ec) out.bytes += size;
    const std::string lower = Lower(f.path);
    // An archive the language import changed is compared as the disc had it, a movie it replaced by the one it kept.
    const std::vector<ImportRecord>* steps = nullptr;
    fs::path read = file;
    if (lower.rfind("archives/", 0) == 0) {
      if (const auto it = records.find(lower.substr(9)); it != records.end()) steps = &it->second;
      const fs::path movie = job.rom / "archives" / "german_text_backup" / "movies" / file.filename();
      if (fs::is_regular_file(movie, ec)) read = movie;
    }
    std::string hash;
    const ReadState state = HashFile(read, steps, !out.known, hash, kept, done, cancel);
    if (state == ReadState::kStopped) {
      out.stopped = true;
      break;
    }
    if (state == ReadState::kUnreadable) {
      bad.push_back({f.path, true, false, !f.setup_hash.empty()});
      continue;
    }
    const DiscList::Match match = list.Look(f.path, hash, job.disc);
    if (match == DiscList::Match::kThisDisc || (!out.known && match == DiscList::Match::kOtherDisc)) continue;
    if (job.replaced && job.replaced(f.path, file)) {
      ++out.replaced;
      continue;
    }
    // Not as on a disc of ours. Whether an archive still unpacks doesn't need to know what should be in it.
    if (out.known) {
      std::string again;
      if (HashFile(file, nullptr, true, again, kept, nullptr, cancel) == ReadState::kStopped) {
        out.stopped = true;
        break;
      }
    }
    const ArchiveCheck archive =
        CheckArchive(reinterpret_cast<const uint8_t*>(kept.data()), kept.size(), threads, cancel);
    const bool broken = archive.archive && !archive.whole;
    // The hash of what the import wrote: the file is as it was then, or it isn't.
    const bool changed = !f.setup_hash.empty() && f.setup_hash != hash;
    // An archive the language import changed: when putting its entries back didn't give the disc's file, that can be the
    // records' fault (a tool of the player's in between). Then only a broken one counts.
    if (broken || (!steps && (changed || out.known))) {
      const bool was_right =
          changed && (!out.known || list.Look(f.path, f.setup_hash, job.disc) == DiscList::Match::kThisDisc);
      bad.push_back({f.path, broken, changed, was_right});
    } else if (steps || !archive.archive) {
      ++out.unknown;
    }
  }
  // Damage hits a file here and there. When a good part of the disc is different, it is a pressing we don't have whose
  // default.xex we know: nothing is called damaged for that alone.
  if (out.known && out.files >= 20 && bad.size() > out.files / 4) {
    const size_t before = bad.size();
    bad.erase(std::remove_if(bad.begin(), bad.end(), [](const Bad& b) { return !b.broken && !b.changed; }), bad.end());
    out.unknown += before - bad.size();
    out.known = false;
    out.edition.clear();
  }
  out.since_setup = !bad.empty() && std::all_of(bad.begin(), bad.end(), [](const Bad& b) { return b.since_setup; });
  for (Bad& b : bad) {
    out.broken += b.broken;
    out.damaged.push_back(std::move(b.path));
  }
  out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
  return out;
}

void ContentsCheck::Start(ContentsJob job) {
  if (running()) return;
  shared_ = std::make_shared<Shared>();
  std::thread([shared = shared_, job = std::move(job)] {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);  // the launcher's window goes first
#endif
    uint64_t total = 0;
    std::error_code ec;
    for (const ContentsFile& f : job.files) {
      const uint64_t size = fs::file_size(skylanders::alchemy::ResolveCasePath(job.rom / FromUtf8(f.path)), ec);
      if (!ec) total += size;
    }
    shared->total = total;
    // Two of the processor's threads stay free for the launcher and what else runs.
    const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
    shared->result = CheckContents(job, cores > 3 ? std::min(cores - 2, 8u) : 1, &shared->done, &shared->cancel);
    shared->finished = true;
  }).detach();
}

float ContentsCheck::progress() const {
  if (!shared_ || !shared_->total.load()) return 0;
  return float(std::min(1.0, double(shared_->done.load()) / double(shared_->total.load())));
}

bool ContentsCheck::TakeResult(ContentsResult& result) {
  if (!shared_ || !shared_->finished || shared_->taken) return false;
  shared_->taken = true;
  result = std::move(shared_->result);
  return true;
}

namespace {

std::string Names(const std::vector<std::string>& paths, size_t most) {
  std::string out;
  for (size_t i = 0; i < paths.size() && i < most; ++i) out += (i ? ", " : "") + paths[i];
  if (paths.size() > most) out += ", ...";
  return out;
}

}  // namespace

std::string ContentsText(const ContentsResult& r, bool german, size_t most) {
  const std::string n = std::to_string(r.damaged.size()), all = std::to_string(r.files);
  const bool one = r.damaged.size() == 1;
  if (!r.damaged.empty()) {
    const std::string names = Names(r.damaged, most);
    if (r.since_setup) {
      return one ? texts::Fill(german ? "1 Datei des Spiels hat sich seit dem Einlesen ver\xC3\xA4ndert: %s. Lies die Disc noch einmal ein."
                                      : T("1 of the game's files has changed since the disc was added: %s. Add the disc again."),
                               {names})
                 : texts::Fill(german ? "%s Dateien des Spiels haben sich seit dem Einlesen ver\xC3\xA4ndert: %s. Lies die Disc noch einmal ein."
                                      : T("%s of the game's files have changed since the disc was added: %s. Add the disc again."),
                               {n, names});
    }
    const std::string text =
        one ? texts::Fill(german ? "1 Datei deiner Disc-Kopie ist besch\xC3\xA4" "digt: %s. Kopiere die Disc noch einmal und lies die neue Kopie ein."
                                 : T("1 file of your disc copy is damaged: %s. Dump the disc again and add the new copy."),
                          {names})
            : texts::Fill(german ? "%s Dateien deiner Disc-Kopie sind besch\xC3\xA4" "digt: %s. Kopiere die Disc noch einmal und lies die neue Kopie ein."
                                 : T("%s files of your disc copy are damaged: %s. Dump the disc again and add the new copy."),
                          {n, names});
    if (r.broken) return text;
    return text + (german ? " (Ein Mod, den du selbst eingebaut hast, kann auch der Grund sein.)"
                          : T(" (A mod you put in yourself can be the reason, too.)"));
  }
  if (r.known && !r.unknown) {
    return texts::Fill(german ? "Alles in Ordnung: %s Dateien, genau wie auf der Disc" : T("Everything's fine: %s files, exactly as on the disc"),
                       {all});
  }
  if (r.known) {
    return texts::Fill(german ? "Nichts Besch\xC3\xA4" "digtes gefunden (%s Dateien)" : T("Found nothing damaged (%s files)"), {all});
  }
  return texts::Fill(german ? "Nichts Besch\xC3\xA4" "digtes gefunden (%s Dateien). Deine Ausgabe der Disc kennt Core of Light nicht genau, "
                              "kleine Sch\xC3\xA4" "den fallen dabei nicht immer auf."
                            : T("Found nothing damaged (%s files). Core of Light doesn't know your edition of the disc exactly, so it can "
                                "miss small damage."),
                     {all});
}

std::string ContentsLine(const ContentsResult& r) {
  char head[200];
  std::snprintf(head, sizeof(head), "%zu files, %.1f GB in %.0f s, %s%s", r.files, double(r.bytes) / 1e9, r.seconds,
                r.known ? "compared with the edition " : "no list for this edition", r.known ? r.edition.c_str() : "");
  std::string out = head;
  if (r.replaced) out += ", " + std::to_string(r.replaced) + " replaced by an option";
  if (r.unknown) out += ", " + std::to_string(r.unknown) + " could not be compared";
  if (r.stopped) out += ", stopped";
  if (r.damaged.empty()) return out + (r.stopped ? "" : ": nothing damaged");
  return out + ": " + std::to_string(r.damaged.size()) + (r.since_setup ? " CHANGED since the setup: " : " DAMAGED: ") +
         Names(r.damaged, 40) + (r.broken ? " (" + std::to_string(r.broken) + " can't be read or unpacked)" : "");
}

}  // namespace coreoflight
