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
    {"On Linux the launcher updates itself again: \"Update now\" called every new version damaged (#253).",
     "Unter Linux aktualisiert sich der Launcher wieder selbst: \"Jetzt aktualisieren\" hielt jede neue Version f\xC3\xBCr besch\xC3\xA4" "digt (#253)."},
    {"On Linux a game's update on a slow drive, such as an SD card, isn't stopped after five minutes any more (#253).",
     "Unter Linux bricht das Update eines Spiels auf einem langsamen Laufwerk, etwa einer SD-Karte, nicht mehr nach f\xC3\xBCnf Minuten ab (#253)."},
    {"Since 0.7.0-beta.5 a profile's picture can be any figure of the games you've set up (#247).",
     "Seit 0.7.0-beta.5 kann das Bild eines Profils jede Figur der Spiele sein, die du eingerichtet hast (#247)."},
};

}  // namespace coreoflight
