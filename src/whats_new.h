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
    {"Play together: the friend who joins can play with the keyboard too.",
     "Zusammen spielen: Wer mitspielt, kann jetzt auch die Tastatur nehmen."},
    {"Play together: your own Skylanders show up when you join, also with more than 256 figure files.",
     "Zusammen spielen: Als Gast siehst du deine eigenen Skylander, auch mit mehr als 256 Figurendateien."},
    {"Play together: over Wi-Fi the picture keeps its quality better.",
     "Zusammen spielen: Über WLAN hält das Bild seine Qualität besser."},
    {"Play together: one problem report now holds both players' numbers.",
     "Zusammen spielen: Ein Problembericht enthält jetzt die Werte beider Spieler."},
    {"Figure library: a small Soul Gem marks the Skylanders whose Soul Gem you have found.",
     "Figuren-Bibliothek: Ein kleiner Seelenstein markiert Skylander, deren Seelenstein du gefunden hast."},
    {"Import my data can now replace Skylanders that differ from the ones in the file. It asks first and backs yours up.",
     "Beim Importieren deiner Daten lassen sich jetzt Skylander ersetzen, die anders sind als in der Datei. Vorher wird gefragt und gesichert."},
};

}  // namespace coreoflight
