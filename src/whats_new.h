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
    {"Edit figures (off by default): change the level, gold, upgrades, hat and nickname of your figure files, with a backup first.",
     "Figuren bearbeiten (standardmäßig aus): Ändere Level, Gold, Verbesserungen, Hut und Spitznamen deiner Figurendateien. Vorher wird gesichert."},
    {"A 3DS game that can't be set up says what is really missing.",
     "Lässt sich ein 3DS-Spiel nicht einrichten, steht jetzt da, was wirklich fehlt."},
    {"Nuzlocke: new Skylanders come from finished levels or from Soul Gems, you choose.",
     "Nuzlocke: Neue Skylander kommen durch geschaffte Level oder durch Seelensteine, du entscheidest."},
    {"Play together: a friend who joins sees that their own Skylanders come along.",
     "Zusammen spielen: Wer mitspielt, sieht gleich, dass die eigenen Skylander mitkommen."},
};

}  // namespace coreoflight
