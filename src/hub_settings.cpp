#include "hub_settings.h"

#include "launcher_texts.h"
#include "platform.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

#include "games.h"
#include "key_names.h"
#include "wiiu_figures.h"
#include "portal/data_folder.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

constexpr char kCategory[] = "Hub";

std::string Unquoted(const std::string& v) {
  return v.size() >= 2 && v.front() == '"' && v.back() == '"' ? v.substr(1, v.size() - 2) : v;
}

// A folder as WriteGameSetting wrote it ("string": \ and " escaped; ReadIni's Trim already took the
// quotes off): \\ and \" back to \ and ". The folders were read with doubled backslashes, harmless
// on Windows for C:\..., but a folder read and written again doubled them each time, and a network
// folder (\\server\share) didn't work (2026-11-19). Any other backslash stays (a hand-written C:\Games).
std::string Unescaped(const std::string& v) {
  std::string out;
  out.reserve(v.size());
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == '\\' && i + 1 < v.size() && (v[i + 1] == '\\' || v[i + 1] == '"')) ++i;
    out += v[i];
  }
  return out;
}

bool IsOn(const std::string& v, bool fallback) {
  if (v == "true" || v == "1") return true;
  if (v == "false" || v == "0") return false;
  return fallback;
}

std::string Bool(bool b) { return b ? "true" : "false"; }

bool HaveLanguage(const std::string& name) {
  const std::vector<std::string> all = texts::Languages();
  return std::find(all.begin(), all.end(), name) != all.end();
}

GameSetting Switch(const char* key, const char* en, const char* de, const char* help_en, const char* help_de,
                   bool value) {
  GameSetting s;
  s.cvar = key;
  s.en = en;
  s.de = de;
  s.help_en = help_en;
  s.help_de = help_de;
  s.type = "bool";
  s.category = kCategory;
  s.value = Bool(value);
  return s;
}

}  // namespace

fs::path HubSettingsFile() { return SkylandersDir() / "coreoflight.toml"; }

HubSettings LoadHubSettings() {
  HubSettings s;
  const auto values = ReadIni(HubSettingsFile());
  auto get = [&](const char* key) {
    auto it = values.find(key);
    return it == values.end() ? std::string() : Unquoted(it->second);
  };
  if (const std::string language = get("language"); HaveLanguage(language)) {
    s.language = language;
  }
  s.figures_only_mine = IsOn(get("figures_only_mine"), s.figures_only_mine);
  s.figures_marks = IsOn(get("figures_marks"), s.figures_marks);
  s.figures_progress = IsOn(get("figures_progress"), s.figures_progress);
  s.figures_edit = IsOn(get("figures_edit"), s.figures_edit);
  s.title_music = IsOn(get("title_music"), s.title_music);
  if (const std::string v = get("music_volume"); !v.empty() && std::all_of(v.begin(), v.end(), ::isdigit) && v.size() < 4) {
    s.music_volume = std::clamp(std::stoi(v), 0, 100);
  }
  s.animations = IsOn(get("animations"), s.animations);
  s.fullscreen = IsOn(get("fullscreen"), s.fullscreen);
  s.auto_backup = IsOn(get("auto_backup"), s.auto_backup);
  s.auto_update_games = IsOn(get("auto_update_games"), s.auto_update_games);
  s.test_versions = IsOn(get("test_versions"), s.test_versions);
  if (const std::string handheld = get("handheld"); handheld == "on" || handheld == "off") s.handheld = handheld;
  s.setup_done = IsOn(get("setup_done"), s.setup_done);
  s.ask_name = IsOn(get("ask_name"), s.ask_name);
  s.games_dir = Unescaped(get("games_dir"));
  s.old_data_kept = IsOn(get("old_data_kept"), s.old_data_kept);
  s.ds3_folder = Unescaped(get("ds3_folder"));
  if (const std::string font = get("font"); !font.empty()) s.font = font;
  s.coop_show_me = IsOn(get("coop_show_me"), s.coop_show_me);
  if (const std::string v = get("coop_mbit"); !v.empty() && std::all_of(v.begin(), v.end(), ::isdigit) && v.size() < 4) {
    s.coop_mbit = std::clamp(std::stoi(v), 0, 40);
  }
  for (int p = 0; p < 2; ++p) {
    const std::string v = get(p == 0 ? "pad_rumble_p1" : "pad_rumble_p2");
    if (!v.empty() && v.size() < 4 && std::all_of(v.begin(), v.end(), ::isdigit)) {
      s.pad_rumble[p] = std::clamp(std::stoi(v), 0, 100);
    }
  }
  return s;
}

std::string MenuLanguage(const HubSettings& s) {
  if (HaveLanguage(s.language)) return s.language;
  const std::string system = SystemLanguage();
  return HaveLanguage(system) ? system : "english";
}

bool HubGerman(const HubSettings& s) {
  return MenuLanguage(s) == "german";
}

