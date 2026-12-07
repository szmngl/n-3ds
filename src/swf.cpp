#include "swf.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace swf {

// ------------------------------------------------------------------ math
Matrix Matrix::operator*(const Matrix& o) const {
    Matrix r;
    r.a = a * o.a + c * o.b;
    r.b = b * o.a + d * o.b;
    r.c = a * o.c + c * o.d;
    r.d = b * o.c + d * o.d;
    r.tx = a * o.tx + c * o.ty + tx;
    r.ty = b * o.tx + d * o.ty + ty;
    return r;
}
Matrix Matrix::rotate(float rad) {
    Matrix m;
    m.a = std::cos(rad); m.b = std::sin(rad); m.c = -m.b; m.d = m.a;
    return m;
}
static Matrix invert(const Matrix& m) {
    float det = m.a * m.d - m.b * m.c;
    Matrix r;
    if (std::fabs(det) < 1e-12f) { r.a = r.d = 0; return r; }
    r.a = m.d / det; r.b = -m.b / det; r.c = -m.c / det; r.d = m.a / det;
    r.tx = -(r.a * m.tx + r.c * m.ty);
    r.ty = -(r.b * m.tx + r.d * m.ty);
    return r;
}
CXForm CXForm::operator*(const CXForm& o) const {
    CXForm r;
    r.mr = mr * o.mr; r.mg = mg * o.mg; r.mb = mb * o.mb; r.ma = ma * o.ma;
    r.ar = o.ar * mr + ar; r.ag = o.ag * mg + ag; r.ab = o.ab * mb + ab; r.aa = o.aa * ma + aa;
    return r;
}
void Rect::add(float x, float y) {
    if (empty) { x0 = x1 = x; y0 = y1 = y; empty = false; return; }
    x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
}
void Rect::add(const Rect& r) { if (!r.empty) { add(r.x0, r.y0); add(r.x1, r.y1); } }

// ------------------------------------------------------------------ bit reader
struct Bits {
    const uint8_t* p; size_t end, bit;
    Bits(const uint8_t* d, size_t start, size_t e) : p(d), end(e), bit(start * 8) {}
    uint32_t ub(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) {
            size_t by = bit >> 3;
            int b = by < end ? (p[by] >> (7 - (bit & 7))) & 1 : 0;
            v = (v << 1) | b;
            ++bit;
        }
        return v;
    }
    int32_t sb(int n) {
        if (n == 0) return 0;
        uint32_t v = ub(n);
        if (v & (1u << (n - 1))) v |= ~((1u << n) - 1);
        return (int32_t)v;
    }
    void align() { bit = (bit + 7) & ~(size_t)7; }
    size_t byte() { align(); return bit >> 3; }
    void seek(size_t by) { bit = by * 8; }
    uint8_t u8() {
        align();
        size_t by = bit >> 3;
        bit += 8;
        return by < end ? p[by] : 0;
    }
    uint16_t u16() { uint16_t a = u8(); return a | (u8() << 8); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
};

static Rect readRect(Bits& b) {
    int n = b.ub(5);
    Rect r;
    r.x0 = b.sb(n) / 20.f; r.x1 = b.sb(n) / 20.f; r.y0 = b.sb(n) / 20.f; r.y1 = b.sb(n) / 20.f;
    r.empty = false;
    b.align();
    return r;
}
static Matrix readMatrix(Bits& b) {
    Matrix m;
    b.align();
    if (b.ub(1)) { int n = b.ub(5); m.a = b.sb(n) / 65536.f; m.d = b.sb(n) / 65536.f; }
    if (b.ub(1)) { int n = b.ub(5); m.b = b.sb(n) / 65536.f; m.c = b.sb(n) / 65536.f; }
    int n = b.ub(5);
    m.tx = b.sb(n) / 20.f; m.ty = b.sb(n) / 20.f;
    b.align();
    return m;
}
static CXForm readCXForm(Bits& b, bool alpha) {
    CXForm c;
    b.align();
    int hasAdd = b.ub(1), hasMult = b.ub(1), n = b.ub(4);
    if (hasMult) { c.mr = b.sb(n) / 256.f; c.mg = b.sb(n) / 256.f; c.mb = b.sb(n) / 256.f; if (alpha) c.ma = b.sb(n) / 256.f; }
    if (hasAdd) { c.ar = (float)b.sb(n); c.ag = (float)b.sb(n); c.ab = (float)b.sb(n); if (alpha) c.aa = (float)b.sb(n); }
    b.align();
    return c;
}

