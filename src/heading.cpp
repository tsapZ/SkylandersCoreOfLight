#include "heading.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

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
    } else if ((code == 0xC4 || code == 0xC5) && i + 1 < text.size()) {  // the Polish letters, OE
      code = ((code & 0x1F) << 6) | (static_cast<unsigned char>(text[++i]) & 0x3F);
      // The capital stands before its small letter: at an odd place from U+0139 to 0148 and from 0179, else at an even one.
      const bool odd = (code >= 0x139 && code <= 0x148) || code >= 0x179;
      if ((code & 1) != int(odd)) --code;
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

}  // namespace

const HeadingInk kHeadingLight = {IM_COL32(255, 253, 240, 255), IM_COL32(255, 242, 180, 255), IM_COL32(255, 206, 62, 255),
                                  IM_COL32(251, 154, 28, 255), IM_COL32(232, 101, 15, 255)};

HeadingInk HeadingInkOf(ImU32 bright, ImU32 dark) {
  const ImU32 white = IM_COL32(255, 255, 255, 255);
  return {Mix(bright, white, 0.88f), Mix(bright, white, 0.55f), bright, Mix(bright, dark, 0.32f), Mix(bright, dark, 0.58f)};
}

float HeadingWidth(float size, std::string_view text) {
  if (!LoadUiTexture(kUiHeading)) return 0;
  return WidthOf(LettersOf(text)) * size / 100.0f;
}

bool DrawHeading(ImDrawList* dl, ImVec2 top, float size, std::string_view text, const HeadingInk& ink, float alpha, float arch) {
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
