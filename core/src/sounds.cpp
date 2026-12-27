#include "sounds.h"

#ifdef ESP_PLATFORM

// The build puts the files into the program and makes these names.
#define EMBEDDED(name)                                                      \
  extern "C" const uint8_t name##_start[] asm("_binary_" #name "_adpcm_start"); \
  extern "C" const uint8_t name##_end[] asm("_binary_" #name "_adpcm_end");
EMBEDDED(birds)
EMBEDDED(crickets)
EMBEDDED(cozy)
EMBEDDED(fireplace)
EMBEDDED(rain)
EMBEDDED(thunder)
#define CLIP(name) Clip{name##_start, size_t(name##_end - name##_start)}

#else

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static Clip read_file(const std::vector<uint8_t>& data) { return {data.data(), data.size()}; }
static std::vector<uint8_t> load(const std::string& name) {
  std::ifstream f(SOUND_DIR "/" + name + ".adpcm", std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
#define CLIP(name) []{ static const std::vector<uint8_t> data = load(#name); return read_file(data); }()

#endif

Clip sound_clip(Sound s) {
  switch (s) {
    case Sound::None: break;
    case Sound::Birds: return CLIP(birds);
    case Sound::Crickets: return CLIP(crickets);
    case Sound::Cozy: return CLIP(cozy);
    case Sound::Fireplace: return CLIP(fireplace);
    case Sound::Rain: return CLIP(rain);
    case Sound::Thunder: return CLIP(thunder);
  }
  return {nullptr, 0};
}
