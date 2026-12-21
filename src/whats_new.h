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
    {"Import my data can now replace Skylanders that differ from the ones in the file. It asks first and backs yours up.",
     "Beim Importieren deiner Daten lassen sich jetzt Skylander ersetzen, die anders sind als in der Datei. Vorher wird gefragt und gesichert."},
};

}  // namespace coreoflight
