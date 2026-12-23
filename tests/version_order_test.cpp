// version_order.h's tests: the order of versions, and which release each kind of player is offered.

#include <cstdio>
#include <string>
#include <vector>

#include "version_order.h"

using coreoflight::BetterRelease;
using coreoflight::VersionLess;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

// What the launcher picks from a repository's releases, in whatever order GitHub lists them.
static std::string Pick(const std::vector<std::string>& releases, const std::string& installed) {
  std::string best;
  for (const std::string& r : releases) {
    if (BetterRelease(r, best, installed)) best = r;
  }
  return best;
}

int main() {
  CHECK(VersionLess("0.1.0-beta.9", "0.1.0-beta.10"));
  CHECK(VersionLess("0.9.0-beta.2", "0.10.0-beta.1"));
  CHECK(VersionLess("1.0.0-beta.3", "1.0.0"));
  CHECK(!VersionLess("1.0.0", "1.0.0"));

  // Betas only, as now: everybody gets the newest one.
  const std::vector<std::string> betas = {"0.9.0-beta.1", "0.8.0-beta.9", "0.10.0-beta.1"};
  CHECK(Pick(betas, "") == "0.10.0-beta.1");
  CHECK(Pick(betas, "?") == "0.10.0-beta.1");
  CHECK(Pick(betas, "0.8.0-beta.9") == "0.10.0-beta.1");

  // The first stable version and the betas after it.
  const std::vector<std::string> both = {"1.1.0-beta.2", "1.0.0", "1.0.0-beta.4", "1.1.0-beta.1"};
  CHECK(Pick(both, "") == "1.0.0");
  CHECK(Pick(both, "1.0.0") == "1.0.0");
  CHECK(Pick(both, "1.0.0-beta.4") == "1.1.0-beta.2");
  CHECK(Pick({"1.0.0", "1.0.0-beta.4"}, "1.0.0-beta.4") == "1.0.0");
  CHECK(Pick({"1.1.0-beta.2", "1.1.0-beta.1"}, "1.0.0").empty());

  if (g_failures) return 1;
  std::puts("version_order: ok");
  return 0;
}
