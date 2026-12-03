#pragma once
#include <stdint.h>
#include <math.h>

// Original compact 5x7 font. Lowercase is displayed as uppercase; unknown printable
// characters use '?'. Each row is five bits, most-significant bit on the left.
namespace textfx {
inline uint8_t row(char c, int y) {
  static const uint8_t glyphs[][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},
    {14,17,1,2,4,0,4}, // ?
    {4,4,4,4,4,0,4},   // !
    {0,0,0,0,0,0,4},   // .
    {0,0,4,0,4,0,0},   // :
    {0,0,0,31,0,0,0},  // -
    {0,4,4,31,4,4,0},  // +
    {2,4,8,8,8,4,2},   // (
    {8,4,2,2,2,4,8},   // )
    {0,0,0,0,4,4,8},   // ,
    {1,2,2,4,8,8,16},  // /
    {0,0,0,0,0,0,31},  // _
    {4,4,8,0,0,0,0}    // '
  };
  if (y < 0 || y >= 7 || c == ' ') return 0;
  if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
  if (c >= 'A' && c <= 'Z') return glyphs[c - 'A'][y];
  if (c >= '0' && c <= '9') return glyphs[26 + c - '0'][y];
  const char* punctuation = "?!.:-+(),/_'";
  for (int i = 0; punctuation[i]; ++i) if (c == punctuation[i]) return glyphs[36+i][y];
  return glyphs[36][y];
}
inline bool lit(const char* text, int length, int x, int y) {
  if (x < 0 || x >= length * 6 || y < 0 || y >= 7 || x % 6 == 5) return false;
  return row(text[x / 6], y) & (1 << (4 - x % 6));
}
inline float coverage(const char* text, int length, int x, int y, float left, bool antialias) {
  float source = x - left;
  int ix = (int)floorf(source);
  if (!antialias) return lit(text, length, (int)floorf(source + 0.5f), y) ? 1 : 0;
  float fraction = source - ix;
  return (lit(text, length, ix, y) ? 1 - fraction : 0) +
         (lit(text, length, ix + 1, y) ? fraction : 0);
}
}