void GamesFolderLabels(std::string& en, std::string& de) {
  const std::u8string u8 = GamesFolder().u8string();
  const std::string path(u8.begin(), u8.end());
  en = GamesFolderChosen() ? path : T("Default: ") + path;
  de = GamesFolderChosen() ? path : "Standard: " + path;
}

void DataFolderLabels(std::string& en, std::string& de) {
  const std::u8string u8 = SkylandersDir().u8string();
  const std::string path(u8.begin(), u8.end());
  std::error_code ec;
  const bool standard = !DocumentsMoved() && SkylandersDir() == DocumentsDir() / "Skylanders";
  en = standard ? T("Default: ") + path : path;
  de = standard ? "Standard: " + path : path;
}

void PortableDataLabels(std::string& en, std::string& de) {
  const std::filesystem::path portable = skylanders::PortableFolder();
  if (portable.empty()) {
    en = "Off";
    de = "Aus";
    return;
  }
  const std::u8string u8 = portable.u8string();
  const std::string path(u8.begin(), u8.end());
  en = T("On: ") + path;
  de = "An: " + path;
}

std::shared_ptr<GameSettings> HubSettingsPages(const HubSettings& settings,
                                               const std::map<std::string, std::string>& keys,
                                               const std::vector<SharedGame>& games) {
  auto out = std::make_shared<GameSettings>();
  out->config_file = HubSettingsFile();
  // Three tabs (the owner, 2026-12-17): one page had 24 rows, 8 of them in view, "Report a problem" the last.
  // hub_settings.h kHubControllerPage counts them.
  GameSettingsPage page{"Core of Light", "Core of Light", {}};
  GameSettingsPage data_page{"Data and backups", "Daten und Sicherungen", {}};
  GameSettingsPage help_page{"Updates and help", "Updates und Hilfe", {}};
  GameSetting language;
  language.cvar = "language";
  language.en = "Language";
  language.de = "Sprache";
  language.help_en = "The language of the launcher's menus. Automatic follows your system. Each game's own "
                     "language is on its card (Y).";
  language.help_de = "Die Sprache der Men\xC3\xBCs in Core of Light. Automatisch folgt deinem System. Die Sprache jedes "
                     "Spiels steht auf seiner Karte (Y).";
  language.type = "string";
  language.category = kCategory;
  language.value = settings.language;
  language.options = {{"auto", "Automatic", "Automatisch"}};
  // Every language there is a file for, by its own name (lang/README.md in skylanders-portal).
  for (const std::string& name : texts::Languages()) {
    language.options.push_back({name, texts::OwnName(name), texts::OwnName(name)});
  }
  page.settings.push_back(std::move(language));
  page.settings.push_back(Switch(
      "figures_only_mine", "Show only my figures", "Nur meine Figuren zeigen",
      "On: the figure library opens on your figures. Off: on every Skylander, yours highlighted. X "
      "switches in the library too.",
      "An: Die Figuren-Bibliothek \xC3\xB6" "ffnet mit deinen Figuren. Aus: mit allen Skylandern, deine "
      "hervorgehoben. X wechselt auch in der Bibliothek.",
      settings.figures_only_mine));
  page.settings.push_back(Switch(
      "figures_marks", "Mark figures I own", "Eigene Figuren markieren",
      "On: Y marks a Skylander you have no file of (a figure on the shelf) as yours. Off: only figure "
      "files count, and marks are left out.",
      "An: Y markiert einen Skylander, von dem du keine Datei hast (Figur im Regal), als deinen. Aus: "
      "Nur Figurendateien z\xC3\xA4hlen, Markierungen bleiben weg.",
      settings.figures_marks));
  page.settings.push_back(Switch(
      "figures_progress", "Show collection progress", "Sammlungsstand zeigen",
      "For collectors: each tab of the figure library says how many of its figures you have, e.g. "
      "84/120, and the library shows every figure, the ones you don't have yet greyed.",
      "F\xC3\xBCr Sammler: Jeder Reiter der Figuren-Bibliothek zeigt, wie viele seiner Figuren du hast, "
      "z. B. 84/120, und die Bibliothek zeigt alle Figuren, die fehlenden ausgegraut.",
      settings.figures_progress));
  page.settings.push_back(Switch(
      "figures_edit", "Edit figures", "Figuren bearbeiten",
      "On: on the page Collection here you can change a Skylander's level, gold, path, upgrades, hat and nickname. "
      "Press A on the figure for its upgrades, and there press X. Only figure files, not real toys. A backup is made first. Anything but a new hat or nickname counts as a cheat in the games. Not "
      "during a Soul Gem or Nuzlocke run.",
      "An: Auf der Seite Sammlung hier lassen sich Stufe, Gold, Pfad, Verbesserungen, Hut und Spitzname eines "
      "Skylanders \xC3\xA4ndern (A auf der Figur zeigt die Verbesserungen, dort dann X). Nur Figurendateien, keine echten Figuren. Vorher wird sie gesichert. Alles au\xC3\x9F" "er Hut und "
      "Spitzname z\xC3\xA4hlt in den Spielen als Cheat. Nicht im Seelenstein- oder Nuzlocke-Durchlauf.",
      settings.figures_edit));
  page.settings.push_back(Switch(
      "title_music", "Title music", "Titelmusik",
      "A game's title music while its card is chosen, straight from the game's disc.",
      "Die Titelmusik eines Spiels, solange seine Karte gew\xC3\xA4hlt ist, direkt von der Disc des "
      "Spiels.",
      settings.title_music));
  {
    GameSetting volume;
    volume.cvar = "music_volume";
    volume.en = "Music volume";
    volume.de = "Musik-Lautst\xC3\xA4rke";
    volume.help_en = "How loud the title music plays in the launcher. Press left / right (faster when held) or "
                     "drag the bar; you hear the change right away. The games' own volume is in their settings.";
    volume.help_de = "Wie laut die Titelmusik in Core of Light spielt, schon beim Verstellen zu h\xC3\xB6ren: links / rechts "
                     "(gehalten schneller) oder den Balken ziehen. Die Lautst\xC3\xA4rke der Spiele steht in ihren "
                     "Einstellungen.";
    volume.type = "int";
    volume.category = kCategory;
    volume.value = std::to_string(settings.music_volume);
    // A slider 0-100 % (the owner, #24), no fixed steps.
    volume.slider_min = 0;
    volume.slider_max = 100;
    volume.slider_unit = " %";
    page.settings.push_back(std::move(volume));
  }
  page.settings.push_back(Switch("animations", "Animations", "Animationen",
                                 "Screens slide and fade in; sparks of light run round the chosen game's card and "
                                 "the profile picture.",
                                 "Bildschirme gleiten und blenden ein; Lichtfunken laufen um die gew\xC3\xA4hlte "
                                 "Spielkarte und das Profilbild.",
                                 settings.animations));
  {
    GameSetting font;
    font.cvar = "font";
    font.en = "Font";
    font.de = "Schrift";
    font.help_en = "Names and buttons in the font of your games, read from their discs. Automatic takes the game you "
                   "played last, for the start screen and the pages of all games. A game's own pages always have its own "
                   "font, except with Plain.";
    font.help_de = "Namen und Kn\xC3\xB6" "pfe in der Schrift deiner Spiele, von den Discs gelesen. Automatisch nimmt das "
                   "zuletzt gespielte Spiel, f\xC3\xBCr die Startseite und die Seiten f\xC3\xBCr alle Spiele. Die Seiten "
                   "eines Spiels haben immer seine eigene Schrift, au\xC3\x9F" "er bei Schlicht.";
    font.type = "string";
    font.category = kCategory;
    font.value = "auto";
    font.options = {{"auto", "Automatic (last played game)", "Automatisch (zuletzt gespielt)"}};
    for (const SharedGame& game : games) {
      font.options.push_back({game.key, game.name_en, game.name_de});
      if (game.key == settings.font) font.value = game.key;  // a game that is gone: automatic
    }
    font.options.push_back({"plain", "Plain", "Schlicht"});
    if (settings.font == "plain") font.value = "plain";
    page.settings.push_back(std::move(font));
  }
  {
    // Handheld mode (#39): bigger screens, games set up at 1x.
    GameSetting handheld;
    handheld.cvar = "handheld";
    handheld.en = "Handheld mode";
    handheld.de = "Handheld-Modus";
    handheld.help_en = "For handheld PCs (ROG Ally, Legion Go, Steam Deck with Windows): the launcher's screens are "
                       "drawn bigger, and a game set up here starts at a resolution of 1x, easier on the battery. "
                       "Automatic: on when the screen is small or the chip is a handheld's. A game's settings you've "
                       "made stay as they are.";
    handheld.help_de = "F\xC3\xBCr Handheld-PCs (ROG Ally, Legion Go, Steam Deck mit Windows): Die Bildschirme von "
                       "Core of Light werden gr\xC3\xB6\xC3\x9F" "er gezeichnet, und ein hier eingerichtetes Spiel "
                       "startet mit der Aufl\xC3\xB6sung 1x, das schont den Akku. Automatisch: an, wenn der "
                       "Bildschirm klein ist oder der Chip einer f\xC3\xBCr Handhelds ist. Deine Einstellungen eines "
                       "Spiels bleiben, wie sie sind.";
    handheld.type = "string";
    handheld.category = kCategory;
    handheld.value = settings.handheld;
    handheld.options = {{"auto", "Automatic", "Automatisch"}, {"on", "On", "An"}, {"off", "Off", "Aus"}};
    page.settings.push_back(std::move(handheld));
  }
  page.settings.push_back(Switch("fullscreen", "Fullscreen (also at start)", "Vollbild (auch beim Start)",
                                 "The launcher fills the screen and starts that way, for the TV or a handheld. F11 or "
                                 "Alt+Enter switch it too; --fullscreen on its command line (Steam's launch options) "
                                 "starts it in fullscreen whatever this says.",
                                 "Core of Light f\xC3\xBCllt den Bildschirm und startet auch so, f\xC3\xBCr den "
                                 "Fernseher oder einen Handheld. F11 oder Alt+Enter schalten auch um; --fullscreen "
                                 "in der Befehlszeile (Steams Startoptionen) startet es immer im Vollbild.",
                                 settings.fullscreen));
  data_page.settings.push_back(Switch(
      "auto_backup", "Back up saves", "Spielst\xC3\xA4nde sichern",
      "When a game starts and ends and every 60 minutes while it runs, a copy of each of its saves that "
      "changed (about 100 KB each; the newest 10 stay). RT on a card shows them and puts one back.",
      "Beim Start und Ende eines Spiels und alle 60 Minuten, w\xC3\xA4hrend es l\xC3\xA4uft, eine Kopie jedes "
      "Spielstands, der sich ge\xC3\xA4ndert hat (je etwa 100 KB; die neuesten 10 bleiben). RT auf einer "
      "Karte zeigt sie und holt einen zur\xC3\xBC" "ck.",
      settings.auto_backup));
  // A button: the games folder (games.h GamesFolder), chosen in the launcher's folder browser; the
  // games are looked for there again at once (copied ones too: another drive, a network drive, a
  // Linux folder under Proton).
  GameSetting folder;
  folder.cvar = "choose_games_dir";
  folder.en = "Games folder";
  folder.de = "Spiele-Ordner";
  folder.help_en = "Where your games are and where new ones go. The launcher finds the games in this folder and "
                   "in its subfolders, with their disc, also ones copied there from another PC (another drive, a "
                   "network drive, a Linux folder when it runs with Proton). A game installed somewhere else stays "
                   "where it is.";
  folder.help_de = "Wo deine Spiele liegen und wohin neue kommen. Core of Light findet die Spiele in diesem Ordner und "
                   "seinen Unterordnern, mit ihrer Disc, auch von einem anderen PC dorthin kopierte (ein anderes "
                   "Laufwerk, ein Netzlaufwerk, ein Linux-Ordner, wenn es mit Proton l\xC3\xA4uft). Ein woanders "
                   "installiertes Spiel bleibt, wo es ist.";
  folder.type = "action";
  {
    std::string en, de;
    GamesFolderLabels(en, de);
    folder.options = {{"", en, de}};
  }
  data_page.settings.push_back(std::move(folder));
  // A button: the data folder (data_move.h), picked in the same folder browser and moved there with
  // everything in it.
  GameSetting data;
  data.cvar = "choose_data_dir";
  data.en = "Data folder";
  data.de = "Ordner f\xC3\xBCr Spielst\xC3\xA4nde und Figuren";
  data.help_en = "Where the games keep your saves, achievements and figures, and where the launcher keeps "
                 "its profiles and settings: one folder for all six games. Picking another one moves "
                 "everything there; the old folder is deleted only when you say so.";
  data.help_de = "Wo die Spiele deine Spielst\xC3\xA4nde, Erfolge und Figuren ablegen und Core of Light seine "
                 "Profile und Einstellungen: ein Ordner f\xC3\xBCr alle sechs Spiele. Ein anderer Ordner "
                 "nimmt alles mit; der alte wird erst gel\xC3\xB6scht, wenn du es sagst.";
  data.type = "action";
  {
    std::string en, de;
    DataFolderLabels(en, de);
    data.options = {{"", en, de}};
  }
  data_page.settings.push_back(std::move(data));
  // A button: portable data on or off (#47), the data folder and the games folder next to the
  // launcher (skylanders-portal data_folder.h PortableFolder), moved there or back. Not the ZIP
  // launcher (portable.h), whose data stays in Documents.
  GameSetting portable;
  portable.cvar = "portable_data";
  portable.en = "Portable data (USB stick)";
  portable.de = "Spielst\xC3\xA4nde mitnehmen (USB-Stick)";
  portable.help_en = "For a stick or a drive that goes from PC to PC: your saves, achievements, figures, profiles "
                     "and settings move into a Skylanders folder next to Core of Light, and new games go into a "
                     "Games folder there. Any PC, any drive letter. Games already set up somewhere else stay "
                     "there: copy their folders into Games to take them along. Off moves your data back to "
                     "Documents\\Skylanders.";
  portable.help_de = "F\xC3\xBCr einen Stick oder ein Laufwerk, das von PC zu PC geht: Spielst\xC3\xA4nde, Erfolge, "
                     "Figuren, Profile und Einstellungen ziehen in einen Ordner Skylanders neben Core of Light, "
                     "neue Spiele kommen in einen Ordner Games daneben. Jeder PC, jeder Laufwerksbuchstabe. "
                     "Woanders eingerichtete Spiele bleiben, wo sie sind: Kopier ihre Ordner nach Games, um sie "
                     "mitzunehmen. Aus holt die Daten zur\xC3\xBC"
                     "ck nach Dokumente\\Skylanders.";
  portable.type = "action";
  {
    std::string en, de;
    PortableDataLabels(en, de);
    portable.options = {{"", en, de}};
  }
  data_page.settings.push_back(std::move(portable));
  // Two buttons: everything that's the player's into one file on the desktop, and back on a new PC
  // (data_transfer.h, #40).
  GameSetting export_data;
  export_data.cvar = "export_data";
  export_data.en = "Export my data";
  export_data.de = "Meine Daten exportieren";
  export_data.help_en = "For a new PC: your figures, saves (with their backups), achievements, profiles, the "
                        "launcher's settings and each game's settings in one file on the desktop. Not in it: the "
                        "games (set them up from your discs again), the pictures (the games make them again) and HD packs.";
  export_data.help_de = "F\xC3\xBCr einen neuen PC: deine Figuren, Spielst\xC3\xA4nde (mit Sicherungen), Erfolge, "
                        "Profile, die Einstellungen von Core of Light und jedes Spiels in einer Datei auf dem Desktop. Nicht "
                        "drin: die Spiele (richte sie wieder von deinen Discs ein), die Bilder (machen die Spiele neu) "
                        "und HD-Pakete.";
  export_data.type = "action";
  export_data.options = {{"", "Save to desktop", "Auf den Desktop"}};
  data_page.settings.push_back(std::move(export_data));
  // A button: one game's saves into a file (#161: a save for a friend, or for the Deck); the game and
  // the figures are picked next (LauncherUi::DrawExportGame).
  GameSetting export_game;
  export_game.cvar = "export_game";
  export_game.en = "Share one game's saves";
  export_game.de = "Spielst\xC3\xA4nde eines Spiels teilen";
  export_game.help_en = "One game's saves in a file on the desktop, for a friend or your other PC. You pick the game "
                        "next, and whether your figures come along. \"Import my data\" takes the file: there that "
                        "game's saves are backed up first, then replaced.";
  export_game.help_de = "Die Spielst\xC3\xA4nde eines Spiels in einer Datei auf dem Desktop, f\xC3\xBCr einen Freund "
                        "oder deinen anderen PC. Du w\xC3\xA4hlst gleich das Spiel und ob deine Figuren mitkommen. "
                        "\xE2\x80\x9EMeine Daten importieren\xE2\x80\x9C nimmt die Datei: Dort werden die "
                        "Spielst\xC3\xA4nde des Spiels erst gesichert und dann ersetzt.";
  export_game.type = "action";
  export_game.options = {{"", "Choose game", "Spiel w\xC3\xA4hlen"}};
  data_page.settings.push_back(std::move(export_game));
  GameSetting import_data;
  import_data.cvar = "import_data";
  import_data.en = "Import my data";
  import_data.de = "Meine Daten importieren";
  import_data.help_en = "Pick the file from \"Export my data\". Saves that are already here stay. When your settings or "
                        "Skylanders differ from the file's, you're asked whether to replace them; Skylanders are "
                        "backed up first. A file from \"Share one game's saves\" replaces that game's saves, once "
                        "you agree; yours are backed up first.";
  import_data.help_de = "W\xC3\xA4hle die Datei aus \xE2\x80\x9EMeine Daten exportieren\xE2\x80\x9C. Spielst\xC3\xA4nde, "
                        "die schon da sind, bleiben. Sind Einstellungen oder Skylander hier anders als in der Datei, "
                        "wirst du gefragt, ob sie ersetzt werden; Skylander werden vorher gesichert. Eine Datei aus "
                        "\xE2\x80\x9ESpielst\xC3\xA4nde eines Spiels teilen\xE2\x80\x9C ersetzt die Spielst\xC3\xA4nde "
                        "dieses Spiels, wenn du es sagst; deine werden vorher gesichert.";
  import_data.type = "action";
  import_data.options = {{"", "Choose file", "Datei w\xC3\xA4hlen"}};
  data_page.settings.push_back(std::move(import_data));
  // The games' updates without asking (#27, the owner's wish: on unless someone wants to keep a version).
  help_page.settings.push_back(Switch(
      "auto_update_games", "Update games automatically", "Spiele automatisch aktualisieren",
      "On: a game's new version is installed as soon as a check finds it, one game after the "
      "other (a running one after you close it).\nOff: the update waits on the game's card until you pick it.",
      "An: Findet die Suche eine neue Version eines Spiels, wird sie gleich installiert, "
      "ein Spiel nach dem anderen (ein laufendes erst nach dem Beenden).\nAus: Das Update wartet auf der "
      "Karte des Spiels, bis du es w\xC3\xA4hlst.",
      settings.auto_update_games));
  // The testers' round (W298): off, and no launcher finds those files without it.
  help_page.settings.push_back(Switch(
      "test_versions", "Test versions", "Testversionen",
      "For testers: new versions of the games and of Core of Light arrive about a day before everybody else gets them. They can still have faults, so tell me what you find on Discord. After switching it on, choose Check for updates.",
      "F\xC3\xBC" "r Tester: Neue Versionen der Spiele und von Core of Light kommen etwa einen Tag, bevor alle anderen sie bekommen. Sie k\xC3\xB6" "nnen noch Fehler haben, also schreib mir auf Discord, was dir auff\xC3\xA4" "llt. Nach dem Einschalten \xE2\x80\x9E" "Nach Updates suchen\xE2\x80\x9C" " w\xC3\xA4" "hlen.",
      settings.test_versions));
  // A button: the updates from GitHub (updates.h), looked for when A is pressed on it.
  GameSetting updates;
  updates.cvar = "check_updates";
  updates.en = "Check for updates";
  updates.de = "Nach Updates suchen";
  updates.help_en = "Asks GitHub for new versions of Core of Light and of every game (by itself at most every six hours). "
                    "A newer Core of Light offers to update itself; a game's update shows on its card.";
  updates.help_de = "Fragt bei GitHub nach neuen Versionen von Core of Light und aller Spiele (von selbst "
                    "h\xC3\xB6" "chstens alle sechs Stunden). Ein neueres Core of Light bietet an, sich zu aktualisieren; das "
                    "Update eines Spiels steht auf seiner Karte.";
  updates.type = "action";
  updates.options = {{"", "Check now", "Jetzt suchen"}};
  help_page.settings.push_back(std::move(updates));
  // A button: the report (problem_report.h), made by the launcher when A is pressed on it.
  GameSetting report;
  report.cvar = "report_problem";
  report.en = "Report a problem";
  report.de = "Problem melden";
  report.help_en = "Packs the latest logs and settings of every game, of their setups and of the launcher, "
                   "and a few facts about this PC (Windows, processor, memory, graphics card), into one text "
                   "file on the desktop. Your Windows user name, the computer's name and the names of your folders "
                   "are taken out. Send it along with what happened.";
  report.help_de = "Packt die letzten Logs und Einstellungen aller Spiele, ihrer Setups und von Core of Light sowie "
                   "ein paar Angaben zum PC (Windows, Prozessor, Arbeitsspeicher, Grafikkarte) in eine "
                   "Textdatei auf dem Desktop. Dein Windows-Benutzername, der Name des PCs und die Namen deiner "
                   "Ordner werden entfernt. Schick sie mit und schreib dazu, was passiert ist.";
  report.type = "action";
  report.options = {{"", "Create report", "Bericht erstellen"}};
  help_page.settings.insert(help_page.settings.begin(), std::move(report));  // what this tab is opened for
  out->pages.push_back(std::move(page));
  out->pages.push_back(std::move(data_page));
  out->pages.push_back(std::move(help_page));
  out->pages.push_back(SharedGraphicsPage(games));
  // The controllers (#35, the owner's idea: a click on a pad at the top): the vibration strength per
  // player, the same setting as each game's F4 > Controller, set here once for all games.
  GameSettingsPage pads{"Controller", "Controller", {}};
  for (int p = 0; p < 2; ++p) {
    GameSetting rumble;
    rumble.cvar = p == 0 ? "pad_rumble_p1" : "pad_rumble_p2";
    rumble.en = p == 0 ? "Vibration, player 1" : "Vibration, player 2";
    rumble.de = p == 0 ? "Vibration, Spieler 1" : "Vibration, Spieler 2";
    rumble.help_en = "How strongly this player's controller vibrates in every game (the same as F4 > Controller "
                     "in a game). The controller buzzes briefly at each change, so you feel the new strength; "
                     "saving writes it into all your games.";
    rumble.help_de = "Wie stark der Controller dieses Spielers in allen Spielen vibriert (wie F4 > Controller "
                     "im Spiel). Bei jeder \xC3\x84nderung vibriert er kurz, so sp\xC3\xBCrst du die neue "
                     "St\xC3\xA4rke; Speichern tr\xC3\xA4gt sie in alle deine Spiele ein.";
    rumble.type = "int";
    rumble.category = kCategory;
    rumble.value = std::to_string(settings.pad_rumble[p] < 0 ? 100 : settings.pad_rumble[p]);
    for (int v = 0; v <= 100; v += 10) {
      const std::string label = v == 0 ? std::string() : std::to_string(v) + " %";
      rumble.options.push_back({std::to_string(v), v == 0 ? "Off" : label, v == 0 ? "Aus" : label});
    }
    pads.settings.push_back(std::move(rumble));
  }
  out->pages.push_back(std::move(pads));
  // The keyboard's keys for all six games at once (#156, plotylty): the rows of each game's F4 > Keyboard,
  // saving writes them into every set-up game's settings file (LauncherUi). Each game's own page stays for
  // keys of its own.
  GameSettingsPage keyboard{"Keyboard", "Tastatur", {}};
  for (const KeyBinding& k : KeyBindings()) {
    GameSetting row;
    row.cvar = k.cvar;
    row.en = k.en;
    row.de = k.de;
    row.help_en = "The key for this controller button, in all your games (F4 > Keyboard in a game changes it "
                  "for that game only).\n\nPress A (or click), then the key you want. Esc keeps "
                  "the old one, Delete puts the default back. Saving writes it into every game.";
    row.help_de = "Die Taste f\xC3\xBCr diese Controller-Taste, in allen deinen Spielen (F4 > Tastatur im Spiel "
                  "\xC3\xA4ndert sie nur f\xC3\xBCr dieses Spiel).\n\nA (oder ein Klick), dann "
                  "die gew\xC3\xBCnschte Taste. Esc l\xC3\xA4sst die alte, Entf holt die Standardtaste. Speichern "
                  "tr\xC3\xA4gt sie in jedes Spiel ein.";
    row.type = "key";
    row.category = kKeyBindingCategory;
    row.key_default = k.sdk_default;
    const auto it = keys.find(k.cvar);
    row.value = it == keys.end() ? std::string(k.sdk_default) : it->second;
    keyboard.settings.push_back(std::move(row));
  }
  out->pages.push_back(std::move(keyboard));
  return out;
}

