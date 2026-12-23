// mark_groups.h's tests: every toy of the catalog has a group the page knows, and the chase variants stay out of the others.

#include <cstdio>
#include <map>
#include <string>

#include "mark_groups.h"

using coreoflight::kMarkGroups;
using coreoflight::kMarkGroupsChosen;
using coreoflight::MarkGroupOf;
using coreoflight::MarkGroupPlace;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

int main() {
  std::map<std::string, int> counts;
  for (const auto& info : skylanders::portal::AllSkylanders()) {
    if (info.category == "Unreleased") continue;
    const std::string group = MarkGroupOf(info);
    ++counts[group];
    if (MarkGroupPlace(group) >= std::size(kMarkGroups)) {
      std::fprintf(stderr, "FAIL no place for the group \"%s\" (%s)\n", group.c_str(), std::string(info.name).c_str());
      ++g_failures;
    }
    CHECK((info.category == "Chase Variants") == (group == "Chase Variants"));
  }
  for (const auto group : kMarkGroups) {
    std::printf("%-18s %d\n", std::string(group).c_str(), counts[std::string(group)]);
    CHECK(counts[std::string(group)] > 0);
  }
  CHECK(MarkGroupPlace("Chase Variants") == kMarkGroupsChosen);
  CHECK(MarkGroupPlace("Villain Variants") < kMarkGroupsChosen);
  CHECK(MarkGroupPlace("something new") == std::size(kMarkGroups));
  return g_failures ? 1 : 0;
}
