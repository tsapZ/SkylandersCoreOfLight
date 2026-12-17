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
    {"Profile pictures: each game's tab also has the older Skylanders now, the way that game shows them (#258).",
     "Profilbilder: Im Reiter jedes Spiels stehen jetzt auch die \xC3\xA4lteren Skylanders, so wie dieses Spiel sie zeigt (#258)."},
    {"Since 0.7.0-beta.7 a game an Xbox 360 installed to a USB drive can be added like a disc: choose the file with the long name.",
     "Seit 0.7.0-beta.7 l\xC3\xA4sst sich ein Spiel, das eine Xbox 360 auf ein USB-Laufwerk installiert hat, wie eine Disc einlesen: w\xC3\xA4hle die Datei mit dem langen Namen."},
    {"Since 0.7.0-beta.7, if a game crashed while saving, the last whole save is put back first (#255).",
     "Seit 0.7.0-beta.7 wird zuerst der letzte ganze Spielstand zur\xC3\xBC" "ckgeholt, wenn ein Spiel beim Speichern abgest\xC3\xBCrzt ist (#255)."},
};

}  // namespace coreoflight
