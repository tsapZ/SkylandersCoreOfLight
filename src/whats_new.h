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
    {"Wii U figures work with Imaginators' and SuperChargers' title updates too: the update's own list of the game's files gets them as well (ImaginatorsRecomp #19).",
     "Die Wii-U-Figuren gehen jetzt auch mit den Titel-Updates von Imaginators und SuperChargers: Die eigene Dateiliste des Updates bekommt sie ebenfalls (ImaginatorsRecomp #19)."},
    {"\"Check game files\" no longer calls the files the Wii U figures option replaced wrong.",
     "\"Spieldateien pr\xC3\xBC" "fen\" h\xC3\xA4" "lt die Dateien, die die Wii-U-Figuren ersetzt haben, nicht mehr f\xC3\xBC" "r fehlerhaft."},
    {"SuperChargers' language row names the disc's languages in the launcher's language, as Imaginators' does.",
     "Die Sprachzeile von SuperChargers nennt die Sprachen der Disc in der Sprache des Launchers, wie die von Imaginators."},
};

}  // namespace coreoflight
