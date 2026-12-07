// N's own vector art, rendered once at startup (swf::Movie) and packed into GPU texture atlases.
#pragma once
#include <citro2d.h>
#include <map>
#include <vector>
#include "../../src/swf.h"

namespace gfx {

struct Sprite {
    C2D_Image img;
    float ox = 0, oy = 0;  // origin inside the image, in baked pixels
    float w = 0, h = 0;    // baked size
    float bake = 1;        // pixels per world pixel used when baking
    bool ok = false;
};

// Bakes `frame` of symbol `name` at `scale` (art pixels -> texture pixels). Cached.
const Sprite* get(const char* name, int frame, float scale = 1.0f);
int frames(const char* name);
int label(const char* name, const char* lbl);  // 0-based frame of a label, -1 if missing

bool init(swf::Movie* movie);  // false if graphics are unavailable (fallback drawing is used)
bool available();
void bakeAll(void (*progress)(float));  // pre-bake what the game needs (shows a progress callback)

// Draw with the origin at screen (x, y). `scale` maps baked pixels to screen pixels.
void draw(const Sprite* s, float x, float y, float scale, float angle = 0, bool flipX = false, const C2D_ImageTint* tint = nullptr);
// Flash-style placement: scaleX/scaleY (either may be negative) applied before the rotation.
void drawAffine(const Sprite* s, float x, float y, float scale, float sx, float sy, float angle, const C2D_ImageTint* tint = nullptr);
// Position (art pixels) of a named child instance in a frame (e.g. the ninja's "shoulder" marker)
bool marker(const char* name, int frame, const char* instance, float& x, float& y);
}
