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
    {"Starting a game that is already running (from a shortcut, say) now brings it to the front instead of opening a second copy on the same saves.",
     "Ein Spiel, das schon l\xC3\xA4" "uft (etwa \xC3\xBC" "ber eine Verkn\xC3\xBC" "pfung gestartet), kommt jetzt nach vorn, statt eine zweite Kopie auf denselben Spielst\xC3\xA4" "nden zu \xC3\xB6" "ffnen."},
    {"\"Export my data\" also takes the saves of Imaginators' title update.",
     "\"Meine Daten exportieren\" nimmt jetzt auch die Spielst\xC3\xA4" "nde des Imaginators-Titelupdates mit."},
};

}  // namespace coreoflight
