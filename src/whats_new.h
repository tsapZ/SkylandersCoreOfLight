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
    {"Messages and questions of the launcher have the new look.",
     "Meldungen und Fragen des Launchers haben den neuen Look."},
};

}  // namespace coreoflight
