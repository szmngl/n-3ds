#include "sim.h"
#include <cmath>
#include <cstring>
#include "entities.h"
#include "enemies.h"
#include "nv2data.h"

void buildEdgeGrid(Sim& s);

// editor.edat: STRUCT_SIZE and MAP_STRUCT_TO_ETYPE, in struct-type order
static const int STRUCT_SIZE[18] = {2, 2, 2, 4, 3, 5, 5, 3, 3, 4, 4, 4, 4, 2, 2, 2, 2, 3};
static const int STRUCT_ETYPE[18] = {E_PLAYER, E_MINE, E_GOLD, E_EXIT_DOOR, E_DOOR_REGULAR, E_DOOR_LOCKED, E_DOOR_TRAP,
                                     E_LAUNCHPAD, E_ONEWAY, E_CHAINGUN, E_LASER, E_ZAP, E_CHASER, E_FLOORGUARD,
                                     E_BOUNCEBLOCK, E_ROCKET, E_TURRET, E_THWOMP};

// Editor_State.Load_From_Bytes (name already stripped)
bool parseLevel(const uint8_t* b, size_t len, LevelData& out) {
    size_t p = 4;  // header bytes
    if (len < p + 31 * 23) return false;
    memcpy(out.tiles, b + p, 31 * 23);
    p += 31 * 23;
    out.objs.clear();
    for (int t = 0; t < 18; ++t) {
        if (p + 2 > len) return false;
        int n = (int16_t)((b[p] << 8) | b[p + 1]);
        p += 2;
        for (int i = 0; i < n; ++i) {
            if (p + STRUCT_SIZE[t] > len) return false;
            LevelData::Obj o;
            o.etype = STRUCT_ETYPE[t];
            for (int k = 0; k < STRUCT_SIZE[t]; ++k) o.p.push_back(b[p + k]);
            p += STRUCT_SIZE[t];
            out.objs.push_back(o);
        }
    }
    return p == len;
}

Sim::Sim(const LevelData& lv) {
    using namespace tiles;
    // world grid: border of solid cells around the 31x23 level
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            bool border = x == 0 || y == 0 || x == W - 1 || y == H - 1;
            world[y * W + x] = border ? FULL : lv.tiles[(y - 1) * 31 + (x - 1)];
        }
    buildSegments(world, segs);
    buildEdgeGrid(*this);

    const double Q = 6;  // edat.quantize_step_size
    bool havePlayer = false;
    for (auto& o : lv.objs) {
        double x = o.p[0] * Q, y = o.p[1] * Q;
        int dir = o.p.size() > 2 ? o.p[2] : 0, mode = o.p.size() > 3 ? o.p[3] : 0;
        switch (o.etype) {
            case E_PLAYER:
                if (!havePlayer) { ninja = Ninja(x, y); havePlayer = true; }
                break;
            case E_GOLD: ents.emplace_back(new Gold(x, y)); ++goldTotal; break;
            case E_MINE: ents.emplace_back(new Mine(x, y)); break;
            case E_EXIT_DOOR: {
                ExitDoor* d = new ExitDoor(x, y);
                ents.emplace_back(d);
                ents.emplace_back(new ExitSwitch(o.p[2] * Q, o.p[3] * Q, d));
                break;
            }
            case E_DOOR_REGULAR: ents.emplace_back(new Door(*this, E_DOOR_REGULAR, x, y, dir, x, y)); break;
            case E_DOOR_LOCKED:
            case E_DOOR_TRAP: ents.emplace_back(new Door(*this, o.etype, x, y, dir, o.p[3] * Q, o.p[4] * Q)); break;
            case E_ONEWAY: { V2 n = dirToVec(dir); ents.emplace_back(new Oneway(x, y, n.x, n.y)); break; }
            case E_LAUNCHPAD: { V2 n = dirToVec(dir); ents.emplace_back(new Launchpad(x, y, n.x, n.y)); break; }
            case E_BOUNCEBLOCK: ents.emplace_back(new BounceBlock(x, y)); break;
            case E_ZAP: ents.emplace_back(new ZapDrone(E_ZAP, x, y, dir / 2, mode)); break;
            case E_CHASER: ents.emplace_back(new ChaserDrone(x, y, dir / 2, mode)); break;
            case E_LASER: ents.emplace_back(new LaserDrone(x, y, dir / 2, mode)); break;
            case E_CHAINGUN: ents.emplace_back(new ChaingunDrone(x, y, dir / 2, mode)); break;
            case E_FLOORGUARD: ents.emplace_back(new FloorGuard(x, y)); break;
            case E_ROCKET: ents.emplace_back(new RocketLauncher(x, y)); break;
            case E_TURRET: ents.emplace_back(new Turret(x, y)); break;
            case E_THWOMP: {
                V2 d = dirToVec(dir);
                if (d.y == 0) ents.emplace_back(new Thwomp(x, y, (int)d.x, true));
                else ents.emplace_back(new Thwomp(x, y, (int)d.y, false));
                break;
            }
            default: ents.emplace_back(new Placeholder(o.etype, x, y, dir, mode)); break;
        }
    }
    ninja.state = Ninja::STANDING;  // APP_EnablePlayer
}

