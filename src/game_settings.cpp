#include "game_settings.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <thread>
#include <utility>

#include "games.h"
#include "hub_settings.h"
#include "plain_errors.h"
#include "platform.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

// The little JSON the games write (settings_schema.h): objects, arrays, strings, true / false.
struct JsonMember;
struct Json {
  enum class Kind { kNull, kBool, kNumber, kString, kArray, kObject } kind = Kind::kNull;
  bool b = false;
  double number = 0;
  std::string text;
  std::vector<Json> items;
  std::vector<JsonMember> members;

  Json();
  ~Json();
  Json(const Json&);
  Json(Json&&) noexcept;
  Json& operator=(const Json&);
  Json& operator=(Json&&) noexcept;

  const Json* Get(const std::string& key) const;
  std::string Str(const std::string& key) const;
  bool Bool(const std::string& key) const;
};
struct JsonMember {
  std::string first;
  Json second;
};
Json::Json() = default;
Json::~Json() = default;
Json::Json(const Json&) = default;
Json::Json(Json&&) noexcept = default;
Json& Json::operator=(const Json&) = default;
Json& Json::operator=(Json&&) noexcept = default;
const Json* Json::Get(const std::string& key) const {
  for (const auto& [k, v] : members) {
    if (k == key) return &v;
  }
  return nullptr;
}
std::string Json::Str(const std::string& key) const {
  const Json* v = Get(key);
  return v && v->kind == Kind::kString ? v->text : std::string();
}
bool Json::Bool(const std::string& key) const {
  const Json* v = Get(key);
  return v && v->kind == Kind::kBool && v->b;
}

class Parser {
 public:
  explicit Parser(const std::string& s) : s_(s) {}

  std::optional<Json> Parse() {
    auto v = Value();
    Skip();
    if (!v || pos_ != s_.size()) return std::nullopt;
    return v;
  }

 private:
  void Skip() {
    while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\n' || s_[pos_] == '\r' || s_[pos_] == '\t')) {
      ++pos_;
    }
  }
  bool Eat(char c) {
    Skip();
    if (pos_ < s_.size() && s_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }
  bool Word(const char* w) {
    const std::string_view word(w);
    if (s_.compare(pos_, word.size(), word) != 0) return false;
    pos_ += word.size();
    return true;
  }
  std::optional<std::string> String() {
    if (!Eat('"')) return std::nullopt;
    std::string out;
    while (pos_ < s_.size()) {
      const char c = s_[pos_++];
      if (c == '"') return out;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (pos_ >= s_.size()) return std::nullopt;
      const char e = s_[pos_++];
      switch (e) {
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          // Only control characters come escaped (the games write UTF-8 as it is).
          if (pos_ + 4 > s_.size()) return std::nullopt;
          const unsigned code = unsigned(std::strtoul(s_.substr(pos_, 4).c_str(), nullptr, 16));
          pos_ += 4;
          if (code < 0x80) out += char(code);
          break;
        }
        default: out += e; break;  // \" \\ \/
      }
    }
    return std::nullopt;
  }
  std::optional<Json> Value() {
    Skip();
    if (pos_ >= s_.size()) return std::nullopt;
    Json v;
    const char c = s_[pos_];
    if (c == '"') {
      auto text = String();
      if (!text) return std::nullopt;
      v.kind = Json::Kind::kString;
      v.text = std::move(*text);
    } else if (c == '{') {
      ++pos_;
      v.kind = Json::Kind::kObject;
      if (Eat('}')) return v;
      do {
        auto key = String();
        if (!key || !Eat(':')) return std::nullopt;
        auto item = Value();
        if (!item) return std::nullopt;
        v.members.push_back({std::move(*key), std::move(*item)});
      } while (Eat(','));
      if (!Eat('}')) return std::nullopt;
    } else if (c == '[') {
      ++pos_;
      v.kind = Json::Kind::kArray;
      if (Eat(']')) return v;
      do {
        auto item = Value();
        if (!item) return std::nullopt;
        v.items.push_back(std::move(*item));
      } while (Eat(','));
      if (!Eat(']')) return std::nullopt;
    } else if (Word("true")) {
      v.kind = Json::Kind::kBool;
      v.b = true;
    } else if (Word("false")) {
      v.kind = Json::Kind::kBool;
    } else if (Word("null")) {
    } else {
      char* end = nullptr;
      v.kind = Json::Kind::kNumber;
      v.number = std::strtod(s_.c_str() + pos_, &end);
      if (end == s_.c_str() + pos_) return std::nullopt;
      pos_ = size_t(end - s_.c_str());
    }
    return v;
  }

  const std::string& s_;
  size_t pos_ = 0;
};

