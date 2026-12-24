#pragma once
#include "forecast.h"
#include "gfx.h"

// Weather symbol centered at (cx, cy), about 40 pixels wide at scale 1.
void draw_icon(Canvas& c, Weather w, bool day, double moon_phase, bool southern, float cx, float cy,
               float scale);
