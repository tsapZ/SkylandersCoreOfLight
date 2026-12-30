#include "textures.h"

#include "platform.h"

#ifdef _WIN32
#include <windows.h>
#include <d3d11.h>
#include <wincodec.h>
#else
#include <SDL3/SDL_opengl.h>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>
#endif

#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "portal/picture_shape.h"
#ifndef _WIN32
#include "ui_pictures.h"
#endif

namespace coreoflight {
namespace {

// The textures with a square picture. Every texture goes through TextureOf, so an id used again is put right there.
std::unordered_set<uint64_t> g_square;

void NoteShape(uint64_t id, const uint8_t* rgba, int w, int h) {
  if (id && skylanders::portal::IsSquarePicture(rgba, w, h)) {
    g_square.insert(id);
  } else {
    g_square.erase(id);
  }
}

// The next smaller version: every pixel the mean of four, the colours weighed by how solid they are.
std::vector<uint8_t> HalfOf(const uint8_t* p, unsigned w, unsigned h, unsigned& hw, unsigned& hh) {
  hw = std::max(w / 2, 1u);
  hh = std::max(h / 2, 1u);
  std::vector<uint8_t> out(size_t(hw) * hh * 4);
  for (unsigned y = 0; y < hh; ++y) {
    const unsigned y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
    for (unsigned x = 0; x < hw; ++x) {
      const unsigned x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1);
      const uint8_t* four[] = {p + (size_t(y0) * w + x0) * 4, p + (size_t(y0) * w + x1) * 4, p + (size_t(y1) * w + x0) * 4,
                               p + (size_t(y1) * w + x1) * 4};
      unsigned sum[4] = {}, alpha = 0;
      for (const uint8_t* q : four) {
        for (int c = 0; c < 3; ++c) sum[c] += unsigned(q[c]) * q[3];
        alpha += q[3];
      }
      uint8_t* to = &out[(size_t(y) * hw + x) * 4];
      for (int c = 0; c < 3; ++c) to[c] = alpha ? uint8_t((sum[c] + alpha / 2) / alpha) : four[0][c];
      to[3] = uint8_t((alpha + 2) / 4);
    }
  }
  return out;
}

#ifdef _WIN32
ID3D11Device* g_device = nullptr;
IWICImagingFactory* g_wic = nullptr;

struct Entry {
  ID3D11ShaderResourceView* view = nullptr;
  float aspect = 1.0f;
  std::chrono::steady_clock::time_point tried;
  std::chrono::steady_clock::time_point used{};  // LoadTexture's last time; 0 for the others, which stay
  std::filesystem::file_time_type written{};  // the file's time when LoadTexture read it
};
std::unordered_map<std::wstring, Entry> g_textures;

std::unordered_map<int, Entry> g_ui_textures;

bool Wic() {
  return g_wic || SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic)));
}

// The first frame of `decoder` as RGBA pixels (at most 4096 a side); false if it can't be read.
bool PixelsFrom(IWICBitmapDecoder* decoder, UINT& w, UINT& h, std::vector<uint8_t>& rgba) {
  IWICBitmapFrameDecode* frame = nullptr;
  IWICFormatConverter* converter = nullptr;
  bool ok = false;
  w = h = 0;
  if (SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(g_wic->CreateFormatConverter(&converter)) &&
      SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                      WICBitmapPaletteTypeCustom)) &&
      SUCCEEDED(converter->GetSize(&w, &h)) && w && h && w <= 4096 && h <= 4096) {
    rgba.resize(size_t(w) * h * 4);
    ok = SUCCEEDED(converter->CopyPixels(nullptr, w * 4, UINT(rgba.size()), rgba.data()));
  }
  if (converter) converter->Release();
  if (frame) frame->Release();
  return ok;
}