bool Sim::goldHit(Ninja*) {
    if (won) return false;
    ++goldThisTick;
    ++goldCollected;
    playSfx(snd::GOLD);
    return true;
}

void Sim::killPlayer(Ninja* p, int killer, double px, double py, double fx, double fy) {
    if (!p || !p->kill(killer, px, py, fx, fy)) return;
    switch (killer) {  // sim_globals.ETYPE_TO_DTYPE + Ninja.Think death sounds
        case K_MINE: case K_ROCKET: case K_SUICIDE: playSfx(coin() ? snd::EXPLODE1 : snd::EXPLODE2); break;
        case K_FALL: case K_CRUSH: playSfx(snd::FALL); break;
        case K_LASER: playSfx(snd::LASER_DEATH); break;
        case K_ZAP: case K_FLOORGUARD: case K_THWOMP: playSfx(coin() ? snd::ZAP1 : snd::ZAP2); break;
        case K_CHAINGUN: case K_TURRET: playSfx(coin() ? snd::SHOT1 : snd::SHOT2); break;
        default: break;
    }
}

void Sim::launchpadHit(Ninja* p, double vx, double vy) {
    if (!p) return;
    p->launch(vx, vy);
    playSfx(snd::LAUNCH);
}

bool Sim::solidTileAt(double x, double y) const {
    int cx = (int)std::floor(x / 24), cy = (int)std::floor(y / 24);
    if (cx < 0 || cy < 0 || cx >= tiles::W || cy >= tiles::H) return true;
    double ux = (x - (cx * 24 + 12)) / 12, uy = (y - (cy * 24 + 12)) / 12;
    return tiles::solidAt(world[cy * tiles::W + cx], ux, uy);
}

// Simulator.Tick
void Sim::tick(const Input& in) {
    goldThisTick = 0;
    for (auto& e : ents) e->move(*this);
    for (auto& e : ents) e->think(*this);
    if (ninja.state == Ninja::DEAD) {  // the ninja's methods hand over to the ragdoll
        Ragdoll& r = ninja.rag;
        r.integrate(ninja.normGrav);
        for (int i = 0; i < 4; ++i) {
            r.solveConstraints();
            r.collideVsObjects(*this);
            r.collideVsTiles(*this);
        }
        r.postCollision(*this);
    } else {
        ninja.integrate();
        ninja.preCollision();
        for (int i = 0; i < 4; ++i) {
            ninja.collideVsObjects(*this);
            ninja.collideVsTiles(*this);
        }
        ninja.postCollision(*this);
    }
    ninja.think(*this, in);
    if (ninja.evJump) playSfx(snd::JUMP);
    if (ninja.evLand) playSfx(snd::LAND);
    ++frame;
}

