#pragma once

// The figure library's Edit page (hub_settings.h figures_edit, off unless the player turns it on): a Skylander's level, gold, path,
// upgrades, hat and nickname, in its figure file. What is allowed and how it is written: skylanders-portal
// figure_edit.h; the file, its backup and the way back: figure_edit_file.h.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "figure_edit_file.h"
#include "hints.h"
#include "imgui.h"
#include "launcher_style.h"
#include "name_entry.h"

namespace coreoflight {

class FigureEditPage {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);

  // An upgrade as the games describe it, and the row it is in.
  struct Tile {
    skylanders::portal::UpgradeRow row = skylanders::portal::UpgradeRow::kBasic;
    int n = 0;
    std::string name, description;
    uint32_t cost = 0;
    std::filesystem::path picture;
  };
  struct HatChoice {
    uint16_t number = 0;
    std::string name, bonuses;
    std::filesystem::path picture;
  };
  struct Subject {
    std::string name;
    uint16_t id = 0;
    std::filesystem::path file, figures_dir;
    std::vector<Tile> tiles;  // none: no game has left this Skylander's upgrades yet, plain ones are shown
    std::string path_names[2], path_descriptions[2];
    std::vector<HatChoice> hats;                               // by number; none: no game has left its hats yet
    std::function<void(ImDrawList*, ImVec2, float)> portrait;  // draws it round, centre and radius
    std::function<bool()> locked;                              // a game runs: nothing is saved now
  };
  // Opens the page; else the sentence why this figure can't be edited.
  std::string Open(Subject subject);
  // False once the page is left.
  bool Draw(float width, float height, float u);
  // Whether the file was written since Open.
  bool wrote() const { return wrote_; }

 private:
  enum class Row { kLevel, kGold, kPath, kHat, kNickname, kHeroic };
  struct Place {  // something to choose: a row (tile -1) or a tile
    Row row = Row::kLevel;
    int tile = -1;
    ImVec2 a, b;
  };
  std::vector<Row> Rows() const;
  bool Changed() const { return !(edit_ == file_.now()); }
  std::string Value(Row row) const;
  const HatChoice* HatOf(uint16_t number) const;
  void Step(Row row, int by, bool big);
  void Press(const Place& place);
  void Save();
  void Undo();
  void Say(NoticeKind kind, const std::string& text);
  std::string PathName(int path) const;
  void DrawDetails(ImDrawList* dl, ImVec2 a, ImVec2 b, float u, const Place& place);
  void DrawHats(ImDrawList* dl, float width, float height, float u);
  void DrawNickname(ImDrawList* dl, float width, float height, float u);
  void DrawLeave(ImDrawList* dl, float width, float height, float u);
  void DrawHint(ImDrawList* dl, float& x, float y, const char* button, ImU32 col, const char* label, const char* key = nullptr);
  void Tell(ImDrawList* dl, float width, float u);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  bool german_ = false;

  Subject subject_;
  FigureEditFile file_;
  skylanders::portal::FigureEdit edit_;
  enum class Mode { kPage, kHats, kNickname, kLeave };
  Mode mode_ = Mode::kPage;
  int at_ = 0;          // the chosen place, counted over the rows and then the tiles
  int hat_at_ = 0;      // in the hats' page: 0 none, then subject_.hats
  int hat_scroll_ = 0;  // its first row shown
  int leave_ = 0;       // 0 save, 1 don't save, 2 go on
  bool open_ = false, wrote_ = false;
  NameEntry name_entry_;
  HintBar hint_bar_;
  std::string message_;
  NoticeKind message_kind_ = NoticeKind::kInfo;
  double message_until_ = 0;
};

}  // namespace coreoflight
