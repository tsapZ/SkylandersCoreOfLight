// The games' fonts in the launcher (game_font.h, game_font_files.h): which game's font a page has, what happens without a
// game or with a damaged file, and that a text is never drawn in two fonts. The fonts here are made up. Arguments: the
// launcher's fonts folder; then, to look at the real ones, pairs of a game key and its disc folder.

#include "game_font.h"
#include "game_font_files.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <new>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "imgui.h"

namespace {

namespace fs = std::filesystem;
using namespace coreoflight;

int g_failed = 0;

void Check(bool ok, const std::string& what) {
  if (ok) return;
  ++g_failed;
  std::printf("FAIL %s\n", what.c_str());
}

// Every letter as the same 6 x 10 block in rows 2 to 9 of its cell.
skylanders::GameFont MadeUp() {
  skylanders::GameFont font;
  font.size = 12;
  font.pages.push_back({8, 12, std::vector<uint8_t>(8 * 12, 0)});
  for (int y = 2; y < 10; ++y) {
    for (int x = 1; x < 6; ++x) font.pages[0].alpha[size_t(y * 8 + x)] = 255;
  }
  const auto add = [&](uint32_t c) {
    skylanders::GameFontGlyph g;
    g.codepoint = c;
    g.advance = 7;
    g.width = 6;
    g.height = 12;
    font.glyphs.push_back(g);
  };
  for (uint32_t c = ' '; c <= '~'; ++c) add(c);
  for (const uint32_t c : {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu}) add(c);
  return font;
}

constexpr const char* kKeys[] = {"ssa", "giants", "swapforce", "trapteam", "superchargers", "imaginators"};
constexpr int kGames = 6;

// The six games, those in `there` with a disc folder.
std::vector<FontDisc> Discs(const std::set<int>& there) {
  std::vector<FontDisc> discs;
  for (int i = 0; i < kGames; ++i) discs.push_back({kKeys[i], there.contains(i) ? fs::path("disc") / kKeys[i] : fs::path()});
  return discs;
}

// What was read and what was logged.
std::mutex g_mutex;
std::vector<std::string> g_read_keys, g_lines;

void Log(const std::string& line) { g_lines.push_back(line); }

skylanders::GameFonts Read(std::string_view key, const fs::path&) {
  const std::lock_guard lock(g_mutex);
  g_read_keys.emplace_back(key);
  const auto font = std::make_shared<skylanders::GameFont>(MadeUp());
  return {font, font};
}

skylanders::GameFonts ReadNothing(std::string_view key, const fs::path&) {
  const std::lock_guard lock(g_mutex);
  g_read_keys.emplace_back(key);
  return {};
}

// As a damaged archive that says it holds more than fits into memory.
skylanders::GameFonts ReadTooMuch(std::string_view, const fs::path&) { throw std::bad_alloc(); }

// Frames until every font asked for is there. `page`: the game whose page is drawn in them, -1 for the start screen alone.
void Frames(const char* setting, int last, int page = kEveryGame) {
  for (int i = 0; i < 2000; ++i) {
    ChooseGameFont(setting, last);
    { const GameFontScope font{page}; }
    if (i > 1 && !GameFontsLoading()) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  Check(false, "a font never came");
}

ImFont* OnPage(int page, ImFont* font, const char* text) {
  const GameFontScope scope{page};
  return FontFor(font, text);
}

void Choice() {
  const std::vector<FontDisc> all = Discs({0, 1, 2, 3, 4, 5}), none = Discs({});
  for (int i = 0; i < kGames; ++i) {
    const std::string key = kKeys[i];
    const std::vector<FontDisc> alone = Discs({i});
    Check(FontGame(kEveryGame, "auto", -1, alone) == i, key + " alone: the start screen, never played");
    Check(FontGame(kEveryGame, "auto", (i + 1) % kGames, alone) == i, key + " alone: the last played one is gone");
    Check(FontGame(kEveryGame, kKeys[(i + 2) % kGames], -1, alone) == i, key + " alone: the picked one is gone");
    for (int page = 0; page < kGames; ++page) {
      Check(FontGame(page, "auto", -1, alone) == (page == i ? i : -1), key + " alone: the page of " + kKeys[page]);
      Check(FontGame(page, "auto", i, all) == page && FontGame(page, kKeys[i], 0, all) == page, "a game's page keeps its font");
    }
    Check(FontGame(kEveryGame, "auto", i, all) == i, key + " played last");
    Check(FontGame(kEveryGame, kKeys[i], (i + 1) % kGames, all) == i, key + " picked");
    Check(FontGame(kEveryGame, "plain", i, all) == -1 && FontGame(i, "plain", i, all) == -1, "plain on every page");
    Check(FontGame(kEveryGame, "auto", i, none) == -1 && FontGame(i, kKeys[i], i, none) == -1, "no game installed");
  }
  Check(FontGame(kEveryGame, "auto", -1, Discs({2, 4})) == 2, "never played: the first installed");
  Check(FontGame(kEveryGame, "giants", 4, Discs({2, 4})) == 4, "the picked one is gone: the last played");
  Check(FontGame(kEveryGame, "something else", 4, all) == 4, "a setting nobody knows");
  Check(FontGame(kEveryGame, "auto", 9, {}) == -1, "no games at all");
}

// Real files cut short or full of nonsense, where each game's font is.
void Damaged() {
  const fs::path scratch = fs::temp_directory_path() / "coreoflight-game-font-test";
  std::error_code ec;
  fs::remove_all(scratch, ec);
  constexpr struct {
    const char *key, *file;
  } kFiles[] = {{"ssa", "textures/ltnob.fnt"},          {"ssa", "textures/ltnob.apk"},
                {"giants", "permanent/global.bld"},     {"giants", "permanent/bootstrap.bld"},
                {"trapteam", "permanent/global.bld"},   {"trapteam", "permanent/bootstrap.bld"},
                {"swapforce", "archives/essentialui.pak"}, {"superchargers", "archives/essentialui.pak"},
                {"imaginators", "archives/essentialui.pak"}};
  for (const char* what : {"", "x", "\x49\x47\x41\x1A\xFF\xFF\xFF\xFF"}) {
    for (const auto& [key, file] : kFiles) {
      const fs::path path = scratch / key / file;
      fs::create_directories(path.parent_path());
      std::ofstream out(path, std::ios::binary);
      for (int i = 0; i < 4000 && *what; ++i) out << what;
    }
    for (const char* key : kKeys) {
      const skylanders::GameFonts fonts = ReadGameFonts(key, scratch / key);
      Check(!fonts.title && !fonts.body, std::string("a damaged file of ") + key);
    }
  }
  fs::remove_all(scratch, ec);
  for (const char* key : kKeys) {
    const skylanders::GameFonts fonts = ReadGameFonts(key, scratch / "nowhere");
    Check(!fonts.title && !fonts.body, "a disc that isn't there");
  }
}

// A game's file cut at several places: refused, or read with every glyph inside its page, never worse.
void CutShort(const std::string& key, const fs::path& rom, const char* file) {
  std::ifstream in(rom / file, std::ios::binary);
  const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  if (bytes.empty()) return;
  const fs::path scratch = fs::temp_directory_path() / "coreoflight-game-font-test";
  fs::create_directories((scratch / file).parent_path());
  for (const size_t eighths : {1, 3, 5, 7}) {
    std::ofstream(scratch / file, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size() / 8 * eighths));
    const skylanders::GameFonts fonts = ReadGameFonts(key, scratch);
    Check(!fonts.body || IsUsableFont(*fonts.body), key + "'s file cut short");
  }
  std::error_code ec;
  fs::remove_all(scratch, ec);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  Check(IsUsableFont(MadeUp()), "a complete font");
  Check(CapHeight(MadeUp()) == 8.0f, "the H's height");
  skylanders::GameFont font = MadeUp();
  font.glyphs.pop_back();
  Check(!IsUsableFont(font), "without a sharp s");
  font = MadeUp();
  font.glyphs.front().x = 4;
  Check(!IsUsableFont(font), "a cell over the page's edge");
  font = MadeUp();
  font.glyphs.front().page = 1;
  Check(!IsUsableFont(font), "a page that isn't there");
  font = MadeUp();
  font.pages[0].alpha.pop_back();
  Check(!IsUsableFont(font), "a page cut short");
  font = MadeUp();
  font.size = 0;
  Check(!IsUsableFont(font), "no size");

  Choice();
  Damaged();

  // Dear ImGui as the launcher has it: a renderer that takes new characters while running.
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {1280, 720};
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  ImFont* const regular = io.Fonts->AddFontFromFileTTF((fs::path(argv[1]) / "NotoSans-Regular.ttf").string().c_str(), 32.0f);
  ImFont* const bold = io.Fonts->AddFontFromFileTTF((fs::path(argv[1]) / "NotoSans-Bold.ttf").string().c_str(), 32.0f);
  ImGui::NewFrame();
  const char* const words = "Spielst\xC3\xA4nde";

  Check(FontFor(bold, words) == bold && RowFont(regular, words) == regular, "before any game is known");

  // Only one game installed, each of the six.
  for (int i = 0; i < kGames; ++i) {
    g_read_keys.clear();
    g_lines.clear();
    SetGameFonts(Discs({}), regular, bold, Log, Read);  // the last round's fonts gone
    SetGameFonts(Discs({i}), regular, bold, Log, Read);
    Check(g_read_keys.empty(), "nothing is read before a page wants it");
    Frames("auto", -1);
    ImFont* const own = FontFor(bold, words);
    Check(own != bold, std::string(kKeys[i]) + " alone: its font on the start screen");
    Check(RowFont(regular, words) != regular && RowFont(regular, words) != own, "its other one for rows");
    Check(FontFor(regular, words) == regular, "text that explains stays");
    for (int page = 0; page < kGames; ++page) {
      Check(OnPage(page, bold, words) == (page == i ? own : bold), std::string("the page of ") + kKeys[page]);
    }
    Check(g_read_keys == std::vector<std::string>{kKeys[i]} && g_lines.size() == 1, "read once, one line");
    // A whole text in one font.
    Check(OnPage(i, bold, "Datei \xE2\x80\x9Eneu\xE2\x80\x9C") == bold, "a character it lacks: the whole text in the usual font");
    Check(OnPage(i, bold, "\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD & Max") == bold, "a Cyrillic name");
    Check(OnPage(i, bold, "two\nlines") == own && OnPage(i, bold, "") == own, "a line break is no character");
    Check(own->CalcTextSizeA(24, FLT_MAX, 0, words).x > 40, "it has a width");
  }

  // All six: every page its own, the start screen the last played one, whatever page is open.
  SetGameFonts(Discs({}), regular, bold, Log, Read);
  SetGameFonts(Discs({0, 1, 2, 3, 4, 5}), regular, bold, Log, Read);
  g_read_keys.clear();
  Frames("auto", 4);
  Check(g_read_keys == std::vector<std::string>{"superchargers"}, "only the last played one's is read at the start");
  std::set<ImFont*> faces;
  for (int i = 0; i < kGames; ++i) {
    Frames("auto", 4, i);
    faces.insert(OnPage(i, bold, words));
  }
  Check(faces.size() == kGames && !faces.contains(bold), "six games, six fonts");
  Check(FontFor(bold, words) == OnPage(4, bold, words), "the start screen: the last played game's");
  {
    const GameFontScope giants{1};
    ImFont* const own = FontFor(bold, words);
    { const GameFontScope tab{kSamePage}; Check(FontFor(bold, words) == own, "a tab without a game: the page's"); }
    { const GameFontScope tab{kEveryGame}; Check(FontFor(bold, words) == OnPage(4, bold, words), "the tab of every game"); }
    { const GameFontScope tab{2}; Check(FontFor(bold, words) == OnPage(2, bold, words), "another game's tab"); }
    Check(FontFor(bold, words) == own, "and the page's again");
  }
  Frames("giants", 4);
  Check(FontFor(bold, words) == OnPage(1, bold, words) && OnPage(3, bold, words) != OnPage(1, bold, words), "one picked");
  Frames("plain", 4);
  Check(FontFor(bold, words) == bold && OnPage(3, bold, words) == bold && RowFont(regular, words) == regular, "plain");
  Frames("auto", 2);
  SetGameFonts(Discs({0, 1, 3, 4, 5}), regular, bold, Log, Read);  // Swap Force uninstalled while its font was in use
  Frames("auto", 2);
  Check(OnPage(2, bold, words) == bold && FontFor(bold, words) == OnPage(0, bold, words), "a game that went");
  Check(g_read_keys.size() == kGames, "each read once");

  // Nothing usable in the files: the usual font, one line without a path, also when the games are looked for again.
  SetGameFonts(Discs({}), regular, bold, Log, ReadNothing);
  g_lines.clear();
  for (int again = 0; again < 3; ++again) {
    SetGameFonts(Discs({3}), regular, bold, Log, ReadNothing);
    Frames("auto", 3, 3);
    Check(FontFor(bold, words) == bold && OnPage(3, bold, words) == bold && RowFont(regular, words) == regular, "a damaged file");
  }
  Check(g_lines.size() == 1 && g_lines.front().find("disc") == std::string::npos, "one line, no path");
  SetGameFonts(Discs({}), regular, bold, Log, ReadTooMuch);
  SetGameFonts(Discs({3}), regular, bold, Log, ReadTooMuch);
  Frames("auto", 3, 3);
  Check(FontFor(bold, words) == bold && OnPage(3, bold, words) == bold, "a file that can't be read into memory");
  SetGameFonts(Discs({3}), regular, bold, Log, Read);  // its disc was read in again
  Frames("auto", 3);
  Check(FontFor(bold, words) != bold, "and there once the file is");
  SetGameFonts(Discs({}), regular, bold, Log, Read);
  Frames("auto", -1);
  Check(FontFor(bold, words) == bold && RowFont(regular, words) == regular, "no game installed");

  // The real ones: the launcher's German words must keep their places.
  std::vector<FontDisc> real;
  for (int i = 2; i + 1 < argc; i += 2) real.push_back({argv[i], argv[i + 1]});
  if (!real.empty()) {
    SetGameFonts(real, regular, bold, [](const std::string& line) { std::printf("%s\n", line.c_str()); });
    constexpr const char* kWords[] = {"Figuren", "Spielmodus", "Zusammen spielen", "Erfolge", "Spielst\xC3\xA4nde", "3DS-Spiele",
                                      "Einstellungen", "Spielen", "Installieren", "Disc einlesen", "Alle aktualisieren", "Sp\xC3\xA4ter",
                                      "Zur\xC3\xBC" "ck", "Abbrechen", "Speichern", "Bild und Grafik", "Steuerung", "Aufl\xC3\xB6sungsskala"};
    for (int i = 0; i < int(real.size()); ++i) {
      Frames("auto", 0, i);
      const GameFontScope page{i};
      float narrow = 9, wide = 0, places = 0;
      const char *narrowest = "", *widest = "";
      for (const char* word : kWords) {
        ImFont* const own = FontFor(bold, word);
        Check(own != bold, real[size_t(i)].key + " has every letter of " + word);
        const float w = own->CalcTextSizeA(18, FLT_MAX, 0, word).x, share = w / bold->CalcTextSizeA(18, FLT_MAX, 0, word).x;
        if (share < narrow) narrow = share, narrowest = word;
        if (share > wide) wide = share, widest = word;
        if (word == kWords[2]) places = w;
      }
      std::printf("%-13s widths %.2f (%s) to %.2f (%s) of the usual font's, \"Zusammen spielen\" %.0f of 158\n",
                  real[size_t(i)].key.c_str(), narrow, narrowest, wide, widest, places);
      Check(wide < 1.15f, real[size_t(i)].key + "'s words are too wide");
      Check(places <= 158, "the widest word under the start screen's symbols shrinks");  // LauncherUi::DrawPlaces at 1280
      for (const char* file : {"archives/essentialui.pak", "permanent/bootstrap.bld", "textures/ltnob.apk"}) {
        CutShort(real[size_t(i)].key, real[size_t(i)].rom, file);
      }
    }
  }

  ImGui::DestroyContext();
  if (!g_failed) std::printf("game_font: all passed\n");
  return g_failed ? 1 : 0;
}
