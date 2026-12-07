// citro2d drawing of the N world: tiles, entities, stick-figure ninja.
#pragma once
#include <citro2d.h>
#include "../../src/sim.h"

struct View {
    float camX = 0, camY = 0, zoom = 1;  // world point at screen (0,0) and scale
    float sx(double x) const { return (float)((x - camX) * zoom); }
    float sy(double y) const { return (float)((y - camY) * zoom); }
};

namespace render {
void init();
void animate(Sim& s);         // advance N's sprite animations, once per displayed frame (also hands the
                              // ninja's current pose to the sim for the ragdoll)
void fxTick(Sim& s);          // per sim tick: spawn the tick's particle effects and advance the others
void fxClear();
void drawFx(const View& v, bool back);  // back = dust layer behind entities
void drawTiles(const Sim& s, const View& v, u32 tileColor, bool overview);
void drawEntities(const Sim& s, const View& v, bool overview);
void drawNinja(const Sim& s, const View& v, V2 pos, float animPhase);
u32 rgb(int r, int g, int b);
}
