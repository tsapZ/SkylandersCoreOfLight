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
    {"A new look, the same as the new portal menu in the games: the figures stand in a column per element, the chosen one in a stone portal.",
     "Neuer Look, wie das neue Portal-Menü in den Spielen: Die Figuren stehen nach Element in Spalten, die gewählte in einem Steinportal."},
    {"Traps are sorted by element, vehicles and creation crystals have their own row.",
     "Fallen sind nach Element sortiert, Fahrzeuge und Kreationskristalle haben ihre eigene Reihe."},
    {"Games installed by an Xbox 360 are read, and online co-op starts when the graphics card can't encode the video.",
     "Von einer Xbox 360 installierte Spiele werden gelesen, und Online-Koop startet auch, wenn die Grafikkarte das Video nicht kodieren kann."},
};

}  // namespace coreoflight
