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
    {"Play together: your friend sees the whole picture, also when your Windows display is scaled to 125 % or 150 %.",
     "Zusammen spielen: Dein Mitspieler sieht das ganze Bild, auch wenn dein Windows auf 125 % oder 150 % skaliert ist."},
    {"Play together: your friend's Skylanders show their own level and gold. Both of you need this version, and the host the newest game.",
     "Zusammen spielen: Die Skylander deines Mitspielers zeigen ihr eigenes Level und Gold. Ihr braucht beide diese Version, der Host auch das neueste Spiel."},
};

}  // namespace coreoflight
