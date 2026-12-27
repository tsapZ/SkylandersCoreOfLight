#pragma once

// Why two players' PCs don't find each other, in a sentence or two for the page: read from the co-op add-on's NET lines
// (its src/probe/main.cpp lists them; since 2026-12-24). An add-on without them, or a friend's side that says nothing
// about its network, gives kNone, and the page keeps its usual text. Header only, so tests/coop_reason_test.cpp needs
// nothing else. Not in the texts: codes, numbers, whose fault it is. Those lines are in the log (coop_report.h).

#include <string>
#include <string_view>

#include "launcher_texts.h"

namespace coreoflight {

enum class CoopReason {
  kNone,
  kSlow,           // still trying, nothing special known
  kStrict,         // a strict router on one side (or on both, but one has a port open)
  kBothStrict,     // on both, and no port open: no direct way
  kOwnOffline,     // no way out to the internet for the add-on from this PC
  kFriendOffline,
  kOwnVpn,         // this PC's internet goes through a VPN
  kCodeOld,        // this PC's public address changed after its code went out
  kVersions,       // the friend's code is of a kind this add-on doesn't know yet
  kNoAnswer,
};

// What the NET lines said so far.
struct CoopNet {
  bool known = false;  // the add-on says NET lines at all
  bool strict = false, offline = false, open_port = false;
  bool friend_strict = false, friend_offline = false, friend_open_port = false;
  bool code_old = false;
  std::string why;  // the add-on's own reason, once it gave up
};

// The value of `key` in a line of "key=value" words, empty without it.
inline std::string_view CoopNetValue(std::string_view line, std::string_view key) {
  size_t at = 0;
  while (at < line.size()) {
    size_t end = line.find(' ', at);
    if (end == std::string_view::npos) end = line.size();
    const std::string_view word = line.substr(at, end - at);
    if (word.size() > key.size() && word.starts_with(key) && word[key.size()] == '=') return word.substr(key.size() + 1);
    at = end + 1;
  }
  return {};
}

inline void ReadCoopNetLine(CoopNet& net, std::string_view line) {
  if (!line.starts_with("NET ")) return;
  net.known = true;
  if (line.starts_with("NET friend ")) {
    net.friend_strict = CoopNetValue(line, "nat") == "strict";
    net.friend_open_port = CoopNetValue(line, "mapped") == "yes";
    net.friend_offline = CoopNetValue(line, "stun") == "no" && CoopNetValue(line, "ipv6") == "no" && !net.friend_open_port;
    return;
  }
  if (line.starts_with("NET tried ")) {
    net.why = CoopNetValue(line, "why");
    return;
  }
  if (const std::string_view nat = CoopNetValue(line, "nat"); !nat.empty()) {
    net.strict = nat == "strict";
    net.offline = CoopNetValue(line, "stun") == "no" && CoopNetValue(line, "ipv6") == "no";
  }
  if (const std::string_view map = CoopNetValue(line, "map"); !map.empty()) {
    net.open_port = map == "pcp" || map == "natpmp" || map == "upnp";
  }
  if (CoopNetValue(line, "code") == "outdated") net.code_old = true;
}

// `error`: the add-on's last ERROR sentence. `slow`: it is trying for longer than usual, `minute`: for a minute already.
// `failed`: it gave up.
inline CoopReason WhyNotConnected(const CoopNet& net, std::string_view error, bool slow, bool minute, bool failed) {
  if (error.starts_with("that code is from a newer")) return CoopReason::kVersions;  // also said by an older add-on
  if (!net.known) return CoopReason::kNone;
  if (net.code_old) return CoopReason::kCodeOld;
  if (failed) {
    if (net.why.empty()) return CoopReason::kNone;
    if (net.why == "code_outdated") return CoopReason::kCodeOld;
    if (net.why == "own_blocked") return CoopReason::kOwnOffline;
    if (net.why == "friend_blocked") return CoopReason::kFriendOffline;
    if (net.why == "own_vpn") return CoopReason::kOwnVpn;
  } else if (!slow) {
    return CoopReason::kNone;
  }
  // From both sides' lines, not from `why`: both pages say the same then, and the same while it tries and after.
  // Without the internet two PCs in one home still find each other: said once that had its time.
  if (net.offline || net.friend_offline) {
    if (!failed && !minute) return CoopReason::kSlow;
    return net.offline ? CoopReason::kOwnOffline : CoopReason::kFriendOffline;
  }
  if (net.strict && net.friend_strict && !net.open_port && !net.friend_open_port) return CoopReason::kBothStrict;
  if (net.strict || net.friend_strict) return CoopReason::kStrict;
  return failed ? CoopReason::kNoAnswer : CoopReason::kSlow;
}

// What the page says: what is the matter, and what the two can do now. "" for kNone.
inline const char* CoopReasonText(CoopReason reason, bool failed, bool german) {
  auto text = [&](const char* de, const char* en) { return german ? de : T(en, de); };
  switch (reason) {
    case CoopReason::kNone:
      return "";
    case CoopReason::kSlow:
      return text("Das dauert l\xC3\xA4nger als sonst. Lasst Core of Light auf beiden PCs offen: Es probiert weiter.",
                  "This takes longer than usual. Keep Core of Light open on both PCs: it is still trying.");
    case CoopReason::kStrict:
      return failed ? text("Ein strenger Router l\xC3\xA4sst euch nicht zueinander. Aktualisiert Core of Light auf beiden PCs und "
                           "macht neue Codes. Hilft das nicht, schaltet in einem der Router UPnP ein.",
                           "A strict router keeps you apart. Update Core of Light on both PCs and make new codes. If that "
                           "doesn't help, turn on UPnP in one of the routers.")
                    : text("Ein strenger Router macht das Verbinden schwerer. Lasst Core of Light auf beiden PCs offen: Es "
                           "probiert weiter.",
                           "A strict router makes connecting harder. Keep Core of Light open on both PCs: it is still trying.");
    case CoopReason::kBothStrict:
      return failed ? text("Eure beiden Router lassen keine direkte Verbindung zu. Schaltet in einem davon UPnP ein (FRITZ!Box: "
                           "\xE2\x80\x9ESelbstst\xC3\xA4ndige Portfreigaben\xE2\x80\x9C) oder geht beide ins selbe "
                           "kostenlose VPN (bei einem Spieler "
                           "klappte Radmin VPN). Macht dann neue Codes.",
                           "Your two routers allow no direct connection. Turn on UPnP in one of them, or both join the same "
                           "free VPN (Radmin VPN worked for one player). Then make new codes.")
                    : text("Eure beiden Router sind streng, da klappt es meistens nicht. Es probiert weiter. Besser: "
                           "Schaltet in einem Router UPnP ein und macht neue Codes.",
                           "Both of your routers are strict, so this usually doesn't work. It is still trying. Better: turn "
                           "on UPnP in one router and make new codes.");
    case CoopReason::kOwnOffline:
      return text("Core of Light kommt von diesem PC aus nicht ins Internet. Pr\xC3\xBC" "f die Verbindung, schalte ein VPN oder "
                  "eine zus\xC3\xA4tzliche Firewall aus und macht neue Codes.",
                  "Core of Light can't reach the internet from this PC. Check the connection, turn off a VPN or an extra "
                  "firewall, and make new codes.");
    case CoopReason::kFriendOffline:
      return text("Core of Light kommt vom PC deines Freundes aus nicht ins Internet. Pr\xC3\xBC" "ft dort die Verbindung, "
                  "schaltet ein VPN oder eine zus\xC3\xA4tzliche Firewall aus und macht neue Codes.",
                  "Core of Light can't reach the internet from your friend's PC. Check the connection there, turn off a VPN "
                  "or an extra firewall, and make new codes.");
    case CoopReason::kOwnVpn:
      return text("Das Internet dieses PCs l\xC3\xA4uft \xC3\xBC" "ber ein VPN, das kann die Verbindung verhindern. Schalte es aus "
                  "und macht neue Codes.",
                  "This PC's internet goes through a VPN, which can stop the connection. Turn it off and make new codes.");
    case CoopReason::kCodeOld:
      return text("Der Code ist zu alt: Die Internetadresse dieses PCs hat sich inzwischen ge\xC3\xA4ndert. Macht neue "
                  "Codes.",
                  "The code is too old: this PC's internet address has changed since. Make new codes.");
    case CoopReason::kVersions:
      return text("Ihr habt verschiedene Versionen. Aktualisiert Core of Light auf beiden PCs und macht dann neue Codes.",
                  "You have different versions. Update Core of Light on both PCs, then make new codes.");
    case CoopReason::kNoAnswer:
      // An older add-on's code doesn't show a strict router, so new codes alone may never help: both update first.
      return text("Der andere PC hat nicht geantwortet. Aktualisiert Core of Light auf beiden PCs, macht neue Codes und "
                  "f\xC3\xBCgt die Antwort innerhalb einer Minute ein.",
                  "The other PC didn't answer. Update Core of Light on both PCs, make new codes and paste the reply within a "
                  "minute.");
  }
  return "";
}

}  // namespace coreoflight
