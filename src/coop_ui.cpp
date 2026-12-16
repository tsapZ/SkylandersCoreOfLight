#include "coop_ui.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "games.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
#include "launcher_style.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/figure_file.h"
#include "textures.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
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

// A code as the screen shows it: its start and end (they are long).
std::string ShortCode(const std::string& code) {
  if (code.size() <= 30) return code;
  return code.substr(0, 12) + " ... " + code.substr(code.size() - 12);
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

// The look (research/col-coop-ui-rework.md, the owner 2026-12-08): the start screen's frames, title band and bar
// (launcher_style.h), and one picture of these screens' own, the link between two portals.
const ImU32 kGameSide = Rgba(255, 225, 90);  // the portal where the game runs: a chosen card's medallion
const ImU32 kGameCore = Rgba(150, 100, 20);
const ImU32 kOtherSide = Rgba(120, 155, 210);  // the other one: a card's medallion
const ImU32 kOtherCore = Rgba(26, 46, 96);
const ImU32 kLinkOff = Rgba(64, 86, 136);
const ImU32 kBoxFill = Rgba(10, 20, 48, 235);
const ImU32 kBoxRim = Rgba(118, 160, 222, 170);

// The link between two portals: you on the left, your friend on the right, the gold one where the game runs.
// `steps` stretches (1 on the choice cards, 3 on the code screen), the first `lit` of them gold; along the stretch
// `active` (-1: none) a spark runs the way that step's code goes. Once `connected` all of it is green, and sparks run
// from the game's side to the other: its picture going over.
struct Link {
  int steps = 1;
  int lit = 0;
  int active = -1;
  bool rightwards = true;
  bool connected = false;
  bool game_left = true;
};

void DrawLink(ImDrawList* dl, ImFont* font, ImVec2 l, ImVec2 r, float radius, const Link& link, const char* left_name,
              const char* right_name, float u) {
  const float t = float(ImGui::GetTime());
  const float x0 = l.x + radius * 1.6f, x1 = r.x - radius * 1.6f, y = l.y, seg = (x1 - x0) / float(link.steps);
  for (int k = 0; k < link.steps; ++k) {
    const float a = x0 + float(k) * seg, b = a + seg;
    const bool on = link.connected || k < link.lit;
    dl->AddLine({a, y}, {b, y}, link.connected ? kGreen : on ? kGold : kLinkOff, (on ? 5.0f : 3.0f) * u);
    if (k == link.active && !link.connected) {
      const float len = b - a - 16 * u;
      const float head = std::fmod(t * 220 * u, len + 80 * u);  // a run, then a short pause past the end
      const bool right = link.rightwards;
      if (head <= len) {
        DrawComet(dl, [&](float d) { return ImVec2{right ? a + 8 * u + std::max(d, 0.0f) : b - 8 * u - std::max(d, 0.0f), y}; },
                  head, 5 * u, 8, 3.2f * u);
      }
    }
  }
  for (int k = 1; k < link.steps; ++k) {  // the joints between the stretches
    const ImVec2 c{x0 + float(k) * seg, y};
    const bool on = link.connected || k <= link.lit;
    const ImU32 col = link.connected ? kGreen : on ? kGold : kLinkOff;
    dl->AddCircleFilled(c, 7 * u, on ? col : Rgba(30, 50, 92), 20);
    dl->AddCircle(c, 7 * u, col, 20, 2 * u);
  }
  if (link.connected) {
    const float len = x1 - x0;
    const bool right = link.game_left;
    for (int s = 0; s < 3; ++s) {
      const float head = std::fmod(t * 160 * u + float(s) * len / 3.0f, len);
      DrawComet(dl, [&](float d) { return ImVec2{right ? x0 + std::max(d, 0.0f) : x1 - std::max(d, 0.0f), y}; }, head,
                5 * u, 7, 2.6f * u);
    }
  }
  const ImVec2 game = link.game_left ? l : r, other = link.game_left ? r : l;
  // A gold ring round the game's portal (a filled glow came out as a grey disc on the navy, 2026-12-08 pictures).
  dl->AddCircle(game, radius * 1.42f, Rgba(255, 215, 110, 70), 48, 2 * u);
  dl->AddCircle(game, radius * 1.25f, Rgba(255, 215, 110, 170), 48, 3 * u);
  DrawPortalEmblem(dl, game, radius, kGameSide, kGameCore);
  DrawPortalEmblem(dl, other, radius, kOtherSide, kOtherCore);
  const float size = 16 * u;
  Text(dl, font, size, {l.x - TextWidth(font, size, left_name) * 0.5f, l.y + radius * 1.42f + 6 * u}, kWhite, left_name);
  Text(dl, font, size, {r.x - TextWidth(font, size, right_name) * 0.5f, r.y + radius * 1.42f + 6 * u}, kWhite,
       right_name);
}

// A code's box: solid once it holds a code (green once that step is done), dashed while it waits for one.
void DrawBox(ImDrawList* dl, ImVec2 a, ImVec2 b, bool solid, bool done, bool hover, float u) {
  const float r = 12 * u;
  dl->AddRectFilled(a, b, hover ? Rgba(30, 50, 92, 240) : kBoxFill, r);
  if (solid) {
    dl->AddRect(a, b, done ? kGreen : kBoxRim, r, 0, 2 * u);
    return;
  }
  const float total = 2 * (b.x - a.x - 2 * r + b.y - a.y - 2 * r) + 4 * 1.5707963f * r;
  if (u <= 0) return;  // a 0x0 display (minimized on SDL): the dashes would never advance (code review 2026-12-08)
  for (float d = 0; d + 9 * u <= total; d += 16 * u) {
    dl->AddLine(AlongRoundedRect(a, b, r, d), AlongRoundedRect(a, b, r, d + 9 * u), kBoxRim, 2 * u);
  }
}

void Spinner(ImDrawList* dl, ImVec2 c, float r, float u) {
  const float a0 = float(ImGui::GetTime()) * 5.0f;
  dl->PathArcTo(c, r, a0, a0 + 4.2f, 24);
  dl->PathStroke(kGold, 0, 2.5f * u);
}

void Tick(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float u) {
  const ImVec2 pts[3] = {{c.x - r * 0.8f, c.y}, {c.x - r * 0.2f, c.y + r * 0.6f}, {c.x + r * 0.9f, c.y - r * 0.7f}};
  dl->AddPolyline(pts, 3, col, 0, 3 * u);
}

// A button at the right end of a box, taking its own clicks: the controller button (or key) and what it does, or a
// tick and `done_label` once done (a click still does it again). True when clicked.
bool BoxButton(ImDrawList* dl, ImFont* font, float size, ImVec2 box_a, ImVec2 box_b, const char* button, ImU32 col,
               const char* label, const char* done_label, bool done, float u) {
  const float pad = 14 * u, h = box_b.y - box_a.y - 16 * u;
  const char* text = done ? done_label : label;
  const float glyph = done ? size * 1.1f : HintGlyphWidth(font, size, button);
  const float w = pad + glyph + size * 0.45f + TextWidth(font, size, text) + pad;
  const ImVec2 a{box_b.x - 8 * u - w, box_a.y + 8 * u}, b{box_b.x - 8 * u, box_a.y + 8 * u + h};
  const bool hover = Inside(ImGui::GetIO(), a, b);
  dl->AddRectFilled(a, b, done ? Rgba(30, 80, 50, 230) : hover ? Rgba(70, 110, 178) : Rgba(44, 74, 134), h * 0.5f);
  const float ty = a.y + (h - size) * 0.5f;
  if (done) {
    Tick(dl, {a.x + pad + size * 0.5f, a.y + h * 0.5f}, size * 0.5f, kGreen, u);
  } else {
    HintGlyph(dl, font, size, {a.x + pad, ty}, button, col);
  }
  Text(dl, font, size, {a.x + pad + glyph + size * 0.45f, ty}, done ? kGreen : kWhite, text);
  return hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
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

  bool Running() const { return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT; }
  void WaitEnd(int ms) const {
    if (process) WaitForSingleObject(process, DWORD(ms));
  }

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
  void WaitEnd(int) const {}
#endif
};

// A kicked friend's add-on on its way out.
struct CoopScreen::Leaving {
  std::unique_ptr<Addon> addon;
  int slot = 0;
  std::chrono::steady_clock::time_point until;
};

CoopScreen::CoopScreen() = default;
CoopScreen::~CoopScreen() = default;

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
                      std::function<bool()> start_game, int friend_slots) {
  open_ = true;
  for (const auto& a : addons_) {
    if (a && a->Running()) return;
  }
  // A lobby from before (its game ended and the friends' add-ons with it): every slot starts free (code review
  // 2026-12-14: an old slot showed "Ended" and couldn't invite, and a dropped one brought the launcher up).
  for (auto& a : addons_) a.reset();
  for (auto& c : copied_) c.clear();
  for (auto& p : pasted_) p.clear();
  front_ = false;
  game_over_ = false;
  has_game_ = true;
  game_ = game;
  exe_ = exe;
  background_ = std::move(background);
  start_game_ = std::move(start_game);
  friend_slots_ = std::clamp(friend_slots, 1, kFriendSlots);
  slot_ = 0;
  HubLog(std::string("coop: hosting ") + AllGames()[game].name_en +
         (friend_slots_ > 1 ? ", " + std::to_string(friend_slots_) + " friend slots" : std::string()));
  StartAddon(true);
  if (!addon()) mode_ = Mode::kChoose;  // it said why (Message)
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
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  struct Choice {
    const char* title_de;
    const char* title_en;
    const char* text_de;
    const char* text_en;
  };
  static const Choice kChoices[] = {
      {"Fortschritt speichern", "Save my progress",
       "XP, Gold und H\xC3\xBC" "te, die deine Figuren bei deinem Freund bekommen, kommen in deine Dateien.",
       "The XP, gold and hats your figures earn at your friend's come back into your files."},
      {"Nur ausprobieren", "Just try", "Deine Figuren bleiben, wie sie sind.", "Your figures stay as they are."},
  };
  const float avail_w = width - 80 * u, gap = 32 * u, note_h = 80 * u;
  const float avail_h = bottom - top - note_h;
  const bool side = avail_w >= 860 * u;
  const float card_w = side ? std::min((avail_w - gap) * 0.5f, 520 * u) : std::min(avail_w, 720 * u);
  const float card_h = side ? std::min(avail_h, 240 * u) : std::min((avail_h - gap * 0.5f) * 0.5f, 200 * u);
  const float x0 = side ? (width - 2 * card_w - gap) * 0.5f : (width - card_w) * 0.5f;
  const float y0 = top + (avail_h - (side ? card_h : 2 * card_h + gap * 0.5f)) * 0.4f;
  if (Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow)) {
    save_choice_ = 0;
  }
  if (Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow) ||
      Pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow)) {
    save_choice_ = 1;
  }
  bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
  float cards_bottom = y0;
  for (int i = 0; i < 2; ++i) {
    const ImVec2 a = side ? ImVec2{x0 + float(i) * (card_w + gap), y0} : ImVec2{x0, y0 + float(i) * (card_h + gap * 0.5f)};
    const ImVec2 b{a.x + card_w, a.y + card_h};
    cards_bottom = std::max(cards_bottom, b.y);
    if (Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) save_choice_ = i;
    if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      save_choice_ = i;
      go = true;
    }
    const bool chosen = save_choice_ == i;
    const float s = card_h / 420.0f;
    DrawCardFrame(dl, a, b, 26 * s, s, chosen);
    // The guest's portal: gold on the chosen card.
    const float pad = 30 * u, r = std::min(card_h * 0.22f, 52 * u);
    const ImVec2 c{a.x + pad + r, a.y + card_h * 0.5f};
    DrawPortalEmblem(dl, c, r, chosen ? kGameSide : kOtherSide, chosen ? kGameCore : kOtherCore);
    const float tx = c.x + r + 28 * u, tw = b.x - pad - tx;
    Text(dl, bold_, 26 * u, {tx, a.y + card_h * 0.5f - 46 * u}, kWhite, german_ ? kChoices[i].title_de : kChoices[i].title_en);
    Text(dl, regular_, 18 * u, {tx, a.y + card_h * 0.5f - 8 * u}, kDim, german_ ? kChoices[i].text_de : kChoices[i].text_en,
         tw);
  }
  Text(dl, regular_, 18 * u, {x0, cards_bottom + 26 * u}, kDim,
       german_ ? "Deine Figur w\xC3\xA4hlst du im Spiel: \xC3\x96" "ffne mit deinem Controller das Portalmen\xC3\xBC, "
                 "dort sind auch deine eigenen Figuren. Die Story speichert das Spiel deines Freundes."
               : "You pick your figure in the game: open the portal menu with your controller, your own figures are "
                 "there too. Your friend's game saves the story.",
       width - 2 * x0);
  if (go) {
    figure_no_save_ = save_choice_ == 1;
    StartAddon(false);
  }
  if (back) mode_ = Mode::kChoose;
}

