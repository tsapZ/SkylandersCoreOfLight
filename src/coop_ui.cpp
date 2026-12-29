#include "coop_ui.h"

#include "coop_reason.h"
#include "coop_report.h"
#include "coop_seats.h"
#include "exit_code_text.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "game_font.h"
#include "games.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
#include "launcher_style.h"
#include "launcher_texts.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/figure_file.h"
#include "profiles.h"
#include "textures.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace coreoflight {
namespace {

// Sharing a game needs what only Windows has so far: the add-on's capture of the game's window and sound, its encoders,
// and the blocks through which a friend's controller and figures reach the game.
constexpr bool kCanHost = !kLinuxBuild;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
}

float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col, const char* label,
           const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f},
                {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f}, button);
  return x + TextWidth(font, size, label) + size * 1.2f;
}

bool Pressed(ImGuiKey pad, ImGuiKey key) { return ImGui::IsKeyPressed(pad, false) || ImGui::IsKeyPressed(key, false); }

bool Inside(const ImGuiIO& io, ImVec2 a, ImVec2 b) {
  return io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y && io.MousePos.y < b.y;
}

// The pasted text as one code: no spaces or line breaks (a chat may wrap it).
std::string CleanCode(const char* text) {
  std::string out;
  if (!text) return out;
  for (const char* c = text; *c; ++c) {
    if (static_cast<unsigned char>(*c) > ' ') out.push_back(*c);
  }
  return out;
}

// Whether the cleaned clipboard text is a co-op code at all: "SKJ<digit>." or "SKR<digit>." and base64url after it
// (SkylandersCoop codes.cpp, Prefix / EncodeCode). Anything else (a copied password, a link) never goes to the add-on
// or onto the screen (code review 2026-12-08); which kind fits this side the add-on checks itself.
bool LooksLikeCode(const std::string& text) {
  if (text.size() < 16 || text.compare(0, 2, "SK") != 0 || (text[2] != 'J' && text[2] != 'R') ||
      text[3] < '0' || text[3] > '9' || text[4] != '.') {
    return false;
  }
  return std::all_of(text.begin() + 5, text.end(), [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
           c == '=';
  });
}

// The add-on's --me=: "<figure id>,<variant>,<name in hex>", the active profile's given name (never the Windows name; cut
// to 32 bytes at a character's start) and its picture.
std::string MeOption() {
  const Profile& p = ActiveProfile();
  std::string name = GivenName(p);
  if (name.size() > 32) {
    size_t end = 32;
    while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end;
    name.resize(end);
  }
  std::string out = "--me=" + std::to_string(p.has_picture ? p.picture_id : kNoPicture) + "," +
                    std::to_string(p.has_picture ? p.picture_variant : kNoPicture) + ",";
  for (const char c : name) {
    out.push_back("0123456789abcdef"[static_cast<unsigned char>(c) >> 4]);
    out.push_back("0123456789abcdef"[static_cast<unsigned char>(c) & 15]);
  }
  return out;
}

// The look (the owner, 2026-12-16): the start screen's sky, stone cards, title band and bar (launcher_style.h), the
// players as a row of seats (coop_seats.h).
const ImU32 kGameSide = Rgba(255, 225, 90);  // the portal where the game runs: a chosen card's medallion
const ImU32 kGameCore = Rgba(150, 100, 20);
const ImU32 kOtherSide = Rgba(120, 155, 210);  // the other one: a card's medallion
const ImU32 kOtherCore = Rgba(26, 46, 96);
}  // namespace

namespace {
std::filesystem::path g_addon_override;  // --coop_addon=
int g_loopback_net = 0;                  // --coop_loopback_net=

// Two own copies: each game has an address of its own on this PC and finds the friend's game at the other one, where the
// add-on takes its packets (SkylandersCoop net/game_link.h). The host's is the first on both PCs.
constexpr char kHostGame[] = "127.0.0.2", kGuestGame[] = "127.0.0.3";

// Where the game leaves the description of its party for the add-on, and finds the friend's.
std::filesystem::path PartyFolder() {
  std::filesystem::path folder = LocalAppDataDir() / "CoreOfLight" / "coop-party";
  if (g_loopback_net) folder += std::to_string(g_loopback_net);
  return folder;
}
}  // namespace

void SetCoopAddonPath(const std::filesystem::path& exe) { g_addon_override = exe; }
void SetCoopLoopbackNet(int net) { g_loopback_net = std::clamp(net, 0, 254); }

std::filesystem::path CoopAddonPath() {
  constexpr const char* kProgram = kLinuxBuild ? "skylanders_coop" : "skylanders_coop.exe";
  std::error_code ec;
  if (!g_addon_override.empty()) {
    return std::filesystem::is_regular_file(g_addon_override, ec) ? g_addon_override : std::filesystem::path{};
  }
  // Next to the launcher (the packages bring it), then the folder of a build of one's own.
  for (const std::filesystem::path& dir : {SelfExePath().parent_path(), LocalAppDataDir() / "CoreOfLight"}) {
    const std::filesystem::path exe = dir / "coop" / kProgram;
    if (std::filesystem::is_regular_file(exe, ec)) return exe;
  }
  return {};
}

// The running add-on: its process with stdin and stdout as pipes, a thread reading its lines (coop_probe's
// lines: JOIN/REPLY <code>, WAITING, CONNECTED ..., CHECK ..., ENDED <why>, ERROR <text>).
struct CoopScreen::Addon {
  int slot = 0;           // which friend's, for the log (set before Start)
  int rate_lines = 0;     // the reader's thread only
  std::mutex mutex;
  std::string code;       // ours to send (JOIN on the host, REPLY on the guest)
  bool waiting = false;   // the host waits for the game's window
  bool connected = false;
  std::string ended;      // why it ended ("" while it runs)
  int check_rtt = -1;     // the connection check's round trip in ms (-1: none yet)
  bool check_slow = false;  // the check found the line too slow for 720p60
  bool no_pad = false;      // the guest's add-on finds no controller here ("CONTROLLER none")
  std::string error;
  bool given = false;     // the other side's code went in
  std::chrono::steady_clock::time_point given_at{};
  CoopNet net;            // what it said about the two networks
  std::chrono::steady_clock::time_point connected_at{};
  bool own_game = false;  // the guest: the host said both play their own copy ("OWNGAME SuperChargers")
  bool own_ready = false; // the host: the friend's side answered that ("OWNGAME ready"), the games may start
  bool picture = false;   // the guest: the host shares its game ("STREAM", said only by an add-on that knows own copies)
  std::string peer_name;  // who sits at the other end ("PEER <id> <variant> <name in hex>", the add-on checked it)
  uint16_t peer_picture_id = kNoPicture, peer_picture_variant = kNoPicture;
#ifdef _WIN32
  HANDLE process = nullptr;
  HANDLE in = nullptr;    // its stdin, ours to write
  HANDLE out = nullptr;   // its stdout, ours to read
#else
  void* process = nullptr;  // platform.h's
  int in = -1, out = -1;    // the same two
#endif
  std::thread reader;

  void OnLine(const std::string& line) {
    // Into the launcher's log, for a problem report: the numbers only (coop_report.h). A bad line cuts its rate over
    // and over: the first cuts say enough.
    if (const std::string kept = CoopReportLine(line); !kept.empty()) {
      const bool cut = kept.rfind("RATE ", 0) == 0;
      if (!cut || ++rate_lines <= 40) HubLog("coop add-on " + std::to_string(slot + 1) + ": " + kept);
    }
    std::lock_guard lock(mutex);
    if (line.rfind("JOIN ", 0) == 0 || line.rfind("REPLY ", 0) == 0) {
      code = line.substr(line.find(' ') + 1);
    } else if (line.rfind("NET ", 0) == 0) {
      ReadCoopNetLine(net, line);
    } else if (line.rfind("WAITING", 0) == 0) {
      waiting = true;
    } else if (line.rfind("CONNECTED", 0) == 0) {
      connected = true;
      connected_at = std::chrono::steady_clock::now();
      waiting = false;
    } else if (line.rfind("CHECK ", 0) == 0) {
      // "CHECK rtt=<ms> shown=<n>/<m> latency=<ms> kbps=<n> -> ok|slow"
      const size_t at = line.find("rtt=");
      if (at != std::string::npos) check_rtt = std::atoi(line.c_str() + at + 4);
      check_slow = line.size() >= 4 && line.compare(line.size() - 4, 4, "slow") == 0;
    } else if (line == "OWNGAME SuperChargers") {
      own_game = true;
    } else if (line == "OWNGAME ready") {
      own_ready = true;
    } else if (line == "STREAM") {
      picture = true;
    } else if (line.rfind("CONTROLLER ", 0) == 0) {
      no_pad = line == "CONTROLLER none";
    } else if (line.rfind("PEER ", 0) == 0) {
      unsigned id = 0, variant = 0;
      char hex[65] = "";
      if (std::sscanf(line.c_str(), "PEER %5u %5u %64[0-9a-f]", &id, &variant, hex) >= 2 && id <= 0xFFFF && variant <= 0xFFFF) {
        peer_picture_id = uint16_t(id);
        peer_picture_variant = uint16_t(variant);
        peer_name.clear();
        for (const char* h = hex; h[0] && h[1]; h += 2) {
          const char two[3] = {h[0], h[1], 0};
          peer_name.push_back(char(std::strtoul(two, nullptr, 16)));
        }
      }
    } else if (line.rfind("ENDED", 0) == 0) {
      ended = line.size() > 6 ? line.substr(6) : "ended";
    } else if (line.rfind("ERROR", 0) == 0) {
      error = line.size() > 6 ? line.substr(6) : "error";
      // A wrong code: the add-on waits for another one (coop_probe reads the next line).
      if (!connected) given = false;
    }
  }

