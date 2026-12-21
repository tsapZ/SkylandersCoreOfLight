#pragma once

// What's new in this version of the launcher, a few short lines in English and German, shown at
// the bottom right of the launcher settings (LB / Q, #44). Rewritten for each release: only what a
// player notices, newest version only.

namespace coreoflight {

struct WhatsNewLine {
  const char* en;
  const char* de;
};

inline constexpr WhatsNewLine kWhatsNew[] = {
    {"Play together (beta): online co-op from PC to PC. One PC runs the game, friends join with a code, their own controller and their own Skylanders. Press the left stick or C on the start screen.",
     "Zusammen spielen (Beta): Online-Koop von PC zu PC. Das Spiel l\xC3\xA4uft auf einem PC, Freunde kommen mit einem Code, ihrem Controller und ihren eigenen Skylanders dazu. Linker Stick oder C auf dem Startbildschirm."},
    {"The host chooses the picture quality with X: automatic, or up to 10, 15, 25 or 40 Mbit/s for each friend.",
     "Der Gastgeber w\xC3\xA4hlt mit X die Bildqualit\xC3\xA4t: automatisch oder bis zu 10, 15, 25 oder 40 Mbit/s pro Freund."},
    {"Report a problem now says how a co-op session ran, without names, addresses or codes.",
     "Problem melden sagt jetzt auch, wie eine Koop-Runde lief, ohne Namen, Adressen oder Codes."},
};

}  // namespace coreoflight