// ------------------------------------------------------------------ shapes
struct Stop { float t; float c[4]; };
struct Fill {
    int type = 0;  // 0 solid, 0x10 linear, 0x12/0x13 radial, 0x40+ bitmap (not drawn)
    float c[4] = {0, 0, 0, 0};
    Matrix gm;
    std::vector<Stop> stops;
};
struct Line { float width = 1; float c[4] = {0, 0, 0, 1}; bool hasFill = false; Fill fill; };
struct Seg { float x0, y0, x1, y1; int f0, f1, line; };
struct Movie::Shape {
    std::vector<Fill> fills;  // index 0 unused (style 0 = none); layers append
    std::vector<Line> lines;
    std::vector<std::vector<Seg>> layers;
    Rect bounds;
};

static void readColor(Bits& b, float* c, bool alpha) {
    c[0] = b.u8() / 255.f; c[1] = b.u8() / 255.f; c[2] = b.u8() / 255.f; c[3] = alpha ? b.u8() / 255.f : 1.f;
}

static Fill readFill(Bits& b, int ver) {
    Fill f;
    f.type = b.u8();
    if (f.type == 0) readColor(b, f.c, ver >= 3);
    else if (f.type == 0x10 || f.type == 0x12 || f.type == 0x13) {
        f.gm = readMatrix(b);
        f.gm.a /= 20; f.gm.b /= 20; f.gm.c /= 20; f.gm.d /= 20;
        int hdr = b.u8(), n = hdr & 15;
        for (int i = 0; i < n; ++i) {
            Stop s; s.t = b.u8() / 255.f; readColor(b, s.c, ver >= 3); f.stops.push_back(s);
        }
        if (f.type == 0x13) b.u16();
        if (!f.stops.empty()) for (int k = 0; k < 4; ++k) f.c[k] = f.stops[0].c[k];
    } else if (f.type >= 0x40 && f.type <= 0x43) {
        b.u16(); readMatrix(b);
    }
    return f;
}

static void readStyles(Bits& b, int ver, std::vector<Fill>& fills, std::vector<Line>& lines, int& fillBase, int& lineBase) {
    fillBase = (int)fills.size() - 1;
    lineBase = (int)lines.size() - 1;
    int n = b.u8();
    if (n == 0xFF && ver >= 2) n = b.u16();
    for (int i = 0; i < n; ++i) fills.push_back(readFill(b, ver));
    n = b.u8();
    if (n == 0xFF && ver >= 2) n = b.u16();
    for (int i = 0; i < n; ++i) {
        Line l;
        l.width = b.u16() / 20.f;
        if (ver >= 4) {
            int startCap = b.ub(2); (void)startCap;
            int join = b.ub(2);
            int hasFill = b.ub(1);
            b.ub(5); b.ub(1); b.ub(2);  // noH/noV/pixelHint/reserved, noClose, endCap
            b.align();
            if (join == 2) b.u16();
            if (hasFill) { l.hasFill = true; l.fill = readFill(b, ver); for (int k = 0; k < 4; ++k) l.c[k] = l.fill.c[k]; }
            else readColor(b, l.c, true);
        } else readColor(b, l.c, ver >= 3);
        lines.push_back(l);
    }
}

// Shape records -> line segments (curves flattened). Coordinates in pixels.
struct Rec { bool edge; bool curve; float cx, cy, ax, ay; bool move; float mx, my; int f0, f1, line; bool newStyles; };

