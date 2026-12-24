#include "name_font.h"

#include <climits>
#include <cstdlib>
#include <deque>
#include <memory>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "imgui.h"
#include "imgui_internal.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

struct FileNames {
  const char* regular;
  const char* bold;  // empty: only the regular one
};
// In the order they are asked. The Japanese ones first: they have most Chinese characters too.
#ifdef _WIN32
constexpr FileNames kFiles[] = {
    {"YuGothM.ttc", "YuGothB.ttc"},   {"meiryo.ttc", "meiryob.ttc"}, {"msgothic.ttc", ""},              // Japanese
    {"malgun.ttf", "malgunbd.ttf"},                                                                     // Korean
    {"msyh.ttc", "msyhbd.ttc"},       {"msyh.ttf", "msyhbd.ttf"},    {"msjh.ttc", "msjhbd.ttc"},        // Chinese
    {"simsun.ttc", ""},                                                                                 // Chinese
    {"LeelawUI.ttf", "LeelaUIb.ttf"}, {"Nirmala.ttc", ""},           {"Nirmala.ttf", "NirmalaB.ttf"},   // Thai, India
    {"seguisym.ttf", ""},                                                                               // signs
};
#else
constexpr FileNames kFiles[] = {
    {"NotoSansCJK-Regular.ttc", "NotoSansCJK-Bold.ttc"},
    {"NotoSansCJKjp-Regular.otf", "NotoSansCJKjp-Bold.otf"},
    {"NotoSansJP-Regular.otf", "NotoSansJP-Bold.otf"},
    {"DroidSansFallbackFull.ttf", ""},
    {"DroidSansFallback.ttf", ""},
    {"ipagp.ttf", ""},
    {"VL-PGothic-Regular.ttf", ""},
    {"NanumGothic.ttf", "NanumGothicBold.ttf"},
    {"wqy-microhei.ttc", ""},
    {"wqy-zenhei.ttc", ""},
    {"NotoSansThai-Regular.ttf", "NotoSansThai-Bold.ttf"},
    {"NotoSansDevanagari-Regular.ttf", "NotoSansDevanagari-Bold.ttf"},
    {"NotoSansHebrew-Regular.ttf", "NotoSansHebrew-Bold.ttf"},
    {"NotoSansArabic-Regular.ttf", "NotoSansArabic-Bold.ttf"},
    {"NotoSansSymbols2-Regular.ttf", ""},
    {"NotoSansSymbols-Regular.ttf", "NotoSansSymbols-Bold.ttf"},
    {"DejaVuSans.ttf", "DejaVuSans-Bold.ttf"},
};
#endif

// Segoe UI's, where the launcher's font can't be asked.
constexpr float kUsualLine = 1.33f;

uint32_t Read16(std::span<const uint8_t> b, size_t at) { return uint32_t(b[at]) << 8 | b[at + 1]; }
uint32_t Read32(std::span<const uint8_t> b, size_t at) { return Read16(b, at) << 16 | Read16(b, at + 2); }

// A file's bytes, read by the system where they are looked at.
class MappedFile {
 public:
  explicit MappedFile(const fs::path& path) {
#ifdef _WIN32
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < INT_MAX) {
      if (const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr)) {
        data_ = static_cast<const uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
        if (data_) size_ = size_t(size.QuadPart);
        CloseHandle(mapping);  // the view keeps it
      }
    }
    CloseHandle(file);
#else
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) return;
    struct stat info {};
    if (fstat(file, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0 && info.st_size < INT_MAX) {
      void* const view = mmap(nullptr, size_t(info.st_size), PROT_READ, MAP_PRIVATE, file, 0);
      if (view != MAP_FAILED) {
        data_ = static_cast<const uint8_t*>(view);
        size_ = size_t(info.st_size);
      }
    }
    close(file);
#endif
  }
  ~MappedFile() {
    if (!data_) return;
#ifdef _WIN32
    UnmapViewOfFile(data_);
#else
    munmap(const_cast<uint8_t*>(data_), size_);
#endif
  }
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
  std::span<const uint8_t> bytes() const { return {data_, size_}; }

 private:
  const uint8_t* data_ = nullptr;
  size_t size_ = 0;
};

