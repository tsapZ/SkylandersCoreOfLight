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
    {"The launcher's own settings are split into three tabs; the language and figure rows of Imaginators and SuperChargers moved to that game's settings (Y on its card).",
     "Die eigenen Einstellungen des Launchers sind auf drei Reiter verteilt; die Zeilen zu Sprache und Figuren von Imaginators und SuperChargers stehen jetzt in den Einstellungen des Spiels (Y auf seiner Karte)."},
    {"A game's settings leave out its cheats while Show cheats is off, as the game's own menu does.",
     "Die Einstellungen eines Spiels lassen seine Cheats weg, solange Cheats anzeigen aus ist, wie das Men\xC3\xBC im Spiel."},
    {"Clicking another save on the Saves screen no longer closes the launcher (#262).",
     "Ein Klick auf einen anderen Spielstand unter Spielst\xC3\xA4nde schlie\xC3\x9Ft den Launcher nicht mehr (#262)."},
    {"New figure pictures from a game's update show without closing the launcher (#247).",
     "Neue Figurenbilder nach dem Update eines Spiels erscheinen, ohne dass du den Launcher schlie\xC3\x9F" "en musst (#247)."},
};

}  // namespace coreoflight
