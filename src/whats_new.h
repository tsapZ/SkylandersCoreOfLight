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
    {"Play together: PlayStation, Switch and most other controllers now work for the friend who joins, without DS4Windows.",
     "Zusammen spielen: PlayStation-, Switch- und die meisten anderen Controller gehen jetzt auch bei dem Freund, der dazukommt, ohne DS4Windows."},
    {"It now says when no controller is found, or when a recording program keeps the graphics card's video encoder busy.",
     "Es sagt jetzt, wenn kein Controller gefunden wird oder ein Aufnahmeprogramm den Video-Encoder der Grafikkarte belegt."},
    {"The friend's window should no longer crash at the end of a session.",
     "Das Fenster des Freundes sollte am Ende einer Runde nicht mehr abst\xC3\xBCrzen."},
};

}  // namespace coreoflight
