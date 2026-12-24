// game_settings.h PresetNow: the option a preset row of a game's settings page shows, from the settings as they are.

#include <cstdio>
#include <map>
#include <string>

#include "game_settings.h"

using coreoflight::GameSetting;
using coreoflight::PresetNow;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

int main() {
  GameSetting preset;
  const auto picture = [](const char* scale, const char* effect, const char* scene) {
    return std::vector<GameSetting::Assignment>{{"resolution_scale", scale, "Graphics", "int"},
                                                {"present_effect", effect, "UI/Presenter", "string"},
                                                {"scene_size", scene, "Graphics", "string"}};
  };
  preset.presets["fastest"] = picture("1", "bilinear", "960x544");
  preset.presets["performance"] = picture("1", "fsr", "");
  preset.presets["quality"] = picture("2", "fsr", "1280x720");
  preset.presets["console"] = picture("1", "bilinear", "");
  preset.presets["console"].push_back({"frame_rate_limit", "30", "Graphics", "int"});

  std::map<std::string, std::string> now = {
      {"resolution_scale", "1"}, {"present_effect", "fsr"}, {"scene_size", ""}, {"frame_rate_limit", "60"}};
  const auto name = [&] { return PresetNow(preset, [&](const std::string& cvar) { return now[cvar]; }); };
  CHECK(name() == "performance");
  // What a new setup at 1x started with until December 2026.
  now["scene_size"] = "1280x720";
  CHECK(name().empty());
  now["resolution_scale"] = "2";
  CHECK(name() == "quality");
  now = {{"resolution_scale", "1"}, {"present_effect", "bilinear"}, {"scene_size", "960x544"}, {"frame_rate_limit", "60"}};
  CHECK(name() == "fastest");
  now["scene_size"] = "";
  CHECK(name().empty());
  now["frame_rate_limit"] = "30";
  CHECK(name() == "console");
  // A game started at 30 FPS has 60 in every other preset, to take the console's limit back.
  for (const char* option : {"fastest", "performance", "quality"}) {
    preset.presets[option].push_back({"frame_rate_limit", "60", "Graphics", "int"});
  }
  now["present_effect"] = "fsr";
  CHECK(name() == "performance");
  CHECK(PresetNow(GameSetting{}, [](const std::string&) { return std::string(); }).empty());
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
