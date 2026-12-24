#include "settings_file.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";  // Notepad puts it in front of the first line

// A line and how it ends: "\n", "\r\n", or nothing for a last line without one.
struct Line {
  std::string text, end;
};

std::vector<Line> SplitLines(const std::string& text) {
  std::vector<Line> lines;
  for (size_t at = 0; at < text.size();) {
    const size_t newline = text.find('\n', at);
    if (newline == std::string::npos) {
      lines.push_back({text.substr(at), ""});
      break;
    }
    const bool crlf = newline > at && text[newline - 1] == '\r';
    lines.push_back({text.substr(at, newline - at - (crlf ? 1 : 0)), crlf ? "\r\n" : "\n"});
    at = newline + 1;
  }
  return lines;
}

// Where a line's comment starts (a '#' outside a quoted string after the '='), or npos.
size_t CommentStart(const std::string& line) {
  const size_t eq = line.find('=');
  if (eq == std::string::npos) return std::string::npos;
  bool quoted = false;
  for (size_t i = eq + 1; i < line.size(); ++i) {
    if (line[i] == '\\' && quoted) {
      ++i;
    } else if (line[i] == '"') {
      quoted = !quoted;
    } else if (line[i] == '#' && !quoted) {
      return i;
    }
  }
  return std::string::npos;
}

// The setting a line assigns ("portal_mode" for `portal_mode = "usb"   # comment`), or empty.
std::string KeyOf(const std::string& line) {
  const size_t start = line.find_first_not_of(" \t");
  if (start == std::string::npos || line[start] == '#' || line[start] == '[') return {};
  const size_t eq = line.find('=', start);
  if (eq == std::string::npos) return {};
  std::string key = line.substr(start, eq - start);
  key.erase(key.find_last_not_of(" \t") + 1);
  return key;
}

// Whether a line is the header of `category`: ["UI/Window"] or [Graphics], a comment behind it or not (a second header
// of the same name would make the whole file invalid).
bool IsHeaderOf(const std::string& line, const std::string& category) {
  const size_t start = line.find_first_not_of(" \t");
  if (start == std::string::npos || line[start] != '[') return false;
  const std::string_view rest = std::string_view(line).substr(start);
  for (const std::string& header : {"[\"" + category + "\"]", "[" + category + "]"}) {
    if (!rest.starts_with(header)) continue;
    const size_t after = rest.find_first_not_of(" \t", header.size());
    if (after == std::string_view::npos || rest[after] == '#') return true;
  }
  return false;
}

// `lines` ends with a whole line, so another can follow.
void EndLastLine(std::vector<Line>& lines, const std::string& end) {
  if (!lines.empty() && lines.back().end.empty()) lines.back().end = end;
}

void SetIniLine(std::vector<Line>& lines, const std::string& name, const std::string& value, const std::string& end) {
  const std::string entry = name + "=" + value;
  for (Line& line : lines) {
    if (!line.text.starts_with(name + "=")) continue;
    line.text = entry;
    return;
  }
  EndLastLine(lines, end);
  lines.push_back({entry, end});
}

void SetTomlLine(std::vector<Line>& lines, const std::string& category, const std::string& name, const std::string& value,
                 const std::string& end) {
  const std::string entry = name + " = " + value;
  for (Line& line : lines) {
    if (KeyOf(line.text) != name) continue;
    // The comment after the value stays, in its column if the new value leaves room.
    const size_t comment = CommentStart(line.text);
    std::string replaced = entry;
    if (comment != std::string::npos) {
      replaced.append(comment > replaced.size() + 1 ? comment - replaced.size() : 2, ' ');
      replaced += line.text.substr(comment);
    }
    line.text = replaced;
    return;
  }
  for (size_t i = 0; i < lines.size(); ++i) {
    if (!IsHeaderOf(lines[i].text, category)) continue;
    if (lines[i].end.empty()) lines[i].end = end;
    lines.insert(lines.begin() + ptrdiff_t(i) + 1, {entry, end});
    return;
  }
  EndLastLine(lines, end);
  if (!lines.empty() && !lines.back().text.empty()) lines.push_back({"", end});
  lines.push_back({"[\"" + category + "\"]", end});
  lines.push_back({entry, end});
}

