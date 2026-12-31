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
    {"Import a language for Imaginators and the game speaks it right away, on every disc.",
     "Importierst du eine Sprache für Imaginators, spricht das Spiel sie sofort, mit jeder Disc."},
};

}  // namespace coreoflight
