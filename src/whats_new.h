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
    {"Soul Gems: Y on the achievements screen (RB / E) shows each game's Soul Gem Skylanders, the ones a save has found in gold; X goes to the next save. Start each game once with its newest update so it fills them in (#214).",
     "Seelensteine: Y auf dem Erfolge-Bildschirm (RB / E) zeigt die Seelenstein-Skylander jedes Spiels, die von einem Spielstand gefundenen in Gold; X geht zum n\xC3\xA4" "chsten Spielstand. Starte jedes Spiel einmal mit seinem neuesten Update, damit es sie eintr\xC3\xA4" "gt (#214)."},
    {"A figure's upgrade tree shows its upgrades as the games read them, Creation Crystals their class and XP, and chase vehicles count as vehicles. Thanks Cheeenxiii.",
     "Der Upgrade-Baum einer Figur zeigt ihre Upgrades so, wie die Spiele sie lesen, Kreationskristalle ihre Klasse und EP, und seltene Fahrzeug-Varianten z\xC3\xA4" "hlen als Fahrzeuge. Danke Cheeenxiii."},
};

}  // namespace coreoflight
