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
    {"The start screen has round places, the 3DS games stand on stone cards of their own, and names and titles look like the logo.",
     "Der Startbildschirm hat runde Plätze, die 3DS-Spiele stehen auf eigenen Steinkarten, und Namen und Titel sehen aus wie das Logo."},
    {"One card per Skylander, whichever version you have, and your own Imaginators show their own picture.",
     "Eine Karte pro Skylander, egal welche Version du hast, und eigene Imaginators zeigen ihr eigenes Bild."},
    {"Play together: a full minute to paste the reply code. Stable versions are only offered stable updates.",
     "Zusammen spielen: eine ganze Minute für den Antwort-Code. Stabile Versionen bekommen nur stabile Updates angeboten."},
};

}  // namespace coreoflight