  void Read() {
    std::string pending;
    char buf[4096];
    for (size_t got = 0; (got = ReadSome(buf, sizeof buf)) > 0;) {
      pending.append(buf, got);
      size_t nl;
      while ((nl = pending.find('\n')) != std::string::npos) {
        std::string line = pending.substr(0, nl);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pending.erase(0, nl + 1);
        OnLine(line);
      }
    }
    std::lock_guard lock(mutex);
    if (ended.empty()) ended = "the add-on stopped";
  }

#ifdef _WIN32
  size_t ReadSome(char* buf, size_t size) {
    DWORD got = 0;
    return ReadFile(out, buf, DWORD(size), &got, nullptr) ? got : 0;
  }

  bool Start(const std::filesystem::path& exe, const std::vector<std::string>& args) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE child_in = nullptr, child_out = nullptr;
    if (!CreatePipe(&child_in, &in, &sa, 0)) return false;
    if (!CreatePipe(&out, &child_out, &sa, 0)) {
      CloseHandle(child_in);  // ours alone; `in` goes with the Addon (review 2026-12-18)
      return false;
    }
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = child_in;
    si.hStdOutput = child_out;
    si.hStdError = child_out;
    PROCESS_INFORMATION pi{};
    std::wstring command = ProcessCommandLine(exe, args);
    const std::wstring dir = exe.parent_path().wstring();
    const bool ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   dir.c_str(), &si, &pi) != 0;
    CloseHandle(child_in);
    CloseHandle(child_out);
    if (!ok) return false;
    // Its guest window comes to the front once connected (the add-on's Activate): allowed while we are in front.
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    process = pi.hProcess;
    reader = std::thread([this] { Read(); });
    return true;
  }

  void Write(const std::string& line) {
    const std::string data = line + "\n";
    DWORD put = 0;
    if (in) WriteFile(in, data.data(), DWORD(data.size()), &put, nullptr);
  }

  // The add-on ends by itself then: it tells the friend and closes the port it had the router open (its
  // net/router_port.cpp). "END" for one that is connected or connecting, the closed pipe for one that waits for a code.
  std::chrono::steady_clock::time_point asked_to_end{};
  void AskToEnd() {
    if (!in) return;
    asked_to_end = std::chrono::steady_clock::now();
    Write("END");
    CloseHandle(in);
    in = nullptr;
  }

  bool Running() const { return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT; }
  void WaitEnd(int ms) const {
    if (process) WaitForSingleObject(process, DWORD(ms));
  }

  ~Addon() {
    // Time for that, usually a fraction of it; an add-on from before 2026-12-24 is ended after it.
    if (Running()) {
      AskToEnd();
      const auto until = asked_to_end + std::chrono::milliseconds(800), now = std::chrono::steady_clock::now();
      if (now < until) WaitEnd(int(std::chrono::duration_cast<std::chrono::milliseconds>(until - now).count()));
      if (Running()) TerminateProcess(process, 0);
    }
    if (in) CloseHandle(in);
    if (reader.joinable()) reader.join();  // the pipe closes with the process
    if (out) CloseHandle(out);
    if (process) CloseHandle(process);
  }
#else
  size_t ReadSome(char* buf, size_t size) { return size_t(std::max<int64_t>(ReadFromProcess(out, buf, size), 0)); }

  bool Start(const std::filesystem::path& exe, const std::vector<std::string>& args) {
    // A launcher from before the Linux add-on doesn't know, updating itself to this one, that this file is a program too.
    MakeExecutable(exe);
    process = SpawnProcessPiped(exe, args, exe.parent_path(), in, out);
    if (!process) return false;
    reader = std::thread([this] { Read(); });
    return true;
  }

  void Write(const std::string& line) {
    if (in >= 0) WriteToProcess(in, line + "\n");
  }

  // As on Windows: the add-on tells the friend and closes the router's port by itself.
  std::chrono::steady_clock::time_point asked_to_end{};
  void AskToEnd() {
    if (in < 0) return;
    asked_to_end = std::chrono::steady_clock::now();
    Write("END");
    ClosePipe(in);
  }

  bool Running() const { return IsProcessRunning(process); }
  void WaitEnd(int ms) const { IsProcessRunning(process, uint32_t(ms)); }

  ~Addon() {
    if (Running()) {
      AskToEnd();
      const auto until = asked_to_end + std::chrono::milliseconds(800), now = std::chrono::steady_clock::now();
      if (now < until) WaitEnd(int(std::chrono::duration_cast<std::chrono::milliseconds>(until - now).count()));
    }
    TerminateAndCloseProcess(process);
    ClosePipe(in);
    if (reader.joinable()) reader.join();  // its output closes with the process
    ClosePipe(out);
  }
#endif
};

// A kicked friend's add-on on its way out.
struct CoopScreen::Leaving {
  std::unique_ptr<Addon> addon;
  int slot = 0;
  std::chrono::steady_clock::time_point until;
};

CoopScreen::CoopScreen() : seats_(std::make_unique<SeatRow>()) {}
CoopScreen::~CoopScreen() {
  // All at once: each Addon waits for its own end, and together that is one wait.
  for (auto& a : addons_) {
    if (a) a->AskToEnd();
  }
  for (auto& l : leaving_) l->addon->AskToEnd();
}

void CoopScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

void CoopScreen::OpenTogether(std::filesystem::path background) {
  open_ = true;
  // Still running from before (the guest's window, a game being hosted, a lobby): its state, not a new choice.
  for (const auto& a : addons_) {
    if (a && a->Running()) return;
  }
  for (auto& a : addons_) a.reset();
  slot_ = 0;
  friend_slots_ = 1;
  has_game_ = false;
  background_ = std::move(background);
  mode_ = Mode::kChoose;
  HubLog("coop: Play together");
}

bool CoopScreen::TakeHostPick() {
  const bool pick = host_pick_;
  host_pick_ = false;
  return pick;
}

void CoopScreen::Host(size_t game, const std::filesystem::path& exe, std::filesystem::path background,
                      std::function<bool()> start_game, int friend_slots, bool own_copies,
                      std::function<bool()> game_runs) {
  open_ = true;
  for (const auto& a : addons_) {
    if (a && a->Running()) return;
  }
  // A lobby from before (its game ended and the friends' add-ons with it): every slot starts free (code review
  // 2026-12-14: an old slot showed "Ended" and couldn't invite, and a dropped one brought the launcher up).
  for (auto& a : addons_) a.reset();
  for (auto& c : copied_) c.clear();
  front_ = false;
  has_game_ = true;
  game_ = game;
  exe_ = exe;
  background_ = std::move(background);
  start_game_ = std::move(start_game);
  friend_slots_ = std::clamp(friend_slots, 1, kFriendSlots);
  slot_ = 0;
  HubLog(std::string("coop: hosting ") + AllGames()[game].name_en +
         (friend_slots_ > 1 ? ", " + std::to_string(friend_slots_) + " friend slots" : std::string()));
  own_copies_ = false;
  can_own_ = own_copies;
  host_slots_ = friend_slots_;
  game_runs_ = std::move(game_runs);
  if (can_own_) {
    mode_ = Mode::kWay;
    return;
  }
  StartAddon(true);
  if (!addon()) mode_ = Mode::kChoose;  // it said why (Message)
}

std::vector<std::string> CoopScreen::OwnCopyArgs() const {
  if (!own_copies_) return {};
  const bool host = mode_ != Mode::kJoin;
  // The game's own switch for playing over a network without Activision's servers, the addresses, and where the parties'
  // descriptions lie (SuperChargersRecomp online_party_hook.cpp, the SDK's system link).
  std::vector<std::string> args{"--cl=--lanmatchmaking", "--system_link_live=true",
                                std::string("--system_link_address=") + (host ? kHostGame : kGuestGame),
                                std::string("--system_link_peers=") + (host ? kGuestGame : kHostGame),
                                "--online_party_folder=" + PathUtf8(PartyFolder())};
  if (!host) args.emplace_back("--online_party_join=true");
  if (g_loopback_net) args.push_back("--system_link_loopback_net=" + std::to_string(g_loopback_net));
  return args;
}

bool CoopScreen::TakeGuestGame() {
  Addon* const guest = addons_[0].get();
  if (!guest || mode_ != Mode::kJoin || own_copies_) return false;
  {
    std::lock_guard lock(guest->mutex);
    if (!guest->connected || !guest->own_game || !guest->ended.empty()) return false;
  }
  own_copies_ = true;
  HubLog("coop: connected as the guest, both play their own copy");
  return true;
}

void CoopScreen::GuestGameStarted(bool started, const std::string& why) {
  guest_game_ = started;
  if (started) return;  // hidden with the game; HostGameEnded lets go of the add-on after it
  own_copies_ = false;
  if (addons_[0]) SayGoodbye(0);
  StopAddon();
  open_ = true;
  Message(why);
}

void CoopScreen::Message(const std::string& text) {
  message_ = text;
  message_until_ = ImGui::GetTime() + 5.0;
}

