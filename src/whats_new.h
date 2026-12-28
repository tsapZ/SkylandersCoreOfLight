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
    {"Game mode: more rules for a run, and a short code that shares them with a friend.",
     "Spielmodus: mehr Regeln für einen Durchlauf und ein kurzer Code, mit dem du sie teilst."},
    {"Figures are called Collection now, and real toys from your portal count in the leaderboard too.",
     "Die Figuren heißen jetzt Sammlung, und echte Figuren vom Portal zählen auch in der Bestenliste."},
    {"If an antivirus takes the new launcher away during an update, the version you had comes back by itself.",
     "Nimmt ein Virenschutz den neuen Launcher beim Update weg, kommt deine alte Version von selbst zurück."},
    {"SuperChargers: your Boom 5000 parts go along when you copy, export or import a save.",
     "SuperChargers: Deine Boom-5000-Teile kommen mit, wenn du einen Spielstand kopierst, exportierst oder importierst."},
};

}  // namespace coreoflight
