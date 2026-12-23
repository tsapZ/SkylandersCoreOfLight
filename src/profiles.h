#pragma once

// Profiles like an Xbox account (#4, profiles.cpp): a name, a picture (one of the Skylanders'), and
// their own saves, achievements and figures.
//
// The main profile is the data as the games keep it without the launcher: Documents\<game>recomp
// (saves, achievements) and Documents\Skylanders\Figures. Every other profile is a folder
// Documents\Skylanders\Profiles\<id> that stands in for Documents: the launcher starts a game with
// --user_data_root=<folder>\<game>recomp, and the game itself then keeps that profile's figures in
// <folder>\Skylanders\Figures and its pictures in <folder>\Skylanders\Pictures (the games put
// both next to their user data's folder). The shader cache stays the main profile's
// (--cache_root), so a new profile doesn't build it again. Nothing in the games changes: the game
// still calls its player "User".

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "portal/figure_file.h"

namespace coreoflight {

struct Game;

struct Profile {
  std::string id;    // its folder under Profiles; empty for the main profile
  std::string name;  // UTF-8
  bool has_picture = false;
  uint16_t picture_id = 0, picture_variant = 0;  // a figure's picture (FigurePicture)
  std::string picture_game;                      // as this game shows it (name_en); empty: as the figure's own game does
  std::filesystem::path root;  // what stands in for Documents: Documents itself for the main one
};

// The profiles, the main one first, read from Documents\Skylanders\Profiles.
std::vector<Profile> LoadProfiles(bool german);
// The profile the launcher uses; read again by LoadProfiles.
const Profile& ActiveProfile();
bool IsMainProfile(const Profile& p);
// Its name when the player gave it one; "" for the main profile's "Main profile".
std::string GivenName(const Profile& p);
// The name a game started with this profile gets as its player's name (--user_name): up to 15 bytes, whole characters.
std::string PlayerName(const Profile& p);
// Makes it the one used (remembered in Profiles\profiles.ini).
void SetActiveProfile(const Profile& p);

// A new profile's folder with its own empty figure folder; its id, or empty on failure.
std::string CreateProfile(const std::string& name);
// Name and picture written to its profile.ini (the main profile's to profiles.ini).
bool SaveProfile(const Profile& p);
// The profile's folder into the recycle bin (saves and figures with it); never the main one.
// `to_recycle_bin` false removes it for good: for a profile made a moment ago and given up.
bool DeleteProfile(const Profile& p, bool to_recycle_bin = true);

// The file of the profile's picture; empty if it has none, or no game has left it yet.
std::filesystem::path ProfilePicture(const Profile& p);
// What a profile shows while it has none: a game's hero from the pictures the games left (profile_rules.h
// DefaultPictureGame); empty while no game has left one. Only for drawing: it is never saved, so a picked picture wins
// and what other parts read from the profile stays "no picture". Looked for every 10 seconds, so each frame can ask.
std::filesystem::path DefaultProfilePicture(const Profile& p);
// The profile's figure folder and its games' picture folder (Skylanders\Pictures).
std::filesystem::path ProfileFiguresDir(const Profile& p);
std::filesystem::path ProfilePicturesDir(const Profile& p);
// The folder the game keeps the profile's saves, achievements and Soul Gems in now: "<game> Update" beside the
// game's own when it plays with its title update (HasTitleUpdate) and that folder has its save folder, which the
// update's first start copies from the game's; else the game's own.
std::filesystem::path GameDataFolder(const Profile& p, const std::filesystem::path& exe);
// Whether a folder, or a save folder below one, is a title update's ("<game> Update").
bool InUpdateFolder(const Profile& p, const std::filesystem::path& folder);
// Whether the profile has a save of the game (its user data's save folder has something).
bool HasSave(const Profile& p, const std::filesystem::path& exe);
// When the profile last saved the game: the newest file in that save folder, as a Windows file
// time; 0 if there is none.
uint64_t LastSaved(const Profile& p, const std::filesystem::path& exe);

// How long the profile has played the game, in seconds: the games started from the launcher, from
// start to end (a game started on its own isn't seen). Kept next to the profile's figure folder,
// Skylanders\playtime.txt, one "<game key>\t<seconds>" a line.
uint64_t PlaySeconds(const Profile& p, const std::string& game_key);
void AddPlaySeconds(const Profile& p, const std::string& game_key, uint64_t seconds);

// Copies of `from`'s figures into `to`'s figure folder, the same file names: as they are, or as
// new figures (the same Skylanders back at the start, new serial numbers). Figures already there
// stay. The number copied.
int CopyFigures(const Profile& from, const Profile& to, bool as_new);
// The real toys the games have read from a portal for this profile, as figure id and variant, one per toy and in id
// order: the games keep a copy of each in Figures/real, sometimes more than one (a chase copy), told apart by the
// toy's number. Each copy is read once; a toy's number and id never change.
std::vector<std::pair<uint16_t, uint16_t>> RealToys(const Profile& p);

// A figure as it comes out of the box: a blank figure of the same toy and variant, with its serial
// or a new one (`new_serial`, for a new profile's copies). An Imaginators toy is signed by its maker,
// so a blank one is turned down: it keeps the signed blocks and the sector trailers, the rest
// emptied, which the game's own check takes. For "Start over" copies and Reset in the library (#75).
// With the figure's `file`: a Spyro's Adventure chase figure comes out of its pack at level 5 with 2100
// gold (#215); its data is the base figure's, so only the file's name tells it (as in the portal menu). No
// default for `file`: a caller that left it out would bring #215 back without a word.
skylanders::portal::FigureData StartedOver(const skylanders::portal::FigureData& data, bool new_serial,
                                           const std::filesystem::path& file);

// Arguments the launcher adds for the active profile when it starts a game: nothing
// for the main profile.
std::vector<std::string> ProfileArgs(const std::filesystem::path& exe);

}  // namespace coreoflight
