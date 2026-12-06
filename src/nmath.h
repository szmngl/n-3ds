// Small vector helpers shared by the N simulation. Coordinates follow Flash: +x right, +y down.
#pragma once
#include <cmath>

struct V2 {
    double x, y;
    V2() : x(0), y(0) {}
    V2(double x_, double y_) : x(x_), y(y_) {}
    V2 operator+(const V2& o) const { return V2(x + o.x, y + o.y); }
    V2 operator-(const V2& o) const { return V2(x - o.x, y - o.y); }
    V2 operator*(double s) const { return V2(x * s, y * s); }
    double dot(const V2& o) const { return x * o.x + y * o.y; }
    double len() const { return std::sqrt(x * x + y * y); }
    V2 perp() const { return V2(-y, x); }
};

inline bool overlapCircles(const V2& a, double ra, const V2& b, double rb) {
    double dx = a.x - b.x, dy = a.y - b.y, r = ra + rb;
    return dx * dx + dy * dy < r * r;
}
