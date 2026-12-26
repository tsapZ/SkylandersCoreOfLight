#pragma once

// "Play together" (coop_ui.cpp, L3 / C on a card): online co-op through the co-op add-on, a separate program
// (skylanders_coop.exe) the launcher starts; no game depends on it. Host: the chosen game starts with the add-on,
// which shows a code to send to a friend and takes the friend's reply code; the friend then sees and hears the game
// and plays as player 2 with their own controller. Join: the add-on takes the host's code and gives a reply code,
// then shows the host's game in its own window. Copy and Paste buttons carry the codes (a chat, a message: any way
// works). Only there when the add-on is installed (CoopAddonPath). On Linux only Join for now.

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "coop_reason.h"
#include "imgui.h"

namespace coreoflight {

// Where the add-on lives (coop\skylanders_coop.exe next to the launcher, then in %LOCALAPPDATA%\CoreOfLight; on Linux
// coop/skylanders_coop, then in LocalAppDataDir's CoreOfLight; or --coop_addon=); empty when it isn't there.
std::filesystem::path CoopAddonPath();
void SetCoopAddonPath(const std::filesystem::path& exe);
// --coop_loopback_net= (a test with both players on one PC): the third number of the addresses this side's game really
// has, the add-on and the game are told the same. 0: none.
void SetCoopLoopbackNet(int net);

// A friend's picture when there is none (both numbers; the add-on's who.h). Not 0: figure 0 is Whirlwind.
constexpr uint16_t kNoPicture = 0xFFFF;

class SeatRow;

class CoopScreen {
 public:
  CoopScreen();
  ~CoopScreen();
  void Init(ImFont* regular, ImFont* bold, bool german);
  // The launcher's "Animations" setting: off, every card shows its end state at once.
  void SetAnimations(bool on) { animations_ = on; }
  // Friends see this profile's name and figure picture on their seats (the add-on's --me=); Y on the Host / Join screen
  // switches it, the launcher keeps it (show_me after Draw).
  void SetShowMe(bool on) { show_me_ = on; }
  bool show_me() const { return show_me_; }
  // Hosting: the most Mbit/s the picture takes for each friend (the add-on's --kbps=), 0 = its own choice (6 online,
  // 20 on one network). The add-on goes below it by itself on a slow line. X on the Host / Join screen steps through
  // kMbitSteps, the launcher keeps it (mbit after Draw), as above.
  void SetMbit(int mbit) { mbit_ = mbit; }
  int mbit() const { return mbit_; }
  // The start screen's "Play together" (its button, L3 / C): Host or Join first, with no game yet (the owner,
  // 2026-12-13: the host picks the game after, the guest none). A running add-on shows where it is.
  void OpenTogether(std::filesystem::path background);
  // "Host" was chosen: true once; the start screen then picks the game with its own cards and calls Host.
  bool TakeHostPick();
  // Hosts `game` (AllGames index) whose exe is `exe`: the add-on starts at once and makes the code.
  // `start_game` starts the game the launcher's usual way once the friend is connected (false: it didn't start,
  // the launcher said why). `friend_slots`: how many friends may join (1; Spyro's Adventure with Third player 2, with
  // Fourth player 3: LauncherUi::FriendSlots). With more than one the screen is a lobby: each friend has a slot with
  // their own add-on (host --slot=N) and code, and the host starts the game (Y) once at least one friend is in.
  // `own_copies`: this game can also play with the friend's own copy (Found::own_copies): the screen asks which way first.
  // `game_runs`: whether a copy of it runs already (then own copies can't start: it was started without what they need).
  void Host(size_t game, const std::filesystem::path& exe, std::filesystem::path background,
            std::function<bool()> start_game, int friend_slots = 1, bool own_copies = false,
            std::function<bool()> game_runs = {});
  // A line at the bottom bar's right end for a few seconds (what kept a game from starting, say).
  void Message(const std::string& text);
  // Joining: this PC's SuperChargers can play its own copy with the host's. Before the add-on starts (every frame).
  void SetGuestOwnCopies(bool can) { guest_can_own_ = can; }
  // The options the game starts with when both play their own copy, for the host and the guest; empty otherwise.
  std::vector<std::string> OwnCopyArgs() const;
  // The guest's session turned out to be one of own copies: true once, then the launcher starts its SuperChargers with
  // OwnCopyArgs, and GuestGameStarted says whether that worked, else `why` not (shown here).
  bool TakeGuestGame();
  void GuestGameStarted(bool started, const std::string& why);
  bool is_open() const { return open_; }
  void Draw(float width, float height);
  // The guest's add-on once it is connected, as a process handle (platform.h) of its own (once per session, else nullptr):
  // the launcher waits for it as for a game, hidden, so the friend's controller drives the guest window only (the
  // owner's first two-machine test, 2026-12-08: the launcher stayed in front, read the same presses, and one of them
  // ended the session).
  void* TakeStartedProcess();
  // Decision #65, "Invite friend again". While the hosted game runs (the launcher hidden, LauncherUi::GameRunning):
  // the friend's connection dropped, so the code screen opens and asks to be shown over the game (wants_front).
  void PollWhileHidden();
  bool wants_front() const { return front_; }
  // A hosted game runs: the launcher, hidden, listens for the lobby's key (F10, Back + LB; main.cpp) and then calls
  // OpenOverGame: the lobby comes up over the game, to invite a friend, invite one again or send one home (the owner,
  // 2026-12-16).
  bool hosting() const { return mode_ == Mode::kHost && game_started_; }
  void OpenOverGame();
  // The guest's add-on ended (the launcher waited for it as for a game): after a drop the screen offers "Join again".
  void GuestEnded();
  // The hosted game ended, and the lobby with it: the friends' add-ons say goodbye, back to the start screen.
  void HostGameEnded();
  // Add-ons still saying goodbye: let go of once they ended, at the latest after a moment (every frame).
  void DropLeaving();

