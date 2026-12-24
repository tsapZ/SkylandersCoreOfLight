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
    {"Play together connects more often, and says why when two PCs don't find each other. Both players should update.",
     "Zusammen spielen klappt öfter und sagt, woran es liegt, wenn sich zwei PCs nicht finden. Beide sollten aktualisieren."},
    {"Each game's pages use the font from that game. You can choose another one on the page Core of Light.",
     "Die Seiten jedes Spiels haben die Schrift aus dem Spiel. Auf der Seite Core of Light kannst du eine andere wählen."},
    {"Your own Imaginators show their battle class with its symbol, and their real level and hat.",
     "Eigene Imaginators zeigen ihre Kampfklasse mit Symbol, dazu ihr echtes Level und den richtigen Hut."},
    {"Names in Japanese, Chinese, Korean or Thai are readable. Many messages are in clearer English.",
     "Namen auf Japanisch, Chinesisch, Koreanisch oder Thai sind lesbar."},
};

}  // namespace coreoflight
