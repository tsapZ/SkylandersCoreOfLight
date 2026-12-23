#include "version_order.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <vector>

namespace coreoflight {

bool VersionLess(const std::string& a, const std::string& b) {
  // "0.1.0-beta.1": the release numbers, then the pre-release, which comes before the release.
  auto split = [](const std::string& v, char sep) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
      const size_t at = v.find(sep, start);
      parts.push_back(v.substr(start, at == std::string::npos ? std::string::npos : at - start));
      if (at == std::string::npos) break;
      start = at + 1;
    }
    return parts;
  };
  auto number = [](const std::string& s) -> std::optional<unsigned long> {
    if (s.empty() || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); })) {
      return std::nullopt;
    }
    return std::stoul(s);
  };
  // Compares two dot-separated lists: numbers as numbers (below words), words as text, a longer
  // list after a shorter one it starts with. -1, 0 or 1.
  auto compare = [&](const std::vector<std::string>& x, const std::vector<std::string>& y) {
    for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) {
      const auto nx = number(x[i]), ny = number(y[i]);
      if (nx && ny) {
        if (*nx != *ny) return *nx < *ny ? -1 : 1;
      } else if (nx || ny) {
        return nx ? -1 : 1;
      } else if (x[i] != y[i]) {
        return x[i] < y[i] ? -1 : 1;
      }
    }
    return x.size() == y.size() ? 0 : (x.size() < y.size() ? -1 : 1);
  };
  const size_t da = a.find('-'), db = b.find('-');
  const int release = compare(split(a.substr(0, da), '.'), split(b.substr(0, db), '.'));
  if (release) return release < 0;
  const bool pa = da != std::string::npos, pb = db != std::string::npos;
  if (pa != pb) return pa;  // a pre-release before its release
  return pa && compare(split(a.substr(da + 1), '.'), split(b.substr(db + 1), '.')) < 0;
}

bool IsBeta(const std::string& version) { return version.find('-') != std::string::npos; }

bool BetterRelease(const std::string& candidate, const std::string& best, const std::string& installed) {
  const bool known = !installed.empty() && installed != "?";
  if (known && !IsBeta(installed) && IsBeta(candidate)) return false;
  if (best.empty()) return true;
  if (!known && IsBeta(candidate) != IsBeta(best)) return IsBeta(best);
  return VersionLess(best, candidate);
}

}  // namespace coreoflight
