#include "segments.h"
#include <algorithm>

Segment Segment::linear(double x0, double y0, double x1, double y1) {
    Segment s;
    s.p0 = V2(x0, y0); s.p1 = V2(x1, y1);
    s.minx = std::min(x0, x1); s.maxx = std::max(x0, x1);
    s.miny = std::min(y0, y1); s.maxy = std::max(y0, y1);
    return s;
}

Segment Segment::circle(double cx, double cy, double x0, double y0, double x1, double y1) {
    Segment s = linear(x0, y0, x1, y1);
    s.circular = true;
    s.pc = V2(cx, cy);
    return s;
}

// Port of Segment_Linear.GetClosestPoint_IsBackfacing / Segment_Circular.GetClosestPoint_IsBackfacing
bool Segment::closestPointIsBackfacing(const V2& p, V2& cp) const {
    if (!circular) {
        double dx = p1.x - p0.x, dy = p1.y - p0.y;
        double rx = p.x - p0.x, ry = p.y - p0.y;
        double t = dx * rx + dy * ry, l2 = dx * dx + dy * dy;
        if (t <= 0) cp = p0;
        else if (t >= l2) cp = p1;
        else { double u = t / l2; cp = V2(p0.x + u * dx, p0.y + u * dy); }
        if (doubleSided) return false;
        return (rx * -dy + ry * dx) < 0;
    }
    double ax = p0.x - pc.x, ay = p0.y - pc.y;
    double bx = p1.x - pc.x, by = p1.y - pc.y;
    double qx = p.x - pc.x, qy = p.y - pc.y;
    double c0 = qx * -ay + qy * ax;
    double c1 = qx * -by + qy * bx;
    double ex = p1.x - p0.x, ey = p1.y - p0.y;
    double e0 = ex * -ay + ey * ax;
    double e1 = ex * -by + ey * bx;
    bool out0 = (c0 * e0) <= 0;
    bool out1 = (c1 * e1) >= 0;
    int which = -1;
    if (out0) {
        if (out1) {
            if ((qx * ex + qy * ey) <= 0) { cp = p0; which = 0; }
            else { cp = p1; which = 1; }
        } else { cp = p0; which = 0; }
    } else if (out1) {
        cp = p1; which = 1;
    } else {
        double rad = std::sqrt(ax * ax + ay * ay);
        double ql = std::sqrt(qx * qx + qy * qy);
        cp = V2(pc.x + qx / ql * rad, pc.y + qy / ql * rad);
    }
    double fx = cp.x - p.x, fy = cp.y - p.y;
    if (which < 0) return (fx * -ey + fy * ex) > 0;
    double nx = which == 1 ? bx : ax, ny = which == 1 ? by : ay;
    if ((nx * -ey + ny * ex) < 0) { nx = -nx; ny = -ny; }
    return (fx * nx + fy * ny) > 0;
}

void Segment::closestPoint(const V2& p, V2& cp) const { closestPointIsBackfacing(p, cp); }

void SegGrid::gather(double x0, double y0, double x1, double y1, std::vector<int>& out) const {
    out.clear();
    int cx0 = std::max(0, (int)std::floor(x0 / CELL)), cy0 = std::max(0, (int)std::floor(y0 / CELL));
    int cx1 = std::min(COLS - 1, (int)std::floor(x1 / CELL)), cy1 = std::min(ROWS - 1, (int)std::floor(y1 / CELL));
    for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx)
            for (int s : cells[cy * COLS + cx])
                if (segs[s].enabled) out.push_back(s);
}

// colutils.GetSingleClosestPoint_Signed: front faces get a 0.1 bias so they win ties.
int closestPointSigned(const SegGrid& g, const V2& pos, double r, V2& cp) {
    static std::vector<int> list;
    g.gather(pos.x - r, pos.y - r, pos.x + r, pos.y + r, list);
    int sign = 0;
    double best = 99999999;
    V2 c;
    for (int i : list) {
        bool back = g.segs[i].closestPointIsBackfacing(pos, c);
        double dx = c.x - pos.x, dy = c.y - pos.y;
        double d = dx * dx + dy * dy;
        if (!back) d -= 0.1;
        if (d < best) {
            cp = c;
            best = d;
            sign = back ? -1 : 1;
        }
    }
    return sign;
}
