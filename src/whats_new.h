#pragma once

// What's new in this version of the launcher, a few short lines in English and German, shown at
// the bottom right of the launcher settings (LB / Q, #44). Rewritten for each release: only what a
// player notices, newest version only.

namespace coreoflight {

struct WhatsNewLine {
  const char* en;
  const char* de;
};

// texts: 0 with 1
inline constexpr WhatsNewLine kWhatsNew[] = {
    {"Ten more languages for the launcher and for my menus in the games.",
     "Zehn weitere Sprachen für den Launcher und für meine Menüs in den Spielen."},
    {"Game mode: you see the rules of a run before it starts, and they stay as they are until it ends.",
     "Spielmodus: Du siehst die Regeln eines Durchlaufs vor dem Start, und sie bleiben so, bis er endet."},
    {"Playing online as a guest: your own favorites and last played Skylanders come along.",
     "Online als Gast: Deine eigenen Favoriten und zuletzt gespielten Skylanders kommen mit."},
    {"Test versions: a new switch on the page Updates and help gives you the next round about a day early.",
     "Testversionen: Ein neuer Schalter auf der Seite „Updates und Hilfe“ bringt dir die nächste Runde etwa einen Tag früher."},
};

}  // namespace coreoflight
