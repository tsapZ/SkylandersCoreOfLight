#include "launcher_ui.h"
#include "game_font.h"
#include "hints.h"

#include <utility>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <string_view>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "exit_code_text.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "launcher_texts.h"
#include "nxe_art.h"
#include "pad_state.h"
#include "pe_imports.h"
#include "plain_errors.h"
#include "platform.h"
#include "portal/data_folder.h"
#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"
#include "portal/key_binds.h"
#include "game_files.h"
#include "gpu_tier.h"
#include "handheld.h"
#include "hub_log.h"
#include "key_names.h"
#include "launcher_style.h"
#include "problem_report.h"
#include "profiles.h"
#include "saves.h"
#include "portal_rex/stone_portal.h"
#include "profile_rules.h"
#include "textures.h"
#include "whats_new.h"
#include "wua_unpack.h"

namespace sp = skylanders::portal;
namespace binds = skylanders::portal::key_binds;

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kGoldDark = Rgba(170, 120, 20);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);

// Each game's colour on its card (a plain accent, no artwork).

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* text,
          float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text, nullptr, wrap);
}

float TextWidth(ImFont* font, float size, const char* text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
}

// A hint: the controller button or the keyboard key (hints.h), and what it does.
float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col,
           const char* label, const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f}, {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f},
                button);  // a click on it presses the button (hints.h)
  return x + TextWidth(font, size, label) + size * 1.2f;
}

// The same inside a dialog's button, which takes its own clicks (no second press from the hint).
void ButtonHint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col,
                const char* label) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
}

// The start screen's look follows morpheus284's concept (#78): a Skylands sky, framed cards, a title
// plate in the middle and a bar with the buttons at the bottom. Everything here is drawn from shapes
// and text; the pictures on it (the disc's tile, the figures) come from the player's own discs.

// A sky: light blue at the top, deeper below, with soft clouds drifting slowly (standing still
// with the "Animationen" setting off).
void DrawSky(ImDrawList* dl, float width, float height, float u, bool animate) {
  dl->AddRectFilledMultiColor({0, 0}, {width, height}, Rgba(58, 128, 210), Rgba(78, 148, 222), Rgba(36, 98, 186),
                              Rgba(30, 86, 172));
  // Floating islands far off at the top left, dark against the sky: a flat top and a rocky point
  // below each, a tower on the big one.
  const ImU32 isle = Rgba(40, 92, 168, 110);
  auto island = [&](float cx, float cy, float w2, float depth) {
    const ImVec2 rock[5] = {{cx - w2, cy}, {cx + w2, cy}, {cx + w2 * 0.55f, cy + depth * 0.45f},
                            {cx + w2 * 0.1f, cy + depth}, {cx - w2 * 0.45f, cy + depth * 0.5f}};
    dl->AddConvexPolyFilled(rock, 5, isle);
  };
  island(220 * u, 110 * u, 120 * u, 150 * u);
  dl->AddRectFilled({205 * u, 66 * u}, {225 * u, 110 * u}, isle);
  dl->AddTriangleFilled({198 * u, 68 * u}, {232 * u, 68 * u}, {215 * u, 48 * u}, isle);
  island(70 * u, 60 * u, 60 * u, 90 * u);
  island(370 * u, 150 * u, 34 * u, 60 * u);
  island(300 * u, 236 * u, 18 * u, 34 * u);
  const float t = animate ? float(ImGui::GetTime()) : 0.0f;
  // Clouds: a fixed handful of puffs each, from a small generator so they look the same every frame.
  uint32_t seed = 0x9E3779B9u;
  auto next = [&seed]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return float(seed & 0xFFFF) / 65535.0f;
  };
  // Big white clouds: a flat, slightly shaded base and round puffs piled on it, brighter at the top.
  for (int cloud = 0; cloud < 16; ++cloud) {
    const float depth = 0.35f + 0.65f * next();  // nearer clouds are bigger, brighter and quicker
    const float span = width + 700 * u;
    float cx = next() * span + t * 5.0f * depth * u;
    cx = std::fmod(cx, span) - 350 * u;
    // Most of them low and at the sides, as in a sky seen from above the clouds.
    const float cy = height * (cloud % 3 == 0 ? 0.05f + 0.25f * next() : 0.55f + 0.45f * next());
    const float size = (50 + 80 * depth) * u;
    const int alpha = int(70 + 120 * depth);
    dl->AddEllipseFilled({cx, cy + size * 0.3f}, {size * 2.2f, size * 0.45f}, Rgba(205, 225, 245, alpha), 0.0f, 48);
    const int puffs = 6 + int(next() * 6);
    for (int p = 0; p < puffs; ++p) {
      const float px = cx + (next() - 0.5f) * size * 3.2f;
      const float r = size * (0.3f + 0.4f * next());
      const float py = cy - r * 0.35f + (next() - 0.5f) * size * 0.25f;
      // Soft edges: three circles, each a third of the cloud's white, the smallest in the middle.
      dl->AddCircleFilled({px, py + r * 0.15f}, r, Rgba(200, 222, 245, alpha / 3), 36);  // its shaded side
      dl->AddCircleFilled({px, py}, r * 0.86f, Rgba(255, 255, 255, alpha / 3), 36);
      dl->AddCircleFilled({px, py - r * 0.05f}, r * 0.68f, Rgba(255, 255, 255, alpha / 3), 36);
    }
  }
}

// The title's half width (the logo, or the stone plate without it) and its centre: the window's middle, or
// left of the profile and the controllers at the top right when the window is narrow.
constexpr float kLogoHeight = 152;  // the logo's height, in u (196 until the places under the cards, 2026-12-22)
float TitlePlateHalf(ImFont* bold, float u) {
  return std::max(kLogoHeight * u * 770.0f / 366.0f * 0.5f, TextWidth(bold, 54 * u, "CORE OF LIGHT") * 0.5f + 64 * u);
}
float TitlePlateCenter(ImFont* bold, float width, float badge_left, float u) {
  return std::max(TitlePlateHalf(bold, u) + 24 * u, std::min(width * 0.5f, badge_left - TitlePlateHalf(bold, u) - 24 * u));
}

// The title as in the concept (#78; the owner 2026-11-13 and again 2026-11-16: the Skylanders logo from the
// game): the logo from the player's own Spyro's Adventure disc, whose dashboard background (nxebg.jpg,
// 1920x1080) has it on plain dark blue (16, 40, 88) at 570,350 (770x366); that blue made clear at run time,
// so nothing of it is in the repository. Its "SPYRO'S ADVENTURE" is covered by our CORE OF LIGHT band, bent
// like the subtitle, in the logo's own look (the owner, 2026-11-16: no gold dashes, no rough edges); the
// elements' symbols stay under it. False without the picture (no Spyro's Adventure set up, --no_game_art):
// then the plate below is drawn instead.
bool DrawTitleLogo(ImDrawList* dl, ImFont* bold, const std::filesystem::path& ssa_background, float cx, float u) {
  const ImTextureID logo = LoadTextureKeyed(ssa_background, 570, 350, 770, 366, 0x102858, 10, 28);
  if (!logo) return false;
  const float lh = kLogoHeight * u, lw = lh * 770.0f / 366.0f;
  const ImVec2 a{cx - lw * 0.5f, 12 * u};
  dl->AddImage(logo, a, {a.x + lw, a.y + lh});
  // Our name in the place of its "SPYRO'S ADVENTURE", as the later games' own subtitles sit there (the owner, 2026-12-22: the
  // band lay on it like glued on): our own letters pulled into the same arch, cut for exactly this picture.
  if (const ImTextureID subtitle = LoadUiTexture(kUiSubtitle)) {
    dl->AddImage(subtitle, a, {a.x + lw, a.y + lh});
    return true;
  }
  // The band follows the subtitle's arc (measured on a grid, 2026-11-13): its letters run from 14.5 % to
  // 86 % of the logo's width, 49-65 % of its height in the middle and 56-78 % at the ends, bigger there.
  // So the band's edges are parabolas over t = -1 .. 1 (left to right), a little beyond the letters.
  const float half = lw * 0.375f;
  auto top = [&](float t) { return a.y + lh * (0.455f + 0.09f * t * t); };
  auto bottom = [&](float t) { return a.y + lh * (0.672f + 0.125f * t * t); };
  auto middle = [&](float t) { return (top(t) + bottom(t)) * 0.5f; };
  DrawTitleBand(dl, cx, half, top, bottom, u);
  // CORE OF LIGHT letter by letter, each on the band's middle line where it stands (no turning: the arc is
  // gentle where the name is).
  const char* title = "CORE OF LIGHT";
  const float band = bottom(0) - top(0);
  float size = band * 0.76f;
  while (TextWidth(bold, size, title) > half * 1.5f && size > 8) size -= 1;
  const float tw = TextWidth(bold, size, title);
  float x = cx - tw * 0.5f;
  for (const char* p = title; *p; ++p) {
    const char letter[2] = {*p, 0};
    const float w = TextWidth(bold, size, letter);
    const float y = middle((x + w * 0.5f - cx) / half) - size * 0.5f;
    GoldText(dl, bold, size, {x, y}, u, letter);
    x += w;
  }
  return true;
}

// Without the logo (no Spyro's Adventure set up, --no_game_art): CORE OF LIGHT in gold on a straight band with
// the same look, centred on `cx`. Our own lettering, nobody's logo. Returns the band's bottom.
float DrawTitlePlate(ImDrawList* dl, ImFont* bold, float cx, float u) {
  if (const ImTextureID plain = LoadUiTexture(kUiPlainTitle)) {
    const float h = 132 * u, w = h * 1920.0f / 570.0f, y = 18 * u;
    dl->AddImage(plain, {cx - w * 0.5f, y}, {cx + w * 0.5f, y + h});
    return y + h;
  }
  const char* title = "CORE OF LIGHT";
  const float size = 54 * u, tw = TextWidth(bold, size, title);
  const float top = 28 * u, h = 80 * u, half = tw * 0.5f + 40 * u;
  DrawTitleBand(dl, cx, half, [&](float) { return top; }, [&](float) { return top + h; }, u);
  const float ty = top + (h - size) * 0.5f;
  GoldText(dl, bold, size, {cx - tw * 0.5f, ty}, u, title);
  return top + h;
}


// Spyro's Adventure's attack rows as the game takes them, from its settings file.
binds::AttackRows SpyroAttackRows(const std::unordered_map<std::string, std::string>& settings) {
  const auto from_file = [&](const char* row) -> std::optional<std::string> {
    const auto it = settings.find(row);
    if (it == settings.end()) return std::nullopt;
    return it->second;
  };
  return binds::SpyroRows({from_file("keybind_a"), from_file("keybind_x"), from_file("keybind_y")});
}

// One of them, or null: any other key is the same in all games.
const std::string* SpyroRow(const binds::AttackRows& rows, std::string_view cvar) {
  if (cvar == "keybind_a") return &*rows.a;
  if (cvar == "keybind_x") return &*rows.x;
  if (cvar == "keybind_y") return &*rows.y;
  return nullptr;
}

std::string JoinKeys(const std::string& keys, const std::string& clicks) {
  return keys.empty() || clicks.empty() ? keys + clicks : keys + "," + clicks;
}

}  // namespace

void LauncherUi::Init(const std::filesystem::path& launcher_dir, ImFont* regular, ImFont* bold) {
  launcher_dir_ = launcher_dir;
  // The portable launcher (portable.h): what its last update left goes first.
  portable_ = IsPortable(launcher_dir);
  if (portable_) RemoveUpdateLeftovers(launcher_dir);
  // An AppImage runs from a read-only mount: it can't swap its own files (DrawHubUpdate).
#ifndef _WIN32
  appimage_ = std::getenv("APPIMAGE") != nullptr;
  if (appimage_) HubLog("launcher: AppImage, a new version comes as a new file from the release page");
#endif
  regular_ = regular;
  bold_ = bold;
  // What is still in the old per-game folders goes into the one data folder first (data_move.h), so
  // the figures, saves and profiles below are read from there; the old ones are offered for deleting.
  // Not with portable data (#47): a PC the stick visits keeps its own old folders.
  if (skylanders::PortableFolder().empty()) MoveOldData();
  // Looked at before the launcher writes anything there itself.
  const bool has_player_data = HasPlayerData(SkylandersDir());
  hub_ = LoadHubSettings();
  ApplyHubSettings();
  old_data_ = OldDataToDelete();
  ask_old_data_ = !old_data_.empty() && !hub_.old_data_kept;
  work_ = std::make_shared<UpdateWork>();
  if (!Offline()) releases_ = LoadKnownReleases();  // --offline: no release, nothing to download
  Refresh();
  if (!Offline() && UpdateCheckDue()) StartUpdateCheck(false, "the last check is over six hours old");
  else AutoUpdateGames();  // updates the last check found and that weren't installed yet
  // The first-run setup: on a first start with no game there (a friend's PC, not a developer's).
  // A new installation is asked for the main profile's name in it, or on that page alone with games there already.
  const bool ask_name =
      AsksForName(has_player_data, hub_.ask_name, !GivenName(LoadProfiles(german_).front()).empty());
  if (!hub_.setup_done && std::none_of(found_.begin(), found_.end(), [](const Found& f) { return !f.exe.empty(); })) {
    setup_.Open(ask_name, !Offline());
  } else if (ask_name && !Offline()) {
    setup_.OpenForName();
  }
  if (ask_name && !Offline()) {
    // Closed before there is a name: asked again next time, though the settings file is there by then.
    std::error_code ec;
    std::filesystem::create_directories(HubSettingsFile().parent_path(), ec);
    WriteGameSetting(HubSettingsFile(), "Hub", "ask_name", "bool", "true");
  }
}

void LauncherUi::ApplyHubSettings() {
  SetMenuLanguage(MenuLanguage(hub_));
  german_ = HubGerman(hub_);
  // Handheld mode (#39): bigger screens (hints.h UiScale), games set up at 1x.
  g_handheld_active = HandheldActive(hub_.handheld);
  g_ui_zoom = g_handheld_active ? kHandheldZoom : 1.0f;
  // The games' folder chosen in the setup, unless the command line or coreoflight.ini set one.
  if (!hub_.games_dir.empty() && !GamesFolderChosen()) {
    // Under Wine through Z:\var\home rather than the /home link (RealFolder).
    SetInstallDir(RealFolder(FolderFromStored(hub_.games_dir)));
  }
  settings_.Init(regular_, bold_, german_);
  hub_screen_.Init(regular_, bold_, german_);
  browser_.Init(regular_, bold_, german_);
  folder_browser_.Init(regular_, bold_, german_, true);
  figures_screen_.Init(regular_, bold_, german_);
  profiles_screen_.Init(regular_, bold_, german_);
  achievements_screen_.Init(regular_, bold_, german_);
  ds3_screen_.Init(regular_, bold_, german_);
  saves_screen_.Init(regular_, bold_, german_);
  coop_screen_.Init(regular_, bold_, german_);
  modes_screen_.Init(regular_, bold_, german_);
  first_screen_.Init(regular_, bold_, german_);
  setup_.Init(regular_, bold_, german_);
}

void LauncherUi::Refresh() {
  FindGames(found_, launcher_dir_);
  coop_available_ = !CoopAddonPath().empty();
  setups_.clear();
  installed_versions_.clear();
  for (size_t i = 0; i < AllGames().size(); ++i) {
    setups_.push_back(FindSetup(AllGames()[i], launcher_dir_));
    installed_versions_.push_back(i < found_.size() && !found_[i].exe.empty()
                                      ? InstalledVersion(AllGames()[i], found_[i].exe)
                                      : std::string());
  }
  // Names and buttons in the games' own fonts (game_font.h), read once a page wants one.
  if (bold_ != regular_) {
    std::vector<FontDisc> discs;
    for (size_t i = 0; i < AllGames().size(); ++i) {
      const bool there = i < found_.size() && !found_[i].exe.empty();
      discs.push_back({AllGames()[i].key, there ? found_[i].rom : std::filesystem::path()});
    }
    SetGameFonts(std::move(discs), regular_, bold_, HubLog);
  }
  update_put_off_.resize(AllGames().size(), false);
  ApplyReleases();
  LoadProfiles(german_);
  figures_ = CountFigures();
  run_kind_ = ActiveRunKind(found_);  // not only once the profiles or the modes page were open
  // The figure library's files read ahead on a worker, so its first open doesn't stand the UI still.
  figures_screen_.Prewarm(FiguresDir());
  const std::vector<GameAchievements> before = achievements_;
  CountAchievements();
  // A platinum trophy since the last look (a game ended with its last achievement): shown once.
  for (size_t i = 0; i < before.size() && i < achievements_.size(); ++i) {
    if (before[i].known && !before[i].platinum && achievements_[i].platinum) {
      platinum_new_ = int(i);
      platinum_until_ = -12.0;  // 12 s from the next frame on (Draw)
    }
  }
  // A game may have been rebuilt or set up meanwhile: its settings are read again when needed.
  loaders_.assign(found_.size(), SettingsLoader());
  FindArt();
  // Start on the game the active profile saved last, else on the newest installed one. Later
  // refreshes (a game ended, a disc set up) keep the card the owner is on.
  if (selection_made_ && selected_ < found_.size() && !found_[selected_].exe.empty()) return;
  bool chosen = false;
  uint64_t newest_save = 0;
  for (size_t i = 0; i < found_.size() && i < last_saved_.size(); ++i) {
    if (!found_[i].exe.empty() && last_saved_[i] > newest_save) {
      newest_save = last_saved_[i];
      selected_ = i;
      chosen = true;
    }
  }
  for (size_t i = found_.size(); !chosen && i-- > 0;) {
    if (!found_[i].exe.empty()) {
      selected_ = i;
      chosen = true;
    }
  }
  selection_made_ = chosen;
}

void LauncherUi::FindArt() {
  tile_art_.assign(found_.size(), {});
  background_art_.assign(found_.size(), {});
  for (size_t i = 0; i < found_.size() && i < AllGames().size(); ++i) {
    if (found_[i].exe.empty() || found_[i].rom.empty()) continue;
    // Next to the pictures the game itself leaves (Documents\Skylanders\Pictures\<game>).
    const std::filesystem::path cache = MainFiguresDir().parent_path() / "Pictures" /
                                        std::filesystem::path(reinterpret_cast<const char8_t*>(AllGames()[i].name_en));
    tile_art_[i] = NxeArt(found_[i].rom, cache, "nxeslot.jpg");
    background_art_[i] = NxeArt(found_[i].rom, cache, "nxebg.jpg");
  }
  SetGameBackgrounds(background_art_);
  SetGameTiles(tile_art_);
}

void LauncherUi::CountAchievements() {
  achievements_.clear();
  last_saved_.clear();
  play_seconds_.clear();
  for (size_t i = 0; i < AllGames().size(); ++i) {
    achievements_.push_back(
        LoadAchievements(AllGames()[i], ActiveProfile(), i < found_.size() ? found_[i].exe : std::filesystem::path()));
    play_seconds_.push_back(PlaySeconds(ActiveProfile(), AllGames()[i].key));
    last_saved_.push_back(i < found_.size() && !found_[i].exe.empty() ? LastSaved(ActiveProfile(), found_[i].exe)
                                                                        : 0);
  }
}

void LauncherUi::UpdateImport() {
  const DiscImport::Phase phase = import_.phase();
  if (phase == import_seen_) return;
  if (phase == DiscImport::Phase::kDone) {
    const int game = import_.game();
    Refresh();  // the disc check again
    if (game >= 0) selected_ = size_t(game);
    // The game may have a newer version that the last check (up to six hours ago) didn't see: one
    // that takes this disc, for example (a player's other pressing before Trap Team had it).
    if (game >= 0) RequestUpdateCheck(std::string("a disc was set up for ") + AllGames()[size_t(game)].name_en);
    // Its title music again, now that the disc is there.
    if (game >= 0 && size_t(game) < export_tried_.size()) export_tried_[size_t(game)] = false;
  }
  if (phase == DiscImport::Phase::kDone || phase == DiscImport::Phase::kFailed) {
    // Why not, or which files are damaged: to read.
    import_shown_until_ = ImGui::GetTime() + (phase == DiscImport::Phase::kFailed || import_.damaged() ? 30.0 : 10.0);
  }
  import_seen_ = phase;
}

// How long a game's install may run before it counts as stuck. A Windows setup can wait for an answer nobody sees; the
// Linux script (game_install.h) asks nothing and only a slow drive holds it up: SuperChargers' update on a Steam Deck's
// SD card was stopped after five minutes (#253's report).
#ifdef _WIN32
constexpr double kInstallLimitSeconds = 300.0;
#else
constexpr double kInstallLimitSeconds = 1800.0;
#endif

// A game's setup running from its card: when it ends, the games are looked for again; the card
// then asks for the disc ("Disc einlesen" on A). It copies about 100 MB, a few seconds.
void LauncherUi::UpdateInstall() {
  if (!install_process_) return;
  int64_t code = 3;
  if (IsProcessRunning(install_process_, 0, &code)) {
    if (ImGui::GetTime() - install_since_ < kInstallLimitSeconds) return;
    TerminateAndCloseProcess(install_process_);
    code = 3;
  } else {
    CloseProcessHandle(install_process_);
  }
  const size_t game = install_game_;
  Refresh();
  const std::string name = german_ ? AllGames()[game].name_de : AllGames()[game].name_en;
  const bool update = std::exchange(install_is_update_, false);
  if (code == 0 && game < found_.size() && !found_[game].exe.empty()) {
    selected_ = game;
    const std::string version = game < installed_versions_.size() ? installed_versions_[game] : std::string();
    HubLog("install: " + std::string(AllGames()[game].name_en) + (update ? " updated to " : " installed, ") +
           (version.empty() ? std::string("version unknown") : version));
    if (update) {
      error_ = name + (german_ ? " wurde aktualisiert (" : T(" was updated (")) + version + ")";
    } else {
      error_ = name + (german_ ? " ist installiert. A: die Disc einlesen" : T(" is installed. A: add the disc"));
    }
  } else {
    if (update_total_ && update) update_failed_.push_back(name);  // "Alle aktualisieren" sums it up
    const std::string why = GameInstallError(game);
    HubWarn("install: " + std::string(AllGames()[game].name_en) + (update ? " update" : " install") +
            " stopped, code " + std::to_string(code) + (why.empty() ? std::string() : ": " + why));
    const std::string plain = GameInstallText(why, german_);
    install_note_ = plain;
    char text[512];
    // code is an int64_t: %lld (a %d took 32 bits of it, the Linux build warned).
    std::snprintf(text, sizeof(text), german_ ? "%s: Installation abgebrochen (Code %lld)%s%s" : T("%s: installation stopped (code %lld)%s%s"),
                  name.c_str(), static_cast<long long>(code), plain.empty() ? "" : ": ", plain.c_str());
    error_ = text;
  }
  ShowNotice(code == 0 && game < found_.size() && !found_[game].exe.empty() ? NoticeKind::kGood : NoticeKind::kBad, 8.0);
}

namespace {

// A game's newest log file and when it was written last; empty without one.
std::filesystem::path NewestGameLog(const Found& found, std::filesystem::file_time_type& newest_time) {
  namespace fs = std::filesystem;
  fs::path newest;
  std::error_code ec;
  for (const fs::path& dir : {found.workdir / "logs", found.exe.parent_path() / "logs"}) {
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
      if (!entry.is_regular_file(ec) || entry.path().extension() != ".log") continue;
      const auto time = entry.last_write_time(ec);
      if (newest.empty() || time > newest_time) {
        newest = entry.path();
        newest_time = time;
      }
    }
  }
  return newest;
}

// The end of the log of the game that just ended, if that is from the last two minutes (a game that ends before it has a
// log leaves an older run's as the newest); empty otherwise.
std::string FreshLogEnd(const Found& found) {
  std::filesystem::file_time_type time{};
  const std::filesystem::path log = NewestGameLog(found, time);
  if (log.empty() || std::filesystem::file_time_type::clock::now() - time > std::chrono::minutes(2)) return {};
  std::ifstream in(log, std::ios::binary);
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg(), part = std::min<std::streamoff>(size, 64 * 1024);
  if (size <= 0) return {};
  std::string end(size_t(part), '\0');
  in.seekg(size - part);
  in.read(end.data(), part);
  end.resize(size_t(std::max<std::streamsize>(in.gcount(), 0)));
  return end;
}

// The game's own message when it stopped with one (exit code 2: its Fatal(), a message box and an
// "[error]" line in its log): the last error line of its newest log, continued lines joined.
std::string GameErrorMessage(const Found& found) {
  std::filesystem::file_time_type time{};
  const std::filesystem::path newest = NewestGameLog(found, time);
  if (newest.empty()) return {};
  std::ifstream in(newest, std::ios::binary);
  std::string message;
  bool in_error = false;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t at = line.find("] [error] ");
    if (at != std::string::npos) {
      // "[time] [error] [core] [t123] text": the text after the thread's tag.
      size_t text = line.find("] ", line.find("[t", at + 10));
      text = text == std::string::npos ? at + 10 : text + 2;
      message = line.substr(text);
      in_error = true;
    } else if (in_error && !line.empty() && line[0] != '[') {
      message += " / " + line;  // the message's next lines
    } else {
      in_error = false;
    }
  }
  return message.size() > 400 ? message.substr(0, 400) + " ..." : message;
}

}  // namespace

void LauncherUi::GameExitCode(unsigned long code, bool still_running) {
  starting_ = false;
  // A 3DS game (the 3DS screen): its own runtime, no crash report for an Xbox 360 game.
  if (ds3_process_) {
    ds3_process_ = false;
    AddPlaySeconds(running_profile_, ds3_key_, (MonotonicMs() - running_since_) / 1000);
    ds3_screen_.GameEnded();
    char line[64];
    std::snprintf(line, sizeof(line), "3DS: the game ended, exit code 0x%08lX", code);
    HubLog(line);
    return;
  }
  // The co-op guest's window (no game of ours ran here): its end is no crash report either.
  if (coop_process_) {
    coop_process_ = false;
    coop_screen_.GuestEnded();  // after a drop: "Join again" (#65)
    char line[80];
    if (still_running) {
      std::snprintf(line, sizeof(line), "coop: the guest window closed, the add-on still runs");
    } else {
      std::snprintf(line, sizeof(line), "coop: the guest window ended, exit code %lu", code);
    }
    HubLog(line);
    return;
  }
  if (code == 0) return;
  size_t game = AllGames().size();
  for (size_t i = 0; i < AllGames().size(); ++i) {
    if (last_key_ == AllGames()[i].key) game = i;
  }
  const std::string name = game < AllGames().size() ? AllGames()[game].name_en : "the game";
  // A DLL not found: which one, from the exe's imports and the files in its folder (Core of Light #146:
  // Windows Security had taken every game's rexruntime.dll as a false "Trojan", and the box said nothing).
  crash_missing_dlls_.clear();
  if (code == 0xC0000135 && game < found_.size()) {
    for (const std::string& dll : MissingDlls(found_[game].exe, SystemDllDir())) {
      crash_missing_dlls_ += (crash_missing_dlls_.empty() ? "" : ", ") + dll;
    }
  }
  const std::string log_end = game < found_.size() ? FreshLogEnd(found_[game]) : std::string();
  crash_no_dx12_ = coreoflight::LogSaysNoDirectX12(log_end);
  crash_graphics_lost_ = code != 2 && !crash_no_dx12_ && coreoflight::LogSaysGraphicsLost(log_end);
  if (code == 2 && game < found_.size()) {
    const std::string message = GameErrorMessage(found_[game]);
    HubWarn("game: " + name + " stopped with a message: " + (message.empty() ? "(none in its log)" : message));
  } else {
    char line[128];
    std::snprintf(line, sizeof(line), " ended with an error (exit code 0x%08lX%s)", code,
                  coreoflight::ExitCodeKind(code, coreoflight::kLinuxBuild));
    HubError("game: " + name + line +
             (crash_missing_dlls_.empty() ? "" : "; missing in its folder: " + crash_missing_dlls_) +
             (crash_graphics_lost_ ? "; its log says the graphics device was lost" : "") +
             (crash_no_dx12_ ? "; its log says that no graphics card here has DirectX 12" : ""));
  }
  // A newer game may be out that fixes it, or that takes the disc (a refused pressing, 2026-10-31).
  RequestUpdateCheck(name + " ended with an error");
  // "Problem melden?" comes up by itself (DrawCrashReport).
  crash_code_ = code;
  crash_key_ = last_key_;
}

