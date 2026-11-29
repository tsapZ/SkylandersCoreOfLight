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

 private:
  enum class Mode { kChoose, kHost, kJoin };
  struct Addon;  // the running add-on: its process, its output lines (coop_ui.cpp)
  void StartAddon(bool host);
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
  bool game_started_ = false;  // host: the game went up once the friend was connected
  std::unique_ptr<Addon> addon_;
  std::string message_;
  double message_until_ = 0;
};

}  // namespace coreoflight
