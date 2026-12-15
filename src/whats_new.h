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
    {"Profiles count your real toys too, every one you have had on the portal in a game, and you can pick them as the profile's picture (#247). LB / RB goes through the pictures ten at a time.",
     "Profile z\xC3\xA4hlen jetzt auch deine echten Figuren mit, jede, die in einem Spiel auf dem Portal stand, und du kannst sie als Bild des Profils nehmen (#247). LB / RB bl\xC3\xA4ttert in Zehnerschritten durch die Bilder."},
    {"\"Export my data\" also takes the saves of Trap Team's and SuperChargers' title updates.",
     "\"Meine Daten exportieren\" nimmt jetzt auch die Spielst\xC3\xA4nde der Titel-Updates von Trap Team und SuperChargers mit."},
};

}  // namespace coreoflight
