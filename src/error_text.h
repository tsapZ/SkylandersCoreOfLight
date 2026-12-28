#pragma once

// What went wrong, twice: the exact English words for the log (paths, codes, the file it stopped at), and what a player
// reads, in both languages: what happened, then what to do. Header only, no window.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <system_error>
#include <utility>

#include "launcher_texts.h"

namespace coreoflight {

struct ErrorText {
  std::string log;     // for coreoflight.log, no full stop
  std::string en, de;  // for the player, whole sentences
  const std::string& In(bool german) const { return german ? de : en; }
};

// "12.3 GB", "12,3 GB".
inline std::string Gigabytes(uint64_t bytes, bool german) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.1f GB", double(bytes) / double(1ull << 30));
  std::string out = text;
  if (german) std::replace(out.begin(), out.end(), '.', ',');
  return out;
}

// Why the system couldn't read or write a file or folder, and what helps. The system's own text (error.message()) goes
// into the log only: it comes in the system's language, whatever the launcher speaks, and on Windows not in UTF-8.
inline std::string ReasonText(const std::error_code& error, bool german) {
  bool full = error == std::errc::no_space_on_device;
  bool locked = error == std::errc::permission_denied || error == std::errc::operation_not_permitted ||
                error == std::errc::device_or_resource_busy || error == std::errc::text_file_busy;
  bool read_only = error == std::errc::read_only_file_system;
#ifdef _WIN32
  if (error.category() == std::system_category()) {
    const int code = error.value();
    full = full || code == 39 || code == 112;                  // ERROR_HANDLE_DISK_FULL, ERROR_DISK_FULL
    locked = locked || code == 5 || code == 32 || code == 33;  // access denied, sharing and lock violation
    read_only = read_only || code == 19;                       // ERROR_WRITE_PROTECT
  }
#endif
  if (full) {
    return german ? "Das Laufwerk ist voll. Schaff Platz und versuch es noch einmal."
                  : T("The drive is full. Free some space and try again.");
  }
  if (read_only) {
    return german ? "Das Laufwerk ist schreibgesch\xC3\xBCtzt. Heb den Schutz auf oder nimm ein anderes."
                  : T("The drive is write-protected. Turn the protection off or use another one.");
  }
  if (locked) {
    return german ? "Der Zugriff ist gesperrt. Schlie\xC3\x9F das Spiel und versuch es noch einmal."
                  : T("Access is blocked. Close the game and try again.");
  }
  if (error == std::errc::no_such_file_or_directory || error == std::errc::no_such_device) {
    return german ? "Es ist nicht mehr da. Ist das Laufwerk noch angeschlossen?"
                  : T("It isn't there any more. Is the drive still connected?");
  }
  if (error == std::errc::io_error) {
    return german ? "Das Laufwerk antwortet nicht richtig. Ist es fest angeschlossen?"
                  : T("The drive doesn't answer properly. Is it connected well?");
  }
  const std::string code = error ? (german ? " (Fehler " : T(" (error ")) + std::to_string(error.value()) + ")" : std::string();
  return (german ? "Versuch es noch einmal" : T("Try again")) + code + ".";
}

// A file or folder that couldn't be read or written: `log` for the log, its name and why for the player.
inline ErrorText FileError(std::string log, const std::string& name, const std::error_code& error) {
  return {std::move(log), name + T(" can't be read or written. ") + ReasonText(error, false),
          name + " l\xC3\xA4sst sich nicht lesen oder schreiben. " + ReasonText(error, true)};
}

// A file that couldn't be written to its end; the stream doesn't say why, and a full drive is the usual reason.
inline ErrorText UnfinishedFileError(std::string log, const std::string& name) {
  return {std::move(log), name + T(" couldn't be written to its end. Is the drive full? Free some space and try again."),
          name + " lie\xC3\x9F sich nicht fertig schreiben. Ist das Laufwerk voll? Schaff Platz und versuch es noch einmal."};
}

}  // namespace coreoflight