// Join's first step (decision #64): whether the guest's figures keep what they earn at the friend's, as two framed
// cards like the first screen's, saving first (the owner's default, 2026-12-08). The figure is picked in the game:
// the host's portal menu, opened with the guest's controller, lists the guest's own figures (the add-on's
// --figures-dir=, the profile's figure folder).
void CoopScreen::DrawSaveChoice(float width, float top, float bottom, float u, bool back) {
  // texts: 1 with 0
  // texts: 3 with 2
  static const TwoCards kChoices[2] = {
      {"Fortschritt speichern", "Save my progress",
       "EP, Gold und H\xC3\xBC" "te, die deine Figuren bei deinem Freund bekommen, kommen in deine Dateien.",
       "The XP, gold and hats your figures earn in your friend's game are saved to your files."},
      {"Nur ausprobieren", "Just try it out", "Deine Figuren bleiben, wie sie sind.", "Your figures stay as they are."},
  };
  if (DrawTwoCards(width, top, bottom, u, kChoices, save_choice_,
                   german_ ? "Im Spiel \xC3\xB6" "ffnest du mit deinem Controller das Portal-Men\xC3\xBC und w\xC3\xA4hlst einen aus. "
                             "Die Story speichert das Spiel deines Freundes."
                           : T("In the game, open the portal menu with your controller and pick one. Your friend's game saves the story."),
                   // Players missed it as the second half of a small line and thought they need real toys (a video, 2026-12-25).
                   figures_there_ ? (german_ ? "Deine eigenen Skylander kommen mit, ganz ohne Portal und echte Figuren."
                                             : T("Your own Skylanders come along, no portal or real toys needed."))
                                  : (german_ ? "Du hast hier noch keine Skylander: Nimm im Spiel einfach einen von deinem Freund."
                                             : T("You have no Skylanders here yet: just take one of your friend's in the game.")))) {
    figure_no_save_ = save_choice_ == 1;
    StartAddon(false);
  }
  if (back) mode_ = Mode::kChoose;
}

void CoopScreen::DrawWayChoice(float width, float top, float bottom, float u, bool back) {
  // texts: 1 with 0
  // texts: 3 with 2
  static const TwoCards kWays[2] = {
      {"Jeder mit eigenem Spiel", "Each on their own copy",
       "Ihr spielt die Story im Koop, jeder auf seinem PC mit eigenem Bild und eigenen Figuren. Die Story speichert dein Spiel.",
       "You play the story in co-op, each on your own PC with your own picture and figures. Your game saves the story."},
      {"Mein Spiel teilen", "Share my game",
       "Dein Freund sieht dein Spiel und spielt als Spieler 2 mit. Er braucht das Spiel nicht.",
       "Your friend sees your game and plays along as player 2. They don't need the game."},
  };
  if (DrawTwoCards(width, top, bottom, u, kWays, way_choice_,
                   german_ ? "F\xC3\xBCr \xE2\x80\x9EJeder mit eigenem Spiel\xE2\x80\x9C braucht dein Freund SuperChargers "
                             "und Core of Light auch in der "
                             "neuesten Version."
                           : T("For \"Each on their own copy\" your friend needs SuperChargers and Core of Light too, both in the "
                             "latest version."))) {
    own_copies_ = way_choice_ == 0;
    if (own_copies_ && game_runs_ && game_runs_()) {
      own_copies_ = false;
      Message(german_ ? "SuperChargers l\xC3\xA4uft schon: Beende es zuerst" : T("SuperChargers is already running: close it first"));
      return;
    }
    friend_slots_ = own_copies_ ? 1 : host_slots_;
    StartAddon(true);
    if (!addon()) mode_ = Mode::kChoose;  // it said why (Message)
    return;
  }
  if (back) mode_ = Mode::kChoose;
}

bool CoopScreen::DrawTwoCards(float width, float top, float bottom, float u, const TwoCards (&cards)[2], int& chosen_card,
                              const char* note, const char* lead) {
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float avail_w = width - 80 * u, gap = 32 * u, note_h = (lead ? 118 : 80) * u;
  const float avail_h = bottom - top - note_h;
  const bool side = avail_w >= 860 * u;
  const float card_w = side ? std::min((avail_w - gap) * 0.5f, 520 * u) : std::min(avail_w, 720 * u);
  const float card_h = side ? std::min(avail_h, 240 * u) : std::min((avail_h - gap * 0.5f) * 0.5f, 200 * u);
  const float x0 = side ? (width - 2 * card_w - gap) * 0.5f : (width - card_w) * 0.5f;
  const float y0 = top + (avail_h - (side ? card_h : 2 * card_h + gap * 0.5f)) * 0.4f;
  if (Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow)) {
    chosen_card = 0;
  }
  if (Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow) ||
      Pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow)) {
    chosen_card = 1;
  }
  bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
  float cards_bottom = y0;
  for (int i = 0; i < 2; ++i) {
    const ImVec2 a = side ? ImVec2{x0 + float(i) * (card_w + gap), y0} : ImVec2{x0, y0 + float(i) * (card_h + gap * 0.5f)};
    const ImVec2 b{a.x + card_w, a.y + card_h};
    cards_bottom = std::max(cards_bottom, b.y);
    if (Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) chosen_card = i;
    if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      chosen_card = i;
      go = true;
    }
    const bool chosen = chosen_card == i;
    const float s = card_h / 420.0f;
    DrawCardFrame(dl, a, b, 26 * s, s, chosen);
    // The guest's portal: gold on the chosen card.
    const float pad = 30 * u, r = std::min(card_h * 0.22f, 52 * u);
    const ImVec2 c{a.x + pad + r, a.y + card_h * 0.5f};
    DrawPortalEmblem(dl, c, r, chosen ? kGameSide : kOtherSide, chosen ? kGameCore : kOtherCore);
    const float tx = c.x + r + 28 * u, tw = b.x - pad - tx;
    Text(dl, bold_, 26 * u, {tx, a.y + card_h * 0.5f - 46 * u}, kWhite, german_ ? cards[i].title_de : T(cards[i].title_en, cards[i].title_de));
    Text(dl, regular_, 18 * u, {tx, a.y + card_h * 0.5f - 8 * u}, kDim, german_ ? cards[i].text_de : T(cards[i].text_en, cards[i].text_de),
         tw);
  }
  float note_y = cards_bottom + 26 * u;
  if (lead) {
    Text(dl, bold_, 24 * u, {x0, note_y}, kWhite, lead, width - 2 * x0);
    note_y += 38 * u;
  }
  Text(dl, regular_, 18 * u, {x0, note_y}, kWhite, note, width - 2 * x0);  // on the bright sky, dimmed it was hard to read
  return go;
}

