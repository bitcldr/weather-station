#pragma once
#include <cstdint>
#include <string>

// Average difference per color channel between a 480x480 frame and tests/golden/<name>.ppm.
// The files hold half-size pictures. UPDATE_GOLDEN=1 writes them instead.
double golden_difference(const std::string& name, const uint16_t* frame);