// The files of kFiles below `folders`, in kFiles' order.
std::vector<fs::path> FindFonts(const std::vector<fs::path>& folders, bool bold) {
  constexpr size_t kCount = std::size(kFiles);
  std::vector<fs::path> regular(kCount), heavy(kCount);
  const auto take = [&](const std::string& name, const fs::path& path) {
    for (size_t i = 0; i < kCount; ++i) {
      if (name == kFiles[i].regular && regular[i].empty()) regular[i] = path;
      if (name == kFiles[i].bold && heavy[i].empty()) heavy[i] = path;
    }
  };
  for (const fs::path& folder : folders) {
    std::error_code ec;
#ifdef _WIN32
    for (const FileNames& names : kFiles) {
      for (const std::string name : {names.regular, names.bold}) {
        if (!name.empty() && fs::is_regular_file(folder / name, ec)) take(name, folder / name);
      }
    }
#else
    // Every distribution sorts them into other folders. Links are followed (NixOS), so with an end.
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied | fs::directory_options::follow_directory_symlink, ec);
    for (int seen = 0; !ec && it != fs::recursive_directory_iterator() && seen < 30000; it.increment(ec), ++seen) {
      if (it.depth() >= 6) it.disable_recursion_pending();
      take(it->path().filename().string(), it->path());
    }
#endif
  }
  std::vector<fs::path> found;
  for (size_t i = 0; i < kCount; ++i) {
    const fs::path& path = bold && !heavy[i].empty() ? heavy[i] : regular[i];
    if (!path.empty()) found.push_back(path);
  }
  return found;
}

// What AddNameFallback was asked for; a source knows its one by ImFontConfig::FontNo (AddFont wants FontLoaderData empty).
struct Wanted {
  bool bold;
  std::vector<fs::path> folders;
  void (*log)(const std::string&);
};
std::deque<Wanted> g_wanted;

// One of the system's fonts; Dear ImGui's own TrueType code draws it, with `source` as if it was merged there.
struct SystemFont {
  fs::path path;
  bool tried = false;
  std::unique_ptr<MappedFile> file;
  ImFontConfig source;  // FontLoaderData: null when the font can't be used
};

struct Fallback {
  const Wanted* wanted = nullptr;
  bool searched = false;
  std::deque<SystemFont> fonts;
};

const ImFontLoader& TrueType() { return *ImFontAtlasGetFontLoaderForStbTruetype(); }

bool Open(ImFontAtlas* atlas, const ImFontConfig* src, const Fallback& fallback, SystemFont& font) {
  if (font.tried) return font.source.FontLoaderData != nullptr;
  font.tried = true;
  font.file = std::make_unique<MappedFile>(font.path);
  const std::span<const uint8_t> bytes = font.file->bytes();
  const float line = FontLineInEms(bytes);
  if (line <= 0) {
    font.file.reset();
    return false;
  }
  // As large as the letters next to it: a font's size is its line's height, and that is another part of the em in each.
  const ImFontConfig* usual = src->DstFont->Sources[0];
  float usual_line = 0;
  if (usual->FontData && usual->FontDataSize > 0) {
    usual_line = FontLineInEms({static_cast<const uint8_t*>(usual->FontData), size_t(usual->FontDataSize)});
  }
  font.source.MergeMode = true;
  font.source.DstFont = src->DstFont;
  font.source.SizePixels = usual->SizePixels * line / (usual_line > 0 ? usual_line : kUsualLine);
  font.source.FontData = const_cast<uint8_t*>(bytes.data());
  font.source.FontDataSize = int(bytes.size());
  font.source.FontDataOwnedByAtlas = false;
  if (!TrueType().FontSrcInit(atlas, &font.source)) {
    font.source.FontLoaderData = nullptr;
    font.file.reset();
    return false;
  }
  if (fallback.wanted->log) {
    const std::u8string name = font.path.filename().u8string();
    fallback.wanted->log("fonts: " + std::string(name.begin(), name.end()) + " for characters the usual font lacks");
  }
  return true;
}

// The system's font that has `c`, or null.
SystemFont* FontWith(ImFontAtlas* atlas, ImFontConfig* src, ImWchar c) {
  // Latin letters are the usual font's; these two are asked for while a font is set up.
  if (c < 0x0250 || c == 0x2026 || c == IM_UNICODE_CODEPOINT_INVALID) return nullptr;
  Fallback& fallback = *static_cast<Fallback*>(src->FontLoaderData);
  if (!fallback.searched) {
    fallback.searched = true;
    for (fs::path& path : FindFonts(fallback.wanted->folders, fallback.wanted->bold)) fallback.fonts.emplace_back().path = std::move(path);
  }
  for (SystemFont& font : fallback.fonts) {
    if (Open(atlas, src, fallback, font) && TrueType().FontSrcContainsGlyph(atlas, &font.source, c)) return &font;
  }
  return nullptr;
}

