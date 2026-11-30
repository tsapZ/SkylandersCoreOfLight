#include "coop_ui.h"

#include <algorithm>
#include <cfloat>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "games.h"
#include "hints.h"
#include "imgui.h"
#include "nxe_art.h"
#include "platform.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kChosen = Rgba(60, 70, 140, 240);
const ImU32 kGreen = Rgba(120, 200, 90);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(font, size, pos, col, text.c_str(), nullptr, wrap);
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

// A code as the screen shows it: its start and end (they are long), and how long it is.
std::string ShortCode(const std::string& code) {
  if (code.size() <= 28) return code;
  return code.substr(0, 12) + "..." + code.substr(code.size() - 12) + "  (" + std::to_string(code.size()) + ")";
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

}  // namespace

namespace {
std::filesystem::path g_addon_override;  // --coop_addon=
}  // namespace

void SetCoopAddonPath(const std::filesystem::path& exe) { g_addon_override = exe; }

std::filesystem::path CoopAddonPath() {
#ifdef _WIN32
  std::error_code ec;
  const std::filesystem::path exe = !g_addon_override.empty()
                                        ? g_addon_override
                                        : LocalAppDataDir() / "CoreOfLight" / "coop" / "skylanders_coop.exe";
  if (std::filesystem::is_regular_file(exe, ec)) return exe;
#endif
  return {};
}

// The running add-on: its process with stdin and stdout as pipes, a thread reading its lines (coop_probe's
// lines: JOIN/REPLY <code>, WAITING, CONNECTED ..., CHECK ..., ENDED <why>, ERROR <text>).
struct CoopScreen::Addon {
  std::mutex mutex;
  std::string code;       // ours to send (JOIN on the host, REPLY on the guest)
  bool waiting = false;   // the host waits for the game's window
  bool connected = false;
  std::string ended;      // why it ended ("" while it runs)
  int check_rtt = -1;     // the connection check's round trip in ms (-1: none yet)
  bool check_slow = false;  // the check found the line too slow for 720p60
  std::string error;
  bool given = false;     // the other side's code went in
#ifdef _WIN32
  HANDLE process = nullptr;
  HANDLE in = nullptr;    // its stdin, ours to write
  HANDLE out = nullptr;   // its stdout, ours to read
  std::thread reader;

