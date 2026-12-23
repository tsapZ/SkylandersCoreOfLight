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
    {"New game mode: Nuzlocke. A Skylander that falls is out of the run for good. Update the games for it.",
     "Neuer Spielmodus: Nuzlocke. Ein Skylander, der fällt, ist für den Durchlauf raus. Dafür die Spiele aktualisieren."},
    {"Settings with symbols, headings and an example beside each one, under names other games use too.",
     "Einstellungen mit Symbolen, Überschriften und einem Beispiel daneben, mit Namen, die man aus anderen Spielen kennt."},
    {"Launcher settings: resolution, frame rate and VSync for all games on one page.",
     "Launcher-Einstellungen: Auflösung, Bildrate und VSync für alle Spiele auf einer Seite."},
    {"Figures: mark a whole group \"I own it\" in one go. Messages have the new look.",
     "Figuren: eine ganze Gruppe auf einmal als „Hab ich“ markieren. Meldungen im neuen Look."},
};

}  // namespace coreoflight