static void parseRecords(Bits& b, int ver, std::vector<Rec>& out, std::vector<Fill>* fills, std::vector<Line>* lines, int* fb, int* lb, bool morphEnd) {
    int nf = b.ub(4), nl = b.ub(4);
    for (;;) {
        Rec r = {};
        r.f0 = r.f1 = r.line = -1;
        if (b.ub(1)) {  // edge
            r.edge = true;
            if (b.ub(1)) {  // straight
                int n = b.ub(4) + 2;
                float dx = 0, dy = 0;
                if (b.ub(1)) { dx = (float)b.sb(n); dy = (float)b.sb(n); }
                else if (b.ub(1)) dy = (float)b.sb(n);
                else dx = (float)b.sb(n);
                r.curve = false; r.ax = dx / 20; r.ay = dy / 20;
            } else {
                int n = b.ub(4) + 2;
                r.curve = true;
                r.cx = b.sb(n) / 20.f; r.cy = b.sb(n) / 20.f; r.ax = b.sb(n) / 20.f; r.ay = b.sb(n) / 20.f;
            }
            out.push_back(r);
            continue;
        }
        int newStyles = b.ub(1), lineS = b.ub(1), fill1 = b.ub(1), fill0 = b.ub(1), moveTo = b.ub(1);
        if (!newStyles && !lineS && !fill1 && !fill0 && !moveTo) break;
        if (moveTo) { int n = b.ub(5); r.move = true; r.mx = b.sb(n) / 20.f; r.my = b.sb(n) / 20.f; }
        int raw0 = fill0 ? (int)b.ub(nf) : -1, raw1 = fill1 ? (int)b.ub(nf) : -1, rawL = lineS ? (int)b.ub(nl) : -1;
        if (newStyles && ver >= 2 && fills && !morphEnd) {
            b.align();
            readStyles(b, ver, *fills, *lines, *fb, *lb);  // indices in this record refer to the new styles
            r.newStyles = true;
            nf = b.ub(4); nl = b.ub(4);
        }
        int fbase = fb ? *fb : 0, lbase = lb ? *lb : 0;
        // style index 0 means "none"
        if (raw0 >= 0) r.f0 = raw0 ? raw0 + fbase : 0;
        if (raw1 >= 0) r.f1 = raw1 ? raw1 + fbase : 0;
        if (rawL >= 0) r.line = rawL ? rawL + lbase : 0;
        r.edge = false;
        out.push_back(r);
    }
    (void)morphEnd;
}

static void flatten(std::vector<Rec>& recs, Movie::Shape& s, const std::vector<Rec>* endRecs, float ratio) {
    // walk records keeping pen position and current styles; optional morph interpolation
    float x = 0, y = 0;
    int f0 = 0, f1 = 0, ln = 0;
    if (s.layers.empty()) s.layers.emplace_back();
    size_t ei = 0;
    float ex = 0, ey = 0;  // pen for end shape
    auto lerp = [&](float a, float b) { return a + (b - a) * ratio; };
    for (const Rec& r : recs) {
        if (!r.edge) {
            if (r.newStyles) { s.layers.emplace_back(); f0 = f1 = ln = 0; }
            if (r.f0 >= 0) f0 = r.f0;
            if (r.f1 >= 0) f1 = r.f1;
            if (r.line >= 0) ln = r.line;
            if (endRecs) {
                if (ei < endRecs->size() && !(*endRecs)[ei].edge) {
                    const Rec& e = (*endRecs)[ei++];
                    if (e.move) { ex = e.mx; ey = e.my; }
                }
            }
            if (r.move) { x = r.mx; y = r.my; }
            continue;
        }
        // edge
        float scx, scy, sax, say;  // start-shape control / anchor deltas
        if (r.curve) { scx = r.cx; scy = r.cy; sax = r.ax; say = r.ay; }
        else { scx = r.ax / 2; scy = r.ay / 2; sax = r.ax - scx; say = r.ay - scy; }
        float px0 = x, py0 = y, ctlx = x + scx, ctly = y + scy, ax = ctlx + sax, ay = ctly + say;
        bool curve = r.curve;
        if (endRecs) {
            while (ei < endRecs->size() && !(*endRecs)[ei].edge) {
                const Rec& e = (*endRecs)[ei++];
                if (e.move) { ex = e.mx; ey = e.my; }
            }
            if (ei < endRecs->size()) {
                const Rec& e = (*endRecs)[ei++];
                float ecx, ecy, eax, eay;
                if (e.curve) { ecx = e.cx; ecy = e.cy; eax = e.ax; eay = e.ay; }
                else { ecx = e.ax / 2; ecy = e.ay / 2; eax = e.ax - ecx; eay = e.ay - ecy; }
                float e0x = ex, e0y = ey, ecx2 = ex + ecx, ecy2 = ey + ecy, eax2 = ecx2 + eax, eay2 = ecy2 + eay;
                px0 = lerp(x, e0x); py0 = lerp(y, e0y);
                ctlx = lerp(x + scx, ecx2); ctly = lerp(y + scy, ecy2);
                float nax = lerp(x + scx + sax, eax2), nay = lerp(y + scy + say, eay2);
                ex = eax2; ey = eay2;
                x = x + scx + sax; y = y + scy + say;
                ax = nax; ay = nay;
                curve = curve || e.curve;
            } else {
                x = ax; y = ay;
            }
        } else {
            x = ax; y = ay;
        }
        std::vector<Seg>& L = s.layers.back();
        if (!curve) {
            L.push_back({px0, py0, ax, ay, f0, f1, ln});
        } else {
            const int N = 8;
            float lx = px0, ly = py0;
            for (int i = 1; i <= N; ++i) {
                float t = i / (float)N, u = 1 - t;
                float qx = u * u * px0 + 2 * u * t * ctlx + t * t * ax;
                float qy = u * u * py0 + 2 * u * t * ctly + t * t * ay;
                L.push_back({lx, ly, qx, qy, f0, f1, ln});
                lx = qx; ly = qy;
            }
        }
        s.bounds.add(px0, py0); s.bounds.add(ax, ay); s.bounds.add(ctlx, ctly);
    }
}

