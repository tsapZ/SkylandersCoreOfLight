#include "gpu_tier.h"

#ifdef _WIN32
#include <windows.h>
#include <dxgi1_6.h>
#else
#include <SDL3/SDL_opengl.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>

#include "gpu_card_pick.h"
#include "hub_log.h"

namespace coreoflight {

namespace {

#ifdef _WIN32
std::string Narrow(const wchar_t* text) {
  const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (size <= 1) return {};
  std::string out(size_t(size - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
  return out;
}
#endif

GpuInfo Detect() {
  GpuInfo gpu;
#ifdef _WIN32
  IDXGIFactory1* factory = nullptr;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return gpu;
  // The games' card: they take the first adapter in Windows' high-performance order (rexglue-sdk
  // d3d12_provider.cpp). EnumAdapters1 lists the one the screen hangs on first, on a laptop the processor's own
  // graphics: an Intel UHD 630 next to a GTX 1060 was judged here, weak, and new setups got 1x (#164).
  IDXGIFactory6* factory6 = nullptr;
  factory->QueryInterface(IID_PPV_ARGS(&factory6));
  const auto enum_adapter = [&](UINT i, IDXGIAdapter1** out) {
    return factory6 ? factory6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(out))
                    : factory->EnumAdapters1(i, out);
  };
  IDXGIAdapter1* adapter = nullptr;
  for (UINT i = 0; SUCCEEDED(enum_adapter(i, &adapter)); ++i) {
    DXGI_ADAPTER_DESC1 d{};
    const bool ok = SUCCEEDED(adapter->GetDesc1(&d));
    adapter->Release();
    if (!ok || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
    gpu.name = Narrow(d.Description);
    gpu.vendor = d.VendorId;
    gpu.vram_mb = uint64_t(d.DedicatedVideoMemory) >> 20;
    break;
  }
  if (factory6) factory6->Release();
  factory->Release();
#else
  namespace fs = std::filesystem;
  if (const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) gpu.name = renderer;
  const std::string gl_vendor = [] {
    const auto* v = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    return v ? std::string(v) : std::string();
  }();
  std::string up = gl_vendor + " " + gpu.name;
  std::transform(up.begin(), up.end(), up.begin(), [](unsigned char c) { return char(std::toupper(c)); });
  std::vector<DrmCard> cards;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator("/sys/class/drm", ec)) {
    if (ec) break;
    const std::string fname = entry.path().filename().string();
    if (!fname.starts_with("card") || fname.find('-') != std::string::npos) continue;
    const fs::path dev = entry.path() / "device";
    std::ifstream vf(dev / "vendor");
    std::string vs;
    if (!std::getline(vf, vs)) continue;
    DrmCard card;
    card.vendor = uint32_t(std::strtoul(vs.c_str(), nullptr, 0));
    if (std::ifstream mf(dev / "mem_info_vram_total"); mf >> card.vram_mb) card.vram_mb >>= 20;
    cards.push_back(card);
  }
  // The games' card among them (gpu_card_pick.h: an NVIDIA card over a Ryzen's graphics, Core of Light #163).
  const DrmCard card = PickGameCard(cards, up.find("NVIDIA") != std::string::npos);
  gpu.vendor = card.vendor;
  gpu.vram_mb = card.vram_mb;
  if (gpu.vendor == 0) {
    if (up.find("NVIDIA") != std::string::npos) gpu.vendor = 0x10DE;
    else if (up.find("AMD") != std::string::npos || up.find("RADEON") != std::string::npos) gpu.vendor = 0x1002;
    else if (up.find("INTEL") != std::string::npos) gpu.vendor = 0x8086;
  }
  if (gpu.vram_mb == 0 && gpu.vendor == 0x10DE) {
    GLint kb = 0;
    glGetIntegerv(0x9047 /* GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX */, &kb);
    if (glGetError() == GL_NO_ERROR && kb > 0) gpu.vram_mb = uint64_t(kb) >> 10;
  }
  if (gpu.vram_mb == 0 && gpu.name.find("llvmpipe") != std::string::npos) {
    gpu.vram_mb = 512;
  } else if (gpu.vram_mb == 0 && gpu.vendor != 0x8086) {
    // Unknown memory: the setup's own scale stays. Intel never says it and goes by name (gpu_names.cpp); its laptop
    // graphics got 2x here before.
    return {};
  }
#endif
  if (gpu.name.empty()) return gpu;  // none found (Wine without a driver): leave the scale as it was
  gpu.reason = WeakGpuReason(gpu);
  gpu.weak = !gpu.reason.empty();
  HubLog("Graphics card: " + gpu.name + " (" + std::to_string(gpu.vram_mb) + " MB)" +
         (gpu.weak ? ", weak at 2x (" + gpu.reason + "): new setups get 1x" : ""));
  return gpu;
}

}  // namespace

const GpuInfo& DetectGpu() {
  static const GpuInfo gpu = Detect();
  return gpu;
}

}  // namespace coreoflight
