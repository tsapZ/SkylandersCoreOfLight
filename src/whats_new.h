#pragma once

// What's new in this version of the launcher, a few short lines in English and German, shown at
// the bottom right of the launcher settings (LB / Q, #44). Rewritten for each release: only what a
// player notices, newest version only.

namespace coreoflight {

struct WhatsNewLine {
  const char* en;
  const char* de;
};

// lang: fields 0, 1 (English, German; tools/lang_check.py reads them)
inline constexpr WhatsNewLine kWhatsNew[] = {
    {"Games you install from here start in your system's language (French, Spanish, Italian and more, where the disc has it) while the launcher's language is on Automatic (#239).",
     "Spiele, die du hier installierst, starten in der Sprache deines Systems (Franz\xC3\xB6" "sisch, Spanisch, Italienisch und mehr, wenn die Disc sie hat), solange die Sprache des Launchers auf Automatisch steht (#239)."},
    {"Installing several games in a row works again: the queue no longer drops a setup that has just finished downloading (#236).",
     "Mehrere Spiele nacheinander installieren klappt wieder: Die Warteschlange verliert kein gerade heruntergeladenes Setup mehr (#236)."},
    {"Profile names that start with an accented or Cyrillic letter show that letter on the start screen's badge.",
     "Profilnamen, die mit einem Akzent- oder kyrillischen Buchstaben beginnen, zeigen ihn im Abzeichen auf dem Startbildschirm."},
};

}  // namespace coreoflight