ID3D11ShaderResourceView* TextureOf(const std::vector<uint8_t>& rgba, UINT w, UINT h) {
  std::vector<std::vector<uint8_t>> smaller;
  std::vector<D3D11_SUBRESOURCE_DATA> data = {{rgba.data(), w * 4, 0}};
  smaller.reserve(16);
  for (UINT mw = w, mh = h; mw > 1 || mh > 1;) {
    UINT hw = 0, hh = 0;
    smaller.push_back(HalfOf(smaller.empty() ? rgba.data() : smaller.back().data(), mw, mh, hw, hh));
    data.push_back({smaller.back().data(), hw * 4, 0});
    mw = hw;
    mh = hh;
  }
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = w;
  desc.Height = h;
  desc.MipLevels = UINT(data.size());
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  ID3D11Texture2D* texture = nullptr;
  ID3D11ShaderResourceView* view = nullptr;
  if (SUCCEEDED(g_device->CreateTexture2D(&desc, data.data(), &texture))) {
    g_device->CreateShaderResourceView(texture, nullptr, &view);
    texture->Release();
  }
  NoteShape(uint64_t(reinterpret_cast<uintptr_t>(view)), rgba.data(), int(w), int(h));
  return view;
}

// The first frame of `decoder` as a texture, or nullptr.
ID3D11ShaderResourceView* TextureFrom(IWICBitmapDecoder* decoder, float* aspect = nullptr) {
  UINT w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (!PixelsFrom(decoder, w, h, rgba)) return nullptr;
  if (aspect) *aspect = float(w) / float(h);
  return TextureOf(rgba, w, h);
}

ID3D11ShaderResourceView* Decode(const std::filesystem::path& path, float& aspect) {
  if (!g_device || !Wic()) return nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  ID3D11ShaderResourceView* view = nullptr;
  if (SUCCEEDED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                 &decoder))) {
    view = TextureFrom(decoder, &aspect);
  }
  if (decoder) decoder->Release();
  return view;
}

// A PNG built into the exe (RCDATA), through a WIC stream over the resource's memory.
ID3D11ShaderResourceView* DecodeResource(int id) {
  if (!g_device || !Wic()) return nullptr;
  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
  HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
  void* data = mem ? LockResource(mem) : nullptr;
  const DWORD size = res ? SizeofResource(nullptr, res) : 0;
  if (!data || !size) return nullptr;
  IWICStream* stream = nullptr;
  IWICBitmapDecoder* decoder = nullptr;
  ID3D11ShaderResourceView* view = nullptr;
  if (SUCCEEDED(g_wic->CreateStream(&stream)) &&
      SUCCEEDED(stream->InitializeFromMemory(static_cast<BYTE*>(data), size)) &&
      SUCCEEDED(g_wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
    view = TextureFrom(decoder);
  }
  if (decoder) decoder->Release();
  if (stream) stream->Release();
  return view;
}
#else
bool g_gl_ready = false;

struct Entry {
  GLuint tex = 0;
  float aspect = 1.0f;
  std::chrono::steady_clock::time_point tried;
  std::chrono::steady_clock::time_point used{};  // LoadTexture's last time; 0 for the others, which stay
  std::filesystem::file_time_type written{};  // the file's time when LoadTexture read it
};
std::unordered_map<std::string, Entry> g_textures;

std::unordered_map<int, Entry> g_ui_textures;

GLuint TextureOf(const uint8_t* rgba, int w, int h) {
  GLuint tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  // Its smaller versions, as on Windows: a picture drawn small would flicker and look rough without them.
  std::vector<uint8_t> smaller;
  unsigned mw = unsigned(w), mh = unsigned(h);
  for (int level = 1; mw > 1 || mh > 1; ++level) {
    unsigned hw = 0, hh = 0;
    smaller = HalfOf(smaller.empty() ? rgba : smaller.data(), mw, mh, hw, hh);
    glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, GLsizei(hw), GLsizei(hh), 0, GL_RGBA, GL_UNSIGNED_BYTE, smaller.data());
    mw = hw;
    mh = hh;
  }
  NoteShape(tex, rgba, w, h);
  return tex;
}

