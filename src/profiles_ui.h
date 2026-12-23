#pragma once

// The profile screen (profiles_ui.cpp, #4): a card per profile with its picture, its figures and
// the games it has saves of; choose the one to play with, make a new one (with fresh copies of the
// figures, copies as they are, or none), rename it, give it a Skylander's picture, delete it.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"
#include "launcher_style.h"
#include "games.h"
#include "profiles.h"

struct ImDrawList;
namespace coreoflight {

// A profile's round picture, as every screen shows it: the one picked, else its default (DefaultProfilePicture), else the
// portal's emblem on the profile's colour.
void DrawProfilePicture(ImDrawList* dl, const Profile& p, ImVec2 center, float radius);

class ProfilesScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Reads the profiles again and opens the screen; `found` names the games for the saves shown.
  void Open(const std::vector<Found>* found);
  bool is_open() const { return open_; }
  void Draw(float width, float height);
  // True once after the active profile (or its name or picture) changed.
  bool TakeChanged();

 private:
  enum class Mode { kList, kName, kPicture, kDelete, kNewFigures };
  void Load();
  void DrawCard(size_t index, float x, float y, float w, float h, bool selected);
  void StartPictureChoice();
  void DrawPictureChoice(ImDrawList* dl, float width, float height, float u);
  void Message(const std::string& text, NoticeKind kind = NoticeKind::kGood);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool open_ = false;
  bool changed_ = false;
  const std::vector<Found>* found_ = nullptr;
  std::vector<Profile> profiles_;
  // Per profile: its figure count and the games it has saves of.
  std::vector<int> figure_counts_;
  std::vector<std::string> saves_;
  std::vector<uint32_t> gamerscores_;  // over every game whose list is known
  std::vector<int> platinums_;         // games with every achievement unlocked
  size_t selected_ = 0;  // profiles_.size() is the "new profile" card
  Mode mode_ = Mode::kList;
  bool delete_chosen_ = false;  // kDelete: the delete button is chosen (the keep button is first)
  char name_[64] = {};
  bool focus_name_ = false;
  // The on-screen keyboard of kName: the key the pad is on, capitals (on for the first letter).
  int osk_row_ = 1, osk_col_ = 0;
  bool osk_caps_ = true;
  // The choice for kPicture: the profile's own figures, then a tab for each game: its own figures, and the older ones
  // as this game shows them.
  struct PictureChoice {
    uint16_t id, variant;
    std::string game;  // Profile::picture_game
    std::string name;
    std::filesystem::path file;
  };
  struct PictureTab {
    std::string label;
    std::vector<PictureChoice> pictures;
  };
  std::vector<PictureTab> picture_tabs_;
  size_t picture_tab_ = 0;
  int picture_ = 0, picture_scroll_ = 0;
  std::string message_;
  NoticeKind message_kind_ = NoticeKind::kGood;
  double message_until_ = 0;
};

}  // namespace coreoflight
