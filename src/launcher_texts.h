#pragma once

// The launcher's texts in more languages than the two in the code (skylanders-portal portal/texts.h: English is the key
// into lang/<language>.txt, a text without an entry stays English). The code keeps its pairs: german ? "Zurück" : T("Back").
// What must stay English (the log, report files, words other programs read) doesn't go through T().
// tests: lang/check.py looks for texts without an entry.

#include <cstdint>
#include <cstdio>
#include <string>

#include "portal/texts.h"

namespace coreoflight {

namespace texts = skylanders::texts;
using texts::T;

// The language of every text from now on ("english", "german", a name of texts::Languages()). The launcher's own
// lang/<language>.txt, built in as bytes (CMakeLists.txt), goes over the library's, and one beside the program over both.
void SetMenuLanguage(const std::string& language);

// "500 gold": a text of its own, as the word behind a number isn't the label "Gold" in every language (Polish: "Złoto", but
// "500 złota").
inline std::string GoldAmount(uint64_t gold, bool german) {
  char text[96];
  std::snprintf(text, sizeof(text), german ? "%u Gold" : T("%u Gold"), unsigned(gold));
  return text;
}

}  // namespace coreoflight
