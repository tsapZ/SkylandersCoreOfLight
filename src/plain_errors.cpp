#include "launcher_texts.h"
#include "plain_errors.h"

#include <initializer_list>
#include <optional>
#include <string_view>

#include "portal/mod_words.h"

namespace coreoflight {
namespace {

bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// What stands between `before` at the start and `after` at the end, or nullopt.
std::optional<std::string> Between(std::string_view text, std::string_view before, std::string_view after) {
  if (text.size() < before.size() + after.size() || !text.starts_with(before) || !text.ends_with(after)) return std::nullopt;
  return std::string(text.substr(before.size(), text.size() - before.size() - after.size()));
}

// The file's name of a path, whichever slash it has.
std::string NameOf(const std::string& path) {
  const size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

std::string ModProblemText(const std::string& problem, bool german) {
  return skylanders::portal::ModProblemText(problem, german);
}

std::string ModHelpText(const std::string& help, bool german) {
  const std::string_view lead = german ? "\nGeht nicht: " : T("\nCan't be used: ");
  const size_t at = help.rfind(lead);
  if (at == std::string::npos || !help.ends_with('.')) return help;
  const size_t from = at + lead.size();
  return help.substr(0, from) + ModProblemText(help.substr(from, help.size() - from - 1), german);
}

std::string DataMoveText(const std::string& error, bool german) {
  if (error == "a move is running") {
    return german ? "Es wird gerade schon etwas verschoben. Warte, bis das fertig ist."
                  : T("Something is being moved already. Wait until that is done.");
  }
  auto taken = Between(error, "", " is there already and not empty");
  if (!taken) taken = Between(error, "the target is already there: ", "");
  if (taken) {
    return german ? "In " + *taken + " liegt schon etwas. Nimm einen anderen Ordner."
                  : texts::Fill(T("There is something in %s already. Choose another folder."), {*taken});
  }
  if (error.find(" is inside ") != std::string::npos) {
    return german ? "Der neue Ordner kann nicht im alten liegen. Nimm einen anderen."
                  : T("The new folder can't be inside the old one. Choose another one.");
  }
  const std::string safe = german ? " Deine Daten sind noch am alten Ort." : T(" Your data is still in the old place.");
  // "cannot copy C:\...\a.bin: <the system's words>": the file's name, not its whole path.
  for (const std::string_view start : {"cannot copy ", "cannot place ", "cannot read "}) {
    if (!error.starts_with(start)) continue;
    std::string path = error.substr(start.size());
    if (const size_t end = path.find(": "); end != std::string::npos) path.resize(end);
    return (german ? NameOf(path) + " lie\xC3\x9F sich nicht kopieren. Schlie\xC3\x9F alle Spiele, sieh nach, ob das Laufwerk voll "
                                    "ist, und versuch es noch einmal."
                   : NameOf(path) + T(" couldn't be copied. Close all games, check that the drive isn't full, and try again.")) +
           safe;
  }
  if (const auto path = Between(error, "the copy of ", " has the wrong size")) {
    return (german ? NameOf(*path) + " kam nicht ganz an. Ist das Laufwerk voll? Schaff Platz und versuch es noch einmal."
                   : NameOf(*path) + T(" didn't arrive whole. Is the drive full? Free some space and try again.")) +
           safe;
  }
  if (error.starts_with("cannot create ") || error.starts_with("cannot rename ")) {
    return (german ? "In den neuen Ordner l\xC3\xA4sst sich nicht schreiben. Nimm einen anderen."
                   : T("The new folder can't be written to. Choose another one.")) +
           safe;
  }
  return error;
}

std::string GameInstallText(const std::string& why, bool german) {
  if (why.starts_with("flock ")) {
    return german ? "Es fehlt das Programm flock. Installiere das Paket util-linux und versuch es noch einmal."
                  : T("The program flock is missing. Install the package util-linux and try again.");
  }
  if (Has(why, "is already running")) {
    return german ? "Dieses Spiel wird gerade schon installiert. Warte, bis das fertig ist."
                  : T("This game is being installed already. Wait until that is done.");
  }
  if (Has(why, "close the game before installing")) {
    return german ? "Das Spiel l\xC3\xA4uft noch. Beende es und versuch es noch einmal."
                  : T("The game is still running. Close it and try again.");
  }
  if (Has(why, "exists but is not a folder")) {
    return german ? "Wo der Ordner des Spiels hin soll, liegt eine Datei mit demselben Namen. Benenne sie um."
                  : T("There is a file with the same name where the game's folder has to go. Rename it.");
  }
  if (why.ends_with("could not be resolved")) {
    return german ? "Der Ordner des Spiels ist nicht erreichbar. Ist das Laufwerk angeschlossen?"
                  : T("The game's folder can't be reached. Is the drive connected?");
  }
  if (Has(why, "could not be rolled back")) {
    return german ? "Ein abgebrochenes Update lie\xC3\x9F sich nicht zur\xC3\xBC" "cknehmen. Schlie\xC3\x9F das Spiel "
                    "und versuch es noch einmal."
                  : T("An interrupted update couldn't be undone. Close the game and try again.");
  }
  if (why == "the package could not be read" || why.starts_with("the package could not be unpacked")) {
    return german ? "Das Paket lie\xC3\x9F sich nicht entpacken. Ist das Laufwerk voll? Schaff Platz und versuch es "
                    "noch einmal."
                  : T("The package couldn't be unpacked. Is the drive full? Free some space and try again.");
  }
  if (why == "the package could not be copied into the install" || Has(why, "could not") || Has(why, "stopped while")) {
    return german ? "Die Dateien des Spiels lie\xC3\x9F" "en sich nicht schreiben. Ist das Laufwerk voll oder "
                    "schreibgesch\xC3\xBCtzt?"
                  : T("The game's files couldn't be written. Is the drive full or write-protected?");
  }
  if (why.starts_with("the package") || Has(why, "is not a usable regular file")) {
    return german ? "Mit dem Paket des Spiels stimmt etwas nicht. Bitte melde das Problem."
                  : T("Something is wrong with the game's package. Please report the problem.");
  }
  return why;
}

std::string WiiuToolText(const std::string& line, bool german) {
  if (Has(line, "Bowser.pak not found") || Has(line, "Wii U files missing")) {
    return german ? "In deinem Wii-U-Spiel fehlen Dateien. Nimm das ganze Spiel, am einfachsten die .wua so, wie sie ist."
                  : T("Your Wii U game is missing files. Use the complete game; the .wua as it is works best.");
  }
  if (Has(line, "give the Core of Light ")) {
    return german ? "Im Ordner des Spiels fehlt sein Programm. Installiere das Spiel noch einmal."
                  : T("The game's program is missing from its folder. Install the game again.");
  }
  if (Has(line, " not found in ")) {
    return german ? "Im Ordner des Spiels fehlen Dateien. Richte seine Xbox-360-Disc noch einmal ein."
                  : T("The game's folder is missing files. Set up its Xbox 360 disc again.");
  }
  if (Has(line, "Xbox 360 game languages not recognized") || Has(line, "unknown languages")) {
    return german ? "Der Konverter kennt die Sprachen deiner Xbox-360-Disc nicht. Bitte melde das Problem."
                  : T("The converter doesn't know the languages of your Xbox 360 disc. Please report the problem.");
  }
  if (Has(line, "MemoryError")) {
    return german ? "Der Arbeitsspeicher reicht nicht. Schlie\xC3\x9F andere Programme und versuch es noch einmal."
                  : T("There isn't enough memory. Close other programs and try again.");
  }
  if (Has(line, "No space left on device") || Has(line, "[Errno 28]")) {
    return german ? "Das Laufwerk ist voll. Schaff Platz und versuch es noch einmal."
                  : T("The drive is full. Free some space and try again.");
  }
  if (Has(line, "PermissionError")) {
    return german ? "Eine Datei des Spiels ist in Benutzung oder gesperrt. Schlie\xC3\x9F das Spiel und versuch es noch einmal."
                  : T("A file of the game is in use or locked. Close the game and try again.");
  }
  return line;
}

}  // namespace coreoflight
