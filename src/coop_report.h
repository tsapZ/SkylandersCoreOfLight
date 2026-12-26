#pragma once

// What of the co-op add-on's output may go into the launcher's log, and with it into a problem report: the numbers that
// say how a session ran, never who played. A list of what is allowed, not of what is not: a line, a key or a value
// that isn't known here is left out, so a new line in the add-on can't bring a name, an address, a connection code or
// a path along. Header only, so tests/coop_report_test.cpp needs nothing else.

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>
#include <string_view>

namespace coreoflight {

// "1080", "-3", "12.5", "118/120", "1920x1080": at most seven digits in a row and one dot, so no IP address, port pair
// or code passes.
inline bool CoopReportNumber(std::string_view v) {
  if (v.empty() || v.size() > 15) return false;
  int digits = 0, dots = 0, parts = 0;
  for (size_t i = 0; i < v.size(); ++i) {
    const char c = v[i];
    if (c >= '0' && c <= '9') {
      if (++digits > 7) return false;
      continue;
    }
    if (c == '-' && i == 0) continue;
    if (digits == 0) return false;
    if (c == '.' && ++dots > 1) return false;
    if ((c == '/' || c == 'x') && ++parts > 1) return false;
    if (c != '.' && c != '/' && c != 'x') return false;
    digits = 0;
  }
  return digits > 0;
}

// The line for the log, empty when nothing of it may go there. The add-on has the same rules (its src/session_line.h):
// change both together.
inline std::string CoopReportLine(std::string_view line) {
  // "OTHER <line>": what the other side's add-on said, so one player's report holds both. Not to be trusted: the same
  // rules, once more.
  if (line.starts_with("OTHER ")) {
    if (line.substr(6).starts_with("OTHER")) return {};
    const std::string kept = CoopReportLine(line.substr(6));
    return kept.empty() ? kept : "OTHER " + kept;
  }
  const size_t space = line.find(' ');
  const std::string_view tag = line.substr(0, space);
  const std::string_view rest = space == std::string_view::npos ? std::string_view{} : line.substr(space + 1);
  auto has = [&](std::string_view what) { return rest.find(what) != std::string_view::npos; };

  // Numbers: "key=value" words with a known key.
  static constexpr std::string_view kNumbers[] = {"CHECK", "RATE", "RATECTL", "RTT", "VIDEO", "LOOP",
                                                  "CAPTURED", "AUDIO", "GUEST", "TUNING", "LIVE"};
  static constexpr std::string_view kKeys[] = {
      "rtt", "shown", "latency", "kbps", "start", "t", "target", "from", "queue", "frame_loss", "packet_loss",
      "arrived_kbps", "changes", "min", "mean", "last", "n", "got", "median", "p95", "max", "frames", "sent",
      "encode_median", "decode_median", "latency_median", "latency_p95", "latency_max", "keyframes", "send", "transit",
      "tick_late_median", "tick_late_p95", "ping_max", "picture_max", "lock_max", "encode_max", "send_max", "slow",
      "arrived", "replaced", "callback_max", "heard", "decoded", "sound", "first", "no_channel", "drops", "lost",
      "nacked", "resent", "profile", "fps", "ping", "decode", "screen", "gap",
      "picture", "jitter"};
  if (std::find(std::begin(kNumbers), std::end(kNumbers), tag) != std::end(kNumbers)) {
    std::string out;
    size_t at = 0;
    while (at < rest.size()) {
      size_t end = rest.find(' ', at);
      if (end == std::string_view::npos) end = rest.size();
      const std::string_view word = rest.substr(at, end - at);
      const size_t eq = word.find('=');
      if (eq != std::string_view::npos &&
          std::find(std::begin(kKeys), std::end(kKeys), word.substr(0, eq)) != std::end(kKeys) &&
          CoopReportNumber(word.substr(eq + 1))) {
        out += ' ';
        out += word;
      }
      at = end + 1;
    }
    if (tag == "CHECK" && rest.ends_with("-> ok")) out += " ok";
    if (tag == "CHECK" && rest.ends_with("-> slow")) out += " slow";
    if (tag == "TUNING" && has("codec=hevc")) out += " codec=hevc";
    if (tag == "TUNING" && has("codec=h264")) out += " codec=h264";
    if (tag == "RATE" && rest.starts_with("local network")) out += " local network";
    return out.empty() ? out : std::string(tag) + out;
  }

  // What kind of network this PC and the friend's are behind and what was tried (net/connect_help.h): known words and small
  // numbers, the add-on puts no address in them.
  if (tag == "NET") {
    static constexpr std::string_view kNetKeys[] = {"nat", "stun", "map", "ipv6", "vpn", "mapped", "guesses", "doors", "code",
                                                    "host", "srflx", "prflx", "v6", "answered", "heard", "why"};
    static constexpr std::string_view kNetWords[] = {
        "yes", "no", "none", "normal", "strict", "unknown", "pcp", "natpmp", "upnp", "refused", "second_router", "late",
        "outdated", "code_outdated", "own_blocked", "friend_blocked", "own_vpn", "both_strict", "own_strict", "friend_strict",
        "no_answer"};
    std::string out = "NET";
    size_t at = 0;
    while (at < rest.size()) {
      size_t end = rest.find(' ', at);
      if (end == std::string_view::npos) end = rest.size();
      const std::string_view word = rest.substr(at, end - at);
      const size_t eq = word.find('=');
      const std::string_view value = eq == std::string_view::npos ? std::string_view{} : word.substr(eq + 1);
      const bool number = !value.empty() && value.size() <= 4 && value.find_first_not_of("0123456789") == std::string_view::npos;
      if (at == 0 && (word == "friend" || word == "help" || word == "tried")) {
        out += " " + std::string(word);
      } else if (eq != std::string_view::npos &&
                 std::find(std::begin(kNetKeys), std::end(kNetKeys), word.substr(0, eq)) != std::end(kNetKeys) &&
                 (number || std::find(std::begin(kNetWords), std::end(kNetWords), value) != std::end(kNetWords))) {
        out += " " + std::string(word);
      }
      at = end + 1;
    }
    return out == "NET" ? std::string() : out;
  }

  // How often the guest's own figure files were written, how often not, and why (the add-on's figures/guest_writes.h): two
  // numbers and a known word. For "my figure's progress is gone" after an evening at a friend's.
  if (tag == "WRITES") {
    const size_t refused = rest.find(" refused="), last = rest.find(" last=");
    if (!rest.starts_with("saved=") || refused == std::string_view::npos || last == std::string_view::npos || last < refused) return {};
    if (!CoopReportNumber(rest.substr(6, refused - 6)) || !CoopReportNumber(rest.substr(refused + 9, last - refused - 9))) return {};
    for (const std::string_view why : {"none", "other_figure", "backup_failed", "write_failed"}) {
      if (rest.substr(last + 6) == why) return std::string(line);
    }
    return {};
  }

  if (tag == "PICTURE") {  // "PICTURE 1920x1080 in 1920x1088"
    const std::string_view size = rest.substr(0, rest.find(' '));
    return CoopReportNumber(size) ? "PICTURE " + std::string(size) : std::string();
  }
  if (tag == "CODEC") {
    return rest == "H.265" || rest == "H.264" ? "CODEC " + std::string(rest) : std::string();
  }
  // Whose video chip, not the driver's own text.
  if (tag == "ENCODER" || tag == "DECODER") {
    const char* maker = has("AMD")                       ? "AMD"
                        : has("NVIDIA")                  ? "NVIDIA"
                        : has("Intel")                   ? "Intel"
                        : has("Microsoft") || has("MFT") ? "Microsoft"
                        : has("FFmpeg")                  ? "FFmpeg"
                                                         : "other";
    std::string out = std::string(tag) + " " + maker + (has("(hardware)") ? " hardware" : "");
    // The software encoder after the card's failed ("...; hardware: <why>", the add-on's H264Encoder::Open):
    // which of its fixed reasons, never the driver's text (an encoder busy in OBS, 2026-12-21).
    if (has("; hardware: ")) {
      out += has("no hardware") ? " (card encoder: none)"
             : has("activating") ? " (card encoder: would not start)"
                                 : " (card encoder: failed)";
    }
    return out;
  }
  // How the two PCs reached each other: the kind of each end's address, never the address.
  if (tag == "CONNECTED") {
    std::string out = "CONNECTED";
    size_t at = 0;
    while (at < rest.size()) {
      size_t end = rest.find(' ', at);
      if (end == std::string_view::npos) end = rest.size();
      const std::string_view kind = rest.substr(at, end - at).substr(0, rest.substr(at, end - at).find(':'));
      if (kind == "host" || kind == "srflx" || kind == "prflx" || kind == "relay") out += " " + std::string(kind);
      at = end + 1;
    }
    return out;
  }
  // Why it ended, or what went wrong: the add-on's own sentences only, the start of one is enough.
  if (tag == "ENDED" || tag == "ERROR" || tag == "RESTART") {
    static constexpr std::string_view kReasons[] = {
        "connection failed", "connection closed", "by the launcher", "the game's window closed",
        "the host ended the session", "the window closed", "no connection", "no window with",
        "no local description", "no H.264 decoder", "both play their own copy of", "the friend left", "no own copy", "figure", "game link", "check",
        "--capture needs the hardware encoder", "no graphics card that can convert the game's picture"};
    for (const std::string_view reason : kReasons) {
      if (rest.starts_with(reason)) return std::string(tag) + " " + std::string(reason);
    }
    // "video: <step> failed (0x........)": the add-on's own words for the step and the Windows code, nothing else (letters,
    // spaces and an apostrophe, so no path, name with a dot or address can come along).
    if (std::string_view step = rest.starts_with("video: ") ? rest.substr(7) : rest; step.size() < 120) {
      for (const std::string_view fixed :
           {"the hardware encoder asks for no input", "the encoder sends no events", "encoder output buffer",
            "encoder output copy", "encoder input buffer", "no graphics card to convert the picture on"}) {
        if (step == fixed) return std::string(line);
      }
      const size_t code = step.find(" failed (0x");
      if (code != std::string_view::npos && step.size() == code + 20 && step.back() == ')' &&
          step.substr(code + 11, 8).find_first_not_of("0123456789ABCDEFabcdef") == std::string_view::npos &&
          std::all_of(step.begin(), step.begin() + std::ptrdiff_t(code), [](unsigned char c) {
            return std::isalnum(c) || c == ' ' || c == '\'';
          })) {
        return std::string(line);
      }
    }
    return std::string(tag) + " other";
  }
  // Where the add-on crashed (its src/crash_line.h): module file names, offsets and the exception's numbers. Only the
  // characters such a line is made of, so no folder and no address with a port can come along.
  if (tag == "CRASH") {
    if (rest.size() > 900) return "CRASH";
    int dots = 0;
    for (const char c : rest) {
      if (!std::isalnum(static_cast<unsigned char>(c)) && std::string_view(" .,+_-").find(c) == std::string_view::npos) return "CRASH";
      dots = c == '.' ? dots + 1 : c == ' ' ? 0 : dots;
      if (dots > 2) return "CRASH";  // four numbers with dots: an address, not a module
    }
    return std::string(line);
  }
  // Which kind of session it is: the shared game's picture, or each on their own copy.
  if (tag == "STREAM") return "STREAM";
  if (tag == "OWNGAME") return rest == "ready" ? "OWNGAME ready" : "OWNGAME";
  // Which kind of controller the guest plays with.
  if (tag == "CONTROLLER") {
    for (const std::string_view kind : {"Xbox", "PlayStation", "Nintendo", "other", "none"})
      if (rest == kind) return std::string(line);
    return {};
  }
  if (tag == "WAITING") return "WAITING for the game's window";
  return {};
}

}  // namespace coreoflight
