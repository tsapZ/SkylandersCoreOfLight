// settings_file.h: one setting written into a settings file, the rest of the file as it was, and the old file whole when
// something goes wrong. All files are made here in a scratch folder.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "settings_file.h"

using namespace coreoflight;
namespace fs = std::filesystem;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static void Put(const fs::path& file, const std::string& text) {
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out << text;
}

static std::string Get(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static bool There(const fs::path& file) {
  std::error_code ec;
  return fs::exists(fs::symlink_status(file, ec));
}

int main() {
  std::error_code ec;
  const fs::path dir = fs::temp_directory_path() / "coreoflight_settings_file_test";
  fs::remove_all(dir, ec);
  fs::create_directories(dir);
  const fs::path file = dir / "game.toml", temp = dir / "game.toml.new";

  // A line there already: its comment stays in its column, everything else to the byte.
  {
    Put(file,
        "# my own notes\n\n[\"Graphics\"]\nresolution = \"1920x1200\"   # window\nunknown_thing = [1, 2]\n\n"
        "[Input]\n# language = \"x\"\nlanguage = \"auto\"");
    CHECK(WriteGameSetting(file, "Graphics", "resolution", "string", "1280x720"));
    CHECK(Get(file) ==
          "# my own notes\n\n[\"Graphics\"]\nresolution = \"1280x720\"    # window\nunknown_thing = [1, 2]\n\n"
          "[Input]\n# language = \"x\"\nlanguage = \"auto\"");
    // The last line has no line end and gets none.
    CHECK(WriteGameSetting(file, "Input", "language", "string", "german"));
    CHECK(Get(file).ends_with("# language = \"x\"\nlanguage = \"german\""));
    CHECK(!There(temp));
  }

  // No line yet: under its header (quoted, plain, with a comment behind it), else a new header at the end.
  {
    Put(file, "[\"UI/Window\"]\nfullscreen = true\n\n[GPU]  # the card\nvsync = true");
    CHECK(WriteGameSetting(file, "UI/Window", "monitor", "int", "2"));
    CHECK(WriteGameSetting(file, "GPU", "anisotropic_override", "int", "5"));
    CHECK(WriteGameSetting(file, "Graphics", "resolution", "string", ""));
    CHECK(Get(file) ==
          "[\"UI/Window\"]\nmonitor = 2\nfullscreen = true\n\n[GPU]  # the card\nanisotropic_override = 5\nvsync = true\n\n"
          "[\"Graphics\"]\nresolution = \"\"\n");
    // The header is the last line of the file.
    Put(file, "[GPU]");
    CHECK(WriteGameSetting(file, "GPU", "vsync", "bool", "false"));
    CHECK(Get(file) == "[GPU]\nvsync = false\n");
  }

  // Several settings in a row, each keeping the ones before; the same again changes nothing.
  {
    Put(file, "[\"Graphics\"]\nresolution_scale = 1\n");
    CHECK(WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
    CHECK(WriteGameSetting(file, "Graphics", "frame_rate_limit", "int", "120"));
    CHECK(WriteGameSetting(file, "GPU", "vsync", "bool", "true"));
    CHECK(WriteGameSetting(file, "GPU", "anisotropic_override", "int", "5"));
    CHECK(WriteGameSetting(file, "Graphics", "resolution_scale", "int", "3"));
    const std::string all =
        "[\"Graphics\"]\nframe_rate_limit = 120\nresolution_scale = 3\n\n[\"GPU\"]\nanisotropic_override = 5\nvsync = true\n";
    CHECK(Get(file) == all);
    CHECK(WriteGameSetting(file, "Graphics", "resolution_scale", "int", "3"));
    CHECK(Get(file) == all);
  }

  // Windows line ends stay, new lines get them too; a file with both keeps each line's own.
  {
    Put(file, "[\"Graphics\"]\r\nresolution_scale = 1\r\n");
    CHECK(WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
    CHECK(WriteGameSetting(file, "GPU", "vsync", "bool", "true"));
    CHECK(Get(file) == "[\"Graphics\"]\r\nresolution_scale = 2\r\n\r\n[\"GPU\"]\r\nvsync = true\r\n");
    Put(file, "a = 1\r\nb = 2\nc = 3\r\n");
    CHECK(WriteGameSetting(file, "X", "b", "int", "4"));
    CHECK(Get(file) == "a = 1\r\nb = 4\nc = 3\r\n");
  }

  // Notepad's byte order mark stays in front and doesn't hide the first header.
  {
    Put(file, "\xEF\xBB\xBF[Graphics]\nresolution_scale = 1\n");
    CHECK(WriteGameSetting(file, "Graphics", "frame_rate_limit", "int", "60"));
    CHECK(Get(file) == "\xEF\xBB\xBF[Graphics]\nframe_rate_limit = 60\nresolution_scale = 1\n");
  }

  // Quotes and backslashes in a string.
  {
    Put(file, "");
    CHECK(WriteGameSetting(file, "Hub", "games_dir", "string", "D:\\Games # 1"));
    CHECK(Get(file) == "[\"Hub\"]\ngames_dir = \"D:\\\\Games # 1\"\n");
    CHECK(WriteGameSetting(file, "Hub", "games_dir", "string", "E:\\"));
    CHECK(Get(file) == "[\"Hub\"]\ngames_dir = \"E:\\\\\"\n");
  }

  // No value: refused, the file as it was. Only a string in TOML can be empty.
  {
    const std::string before = "[\"Graphics\"]\nresolution_scale = 1\n";
    Put(file, before);
    CHECK(!WriteGameSetting(file, "Graphics", "resolution_scale", "int", ""));
    CHECK(!WriteGameSetting(file, "Graphics", "vsync", "bool", ""));
    CHECK(!WriteGameSetting(file, "Graphics", "resolution", "string", "\x01"));
    CHECK(!WriteGameSetting(file, "Graphics", "resolution", "string", "a\nb"));
    CHECK(Get(file) == before);
  }

  // A file that is there but can't be read: false, and it stays. A folder by its name can't on any system.
  {
    const fs::path folder = dir / "folder.toml";
    fs::create_directories(folder / "inside");
    CHECK(!WriteGameSetting(folder, "Graphics", "vsync", "bool", "true"));
    CHECK(There(folder / "inside"));
    CHECK(!There(dir / "folder.toml.new"));

    const std::string before = "[\"Graphics\"]\nresolution_scale = 1\n";
#ifdef _WIN32
    // Held by another program that lets nobody else in, then by one that lets others read but not replace it.
    for (const DWORD share : {DWORD(0), DWORD(FILE_SHARE_READ)}) {
      Put(file, before);
      const HANDLE held = CreateFileW(file.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr);
      CHECK(held != INVALID_HANDLE_VALUE);
      CHECK(!WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
      if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
      CHECK(Get(file) == before);
      CHECK(!There(temp));
    }
#else
    Put(file, before);
    fs::permissions(file, fs::perms::none);
    if (!std::ifstream(file).is_open()) {  // root reads it all the same
      CHECK(!WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
      CHECK(!There(temp));
    }
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write);
    CHECK(Get(file) == before);
#endif

    // Write-protected: the player's wish, it stays.
    Put(file, before);
    fs::permissions(file, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove);
    CHECK(!WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
    fs::permissions(file, fs::perms::owner_write, fs::perm_options::add);
    CHECK(Get(file) == before);
  }

  // The new file beside it can't be written (something is in its place): the old one stays.
  {
    const std::string before = "[\"Graphics\"]\nresolution_scale = 1\n";
    Put(file, before);
    fs::create_directories(temp / "inside");
    CHECK(!WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
    CHECK(Get(file) == before);
    fs::remove_all(temp, ec);
    // One left over from a power cut is no obstacle.
    Put(temp, "half a fi");
    CHECK(WriteGameSetting(file, "Graphics", "resolution_scale", "int", "2"));
    CHECK(Get(file) == "[\"Graphics\"]\nresolution_scale = 2\n");
    CHECK(!There(temp));
  }

  // No file yet: made in a folder that is there; a game's folder that has gone isn't made anew.
  {
    fs::remove(file, ec);
    CHECK(WriteGameSetting(file, "Hub", "language", "string", "german"));
    CHECK(Get(file) == "[\"Hub\"]\nlanguage = \"german\"\n");
    CHECK(!WriteGameSetting(dir / "gone" / "game.toml", "Hub", "language", "string", "german"));
    CHECK(!There(dir / "gone"));
  }

  // A 3DS game's: made with its folder, on and off as 1 and 0, other lines kept.
  {
    const fs::path ini = dir / "title" / "settings.ini";
    CHECK(WriteGameSetting(ini, "", "fullscreen", "bool", "true"));
    CHECK(Get(ini) == "fullscreen=1\n");
    Put(ini, "# mine\r\nscale=2\r\nfullscreen=1");
    CHECK(WriteGameSetting(ini, "", "fullscreen", "bool", "false"));
    CHECK(WriteGameSetting(ini, "", "volume", "int", "40"));
    CHECK(Get(ini) == "# mine\r\nscale=2\r\nfullscreen=0\r\nvolume=40\r\n");
    CHECK(!WriteGameSetting(ini, "", "volume", "string", ""));
  }

#ifndef _WIN32
  // A link stays one: the file it points to changes, with its permissions as they were.
  {
    const fs::path real = dir / "real.toml", link = dir / "link.toml";
    Put(real, "a = 1\n");
    fs::permissions(real, fs::perms::owner_read | fs::perms::owner_write);
    fs::create_symlink(real, link);
    CHECK(WriteGameSetting(link, "X", "a", "int", "2"));
    CHECK(fs::is_symlink(link));
    CHECK(Get(real) == "a = 2\n");
    CHECK(fs::status(real).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
  }
#endif

  fs::remove_all(dir, ec);
  if (g_failures) {
    std::fprintf(stderr, "%d settings_file check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all settings_file tests passed\n");
  return 0;
}