// A game ended with an error: what happened and the report one press away (the owner, 2026-10-23:
// "Problem melden" should come up by itself when a game crashes).
bool LauncherUi::DrawCrashReport(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("crash", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  size_t index = AllGames().size();
  for (size_t i = 0; i < AllGames().size(); ++i) {
    if (crash_key_ == AllGames()[i].key) index = i;
  }
  DrawBackdrop(dl, width, height, index < background_art_.size() ? background_art_[index] : std::filesystem::path());
  // A DLL gone from the game's folder (0xC0000135): its name and where Windows Security puts what it takes
  // (#146), in place of the report line; the box grows to fit them.
  std::string dll_line, av_line;
  if (crash_code_ == 0xC0000135 && !crash_missing_dlls_.empty()) {
    dll_line = (german_ ? "Fehlt im Spielordner: " : T("Missing from the game's folder: ")) + crash_missing_dlls_;
    av_line = german_ ? "Windows-Sicherheit hat sie vielleicht entfernt: Schutzverlauf > Wiederherstellen."
                      : T("Windows Security may have removed it: Protection history > Restore.");
  } else if (coreoflight::ExitCodeIsIntegrityBlock(crash_code_, coreoflight::kLinuxBuild)) {
    // Windows refused to start the game (0xC0E90002, #181): no game log, so the report alone says little. Where the
    // usual cause is switched, in Windows' own words (German Windows: "Intelligente App-Steuerung").
    dll_line = german_ ? "Windows hat das Spiel vor dem Start blockiert, meist die intelligente App-Steuerung."
                       : T("Windows blocked the game before it started, usually Smart App Control.");
    av_line = german_ ? "Windows-Sicherheit > App- und Browsersteuerung > Intelligente App-Steuerung"
                      : T("Windows Security > App & browser control > Smart App Control");
  } else if (crash_no_dx12_) {
    // The card by its name; without one Windows only has its own basic driver.
    const std::string card = coreoflight::DetectGpu().name;
    if (card.empty()) {
      dll_line = german_ ? "Windows hat keinen Treiber f\xC3\xBCr deine Grafikkarte, das Spiel braucht ihn."
                         : T("Windows has no driver for your graphics card, and the game needs one.");
      av_line = german_ ? "Installiere den Grafiktreiber und starte das Spiel neu."
                        : T("Install the graphics driver, then start the game again.");
    } else {
      dll_line = german_ ? "Das Spiel braucht DirectX 12, und deine Grafikkarte meldet es nicht: " + card
                         : texts::Fill(T("The game needs DirectX 12, and your graphics card doesn't report it: %s"), {card});
      av_line = german_ ? "Karten von vor etwa 2012 k\xC3\xB6nnen es nicht. Bei neueren hilft oft der aktuelle Treiber."
                        : T("Cards from before about 2012 can't do it. With a newer one the current driver often helps.");
    }
  } else if (crash_graphics_lost_) {
    dll_line = german_ ? "Der Grafiktreiber wurde aktualisiert oder neu gestartet, w\xC3\xA4hrend das Spiel lief."
                       : T("The graphics driver was updated or restarted while the game ran.");
    av_line = german_ ? "Starte das Spiel einfach neu. Passiert es \xC3\xB6" "fter, melde das Problem."
                      : T("Just start the game again. If it happens often, report it.");
  } else if (coreoflight::ExitCodeIsBusError(crash_code_, coreoflight::kLinuxBuild)) {
    // Linux, a bus error: older game versions left their memory in /dev/shm after every run, and a full
    // /dev/shm stops the next start at once (#135). The report line stays below it.
    dll_line = german_ ? "Oft ist /dev/shm voll: Ein Neustart des Rechners leert es."
                       : T("Often /dev/shm is full: restarting the computer empties it.");
    av_line = german_ ? "Problem melden legt die Logs als Textdatei ab, ohne deinen Benutzernamen."
                      : T("Report a problem saves the logs as a text file, without your user name.");
  }
  const float bw = std::min(width - 40 * u, std::max({680 * u, TextWidth(regular_, 19 * u, dll_line.c_str()) + 60 * u,
                                                       TextWidth(regular_, 19 * u, av_line.c_str()) + 60 * u})),
              bh = 270 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const std::string name = index < AllGames().size()
                               ? std::string(german_ ? AllGames()[index].name_de : AllGames()[index].name_en)
                               : std::string(german_ ? "Das Spiel" : T("The game"));
  const std::string title = !crash_no_dx12_ ? name + (german_ ? " wurde unerwartet beendet" : T(" ended unexpectedly"))
                            : german_       ? name + " kann hier nicht starten"
                                            : texts::Fill(T("%s can't start here"), {name});
  Text(dl, bold_, 30 * u, {(width - TextWidth(bold_, 30 * u, title.c_str())) * 0.5f, a.y + 30 * u}, kGold, title.c_str());
  // On Linux the signal's name after the code ("Error code 0x00000087 (SIGBUS)").
  const std::string sig = coreoflight::ExitCodeSignal(crash_code_, coreoflight::kLinuxBuild);
  const std::string sig_text = sig.empty() ? std::string() : " (" + sig + ")";
  char code[64];
  std::snprintf(code, sizeof(code), german_ ? "Fehlercode 0x%08lX%s" : T("Error code 0x%08lX%s"), crash_code_,
                sig_text.c_str());
  Text(dl, regular_, 20 * u, {(width - TextWidth(regular_, 20 * u, code)) * 0.5f, a.y + 80 * u}, kDim, code);
  const char* line = german_ ? "Problem melden legt die Logs als Textdatei auf den Desktop, ohne deinen Benutzernamen."
                             : T("Report a problem puts the logs on the desktop as a text file, without your user name.");
  if (dll_line.empty()) {
    Text(dl, regular_, 19 * u, {(width - TextWidth(regular_, 19 * u, line)) * 0.5f, a.y + 118 * u}, kWhite, line);
  } else {
    Text(dl, regular_, 19 * u, {(width - TextWidth(regular_, 19 * u, dll_line.c_str())) * 0.5f, a.y + 112 * u}, kWhite,
         dll_line.c_str());
    Text(dl, regular_, 19 * u, {(width - TextWidth(regular_, 19 * u, av_line.c_str())) * 0.5f, a.y + 140 * u}, kWhite,
         av_line.c_str());
  }
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, a.y + 180 * u}, q{x + 270 * u, a.y + 232 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (270 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Problem melden" : T("Report a problem"));
  const bool no = button(b.x - 320 * u, "B", Rgba(200, 60, 60), german_ ? "Schlie\xC3\x9F" "en" : T("Close"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    crash_code_ = 0;
    std::string error;
    const std::filesystem::path report = WriteProblemReport(found_, launcher_dir_, german_, error);
    if (report.empty()) {
      error_ = error;
    } else {
      error_ = (german_ ? "Auf dem Desktop: " : T("On the desktop: ")) + PathUtf8(report.filename());
      OpenInFileManager(report, true);
    }
    ShowNotice(report.empty() ? NoticeKind::kBad : NoticeKind::kGood, 8.0);
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    crash_code_ = 0;
  }
  return true;
}

void LauncherUi::ToggleFullscreen() {
  hub_.fullscreen = !fullscreen();
  fullscreen_forced_ = false;
  WriteGameSetting(HubSettingsFile(), "Hub", "fullscreen", "bool", hub_.fullscreen ? "true" : "false");
}

void LauncherUi::GameEnded() {
  coop_screen_.HostGameEnded();
  DropChangedTextures();
  if (running_key_.empty()) return;
  AddPlaySeconds(running_profile_, running_key_, (MonotonicMs() - running_since_) / 1000);
  // And the saves as the session left them.
  if (hub_.auto_backup && running_game_ < found_.size()) {
    AutoBackup(running_profile_, AllGames()[running_game_], found_[running_game_].exe);
  }
  last_key_ = running_key_;
  running_key_.clear();
}

void LauncherUi::GameRunning() {
  coop_screen_.PollWhileHidden();  // a co-op drop: "Invite friend again" over the game (#65)
  if (running_key_.empty() || !hub_.auto_backup || running_game_ >= found_.size()) return;
  const uint64_t now = MonotonicMs();
  if (now - last_auto_backup_ < 60ull * 60 * 1000) return;
  last_auto_backup_ = now;
  AutoBackup(running_profile_, AllGames()[running_game_], found_[running_game_].exe);
}

void LauncherUi::AddDisc(const std::filesystem::path& disc) {
  if (PackedUpdateTitle(disc)) return TakeUpdatePackage(disc, 0);
  // During the first-run setup a dropped disc is filled in there (its game's row) instead.
  if (!setup_.is_open() && NoGameInstalled()) setup_.OpenDiscs();
  if (setup_.is_open()) {
    setup_.AddDisc(disc);
    return;
  }
  if (!import_.running() && !UnpackingUpdate()) import_.Start(disc, found_, german_);
}

void* LauncherUi::TakeStartedProcess() {
  void* p = started_;
  started_ = nullptr;
  return p;
}

bool LauncherUi::FilesFree(size_t index) {
  auto say = [&](const char* de, const char* en) {
    error_ = german_ ? de : T(en);
    ShowNotice(NoticeKind::kInfo, 6.0);
  };
  // Its update running or queued ("Alle aktualisieren"): not while its files are being replaced.
  if (BeingUpdated(index)) {
    say("Dieses Spiel wird gerade aktualisiert", "This game is being updated");
    return false;
  }
  if ((index == ImaginatorsIndex() || index == SuperChargersIndex()) && language_import_.running()) {
    say("Eine Sprache wird gerade eingespielt", "A language is being imported");
    return false;
  }
  if ((index == ImaginatorsIndex() || index == SuperChargersIndex()) && wiiu_figures_.running()) {
    say("Die Wii-U-Figuren werden gerade eingebaut", "The Wii U figures are being added");
    return false;
  }
  if ((index == ImaginatorsIndex() || index == SuperChargersIndex()) && title_update_.running()) {
    say("Das Update wird gerade entpackt", "The update is being unpacked");
    return false;
  }
  return true;
}

bool LauncherUi::DiscReady(size_t index) {
  auto say = [&](const char* de, const char* en) {
    error_ = german_ ? de : T(en);
    ShowNotice(NoticeKind::kInfo, 6.0);
  };
  switch (found_[index].disc.load()) {
    case DiscState::kMatches:
      return true;
    case DiscState::kMissing:
      if (!import_.running()) browser_.Open();
      return false;
    case DiscState::kOther:
      say(("Das Spiel unterst\xC3\xBCtzt diese Disc-Version nicht (" + ButtonText("X", true, "D") + ": eine andere Disc einlesen)").c_str(),
          (T("The game doesn't support this disc version (") + ButtonText("X", false, "D") + T(": set up another disc)")).c_str());
      return false;
    default:
      say("Die Disc wird noch gepr\xC3\xBC" "ft", "The disc is still being checked");
      return false;
  }
}

void LauncherUi::Start(size_t index) {
  if (index >= found_.size()) return;
  // A 3DS game from the 3DS screen is starting (its window not up yet) or running: one at a time.
  // Nor while the co-op guest's add-on is handed over (main.cpp waits on its handle; a game started meanwhile
  // replaced that handle and had its crash report swallowed, review 2026-12-08).
  if (ds3_process_ || coop_process_) return;
  // A does what the card needs: a game without its disc opens the disc browser, one that isn't
  // installed or has another disc version says so (nothing could run).
  auto say = [&](const char* de, const char* en) {
    error_ = german_ ? de : T(en);
    ShowNotice(NoticeKind::kInfo, 6.0);
  };
  if (found_[index].exe.empty()) {
    // Not installed: its setup, silently, when the launcher has one (games.h StartGameInstall);
    // the disc comes after, with the launcher's own import.
    if (install_process_) {
      say("Ein Spiel wird gerade installiert", "A game is being installed");
      return;
    }
    if (Downloading()) {
      say("Ein Spiel wird gerade heruntergeladen", "A game is being downloaded");
      return;
    }
    if (index < setups_.size() && !setups_[index].empty()) {
      if (!BeginInstall(index, false)) {
        say("Der Installer lie\xC3\x9F sich nicht starten", "Could not start the installer");
        error_kind_ = NoticeKind::kBad;
      }
      return;
    }
    if (!Offline() && releases_.empty()) {
      if (LookForSetups()) {
        say("Der Download wird gesucht. Dr\xC3\xBC" "ck gleich noch einmal.", "Looking for its download. Press again in a moment.");
      } else {
        say("Keine Verbindung zu GitHub. Pr\xC3\xBC" "f deine Internetverbindung und versuch es noch einmal.",
            "No connection to GitHub. Check your internet connection and try again.");
      }
      return;
    }
    say("Dieses Spiel ist noch nicht installiert. Seinen Installer gibt es auf seiner GitHub-Seite.",
        "This game isn't installed yet. Its installer is on its GitHub page.");
    return;
  }
  if (!FilesFree(index)) return;
  // What the launcher keeps of a game it runs, started here or taken over below.
  auto track = [&](void* process) {
    started_ = process;
    ds3_process_ = false;
    starting_ = true;
    starting_game_ = index;
    starting_since_ = ImGui::GetTime();
    running_key_ = AllGames()[index].key;
    running_profile_ = ActiveProfile();
    running_since_ = MonotonicMs();
    running_game_ = index;
    last_auto_backup_ = running_since_;
  };
  // A copy of this game runs already on this profile's saves (started from a shortcut, say: Core of Light #241). A
  // second one would only bring it to the front and end (the games keep one copy per data folder), and the launcher
  // would stay over it. So that one is the started game: in front, the launcher hidden until it ends; no update
  // question and no backup of saves it is writing.
  if (!coop_game_args_.empty() && GameRuns(found_[index])) {  // it was started without what the friend's copy needs
    say("SuperChargers l\xC3\xA4uft schon: Beende es, dann noch mal verbinden",
        "SuperChargers is already running: close it, then connect again");
    return;
  }
  if (bool running = false; void* process = TakeRunningGame(found_[index], running)) {
    music_.Stop();
    HubLog("game: runs already, process " + std::to_string(ProcessHandleId(process)) + ", taken as the started game");
    track(process);
    return;
  } else if (running) {
    say("Das Spiel l\xC3\xA4uft schon", "The game is already running");
    return;
  }
  // A newer setup than the installed game: ask first (once a launch; "Erst spielen" plays).
  if (UpdateAvailable(index) && !install_process_ && index < update_put_off_.size() && !update_put_off_[index]) {
    ask_update_ = int(index);
    return;
  }
  if (!DiscReady(index)) return;
  // A Nuzlocke run nobody is in yet: its first Skylander comes before the game (not while a friend waits).
  if (!coop_starting_ && once_args_.empty() && first_screen_.Open(found_, index, hub_.animations)) return;
  music_.Stop();
  // The title update's package list in step with the Wii U figures (ImaginatorsRecomp #19): an update set up after
  // them, or the figures put in by an older launcher. Two short reads; a write only when they differ.
  if (index == ImaginatorsIndex() || index == SuperChargersIndex()) SyncWiiuUpdateList(found_[index].rom);
  void* process = nullptr;
  std::string error;
  // The saves as they are before the game touches them (unchanged ones aren't copied again).
  if (hub_.auto_backup) AutoBackup(ActiveProfile(), AllGames()[index], found_[index].exe);
  std::vector<std::string> more = coop_game_args_;
  more.insert(more.end(), once_args_.begin(), once_args_.end());
  contents_.Cancel();  // the disk belongs to the game now
  if (StartGame(found_[index], error, &process, more)) {
    track(process);
  } else {
    error_ = (german_ ? "Konnte nicht starten: " : T("Could not start: ")) + error;
    ShowNotice(NoticeKind::kBad, 6.0);
  }
}

void LauncherUi::OpenSettings(size_t index) {
  if (index >= found_.size() || found_[index].exe.empty()) return;
  if (!loaders_[index].started() || loaders_[index].state() < 0) {
    loaders_[index].Start(found_[index], AllGames()[index].key);
  }
  settings_game_ = index;
  const Game& game = AllGames()[index];
  settings_.Open(german_ ? game.name_de : game.name_en, &loaders_[index], GameBackground(index));
  language_label_pending_ = true;  // Imaginators' and SuperChargers' own tab (OneGameRows), once the page is there
}

bool g_backdrop_from_game = false;

void SetStartBackdropFromGame(bool on) { g_backdrop_from_game = on; }

void LauncherUi::DrawStartBackdrop(ImDrawList* dl, float width, float height) {
  // morpheus284's background (#78, CC BY 4.0, built into the exe; made from scratch, no game picture as
  // its reference), filling the window, with the same light shade as below.
  if (!g_backdrop_from_game && DrawSky(dl, width, height)) return;
  // --start_backdrop=game, or without it: the chosen game's picture, else any game's (the first with
  // one), else the deep blue alone.
  auto picture_of = [&](size_t game) -> std::filesystem::path {
    if (game < background_art_.size() && !background_art_[game].empty()) return background_art_[game];
    for (const std::filesystem::path& p : background_art_) {
      if (!p.empty()) return p;
    }
    return {};
  };
  if (selected_ != backdrop_game_) {
    backdrop_from_ = backdrop_game_;
    backdrop_game_ = selected_;
    backdrop_since_ = ImGui::GetTime();
  }
  const float fade = backdrop_from_ == SIZE_MAX || !hub_.animations
                         ? 1.0f
                         : std::clamp(float((ImGui::GetTime() - backdrop_since_) / 0.35), 0.0f, 1.0f);
  dl->AddRectFilledMultiColor({0, 0}, {width, height}, Rgba(10, 22, 60), Rgba(10, 22, 60), Rgba(3, 7, 22), Rgba(3, 7, 22));
  auto draw = [&](const std::filesystem::path& picture, float alpha) {
    if (picture.empty() || alpha <= 0.0f) return;
    if (const ImTextureID texture = LoadTexture(picture)) {
      const float scale = std::max(width / 1920.0f, height / 1080.0f), bw = 1920 * scale, bh = 1080 * scale;
      dl->AddImage(texture, {(width - bw) * 0.5f, (height - bh) * 0.5f}, {(width + bw) * 0.5f, (height + bh) * 0.5f},
                   {0, 0}, {1, 1}, IM_COL32(255, 255, 255, int(alpha * 255)));
    }
  };
  if (fade < 1.0f) draw(picture_of(backdrop_from_), 1.0f);
  draw(picture_of(backdrop_game_), fade);
  // A light shade only: at the top for the title, at the bottom for the bar.
  DrawSkyShade(dl, width, height);
}

void LauncherUi::DrawCard(size_t index, float x, float y, float w, float h, bool selected) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const GameFontScope font{int(index)};  // its card in its own font
  const Game& game = AllGames()[index];
  const Found& f = found_[index];
  const bool installed = !f.exe.empty();
  const float s = h / 420.0f;  // the card's own scale
  const float r = 26 * s;
  // The light of the core behind the chosen card; not with morpheus284's frame, where only the medallion
  // lights up (the owner, 2026-11-13: no glow round the whole card).
  if (selected && !LoadUiTexture(kUiCardBase)) {
    for (int k = 6; k > 0; --k) {
      const float grow = k * 7 * s;
      dl->AddRectFilled({x - grow, y - grow}, {x + w + grow, y + h + grow}, Rgba(255, 210, 90, 10), r + grow);
    }
  }
  // morpheus284's frame (#78, CC BY 4.0, built into the exe): its top (the rim and the picture's
  // window) and its bottom (the rim and the medallion) keep their shape at the card's width; only the
  // text area between them stretches with the card's height. card_light is the chosen card's, lit.
  // Without it (or on a card too short for it) the frame drawn from shapes, as before.
  // The chosen card has the plain frame too: only its medallion lights up, pulsing (the owner, 2026-11-13:
  // no glow round the whole card), from card_light's petals below.
  // The co-op screens draw the same card (launcher_style.h StoneCard).
  StoneCard stone;
  const bool framed = StoneCardAt({x, y}, {x + w, y + h}, &stone);
  const ImVec2 win_b = stone.win_b;
  // The frame (#78): a thick steel-blue rim, a gold line inside it on the chosen card.
  if (!framed) DrawCardFrame(dl, {x, y}, {x + w, y + h}, r, s, selected);
  // Two sparks running round the chosen card's border (the owner's wish for more life, 2026-10-24).
  // Not on morpheus284's frame: there only the medallion lights up (the owner, 2026-11-13).
  if (selected && hub_.animations && !framed) {
    const float head = float(ImGui::GetTime()) * 260 * s;
    const float half = (w + h) - 4 * r + 3.14159265f * r;  // half the border
    auto along = [&](float d) { return AlongRoundedRect({x, y}, {x + w, y + h}, r, d); };
    DrawComet(dl, along, head, 8 * s, 14, 4.6f * s);
    DrawComet(dl, along, head + half, 8 * s, 14, 4.6f * s);
  }
  char year[8];
  std::snprintf(year, sizeof(year), "%d", game.year);
  // The disc's dashboard tile (its logo, 420x320) at the top, once the game is set up (nxe_art.h);
  // else the game's colour as a band with the year, and its name below.
  const ImTextureID tile =
      index < tile_art_.size() && !tile_art_[index].empty() ? LoadTexture(tile_art_[index]) : ImTextureID{};
  float content_y = 0;  // where the hero's picture goes; 0: the layout without a tile
  if (framed) {
    // The window: the tile fills its width, on the game's colour where it is shorter; the frame
    // drawn over it hides the edges.
    DrawCardPicture(dl, stone, tile, installed ? GameColour(index) : Rgba(70, 75, 100));
    DrawCardYear(dl, bold_, stone, s, game.year);
    DrawStoneFrame(dl, stone);
    if (selected) {
      // Only the medallion lights up on the chosen card, pulsing (the owner, 2026-11-13): a soft golden light round
      // it and card_light's glowing petals over the plain ones.
      const float pulse = hub_.animations ? 0.5f + 0.5f * std::sin(float(ImGui::GetTime()) * 3.5f) : 1.0f;
      DrawStoneLight(dl, stone, Rgba(255, 205, 90), kWhite, pulse);
    }
    content_y = win_b.y + 14 * s;
  } else if (tile) {
    const float tw = w - 17 * s, th = tw * 320.0f / 420.0f;
    dl->AddImageRounded(tile, {x + 8.5f * s, y + 8.5f * s}, {x + 8.5f * s + tw, y + 8.5f * s + th}, {0, 0}, {1, 1},
                        kWhite, r - 8.5f * s, ImDrawFlags_RoundCornersTop);
    dl->AddLine({x + 8.5f * s, y + 8.5f * s + th}, {x + w - 8.5f * s, y + 8.5f * s + th}, Rgba(14, 26, 58), 2 * s);
    // The year small in the tile's corner.
    const float ys = 15 * s, yw = TextWidth(bold_, ys, year);
    dl->AddRectFilled({x + 14 * s, y + 14 * s}, {x + 26 * s + yw, y + 18 * s + ys}, Rgba(10, 14, 40, 170), 8 * s);
    Text(dl, bold_, ys, {x + 20 * s, y + 16 * s}, kWhite, year);
    content_y = y + 8.5f * s + th + 14 * s;
  } else {
    const ImU32 accent = GameColour(index);
    dl->AddRectFilled({x + 8.5f * s, y + 8.5f * s}, {x + w - 8.5f * s, y + 72 * s}, installed ? accent : Rgba(70, 75, 100),
                      r - 8.5f * s, ImDrawFlags_RoundCornersTop);
    const float year_size = 40 * s;
    Text(dl, bold_, year_size, {x + (w - TextWidth(bold_, year_size, year)) * 0.5f, y + 14 * s}, kWhite, year);
  }
  // The game's hero, once a game has left its picture (figures_ui.h), in the band's corners.
  if (hero_pictures_.size() <= index) hero_pictures_.resize(AllGames().size());
  if (hero_pictures_[index].empty() || ImGui::GetTime() > hero_checked_ + 10.0) {
    if (ImGui::GetTime() > hero_checked_ + 10.0) {
      hero_checked_ = ImGui::GetTime();
      for (size_t i = 0; i < AllGames().size(); ++i) {
        hero_pictures_[i] = FigurePicture(AllGames()[i].hero_id, AllGames()[i].hero_variant);
      }
    }
  }
  // In a round frame, as the concept's character icons (#78). Smaller where the card is short (two
  // rows of cards in a narrow window), none where it wouldn't fit above the chosen card's button.
  // (On the framed card without a tile, the name goes under the window first.)
  const float hero_y = tile ? content_y + 4 * s : framed ? content_y + 44 * s : y + 144 * s;
  const float hero_room = std::min(74 * s, y + h - 126 * s - hero_y - 4 * s);
  const float hero_side = hero_room >= 36 * s ? hero_room : 0.0f;
  if (!hero_pictures_[index].empty() && hero_side > 0) {
    if (const ImTextureID texture = LoadTexture(hero_pictures_[index])) {
      const ImVec2 c{x + w * 0.5f, hero_y + hero_side * 0.5f};
      dl->AddCircleFilled(c, hero_side * 0.5f + 7 * s, Rgba(16, 30, 64), 48);  // the dark disc it sits on
      DrawRoundPicture(dl, texture, c, hero_side * 0.5f, installed ? kWhite : Rgba(255, 255, 255, 90));
    }
  }
  if (!tile) {
    // (the tile's logo already names the game)
    const char* name = german_ ? game.name_de : game.name_en;
    float name_size = 34 * s;
    while (TextWidth(bold_, name_size, name) > w - 28 * s && name_size > 12) name_size -= 1;
    Text(dl, bold_, name_size, {x + (w - TextWidth(bold_, name_size, name)) * 0.5f, framed ? content_y : y + 110 * s},
         installed ? kWhite : kDim, name);
  }
  // The active profile's play time and achievements (the owner's choice, 2026-10-22: these, not the
  // game's settings, which are on Y).
  if (installed) {
    std::vector<std::string> lines;
    // The active profile's achievements, once the game left its list; with the platinum trophy
    // behind them when every one is unlocked.
    std::string achievements_line;
    if (index < achievements_.size() && achievements_[index].known) {
      char text[64];
      std::snprintf(text, sizeof(text), german_ ? "Erfolge %d / %zu" : T("Achievements %d / %zu"),
                    achievements_[index].unlocked, achievements_[index].items.size());
      lines.insert(lines.begin(), text);
      if (achievements_[index].platinum) achievements_line = text;
    }
    // The active profile's time in it, as far as the launcher started it (under the achievements, #78).
    if (index >= play_seconds_.size() || !play_seconds_[index]) {
      lines.push_back(german_ ? "Noch nicht gespielt" : T("Not played yet"));
    } else {
      const uint64_t minutes = play_seconds_[index] / 60, hours = minutes / 60;
      char text[64];
      if (hours) {
        std::snprintf(text, sizeof(text), german_ ? "Gespielt %llu Std. %llu Min." : T("Played %llu h %llu min"),
                      (unsigned long long)hours, (unsigned long long)(minutes % 60));
      } else if (minutes) {
        std::snprintf(text, sizeof(text), german_ ? "Gespielt %llu Min." : T("Played %llu min"), (unsigned long long)minutes);
      } else {
        std::snprintf(text, sizeof(text), german_ ? "Gespielt < 1 Min." : T("Played < 1 min"));
      }
      lines.push_back(text);
    }
    // A picture export running for it (#12): first, so it shows on every card.
    if (pictures_process_ && pictures_game_ == index) {
      lines.insert(lines.begin(), german_ ? "Bilder werden vorbereitet ..." : T("Getting its pictures ..."));
    }
    // As many as fit between the hero's picture (or the name) and the disc's state at the bottom,
    // or the chosen card's play button (at h - 122).
    const bool hero_shown = !hero_pictures_[index].empty() && hero_side > 0;
    float ly = (tile || framed) ? hero_y + (hero_shown ? hero_side + 14 * s : 0) : y + (hero_shown ? 230 : 170) * s;
    const float lines_end = y + h - 96 * s;  // above the state, as on the concept's cards
    const size_t fit = size_t(std::max(0.0f, (lines_end - ly) / (21 * s)));
    if (lines.size() > fit) lines.resize(fit);
    for (const std::string& line : lines) {
      // Centred under the picture (#78), or from the left where a line has to wrap.
      const float lw = TextWidth(regular_, 16.5f * s, line.c_str());
      const float lx = lw <= w - 44 * s ? x + (w - lw) * 0.5f : x + 22 * s;
      Text(dl, regular_, 16.5f * s, {lx, ly}, Rgba(226, 234, 248), line.c_str(), w - 44 * s);
      if (!achievements_line.empty() && line == achievements_line) {
        DrawPlatinumTrophy(dl, std::min(lx + lw + 16 * s, x + w - 14 * s), ly + 11 * s, 22 * s, true);
      }
      // A line that wraps (a wider font, Noto Sans under Wine) pushes the next one down.
      const float height = regular_->CalcTextSizeA(16.5f * s, FLT_MAX, w - 44 * s, line.c_str()).y;
      ly += std::max(21 * s, height + 3 * s);
    }
  }
  // The disc's state.
  const char* state = nullptr;
  ImU32 state_col = kDim;
  const bool installing = install_process_ && install_game_ == index;
  static char downloading[64];
  std::snprintf(downloading, sizeof(downloading), german_ ? "L\xC3\xA4" "dt herunter ... %d %%" : T("Downloading ... %d %%"),
                int(DownloadProgress() * 100.0f));
  if (!installed) {
    state = DownloadingFor(index) ? downloading
            : installing          ? (german_ ? "Wird installiert ..." : T("Installing ..."))
                                  : (german_ ? "Nicht installiert" : T("Not installed"));
  } else if (BeingUpdated(index)) {
    // Its update: downloading, its setup running, or waiting its turn ("Alle aktualisieren").
    state = DownloadingFor(index) ? downloading
            : installing          ? (german_ ? "Wird aktualisiert ..." : T("Updating ..."))
                                  : (german_ ? "Update wartet ..." : T("Update waiting ..."));
    state_col = kGold;
  } else {
    switch (f.disc.load()) {
      case DiscState::kMatches:
        state = UpdateAvailable(index) ? (german_ ? "Bereit  \xC2\xB7  Update verf\xC3\xBC" "gbar" : T("Ready  \xC2\xB7  update available"))
                                       : (german_ ? "Bereit" : T("Ready"));
        state_col = UpdateAvailable(index) ? kGold : Rgba(110, 220, 110);
        break;
      case DiscState::kOther:
        state = german_ ? "Andere Disc-Version" : T("Another disc version");
        state_col = Rgba(240, 170, 60);
        break;
      case DiscState::kMissing:
        state = german_ ? "Disc fehlt noch" : T("Needs its disc");
        state_col = Rgba(255, 158, 146);  // light enough to read this small on the blue
        break;
      default:
        state = german_ ? "Disc wird gepr\xC3\xBC" "ft ..." : T("Checking the disc ...");
        break;
    }
  }
  // From the left above the medallion, as on the concept's cards (#78).
  const float state_size = 16.5f * s, text_x = x + 30 * s;
  Text(dl, regular_, state_size, {text_x, y + h - 88 * s}, state_col, state, w - 48 * s);
  // When the active profile last saved it.
  if (installed && index < last_saved_.size() && last_saved_[index]) {
    const std::string when =
        (german_ ? "Zuletzt gespeichert " : T("Last saved ")) + FileTimeDate(last_saved_[index], german_);
    Text(dl, regular_, 13.5f * s, {text_x, y + h - 66 * s}, Rgba(226, 234, 248), when.c_str(), w - 48 * s);
  }
  // The medallion on the frame's bottom edge (#78): the rim bulges round it, a portal emblem inside,
  // lit gold on the chosen card. morpheus284's frame has its own.
  if (!framed) {
    const ImVec2 bc{x + w * 0.5f, y + h - 2 * s};
    const float br = 24 * s;
    if (selected) dl->AddCircleFilled(bc, br + 14 * s, Rgba(255, 210, 90, 50), 40);
    dl->AddCircleFilled(bc, br + 8 * s, Rgba(118, 160, 222), 48);  // the rim's bulge
    dl->AddCircleFilled(bc, br + 6 * s, Rgba(70, 110, 178), 48);
    dl->AddCircleFilled(bc, br + 1.5f * s, Rgba(14, 26, 58), 48);
    dl->AddCircleFilled(bc, br, selected ? Rgba(150, 100, 20) : Rgba(26, 46, 96), 40);
    dl->AddCircle(bc, br - 4 * s, selected ? Rgba(255, 230, 150, 120) : Rgba(10, 20, 48, 160), 40, 1.5f * s);
    dl->AddCircle(bc, br, selected ? kGold : Rgba(130, 165, 220), 40, 3.5f * s);
    DrawPortalEmblem(dl, bc, br * 0.72f, selected ? Rgba(255, 225, 90) : Rgba(120, 155, 210),
                     selected ? Rgba(150, 100, 20) : Rgba(26, 46, 96));
  }
  const DiscState disc_state = f.disc.load();
  const bool can_install = !installed && !install_process_ && index < setups_.size() && !setups_[index].empty();
  // Only for what the bar's Play doesn't say (#78: the concept's cards have no button): install it, or
  // add its disc.
  if (selected && !BeingUpdated(index) && (can_install || (installed && disc_state == DiscState::kMissing))) {
    const char* go = can_install ? (german_ ? "Installieren" : T("Install")) : (german_ ? "Disc einlesen" : T("Add the disc"));
    DrawCardButton(dl, bold_, {x + w * 0.5f, y + h - 142 * s}, w, s, go);
  }
}

// The settings file next to a game's exe, which its F4 menu writes.
static std::filesystem::path GameSettingsFile(const Found& f) { return f.exe.parent_path() / (UserDataName(f.exe) + ".toml"); }

std::vector<SharedGame> LauncherUi::SharedGames(std::vector<size_t>* which) const {
  std::vector<SharedGame> games;
  for (size_t i = 0; i < found_.size() && i < AllGames().size(); ++i) {
    if (found_[i].exe.empty()) continue;
    const Game& game = AllGames()[i];
    games.push_back({game.key, game.name_en, game.name_de, &found_[i].settings,
                     i < loaders_.size() && loaders_[i].state() == 1 ? loaders_[i].settings() : nullptr});
    if (which) which->push_back(i);
  }
  return games;
}

bool LauncherUi::WriteIntoGame(size_t game, const std::string& category, const std::string& cvar, const std::string& type,
                               const std::string& value, NotSaved& not_saved) {
  Found& f = found_[game];
  const std::string name = AllGames()[game].name_en;
  const auto missed = [&](std::vector<size_t>& games) {
    if (std::find(games.begin(), games.end(), game) == games.end()) games.push_back(game);
    return false;
  };
  // Its update keeps the settings file from before and puts it back at the end (game_install.h): what is written now
  // would be gone. Only while the setup runs: one still waiting or downloading takes the file as it is then.
  if (install_process_ && install_game_ == game) {
    HubWarn("settings for all games: " + cvar + " not written into " + name + ", its update is running");
    return missed(not_saved.updating);
  }
  // The value from before, so a change by mistake can be undone (the file's own, a game may have written it meanwhile).
  const auto before = ReadIni(GameSettingsFile(f));
  const auto old = before.find(cvar);
  HubLog("settings for all games: " + name + ", " + cvar + " was " +
         (old == before.end() ? std::string("not set") : "\"" + old->second + "\"") + ", becomes \"" + value + "\"");
  if (!WriteGameSetting(GameSettingsFile(f), category, cvar, type, value)) {
    HubWarn("settings for all games: could not write " + cvar + " into " + PathUtf8(GameSettingsFile(f)));
    return missed(not_saved.failed);
  }
  f.settings[cvar] = value;  // as ReadIni gives it: without the quotes
  if (game < loaders_.size()) loaders_[game] = SettingsLoader();
  return true;
}

void LauncherUi::SaveSharedGraphics(const std::map<std::string, std::string>& saved, NotSaved not_saved) {
  std::vector<size_t> which;
  const std::vector<SharedGame> games = SharedGames(&which);
  const std::vector<SharedChange> changes = SharedGraphicsChanges(saved, games);
  if (changes.empty() && not_saved.empty()) return;
  for (const SharedChange& c : changes) {
    size_t written = 0;
    for (const size_t i : c.take) {
      written += WriteIntoGame(which[i], c.row.category, c.row.cvar, c.row.type, c.value, not_saved);
    }
    HubLog("graphics for all games: " + c.row.cvar + " = " + c.value + " in " + std::to_string(written) + " of " +
           std::to_string(games.size()) + " games");
    // Where a game kept its own value the row says "Different per game" from now on.
    const std::string cvar = kForAllGames + c.row.cvar;
    hub_screen_.Adopt(cvar, SharedGraphicsValue(cvar, games), false);
  }
  // The message counts the games as SharedGames has them.
  for (std::vector<size_t>* list : {&not_saved.failed, &not_saved.updating}) {
    for (size_t& game : *list) game = size_t(std::find(which.begin(), which.end(), game) - which.begin());
    std::sort(list->begin(), list->end());
  }
  const std::string message = SharedGraphicsMessage(changes, games, not_saved, german_);
  if (hub_screen_.is_open()) {
    hub_screen_.ShowMessage(message, not_saved.empty() ? NoticeKind::kGood : NoticeKind::kBad);
  } else {
    ShowToast(message, 8.0);  // saved while leaving
  }
}

void LauncherUi::OpenHubSettings(int page) {
  // The games' files as they are now: a game started on its own may have saved its F4 menu meanwhile.
  for (Found& f : found_) {
    if (!f.exe.empty()) f.settings = ReadIni(GameSettingsFile(f));
  }
  // The vibration rows show this launcher's value, or while it has none the first game's (its F4
  // may have set one), else the games' default of 100 %.
  HubSettings shown = hub_;
  for (int p = 0; p < 2; ++p) {
    if (shown.pad_rumble[p] >= 0) continue;
    for (const Found& f : found_) {
      auto it = f.settings.find(p == 0 ? "pad_rumble_p1" : "pad_rumble_p2");
      if (f.exe.empty() || it == f.settings.end()) continue;
      shown.pad_rumble[p] = std::clamp(std::atoi(it->second.c_str()), 0, 100);
      break;
    }
  }
  // The keyboard page (#156): each key as every set-up game has it (its settings file, else the default);
  // empty when the games differ.
  std::map<std::string, std::string> keys;
  const binds::AttackRows spyro = found_.empty() ? binds::AttackRows{} : SpyroAttackRows(found_[0].settings);
  const bool only_spyro = OnlySpyroSetUp();
  for (const KeyBinding& k : KeyBindings()) {
    bool first = true;
    std::string common;
    for (const Found& f : found_) {
      if (f.exe.empty()) continue;
      std::string value = k.sdk_default;
      if (auto it = f.settings.find(k.cvar); it != f.settings.end()) value = it->second;  // ReadIni: no quotes
      if (const std::string* own = &f == &found_[0] ? SpyroRow(spyro, k.cvar) : nullptr) {
        // Its mouse buttons are on other rows; with more games set up, only the keys there are compared.
        value = only_spyro ? *own : JoinKeys(binds::Part(*own, false), binds::Part(k.sdk_default, true));
      }
      if (first) common = value;
      else if (value != common) common.clear();
      first = false;
    }
    if (!first) keys[k.cvar] = common;
  }
  hub_loader_.SetReady(HubSettingsPages(shown, keys, SharedGames()));
  // What's new in this version, at the bottom right (#44).
  std::vector<std::pair<std::string, std::string>> news;
  for (const WhatsNewLine& line : kWhatsNew) news.emplace_back(line.en, line.de);
  hub_screen_.SetNote({T("New in Core of Light ") + std::string(COREOFLIGHT_VERSION), "Neu in Core of Light " COREOFLIGHT_VERSION},
                      std::move(news));
  hub_screen_.Open(german_ ? "Einstellungen von Core of Light" : T("Launcher settings"), &hub_loader_, {}, page);
  for (int p = 0; p < 2; ++p) rumble_seen_[p].clear();
}

bool LauncherUi::OnlySpyroSetUp() const {
  for (size_t i = 0; i < found_.size(); ++i) {
    if (found_[i].exe.empty() == (i == 0)) return false;
  }
  return !found_.empty();
}

// Both games show an imported language under the name of the one whose place it took: the game's Language set to that
// name, so it speaks it at once. SuperChargers since #77; Imaginators since a player's USA disc went on in English
// with German in French's place (2026-12-30). Imaginators shows its Spanish place for every language but Italian, so
// there only Italian changes. Taken out again: Imaginators' Language goes back to Automatic if it still names that place.
void LauncherUi::SetImportedLanguage(bool sc) {
  if (sc ? !SuperChargersReady() : !ImaginatorsReady()) return;
  const size_t index = sc ? SuperChargersIndex() : ImaginatorsIndex();
  Found& game = found_[index];
  static const std::pair<const char*, const char*> kNames[] = {
      {"en", "english"}, {"de", "german"}, {"es", "spanish"}, {"it", "italian"}, {"fr", "french"}, {"nl", "dutch"}};
  const auto name_of = [](const std::string& code) -> std::string {
    for (const auto& [c, name] : kNames) {
      if (code == c) return name;
    }
    return {};
  };
  const std::string now = game.settings.count("language") ? game.settings.at("language") : std::string();
  const std::string place = ImportedPlace(game.rom);
  std::string name = name_of(place);
  if (!sc) {
    const std::string undone = name_of(place_undone_);
    place_undone_.clear();
    if (name.empty() && !undone.empty() && now == undone) name = "auto";
    if (place == "es" && now != "italian") return;
  }
  if (name.empty() || name == now) return;
  const std::filesystem::path toml = game.exe.parent_path() / (UserDataName(game.exe) + ".toml");
  if (!WriteGameSetting(toml, "Game", "language", "string", name)) {
    HubWarn("language import: could not set the language of " + UserDataName(game.exe) + " to " + name);
    return;
  }
  game.settings["language"] = name;
  HubLog("language import: the game's language is " + name + " now");
  // The import starts from the game's own settings: an open screen shows the new language at once (Adopt; its
  // TakeSaved then drops the kept copy), else the kept copy goes so the next look reads the file.
  if (settings_.is_open() && settings_game_ == index) {
    settings_.Adopt("language", name);
  } else if (index < loaders_.size()) {
    loaders_[index] = SettingsLoader();
  }
}

size_t LauncherUi::ImaginatorsIndex() const {
  size_t im = 0;
  while (im < AllGames().size() && std::string_view(AllGames()[im].name_en) != "Imaginators") ++im;
  return im;
}

bool LauncherUi::ImaginatorsReady() const {
  const size_t im = ImaginatorsIndex();
  std::error_code ec;
  return im < found_.size() && !found_[im].exe.empty() && !found_[im].rom.empty() &&
         std::filesystem::exists(found_[im].rom / "archives" / "permanent_xenon.pak", ec);
}

size_t LauncherUi::SuperChargersIndex() const {
  size_t sc = 0;
  while (sc < AllGames().size() && std::string_view(AllGames()[sc].name_en) != "SuperChargers") ++sc;
  return sc;
}

bool LauncherUi::SuperChargersReady() const {
  const size_t sc = SuperChargersIndex();
  std::error_code ec;
  return sc < found_.size() && !found_[sc].exe.empty() && !found_[sc].rom.empty() &&
         std::filesystem::exists(found_[sc].rom / "archives" / "permanent_xenon.pak", ec);
}

bool LauncherUi::LanguageLabel() {
  if (!settings_.is_open()) return true;
  std::string en = std::string("Imaginators") + T(" isn't set up"), de = "Imaginators ist nicht eingerichtet";
  if (ImaginatorsReady()) {
    const std::filesystem::path& im_rom = found_[ImaginatorsIndex()].rom;
    const std::string now = ImportedLanguage(im_rom);
    // The disc's own languages from its files (ImaginatorsRecomp #21: a US disc speaks English, not the
    // European disc's Spanish and Italian); none found just says "the disc's own".
    std::string own_en, own_de;
    size_t six_count = 0;
    const LanguageImport::Language* six = LanguageImport::SuperChargersLanguages(&six_count);
    for (const std::string& code : ImaginatorsInstallLanguages(im_rom)) {
      for (size_t i = 0; i < six_count; ++i) {
        if (code != six[i].code) continue;
        own_en += (own_en.empty() ? "" : ", ") + std::string(T(six[i].name_en));
        own_de += (own_de.empty() ? "" : ", ") + std::string(six[i].name_de);
      }
    }
    const std::string own_label_en = own_en.empty() ? T("The disc's own") : T("The disc's own (") + own_en + ")";
    const std::string own_label_de = own_de.empty() ? "Wie die Disc" : "Wie die Disc (" + own_de + ")";
    en = now.empty() ? own_label_en : "Changed (by a tool)";
    de = now.empty() ? own_label_de : "Ge\xC3\xA4ndert (mit einem Werkzeug)";
    size_t count = 0;
    const LanguageImport::Language* languages = LanguageImport::Languages(&count);
    for (size_t i = 0; i < count; ++i) {
      if (now != languages[i].code) continue;
      en = languages[i].name_en;
      de = languages[i].name_de;
    }
  }
  // SuperChargers (#77): the install's own two, or the imported one and in whose place. The disc's own ones by
  // their English (German) names, as Imaginators' above (ImaginatorsRecomp #19: the two named French two
  // ways).
  std::string sc_en = std::string("SuperChargers") + T(" isn't set up"), sc_de = "SuperChargers ist nicht eingerichtet";
  if (SuperChargersReady()) {
    const std::filesystem::path& rom = found_[SuperChargersIndex()].rom;
    const std::string now = ImportedLanguage(rom), place = ImportedPlace(rom);
    size_t n = 0;
    const LanguageImport::Language* six = LanguageImport::SuperChargersLanguages(&n);
    const auto name = [&](const std::string& code, bool german) -> std::string {
      for (size_t i = 0; i < n; ++i) {
        if (code == six[i].code) return german ? six[i].name_de : T(six[i].name_en, six[i].name_de);
      }
      return code;
    };
    if (now.empty()) {
      std::string names_en, names_de;
      for (const std::string& code : SuperChargersInstallLanguages(rom)) {
        names_en += (names_en.empty() ? "" : ", ") + name(code, false);
        names_de += (names_de.empty() ? "" : ", ") + name(code, true);
      }
      sc_en = names_en.empty() ? T("The disc's own") : T("The disc's own (") + names_en + ")";
      sc_de = names_de.empty() ? "Wie die Disc" : "Wie die Disc (" + names_de + ")";
    } else if (now == "?") {
      // An import without a note (tools/german_text.py's, or one that didn't finish): as Imaginators says it.
      sc_en = "Changed (by a tool)";
      sc_de = "Ge\xC3\xA4ndert (mit einem Werkzeug)";
    } else {
      // The language it took the place of by its own name, as the game's F4 > Game > Language menu and the
      // import's message show it (language_import.h).
      std::string place_own = place;
      for (size_t i = 0; i < n; ++i) {
        if (place == six[i].code) place_own = six[i].own;
      }
      sc_en = place_own.empty() ? name(now, false) : name(now, false) + T(" (as ") + place_own + ")";
      sc_de = place_own.empty() ? name(now, true) : name(now, true) + " (als " + place_own + ")";
    }
  }
  const bool sc_done = settings_.SetActionLabel("sc_language", sc_en, sc_de);
  const bool wiiu_done = WiiuLabel(), update_done = UpdateLabel();
  return settings_.SetActionLabel("im_language", en, de) && sc_done && wiiu_done && update_done;
}

bool LauncherUi::WiiuLabel() {
  // On every system with the converter (Linux too since #173; it was Windows-only, and the Deck kept showing "Add"
  // after the figures were in, #173 2026-12-04).
  bool done = true;
  for (const bool sc : {true, false}) {
    const bool ready = sc ? SuperChargersReady() : ImaginatorsReady();
    const char* game = sc ? "SuperChargers" : "Imaginators";
    std::string en = std::string(game) + T(" isn't set up"), de = std::string(game) + " ist nicht eingerichtet";
    if (ready && WiiuFigures::Installed(found_[sc ? SuperChargersIndex() : ImaginatorsIndex()].rom)) {
      en = "Added (press to take them out)";
      de = "Drin (dr\xC3\xBC" "cken zum Herausnehmen)";
    } else if (ready) {
      en = "Add from my Wii U game";
      de = "Aus meinem Wii-U-Spiel hinzuf\xC3\xBCgen";
    }
    done = settings_.SetActionLabel(sc ? "sc_wiiu" : "im_wiiu", en, de) && done;
  }
  return done;
}

void LauncherUi::AskWiiu(bool superchargers) {
  if (wiiu_figures_.running()) return;  // its note shows how far it is
  const char* game = superchargers ? "SuperChargers" : "Imaginators";
  if (!(superchargers ? SuperChargersReady() : ImaginatorsReady())) {
    ShowToast(german_ ? std::string(game) + " braucht zuerst seine Xbox-360-Disc." : std::string(game) + T(" needs its Xbox 360 disc first."),
              10.0);
    return;
  }
  // Not while something else changes the game's files: the language import patches the same archives (it may run
  // before the Wii U figures go in, as they keep what it made; LanguageAllowed keeps it from running after), a disc
  // being set up, an update.
  const size_t index = superchargers ? SuperChargersIndex() : ImaginatorsIndex();
  if (language_import_.running() || title_update_.running() || import_.running() || BeingUpdated(index)) {
    ShowToast(german_ ? "Warte, bis das Einspielen oder Aktualisieren fertig ist." : T("Wait until the import or update is done."),
              8.0);
    return;
  }
  if (WiiuFigures::Installed(found_[superchargers ? SuperChargersIndex() : ImaginatorsIndex()].rom)) {
    wiiu_remove_ = superchargers ? 1 : 2;
    return;
  }
  folder_for_data_ = false;
  folder_browser_.SetForData(false);
  folder_browser_.SetForWiiu(superchargers ? 1 : 2);
  folder_browser_.Open();
}

TitleUpdateGame LauncherUi::UpdateGame(int which) const {
  const size_t index = which == 1 ? SuperChargersIndex() : ImaginatorsIndex();
  TitleUpdateGame game;
  if (index >= found_.size()) return game;
  game.name = german_ ? AllGames()[index].name_de : AllGames()[index].name_en;
  game.title_id = AllGames()[index].title_id;
  game.rom = found_[index].rom;
  game.exe = found_[index].exe;
  return game;
}

int LauncherUi::UpdateFileFor(const std::filesystem::path& file) {
  const int game = GameForTitleId(PackedUpdateTitle(file));
  if (game < 0) return 0;
  const std::string_view key = AllGames()[size_t(game)].key;
  return key == "superchargers" ? 1 : key == "imaginators" ? 2 : 0;
}

bool LauncherUi::UpdateLabel() {
  bool done = true;
  for (const int which : {1, 2}) {
    const char* game = which == 1 ? "SuperChargers" : "Imaginators";
    const bool ready = which == 1 ? SuperChargersReady() : ImaginatorsReady();
    std::string en = std::string(game) + T(" isn't set up"), de = std::string(game) + " ist nicht eingerichtet";
    if (ready && !title_update_.running()) ClearTitleUpdateRest(UpdateGame(which).rom);
    if (ready && TitleUpdateIn(UpdateGame(which).rom)) {
      en = "Added (press to take it out)";
      de = "Drin (dr\xC3\xBC" "cken zum Herausnehmen)";
    } else if (ready) {
      en = "Choose file";
      de = "Datei w\xC3\xA4hlen";
    }
    done = settings_.SetActionLabel(which == 1 ? "import_sc_update" : "import_im_update", en, de) && done;
  }
  return done;
}

bool LauncherUi::FilesBusy(size_t index) {
  if (!language_import_.running() && !wiiu_figures_.running() && !import_.running() && !BeingUpdated(index)) return false;
  ShowToast(german_ ? "Warte, bis das Einspielen oder Aktualisieren fertig ist." : T("Wait until the import or update is done."), 8.0);
  return true;
}

bool LauncherUi::StillRuns(size_t index) {
  const std::vector<Profile> profiles = LoadProfiles(german_);
  if (std::none_of(profiles.begin(), profiles.end(), [&](const Profile& p) { return GameRuns(found_[index], p); })) return false;
  const std::string name = german_ ? AllGames()[index].name_de : AllGames()[index].name_en;
  ShowToast(german_ ? "Beende erst " + name + "." : texts::Fill(T("Close %s first."), {name}), 8.0);
  return true;
}

static std::string CloseFirst(const std::string& game, bool german) {
  return german ? "Beende erst " + game + ", dann geht es." : texts::Fill(T("Close %s first, then try again."), {game});
}

std::string LauncherUi::RunningGame() {
  const std::vector<Profile> profiles = LoadProfiles(german_);
  for (size_t i = 0; i < found_.size(); ++i) {
    if (found_[i].exe.empty()) continue;
    if (std::any_of(profiles.begin(), profiles.end(), [&](const Profile& p) { return GameRuns(found_[i], p); })) {
      return german_ ? AllGames()[i].name_de : AllGames()[i].name_en;
    }
  }
  return {};
}

bool LauncherUi::UnpackingUpdate() {
  if (!title_update_.running()) return false;
  ShowToast(german_ ? "Warte, bis das Update entpackt ist." : T("Wait until the update is unpacked."), 8.0);
  return true;
}

void LauncherUi::AskUpdate(int which) {
  if (title_update_.running()) return;  // its note shows how far it is
  const size_t index = which == 1 ? SuperChargersIndex() : ImaginatorsIndex();
  const TitleUpdateGame game = UpdateGame(which);
  if (!(which == 1 ? SuperChargersReady() : ImaginatorsReady())) {
    ShowToast(german_ ? game.name + " braucht zuerst seine Xbox-360-Disc." : game.name + T(" needs its Xbox 360 disc first."), 10.0);
    return;
  }
  if (FilesBusy(index)) return;
  if (TitleUpdateIn(game.rom)) {
    if (!StillRuns(index)) update_remove_ = which;
    return;
  }
  // The disc first: most discs in Europe can't take the update, and saying so after the choice would be late.
  update_for_ = which;
  title_update_.StartCheck(game, german_);
}

void LauncherUi::TakeUpdatePackage(const std::filesystem::path& chosen, int which) {
  if (!which) which = UpdateFileFor(chosen);
  if (!which) {  // another game's
    ShowToast(german_ ? "Das ist ein Xbox-360-Update f\xC3\xBCr ein anderes Spiel. Nur SuperChargers und Imaginators nehmen hier eins."
                      : T("That's an Xbox 360 update for another game. Only SuperChargers and Imaginators take one here."),
              12.0);
    return;
  }
  if (UnpackingUpdate()) return;
  const size_t index = which == 1 ? SuperChargersIndex() : ImaginatorsIndex();
  const TitleUpdateGame game = UpdateGame(which);
  if (!(which == 1 ? SuperChargersReady() : ImaginatorsReady())) {
    const std::string name = which == 1 ? "SuperChargers" : "Imaginators";
    ShowToast(german_ ? "Das ist das Update von " + name + ". Richte erst das Spiel und seine Disc ein."
                      : texts::Fill(T("That's the update of %s. Set up the game and its disc first."), {name}),
              12.0);
    return;
  }
  if (FilesBusy(index)) return;
  update_for_ = which;
  title_update_.Start(chosen, game, german_);
}

// "Take the Wii U figures out of SuperChargers?": A takes them out (the originals back), B keeps them. The same question
// for the title update.
bool LauncherUi::DrawTakeOut(float width, float height) {
  const float u = UiScale(width, height);
  const bool update = update_remove_ != 0;
  const bool sc = (update ? update_remove_ : wiiu_remove_) == 1;
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("wiiuremove", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const size_t index = sc ? SuperChargersIndex() : ImaginatorsIndex();
  DrawBackdrop(dl, width, height, index < background_art_.size() ? background_art_[index] : std::filesystem::path());
  const float bw = 720 * u, bh = 250 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const std::string title = german_ ? std::string(update ? "Titel-Update aus " : "Wii-U-Figuren aus ") + (sc ? "SuperChargers" : "Imaginators") + " nehmen?"
                                    : std::string(update ? T("Take the title update out of ") : T("Take the Wii U figures out of ")) + (sc ? T("SuperChargers") : T("Imaginators")) + "?";
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title.c_str())) * 0.5f, a.y + 30 * u}, kGold, title.c_str());
  const char* line = update    ? (german_ ? "Nichts wird gel\xC3\xB6scht; es z\xC3\xA4hlen wieder die Spielst\xC3\xA4nde von vorher."
                                          : T("Nothing is deleted; your saves from before count again."))
                     : german_ ? "Die Originaldateien des Spiels kommen zur\xC3\xBC" "ck; Spielst\xC3\xA4nde bleiben."
                               : T("The game's original files come back; your saves stay.");
  Text(dl, regular_, 22 * u, {(width - TextWidth(regular_, 22 * u, line)) * 0.5f, a.y + 88 * u}, kDim, line);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, a.y + 158 * u}, q{x + 260 * u, a.y + 210 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (260 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 60 * u, "A", Rgba(70, 170, 70), german_ ? "Herausnehmen" : T("Take out"));
  const bool no = button(b.x - 320 * u, "B", Rgba(200, 60, 60), german_ ? "Behalten" : T("Keep"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    if (update && (FilesBusy(index) || StillRuns(index))) {
      // Started or begun while the question was open: the note says so, the update stays.
    } else if (update) {
      const std::string kept = TakeTitleUpdateOut(found_[index].rom);
      ShowToast(kept.empty() ? (german_ ? "Das Update lie\xC3\x9F sich nicht herausnehmen. L\xC3\xA4uft das Spiel noch?"
                                        : T("The update couldn't be taken out. Is the game still running?"))
                             : (german_ ? "Das Update ist raus. Seine Dateien liegen noch neben dem Spiel, im Ordner " + kept + "."
                                        : T("The update is out. Its files are still beside the game, in the folder ") + kept + "."),
                12.0);
      language_label_pending_ = true;
      CountAchievements();  // the saves of the game without it
    } else if (!wiiu_figures_.running() && !language_import_.running() && !UnpackingUpdate()) {
      wiiu_figures_.StartRestore(sc ? WiiuFigures::Game::kSuperChargers : WiiuFigures::Game::kImaginators,
                                 found_[index].rom, found_[index].exe.parent_path(), german_);
    }
    wiiu_remove_ = update_remove_ = 0;
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    wiiu_remove_ = update_remove_ = 0;
  }
  return true;
}

// The language import patches the archives the Wii U figures replaced or added: while they are in (or going in), a
// language change would be undone wrongly by taking them out, so it waits until they are out (a toast says so).
bool LauncherUi::WiiuBlocksLanguage(bool superchargers) {
  const size_t index = superchargers ? SuperChargersIndex() : ImaginatorsIndex();
  if (!wiiu_figures_.running() &&
      (index >= found_.size() || found_[index].rom.empty() || !WiiuFigures::Installed(found_[index].rom))) {
    return false;
  }
  ShowToast(german_ ? "Nimm erst die Wii-U-Figuren heraus (die Zeile darunter), dann l\xC3\xA4sst sich die Sprache \xC3\xA4ndern."
                    : T("Take the Wii U figures out first (the row below), then the language can change."),
            10.0);
  return true;
}

void LauncherUi::AskLanguage(const std::filesystem::path& source, bool superchargers) {
  if (language_import_.running()) return;  // its note shows how far it is
  if (WiiuBlocksLanguage(superchargers)) return;
  if (superchargers) {
    if (!SuperChargersReady()) {
      ShowToast(german_ ? "SuperChargers braucht zuerst seine Xbox-360-Disc, dann die Disc mit der Sprache."
                        : T("SuperChargers needs its Xbox 360 disc first, then the disc with the language."),
                10.0);
      return;
    }
    language_for_sc_ = true;
    language_source_ = source;
    language_now_ = ImportedLanguage(found_[SuperChargersIndex()].rom);
    language_row_ = 0;
    ask_language_ = true;
    return;
  }
  language_for_sc_ = false;
  if (!ImaginatorsReady()) {
    ShowToast(german_ ? "Imaginators braucht zuerst seine Xbox-360-Disc, dann die PS3-Disc f\xC3\xBCr die Sprache."
                      : T("Imaginators needs its Xbox 360 disc first, then the PS3 disc for the language."),
              10.0);
    return;
  }
  language_source_ = source;
  language_now_ = ImportedLanguage(found_[ImaginatorsIndex()].rom);
  language_row_ = 0;
  ask_language_ = true;
}

// A disc picked in the disc browser that is a PS3 disc, or one picked for the language chosen in
// the settings: with that language the import starts, else the question which one.
void LauncherUi::TakeLanguageDisc(const std::filesystem::path& chosen) {
  const bool for_language = std::exchange(browse_for_language_, false);
  browser_.SetForLanguage(false);
  if (WiiuBlocksLanguage(for_language && language_for_sc_) || UnpackingUpdate()) return;
  if (for_language && language_for_sc_) {
    std::vector<std::string> has;
    if (!IsSuperChargersDisc(chosen, &has)) {
      ShowToast(german_ ? "Das ist keine Xbox-360-Disc von SuperChargers." : T("That isn't an Xbox 360 disc of SuperChargers."), 8.0);
      return;
    }
    if (std::find(has.begin(), has.end(), language_wanted_) == has.end()) {
      ShowToast(german_ ? "Diese Disc hat die Sprache nicht." : T("That disc doesn't have the language."), 8.0);
      return;
    }
    if (SuperChargersReady() && !language_import_.running()) {
      import_was_sc_ = true;
      language_import_.StartSuperChargers(chosen, found_[SuperChargersIndex()].rom, language_wanted_, german_);
    }
    return;
  }
  if (!IsImaginatorsPs3Disc(chosen)) {
    ShowToast(german_ ? "Das ist keine PS3-Disc von Imaginators." : T("That isn't a PS3 disc of Imaginators."), 8.0);
    return;
  }
  if (for_language && !language_wanted_.empty() && ImaginatorsReady() && !language_import_.running()) {
    import_was_sc_ = false;
    language_import_.Start(chosen, found_[ImaginatorsIndex()].rom, language_wanted_, german_);
    return;
  }
  AskLanguage(chosen);
}

// "Imaginators: language": English, Deutsch, Francais, and the disc's own ones back when another
// is in; up / down and A, or a click; B back.
bool LauncherUi::DrawLanguage(float width, float height) {
  const float u = UiScale(width, height);
  size_t count = 0;
  const LanguageImport::Language* languages = LanguageImport::Languages(&count);
  // SuperChargers (#77): its six but the install's own two, which are the row "as the disc".
  std::vector<LanguageImport::Language> sc_choices;
  std::string own_names = "Espa\xC3\xB1ol / Italiano";
  if (language_for_sc_) {
    const size_t sc = SuperChargersIndex();
    const std::vector<std::string> own = sc < found_.size() ? SuperChargersInstallLanguages(found_[sc].rom)
                                                            : std::vector<std::string>();
    size_t all = 0;
    const LanguageImport::Language* six = LanguageImport::SuperChargersLanguages(&all);
    own_names.clear();
    for (size_t i = 0; i < all; ++i) {
      if (std::find(own.begin(), own.end(), six[i].code) == own.end()) {
        sc_choices.push_back(six[i]);
      } else {
        own_names += (own_names.empty() ? "" : " / ") + std::string(six[i].own);
      }
    }
    languages = sc_choices.data();
    count = sc_choices.size();
  }
  const int rows = int(count) + (language_now_.empty() ? 0 : 1);
  language_row_ = std::clamp(language_row_, 0, rows - 1);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("language", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const size_t im = language_for_sc_ ? SuperChargersIndex() : ImaginatorsIndex();
  DrawBackdrop(dl, width, height, im < background_art_.size() ? background_art_[im] : std::filesystem::path());
  const float row_h = 54 * u;
  const float bw = 800 * u, bh = 236 * u + float(rows) * row_h;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = language_for_sc_ ? (german_ ? "SuperChargers: Sprache" : T("SuperChargers: language"))
                                       : (german_ ? "Imaginators: Sprache" : T("Imaginators: language"));
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title)) * 0.5f, a.y + 26 * u}, kGold, title);
  const char* line = language_for_sc_
                         ? (german_ ? "Welche Sprache soll SuperChargers sprechen? Danach w\xC3\xA4hlst du eine Xbox-360-Disc "
                                      "des Spiels, die sie hat (.iso oder entpackter Ordner; auch eine andere Fassung geht)."
                                    : T("Which language should SuperChargers speak? Then you pick an Xbox 360 disc of the "
                                      "game that has it (.iso or unpacked folder; another edition is fine)."))
                     : language_source_.empty()
                         ? (german_ ? "Welche Sprache soll Imaginators sprechen? Danach w\xC3\xA4hlst du deine PS3-Disc "
                                      "des Spiels (.iso oder entpackter Ordner)."
                                    : T("Which language should Imaginators speak? Then you pick your PS3 disc of the "
                                      "game (.iso or unpacked folder)."))
                         : (german_ ? "Deine PS3-Disc von Imaginators hat Texte, Stimmen und Filme in mehr Sprachen. "
                                      "Welche soll Imaginators sprechen?"
                                    : T("Your PS3 disc of Imaginators has texts, voices and movies in more languages. "
                                      "Which one should Imaginators speak?"));
  Text(dl, regular_, 21 * u, {a.x + 40 * u, a.y + 78 * u}, kWhite, line, bw - 80 * u);
  const ImGuiIO& io = ImGui::GetIO();
  int clicked = -1;
  for (int r = 0; r < rows; ++r) {
    const bool own = r == int(count);  // the disc's own languages back
    const ImVec2 p{a.x + 40 * u, a.y + 150 * u + float(r) * row_h}, q{b.x - 40 * u, p.y + row_h - 8 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) language_row_ = r;
    const bool chosen = r == language_row_;
    dl->AddRectFilled(p, q, chosen ? Rgba(70, 80, 150, 245) : Rgba(30, 40, 90, 240), 14 * u);
    if (chosen) dl->AddRect(p, q, kGold, 14 * u, 0, 2 * u);
    const std::string label =
        own ? own_names + (german_ ? " (wie die Disc)" : T(" (the disc's own)"))
            : std::string(languages[r].own);
    Text(dl, bold_, 24 * u, {p.x + 24 * u, p.y + 9 * u}, kWhite, label.c_str());
    if (!own && language_now_ == languages[r].code) {
      const char* now = german_ ? "jetzt" : T("now");
      Text(dl, regular_, 20 * u, {q.x - 24 * u - TextWidth(regular_, 20 * u, now), p.y + 12 * u}, kGold, now);
    }
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = r;
  }
  const char* note = language_for_sc_
                         ? (german_ ? "Ein paar Minuten; Spielst\xC3\xA4nde bleiben. Zur\xC3\xBC" "ck geht es hier jederzeit."
                                    : T("A few minutes; your saves stay. You can go back here any time."))
                     : german_ ? "Etwa eine Minute. Spielst\xC3\xA4nde bleiben; zur\xC3\xBC" "ck geht es jederzeit unter "
                               "Y > Sprache und Figuren auf der Karte von Imaginators."
                             : T("About a minute. Your saves stay; you can go back any time: Y on Imaginators' card > "
                               "Language and figures.");
  Text(dl, regular_, 18 * u, {a.x + 40 * u, b.y - 74 * u}, kDim, note, bw - 80 * u);
  ButtonHint(dl, bold_, 22 * u, {a.x + 40 * u, b.y - 42 * u}, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose"));
  ButtonHint(dl, bold_, 22 * u, {a.x + 250 * u, b.y - 42 * u}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  ImGui::End();
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
      ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    language_row_ = (language_row_ + rows - 1) % rows;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
      ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    language_row_ = (language_row_ + 1) % rows;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_language_ = false;
    return true;
  }
  if (clicked >= 0) language_row_ = clicked;
  if (clicked < 0 && !ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) && !ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    return true;
  }
  ask_language_ = false;
  const char* game = language_for_sc_ ? "SuperChargers" : "Imaginators";
  if (!(language_for_sc_ ? SuperChargersReady() : ImaginatorsReady()) || language_import_.running()) return true;
  if (UnpackingUpdate()) return true;
  const std::filesystem::path rom = found_[im].rom;
  if (language_row_ == int(count)) {
    import_was_sc_ = language_for_sc_;
    place_undone_ = import_was_sc_ ? std::string() : ImportedPlace(rom);
    language_import_.StartRestore(rom, german_, game);
    return true;
  }
  const std::string code = languages[language_row_].code;
  if (code == language_now_) {
    ShowToast(german_ ? std::string(game) + " spricht schon " + languages[language_row_].name_de + "."
                      : texts::Fill(T("%s speaks %s already."), {std::string(game), T(languages[language_row_].name_en)}));
    return true;
  }
  if (!language_source_.empty()) {
    import_was_sc_ = language_for_sc_;
    if (language_for_sc_) {
      language_import_.StartSuperChargers(language_source_, rom, code, german_);
    } else {
      language_import_.Start(language_source_, rom, code, german_);
    }
  } else {
    language_wanted_ = code;
    browse_for_language_ = true;
    browser_.SetForLanguage(true, language_for_sc_);
    browser_.Open();  // TakeLanguageDisc takes the disc
  }
  return true;
}

