#include "launcher_texts.h"
#include "shared_graphics.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace coreoflight {
namespace {

// A row, and what a game starts with when its settings file doesn't have it (skylanders-portal ApplyGraphicsDefaults, the
// games' app headers, else the SDK's own).
struct Row {
  GameSetting setting;
  std::string fallback;
};

GameSetting Make(const char* cvar, const char* category, const char* type, const char* en, const char* de,
                 const std::string& help_en, const std::string& help_de, std::vector<SettingChoice> options = {}) {
  GameSetting s;
  s.cvar = cvar;
  s.category = category;
  s.type = type;
  s.en = en;
  s.de = de;
  s.help_en = help_en + "\n\nFor all your games, from their next start. Each game's own settings can still differ.";
  s.help_de = help_de + "\n\nF\xC3\xBCr alle deine Spiele, ab ihrem n\xC3\xA4" "chsten Start. Jedes Spiel l\xC3\xA4sst sich weiter einzeln einstellen.";
  s.options = std::move(options);
  return s;
}

// The names, values and categories are the games' own (each game's settings_pages.cpp and the SDK's settings).
const std::vector<Row>& Rows() {
  static const std::vector<Row> rows = {
      {Make("resolution_scale", "Graphics", "int", "Resolution", "Aufl\xC3\xB6sung",
            "How finely the games draw their picture. 1x is close to the console.\n"
            "2x: sharp on screens up to 1440p.\n"
            "3x: for 4K screens.\n"
            "\n"
            "Higher is sharper but slower: each step roughly halves the frame rate.",
            "Wie fein die Spiele ihr Bild zeichnen. 1x ist fast wie auf der Konsole.\n"
            "2x: scharf auf Bildschirmen bis 1440p.\n"
            "3x: f\xC3\xBCr 4K-Bildschirme.\n"
            "\n"
            "H\xC3\xB6her ist sch\xC3\xA4rfer, aber langsamer: Jede Stufe halbiert ungef\xC3\xA4hr die Bildrate.",
            {{"1", "1x (720p)", "1x (720p)"},
             {"2", "2x (1440p)", "2x (1440p)"},
             {"3", "3x (4K)", "3x (4K)"},
             {"4", "4x", "4x"}}),
       "1"},
      {Make("present_effect", "UI/Presenter", "string", "Sharpening", "Nachsch\xC3\xA4rfen",
            "Makes the finished picture crisper.\n"
            "Off: a softer picture.\n"
            "On: sharper.\n"
            "Automatic (recommended): sharper too, and better than On when your screen is larger than the picture.\n"
            "\n"
            "Costs almost nothing. The methods behind it are called CAS and FSR.",
            "Macht das fertige Bild knackiger.\n"
            "Aus: ein weicheres Bild.\n"
            "An: sch\xC3\xA4rfer.\n"
            "Automatisch (empfohlen): auch sch\xC3\xA4rfer, und besser als An, wenn dein Bildschirm "
            "gr\xC3\xB6\xC3\x9F" "er ist als das Bild.\n"
            "\n"
            "Kostet fast nichts. Die Verfahren dahinter hei\xC3\x9F" "en CAS und FSR.",
            {{"bilinear", "Off", "Aus"},
             {"cas", "On", "An"},
             {"fsr", "Automatic", "Automatisch"}}),
       "fsr"},
      {Make("present_cas_additional_sharpness", "UI/Presenter", "float", "Sharpening strength", "Sch\xC3\xA4rfegrad",
            "How strongly \"Sharpening\" works.\n"
            "Normal: gentle.\n"
            "High: shows more fine detail.\n"
            "Maximum: can look grainy.\n"
            "\n"
            "Changes nothing while \"Sharpening\" is off, or while Automatic enlarges the picture (for example 2x on a 4K "
            "screen).",
            "Wie stark \xE2\x80\x9ENachsch\xC3\xA4rfen\xE2\x80\x9C wirkt.\n"
            "Normal: sanft.\n"
            "Hoch: zeigt mehr feine Details.\n"
            "Maximal: kann k\xC3\xB6rnig wirken.\n"
            "\n"
            "\xC3\x84ndert nichts, solange \xE2\x80\x9ENachsch\xC3\xA4rfen\xE2\x80\x9C aus ist oder Automatisch das Bild vergr\xC3\xB6\xC3\x9F" "ert "
            "(zum Beispiel 2x auf einem 4K-Bildschirm).",
            {{"0", "Normal", "Normal"}, {"0.5", "High", "Hoch"}, {"1", "Maximum", "Maximal"}}),
       "0"},
      {Make("anisotropic_override", "GPU", "int", "Distance sharpness", "Sch\xC3\xA4rfe in der Ferne",
            "Keeps floors and walls sharp, also far away from you.\n"
            "Off: they blur in the distance.\n"
            "16x (recommended): sharp all the way.\n"
            "\n"
            "Costs about 1 % of the frame rate. Many games call this texture filtering.",
            "H\xC3\xA4lt B\xC3\xB6" "den und W\xC3\xA4nde auch weit weg von dir scharf.\n"
            "Aus: Sie verschwimmen in der Ferne.\n"
            "16x (empfohlen): scharf bis ganz hinten.\n"
            "\n"
            "Kostet etwa 1 % der Bildrate. In vielen Spielen hei\xC3\x9Ft das Texturfilter.",
            {{"0", "Off", "Aus"}, {"3", "4x", "4x"}, {"4", "8x", "8x"}, {"5", "16x", "16x"}}),
       "5"},
      {Make("fullscreen", "UI/Window", "bool", "Fullscreen", "Vollbild",
            "The games fill the whole screen.\nOff: they run in a window.",
            "Die Spiele f\xC3\xBCllen den ganzen Bildschirm.\n"
            "Aus: Sie laufen in einem Fenster."),
       "true"},
      {Make("resolution", "Graphics", "string", "Window size", "Fenstergr\xC3\xB6\xC3\x9F" "e",
            "How large the window is when fullscreen is off.\n"
            "Automatic (recommended): in fullscreen the games take the shape of your screen.\n"
            "Wider than 16:9 (ultrawide): shows more to the sides, in fullscreen too.\n"
            "\n"
            "A larger window doesn't make the picture finer, \"Resolution\" does that.",
            "Wie gro\xC3\x9F das Fenster ist, wenn Vollbild aus ist.\n"
            "Automatisch (empfohlen): Im Vollbild richten sich die Spiele nach der Form deines Bildschirms.\n"
            "Breiter als 16:9 (Ultrawide): zeigt an den Seiten mehr, auch im Vollbild.\n"
            "\n"
            "Ein gr\xC3\xB6\xC3\x9F" "eres Fenster macht das Bild nicht feiner, das macht \xE2\x80\x9E" "Aufl\xC3\xB6sung\xE2\x80\x9C.",
            {{"", "Automatic", "Automatisch"},
             {"1280x720", "1280x720", "1280x720"},
             {"1920x1080", "1920x1080", "1920x1080"},
             {"2560x1080", "2560x1080 (21:9)", "2560x1080 (21:9)"},
             {"2560x1440", "2560x1440", "2560x1440"},
             {"3440x1440", "3440x1440 (21:9)", "3440x1440 (21:9)"},
             {"3840x1600", "3840x1600 (24:10)", "3840x1600 (24:10)"},
             {"3840x2160", "3840x2160", "3840x2160"},
             {"5120x1440", "5120x1440 (32:9)", "5120x1440 (32:9)"}}),
       ""},
      {Make("frame_rate_limit", "Graphics", "int", "Frame rate limit", "Bildraten-Limit",
            "How many pictures a second the games show at most: more looks smoother. They were made for 30 and keep "
            "their normal speed above that.\n"
            "Best: as many as your screen can show (60, 144 ...). If your PC can't reach that, the games run as fast as it "
            "can. Only Giants may then run a little slow.\n"
            "\n"
            "Giants goes up to 165. Above that it keeps its own value.",
            "Wie viele Bilder pro Sekunde die Spiele h\xC3\xB6" "chstens zeigen: Mehr wirkt fl\xC3\xBCssiger. Sie "
            "sind f\xC3\xBCr 30 gemacht und laufen auch dar\xC3\xBC" "ber normal schnell.\n"
            "Am besten: so viele, wie dein Bildschirm zeigen kann (60, 144 ...). Schafft dein PC das nicht, laufen die "
            "Spiele so schnell, wie er kann. Nur Giants kann dann etwas zu langsam laufen.\n"
            "\n"
            "Giants geht bis 165. Dar\xC3\xBC" "ber beh\xC3\xA4lt es seinen eigenen Wert.",
            {{"30", "30 (original)", "30 (original)"},
             {"60", "60", "60"},
             {"120", "120", "120"},
             {"144", "144", "144"},
             {"165", "165", "165"},
             {"200", "200", "200"},
             {"240", "240", "240"}}),
       "60"},
      {Make("vsync", "GPU", "bool", "VSync", "VSync",
            "Keeps the picture from tearing.\n"
            "On: the picture never splits in two when the camera moves.\n"
            "Off: reacts a tiny bit faster, but the picture can tear. Good with a FreeSync or G-Sync screen.",
            "Verhindert, dass das Bild zerrei\xC3\x9Ft.\n"
            "An: Das Bild teilt sich nie, wenn sich die Kamera bewegt.\n"
            "Aus: reagiert minimal schneller, aber das Bild kann zerrei\xC3\x9F" "en. Gut mit einem FreeSync- oder "
            "G-Sync-Bildschirm."),
       "true"},
  };
  return rows;
}

const Row* RowOf(std::string_view cvar) {
  if (!IsForAllGames(cvar)) return nullptr;
  for (const Row& row : Rows()) {
    if (row.setting.cvar == GameCvar(cvar)) return &row;
  }
  return nullptr;
}

// Values a game leaves out of its own list, for a game that hasn't told its pages yet.
bool InItsList(const std::string& key, const std::string& cvar, const std::string& value) {
  // Giants' list ends at 165 (GiantsRecomp settings_pages.cpp).
  return !(key == "giants" && cvar == "frame_rate_limit" && (value == "200" || value == "240"));
}

// Whether `value` is one of the row's own. Else it is the extra choice of KeepValueAsChoice (game_settings.h): all games
// had it when the page opened, whatever their lists say.
bool InRow(const GameSetting& row, const std::string& value) {
  return row.options.empty() || std::any_of(row.options.begin(), row.options.end(),
                                            [&](const SettingChoice& o) { return SameSettingValue(o.value, value); });
}

bool Offers(const SharedGame& game, const GameSetting& row, const std::string& value) {
  // Pages without a settings file are only the launcher's own rows (game_settings.cpp OwnRowsOnly): the game said nothing.
  if (!game.known || game.known->config_file.empty()) return InItsList(game.key, row.cvar, value);
  for (const GameSettingsPage& page : game.known->pages) {
    for (const GameSetting& s : page.settings) {
      if (s.cvar != row.cvar) continue;
      return !InRow(row, value) || s.options.empty() || std::any_of(s.options.begin(), s.options.end(), [&](const SettingChoice& o) {
               return SameSettingValue(o.value, value);
             });
    }
  }
  return false;  // this build of the game doesn't have the setting
}

// The value as the row's own options write it ("0.500000" is "0.5", "1" is "true").
std::string AsOption(const GameSetting& row, const std::string& value) {
  if (row.type == "bool") return value == "true" || value == "1" ? "true" : "false";
  for (const SettingChoice& o : row.options) {
    if (SameSettingValue(o.value, value)) return o.value;
  }
  return value;
}

std::string CommonValue(const Row& row, const std::vector<SharedGame>& games) {
  std::string common = AsOption(row.setting, row.fallback);
  bool first = true;
  for (const SharedGame& game : games) {
    std::string value = row.fallback;
    if (game.settings) {
      if (const auto it = game.settings->find(row.setting.cvar); it != game.settings->end()) value = it->second;
    }
    value = AsOption(row.setting, value);
    if (first) common = value;
    else if (value != common) return kDiffersPerGame;
    first = false;
  }
  return common;
}

std::string Label(const SharedChange& change, bool german) {
  std::string value = change.value;
  for (const SettingChoice& o : change.row.options) {
    if (SameSettingValue(o.value, change.value)) value = german ? o.de : T(o.en, o.de);
  }
  return (german ? change.row.de : T(change.row.en, change.row.de)) + " " + value;
}

std::string Names(const std::vector<size_t>& which, const std::vector<SharedGame>& games, bool german) {
  std::string names;
  for (size_t i = 0; i < which.size(); ++i) {
    if (i) names += i + 1 == which.size() ? (german ? " und " : T(" and ")) : ", ";
    names += german ? games[which[i]].name_de : games[which[i]].name_en;
  }
  return names;
}

// About two lines of the settings screen's message (settings_ui.cpp): a third would cover the page names.
constexpr size_t kMessageLetters = 124;

size_t Letters(const std::string& text) {
  return size_t(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

// Where it isn't saved and why: "Core of Light, Swap Force (file locked?), Giants (updating)"; with `count` "5 games"
// instead of their names.
std::string NotSavedIn(const NotSaved& not_saved, const std::vector<SharedGame>& games, bool count, bool german) {
  std::string text = not_saved.own ? "Core of Light" : "";
  if (!not_saved.failed.empty()) {
    if (!text.empty()) text += ", ";
    text += count && not_saved.failed.size() > 1 ? std::to_string(not_saved.failed.size()) + (german ? " Spielen" : T(" games"))
                                                 : Names(not_saved.failed, games, german);
  }
  if (!text.empty()) text += german ? " (Datei gesperrt?)" : T(" (file locked?)");
  if (!not_saved.updating.empty()) {
    text += (text.empty() ? "" : ", ") + Names(not_saved.updating, games, german) + (german ? " (Update l\xC3\xA4uft)" : T(" (updating)"));
  }
  return text;
}

}  // namespace

GameSettingsPage SharedGraphicsPage(const std::vector<SharedGame>& games) {
  GameSettingsPage page{"Graphics, all games", "Grafik, alle Spiele", {}};
  for (const Row& row : Rows()) {
    GameSetting s = row.setting;
    s.cvar = kForAllGames + s.cvar;
    s.value = CommonValue(row, games);
    page.settings.push_back(std::move(s));
  }
  return page;
}

std::string SharedGraphicsValue(const std::string& cvar, const std::vector<SharedGame>& games) {
  const Row* row = RowOf(cvar);
  return row ? CommonValue(*row, games) : std::string();
}

std::vector<SharedChange> SharedGraphicsChanges(const std::map<std::string, std::string>& saved,
                                                const std::vector<SharedGame>& games) {
  std::vector<SharedChange> changes;
  for (const auto& [cvar, value] : saved) {
    const Row* row = RowOf(cvar);
    if (!row || value == kDiffersPerGame) continue;
    SharedChange change{row->setting, value, {}, {}};
    for (size_t i = 0; i < games.size(); ++i) (Offers(games[i], row->setting, value) ? change.take : change.keep).push_back(i);
    changes.push_back(std::move(change));
  }
  return changes;
}

std::string SharedGraphicsMessage(const std::vector<SharedChange>& changes, const std::vector<SharedGame>& games,
                                  const NotSaved& not_saved, bool german) {
  std::string text;
  const auto fits = [&](const std::string& sentence) { return Letters(text) + 1 + Letters(sentence) <= kMessageLetters; };
  const auto add = [&](const std::string& sentence) { text += (text.empty() ? "" : " ") + sentence; };
  const auto written = [&](size_t i) {
    return std::find(not_saved.failed.begin(), not_saved.failed.end(), i) == not_saved.failed.end() &&
           std::find(not_saved.updating.begin(), not_saved.updating.end(), i) == not_saved.updating.end();
  };
  const char* missing = german ? "Nicht in: " : T("Not in: ");
  if (changes.empty()) {
    // The vibration or the keys, which the launcher keeps itself too.
    missing = not_saved.own ? (german ? "Nicht gespeichert in: " : T("Not saved in: "))
                            : (german ? "Gespeichert, aber nicht in: " : T("Saved, but not in: "));
  } else if (games.empty()) {
    add(german ? "Noch ist kein Spiel eingerichtet: Es gibt nichts zu \xC3\xA4ndern." : T("No game is set up yet: there is nothing to change."));
  } else {
    // The games that took at least one of the rows.
    size_t took = 0;
    for (size_t i = 0; i < games.size(); ++i) {
      took += written(i) && std::any_of(changes.begin(), changes.end(), [&](const SharedChange& c) {
        return std::find(c.take.begin(), c.take.end(), i) != c.take.end();
      });
    }
    const std::string all = std::to_string(games.size());
    if (took == games.size()) {
      add(games.size() == 1 ? (german ? "In 1 Spiel gespeichert." : T("Saved in 1 game."))
                            : (german ? "In allen " + all + " Spielen gespeichert." : texts::Fill(T("Saved in all %s games."), {all})));
    } else {
      add(german ? "In " + std::to_string(took) + " von " + all + (games.size() == 1 ? " Spiel" : " Spielen") + " gespeichert."
                 : texts::Fill(games.size() == 1 ? T("Saved in %s of %s game.") : T("Saved in %s of %s games."), {std::to_string(took), all}));
    }
  }
  if (!not_saved.empty()) {
    const std::string names = missing + NotSavedIn(not_saved, games, false, german) + ".";
    add(fits(names) ? names : missing + NotSavedIn(not_saved, games, true, german) + ".");
  }
  // Each row some games keep their own value of; the rows say "Different per game" too, so it may be short or left out.
  std::string kept;
  for (const SharedChange& c : changes) {
    if (c.keep.empty()) continue;
    const std::string names = Names(c.keep, games, german);
    const bool one = c.keep.size() == 1;
    kept += (kept.empty() ? "" : " ") +
            (german ? Label(c, true) + ": " + names + (one ? " kennt" : " kennen") + " den Wert nicht und " +
                          (one ? "beh\xC3\xA4lt seinen eigenen." : "behalten ihre eigenen.")
                    : Label(c, false) + ": " + texts::Fill(one ? T("%s doesn't have this value and keeps its own.")
                                                                 : T("%s don't have this value and keep their own."),
                                                            {names}));
  }
  if (!kept.empty() && !fits(kept)) kept = german ? "Manche behalten ihren eigenen Wert." : T("Some keep their own value.");
  if (!kept.empty() && fits(kept)) add(kept);
  if (const std::string again = german ? "Stell es danach noch einmal ein." : T("Set it again afterwards.");
      !not_saved.updating.empty() && kept.empty() && fits(again)) {
    add(again);
  }
  return text;
}

}  // namespace coreoflight
