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
    {"Linux: the Wii U figures import works (it looked for the Windows game and stopped) (#173).",
     "Linux: Der Import der Wii-U-Figuren funktioniert (er suchte das Windows-Spiel und brach ab) (#173)."},
    {"When Windows blocks a game before it starts (Smart App Control), the launcher says so and where to switch it (#181).",
     "Blockiert Windows ein Spiel schon vor dem Start (intelligente App-Steuerung), sagt der Launcher das und wo man es umstellt (#181)."},
};

}  // namespace coreoflight