bool LauncherUi::DrawProfileBadge(float width, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const Profile& p = ActiveProfile();
  const float radius = 30 * u;
  // Its game mode when it has one (the owner, 2026-12-22: the mode belongs to the profile, not to one game).
  const bool on_run = run_kind_ != RunKind::kNormal;
  const std::string label = on_run ? RunKindName(run_kind_, german_) : german_ ? "Profil" : T("Profile");
  const float name_w = std::max(TextWidth(bold_, 24 * u, p.name.c_str()), TextWidth(regular_, 17 * u, label.c_str()));
  const float right = width - 48 * u;
  const ImVec2 c{right - radius, 70 * u};
  const float left = c.x - radius - 14 * u - name_w;
  const bool hovered = io.MousePos.x >= left && io.MousePos.x < right && io.MousePos.y >= c.y - radius &&
                       io.MousePos.y < c.y + radius;
  if (hovered || top_focus_ == 1) {
    dl->AddRectFilled({left - 14 * u, c.y - radius - 8 * u}, {right + 8 * u, c.y + radius + 8 * u},
                      Rgba(255, 210, 90, 30), radius);
  }
  if (top_focus_ == 1) {  // chosen with the pad
    dl->AddRect({left - 14 * u, c.y - radius - 8 * u}, {right + 8 * u, c.y + radius + 8 * u}, kGold, radius, 0,
                2.5f * u);
  }
  Text(dl, regular_, 17 * u, {c.x - radius - 14 * u - TextWidth(regular_, 17 * u, label.c_str()), c.y - 28 * u},
       on_run ? Rgba(214, 180, 255) : kDim, label.c_str());
  Text(dl, bold_, 24 * u, {c.x - radius - 14 * u - TextWidth(bold_, 24 * u, p.name.c_str()), c.y - 6 * u}, kWhite,
       p.name.c_str());
  DrawProfilePicture(dl, p, c, radius);
  dl->AddCircle(c, radius, kGold, 48, 2.5f * u);
  // Light round the profile's border (the owner's wish, 2026-10-24: little sparks along it): a glow
  // that breathes, three sparks circling at their own pace and motes drifting off. Off with the
  // "Animationen" setting.
  if (hub_.animations) {
    const float t = float(ImGui::GetTime());
    const float breathe = 0.5f + 0.5f * std::sin(t * 1.6f);
    dl->AddCircle(c, radius + 3 * u, Rgba(255, 210, 90, int(35 + 45 * breathe)), 48, 4.0f * u);
    // Only particles here (the owner, #26: the three circling sparks were too much); the chosen
    // card keeps its sparks.
    for (int i = 0; i < 10; ++i) {
      float phase = t * 0.45f + float(i) * 0.618034f;
      phase -= std::floor(phase);
      const float a = float(i) * 2.399963f + t * 0.25f;
      const float d = radius + 4 * u + phase * 18 * u;
      dl->AddCircleFilled({c.x + std::cos(a) * d, c.y + std::sin(a) * d}, 1.7f * u,
                          Rgba(255, 230, 160, int(200 * (1.0f - phase) * std::min(1.0f, phase * 5.0f))));
    }
  }
  // The connected controllers left of it, as on the Xbox: each pad's number and its battery
  // (three bars; a wired pad has none). A click on one opens the controller settings (#35).
  pad_clicked_ = false;
  auto pad_hover = [&](ImVec2 a, ImVec2 b) {
    if (!ImGui::IsMouseHoveringRect(a, b)) return;
    dl->AddRectFilled({a.x - 4 * u, a.y - 4 * u}, {b.x + 4 * u, b.y + 4 * u}, Rgba(255, 210, 90, 40), 13 * u);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) pad_clicked_ = true;
  };
  float px = left - 26 * u;
  for (int pad = int(kMaxPads) - 1; pad >= 0; --pad) {
    if (!g_pad_connected[pad]) continue;
    const int level = PadBattery(uint32_t(pad));
    const float w = (level >= 0 ? 52 : 32) * u, h = 30 * u;
    const ImVec2 a{px - w, c.y - h * 0.5f}, b{px, c.y + h * 0.5f};
    pad_hover(a, b);
    dl->AddRectFilled(a, b, Rgba(40, 50, 100, 230), 10 * u);
    dl->AddRect(a, b, Rgba(90, 100, 150), 10 * u, 0, 1.5f * u);
    const std::string number = std::to_string(pad + 1);
    const float nx = level >= 0 ? a.x + 10 * u : a.x + (w - TextWidth(bold_, 20 * u, number.c_str())) * 0.5f;
    Text(dl, bold_, 20 * u, {nx, c.y - 12 * u}, kWhite, number.c_str());
    for (int bar = 0; bar < 3 && level >= 0; ++bar) {
      const float bx = a.x + 26 * u + bar * 7 * u;
      const ImU32 col = bar < level ? (level == 1 ? Rgba(240, 110, 110) : Rgba(110, 220, 110)) : Rgba(70, 80, 120);
      dl->AddRectFilled({bx, c.y - 8 * u}, {bx + 5 * u, c.y + 8 * u}, col, 1.5f * u);
    }
    px = a.x - 8 * u;
  }
  // DirectInput pads (pad_state.h) have no XInput slot: a small pad shape for each.
  for (size_t extra = 0, extra_n = ExtraPadCount(); extra < extra_n; ++extra) {
    const float w = 40 * u, h = 30 * u;
    const ImVec2 a{px - w, c.y - h * 0.5f}, b{px, c.y + h * 0.5f};
    pad_hover(a, b);
    dl->AddRectFilled(a, b, Rgba(40, 50, 100, 230), 10 * u);
    dl->AddRect(a, b, Rgba(90, 100, 150), 10 * u, 0, 1.5f * u);
    const ImVec2 m{(a.x + b.x) * 0.5f, c.y};
    dl->AddRectFilled({m.x - 12 * u, m.y - 6 * u}, {m.x + 12 * u, m.y + 6 * u}, kWhite, 6 * u);
    dl->AddCircleFilled({m.x - 6 * u, m.y}, 2.5f * u, Rgba(40, 50, 100));
    dl->AddCircleFilled({m.x + 6 * u, m.y}, 2.5f * u, Rgba(40, 50, 100));
    px = a.x - 8 * u;
  }
  // The controllers chosen with the pad: a gold frame round all of them.
  if (top_focus_ == 0 && px < left - 26 * u) {
    dl->AddRect({px + 2 * u, c.y - 21 * u}, {left - 20 * u, c.y + 21 * u}, kGold, 14 * u, 0, 2.5f * u);
  }
  // A real USB portal left of them (#42): a small portal, lit while the chosen game uses it (its
  // Portal setting "Both" or "USB only"), grey while it plays with the virtual one. A click says
  // which portal it is and how the game gets to use it.
  if (const UsbPortalKind portal = g_usb_portal.load(); portal != UsbPortalKind::kNone) {
    std::string mode;
    if (selected_ < found_.size()) {
      if (auto it = found_[selected_].settings.find("portal_mode"); it != found_[selected_].settings.end()) {
        mode = it->second;
        std::erase(mode, '"');
      }
    }
    // No line in the settings file: the games' default, which uses a real portal (hybrid).
    const bool used = mode.empty() || mode == "hybrid" || mode == "usb";
    const float w = 46 * u, h = 30 * u;
    const ImVec2 a{px - w, c.y - h * 0.5f}, b{px, c.y + h * 0.5f};
    const bool over = ImGui::IsMouseHoveringRect(a, b);
    if (over) dl->AddRectFilled({a.x - 4 * u, a.y - 4 * u}, {b.x + 4 * u, b.y + 4 * u}, Rgba(255, 210, 90, 40), 13 * u);
    dl->AddRectFilled(a, b, Rgba(40, 50, 100, 230), 10 * u);
    dl->AddRect(a, b, Rgba(90, 100, 150), 10 * u, 0, 1.5f * u);
    // The portal: a dark base and its top, glowing in the portal's blue when in use.
    const ImVec2 m{(a.x + b.x) * 0.5f, c.y + 3 * u};
    dl->AddEllipseFilled({m.x, m.y + 4 * u}, {15 * u, 6 * u}, Rgba(20, 22, 40));
    dl->AddRectFilled({m.x - 15 * u, m.y - 1 * u}, {m.x + 15 * u, m.y + 4 * u}, Rgba(20, 22, 40));
    dl->AddEllipseFilled({m.x, m.y - 1 * u}, {15 * u, 6 * u}, used ? Rgba(70, 150, 255) : Rgba(95, 105, 135));
    dl->AddEllipse({m.x, m.y - 1 * u}, {15 * u, 6 * u}, Rgba(210, 215, 235), 0, 0, 1.5f * u);
    if (used) {
      const float pulse = 0.5f + 0.5f * std::sin(float(ImGui::GetTime()) * 2.5f);
      dl->AddEllipseFilled({m.x, m.y - 6 * u}, {9 * u, 4 * u}, Rgba(150, 210, 255, int(60 + 80 * pulse)));
    }
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      const std::string game = selected_ < AllGames().size()
                                   ? (german_ ? AllGames()[selected_].name_de : AllGames()[selected_].name_en)
                                   : std::string();
      std::string text = portal == UsbPortalKind::kXbox360
                             ? (german_ ? "Xbox-360-Portal am USB (noch nicht getestet). " : T("Xbox 360 portal on USB (not tested yet). "))
                             : (german_ ? "Echtes Portal am USB (PS3 / Wii / Wii U). " : T("Real portal on USB (PS3 / Wii / Wii U). "));
      if (used) {
        text += german_ ? game + " benutzt es." : game + T(" uses it.");
      } else {
        text += german_ ? game + " spielt mit dem virtuellen Portal. F\xC3\xBCr das echte: Einstellungen des Spiels (Y / "
                                 "Tab) > Portal > \xE2\x80\x9E" "Automatisch\xE2\x80\x9C oder \xE2\x80\x9ENur echtes Portal\xE2\x80\x9C."
                        : game + T(" plays with the virtual portal. To use the real one: the game's settings (Y / Tab) > Portal > \"Automatic\" or \"Real portal only\".");
      }
      ShowToast(text, 10.0);
    }
    px = a.x - 8 * u;
  }
  badge_left_ = px;  // DrawUpdateAll keeps left of it
  return hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

