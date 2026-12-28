// updates.h's AssetFitsThisPlatform: a cached release asset from another platform or architecture
// must never be installed or offered (Core of Light #134). No file or network access.

#include <cstdio>
#include <string>

#include "updates.h"

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

int main() {
#ifdef _WIN32
  CHECK(coreoflight::AssetFitsThisPlatform("SSARecompSetup-0.1.0-beta.7.exe"));
  CHECK(coreoflight::AssetFitsThisPlatform("CoreOfLightPortable-0.5.0.zip"));
  CHECK(!coreoflight::AssetFitsThisPlatform("SSARecomp-linux-amd64.tar.gz"));
  CHECK(!coreoflight::AssetFitsThisPlatform("CoreOfLight-linux-arm64.tar.gz"));
#else
  CHECK(coreoflight::AssetFitsThisPlatform("SSARecomp-linux-" COREOFLIGHT_LINUX_ARCH ".tar.gz"));
  CHECK(!coreoflight::AssetFitsThisPlatform("SSARecompSetup-0.1.0-beta.7.exe"));
  CHECK(!coreoflight::AssetFitsThisPlatform("CoreOfLightPortable-0.5.0.zip"));
  // The other Linux architecture.
  CHECK(!coreoflight::AssetFitsThisPlatform(std::string("SSARecomp-linux-") +
                                            (std::string(COREOFLIGHT_LINUX_ARCH) == "amd64" ? "arm64" : "amd64") +
                                            ".tar.gz"));
#endif
  CHECK(!coreoflight::AssetFitsThisPlatform(""));
  CHECK(!coreoflight::AssetFitsThisPlatform("notes.txt"));

  // The testers' files: only with the switch, and here under their normal name.
  using coreoflight::AssetIsWanted;
  const std::string normal = "GiantsRecompSetup-0.12.0-beta.3.exe", test = "GiantsRecompSetup-test-0.12.0-beta.3.exe";
  const std::string tar = "-linux-amd64.tar.gz";
  for (const bool tests : {false, true}) {
    CHECK(AssetIsWanted(normal, "GiantsRecompSetup", "0.12.0-beta.3", ".exe", tests));
    CHECK(AssetIsWanted(test, "GiantsRecompSetup", "0.12.0-beta.3", ".exe", tests) == tests);
    CHECK(!AssetIsWanted(test, "GiantsRecompSetup", "0.12.0-beta.4", ".exe", tests));
    CHECK(AssetIsWanted("GiantsRecomp" + tar, "GiantsRecomp", "0.12.0", tar, tests));
    CHECK(AssetIsWanted("GiantsRecomp-test-0.12.0" + tar, "GiantsRecomp", "0.12.0", tar, tests) == tests);
  }
  CHECK(coreoflight::IsTestAsset(test) && !coreoflight::IsTestAsset(normal));
  CHECK(coreoflight::WithoutTest(test) == normal && coreoflight::WithoutTest(normal) == normal);

  if (g_failures == 0) std::printf("asset_platform: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
