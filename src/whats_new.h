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
    {"Chase figure files (like Chrome Spyro) show as that figure in Figures, with a Chase badge (#195).",
     "Dateien seltener Varianten (wie Chrome Spyro) erscheinen unter Figuren als diese Figur, mit ihrem Abzeichen (#195)."},
    {"On Linux the Wii U figures row says Added after the import too (#173).",
     "Unter Linux zeigt die Wii-U-Figuren-Zeile nach dem Import jetzt auch Drin (#173)."},
};

}  // namespace coreoflight