// `text` into a file of its own, on the disk when this returns true.
bool WriteToDisk(const fs::path& path, const std::string& text) {
#ifdef _WIN32
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"wb") != 0) return false;
#else
  std::FILE* file = std::fopen(path.c_str(), "wb");
#endif
  if (!file) return false;
  bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size();
  ok = std::fflush(file) == 0 && ok;
#ifdef _WIN32
  ok = _commit(_fileno(file)) == 0 && ok;
#else
  ok = fsync(fileno(file)) == 0 && ok;
#endif
  ok = std::fclose(file) == 0 && ok;
  std::error_code ec;
  return ok && fs::file_size(path, ec) == text.size() && !ec;
}

}  // namespace

std::optional<std::string> ReadFileText(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) return std::nullopt;
  std::string text;
  char part[16 * 1024];
  while (in) {
    in.read(part, sizeof(part));
    text.append(part, size_t(in.gcount()));
  }
  // A read error looks like the end of the file here: the size tells.
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec || size != text.size()) return std::nullopt;
  return text;
}

bool ReplaceFileText(const fs::path& path, const std::string& text) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  fs::path target = path;
  if (fs::is_symlink(path, ec)) {
    target = fs::canonical(path, ec);
    if (ec) return false;
  }
  const fs::file_status before = fs::status(target, ec);
  const bool there = fs::exists(before);
  if (there && (before.permissions() & fs::perms::owner_write) == fs::perms::none) return false;
  const fs::path temp = fs::path(target) += ".new";
  bool ok = WriteToDisk(temp, text);
#ifndef _WIN32
  if (ok && there) {
    fs::permissions(temp, before.permissions(), ec);
    ok = !ec;
  }
#endif
  if (ok) {
    fs::rename(temp, target, ec);
    ok = !ec;
  }
  if (!ok) {
    std::error_code ignored;
    fs::remove(temp, ignored);
  }
  return ok;
}

bool WriteGameSetting(const fs::path& file, const std::string& category, const std::string& name,
                      const std::string& type, const std::string& value) {
  const bool ini = file.extension() == ".ini";
  // `name = ` with nothing behind it is no TOML (the game would drop its whole file), and no value of a 3DS game's either.
  if (value.empty() && (ini || type != "string")) return false;
  // Nor is a line break or kDiffersPerGame (game_settings.h).
  if (std::any_of(value.begin(), value.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; })) return false;

  std::error_code ec;
  const fs::file_status status = fs::status(file, ec);
  if (status.type() == fs::file_type::none) return false;  // no telling whether it is there
  const bool there = fs::exists(status);
  std::string before;
  if (there) {
    auto text = ReadFileText(file);
    if (!text) return false;  // writing now would leave a file with this one setting
    before = std::move(*text);
  } else if (!ini && !file.parent_path().empty() && !fs::is_directory(file.parent_path(), ec)) {
    return false;  // a game or a data folder that has gone isn't made anew by a setting
  }

  const bool marked = before.starts_with(kByteOrderMark);
  std::vector<Line> lines = SplitLines(marked ? before.substr(kByteOrderMark.size()) : before);
  const std::string end = lines.empty() || lines[0].end.empty() ? "\n" : lines[0].end;
  if (ini) {
    SetIniLine(lines, name, type == "bool" ? (value == "true" ? "1" : "0") : value, end);
  } else {
    std::string toml_value = value;
    if (type == "string") {
      toml_value = "\"";
      for (const char c : value) {
        if (c == '\\' || c == '"') toml_value += '\\';
        toml_value += c;
      }
      toml_value += "\"";
    }
    SetTomlLine(lines, category, name, toml_value, end);
  }
  std::string after(marked ? kByteOrderMark : std::string_view());
  for (const Line& line : lines) after += line.text + line.end;
  if (there && after == before) return true;
  return ReplaceFileText(file, after);
}

}  // namespace coreoflight