constexpr size_t kMaxTextureFileBytes = size_t(64) << 20;
constexpr int kMaxTextureSide = 4096;

stbi_uc* DecodeRgba(const std::filesystem::path& path, int& w, int& h) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) return nullptr;
  const std::streamoff end = in.tellg();
  if (end <= 0 || end > std::streamoff(kMaxTextureFileBytes)) return nullptr;
  const auto size = size_t(end);
  std::vector<stbi_uc> file(size);
  in.seekg(0, std::ios::beg);
  in.read(reinterpret_cast<char*>(file.data()), std::streamsize(size));
  if (in.gcount() != std::streamsize(size)) return nullptr;
  int channels = 0;
  // Check the dimensions in the header before the decoder allocates the RGBA pixels.
  int info_w = 0, info_h = 0;
  if (!stbi_info_from_memory(file.data(), int(file.size()), &info_w, &info_h, &channels) || info_w <= 0 ||
      info_h <= 0 || info_w > kMaxTextureSide || info_h > kMaxTextureSide) {
    return nullptr;
  }
  stbi_uc* rgba = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &channels, 4);
  if (!rgba) return nullptr;
  if (w <= 0 || h <= 0 || w > kMaxTextureSide || h > kMaxTextureSide) {
    stbi_image_free(rgba);
    return nullptr;
  }
  return rgba;
}

GLuint Decode(const std::filesystem::path& path, float& aspect) {
  if (!g_gl_ready) return 0;
  int w = 0, h = 0;
  stbi_uc* rgba = DecodeRgba(path, w, h);
  if (!rgba) return 0;
  aspect = float(w) / float(h);
  const GLuint tex = TextureOf(rgba, w, h);
  stbi_image_free(rgba);
  return tex;
}
#endif

}  // namespace

#ifdef _WIN32
void SetTextureDevice(ID3D11Device* device) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  g_device = device;
}
#else
void SetTextureDevice(void* device) { g_gl_ready = device != nullptr; }
#endif

bool g_no_game_art = false;

void SetNoGameArt(bool on) { g_no_game_art = on; }
bool NoGameArt() { return g_no_game_art; }

ImTextureID LoadTexture(const std::filesystem::path& path, float* aspect) {
  if (g_no_game_art) return ImTextureID{};
  const auto now = std::chrono::steady_clock::now();
#ifdef _WIN32
  auto [it, added] = g_textures.try_emplace(path.wstring());
  Entry& e = it->second;
  e.used = now;
  if (!e.view && (added || now - e.tried > std::chrono::seconds(10))) {
    e.tried = now;
    std::error_code ec;
    e.written = std::filesystem::last_write_time(path, ec);
    if (!ec) e.view = Decode(path, e.aspect);
  }
  if (aspect && e.view) *aspect = e.aspect;
  return e.view ? reinterpret_cast<ImTextureID>(e.view) : ImTextureID{};
#else
  auto [it, added] = g_textures.try_emplace(PathUtf8(path));
  Entry& e = it->second;
  e.used = now;
  if (!e.tex && (added || now - e.tried > std::chrono::seconds(10))) {
    e.tried = now;
    std::error_code ec;
    e.written = std::filesystem::last_write_time(path, ec);
    if (!ec) e.tex = Decode(path, e.aspect);
  }
  if (aspect && e.tex) *aspect = e.aspect;
  return e.tex ? ImTextureID(uintptr_t(e.tex)) : ImTextureID{};
#endif
}

