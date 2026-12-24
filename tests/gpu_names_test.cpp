// gpu_names.cpp: which cards get 1x in a new game (WeakGpuReason) and which the preset "Fastest" (SlowIntegratedGraphics).
// skylanders-portal tests/weak_gpu_test.iss checks the games' own setups with the same names.

#include <cstdio>

#include "gpu_tier.h"

using coreoflight::GpuInfo;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

struct Card {
  const char* name;
  uint32_t vendor;
  uint64_t vram_mb;
  bool weak, slow;
};

int main() {
  constexpr uint32_t kAmd = 0x1002, kNvidia = 0x10DE, kIntel = 0x8086;
  const Card cards[] = {
      // Inside the processor, as players' logs name them. Never 2x, whatever memory they report.
      {"Intel(R) Arc(TM) Graphics", kIntel, 128, true, false},
      {"Intel(R) Arc(TM) 140V GPU (16GB)", kIntel, 128, true, false},
      {"Intel(R) Arc(TM) 140V GPU (16GB)", kIntel, 16384, true, false},
      {"Intel(R) Iris(R) Xe Graphics", kIntel, 128, true, true},
      {"Intel(R) UHD Graphics", kIntel, 128, true, true},
      {"Intel(R) UHD Graphics 620", kIntel, 128, true, true},
      {"Intel(R) HD Graphics 520", kIntel, 128, true, true},
      {"Intel(R) Graphics", kIntel, 128, true, true},
      {"Intel(R) Arc(TM) 130V GPU (8GB)", kIntel, 128, true, false},
      {"Intel(R) Arc(TM) 140T GPU (16GB)", kIntel, 128, true, false},
      {"Intel(R) Arc(TM) B390 GPU", kIntel, 128, true, false},
      // Arc cards: the laptops' and the small ones, then the desktop's.
      {"Intel(R) Arc(TM) A370M Graphics", kIntel, 4096, true, false},
      {"Intel(R) Arc(TM) A770M Graphics", kIntel, 16384, true, false},
      {"Intel(R) Arc(TM) A310 Graphics", kIntel, 4096, true, false},
      {"Intel(R) Arc(TM) A380 Graphics", kIntel, 6144, true, false},
      {"Intel(R) Arc(TM) A580 Graphics", kIntel, 8192, false, false},
      {"Intel(R) Arc(TM) A750 Graphics", kIntel, 8192, false, false},
      {"Intel(R) Arc(TM) A770 Graphics", kIntel, 16384, false, false},
      {"Intel(R) Arc(TM) B570 Graphics", kIntel, 10240, false, false},
      {"Intel(R) Arc(TM) B580 Graphics", kIntel, 12288, false, false},
      {"Intel(R) Arc(TM) Pro B50 Graphics", kIntel, 16384, false, false},
      // Linux: Mesa's names, no memory size for Intel.
      {"Mesa Intel(R) Iris(R) Xe Graphics (TGL GT2)", kIntel, 0, true, true},
      {"Mesa Intel(R) Arc(tm) Graphics (MTL)", kIntel, 0, true, false},
      {"Mesa Intel(R) Arc(tm) A770 Graphics (DG2)", kIntel, 0, false, false},

      {"NVIDIA GeForce GTX 1070", kNvidia, 8192, true, false},
      {"NVIDIA GeForce GTX 1650", kNvidia, 4096, true, false},
      {"NVIDIA GeForce MX450", kNvidia, 2048, true, false},
      {"NVIDIA GeForce RTX 3050 Laptop GPU", kNvidia, 4096, true, false},
      {"NVIDIA GeForce RTX 3060", kNvidia, 12288, false, false},
      {"NVIDIA GeForce RTX 5060 Laptop GPU", kNvidia, 8192, false, false},

      {"AMD Radeon RX 6800 XT", kAmd, 16384, false, false},
      {"AMD Radeon RX 5700 XT", kAmd, 8192, false, false},
      {"Radeon RX 570 Series", kAmd, 4096, true, false},
      {"Radeon RX Vega 56", kAmd, 8192, true, false},
      {"AMD Radeon(TM) Graphics", kAmd, 512, true, true},
      {"AMD Radeon(TM) Vega 8 Graphics", kAmd, 512, true, true},
      {"AMD Radeon 780M Graphics", kAmd, 512, true, false},
  };
  for (const Card& card : cards) {
    GpuInfo gpu;
    gpu.name = card.name;
    gpu.vendor = card.vendor;
    gpu.vram_mb = card.vram_mb;
    const bool weak = !coreoflight::WeakGpuReason(gpu).empty();
    const bool slow = coreoflight::SlowIntegratedGraphics(gpu);
    if (weak != card.weak || slow != card.slow) std::fprintf(stderr, "%s: weak %d, slow %d\n", card.name, weak, slow);
    CHECK(weak == card.weak);
    CHECK(slow == card.slow);
  }
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
