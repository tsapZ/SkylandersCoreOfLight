// setup_language.h: which game language a new game setup gets from the launcher (#239).

#include <cstdio>
#include <cstring>

#include "setup_language.h"

static int g_failures = 0;
#define CHECK_LANG(launcher_german, system_german, want)                                        \
  do {                                                                                          \
    const char* got = coreoflight::SetupLanguage(launcher_german, system_german);               \
    if (std::strcmp(got, want) != 0) {                                                          \
      std::fprintf(stderr, "FAIL %s:%d: launcher %s, system %s: %s, want %s\n", __FILE__,       \
                   __LINE__, launcher_german ? "German" : "English",                            \
                   system_german ? "German" : "not German", got, want);                         \
      ++g_failures;                                                                             \
    }                                                                                           \
  } while (0)

int main() {
  // The launcher in the system's language: the games follow the system (French, Spanish, Italian,
  // English or German, where the disc has it).
  CHECK_LANG(false, false, "auto");
  CHECK_LANG(true, true, "auto");
  // A launcher language picked against the system's: the games take that choice.
  CHECK_LANG(true, false, "german");
  CHECK_LANG(false, true, "english");
  if (g_failures == 0) std::printf("setup_language: ok\n");
  return g_failures == 0 ? 0 : 1;
}