void CoopScreen::StartAddon(bool host, bool game_running, int slot) {
  slot = std::clamp(slot, 0, kFriendSlots - 1);
  const std::filesystem::path addon = CoopAddonPath();
  if (addon.empty()) {
    Message(german_ ? "Das Koop-Programm fehlt" : "The co-op add-on is missing");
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
  pasted_[slot].clear();
  addons_[slot] = std::make_unique<Addon>();
  std::wstring args = host ? L"host --game=" + exe_.filename().wstring() : L"join";
  // Friend 2 and 3: their own pad block, players 3 and 4 (SkylandersCoop --slot). Slot 0 without it, as before.
  if (host && slot > 0) args += L" --slot=" + std::to_wstring(slot);
  // The lobby starts the game by hand once everyone is in: a connected friend's add-on waits for its window meanwhile
  // (half an hour; on its own the add-on waits 2 minutes).
  if (host && friend_slots_ > 1 && !game_running) args += L" --window-wait=1800";
  // Join: the profile's figure folder, for the list in the host's portal menu (decision #64). The whole argument
  // quoted (a path with spaces); no backslash before the closing quote (it would escape it).
  if (!host) {
    std::wstring dir = FiguresDir().wstring();
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (!dir.empty()) args += L" \"--figures-dir=" + dir + L"\"";
    if (figure_no_save_) args += L" --no-figure-save";
  }
  if (!addons_[slot]->Start(addon, args)) {
    addons_[slot].reset();
    Message(german_ ? "Das Koop-Programm lie\xC3\x9F sich nicht starten" : "Could not start the co-op add-on");
    return;
  }
  slot_ = slot;
  mode_ = host ? Mode::kHost : Mode::kJoin;
  // No file name: logs go into public reports.
  HubLog(std::string("coop: add-on started, ") +
         (host ? (slot ? "host, friend " + std::to_string(slot + 1) : std::string("host"))
               : std::string(figure_no_save_ ? "join, figures not saved" : "join, figures saved")));
}

void CoopScreen::StopAddon() {
  for (auto& a : addons_) a.reset();
  for (auto& c : copied_) c.clear();
  for (auto& p : pasted_) p.clear();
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
  return a->connected && a->ended.empty() && a->error.empty();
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
  auto leaving = std::make_unique<Leaving>();
  leaving->addon = std::move(addons_[slot]);
  leaving->slot = slot;
  // It tells the friend's side (a planned end, no drop there) and ends by itself within half a second; an add-on from
  // before 2026-12-16 doesn't know the line and is ended here.
  leaving->until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  leaving->addon->Write("END");
  leaving_.push_back(std::move(leaving));
  copied_[slot].clear();
  pasted_[slot].clear();
  kick_slot_ = -1;
  if (returning_slot_ == slot) returning_slot_ = -1;
}

void CoopScreen::DropLeaving() {
  const auto now = std::chrono::steady_clock::now();
  std::erase_if(leaving_, [now](const auto& l) { return !l->addon->Running() || now >= l->until; });
}

void CoopScreen::OpenOverGame() {
  if (!hosting() || front_) return;
  front_ = true;
  open_ = true;
  returning_slot_ = -1;
  kick_slot_ = -1;
  HubLog("coop: the host opened the lobby over the game");
}

void CoopScreen::ForgetDropped() {
  for (int slot = 0; slot < kFriendSlots; ++slot) {
    if (!DroppedSlot(slot)) continue;
    addons_[slot].reset();
    copied_[slot].clear();
    pasted_[slot].clear();
  }
}

int CoopScreen::LobbyGap() const {
  int gap = -1;
  for (int slot = 0; slot < friend_slots_; ++slot) {
    bool in = false;
    if (const auto& a = addons_[slot]) {
      std::lock_guard lock(a->mutex);
      in = a->connected && a->ended.empty() && a->error.empty();
    }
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
    open_ = true;
    slot_ = slot;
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
    auto& a = addons_[slot];
    if (!a) continue;
    bool connected = false;
    {
      std::lock_guard lock(a->mutex);
      connected = a->connected && a->ended.empty() && a->error.empty();
    }
    if (connected) {
      ++in;
      continue;
    }
    a.reset();
    copied_[slot].clear();
    pasted_[slot].clear();
  }
  HubLog("coop: the host starts the game with " + std::to_string(in) + (in == 1 ? " friend" : " friends"));
  if (start_game_ && !start_game_()) StopAddon();  // the launcher says why
}

void CoopScreen::GuestEnded() {
#ifdef _WIN32
  Addon* const guest = addons_[0].get();
  if (!guest || mode_ != Mode::kJoin || !handed_over_) return;
  // The reader thread takes the add-on's last line after its process ended: a moment for it (at most 0.5 s).
  for (int i = 0; i < 20; ++i) {
    {
      std::lock_guard lock(guest->mutex);
      if (!guest->ended.empty()) break;
    }
    Sleep(25);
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
#endif
}

void CoopScreen::HostGameEnded() {
  if (mode_ != Mode::kHost) return;
  game_over_ = true;
  returning_slot_ = -1;
  if (!front_) {
    // A friend invited during the game who never came in: their add-on would wait on for a reply code, and the next
    // Host would find it still running.
    for (int slot = 0; slot < kFriendSlots; ++slot) {
      const auto& a = addons_[slot];
      if (!a) continue;
      bool in = false;
      {
        std::lock_guard lock(a->mutex);
        in = a->connected;
      }
      if (!in) addons_[slot].reset();
    }
    return;
  }
  StopAddon();
  open_ = false;
  front_ = false;
}

void* CoopScreen::TakeStartedProcess() {
#ifdef _WIN32
  Addon* const guest = addons_[0].get();
  if (!guest || handed_over_ || mode_ != Mode::kJoin) return nullptr;
  {
    std::lock_guard lock(guest->mutex);
    // Not with an error (the add-on may run on without its window, and the launcher would wait hidden for it).
    if (!guest->connected || !guest->ended.empty() || !guest->error.empty() || !guest->process) return nullptr;
  }
  // A handle of the launcher's own: main.cpp closes the one it waits on, the Addon keeps its own.
  HANDLE copy = nullptr;
  if (!DuplicateHandle(GetCurrentProcess(), guest->process, GetCurrentProcess(), &copy,
                       SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, 0)) {
    return nullptr;
  }
  handed_over_ = true;
  HubLog("coop: connected as the guest, the launcher waits hidden for the guest window");
  return copy;
#else
  return nullptr;
#endif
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
  // The screen's name on the launcher's band, the game under it.
  const char* name = mode_ == Mode::kHost   ? (german_ ? "Gastgeber sein" : "Host this game")
                     : mode_ == Mode::kChoose ? (german_ ? "Zusammen spielen" : "Play together")
                                              : (german_ ? "Bei einem Freund mitspielen" : "Join a friend");
  const float band_bottom = DrawTitleTag(dl, bold_, 34 * u, 22 * u, 30 * u, u, name);
  if (has_game_) {
    const Game& game = AllGames()[game_];
    Text(dl, bold_, 20 * u, {50 * u, band_bottom + 8 * u}, kDim, german_ ? game.name_de : game.name_en);
  }
  const float top = band_bottom + 46 * u;
  // The bar at the bottom, as on the start screen.
  const float bar_l = 40 * u, bar_r = width - 40 * u, bar_t = height - 112 * u, bar_b = height - 36 * u;
  const float bottom = bar_t - 20 * u;
  const bool back = Pressed(ImGuiKey_GamepadFaceRight, ImGuiKey_Escape);
  DropLeaving();
  // Invited over the running game and in: the launcher hides again (main.cpp).
  if (front_ && returning_slot_ >= 0 && InSlot(returning_slot_)) {
    HubLog("coop: friend " + std::to_string(returning_slot_ + 1) + " is in, back to the game");
    returning_slot_ = -1;
    front_ = false;
    open_ = false;
  }

  if (mode_ == Mode::kChoose) {
    // Two framed cards side by side (stacked when the window is narrow, handheld mode): the link's picture, the
    // gold portal where the game runs, the sparks its picture going over; a name and one line.
    struct Choice {
      const char* title_de;
      const char* title_en;
      const char* text_de;
      const char* text_en;
    };
    static const Choice kChoices[] = {
        {"Gastgeber sein", "Host a game",
         "Das Spiel l\xC3\xA4uft hier. Dein Freund sieht es und spielt als Spieler 2 mit.",
         "The game runs here. Your friend sees it and plays along as player 2."},
        {"Bei einem Freund mitspielen", "Join a friend",
         "Das Spiel l\xC3\xA4uft bei deinem Freund. Du siehst es hier und spielst mit deinem Controller mit.",
         "The game runs at your friend's. You see it here and play along with your controller."},
    };
    const float avail_w = width - 80 * u, avail_h = bottom - top, gap = 32 * u;
    const bool side = avail_w >= 860 * u;
    const float card_w = side ? std::min((avail_w - gap) * 0.5f, 520 * u) : std::min(avail_w, 720 * u);
    const float card_h = side ? std::min(avail_h, 300 * u) : std::min((avail_h - gap * 0.5f) * 0.5f, 250 * u);
    const float x0 = side ? (width - 2 * card_w - gap) * 0.5f : (width - card_w) * 0.5f;
    const float y0 = top + (avail_h - (side ? card_h : 2 * card_h + gap * 0.5f)) * 0.4f;
    if (Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow)) {
      choice_ = 0;
    }
    if (Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow) ||
        Pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow)) {
      choice_ = 1;
    }
    bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
    for (int i = 0; i < 2; ++i) {
      const ImVec2 a = side ? ImVec2{x0 + float(i) * (card_w + gap), y0} : ImVec2{x0, y0 + float(i) * (card_h + gap * 0.5f)};
      const ImVec2 b{a.x + card_w, a.y + card_h};
      if (Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) choice_ = i;
      if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        choice_ = i;
        go = true;
      }
      const bool chosen = choice_ == i;
      const float s = card_h / 420.0f;
      DrawCardFrame(dl, a, b, 26 * s, s, chosen);
      const float pad = 30 * u, pic_h = card_h * 0.48f;
      const float radius = std::min(pic_h * 0.32f, card_w * 0.09f), cy = a.y + pad + pic_h * 0.42f;
      Link link;
      link.active = chosen ? 0 : -1;
      link.game_left = i == 0;
      link.rightwards = i == 0;
      DrawLink(dl, bold_, {a.x + card_w * 0.22f, cy}, {b.x - card_w * 0.22f, cy}, radius, link, german_ ? "Du" : "You",
               german_ ? "Dein Freund" : "Your friend", u);
      const float ty = a.y + pad + pic_h + 12 * u;
      Text(dl, bold_, 26 * u, {a.x + pad, ty}, kWhite, german_ ? kChoices[i].title_de : kChoices[i].title_en);
      Text(dl, regular_, 18 * u, {a.x + pad, ty + 38 * u}, kDim, german_ ? kChoices[i].text_de : kChoices[i].text_en,
           card_w - 2 * pad);
    }
    // Host: the game first, with the start screen's cards (the launcher asks TakeHostPick); one picked already
    // (the add-on didn't start for it) starts again.
    if (go && choice_ == 0 && has_game_) StartAddon(true);
    if (go && choice_ == 0 && !has_game_) {
      host_pick_ = true;
      open_ = false;
      HubLog("coop: host, the game is picked on the start screen");
    }
    if (go && choice_ == 1) {
      save_choice_ = 0;
      mode_ = Mode::kSave;
    }
    if (back) open_ = false;
  } else if (mode_ == Mode::kSave) {
    DrawSaveChoice(width, top, bottom, u, back);
  } else if (lobby()) {
    const float tabs_bottom = DrawSlotTabs(width, top, u);
    if (addon()) {
      DrawCodes(width, tabs_bottom, bottom, u, back);
    } else {
      DrawInvite(width, tabs_bottom, bottom, u, back);
    }
    // Y: the game starts with the friends who are in (not over a running game: a drop's invitation is for one slot).
    if (mode_ == Mode::kHost && !game_started_ && AnyConnected() && Pressed(ImGuiKey_GamepadFaceUp, ImGuiKey_S)) {
      StartLobbyGame();
    }
    // A friend after a free slot waits in the game until someone plays the player before theirs (Spyro's Adventure:
    // player 3 joins after player 2; code review 2026-12-14). Y still starts: a controller here may play that one.
    if (const int gap = game_started_ ? -1 : LobbyGap(); gap >= 0) {
      const std::string player = std::to_string(gap + 2), mate = std::to_string(gap + 1);
      const std::string note =
          german_ ? "Erst kommt Spieler " + player + ": spiel ihn mit einem Controller hier oder lad Freund " + mate +
                        " ein."
                  : "Player " + player + " comes first: play them with a controller here, or invite friend " + mate +
                        ".";
      const float ns = 19 * u;
      Text(dl, bold_, ns, {(width - TextWidth(bold_, ns, note)) * 0.5f, bar_t - 48 * u}, kGold, note);
    }
  } else if (addon()) {
    DrawCodes(width, top, bottom, u, back);
  } else if (FreeSlot()) {  // one friend, sent home or let go of while the game runs
    DrawInvite(width, top, bottom, u, back);
  } else {
    mode_ = Mode::kChoose;
  }

  DrawBottomBar(dl, {bar_l, bar_t}, {bar_r, bar_b}, u);
  static HintRowFit hint_row;
  const float hs = hint_row.Size(22 * u);
  const float hy = bar_t + (bar_b - bar_t - hs * 1.05f) * 0.5f, hx0 = bar_l + 28 * u;
  float hx = hx0;
  if (mode_ == Mode::kChoose || mode_ == Mode::kSave) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : "Choose");
  } else if (FreeSlot()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Einladen" : "Invite");
  } else if (Dropped()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70),
              mode_ == Mode::kHost ? (german_ ? "Freund erneut einladen" : "Invite friend again")
                                   : (german_ ? "Wieder mitspielen" : "Join again"));
  }
  if (lobby() && !game_started_ && AnyConnected()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Spiel starten" : "Start the game", "S");
  }
  if (lobby()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "LB", Rgba(80, 90, 140), german_ ? "Freunde" : "Friends");
  }
  if (mode_ == Mode::kHost && InSlot(slot_)) {
    const bool sure = kick_slot_ == slot_ && ImGui::GetTime() < kick_until_;
    hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220),
              sure ? (german_ ? "Noch mal: wirklich rauswerfen" : "Again: really kick") : (german_ ? "Rauswerfen" : "Kick"),
              "K");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60),
            front_ ? (german_ ? "Zur\xC3\xBC" "ck zum Spiel" : "Back to the game")
                   : (german_ ? "Zur\xC3\xBC" "ck" : "Back"));
  hint_row.End(hx0, hx, bar_r - 28 * u);
  // A short note (a paste without a code, a missing add-on) at the bar's right end.
  if (!message_.empty() && ImGui::GetTime() < message_until_) {
    const float ms = 19 * u;
    Text(dl, bold_, ms, {bar_r - 30 * u - TextWidth(bold_, ms, message_), hy + (hs - ms) * 0.5f}, kGold, message_);
  }
  ImGui::End();
}

