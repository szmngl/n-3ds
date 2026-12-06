// Collision segments (Segment_Linear / Segment_Circular in the original) and the segment grid.
#pragma once
#include <vector>
#include "nmath.h"

struct Segment {
    bool circular = false;
    bool doubleSided = false;  // Segment_Linear_DoubleSided (doors): never backfacing
    bool enabled = true;       // doors switch their segment on/off
    V2 p0, p1, pc;             // pc = circle centre for circular segments
    double minx, miny, maxx, maxy;

    static Segment linear(double x0, double y0, double x1, double y1);
    static Segment circle(double cx, double cy, double x0, double y0, double x1, double y1);

    void closestPoint(const V2& p, V2& cp) const;
    // Returns true when p lies on the solid (back) side.
    bool closestPointIsBackfacing(const V2& p, V2& cp) const;
};

class SegGrid {
  public:
    static const int COLS = 33, ROWS = 25;
    static constexpr double CELL = 24;
    void clear() { for (auto& c : cells) c.clear(); }
    void add(int cx, int cy, int segIndex) { cells[cy * COLS + cx].push_back(segIndex); }
    // indices of segments in all cells overlapped by the region
    void gather(double x0, double y0, double x1, double y1, std::vector<int>& out) const;
    std::vector<Segment> segs;

  private:
    std::vector<int> cells[COLS * ROWS];
};

// Returns sign (+1 front, -1 back, 0 nothing found); cp receives the closest point.
int closestPointSigned(const SegGrid& g, const V2& pos, double r, V2& cp);
