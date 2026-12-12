#pragma once

// The menu language files from lang/, built into the exe: cmake/embed_lang.cmake writes
// lang_files.cpp into the build folder from every lang/*.po (menu_language.h reads them).

#include <cstddef>

namespace coreoflight {

struct LangFileData {
  const char* name;  // "fr.txt"
  const unsigned char* data;
  size_t size;
};

extern const LangFileData kLangFiles[];
extern const size_t kLangFileCount;

}  // namespace coreoflight
