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
    {"Kaos has an element of his own in the figure library, with its own colour and place on the element leaderboard.",
     "Kaos hat in der Figurenbibliothek ein eigenes Element, mit eigener Farbe und eigenem Platz in der Element-Rangliste."},
    {"Linux: a game update is checked first and keeps your disc files and saves where they are; a cut-off update leaves the old game working (#151).",
     "Linux: ein Spiel-Update wird erst gepr\xC3\xBC" "ft und l\xC3\xA4sst Disc-Dateien und Spielst\xC3\xA4nde, wo sie sind; ein abgebrochenes Update l\xC3\xA4sst das alte Spiel laufen (#151)."},
    {"The Wii U figures folder screen says it wants the Wii U copy of the game, not the Xbox 360 one (#173).",
     "Der Ordner f\xC3\xBCr die Wii-U-Figuren sagt jetzt, dass er die Wii-U-Version des Spiels will, nicht die von der Xbox 360 (#173)."},
};

}  // namespace coreoflight