 private:
  // kSave: join's first step, whether the guest's figures keep their progress (decision #64: the figure itself is
  // picked in the game, in the host's portal menu, which lists the guest's own figures too).
  // kWay: host's first step for a game that can also play with the friend's own copy.
  enum class Mode { kChoose, kWay, kSave, kHost, kJoin };
  struct Addon;  // the running add-on: its process, its output lines (coop_ui.cpp)
  static constexpr int kFriendSlots = 3;  // the add-on's guest slots: players 2, 3 and 4
  // game_running: invited again over the running game (#65), so the game isn't started a second time. `slot`: the
  // friend slot (host; the guest's add-on is slot 0).
  void StartAddon(bool host, bool game_running = false, int slot = 0);
  // The shown slot's add-on (the guest's: slot 0), or nullptr.
  Addon* addon() const { return addons_[slot_].get(); }
  bool lobby() const { return mode_ == Mode::kHost && friend_slots_ > 1; }
  // The shown friend slot has nobody and can be invited: a lobby's, or the one friend's while the game runs.
  bool FreeSlot() const { return !addon() && (lobby() || hosting()); }
  // That slot's friend is connected and playing (or waiting for the start).
  bool InSlot(int slot) const;
  // Sends that friend home, the others play on; the slot is free again.
  void Kick(int slot);
  // Ends a slot's add-on on purpose ("END"): it tells the friend's side before it goes, and the slot is free at once.
  void SayGoodbye(int slot);
  // The shown slot's add-on was connected and its connection dropped (its "ENDED connection closed|failed").
  bool Dropped() const { return DroppedSlot(slot_); }
  bool DroppedSlot(int slot) const;
  // A friend's add-on is connected and running.
  bool AnyConnected() const;
  // The first friend slot that isn't in while a later one is (-1: none): the game's players join in order, so that
  // friend waits for someone to play the missing player (a controller at the host's, or that slot's friend).
  int LobbyGap() const;
  // Back to the running game without inviting anyone again: every dropped friend's slot is let go of (else the next
  // PollWhileHidden brings the launcher straight back for it).
  void ForgetDropped();
  // How far a friend's add-on is, read once for a frame.
  struct SlotState {
    bool there = false;  // an add-on runs (or ran) for this seat
    std::string code, ended, error;
    bool waiting = false, connected = false, given = false, check_slow = false, no_pad = false, copied = false;
    bool own_ready = false;  // the host, own copies: the friend's side is ready for the games' packets
    CoopNet net;             // what the add-on said about the two networks
    double tried_s = 0;      // since the friend's code went in
    int check_rtt = -1;
    std::string name;  // the other player's, "" without one
    uint16_t picture_id = kNoPicture, picture_variant = kNoPicture;
    // Not with a look at `error`: after a wrong code the add-on waits for another one, and after the connection it
    // plays on (a figure that can't be read, a check that failed); one that can't go on ends.
    bool running() const { return there && ended.empty(); }
    bool in() const { return connected && running(); }
    // The connection dropped after it was up ("ENDED connection closed|failed").
    bool dropped() const { return connected && ended.rfind("connection", 0) == 0; }
    bool host_quit() const { return ended.rfind("the host ended", 0) == 0; }
    // Two own copies: the friend closed theirs.
    bool friend_left() const { return ended.rfind("the friend left", 0) == 0; }
    // Played, then ended here: the guest closed their window, the host's game is over, or the launcher asked for it.
    bool over() const {
      return connected && (ended.rfind("the window closed", 0) == 0 || ended.rfind("the game's window", 0) == 0 ||
                           ended.rfind("by the launcher", 0) == 0);
    }
  };
  SlotState ReadSlot(int slot) const;
  // A button's hint in the bar at the bottom.
  struct BarHint {
    const char* button;
    const char* key;  // nullptr: the launcher's usual key for that button
    ImU32 color;
    std::string label;
  };
  // Host or Join, two picture cards.
  void DrawChoice(float width, float top, float bottom, float u, bool back);
  // Everyone's seats, the codes on the back of the card being invited (coop_seats.h).
  void DrawSeats(float width, float line, float top, float bottom, float u, bool back, std::vector<BarHint>& hints);
  // B on the seats.
  void Back(const SlotState& s);
  // The lobby's Y: the game starts with the friends who are in; slots still swapping codes stop (the launcher hides
  // with the game, so nobody could finish them).
  void StartLobbyGame();
  // The save question between the title and the bar (`top`, `bottom`): two framed cards.
  void DrawSaveChoice(float width, float top, float bottom, float u, bool back);
  // Host, a game that can do both: each on their own copy, or this PC's game shared (as every other game).
  void DrawWayChoice(float width, float top, float bottom, float u, bool back);
  struct TwoCards {
    const char* title_de;
    const char* title_en;
    const char* text_de;
    const char* text_en;
  };
  // Two framed cards with a portal each, `chosen` with the pad, the keys or the mouse, a note below: true when one was taken.
  bool DrawTwoCards(float width, float top, float bottom, float u, const TwoCards (&cards)[2], int& chosen,
                    const char* note, const char* lead = nullptr);
  void StopAddon();
  // A slot is free again; an add-on still running in it is asked to end and does so on its own (SayGoodbye).
  void LetGo(int slot);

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
  bool has_game_ = false;   // a game to host was picked (Host); Play together starts without one
  bool host_pick_ = false;  // "Host" chosen without a game: the start screen picks it (TakeHostPick)
  bool figures_there_ = false;  // the guest has figures of their own (asked when the page opens)
  int save_choice_ = 0;     // on kSave: 0 save the figures' progress, 1 just try
  // "Just try" on the save screen: the add-on's --no-figure-save, the game's writes stay out of the files
  // (saving is the default, the owner's choice 2026-12-08).
  bool figure_no_save_ = false;
  bool game_started_ = false;  // host: the game went up once the friend was connected
  bool front_ = false;  // host: shown over the running game: after a drop (#65) or with the lobby's key, until B
  int returning_slot_ = -1;  // host: invited over the running game; once they are in, back to the game by itself
  int kick_slot_ = -1;       // host: Kick was pressed once for this slot; a second press until kick_until_ does it
  double kick_until_ = 0;
  struct Leaving;
  std::vector<std::unique_ptr<Leaving>> leaving_;
  bool handed_over_ = false;   // guest: the add-on went to the launcher as the running "game" (TakeStartedProcess)
  int friend_slots_ = 1;  // Host's friend_slots
  int way_choice_ = 0;         // on kWay: 0 each on their own copy, 1 this PC's game shared
  bool can_own_ = false;       // Host's own_copies: the question comes before each session
  int host_slots_ = 1;         // Host's friend_slots (own copies: one friend)
  std::function<bool()> game_runs_;
  bool own_copies_ = false;    // the host chose so, or the guest was told so by the host's add-on
  bool guest_can_own_ = false; // SetGuestOwnCopies
  bool guest_game_ = false;    // the guest's own copy runs (GuestGameStarted)
  int slot_ = 0;          // the friend slot shown (the lobby's tab)
  // Per slot: our code as it was last copied (the card says "copied" while it is still the code), the add-on.
  std::string copied_[kFriendSlots];
  std::unique_ptr<Addon> addons_[kFriendSlots];
  std::string message_;
  double message_until_ = 0;
  bool trying_ = false;  // the shown seat's PCs look for each other, and B calls that off (the bar's word for B)
  bool message_on_card_ = false;  // the card being invited shows it, the bar doesn't
  double leave_until_ = 0;  // host: B was pressed once with friends in the lobby; a second press until then ends it
  bool animations_ = true;
  bool show_me_ = true;
  int mbit_ = 0;
  static int NextMbit(int mbit);  // the next of kMbitSteps, 0 after the last
  std::unique_ptr<SeatRow> seats_;
  int seats_frame_ = -10;  // the last frame the seats were drawn in
  bool seats_anew_ = false;  // shown over the game again: no frame was drawn meanwhile, so seats_frame_ can't tell
};

}  // namespace coreoflight