// ------------------------------------------------------------------ raster
class Raster {
  public:
    static const int SS = 4;
    int w, h;
    std::vector<float> px;  // premultiplied rgba
    std::vector<uint8_t> cov;
    Raster(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 4, 0.f), cov((size_t)w_ * h_, 0) {}

    struct E { float x0, y0, x1, y1; int dir; };
    // nonzero-winding coverage of a set of directed edges into cov[] (0..16)
    void coverage(const std::vector<E>& edges) {
        std::fill(cov.begin(), cov.end(), 0);
        if (edges.empty()) return;
        float miny = 1e9f, maxy = -1e9f;
        for (auto& e : edges) { miny = std::min(miny, std::min(e.y0, e.y1)); maxy = std::max(maxy, std::max(e.y0, e.y1)); }
        int sy0 = std::max(0, (int)std::floor(miny * SS)), sy1 = std::min(h * SS - 1, (int)std::ceil(maxy * SS));
        std::vector<std::pair<float, int>> xs;
        for (int sy = sy0; sy <= sy1; ++sy) {
            float yc = (sy + 0.5f) / SS;
            xs.clear();
            for (auto& e : edges) {
                float ya = e.y0, yb = e.y1;
                if ((yc >= ya && yc < yb) || (yc >= yb && yc < ya)) {
                    float t = (yc - ya) / (yb - ya);
                    xs.push_back({e.x0 + t * (e.x1 - e.x0), e.dir});
                }
            }
            if (xs.size() < 2) continue;
            std::sort(xs.begin(), xs.end());
            int wind = 0;
            uint8_t* row = &cov[(size_t)(sy / SS) * w];
            for (size_t i = 0; i + 1 < xs.size(); ++i) {
                wind += xs[i].second;
                if (wind == 0) continue;
                float xa = xs[i].first, xb = xs[i + 1].first;
                int s0 = std::max(0, (int)std::ceil(xa * SS - 0.5f)), s1 = std::min(w * SS, (int)std::ceil(xb * SS - 0.5f));
                for (int s = s0; s < s1; ++s) row[s / SS]++;
            }
        }
    }
    void paintSolid(const float* c) {
        for (size_t i = 0; i < cov.size(); ++i) {
            if (!cov[i]) continue;
            float a = c[3] * cov[i] / (float)(SS * SS);
            float* d = &px[i * 4];
            d[0] = c[0] * a + d[0] * (1 - a); d[1] = c[1] * a + d[1] * (1 - a);
            d[2] = c[2] * a + d[2] * (1 - a); d[3] = a + d[3] * (1 - a);
        }
    }
    void paintGradient(const Fill& f, const Matrix& toGrad, const CXForm& cx) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                size_t i = (size_t)y * w + x;
                if (!cov[i]) continue;
                float gx, gy;
                toGrad.apply(x + 0.5f, y + 0.5f, gx, gy);
                float t = f.type == 0x10 ? (gx + 16384) / 32768 : std::sqrt(gx * gx + gy * gy) / 16384;
                t = std::min(1.f, std::max(0.f, t));
                float c[4];
                const std::vector<Stop>& st = f.stops;
                if (t <= st.front().t) memcpy(c, st.front().c, sizeof c);
                else if (t >= st.back().t) memcpy(c, st.back().c, sizeof c);
                else {
                    for (size_t k = 0; k + 1 < st.size(); ++k)
                        if (t <= st[k + 1].t) {
                            float u = (t - st[k].t) / std::max(1e-6f, st[k + 1].t - st[k].t);
                            for (int j = 0; j < 4; ++j) c[j] = st[k].c[j] + (st[k + 1].c[j] - st[k].c[j]) * u;
                            break;
                        }
                }
                applyCx(c, cx);
                float a = c[3] * cov[i] / (float)(SS * SS);
                float* d = &px[i * 4];
                d[0] = c[0] * a + d[0] * (1 - a); d[1] = c[1] * a + d[1] * (1 - a);
                d[2] = c[2] * a + d[2] * (1 - a); d[3] = a + d[3] * (1 - a);
            }
    }
    static void applyCx(float* c, const CXForm& cx) {
        c[0] = std::min(1.f, std::max(0.f, c[0] * cx.mr + cx.ar / 255.f));
        c[1] = std::min(1.f, std::max(0.f, c[1] * cx.mg + cx.ag / 255.f));
        c[2] = std::min(1.f, std::max(0.f, c[2] * cx.mb + cx.ab / 255.f));
        c[3] = std::min(1.f, std::max(0.f, c[3] * cx.ma + cx.aa / 255.f));
    }
};

