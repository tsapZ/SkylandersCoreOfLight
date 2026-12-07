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
    {"Figures opens at once, even with a few hundred figure files: they're read in the background when the launcher starts.",
     "Figuren geht sofort auf, auch mit ein paar hundert Figurdateien: Sie werden beim Start im Hintergrund gelesen."},
    {"The 3DS screen shows where it looks for your cartridge dumps and where the games get installed; a portable setup looks in its own folder first (#213).",
     "Der 3DS-Bildschirm zeigt, wo er deine Modul-Dumps sucht und wohin er die Spiele installiert; bei einer portablen Einrichtung sucht er zuerst in ihrem Ordner (#213)."},
};

}  // namespace coreoflight
