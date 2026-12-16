#include "wiiu_manifest.h"

#include <optional>
#include <utility>

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

// The string value of "key" in one object (`"key": "value"`, \\ and \" escaped); nullopt when the key isn't there or
// isn't a string.
std::optional<std::string> Field(std::string_view object, std::string_view key) {
  const std::string needle = "\"" + std::string(key) + "\":";
  size_t at = object.find(needle);
  if (at == std::string_view::npos) return std::nullopt;
  at = object.find_first_not_of(" \t\r\n", at + needle.size());
  if (at == std::string_view::npos || object[at] != '"') return std::nullopt;
  std::string value;
  for (size_t i = at + 1; i < object.size(); ++i) {
    char c = object[i];
    if (c == '"') return value;
    if (c == '\\' && i + 1 < object.size()) c = object[++i];
    value += c;
  }
  return std::nullopt;
}

void AddFile(std::string_view object, const fs::path& backup, std::vector<WiiuChangedFile>& files) {
  const std::optional<std::string> path = Field(object, "path");
  // Disc files only; the tools also change the exe and the .toml beside it.
  if (!path || path->rfind("rom/", 0) != 0) return;
  WiiuChangedFile file;
  file.path = path->substr(4);
  file.added = !Field(object, "old");
  file.new_sha256 = Field(object, "new").value_or("");
  if (!file.added) file.original = backup / fs::path(std::u8string(path->begin(), path->end()));
  for (WiiuChangedFile& known : files) {
    if (known.path != file.path) continue;
    known.new_sha256 = file.new_sha256;
    return;
  }
  files.push_back(std::move(file));
}

}  // namespace

void ParseWiiuManifest(std::string_view text, const fs::path& backup, std::vector<WiiuChangedFile>& files) {
  size_t at = text.find("\"files\":");
  if (at != std::string_view::npos) at = text.find('[', at);
  if (at == std::string_view::npos) return;
  // The array's objects, up to its closing bracket (strings skipped, so nothing in a path can end one early).
  bool in_string = false;
  int depth = 0;
  size_t start = 0;
  for (size_t i = at + 1; i < text.size(); ++i) {
    const char c = text[i];
    if (in_string) {
      if (c == '\\') {
        ++i;
      } else if (c == '"') {
        in_string = false;
      }
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '{') {
      if (depth++ == 0) start = i;
    } else if (c == '}' && depth > 0) {
      if (--depth == 0) AddFile(text.substr(start, i + 1 - start), backup, files);
    } else if (c == ']' && depth == 0) {
      return;
    }
  }
}

}  // namespace coreoflight
