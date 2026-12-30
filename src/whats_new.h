#pragma once

// What's new in this version of the launcher, a few short lines in English and German, shown at
// the bottom right of the launcher settings (LB / Q, #44). Rewritten for each release: only what a
// player notices, newest version only.

namespace coreoflight {

struct WhatsNewLine {
  const char* en;
  const char* de;
};

// texts: 0 with 1
inline constexpr WhatsNewLine kWhatsNew[] = {
    {"Check game files looks inside the files now and names the damaged ones. Before, it only compared their sizes.",
     "„Spieldateien prüfen“ schaut jetzt in die Dateien hinein und nennt die beschädigten. Vorher wurden nur die Größen verglichen."},
    {"Setting up a disc tells you right away when the copy is damaged.",
     "Beim Einrichten einer Disc erfährst du sofort, wenn die Kopie beschädigt ist."},
    {"Linux: join a friend's game. Your friend hosts on Windows, you join with the code.",
     "Linux: Spiel bei einem Freund mit. Dein Freund startet das Spiel unter Windows, du kommst mit dem Code dazu."},
    {"The keys you set for all games can be mouse buttons too: a row takes a left or right click.",
     "Die Tasten für alle Spiele können jetzt auch Maustasten sein: Eine Zeile nimmt einen Links- oder Rechtsklick an."},
};

}  // namespace coreoflight