bool LauncherUi::Draw(float width, float height) {
  // The screen this frame will draw, in DrawScreens' order.
  const char* window = starting_                       ? "starting"
                       : hub_update_ && !hub_update_put_off_ ? "hubupdate"
                       : ask_updates_found_ && !install_process_ ? "updatesfound"
                       : folder_browser_.is_open()     ? "files"
                       : ask_language_                 ? "language"
                       : setup_.is_open()              ? "setup"
                       : ask_import_settings_          ? "importquestion"
                       : ask_export_game_              ? "exportgame"
                       : ask_one_game_import_          ? "onegameimport"
                       : ask_import_figures_           ? "importfigures"
                       : !ask_reimport_.empty()        ? "reimportquestion"
                       : confirm_quit_                 ? "quit"
                       : ask_update_ >= 0              ? "update"
                       : crash_code_ != 0              ? "crash"
                       : browser_.is_open()             ? "files"
                       : profiles_screen_.is_open()     ? "profiles"
                       : saves_screen_.is_open()        ? "saves"
                       : coop_screen_.is_open()         ? "coop"
                       : achievements_screen_.is_open() ? "achievements"
                       : ds3_screen_.is_open()          ? "3ds"
                       : modes_screen_.is_open()        ? "modes"
                       : first_screen_.is_open()        ? "firstskylander"
                       : figures_screen_.is_open()      ? "figures"
                       : hub_screen_.is_open() || settings_.is_open() ? "settings"
                                                                      : "launcher";
  const double now = ImGui::GetTime();
  // A message set when a game ended (a negative time: its length) counts from this frame on: no
  // frames were drawn while the game ran, and ImGui's clock jumps ahead on the first one after it.
  if (error_until_ < 0) error_until_ = now - error_until_;
  if (platinum_until_ < 0) platinum_until_ = now - platinum_until_;
  if (window != shown_window_) {
    shown_window_ = window;
    shown_since_ = now;
  }
  {
    // The last played game, by the active profile's saves as the first card is chosen. The setting shows while it is stepped
    // through, before it is saved.
    int last = -1;
    for (size_t i = 0; i < last_saved_.size(); ++i) {
      if (last_saved_[i] && (last < 0 || last_saved_[i] > last_saved_[size_t(last)])) last = int(i);
    }
    const std::string stepped = hub_screen_.is_open() ? hub_screen_.EditedValue("font") : std::string();
    ChooseGameFont(stepped.empty() ? hub_.font : stepped, last);
  }
  const bool keep = DrawScreens(width, height);
  // What the figure import brought in (#34), over whatever screen is open.
  if (const std::string summary = figure_import_.TakeSummary(); !summary.empty()) {
    ShowToast((german_ ? "Imaginators-Figuren: " : T("Imaginators figures: ")) + summary, 12.0);
  }
  if (const std::string summary = wiiu_figures_.TakeSummary(); !summary.empty()) {
    ShowToast(summary, 14.0);
    language_label_pending_ = true;  // the Wii U rows' values come with the language ones
  }
  if (const std::string summary = title_update_.TakeSummary(); !summary.empty()) {
    ShowToast(summary, 14.0);
    language_label_pending_ = true;
    CountAchievements();
  }
  // Its disc fits: now the package, when the player is still on that page.
  if (title_update_.TakeChecked() && settings_.is_open() && !browser_.is_open() &&
      settings_game_ == (update_for_ == 1 ? SuperChargersIndex() : ImaginatorsIndex())) {
    browser_.SetForLanguage(false);
    browser_.SetForUpdate(update_for_);
    browser_.Open();
  }
  if (const std::string summary = language_import_.TakeSummary(); !summary.empty()) {
    ShowToast(summary, 14.0);
    language_label_pending_ = true;
    SetImportedLanguage(import_was_sc_);
  }
  // The data export (shown in Explorer) or import (#40): the launcher's settings, the profiles
  // and the games' settings read again after an import.
  if (const std::string summary = data_transfer_.TakeSummary(); !summary.empty()) {
    ShowToast(summary, 16.0);
    if (const std::filesystem::path file = data_transfer_.TakeExported(); !file.empty()) {
      OpenInFileManager(file, true);
    } else {
      hub_ = LoadHubSettings();
      ApplyHubSettings();
      LoadProfiles(german_);
      for (Found& f : found_) {
        if (!f.exe.empty()) f.settings = ReadIni(GameSettingsFile(f));
      }
      for (SettingsLoader& loader : loaders_) loader = SettingsLoader();
    }
  }
  TakeContents(std::string_view(window) == "launcher" || std::string_view(window) == "settings");
  DrawToast(width, height, std::string_view(window) == "launcher");
  // The chosen game's title music, once it is there (UpdateTitleMusicExport fetches it).
  UpdateTitleMusicExport();
  UpdatePictureExport();
  UpdateInstall();
  UpdateReleases();
  UpdateDownload();
  UpdateQueue();
  UpdateImport();
  {
    std::filesystem::path wanted;
    // None while a game starts or runs: Start's music_.Stop() was undone by the launch screen's next
    // frame, and the music went on behind the game (a colleague's Bazzite, #20).
    if (hub_.title_music && running_key_.empty() && !ds3_process_ && !coop_process_ && selected_ < found_.size() &&
        !found_[selected_].exe.empty()) {
      wanted = TitleMusicFile(selected_);
    }
    // The volume as the launcher's settings show it while they are open, before it is saved (#24).
    int volume = hub_.music_volume;
    if (hub_screen_.is_open()) {
      if (const std::string v = hub_screen_.EditedValue("music_volume"); !v.empty()) volume = std::atoi(v.c_str());
    }
    music_.SetLoudness(float(std::clamp(volume, 0, 100)) / 100.0f);
    music_.Play(wanted);  // the player's own thread fades and opens (#203)
  }
  // The animation: the frame's vertices of that window moved and faded (the first 0.32 s): a
  // screen slides in from the left, the start screen rises when it comes back.
  const float t = hub_.animations ? std::clamp(float((now - shown_since_) / 0.32), 0.0f, 1.0f) : 1.0f;
  if (t < 1.0f) {
    if (ImGuiWindow* w = ImGui::FindWindowByName(window)) {
      const float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
      const bool start_screen = std::string_view(window) == "launcher";
      const float dx = start_screen ? 0.0f : -(1.0f - ease) * width * 0.18f;
      const float dy = start_screen ? (1.0f - ease) * height * 0.05f : 0.0f;
      const float fade = start_screen ? 0.25f + 0.75f * ease : ease;
      for (ImDrawVert& v : w->DrawList->VtxBuffer) {
        v.pos.x += dx;
        v.pos.y += dy;
        const ImU32 a = (v.col >> IM_COL32_A_SHIFT) & 0xFF;
        v.col = (v.col & ~IM_COL32_A_MASK) | (ImU32(float(a) * fade) << IM_COL32_A_SHIFT);
      }
    }
  }
  return keep;
}

// A game installed with its disc but without its pictures (achievements.txt is the last thing the
// export writes): the game writes them, hidden and muted, one game at a time and after the title
// music (games.h StartPictureExport). The library, the cards and the achievements then have them.
LauncherUi::~LauncherUi() {
  title_update_.Stop();
  if (pictures_process_) TerminateAndCloseProcess(pictures_process_);
  if (export_process_) TerminateAndCloseProcess(export_process_);
}

void LauncherUi::UpdatePictureExport() {
  if (pictures_tried_.size() != found_.size()) pictures_tried_.assign(found_.size(), false);
  if (pictures_process_) {
    if (IsProcessRunning(pictures_process_, 0)) {
      if (ImGui::GetTime() - pictures_since_ < 200.0) return;
      TerminateAndCloseProcess(pictures_process_);
    } else {
      CloseProcessHandle(pictures_process_);
    }
    hero_checked_ = -100.0;  // the cards' hero pictures looked for again
    CountAchievements();
  }
  if (export_process_ || starting_ || install_process_ || import_.running() || NoGameArt()) return;
  if (wiiu_figures_.running()) return;  // it changes the archives the pictures come from
  for (size_t i = 0; i < found_.size(); ++i) {
    const Found& f = found_[i];
    const bool again = pictures_again_ == i;
    if ((pictures_tried_[i] && !again) || f.exe.empty() || f.disc.load() != DiscState::kMatches) continue;
    std::error_code ec;
    // The game adds the pictures that are missing, so a run after an import costs only its half minute.
    if (!again && std::filesystem::is_regular_file(PicturesDir(i) / "achievements.txt", ec)) {
      // Pictures that came with a later version of the game (Imaginators' chests, SuperChargers' trophies): asked for
      // once per version, else they stayed away until the game itself ran. Looked at once per start of the launcher.
      if (!PicturesBehind(i, f)) {
        pictures_tried_[i] = true;
        continue;
      }
    }
    pictures_tried_[i] = true;
    if (again) pictures_again_.reset();
    if (StartPictureExport(i, f, &pictures_process_)) {
      PicturesAsked(i, f);
      pictures_game_ = i;
      pictures_since_ = ImGui::GetTime();
    } else {
      pictures_process_ = nullptr;
    }
    return;
  }
}

// The chosen game's title music, written from its disc by the game when it has none yet: once per
// launch and game, hidden, a second or two (games.h StartTitleMusicExport). A build from before
// the export can't (it plays none then until it ran once).
void LauncherUi::UpdateTitleMusicExport() {
  if (export_tried_.size() != found_.size()) export_tried_.assign(found_.size(), false);
  if (export_process_) {
    if (IsProcessRunning(export_process_, 0)) {
      if (ImGui::GetTime() - export_since_ < 30.0) return;
      TerminateAndCloseProcess(export_process_);
    } else {
      CloseProcessHandle(export_process_);
    }
  }
  if (!hub_.title_music || selected_ >= found_.size() || export_tried_[selected_] || NoGameArt()) return;
  const Found& f = found_[selected_];
  if (f.exe.empty() || f.disc.load() != DiscState::kMatches) return;
  std::error_code ec;
  if (std::filesystem::is_regular_file(TitleMusicFile(selected_), ec)) return;
  export_tried_[selected_] = true;
  if (StartTitleMusicExport(selected_, f, &export_process_)) {
    export_game_ = selected_;
    export_since_ = ImGui::GetTime();
  } else {
    export_process_ = nullptr;
  }
}

// While a game starts: its background and name, until its window is up (main.cpp hides the
// launcher then), so the desktop doesn't show for the seconds before.
bool LauncherUi::DrawStarting(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("starting", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height,
               starting_game_ < background_art_.size() ? background_art_[starting_game_] : std::filesystem::path());
  const Game& game = AllGames()[std::min(starting_game_, AllGames().size() - 1)];
  const std::string title = german_ ? std::string(game.name_de) + " startet ..." : std::string(game.name_en) + T(" is starting ...");
  // In the upper part: the games' backgrounds have their logo in the lower right half.
  Text(dl, bold_, 44 * u, {(width - TextWidth(bold_, 44 * u, title.c_str())) * 0.5f, height * 0.28f}, kGold,
       title.c_str());
  // A ring of dots turning, so it doesn't look stuck.
  const ImVec2 c{width * 0.5f, height * 0.28f + 110 * u};
  const double t = ImGui::GetTime() - starting_since_;
  for (int i = 0; i < 12; ++i) {
    const float a = float(i) / 12.0f * 6.2832f;
    const float lit = float(std::fmod(t * 1.5 - i / 12.0, 1.0));
    dl->AddCircleFilled({c.x + std::cos(a) * 26 * u, c.y + std::sin(a) * 26 * u}, 5 * u,
                        Rgba(255, 210, 90, int(60 + 195 * (1.0f - lit))));
  }
  ImGui::End();
  return true;
}

// "Beenden?": A / Enter quits, B / Esc goes back to the start screen; the mouse can click either.
bool LauncherUi::DrawQuitConfirm(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("quit", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height,
               selected_ < background_art_.size() ? background_art_[selected_] : std::filesystem::path());
  const float bw = 560 * u, bh = 210 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Core of Light beenden?" : T("Quit Core of Light?");
  Text(dl, bold_, 34 * u, {(width - TextWidth(bold_, 34 * u, title)) * 0.5f, a.y + 40 * u}, kGold, title);
  // The two answers as buttons with their pad button.
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, a.y + 120 * u}, q{x + 220 * u, a.y + 172 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (220 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Beenden" : T("Quit"));
  const bool no = button(b.x - 270 * u, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    return false;
  }
  if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    confirm_quit_ = false;
  }
  return true;
}