// ---------------------------------------------------------------- edge grid
static int classifyEdge(const Sim& s, double x0, double y0, double x1, double y1, bool vertical) {
    int nFree = 0, nInterior = 0, nFace = 0;
    for (int k = 0; k < 4; ++k) {
        double t = (k + 0.5) / 4;
        double x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t;
        bool a = vertical ? s.solidTileAt(x - 0.5, y) : s.solidTileAt(x, y - 0.5);
        bool b = vertical ? s.solidTileAt(x + 0.5, y) : s.solidTileAt(x, y + 0.5);
        if (a != b) ++nFace; else if (a) ++nInterior; else ++nFree;
    }
    if (nFace == 4) return Sim::EDGE_SOLID;
    if (nFree == 4 || nInterior == 4) return Sim::EDGE_EMPTY;
    return Sim::EDGE_PARTIAL;
}

void buildEdgeGrid(Sim& s) {
    for (int y = 0; y < Sim::EH; ++y)
        for (int x = 0; x < Sim::EW; ++x) {
            int i = y * Sim::EW + x;
            s.edgeX[i] = (uint8_t)classifyEdge(s, (x + 1) * 12.0, y * 12.0, (x + 1) * 12.0, (y + 1) * 12.0, true);
            s.edgeY[i] = (uint8_t)classifyEdge(s, x * 12.0, (y + 1) * 12.0, (x + 1) * 12.0, (y + 1) * 12.0, false);
            s.doorX[i] = s.doorY[i] = 0;
        }
}

int Sim::eidx(int x, int y) const {
    if (x < 0) x = 0; if (y < 0) y = 0; if (x >= EW) x = EW - 1; if (y >= EH) y = EH - 1;
    return y * EW + x;
}
int Sim::edgeIndex(int x, int y, int ox, int oy) const {
    if (oy == 0) return ox == -1 ? eidx(x - 1, y) : eidx(x, y);
    return oy == -1 ? eidx(x, y - 1) : eidx(x, y);
}
bool Sim::isEmpty(int x, int y, int ox, int oy) const {
    int i = edgeIndex(x, y, ox, oy);
    return oy == 0 ? (edgeX[i] == EDGE_EMPTY && doorX[i] == 0) : (edgeY[i] == EDGE_EMPTY && doorY[i] == 0);
}
bool Sim::isSolid(int x, int y, int ox, int oy) const {
    int i = edgeIndex(x, y, ox, oy);
    return oy == 0 ? (edgeX[i] == EDGE_SOLID || doorX[i] != 0) : (edgeY[i] == EDGE_SOLID || doorY[i] != 0);
}
bool Sim::isSolidIgnoreDoors(int x, int y, int ox, int oy) const {
    int i = edgeIndex(x, y, ox, oy);
    return oy == 0 ? edgeX[i] == EDGE_SOLID : edgeY[i] == EDGE_SOLID;
}
bool Sim::isEmptyColumn(int col, int y0, int y1, int dir) const {
    for (int y = y0; y <= y1; ++y) if (!isEmpty(col, y, dir, 0)) return false;
    return true;
}
bool Sim::isEmptyRow(int row, int x0, int x1, int dir) const {
    for (int x = x0; x <= x1; ++x) if (!isEmpty(x, row, 0, dir)) return false;
    return true;
}
bool Sim::scanHorizontalDirected(int y0, int y1, int x0, int x1, int dir) const {
    for (int x = x0; x != x1; x += dir) {
        if (!isEmptyColumn(x, y0, y1, dir)) return false;
        if (std::abs(x + dir) > 100) return false;
    }
    return true;
}
bool Sim::scanHorizontal(int y0, int y1, int x0, int x1) const {
    if (x1 == x0) return true;
    return scanHorizontalDirected(y0, y1, x0, x1, x1 > x0 ? 1 : -1);
}
bool Sim::scanVerticalDirected(int x0, int x1, int y0, int y1, int dir) const {
    for (int y = y0; y != y1; y += dir) {
        if (!isEmptyRow(y, x0, x1, dir)) return false;
        if (std::abs(y + dir) > 100) return false;
    }
    return true;
}
bool Sim::scanVertical(int x0, int x1, int y0, int y1) const {
    if (y1 == y0) return true;
    return scanVerticalDirected(x0, x1, y0, y1, y1 > y0 ? 1 : -1);
}
int Sim::sweepHorizontal(int y0, int y1, int x, int dir) const {
    int start = x;
    while (isEmptyColumn(x, y0, y1, dir)) { x += dir; if (std::abs(x) > 100) return start; }
    return x;
}
int Sim::sweepVertical(int x0, int x1, int y, int dir) const {
    int start = y;
    while (isEmptyRow(y, x0, x1, dir)) { y += dir; if (std::abs(y) > 100) return start; }
    return y;
}

