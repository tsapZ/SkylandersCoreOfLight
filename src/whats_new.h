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
    {"A game an Xbox 360 installed to a USB drive can be added like a disc: choose the file with the long name.",
     "Ein Spiel, das eine Xbox 360 auf ein USB-Laufwerk installiert hat, l\xC3\xA4sst sich wie eine Disc einlesen: w\xC3\xA4hle die Datei mit dem langen Namen."},
    {"When a disc isn't accepted, you can read why, in its own panel above the games.",
     "Wird eine Disc nicht angenommen, steht der Grund lesbar in einem eigenen Feld \xC3\xBC" "ber den Spielen."},
    {"If a game crashed while saving, the last whole save is put back first. Lost saves with older versions are listed (#255).",
     "Ist ein Spiel beim Speichern abgest\xC3\xBCrzt, wird zuerst der letzte ganze Spielstand zur\xC3\xBC" "ckgeholt. Verlorene mit \xC3\xA4lteren Versionen stehen in der Liste (#255)."},
};

}  // namespace coreoflight
