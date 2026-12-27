#include "ds3_settings.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <utility>
#include <vector>

#include "launcher_texts.h"
#include "platform.h"

namespace coreoflight {
namespace fs = std::filesystem;
namespace {

std::map<std::string, std::string> ReadValues(const fs::path& file) {
  std::map<std::string, std::string> values;
  std::ifstream in(file);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq != std::string::npos && line[0] != '#') values[line.substr(0, eq)] = line.substr(eq + 1);
  }
  return values;
}

struct Maker {
  std::map<std::string, std::string> values;

  GameSetting Row(const char* key, const char* type, const char* en, const char* de, const char* help_en, const char* help_de,
                  const char* preset) const {
    GameSetting s;
    s.cvar = key;
    s.type = type;
    s.en = en;
    s.de = de;
    s.help_en = help_en;
    s.help_de = help_de;
    const auto it = values.find(key);
    s.value = it == values.end() ? preset : it->second;
    return s;
  }
  GameSetting Switch(const char* key, const char* en, const char* de, const char* help_en, const char* help_de, bool preset) const {
    GameSetting s = Row(key, "bool", en, de, help_en, help_de, preset ? "1" : "0");
    s.value = std::atoi(s.value.c_str()) ? "true" : "false";
    return s;
  }
  GameSetting Choice(const char* key, const char* en, const char* de, const char* help_en, const char* help_de, const char* preset,
                     std::vector<SettingChoice> options) const {
    GameSetting s = Row(key, "int", en, de, help_en, help_de, preset);
    s.options = std::move(options);
    return s;
  }
};

GameSetting Button(const char* key, const std::string& en, const std::string& de, const std::string& help_en,
                   const std::string& help_de, const std::string& value_en, const std::string& value_de) {
  GameSetting s;
  s.cvar = key;
  s.type = "action";
  s.en = en;
  s.de = de;
  s.help_en = help_en;
  s.help_de = help_de;
  s.options = {{"", value_en, value_de}};
  return s;
}

// The player's language ("0": the launcher's), from settings.ini or, when the game has dropped the line there, language.ini.
std::string LanguageChoice(const fs::path& title_folder) {
  const auto values = ReadValues(title_folder / "settings.ini"), kept = ReadValues(title_folder / "language.ini");
  const auto now = values.find("language"), before = kept.find("language");
  if (now == values.end()) return before == kept.end() ? "0" : before->second;
  if (before == kept.end() || before->second != now->second) {
    WriteGameSetting(title_folder / "language.ini", "", "language", "int", now->second);
  }
  return now->second;
}

std::string Shown(const fs::path& folder) { return PathUtf8(fs::path(folder).make_preferred()); }

}  // namespace

fs::path Ds3TitleFolder(const Ds3Game& game) { return Ds3SaveFolder(game) / game.title_id; }

int Ds3Language(const Ds3Game& game, bool german) {
  const int chosen = std::atoi(LanguageChoice(Ds3TitleFolder(game)).c_str());
  if (chosen > 0 && chosen <= 11) return chosen;
  if (german) return 3;
  // The 3DS's numbers for the launcher's language; English for one the console doesn't know. A cartridge without the
  // language starts in its own.
  static const std::pair<std::string_view, int> kNumbers[] = {{"french", 2}, {"italian", 4}, {"spanish", 5}, {"dutch", 8}, {"portuguese", 9}};
  const std::string now = texts::Language();
  for (const auto& [name, number] : kNumbers) {
    if (now == name) return number;
  }
  return 1;
}

