#include "heading.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>

#include "game_font.h"
#include "textures.h"

namespace coreoflight {
namespace {

#include "heading_letters.inc"

constexpr float kGap = 5.5f, kSpace = 26.0f;  // between letters, a word's space, in units (a letter is 100 high)

// The letters of `text` as places in kHeadingLetters, -1 for a space; empty when one is missing.
std::vector<int> LettersOf(std::string_view text) {
  std::vector<int> out;
  for (size_t i = 0; i < text.size(); ++i) {
    int code = static_cast<unsigned char>(text[i]);
    if (code == 0xC3 && i + 1 < text.size()) {  // the Latin letters of two bytes, small to capital
      code = 0xC0 + (static_cast<unsigned char>(text[++i]) & 0x3F);
      if (code == 0xDF) {  // a sharp s
        out.insert(out.end(), 2, 'S');
        continue;
      }
      if (code >= 0xE0) code -= 0x20;
    } else if (code < 0x80) {
      code = std::toupper(code);
    }
    out.push_back(code);
  }
  for (int& code : out) {
    if (code == ' ') {
      code = -1;
      continue;
    }
    const auto at = std::find_if(std::begin(kHeadingLetters), std::end(kHeadingLetters), [&](const int(&l)[9]) { return l[0] == code; });
    if (at == std::end(kHeadingLetters)) return {};
    code = int(at - std::begin(kHeadingLetters));
  }
  return out;
}

float WidthOf(const std::vector<int>& letters) {
  float w = 0;
  for (const int l : letters) w += l < 0 ? kSpace - kGap : float(kHeadingLetters[l][1]) + kGap;
  return std::max(w - kGap, 0.0f);
}

ImU32 Mix(ImU32 a, ImU32 b, float t) {
  ImU32 out = 0;
  for (int s = 0; s < 32; s += 8) {
    const float x = float((a >> s) & 255), y = float((b >> s) & 255);
    out |= ImU32(x + (y - x) * t + 0.5f) << s;
  }
  return out;
}
ImU32 Faded(ImU32 col, float alpha) {
  return (col & 0x00FFFFFF) | (ImU32(float(col >> 24) * std::clamp(alpha, 0.0f, 1.0f) + 0.5f) << 24);
}

// In a game's font (game_font.h): as large as looks the same next to block letters, the capitals in the middle of `size`.
constexpr float kGameSize = 1.36f;

void DrawGameHeading(ImDrawList* dl, ImFont* font, ImVec2 top, float size, std::string_view text, const HeadingInk& ink, float alpha,
                     float arch) {
  const float high = size * kGameSize, cap = (kGameCapBottom - kGameCapTop) * high, half = std::max(HeadingWidth(size, text) * 0.5f, 1.0f);
  const float y = top.y + (size - cap) * 0.5f - kGameCapTop * high, cap_top = y + kGameCapTop * high;
  const auto arched = [&](ImVec2 p) {  // the ends stand lower
    const float off = (p.x - top.x) / half;
    return ImVec2{p.x, p.y + arch * size * off * off};
  };
  // A dark rim with a shadow under it, then the letters.
  std::vector<ImDrawVert> letters;
  for (int k = 0; k < 10; ++k) {
    const float angle = float(k) * 0.7853982f, rim = k < 8 ? high * 0.045f : 0.0f;
    const ImVec2 at{top.x - half + std::cos(angle) * rim, y + std::sin(angle) * rim + (k == 8 ? high * 0.1f : 0.0f)};
    const int first = dl->VtxBuffer.Size;
    dl->AddText(font, high, at, Faded(IM_COL32(11, 13, 28, 255), alpha), text.data(), text.data() + text.size());
    if (k == 9) letters.assign(dl->VtxBuffer.begin() + first, dl->VtxBuffer.end());
    for (int v = first; v < dl->VtxBuffer.Size; ++v) {
      dl->VtxBuffer[v].pos = arched(dl->VtxBuffer[v].pos);
      if (k == 9) dl->VtxBuffer[v].col = 0;  // drawn again below, in its colours
    }
  }
  // Each letter in bands from colour to colour, 0 the capitals' top and 1 their bottom.
  const std::pair<float, ImU32> stops[] = {{-1.0f, ink.top},   {0.0f, ink.top},   {0.3f, ink.upper}, {0.55f, ink.middle},
                                           {0.8f, ink.lower},  {1.0f, ink.bottom}, {2.0f, ink.bottom}};
  for (size_t l = 0; l + 4 <= letters.size(); l += 4) {
    const ImDrawVert &from = letters[l], &to = letters[l + 2];  // top left, bottom right
    for (size_t i = 0; i + 1 < std::size(stops); ++i) {
      const float upper = cap_top + stops[i].first * cap, lower = cap_top + stops[i + 1].first * cap;
      const float y0 = std::max(upper, from.pos.y), y1 = std::min(lower, to.pos.y);
      if (y0 >= y1) continue;
      dl->PrimReserve(6, 4);
      const unsigned base = dl->_VtxCurrentIdx;
      for (const float at : {y0, y1}) {
        const float v = from.uv.y + (to.uv.y - from.uv.y) * (at - from.pos.y) / (to.pos.y - from.pos.y);
        const ImU32 col = Faded(Mix(stops[i].second, stops[i + 1].second, (at - upper) / (lower - upper)), alpha);
        dl->PrimWriteVtx(arched({from.pos.x, at}), {from.uv.x, v}, col);
        dl->PrimWriteVtx(arched({to.pos.x, at}), {to.uv.x, v}, col);
      }
      for (const unsigned c : {0u, 1u, 3u, 0u, 3u, 2u}) dl->PrimWriteIdx(ImDrawIdx(base + c));
    }
  }
}

}  // namespace

const HeadingInk kHeadingLight = {IM_COL32(255, 253, 240, 255), IM_COL32(255, 242, 180, 255), IM_COL32(255, 206, 62, 255),
                                  IM_COL32(251, 154, 28, 255), IM_COL32(232, 101, 15, 255)};

HeadingInk HeadingInkOf(ImU32 bright, ImU32 dark) {
  const ImU32 white = IM_COL32(255, 255, 255, 255);
  return {Mix(bright, white, 0.88f), Mix(bright, white, 0.55f), bright, Mix(bright, dark, 0.32f), Mix(bright, dark, 0.58f)};
}

float HeadingWidth(float size, std::string_view text) {
  if (ImFont* font = GameHeadingFont()) {
    return font->CalcTextSizeA(size * kGameSize, FLT_MAX, 0.0f, text.data(), text.data() + text.size()).x;
  }
  if (!LoadUiTexture(kUiHeading)) return 0;
  return WidthOf(LettersOf(text)) * size / 100.0f;
}

bool DrawHeading(ImDrawList* dl, ImVec2 top, float size, std::string_view text, const HeadingInk& ink, float alpha, float arch) {
  if (ImFont* font = GameHeadingFont()) {
    if (alpha > 0) DrawGameHeading(dl, font, top, size, text, ink, alpha, arch);
    return true;
  }
  const ImTextureID picture = LoadUiTexture(kUiHeading);
  const std::vector<int> letters = LettersOf(text);
  if (!picture || letters.empty()) return false;
  if (alpha <= 0) return true;
  const float unit = size / 100.0f, half = std::max(WidthOf(letters) * unit * 0.5f, 1.0f);
  // Where the colours change, over a letter's height, with the cell's margins outside.
  constexpr float kRows[] = {-kHeadingPad, 0, 30, 55, 80, 100, 100 + kHeadingPad};
  const ImU32 face[] = {ink.top, ink.top, ink.upper, ink.middle, ink.lower, ink.bottom, ink.bottom};
  constexpr int kRowCount = 7, kColumns = 5;
  const ImU32 line = Mix(ink.upper, IM_COL32(255, 255, 255, 255), 0.45f), shadow = IM_COL32(11, 13, 28, 255);
  dl->PushTexture(picture);
  for (int layer = 0; layer < 3; ++layer) {  // every shadow first, so none lies on the letter before it
    float x = top.x - half;
    for (const int l : letters) {
      if (l < 0) {
        x += (kSpace - kGap) * unit;
        continue;
      }
      const int* letter = kHeadingLetters[l];
      const float x0 = x - kHeadingPad * unit, w = (float(letter[1]) + 2 * kHeadingPad) * unit;
      const float u0 = float(letter[3 + layer * 2]), v0 = float(letter[4 + layer * 2]);
      dl->PrimReserve((kRowCount - 1) * (kColumns - 1) * 6, kRowCount * kColumns);
      const unsigned base = dl->_VtxCurrentIdx;
      for (int r = 0; r < kRowCount; ++r) {
        for (int c = 0; c < kColumns; ++c) {
          const float across = float(c) / (kColumns - 1), px = x0 + w * across, off = (px - top.x) / half;
          const float down = (kRows[r] + kHeadingPad) / (100 + 2 * kHeadingPad);
          const ImVec2 uv{(u0 + across * float(letter[2])) / float(kHeadingPicture[0]), (v0 + down * float(kHeadingCell)) / float(kHeadingPicture[1])};
          dl->PrimWriteVtx({px, top.y + (kRows[r] + arch * 100 * off * off) * unit}, uv,
                           Faded(layer == 0 ? shadow : layer == 1 ? line : face[r], alpha));
        }
      }
      for (int r = 0; r + 1 < kRowCount; ++r) {
        for (int c = 0; c + 1 < kColumns; ++c) {
          const unsigned a = base + unsigned(r * kColumns + c), b = a + kColumns;
          for (const unsigned k : {a, a + 1, b + 1, a, b + 1, b}) dl->PrimWriteIdx(ImDrawIdx(k));
        }
      }
      x += (float(letter[1]) + kGap) * unit;
    }
  }
  dl->PopTexture();
  return true;
}

}  // namespace coreoflight
