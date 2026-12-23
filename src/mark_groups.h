// mark_groups.h: the groups of toys the figure library can mark "I own it" in one go (Core of Light #297): the series of the
// plain Skylanders, and the catalog's other groups as they are. No drawing here, so tests/mark_groups_test.cpp can check it.
#pragma once

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"

namespace coreoflight {

// In the order the page lists them; the first kMarkGroupsChosen are chosen when it opens (every Skylander, but no chase variants:
// few people have those).
inline constexpr std::string_view kMarkGroups[] = {
    "Series 1",      "Series 2",        "Series 3",         "Series 4",       "LightCores",       "Giants",
    "Swappers",      "Trap Masters",    "SuperChargers",    "Senseis",        "Villain Senseis",  "Minis",
    "Sidekicks",     "Eon's Elite",     "Variants",         "Sensei Variants", "Villain Variants", "Chase Variants",
    "Vehicles",      "Vehicle Variants", "Traps",           "Creation Crystals", "Items"};
inline constexpr size_t kMarkGroupsChosen = 17;

// The group a toy belongs to. Only a plain Skylander goes by its series: a chase variant of a Series 2 toy is a chase variant.
inline std::string MarkGroupOf(const skylanders::portal::SkylanderInfo& info) {
  return info.category == "Cores" ? skylanders::portal::VersionBadge(info) : std::string(info.category);
}

// Its place on the page; a group the list above doesn't know comes last.
inline size_t MarkGroupPlace(std::string_view group) {
  return size_t(std::find(std::begin(kMarkGroups), std::end(kMarkGroups), group) - std::begin(kMarkGroups));
}

}  // namespace coreoflight