// ---------------------------------------------------------------- raycasts
static double rayVsSegment(const Segment& s, double px, double py, double dx, double dy) {
    if (!s.circular) {
        double ex = s.p1.x - s.p0.x, ey = s.p1.y - s.p0.y;
        double den = dx * ey - dy * ex;
        if (std::fabs(den) < 1e-12) return -1;
        double qx = s.p0.x - px, qy = s.p0.y - py;
        double t = (qx * ey - qy * ex) / den;
        double u = (qx * dy - qy * dx) / den;
        if (t < 0 || u < 0 || u > 1) return -1;
        return t;
    }
    double ax = s.p0.x - s.pc.x, ay = s.p0.y - s.pc.y, bx = s.p1.x - s.pc.x, by = s.p1.y - s.pc.y;
    double R2 = ax * ax + ay * ay;
    double fx = px - s.pc.x, fy = py - s.pc.y;
    double b = fx * dx + fy * dy, c = fx * fx + fy * fy - R2;
    double disc = b * b - c;  // |d| == 1
    if (disc < 0) return -1;
    double sq = std::sqrt(disc), best = -1;
    double cab = ax * by - ay * bx;
    for (double t : {-b - sq, -b + sq}) {
        if (t < 0) continue;
        double qx = fx + t * dx, qy = fy + t * dy;
        double c1 = ax * qy - ay * qx, c2 = qx * by - qy * bx;
        if (c1 * cab >= 0 && c2 * cab >= 0 && (best < 0 || t < best)) best = t;
    }
    return best;
}

double Sim::raycastDistance(double px, double py, double dx, double dy, V2& hit) const {
    double l = std::sqrt(dx * dx + dy * dy);
    if (l == 0) return -1;
    dx /= l; dy /= l;
    double best = -1;
    for (auto& s : segs.segs) {
        if (!s.enabled) continue;
        double t = rayVsSegment(s, px, py, dx, dy);
        if (t >= 0 && (best < 0 || t < best)) best = t;
    }
    if (best >= 0) hit = V2(px + dx * best, py + dy * best);
    return best;
}

bool Sim::raycastVsPlayer(const V2& from, const V2& target, double tr) const {
    double dx = target.x - from.x, dy = target.y - from.y, d = std::sqrt(dx * dx + dy * dy);
    if (d < tr) return true;
    V2 hit;
    double rd = raycastDistance(from.x, from.y, dx / d, dy / d, hit);
    if (rd < 0) return true;
    return (d - tr) < rd;
}

int Sim::tryToAcquireTarget(const V2& from) const {
    if (ninja.isDead() || ninja.state == Ninja::DISABLED) return -1;
    return raycastVsPlayer(from, ninja.pos, ninja.r) ? 0 : -1;
}

bool overlapCircleSegment(const V2& c, double r, const V2& a, const V2& b, double len) {
    if (len <= 0) return overlapCircles(c, r, a, 0);
    double ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
    double t = (c.x - a.x) * ux + (c.y - a.y) * uy;
    V2 cp = t <= 0 ? a : (t >= len ? b : V2(a.x + t * ux, a.y + t * uy));
    double dx = c.x - cp.x, dy = c.y - cp.y;
    return dx * dx + dy * dy < r * r;
}