GameSettingsPage OneGameRows(const std::string& key) {
  GameSettingsPage page{"Language and figures", "Sprache und Figuren", {}};
  const bool imaginators = key == "imaginators", superchargers = key == "superchargers";
  if (!imaginators && !superchargers) return page;
  // A button: Imaginators figures from a folder (figure_import.h, #34), checked by the game itself.
  GameSetting import;
  import.cvar = "import_im_figures";
  import.en = "Import Imaginators figures";
  import.de = "Imaginators-Figuren importieren";
  import.help_en = "Imaginators' own toys (Senseis, creation crystals, chests) can't be made, only copied from "
                   "real figures. Pick a folder with such figure files (subfolders count too): Imaginators "
                   "checks each one itself, and only the ones it accepts are added to your figures (with their "
                   "file names). A figure you have already stays as it is.";
  import.help_de = "Die eigenen Spielzeuge von Imaginators (Sensei, Kristalle, Truhen) lassen sich nicht "
                   "erstellen, nur von echten Figuren kopieren. W\xC3\xA4hle einen Ordner mit solchen "
                   "Figurendateien (Unterordner z\xC3\xA4hlen mit): Imaginators pr\xC3\xBC" "ft jede selbst, und nur "
                   "die, die es annimmt, kommen zu deinen Figuren (mit ihrem Dateinamen). Eine Figur, die du "
                   "schon hast, bleibt, wie sie ist.";
  import.type = "action";
  import.options = {{"", "Choose folder", "Ordner w\xC3\xA4hlen"}};
  if (imaginators) page.settings.push_back(std::move(import));
  // A button: Imaginators in another language from its PS3 disc (language_import.h; the owner's
  // wish, 2026-10-25); its value says which one it speaks (LauncherUi::LanguageLabel).
  GameSetting im_language;
  im_language.cvar = "im_language";
  im_language.en = "Imaginators language";
  im_language.de = "Imaginators-Sprache";
  im_language.help_en = "The European Xbox 360 discs of Imaginators speak two languages each: Spanish and Italian, or "
                        "French and Dutch. Your PS3 disc of the game has more: pick English, German or French, then "
                        "the PS3 disc (a decrypted .iso or its unpacked folder), and the launcher puts that "
                        "language's texts, voices and movies into your Imaginators. About a minute; your saves "
                        "stay. The disc's own languages come back here too.";
  im_language.help_de = "Die europ\xC3\xA4ischen Xbox-360-Discs von Imaginators sprechen je zwei Sprachen: Spanisch "
                        "und Italienisch oder Franz\xC3\xB6sisch und Niederl\xC3\xA4ndisch. Deine PS3-Disc des Spiels "
                        "hat mehr: W\xC3\xA4hle Englisch, Deutsch oder Franz\xC3\xB6sisch, "
                        "dann die PS3-Disc (eine entschl\xC3\xBCsselte .iso oder ihren entpackten Ordner), und Core of Light "
                        "bringt Texte, Stimmen und Filme dieser Sprache in dein Imaginators. Etwa eine Minute; "
                        "Spielst\xC3\xA4nde bleiben. Hier kommen auch die Sprachen der Disc zur\xC3\xBC" "ck.";
  im_language.type = "action";
  im_language.options = {{"", "Choose", "W\xC3\xA4hlen"}};
  if (imaginators) page.settings.push_back(std::move(im_language));
  // SuperChargers in another language from another Xbox 360 disc of the game (#77): its value says
  // which one it speaks and in whose place (LauncherUi::LanguageLabel).
  GameSetting sc_language;
  sc_language.cvar = "sc_language";
  sc_language.en = "SuperChargers language";
  sc_language.de = "SuperChargers-Sprache";
  sc_language.help_en = "Each European disc of SuperChargers speaks two of its six languages. Another Xbox 360 disc of "
                        "the game has others, even one that can't run here itself (another edition): pick the language, "
                        "then that disc (its .iso or unpacked folder), and the launcher puts its texts, voices and movies "
                        "into your SuperChargers, in place of one of its two languages. A few minutes, and about 2.5 GB "
                        "for a copy of your disc's own movies; your saves stay. The disc's own languages come back here "
                        "too.";
  sc_language.help_de = "Jede europ\xC3\xA4ische Disc von SuperChargers spricht zwei seiner sechs Sprachen. Eine andere "
                        "Xbox-360-Disc des Spiels hat andere, auch eine, die hier selbst nicht l\xC3\xA4uft (eine andere "
                        "Fassung): W\xC3\xA4hle die Sprache, dann diese Disc (ihre .iso oder ihren entpackten Ordner), und "
                        "Core of Light bringt Texte, Stimmen und Filme in dein SuperChargers, anstelle einer seiner zwei "
                        "Sprachen. Ein paar Minuten und etwa 2,5 GB f\xC3\xBCr eine Kopie der Filme deiner Disc; "
                        "Spielst\xC3\xA4nde bleiben. Hier kommen auch die Sprachen der Disc zur\xC3\xBC" "ck.";
  sc_language.type = "action";
  sc_language.options = {{"", "Choose", "W\xC3\xA4hlen"}};
  if (superchargers) page.settings.push_back(std::move(sc_language));
  // The Wii U figures from the player's own Wii U game (wiiu_figures.h, #56): SkyP4tcher's converters; the value says
  // whether they are in (LauncherUi::WiiuLabel), pressing again takes them out. Linux too since #173 (its own package).
  const std::string converter_size = WiiuFigures::PackageSize();
  for (const bool sc : {true, false}) {
    if (!WiiuFigures::Supported()) break;  // no package for this platform (arm64 Linux): no rows
    if (sc ? !superchargers : !imaginators) continue;
    GameSetting wiiu;
    wiiu.cvar = sc ? "sc_wiiu" : "im_wiiu";
    wiiu.en = "Wii U figures";
    wiiu.de = "Wii-U-Figuren";
    wiiu.help_en = texts::Fill(T("The Wii U version of %s has Nintendo figures the Xbox 360 one lacks. Pick your own Wii U game, Cemu's .wua as it is or "
                                 "the extracted folder, and SkyP4tcher's converter puts them into your Xbox 360 game (the portal menu shows them under "
                                 "Nintendo). The converter is downloaded once (%s); the conversion takes a few minutes. Your "
                                 "game's original files are kept, and pressing here again puts them back."),
                               {sc ? "SuperChargers" : "Imaginators", converter_size});
    wiiu.help_de = std::string("Die Wii-U-Version von ") + (sc ? "SuperChargers" : "Imaginators") +
                   " hat Nintendo-Figuren, die der Xbox-360-Version fehlen. W\xC3\xA4hle dein eigenes Wii-U-Spiel, "
                   "Cemus .wua, wie sie ist, oder den entpackten Ordner, und SkyP4tchers Konverter bringt sie in dein "
                   "Xbox-360-Spiel (das "
                   "Portal-Men\xC3\xBC zeigt sie unter Nintendo). Der Konverter wird einmal geladen (" + converter_size +
                   "); die "
                   "Umwandlung dauert ein paar Minuten. Die Originaldateien des Spiels bleiben erhalten, und noch "
                   "einmal dr\xC3\xBC" "cken holt sie zur\xC3\xBC" "ck.";
    wiiu.type = "action";
    wiiu.options = {{"", "Add", "Hinzuf\xC3\xBCgen"}};
    page.settings.push_back(std::move(wiiu));
  }
  // The packed Xbox 360 update from the player's own console (title_update_import.h); the value says whether one is in
  // (LauncherUi::UpdateLabel), pressing again takes it out.
  GameSetting update;
  update.cvar = superchargers ? "import_sc_update" : "import_im_update";  // "import_*": its symbol (setting_look.h)
  update.en = "Title update";
  update.de = "Titel-Update";
  update.help_en = std::string(superchargers ? T("The Xbox 360 update of SuperChargers brings the Racing Action Pack tracks. ")
                                             : T("The Xbox 360 update of Imaginators brings two levels, Cursed Tiki Temple "
                                               "and Lost Imaginite Mines. ")) +
                   T("It only works with the USA disc. Pick the packed update from your own console, one big file without "
                   "an ending such as tu00000006_00000000, and it is checked and unpacked. With the update the game "
                   "keeps saves of its own; your saves are copied over at the first start. Pressing here again takes the "
                   "update out.");
  update.help_de = std::string(superchargers ? "Das Xbox-360-Update von SuperChargers bringt die Strecken des Racing Action "
                                               "Packs. "
                                             : "Das Xbox-360-Update von Imaginators bringt zwei Level, Cursed Tiki Temple "
                                               "und Lost Imaginite Mines. ") +
                   "Es l\xC3\xA4uft nur mit der USA-Disc. W\xC3\xA4hle das gepackte Update von deiner eigenen Konsole, eine "
                   "gro\xC3\x9F" "e Datei ohne Endung, etwa tu00000006_00000000: Sie wird gepr\xC3\xBC" "ft und entpackt. Mit "
                   "dem Update hat das Spiel eigene Spielst\xC3\xA4nde; deine werden beim ersten Start kopiert. Noch einmal "
                   "dr\xC3\xBC" "cken nimmt das Update heraus.";
  update.type = "action";
  update.options = {{"", "Choose file", "Datei w\xC3\xA4hlen"}};
  page.settings.push_back(std::move(update));
  return page;
}

}  // namespace coreoflight
