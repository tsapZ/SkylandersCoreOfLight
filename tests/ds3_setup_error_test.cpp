// ds3_setup_error.h: the reason a 3DS game's setup gives becomes a message that helps, not always the one about boot9.bin.
#include "ds3_setup_error.h"

#include <cstdio>

using coreoflight::Ds3SetupProblem;
using coreoflight::Ds3SetupReason;

namespace {
int g_failed = 0;
void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_failed;
}
bool Has(const std::string& text, const char* word) { return text.find(word) != std::string::npos; }
}  // namespace

int main() {
  const char* const newer = "reading\r\nsetup: NCCH crypto method 1 needs KeyX 0x25: pass --keys aes_keys.txt (slot0x25KeyX)\r\n";
  Check(Ds3SetupReason(newer) == "NCCH crypto method 1 needs KeyX 0x25: pass --keys aes_keys.txt (slot0x25KeyX)", "the reason's line");
  Check(Ds3SetupReason("nothing here").empty(), "no reason given");
  const std::string key = Ds3SetupProblem(newer, true, false);
  Check(Has(key, "aes_keys.txt") && Has(key, "GodMode9") && !Has(key, "put your console's boot9.bin"), "a newer key: not boot9.bin again");
  const std::string first = Ds3SetupProblem("setup: NCCH needs KeyX 0x2C: pass --boot9 boot9.bin\n", true, false);
  Check(Has(first, "put your console's boot9.bin next to it"), "no boot9.bin there: asked for");
  Check(Has(Ds3SetupProblem("setup: NCCH 000400000016AE00 uses seed crypto: pass --seeddb seeddb.bin (or --seed) with its seed", true, false),
            "seeddb.bin"), "a seed");
  Check(Has(Ds3SetupProblem("setup: C:\\x\\boot9.bin: not a boot9.bin (expected 64 KiB, or its 32 KiB protected half)", true, false),
            "isn't complete"), "a boot9.bin of the wrong size");
  Check(Ds3SetupProblem("setup: cannot open D:\\game.3ds", false, false) == "The setup didn't work: cannot open D:\\game.3ds",
        "anything else: the setup's own words");
  Check(Ds3SetupProblem("", false, false) == "The setup didn't work.", "no words, not encrypted");
  Check(Has(Ds3SetupProblem("", true, false), "boot9.bin"), "no words, encrypted: as before");
  Check(Has(Ds3SetupProblem(newer, true, true), "GodMode9 entschl\xC3\xBCsseln"), "German");
  return g_failed != 0;
}
