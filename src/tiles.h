// N tile shapes (tiles.tiletypes / tiles.tiledefs in the original).
#pragma once
#include <cstdint>
#include "segments.h"

namespace tiles {
enum {
    EMPTY = 0, FULL = 1, HALF_TOP, HALF_RIGHT, HALF_BOTTOM, HALF_LEFT,
    MED_PP = 6, MED_NP, MED_NN, MED_PN,
    CONVEX_PP = 10, CONVEX_NP, CONVEX_NN, CONVEX_PN,
    CONCAVE_PP = 14, CONCAVE_NP, CONCAVE_NN, CONCAVE_PN,
    SMALL_22_PP = 18, SMALL_22_NP, SMALL_22_NN, SMALL_22_PN,
    LARGE_22_PP = 22, LARGE_22_NP, LARGE_22_NN, LARGE_22_PN,
    SMALL_67_PP = 26, SMALL_67_NP, SMALL_67_NN, SMALL_67_PN,
    LARGE_67_PP = 30, LARGE_67_NP, LARGE_67_NN, LARGE_67_PN,
    NUM = 34
};

// Surface archetype in unit cell coordinates [-1,1]; centre only used when circular.
struct Arch {
    bool present = false, circular = false;
    double x0, y0, x1, y1, cx, cy;
};
const Arch& arch(int type);

// Is the unit-cell point (x,y) inside the solid part of a tile?
bool solidAt(int type, double x, double y);

// World: 33x25 cells of 24px; level tiles fill the inner 31x23, border is solid.
static const int W = 33, H = 25;
void buildSegments(const uint8_t* worldTiles /* W*H */, SegGrid& grid);
}