static void addPoly(std::vector<Raster::E>& out, const float* xy, int n) {
    float area = 0;
    for (int i = 0; i < n; ++i) { int j = (i + 1) % n; area += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1]; }
    int s = area >= 0 ? 1 : -1;
    for (int i = 0; i < n; ++i) {
        int j = (i + 1) % n;
        float x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * j], y1 = xy[2 * j + 1];
        if (y0 == y1) continue;
        out.push_back({x0, y0, x1, y1, (y1 > y0 ? 1 : -1) * s});
    }
}

static void drawShape(Raster& r, const Movie::Shape& s, const Matrix& m, const CXForm& cx) {
    float scale = std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    std::vector<Raster::E> edges;
    Matrix toPx = m;
    for (const auto& layer : s.layers) {
        // fills
        int maxFill = 0;
        for (auto& sg : layer) maxFill = std::max(maxFill, std::max(sg.f0, sg.f1));
        for (int f = 1; f <= maxFill && f < (int)s.fills.size(); ++f) {
            edges.clear();
            for (auto& sg : layer) {
                if (sg.f0 != f && sg.f1 != f) continue;
                if (sg.f0 == f && sg.f1 == f) continue;
                float x0, y0, x1, y1;
                toPx.apply(sg.x0, sg.y0, x0, y0);
                toPx.apply(sg.x1, sg.y1, x1, y1);
                if (y0 == y1) continue;
                int dir = y1 > y0 ? 1 : -1;
                if (sg.f0 == f) dir = -dir;
                edges.push_back({x0, y0, x1, y1, dir});
            }
            if (edges.empty()) continue;
            const Fill& fl = s.fills[f];
            if (fl.type >= 0x40) continue;
            r.coverage(edges);
            if ((fl.type == 0x10 || fl.type == 0x12 || fl.type == 0x13) && !fl.stops.empty()) {
                r.paintGradient(fl, invert(toPx * fl.gm), cx);
            } else {
                float c[4] = {fl.c[0], fl.c[1], fl.c[2], fl.c[3]};
                Raster::applyCx(c, cx);
                r.paintSolid(c);
            }
        }
        // strokes: union of quads + round joins per line style
        int maxLine = 0;
        for (auto& sg : layer) maxLine = std::max(maxLine, sg.line);
        for (int l = 1; l <= maxLine && l < (int)s.lines.size(); ++l) {
            edges.clear();
            float wpx = s.lines[l].width * scale;
            float hw = std::max(1.0f, wpx) / 2;
            float thin = wpx < 1.0f ? std::max(0.25f, wpx) : 1.0f;  // sub-pixel lines: 1px but fainter, like Flash
            for (auto& sg : layer) {
                if (sg.line != l) continue;
                float x0, y0, x1, y1;
                toPx.apply(sg.x0, sg.y0, x0, y0);
                toPx.apply(sg.x1, sg.y1, x1, y1);
                float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
                if (len > 1e-4f) {
                    float nx = -dy / len * hw, ny = dx / len * hw;
                    float q[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
                    addPoly(edges, q, 4);
                }
                float cpts[16];
                for (int k = 0; k < 8; ++k) {
                    float a = k * 3.14159265f / 4;
                    cpts[2 * k] = x1 + std::cos(a) * hw; cpts[2 * k + 1] = y1 + std::sin(a) * hw;
                }
                addPoly(edges, cpts, 8);
                for (int k = 0; k < 8; ++k) {
                    float a = k * 3.14159265f / 4;
                    cpts[2 * k] = x0 + std::cos(a) * hw; cpts[2 * k + 1] = y0 + std::sin(a) * hw;
                }
                addPoly(edges, cpts, 8);
            }
            if (edges.empty()) continue;
            r.coverage(edges);
            float c[4] = {s.lines[l].c[0], s.lines[l].c[1], s.lines[l].c[2], s.lines[l].c[3]};
            Raster::applyCx(c, cx);
            c[3] *= thin;
            r.paintSolid(c);
        }
    }
}

// ------------------------------------------------------------------ movie
bool Movie::load(std::vector<uint8_t>&& bytes) {
    data.swap(bytes);
    if (data.size() < 30 || data[0] != 'F' || data[1] != 'W' || data[2] != 'S') return false;
    Bits b(data.data(), 8, data.size());
    readRect(b);
    size_t p = b.byte();
    frameRate = (data[p] / 256.f) + data[p + 1];
    p += 4;
    while (p + 2 <= data.size()) {
        int hdr = data[p] | (data[p + 1] << 8);
        int code = hdr >> 6;
        size_t len = hdr & 63;
        p += 2;
        if (len == 63) { len = data[p] | (data[p + 1] << 8) | (data[p + 2] << 16) | ((size_t)data[p + 3] << 24); p += 4; }
        if (p + len > data.size()) break;
        if (code == 0) break;
        switch (code) {
            case 2: case 22: case 32: case 83: case 46: case 84: case 39:
                chars[data[p] | (data[p + 1] << 8)] = Tag{code, p, len};
                break;
            case 76: {
                size_t q = p;
                int n = data[q] | (data[q + 1] << 8);
                q += 2;
                for (int i = 0; i < n && q < p + len; ++i) {
                    int id = data[q] | (data[q + 1] << 8);
                    q += 2;
                    std::string name((const char*)&data[q]);
                    q += name.size() + 1;
                    symbols[name] = id;
                }
                break;
            }
            default: break;
        }
        p += len;
    }
    return !chars.empty();
}

int Movie::symbol(const std::string& n) const {
    auto it = symbols.find(n);
    return it == symbols.end() ? -1 : it->second;
}

Movie::Timeline* Movie::timeline(int id) {
    auto it = timelines.find(id);
    if (it != timelines.end()) return &it->second;
    auto c = chars.find(id);
    if (c == chars.end() || c->second.code != 39) return nullptr;
    Timeline& tl = timelines[id];
    size_t p = c->second.off + 4, end = c->second.off + c->second.len;
    std::map<int, Placement> dl;
    std::map<int, int> startFrame;
    while (p + 2 <= end) {
        int hdr = data[p] | (data[p + 1] << 8);
        int code = hdr >> 6;
        size_t len = hdr & 63;
        p += 2;
        if (len == 63) { len = data[p] | (data[p + 1] << 8) | (data[p + 2] << 16) | ((size_t)data[p + 3] << 24); p += 4; }
        if (code == 0) break;
        Bits b(data.data(), p, p + len);
        if (code == 26 || code == 70) {
            int flags = b.u8(), flags2 = code == 70 ? b.u8() : 0;
            int depth = b.u16();
            if (code == 70 && ((flags2 & 0x08) || ((flags2 & 0x10) && (flags & 0x02)))) {
                while (b.u8() != 0) {}
            }
            bool move = flags & 0x01;
            Placement pl;
            if (move && dl.count(depth)) pl = dl[depth];
            pl.depth = depth;
            if (flags & 0x02) {
                int cid = b.u16();
                if (!move || pl.charId != cid) startFrame[depth] = (int)tl.frames.size();
                pl.charId = cid;
                if (!move) { pl.m = Matrix(); pl.cx = CXForm(); pl.hasCx = false; pl.ratio = 0; pl.clipDepth = 0; pl.name.clear(); }
            }
            if (flags & 0x04) pl.m = readMatrix(b);
            if (flags & 0x08) { pl.cx = readCXForm(b, true); pl.hasCx = true; }
            if (flags & 0x10) pl.ratio = b.u16();
            if (flags & 0x20) { int c; while ((c = b.u8()) != 0) pl.name.push_back((char)c); }
            if (flags & 0x40) pl.clipDepth = b.u16();
            dl[depth] = pl;
        } else if (code == 28) {
            dl.erase(b.u16());
        } else if (code == 5) {
            b.u16();
            dl.erase(b.u16());
        } else if (code == 43) {
            tl.labels.push_back({(int)tl.frames.size(), std::string((const char*)&data[p])});
        } else if (code == 1) {
            std::vector<Placement> f;
            for (auto& kv : dl) {
                Placement q = kv.second;
                q.ratio = q.ratio | 0;  // keep
                // remember when the child appeared so nested clips can advance (stored in clipDepth's high bits is ugly;
                // nested animation is approximated as frame 0)
                f.push_back(q);
            }
            tl.frames.push_back(f);
        }
        p += len;
    }
    if (tl.frames.empty()) tl.frames.emplace_back();
    return &tl;
}

int Movie::frameCount(int id) const {
    auto* self = const_cast<Movie*>(this);
    Timeline* t = self->timeline(id);
    return t ? (int)t->frames.size() : 1;
}

int Movie::labelFrame(int id, const std::string& label) const {
    auto* self = const_cast<Movie*>(this);
    Timeline* t = self->timeline(id);
    if (!t) return -1;
    for (auto& l : t->labels)
        if (l.second == label) return l.first;
    return -1;
}

const std::vector<std::pair<int, std::string>>* Movie::labels(int id) const {
    auto* self = const_cast<Movie*>(this);
    Timeline* t = self->timeline(id);
    return t ? &t->labels : nullptr;
}

const std::vector<Placement>& Movie::displayList(int id, int frame) {
    static const std::vector<Placement> none;
    Timeline* t = timeline(id);
    if (!t || t->frames.empty()) return none;
    frame = std::max(0, std::min(frame, (int)t->frames.size() - 1));
    return t->frames[frame];
}

Movie::Shape* Movie::shape(int id, int ratio) {
    auto c = chars.find(id);
    if (c == chars.end()) return nullptr;
    int code = c->second.code;
    bool morph = code == 46 || code == 84;
    int key = morph ? (id << 16) ^ ratio : id << 16;
    auto it = shapes.find(key);
    if (it != shapes.end()) return it->second;
    Shape* s = new Shape();
    shapes[key] = s;
    size_t off = c->second.off, end = off + c->second.len;
    Bits b(data.data(), off + 2, end);
    if (!morph) {
        int ver = code == 2 ? 1 : code == 22 ? 2 : code == 32 ? 3 : 4;
        readRect(b);
        if (ver == 4) { readRect(b); b.u8(); }
        s->fills.emplace_back();
        s->lines.emplace_back();
        int fb = 0, lb = 0;
        readStyles(b, ver, s->fills, s->lines, fb, lb);
        fb = 0; lb = 0;  // first style array: indices are direct
        std::vector<Rec> recs;
        b.align();
        parseRecords(b, ver, recs, &s->fills, &s->lines, &fb, &lb, false);
        flatten(recs, *s, nullptr, 0);
        return s;
    }
    // morph shape
    float t = ratio / 65535.f;
    readRect(b); readRect(b);
    if (code == 84) { readRect(b); readRect(b); b.u8(); }
    uint32_t endOff = b.u32();
    size_t endEdges = b.byte() + endOff;
    auto lerp = [&](float a, float e) { return a + (e - a) * t; };
    s->fills.emplace_back();
    s->lines.emplace_back();
    int nFill = b.u8();
    if (nFill == 0xFF) nFill = b.u16();
    for (int i = 0; i < nFill; ++i) {
        Fill f;
        f.type = b.u8();
        if (f.type == 0) {
            float c0[4], c1[4];
            readColor(b, c0, true); readColor(b, c1, true);
            for (int k = 0; k < 4; ++k) f.c[k] = lerp(c0[k], c1[k]);
        } else if (f.type == 0x10 || f.type == 0x12 || f.type == 0x13) {
            Matrix m0 = readMatrix(b), m1 = readMatrix(b);
            f.gm.a = lerp(m0.a, m1.a) / 20; f.gm.b = lerp(m0.b, m1.b) / 20; f.gm.c = lerp(m0.c, m1.c) / 20; f.gm.d = lerp(m0.d, m1.d) / 20;
            f.gm.tx = lerp(m0.tx, m1.tx); f.gm.ty = lerp(m0.ty, m1.ty);
            int n = b.u8() & 15;
            for (int k = 0; k < n; ++k) {
                float r0 = b.u8() / 255.f, c0[4]; readColor(b, c0, true);
                float r1 = b.u8() / 255.f, c1[4]; readColor(b, c1, true);
                Stop st; st.t = lerp(r0, r1);
                for (int j = 0; j < 4; ++j) st.c[j] = lerp(c0[j], c1[j]);
                f.stops.push_back(st);
            }
            if (f.type == 0x13) { b.u16(); b.u16(); }
            if (!f.stops.empty()) for (int k = 0; k < 4; ++k) f.c[k] = f.stops[0].c[k];
        } else if (f.type >= 0x40) {
            b.u16(); readMatrix(b); readMatrix(b);
        }
        s->fills.push_back(f);
    }
    int nLine = b.u8();
    if (nLine == 0xFF) nLine = b.u16();
    for (int i = 0; i < nLine; ++i) {
        Line l;
        float w0 = b.u16() / 20.f, w1 = b.u16() / 20.f;
        l.width = lerp(w0, w1);
        if (code == 84) {
            b.ub(2); int join = b.ub(2); int hasFill = b.ub(1); b.ub(5); b.ub(1); b.ub(2); b.align();
            if (join == 2) b.u16();
            if (hasFill) { b.u8(); float c0[4], c1[4]; readColor(b, c0, true); readColor(b, c1, true); for (int k = 0; k < 4; ++k) l.c[k] = lerp(c0[k], c1[k]); }
            else { float c0[4], c1[4]; readColor(b, c0, true); readColor(b, c1, true); for (int k = 0; k < 4; ++k) l.c[k] = lerp(c0[k], c1[k]); }
        } else {
            float c0[4], c1[4];
            readColor(b, c0, true); readColor(b, c1, true);
            for (int k = 0; k < 4; ++k) l.c[k] = lerp(c0[k], c1[k]);
        }
        s->lines.push_back(l);
    }
    std::vector<Rec> startRecs, endRecs;
    b.align();
    int fb = 0, lb = 0;
    parseRecords(b, 3, startRecs, nullptr, nullptr, &fb, &lb, false);
    Bits e(data.data(), endEdges, end);
    parseRecords(e, 3, endRecs, nullptr, nullptr, nullptr, nullptr, true);
    flatten(startRecs, *s, &endRecs, t);
    return s;
}

void Movie::collectBounds(Rect& out, int id, int frame, const Matrix& m, int ratio, int lvl) {
    if (lvl > 12) return;
    auto c = chars.find(id);
    if (c == chars.end()) return;
    if (c->second.code == 39) {
        for (const Placement& p : displayList(id, frame)) {
            if (p.clipDepth) continue;
            collectBounds(out, p.charId, 0, m * p.m, p.ratio, lvl + 1);
        }
        return;
    }
    Shape* s = shape(id, ratio);
    if (!s || s->bounds.empty) return;
    float maxW = 0;
    for (auto& l : s->lines) maxW = std::max(maxW, l.width);
    float pad = maxW / 2 * std::sqrt(std::fabs(m.a * m.d - m.b * m.c)) + 0.5f;
    float xs[4] = {s->bounds.x0, s->bounds.x1, s->bounds.x0, s->bounds.x1};
    float ys[4] = {s->bounds.y0, s->bounds.y0, s->bounds.y1, s->bounds.y1};
    for (int i = 0; i < 4; ++i) {
        float x, y;
        m.apply(xs[i], ys[i], x, y);
        out.add(x - pad, y - pad);
        out.add(x + pad, y + pad);
    }
}

Rect Movie::bounds(int id, int frame, const Matrix& m) {
    Rect r;
    collectBounds(r, id, frame, m, 0, 0);
    return r;
}

void Movie::draw(Raster& r, int id, int frame, const Matrix& m, const CXForm& cx, int ratio, int lvl) {
    if (lvl > 12) return;
    auto c = chars.find(id);
    if (c == chars.end()) return;
    if (c->second.code == 39) {
        for (const Placement& p : displayList(id, frame)) {
            if (p.clipDepth) continue;  // masks are not supported: skip the mask shape itself
            draw(r, p.charId, 0, m * p.m, p.hasCx ? cx * p.cx : cx, p.ratio, lvl + 1);
        }
        return;
    }
    Shape* s = shape(id, ratio);
    if (s) drawShape(r, *s, m, cx);
}

Image Movie::render(int id, int frame, const Matrix& m, const CXForm& cx, int pad) {
    Image img;
    Rect b = bounds(id, frame, m);
    if (b.empty) { img.w = img.h = 1; img.rgba.assign(4, 0); return img; }
    int x0 = (int)std::floor(b.x0) - pad, y0 = (int)std::floor(b.y0) - pad;
    int x1 = (int)std::ceil(b.x1) + pad, y1 = (int)std::ceil(b.y1) + pad;
    img.w = std::max(1, x1 - x0);
    img.h = std::max(1, y1 - y0);
    img.originX = (float)-x0;
    img.originY = (float)-y0;
    Raster r(img.w, img.h);
    draw(r, id, frame, Matrix::translate((float)-x0, (float)-y0) * m, cx, 0, 0);
    img.rgba.resize((size_t)img.w * img.h * 4);
    for (size_t i = 0; i < (size_t)img.w * img.h; ++i) {
        float a = r.px[i * 4 + 3];
        for (int k = 0; k < 3; ++k) {
            float v = a > 0 ? r.px[i * 4 + k] / a : 0;
            img.rgba[i * 4 + k] = (uint8_t)std::min(255.f, std::max(0.f, v * 255.f + 0.5f));
        }
        img.rgba[i * 4 + 3] = (uint8_t)std::min(255.f, a * 255.f + 0.5f);
    }
    return img;
}

}  // namespace swf
