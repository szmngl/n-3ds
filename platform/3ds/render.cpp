#include "render.h"
#include <cmath>
#include <vector>
#include "../../src/entities.h"
#include "../../src/enemies.h"
#include "art.inc"

namespace render {

u32 rgb(int r, int g, int b) { return C2D_Color32(r, g, b, 255); }

struct Tri { float x0, y0, x1, y1, x2, y2; };
static std::vector<Tri> shapes[tiles::NUM];

// Solid part of each tile type as triangles in unit cell coordinates [-1,1].
static void buildShape(int t) {
    std::vector<Tri>& out = shapes[t];
    if (t == tiles::EMPTY) return;
    if (t == tiles::FULL) {
        out.push_back({-1, -1, 1, -1, 1, 1});
        out.push_back({-1, -1, 1, 1, -1, 1});
        return;
    }
    const tiles::Arch& a = tiles::arch(t);
    if (!a.circular) {
        // clip the square against the half-plane behind the surface (Sutherland-Hodgman)
        double dx = a.x1 - a.x0, dy = a.y1 - a.y0;
        auto inside = [&](double x, double y) { return ((x - a.x0) * -dy + (y - a.y0) * dx) <= 1e-9; };
        double sq[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        std::vector<std::pair<double, double>> poly;
        for (int i = 0; i < 4; ++i) {
            double* p = sq[i]; double* q = sq[(i + 1) % 4];
            bool ip = inside(p[0], p[1]), iq = inside(q[0], q[1]);
            if (ip) poly.push_back({p[0], p[1]});
            if (ip != iq) {
                double fp = (p[0] - a.x0) * -dy + (p[1] - a.y0) * dx;
                double fq = (q[0] - a.x0) * -dy + (q[1] - a.y0) * dx;
                double u = fp / (fp - fq);
                poly.push_back({p[0] + (q[0] - p[0]) * u, p[1] + (q[1] - p[1]) * u});
            }
        }
        for (size_t i = 1; i + 1 < poly.size(); ++i)
            out.push_back({(float)poly[0].first, (float)poly[0].second, (float)poly[i].first, (float)poly[i].second,
                           (float)poly[i + 1].first, (float)poly[i + 1].second});
        return;
    }
    // quarter circle: convex = disc quadrant around the centre corner, concave = square minus disc
    double a0 = std::atan2(a.y0 - a.cy, a.x0 - a.cx), a1 = std::atan2(a.y1 - a.cy, a.x1 - a.cx);
    double da = a1 - a0;
    while (da > M_PI) da -= 2 * M_PI;
    while (da < -M_PI) da += 2 * M_PI;
    const int N = 8;  // concave: the fan from the far corner covers the sliver exactly
    bool convex = tiles::solidAt(t, a.cx * 0.9, a.cy * 0.9);
    float fx = convex ? (float)a.cx : (float)-a.cx, fy = convex ? (float)a.cy : (float)-a.cy;
    for (int i = 0; i < N; ++i) {
        double t0 = a0 + da * i / N, t1 = a0 + da * (i + 1) / N;
        out.push_back({fx, fy, (float)(a.cx + 2 * std::cos(t0)), (float)(a.cy + 2 * std::sin(t0)),
                       (float)(a.cx + 2 * std::cos(t1)), (float)(a.cy + 2 * std::sin(t1))});
    }
}

void init() {
    for (int t = 0; t < tiles::NUM; ++t) buildShape(t);
}

static void rect(const View& v, double x, double y, double w, double h, u32 c) {
    C2D_DrawRectSolid(v.sx(x), v.sy(y), 0.5f, (float)(w * v.zoom), (float)(h * v.zoom), c);
}
static void line(const View& v, double x0, double y0, double x1, double y1, float th, u32 c) {
    C2D_DrawLine(v.sx(x0), v.sy(y0), c, v.sx(x1), v.sy(y1), c, th, 0.5f);
}
static void circle(const View& v, double x, double y, double r, u32 c) {
    C2D_DrawCircleSolid(v.sx(x), v.sy(y), 0.5f, (float)(r * v.zoom), c);
}

void drawTiles(const Sim& s, const View& v, u32 c, bool overview) {
    (void)overview;
    // Tiles are drawn as exact solid shapes (N's tile colour): the tile art's outline overhangs
    // the cells and separate tile images leave filtering seams on the 3DS.
    const int W = tiles::W, H = tiles::H;
    float vw = 400 / v.zoom, vh = 240 / v.zoom;
    int cx0 = std::max(0, (int)(v.camX / 24) - 1), cy0 = std::max(0, (int)(v.camY / 24) - 1);
    int cx1 = std::min(W - 1, (int)((v.camX + vw) / 24) + 1), cy1 = std::min(H - 1, (int)((v.camY + vh) / 24) + 1);
    for (int y = cy0; y <= cy1; ++y) {
        int x = cx0;
        while (x <= cx1) {
            int t = s.world[y * W + x];
            if (t == tiles::FULL) {  // merge runs of full tiles into one rectangle
                int x2 = x;
                while (x2 + 1 <= cx1 && s.world[y * W + x2 + 1] == tiles::FULL) ++x2;
                rect(v, x * 24.0, y * 24.0, (x2 - x + 1) * 24.0, 24.0, c);
                x = x2 + 1;
                continue;
            }
            if (t != tiles::EMPTY && t < tiles::NUM) {
                double ox = x * 24.0 + 12, oy = y * 24.0 + 12;
                for (const Tri& tr : shapes[t])
                    C2D_DrawTriangle(v.sx(ox + tr.x0 * 12), v.sy(oy + tr.y0 * 12), c, v.sx(ox + tr.x1 * 12), v.sy(oy + tr.y1 * 12), c,
                                     v.sx(ox + tr.x2 * 12), v.sy(oy + tr.y2 * 12), c, 0.5f);
            }
            ++x;
        }
    }
}

static void drone(const View& v, const Drone& d, u32 body, u32 eye) {
    circle(v, d.pos.x, d.pos.y, d.r, body);
    circle(v, d.pos.x, d.pos.y, d.r * 0.7, rgb(40, 40, 50));
    double a = d.gfxorn;
    circle(v, d.pos.x + std::cos(a) * d.r * 0.45, d.pos.y + std::sin(a) * d.r * 0.45, d.r * 0.3, eye);
}

void drawEntities(const Sim& s, const View& v, bool overview) {
    if (gfx::available()) { artEntities(s, v, overview); return; }
    const u32 dark = rgb(50, 50, 60);
    for (auto& up : s.ents) {
        const Entity* e = up.get();
        switch (e->type) {
            case E_GOLD: {
                if (static_cast<const Gold*>(e)->collected) break;
                rect(v, e->pos.x - 3.5, e->pos.y - 3.5, 7, 7, rgb(150, 120, 20));
                rect(v, e->pos.x - 2.5, e->pos.y - 2.5, 5, 5, rgb(240, 205, 60));
                break;
            }
            case E_MINE: {
                if (static_cast<const Mine*>(e)->exploded) break;
                circle(v, e->pos.x, e->pos.y, 4, rgb(30, 30, 30));
                circle(v, e->pos.x, e->pos.y, 2, rgb(210, 40, 40));
                break;
            }
            case E_EXIT_DOOR: {
                bool open = static_cast<const ExitDoor*>(e)->open;
                rect(v, e->pos.x - 12, e->pos.y - 12, 24, 24, dark);
                rect(v, e->pos.x - 9, e->pos.y - 9, 18, 18, open ? rgb(250, 250, 250) : rgb(110, 110, 125));
                break;
            }
            case E_EXIT_SWITCH: {
                bool used = !e->inGrid;
                rect(v, e->pos.x - 6, e->pos.y - 4, 12, 8, dark);
                rect(v, e->pos.x - 4, e->pos.y - 2, 8, 4, used ? rgb(110, 110, 125) : rgb(250, 250, 250));
                break;
            }
            case E_DOOR_REGULAR: case E_DOOR_LOCKED: case E_DOOR_TRAP: {
                const Door* d = static_cast<const Door*>(e);
                u32 col = d->kind == E_DOOR_REGULAR ? rgb(70, 70, 85) : d->kind == E_DOOR_LOCKED ? rgb(60, 90, 160) : rgb(160, 60, 60);
                if (!d->open) {
                    if (d->vertical) rect(v, d->doorPos.x - 2, d->doorPos.y - 12, 4, 24, col);
                    else rect(v, d->doorPos.x - 12, d->doorPos.y - 2, 24, 4, col);
                } else if (!overview) {
                    if (d->vertical) rect(v, d->doorPos.x - 1, d->doorPos.y - 12, 2, 3, col), rect(v, d->doorPos.x - 1, d->doorPos.y + 9, 2, 3, col);
                    else rect(v, d->doorPos.x - 12, d->doorPos.y - 1, 3, 2, col), rect(v, d->doorPos.x + 9, d->doorPos.y - 1, 3, 2, col);
                }
                if (d->kind != E_DOOR_REGULAR && d->inGrid) {
                    rect(v, d->pos.x - 4, d->pos.y - 4, 8, 8, dark);
                    rect(v, d->pos.x - 2.5, d->pos.y - 2.5, 5, 5, col);
                }
                break;
            }
            case E_ONEWAY: {
                const Oneway* o = static_cast<const Oneway*>(e);
                V2 t(-o->n.y * 12, o->n.x * 12);
                line(v, o->pos.x - t.x, o->pos.y - t.y, o->pos.x + t.x, o->pos.y + t.y, 3 * v.zoom, rgb(90, 90, 105));
                line(v, o->pos.x - t.x - o->n.x * 3, o->pos.y - t.y - o->n.y * 3, o->pos.x + t.x - o->n.x * 3, o->pos.y + t.y - o->n.y * 3, 1.5f * v.zoom, rgb(150, 150, 165));
                break;
            }
            case E_LAUNCHPAD: {
                const Launchpad* l = static_cast<const Launchpad*>(e);
                V2 t(-l->n.y * 7, l->n.x * 7);
                line(v, l->pos.x - t.x, l->pos.y - t.y, l->pos.x + t.x, l->pos.y + t.y, 4 * v.zoom, rgb(90, 160, 90));
                line(v, l->pos.x, l->pos.y, l->pos.x + l->n.x * 5, l->pos.y + l->n.y * 5, 2 * v.zoom, rgb(90, 160, 90));
                break;
            }
            case E_BOUNCEBLOCK: {
                const BounceBlock* b = static_cast<const BounceBlock*>(e);
                rect(v, b->pos.x - b->r, b->pos.y - b->r, b->r * 2, b->r * 2, rgb(70, 110, 160));
                rect(v, b->pos.x - b->r + 2, b->pos.y - b->r + 2, b->r * 2 - 4, b->r * 2 - 4, rgb(130, 170, 220));
                break;
            }
            case E_THWOMP: {
                const Thwomp* t = static_cast<const Thwomp*>(e);
                rect(v, t->pos.x - t->r, t->pos.y - t->r, t->r * 2, t->r * 2, rgb(45, 55, 110));
                // electrified face
                if (t->horizontal) rect(v, t->pos.x + t->falldir * t->r - (t->falldir > 0 ? 2 : 0), t->pos.y - t->r, 2, t->r * 2, rgb(120, 200, 255));
                else rect(v, t->pos.x - t->r, t->pos.y + t->falldir * t->r - (t->falldir > 0 ? 2 : 0), t->r * 2, 2, rgb(120, 200, 255));
                break;
            }
            case E_FLOORGUARD: {
                const FloorGuard* f = static_cast<const FloorGuard*>(e);
                rect(v, f->pos.x - 6, f->pos.y - 6, 12, 12, rgb(40, 40, 50));
                rect(v, f->pos.x - 4, f->pos.y - 3, 8, 3, f->state ? rgb(255, 80, 200) : rgb(160, 60, 140));
                break;
            }
            case E_ZAP: drone(v, *static_cast<const Drone*>(e), rgb(70, 80, 160), rgb(120, 200, 255)); break;
            case E_CHASER: {
                const ChaserDrone* c = static_cast<const ChaserDrone*>(e);
                drone(v, *c, rgb(70, 80, 160), c->chasing ? rgb(255, 80, 80) : rgb(255, 180, 80));
                break;
            }
            case E_LASER: {
                const LaserDrone* l = static_cast<const LaserDrone*>(e);
                if (l->fstate == ShooterDrone::PREFIRING) line(v, l->pos.x, l->pos.y, l->hit.x, l->hit.y, 1, C2D_Color32(255, 60, 60, 120));
                if (l->fstate == ShooterDrone::FIRING) line(v, l->pos.x, l->pos.y, l->hit.x, l->hit.y, 3 * v.zoom + 1, rgb(255, 40, 40));
                drone(v, *l, rgb(150, 40, 40), rgb(255, 120, 120));
                break;
            }
            case E_CHAINGUN: {
                const ChaingunDrone* c = static_cast<const ChaingunDrone*>(e);
                if (c->shotThisTick) line(v, c->pos.x, c->pos.y, c->hit.x, c->hit.y, 1.5f, rgb(255, 230, 120));
                drone(v, *c, rgb(60, 60, 60), rgb(255, 230, 120));
                break;
            }
            case E_ROCKET: {
                const RocketLauncher* r = static_cast<const RocketLauncher*>(e);
                circle(v, r->pos.x, r->pos.y, 6, rgb(40, 40, 50));
                circle(v, r->pos.x, r->pos.y, 3, r->rstate == RocketLauncher::PREFIRE ? rgb(255, 120, 0) : rgb(160, 60, 30));
                if (r->rstate == RocketLauncher::HOMING) {
                    line(v, r->rocketPos.x - r->rocketDir.x * 5, r->rocketPos.y - r->rocketDir.y * 5, r->rocketPos.x + r->rocketDir.x * 3,
                         r->rocketPos.y + r->rocketDir.y * 3, 3 * v.zoom, rgb(200, 60, 20));
                }
                break;
            }
            case E_TURRET: {
                const Turret* t = static_cast<const Turret*>(e);
                circle(v, t->pos.x, t->pos.y, 6, rgb(40, 40, 50));
                circle(v, t->pos.x, t->pos.y, 3, t->tstate == Turret::IDLE ? rgb(90, 140, 140) : rgb(120, 255, 220));
                if (t->tstate != Turret::IDLE && !overview) circle(v, t->aim.x, t->aim.y, 2.5, C2D_Color32(255, 60, 60, 160));
                if (t->drawTimer > 0) line(v, t->pos.x, t->pos.y, t->hit.x, t->hit.y, 1.5f, rgb(255, 255, 200));
                break;
            }
            default: break;
        }
    }
}

}  // namespace render

// ---------------------------------------------------------------- ninja
V2 Ragdoll::Part::a() const { return V2(c.x - std::cos(ang) * half, c.y - std::sin(ang) * half); }
V2 Ragdoll::Part::b() const { return V2(c.x + std::cos(ang) * half, c.y + std::sin(ang) * half); }

void Ragdoll::start(const Sim& s) {
    const Ninja& n = s.ninja;
    active = true;
    life = 0;
    V2 c = n.pos;
    // head, torso, arms, legs as (start, end) offsets from the ninja centre
    V2 pts[6][2] = {{V2(-1.5, -9), V2(1.5, -6)}, {V2(0, -6), V2(0, 2)}, {V2(0, -4), V2(-5, 0)},
                    {V2(0, -4), V2(5, 0)},       {V2(0, 2), V2(-3, 10)}, {V2(0, 2), V2(3, 10)}};
    V2 base = n.vel * 0.5 + n.deathForce * 0.25;
    bool blast = n.deathType == K_SUICIDE || n.deathType == K_MINE || n.deathType == K_ROCKET;
    unsigned r = (unsigned)(n.pos.x * 7 + n.pos.y * 13) + 1;
    auto rnd = [&]() { r = r * 1103515245u + 12345u; return ((r >> 16) % 1000) / 1000.0 - 0.5; };
    for (int i = 0; i < 6; ++i) {
        Part& p = parts[i];
        V2 a = c + pts[i][0], b = c + pts[i][1];
        p.c = (a + b) * 0.5;
        V2 d = b - a;
        p.half = d.len() / 2;
        p.ang = std::atan2(d.y, d.x);
        V2 out = p.c - c;  // pieces fly away from the body centre a little
        double k = blast ? 0.35 : 0.12;
        p.v = base + out * k + V2(rnd() * (blast ? 2.0 : 0.8), rnd() * (blast ? 2.0 : 0.8) - (blast ? 1.0 : 0.3));
        double sp = p.v.len(), maxSp = 6;
        if (sp > maxSp) p.v = p.v * (maxSp / sp);
        p.spin = rnd() * (blast ? 0.5 : 0.25);
    }
}

void Ragdoll::step(const Sim& s) {
    if (!active) return;
    ++life;
    for (auto& p : parts) {
        p.v.y += 0.15;
        p.v = p.v * 0.985;
        auto blocked = [&](V2 c, double ang) {
            V2 d(std::cos(ang) * p.half, std::sin(ang) * p.half);
            return s.solidTileAt(c.x, c.y) || s.solidTileAt(c.x - d.x, c.y - d.y) || s.solidTileAt(c.x + d.x, c.y + d.y);
        };
        double na = p.ang + p.spin;
        if (blocked(p.c, na)) { p.spin *= -0.5; na = p.ang; }
        p.ang = na;
        V2 nc(p.c.x + p.v.x, p.c.y);
        if (blocked(nc, p.ang)) { p.v.x *= -0.35; p.spin *= 0.6; nc.x = p.c.x; }
        nc.y = p.c.y + p.v.y;
        if (blocked(nc, p.ang)) { p.v.y *= -0.35; p.v.x *= 0.7; p.spin *= 0.6; nc.y = p.c.y; }
        p.c = nc;
        if (std::fabs(p.v.x) < 0.02 && std::fabs(p.v.y) < 0.2) p.spin *= 0.8;
    }
}

namespace render {

void drawNinja(const Sim& s, const View& v, V2 p, float phase, const Ragdoll& rag) {
    if (gfx::available()) { artNinja(s, v, p, rag); return; }
    const Ninja& n = s.ninja;
    u32 c = rgb(15, 15, 20);
    float th = std::max(1.0f, 1.6f * v.zoom);
    if (rag.active) {
        for (auto& pt : rag.parts) {
            V2 a = pt.a(), b = pt.b();
            if (&pt == &rag.parts[0]) circle(v, pt.c.x, pt.c.y, 2.6, c);  // head
            else line(v, a.x, a.y, b.x, b.y, th, c);
        }
        return;
    }
    int f = n.facingDir;
    double x = p.x, y = p.y;
    double lean = 0, legA = 0, legB = 0, armA = 0, armB = 0;
    bool air = n.state == Ninja::JUMPING || n.state == Ninja::FALLING;
    if (n.state == Ninja::RUNNING) {
        double sw = std::sin(phase);
        lean = 2;
        legA = sw * 5; legB = -sw * 5; armA = -sw * 4; armB = sw * 4;
    } else if (n.state == Ninja::SKIDDING) {
        lean = -2; legA = -4; legB = -2;
    } else if (air) {
        lean = 1; legA = 3; legB = -2; armA = -3; armB = 4;
    }
    if (n.state == Ninja::WALLSLIDING) {
        f = n.wallN.x > 0 ? 1 : -1;
        lean = -1; armA = -5; legA = -3; legB = 2;
    }
    double hx = x + f * lean, hy = y - 7.5;
    circle(v, hx, hy, 2.6, c);
    double nx = x + f * lean * 0.7, ny = y - 5, hipx = x, hipy = y + 2;
    line(v, nx, ny, hipx, hipy, th, c);
    // arms
    line(v, nx, ny + 1, nx + f * (3 + armA), ny + 5, th, c);
    line(v, nx, ny + 1, nx + f * (-3 + armB), ny + 5, th, c);
    // legs (knee in the middle)
    double tuck = air ? 3 : 0;
    line(v, hipx, hipy, hipx + f * legA * 0.6, hipy + 4 - tuck * 0.5, th, c);
    line(v, hipx + f * legA * 0.6, hipy + 4 - tuck * 0.5, hipx + f * legA, y + 10 - tuck, th, c);
    line(v, hipx, hipy, hipx + f * legB * 0.6, hipy + 4 - tuck * 0.5, th, c);
    line(v, hipx + f * legB * 0.6, hipy + 4 - tuck * 0.5, hipx + f * legB, y + 10 - tuck, th, c);
}

}  // namespace render
