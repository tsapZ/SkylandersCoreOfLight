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
    {"Figures: Reset (and the fresh copies for a new profile) starts a Spyro's Adventure chase figure like Red Drill Sergeant at level 5 with 2100 gold again, as the toy starts (#215).",
     "Figuren: Zur\xC3\xBC" "cksetzen (und die neuen Kopien f\xC3\xBC" "r ein neues Profil) l\xC3\xA4" "sst eine seltene Spyro's-Adventure-Variante wie Red Drill Sergeant wieder auf Stufe 5 mit 2100 Gold beginnen, wie die echte Figur (#215)."},
    {"Figures: a real Spyro's Adventure chase toy whose copy in Skylanders\\Figures\\real is renamed to its chase name (\"Red Drill Sergeant 1A2B3C4D.dump\", same number) shows as that chase figure; the games keep that name too (#219).",
     "Figuren: Eine echte seltene Spyro's-Adventure-Variante, deren Kopie in Skylanders\\Figures\\real auf ihren Namen umbenannt ist (\"Red Drill Sergeant 1A2B3C4D.dump\", gleiche Nummer), erscheint als diese Variante; die Spiele behalten den Namen auch (#219)."},
};

}  // namespace coreoflight