// Which of the cut's pixels (their distance to the key colour in `distance`) lie outside of what is drawn on it: what can be
// reached from the edge with a brush of 7x7. A logo's plate in nearly the key colour stays whole that way; the cracks in its
// thin rim are narrower than the brush.
std::vector<uint8_t> OutsideOf(const std::vector<int>& distance, int w, int h, int limit) {
  constexpr int kBrush = 3, kPad = 2 * kBrush + 2;  // room for the brush all round
  const int pw = w + 2 * kPad, ph = h + 2 * kPad;
  const auto at = [&](int x, int y) { return size_t(y) * size_t(pw) + size_t(x); };
  std::vector<uint8_t> near_key(size_t(pw) * ph, 1);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) near_key[at(x + kPad, y + kPad)] = distance[size_t(y) * w + x] < limit;
  }
  // Where the whole brush fits (rows, then columns).
  std::vector<uint8_t> row_fits(near_key.size(), 0), fits(near_key.size(), 0), reached(near_key.size(), 0), out(size_t(w) * h, 0);
  for (int y = 0; y < ph; ++y) {
    for (int x = kBrush; x < pw - kBrush; ++x) {
      bool all = true;
      for (int k = -kBrush; k <= kBrush; ++k) all = all && near_key[at(x + k, y)];
      row_fits[at(x, y)] = all;
    }
  }
  for (int y = kBrush; y < ph - kBrush; ++y) {
    for (int x = kBrush; x < pw - kBrush; ++x) {
      bool all = true;
      for (int k = -kBrush; k <= kBrush; ++k) all = all && row_fits[at(x, y + k)];
      fits[at(x, y)] = all;
    }
  }
  std::vector<std::pair<int, int>> open = {{kBrush, kBrush}};
  fits[at(kBrush, kBrush)] = 0;
  while (!open.empty()) {
    const auto [x, y] = open.back();
    open.pop_back();
    for (int b = -kBrush; b <= kBrush; ++b) {
      for (int a = -kBrush; a <= kBrush; ++a) reached[at(x + a, y + b)] = 1;
    }
    for (const auto& [nx, ny] : {std::pair(x + 1, y), std::pair(x - 1, y), std::pair(x, y + 1), std::pair(x, y - 1)}) {
      if (nx < 0 || ny < 0 || nx >= pw || ny >= ph || !fits[at(nx, ny)]) continue;
      fits[at(nx, ny)] = 0;
      open.emplace_back(nx, ny);
    }
  }
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) out[size_t(y) * w + x] = reached[at(x + kPad, y + kPad)];
  }
  return out;
}

std::vector<uint8_t> KeyedCrop(const uint8_t* rgba, int pw, int x, int y, int w, int h, uint32_t key_rgb, int low,
                               int high) {
  const int kr = int(key_rgb >> 16 & 0xFF), kg = int(key_rgb >> 8 & 0xFF), kb = int(key_rgb & 0xFF);
  std::vector<int> distances(size_t(w) * h);
  for (int row = 0; row < h; ++row) {
    for (int col = 0; col < w; ++col) {
      const uint8_t* p = &rgba[(size_t(y + row) * pw + size_t(x + col)) * 4];
      distances[size_t(row) * w + col] = std::abs(p[0] - kr) + std::abs(p[1] - kg) + std::abs(p[2] - kb);
    }
  }
  const std::vector<uint8_t> outside = OutsideOf(distances, w, h, std::min(low, 8));
  std::vector<uint8_t> out(size_t(w) * h * 4);
  for (int row = 0; row < h; ++row) {
    for (int col = 0; col < w; ++col) {
      const uint8_t* p = &rgba[(size_t(y + row) * pw + size_t(x + col)) * 4];
      uint8_t* q = &out[(size_t(row) * w + size_t(col)) * 4];
      // Soft over the 3x3 round it, so the edge has no steps.
      int solid = 0, count = 0;
      for (int b = std::max(row - 1, 0); b <= std::min(row + 1, h - 1); ++b) {
        for (int a = std::max(col - 1, 0); a <= std::min(col + 1, w - 1); ++a, ++count) solid += !outside[size_t(b) * w + a];
      }
      const int alpha = solid * 255 / count;
      q[0] = p[0];
      q[1] = p[1];
      q[2] = p[2];
      q[3] = uint8_t(alpha);
    }
  }
  return out;
}