bool LauncherUi::DrawImportQuestion(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("importquestion", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, {});
  const float bw = 720 * u, bh = 290 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Einstellungen ersetzen?" : T("Replace the settings?");
  Text(dl, bold_, 34 * u, {(width - TextWidth(bold_, 34 * u, title)) * 0.5f, a.y + 30 * u}, kGold, title);
  std::string games;
  for (const std::string& g : data_transfer_.settings_differ()) games += (games.empty() ? "" : ", ") + g;
  const std::string text =
      (german_ ? "Diese Spiele haben hier schon Einstellungen: " : T("These games already have settings on this "
                                                                   "PC: ")) + games +
      (german_ ? ". Durch die aus der Datei ersetzen? Die jetzigen bleiben als Kopie daneben. Alles andere kommt so "
                 "oder so dazu, ohne etwas ungefragt zu \xC3\xBC" "berschreiben."
               : T(". Replace them with the ones from the file? The current ones are kept as a copy next to them. "
                 "Everything else is imported either way, and nothing is overwritten without asking."));
  dl->AddText(regular_, 20 * u, {a.x + 36 * u, a.y + 88 * u}, kWhite, text.c_str(), nullptr, bw - 72 * u);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 76 * u}, q{x + 280 * u, b.y - 24 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (280 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool replace = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Ersetzen" : T("Replace"));
  const bool keep = button(b.x - 330 * u, "B", Rgba(200, 60, 60), german_ ? "Meine behalten" : T("Keep mine"));
  ImGui::End();
  if (replace || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    ask_import_settings_ = false;
    StartDataImport(true);
  } else if (keep || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_import_settings_ = false;
    StartDataImport(false);
  }
  return true;
}

void LauncherUi::StartDataImport(bool replace_settings) {
  import_replace_settings_ = replace_settings;
  ask_import_figures_ = !data_transfer_.figures_differ().empty();
  // A running game writes its settings and the figures it has on the portal over the file's.
  if (ask_import_figures_ || replace_settings) {
    if (const std::string game = RunningGame(); !game.empty()) {
      ask_import_figures_ = false;
      ShowToast(CloseFirst(game, german_), 8.0);
      return;
    }
  }
  if (!ask_import_figures_) data_transfer_.StartImport(replace_settings, false);
}

// The figures here that differ from the file's (#279): someone who plays on two devices wants the levels and gold of
// the other one with its save. Yours go into Backups\Figures first.
bool LauncherUi::DrawImportFiguresQuestion(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("importfigures", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, {});
  const float bw = 720 * u, bh = 290 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Skylander ersetzen?" : T("Replace your Skylanders?");
  Text(dl, bold_, 34 * u, {(width - TextWidth(bold_, 34 * u, title)) * 0.5f, a.y + 30 * u}, kGold, title);
  const std::vector<std::string>& names = data_transfer_.figures_differ();
  std::string some;
  for (size_t i = 0; i < names.size() && i < 3; ++i) some += (i ? ", " : "") + names[i];
  if (names.size() > 3) some += ", ...";
  const std::string text =
      (german_ ? "In der Datei anders als hier: " : T("Different in the file: ")) + std::to_string(names.size()) + " (" + some + "). " +
      (german_ ? "Durch die aus der Datei ersetzen, mit deren Stufe, Gold und Verbesserungen? Deine werden vorher "
                 "gesichert, "
                 "das Portal-Men\xC3\xBC im Spiel kann sie zur\xC3\xBC" "ckholen."
               : T("Replace them with the ones from the file, with their level, gold and upgrades? Yours are backed up "
                 "first, and the portal menu in the game can put them back."));
  dl->AddText(regular_, 20 * u, {a.x + 36 * u, a.y + 88 * u}, kWhite, text.c_str(), nullptr, bw - 72 * u);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 76 * u}, q{x + 280 * u, b.y - 24 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (280 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool replace = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Ersetzen" : T("Replace"));
  const bool keep = button(b.x - 330 * u, "B", Rgba(200, 60, 60), german_ ? "Meine behalten" : T("Keep mine"));
  ImGui::End();
  if (replace || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    // Not while a game runs: it would write the Skylander on its portal back over the file's.
    if (!running_key_.empty()) {
      ShowToast(german_ ? "Schlie\xC3\x9F" "e zuerst das Spiel." : T("Close the game first."), 8.0);
      return true;
    }
    ask_import_figures_ = false;
    data_transfer_.StartImport(import_replace_settings_, true);
  } else if (keep || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_import_figures_ = false;
    data_transfer_.StartImport(import_replace_settings_, false);
  }
  return true;
}

// "Share one game's saves" (#161): the six games with their number of saves, and "Figures too";
// up / down and A, or a click; B back. A game that isn't set up, has no saves or runs can't be chosen.
bool LauncherUi::DrawExportGame(float width, float height) {
  const float u = UiScale(width, height);
  const int games = int(AllGames().size());
  const int rows = games + 1;  // the last row: the figures too, on or off
  export_game_row_ = std::clamp(export_game_row_, 0, rows - 1);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("exportgame", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, {});
  const float row_h = 54 * u;
  const float bw = 800 * u, bh = 236 * u + float(rows) * row_h;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Spielst\xC3\xA4nde eines Spiels teilen" : T("Share one game's saves");
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title)) * 0.5f, a.y + 26 * u}, kGold, title);
  const char* line = german_ ? "Welches Spiel? Seine Spielst\xC3\xA4nde kommen in eine Datei auf dem Desktop, ohne die "
                               "Einstellungen des Spiels."
                             : T("Which game? Its saves go into a file on the desktop, without the game's settings.");
  Text(dl, regular_, 21 * u, {a.x + 40 * u, a.y + 78 * u}, kWhite, line, bw - 80 * u);
  const ImGuiIO& io = ImGui::GetIO();
  int clicked = -1;
  for (int r = 0; r < rows; ++r) {
    const ImVec2 p{a.x + 40 * u, a.y + 150 * u + float(r) * row_h}, q{b.x - 40 * u, p.y + row_h - 8 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) export_game_row_ = r;
    const bool chosen = r == export_game_row_;
    dl->AddRectFilled(p, q, chosen ? Rgba(70, 80, 150, 245) : Rgba(30, 40, 90, 240), 14 * u);
    if (chosen) dl->AddRect(p, q, kGold, 14 * u, 0, 2 * u);
    std::string label, right;
    bool usable = true;
    if (r < games) {
      const Game& g = AllGames()[size_t(r)];
      label = german_ ? g.name_de : g.name_en;
      const int saves = r < int(export_game_saves_.size()) ? export_game_saves_[size_t(r)] : -1;
      usable = saves > 0 && !(running_game_ == size_t(r) && !running_key_.empty());
      if (saves < 0) {
        right = german_ ? "nicht eingerichtet" : T("not set up");
      } else if (saves == 0) {
        right = german_ ? "keine Spielst\xC3\xA4nde" : T("no saves");
      } else if (!usable) {
        right = german_ ? "l\xC3\xA4uft gerade" : T("running");
      } else {
        right = std::to_string(saves) + (german_ ? (saves == 1 ? " Spielstand" : " Spielst\xC3\xA4nde")
                                                 : (saves == 1 ? T(" save") : T(" saves")));
      }
    } else {
      label = german_ ? "Meine Figuren auch" : T("My figures too");
      right = export_game_figures_ ? (german_ ? "An" : T("On")) : (german_ ? "Aus" : T("Off"));
    }
    Text(dl, bold_, 24 * u, {p.x + 24 * u, p.y + 9 * u}, usable ? kWhite : kDim, label.c_str());
    Text(dl, regular_, 20 * u, {q.x - 24 * u - TextWidth(regular_, 20 * u, right.c_str()), p.y + 12 * u},
         r == games ? kGold : kDim, right.c_str());
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = r;
  }
  const char* note = german_ ? "Wer die Datei importiert, bekommt diese Spielst\xC3\xA4nde statt seiner; seine werden "
                               "vorher gesichert."
                             : T("Whoever imports the file gets these saves instead of theirs; theirs are backed up "
                               "first.");
  Text(dl, regular_, 18 * u, {a.x + 40 * u, b.y - 74 * u}, kDim, note, bw - 80 * u);
  ButtonHint(dl, bold_, 22 * u, {a.x + 40 * u, b.y - 42 * u}, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose"));
  ButtonHint(dl, bold_, 22 * u, {a.x + 250 * u, b.y - 42 * u}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  ImGui::End();
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp) ||
      ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    export_game_row_ = (export_game_row_ + rows - 1) % rows;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown) ||
      ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    export_game_row_ = (export_game_row_ + 1) % rows;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_export_game_ = false;
    return true;
  }
  if (clicked >= 0) export_game_row_ = clicked;
  if (clicked < 0 && !ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) && !ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    return true;
  }
  if (export_game_row_ == games) {  // the figures row: A switches it
    export_game_figures_ = !export_game_figures_;
    return true;
  }
  const size_t game = size_t(export_game_row_);
  const int saves = game < export_game_saves_.size() ? export_game_saves_[game] : -1;
  if (saves <= 0 || (running_game_ == game && !running_key_.empty()) || data_transfer_.running()) return true;
  ask_export_game_ = false;
  data_transfer_.StartExportGame(game, found_[game], export_game_figures_, german_);
  hub_screen_.ShowMessage(german_ ? "Exportiere ..." : T("Exporting ..."));
  return true;
}

// A file from "Share one game's saves" (#161): replace that game's saves here with the file's? Yours
// are copied into the backups first (RT on the card puts one back).
bool LauncherUi::DrawOneGameImportQuestion(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("onegameimport", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, {});
  const float bw = 720 * u, bh = 290 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const Game& g = AllGames()[size_t(std::max(0, data_transfer_.one_game()))];
  const std::string title = std::string(german_ ? g.name_de : g.name_en) +
                            (german_ ? ": Spielst\xC3\xA4nde ersetzen?" : T(": replace the saves?"));
  Text(dl, bold_, 34 * u, {(width - TextWidth(bold_, 34 * u, title.c_str())) * 0.5f, a.y + 30 * u}, kGold, title.c_str());
  char text[400];
  std::snprintf(text, sizeof(text),
                german_ ? "Spielst\xC3\xA4nde in der Datei: %zu, deine hier: %zu. Deine werden zuerst gesichert (RT "
                          "auf der Karte holt einen zur\xC3\xBC" "ck), dann durch die aus der Datei ersetzt. Bevor "
                          "eine deiner "
                          "Figuren ersetzt wird, fragt Core of Light."
                        : T("Saves in the file: %zu, yours here: %zu. Yours are backed up first (RT on the card puts one "
                          "back), then replaced by the file's. You're asked before any of your figures is "
                          "replaced."),
                data_transfer_.one_game_saves(), data_transfer_.one_game_saves_here());
  dl->AddText(regular_, 20 * u, {a.x + 36 * u, a.y + 88 * u}, kWhite, text, nullptr, bw - 72 * u);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 76 * u}, q{x + 280 * u, b.y - 24 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (280 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool replace = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Ersetzen" : T("Replace"));
  const bool back = button(b.x - 330 * u, "B", Rgba(200, 60, 60), german_ ? "Abbrechen" : T("Cancel"));
  ImGui::End();
  if (replace || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    ask_one_game_import_ = false;
    // Not while that game runs: it would write its saves over the file's, or read half-replaced ones.
    if ((!running_key_.empty() && running_game_ == size_t(data_transfer_.one_game())) ||
        GameRuns(found_[size_t(data_transfer_.one_game())])) {
      ShowToast(german_ ? "Schlie\xC3\x9F" "e zuerst " + std::string(g.name_de) + "." : texts::Fill(T("Close %s first."), {g.name_en}), 8.0);
    } else {
      StartDataImport(false);
    }
  } else if (back || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_one_game_import_ = false;
  }
  return true;
}

// "Check game files" (game_files.h, #41): names and sizes at once, or what isn't there and the offer to set the disc up
// again; then the contents, which takes as long as reading the game once (TakeContents). Chosen again: stopped.
void LauncherUi::CheckFiles() {
  if (contents_.running()) {
    const bool same = contents_game_ == settings_game_;
    if (same) contents_.Cancel();
    settings_.ShowMessage(same ? (german_ ? "Pr\xC3\xBC" "fung angehalten" : T("Check stopped"))
                               : (german_ ? "Es wird gerade noch ein anderes Spiel gepr\xC3\xBC" "ft" : T("Another game is still being checked")));
    return;
  }
  const Found& f = found_[settings_game_];
  if (import_.running() || language_import_.running() || wiiu_figures_.running() || title_update_.running() ||
      BeingUpdated(settings_game_) || GameRuns(f)) {
    settings_.ShowMessage(german_ ? "Das geht gerade nicht: Das Spiel l\xC3\xA4uft oder es wird etwas eingerichtet"
                                  : T("Not now: the game is running or something is being set up"));
    return;
  }
  const Game& game = AllGames()[settings_game_];
  const DiscList& list = DiscListFor(game.key);
  const GameFilesCheck check = CheckGameFiles(f.rom, game.xex_sha256, list);
  if (check.ok()) {
    contents_game_ = settings_game_;
    contents_.Start(ContentsJobFor(f.rom, check, list));
    return;
  }
  std::vector<std::string> bad = check.missing;
  bad.insert(bad.end(), check.changed.begin(), check.changed.end());
  std::string names;
  for (size_t i = 0; i < bad.size() && i < 4; ++i) names += (i ? ", " : "") + bad[i];
  if (bad.size() > 4) names += ", ...";
  // "2 Dateien fehlen, 1 Datei ist nicht vollständig: ...", only the parts that apply.
  auto count = [&](size_t n, const char* one_de, const char* many_de, const char* one_en, const char* many_en) {
    char text[96];
    std::snprintf(text, sizeof(text), n == 1 ? (german_ ? one_de : T(one_en, one_de)) : (german_ ? many_de : T(many_en, many_de)), n);
    return std::string(text);
  };
  std::string what;
  if (!check.missing.empty()) {
    what = count(check.missing.size(), "%zu Datei fehlt", "%zu Dateien fehlen", "%zu file is missing", "%zu files are missing");
  }
  if (!check.changed.empty()) {
    what += (what.empty() ? "" : ", ") +
            count(check.changed.size(), "%zu Datei ist nicht vollst\xC3\xA4ndig", "%zu Dateien sind nicht vollst\xC3\xA4ndig",
                  "%zu file isn't complete", "%zu files aren't complete");
  }
  ask_reimport_ = what + texts::Colon() + names +
                  (german_ ? ". Die Disc noch einmal einlesen? Spielst\xC3\xA4nde und Einstellungen bleiben."
                           : T(". Add the disc again? Saves and settings stay."));
  reimport_title_ = german_ ? "Disc-Dateien fehlen" : T("Game files are missing");
}

// The contents check's end: a note, or the question as soon as the player is where it fits (`can_ask`).
void LauncherUi::TakeContents(bool can_ask) {
  // What it reads is about to change.
  if (contents_.running() && (import_.running() || language_import_.running() || wiiu_figures_.running() ||
                              title_update_.running() || BeingUpdated(contents_game_))) {
    contents_.Cancel();
  }
  if (ContentsResult result; contents_.TakeResult(result) && contents_game_ < found_.size()) {
    NoteContents(found_[contents_game_].rom, result, "check game files");
    const Game& game = AllGames()[contents_game_];
    const std::string text = std::string(german_ ? game.name_de : game.name_en) + ": " + ContentsText(result, german_);
    if (result.stopped) {
      // Said when it was stopped, or something else is on the screen by now.
    } else if (result.damaged.empty()) {
      ShowToast(text, 14.0);
    } else {
      contents_found_ = text + (german_ ? " Spielst\xC3\xA4nde und Einstellungen bleiben." : T(" Saves and settings stay."));
      reimport_title_ = result.since_setup ? (german_ ? "Spieldateien ver\xC3\xA4ndert" : T("Game files have changed"))
                                           : (german_ ? "Disc-Kopie besch\xC3\xA4" "digt" : T("Damaged disc copy"));
    }
  }
  if (can_ask && ask_reimport_.empty() && !contents_found_.empty()) ask_reimport_ = std::exchange(contents_found_, {});
}

bool LauncherUi::DrawReimportQuestion(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("reimportquestion", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, {});
  const std::string& text = ask_reimport_;
  const float bw = 720 * u;
  // As high as the text needs: the names of damaged files can be long.
  const float bh = std::max(290 * u, 196 * u + regular_->CalcTextSizeA(20 * u, FLT_MAX, bw - 72 * u, text.c_str()).y);
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = reimport_title_.c_str();
  Text(dl, bold_, 34 * u, {(width - TextWidth(bold_, 34 * u, title)) * 0.5f, a.y + 30 * u}, kGold, title);
  dl->AddText(regular_, 20 * u, {a.x + 36 * u, a.y + 88 * u}, kWhite, text.c_str(), nullptr, bw - 72 * u);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 76 * u}, q{x + 280 * u, b.y - 24 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (280 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool again = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Disc einlesen" : T("Add the disc"));
  const bool later = button(b.x - 330 * u, "B", Rgba(200, 60, 60), german_ ? "Sp\xC3\xA4ter" : T("Later"));
  ImGui::End();
  if (again || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    // The disc browser (and its search) as from the start screen; the import sees the game's
    // default.xex missing or wrong and writes the disc again.
    ask_reimport_.clear();
    repair_disc_ = true;
    browse_for_language_ = false;
    browser_.SetForLanguage(false);
    browser_.Open();
  } else if (later || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_reimport_.clear();
  }
  return true;
}

bool LauncherUi::UpdateAvailable(size_t index) const {
  if (index >= installed_versions_.size() || index >= setups_.size() || setups_[index].empty()) return false;
  // A game copied into the games folder has no known version (no uninstall entry): the newest
  // setup is offered once, and its entry knows the version afterwards. A developer's build (no
  // version either, not copied) is left alone.
  if (installed_versions_[index].empty()) return index < found_.size() && found_[index].copied;
  return VersionLess(installed_versions_[index], SetupVersion(AllGames()[index], setups_[index]));
}

// "Update for <game>?": A runs the newer setup over the installed game (silently, as an install;
// saves, figures, the disc and the settings file stay), B plays the installed one for now.
bool LauncherUi::DrawUpdateConfirm(float width, float height) {
  const size_t index = size_t(ask_update_);
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("update", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, index < background_art_.size() ? background_art_[index] : std::filesystem::path());
  const float bw = 640 * u, bh = 260 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const Game& game = AllGames()[index];
  const std::string title = (german_ ? "Update f\xC3\xBCr " : T("Update for ")) + std::string(german_ ? game.name_de : game.name_en);
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title.c_str())) * 0.5f, a.y + 30 * u}, kGold, title.c_str());
  const std::string installed = !installed_versions_[index].empty() ? installed_versions_[index]
                                                                    : (german_ ? "unbekannt (kopiert)" : T("unknown (copied)"));
  const std::string versions = (german_ ? "Installiert: " : T("Installed: ")) + installed +
                               (german_ ? "   \xC2\xB7   Neu: " : T("   \xC2\xB7   New: ")) +
                               SetupVersion(game, setups_[index]);
  Text(dl, regular_, 21 * u, {(width - TextWidth(regular_, 21 * u, versions.c_str())) * 0.5f, a.y + 84 * u}, kWhite,
       versions.c_str());
  const char* keeps = german_ ? "Spielst\xC3\xA4nde, Figuren, Disc und Einstellungen bleiben."
                              : T("Saves, figures, the disc and the settings stay.");
  Text(dl, regular_, 18 * u, {(width - TextWidth(regular_, 18 * u, keeps)) * 0.5f, a.y + 118 * u}, kDim, keeps);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, a.y + 170 * u}, q{x + 260 * u, a.y + 222 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (260 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 50 * u, "A", Rgba(70, 170, 70), german_ ? "Aktualisieren" : T("Update"));
  const bool no = button(b.x - 310 * u, "B", Rgba(200, 60, 60), german_ ? "Erst spielen" : T("Play first"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    ask_update_ = -1;
    // Back to picking the game to host, the update runs.
    coop_host_pick_ = std::exchange(ask_update_to_host_, false);
    if (!BeginInstall(index, true)) {
      error_ = german_ ? "Der Installer lie\xC3\x9F sich nicht starten" : T("Could not start the installer");
      ShowNotice(NoticeKind::kBad, 6.0);
    }
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_update_ = -1;
    if (index < update_put_off_.size()) update_put_off_[index] = true;
    if (std::exchange(ask_update_to_host_, false)) {
      HostGame(index);
    } else {
      Start(index);
    }
  }
  return true;
}

// --- Updates from GitHub Releases (updates.h) ------------------------------------------------

namespace {

// A release asset's file name as a path (the names are ASCII).
std::filesystem::path AssetPath(const std::string& name) { return std::filesystem::path(std::u8string(name.begin(), name.end())); }

// The release assets' platform in the update messages (PR #134): "Windows", or "Linux amd64" / "Linux arm64".
#ifdef _WIN32
#define COL_ASSET_PLATFORM "Windows"
#else
#define COL_ASSET_PLATFORM "Linux " COREOFLIGHT_LINUX_ARCH
#endif

// Versioned local filename for downloaded release archives when the upstream asset omits version.
std::filesystem::path LocalAssetPath(const Release& r) {
#ifndef _WIN32
  constexpr std::string_view kTarExt = "-linux-" COREOFLIGHT_LINUX_ARCH ".tar.gz";
  if (!r.version.empty() && r.asset == r.repo + std::string(kTarExt)) {
    const std::string name =
        (r.repo == "SkylandersCoreOfLight" ? std::string("CoreOfLight-") : r.repo + "-") + r.version + std::string(kTarExt);
    return AssetPath(name);
  }
#endif
  return AssetPath(WithoutTest(r.asset));
}

}  // namespace

struct LauncherUi::UpdateWork {
  std::mutex mutex;
  std::atomic<bool> checking{false};
  bool fresh = false;              // a check ended (under `mutex`)
  bool answered = false;           // GitHub answered at least once (under `mutex`)
  std::vector<Release> releases;   // what it found (under `mutex`)
  std::atomic<int> download{0};    // 0 none, 1 running, 2 done, 3 failed
  std::atomic<float> progress{0.0f};
  std::atomic<bool> cancel{false};
  // What the download is for (UI thread only).
  size_t game = 0;
  bool update = false, hub = false;
  std::filesystem::path file;
};

void LauncherUi::RequestUpdateCheck(const std::string& why) {
  if (Offline() || work_->checking.load() || ImGui::GetTime() - last_requested_check_ < 600.0) return;
  last_requested_check_ = ImGui::GetTime();
  StartUpdateCheck(false, why);
}

bool LauncherUi::LookForSetups() {
  if (!Offline() && releases_.empty() && !work_->checking.load() && ImGui::GetTime() - last_setups_check_ >= 20.0) {
    last_setups_check_ = ImGui::GetTime();
    StartUpdateCheck(false, "no game's download is known");
  }
  return work_->checking.load();
}

bool LauncherUi::NoGameInstalled() const {
  return std::none_of(found_.begin(), found_.end(), [](const Found& f) { return !f.exe.empty(); });
}

void LauncherUi::ChooseDisc() {
  // The disc goes into its game's folder: without one the setup, which installs the game first.
  if (NoGameInstalled()) {
    setup_.OpenDiscs();
  } else {
    browser_.Open();  // ISO files and unpacked discs alike, with the pad (file_browser.h)
  }
}

void LauncherUi::StartUpdateCheck(bool manual, const std::string& why) {
  if (Offline()) {
    if (manual) ShowToast(german_ ? "Offline gestartet (--offline): keine Updates" : T("Started offline (--offline): no updates"));
    return;
  }
  if (manual) manual_check_ = true;
  if (work_->checking.exchange(true)) return;
  HubLog("updates: checking, " + (manual ? std::string("asked for") : why.empty() ? std::string("by itself") : why));
  // The repository, its asset's name before "-<version>" and the asset's extension: the launcher's
  // setup, or its ZIP for the portable one (portable.h), and each game's setup.
  struct Wanted {
    std::string repo, prefix, extension, installed;
  };
#ifdef _WIN32
  std::vector<Wanted> repos = {portable_ ? Wanted{"SkylandersCoreOfLight", kPortablePrefix, kPortableExtension}
                                         : Wanted{"SkylandersCoreOfLight", "CoreOfLightSetup", ".exe"}};
  for (const Game& game : AllGames()) repos.push_back({game.repo, std::string(game.repo) + "Setup", ".exe"});
#else
  std::vector<Wanted> repos = {{"SkylandersCoreOfLight", kPortablePrefix, kPortableExtension}};
  for (const Game& game : AllGames()) {
    repos.push_back({game.repo, std::string(game.repo), std::string("-linux-") + COREOFLIGHT_LINUX_ARCH + ".tar.gz"});
  }
#endif
  repos[0].installed = COREOFLIGHT_VERSION;
  for (size_t i = 0; i < AllGames().size() && i < installed_versions_.size(); ++i) repos[i + 1].installed = installed_versions_[i];
  std::thread([work = work_, repos, tests = hub_.test_versions] {
    std::vector<Release> found;
    bool answered = false;
    for (const Wanted& w : repos) {
      bool this_one = false;
      if (auto release = FetchLatestRelease(w.repo, w.prefix, w.extension, "v", &this_one, w.installed, tests)) found.push_back(*release);
      answered = answered || this_one;
    }
    // Nothing at all: no network (or GitHub down); the releases known before stay.
    if (!found.empty()) SaveKnownReleases(found);
    {
      std::lock_guard lock(work->mutex);
      work->releases = std::move(found);
      work->answered = answered;
      work->fresh = true;
    }
    work->checking = false;
  }).detach();
}

void LauncherUi::UpdateReleases() {
  std::vector<Release> found;
  bool answered = false;
  {
    std::lock_guard lock(work_->mutex);
    if (!work_->fresh) return;
    work_->fresh = false;
    found = std::move(work_->releases);
    answered = work_->answered;
  }
  const bool manual = std::exchange(manual_check_, false);
  if (found.empty()) {
    if (!answered) {
      HubWarn("updates: no answer from GitHub (no network, or it is down or busy)");
      if (manual) {
        ShowToast(german_ ? "Keine Verbindung zu GitHub: Updates lassen sich gerade nicht pr\xC3\xBC" "fen"
                          : T("No connection to GitHub: updates can't be checked right now"),
                  8.0);
      }
    } else {
      // GitHub answered, but no release has an asset for this machine's architecture (yet).
      HubLog("updates: GitHub has no " COL_ASSET_PLATFORM " release asset");
      if (manual) {
        ShowToast(german_ ? "F\xC3\xBCr " COL_ASSET_PLATFORM " gibt es noch keine Ver\xC3\xB6" "ffentlichung"
                          : texts::Fill(T("There is no %s release yet"), {COL_ASSET_PLATFORM}),
                  8.0);
      }
    }
    return;
  }
  {
    // What is out, and what of it is newer than what is installed.
    std::string latest, newer;
    for (const Release& r : found) latest += (latest.empty() ? "" : ", ") + r.repo + " " + r.version;
    releases_ = std::move(found);
    if (!install_process_ && !Downloading()) Refresh();
    for (size_t i = 0; i < found_.size(); ++i) {
      if (found_[i].exe.empty() || !UpdateAvailable(i)) continue;
      const std::string have = i < installed_versions_.size() ? installed_versions_[i] : std::string();
      for (const Release& r : releases_) {
        if (r.repo == AllGames()[i].repo) {
          newer += (newer.empty() ? "" : ", ") + std::string(AllGames()[i].name_en) + " " +
                   (have.empty() ? "?" : have) + " -> " + r.version;
        }
      }
    }
    HubLog("updates: latest " + latest);
    HubLog("updates: " + (newer.empty() ? std::string("every installed game is up to date") : "newer: " + newer) +
           (hub_update_ ? ", Core of Light " + hub_update_->version : std::string()));
  }
  // For a co-op session: only the launcher's own update is said (it brings the add-on), no game is updated under it.
  if (std::exchange(coop_check_, false) && !manual) {
    SayCoopUpdate();
    return;
  }
  if (!manual) AutoUpdateGames();
  if (manual) {
    // A newer launcher: its own question comes up (DrawHubUpdate); the games' updates: asked here.
    hub_update_put_off_ = false;
    bool games = false;
    for (size_t i = 0; i < found_.size(); ++i) {
      games = games || (!found_[i].exe.empty() && UpdateAvailable(i) && !BeingUpdated(i));
    }
    if (hub_update_) {
      ShowToast((german_ ? "Neue Version von Core of Light: " : T("New Core of Light version: ")) + hub_update_->version);
    } else if (games) {
      ask_updates_found_ = true;
    } else {
      ShowToast(german_ ? "Kein neues Update: Alles ist auf dem neuesten Stand (Core of Light " COREOFLIGHT_VERSION ")"
                        : T("No new update: everything is up to date (Core of Light ") + std::string(COREOFLIGHT_VERSION ")"));
    }
  }
}

void LauncherUi::ShowNotice(NoticeKind kind, double seconds) {
  error_kind_ = kind;
  error_until_ = ImGui::GetTime() + seconds;
}

void LauncherUi::ShowToast(const std::string& text, double seconds) {
  toast_ = text;
  toast_until_ = ImGui::GetTime() + seconds;
}

// The note at the bottom right, over every screen: the manual check while it runs, what it found
// (ShowToast), and "Alle aktualisieren" with its progress where the start screen's button isn't.
void LauncherUi::DrawToast(float width, float height, bool start_screen) {
  const float u = UiScale(width, height);
  std::string text;
  float progress = -1.0f;  // a bar under the text when 0..1
  bool spinning = false;
  if (manual_check_ && work_->checking.load()) {
    text = german_ ? "Suche nach Updates ..." : T("Looking for updates ...");
    spinning = true;
  } else if (update_total_ && !start_screen) {
    const size_t done = update_total_ - update_queue_.size();
    const size_t game = install_process_ ? install_game_ : work_->game;
    char line[200];
    std::snprintf(line, sizeof(line), german_ ? "Aktualisiere %zu von %zu: %s" : T("Updating %zu of %zu: %s"), done,
                  update_total_, game < AllGames().size() ? (german_ ? AllGames()[game].name_de : AllGames()[game].name_en) : "");
    text = line;
    spinning = true;
    if (Downloading()) progress = DownloadProgress();
  } else if (figure_import_.running()) {
    text = german_ ? "Imaginators pr\xC3\xBC" "ft die Figuren ..." : T("Imaginators is checking the figures ...");
    spinning = true;
  } else if (wiiu_figures_.running()) {
    const std::string step = wiiu_figures_.step();
    text = (german_ ? "Wii-U-Figuren: " : T("Wii U figures: ")) + (step.empty() ? std::string("...") : step);
    spinning = true;
    progress = wiiu_figures_.progress();
  } else if (title_update_.running()) {
    text = std::string(update_for_ == 1 ? "SuperChargers: " : "Imaginators: ") + title_update_.step();
    spinning = true;
    progress = title_update_.progress();
  } else if (language_import_.running()) {
    const std::string step = language_import_.step();
    text = (german_ ? "Imaginators-Sprache: " : T("Imaginators language: ")) + (step.empty() ? std::string("...") : step);
    spinning = true;
    progress = language_import_.progress();
  } else if (contents_.running() && contents_game_ < AllGames().size()) {
    const Game& game = AllGames()[contents_game_];
    text = german_ ? std::string(game.name_de) + ": Die Dateien werden gepr\xC3\xBC" "ft ... (noch einmal \xE2\x80\x9EPr\xC3\xBC" "fen\xE2\x80\x9C h\xC3\xA4lt an)"
                   : texts::Fill(T("%s: checking the files ... (\"Check\" again stops)"), {game.name_en});
    spinning = true;
    progress = contents_.progress();
  } else if (!toast_.empty() && ImGui::GetTime() < toast_until_) {
    text = toast_;
  }
  if (text.empty()) return;
  // The start screen has its messages at the top left, beside the title; on the other screens the title is there and
  // the message at the top right.
  const NoticeKind kind = spinning ? NoticeKind::kBusy : NoticeKind::kInfo;
  if (start_screen) {
    notice_y_ = DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {36 * u, notice_y_}, false, notice_most_, u, kind, text, progress);
  } else {
    DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {width - 40 * u, 18 * u}, true, std::min(560 * u, width - 80 * u), u, kind,
               text, progress);
  }
}

