#pragma once

// "Play together" (coop_ui.cpp, L3 / C on a card): online co-op through the co-op add-on, a separate program
// (skylanders_coop.exe) the launcher starts; no game depends on it. Host: the chosen game starts with the add-on,
// which shows a code to send to a friend and takes the friend's reply code; the friend then sees and hears the game
// and plays as player 2 with their own controller. Join: the add-on takes the host's code and gives a reply code,
// then shows the host's game in its own window. Copy and Paste buttons carry the codes (a chat, a message: any way
// works). Only there when the add-on is installed (CoopAddonPath); Windows only for now.

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ImFont;

namespace coreoflight {

// Where the add-on lives (%LOCALAPPDATA%\CoreOfLight\coop\skylanders_coop.exe, or --coop_addon=); empty when it
// isn't there.
std::filesystem::path CoopAddonPath();
void SetCoopAddonPath(const std::filesystem::path& exe);

class CoopScreen {
 public:
  CoopScreen();
  ~CoopScreen();
  void Init(ImFont* regular, ImFont* bold, bool german);
  // For `game` (AllGames index) whose exe is `exe`; `start_game` starts it the launcher's usual way (false: it
  // didn't start, the launcher said why).
  void Open(size_t game, const std::filesystem::path& exe, std::filesystem::path background,
            std::function<bool()> start_game);
  bool is_open() const { return open_; }
  void Draw(float width, float height);
  // The guest's add-on once it is connected, as a process handle of its own (once per session; nullptr otherwise):
  // the launcher waits for it as for a game, hidden, so the friend's controller drives the guest window only (the
  // owner's first two-machine test, 2026-12-08: the launcher stayed in front, read the same presses, and one of them
  // ended the session). Windows only.
  void* TakeStartedProcess();

 private:
  // kFigure: join's first step, which of the guest's own figures plays on the host's portal (or none).
  enum class Mode { kChoose, kFigure, kHost, kJoin };
  struct Addon;  // the running add-on: its process, its output lines (coop_ui.cpp)
  // `figure`: join only, the guest's figure file for the add-on's --figure= (empty: the host gives one).
  void StartAddon(bool host, const std::filesystem::path& figure = {});
  void ListGuestFigures();
  // The figure pick between the title and the bar (`top`, `bottom`): a grid of framed figure cards.
  void DrawFigureChoice(float width, float top, float bottom, float u, bool back);
  // The code screen (kHost / kJoin): the link between the two portals as the progress, the two codes' boxes, what to
  // do next or how it went.
  void DrawCodes(float width, float top, float bottom, float u, bool back);
  void StopAddon();
  void Message(const std::string& text);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  bool german_ = false;
  bool open_ = false;
  size_t game_ = 0;
  std::filesystem::path exe_;
  std::filesystem::path background_;
  std::function<bool()> start_game_;
  Mode mode_ = Mode::kChoose;
  int choice_ = 0;  // on kChoose: 0 host, 1 join
  // kFigure: the figure files of this game and the earlier ones (they play in later games), by game, then name;
  // row 0 of the list is "none".
  struct GuestFigure {
    std::filesystem::path file;
    std::string name;   // the file's name without its extension
    std::string game;   // the folder's game
    std::filesystem::path picture;  // its figure's picture (FigurePicture), looked up when first shown
    bool looked = false;
    bool twin = false;  // another file has the same name (from another game's folder): its card names the game
  };
  std::vector<GuestFigure> figures_;
  int figure_choice_ = 0;  // 0 none, i + 1 figures_[i]
  float figure_scroll_ = 0;
  // "Play without saving" on the figure screen: the add-on's --no-figure-save, the game's writes stay out of the file
  // (saving is the default, the owner's choice 2026-12-08).
  bool figure_no_save_ = false;
  bool game_started_ = false;  // host: the game went up once the friend was connected
  bool handed_over_ = false;   // guest: the add-on went to the launcher as the running "game" (TakeStartedProcess)
  std::string copied_;  // our code as it was last copied (the box says "copied" while it is still the code)
  std::string pasted_;  // the friend's code as it was pasted (its box shows it)
  std::unique_ptr<Addon> addon_;
  std::string message_;
  double message_until_ = 0;
};

}  // namespace coreoflight
