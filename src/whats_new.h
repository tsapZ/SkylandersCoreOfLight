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
    {"Moving between the games no longer stops the screen for a moment; a game's title music starts once it stays chosen (#203).",
     "Das Wechseln zwischen den Spielen h\xC3\xA4lt den Bildschirm nicht mehr kurz an; die Titelmusik startet, wenn ein Spiel gew\xC3\xA4hlt bleibt (#203)."},
    {"Every Skylander lists the chase figures after their normal figure (#195).",
     "Alle Skylander zeigt die seltenen Varianten nach ihrer normalen Figur (#195)."},
};

}  // namespace coreoflight
