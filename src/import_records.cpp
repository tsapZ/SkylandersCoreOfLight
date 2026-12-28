#include "import_records.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

bool EndsWith(const std::string& text, const std::string& end) {
  return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

std::string Lower(std::string text) {
  for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

// 32 hex digits as 16 bytes.
std::optional<std::array<uint8_t, 16>> FromHex(std::string_view hex) {
  if (hex.size() != 32) return std::nullopt;
  std::array<uint8_t, 16> out{};
  for (size_t i = 0; i < 32; ++i) {
    const char c = hex[i];
    const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (v < 0) return std::nullopt;
    out[i / 2] = uint8_t(out[i / 2] << 4 | v);
  }
  return out;
}

// The number at `at` or after its spaces.
uint64_t Number(std::string_view json, size_t at) {
  while (at < json.size() && std::isspace(static_cast<unsigned char>(json[at]))) ++at;
  uint64_t v = 0;
  for (; at < json.size() && json[at] >= '0' && json[at] <= '9'; ++at) v = v * 10 + uint64_t(json[at] - '0');
  return v;
}

}  // namespace

bool ParseImportRecord(std::string_view json, ImportRecord& record) {
  const size_t size_at = json.find("\"size\"");
  const size_t colon = size_at == std::string_view::npos ? size_at : json.find(':', size_at);
  if (colon == std::string_view::npos) return false;
  record.size = Number(json, colon + 1);
  const size_t entries = json.find("\"entries\"");
  size_t at = entries == std::string_view::npos ? entries : json.find('[', entries);
  if (at == std::string_view::npos) return true;  // nothing to put back but the length
  for (++at;;) {
    const size_t open = json.find('[', at);
    if (open == std::string_view::npos) break;
    const size_t q1 = json.find('"', open);
    const size_t q2 = q1 == std::string_view::npos ? q1 : json.find('"', q1 + 1);
    if (q2 == std::string_view::npos) break;
    if (const auto entry = FromHex(json.substr(q1 + 1, q2 - q1 - 1))) record.entries.push_back({Number(json, open + 1), *entry});
    at = q2 + 1;
  }
  return true;
}

std::map<std::string, std::vector<ImportRecord>> ReadImportRecords(const fs::path& backup, const std::string& only_step) {
  std::map<std::string, std::vector<ImportRecord>> steps;
  std::error_code ec;
  for (fs::directory_iterator it(backup, ec), end; !ec && it != end; it.increment(ec)) {
    const std::u8string u8 = it->path().filename().u8string();
    const std::string name(u8.begin(), u8.end());
    if (!EndsWith(name, ".json")) continue;
    if (!only_step.empty() && !EndsWith(name, "." + only_step + ".json")) continue;
    std::string archive = name.substr(0, name.size() - 5);
    if (!EndsWith(Lower(archive), ".pak")) archive = archive.substr(0, archive.rfind('.'));  // "<archive>.<step>.json"
    std::ifstream in(it->path(), std::ios::binary);
    if (!in) continue;
    const std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ImportRecord record;
    record.file = it->path();
    if (ParseImportRecord(json, record)) steps[archive].push_back(std::move(record));
  }
  for (auto& [archive, records] : steps) {
    std::sort(records.begin(), records.end(), [](const ImportRecord& a, const ImportRecord& b) { return a.size > b.size; });
  }
  return steps;
}

}  // namespace coreoflight
