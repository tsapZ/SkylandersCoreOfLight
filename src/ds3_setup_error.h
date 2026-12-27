// What to tell the player when a 3DS game's own setup (<exe> --setup, 3dsrecomp runtime/setup.cpp) failed. It says why on
// its error output ("setup: NCCH crypto method 1 needs KeyX 0x25: pass --keys aes_keys.txt (slot0x25KeyX)"). Until
// 2026-12-26 the launcher asked for boot9.bin whatever the reason was, also with the file lying there (a player with
// SuperChargers Racing: newer games are encrypted with a second key that no boot9.bin holds).
#pragma once

#include <string>
#include <string_view>

#include "launcher_texts.h"

namespace coreoflight {

// The setup's last "setup: ..." line without that word; empty if there is none.
inline std::string Ds3SetupReason(std::string_view output) {
  std::string reason;
  for (size_t at = 0; at < output.size();) {
    size_t end = output.find('\n', at);
    if (end == std::string_view::npos) end = output.size();
    std::string_view line = output.substr(at, end - at);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
    constexpr std::string_view kMark = "setup: ";
    if (line.substr(0, kMark.size()) == kMark) reason = line.substr(kMark.size());
    at = end + 1;
  }
  return reason;
}

inline std::string Ds3SetupProblem(std::string_view output, bool encrypted, bool german) {
  const std::string reason = Ds3SetupReason(output);
  const auto has = [&reason](const char* word) { return reason.find(word) != std::string::npos; };
  const std::string failed = german ? "Die Einrichtung hat nicht geklappt" : T("The setup didn't work");
  // The way that needs no key file at all.
  const std::string decrypt = german ? " Am einfachsten: den Dump auf der Konsole mit GodMode9 entschl\xC3\xBCsseln und die neue Datei nehmen."
                                     : T(" The easiest way: decrypt the dump on your console with GodMode9 and use that file.");
  if (has("not a boot9.bin")) {
    return failed + (german ? ": Die boot9.bin daneben ist nicht vollst\xC3\xA4ndig (sie hat 64 KB)."
                            : T(": the boot9.bin next to it isn't complete (it has 64 KB)."));
  }
  if (has("seed crypto") || has("the seed given for")) {
    return failed + (german ? ": Dieser Dump braucht zus\xC3\xA4tzlich die seeddb.bin deiner Konsole daneben."
                            : T(": this dump also needs your console's seeddb.bin next to it.")) + decrypt;
  }
  if (has("needs KeyX") && has("aes_keys.txt")) {
    return failed + (german ? ": Dieser Dump braucht einen neueren Schl\xC3\xBCssel, der nicht in boot9.bin steht (aes_keys.txt)."
                            : T(": this dump needs a newer key that isn't in boot9.bin (aes_keys.txt).")) + decrypt;
  }
  if (has("needs KeyX") || (encrypted && reason.empty())) {
    return failed + (german ? ": Der Dump ist verschl\xC3\xBCsselt, lege boot9.bin deiner Konsole daneben."
                            : T(": the dump is encrypted, put your console's boot9.bin next to it."));
  }
  return reason.empty() ? failed + "." : failed + ": " + reason;
}

}  // namespace coreoflight
