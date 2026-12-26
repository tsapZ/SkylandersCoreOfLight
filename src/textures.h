#pragma once

// Pictures from PNG files as Dear ImGui textures (textures.cpp). UI thread only.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"

#ifdef _WIN32
struct ID3D11Device;
#endif

namespace coreoflight {

// The device / graphics context readiness the textures are made on (main.cpp), once at start.
#ifdef _WIN32
void SetTextureDevice(ID3D11Device* device);
#else
void SetTextureDevice(void* device);
#endif

// The picture in `path` (decoded once and kept), or ImTextureID{} if there is none or it can't be
// read; a missing file is looked for again only after a while.
ImTextureID LoadTexture(const std::filesystem::path& path);

// A LoadTexture picture filling the circle at `c`: a square one (Swap Force's and Trap Team's portraits) without its
// light rim (skylanders-portal picture_shape.h).
void DrawRoundPicture(ImDrawList* dl, ImTextureID texture, ImVec2 c, float radius, ImU32 tint);

// A picture made in memory (`w` x `h` RGBA rows), kept under `key` (ASCII, e.g. "ds3:1:P"): made
// on the first call, the same texture after that. Game art (the 3DS dumps' icons), so
// --no_game_art leaves it out.
ImTextureID LoadTextureRgba(const std::string& key, int w, int h, const std::vector<uint8_t>& rgba);

// The launcher's own pictures built into the exe (coreoflight.rc, RCDATA): morpheus284's frames for the
// start screen (#78, CC BY 4.0). Not the games' art, so --no_game_art keeps them. Decoded once and kept;
// ImTextureID{} if the resource is missing or can't be read (the screen then draws its own shapes).
constexpr int kUiCardBase = 101;
constexpr int kUiCardLight = 102;
constexpr int kUiOptionBar = 103;
constexpr int kUiBackground = 104;
constexpr int kUiStoneEdge = 105;  // a piece of a frame's top edge, notch to notch (repeats), 156x32
// Our own symbols, 192x192 (assets/ui/symbols): the start screen's places in the order of LauncherUi::Place, then the
// modes that aren't among them.
constexpr int kUiSymbolPlaces = 110;
constexpr int kUiSymbolGem = 111;
constexpr int kUiSymbolPortal = 117;
constexpr int kUiSymbolNuzlocke = 118;
constexpr int kUiSymbolChallenge = 119;
constexpr int kUiSubtitle = 120;   // CORE OF LIGHT as the Skylanders logo's subtitle, over the logo's cut (launcher_ui.cpp)
constexpr int kUiPlainTitle = 121;  // the same letters on their own plate, 1920x570, without a game's logo
constexpr int kUiHeading = 122;    // the heading letters (heading.h)
constexpr int kUiStoneRing = 123;  // the stone edge bent into a round frame, its hole 80 % of it
constexpr int kUiResolutionSteps = 124;  // the same picture at 1x to 4x, two by two (settings_ui.cpp)
constexpr int kUiLightShards = 125;      // the symbol of a run's Light Shards (game_modes_ui.cpp), 128x128
ImTextureID LoadUiTexture(int resource_id);
// Once a frame, before anything is drawn: pictures drawn smaller than they are use their smaller versions (ImGui's own sampler
// stops at the full size).
void UseSmallVersions(ImDrawList* first);

// A part of the picture in `path` (x, y, w, h in its pixels) with the colour `key_rgb` (0xRRGGBB) made clear:
// colours within `low` (the sum of the three channels' differences) clear, beyond `high` solid, a ramp
// between (for the soft edges of a JPEG). For a logo on a plain background in one of the games' own
// pictures (the player's disc), so it is game art: --no_game_art gives none. Kept like LoadTexture.
ImTextureID LoadTextureKeyed(const std::filesystem::path& path, int x, int y, int w, int h, uint32_t key_rgb,
                             int low, int high);

// After a frame was drawn: with more than 160 pictures from files kept, drops those no screen asked for in the last
// 10 seconds (they are read again when needed). A screen asks for its pictures each frame, so none keeps an id.
void DropUnusedTextures();

// Between frames, after a game ended: drops the pictures whose file changed since it was read. A game writes its figure pictures
// anew after an update, while the launcher stays open behind it (#247).
void DropChangedTextures();

// Drops every texture (before the device goes).
void ReleaseTextures();

// --no_game_art, for screenshots to show (the owner, 2026-10-23: only for that, no setting): every
// picture is one of the games' (discs, figures, hats, achievements), so LoadTexture gives none and
// the screens draw their own placeholders (an element's colour and initial, the plain backdrop).
void SetNoGameArt(bool on);
// Also no game started in the background to write its pictures or title music (a scripted test's
// launcher found the developer builds next to it and ran one without the test's GPU turn, 2026-11-29).
bool NoGameArt();

}  // namespace coreoflight