// The code screen. The link on top is the progress: its three stretches light up as the codes go back and forth
// (a spark runs the way the code being waited for goes), then all of it green once connected. Under it the two
// codes' boxes in the order they are used: ours (made by the add-on, A or a click copies it) and the friend's
// (dashed while empty; X, V, Ctrl+V or a click pastes it). Under them what to do next, or how it went.
void CoopScreen::DrawCodes(float width, float top, float bottom, float u, bool back) {
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  std::string code, ended, error;
  bool waiting, connected, given, check_slow;
  int check_rtt;
  Addon* const shown = addon();
  std::string& copied_code = copied_[slot_];
  std::string& pasted_code = pasted_[slot_];
  {
    std::lock_guard lock(shown->mutex);
    check_rtt = shown->check_rtt;
    check_slow = shown->check_slow;
    code = shown->code;
    ended = shown->ended;
    error = shown->error;
    waiting = shown->waiting;
    connected = shown->connected;
    given = shown->given;
  }
  const bool host = mode_ == Mode::kHost;
  // One friend: the game starts as soon as they are in. The lobby starts it by hand (Y, StartLobbyGame).
  if (host && !lobby() && connected && ended.empty() && error.empty() && !game_started_) {
    game_started_ = true;
    if (start_game_ && !start_game_()) {  // the launcher says why
      StopAddon();
      return;
    }
  }
  // #65: the friend's connection dropped after it was up: the host invites again with a new code while the game
  // goes on, the guest joins again.
  const bool dropped = connected && ended.rfind("connection", 0) == 0;
  const bool host_quit = !host && ended.rfind("the host ended", 0) == 0;  // the friend ended on purpose
  const bool running = error.empty() && ended.empty();
  const bool copied = !code.empty() && copied_code == code;
  // Not once the add-on has ended (code review 2026-12-08: after its 30 s timeout an ERROR reset 'given' and the paste
  // box came back over a dead pipe); a wrong code's ERROR alone leaves it waiting for another, so that may paste again.
  const bool copy_now = !code.empty() && !connected && ended.empty();
  const bool paste_now = ended.empty() && (host ? !code.empty() && !given && !connected : !given && !connected);

  const float pw = std::min(width - 80 * u, 900 * u), px = (width - pw) * 0.5f, pad = 36 * u;
  // As high as its content: the link, two boxes, the status line, and the check's line once connected.
  const bool check_line = connected && running && check_rtt >= 0;
  const float panel_h = std::min(bottom - top, (392 + (check_line ? 30 : 0)) * u);
  const ImVec2 pa{px, top}, pb{px + pw, top + panel_h};
  DrawCardFrame(dl, pa, pb, 26 * u, u, false);

  // The link: you on the left, your friend on the right; the game runs at the host's.
  Link link;
  link.steps = 3;
  link.game_left = host;
  link.connected = connected && running;
  link.lit = connected ? 3 : host ? (given ? 2 : copied ? 1 : 0) : (given && copied ? 2 : given ? 1 : 0);
  // The step being waited for, and the way its code goes: the host's code out, the reply back, then the game's
  // picture from the host's side; the guest's the other way round.
  if (running && !link.connected && !(host && code.empty())) {
    link.active = link.lit;
    link.rightwards = host ? link.lit != 1 : link.lit == 1;
  }
  const float radius = 30 * u, ly = pa.y + pad + 34 * u;
  const ImVec2 l{pa.x + pad + 56 * u, ly}, r{pb.x - pad - 56 * u, ly};
  DrawLink(dl, bold_, l, r, radius, link, german_ ? "Du" : "You", german_ ? "Dein Freund" : "Your friend", u);
  static const char* const kHostSteps[2][3] = {{"Send your code", "Paste the reply", "Connected"},
                                               {"Code schicken", "Antwort einf\xC3\xBCgen", "Verbunden"}};
  static const char* const kJoinSteps[2][3] = {{"Paste the code", "Send your reply", "Connected"},
                                               {"Code einf\xC3\xBCgen", "Antwort schicken", "Verbunden"}};
  const float x0 = l.x + radius * 1.6f, seg = (r.x - radius * 1.6f - x0) / 3.0f;
  for (int k = 0; k < 3; ++k) {
    const char* step = (host ? kHostSteps : kJoinSteps)[german_ ? 1 : 0][k];
    const bool done = k < link.lit, now = k == link.lit && running;
    ImFont* font = now ? bold_ : regular_;
    const float size = 16 * u;
    Text(dl, font, size, {x0 + seg * (float(k) + 0.5f) - TextWidth(font, size, step) * 0.5f, ly + 14 * u},
         done ? kGreen : now ? kWhite : kDim, step);
  }

  // The boxes.
  float y = ly + 78 * u;
  const float bx0 = pa.x + pad, bx1 = pb.x - pad, box_h = 52 * u, code_size = 22 * u, small = 18 * u;
  bool copy = false, paste = false;
  auto label = [&](const char* text) {
    Text(dl, bold_, 17 * u, {bx0 + 4 * u, y}, kDim, text);
    y += 26 * u;
  };
  auto ours = [&](const char* title) {
    label(title);
    const ImVec2 a{bx0, y}, b{bx1, y + box_h};
    y += box_h + 18 * u;
    if (code.empty()) {
      DrawBox(dl, a, b, false, false, false, u);
      const bool making = running && (host || given);
      if (making) Spinner(dl, {a.x + 26 * u, a.y + box_h * 0.5f}, 9 * u, u);
      Text(dl, regular_, small, {a.x + (making ? 46 : 18) * u, a.y + (box_h - small) * 0.5f}, kDim,
           making ? (german_ ? "Wird erstellt ..." : "Being made ...")
                  : (german_ ? "Kommt, sobald du den Code deines Freundes eingef\xC3\xBCgt hast"
                             : "Appears once you've pasted your friend's code"));
      return;
    }
    DrawBox(dl, a, b, true, copied, false, u);
    Text(dl, bold_, code_size, {a.x + 18 * u, a.y + (box_h - code_size) * 0.5f}, kWhite, ShortCode(code));
    if (copy_now || copied) {
      copy = BoxButton(dl, bold_, small, a, b, "A", Rgba(70, 170, 70), german_ ? "Kopieren" : "Copy",
                       german_ ? "Kopiert" : "Copied", copied, u);
    }
  };
  auto theirs = [&](const char* title, bool ready) {
    label(title);
    const ImVec2 a{bx0, y}, b{bx1, y + box_h};
    y += box_h + 18 * u;
    if (given) {
      DrawBox(dl, a, b, true, true, false, u);
      Text(dl, bold_, code_size, {a.x + 18 * u, a.y + (box_h - code_size) * 0.5f}, kWhite, ShortCode(pasted_code));
      const char* done = german_ ? "Eingef\xC3\xBCgt" : "Pasted";
      const float dw = TextWidth(bold_, small, done);
      Tick(dl, {b.x - 22 * u - dw - 18 * u, a.y + box_h * 0.5f}, 9 * u, kGreen, u);
      Text(dl, bold_, small, {b.x - 22 * u - dw, a.y + (box_h - small) * 0.5f}, kGreen, done);
      return;
    }
    const bool hover = ready && paste_now && Inside(io, a, b);
    DrawBox(dl, a, b, false, false, hover, u);
    if (!ready || !paste_now) {
      Text(dl, regular_, small, {a.x + 18 * u, a.y + (box_h - small) * 0.5f}, kDim,
           german_ ? "Kommt von deinem Freund, sobald er deinen Code hat" : "Comes from your friend once they have your code");
      return;
    }
    // The paste button in the box's middle: X or V; a click anywhere in the box.
    const char* what = german_ ? "Einf\xC3\xBCgen" : "Paste";
    const float gw = HintGlyphWidth(bold_, small, "X", "V"), w = gw + small * 0.45f + TextWidth(bold_, small, what);
    const float gx = (a.x + b.x - w) * 0.5f, gy = a.y + (box_h - small) * 0.5f;
    HintGlyph(dl, bold_, small, {gx, gy}, "X", Rgba(50, 120, 220), "V");
    Text(dl, bold_, small, {gx + gw + small * 0.45f, gy}, kWhite, what);
    paste = hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  };
  if (host) {
    ours(german_ ? "Dein Code" : "Your code");
    theirs(german_ ? "Antwort-Code deines Freundes" : "Your friend's reply code", !code.empty());
  } else {
    theirs(german_ ? "Code deines Freundes" : "Your friend's code", true);
    ours(german_ ? "Dein Antwort-Code" : "Your reply code");
  }

  // What to do next, or how it went.
  std::string status;
  ImU32 status_col = kDim;
  int icon = 0;  // 1 a spinner, 2 a tick
  if (dropped) {
    status = host ? (german_ ? "Dein Freund ist nicht mehr verbunden. Das Spiel l\xC3\xA4uft weiter: lad ihn mit einem "
                               "neuen Code wieder ein."
                             : "Your friend isn't connected any more. The game goes on: invite them again with a new "
                               "code.")
                  : (german_ ? "Die Verbindung zu deinem Freund ist beendet. Lass dir einen neuen Code schicken, um "
                               "wieder mitzuspielen."
                             : "The connection to your friend has ended. Ask them for a new code to join again.");
    status_col = kGold;
  } else if (host_quit) {
    status = german_ ? "Dein Freund hat das Spiel beendet." : "Your friend ended the session.";
  } else if (!error.empty()) {
    status = (german_ ? "Fehler: " : "Error: ") + error;
    status_col = kRed;
  } else if (!ended.empty()) {
    status = (german_ ? "Beendet: " : "Ended: ") + ended;
  } else if (connected) {
    const std::string player = std::to_string(slot_ + 2);
    status = host && lobby() && !game_started_
                 ? (german_ ? "Dein Freund ist dabei, als Spieler " + player + ". Lad noch jemanden ein oder starte das "
                              "Spiel. Im Spiel \xC3\xB6" "ffnest du das hier mit F10 oder Back + LB."
                            : "Your friend is in, as player " + player + ". Invite someone else or start the game. "
                              "During the game, F10 or Back + LB opens this.")
             : host ? (german_ ? "Dein Freund ist dabei, als Spieler " + player + ". Im Spiel \xC3\xB6" "ffnest du das hier "
                                 "mit F10 oder Back + LB."
                               : "Your friend is in, as player " + player + ". During the game, F10 or Back + LB opens "
                                 "this.")
                  : (german_ ? "Verbunden: das Spiel l\xC3\xA4uft im eigenen Fenster."
                             : "Connected: the game is in its own window.");
    status_col = kGreen;
    icon = 2;
  } else if (waiting) {
    status = german_ ? "Warte auf das Spielfenster ..." : "Waiting for the game's window ...";
    icon = 1;
  } else if (host) {
    if (!code.empty() && !copied) {
      status = german_ ? "Kopier deinen Code und schick ihn deinem Freund, egal wie: Chat, Discord, Mail."
                       : "Copy your code and send it to your friend any way you like: a chat, Discord, a mail.";
    } else if (copied && !given) {
      // Within about 30 s of it showing on the friend's side: the add-on's ICE gives up 39.5 s after it has both
      // codes (libjuice), the first two-machine test ran out with a text file between the PCs (2026-12-08).
      status = german_ ? "F\xC3\xBCg den Antwort-Code ein, den dein Freund dir zur\xC3\xBC" "ckschickt: innerhalb von "
                         "etwa 30 Sekunden, nachdem er ihn bekommen hat."
                       : "Paste the reply code your friend sends back, within about 30 seconds of them getting it.";
    } else if (given) {
      status = german_ ? "Verbinde ..." : "Connecting ...";
      icon = 1;
    }
  } else {
    if (!given) {
      status = german_ ? "Kopier den Code deines Freundes und f\xC3\xBCg ihn hier ein."
                       : "Copy your friend's code and paste it here.";
    } else if (!code.empty() && !copied) {
      status = german_ ? "Kopier deinen Antwort-Code und schick ihn deinem Freund zur\xC3\xBC" "ck: Er muss ihn in "
                         "etwa 30 Sekunden einf\xC3\xBCgen."
                       : "Copy your reply code and send it back to your friend: they have about 30 seconds to paste it.";
    } else if (copied) {
      status = german_ ? "Warte, bis dein Freund ihn eingef\xC3\xBCgt hat ..." : "Waiting for your friend to paste it ...";
      icon = 1;
    }
  }
  const float ss = 18 * u, sx = bx0 + (icon ? 30 * u : 4 * u);
  if (icon == 1) Spinner(dl, {bx0 + 12 * u, y + ss * 0.6f}, 8 * u, u);
  if (icon == 2) Tick(dl, {bx0 + 12 * u, y + ss * 0.6f}, 9 * u, kGreen, u);
  Text(dl, bold_, ss, {sx, y}, status_col, status, bx1 - sx);
  // The connection check's result under it (the add-on measured the line before the game's picture).
  if (check_line) {
    const std::string rtt = std::to_string(check_rtt);
    const std::string line =
        check_slow ? (german_ ? "Die Verbindung ist langsam (" + rtt + " ms): das Bild kann ruckeln."
                              : "The connection is slow (" + rtt + " ms): the picture may stutter.")
                   : (german_ ? "Verbindung gepr\xC3\xBC" "ft: " + rtt + " ms." : "Connection checked: " + rtt + " ms.");
    Text(dl, regular_, 16 * u, {sx, y + 28 * u}, check_slow ? kRed : kDim, line, bx1 - sx);
  }

  // Kick: X twice, so a slip sends nobody home.
  if (host && connected && running && Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_K)) {
    if (kick_slot_ == slot_ && ImGui::GetTime() < kick_until_) {
      Kick(slot_);
      return;
    }
    kick_slot_ = slot_;
    kick_until_ = ImGui::GetTime() + 4.0;
  }
  // #65: A invites again (host: a new add-on on the running game, a new code) or joins again (guest).
  if (dropped && Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter)) {
    HubLog(host ? "coop: invite friend again" : "coop: join again");
    StartAddon(host, host && game_started_, slot_);
    return;
  }
  if (copy_now && (copy || Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter))) {
    ImGui::SetClipboardText(code.c_str());
    copied_code = code;
  }
  if (paste_now && (paste || Pressed(ImGuiKey_GamepadFaceLeft, ImGuiKey_V))) {
    const std::string pasted = CleanCode(ImGui::GetClipboardText());
    if (!LooksLikeCode(pasted)) {
      Message(german_ ? "In der Zwischenablage ist kein Code" : "There is no code on the clipboard");
    } else if (pasted == code) {
      Message(german_ ? "Das ist dein eigener Code: f\xC3\xBCg den deines Freundes ein"
                      : "That's your own code: paste your friend's");
    } else {
      // 'given' first: the add-on answers a bad code at once, and its ERROR (OnLine: given = false) must not be
      // overwritten by this (code review 2026-12-08: "Connecting ..." for ever).
      {
        std::lock_guard lock(shown->mutex);
        shown->given = true;
        shown->error.clear();
      }
      pasted_code = pasted;
      shown->Write(pasted);
    }
  }
  // B: back to the choice; a running connection stays (the game or the guest's window goes on), anything else stops.
  if (back) {
    if (front_) {
      // Over the running game (#65): back to it. Whoever dropped is let go of, the others play on, and an invitation
      // on its way stays (the lobby's key brings its code back to paste the reply).
      if (!running) {
        addons_[slot_].reset();
        copied_code.clear();
        pasted_code.clear();
      }
      ForgetDropped();
      open_ = false;
      front_ = false;
      HubLog("coop: back to the game");
    } else if (lobby() && !game_started_) {
      StopAddon();  // the lobby is called off: every friend's add-on ends
    } else if (connected && ended.empty()) {
      open_ = false;
    } else if (lobby() && game_started_) {
      // An ended slot of a running lobby game: only this one goes, the other friends play on (code review
      // 2026-12-14: B here ended every friend's add-on).
      addons_[slot_].reset();
      copied_code.clear();
      pasted_code.clear();
      open_ = false;
    } else {
      StopAddon();
    }
  }
}

