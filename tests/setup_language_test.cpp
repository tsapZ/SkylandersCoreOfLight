// setup_language.h: which game language a new game setup gets from the launcher (#239).

#include <cstdio>
#include <cstring>

#include "setup_language.h"

static int g_failures = 0;
#define CHECK_LANG(setting, want)                                                                    \
  do {                                                                                               \
    const char* got = coreoflight::SetupLanguage(setting);                                           \
    if (std::strcmp(got, want) != 0) {                                                               \
      std::fprintf(stderr, "FAIL %s:%d: launcher setting \"%s\": %s, want %s\n", __FILE__, __LINE__, \
                   setting, got, want);                                                              \
      ++g_failures;                                                                                  \
    }                                                                                                \
  } while (0)

int main() {
  // The launcher's default: the game follows the system's language itself (French, Spanish,
  // Italian, English or German, where the disc has it), whatever the launcher shows.
  CHECK_LANG("auto", "auto");
  // A language set in the launcher is the player's choice, also against the system's (English on a
  // French or a German system, German on an English one).
  CHECK_LANG("english", "english");
  CHECK_LANG("german", "german");
  CHECK_LANG("french", "french");
  // Anything else (an empty or unknown value from a hand-edited settings file): as the default.
  CHECK_LANG("", "auto");
  CHECK_LANG("klingon", "auto");
  // One no game has.
  CHECK_LANG("polish", "auto");
  if (g_failures == 0) std::printf("setup_language: ok\n");
  return g_failures == 0 ? 0 : 1;
}
