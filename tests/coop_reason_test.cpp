// Why two PCs don't find each other (coop_reason.h), from the co-op add-on's NET lines as each side gets them.

#include <cstdio>
#include <string>
#include <vector>

#include "coop_reason.h"

using namespace coreoflight;

static int failed = 0;

static void Check(bool ok, const std::string& what) {
  if (ok) return;
  std::printf("FAIL %s\n", what.c_str());
  ++failed;
}

static CoopNet Net(const std::vector<std::string>& lines) {
  CoopNet net;
  for (const std::string& line : lines) ReadCoopNetLine(net, line);
  return net;
}

// One side's network, as its own line and as the other side's "NET friend" line.
struct Side {
  bool strict = false, stun = true, port = false;
  std::string Own() const {
    return std::string("NET nat=") + (strict ? "strict" : "normal") + " stun=" + (stun ? "yes" : "no") +
           " map=" + (port ? "upnp" : "no") + " ipv6=no vpn=no";
  }
  std::string Friend() const {
    return std::string("NET friend nat=") + (strict ? "strict" : "normal") + " stun=" + (stun ? "yes" : "no") +
           " mapped=" + (port ? "yes" : "no") + " ipv6=no";
  }
};

int main() {
  // An add-on without NET lines: nothing to say, but a newer code it can tell.
  Check(WhyNotConnected(CoopNet{}, "no connection within 60 s", true, true, true) == CoopReason::kNone, "an old add-on");
  Check(WhyNotConnected(CoopNet{}, "that code is from a newer co-op add-on: both players need the same version", false,
                        false, false) == CoopReason::kVersions,
        "a newer code");
  Check(WhyNotConnected(Net({"NETWORK nat=strict", "CHECK nat=strict"}), "", true, true, true) == CoopReason::kNone, "no NET line");

  // Both pages name the same thing, whoever hosts, while it tries and after.
  Side normal, strict, port, offline;
  strict.strict = port.strict = port.port = true;
  offline.stun = false;
  struct Pair {
    Side a, b;
    CoopReason trying, after;
    const char* why_a;
    const char* why_b;
  };
  for (const Pair& p : {Pair{normal, normal, CoopReason::kSlow, CoopReason::kNoAnswer, "no_answer", "no_answer"},
                        Pair{strict, normal, CoopReason::kStrict, CoopReason::kStrict, "own_strict", "friend_strict"},
                        Pair{strict, strict, CoopReason::kBothStrict, CoopReason::kBothStrict, "both_strict", "both_strict"},
                        Pair{port, strict, CoopReason::kStrict, CoopReason::kStrict, "own_strict", "own_strict"}}) {
    const std::string name = p.a.Own() + " / " + p.b.Own();
    CoopNet a = Net({p.a.Own(), p.b.Friend()}), b = Net({p.b.Own(), p.a.Friend()});
    Check(WhyNotConnected(a, "", false, false, false) == CoopReason::kNone, name + ": nothing in the first seconds");
    Check(WhyNotConnected(a, "", true, false, false) == p.trying && WhyNotConnected(b, "", true, false, false) == p.trying, name + ": trying");
    ReadCoopNetLine(a, std::string("NET tried host=1 srflx=1 prflx=0 v6=0 answered=0 heard=0 why=") + p.why_a);
    ReadCoopNetLine(b, std::string("NET tried host=1 srflx=1 prflx=0 v6=0 answered=0 heard=0 why=") + p.why_b);
    Check(WhyNotConnected(a, "", true, true, true) == p.after && WhyNotConnected(b, "", true, true, true) == p.after, name + ": after");
  }

  // No internet: the same, seen from here and from there.
  Check(WhyNotConnected(Net({offline.Own(), normal.Friend()}), "", true, true, false) == CoopReason::kOwnOffline, "offline here");
  Check(WhyNotConnected(Net({normal.Own(), offline.Friend()}), "", true, true, false) == CoopReason::kFriendOffline, "offline there");
  // Not in the first minute: two PCs in one home connect without it.
  Check(WhyNotConnected(Net({offline.Own(), offline.Friend()}), "", true, false, false) == CoopReason::kSlow, "offline, one home");
  Check(WhyNotConnected(Net({normal.Own(), offline.Friend()}), "", true, false, false) == CoopReason::kSlow, "offline there, first");
  Check(WhyNotConnected(Net({offline.Own(), normal.Friend(), "NET tried host=1 why=own_blocked"}), "", true, true, true) ==
            CoopReason::kOwnOffline,
        "offline here, after");
  Check(WhyNotConnected(Net({normal.Own(), offline.Friend(), "NET tried host=1 why=friend_blocked"}), "", true, true, true) ==
            CoopReason::kFriendOffline,
        "offline there, after");
  Check(WhyNotConnected(Net({"NET nat=unknown stun=no map=no ipv6=yes vpn=no"}), "", true, false, false) == CoopReason::kSlow,
        "IPv6 is a way");
  // Said at once: the code in the friend's hands is worth nothing any more.
  Check(WhyNotConnected(Net({normal.Own(), "NET code=outdated"}), "", false, false, false) == CoopReason::kCodeOld, "an old code");
  // The router's late answer counts.
  Check(WhyNotConnected(Net({"NET nat=strict stun=yes map=late ipv6=no vpn=no", strict.Friend(), "NET map=pcp"}), "", true,
                        false, false) == CoopReason::kStrict,
        "a port opened late");
  Check(WhyNotConnected(Net({normal.Own(), normal.Friend(), "NET tried host=1 why=own_vpn"}), "", true, true, true) ==
            CoopReason::kOwnVpn,
        "a VPN");
  // It ended without a word why (called off, say): the page's usual text. A reason from a later add-on: no answer.
  Check(WhyNotConnected(Net({strict.Own()}), "", true, true, true) == CoopReason::kNone, "no reason given");
  Check(WhyNotConnected(Net({normal.Own(), "NET tried why=something_new"}), "", true, true, true) == CoopReason::kNoAnswer,
        "a new reason");

  // An older add-on's code looks like a normal router's: updating is said, not only new codes.
  Check(std::string(CoopReasonText(CoopReason::kNoAnswer, true, false)).find("Update Core of Light on both") != std::string::npos &&
            std::string(CoopReasonText(CoopReason::kNoAnswer, true, true)).find("Aktualisiert Core of Light auf beiden") != std::string::npos,
        "no answer: both update");

  // The texts: there in both languages, short, no code words.
  for (int r = 1; r <= int(CoopReason::kNoAnswer); ++r) {
    for (const bool after : {false, true}) {
      for (const bool german : {false, true}) {
        const std::string t = CoopReasonText(CoopReason(r), after, german);
        Check(t.size() > 40 && t.size() < 260 && t.back() == '.', "text " + std::to_string(r) + ": " + t);
        for (const char* no : {"NAT", "STUN", "UDP", "ICE", "0x", "_", "="}) {
          Check(t.find(no) == std::string::npos, std::string(no) + " in: " + t);
        }
      }
    }
  }

  std::printf(failed ? "%d failed\n" : "all good\n", failed);
  return failed != 0;
}