float CoopScreen::DrawSlotTabs(float width, float top, float u) {
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (Pressed(ImGuiKey_GamepadL1, ImGuiKey_LeftArrow) || Pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_PageUp)) {
    slot_ = (slot_ + friend_slots_ - 1) % friend_slots_;
  }
  if (Pressed(ImGuiKey_GamepadR1, ImGuiKey_RightArrow) || Pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_PageDown)) {
    slot_ = (slot_ + 1) % friend_slots_;
  }
  // As wide as the code panel under them (DrawCodes), split into one tab per slot.
  const float pw = std::min(width - 80 * u, 900 * u), px = (width - pw) * 0.5f, gap = 14 * u, h = 58 * u;
  const float tw = (pw - gap * float(friend_slots_ - 1)) / float(friend_slots_);
  for (int slot = 0; slot < friend_slots_; ++slot) {
    const ImVec2 a{px + float(slot) * (tw + gap), top}, b{a.x + tw, top + h};
    const bool chosen = slot == slot_;
    if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) slot_ = slot;
    // How far this friend is: 0 nobody yet, 1 codes going back and forth, 2 in, 3 dropped.
    int state = 0;
    if (Addon* const a = addons_[slot].get()) {
      std::lock_guard lock(a->mutex);
      state = a->connected && a->ended.rfind("connection", 0) == 0 ? 3
              : a->connected && a->ended.empty() && a->error.empty() ? 2
              : a->ended.empty() && a->error.empty()                 ? 1
                                                                     : 0;
    }
    DrawBox(dl, a, b, chosen || state == 2, state == 2, !chosen && Inside(io, a, b), u);
    if (chosen) dl->AddRect({a.x - 3 * u, a.y - 3 * u}, {b.x + 3 * u, b.y + 3 * u}, kGold, 14 * u, 0, 2.5f * u);
    const ImVec2 dot{a.x + 22 * u, a.y + h * 0.5f};
    if (state == 1) {
      Spinner(dl, dot, 8 * u, u);
    } else if (state == 2) {
      Tick(dl, dot, 8 * u, kGreen, u);
    } else {
      dl->AddCircle(dot, 7 * u, state == 3 ? kRed : kDim, 20, 2 * u);
    }
    const std::string name = (german_ ? "Freund " : "Friend ") + std::to_string(slot + 1);
    const std::string player = (german_ ? "Spieler " : "Player ") + std::to_string(slot + 2);
    const float x = a.x + 42 * u;
    Text(dl, bold_, 19 * u, {x, a.y + 8 * u}, chosen ? kWhite : kDim, name);
    const char* what = state == 3   ? (german_ ? "nicht mehr verbunden" : "not connected any more")
                       : state == 2 ? (german_ ? "dabei" : "in")
                       : state == 1 ? (german_ ? "Codes ..." : "codes ...")
                                    : (german_ ? "frei" : "free");
    Text(dl, regular_, 15 * u, {x, a.y + 32 * u}, state == 2 ? kGreen : state == 3 ? kRed : kDim,
         player + ", " + what);
  }
  return top + h + 22 * u;
}