// "Updates gefunden" after a manual check: each game with its versions; A downloads and installs
// them one after the other ("Alle aktualisieren"), B leaves them on the cards.
bool LauncherUi::DrawUpdatesFound(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("updatesfound", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, std::filesystem::path());
  std::vector<std::string> lines;
  for (size_t i = 0; i < found_.size(); ++i) {
    if (found_[i].exe.empty() || !UpdateAvailable(i) || BeingUpdated(i)) continue;
    const Game& game = AllGames()[i];
    const std::string from = !installed_versions_[i].empty() ? installed_versions_[i] : (german_ ? "kopiert" : T("copied"));
    lines.push_back(std::string(german_ ? game.name_de : game.name_en) + ":  " + from + "  \xC2\xBB  " +
                    SetupVersion(game, setups_[i]));  // the fonts have Latin-1 only (no arrow)
  }
  const float bw = 680 * u, bh = (200 + 30 * float(lines.size())) * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Updates gefunden" : T("Updates found");
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title)) * 0.5f, a.y + 28 * u}, kGold, title);
  float y = a.y + 80 * u;
  for (const std::string& line : lines) {
    Text(dl, regular_, 21 * u, {a.x + 60 * u, y}, kWhite, line.c_str());
    y += 30 * u;
  }
  const char* keeps = german_ ? "Spielst\xC3\xA4nde, Figuren, Discs und Einstellungen bleiben."
                              : T("Saves, figures, the discs and the settings stay.");
  Text(dl, regular_, 18 * u, {(width - TextWidth(regular_, 18 * u, keeps)) * 0.5f, y + 8 * u}, kDim, keeps);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 74 * u}, q{x + 260 * u, b.y - 22 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (260 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 60 * u, "A", Rgba(70, 170, 70), german_ ? "Herunterladen" : T("Download"));
  const bool no = button(b.x - 320 * u, "B", Rgba(200, 60, 60), german_ ? "Sp\xC3\xA4ter" : T("Later"));
  ImGui::End();
  if (lines.empty()) {
    ask_updates_found_ = false;
  } else if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    ask_updates_found_ = false;
    StartUpdateAll();
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ask_updates_found_ = false;
  }
  return true;
}

void LauncherUi::ApplyReleases() {
  setup_urls_.assign(AllGames().size(), std::string());
  setup_sha256_.assign(AllGames().size(), std::string());
  for (size_t i = 0; i < AllGames().size() && i < setups_.size(); ++i) {
    const Game& game = AllGames()[i];
    for (const Release& r : releases_) {
      // A release cached on another platform or architecture (a Windows setup, or an amd64 tarball
      // on arm64) never goes onto this machine.
      if (!AssetFitsThisPlatform(r.asset)) continue;
      if (r.repo != game.repo) continue;
      if (IsTestAsset(r.asset) && !hub_.test_versions) continue;  // found while the switch was on
      // From an earlier check, when a beta was installed here: a stable version is offered stable ones only.
      if (!BetterRelease(r.version, "", i < installed_versions_.size() ? installed_versions_[i] : std::string())) continue;
      // The release's setup when it's newer than the one here, or there is none here.
      if (setups_[i].empty() || VersionLess(SetupVersion(game, setups_[i]), r.version)) {
        setups_[i] = DownloadsDir() / LocalAssetPath(r);
        setup_urls_[i] = r.url;
        setup_sha256_[i] = r.sha256;
      }
    }
  }
  hub_update_.reset();
  // Only an installed/portable launcher updates itself (a developer's build is left alone).
  std::error_code ec;
#ifdef _WIN32
  if (!portable_ && !std::filesystem::exists(launcher_dir_ / "unins000.exe", ec)) return;
  const std::string extension = portable_ ? kPortableExtension : ".exe";
#else
  if (std::filesystem::exists(launcher_dir_ / "CMakeCache.txt", ec)) return;
  const std::string extension = kPortableExtension;
#endif
  for (const Release& r : releases_) {
    if (!BetterRelease(r.version, "", COREOFLIGHT_VERSION)) continue;
    if (IsTestAsset(r.asset) && !hub_.test_versions) continue;
    if (r.repo == "SkylandersCoreOfLight" && r.asset.ends_with(extension) && VersionLess(COREOFLIGHT_VERSION, r.version)) {
      hub_update_ = r;
    }
  }
}

bool LauncherUi::Downloading() const { return work_ && work_->download.load() == 1; }

// The setup screen is drawn before UpdateDownload in a frame. A download that has just ended (2 or
// 3) is not Downloading() any more, but its install has not started either: without this the setup
// took the game for failed ("Installation stopped") and its next game's download replaced the one
// that had just ended (seen on a Steam Deck, where every setup is downloaded first).
bool LauncherUi::InstallPending() const {
  if (install_process_ || Downloading()) return true;
  return work_ && !work_->hub && work_->download.load() != 0;
}

bool LauncherUi::DownloadingFor(size_t game) const { return Downloading() && !work_->hub && work_->game == game; }

float LauncherUi::DownloadProgress() const { return work_ ? work_->progress.load() : 0.0f; }

bool LauncherUi::UpdateQueued(size_t index) const {
  return std::find(update_queue_.begin(), update_queue_.end(), index) != update_queue_.end();
}

bool LauncherUi::BeingUpdated(size_t index) const {
  const bool installed = index < found_.size() && !found_[index].exe.empty();
  return installed && (UpdateQueued(index) || DownloadingFor(index) || (install_process_ && install_game_ == index));
}

// "Spiele automatisch aktualisieren" (#27): the games' updates go into the "Alle aktualisieren"
// queue without asking, with a note saying so. Not offline, not before the first-run setup.
void LauncherUi::AutoUpdateGames() {
  if (!hub_.auto_update_games || Offline() || setup_.is_open() || update_total_) return;
  std::string names;
  for (size_t i = 0; i < found_.size(); ++i) {
    if (found_[i].exe.empty() || !UpdateAvailable(i) || BeingUpdated(i)) continue;
    names += (names.empty() ? "" : ", ") + std::string(german_ ? AllGames()[i].name_de : AllGames()[i].name_en);
  }
  if (names.empty()) return;
  StartUpdateAll();
  ShowToast((german_ ? "Spiele werden aktualisiert: " : T("Updating games: ")) + names, 8.0);
}

// "Alle aktualisieren": every installed game with an update, in the cards' order.
void LauncherUi::StartUpdateAll() {
  if (update_total_) return;  // running already
  update_queue_.clear();
  update_failed_.clear();
  for (size_t i = 0; i < found_.size(); ++i) {
    if (!found_[i].exe.empty() && UpdateAvailable(i) && !BeingUpdated(i)) update_queue_.push_back(i);
  }
  update_total_ = update_queue_.size();
}

// One game at a time: the next one once no download and no setup is running; at the end what
// came of it, and a newer launcher offered again (it restarts, so it comes last).
void LauncherUi::UpdateQueue() {
  if (!update_total_ || install_process_ || work_->download.load() != 0) return;
  while (!update_queue_.empty()) {
    const size_t game = update_queue_.front();
    if (!running_key_.empty() && running_game_ == game) return;  // after it has ended
    update_queue_.erase(update_queue_.begin());
    if (!UpdateAvailable(game)) continue;  // updated meanwhile
    if (BeginInstall(game, true)) return;
    update_failed_.push_back(german_ ? AllGames()[game].name_de : AllGames()[game].name_en);
  }
  std::string text;
  if (update_failed_.empty()) {
    text = german_ ? "Alle Spiele sind auf dem neuesten Stand" : T("All games are up to date");
  } else {
    text = german_ ? "Nicht aktualisiert: " : T("Not updated: ");
    for (size_t i = 0; i < update_failed_.size(); ++i) text += (i ? ", " : "") + update_failed_[i];
  }
  error_ = text;
  ShowNotice(update_failed_.empty() ? NoticeKind::kGood : NoticeKind::kBad, 8.0);
  update_total_ = 0;
  update_failed_.clear();
  if (hub_update_) hub_update_put_off_ = false;
}

// The button on the start screen while there are updates (click, LT or U), and while they run
// which game is on and how far.
// "Play together" at the top, left of the controllers (the owner, 2026-12-13: a button on the start screen): two
// small portals with the link between them, then the name; framed in gold when chosen with the pad. True when clicked.
std::vector<LauncherUi::Place> LauncherUi::Places() const {
  std::vector<Place> places{Place::kFigures, Place::kModes};
#ifdef _WIN32
  if (coop_available_) places.push_back(Place::kTogether);
#else
  places.push_back(Place::kTogether);  // not there yet on Linux: OpenCoop says so (#326: a hidden button looks like a fault)
#endif
  for (const Place place : {Place::kAchievements, Place::kSaves, Place::k3ds, Place::kSettings}) places.push_back(place);
  return places;
}

void LauncherUi::OpenPlace(Place place) {
  switch (place) {
    case Place::kFigures:
      figures_screen_.Configure(hub_.figures_only_mine, hub_.figures_marks, hub_.figures_progress, hub_.figures_edit);
      figures_screen_.Open(FiguresDir(), &found_);
      break;
    case Place::kModes:
      modes_screen_.Open(found_, !running_key_.empty() || !RunningGame().empty());  // also one started without Core of Light
      break;
    case Place::kTogether:
      OpenCoop();
      break;
    case Place::kAchievements:
      achievements_screen_.Open(selected_, &found_);
      break;
    case Place::kSaves:
      if (selected_ < found_.size() && !found_[selected_].exe.empty()) {
        saves_screen_.Open(selected_, found_[selected_].exe, GameBackground(selected_));
      } else {
        ShowToast(german_ ? "Dieses Spiel ist noch nicht eingerichtet." : T("This game isn't set up yet."), 5.0);
      }
      break;
    case Place::k3ds:
      ds3_screen_.Open();
      break;
    case Place::kSettings:
      OpenHubSettings(0);
      break;
  }
}

namespace {

// A place's symbol, drawn from lines in a circle of radius `r`.
void DrawPlaceSign(ImDrawList* dl, int place, ImVec2 c, float r, ImU32 col) {
  const float line = r * 0.13f;
  const auto at = [&](float x, float y) { return ImVec2{c.x + x * r, c.y + y * r}; };
  switch (place) {
    case 0:  // a figure on its base
      dl->AddCircle(at(0, -0.62f), r * 0.24f, col, 24, line);
      dl->PathArcTo(at(0, 0.28f), r * 0.42f, IM_PI, 2 * IM_PI, 20);
      dl->PathStroke(col, 0, line);
      dl->AddEllipse(at(0, 0.42f), {r * 0.78f, r * 0.27f}, col, 0, 36, line);
      dl->PathEllipticalArcTo(at(0, 0.64f), {r * 0.78f, r * 0.27f}, 0, 0, IM_PI, 24);
      dl->PathStroke(col, 0, line);
      break;
    case 1: {  // a gem
      const ImVec2 gem[] = {at(0, -0.85f), at(0.58f, -0.3f), at(0.58f, 0.3f), at(0, 0.85f), at(-0.58f, 0.3f), at(-0.58f, -0.3f)};
      dl->AddConvexPolyFilled(gem, 6, IM_COL32(168, 74, 228, 255));
      dl->AddTriangleFilled(gem[0], gem[5], c, IM_COL32(206, 128, 250, 255));
      dl->AddTriangleFilled(gem[0], c, gem[1], IM_COL32(186, 98, 240, 255));
      dl->AddPolyline(gem, 6, col, ImDrawFlags_Closed, line);
      break;
    }
    case 2:  // two players
      dl->AddCircle(at(-0.32f, -0.36f), r * 0.29f, col, 24, line);
      dl->PathArcTo(at(-0.32f, 0.62f), r * 0.5f, IM_PI, 2 * IM_PI, 20);
      dl->PathStroke(col, 0, line);
      dl->AddCircle(at(0.42f, -0.44f), r * 0.24f, col, 24, line);
      dl->PathArcTo(at(0.42f, 0.46f), r * 0.44f, -0.42f * IM_PI, 0, 14);
      dl->PathStroke(col, 0, line);
      break;
    case 3: {  // a cup
      const ImVec2 cup[] = {at(-0.4f, -0.72f), at(0.4f, -0.72f), at(0.36f, -0.12f), at(0.14f, 0.16f), at(-0.14f, 0.16f), at(-0.36f, -0.12f)};
      dl->AddPolyline(cup, 6, col, ImDrawFlags_Closed, line);
      dl->PathArcTo(at(-0.42f, -0.4f), r * 0.24f, 0.45f * IM_PI, 1.5f * IM_PI, 14);
      dl->PathStroke(col, 0, line);
      dl->PathArcTo(at(0.42f, -0.4f), r * 0.24f, -0.5f * IM_PI, 0.55f * IM_PI, 14);
      dl->PathStroke(col, 0, line);
      dl->AddLine(at(0, 0.16f), at(0, 0.6f), col, line);
      dl->AddLine(at(-0.36f, 0.68f), at(0.36f, 0.68f), col, line);
      break;
    }
    case 4: {  // a disk
      const ImVec2 disk[] = {at(-0.62f, -0.62f), at(0.4f, -0.62f), at(0.62f, -0.4f), at(0.62f, 0.62f), at(-0.62f, 0.62f)};
      dl->AddPolyline(disk, 5, col, ImDrawFlags_Closed, line);
      dl->AddRect(at(-0.32f, -0.62f), at(0.26f, -0.22f), col, 0, 0, line);
      dl->AddRect(at(-0.36f, 0.14f), at(0.36f, 0.62f), col, 0, 0, line);
      break;
    }
    case 5:  // two screens, one under the other
      dl->AddRect(at(-0.62f, -0.72f), at(0.62f, 0.0f), col, r * 0.1f, 0, line);
      dl->AddRect(at(-0.62f, 0.06f), at(0.62f, 0.74f), col, r * 0.1f, 0, line);
      dl->AddRect(at(-0.26f, 0.2f), at(0.26f, 0.6f), col, 0, 0, line * 0.8f);
      break;
    default:  // a cogwheel
      dl->AddCircle(c, r * 0.5f, col, 32, line);
      dl->AddCircle(c, r * 0.2f, col, 20, line);
      for (int i = 0; i < 8; ++i) {
        const float a = float(i) * IM_PI / 4, x = std::cos(a), y = std::sin(a);
        dl->AddLine(at(x * 0.52f, y * 0.52f), at(x * 0.78f, y * 0.78f), col, line * 1.5f);
      }
      break;
  }
}

}  // namespace

// The Figures place: the stone portal with the Skylander played last (or the chosen game's own) coming out of it, cut to the
// circle. False without a picture.
bool LauncherUi::DrawFiguresPlace(ImDrawList* dl, ImVec2 c, float r) {
  if (last_played_checked_ < 0 || ImGui::GetTime() > last_played_checked_ + 10.0) {
    last_played_checked_ = ImGui::GetTime();
    last_played_ = LastPlayedPicture();
  }
  std::filesystem::path file = last_played_;
  if (file.empty() && size_t(selected_) < hero_pictures_.size()) file = hero_pictures_[size_t(selected_)];
  const ImTextureID face = file.empty() ? ImTextureID{} : LoadTexture(file);
  if (!face) return false;
  DrawSkylanderOnPortal(dl, face, c, r);
  return true;
}

int LauncherUi::DrawPlaces(float width, float top, float bottom, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const std::vector<Place> places = Places();
  // texts: 1 with 0
  static const char* const kNames[][2] = {
      {"Sammlung", "Collection"}, {"Spielmodus", "Game mode"}, {"Zusammen spielen", "Play together"}, {"Erfolge", "Achievements"},
      {"Spielst\xC3\xA4nde", "Saves"}, {"3DS-Spiele", "3DS games"},  {"Einstellungen", "Settings"}};
  const float step = std::min(166 * u, (width - 96 * u) / float(places.size()));
  const float r = std::min(33 * u, (bottom - top - 34 * u) * 0.5f);
  const float x0 = width * 0.5f - step * float(places.size() - 1) * 0.5f;
  int hit = -1;
  for (size_t i = 0; i < places.size(); ++i) {
    const ImVec2 c{x0 + step * float(i), top + r + 4 * u};
    const ImVec2 a{c.x - step * 0.48f, top}, b{c.x + step * 0.48f, bottom};
    const bool over = ImGui::IsMouseHoveringRect(a, b);
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
      place_ = int(i);
      top_focus_ = -1;
    }
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) hit = int(i);
    const bool on = place_ == int(i);
    if (on) {
      for (int k = 5; k > 0; --k) dl->AddCircleFilled(c, r + float(k) * 4 * u, Rgba(255, 210, 90, 16), 48);
    }
    const ImTextureID ring = LoadUiTexture(kUiStoneRing);
    if (!ring) dl->AddCircleFilled(c, r + 5 * u, Rgba(10, 24, 66, 200), 48);
    dl->AddCircleFilled(c, r, on ? Rgba(44, 92, 172) : Rgba(24, 44, 88), 48);
    if (!ring) dl->AddCircle(c, r, on ? kGold : Rgba(95, 146, 216), 48, (on ? 3.2f : 2.4f) * u);
    if (places[i] == Place::kFigures && DrawFiguresPlace(dl, c, r)) {
      // the Skylander played last on the portal
    } else if (const ImTextureID symbol = LoadUiTexture(kUiSymbolPlaces + int(places[i]))) {
      const float half = r * (places[i] == Place::kModes ? 0.86f : 0.60f) * (on ? 1.06f : 1.0f);  // the medallion fills more
      dl->AddImage(symbol, {c.x - half, c.y - half}, {c.x + half, c.y + half});
    } else {
      DrawPlaceSign(dl, int(places[i]), c, r * 0.66f, Rgba(233, 240, 255));
    }
    if (ring) {  // the cards' stone round it, gold on its inside when chosen (as the chosen card)
      const float o = r * 1.2f;
      dl->AddImage(ring, {c.x - o, c.y - o}, {c.x + o, c.y + o});
      if (on) dl->AddCircle(c, r * 0.97f, kGold, 64, 2.4f * u);
    }
    const char* name = german_ ? kNames[size_t(places[i])][0] : T(kNames[size_t(places[i])][1]);
    float size = 18 * u;
    if (const float w = TextWidth(bold_, size, name); w > step - 8 * u) size *= (step - 8 * u) / w;
    Text(dl, bold_, size, {c.x - TextWidth(bold_, size, name) * 0.5f, c.y + r + 9 * u}, on ? kGold : kWhite, name);
  }
  return hit;
}

void LauncherUi::SayCoopUpdate() {
  if (!hub_update_) return;
  hub_update_put_off_ = false;  // its question comes up once the co-op screen is closed
  ShowToast((german_ ? "Neue Version von Core of Light: " : T("New Core of Light version: ")) + hub_update_->version +
                (german_ ? ". Zum Zusammenspielen braucht ihr beide dieselbe."
                         : T(". To play together you both need the same one.")),
            12.0);
}

void LauncherUi::OpenCoop() {
  if (!coop_available_) {
#ifndef _WIN32
    ShowToast(german_ ? "Online zusammen spielen geht bisher nur unter Windows."
                      : T("Playing together online only works on Windows so far."),
              8.0);
#endif
    return;
  }
  // Both need the same version, and the check by itself is only every six hours: a host played on without the fix that was
  // out for two hours (2026-12-22).
  if (hub_update_) {
    SayCoopUpdate();  // known already, and maybe put off
  } else {
    coop_check_ = true;
    RequestUpdateCheck("Play together was opened");
    if (!work_->checking.load()) coop_check_ = false;
  }
  coop_screen_.OpenTogether(selected_ < found_.size() ? GameBackground(selected_) : std::filesystem::path());
}

void LauncherUi::HostGame(size_t game) {
  coop_host_pick_ = false;
  if (game >= found_.size() || found_[game].exe.empty()) {
    ShowToast(german_ ? "Dieses Spiel ist noch nicht eingerichtet (" + ButtonText("X", true, "D") + ": Disc einlesen)."
                      : T("This game isn't set up yet (") + ButtonText("X", false, "D") + T(": add the disc)."),
              5.0);
    return;
  }
  // What would stop the game's start comes now: asked once friends are in, it sent them all home (2026-12-21, a run
  // with an update waiting).
  if (!FilesFree(game)) return;
  if (UpdateAvailable(game) && !install_process_ && game < update_put_off_.size() && !update_put_off_[game]) {
    ask_update_ = int(game);
    ask_update_to_host_ = true;
    return;
  }
  if (!DiscReady(game)) return;
  // Friends who can play: one, but Spyro's Adventure with its Third and Fourth player settings on (the game's own
  // settings file, as read at the launcher's start or after its settings) takes two or three: players 3 and 4.
  int friends = 1;
  const auto& settings = found_[game].settings;
  auto on = [&](const char* key) {
    const auto it = settings.find(key);
    return it != settings.end() && it->second == "true";
  };
  if (on("extra_players")) friends = on("extra_players_four") ? 3 : 2;
  coop_screen_.Host(
      game, found_[game].exe, GameBackground(game),
      [this, game] {
        // One found while the lobby was open (the check runs in the background) can wait.
        if (game < update_put_off_.size()) update_put_off_[game] = true;
        coop_game_args_ = coop_screen_.OwnCopyArgs();
        coop_starting_ = true;
        Start(game);  // the launcher's usual start: it says why when it can't
        coop_starting_ = false;
        coop_game_args_.clear();
        if (!started_) coop_screen_.Message(error_);  // the start screen shows it, but the co-op one is in front
        return started_ != nullptr;
      },
      friends, found_[game].own_copies->load(), [this, game] { return GameRuns(found_[game]); });
}