std::shared_ptr<GameSettings> Ds3Settings(const Ds3Game& game, const std::string& installed, const std::string& newest,
                                          const fs::path& dumps, const fs::path& packages) {
  auto out = std::make_shared<GameSettings>();
  out->config_file = Ds3TitleFolder(game) / "settings.ini";
  // The names, the choices and the defaults are those of the game's own menu (3dsrecomp runtime/menu.cpp, settings.h).
  const Maker m{ReadValues(out->config_file)};

  GameSettingsPage picture{"Graphics", "Grafik", {}};
  picture.settings = {
      m.Choice("scale", "Internal resolution", "Interne Aufl\xC3\xB6sung",
               "How finely the game is drawn. Auto fits the window; 1x is the 3DS's own 400x240.",
               "Wie fein das Spiel gezeichnet wird. Auto passt es dem Fenster an, 1x sind die 400x240 des 3DS.", "0",
               {{"0", "Auto", "Auto"}, {"1", "1x", "1x"}, {"2", "2x", "2x"}, {"3", "3x", "3x"}, {"4", "4x", "4x"}}),
      m.Choice("msaa", "Anti-aliasing", "Kantengl\xC3\xA4ttung", "Smooths jagged edges.", "Gl\xC3\xA4ttet treppige Kanten.", "4",
               {{"1", "Off", "Aus"}, {"2", "2x MSAA", "2x MSAA"}, {"4", "4x MSAA", "4x MSAA"}, {"8", "8x MSAA", "8x MSAA"}}),
      m.Choice("aniso", "Texture filtering", "Texturfilter", "Keeps the ground sharp into the distance.",
               "H\xC3\xA4lt den Boden bis in die Ferne scharf.", "16",
               {{"1", "Standard", "Standard"}, {"2", "2x", "2x"}, {"4", "4x", "4x"}, {"8", "8x", "8x"}, {"16", "16x", "16x"}}),
      m.Choice("tex_filter", "Upscale textures", "Texturen hochrechnen",
               "The 3DS's small textures, drawn sharper or softer when they are shown large.",
               "Macht die kleinen Texturen des 3DS sch\xC3\xA4rfer oder weicher.", "0",
               {{"0", "Off", "Aus"}, {"1", "Sharp", "Scharf"}, {"2", "Smooth", "Weich"}}),
      m.Switch("fullscreen", "Fullscreen", "Vollbild", "F11 switches while playing.", "Im Spiel schaltet F11 um.", false),
  };

  GameSettingsPage screens{"Screens", "Bildschirme", {}};
  screens.settings = {
      m.Choice("layout", "Screen layout", "Anordnung", "How the 3DS's two screens share the window. F2 switches while playing.",
               "Wie sich die zwei Bildschirme des 3DS das Fenster teilen. Im Spiel schaltet F2 um.", "0",
               {{"0", "Stacked", "\xC3\x9C" "bereinander"},
                {"5", "Stacked, bottom first", "\xC3\x9C" "bereinander, unterer oben"},
                {"2", "Side by side", "Nebeneinander"},
                {"3", "Large top, small bottom", "Oberer gro\xC3\x9F, unterer klein"},
                {"1", "Top screen only", "Nur der obere"},
                {"4", "Bottom screen only", "Nur der untere"}}),
      m.Switch("split", "Separate windows", "Zwei Fenster", "A window per screen, for two monitors.",
               "Ein Fenster je Bildschirm, f\xC3\xBCr zwei Monitore.", false),
      m.Choice("pip", "Other screen in a corner", "Anderer Bildschirm in der Ecke",
               "With only one screen shown, the other one small in a corner.",
               "Wenn nur ein Bildschirm zu sehen ist: der andere klein in einer Ecke.", "1",
               {{"0", "Off", "Aus"}, {"1", "When it changes", "Wenn sich etwas tut"}, {"2", "Always", "Immer"}}),
      m.Choice("pip_corner", "Corner", "Ecke", "Where the small screen is.", "Wo der kleine Bildschirm sitzt.", "0",
               {{"0", "Top right", "Oben rechts"}, {"1", "Top left", "Oben links"}, {"2", "Bottom right", "Unten rechts"},
                {"3", "Bottom left", "Unten links"}}),
  };

  GameSettingsPage sound{"Speed & audio", "Tempo & Ton", {}};
  GameSetting volume = m.Row("volume", "int", "Volume", "Lautst\xC3\xA4rke", "How loud the game is.", "Wie laut das Spiel ist.", "100");
  volume.slider_max = 100;
  volume.slider_unit = " %";
  sound.settings = {
      std::move(volume),
      m.Choice("speed", "Game speed", "Spieltempo", "Everything runs at this pace, music included. 100 % is the 3DS's own.",
               "Alles l\xC3\xA4uft in diesem Tempo, auch die Musik. 100 % ist das des 3DS.", "100",
               {{"50", "50 %", "50 %"}, {"75", "75 %", "75 %"}, {"100", "100 %", "100 %"}, {"125", "125 %", "125 %"},
                {"150", "150 %", "150 %"}, {"200", "200 %", "200 %"}}),
      m.Switch("show_fps", "Show FPS", "FPS anzeigen", "In the corner of the picture.", "In der Ecke des Bildes.", false),
  };

  GameSettingsPage own{"Game", "Spiel", {}};
  if (game.follows_console_language) {
    GameSetting language = m.Choice("language", "Language", "Sprache",
                                    "The language the game speaks from its next start on, if your cartridge has it.",
                                    "Die Sprache des Spiels ab dem n\xC3\xA4" "chsten Start, wenn dein Modul sie hat.", "0",
                                    {{"0", "Same as the launcher", "Wie Core of Light"}, {"1", "English", "English"}, {"3", "Deutsch", "Deutsch"},
                                     {"2", "Fran\xC3\xA7" "ais", "Fran\xC3\xA7" "ais"}, {"4", "Italiano", "Italiano"},
                                     {"5", "Espa\xC3\xB1ol", "Espa\xC3\xB1ol"}, {"8", "Nederlands", "Nederlands"}});
    language.value = LanguageChoice(Ds3TitleFolder(game));
    own.settings.push_back(std::move(language));
  }
#ifdef _WIN32
  own.settings.push_back(m.Switch("real_portal", "Real portal (USB)", "Echtes Portal (USB)",
                                  "On: the game talks to your Portal of Power.\nOff: figures from your figure files, picked in the game "
                                  "(Esc > Portal).",
                                  "An: Das Spiel spricht mit deinem Portal der Macht.\nAus: Figuren aus deinen Figurendateien, im Spiel "
                                  "gew\xC3\xA4hlt (Esc > Portal).",
                                  false));
#endif
  own.settings.push_back(m.Switch("auto_backup", "Back up the save at each start", "Spielstand bei jedem Start sichern",
                                  "The last five copies are kept.", "Die letzten f\xC3\xBCnf Kopien bleiben.", true));
  own.settings.push_back(newest.empty()
                             ? Button(kDs3Update, "Install again", "Neu installieren", "Downloads this game's package again. Your save stays.",
                                      "L\xC3\xA4" "dt das Paket dieses Spiels noch einmal. Dein Spielstand bleibt.", installed, installed)
                             : Button(kDs3Update, "Update", "Aktualisieren", T("Version ") + installed + T(" is installed. Your save stays."),
                                      "Installiert ist Version " + installed + ". Dein Spielstand bleibt.", newest, newest));
  const std::string at_en = T("Installed games are in ") + Shown(packages) + ".", at_de = "Installierte Spiele liegen in " + Shown(packages) + ".";
  own.settings.push_back(Button(kDs3Folder, "Folder with your dumps", "Ordner mit deinen Dumps",
                                T("Where the launcher looks for your cartridges' dumps (.cci or .3ds), two folders deep. ") + at_en,
                                "Wo Core of Light die Dumps deiner Module sucht (.cci oder .3ds), zwei Ordner tief. " + at_de,
                                Shown(dumps), Shown(dumps)));
  out->pages = {std::move(picture), std::move(screens), std::move(sound), std::move(own)};
  return out;
}

}  // namespace coreoflight