  void OnLine(const std::string& line) {
    std::lock_guard lock(mutex);
    if (line.rfind("JOIN ", 0) == 0 || line.rfind("REPLY ", 0) == 0) {
      code = line.substr(line.find(' ') + 1);
    } else if (line.rfind("WAITING", 0) == 0) {
      waiting = true;
    } else if (line.rfind("CONNECTED", 0) == 0) {
      connected = true;
      waiting = false;
    } else if (line.rfind("CHECK ", 0) == 0) {
      // "CHECK rtt=<ms> shown=<n>/<m> latency=<ms> kbps=<n> -> ok|slow"
      const size_t at = line.find("rtt=");
      if (at != std::string::npos) check_rtt = std::atoi(line.c_str() + at + 4);
      check_slow = line.size() >= 4 && line.compare(line.size() - 4, 4, "slow") == 0;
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
    DWORD got = 0;
    while (ReadFile(out, buf, sizeof buf, &got, nullptr) && got > 0) {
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

  bool Start(const std::filesystem::path& exe, const std::wstring& args) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE child_in = nullptr, child_out = nullptr;
    if (!CreatePipe(&child_in, &in, &sa, 0)) return false;
    if (!CreatePipe(&out, &child_out, &sa, 0)) return false;
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = child_in;
    si.hStdOutput = child_out;
    si.hStdError = child_out;
    PROCESS_INFORMATION pi{};
    std::wstring command = L"\"" + exe.wstring() + L"\" " + args;
    const std::wstring dir = exe.parent_path().wstring();
    const bool ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   dir.c_str(), &si, &pi) != 0;
    CloseHandle(child_in);
    CloseHandle(child_out);
    if (!ok) return false;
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

  bool Running() const { return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT; }

  ~Addon() {
    if (Running()) TerminateProcess(process, 0);
    if (in) CloseHandle(in);
    if (reader.joinable()) reader.join();  // the pipe closes with the process
    if (out) CloseHandle(out);
    if (process) CloseHandle(process);
  }
#else
  bool Start(const std::filesystem::path&, const std::wstring&) { return false; }
  void Write(const std::string&) {}
  bool Running() const { return false; }
#endif
};

CoopScreen::CoopScreen() = default;
CoopScreen::~CoopScreen() = default;

void CoopScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

void CoopScreen::Open(size_t game, const std::filesystem::path& exe, std::filesystem::path background,
                      std::function<bool()> start_game) {
  open_ = true;
  game_ = game;
  exe_ = exe;
  background_ = std::move(background);
  start_game_ = std::move(start_game);
  // Still running from before (the guest's window, a game being hosted): its state, not a new choice.
  if (!addon_ || !addon_->Running()) {
    addon_.reset();
    mode_ = Mode::kChoose;
  }
}

void CoopScreen::Message(const std::string& text) {
  message_ = text;
  message_until_ = ImGui::GetTime() + 5.0;
}

void CoopScreen::StartAddon(bool host) {
  const std::filesystem::path addon = CoopAddonPath();
  if (addon.empty()) {
    Message(german_ ? "Das Koop-Programm fehlt" : "The co-op add-on is missing");
    return;
  }
  // The host's game starts once the friend is connected (Draw): the launcher hides while a game runs, and the codes
  // have to go back and forth before that. The add-on waits up to 2 minutes for the game's window.
  game_started_ = false;
  addon_ = std::make_unique<Addon>();
  std::wstring args = host ? L"host --game=" + exe_.filename().wstring() : L"join";
  if (!addon_->Start(addon, args)) {
    addon_.reset();
    Message(german_ ? "Das Koop-Programm lie\xC3\x9F sich nicht starten" : "Could not start the co-op add-on");
    return;
  }
  mode_ = host ? Mode::kHost : Mode::kJoin;
}

void CoopScreen::StopAddon() {
  addon_.reset();
  mode_ = Mode::kChoose;
}

void CoopScreen::Draw(float width, float height) {
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("coop", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, background_);
  const Game& game = AllGames()[game_];
  Text(dl, bold_, 22 * u, {48 * u, 30 * u}, kDim, german_ ? "ZUSAMMEN SPIELEN" : "PLAY TOGETHER");
  Text(dl, bold_, 44 * u, {46 * u, 52 * u}, kGold, german_ ? game.name_de : game.name_en);
  const float left = 48 * u, top = 140 * u, panel_w = std::min(width - 96 * u, 900 * u);
  const bool back = Pressed(ImGuiKey_GamepadFaceRight, ImGuiKey_Escape);

  if (mode_ == Mode::kChoose) {
    Text(dl, regular_, 20 * u, {left, top - 34 * u}, kDim,
         german_ ? "Online mit einem Freund: einer ist Gastgeber, der andere tritt bei."
                 : "Online with a friend: one hosts, the other joins.",
         width - 96 * u);
    struct Choice {
      const char* title_de;
      const char* title_en;
      const char* text_de;
      const char* text_en;
    };
    static const Choice kChoices[] = {
        {"Gastgeber sein", "Host this game",
         "Du spielst hier, dein Freund sieht und h\xC3\xB6rt das Spiel und spielt als Spieler 2 mit.",
         "You play here; your friend sees and hears the game and plays along as player 2."},
        {"Bei einem Freund mitspielen", "Join a friend",
         "Dein Freund ist Gastgeber; du siehst sein Spiel und spielst mit deinem Controller mit.",
         "Your friend hosts; you see their game and play along with your controller."},
    };
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)) choice_ = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) choice_ = 1;
    bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
    for (int i = 0; i < 2; ++i) {
      const ImVec2 a{left, top + i * 120 * u}, b{left + panel_w, top + i * 120 * u + 104 * u};
      if (Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) choice_ = i;
      if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        choice_ = i;
        go = true;
      }
      const bool chosen = choice_ == i;
      dl->AddRectFilled(a, b, chosen ? kChosen : kPanel, 16 * u);
      if (chosen) dl->AddRect(a, b, kGold, 16 * u, 0, 3 * u);
      Text(dl, bold_, 26 * u, {a.x + 20 * u, a.y + 14 * u}, kWhite, german_ ? kChoices[i].title_de : kChoices[i].title_en);
      Text(dl, regular_, 20 * u, {a.x + 20 * u, a.y + 52 * u}, kDim, german_ ? kChoices[i].text_de : kChoices[i].text_en,
           panel_w - 40 * u);
    }
    if (go) StartAddon(choice_ == 0);
    if (back) open_ = false;
  } else if (addon_) {
    std::string code, ended, error;
    bool waiting, connected, given, check_slow;
    int check_rtt;
    {
      std::lock_guard lock(addon_->mutex);
      check_rtt = addon_->check_rtt;
      check_slow = addon_->check_slow;
      code = addon_->code;
      ended = addon_->ended;
      error = addon_->error;
      waiting = addon_->waiting;
      connected = addon_->connected;
      given = addon_->given;
    }
    const bool host = mode_ == Mode::kHost;
    if (host && connected && ended.empty() && error.empty() && !game_started_) {
      game_started_ = true;
      if (start_game_ && !start_game_()) StopAddon();  // the launcher says why
    }
    // The steps, top to bottom: each line gold while it is the one to do, green once done.
    float y = top;
    auto step = [&](bool done, bool current, const std::string& text) {
      const ImVec2 a{left, y}, b{left + panel_w, y + 64 * u};
      dl->AddRectFilled(a, b, current ? kChosen : kPanel, 14 * u);
      if (current) dl->AddRect(a, b, kGold, 14 * u, 0, 2.5f * u);
      Text(dl, bold_, 22 * u, {a.x + 18 * u, a.y + 18 * u}, done ? kGreen : current ? kWhite : kDim, text);
      y += 76 * u;
    };
    const bool copy_now = !code.empty() && !connected;
    const bool paste_now = host ? !code.empty() && !given && !connected : !given && !connected;
    if (host) {
      step(!code.empty(), code.empty(),
           code.empty() ? (german_ ? "1. Code wird erstellt ..." : "1. Making a code ...")
                        : (german_ ? "1. Diesen Code an deinen Freund schicken: " : "1. Send this code to your friend: ") +
                              ShortCode(code));
      step(given, !code.empty() && !given,
           german_ ? "2. Den Antwort-Code deines Freundes einf\xC3\xBCgen" : "2. Paste your friend's reply code");
      step(game_started_, given && !game_started_,
           german_ ? "3. Sobald er verbunden ist, startet das Spiel" : "3. Once they're connected, the game starts");
    } else {
      step(given, !given, german_ ? "1. Den Code deines Freundes einf\xC3\xBCgen" : "1. Paste your friend's code");
      step(!code.empty() && connected, !code.empty() && !connected,
           code.empty() ? (german_ ? "2. Antwort-Code ... " : "2. Reply code ...")
                        : (german_ ? "2. Diesen Code zur\xC3\xBC" "ckschicken: " : "2. Send this code back: ") + ShortCode(code));
    }
    std::string status;
    ImU32 status_col = kDim;
    if (!error.empty()) {
      status = (german_ ? "Fehler: " : "Error: ") + error;
      status_col = kRed;
    } else if (!ended.empty()) {
      status = (german_ ? "Beendet: " : "Ended: ") + ended;
    } else if (connected) {
      status = host ? (german_ ? "Dein Freund ist dabei: Spieler 2." : "Your friend is in: player 2.")
                    : (german_ ? "Verbunden: das Spiel l\xC3\xA4uft im eigenen Fenster." : "Connected: the game is in its own window.");
      status_col = kGreen;
    } else if (waiting) {
      status = german_ ? "Warte auf das Spielfenster ..." : "Waiting for the game's window ...";
    } else if (given) {
      status = german_ ? "Verbinde ..." : "Connecting ...";
    }
    Text(dl, bold_, 22 * u, {left, y + 8 * u}, status_col, status, panel_w);
    // The connection check's result under it (the add-on measured the line before the game's picture).
    if (connected && error.empty() && ended.empty() && check_rtt >= 0) {
      const std::string rtt = std::to_string(check_rtt);
      const std::string line =
          check_slow ? (german_ ? "Die Verbindung ist langsam (" + rtt + " ms): das Bild kann ruckeln."
                                : "The connection is slow (" + rtt + " ms): the picture may stutter.")
                     : (german_ ? "Verbindung gepr\xC3\xBC" "ft: " + rtt + " ms." : "Connection checked: " + rtt + " ms.");
      Text(dl, regular_, 18 * u, {left, y + 40 * u}, check_slow ? kRed : kDim, line, panel_w);
    }

    if (copy_now && Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter)) {
      ImGui::SetClipboardText(code.c_str());
      Message(german_ ? "Code kopiert" : "Code copied");
    }
    if (paste_now && Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_V)) {
      const std::string pasted = CleanCode(ImGui::GetClipboardText());
      if (pasted.size() < 16) {
        Message(german_ ? "In der Zwischenablage ist kein Code" : "There is no code on the clipboard");
      } else {
        addon_->Write(pasted);
        std::lock_guard lock(addon_->mutex);
        addon_->given = true;
        addon_->error.clear();
      }
    }
    // B: back to the choice; a running connection stays (the game or the guest's window goes on), anything
    // else stops.
    if (back) {
      if (connected && ended.empty()) {
        open_ = false;
      } else {
        StopAddon();
      }
    }
  } else {
    mode_ = Mode::kChoose;
  }

  if (!message_.empty() && ImGui::GetTime() < message_until_) {
    Text(dl, bold_, 22 * u, {left, height - 120 * u}, kGold, message_);
  }
  // Hints.
  const float hs = 20 * u, hy = height - 52 * u;
  float hx = left;
  if (mode_ == Mode::kChoose) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(90, 190, 90), german_ ? "W\xC3\xA4hlen" : "Choose");
  } else if (addon_) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(90, 190, 90), german_ ? "Code kopieren" : "Copy code");
    hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(80, 140, 230), german_ ? "Code einf\xC3\xBCgen" : "Paste code", "V");
  }
  Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(220, 80, 80), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  ImGui::End();
}

}  // namespace coreoflight