ImTextureID LoadTextureKeyed(const std::filesystem::path& path, int x, int y, int w, int h, uint32_t key_rgb,
                             int low, int high) {
  if (g_no_game_art || path.empty() || w <= 0 || h <= 0 || high <= low) return ImTextureID{};
  const auto now = std::chrono::steady_clock::now();
#ifdef _WIN32
  const std::wstring id = path.wstring() + L"|" + std::to_wstring(x) + L"," + std::to_wstring(y) + L"," +
                          std::to_wstring(w) + L"," + std::to_wstring(h) + L"," + std::to_wstring(key_rgb);
  auto [it, added] = g_textures.try_emplace(id);
  Entry& e = it->second;
  if (!e.view && (added || now - e.tried > std::chrono::seconds(10)) && g_device && Wic()) {
    e.tried = now;
    IWICBitmapDecoder* decoder = nullptr;
    UINT pw = 0, ph = 0;
    std::vector<uint8_t> rgba;
    std::error_code ec;
    if (std::filesystem::exists(path, ec) &&
        SUCCEEDED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                   &decoder)) &&
        PixelsFrom(decoder, pw, ph, rgba) && UINT(x + w) <= pw && UINT(y + h) <= ph && x >= 0 && y >= 0) {
      e.view = TextureOf(KeyedCrop(rgba.data(), int(pw), x, y, w, h, key_rgb, low, high), UINT(w), UINT(h));
    }
    if (decoder) decoder->Release();
  }
  return e.view ? reinterpret_cast<ImTextureID>(e.view) : ImTextureID{};
#else
  const std::string id = PathUtf8(path) + "|" + std::to_string(x) + "," + std::to_string(y) + "," +
                         std::to_string(w) + "," + std::to_string(h) + "," + std::to_string(key_rgb);
  auto [it, added] = g_textures.try_emplace(id);
  Entry& e = it->second;
  if (!e.tex && (added || now - e.tried > std::chrono::seconds(10)) && g_gl_ready) {
    e.tried = now;
    int pw = 0, ph = 0;
    if (stbi_uc* rgba = DecodeRgba(path, pw, ph)) {
      if (x >= 0 && y >= 0 && x + w <= pw && y + h <= ph) {
        const std::vector<uint8_t> out = KeyedCrop(rgba, pw, x, y, w, h, key_rgb, low, high);
        e.tex = TextureOf(out.data(), w, h);
      }
      stbi_image_free(rgba);
    }
  }
  return e.tex ? ImTextureID(uintptr_t(e.tex)) : ImTextureID{};
#endif
}

ImTextureID LoadTextureRgba(const std::string& key, int w, int h, const std::vector<uint8_t>& rgba) {
  if (g_no_game_art || w <= 0 || h <= 0 || rgba.size() < size_t(w) * size_t(h) * 4) return ImTextureID{};
#ifdef _WIN32
  // Its own key space ("rgba:"), apart from the file paths.
  auto [it, added] = g_textures.try_emplace(L"rgba:" + std::wstring(key.begin(), key.end()));
  Entry& e = it->second;
  if (added && g_device) e.view = TextureOf(rgba, UINT(w), UINT(h));
  return e.view ? reinterpret_cast<ImTextureID>(e.view) : ImTextureID{};
#else
  auto [it, added] = g_textures.try_emplace("rgba:" + key);
  Entry& e = it->second;
  if (added && g_gl_ready) e.tex = TextureOf(rgba.data(), w, h);
  return e.tex ? ImTextureID(uintptr_t(e.tex)) : ImTextureID{};
#endif
}

