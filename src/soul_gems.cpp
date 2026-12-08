#include "soul_gems.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "games.h"
#include "portal/figure_catalog.h"
#include "portal/soul_gem_cache.h"
#include "profiles.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

// The plain figure of a Skylander by its catalog name (variant 0 first), for its picture. Toy id 0 is a real one
// (Whirlwind): `has_toy` says whether the name was found (2026-12-08: her picture was left out as "no toy").
// Swap Force's swappers are two figures in the catalog ("Boom Jet Top", "Boom Jet Bottom"): the top half's picture.
SoulGemSkylander ToyNamed(const std::string& name) {
  SoulGemSkylander out{name, 0, 0, false};
  for (const std::string& look : {name, name + " Top"}) {
    for (const skylanders::portal::SkylanderInfo& sky : skylanders::portal::AllSkylanders()) {
      if (sky.name != look) continue;
      if (sky.variant == 0) return {name, sky.id, 0, true};
      if (!out.has_toy) out = {name, sky.id, sky.variant, true};
    }
    if (out.has_toy) return out;
  }
  return out;
}

// The save folder's name as a short label: "Skylanders - Slot 4" (Spyro's Adventure) -> "Slot 4", the
// part after the last " - "; "Save_Slot_2" (Trap Team) -> "Slot 2".
std::string ShortLabel(const std::string& label) {
  const size_t dash = label.rfind(" - ");
  std::string out = dash == std::string::npos ? label : label.substr(dash + 3);
  std::replace(out.begin(), out.end(), '_', ' ');
  if (out.rfind("Save ", 0) == 0) out.erase(0, 5);
  return out;
}

// Slots in their order: "Slot 2" before "Slot 10" (by the trailing number when the rest is the same), the shared
// options entry first.
bool SlotBefore(const SoulGemSlot& a, const SoulGemSlot& b) {
  if (a.shared != b.shared) return a.shared;
  auto split = [](const std::string& s) {
    size_t digits = s.size();
    while (digits > 0 && s[digits - 1] >= '0' && s[digits - 1] <= '9') --digits;
    const std::string number = s.substr(digits);
    return std::pair<std::string, unsigned long long>(
        s.substr(0, digits), number.empty() || number.size() > 18 ? 0 : std::stoull(number));
  };
  const auto [pa, na] = split(a.label);
  const auto [pb, nb] = split(b.label);
  if (pa != pb) return pa < pb;
  if (na != nb) return na < nb;
  return a.label < b.label;
}

}  // namespace

SoulGemList LoadSoulGems(const Game& game, const Profile& profile) {
  SoulGemList out;
  char title[16];
  std::snprintf(title, sizeof(title), "%08X", game.title_id);
  const fs::path file = profile.root / GameFolderName(fs::path(game.exe)) / "soul_gems" / (std::string(title) + ".txt");
  std::ifstream in(file, std::ios::binary);
  if (!in) return out;
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const skylanders::portal::SoulGemCache cache = skylanders::portal::ParseSoulGemCache(text);
  for (const std::string& name : cache.all) out.all.push_back(ToyNamed(name));
  out.known = !out.all.empty();
  auto index = [&](const std::string& name) -> int {
    for (size_t i = 0; i < out.all.size(); ++i) {
      if (out.all[i].name == name) return int(i);
    }
    return -1;
  };
  for (const skylanders::portal::SoulGemSlot& slot : cache.slots) {
    SoulGemSlot view;
    view.label = ShortLabel(slot.label);
    view.shared = slot.label.find("OPTIONS") != std::string::npos;
    if (const size_t at = slot.label.rfind('_'); at != std::string::npos && at + 1 < slot.label.size() &&
        slot.label.size() - at <= 4 &&
        std::all_of(slot.label.begin() + at + 1, slot.label.end(), [](char c) { return c >= '0' && c <= '9'; })) {
      view.number = std::atoi(slot.label.c_str() + at + 1);
    }
    // Spyro's Adventure's "Skylanders - Slot 4": short label "Slot 4", the same "Save 4".
    if (!view.number && view.label.size() > 5 && view.label.size() <= 8 && view.label.rfind("Slot ", 0) == 0 &&
        std::all_of(view.label.begin() + 5, view.label.end(), [](char c) { return c >= '0' && c <= '9'; })) {
      view.number = std::atoi(view.label.c_str() + 5);
    }
    view.found.assign(out.all.size(), 0);
    // The plain finds first, then the "one of two" lines: a pair whose gem a plain line already has counts no more.
    for (const std::string& gem : slot.gems) {
      if (gem.find('|') != std::string::npos) continue;
      if (const int i = index(gem); i >= 0 && view.found[size_t(i)] == 0) {
        view.found[size_t(i)] = 1;
        ++view.count;
      }
    }
    for (const std::string& gem : slot.gems) {
      const size_t bar = gem.find('|');
      if (bar == std::string::npos) continue;
      // One of two: both maybe, unless a plain line already says found.
      bool any = false, known = false;
      for (const std::string& name : {gem.substr(0, bar), gem.substr(bar + 1)}) {
        if (const int i = index(name); i >= 0) {
          if (view.found[size_t(i)] == 1) known = true;
          any = true;
        }
      }
      if (!any || known) continue;
      for (const std::string& name : {gem.substr(0, bar), gem.substr(bar + 1)}) {
        if (const int i = index(name); i >= 0) view.found[size_t(i)] = 2;
      }
      ++view.count;
    }
    out.slots.push_back(std::move(view));
  }
  std::sort(out.slots.begin(), out.slots.end(), SlotBefore);
  return out;
}

}  // namespace coreoflight
