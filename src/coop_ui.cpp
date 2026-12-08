#include "coop_ui.h"

#include <algorithm>
#include <cfloat>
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
  HubLog(std::string("coop: Play together, ") + AllGames()[game].name_en);
}

void CoopScreen::Message(const std::string& text) {
  message_ = text;
  message_until_ = ImGui::GetTime() + 5.0;
}

// The guest's figure files that can play in this game, under the profile's figure folder (FiguresDir, searched as
// CountFigures does): those in the folder of this game or an earlier one (their figures play in the later games) and in
// folders of no game's name; not those of a later game's folder (this game wouldn't know them). By folder, then name.
void CoopScreen::ListGuestFigures() {
  figures_.clear();
  figure_choice_ = 0;
  figure_scroll_ = 0;
  figure_no_save_ = false;
  const std::filesystem::path root = FiguresDir();
  const auto& games = AllGames();
  std::error_code ec;
  for (std::filesystem::recursive_directory_iterator it(root, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (!it->is_regular_file(ec) || !skylanders::portal::IsFigureFileName(it->path())) continue;
    const std::filesystem::path relative = it->path().lexically_relative(root);
    std::string folder;
    if (std::distance(relative.begin(), relative.end()) > 1) {
      const std::u8string first = relative.begin()->u8string();
      folder.assign(first.begin(), first.end());
    }
    bool later = false;
    for (size_t g = game_ + 1; g < games.size(); ++g) later = later || folder == games[g].name_en;
    if (later) continue;
    const std::u8string stem = it->path().stem().u8string();
    figures_.push_back({it->path(), std::string(stem.begin(), stem.end()), folder});
  }
  std::sort(figures_.begin(), figures_.end(), [](const GuestFigure& a, const GuestFigure& b) {
    return a.game != b.game ? a.game < b.game : a.name < b.name;
  });
  // Two "Spyro" cards would look the same (code review 2026-12-08: the old list named the folder): those cards say
  // which game's folder they come from.
  for (auto& f : figures_) {
    f.twin = std::count_if(figures_.begin(), figures_.end(), [&f](const GuestFigure& g) { return g.name == f.name; }) > 1;
  }
  HubLog("coop: figure choice, " + std::to_string(figures_.size()) + " figure file(s)");
}

// Join's first step: which figure of the guest's plays on the host's portal, as a grid of framed figure cards with
// the figures' pictures (those the games left, FigurePicture). Card 0 is none (the host's portal menu gives player 2
// one, as before); a figure goes over as a copy and the game's writes come back into the guest's file (the add-on
// keeps the file as it was in <file>.before-coop).
void CoopScreen::DrawFigureChoice(float width, float top, float bottom, float u, bool back) {
  const ImGuiIO& io = ImGui::GetIO();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float left = 48 * u;
  Text(dl, bold_, 22 * u, {left, top}, kWhite, german_ ? "Welche Figur nimmst du mit?" : "Which figure do you bring?");
  // Whether the figure's own progress (XP, gold, hats, upgrades) comes home: the story is always the host's save (the
  // owner's choice 2026-12-08, saving to the figure the default). A two-part pill at the title line's right end; Y,
  // Tab or a click on a part switches. With "No figure" there is nothing to choose: no pill.
  if (figure_choice_ > 0) {
    const float ps = 16 * u, ph = 32 * u, seg = 16 * u, py = top - 5 * u;
    const char* labels[2] = {german_ ? "Auf meine Figur speichern" : "Save to my figure",
                             german_ ? "Figur nicht \xC3\xA4ndern" : "Leave my figure as is"};
    const float w0 = TextWidth(bold_, ps, labels[0]) + 2 * seg, w1 = TextWidth(bold_, ps, labels[1]) + 2 * seg;
    const ImVec2 a{width - left - w0 - w1, py}, m{width - left - w1, py}, b{width - left, py + ph};
    if (Pressed(ImGuiKey_GamepadFaceUp, ImGuiKey_Tab)) figure_no_save_ = !figure_no_save_;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && Inside(io, a, b)) figure_no_save_ = io.MousePos.x >= m.x;
    dl->AddRectFilled(a, b, kBoxFill, ph * 0.5f);
    const ImVec2 sa = figure_no_save_ ? ImVec2{m.x, a.y} : a, sb = figure_no_save_ ? b : ImVec2{m.x, b.y};
    dl->AddRectFilled(sa, sb, figure_no_save_ ? Rgba(110, 84, 24) : Rgba(30, 80, 50), ph * 0.5f);
    dl->AddRect(a, b, kBoxRim, ph * 0.5f, 0, 1.5f * u);
    for (int k = 0; k < 2; ++k) {
      const bool on = (k == 1) == figure_no_save_;
      Text(dl, bold_, ps, {(k ? m.x : a.x) + seg, py + (ph - ps) * 0.5f}, on ? (k ? kGold : kGreen) : kDim, labels[k]);
    }
    const float gw = HintGlyphWidth(bold_, ps, "Y", "Tab");
    HintGlyph(dl, bold_, ps, {a.x - gw - 10 * u, py + (ph - ps) * 0.5f}, "Y", Rgba(220, 180, 40), "Tab");
  }
  const bool no_save = figure_choice_ > 0 && figure_no_save_;
  Text(dl, regular_, 16 * u, {left, top + 34 * u}, kDim,
       no_save ? (german_ ? "Die Story speichert das Spiel deines Freundes. Deine Figur bleibt, wie sie ist."
                         : "Your friend's game saves the story. Your figure stays as it is.")
              : (german_ ? "Die Story speichert das Spiel deines Freundes. XP, Gold und H\xC3\xBC" "te deiner Figur "
                           "kommen in deine Datei zur\xC3\xBC" "ck."
                         : "Your friend's game saves the story. Your figure's XP, gold and hats come back into your "
                           "file."),
       width - 2 * left);
  const float grid_top = top + 66 * u, tw = 140 * u, th = 196 * u, gap = 16 * u;
  const int cols = std::max(1, int((width - 2 * left + gap) / (tw + gap)));
  const int count = int(figures_.size()) + 1;
  const int rows = (count + cols - 1) / cols;
  const int visible = std::max(1, int((bottom - grid_top + gap) / (th + gap)));
  // The pad's and the arrow keys' repeat walks the grid; the wheel goes a row.
  auto held = [](ImGuiKey pad, ImGuiKey key) { return ImGui::IsKeyPressed(pad) || ImGui::IsKeyPressed(key); };
  if (held(ImGuiKey_GamepadDpadLeft, ImGuiKey_LeftArrow)) figure_choice_ = std::max(0, figure_choice_ - 1);
  if (held(ImGuiKey_GamepadDpadRight, ImGuiKey_RightArrow)) figure_choice_ = std::min(count - 1, figure_choice_ + 1);
  if (held(ImGuiKey_GamepadDpadUp, ImGuiKey_UpArrow) && figure_choice_ >= cols) figure_choice_ -= cols;
  if (held(ImGuiKey_GamepadDpadDown, ImGuiKey_DownArrow) && figure_choice_ / cols < rows - 1) {
    figure_choice_ = std::min(count - 1, figure_choice_ + cols);
  }
  if (io.MouseWheel != 0) figure_choice_ = std::clamp(figure_choice_ + (io.MouseWheel > 0 ? -cols : cols), 0, count - 1);
  const int row = figure_choice_ / cols;
  figure_scroll_ = std::clamp(figure_scroll_, float(std::max(0, row - visible + 1)), float(row));
  figure_scroll_ = std::clamp(figure_scroll_, 0.0f, float(std::max(0, rows - visible)));
  const int first = int(figure_scroll_);
  bool go = Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter);
  const float grid_x = (width - (cols * (tw + gap) - gap)) * 0.5f;
  for (int i = first * cols; i < count && i < (first + visible) * cols; ++i) {
    const ImVec2 a{grid_x + float(i % cols) * (tw + gap), grid_top + float(i / cols - first) * (th + gap)};
    const ImVec2 b{a.x + tw, a.y + th};
    if (Inside(io, a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) figure_choice_ = i;
    if (Inside(io, a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      figure_choice_ = i;
      go = true;
    }
    const float s = th / 420.0f;
    DrawCardFrame(dl, a, b, 26 * s, s, figure_choice_ == i);
    const float inset = 13 * u, pic = tw - 2 * inset;
    const ImVec2 pa{a.x + inset, a.y + inset}, pb{pa.x + pic, pa.y + pic};
    ImTextureID picture{};
    if (i > 0) {
      GuestFigure& f = figures_[size_t(i - 1)];
      if (!f.looked) {
        f.looked = true;
        if (const auto data = skylanders::portal::LoadFigureFile(f.file)) {
          f.picture = FigurePicture(skylanders::portal::ReadFigureId(*data), skylanders::portal::ReadFigureVariant(*data));
        }
      }
      if (!f.picture.empty()) picture = LoadTexture(f.picture);
    }
    if (picture) {
      dl->AddImage(picture, pa, pb);
    } else {
      DrawPortalEmblem(dl, {(pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f}, pic * 0.3f, i == 0 ? kOtherSide : kLinkOff,
                       kOtherCore);
    }
    const std::string name = i == 0 ? (german_ ? "Ohne Figur" : "No figure") : figures_[size_t(i - 1)].name;
    dl->PushClipRect(a, {b.x, b.y - 8 * u}, true);
    Text(dl, bold_, 15 * u, {pa.x, pb.y + 6 * u}, kWhite, name, pic);
    if (i == 0) {
      Text(dl, regular_, 13 * u, {pa.x, pb.y + 26 * u}, kDim,
           german_ ? "Der Gastgeber gibt dir eine" : "The host gives you one", pic);
    } else if (const GuestFigure& f = figures_[size_t(i - 1)]; f.twin) {
      Text(dl, regular_, 13 * u, {pa.x, pb.y + 26 * u}, kDim,
           f.game.empty() ? (german_ ? "Figurenordner" : "Figures folder") : f.game, pic);
    }
    dl->PopClipRect();
  }
  if (count == 1) {
    Text(dl, regular_, 16 * u, {left, grid_top + th + gap}, kDim,
         german_ ? "In deinem Figurenordner ist keine Figur f\xC3\xBCr dieses Spiel."
                 : "Your figure folder has no figure for this game.",
         width - 2 * left);
  }
  if (go) StartAddon(false, figure_choice_ > 0 ? figures_[size_t(figure_choice_ - 1)].file : std::filesystem::path());
  if (back) mode_ = Mode::kChoose;
}

void CoopScreen::StartAddon(bool host, const std::filesystem::path& figure) {
  const std::filesystem::path addon = CoopAddonPath();
  if (addon.empty()) {
    Message(german_ ? "Das Koop-Programm fehlt" : "The co-op add-on is missing");
    return;
  }
  // The host's game starts once the friend is connected (Draw): the launcher hides while a game runs, and the codes
  // have to go back and forth before that. The add-on waits up to 2 minutes for the game's window.
  game_started_ = false;
  handed_over_ = false;
  copied_.clear();
  pasted_.clear();
  addon_ = std::make_unique<Addon>();
  std::wstring args = host ? L"host --game=" + exe_.filename().wstring() : L"join";
  // The whole argument quoted: a figure's path has spaces ("Chop Chop.dump"); a file path never ends in a backslash.
  if (!host && !figure.empty()) args += L" \"--figure=" + figure.wstring() + L"\"";
  if (!host && !figure.empty() && figure_no_save_) args += L" --no-figure-save";
  if (!addon_->Start(addon, args)) {
    addon_.reset();
    Message(german_ ? "Das Koop-Programm lie\xC3\x9F sich nicht starten" : "Could not start the co-op add-on");
    return;
  }
  mode_ = host ? Mode::kHost : Mode::kJoin;
  // No file name: logs go into public reports.
  HubLog(std::string("coop: add-on started, ") + (host ? "host" : figure.empty() ? "join" : "join with a figure"));
}

void CoopScreen::StopAddon() {
  addon_.reset();
  copied_.clear();
  pasted_.clear();
  mode_ = Mode::kChoose;
}

void* CoopScreen::TakeStartedProcess() {
#ifdef _WIN32
  if (!addon_ || handed_over_ || mode_ != Mode::kJoin) return nullptr;
  {
    std::lock_guard lock(addon_->mutex);
    // Not with an error (the add-on may run on without its window, and the launcher would wait hidden for it).
    if (!addon_->connected || !addon_->ended.empty() || !addon_->error.empty() || !addon_->process) return nullptr;
  }
  // A handle of the launcher's own: main.cpp closes the one it waits on, the Addon keeps its own.
  HANDLE copy = nullptr;
  if (!DuplicateHandle(GetCurrentProcess(), addon_->process, GetCurrentProcess(), &copy,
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
  const Game& game = AllGames()[game_];
  // The screen's name on the launcher's band, the game under it.
  const char* name = mode_ == Mode::kHost   ? (german_ ? "Gastgeber sein" : "Host this game")
                     : mode_ == Mode::kChoose ? (german_ ? "Zusammen spielen" : "Play together")
                                              : (german_ ? "Bei einem Freund mitspielen" : "Join a friend");
  const float band_bottom = DrawTitleTag(dl, bold_, 34 * u, 22 * u, 30 * u, u, name);
  Text(dl, bold_, 20 * u, {50 * u, band_bottom + 8 * u}, kDim, german_ ? game.name_de : game.name_en);
  const float top = band_bottom + 46 * u;
  // The bar at the bottom, as on the start screen.
  const float bar_l = 40 * u, bar_r = width - 40 * u, bar_t = height - 112 * u, bar_b = height - 36 * u;
  const float bottom = bar_t - 20 * u;
  const bool back = Pressed(ImGuiKey_GamepadFaceRight, ImGuiKey_Escape);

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
        {"Gastgeber sein", "Host this game",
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
    if (go && choice_ == 0) StartAddon(true);
    if (go && choice_ == 1) {
      ListGuestFigures();
      mode_ = Mode::kFigure;
    }
    if (back) open_ = false;
  } else if (mode_ == Mode::kFigure) {
    DrawFigureChoice(width, top, bottom, u, back);
  } else if (addon_) {
    DrawCodes(width, top, bottom, u, back);
  } else {
    mode_ = Mode::kChoose;
  }

  DrawBottomBar(dl, {bar_l, bar_t}, {bar_r, bar_b}, u);
  static HintRowFit hint_row;
  const float hs = hint_row.Size(22 * u);
  const float hy = bar_t + (bar_b - bar_t - hs * 1.05f) * 0.5f, hx0 = bar_l + 28 * u;
  float hx = hx0;
  if (mode_ == Mode::kChoose || mode_ == Mode::kFigure) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : "Choose");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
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
    if (start_game_ && !start_game_()) {  // the launcher says why
      StopAddon();
      return;
    }
  }
  const bool running = error.empty() && ended.empty();
  const bool copied = !code.empty() && copied_ == code;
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
      Text(dl, bold_, code_size, {a.x + 18 * u, a.y + (box_h - code_size) * 0.5f}, kWhite, ShortCode(pasted_));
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
  if (!error.empty()) {
    status = (german_ ? "Fehler: " : "Error: ") + error;
    status_col = kRed;
  } else if (!ended.empty()) {
    status = (german_ ? "Beendet: " : "Ended: ") + ended;
  } else if (connected) {
    status = host ? (german_ ? "Dein Freund ist dabei, als Spieler 2." : "Your friend is in, as player 2.")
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

  if (copy_now && (copy || Pressed(ImGuiKey_GamepadFaceDown, ImGuiKey_Enter))) {
    ImGui::SetClipboardText(code.c_str());
    copied_ = code;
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
        std::lock_guard lock(addon_->mutex);
        addon_->given = true;
        addon_->error.clear();
      }
      pasted_ = pasted;
      addon_->Write(pasted);
    }
  }
  // B: back to the choice; a running connection stays (the game or the guest's window goes on), anything else stops.
  if (back) {
    if (connected && ended.empty()) {
      open_ = false;
    } else {
      StopAddon();
    }
  }
}

}  // namespace coreoflight
