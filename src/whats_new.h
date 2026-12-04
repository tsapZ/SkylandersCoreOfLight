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
    {"Wii U figures from a .wua whose game folder has no title id now work, like the US SuperChargers one (#187).",
     "Wii-U-Figuren aus einer .wua, deren Spielordner keine Titel-ID hat, gehen jetzt, wie bei der US-SuperChargers (#187)."},
    {"A .wua is unpacked on the drive with room (next to it if needed), not always on the system drive (#191).",
     "Eine .wua wird auf dem Laufwerk mit Platz entpackt (notfalls daneben), nicht immer auf dem Systemlaufwerk (#191)."},
    {"Picking a Wii U disc image (.wux or .wud) says to make a .wua of it in Cemu first.",
     "Ein gew\xC3\xA4hltes Wii-U-Disc-Abbild (.wux oder .wud) sagt jetzt, dass man in Cemu zuerst eine .wua daraus macht."},
};

}  // namespace coreoflight
