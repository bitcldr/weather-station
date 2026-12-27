#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

#include "mixer.h"

// Encodes a loop as tools/make_sounds.py does: two passes, so that the state at the joint fits.
inline std::vector<uint8_t> encode_loop(const std::vector<int16_t>& pcm) {
  static const int kStep[89] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
      107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
      876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
      4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
      22385, 24623, 27086, 29794, 32767};
  static const int kMove[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  int value = 0, index = 0;
  std::vector<uint8_t> out;
  for (int pass = 0; pass < 2; ++pass) {
    out = {uint8_t(value), uint8_t(value >> 8), uint8_t(index), 0};
    int low = 0;
    for (size_t i = 0; i < pcm.size() / 2 * 2; ++i) {
      const int step = kStep[index];
      int d = pcm[i] - value;
      const int sign = d < 0 ? 8 : 0;
      d = std::abs(d);
      int code = 0, change = step >> 3;
      if (d >= step) code |= 4, d -= step, change += step;
      if (d >= step >> 1) code |= 2, d -= step >> 1, change += step >> 1;
      if (d >= step >> 2) code |= 1, change += step >> 2;
      value = std::clamp(value + (sign ? -change : change), -32768, 32767);
      index = std::clamp(index + kMove[code], 0, 88);
      code |= sign;
      if (i % 2) out.push_back(uint8_t(low | code << 4));
      else low = code;
    }
  }
  return out;
}