ImTextureID LoadUiTexture(int resource_id) {
#ifdef _WIN32
  Entry& e = g_ui_textures[resource_id];
  // Built in: one try (once the device is there) is enough.
  if (!e.view && e.tried == std::chrono::steady_clock::time_point{} && g_device) {
    e.tried = std::chrono::steady_clock::now();
    e.view = DecodeResource(resource_id);
  }
  return e.view ? reinterpret_cast<ImTextureID>(e.view) : ImTextureID{};
#else
  Entry& e = g_ui_textures[resource_id];
  // Built in: one try (once the window is there) is enough.
  if (!e.tex && e.tried == std::chrono::steady_clock::time_point{} && g_gl_ready) {
    e.tried = std::chrono::steady_clock::now();
    for (const UiPicture* p = kUiPictures; p->id; ++p) {
      if (p->id != resource_id) continue;
      int w = 0, h = 0, channels = 0;
      if (stbi_uc* rgba = stbi_load_from_memory(p->begin, int(p->end - p->begin), &w, &h, &channels, 4)) {
        e.tex = TextureOf(rgba, w, h);
        stbi_image_free(rgba);
      }
    }
  }
  return e.tex ? ImTextureID(uintptr_t(e.tex)) : ImTextureID{};
#endif
}

void UseSmallVersions(ImDrawList* first) {
#ifdef _WIN32
  static ID3D11SamplerState* sampler = nullptr;
  if (!sampler && g_device) {
    D3D11_SAMPLER_DESC desc = {};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.MipLODBias = -0.4f;  // a little on the sharp side
    desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    desc.MaxLOD = D3D11_FLOAT32_MAX;
    g_device->CreateSamplerState(&desc, &sampler);
  }
  if (!sampler) return;
  first->AddCallback([](const ImDrawList*, const ImDrawCmd*) {
    ID3D11DeviceContext* context = nullptr;
    g_device->GetImmediateContext(&context);
    if (context) {
      context->PSSetSamplers(0, 1, &sampler);
      context->Release();
    }
  }, nullptr);
#else
  (void)first;
#endif
}

void DrawRoundPicture(ImDrawList* dl, ImTextureID texture, ImVec2 c, float radius, ImU32 tint) {
  const float in = g_square.contains(uint64_t(texture)) ? skylanders::portal::kSquarePictureInset : 0.0f;
  dl->AddImageRounded(texture, {c.x - radius, c.y - radius}, {c.x + radius, c.y + radius}, {in, in}, {1 - in, 1 - in},
                      tint, radius);
}

void DropUnusedTextures() {
  constexpr size_t kKeep = 160;
  if (g_textures.size() <= kKeep) return;
  const auto now = std::chrono::steady_clock::now();
  for (auto it = g_textures.begin(); it != g_textures.end();) {
    Entry& e = it->second;
    if (e.used == std::chrono::steady_clock::time_point{} || now - e.used < std::chrono::seconds(10)) {
      ++it;
      continue;
    }
#ifdef _WIN32
    if (e.view) e.view->Release();
#else
    if (e.tex) glDeleteTextures(1, &e.tex);
#endif
    it = g_textures.erase(it);
  }
}

void DropChangedTextures() {
  for (auto it = g_textures.begin(); it != g_textures.end();) {
    Entry& e = it->second;
    std::error_code ec;
    if (e.used == std::chrono::steady_clock::time_point{} ||
        (std::filesystem::last_write_time(std::filesystem::path(it->first), ec) == e.written && !ec)) {
      ++it;
      continue;
    }
#ifdef _WIN32
    if (e.view) e.view->Release();
#else
    if (e.tex) glDeleteTextures(1, &e.tex);
#endif
    it = g_textures.erase(it);
  }
}

void ReleaseTextures() {
#ifdef _WIN32
  for (auto& [path, e] : g_textures) {
    if (e.view) e.view->Release();
  }
  g_textures.clear();
  for (auto& [id, e] : g_ui_textures) {
    if (e.view) e.view->Release();
  }
  g_ui_textures.clear();
  if (g_wic) g_wic->Release();
  g_wic = nullptr;
#else
  for (auto& [path, e] : g_textures) {
    if (e.tex) glDeleteTextures(1, &e.tex);
  }
  g_textures.clear();
  for (auto& [id, e] : g_ui_textures) {
    if (e.tex) glDeleteTextures(1, &e.tex);
  }
  g_ui_textures.clear();
#endif
}

}  // namespace coreoflight
