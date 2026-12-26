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
    {"Challenge is a new game mode: decide how many Skylanders you may use per level. Every rule says what it does.",
     "Herausforderung ist ein neuer Spielmodus: Du bestimmst, wie viele Skylander pro Level du einsetzt. Jede Regel sagt, was sie macht."},
    {"The packed Xbox 360 update of SuperChargers and Imaginators goes in from their page Language and figures (USA disc).",
     "Das gepackte Xbox-360-Update von SuperChargers und Imaginators kommt über deren Seite Sprache und Figuren hinein (USA-Disc)."},
    {"A shared save can bring its toy collection for Swap Force, SuperChargers and Imaginators.",
     "Ein geteilter Spielstand kann in Swap Force, SuperChargers und Imaginators seine Figurensammlung mitbringen."},
    {"Many settings have clearer names, the same as in the games, and the texts are easier to read.",
     "Viele Einstellungen heißen klarer, genau wie in den Spielen, und die Texte sind leichter zu lesen."},
};

}  // namespace coreoflight
