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
    {"The Wii U figures (Donkey Kong, Bowser and their vehicles) now come into SuperChargers and Imaginators on Linux "
     "and the Steam Deck too (#173).",
     "Die Wii-U-Figuren (Donkey Kong, Bowser und ihre Fahrzeuge) kommen jetzt auch unter Linux und auf dem Steam Deck "
     "in SuperChargers und Imaginators (#173)."},
};

}  // namespace coreoflight
