#pragma once

// The package list of SuperChargers and Imaginators: packages/generated/packageXmls/permanent_pkg.igz in their
// archives, an IGZ (version 9, big-endian) that names every file the game loads at its start as (kind, path) pairs
// ("texture", "actors/..."). Its layout, worked out on both games' discs and title updates (2026-12-15):
//
//   the first 0x800 bytes: "IGZ\x01", the version, the record count at 0x10, from 0x14 one 16-byte descriptor per
//   part (name, offset, length, alignment): the records first (at 0x800), then two sections;
//   records: TMET (the three types igObjectList, igStringRefList, igNameList), MTSZ, RVTB (where each object
//   starts), RSTR (every string pointer), ROFS (every object pointer), ROOT, ONAM (where the name list starts); the
//   position lists packed as 3-bit groups in nibbles, each the distance to the last one in 4-byte steps;
//   section 0: the object list at 0 (one pointer, to 0x1C), the string list at 0x1C with its count at 0x24 and its
//   pointers from 0x34, the name list after them (its data pointer, then the list's name and a hash);
//   section 1: the strings, each from an even offset, in the order they are first used, the list's name last.
//
// The title updates carry a list of their own (the disc's plus the update's new files), which the game reads in place
// of the disc's; the Wii U figures' tools (wiiu_figures.h) give the disc's archive the Wii U game's list. So with the
// update the Wii U characters' files went unloaded and the game refused their figures (ImaginatorsRecomp #19).
// language_import.cpp's SyncWiiuUpdateList merges the two with the functions here.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace coreoflight {

using PackagePairs = std::vector<std::pair<std::string, std::string>>;  // (kind, path), in the list's order

// The pairs of a package list; nothing when the data isn't one laid out as above.
std::optional<PackagePairs> ReadPackageList(const std::vector<uint8_t>& igz);

// `base` (a package list) with `pairs` in place of its own: the strings and the pointers to them written anew, every
// other record and the header kept. Writing a list's own pairs gives back its bytes (package_list_test). Nothing
// when `base` isn't a package list laid out as above.
std::optional<std::vector<uint8_t>> WritePackageList(const std::vector<uint8_t>& base, const PackagePairs& pairs);

// `backbone` in its order, with every pair of `other` it lacks placed after the pair `other` has before it (at the
// start when there is none). Pairs are the same when they match ignoring ASCII case.
PackagePairs MergePackageLists(const PackagePairs& backbone, const PackagePairs& other);

// Whether `list` has every pair of `wanted`.
bool PackageListHasAll(const PackagePairs& list, const PackagePairs& wanted);

}  // namespace coreoflight