void CoopScreen::DrawInvite(float width, float top, float bottom, float u, bool back) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float pw = std::min(width - 80 * u, 900 * u), px = (width - pw) * 0.5f, pad = 36 * u;
  const float panel_h = std::min(bottom - top, 236 * u);
  const ImVec2 pa{px, top}, pb{px + pw, top + panel_h};
  DrawCardFrame(dl, pa, pb, 26 * u, u, false);
  Link link;
  link.game_left = true;
  const float radius = 30 * u, ly = pa.y + pad + 34 * u;
  DrawLink(dl, bold_, {pa.x + pad + 56 * u, ly}, {pb.x - pad - 56 * u, ly}, radius, link, german_ ? "Du" : "You",
           german_ ? "Noch ein Freund" : "One more friend", u);
  const std::string player = std::to_string(slot_ + 2);
  const std::string text =
      german_ ? "Lad noch einen Freund ein: Er spielt als Spieler " + player + " mit, mit seinem eigenen Controller."
              : "Invite one more friend: they play along as player " + player + ", with their own controller.";
  Text(dl, bold_, 19 * u, {pa.x + pad, ly + 100 * u}, kWhite, text, pw - 2 * pad);
  // Over the running game the add-on takes the game's window at once. Not once the hosted game is over: the next one
  // is hosted from the start screen.
  if (!game_over_ && Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter)) {
    HubLog("coop: invite friend " + std::to_string(slot_ + 1) + (game_started_ ? ", the game runs" : ""));
    StartAddon(true, game_started_, slot_);
    return;
  }
  if (back) {
    if (game_started_) {
      // A free slot over a running game: back to it, the friends in it play on, the dropped ones are let go of
      // (code review 2026-12-14, two rounds).
      ForgetDropped();
      open_ = false;
      front_ = false;
    } else {
      StopAddon();  // the lobby is called off
    }
  }
}

}  // namespace coreoflight
