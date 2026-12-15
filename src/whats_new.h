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
    {"A profile's picture can be any figure now: all the pictures of the games you've set up, your own figures first, then each game's (#247).",
     "Das Bild eines Profils kann jetzt jede Figur sein: alle Bilder der Spiele, die du eingerichtet hast, zuerst deine eigenen Figuren, dann die jedes Spiels (#247)."},
    {"Profiles count your real toys too, every one you have had on the portal in a game (#247).",
     "Profile z\xC3\xA4hlen jetzt auch deine echten Figuren mit, jede, die in einem Spiel auf dem Portal stand (#247)."},
    {"\"Export my data\" also takes the saves of Trap Team's and SuperChargers' title updates.",
     "\"Meine Daten exportieren\" nimmt jetzt auch die Spielst\xC3\xA4nde der Titel-Updates von Trap Team und SuperChargers mit."},
    {"With a game's title update, Saves, the automatic backups and the achievements show what you play with the update.",
     "Mit dem Titel-Update eines Spiels zeigen Spielst\xC3\xA4nde, automatische Sicherungen und Erfolge das, was du mit dem Update spielst."},
};

}  // namespace coreoflight
