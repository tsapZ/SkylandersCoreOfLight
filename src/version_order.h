#pragma once

// Versions as the releases have them, "0.1.0-beta.7" or "1.0.0": their order, and which release is offered.

#include <string>

namespace coreoflight {

// Whether version `a` is older than `b`: the numbers first, a beta before its release.
bool VersionLess(const std::string& a, const std::string& b);

bool IsBeta(const std::string& version);

// Whether a release is a better offer than the best one so far (empty: none yet). Who has a stable version gets
// stable ones only, who has a beta the newest of all, and who has nothing (empty or "?") a stable one if there is any.
bool BetterRelease(const std::string& candidate, const std::string& best, const std::string& installed);

}  // namespace coreoflight