void CoopScreen::StartAddon(bool host, bool game_running, int slot) {
  slot = std::clamp(slot, 0, kFriendSlots - 1);
  leave_until_ = 0;
  const std::filesystem::path addon = CoopAddonPath();
  if (addon.empty()) {
    Message(german_ ? "Das Koop-Programm fehlt" : T("The co-op add-on is missing"));
    return;
  }
  // The host's game starts once the friend is connected (Draw): the launcher hides while a game runs, and the codes
  // have to go back and forth before that. The add-on waits up to 2 minutes for the game's window.
  game_started_ = game_running;
  returning_slot_ = game_running ? slot : -1;
  handed_over_ = false;
  // The slot's last add-on may still be saying goodbye, and only one host program can hold a slot.
  for (auto& l : leaving_) {
    if (l->slot == slot) l->addon->WaitEnd(700);
  }
  std::erase_if(leaving_, [slot](const auto& l) { return l->slot == slot; });
  copied_[slot].clear();
  addons_[slot] = std::make_unique<Addon>();
  addons_[slot]->slot = slot;
  std::vector<std::string> args;
  if (host) {
    args = {"host", "--game=" + PathUtf8(exe_.filename())};
  } else {
    args = {"join"};
  }
  // Its own log file names both PCs' addresses; what a problem report needs of a session is in the launcher's log
  // (coop_report.h).
  args.push_back("--no-log");
  if (show_me_) args.push_back(MeOption());
  if (host && mbit_ > 0) args.push_back("--kbps=" + std::to_string(mbit_ * 1000));
  // Friend 2 and 3: their own pad block, players 3 and 4 (SkylandersCoop --slot). Slot 0 without it, as before.
  if (host && slot > 0) args.push_back("--slot=" + std::to_string(slot));
  // Own copies: the add-on is the line between the two games. A guest that can do it says so; the host decides.
  if (!host) own_copies_ = guest_game_ = false;
  if (host ? own_copies_ : guest_can_own_) {
    // Descriptions of an earlier session go. While the host's game runs on its own one stays: it writes it once, and a friend
    // invited again needs it.
    std::error_code ec;
    if (host && game_running) {
      std::filesystem::remove(PartyFolder() / "party_7F000003.bin", ec);
    } else {
      std::filesystem::remove_all(PartyFolder(), ec);
    }
    std::filesystem::create_directories(PartyFolder(), ec);
    const std::string own = host ? kHostGame : kGuestGame, other = host ? kGuestGame : kHostGame;
    args.push_back("--game-link=" + own + "," + other + "," + PathUtf8(PartyFolder()) + "," + std::to_string(g_loopback_net));
    if (host) args.push_back("--own-game=SuperChargers");
  }
  // The lobby starts the game by hand once everyone is in: a connected friend's add-on waits for its window meanwhile
  // (half an hour; on its own the add-on waits 2 minutes).
  if (host && friend_slots_ > 1 && !game_running) args.push_back("--window-wait=1800");
  // Join: the profile's figure folder, for the list in the host's portal menu (decision #64).
  if (!host) {
    std::string dir = PathUtf8(FiguresDir());
    while (!dir.empty() && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();
    if (!dir.empty()) args.push_back("--figures-dir=" + dir);
    if (figure_no_save_) args.push_back("--no-figure-save");
    if (kLinuxBuild && german_) args.push_back("--lang=de");  // the line in its window: how to leave with the controller
  }
  if (!addons_[slot]->Start(addon, args)) {
    addons_[slot].reset();
    Message(german_ ? "Das Koop-Programm lie\xC3\x9F sich nicht starten" : T("Could not start the co-op add-on"));
    return;
  }
  slot_ = slot;
  mode_ = host ? Mode::kHost : Mode::kJoin;
  // No file name: logs go into public reports.
  HubLog(std::string("coop: add-on started, ") +
         (host ? (slot ? "host, friend " + std::to_string(slot + 1) : std::string("host")) +
                     (mbit_ > 0 ? ", up to " + std::to_string(mbit_) + " Mbit/s" : std::string(", Mbit/s automatic"))
               : std::string(figure_no_save_ ? "join, figures not saved" : "join, figures saved")) +
         (host && own_copies_ ? ", own copies" : ""));
}

void CoopScreen::LetGo(int slot) {
  if (addons_[slot] && addons_[slot]->Running()) {
    SayGoodbye(slot);
  } else {
    addons_[slot].reset();
    copied_[slot].clear();
  }
}

void CoopScreen::StopAddon() {
  for (int slot = 0; slot < kFriendSlots; ++slot) LetGo(slot);
  slot_ = 0;
  mode_ = Mode::kChoose;
}

bool CoopScreen::DroppedSlot(int slot) const {
  const auto& a = addons_[slot];
  if (!a) return false;
  std::lock_guard lock(a->mutex);
  return a->connected && a->ended.rfind("connection", 0) == 0;
}

bool CoopScreen::InSlot(int slot) const {
  const auto& a = addons_[slot];
  if (!a) return false;
  std::lock_guard lock(a->mutex);
  return a->connected && a->ended.empty();  // an error alone doesn't end it (SlotState::running)
}

bool CoopScreen::AnyConnected() const {
  for (int slot = 0; slot < kFriendSlots; ++slot) {
    if (InSlot(slot)) return true;
  }
  return false;
}

void CoopScreen::Kick(int slot) {
  if (!addons_[slot]) return;
  HubLog("coop: friend " + std::to_string(slot + 1) + " was sent home by the host");
  SayGoodbye(slot);
  kick_slot_ = -1;
  if (returning_slot_ == slot) returning_slot_ = -1;
}

void CoopScreen::SayGoodbye(int slot) {
  auto leaving = std::make_unique<Leaving>();
  leaving->addon = std::move(addons_[slot]);
  leaving->slot = slot;
  // It tells the friend's side (a planned end, no drop there) and ends by itself within half a second; an add-on from
  // before 2026-12-16 doesn't know the line and is ended here.
  leaving->until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  leaving->addon->AskToEnd();
  leaving_.push_back(std::move(leaving));
  copied_[slot].clear();
}

void CoopScreen::DropLeaving() {
  const auto now = std::chrono::steady_clock::now();
  std::erase_if(leaving_, [now](const auto& l) { return !l->addon->Running() || now >= l->until; });
}

void CoopScreen::OpenOverGame() {
  if (!hosting() || front_) return;
  front_ = true;
  seats_anew_ = true;
  open_ = true;
  returning_slot_ = -1;
  kick_slot_ = -1;
  leave_until_ = 0;
  HubLog("coop: the host opened the lobby over the game");
}

void CoopScreen::ForgetDropped() {
  for (int slot = 0; slot < kFriendSlots; ++slot) {
    if (!DroppedSlot(slot)) continue;
    addons_[slot].reset();
    copied_[slot].clear();
  }
}

int CoopScreen::LobbyGap() const {
  int gap = -1;
  for (int slot = 0; slot < friend_slots_; ++slot) {
    const bool in = InSlot(slot);
    if (!in && gap < 0) gap = slot;
    if (in && gap >= 0) return gap;
  }
  return -1;
}

void CoopScreen::PollWhileHidden() {
  DropLeaving();
  if (front_ || !hosting()) return;
  for (int slot = 0; slot < friend_slots_; ++slot) {
    if (!DroppedSlot(slot)) continue;
    front_ = true;
    seats_anew_ = true;
    open_ = true;
    slot_ = slot;
    // Not an invitation from before that came in meanwhile: Draw would hide the launcher again at once, for ever.
    returning_slot_ = -1;
    kick_slot_ = -1;
    std::string why;
    {
      std::lock_guard lock(addons_[slot]->mutex);
      why = addons_[slot]->ended;
    }
    HubLog((friend_slots_ > 1 ? "coop: friend " + std::to_string(slot + 1) + "'s " : std::string("coop: the friend's ")) +
           why + ", the launcher comes up over the game (invite again)");
    return;
  }
}

void CoopScreen::StartLobbyGame() {
  game_started_ = true;
  int in = 0;
  for (int slot = 0; slot < kFriendSlots; ++slot) {
    if (!addons_[slot]) continue;
    if (InSlot(slot)) {
      ++in;
      continue;
    }
    LetGo(slot);
  }
  HubLog("coop: the host starts the game with " + std::to_string(in) + (in == 1 ? " friend" : " friends"));
  if (start_game_ && !start_game_()) {  // the launcher says why (Message)
    for (int slot = 0; slot < kFriendSlots; ++slot) {
      if (addons_[slot]) SayGoodbye(slot);
    }
    StopAddon();
  }
}

void CoopScreen::GuestEnded() {
  Addon* const guest = addons_[0].get();
  if (!guest || mode_ != Mode::kJoin || !handed_over_) return;
  // The reader thread takes the add-on's last line after its process ended: a moment for it (at most 0.5 s).
  for (int i = 0; i < 20; ++i) {
    {
      std::lock_guard lock(guest->mutex);
      if (!guest->ended.empty()) break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  bool host_quit = false;  // the host ended on purpose (SkylandersCoop 9c2d592: its quit message)
  {
    std::lock_guard lock(guest->mutex);
    host_quit = guest->ended.rfind("the host ended", 0) == 0;
  }
  if (Dropped()) {
    open_ = true;
    HubLog("coop: the connection to the host dropped, join again offered");
  } else if (host_quit) {
    open_ = true;  // a word on it, not a silent return to the start screen
    HubLog("coop: the host ended the session");
  }
}

void CoopScreen::HostGameEnded() {
  if (guest_game_) {  // the guest's own copy
    guest_game_ = own_copies_ = false;
    bool host_gone = false;  // the host ended or the line dropped while it ran: a word on it, and "Join again"
    if (addons_[0]) {
      std::lock_guard lock(addons_[0]->mutex);
      host_gone = addons_[0]->ended.rfind("the host ended", 0) == 0 || addons_[0]->ended.rfind("connection", 0) == 0;
    }
    if (host_gone) {
      open_ = true;
      HubLog("coop: the friend was gone before this copy ended, join again offered");
      return;
    }
    if (addons_[0]) SayGoodbye(0);  // the friend is told, nothing to come back to
    StopAddon();
    open_ = false;
    return;
  }
  if (!hosting()) return;
  // The add-ons see the game's window go and end by themselves; asked to as well, so that nobody's friend sees a
  // dropped connection. One still waiting for a reply code has nobody to tell.
  // One that saw the window go first (its ENDED is there already) still needs the half second for its closing numbers,
  // which a problem report wants (2026-12-21: ended right here, the report had none of a normal session's).
  for (int slot = 0; slot < kFriendSlots; ++slot) {
    bool played = false;
    if (const auto& a = addons_[slot]) {
      std::lock_guard lock(a->mutex);
      played = a->connected;
    }
    if (played) SayGoodbye(slot);
  }
  StopAddon();
  returning_slot_ = -1;
  open_ = false;
  front_ = false;
}

void* CoopScreen::TakeStartedProcess() {
  Addon* const guest = addons_[0].get();
  if (!guest || handed_over_ || mode_ != Mode::kJoin) return nullptr;
  {
    std::lock_guard lock(guest->mutex);
    // Not with an error (the add-on may run on without its window, and the launcher would wait hidden for it).
    if (!guest->connected || !guest->ended.empty() || !guest->error.empty() || !guest->process) return nullptr;
    // Which kind of session it is comes a moment after the connection: the guest's own copy starts then (TakeGuestGame).
    // An add-on that never says it (one of the player's own, older than own copies): after 4 s it is the shared game.
    if (guest->own_game) return nullptr;
    if (!guest->picture && std::chrono::steady_clock::now() - guest->connected_at < std::chrono::seconds(4)) return nullptr;
  }
  // A handle of the launcher's own: main.cpp closes the one it waits on, the Addon keeps its own.
#ifdef _WIN32
  HANDLE copy = nullptr;
  if (!DuplicateHandle(GetCurrentProcess(), guest->process, GetCurrentProcess(), &copy,
                       SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, 0)) {
    return nullptr;
  }
#else
  void* const copy = ShareProcessHandle(guest->process);
#endif
  handed_over_ = true;
  HubLog("coop: connected as the guest, the launcher waits hidden for the guest window");
  return copy;
}

void CoopScreen::Draw(float width, float height) {
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("coop", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  // The start screen's sky; over the running game a dark page instead, so it is plain that the game goes on.
  if (front_ || !DrawSky(dl, width, height)) {
    DrawBackdrop(dl, width, height, background_);
    if (front_) dl->AddRectFilled({0, 0}, {width, height}, Rgba(4, 8, 22, 150));
  }
  const Game* const game = has_game_ && mode_ != Mode::kJoin && mode_ != Mode::kSave ? &AllGames()[game_] : nullptr;
  // The add-ons see the game's window go a moment before the launcher sees its process end. (Not over(): a friend sent
  // home is over as well.)
  bool ended = false;
  for (int slot = 0; front_ && slot < friend_slots_; ++slot) {
    ended = ended || ReadSlot(slot).ended.rfind("the game's window", 0) == 0;
  }
  const char* title = ended    ? (german_ ? "Das Spiel ist zu Ende" : T("The game has ended"))
                      : front_ ? (german_ ? "Das Spiel l\xC3\xA4uft weiter" : T("The game goes on"))
                      : game   ? (german_ ? game->name_de : game->name_en)
                      : mode_ == Mode::kChoose ? (german_ ? "Zusammen spielen (Beta)" : T("Play together (beta)"))
                                               : (german_ ? "Bei einem Freund mitspielen" : T("Join a friend"));
  const float band_bottom = DrawTitleTagCentered(dl, bold_, width * 0.5f, 24 * u, 32 * u, u, title);
  const float top = band_bottom + 58 * u;
  // The bar at the bottom, as on the start screen.
  const float bar_l = 40 * u, bar_r = width - 40 * u, bar_t = height - 112 * u, bar_b = height - 36 * u;
  const float bottom = bar_t - 18 * u;
  const bool back = Pressed(ImGuiKey_GamepadFaceRight, ImGuiKey_Escape);
  // Invited over the running game and in: the launcher hides again (main.cpp).
  if (front_ && returning_slot_ >= 0 && InSlot(returning_slot_)) {
    HubLog("coop: friend " + std::to_string(returning_slot_ + 1) + " is in, back to the game");
    returning_slot_ = -1;
    front_ = false;
    open_ = false;
  }
  if (leave_until_ > 0 && ImGui::GetTime() >= leave_until_) leave_until_ = 0;
  message_on_card_ = false;
  trying_ = false;

  std::vector<BarHint> hints;
  // The cards come in anew when the screen opens, or opens again over the game.
  if (seats_anew_ || ImGui::GetFrameCount() > seats_frame_ + 1) seats_->Reset();
  seats_anew_ = false;
  bool seats = mode_ == Mode::kHost || mode_ == Mode::kJoin;
  if (seats && !addon() && !FreeSlot()) {
    mode_ = Mode::kChoose;
    seats = false;
  }
  if (mode_ == Mode::kChoose) {
    DrawChoice(width, band_bottom + 34 * u, bottom, u, back);
    hints.push_back({"A", nullptr, Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose")});
    if (choice_ == 0) {  // only the host sends a picture
      if (Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_X)) mbit_ = NextMbit(mbit_);
      const std::string most = std::to_string(mbit_) + " Mbit/s";
      hints.push_back({"X", "X", Rgba(60, 120, 220),
                       german_ ? (mbit_ ? "Bildqualit\xC3\xA4t: bis " + most : "Bildqualit\xC3\xA4t: automatisch")
                               : (mbit_ ? T("Picture quality: up to ") + most : T("Picture quality: automatic"))});
    }
    if (Pressed(ImGuiKey_GamepadFaceUp, ImGuiKey_Y)) show_me_ = !show_me_;
    hints.push_back({"Y", "Y", Rgba(220, 180, 40),
                     german_ ? (show_me_ ? "Mein Name und Bild: an" : "Mein Name und Bild: aus")
                             : (show_me_ ? T("My name and picture: shown") : T("My name and picture: hidden"))});
  } else if (mode_ == Mode::kWay) {
    DrawWayChoice(width, band_bottom + 34 * u, bottom, u, back);
    hints.push_back({"A", nullptr, Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose")});
  } else if (mode_ == Mode::kSave) {
    DrawSaveChoice(width, band_bottom + 34 * u, bottom, u, back);
    hints.push_back({"A", nullptr, Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose")});
  } else if (seats) {
    seats_frame_ = ImGui::GetFrameCount();
    DrawSeats(width, band_bottom + 12 * u, top, bottom, u, back, hints);
  }
  hints.push_back({"B", nullptr, Rgba(200, 60, 60),
                   leave_until_ > 0 ? (german_ ? "Noch mal: alle trennen" : T("Again: disconnect everyone"))
                   : front_         ? (german_ ? "Zur\xC3\xBC" "ck zum Spiel" : T("Back to the game"))
                   : trying_        ? (german_ ? "Abbrechen" : T("Cancel"))
                                    : (german_ ? "Zur\xC3\xBC" "ck" : T("Back"))});

  DrawBottomBar(dl, {bar_l, bar_t}, {bar_r, bar_b}, u);
  static HintRowFit hint_row;
  const float hs = hint_row.Size(22 * u);
  // In the middle, as on the start screen, by the row's width in the last frame.
  static float hint_width = 0;
  const float hy = bar_t + (bar_b - bar_t - hs * 1.05f) * 0.5f;
  const float hx0 = std::max(bar_l + 28 * u, (bar_l + bar_r - hint_width) * 0.5f);
  float hx = hx0;
  for (const BarHint& hint : hints) hx = Hint(dl, bold_, hs, {hx, hy}, hint.button, hint.color, hint.label.c_str(), hint.key);
  hint_row.End(hx0, hx, hx0 + bar_r - bar_l - 56 * u);
  hint_width = hx - hx0 - hs;  // without the gap behind the last one
  // A short note (a missing add-on) at the top right, as on every page; on a card being invited it stands on the card.
  if (!message_.empty() && ImGui::GetTime() < message_until_ && !message_on_card_) {
    DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {width - 40 * u, 18 * u}, true, std::min(560 * u, width - 80 * u), u,
               NoticeKind::kInfo, message_);
  }
  ImGui::End();
}

// Host or Join: two wide cards side by side (stacked when the window is narrow, handheld mode), each with a picture:
// the game that runs here, or a portal with the light of someone else's.
int CoopScreen::NextMbit(int mbit) {
  static constexpr int kMbitSteps[] = {10, 15, 25, 40};
  for (int step : kMbitSteps) {
    if (step > mbit) return step;
  }
  return 0;
}

void CoopScreen::DrawChoice(float width, float top, float bottom, float u, bool back) {
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  struct Choice {
    const char* title_de;
    const char* title_en;
    const char* text_de;
    const char* text_en;
  };
  // texts: 1 with 0
  // texts: 3 with 2
  static const Choice kChoices[] = {
      {"Gastgeber sein", "Host a game", "Das Spiel l\xC3\xA4uft hier. Deine Freunde sehen es und spielen mit.",
       "The game runs here. Your friends see it and play along."},
      {"Bei einem Freund mitspielen", "Join a friend",
       "Das Spiel l\xC3\xA4uft bei deinem Freund. Du siehst es hier und spielst mit Controller oder Tastatur mit.",
       "The game runs on your friend's PC. You see it here and play along with your controller or keyboard."},
  };
  const float avail_w = width - 80 * u, avail_h = bottom - top, gap = 32 * u;
  const bool side = avail_w >= 860 * u;
  const float card_w = side ? std::min((avail_w - gap) * 0.5f, 490 * u) : std::min(avail_w, 720 * u);
  const float card_h = side ? std::min(avail_h, 384 * u) : std::min((avail_h - gap * 0.5f) * 0.5f, 250 * u);
  const float x0 = side ? (width - 2 * card_w - gap) * 0.5f : (width - card_w) * 0.5f;
  const float y0 = top + (avail_h - (side ? card_h : 2 * card_h + gap * 0.5f)) * 0.4f;
  if (Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow)) {
    choice_ = 0;
  }
  if (Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow) ||
      Pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow)) {
    choice_ = 1;
  }
  if (!kCanHost) choice_ = 1;
  bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
  for (int i = 0; i < 2; ++i) {
    const ImVec2 a = side ? ImVec2{x0 + float(i) * (card_w + gap), y0} : ImVec2{x0, y0 + float(i) * (card_h + gap * 0.5f)};
    const ImVec2 b{a.x + card_w, a.y + card_h};
    const bool can = i == 1 || kCanHost;
    if (can && Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) choice_ = i;
    if (can && Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      choice_ = i;
      go = true;
    }
    const bool chosen = choice_ == i;
    DrawCardFrame(dl, a, b, 28 * u, u, chosen);
    // The picture, inside the frame's dark line.
    const float in = 9.5f * u, round = 28 * u - in;
    const ImVec2 pa{a.x + in, a.y + in}, pb{b.x - in, a.y + card_h * 0.52f};
    ImTextureID picture{};
    if (i == 0 && !background_.empty()) picture = LoadTexture(background_);
    if (picture) {
      // A wide picture (16:9) covering it, what hangs over cut off evenly.
      const float want = (pb.x - pa.x) / std::max(1.0f, pb.y - pa.y), have = 16.0f / 9.0f;
      ImVec2 uv0{0, 0}, uv1{1, 1};
      if (want > have) {
        uv0.y = (1 - have / want) * 0.5f;
        uv1.y = 1 - uv0.y;
      } else {
        uv0.x = (1 - want / have) * 0.5f;
        uv1.x = 1 - uv0.x;
      }
      dl->AddImageRounded(picture, pa, pb, uv0, uv1, kWhite, round, ImDrawFlags_RoundCornersTop);
    } else {
      dl->AddRectFilled(pa, pb, i == 0 ? Rgba(34, 92, 88) : Rgba(22, 40, 88), round, ImDrawFlags_RoundCornersTop);
      const ImVec2 c{(pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f};
      const float r = (pb.y - pa.y) * 0.5f;
      dl->PushClipRect(pa, pb, true);
      for (int k = 9; k > 0; --k) {
        dl->AddCircleFilled(c, r * (0.45f + 0.16f * float(k)),
                            i == 0 ? Rgba(120, 220, 150, 12) : Rgba(110, 180, 255, 18), 64);
      }
      dl->PopClipRect();
      const float t = animations_ && chosen ? float(ImGui::GetTime()) : 0.0f;
      DrawPortalEmblem(dl, c, r * (0.66f + 0.02f * std::sin(t * 2.5f)), Rgba(255, 233, 168),
                       i == 0 ? Rgba(34, 92, 88) : Rgba(40, 78, 150));
    }
    // It fades into the card's panel.
    dl->AddRectFilledMultiColor({pa.x, pb.y - 34 * u}, {pb.x, pb.y + 1}, Rgba(30, 50, 92, 0), Rgba(30, 50, 92, 0),
                                Rgba(30, 50, 92), Rgba(30, 50, 92));
    const float pad = 28 * u, tw = card_w - 2 * pad, ty = pb.y + 8 * u;
    const char* name = german_ ? kChoices[i].title_de : T(kChoices[i].title_en, kChoices[i].title_de);
    const float ns = std::min(28 * u, 28 * u * tw / std::max(1.0f, TextWidth(bold_, 28 * u, name)));
    Text(dl, bold_, ns, {a.x + pad, ty}, can ? kWhite : kDim, name);
    const char* const about = can       ? (german_ ? kChoices[i].text_de : T(kChoices[i].text_en, kChoices[i].text_de))
                              : german_ ? "Dein eigenes Spiel teilen geht im Moment nur unter Windows."
                                        : T("Sharing your own game needs Windows for now.");
    Text(dl, regular_, 18 * u, {a.x + pad, ty + 42 * u}, Rgba(200, 210, 232), about, tw);
    if (!can) dl->AddRectFilled(pa, {pb.x, pb.y}, Rgba(8, 14, 32, 150), round, ImDrawFlags_RoundCornersTop);
  }
  // Host: the game first, with the start screen's cards (the launcher asks TakeHostPick); one picked already (the
  // add-on didn't start for it) starts again.
  if (go && choice_ == 0 && has_game_) {
    if (can_own_) {
      mode_ = Mode::kWay;
    } else {
      StartAddon(true);
    }
  }
  if (go && choice_ == 0 && !has_game_) {
    host_pick_ = true;
    open_ = false;
    HubLog("coop: host, the game is picked on the start screen");
  }
  if (go && choice_ == 1) {
    save_choice_ = 0;
    figures_there_ = CountFigures() > 0;
    mode_ = Mode::kSave;
  }
  if (back) open_ = false;
}

CoopScreen::SlotState CoopScreen::ReadSlot(int slot) const {
  SlotState s;
  const auto& a = addons_[slot];
  if (!a) return s;
  std::lock_guard lock(a->mutex);
  s.there = true;
  s.code = a->code;
  s.ended = a->ended;
  s.error = a->error;
  s.waiting = a->waiting;
  s.connected = a->connected;
  s.given = a->given;
  s.check_rtt = a->check_rtt;
  s.check_slow = a->check_slow;
  s.no_pad = a->no_pad;
  s.own_ready = a->own_ready;
  s.net = a->net;
  if (s.given) s.tried_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - a->given_at).count();
  s.name = a->peer_name;
  s.picture_id = a->peer_picture_id;
  s.picture_variant = a->peer_picture_variant;
  s.copied = !s.code.empty() && copied_[slot] == s.code;
  return s;
}

// The lobby, the one-friend invitation and the guest's side, all as a row of seats (coop_seats.h): the host first,
// then the friends; the guest sees the friend and themselves. A friend's card turns round for the codes, one step at a
// time. `line` is where the sentence under the title goes, the cards stand between `top` and `bottom`.
void CoopScreen::DrawSeats(float width, float line, float top, float bottom, float u, bool back,
                           std::vector<BarHint>& hints) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const bool host = mode_ == Mode::kHost;
  const ImU32 kA = Rgba(70, 170, 70), kX = Rgba(50, 120, 220), kY = Rgba(220, 180, 40), kB = Rgba(200, 60, 60);
  if (lobby()) {
    const int before = slot_;
    if (Pressed(ImGuiKey_GamepadL1, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_PageUp)) {
      slot_ = (slot_ + friend_slots_ - 1) % friend_slots_;
    }
    if (Pressed(ImGuiKey_GamepadR1, ImGuiKey_RightArrow) || Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_PageDown)) {
      slot_ = (slot_ + 1) % friend_slots_;
    }
    if (slot_ != before) message_until_ = leave_until_ = 0;
  }
  const SlotState s = ReadSlot(slot_);
  // One friend: the game starts as soon as they are in. The lobby starts it by hand (Y, StartLobbyGame).
  if (host && !lobby() && s.in() && !game_started_ && (!own_copies_ || s.own_ready)) {
    game_started_ = true;
    if (start_game_ && !start_game_()) {  // the launcher says why (Message)
      SayGoodbye(slot_);
      StopAddon();
      return;
    }
  }
  // Not once the add-on has ended (code review 2026-12-08: after its 30 s timeout an ERROR reset 'given' and the paste
  // button came back over a dead pipe); a wrong code's ERROR alone leaves it waiting for another, so that may paste
  // again.
  const bool copy_now = !s.code.empty() && !s.connected && s.ended.empty();
  const bool paste_now = s.there && s.ended.empty() && !s.given && !s.connected && (!host || !s.code.empty());
  const bool host_quit = s.host_quit() && !host;                   // the friend ended on purpose
  const bool over = (s.over() || s.friend_left()) && !s.dropped();
  const bool failed = s.there && !s.ended.empty() && !s.dropped() && !host_quit && !over;  // it never got going, or broke off
  const bool free = !s.there;
  const bool sure = host && kick_slot_ == slot_ && ImGui::GetTime() < kick_until_;

  // Both codes are out and the two PCs look for each other.
  auto trying = [&](const SlotState& f) {
    return f.running() && f.given && !f.connected && !f.waiting && !f.code.empty() && (host || f.copied);
  };
  auto reason_of = [&](const SlotState& f) {
    // The guest's side begins before the host has pasted the reply: what kind of routers it is can be said there at once,
    // that it takes long only after the friend's minute.
    const bool slow = trying(f) && (!host || f.tried_s >= 8);
    const CoopReason why = WhyNotConnected(f.net, f.error, slow, f.tried_s >= 60, f.there && !f.ended.empty() && !f.connected);
    return why == CoopReason::kSlow && !host && f.tried_s < 60 ? CoopReason::kNone : why;
  };
  trying_ = trying(s) && !front_;  // over the running game B goes back to it, and the invitation stays

  // What each card shows.
  auto text = [&](const char* de, const char* en) { return std::string(german_ ? de : T(en, de)); };
  auto player = [&](int number) { return text("Spieler ", "Player ") + std::to_string(number); };
  // The add-on's own words for a problem, or a player's where there are some: the card's video encoder was taken
  // (OBS recording, 2026-12-21) and the game's window needs it.
  auto problem = [&](const std::string& error) {
    if (error.rfind("--capture needs the hardware encoder", 0) == 0) {
      return text("Der Video-Encoder deiner Grafikkarte ist belegt. Beende OBS oder eine andere Aufnahme und lade "
                  "noch mal ein.",
                  "Your graphics card's video encoder is busy. Close OBS or any other recording, then invite again.");
    }
    if (error.rfind("both play their own copy of", 0) == 0 && host) {
      return text("Dein Freund braucht SuperChargers und Core of Light in der neuesten Version. Ohne geht \xE2\x80\x9EMein "
                  "Spiel teilen\xE2\x80\x9C.",
                  "Your friend needs SuperChargers and Core of Light in the latest version. Without them, use \"Share my game\".");
    }
    if (error.rfind("both play their own copy of", 0) == 0) {
      return text("Dein Freund m\xC3\xB6" "chte SuperChargers mit dir spielen, jeder mit eigenem Spiel. Daf\xC3\xBCr "
                  "brauchst du das Spiel "
                  "hier in der neuesten Version, oder dein Freund w\xC3\xA4hlt \xE2\x80\x9EMein Spiel teilen\xE2\x80\x9C.",
                  "Your friend wants to play SuperChargers with you, each on your own copy. For that you need the latest version "
                  "of the game here, or your friend can choose \"Share my game\".");
    }
    if (error.rfind("that is not a ", 0) == 0) {
      return host ? text("Das ist nicht die Antwort deines Freundes.", "That isn't your friend's reply.")
                  : text("Das ist nicht der Code deines Freundes.", "That isn't your friend's code.");
    }
    if (error.rfind("that code is from a newer", 0) == 0) return text("Verschiedene Versionen", "Different versions");
    // Linux: the picture needs the system's libavcodec, and it is missing or built without H.264; behind the colon the
    // add-on says which package brings it.
    // Not on SteamOS, which has it and can't install anything: there it is a fault to look at.
    if (error == "no H.264 decoder: SteamOS") {
      return text("Der Video-Decoder dieses Decks startet nicht. Bitte schick einen Bericht.",
                  "This Deck's video decoder didn't start. Please send a report.");
    }
    if (const std::string start = "no H.264 decoder: "; error.rfind(start, 0) == 0) {
      const std::string package = error.substr(start.size());
      return german_ ? "Diesem PC fehlt der H.264-Decoder f\xC3\xBCr das Bild. Installiere das Paket " + package +
                           " und tritt dann noch mal bei."
                     : texts::Fill(T("This PC has no H.264 decoder for the picture. Install the package %s, then join again."), {package});
    }
    return error;
  };
  auto button = [&](const char* glyph, const char* key, ImU32 color, std::string label, SeatLook::Button::State state) {
    return SeatLook::Button{glyph, key, color, std::move(label), state};
  };
  using ButtonState = SeatLook::Button::State;
  const bool note = !message_.empty() && ImGui::GetTime() < message_until_;

  SeatLook you;
  you.face = SeatLook::Face::kPlayer;
  you.name = text("Du", "You");
  if (const Profile& p = ActiveProfile(); p.has_picture) {
    if (const std::filesystem::path path = ProfilePicture(p); !path.empty()) {
      you.picture = LoadTexture(path);
    }
  }
  you.host = host;
  if (host) {
    you.light = SeatLook::Light::kOn;
    you.line1 = player(1);
    you.line2 = text("Das Spiel l\xC3\xA4uft hier", "The game runs here");
  } else {
    you.light = s.in() ? SeatLook::Light::kOn : SeatLook::Light::kOff;
    you.line1 = text("Du spielst mit", "You play along");
    if (s.in() && s.check_rtt >= 0) {
      you.line2 = std::to_string(s.check_rtt) + " ms" + (s.check_slow ? text(", langsam", ", slow") : "");
      if (s.check_slow) you.line2_color = kRed;
    }
    if (s.in() && s.no_pad) {
      you.line2 = text("Kein Controller gefunden", "No controller found");
      you.line2_color = kRed;
    }
    if (over) you.line2 = text("Fenster geschlossen", "Window closed");
  }

  auto friend_look = [&](int slot) {
    const SlotState f = slot == slot_ ? s : ReadSlot(slot);
    const bool chosen = slot == slot_, one = friend_slots_ == 1;
    SeatLook look;
    look.host = !host;
    look.name = one || !host ? text("Dein Freund", "Your friend")
                             : text("Freund ", "Friend ") + std::to_string(slot + 1);
    if (!f.name.empty()) look.name = f.name;
    if (f.picture_id != kNoPicture) {
      if (const std::filesystem::path path = FigurePicture(f.picture_id, f.picture_variant); !path.empty()) {
        look.picture = LoadTexture(path);
      }
    }
    look.line1 = host ? player(slot + 2) : text("Das Spiel l\xC3\xA4uft dort", "The game runs there");
    if (!f.there) {
      look.face = SeatLook::Face::kFree;
      look.name = text("Frei", "Free");
      if (chosen) look.buttons = {button("A", nullptr, kA, text("Einladen", "Invite"), ButtonState::kNow)};
      return look;
    }
    if (f.in()) {
      look.face = SeatLook::Face::kPlayer;
      look.light = SeatLook::Light::kOn;
      if (chosen && sure) {
        look.line2 = text("Noch mal X: wirklich rauswerfen?", "X again: really kick them?");
        look.line2_color = kRed;
      } else if (!f.error.empty()) {
        look.line2 = problem(f.error);
        look.line2_color = kRed;
      } else if (f.check_rtt >= 0 && host) {
        look.line2 = std::to_string(f.check_rtt) + " ms" + (f.check_slow ? text(", langsam", ", slow") : "");
        if (f.check_slow) look.line2_color = kRed;
      }
      return look;
    }
    if (f.dropped() || (!host && f.host_quit())) {
      look.face = SeatLook::Face::kPlayer;
      const bool lost = f.dropped();
      look.light = lost ? SeatLook::Light::kLost : SeatLook::Light::kOff;
      look.line2 = lost ? text("Verbindung weg", "Connection lost") : text("Hat das Spiel beendet", "Ended the game");
      if (lost) look.line2_color = kRed;
      if (chosen) {
        look.buttons = {button("A", nullptr, kA, host ? text("Wieder einladen", "Invite again")
                                                      : text("Wieder mitspielen", "Join again"), ButtonState::kNow)};
      }
      return look;
    }
    if (f.over() || f.friend_left()) {
      look.face = SeatLook::Face::kPlayer;
      if (host) look.line2 = f.friend_left() ? text("Hat sein Spiel beendet", "Closed their game") : text("Das Spiel ist zu", "The game is closed");
      if (chosen) {
        look.buttons = {button("A", nullptr, kA, host ? text("Wieder einladen", "Invite again")
                                                      : text("Wieder mitspielen", "Join again"), ButtonState::kNow)};
      }
      return look;
    }
    look.face = SeatLook::Face::kSteps;
    look.step = host ? player(slot + 2) : text("Dein Freund", "Your friend");
    if (!f.ended.empty()) {
      look.todo = text("Das hat nicht geklappt", "That didn't work");
      look.problem = f.ended.rfind("no own copy", 0) == 0 ? problem("both play their own copy of")
                     : reason_of(f) != CoopReason::kNone  ? std::string()  // the sentence under the title says it
                     : f.error.empty()                    ? f.ended
                                                          : problem(f.error);
      if (chosen) look.buttons = {button("A", nullptr, kA, text("Noch mal", "Try again"), ButtonState::kNow)};
      return look;
    }
    look.light = SeatLook::Light::kTurning;
    auto step = [&](int number) {
      return text(", Schritt ", ", step ") + std::to_string(number) + text(" von 2", " of 2");
    };
    if (host) {
      if (f.code.empty()) {
        look.todo = text("Erstelle deinen Code ...", "Making your code ...");
      } else if (f.given) {
        look.todo = f.waiting ? text("Warte auf das Spielfenster ...", "Waiting for the game's window ...")
                              : text("Verbinde ...", "Connecting ...");
        if (chosen && trying_) look.buttons = {button("B", nullptr, kB, text("Abbrechen", "Cancel"), ButtonState::kLater)};
      } else {
        look.step += step(f.copied ? 2 : 1);
        look.todo = f.copied ? text("F\xC3\xBCg die Antwort deines Freundes ein", "Paste your friend's reply")
                             : text("Schick deinem Freund diesen Code", "Send this code to your friend");
        look.buttons = {button("A", nullptr, kA, f.copied ? text("Kopiert", "Copied") : text("Kopieren", "Copy code"),
                               f.copied ? ButtonState::kDone : ButtonState::kNow),
                        button("X", "V", kX, text("Einf\xC3\xBCgen", "Paste"),
                               f.copied ? ButtonState::kNow : ButtonState::kLater)};
      }
    } else if (!f.given) {
      look.step += step(1);
      look.todo = text("F\xC3\xBCg den Code deines Freundes ein", "Paste your friend's code");
      look.buttons = {button("X", "V", kX, text("Einf\xC3\xBCgen", "Paste"), ButtonState::kNow)};
    } else if (f.code.empty()) {
      look.todo = text("Erstelle deine Antwort ...", "Making your reply ...");
    } else {
      look.step += step(2);
      look.todo = f.copied ? text("Warte, bis dein Freund sie eingef\xC3\xBCgt hat ...",
                                  "Waiting for your friend to paste it ...")
                           : text("Schick deinem Freund diese Antwort", "Send this reply to your friend");
      look.buttons = {button("A", nullptr, kA, f.copied ? text("Kopiert", "Copied") : text("Kopieren", "Copy reply"),
                             f.copied ? ButtonState::kDone : ButtonState::kNow)};
      if (trying_) look.buttons.push_back(button("B", nullptr, kB, text("Abbrechen", "Cancel"), ButtonState::kLater));
    }
    if (chosen && note) {
      look.problem = message_;
      message_on_card_ = true;
    } else if (!f.error.empty()) {
      look.problem = problem(f.error);
    }
    return look;
  };
  std::vector<SeatLook> looks;
  if (host) looks.push_back(you);
  for (int slot = 0; slot < (host ? friend_slots_ : 1); ++slot) looks.push_back(friend_look(slot));
  if (!host) looks.push_back(you);

  // The sentence under the title: what to do next, or how it went.
  std::string status;
  ImU32 status_col = Rgba(224, 234, 250);
  const int gap = host && lobby() && !game_started_ ? LobbyGap() : -1;
  const CoopReason reason = s.connected ? CoopReason::kNone : reason_of(s);
  if (reason != CoopReason::kNone) {
    status = CoopReasonText(reason, failed, german_);
    status_col = kGold;
  } else if (s.dropped()) {
    status = host ? text("Dein Freund ist nicht mehr verbunden. Das Spiel l\xC3\xA4uft weiter: Lad ihn mit einem neuen "
                         "Code wieder ein.",
                         "Your friend isn't connected any more. The game goes on: invite them again with a new code.")
                  : text("Die Verbindung zu deinem Freund ist beendet. Lass dir einen neuen Code schicken, um wieder "
                         "mitzuspielen.",
                         "The connection to your friend has ended. Ask them for a new code to join again.");
    status_col = kGold;
  } else if (host_quit) {
    status = text("Dein Freund hat das Spiel beendet. Lass dir einen neuen Code schicken, um wieder mitzuspielen.",
                  "Your friend ended the session. Ask them for a new code to join again.");
  } else if (over) {
    status = host && s.friend_left()
                 ? text("Dein Freund hat sein Spiel beendet. Du kannst ihn wieder einladen.", "Your friend closed their game. You can invite them again.")
             : host ? text("Das Spiel ist zu Ende.", "The game has ended.")
                  : text("Du hast das Fenster geschlossen. Lass dir einen neuen Code schicken, um wieder mitzuspielen.",
                         "You closed the window. Ask your friend for a new code to join again.");
  } else if (gap >= 0 && (free || s.in())) {
    // A friend after a free seat waits in the game until someone plays the player before theirs (Spyro's Adventure:
    // player 3 joins after player 2; code review 2026-12-14). Y still starts: a controller here may play that one.
    const std::string missing = std::to_string(gap + 2), mate = std::to_string(gap + 1);
    status = german_ ? "Erst kommt Spieler " + missing + ": Spiel ihn mit einem Controller hier oder lad Freund " + mate +
                           " ein."
                     : texts::Fill(T("Player %s comes first: play as them with a controller here, or invite friend %s."), {missing, mate});
    status_col = kGold;
  } else if (s.in()) {
    status = !host ? text("Verbunden: Das Spiel l\xC3\xA4uft im eigenen Fenster.", "Connected: the game is in its own window.")
             : lobby() && !game_started_
                 ? text("Lad noch jemanden ein oder starte das Spiel. Im Spiel \xC3\xB6" "ffnest du das hier mit F10 oder "
                        "Back + LB.",
                        "Invite someone else or start the game. During the game, F10 or Back + LB opens this.")
                 : text("Im Spiel \xC3\xB6" "ffnest du das hier mit F10 oder Back + LB.",
                        "During the game, F10 or Back + LB opens this.");
  } else if (free) {
    status = game_started_    ? text("Lad noch einen Freund ein: Er spielt mit seinem eigenen Controller mit.",
                                     "Invite one more friend: they play along with their own controller.")
             : AnyConnected() ? text("Lad noch jemanden ein oder starte das Spiel.", "Invite someone else or start the game.")
                              : text("Lad deine Freunde ein: Jeder bekommt seinen eigenen Code.",
                                     "Invite your friends: each of them gets a code of their own.");
  } else if (failed) {
    status = text("Mach einen neuen Code und versuch es noch mal.", "Make a new code and try again.");
    if (!host) status = text("Lass dir einen neuen Code schicken und versuch es noch mal.", "Ask for a new code and try again.");
  } else if (host && !s.given) {
    // A minute from it showing on the friend's side (the add-on's cmake/PatientIce.cmake). It was 39.5 s, and players
    // ran out of it (2026-12-08, 2026-12-23).
    status = s.copied ? text("Dein Freund bekommt daraus eine Antwort. F\xC3\xBCg sie hier innerhalb einer Minute ein.",
                             "Your friend pastes it and gets a reply. Paste that here within a minute.")
                      : text("Egal wie: Chat, Discord, Mail.", "Any way you like: a chat, Discord, an email.");
  } else if (!host && !s.given) {
    status = text("Dein Freund w\xC3\xA4hlt \xE2\x80\x9EGastgeber sein\xE2\x80\x9C und schickt dir seinen Code.",
                  "Your friend chooses \"Host a game\" and sends you their code.");
  } else if (!host && !s.code.empty()) {
    status = text("Dein Freund hat eine Minute, um sie einzuf\xC3\xBCgen.", "Your friend has a minute to paste it.");
  }
  if (!status.empty()) {
    // The place above the cards holds two lines: a longer sentence moves them down.
    const float wrap = width - 120 * u;
    if (status_col == kGold) {
      // A dark plate under a warning: gold on the bright game picture was hard to read.
      const ImVec2 size = FontFor(regular_, status)->CalcTextSizeA(18 * u, FLT_MAX, wrap, status.c_str());
      dl->AddRectFilled({(width - size.x) * 0.5f - 16 * u, line - 6 * u}, {(width + size.x) * 0.5f + 16 * u, line + size.y * 1.2f + 4 * u},
                        Rgba(7, 13, 38, 175), 10 * u);
    }
    const float under = CenteredText(dl, regular_, 18 * u, width * 0.5f, line, wrap, status_col, status, 1.2f);
    top = std::max(top, under + 4 * u);
  }

  const SeatRow::Click click = seats_->Draw(dl, regular_, bold_, width, top, bottom, u, looks, host ? slot_ + 1 : 0, animations_);
  bool a_pressed = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
  bool x_pressed = Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_V);
  if (click.seat >= (host ? 1 : 0)) {
    const int slot = host ? click.seat - 1 : 0;
    if (slot != slot_ && slot < friend_slots_ && host) {
      slot_ = slot;  // only chosen: its buttons are for the next click
      message_until_ = leave_until_ = 0;
      return;
    }
    if (click.button >= 0 && size_t(click.button) < looks[click.seat].buttons.size()) {
      const char glyph = looks[click.seat].buttons[click.button].glyph[0];
      (glyph == 'X' ? x_pressed : glyph == 'B' ? back : a_pressed) = true;
    }
  }

  if (a_pressed || x_pressed || Pressed(ImGuiKey_GamepadFaceUp, ImGuiKey_S) || ImGui::IsKeyPressed(ImGuiKey_K, false)) {
    leave_until_ = 0;  // something else in between: the next B asks again
  }

  // The bar's hints, what each button does now.
  if (free) {
    hints.push_back({"A", nullptr, kA, text("Einladen", "Invite")});
  } else if (s.dropped() || over || host_quit) {
    hints.push_back({"A", nullptr, kA, host ? text("Freund wieder einladen", "Invite friend again")
                                            : text("Wieder mitspielen", "Join again")});
  } else if (failed) {
    hints.push_back({"A", nullptr, kA, text("Noch mal", "Try again")});
  } else {
    if (copy_now) hints.push_back({"A", nullptr, kA, host ? text("Code kopieren", "Copy code") : text("Antwort kopieren", "Copy reply")});
    if (paste_now) hints.push_back({"X", "V", kX, text("Einf\xC3\xBCgen", "Paste")});
  }
  if (lobby() && !game_started_ && AnyConnected()) {
    hints.push_back({"Y", "S", kY,
                     gap < 0 ? text("Spiel starten", "Start the game")
                             : text("Ohne Spieler ", "Start without player ") + std::to_string(gap + 2) + text(" starten", "")});
  }
  if (lobby()) hints.push_back({"LB", nullptr, Rgba(80, 90, 140), text("Freunde", "Friends")});
  if (host && s.in()) {
    hints.push_back({"X", "K", kX, sure ? text("Noch mal: wirklich rauswerfen", "Again: really kick") : text("Rauswerfen", "Kick")});
  }

  // Y: the game starts with the friends who are in (not over a running game: a drop's invitation is for one seat).
  if (lobby() && !game_started_ && AnyConnected() && Pressed(ImGuiKey_GamepadFaceUp, ImGuiKey_S)) {
    StartLobbyGame();
    return;
  }
  // Kick: X twice, so a slip sends nobody home.
  if (host && s.in() && Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_K)) {
    if (sure) {
      Kick(slot_);
      return;
    }
    kick_slot_ = slot_;
    kick_until_ = ImGui::GetTime() + 4.0;
  }
  if (a_pressed && free) {
    // Over the running game the add-on takes the game's window at once.
    HubLog("coop: invite friend " + std::to_string(slot_ + 1) + (game_started_ ? ", the game runs" : ""));
    StartAddon(true, game_started_, slot_);
    return;
  }
  // #65: A invites again (host: a new add-on, on the running game, a new code) or joins again (guest); the same after a
  // try that went wrong.
  if (a_pressed && (s.dropped() || failed || over || host_quit)) {
    HubLog(host ? "coop: invite friend again" : "coop: join again");
    StartAddon(host, host && game_started_, slot_);
    return;
  }
  if (a_pressed && copy_now) {
    ImGui::SetClipboardText(s.code.c_str());
    copied_[slot_] = s.code;
    message_until_ = 0;
  }
  if (x_pressed && paste_now) {
    const std::string pasted = CleanCode(ImGui::GetClipboardText());
    if (!LooksLikeCode(pasted)) {
      Message(text("In der Zwischenablage ist kein Code", "There is no code on the clipboard"));
    } else if (pasted == s.code) {
      Message(text("Das ist dein eigener Code: F\xC3\xBCg den deines Freundes ein", "That's your own code: paste your friend's"));
    } else {
      // 'given' first: the add-on answers a bad code at once, and its ERROR (OnLine: given = false) must not be
      // overwritten by this (code review 2026-12-08: "Connecting ..." for ever).
      Addon* const shown = addon();
      {
        std::lock_guard lock(shown->mutex);
        shown->given = true;
        shown->given_at = std::chrono::steady_clock::now();
        shown->error.clear();
      }
      message_until_ = 0;
      shown->Write(pasted);
    }
  }
  if (back) Back(s);
}

// B on the seats: back to the choice or to the running game; a running connection stays (the game or the guest's window
// goes on), anything else stops.
void CoopScreen::Back(const SlotState& s) {
  auto let_go = [&](int slot) { LetGo(slot); };
  if (front_) {
    // Over the running game (#65): back to it. Whoever dropped is let go of, the others play on, and an invitation on
    // its way stays (the lobby's key brings its code back to paste the reply).
    if (s.there && !s.running()) let_go(slot_);
    ForgetDropped();
    open_ = false;
    front_ = false;
    HubLog("coop: back to the game");
  } else if (lobby() && !game_started_) {
    // An invitation on its way is called off first, its seat is free again; then the lobby, and with friends in it only
    // after a second press: it sends all of them home.
    bool others = false;
    for (int slot = 0; slot < friend_slots_; ++slot) others = others || (slot != slot_ && addons_[slot]);
    if (s.there && !s.in() && others) {
      leave_until_ = 0;
      let_go(slot_);
      HubLog("coop: the invitation of friend " + std::to_string(slot_ + 1) + " was called off");
    } else if (AnyConnected() && leave_until_ <= 0) {
      leave_until_ = ImGui::GetTime() + 4.0;
    } else {
      leave_until_ = 0;
      for (int slot = 0; slot < friend_slots_; ++slot) {
        if (InSlot(slot)) SayGoodbye(slot);  // a planned end at the friend's, no dropped connection
      }
      StopAddon();
    }
  } else if (!s.there) {
    // A free seat over a running game: back to it, the friends in it play on, the dropped ones are let go of (code
    // review 2026-12-14, two rounds).
    ForgetDropped();
    open_ = false;
  } else if (s.connected && s.ended.empty()) {
    open_ = false;
  } else if (lobby()) {
    // An ended seat of a running lobby game: only this one goes, the other friends play on (code review 2026-12-14: B
    // here ended every friend's add-on).
    let_go(slot_);
    open_ = false;
  } else {
    StopAddon();
  }
}

}  // namespace coreoflight
