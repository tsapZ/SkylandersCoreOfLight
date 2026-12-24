// Which of a game's fonts the launcher takes (game_font_files.h). The font here is made up; with a game key and its disc
// folder as arguments the real one is read too: coreoflight_game_font_test trapteam <disc folder>.

#include "game_font_files.h"

#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <string>

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
  if (ok) return;
  ++g_failed;
  std::printf("FAIL %s\n", what);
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

}  // namespace

int main(int argc, char** argv) {
  using coreoflight::CapHeight;
  using coreoflight::IsUsableFont;
  using coreoflight::ReadGameFonts;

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

  const std::filesystem::path nowhere = std::filesystem::temp_directory_path() / "coreoflight-no-such-disc";
  for (const char* key : {"ssa", "giants", "swapforce", "trapteam"}) {
    const skylanders::GameFonts none = ReadGameFonts(key, nowhere);
    Check(!none.title && !none.body, "a disc that isn't there");
  }
  if (argc == 3) {
    const skylanders::GameFonts real = ReadGameFonts(argv[1], argv[2]);
    Check(real.title && real.body, argv[1]);
    for (const auto& f : {real.title, real.body}) {
      if (f) std::printf("%s: size %.0f, capitals %.0f, baseline %.0f, %d characters\n", argv[1], f->size, CapHeight(*f), f->ascent, int(f->glyphs.size()));
    }
  }
  if (!g_failed) std::printf("game_font: all passed\n");
  return g_failed ? 1 : 0;
}
