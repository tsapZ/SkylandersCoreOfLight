// package_list.h's tests: a hand-made package list of one pair (the layout of SuperChargers' and Imaginators'
// permanent_pkg.igz, package_list.h) read, written back byte for byte, grown and shrunk again; the merge's order; a list
// of another layout refused. Real lists can be given as arguments: each must be written back byte for byte (the
// games' files stay out of the repository).

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "package_list.h"

using coreoflight::MergePackageLists;
using coreoflight::PackageListHasAll;
using coreoflight::PackagePairs;
using coreoflight::ReadPackageList;
using coreoflight::WritePackageList;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static void Put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) d[at + i] = uint8_t(v >> (24 - 8 * i));
}

static void Add32(std::vector<uint8_t>& d, uint32_t v) {
  d.resize(d.size() + 4);
  Put32(d, d.size() - 4, v);
}

static void AddRecord(std::vector<uint8_t>& fix, const char* tag, uint32_t count, std::vector<uint8_t> data) {
  while (data.size() % 4) data.push_back(0);
  const size_t at = fix.size();
  fix.resize(at + 16);
  for (int i = 0; i < 4; ++i) fix[at + i] = uint8_t(tag[3 - i]);
  Put32(fix, at + 4, count);
  Put32(fix, at + 8, uint32_t(16 + data.size()));
  Put32(fix, at + 12, 16);
  fix.insert(fix.end(), data.begin(), data.end());
}

// ("texture", "a.igz"), named "permanent": the strings at 0, 8 and 14 (each from an even offset), the name list at 0x3C.
// The packed positions worked out by hand: RVTB 0, 0x1C, 0x3C; RSTR 0x34, 0x38, 0x54; ROFS 0x14, 0x18, 0x30, 0x50.
static std::vector<uint8_t> OnePairList() {
  std::vector<uint8_t> fix;
  const char types[] = "igObjectList\0igStringRefList\0igNameList";
  AddRecord(fix, "TMET", 3, std::vector<uint8_t>(types, types + sizeof(types)));
  AddRecord(fix, "MTSZ", 3, {0, 0, 0, 0x18, 0, 0, 0, 0x18, 0, 0, 0, 0x18});
  AddRecord(fix, "RVTB", 3, {0x70, 0x18});
  AddRecord(fix, "RSTR", 3, {0x1D, 0x71});
  AddRecord(fix, "ROFS", 4, {0x15, 0x86, 0x01});
  AddRecord(fix, "ROOT", 1, {0, 0, 0, 0});
  AddRecord(fix, "ONAM", 1, {0, 0, 0, 0x3C});
  std::vector<uint8_t> s0;
  for (uint32_t v : {0u, 0u, 1u, 1u, 0x80000004u, 0x18u, 0x1Cu, 1u, 1u, 2u, 2u, 0x80000008u, 0x34u, 0x08000000u,
                     0x08000008u, 2u, 0u, 1u, 1u, 0x80000008u, 0x54u, 0x0800000Eu, 0x12345678u}) {
    Add32(s0, v);
  }
  const char strings[] = "texture\0a.igz\0permanent";
  const std::vector<uint8_t> s1(strings, strings + sizeof(strings));
  std::vector<uint8_t> out(0x800);
  std::memcpy(out.data(), "IGZ\x01", 4);
  Put32(out, 4, 9);
  Put32(out, 0x10, 7);
  const uint32_t s0_at = uint32_t(0x800 + fix.size()), s1_at = s0_at + uint32_t(s0.size());
  const uint32_t descs[3][4] = {{0, 0x800, uint32_t(fix.size()), 0x10},
                                {0, s0_at, uint32_t(s0.size()), 4},
                                {8, s1_at, uint32_t(s1.size()), 2}};
  for (int k = 0; k < 3; ++k) {
    for (int i = 0; i < 4; ++i) Put32(out, 0x14 + 16 * k + 4 * i, descs[k][i]);
  }
  out.insert(out.end(), fix.begin(), fix.end());
  out.insert(out.end(), s0.begin(), s0.end());
  out.insert(out.end(), s1.begin(), s1.end());
  return out;
}

static bool CheckFile(const char* path) {
  std::ifstream in(path, std::ios::binary);
  const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto pairs = ReadPackageList(data);
  if (!pairs) {
    std::fprintf(stderr, "FAIL %s: not read\n", path);
    return false;
  }
  auto again = WritePackageList(data, *pairs);
  const bool same = again && *again == data;
  std::printf("%s: %zu pairs, written back %s\n", path, pairs->size(), same ? "the same" : "DIFFERENT");
  return same;
}

int main(int argc, char** argv) {
  const std::vector<uint8_t> one = OnePairList();
  const PackagePairs one_pairs = {{"texture", "a.igz"}};
  auto read = ReadPackageList(one);
  CHECK(read && *read == one_pairs);
  auto same = WritePackageList(one, one_pairs);
  CHECK(same && *same == one);

  // Grown by two pairs (one string used twice), read back, and shrunk to the first list again.
  const PackagePairs three = {{"texture", "a.igz"}, {"model", "actors/b.igz"}, {"texture", "c.igz"}};
  auto grown = WritePackageList(one, three);
  CHECK(grown && grown->size() > one.size());
  if (grown) {
    auto back = ReadPackageList(*grown);
    CHECK(back && *back == three);
    auto shrunk = WritePackageList(*grown, one_pairs);
    CHECK(shrunk && *shrunk == one);
  }

  // Another layout: a fourth type, or the string list's count not matching its records.
  std::vector<uint8_t> wrong = one;
  wrong[0x800 + 16] = 'X';  // "igObjectList" -> "XgObjectList"
  CHECK(!ReadPackageList(wrong) && !WritePackageList(wrong, one_pairs));
  CHECK(!ReadPackageList(std::vector<uint8_t>(one.begin(), one.begin() + 0x900)));

  // The merge: the backbone's order, the other list's extras after the pair before them there, case ignored.
  const PackagePairs wiiu = {{"script", "s.vvl"}, {"model", "actors/bowser.igz"}, {"texture", "t.igz"}};
  const PackagePairs update = {{"script", "S.vvl"}, {"igx_file", "new_bank.igz"}, {"texture", "t.igz"},
                               {"lang_file", "x_it.lng"}};
  const PackagePairs merged = MergePackageLists(wiiu, update);
  const PackagePairs expected = {{"script", "s.vvl"}, {"igx_file", "new_bank.igz"}, {"model", "actors/bowser.igz"},
                                 {"texture", "t.igz"}, {"lang_file", "x_it.lng"}};
  CHECK(merged == expected);
  CHECK(PackageListHasAll(merged, wiiu) && PackageListHasAll(merged, update));
  CHECK(!PackageListHasAll(update, wiiu));
  CHECK(PackageListHasAll(wiiu, {{"SCRIPT", "s.VVL"}}));
  // An extra before anything both have goes first; one the other list names twice comes once.
  const PackagePairs first = MergePackageLists({{"a", "1"}}, {{"b", "2"}, {"b", "2"}, {"a", "1"}});
  CHECK((first == PackagePairs{{"b", "2"}, {"a", "1"}}));

  for (int i = 1; i < argc; ++i) {
    if (!CheckFile(argv[i])) ++g_failures;
  }
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("package_list: ok\n");
  return 0;
}
