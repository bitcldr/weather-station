#pragma once
#include "soundscape.h"

namespace device {

// Fades to this sound. The speaker and its task start with the first real sound.
void speaker_play(SoundChoice c);
void speaker_volume(int level);  // 1 to 5

}  // namespace device
