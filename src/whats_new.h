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
    {"Settings: a click or tap on the \"<\" of a setting steps back (#172).",
     "Einstellungen: Ein Klick oder Tippen auf das \xE2\x80\x9E<\xE2\x80\x9C einer Einstellung geht einen Schritt "
     "zur\xC3\xBC" "ck (#172)."},
    {"Closing Core of Light also ends the hidden helpers that collect a game's pictures and title music.",
     "Beim Schlie\xC3\x9F" "en beendet Core of Light auch die versteckten Helfer, die Bilder und Titelmusik eines "
     "Spiels sammeln."},
};

}  // namespace coreoflight
