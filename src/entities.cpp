#include "entities.h"
#include <cmath>
#include "nv2data.h"

V2 dirToVec(int dir) {  // edat.HELPER_MAP_DIR_TO_VEC (R, RD, D, LD, L, LU, U, RU)
    const double s = 1 / std::sqrt(2.0);
    static const V2 t[8] = {V2(1, 0), V2(s, s), V2(0, 1), V2(-s, s), V2(-1, 0), V2(-s, -s), V2(0, -1), V2(s, -s)};
    return t[dir & 7];
}

// colutils.Penetration_Square_vs_Point
double penetrationSquareVsPoint(const V2& c, double hw, const V2& p, V2& n) {
    double dx = p.x - c.x, dy = p.y - c.y;
    double py = hw - std::fabs(dy);
    if (!(0 < py)) return 0;
    double px = hw - std::fabs(dx);
    if (!(0 < px)) return 0;
    if (py <= px) {
        n = V2(0, dy <= 0 ? -1 : 1);
        return py;
    }
    n = V2(dx <= 0 ? -1 : 1, 0);
    return px;
}

bool Gold::collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& pp, const V2&, const V2&, double pr, double) {
    if (p && overlapCircles(pos, r, pp, pr) && s.goldHit(p)) {
        collected = true;
        inGrid = false;
    }
    return false;
}

bool Mine::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    if (!overlapCircles(pos, r, pp, pr)) return false;
    exploded = true;
    inGrid = false;
    s.playSfx(snd::MINE);
    s.spawnFx(FX_EXPLOSION, pos.x, pos.y);
    double dx = pp.x - pos.x, dy = pp.y - pos.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 0) { dx /= l; dy /= l; }
    if (p) {
        s.killPlayer(p, K_MINE, pp.x - dx * pr, pp.y - dy * pr, dx * 16, dy * 16);
        return false;
    }
    res.vx = dx * 16; res.vy = dy * 16;
    return true;
}

bool ExitDoor::collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& pp, const V2&, const V2&, double pr, double) {
    if (p && overlapCircles(pos, r, pp, pr)) s.exitHit(p);
    return false;
}

bool ExitSwitch::collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& pp, const V2&, const V2&, double pr, double) {
    if (p && overlapCircles(pos, r, pp, pr)) {
        door->open = true;
        door->inGrid = true;
        inGrid = false;
        s.playSfx(snd::EXIT_OPEN);
    }
    return false;
}

Door::Door(Sim& s, int k, double dx, double dy, int dir, double tx, double ty) : kind(k) {
    type = k;
    pos = V2(tx, ty);
    doorPos = V2(dx, dy);
    triggerR = k == E_DOOR_REGULAR ? 12.0 * 5 / 6 : 12.0 * 5 / 12;
    V2 d = dirToVec(dir), pp = d.perp() * 12;
    vertical = std::fabs(d.x) > 0.5;
    Segment seg = Segment::linear(dx + pp.x, dy + pp.y, dx - pp.x, dy - pp.y);
    seg.doubleSided = true;
    s.segs.segs.push_back(seg);
    segIndex = (int)s.segs.segs.size() - 1;
    int cx = (int)std::floor((dx - d.x * 12) / 24), cy = (int)std::floor((dy - d.y * 12) / 24);
    if (cx < 0) cx = 0; if (cy < 0) cy = 0; if (cx >= tiles::W) cx = tiles::W - 1; if (cy >= tiles::H) cy = tiles::H - 1;
    s.segs.add(cx, cy, segIndex);
    // edge-grid cells blocked by the door (sim_loader.LoadLevel_EditorState_Entities)
    edgesX = (dir == 0);
    if (edgesX) { edges[0] = s.eidx(cx * 2 + 1, cy * 2); edges[1] = s.eidx(cx * 2 + 1, cy * 2 + 1); }
    else { edges[0] = s.eidx(cx * 2, cy * 2 + 1); edges[1] = s.eidx(cx * 2 + 1, cy * 2 + 1); }
    open = (k == E_DOOR_TRAP);  // trap doors start open and slam shut
    s.segs.segs[segIndex].enabled = !open;
    if (!open) for (int e : edges) (edgesX ? s.doorX : s.doorY)[e]++;
}