fs::path Utf8Path(const std::string& s) {
  return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

// Whether a file contains `text` (read in pieces, overlapping by the text's length).
bool HasText(const fs::path& file, std::string_view text) {
  std::ifstream in(file, std::ios::binary);
  std::string buffer(size_t(4) << 20, '\0');
  size_t keep = 0;
  while (in) {
    in.read(buffer.data() + keep, std::streamsize(buffer.size() - keep));
    const size_t n = keep + size_t(in.gcount());
    if (std::string_view(buffer.data(), n).find(text) != std::string_view::npos) return true;
    keep = std::min(text.size(), n);
    std::copy(buffer.begin() + ptrdiff_t(n - keep), buffer.begin() + ptrdiff_t(n), buffer.begin());
  }
  return false;
}

std::shared_ptr<GameSettings> FromJson(const Json& root) {
  auto out = std::make_shared<GameSettings>();
  out->config_file = Utf8Path(root.Str("config_file"));
  out->headings = true;
  out->plain_picture = root.Bool("plain_picture");
  const Json* pages = root.Get("pages");
  if (!pages || out->config_file.empty()) return nullptr;
  for (const Json& p : pages->items) {
    GameSettingsPage page{p.Str("en"), p.Str("de"), {}};
    const Json* settings = p.Get("settings");
    if (!settings) continue;
    for (const Json& s : settings->items) {
      GameSetting g;
      g.cvar = s.Str("cvar");
      g.en = s.Str("en");
      g.de = s.Str("de");
      g.help_en = s.Str("help_en");
      g.help_de = s.Str("help_de");
      g.type = s.Str("type");
      g.category = s.Str("category");
      g.value = s.Bool("preset") ? s.Str("current") : s.Str("value");
      g.restart = s.Bool("restart");
      g.buttons = s.Bool("buttons");
      g.enabled_by = s.Str("enabled_by");
      // Games built before the schema named it: the keyboard's player means something only with
      // the keyboard on (a colleague's wish, 2026-10-23).
      if (g.enabled_by.empty() && g.cvar == "keyboard_player") g.enabled_by = "mnk_mode";
      g.shown_by = s.Str("shown_by");
      // Games built before the schema named it: what is greyed without "Show cheats" is a cheat, or about cheats.
      if (g.shown_by.empty() && g.enabled_by == "show_cheats") g.shown_by = g.enabled_by;
      if (const Json* options = s.Get("options")) {
        for (const Json& o : options->items) g.options.push_back({o.Str("value"), o.Str("en"), o.Str("de")});
      }
      if (const Json* presets = s.Get("presets")) {
        for (const auto& [option, list] : presets->members) {
          auto& assignments = g.presets[option];
          for (const Json& a : list.items) {
            if (a.items.size() < 4) continue;
            assignments.push_back({a.items[0].text, a.items[1].text, a.items[2].text, a.items[3].text});
          }
        }
      }
      // A row of the Mods page that can't be used says why in the library's English (plain_errors.h).
      for (const auto& [option, assignments] : g.presets) {
        if (assignments.empty() || assignments.front().cvar != "mods") continue;
        g.help_en = ModHelpText(g.help_en, false);
        g.help_de = ModHelpText(g.help_de, true);
        break;
      }
      if (g.cvar.empty() && g.presets.empty()) continue;
      page.settings.push_back(std::move(g));
    }
    if (!page.settings.empty()) out->pages.push_back(std::move(page));
  }
  return out->pages.empty() ? nullptr : out;
}

// Only the launcher's own rows for one game (OneGameRows), when the game can't tell its settings (an older build,
// a schema that didn't come in time): its imports stay reachable, as they were in the launcher's settings before
// 2026-12-17. Nothing to save there (buttons only), so no config_file.
std::shared_ptr<GameSettings> OwnRowsOnly(const std::string& key) {
  GameSettingsPage own = OneGameRows(key);
  if (own.settings.empty()) return nullptr;
  auto out = std::make_shared<GameSettings>();
  out->pages.push_back(std::move(own));
  return out;
}

std::shared_ptr<GameSettings> Load(const fs::path& exe, const fs::path& workdir, const std::string& key) {
  const fs::path dir = TempDir() / "CoreOfLight";
  std::error_code ec;
  fs::create_directories(dir, ec);
  const fs::path schema = dir / (key + "_settings.json");
  fs::remove(schema, ec);
  // A build from before --settings_schema would start the whole game instead: only an exe that
  // has the setting's name in it is asked.
  if (!HasText(exe, "settings_schema")) return OwnRowsOnly(key);
  void* process = SpawnProcess(exe, {"--settings_schema=" + PathUtf8(schema)}, workdir, true);
  if (!process) return OwnRowsOnly(key);
  // It quits by itself once it has written the file; a game too old for --settings_schema would
  // start for real, so it is stopped after a while.
  if (IsProcessRunning(process, 30000)) {
    TerminateAndCloseProcess(process);
  } else {
    CloseProcessHandle(process);
  }
  std::ifstream in(schema, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (text.empty()) return OwnRowsOnly(key);
  auto json = Parser(text).Parse();
  std::shared_ptr<GameSettings> out = json ? FromJson(*json) : nullptr;
  if (!out) return OwnRowsOnly(key);
  // A button of the launcher's own at the end of the graphics page: the game's shader cache ("Graphics cache") emptied
  // (the owner's wish, 2026-10-24, after a colleague saw a tinted picture following a graphics
  // change). LauncherUi deletes it; the game builds it again on its next start.
  GameSetting reset;
  reset.cvar = "reset_shader_cache";
  reset.en = "Graphics cache";
  reset.de = "Grafik-Cache";
  reset.help_en = "Worth a try when the picture shows errors after an update or after you changed a graphics "
                  "setting.\n"
                  "\n"
                  "The game keeps finished parts of its graphics from earlier starts. This deletes them, and the "
                  "next start makes them again: it stutters a little at first. Your saves stay.";
  reset.help_de = "Einen Versuch wert, wenn das Bild nach einem Update oder einer ge\xC3\xA4nderten "
                  "Grafikeinstellung Fehler zeigt.\n"
                  "\n"
                  "Das Spiel hebt fertige Teile seiner Grafik von fr\xC3\xBCheren Starts auf. Das hier l\xC3\xB6scht "
                  "sie, und der n\xC3\xA4" "chste Start baut sie neu: Am Anfang ruckelt es kurz. Deine "
                  "Spielst\xC3\xA4nde bleiben.";
  reset.type = "action";
  reset.options = {{"", "Clear", "Leeren"}};
  auto page = std::find_if(out->pages.begin(), out->pages.end(),
                           [](const GameSettingsPage& p) { return p.en == "Graphics"; });
  GameSettingsPage& graphics = page != out->pages.end() ? *page : out->pages.back();
  graphics.settings.push_back(std::move(reset));
  // One start with the console's picture, to find out where a wrong picture comes from (the owner, 2026-12-25). The game's
  // own row for it (F4 > Game) is only there without the launcher.
  if (out->plain_picture) {
    GameSetting plain;
    plain.cvar = "plain_picture";
    plain.en = "Try the plain picture";
    plain.de = "Schlichtes Bild testen";
    plain.help_en = "For a picture that looks wrong. Starts the game once without everything that makes it look better than "
                    "on the Xbox 360. Go back to the place: does it look right there?\n"
                    "\n"
                    "Write that into your report, it tells me where to look. Your settings stay as they are, and the next "
                    "start is as usual.";
    plain.help_de = "F\xC3\xBCr ein Bild, das falsch aussieht. Startet das Spiel einmal ohne alles, was es sch\xC3\xB6ner macht "
                    "als auf der Xbox 360. Geh zur selben Stelle und schau: Stimmt das Bild jetzt?\n"
                    "\n"
                    "Schreib das in deinen Bericht, dann wei\xC3\x9F ich, wo ich suchen muss. Deine Einstellungen bleiben, wie "
                    "sie sind, und der n\xC3\xA4" "chste Start ist wie immer.";
    plain.type = "action";
    plain.options = {{"", "Start", "Starten"}};
    graphics.settings.push_back(std::move(plain));
  }
  // And at the end of the first page: whether the game's disc is all there (game_files.h, #41).
  GameSetting check;
  check.cvar = "check_game_files";
  check.en = "Check game files";
  check.de = "Spieldateien pr\xC3\xBC" "fen";
  check.help_en = "Checks that all of the game's files from your disc are there and not damaged. It reads the whole game "
                  "once, from a hard disk that takes a minute or two. If something is wrong, you see what, and you can add "
                  "the disc again.\n"
                  "\n"
                  "Choose it again to stop.";
  check.help_de = "Pr\xC3\xBC" "ft, ob alle Dateien des Spiels von deiner Disc da und unbesch\xC3\xA4" "digt sind. Dazu wird "
                  "das ganze Spiel einmal gelesen, von einer Festplatte dauert das ein bis zwei Minuten. Stimmt etwas "
                  "nicht, siehst du, was, und kannst die Disc noch einmal einlesen.\n"
                  "\n"
                  "Noch einmal gew\xC3\xA4hlt h\xC3\xA4lt es an.";
  check.type = "action";
  check.options = {{"", "Check", "Pr\xC3\xBC" "fen"}};
  if (!out->pages.empty()) out->pages.front().settings.push_back(std::move(check));
  // The launcher's rows about this game alone (hub_settings.h; the owner, 2026-12-17: they were in the launcher's own settings).
  if (GameSettingsPage own = OneGameRows(key); !own.settings.empty()) {
    auto at = std::find_if(out->pages.begin(), out->pages.end(), [](const GameSettingsPage& p) { return p.en == "Game"; });
    out->pages.insert(at == out->pages.end() ? at : at + 1, std::move(own));
  }
  return out;
}

}  // namespace

void SettingsLoader::Start(const Found& game, const std::string& key) {
  auto shared = std::make_shared<Shared>();
  shared_ = shared;
  const fs::path exe = game.exe, workdir = game.workdir;
  std::thread([shared, exe, workdir, key] {
    auto settings = Load(exe, workdir, key);
    {
      std::lock_guard lock(shared->mutex);
      shared->settings = settings;
    }
    shared->state = settings ? 1 : -1;
  }).detach();
}

void SettingsLoader::SetReady(std::shared_ptr<GameSettings> settings) {
  auto shared = std::make_shared<Shared>();
  shared->settings = std::move(settings);
  shared->state = shared->settings ? 1 : -1;
  shared_ = shared;
}

std::shared_ptr<GameSettings> SettingsLoader::settings() const {
  if (!shared_) return nullptr;
  std::lock_guard lock(shared_->mutex);
  return shared_->settings;
}

}  // namespace coreoflight
