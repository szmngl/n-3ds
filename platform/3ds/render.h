// citro2d drawing of the N world: tiles, entities, stick-figure ninja.
#pragma once
#include <citro2d.h>
#include "../../src/sim.h"

struct View {
    float camX = 0, camY = 0, zoom = 1;  // world point at screen (0,0) and scale
    float sx(double x) const { return (float)((x - camX) * zoom); }
    float sy(double y) const { return (float)((y - camY) * zoom); }
};

struct Ragdoll {
    bool active = false;
    // each limb is a rigid stick: centre, velocity, angle, spin, half length
    struct Part { V2 c, v; double ang, spin, half; V2 a() const; V2 b() const; } parts[6];
    int life = 0;
    void start(const Sim& s);
    void step(const Sim& s);
};

namespace render {
void init();
void animate(const Sim& s);  // advance N's sprite animations, once per displayed frame
void drawTiles(const Sim& s, const View& v, u32 tileColor, bool overview);
void drawEntities(const Sim& s, const View& v, bool overview);
void drawNinja(const Sim& s, const View& v, V2 pos, float animPhase, const Ragdoll& rag);
u32 rgb(int r, int g, int b);
}