const ImFontLoader* Loader() {
  static const ImFontLoader loader = [] {
    ImFontLoader l;
    l.Name = "system fonts";
    l.FontSrcInit = [](ImFontAtlas*, ImFontConfig* src) {
      if (src->FontNo >= g_wanted.size()) return false;
      auto* fallback = new Fallback;
      fallback->wanted = &g_wanted[src->FontNo];
      src->FontLoaderData = fallback;
      return true;
    };
    l.FontSrcDestroy = [](ImFontAtlas* atlas, ImFontConfig* src) {
      auto* fallback = static_cast<Fallback*>(src->FontLoaderData);
      if (!fallback) return;
      for (SystemFont& font : fallback->fonts) {
        if (font.source.FontLoaderData) TrueType().FontSrcDestroy(atlas, &font.source);
      }
      delete fallback;
      src->FontLoaderData = nullptr;
    };
    l.FontSrcContainsGlyph = [](ImFontAtlas* atlas, ImFontConfig* src, ImWchar c) { return FontWith(atlas, src, c) != nullptr; };
    l.FontBakedLoadGlyph = [](ImFontAtlas* atlas, ImFontConfig* src, ImFontBaked* baked, void*, ImWchar c, ImFontGlyph* glyph, float* advance) {
      SystemFont* font = FontWith(atlas, src, c);
      return font && TrueType().FontBakedLoadGlyph(atlas, &font->source, baked, nullptr, c, glyph, advance);
    };
    return l;
  }();
  return &loader;
}

}  // namespace

float FontLineInEms(std::span<const uint8_t> file) {
  constexpr size_t kHeader = 12, kRecord = 16;
  if (file.size() < kHeader) return 0;
  size_t start = 0;
  if (Read32(file, 0) == 0x74746366) {  // "ttcf": a collection
    if (file.size() < kHeader + 4) return 0;
    start = Read32(file, 12);
    if (start > file.size() - kHeader) return 0;
  }
  const uint32_t kind = Read32(file, start);
  if (kind != 0x00010000 && kind != 0x4F54544F && kind != 0x74727565) return 0;  // TrueType, "OTTO", "true"
  const size_t count = Read16(file, start + 4);
  if (count * kRecord > file.size() - start - kHeader) return 0;
  // Where a table is; 0 when it isn't there, is too short or runs past the file's end.
  const auto table = [&](std::string_view tag, size_t least) -> size_t {
    for (size_t i = 0; i < count; ++i) {
      const size_t record = start + kHeader + i * kRecord;
      if (std::string_view(reinterpret_cast<const char*>(file.data()) + record, 4) != tag) continue;
      const size_t at = Read32(file, record + 8), size = Read32(file, record + 12);
      return size >= least && at <= file.size() && size <= file.size() - at ? at : 0;
    }
    return 0;
  };
  const size_t head = table("head", 54), hhea = table("hhea", 36), cmap = table("cmap", 4);
  if (!head || !hhea || !cmap || !table("hmtx", 4) || !table("maxp", 6)) return 0;
  if (!(table("glyf", 1) && table("loca", 2)) && !table("CFF ", 4)) return 0;
  // A table of Unicode characters, or none of them can be found.
  bool unicode = false;
  for (size_t i = 0, n = Read16(file, cmap + 2); i < n && cmap + 12 + i * 8 <= file.size(); ++i) {
    const uint32_t platform = Read16(file, cmap + 4 + i * 8), encoding = Read16(file, cmap + 6 + i * 8);
    unicode |= platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10));
  }
  const float em = float(Read16(file, head + 18));
  const float line = float(int16_t(Read16(file, hhea + 4)) - int16_t(Read16(file, hhea + 6)));
  return unicode && em > 0 && line > 0 ? line / em : 0;
}

std::vector<fs::path> SystemFontFolders() {
#ifdef _WIN32
  wchar_t windows[MAX_PATH];
  const UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) return {};
  return {fs::path(windows) / "Fonts"};
#else
  std::vector<fs::path> folders;
  if (const char* data = std::getenv("XDG_DATA_HOME"); data && *data) folders.push_back(fs::path(data) / "fonts");
  if (const char* home = std::getenv("HOME"); home && *home) {
    folders.push_back(fs::path(home) / ".local/share/fonts");
    folders.push_back(fs::path(home) / ".fonts");
  }
  for (const char* folder : {"/usr/local/share/fonts", "/usr/share/fonts", "/run/host/fonts", "/run/current-system/sw/share/X11/fonts"}) {
    folders.emplace_back(folder);
  }
  return folders;
#endif
}

void AddNameFallback(ImFont* font, bool bold, std::vector<fs::path> folders, void (*log)(const std::string&)) {
  if (!font || !font->OwnerAtlas || font->Sources.empty()) return;
  g_wanted.push_back({bold, std::move(folders), log});
  ImFontConfig config;
  config.MergeMode = true;
  config.DstFont = font;
  config.SizePixels = font->Sources[0]->SizePixels;
  config.FontNo = ImU32(g_wanted.size() - 1);
  config.FontLoader = Loader();
  font->OwnerAtlas->AddFont(&config);
}

}  // namespace coreoflight
