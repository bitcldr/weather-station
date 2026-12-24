#include "golden.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#include "gfx.h"

double golden_difference(const std::string& name, const uint16_t* frame) {
  constexpr int kHalf = 240;
  std::vector<uint8_t> now;
  for (int y = 0; y < kHalf; ++y)
    for (int x = 0; x < kHalf; ++x) {
      int s[3] = {2, 2, 2};
      for (int k = 0; k < 4; ++k) {
        const Rgb c = from_565(frame[(y * 2 + k / 2) * 480 + x * 2 + k % 2]);
        s[0] += c.r, s[1] += c.g, s[2] += c.b;
      }
      for (int v : s) now.push_back(uint8_t(v / 4));
    }
  if (const char* folder = std::getenv("FULL_SIZE_DIR")) {  // for people to look at
    std::ofstream out(std::string(folder) + "/" + name + ".ppm", std::ios::binary);
    out << "P6\n480 480\n255\n";
    for (int i = 0; i < 480 * 480; ++i) {
      const Rgb c = from_565(frame[i]);
      out.put(char(c.r)).put(char(c.g)).put(char(c.b));
    }
  }
  const std::string path = std::string(TEST_DIR "/golden/") + name + ".ppm";
  const std::string head = "P6\n240 240\n255\n";
  if (std::getenv("UPDATE_GOLDEN")) {
    std::ofstream(path, std::ios::binary) << head << std::string(now.begin(), now.end());
    return 0;
  }
  std::ifstream in(path, std::ios::binary);
  const std::string old{std::istreambuf_iterator<char>(in), {}};
  if (old.size() != head.size() + now.size()) return 1e9;
  double sum = 0;
  for (size_t i = 0; i < now.size(); ++i) sum += std::abs(int(now[i]) - int(uint8_t(old[head.size() + i])));
  return sum / double(now.size());
}
