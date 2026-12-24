// The system's fonts behind the launcher's one (name_font.h), with Dear ImGui's own atlas and no window. Argument: the
// launcher's fonts folder. What the system itself has is only printed, but for Windows' Japanese font when it is there.

#include "name_font.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "imgui.h"

namespace {

namespace fs = std::filesystem;
using coreoflight::AddNameFallback;
using coreoflight::FontLineInEms;

int g_failed = 0;

void Check(bool ok, const char* what) {
  if (ok) return;
  ++g_failed;
  std::printf("FAIL %s\n", what);
}

std::vector<uint8_t> Bytes(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void Write(const fs::path& path, const std::vector<uint8_t>& bytes) {
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}

// Dear ImGui as the launcher has it: a renderer that takes new characters while running.
class Atlas {
 public:
  explicit Atlas(const fs::path& file) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280, 720};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    font = file.empty() ? io.Fonts->AddFontDefault() : io.Fonts->AddFontFromFileTTF(file.string().c_str(), 32.0f);
  }
  ~Atlas() { ImGui::DestroyContext(); }
  // The character at 24 pixels, or null when no font has it.
  const ImFontGlyph* Glyph(ImWchar c) {
    if (!started_) ImGui::NewFrame();
    started_ = true;
    return font->GetFontBaked(24.0f)->FindGlyphNoFallback(c);
  }
  ImFont* font = nullptr;

 private:
  bool started_ = false;
};

double Ms(std::chrono::steady_clock::time_point since) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

#ifdef _WIN32
constexpr const char* kFirst = "YuGothM.ttc";
constexpr const char* kSecond = "msgothic.ttc";
#else
constexpr const char* kFirst = "NotoSansCJK-Regular.ttc";
constexpr const char* kSecond = "DroidSansFallbackFull.ttf";
#endif

constexpr ImWchar kCyrillic = 0x0418, kKatakana = 0x30B5;

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const fs::path noto = fs::path(argv[1]) / "NotoSans-Regular.ttf";
  const std::vector<uint8_t> good = Bytes(noto);
  IMGUI_CHECKVERSION();

  // Which files are taken at all.
  Check(FontLineInEms(good) > 1.3f && FontLineInEms(good) < 1.4f, "Noto Sans' line");
  Check(FontLineInEms({}) == 0, "no bytes");
  for (const size_t length : {size_t(3), size_t(12), size_t(200), good.size() / 2}) {
    Check(FontLineInEms({good.data(), length}) == 0, "a font cut short");
  }
  Check(FontLineInEms(std::vector<uint8_t>(5000, 'x')) == 0, "not a font");
  std::vector<uint8_t> collection(16, 0xFF);
  collection[0] = collection[1] = 't', collection[2] = 'c', collection[3] = 'f';
  Check(FontLineInEms(collection) == 0, "a collection that points nowhere");
  std::vector<uint8_t> cff2 = good;  // its outlines under a name Dear ImGui doesn't know
  for (size_t i = 12; i + 4 <= 12 + 16 * 40; i += 16) {
    if (std::string(cff2.begin() + long(i), cff2.begin() + long(i) + 4) == "glyf") cff2[i] = 'X';
  }
  Check(FontLineInEms(cff2) == 0, "outlines that can't be drawn");

  const fs::path scratch = fs::temp_directory_path() / "coreoflight-name-font-test";
  fs::remove_all(scratch);
  fs::create_directories(scratch / "fonts");

  // Dear ImGui's built-in font has no Cyrillic; the first file here is damaged, the second is Noto Sans.
  Write(scratch / "fonts" / kFirst, std::vector<uint8_t>(good.begin(), good.begin() + long(good.size() / 2)));
  Write(scratch / "fonts" / kSecond, good);
  {
    Atlas atlas{fs::path()};
    Check(!atlas.Glyph(kCyrillic), "the built-in font has no Cyrillic");
  }
  {
    static int lines = 0;
    Atlas atlas{fs::path()};
    AddNameFallback(atlas.font, false, {scratch / "nowhere", scratch / "fonts"}, [](const std::string&) { ++lines; });
    Check(atlas.Glyph('A') != nullptr, "the usual letters");
    Check(lines == 0, "no font is opened for them");
    const ImFontGlyph* glyph = atlas.Glyph(kCyrillic);
    Check(glyph && glyph->Visible && glyph->AdvanceX > 8 && glyph->AdvanceX < 24, "Cyrillic from the second file");
    Check(lines == 1, "one font is opened");
    Check(!atlas.Glyph(kKatakana), "what no font has stays missing");
  }
  for (const fs::path& folder : {scratch / "nowhere", scratch}) {
    Atlas atlas{noto};
    AddNameFallback(atlas.font, true, {folder});
    Check(atlas.Glyph('A') && !atlas.Glyph(kKatakana), "without any font there");
  }
  std::error_code ec;
  fs::remove_all(scratch, ec);

  // This system's own fonts, behind the font the launcher takes here.
  fs::path usual = noto;
#ifdef _WIN32
  for (const fs::path& folder : coreoflight::SystemFontFolders()) {
    if (fs::exists(folder / "segoeui.ttf", ec)) usual = folder / "segoeui.ttf";
  }
#endif
  constexpr struct {
    const char* what;
    ImWchar c;
  } kSigns[] = {{"Cyrillic", 0x0418}, {"Polish", 0x0141}, {"Hebrew", 0x05D0}, {"Arabic", 0x0627},  {"Japanese", 0x30B5}, {"Kanji", 0x685C},
                {"Chinese", 0x4F60},  {"Korean", 0xD55C}, {"Thai", 0x0E01},   {"Hindi", 0x0915},   {"star", 0x2605},     {"note", 0x266A}};
  bool before[std::size(kSigns)] = {};
  {
    Atlas atlas{usual};
    for (size_t i = 0; i < std::size(kSigns); ++i) before[i] = atlas.Glyph(kSigns[i].c) != nullptr;
  }
  Atlas atlas{usual};
  atlas.Glyph('A');
  auto start = std::chrono::steady_clock::now();
  AddNameFallback(atlas.font, false, coreoflight::SystemFontFolders(), [](const std::string& line) { std::printf("%s\n", line.c_str()); });
  std::printf("%s, the fallback added in %.3f ms\n", usual.filename().string().c_str(), Ms(start));
  for (size_t i = 0; i < std::size(kSigns); ++i) {
    start = std::chrono::steady_clock::now();
    const ImFontGlyph* glyph = atlas.Glyph(kSigns[i].c);
    const double ms = Ms(start);
    std::printf("%-9s before %-3s now %-3s %.2f ms", kSigns[i].what, before[i] ? "yes" : "no", glyph ? "yes" : "no", ms);
    if (glyph) std::printf(", %.1f wide, rows %.0f to %.0f of 24", glyph->AdvanceX, glyph->Y0, glyph->Y1);
    std::printf("\n");
    Check(glyph || !before[i], "a character the usual font has is still there");
  }
#ifdef _WIN32
  for (const fs::path& folder : coreoflight::SystemFontFolders()) {
    if (fs::exists(folder / "YuGothM.ttc", ec)) Check(atlas.Glyph(kKatakana) != nullptr, "Japanese from Yu Gothic");
  }
#endif

  if (!g_failed) std::printf("name_font: all passed\n");
  return g_failed ? 1 : 0;
}
