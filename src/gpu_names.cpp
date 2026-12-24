#include "gpu_tier.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

// Which graphics cards are weak, by name (gpu_tier.h). skylanders-portal installer/weak_gpu.iss has the same list for the
// games' own setups: change both. No Windows or OpenGL here, tests/gpu_names_test.cpp runs it on names from the logs.

namespace coreoflight {

namespace {

std::string Upper(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::toupper(c)); });
  return text;
}

bool Has(const std::string& upper, std::string_view part) { return upper.find(part) != std::string::npos; }

// A model number not followed by another digit or a laptop card's M: "RX 570" in "RX 570" and "RX 570 4GB", not in
// "RX 5700"; "A770" in "A770 Graphics", not in "A770M".
bool HasModel(const std::string& upper, std::string_view model) {
  for (size_t at = upper.find(model); at != std::string::npos; at = upper.find(model, at + 1)) {
    const size_t end = at + model.size();
    if (end == upper.size() || (!std::isdigit(static_cast<unsigned char>(upper[end])) && upper[end] != 'M')) return true;
  }
  return false;
}

// Intel's Arc cards that are strong enough for 2x: the desktop ones, by model. Every other Arc is weak: the graphics
// inside a processor ("Intel(R) Arc(TM) Graphics", "Intel(R) Arc(TM) 140V GPU (16GB)", "... 130T GPU", "... B390 GPU"),
// the laptop cards (the same models with an M, "A770M") and the small A310 / A380 / Pro A40 / Pro A50. A 140V ran
// Spyro's Adventure at 30 to 32 FPS at 2x (a player's report, 2026-11-29). An unknown new Arc starts at 1x.
bool StrongArc(const std::string& upper) {
  for (std::string_view model : {"A580", "A750", "A770", "B570", "B580", "B770", "PRO A60", "PRO B50", "PRO B60"}) {
    if (HasModel(upper, model)) return true;
  }
  return false;
}

}  // namespace

std::string WeakGpuReason(const GpuInfo& gpu) {
  const std::string upper = Upper(gpu.name);
  // Intel by name alone: Linux says nothing about its memory, and a 140V may call itself 16 GB. Everything but Arc is
  // inside the processor, and most of Arc is weak too.
  if (gpu.vendor == 0x8086) {
    if (!Has(upper, "ARC")) return "Intel integrated graphics";
    return StrongArc(upper) ? "" : "an Arc for laptops or an entry-level one";
  }
  // Integrated graphics share the main memory and have little or none of their own (AMD's APUs
  // report 512 MB): the Ryzen processors' graphics.
  if (gpu.vram_mb < 1024) return "integrated graphics";
  if (gpu.vendor == 0x10DE) {
    // NVIDIA: the GTX cards (up to the 16 series), GT and MX, and the smallest RTX.
    if (Has(upper, "GTX") || Has(upper, " GT ") || Has(upper, " MX") ||
        (Has(upper, "QUADRO") && !Has(upper, "RTX"))) {
      return "a GTX-class card or older";
    }
    if (Has(upper, "RTX 3050") || Has(upper, "RTX 2050")) return "an entry-level RTX card";
  }
  if (gpu.vendor == 0x1002) {
    // AMD: the cards before the RX 5700, Vega, and the small RX 6000s.
    for (std::string_view old : {"RX 4", "RX 5300", "RX 5500", "RX 5600", "RX 6300", "RX 6400", "RX 6500", "VEGA",
                                 "R9 ", "R7 ", "R5 ", "HD "}) {
      if (Has(upper, old)) return "an older or entry-level Radeon";
    }
    for (std::string_view old : {"RX 550", "RX 560", "RX 570", "RX 580", "RX 590"}) {
      if (HasModel(upper, old)) return "an older or entry-level Radeon";
    }
  }
  // Too little memory for the games' targets at 2x either way.
  if (gpu.vram_mb < 6 * 1024) return "less than 6 GB of graphics memory";
  return {};
}

bool SlowIntegratedGraphics(const GpuInfo& gpu) {
  const std::string upper = Upper(gpu.name);
  if (gpu.vendor == 0x8086) return Has(upper, "INTEL") && !Has(upper, "ARC");
  if (gpu.vendor != 0x1002 || Has(upper, "RX ") || Has(upper, "PRO W")) return false;
  return Has(upper, "VEGA") || Has(upper, "RADEON(TM) GRAPHICS") || Has(upper, "RADEON GRAPHICS");
}

}  // namespace coreoflight