void LauncherUi::DrawUpdateAll(float width, float u) {
  size_t count = 0;
  for (size_t i = 0; i < found_.size(); ++i) {
    if (!found_[i].exe.empty() && UpdateAvailable(i) && !BeingUpdated(i)) ++count;
  }
  if (!update_total_ && !count) return;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const float size = 22 * u, h = 46 * u;
  std::string label;
  if (update_total_) {
    const size_t done = update_total_ - update_queue_.size();
    const size_t game = install_process_ ? install_game_ : work_->game;
    char line[200];
    std::snprintf(line, sizeof(line), german_ ? "Aktualisiere %zu von %zu: %s" : T("Updating %zu of %zu: %s"), done,
                  update_total_, game < AllGames().size() ? (german_ ? AllGames()[game].name_de : AllGames()[game].name_en) : "");
    label = line;
    if (Downloading()) label += "  " + std::to_string(int(DownloadProgress() * 100.0f)) + " %";
  } else {
    label = (german_ ? "Alle aktualisieren (" : T("Update all (")) + std::to_string(count) + ")";
  }
  const float glyph = update_total_ ? 30 * u : HintGlyphWidth(bold_, size, "LT", "U") + size * 0.4f;
  const float w = 36 * u + glyph + TextWidth(bold_, size, label.c_str());
  // At the top left, left of the title plate; below the plate where that is too narrow.
  const float plate_left = TitlePlateCenter(bold_, width, badge_left_, u) - TitlePlateHalf(bold_, u);
  ImVec2 a{40 * u, 47 * u};
  if (a.x + w > plate_left - 12 * u) a = {40 * u, 176 * u};
  const ImVec2 b{a.x + w, a.y + h};
  notice_y_ = std::max(notice_y_, b.y + 8 * u);  // messages below it
  const bool over = !update_total_ && io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y &&
                    io.MousePos.y < b.y;
  DrawBottomBar(dl, a, b, u * 0.6f);
  if (over) dl->AddRectFilled({a.x + 14 * u, a.y + 9 * u}, {b.x - 14 * u, b.y - 11 * u}, Rgba(60, 130, 230, 90), 4 * u);
  float x = a.x + 18 * u;
  if (update_total_) {
    // A turning arc while it works.
    const ImVec2 c{x + 8 * u, a.y + h * 0.5f};
    const float a0 = float(ImGui::GetTime()) * 5.0f;
    dl->PathArcTo(c, 8 * u, a0, a0 + 4.2f, 24);
    dl->PathStroke(kGold, 0, 2.5f * u);
    x += glyph;
  } else {
    x += HintGlyph(dl, bold_, size, {x, a.y + 11 * u}, "LT", Rgba(80, 90, 140), "U") + size * 0.4f;
  }
  Text(dl, bold_, size, {x, a.y + 11 * u}, update_total_ ? kWhite : kGold, label.c_str());
  if (!update_total_ && ((over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ||
                         ImGui::IsKeyPressed(ImGuiKey_GamepadL2, false) || ImGui::IsKeyPressed(ImGuiKey_U, false))) {
    StartUpdateAll();
  }
}

// The games folder chosen in the folder browser: set, saved, the games looked for there.
void LauncherUi::ApplyGamesFolder(const std::filesystem::path& chosen) {
  const std::filesystem::path dir = RealFolder(chosen);  // Z:\home\... under Wine: its real place
  HubLog("games folder: " + std::string(reinterpret_cast<const char*>(dir.u8string().c_str())));
  SetInstallDir(dir);
  std::error_code ec;
  std::filesystem::create_directories(HubSettingsFile().parent_path(), ec);  // a first start: not there yet
  hub_.games_dir = StoredFolder(dir);
  WriteGameSetting(HubSettingsFile(), "Hub", "games_dir", "string", hub_.games_dir);
  if (!install_process_ && !Downloading()) Refresh();
  size_t found = 0;
  for (const Found& f : found_) {
    if (!f.exe.empty() && f.exe.native().starts_with(dir.native())) ++found;
  }
  char line[160];
  if (found == 0) {
    std::snprintf(line, sizeof(line), "%s", german_ ? "Kein Spiel in diesem Ordner gefunden" : T("No game found in this folder"));
  } else if (found == 1) {
    std::snprintf(line, sizeof(line), "%s", german_ ? "1 Spiel in diesem Ordner gefunden" : T("1 game found in this folder"));
  } else {
    std::snprintf(line, sizeof(line), german_ ? "%zu Spiele in diesem Ordner gefunden" : T("%zu games found in this folder"), found);
  }
  if (setup_.is_open()) setup_.UseGamesFolder(dir);
  if (hub_screen_.is_open()) {
    std::string en, de;
    GamesFolderLabels(en, de);
    hub_screen_.SetActionLabel("choose_games_dir", en, de);
    hub_screen_.ShowMessage(line);
  } else {
    error_ = line;
    ShowNotice(found ? NoticeKind::kGood : NoticeKind::kInfo, 8.0);
  }
}

// The data folder picked in the folder browser: everything in the old one copied there in the
// background (DrawDataMove), then the games told (TakeDataMove).
void LauncherUi::ApplyDataFolder(const std::filesystem::path& picked) {
  const std::filesystem::path to = DataFolderFor(RealFolder(picked));
  const std::filesystem::path from = SkylandersDir();
  std::error_code ec;
  std::string message;
  const std::string inside = GenericPathUtf8(from) + "/";
  if (const std::string game = RunningGame(); !game.empty()) {
    message = CloseFirst(game, german_);  // it would go on saving in the old folder
  } else if (to == from || std::filesystem::equivalent(to, from, ec)) {
    message = german_ ? "Das ist schon der Ordner f\xC3\xBCr Spielst\xC3\xA4nde und Figuren" : T("That is the data folder already");
  } else if (GenericPathUtf8(to).starts_with(inside)) {
    message = german_ ? "Der neue Ordner kann nicht im alten liegen" : T("The new folder can't be inside the old one");
  } else {
    std::string error;
    if (data_move_.Start(from, to, error)) {
      HubLog("data folder: moving " + std::string(reinterpret_cast<const char*>(from.u8string().c_str())) + " to " +
             std::string(reinterpret_cast<const char*>(to.u8string().c_str())));
      return;
    }
    message = (german_ ? "Geht nicht: " : T("Not possible: ")) + DataMoveText(error, german_);
  }
  if (hub_screen_.is_open()) {
    hub_screen_.ShowMessage(message);
  } else {
    error_ = message;
    ShowNotice(NoticeKind::kBad, 8.0);
  }
}

void LauncherUi::TogglePortableData() {
  const std::filesystem::path portable = skylanders::PortableFolder();
  std::string message;
  if (const std::string game = RunningGame(); !game.empty()) {
    message = CloseFirst(game, german_);
  } else if (!portable.empty() && portable != launcher_dir_) {
    // Turned on in a folder above the launcher's: off there, by hand.
    const std::string where = reinterpret_cast<const char*>(portable.u8string().c_str());
    message = german_ ? std::string(skylanders::kPortableMarker) + " liegt in " + where + ": dort l\xC3\xB6schen"
                      : texts::Fill(T("%s is in %s: delete it there"), {std::string(skylanders::kPortableMarker), where});
  } else {
    const bool on = portable.empty();
    const std::filesystem::path from = SkylandersDir();
    const std::filesystem::path to = on ? launcher_dir_ / "Skylanders" : DocumentsDir() / "Skylanders";
    // Off, with the folder from before still in Documents (kept when the launcher asked): it was
    // copied to the stick then, so what comes back is newer. Set aside under another name, not
    // deleted (a game set up on this PC may have played on in it since).
    const std::filesystem::path aside = on ? std::filesystem::path() : SetAsideCopiedFolder(to);
    std::string error;
    if (data_move_.Start(from, to, error)) {
      portable_move_ = on ? 1 : -1;
      HubLog(std::string("portable: ") + (on ? "on" : "off") + ", moving " +
             reinterpret_cast<const char*>(from.u8string().c_str()) + " to " +
             reinterpret_cast<const char*>(to.u8string().c_str()));
      if (!aside.empty()) {
        const std::string name = reinterpret_cast<const char*>(aside.filename().u8string().c_str());
        ShowToast(german_ ? "Der Ordner von vorher hei\xC3\x9Ft jetzt " + name : T("The old folder is now called ") + name, 8.0);
      }
      return;
    }
    // Nothing moved: the folder from before gets its name back.
    if (!aside.empty()) {
      std::error_code ec;
      std::filesystem::rename(aside, to, ec);
    }
    message = (german_ ? "Geht nicht: " : T("Not possible: ")) + DataMoveText(error, german_);
  }
  if (hub_screen_.is_open()) {
    hub_screen_.ShowMessage(message);
  } else {
    error_ = message;
    ShowNotice(NoticeKind::kBad, 8.0);
  }
}

// The move has finished: the games told where the data is now (the pointer file, or
// portable-data.txt for TogglePortableData's), the launcher's settings, profiles and figures read
// from there, the old folder offered for deleting.
void LauncherUi::TakeDataMove() {
  std::string error;
  std::filesystem::path old_dir, new_dir;
  bool old_deleted = false;
  if (!data_move_.TakeResult(error, old_dir, new_dir, old_deleted)) return;
  const std::string to = reinterpret_cast<const char*>(new_dir.u8string().c_str());
  const int portable_move = std::exchange(portable_move_, 0);
  std::string message;
  bool told = true;
  if (error.empty() && portable_move > 0) {
    // On: the data folder follows portable-data.txt (the pointer stays, for this PC's other copies).
    std::ofstream marker(launcher_dir_ / skylanders::kPortableMarker, std::ios::binary | std::ios::trunc);
    marker << "Core of Light and the games keep their data in the Skylanders folder next to this file.\r\n"
              "Turn it off in Core of Light's settings (Portable data), which moves the data back.\r\n";
    told = bool(marker);
  } else if (error.empty() && portable_move < 0) {
    // Off: portable-data.txt goes, the pointer to where the data went (none for Documents\Skylanders).
    std::error_code ec;
    std::filesystem::remove(launcher_dir_ / skylanders::kPortableMarker, ec);
    told = !std::filesystem::exists(launcher_dir_ / skylanders::kPortableMarker, ec) &&
           (DocumentsMoved() || skylanders::SetDataFolder(new_dir));
  } else if (error.empty()) {
    told = DocumentsMoved() || skylanders::SetDataFolder(new_dir);
  }
  if (!error.empty()) {
    HubWarn("data folder: the move failed: " + error);
    message = (german_ ? "Verschieben fehlgeschlagen: " : T("The move failed: ")) + DataMoveText(error, german_);
  } else if (!told) {
    HubWarn("data folder: copied to " + to + ", but the pointer file couldn't be written");
    message = german_ ? "Kopiert, aber die Spiele lie\xC3\x9F" "en sich nicht umstellen" : T("Copied, but the games couldn't be switched to the new folder");
  } else {
    if (DocumentsMoved()) SetSkylandersDirOverride(new_dir);
    HubLog("data folder: now " + to + (old_deleted ? " (the old one held only the settings and is gone)" : ""));
    if (portable_move > 0) {
      // New games next to it too (GamesFolder), not into a folder of this PC picked before.
      WriteGameSetting(HubSettingsFile(), "Hub", "games_dir", "string", "");
      SetInstallDir({});
    } else if (portable_move < 0) {
      // A games folder kept relative to the portable folder (StoredFolder) needs its whole path now.
      const HubSettings moved = LoadHubSettings();
      const std::filesystem::path games(std::u8string(moved.games_dir.begin(), moved.games_dir.end()));
      if (!games.empty() && games.is_relative()) {
        const std::u8string full = (launcher_dir_ / games).u8string();
        WriteGameSetting(HubSettingsFile(), "Hub", "games_dir", "string", std::string(full.begin(), full.end()));
      }
    }
    hub_ = LoadHubSettings();
    ApplyHubSettings();
    // Portable or not decides which copy of a game counts (games.cpp FindExe).
    if (portable_move != 0 && !install_process_ && !Downloading()) Refresh();
    LoadProfiles(german_);
    figures_ = CountFigures();
    CountAchievements();
    if (!old_deleted) {
      old_data_.push_back({old_dir, new_dir});
      ask_old_data_ = true;
    }
    message = (german_ ? "Spielst\xC3\xA4nde und Figuren jetzt in " : T("Game data now in ")) + to;
  }
  if (hub_screen_.is_open()) {
    std::string en, de;
    DataFolderLabels(en, de);
    hub_screen_.SetActionLabel("choose_data_dir", en, de);
    PortableDataLabels(en, de);
    hub_screen_.SetActionLabel("portable_data", en, de);
    GamesFolderLabels(en, de);
    hub_screen_.SetActionLabel("choose_games_dir", en, de);
    hub_screen_.ShowMessage(message);
  } else {
    error_ = message;
    ShowNotice(NoticeKind::kBad, 8.0);
  }
}

bool LauncherUi::DrawDataMove(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("datamove", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, std::filesystem::path());
  const char* title = german_ ? "Spielst\xC3\xA4nde und Figuren werden verschoben ..." : T("Moving the game data ...");
  Text(dl, bold_, 36 * u, {(width - TextWidth(bold_, 36 * u, title)) * 0.5f, height * 0.40f}, kGold, title);
  const char* note = german_ ? "Spielst\xC3\xA4nde, Figuren, Profile und Einstellungen. Der alte Ordner bleibt, bis du ihn l\xC3\xB6schst."
                             : T("Saves, figures, profiles and settings. The old folder stays until you delete it.");
  Text(dl, regular_, 20 * u, {(width - TextWidth(regular_, 20 * u, note)) * 0.5f, height * 0.40f + 56 * u}, kDim, note);
  char count[64];
  std::snprintf(count, sizeof(count), german_ ? "%zu Dateien kopiert" : T("%zu files copied"), data_move_.files());
  Text(dl, bold_, 22 * u, {(width - TextWidth(bold_, 22 * u, count)) * 0.5f, height * 0.40f + 200 * u}, kWhite, count);
  const ImVec2 c{width * 0.5f, height * 0.40f + 150 * u};
  const double t = ImGui::GetTime();
  for (int i = 0; i < 12; ++i) {
    const float a = float(i) / 12.0f * 6.2832f;
    const float lit = float(std::fmod(t * 1.5 - i / 12.0, 1.0));
    dl->AddCircleFilled({c.x + std::cos(a) * 26 * u, c.y + std::sin(a) * 26 * u}, 5 * u,
                        Rgba(255, 210, 90, int(60 + 195 * (1.0f - lit))));
  }
  ImGui::End();
  return true;
}

// "Game data moved": the old folders whose every file is in the data folder now. A deletes
// them (each checked again), B keeps them and isn't asked again (a moved data folder asks anyway).
bool LauncherUi::DrawOldData(float width, float height) {
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("olddata", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, std::filesystem::path());
  const float bw = 820 * u, bh = 330 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const char* title = german_ ? "Spielst\xC3\xA4nde und Figuren umgezogen" : T("Game data moved");
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title)) * 0.5f, a.y + 28 * u}, kGold, title);
  const std::string where = reinterpret_cast<const char*>(SkylandersDir().u8string().c_str());
  const std::string line1 = (german_ ? "Spielst\xC3\xA4nde und Figuren aller Spiele liegen jetzt in " : T("Every game's saves and figures are now in ")) + where + ".";
  const std::string line2 = (german_ ? "Die alten Ordner sind noch da, alles darin ist am neuen Ort: "
                                     : T("The old folders are still there; everything in them is in the new place too: ")) +
                            OldDataNames(old_data_, 4, german_ ? "Dokumente\\" : T("Documents\\"));
  Text(dl, regular_, 21 * u, {a.x + 40 * u, a.y + 84 * u}, kWhite, line1.c_str(), bw - 80 * u);
  Text(dl, regular_, 19 * u, {a.x + 40 * u, a.y + 150 * u}, kDim, line2.c_str(), bw - 80 * u);
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, b.y - 74 * u}, q{x + 300 * u, b.y - 22 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (300 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 60 * u, "A", Rgba(200, 60, 60), german_ ? "Alte l\xC3\xB6schen" : T("Delete old ones"));
  const bool no = button(b.x - 360 * u, "B", Rgba(70, 120, 200), german_ ? "Behalten" : T("Keep them"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    const int deleted = DeleteOldData(old_data_);
    char line[200];
    if (deleted < int(old_data_.size())) {
      std::snprintf(line, sizeof(line),
                    german_ ? "%d von %d alten Ordnern sind im Papierkorb. Die anderen haben etwas Neueres oder sind in Benutzung."
                            : T("%d of %d old folders are in the recycle bin. The others hold something newer or are in use."),
                    deleted, int(old_data_.size()));
    } else if (deleted == 1) {
      std::snprintf(line, sizeof(line), "%s",
                    german_ ? "Der alte Ordner ist jetzt im Papierkorb" : T("The old folder is in the recycle bin now"));
    } else {
      std::snprintf(line, sizeof(line),
                    german_ ? "%d alte Ordner sind jetzt im Papierkorb" : T("%d old folders are in the recycle bin now"), deleted);
    }
    ShowToast(line);
    old_data_.clear();
    ask_old_data_ = false;
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    hub_.old_data_kept = true;
    WriteGameSetting(HubSettingsFile(), "Hub", "old_data_kept", "bool", "true");
    HubLog("data folder: the old folders kept");
    old_data_.clear();
    ask_old_data_ = false;
  }
  return true;
}

void LauncherUi::StartDownload(const std::string& url, const std::filesystem::path& file, size_t game, bool update,
                               bool hub, const std::string& sha256) {
  work_->game = game;
  work_->update = update;
  work_->hub = hub;
  work_->file = file;
  work_->progress = 0.0f;
  work_->cancel = false;
  work_->download = 1;
  // Where a report sees what the launcher did last (a crash before an install said nothing, 2026-11-06).
  HubLog("download: " + std::string(hub ? "Core of Light" : AllGames()[game].name_en) + ", " +
         std::string(reinterpret_cast<const char*>(file.filename().u8string().c_str())));
  std::thread([work = work_, url, file, sha256] {
    work->download = DownloadFile(url, file, &work->progress, &work->cancel, sha256) ? 2 : 3;
  }).detach();
}

static std::string SetupDidNotStart(bool german) {
#ifdef _WIN32
  return german ? "Windows hat den Installer nicht gestartet. Sieh in Windows-Sicherheit > Schutzverlauf nach, ob er dort gesperrt wurde."
                : T("Windows didn't start the installer. Look in Windows Security > Protection history whether it was blocked there.");
#else
  return german ? "Der Installer lie\xC3\x9F sich nicht starten." : T("The installer couldn't be started.");
#endif
}

bool LauncherUi::BeginInstall(size_t game, bool update) {
  if (game >= setups_.size() || setups_[game].empty() || install_process_ || Downloading()) return false;
  std::error_code ec;
  // A setup downloaded before that no longer matches its release's SHA-256 (damaged, swapped) goes
  // and is fetched again.
  const std::string sha256 = game < setup_sha256_.size() ? setup_sha256_[game] : std::string();
  if (!sha256.empty() && std::filesystem::exists(setups_[game], ec) && FileSha256(setups_[game]) != sha256) {
    HubWarn("download: " + std::string(AllGames()[game].name_en) + ": the kept setup doesn't match its release, fetching it again");
    std::filesystem::remove(setups_[game], ec);
  }
  if (!std::filesystem::exists(setups_[game], ec)) {
    if (game >= setup_urls_.size() || setup_urls_[game].empty()) return false;
    StartDownload(setup_urls_[game], setups_[game], game, update, false, sha256);
    return true;
  }
  // An update goes into the folder the game is in (a copied one has no entry that would say so).
  const std::filesystem::path dir =
      update && game < found_.size() && !found_[game].exe.empty() ? found_[game].exe.parent_path() : std::filesystem::path();
  if (!StartGameInstall(game, setups_[game], hub_.language, &install_process_, update, dir)) {
    install_process_ = nullptr;
    return false;
  }
  HubLog("install: " + std::string(AllGames()[game].name_en) + (update ? " update" : "") + ", its setup started");
  install_game_ = game;
  install_since_ = ImGui::GetTime();
  install_is_update_ = update;
  return true;
}

void LauncherUi::UpdateDownload() {
  const int state = work_->download.load();
  if (state != 2 && state != 3) return;
  work_->download = 0;
  if (work_->hub) return;  // DrawHubUpdate takes it
  const size_t game = work_->game;
  const std::string name = german_ ? AllGames()[game].name_de : AllGames()[game].name_en;
  if (state == 3 || !BeginInstall(game, work_->update)) {
    HubWarn("download: " + std::string(AllGames()[game].name_en) + (state == 3 ? ": the download failed" : ": its setup didn't start"));
    if (update_total_ && work_->update) update_failed_.push_back(name);
    install_note_ = state != 3 ? SetupDidNotStart(german_)
                    : german_  ? "Der Download hat nicht geklappt. Pr\xC3\xBC" "f deine Internetverbindung und versuch es noch einmal."
                               : T("The download failed. Check your internet connection, then try again.");
    error_ = name + texts::Colon() + install_note_;
    ShowNotice(NoticeKind::kBad, 10.0);
  }
}

// "Core of Light <version> is here": A downloads the launcher's new setup, runs it silently (it
// keeps the install folder and starts the launcher again, /RELAUNCH=1) and quits; B leaves it
// for this launch.
bool LauncherUi::DrawHubUpdate(float width, float height) {
  const Release& release = *hub_update_;
  const float u = UiScale(width, height);
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("hubupdate", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  DrawBackdrop(dl, width, height, std::filesystem::path());
  const float bw = 680 * u, bh = 280 * u;
  const ImVec2 a{(width - bw) * 0.5f, (height - bh) * 0.5f}, b{a.x + bw, a.y + bh};
  DrawQuestionPanel(dl, width, height, a, b, u);
  const std::string title = "Core of Light " + release.version;
  Text(dl, bold_, 32 * u, {(width - TextWidth(bold_, 32 * u, title.c_str())) * 0.5f, a.y + 30 * u}, kGold, title.c_str());
  char line[200];
  if (appimage_) {
    std::snprintf(line, sizeof(line), german_ ? "Installiert: %s   \xC2\xB7   Neu: %s" : T("Installed: %s   \xC2\xB7   New: %s"),
                  COREOFLIGHT_VERSION, release.version.c_str());
  } else {
    std::snprintf(line, sizeof(line), german_ ? "Installiert: %s   \xC2\xB7   Download: %.1f MB" : T("Installed: %s   \xC2\xB7   Download: %.1f MB"),
                  COREOFLIGHT_VERSION, double(release.size) / (1024.0 * 1024.0));
  }
  Text(dl, regular_, 21 * u, {(width - TextWidth(regular_, 21 * u, line)) * 0.5f, a.y + 84 * u}, kWhite, line);
#ifdef _WIN32
  const bool archive_update = portable_;
#else
  const bool archive_update = true;
#endif
  const char* keeps =
      appimage_
          ? (german_ ? "Dieses AppImage aktualisiert sich nicht selbst: Lade die neue Datei von der Release-Seite."
                     : T("This AppImage doesn't update itself: download the new file from the release page."))
          : archive_update
          ? (german_ ? "Core of Light l\xC3\xA4" "dt sie, tauscht seine Dateien aus und startet neu. Spiele und Spielst\xC3\xA4nde bleiben."
                     : T("The launcher downloads it, swaps its files and starts again. Games and saves stay."))
          : (german_ ? "Core of Light l\xC3\xA4" "dt sie, installiert sie und startet neu. Spiele und Spielst\xC3\xA4nde bleiben."
                     : T("The launcher downloads it, installs it and starts again. Games and saves stay."));
  Text(dl, regular_, 18 * u, {(width - TextWidth(regular_, 18 * u, keeps)) * 0.5f, a.y + 118 * u}, kDim, keeps);
  const bool downloading = Downloading() && work_->hub;
  const int state = work_->download.load();
  if (downloading || (work_->hub && state >= 2)) {
    // The bar while it downloads.
    const ImVec2 p{a.x + 60 * u, a.y + 180 * u}, q{b.x - 60 * u, a.y + 206 * u};
    dl->AddRectFilled(p, q, Rgba(30, 40, 90, 240), 13 * u);
    dl->AddRectFilled(p, {p.x + (q.x - p.x) * DownloadProgress(), q.y}, kGold, 13 * u);
    ImGui::End();
    if (state == 2 && archive_update) {
      // Swaps its own files (portable.h) and starts the new launcher.
      work_->download = 0;
      const std::filesystem::path exe_name = SelfExePath().filename();
      std::string why;
      if (ApplyPortableUpdate(work_->file, launcher_dir_, exe_name, german_, why)) {
        if (StartLauncher(launcher_dir_ / exe_name)) return false;  // the launcher quits; the new one runs
        why = german_ ? "Das neue Core of Light lie\xC3\x9F sich nicht starten; starte es bitte selbst."
                      : T("Couldn't start the new launcher; please start it yourself.");
      }
      HubWarn("updates: Core of Light not updated: " + why);
      error_ = why;
      ShowNotice(NoticeKind::kBad, 8.0);
      hub_update_put_off_ = true;
    } else if (state == 2) {
      work_->download = 0;
      // Into the folder this launcher runs from: under Wine the setup took its default folder in the
      // prefix and started the new launcher there, while Steam's shortcut pointed at the old one (a
      // colleague's Bazzite, noted in #19).
      void* proc = SpawnProcess(
          work_->file,
          {"/SILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/RELAUNCH=1", "/DIR=" + PathUtf8(launcher_dir_)}, {}, false);
      if (proc) {
        CloseProcessHandle(proc);
        return false;  // the launcher quits; the setup replaces it and starts the new one
      }
      error_ = german_ ? "Das Update lie\xC3\x9F sich nicht starten" : T("Could not start the update");
      ShowNotice(NoticeKind::kBad, 8.0);
      hub_update_put_off_ = true;
    } else if (state == 3) {
      work_->download = 0;
      error_ = german_ ? "Der Download des Updates ist fehlgeschlagen" : T("The update's download failed");
      ShowNotice(NoticeKind::kBad, 8.0);
      hub_update_put_off_ = true;
    }
    return true;
  }
  const ImGuiIO& io = ImGui::GetIO();
  auto button = [&](float x, const char* pad, ImU32 col, const char* label) {
    const ImVec2 p{x, a.y + 180 * u}, q{x + 260 * u, a.y + 232 * u};
    const bool over = io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
    DrawPanelButton(dl, p, q, over);
    const float w = TextWidth(bold_, 24 * u, label) + HintGlyphWidth(bold_, 24 * u, pad) + 24 * u * 0.4f;
    ButtonHint(dl, bold_, 24 * u, {p.x + (260 * u - w) * 0.5f, p.y + 12 * u}, pad, col, label);
    return over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  const bool yes = button(a.x + 60 * u, "A", Rgba(70, 170, 70),
                          appimage_ ? (german_ ? "Release-Seite" : T("Release page"))
                                    : (german_ ? "Jetzt aktualisieren" : T("Update now")));
  const bool no = button(b.x - 320 * u, "B", Rgba(200, 60, 60), german_ ? "Sp\xC3\xA4ter" : T("Later"));
  ImGui::End();
  if (yes || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    if (appimage_) {
      // The mount is read-only: open the release page, the player downloads the new AppImage there.
      OpenInFileManager(std::filesystem::path(ReleasePageUrl(release)));
      hub_update_put_off_ = true;
    } else if (!Downloading() && !install_process_) {
      StartDownload(release.url, DownloadsDir() / LocalAssetPath(release), 0, false, true, release.sha256);
    }
  } else if (no || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    hub_update_put_off_ = true;
  }
  return true;
}

bool LauncherUi::DrawScreens(float width, float height) {
  // The disc browser closed without a disc for the language: the next one it opens for is a disc.
  if (browse_for_language_ && !browser_.is_open()) {
    browse_for_language_ = false;
    browser_.SetForLanguage(false);
  }
  const ImGuiIO& io = ImGui::GetIO();
  if (starting_) return DrawStarting(width, height);
  // A newer launcher first, before the first-run setup too: the newest one sets the games up.
  if (hub_update_ && !hub_update_put_off_ && ask_update_ < 0 && !confirm_quit_ && !install_process_ &&
      !import_.running()) {
    return DrawHubUpdate(width, height);
  }
  if (ask_updates_found_ && !install_process_) return DrawUpdatesFound(width, height);
  TakeDataMove();
  if (data_move_.running()) return DrawDataMove(width, height);
  if (ask_old_data_ && !setup_.is_open() && !install_process_ && !import_.running() && !folder_browser_.is_open()) {
    return DrawOldData(width, height);
  }
  // The games folder's browser, over the first-run setup or the hub's settings it came from.
  if (folder_browser_.is_open()) {
    folder_browser_.Draw(width, height);
    if (const std::filesystem::path chosen = folder_browser_.TakeChosen(); !chosen.empty()) {
      if (const int wiiu = folder_browser_.for_wiiu()) {
        // The Wii U game for the Wii U figures (wiiu_figures.h); the note at the bottom right shows how far it is.
        folder_browser_.SetForData(false);
        const bool sc = wiiu == 1;
        if (IsWiiuDiscImage(chosen)) {
          // A disc image (SuperChargersRecomp #23: a .wux picked, and only "no archives folder" said).
          ShowToast(german_ ? "Das ist ein Wii-U-Disc-Abbild (.wux/.wud), das der Import nicht lesen kann. Mach daraus "
                              "in Cemu eine .wua (Titelverwaltung) oder w\xC3\xA4hle das entpackte Spiel."
                            : T("That's a Wii U disc image (.wux/.wud), which the import can't read. Make a .wua of it "
                              "in Cemu (Title Manager), or pick the extracted game."),
                    12.0);
        } else if (!IsWuaFile(chosen) && !WiiuFigures::LooksLikeWiiuGame(chosen)) {
          ShowToast(german_ ? "Dort ist kein entpacktes Wii-U-Spiel (kein Ordner archives) und keine .wua."
                            : T("That isn't an extracted Wii U game (no archives folder) or a .wua."),
                    10.0);
        } else if ((sc ? SuperChargersReady() : ImaginatorsReady()) && !wiiu_figures_.running() &&
                   !language_import_.running() && !UnpackingUpdate()) {
          const Found& f = found_[sc ? SuperChargersIndex() : ImaginatorsIndex()];
          wiiu_figures_.Start(sc ? WiiuFigures::Game::kSuperChargers : WiiuFigures::Game::kImaginators, chosen, f.rom,
                              f.exe.parent_path(), german_);
          pictures_again_ = sc ? SuperChargersIndex() : ImaginatorsIndex();
        }
      } else if (folder_browser_.for_figures()) {
        // The Imaginators exe checks the files (figure_import.h); the toast says what came in.
        static const Found none;
        size_t im = 0;
        while (im < AllGames().size() && std::string_view(AllGames()[im].name_en) != "Imaginators") ++im;
        figure_import_.Start(chosen, im < found_.size() ? found_[im] : none, FiguresDir(), german_);
        folder_browser_.SetForData(false);
      } else if (folder_for_data_) {
        ApplyDataFolder(chosen);
      } else {
        ApplyGamesFolder(chosen);
      }
    }
    return true;
  }
  if (ask_language_) return DrawLanguage(width, height);
  if (setup_.is_open()) {
    // X on its disc page: the file browser for a disc the search didn't find, over the setup.
    if (browser_.is_open()) {
      browser_.Draw(width, height);
      if (const std::filesystem::path chosen = browser_.TakeChosen(); !chosen.empty()) {
        // Imaginators' PS3 disc: its languages (TakeLanguageDisc), not a disc to unpack.
        if (browse_for_language_ || IsImaginatorsPs3Disc(chosen)) {
          TakeLanguageDisc(chosen);
        } else if (PackedUpdateTitle(chosen)) {
          TakeUpdatePackage(chosen, 0);
        } else {
          setup_.AddDisc(chosen);
        }
      }
      return true;
    }
    const bool asking = LookForSetups();
    setup_.Draw(width, height, {&found_, &setups_, InstallPending(), &import_, install_note_, asking});
    // It says what comes next; the launcher's own install and disc import do it.
    // Its disc waits while a packed update is unpacked: the job stays there until it is taken.
    const SetupScreen::Job job = title_update_.running() ? SetupScreen::Job{} : setup_.TakeJob();
    if (job.kind == SetupScreen::Job::Kind::kInstall && !install_process_ && job.game < setups_.size()) {
      install_note_.clear();
      if (!BeginInstall(job.game, false)) install_note_ = SetupDidNotStart(german_);
    } else if (job.kind == SetupScreen::Job::Kind::kImport && !import_.running()) {
      import_.Start(job.disc, found_, german_);
    } else if (job.kind == SetupScreen::Job::Kind::kCancel) {
      import_.Cancel();
    } else if (job.kind == SetupScreen::Job::Kind::kPickDisc) {
      browser_.Open();
    } else if (job.kind == SetupScreen::Job::Kind::kPickFolder) {
      folder_for_data_ = false;
      folder_browser_.SetForData(false);
      folder_browser_.Open(GamesFolderChosen() ? GamesFolder() : std::filesystem::path());
    } else if (job.kind == SetupScreen::Job::Kind::kPickDataFolder) {
      folder_for_data_ = true;
      folder_browser_.SetForData(true);
      folder_browser_.Open(SkylandersDir().parent_path());
    }
    if (const std::string language = setup_.TakeLanguage(); !language.empty()) {
      hub_.language = language;
      WriteGameSetting(HubSettingsFile(), "Hub", "language", "string", language);
      ApplyHubSettings();
      LoadProfiles(german_);
    }
    if (const std::string name = setup_.TakeName(); !name.empty()) {
      Profile main = LoadProfiles(german_).front();
      main.name = name;
      const bool saved = SaveProfile(main);
      LoadProfiles(german_);
      if (saved) {
        WriteGameSetting(HubSettingsFile(), "Hub", "ask_name", "bool", "false");
      } else {
        HubWarn("first start: the profile's name could not be saved, asked again next time");
        ShowToast(german_ ? "Der Name lie\xC3\x9F sich nicht speichern" : T("The name could not be saved"), 8.0);
      }
    }
    if (setup_.TakeFinished()) {
      hub_.setup_done = true;
      WriteGameSetting(HubSettingsFile(), "Hub", "setup_done", "bool", "true");
    }
    return true;
  }
  if (ask_import_settings_) return DrawImportQuestion(width, height);
  if (ask_export_game_) return DrawExportGame(width, height);
  if (ask_one_game_import_) return DrawOneGameImportQuestion(width, height);
  if (ask_import_figures_) return DrawImportFiguresQuestion(width, height);
  if (!ask_reimport_.empty()) return DrawReimportQuestion(width, height);
  if (confirm_quit_) return DrawQuitConfirm(width, height);
  if (wiiu_remove_ || update_remove_) return DrawTakeOut(width, height);
  if (ask_update_ >= 0) return DrawUpdateConfirm(width, height);
  if (crash_code_ != 0) return DrawCrashReport(width, height);
  if (browser_.is_open()) {
    browser_.Draw(width, height);
    // The chosen disc is recognised by its default.xex and unpacked into its game's rom folder;
    // Imaginators' PS3 disc brings its languages (TakeLanguageDisc).
    if (const std::filesystem::path chosen = browser_.TakeChosen(); !chosen.empty()) {
      if (browser_.for_backup()) {
        std::string error;
        if (!data_transfer_.PlanImport(chosen, found_, german_, error)) {
          ShowToast(error, 8.0);
        } else if (data_transfer_.one_game() >= 0) {
          ask_one_game_import_ = true;  // its saves replace that game's: asked first (#161)
        } else if (!data_transfer_.settings_differ().empty()) {
          ask_import_settings_ = true;
        } else {
          StartDataImport(false);
        }
      } else if (browser_.for_update() || PackedUpdateTitle(chosen)) {
        TakeUpdatePackage(chosen, browser_.for_update());
      } else if (browse_for_language_ || IsImaginatorsPs3Disc(chosen)) {
        TakeLanguageDisc(chosen);
      } else if (!import_.running() && !UnpackingUpdate()) {
        import_.Start(chosen, found_, german_, repair_disc_);
      }
    }
    // Closed (chosen or not): the next time it is for discs again.
    if (!browser_.is_open()) {
      browser_.SetForBackup(false);
      browser_.SetForUpdate(0);
      repair_disc_ = false;
    }
    return true;
  }
  if (profiles_screen_.is_open()) {
    profiles_screen_.Draw(width, height);
    if (profiles_screen_.TakeChanged()) {
      // Another profile: its figures and pictures.
      figures_ = CountFigures();
      run_kind_ = ActiveRunKind(found_);
      CountAchievements();
      hero_checked_ = -100.0;
    }
    return true;
  }
  if (saves_screen_.is_open()) {
    const GameFontScope font{int(saves_screen_.game())};
    saves_screen_.set_running_game(running_key_.empty() ? -1 : int(running_game_));
    saves_screen_.Draw(width, height);
    return true;
  }
  // The guest's add-on, once connected: main.cpp waits for it as for a game (hidden, so the friend's controller reaches
  // the guest window only); taken also with the co-op screen closed (B keeps a running connection).
  coop_screen_.DropLeaving();
  // Joining may turn out to be a session of two own copies: then this PC's SuperChargers starts, not the guest window.
  const size_t superchargers = SuperChargersIndex();
  const bool own_copy = superchargers < found_.size() && !found_[superchargers].exe.empty();
  if (coop_screen_.is_open()) {
    coop_screen_.SetGuestOwnCopies(own_copy && found_[superchargers].disc.load() == DiscState::kMatches &&
                                   found_[superchargers].own_copies->load());
  }
  if (own_copy && coop_screen_.TakeGuestGame()) {
    if (superchargers < update_put_off_.size()) update_put_off_[superchargers] = true;
    coop_game_args_ = coop_screen_.OwnCopyArgs();
    coop_starting_ = true;
    Start(superchargers);
    coop_starting_ = false;
    coop_game_args_.clear();
    coop_screen_.GuestGameStarted(started_ != nullptr, error_);
  }
  if (void* p = coop_screen_.TakeStartedProcess()) {
    started_ = p;
    coop_process_ = true;
    music_.Stop();
  }
  // Play together > Host: the cards pick the game (coop_host_pick_).
  if (coop_screen_.TakeHostPick()) {
    coop_host_pick_ = true;
    top_focus_ = -1;
  }
  if (coop_screen_.is_open()) {
    coop_screen_.SetAnimations(hub_.animations);
    coop_screen_.SetShowMe(hub_.coop_show_me);
    coop_screen_.SetMbit(hub_.coop_mbit);
    coop_screen_.Draw(width, height);
    if (coop_screen_.mbit() != hub_.coop_mbit) {
      hub_.coop_mbit = coop_screen_.mbit();
      WriteGameSetting(HubSettingsFile(), "Hub", "coop_mbit", "int", std::to_string(hub_.coop_mbit));
    }
    if (coop_screen_.show_me() != hub_.coop_show_me) {
      hub_.coop_show_me = coop_screen_.show_me();
      WriteGameSetting(HubSettingsFile(), "Hub", "coop_show_me", "bool", hub_.coop_show_me ? "true" : "false");
    }
    return true;
  }
  if (achievements_screen_.is_open()) {
    const GameFontScope font{int(achievements_screen_.game())};
    achievements_screen_.Draw(width, height);
    return true;
  }
  if (ds3_screen_.is_open()) {
    ds3_screen_.set_busy(ds3_process_);
    ds3_screen_.Draw(width, height);
    // A 3DS game: main.cpp waits for it as for a game (the launcher hides meanwhile).
    if (void* p = ds3_screen_.TakeStartedProcess()) {
      started_ = p;
      ds3_process_ = true;
      ds3_key_ = ds3_screen_.StartedKey();
      running_profile_ = ActiveProfile();
      running_since_ = MonotonicMs();
      music_.Stop();  // the chosen card's title music would go on behind the game
    }
    return true;
  }
  if (first_screen_.is_open()) {
    const GameFontScope font{int(first_screen_.game())};
    first_screen_.Draw(width, height);
    if (size_t game = 0; first_screen_.TakePlay(game)) Start(game);
    return true;
  }
  if (modes_screen_.is_open()) {
    modes_screen_.Draw(width, height);
    if (modes_screen_.TakeChanged()) run_kind_ = ActiveRunKind(found_);
    return true;
  }
  if (figures_screen_.is_open()) {
    figures_screen_.set_game_running(!running_key_.empty());
    figures_screen_.Draw(width, height);
    return true;
  }
  if (hub_screen_.is_open()) {
    hub_screen_.Draw(width, height);
    // A changed vibration strength buzzes that player's pad (XInput slot 1 / 2) at once (#35).
    for (int p = 0; p < 2; ++p) {
      const std::string v = hub_screen_.EditedValue(p == 0 ? "pad_rumble_p1" : "pad_rumble_p2");
      if (!rumble_seen_[p].empty() && v != rumble_seen_[p] && g_pad_connected[p]) PadBuzz(uint32_t(p), std::atoi(v.c_str()));
      rumble_seen_[p] = v;
    }
    // Saved settings apply at once (the language with the next frame).
    NotSaved not_saved;
    not_saved.own = hub_screen_.TakeSaveFailed();
    if (const auto saved = hub_screen_.TakeSaved(); !saved.empty()) {
      hub_ = LoadHubSettings();
      ApplyHubSettings();
      LoadProfiles(german_);
      // The vibration strength goes into every game's settings file, as its F4 > Controller would
      // write it ([Input], pad_rumble_p1 / _p2).
      for (const char* cvar : {"pad_rumble_p1", "pad_rumble_p2"}) {
        auto it = saved.find(cvar);
        if (it == saved.end()) continue;
        for (size_t i = 0; i < found_.size(); ++i) {
          if (!found_[i].exe.empty()) WriteIntoGame(i, "Input", cvar, "int", it->second, not_saved);
        }
      }
      // The keyboard page's keys (#156) go into every set-up game's settings file the same way, where
      // each game's F4 > Keyboard keeps them (["Input/Keybinds/Controller"]).
      const binds::AttackRows spyro = found_.empty() ? binds::AttackRows{} : SpyroAttackRows(found_[0].settings);
      const bool only_spyro = OnlySpyroSetUp();
      const bool attacks = saved.count("keybind_a") || saved.count("keybind_x") || saved.count("keybind_y");
      for (const KeyBinding& k : KeyBindings()) {
        auto it = saved.find(k.cvar);
        // Spyro's Adventure has its mouse buttons on other rows (portal/key_binds.h): a new key goes there beside the click the
        // row has. All three attack rows are written, so that its versions before and after that read the same.
        const std::string* own = !found_.empty() && !found_[0].exe.empty() ? SpyroRow(spyro, k.cvar) : nullptr;
        if (own && attacks) {
          std::string value = it == saved.end() ? *own : it->second;
          if (it != saved.end() && !only_spyro) value = JoinKeys(binds::Part(it->second, false), binds::Part(*own, true));
          WriteIntoGame(0, kKeyBindingCategory, k.cvar, "string", value, not_saved);
        }
        if (it == saved.end()) continue;  // an empty one too: its only click went to another row
        for (size_t i = own ? 1 : 0; i < found_.size(); ++i) {
          if (!found_[i].exe.empty()) WriteIntoGame(i, kKeyBindingCategory, k.cvar, "string", it->second, not_saved);
        }
        HubLog("keyboard page: " + std::string(k.cvar) + " = " + it->second + " for every game");
      }
      SaveSharedGraphics(saved, not_saved);
    }
    // "Problem melden": the report on the desktop, shown in Explorer.
    const std::string action = hub_screen_.TakeAction();
    if (action == "choose_games_dir") {
      folder_for_data_ = false;
      folder_browser_.SetForData(false);
      folder_browser_.Open(GamesFolderChosen() ? GamesFolder() : std::filesystem::path());
    }
    if (action == "choose_data_dir") {
      folder_for_data_ = true;
      folder_browser_.SetForData(true);
      folder_browser_.Open(SkylandersDir().parent_path());
    }
    if (action == "portable_data" && !data_move_.running()) TogglePortableData();
    if (action == "check_updates") StartUpdateCheck(true);
    // "Meine Daten exportieren / importieren" (data_transfer.h, #40): the export onto the desktop,
    // the import from the file picked in the browser.
    if (action == "export_data" && !data_transfer_.running()) {
      data_transfer_.StartExport(found_, german_);
      hub_screen_.ShowMessage(german_ ? "Exportiere ..." : T("Exporting ..."));
    }
    // "Share one game's saves" (#161): the game and the figures picked first (DrawExportGame); each
    // game's saves counted once here, not every frame.
    if (action == "export_game" && !data_transfer_.running()) {
      export_game_saves_.assign(AllGames().size(), -1);
      for (size_t i = 0; i < AllGames().size() && i < found_.size(); ++i) {
        if (found_[i].exe.empty()) continue;
        int saves = 0;
        for (const SaveSlot& slot : ListSaves(ActiveProfile(), found_[i].exe)) saves += slot.options ? 0 : 1;
        export_game_saves_[i] = saves;
      }
      export_game_row_ = 0;
      export_game_figures_ = false;
      ask_export_game_ = true;
    }
    if (action == "import_data" && !data_transfer_.running()) {
      browse_for_language_ = false;
      browser_.SetForLanguage(false);
      browser_.SetForBackup(true);
      browser_.Open(ExportFolder());  // where the export goes
    }  // DrawToast shows it and what it finds
    if (action == "report_problem") {
      std::string error;
      const std::filesystem::path report = WriteProblemReport(found_, launcher_dir_, german_, error);
      if (report.empty()) {
        hub_screen_.ShowMessage(error);
      } else {
        hub_screen_.ShowMessage((german_ ? "Auf dem Desktop: " : T("On the desktop: ")) + PathUtf8(report.filename()));
        OpenInFileManager(report, true);
      }
    }
    return true;
  }
  if (settings_.is_open()) {
    const GameFontScope font{int(settings_game_)};
    settings_.Draw(width, height);
    if (language_label_pending_) language_label_pending_ = !LanguageLabel();
    // What was saved shows on the card at once.
    // The loader kept the values from before the save: the next look at the settings reads them
    // again, or the screen showed the old ones and the change seemed lost (#19; the owner too:
    // "Nativ" and "HD" were back although the file had the new values).
    bool saved = false;
    for (const auto& [cvar, value] : settings_.TakeSaved()) {
      found_[settings_game_].settings[cvar] = value;
      saved = true;
    }
    if (saved && settings_game_ < loaders_.size()) loaders_[settings_game_] = SettingsLoader();
    // "Grafik-Cache leeren" (game_settings.cpp): the game's shaders in the data folder, and in its old
    // folder in Documents for a game from before the move; it builds them again on its next start.
    const std::string game_action = settings_.TakeAction();
    // The launcher's rows about this game (hub_settings.h OneGameRows).
    if (game_action == "import_im_figures" && !figure_import_.running()) {
      folder_for_data_ = false;
      folder_browser_.SetForData(false);
      folder_browser_.SetForFigures(true);
      folder_browser_.Open();
    }
    if (game_action == "im_language") AskLanguage({});  // the language first, then the PS3 disc
    if (game_action == "sc_language") AskLanguage({}, true);  // the language first, then the other 360 disc
    if (game_action == "sc_wiiu" || game_action == "im_wiiu") AskWiiu(game_action == "sc_wiiu");  // the Wii U game, or take out
    if (game_action == "import_sc_update") AskUpdate(1);  // the package, or take out
    if (game_action == "import_im_update") AskUpdate(2);
    if (game_action == "check_game_files" && settings_game_ < found_.size()) CheckFiles();
    // "Try the plain picture" (game_settings.cpp): the usual start, once with the console's picture.
    if (game_action == "plain_picture" && settings_game_ < found_.size()) {
      if (GameRuns(found_[settings_game_])) {
        settings_.ShowMessage(german_ ? "Das Spiel l\xC3\xA4uft schon: Beende es zuerst"
                                      : T("The game is already running: close it first"));
      } else {
        // An update can wait: the wrong picture is in this version.
        if (settings_game_ < update_put_off_.size()) update_put_off_[settings_game_] = true;
        error_.clear();
        once_args_ = {"--plain_picture=true"};
        Start(settings_game_);
        once_args_.clear();
        if (!started_ && !error_.empty()) settings_.ShowMessage(error_, NoticeKind::kBad);
      }
    }
    if (game_action == "reset_shader_cache" && settings_game_ < found_.size()) {
      const std::filesystem::path exe = found_[settings_game_].exe;
      std::error_code ec;
      uintmax_t removed = 0;
      const std::filesystem::path folder = SkylandersDir() / GameFolderName(exe);
      for (const std::filesystem::path& dir : {folder / "cache" / "shaders",
                                               (std::filesystem::path(folder) += " Update") / "cache" / "shaders",
                                               DocumentsDir() / UserDataName(exe) / "cache" / "shaders"}) {
        const uintmax_t n = std::filesystem::remove_all(dir, ec);
        if (!ec && n != static_cast<uintmax_t>(-1)) removed += n;
      }
      HubLog("shader cache: " + UserDataName(exe) + ", " + std::to_string(removed) + " entries deleted");
      settings_.ShowMessage(removed ? (german_ ? "Grafik-Cache geleert: Der n\xC3\xA4" "chste Start baut ihn neu"
                                               : T("Graphics cache cleared: the next start builds it again"))
                                    : (german_ ? "Der Grafik-Cache ist schon leer" : T("The graphics cache is empty already")));
    }
    return true;
  }
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("launcher", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);

  // Background (#78; the owner 2026-11-13: the drawn sky out, a picture from the game): the chosen
  // card's dashboard picture from the player's disc, as the other screens have it, faded over.
  DrawStartBackdrop(dl, width, height);

  // The profile the games start with at the top right, the title in the middle (left of the profile
  // and the controllers when the window is narrow): the Skylanders logo from Spyro's Adventure's disc
  // with our banner, or the lettering drawn from shapes without it.
  const bool profile_clicked = DrawProfileBadge(width, u);
  // The messages' place: the top left corner, as wide as the title leaves it, at least enough for a few words a line.
  notice_y_ = 26 * u;
  notice_most_ = std::max(300 * u, TitlePlateCenter(bold_, width, badge_left_, u) - TitlePlateHalf(bold_, u) - 48 * u);
  DrawUpdateAll(width, u);  // "Alle aktualisieren", while there are updates
  const float title_cx = TitlePlateCenter(bold_, width, badge_left_, u);
  if (!DrawTitleLogo(dl, bold_, background_art_.empty() ? std::filesystem::path() : background_art_[0], title_cx, u)) {
    DrawTitlePlate(dl, bold_, title_cx, u);
  }

  // The cards: six in a row, or three in two rows on a narrow window.
  const size_t n = found_.size();
  const bool two_rows = false;  // one long row, also in a narrow window: the cards get smaller (the owner, #78)
  const size_t per_row = two_rows ? 3 : n;
  const float gap = 22 * u;
  const float area_w = width - 96 * u;
  float card_w = std::min((area_w - gap * (per_row - 1)) / per_row, 300 * u);
  float card_h = two_rows ? card_w * 1.25f : card_w * 1.9f;
  // On a window wider than 16:9 (ultrawide) or a tall one the width alone would make the cards
  // taller than the room between the title plate and the bar at the bottom; there the height
  // decides, the cards keep their shape. Each card's badge reaches below it (the gap in between).
  // Under them the places, but for picking the game to host.
  const float places_h = coop_host_pick_ ? 0.0f : 122 * u;
  const float area_top = 180 * u, area_bottom = height - 136 * u - places_h;
  const float row_gap = two_rows ? gap + 26 * u : 0.0f;
  const float room_h = (area_bottom - area_top - row_gap) / (two_rows ? 2.0f : 1.0f);
  if (room_h > 0 && card_h > room_h) {
    card_w *= room_h / card_h;
    card_h = room_h;
  }
  const float rows_h = two_rows ? 2 * card_h + row_gap : card_h;
  const float x0 = (width - (card_w * per_row + gap * (per_row - 1))) * 0.5f;
  const float y0 = area_top + (area_bottom - area_top - rows_h) * 0.5f;

  // Input: d-pad, stick, arrows; A / Enter starts, B / Escape closes.
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  const bool up = pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp);
  const bool down = pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown);
  // Up from the (top row of) cards: the top bar, the controllers and the profile, so a pad reaches
  // them too (the owner, 2026-10-25: only the mouse could); left / right between the two, A opens,
  // B or down goes back to the cards.
  const bool any_pad = AnyControllerConnected();
  const bool on_top = top_focus_ >= 0;
  const std::vector<Place> places = coop_host_pick_ ? std::vector<Place>() : Places();
  place_ = std::min(place_, int(places.size()) - 1);
  const bool on_places = place_ >= 0;
  if (on_places) {
    const int count = int(places.size());
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
      place_ = (place_ + count - 1) % count;
    }
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
      place_ = (place_ + 1) % count;
    }
    if (up) {
      place_ = -1;
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
               ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false)) {
      OpenPlace(places[size_t(place_)]);
    }
  } else if (on_top) {
    // Left to right: the controllers (0, with one), the profile (1).
    std::vector<int> order;
    if (any_pad) order.push_back(0);
    order.push_back(1);
    size_t at = size_t(std::find(order.begin(), order.end(), top_focus_) - order.begin());
    if (at >= order.size()) at = order.size() - 1;
    if ((pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) &&
        at > 0) {
      --at;
    }
    if ((pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) &&
        at + 1 < order.size()) {
      ++at;
    }
    top_focus_ = order[at];
    if (down) top_focus_ = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false)) {
      if (top_focus_ == 0) {
        OpenHubSettings(kHubControllerPage);
      } else {
        profiles_screen_.Open(&found_);
      }
    }
  } else if (up && (!two_rows || selected_ < per_row)) {
    top_focus_ = any_pad ? 0 : 1;
  } else if (down && !places.empty()) {
    // The place under the chosen card.
    place_ = n > 1 ? int((selected_ * (places.size() - 1) + (n - 1) / 2) / (n - 1)) : 0;
  }
  if (n && !on_top && !on_places && top_focus_ < 0 && place_ < 0) {
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
      selected_ = (selected_ + n - 1) % n;
    }
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
      selected_ = (selected_ + 1) % n;
    }
    if (two_rows && (up || down)) {
      selected_ = (selected_ + per_row) % n;
    }
  }
  for (size_t i = 0; i < n; ++i) {
    const size_t row = i / per_row, col = i % per_row;
    const float x = x0 + col * (card_w + gap), y = y0 + row * (card_h + row_gap);
    const bool hovered = io.MousePos.x >= x && io.MousePos.x < x + card_w && io.MousePos.y >= y &&
                         io.MousePos.y < y + card_h;
    if (hovered && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
      selected_ = i;
      top_focus_ = place_ = -1;
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      if (selected_ == i && coop_host_pick_) {
        HostGame(i);
      } else if (selected_ == i) {
        Start(i);
      }
      selected_ = i;
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      selected_ = i;
      OpenSettings(i);
    }
    if (lift_.size() != n) lift_.assign(n, 0.0f);
    // The chosen card looks chosen (lifted, framed, its button shown) only while the focus is on the
    // cards: with the top bar's controller or profile button focused, two things looked selected and
    // it wasn't clear what A presses (#59).
    const bool card_focused = i == selected_ && top_focus_ < 0 && place_ < 0;
    const float target = card_focused ? 1.0f : 0.0f;
    lift_[i] = hub_.animations ? lift_[i] + (target - lift_[i]) * std::min(1.0f, io.DeltaTime * 12.0f) : target;
    DrawCard(i, x, y - lift_[i] * 12 * u, card_w, card_h, card_focused);
  }
  if (!places.empty()) {
    if (const int hit = DrawPlaces(width, area_bottom + 14 * u, height - 124 * u, u); hit >= 0) OpenPlace(places[size_t(hit)]);
  }
  if (!on_top && !on_places && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
                  ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false))) {
    if (coop_host_pick_) {
      HostGame(selected_);
    } else {
      Start(selected_);
    }
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
    OpenSettings(selected_);
  }
  // Start / F: the figure library (figures_ui.h).
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_F, false)) {
    figures_screen_.Configure(hub_.figures_only_mine, hub_.figures_marks, hub_.figures_progress, hub_.figures_edit);
    figures_screen_.Open(FiguresDir(), &found_);
  }
  // LB / Q: the launcher's own settings (hub_settings.h); a click on a pad at the top: their
  // "Controller" page.
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false)) {
    OpenHubSettings(0);
  } else if (pad_clicked_) {
    OpenHubSettings(kHubControllerPage);
  }
  // R3 / 3: the 3DS games (ds3_ui.h).
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadR3, false) || ImGui::IsKeyPressed(ImGuiKey_3, false)) {
    ds3_screen_.Open();
  }
  // RB / E: the chosen game's achievements (achievements_ui.h).
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false)) {
    achievements_screen_.Open(selected_, &found_);
  }
  // RT / S: the chosen game's saves and their copies (saves_ui.h).
  if ((ImGui::IsKeyPressed(ImGuiKey_GamepadR2, false) || ImGui::IsKeyPressed(ImGuiKey_S, false)) &&
      selected_ < found_.size() && !found_[selected_].exe.empty()) {
    saves_screen_.Open(selected_, found_[selected_].exe, GameBackground(selected_));
  }
  // L3 / C or its place: play together online (coop_ui.h), when the co-op add-on is installed.
  if (!coop_host_pick_ && (ImGui::IsKeyPressed(ImGuiKey_GamepadL3, false) || ImGui::IsKeyPressed(ImGuiKey_C, false))) {
    OpenCoop();
  }
  // Back / P: the profiles (profiles_ui.h).
  if (profile_clicked || ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false) || ImGui::IsKeyPressed(ImGuiKey_P, false)) {
    profiles_screen_.Open(&found_);
  }
  // X / D: the owner's own disc (an ISO or an unpacked folder) for a game, recognised and unpacked
  // into its rom folder.
  if (!import_.running() &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) || ImGui::IsKeyPressed(ImGuiKey_D, false))) {
    ChooseDisc();
  }
  // O: the Windows dialog for a folder with an unpacked disc (dropping one on the window works too).
  if (!import_.running() && ImGui::IsKeyPressed(ImGuiKey_O, false) && !UnpackingUpdate()) {
    std::filesystem::path folder;
    if (DiscImport::PickFolder(folder, german_)) AddDisc(folder);
  }
  // The disc being set up, or what came of it, and a message (a game that didn't start, an update): DrawNotice below.
  const DiscImport::Phase phase = import_.phase();  // UpdateImport follows it
  const bool import_shown =
      import_.running() || (phase != DiscImport::Phase::kIdle && ImGui::GetTime() < import_shown_until_);
  const bool error_shown = !error_.empty() && ImGui::GetTime() < error_until_;
  // No game ready yet (the first start): say how to set one up, a click opens the browser too. In the messages' corner
  // (the owner, 2026-12-23: as a bar between the title and the cards it lay on both).
  if (!import_shown && !error_shown) {
    bool any_ready = false, checking = false;
    for (const Found& g : found_) {
      if (g.exe.empty()) continue;
      const DiscState state = g.disc.load();
      any_ready = any_ready || state == DiscState::kMatches;
      checking = checking || state == DiscState::kChecking;
    }
    if (!any_ready && !checking && !import_.running()) {
      const char* title = german_ ? "Noch keine Disc eingelesen" : T("No disc set up yet");
      const char* what = german_ ? "ISO oder Ordner w\xC3\xA4hlen" : T("Choose an ISO or a folder");
      const float hs = 18 * u, text_x = 64 * u;
      const float hint_w = HintGlyphWidth(bold_, hs, "X", "D") + hs * 0.4f + TextWidth(bold_, hs, what);
      const float bw = text_x + std::max(TextWidth(bold_, 20 * u, title), hint_w) + 28 * u, bh = 94 * u;
      const ImVec2 a{36 * u, notice_y_}, b{a.x + bw, a.y + bh};
      const bool over = io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y && io.MousePos.y < b.y;
      DrawStonePanel(dl, a, b, 0.55f * u);
      DrawNoticeSymbol(dl, NoticeKind::kInfo, {a.x + 38 * u, a.y + 31 * u}, 14 * u);
      Text(dl, bold_, 20 * u, {a.x + text_x, a.y + 20 * u}, kGold, title);
      Hint(dl, bold_, hs, {a.x + text_x, a.y + 51 * u}, "X", Rgba(50, 120, 220), what, "D");
      if (over) dl->AddLine({a.x + text_x, a.y + 76 * u}, {a.x + text_x + hint_w, a.y + 76 * u}, kGold, 1.5f * u);
      if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ChooseDisc();
      notice_y_ = b.y + 4 * u;
    }
  }
  // The chosen game's settings are read ahead (the game takes a few seconds to name them).
  if (selected_ < loaders_.size() && !found_[selected_].exe.empty() && !loaders_[selected_].started()) {
    loaders_[selected_].Start(found_[selected_], AllGames()[selected_].key);
  }
  // B / Escape: quit (asks first), or while a disc is being set up, stop that: the first press
  // asks, a second one within a few seconds stops it (an 8 GB unpack is easy to start by mistake).
  bool back = ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
  if (back && coop_host_pick_) {  // picking the game to host: back, not quit
    coop_host_pick_ = false;
    coop_screen_.OpenTogether(selected_ < found_.size() ? GameBackground(selected_) : std::filesystem::path());
    back = false;
  }
  if (back && (on_top || on_places)) {  // from the top bar or the places: back to the cards, not quit
    top_focus_ = place_ = -1;
    back = false;
  }
  const bool quit = back && !import_.running();
  if (back && import_.running()) {
    if (ImGui::GetTime() < cancel_import_until_) {
      import_.Cancel();
      cancel_import_until_ = 0;
    } else {
      cancel_import_until_ = ImGui::GetTime() + 4.0;
    }
  }
  if (!import_.running()) cancel_import_until_ = 0;

  // The figure folder and the hints at the bottom.
  // The folder as Windows names it when it is the usual one, else its path (coreoflight.ini).
  std::string folder = german_ ? "Dokumente\\Skylanders\\Figures" : T("Documents\\Skylanders\\Figures");
  {
    const std::filesystem::path usual = SkylandersDir() / "Figures";
    if (FiguresDir() != usual) {
      const std::u8string u8 = FiguresDir().u8string();
      folder = std::string(u8.begin(), u8.end());
    }
  }
  char figures[600];
  if (IsMainProfile(ActiveProfile())) {
    std::snprintf(figures, sizeof(figures), german_ ? "%d Figuren im Ordner %s" : T("%d figures in %s"), figures_,
                  folder.c_str());
  } else {
    std::snprintf(figures, sizeof(figures), german_ ? "%d Figuren im Profil %s" : T("%d figures in the profile %s"),
                  figures_, ActiveProfile().name.c_str());
  }
  // The figure count line that was here went (the owner: nobody needs it there, #25).
  (void)figures;
  // The bar at the bottom (#78): the buttons, the launcher's version at its right end (#22).
  const float bar_l = 40 * u, bar_r = width - 40 * u, bar_t = height - 112 * u, bar_b = height - 36 * u;
  DrawBottomBar(dl, {bar_l, bar_t}, {bar_r, bar_b}, u);
  // The launcher's version and the credit for the look (#78, CC BY 4.0), small in the corner under the bar
  // (the owner, 2026-11-13: they needn't be that big), so the bar has room for the buttons alone.
  const std::string corner =
      std::string("Core of Light " COREOFLIGHT_VERSION) + "  \xC2\xB7  Design: morpheus284 (CC BY 4.0)";
  const float corner_size = 12.5f * u;
  Text(dl, regular_, corner_size, {bar_r - 12 * u - TextWidth(regular_, corner_size, corner.c_str()), bar_b + 10 * u},
       Rgba(170, 190, 225, 190), corner.c_str());
  // While a game writes its pictures (UpdatePictureExport), a note above the bar's right end: the
  // game runs for it in the background, and should its window show for a moment, it isn't a pop-up
  // to close (a colleague did, 2026-10-23).
  if (pictures_process_ && pictures_game_ < AllGames().size() && !import_shown && !error_shown) {
    const Game& game = AllGames()[pictures_game_];
    const std::string note =
        german_ ? std::string(game.name_de) + ": Bilder werden von der Disc gelesen. L\xC3\xA4uft im Hintergrund und endet von selbst."
                : std::string(game.name_en) + T(": reading its pictures from the disc. Runs in the background and ends by itself.");
    // At the top left, left of the title (the cards' medallions sit above the bar), under the
    // "update all" pill, wrapped to the room there.
    const float size = 17 * u;
    const float x = 40 * u, y = 108 * u;
    const float room = std::max(260 * u, TitlePlateCenter(bold_, width, badge_left_, u) - TitlePlateHalf(bold_, u) - x - 20 * u);
    const float wrap = std::min(TextWidth(regular_, size, note.c_str()), room - 50 * u);
    const float th = regular_->CalcTextSizeA(size, FLT_MAX, wrap, note.c_str()).y;
    dl->AddRectFilled({x, y}, {x + wrap + 50 * u, y + th + 14 * u}, Rgba(24, 30, 70, 230), 16 * u);
    const ImVec2 c{x + 22 * u, y + 7 * u + size * 0.6f};
    const float a0 = float(ImGui::GetTime()) * 5.0f;
    dl->PathArcTo(c, 8 * u, a0, a0 + 4.2f, 24);
    dl->PathStroke(kGold, 0, 2.5f * u);
    Text(dl, regular_, size, {x + 38 * u, y + 7 * u}, kWhite, note.c_str(), wrap);
  }
  // In the middle, as on the other pages, by the row's width in the last frame.
  static float hint_width = 0;
  const float hint_left = std::max(bar_l + 28 * u, (bar_l + bar_r - hint_width) * 0.5f);
  float hx = hint_left;
  // Smaller when it doesn't fit the bar (handheld mode, a narrow window).
  static HintRowFit hint_row;
  const float hs = hint_row.Size(22 * u);
  const float hy = bar_t + (bar_b - bar_t - hs * 1.05f) * 0.5f;
  if (coop_host_pick_) {
    // Play together > Host: only what picks the game, and a banner over the cards.
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Gastgeber sein" : T("Host this game"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
    hint_row.End(hint_left, hx, hint_left + bar_r - bar_l - 56 * u);
    const char* banner = german_ ? "W\xC3\xA4hle das Spiel, das bei dir l\xC3\xA4uft" : T("Pick the game you host");
    const float bs = 24 * u, bw = TextWidth(bold_, bs, banner) + 60 * u;
    const ImVec2 ba{(width - bw) * 0.5f, 146 * u}, bb{ba.x + bw, ba.y + 44 * u};
    dl->AddRectFilled(ba, bb, Rgba(24, 30, 70, 235), 22 * u);
    dl->AddRect(ba, bb, kGold, 22 * u, 0, 2.0f * u);
    Text(dl, bold_, bs, {ba.x + 30 * u, ba.y + (44 * u - bs) * 0.5f - 2 * u}, kGold, banner);
  } else {
  // The places have their own round buttons; their old keys (Start, RB, RT, R3, L3, LB) still work.
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70),
            place_ >= 0 || top_focus_ >= 0 ? (german_ ? "\xC3\x96" "ffnen" : T("Open", "\xC3\x96" "ffnen")) : (german_ ? "Starten" : T("Play")));
  hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Spiel einstellen" : T("Game settings"), "Tab");
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220), german_ ? "Disc einlesen" : T("Add the disc"), "D");
  hx = Hint(dl, bold_, hs, {hx, hy}, "Back", Rgba(80, 90, 140), german_ ? "Profile" : T("Profiles"), "P");
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60),
            import_.running() ? (german_ ? "Einlesen abbrechen" : T("Stop")) : (german_ ? "Beenden" : T("Quit")));
  hint_row.End(hint_left, hx, hint_left + bar_r - bar_l - 56 * u);
  }
  hint_width = hx - hint_left - hs;  // without the gap behind the last one
  // A message in the corner. progress: a bar under the text when 0..1.
  auto notice = [&](const std::string& text, NoticeKind kind, float progress) {
    if (text.empty()) return;  // an import that has only begun
    notice_y_ = DrawNotice(dl, bold_, regular_, {36 * u, notice_y_}, false, notice_most_, u, kind, text, progress) + 4 * u;
  };
  // "B again" comes first: it waits for an answer.
  const bool asking = import_.running() && ImGui::GetTime() < cancel_import_until_;
  if (error_shown && !asking) {
    notice(error_, error_kind_, -1.0f);
  } else if (import_shown) {
    std::string text = import_.message();
    if (asking) {
      text = german_ ? "Noch einmal B: das Einlesen abbrechen (die Disc ist dann nicht eingerichtet)."
                     : T("B again: stop setting up the disc (it won't be set up then).");
    }
    const NoticeKind kind = asking                                ? NoticeKind::kInfo
                            : phase == DiscImport::Phase::kFailed || import_.damaged() ? NoticeKind::kBad
                            : phase == DiscImport::Phase::kDone   ? NoticeKind::kGood
                                                                  : NoticeKind::kBusy;
    notice(text, kind, phase == DiscImport::Phase::kUnpacking ? std::clamp(import_.progress(), 0.0f, 1.0f) : -1.0f);
  }
  // A new platinum trophy: a banner at the top, fading in and out.
  if (platinum_new_ >= 0 && size_t(platinum_new_) < AllGames().size() && ImGui::GetTime() < platinum_until_) {
    const float left_s = float(platinum_until_ - ImGui::GetTime());
    const float fade = std::clamp(std::min(left_s, 12.0f - left_s) * 2.0f, 0.0f, 1.0f);
    const Game& game = AllGames()[size_t(platinum_new_)];
    const std::string title = german_ ? "PLATIN-TROPH\xC3\x84" "E!" : T("PLATINUM TROPHY!");
    const std::string about = std::string(german_ ? game.name_de : game.name_en) +
                              (german_ ? ": alle Erfolge freigeschaltet" : T(": every achievement unlocked"));
    const float bw = std::max(TextWidth(bold_, 30 * u, title.c_str()), TextWidth(regular_, 20 * u, about.c_str())) +
                     130 * u;
    const ImVec2 a{(width - bw) * 0.5f, 26 * u}, b{a.x + bw, a.y + 92 * u};
    dl->AddRectFilled(a, b, Rgba(20, 26, 60, int(240 * fade)), 18 * u);
    dl->AddRect(a, b, Rgba(222, 232, 248, int(255 * fade)), 18 * u, 0, 2.5f * u);
    if (fade > 0.5f) {
      DrawPlatinumTrophy(dl, a.x + 52 * u, a.y + 46 * u, 62 * u, true);
      Text(dl, bold_, 30 * u, {a.x + 100 * u, a.y + 14 * u}, Rgba(222, 232, 248), title.c_str());
      Text(dl, regular_, 20 * u, {a.x + 100 * u, a.y + 54 * u}, kWhite, about.c_str());
    }
  }
  ImGui::End();
  if (quit) confirm_quit_ = true;
  return true;
}

}  // namespace coreoflight
