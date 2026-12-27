#include "disc_contents.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "ui_pictures.h"
#endif

#include <array>
#include <mutex>

// The lists inside the program (assets/discs/<game>.txt): numbers in coreoflight.rc, on Linux CMake takes them from there.

namespace coreoflight {
namespace {

struct Entry {
  std::string_view key;
  int id;
};
constexpr std::array<Entry, 6> kLists = {{{"ssa", 201},
                                          {"giants", 202},
                                          {"swapforce", 203},
                                          {"trapteam", 204},
                                          {"superchargers", 205},
                                          {"imaginators", 206}}};

std::string_view BuiltIn(int id) {
#ifdef _WIN32
  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
  HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
  const void* data = mem ? LockResource(mem) : nullptr;
  return data ? std::string_view(static_cast<const char*>(data), SizeofResource(nullptr, res)) : std::string_view{};
#else
  for (const UiPicture* p = kUiPictures; p->id; ++p) {
    if (p->id == id) return {reinterpret_cast<const char*>(p->begin), size_t(p->end - p->begin)};
  }
  return {};
#endif
}

}  // namespace

const DiscList& DiscListFor(std::string_view game_key) {
  static std::array<DiscList, kLists.size()> lists;
  static std::array<std::once_flag, kLists.size()> read;
  static const DiscList kNone;
  for (size_t i = 0; i < kLists.size(); ++i) {
    if (kLists[i].key != game_key) continue;
    std::call_once(read[i], [i] { lists[i] = DiscList(BuiltIn(kLists[i].id)); });
    return lists[i];
  }
  return kNone;
}

}  // namespace coreoflight