void Door::setOpen(Sim& s, bool o) {
    if (open == o) return;
    open = o;
    if (kind == E_DOOR_REGULAR) s.playSfx(o ? snd::DOOR_OPEN : snd::DOOR_CLOSE);
    else if (kind == E_DOOR_LOCKED) s.playSfx(snd::LOCKED_OPEN);
    else s.playSfx(snd::TRAPDOOR_CLOSE);
    s.segs.segs[segIndex].enabled = !open;
    for (int e : edges) (edgesX ? s.doorX : s.doorY)[e] += open ? -1 : 1;
}

bool Door::collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& pp, const V2&, const V2&, double pr, double) {
    if (!p || !overlapCircles(pos, triggerR, pp, pr)) return false;
    if (kind == E_DOOR_REGULAR) { closeTimer = 0; if (!open) setOpen(s, true); }
    else if (kind == E_DOOR_LOCKED) { inGrid = false; setOpen(s, true); }
    else { inGrid = false; setOpen(s, false); }
    return false;
}

void Door::think(Sim& s) {
    if (kind != E_DOOR_REGULAR || !open) return;
    ++closeTimer;
    if (!(5 < closeTimer)) return;
    setOpen(s, false);
}

double Oneway::penetration(const V2& p, const V2& v, const V2& oldp, double pr, double extra) const {
    double dx = p.x - pos.x, dy = p.y - pos.y;
    double lat = (r + pr) - std::fabs(-n.y * dx + n.x * dy);
    if (!(0 < lat)) return -1;
    double nrm = (pr + extra) - std::fabs(n.x * dx + n.y * dy);
    if (!(0 < nrm)) return -1;
    if (!((n.x * v.x + n.y * v.y) <= 0)) return -1;
    double ox = oldp.x - pos.x, oy = oldp.y - pos.y;
    if (!((pr - (n.x * ox + n.y * oy)) <= 1.1)) return -1;
    double pen = pr - (n.x * dx + n.y * dy);
    return pen < 0 ? -1 : pen;
}

bool Oneway::collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr) {
    double pen = penetration(p, v, oldp, pr, 0);
    if (!(pen >= 0)) return false;
    res.hard = true; res.nx = n.x; res.ny = n.y; res.pen = pen;
    return true;
}

bool Oneway::collideLogical(Sim&, Ninja* pl, LogicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr, double extra) {
    if (!pl) return false;
    double pen = penetration(p, v, oldp, pr, extra);
    if (!(pen >= 0)) return false;
    res.vx = n.x; res.vy = n.y;
    return true;
}

bool Launchpad::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    if (!overlapCircles(pos, r, pp, pr)) return false;
    double dx = pos.x - (pp.x - n.x * pr), dy = pos.y - (pp.y - n.y * pr);
    if (!(-0.1 <= (n.x * dx + n.y * dy))) return false;
    double boost = 1;
    if (n.y < 0) boost += std::fabs(n.y);
    fired = true;
    ++fireCount;
    if (p) { s.launchpadHit(p, n.x * strength, n.y * strength * boost); return false; }
    res.vx = n.x * 12; res.vy = n.y * 12;
    return true;
}

bool BounceBlock::collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2&, const V2&, double pr) {
    n = V2();
    double pen = penetrationSquareVsPoint(pos, r + pr, p, n);
    if (pen == 0) return false;
    double m = (1 - mass) * pen;
    pos.x -= m * n.x; vel.x -= m * n.x;
    pos.y -= m * n.y; vel.y -= m * n.y;
    sleeping = false;
    res.hard = false; res.nx = n.x; res.ny = n.y; res.pen = mass * pen;
    return true;
}

bool BounceBlock::collideLogical(Sim&, Ninja* pl, LogicalResult& res, const V2& p, const V2&, const V2&, double pr, double extra) {
    if (!pl) return false;
    n = V2();
    if (penetrationSquareVsPoint(pos, extra + r + pr, p, n) == 0) return false;
    res.vx = n.x; res.vy = n.y;
    return true;
}

void BounceBlock::think(Sim&) {
    if (sleeping) return;
    double dx = anchor.x - pos.x, dy = anchor.y - pos.y;
    if (vel.dot(vel) < 0.05 && dx * dx + dy * dy < 0.05) {
        pos = anchor; vel = V2(); sleeping = true;
    }
}

void BounceBlock::move(Sim&) {
    vel = vel * damp;
    pos = pos + vel;
    double dx = (anchor.x - pos.x) * stiff, dy = (anchor.y - pos.y) * stiff;
    pos.x += dx; pos.y += dy;
    vel.x += dx; vel.y += dy;
}
