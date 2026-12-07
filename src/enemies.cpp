#include "enemies.h"
#include <cmath>
#include "entities.h"
#include "nv2data.h"

static const V2 DIR4[4] = {V2(1, 0), V2(0, 1), V2(-1, 0), V2(0, -1)};  // R, D, L, U
// Entity_Drone_Base.MOVELIST: rotations to try (0, 90cw, 180, 270cw) per move type
static const int MOVELIST[4][4] = {{1, 0, 3, 2}, {3, 0, 1, 2}, {0, 1, 3, 2}, {0, 3, 1, 2}};

static double wrapShortest(double a) {
    while (a > M_PI) a -= 2 * M_PI;
    while (a < -M_PI) a += 2 * M_PI;
    return a;
}

// ------------------------------------------------------------------ drones
Drone::Drone(int t, double x, double y, double spd, int dir, int mt) : speed(spd), facing(dir & 3), moveType(mt & 3) {
    type = t;
    pos = nextGoal = V2(x, y);
    gfxorn = facing * M_PI / 2;
}

void Drone::move(Sim& s) {
    moveForward(s);
    double target = facing * M_PI / 2;
    gfxorn += 0.3 * wrapShortest(target - gfxorn);
}

void Drone::moveForward(Sim& s) {
    V2 d = DIR4[facing];
    double sx = d.x * speed, sy = d.y * speed;
    double nx = pos.x + sx, ny = pos.y + sy;
    double gx = nextGoal.x - pos.x, gy = nextGoal.y - pos.y;
    double hx = nextGoal.x - nx, hy = nextGoal.y - ny;
    double dist = std::sqrt(gx * gx + gy * gy);
    if (dist < 1e-06 || (gx * hx + gy * hy) < 0) {
        pos = nextGoal;
        if (chooseNextDirAndGoal(s)) {
            double rest = std::max(0.0, speed - dist);
            V2 f = DIR4[facing];
            pos.x += f.x * rest;
            pos.y += f.y * rest;
        }
    } else {
        pos.x = nx;
        pos.y = ny;
    }
}

bool Drone::chooseNextDirAndGoal(Sim& s) {
    for (int i = 0; i < 4; ++i) {
        int dir = (facing + MOVELIST[moveType][i]) % 4;
        if (testDir(s, dir, nextGoal)) { facing = dir; return true; }
    }
    return false;
}

bool Drone::testDir(Sim& s, int dir, V2& goal) {
    V2 d = DIR4[dir];
    double gx = pos.x + d.x * stepSize, gy = pos.y + d.y * stepSize;
    if (d.y == 0) {
        int x0 = Sim::gc(pos.x + d.x * r), x1 = Sim::gc(gx + d.x * r);
        int y0 = Sim::gc(pos.y - r), y1 = Sim::gc(pos.y + r);
        if (!s.scanHorizontalDirected(y0, y1, x0, x1, (int)d.x)) return false;
    } else {
        int y0 = Sim::gc(pos.y + d.y * r), y1 = Sim::gc(gy + d.y * r);
        int x0 = Sim::gc(pos.x - r), x1 = Sim::gc(pos.x + r);
        if (!s.scanVerticalDirected(x0, x1, y0, y1, (int)d.y)) return false;
    }
    goal = V2(gx, gy);
    return true;
}

bool ZapDrone::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    if (!overlapCircles(pos, r, pp, pr)) return false;
    double dx = pp.x - pos.x, dy = pp.y - pos.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 0) { dx /= l; dy /= l; }
    s.spawnFx(FX_ZAP, pos.x + dx * r, pos.y + dy * r, std::atan2(dy, dx) / M_PI * 180);
    if (p) { s.killPlayer(p, K_ZAP, pp.x - dx * pr, pp.y - dy * pr, dx * 12, dy * 12 - 4); return false; }
    res.vx = dx * 12; res.vy = dy * 12 - 4;
    return true;
}

bool ChaserDrone::chooseNextDirAndGoal(Sim& s) {
    if (chasing) {
        if (testDir(s, facing, nextGoal)) return true;
        int nd = ((facing - MOVELIST[moveType][0]) + 4) % 4;  // StopChasing
        oldChaseDir = facing;
        facing = nd;
        speed = speedRegular;
        chasing = false;
    }
    int ref = facing;
    if (oldChaseDir != -1) { ref = oldChaseDir; oldChaseDir = -1; }
    Ninja& n = s.ninja;
    if (!n.isDead()) {
        for (int k = -1; k <= 1; ++k) {
            int dir = (ref + k + 4) % 4;
            V2 d = DIR4[dir];
            double dx = n.pos.x - pos.x, dy = n.pos.y - pos.y;
            if (!((d.x * dx + d.y * dy) > 0)) continue;
            if (!(std::fabs(-d.y * dx + d.x * dy) <= 12)) continue;
            bool horiz = (dir % 2) != 1;
            int sgn = dir < 2 ? 1 : -1;
            if (horiz) {
                int x0 = Sim::gc(pos.x), row = Sim::gc(pos.y);
                int x1 = s.sweepHorizontal(row, row, x0, sgn);
                int px = Sim::gc(n.pos.x);
                if (px < std::min(x0, x1) || px > std::max(x0, x1)) continue;
            } else {
                int y0 = Sim::gc(pos.y), col = Sim::gc(pos.x);
                int y1 = s.sweepVertical(col, col, y0, sgn);
                int py = Sim::gc(n.pos.y);
                if (py < std::min(y0, y1) || py > std::max(y0, y1)) continue;
            }
            if (testDir(s, dir, nextGoal)) {
                facing = dir;
                speed = speedChasing;
                chasing = true;
                s.playSfx(snd::CHASER_CHASE);
                return true;
            }
        }
    }
    return Drone::chooseNextDirAndGoal(s);
}

void ShooterDrone::think(Sim& s) {
    Ninja& n = s.ninja;
    if (fstate == IDLE) {
        int t = s.tryToAcquireTarget(pos);
        if (0 <= t) beginPrefire(s, t, n.pos);
        return;
    }
    if (fstate == PREFIRING) {
        if (n.isDead()) { timer = 0; fstate = POSTFIRING; return; }
        updatePrefiring(s, n.pos);
        ++timer;
        if (prefire <= timer) { fstate = FIRING; startFiring(s, n.pos, n.vel); }
        return;
    }
    if (fstate == FIRING) {
        if (updateFiring(s)) { timer = 0; fstate = POSTFIRING; }
        return;
    }
    ++timer;
    if (postfire <= timer) {
        if (!n.isDead() && s.raycastVsPlayer(pos, n.pos, n.r)) { beginPrefire(s, 0, n.pos); return; }
        fstate = IDLE;
        target = -1;
    }
}

void LaserDrone::startPrefiring(Sim& s, const V2& p) {
    s.playSfx(snd::LASER_PREFIRE);
    dir = V2(p.x - pos.x, p.y - pos.y);
    double l = dir.len();
    if (l > 0) dir = dir * (1 / l); else dir = V2(1, 0);
    s.raycastDistance(pos.x, pos.y, dir.x, dir.y, hit);
}

void LaserDrone::startFiring(Sim& s, const V2&, const V2&) { ltimer = 0; s.playSfx(snd::LASER_FIRE); }

void LaserDrone::updatePrefiring(Sim& s, const V2&) {
    s.raycastDistance(pos.x, pos.y, dir.x, dir.y, hit);
    if (s.rand01() <= 0.9) s.spawnFx(FX_LASERCHARGE, pos.x, pos.y);
}

bool LaserDrone::updateFiring(Sim& s) {
    double d = s.raycastDistance(pos.x, pos.y, dir.x, dir.y, hit);
    if (d < 0) { d = 2000; hit = V2(pos.x + dir.x * d, pos.y + dir.y * d); }
    if (s.rand01() <= 0.9) s.spawnFx(FX_LASERCHARGE, pos.x, pos.y);
    Ninja& n = s.ninja;
    if (!n.isDead() && overlapCircleSegment(n.pos, n.r, pos, hit, d)) {
        double t = dir.x * (n.pos.x - pos.x) + dir.y * (n.pos.y - pos.y);
        s.killPlayer(&n, K_LASER, pos.x + t * dir.x, pos.y + t * dir.y, dir.x * 6, dir.y * 6);
    }
    ++ltimer;
    return duration <= ltimer;
}

void ChaingunDrone::updatePrefiring(Sim&, const V2& p) {
    gfxorn += 0.2 * wrapShortest(std::atan2(p.y - pos.y, p.x - pos.x) - gfxorn);
}

void ChaingunDrone::startFiring(Sim& s, const V2& p, const V2& v) {
    count = 0; ctimer = 0;
    s.playSfx(snd::CHAINGUN_PREFIRE);
    double dx = p.x - pos.x, dy = p.y - pos.y, l = std::sqrt(dx * dx + dy * dy);
    if (l == 0) {
        double vl = v.len();
        dir = vl == 0 ? V2(1, 0) : V2(v.x / vl, v.y / vl);
        sweep = V2();
        return;
    }
    dir = V2(dx / l, dy / l);
    if ((-dir.y * v.x + dir.x * v.y) < 0) sweep = V2(dir.y, -dir.x);
    else sweep = V2(-dir.y, dir.x);
}

bool ChaingunDrone::updateFiring(Sim& s) {
    shotThisTick = false;
    ++ctimer;
    if (!(rate <= ctimer)) return false;
    ctimer = 0;
    const int maxBullets = 6;
    if (!(count < maxBullets)) return true;
    ++count;
    double k = ((double)count / maxBullets - 0.5) * 0.3;
    double bx = dir.x + k * sweep.x, by = dir.y + k * sweep.y, l = std::sqrt(bx * bx + by * by);
    bx /= l; by /= l;
    gfxorn = std::atan2(by, bx);
    double d = s.raycastDistance(pos.x, pos.y, bx, by, hit);
    if (d < 0) { d = 2000; hit = V2(pos.x + bx * d, pos.y + by * d); }
    shotThisTick = true;
    s.playSfx(snd::CHAINGUN_FIRE);
    s.spawnFx(FX_CHAINBULLET, pos.x, pos.y, hit.x, hit.y);
    Ninja& n = s.ninja;
    if (!n.isDead() && overlapCircleSegment(n.pos, n.r, pos, hit, d)) {
        double t = bx * (n.pos.x - pos.x) + by * (n.pos.y - pos.y);
        hit = V2(pos.x + t * bx, pos.y + t * by);
        s.killPlayer(&n, K_CHAINGUN, hit.x, hit.y, bx * 5, by * 5);
    }
    return false;
}

// ------------------------------------------------------------------ floorguard
bool FloorGuard::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    if (!overlapCircles(pos, r, pp, pr)) return false;
    double dx = pp.x - pos.x, dy = pp.y - pos.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 0) { dx /= l; dy /= l; }
    s.spawnFx(FX_ZAP, pos.x + dx * r, pos.y + dy * r, std::atan2(dy, dx) / M_PI * 180);
    if (p) { s.killPlayer(p, K_FLOORGUARD, pp.x - dx * pr, pp.y - dy * pr, dx * 10, dy * 10); return false; }
    res.vx = dx * 10; res.vy = dy * 10;
    return true;
}

void FloorGuard::think(Sim& s) {
    if (state != 0) return;
    Ninja& n = s.ninja;
    if (n.isDead()) return;
    double bottom = pos.y + r, top = bottom - 24;
    if (!(n.pos.y >= top && n.pos.y <= bottom)) return;
    int px = Sim::gc(n.pos.x), mx = Sim::gc(pos.x), row = Sim::gc(pos.y);
    if (s.scanHorizontal(row, row, mx, px)) { state = n.pos.x < pos.x ? -1 : 1; s.playSfx(snd::FLOORGUARD_CHASE); }
}

void FloorGuard::move(Sim& s) {
    if (state == 0) return;
    double reach = r + margin;
    double nx = pos.x + state * speed, lead = state * reach;
    int c0 = Sim::gc(pos.x + lead), c1 = Sim::gc(nx + lead);
    if (c0 != c1) {
        int row = Sim::gc(pos.y);
        if (!s.isEmpty(c0, row, state, 0) || !s.isSolidIgnoreDoors(c1, row, 0, 1)) {
            nx = Sim::edgeWorld(c0, state) - state * (reach + 0.01);
            state = 0;
        }
    }
    pos.x = nx;
}

// ------------------------------------------------------------------ thwomp
bool Thwomp::collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2&, const V2&, double pr) {
    n = V2();
    double pen = penetrationSquareVsPoint(pos, r + pr, p, n);
    if (pen == 0) return false;
    res.hard = false; res.nx = n.x; res.ny = n.y; res.pen = pen;
    return true;
}

bool Thwomp::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    const double extra = 0.1;
    n = V2();
    if (penetrationSquareVsPoint(pos, extra + r + pr, pp, n) == 0) return false;
    bool deadly = horizontal ? (n.x * falldir > 0) : (n.y * falldir > 0);
    if (deadly) {
        if (horizontal) s.spawnFx(FX_ZAPTHWOMPH, pos.x, pos.y, r * falldir, r);
        else s.spawnFx(FX_ZAPTHWOMPV, pos.x, pos.y, r, r * falldir);
        if (p) { s.killPlayer(p, K_THWOMP, pp.x - n.x * pr, pp.y - n.y * pr, n.x * 8, n.y * 8 - 4); return false; }
        res.vx = n.x * 8; res.vy = n.y * 8 - 4;
        return true;
    }
    if (!p) return false;
    res.vx = n.x; res.vy = n.y;
    return true;
}

void Thwomp::think(Sim& s) {
    if (state != 0) return;
    Ninja& pl = s.ninja;
    if (pl.isDead()) return;
    double dx = pl.pos.x - pos.x, dy = pl.pos.y - pos.y, lim = 2 * (r + pl.r);
    if (horizontal) {
        if (!(std::fabs(dy) < lim)) return;
        int c0 = Sim::gc(pos.x - falldir * r), r0 = Sim::gc(pos.y - r), r1 = Sim::gc(pos.y + r);
        int c1 = s.sweepHorizontal(r0, r1, c0, falldir), pc = Sim::gc(pl.pos.x);
        if (pc < std::min(c0, c1) || pc > std::max(c0, c1)) return;
    } else {
        if (!(std::fabs(dx) < lim)) return;
        int r0c = Sim::gc(pos.y - falldir * r), c0 = Sim::gc(pos.x - r), c1 = Sim::gc(pos.x + r);
        int r1 = s.sweepVertical(c0, c1, r0c, falldir), pr = Sim::gc(pl.pos.y);
        if (pr < std::min(r0c, r1) || pr > std::max(r0c, r1)) return;
    }
    state = 1;
}

void Thwomp::move(Sim& s) {
    if (state == 0) return;
    int d = falldir * state;
    double lead = d * r, sp = state == -1 ? raisespeed : fallspeed;
    if (horizontal) {
        double nx = pos.x + d * sp;
        if (state == -1 && (pos.x - anchor.x) * (nx - anchor.x) <= 0) nx = anchor.x;
        int c0 = Sim::gc(pos.x + lead), c1 = Sim::gc(nx + lead);
        if (c0 != c1) {
            int r0 = Sim::gc(pos.y - r), r1 = Sim::gc(pos.y + r);
            if (!s.isEmptyColumn(c0, r0, r1, d)) { if (state != -1) state = -1; return; }
        }
        pos.x = nx;
        if (state == -1 && pos.x == anchor.x) state = 0;
    } else {
        double ny = pos.y + d * sp;
        if (state == -1 && (pos.y - anchor.y) * (ny - anchor.y) <= 0) ny = anchor.y;
        int r0 = Sim::gc(pos.y + lead), r1 = Sim::gc(ny + lead);
        if (r0 != r1) {
            int c0 = Sim::gc(pos.x - r), c1 = Sim::gc(pos.x + r);
            if (!s.isEmptyRow(r0, c0, c1, d)) { if (state != -1) state = -1; return; }
        }
        pos.y = ny;
        if (state == -1 && pos.y == anchor.y) state = 0;
    }
}

// ------------------------------------------------------------------ rocket launcher
bool RocketLauncher::collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) {
    if (rstate != HOMING) return false;
    if (!overlapCircles(rocketPos, 0, pp, pr)) return false;
    explode(s);
    double dx = pp.x - rocketPos.x, dy = pp.y - rocketPos.y;
    if (p) { s.killPlayer(p, K_ROCKET, rocketPos.x, rocketPos.y, dx, dy); return false; }
    res.vx = dx * 4; res.vy = dy * 4;
    return true;
}

void RocketLauncher::think(Sim& s) {
    Ninja& n = s.ninja;
    if (rstate == IDLE) {
        int t = s.tryToAcquireTarget(pos);
        if (0 <= t) { shotTimer = 0; rstate = PREFIRE; target = t; }
        return;
    }
    if (rstate == PREFIRE) {
        if (n.isDead()) { rstate = IDLE; return; }
        ++shotTimer;
        if (!(prefireDelay <= shotTimer)) return;
        rocketPos = pos;
        rocketAccel = accelStart;
        rocketSpeed = 0;
        double dx = n.pos.x - pos.x, dy = n.pos.y - pos.y, l2 = dx * dx + dy * dy;
        rocketDir = l2 == 0 ? V2(1, 0) : V2(dx / std::sqrt(l2), dy / std::sqrt(l2));
        inGrid = true;
        rstate = HOMING;
        s.playSfx(snd::ROCKET_FIRE);
        return;
    }
    // homing
    if (rocketSpeed < maxspeed) { rocketAccel *= accelRate; rocketSpeed += rocketAccel; }
    else rocketSpeed = maxspeed;
    oldPos = rocketPos;
    rocketVel = rocketDir * rocketSpeed;
    rocketPos = rocketPos + rocketVel;
    double vl = rocketVel.len();
    if (vl > 0) {
        V2 hit;
        double t = s.raycastDistance(oldPos.x, oldPos.y, rocketVel.x, rocketVel.y, hit);
        if (t >= 0 && t <= vl) { explode(s); s.playSfx(snd::ROCKET_EXPLODE); return; }
    }
    if (n.isDead()) { s.spawnFx(FX_ROCKETSMOKE, rocketPos.x, rocketPos.y, std::atan2(rocketDir.y, rocketDir.x) / M_PI * 180); return; }
    double tx = n.pos.x + n.vel.x - (rocketPos.x + rocketVel.x), ty = n.pos.y + n.vel.y - (rocketPos.y + rocketVel.y);
    double l2 = tx * tx + ty * ty;
    if (l2 == 0) return;
    tx /= std::sqrt(l2); ty /= std::sqrt(l2);
    double px = -rocketDir.y, py = rocketDir.x, side = px * tx + py * ty;
    rocketDir.x += turnRate * side * px;
    rocketDir.y += turnRate * side * py;
    double dl = rocketDir.len();
    if (dl == 0) rocketDir = V2(); else rocketDir = rocketDir * (1 / dl);
    s.spawnFx(FX_ROCKETSMOKE, rocketPos.x, rocketPos.y, std::atan2(rocketDir.y, rocketDir.x) / M_PI * 180);
}

// ------------------------------------------------------------------ turret
void Turret::updateAim(const V2& tp, const V2& tv) {
    static const double TH2[3] = {9216, 1764, 576}, AIM[4] = {0.03, 0.035, 0.05, 0.05}, STEP[4] = {0, 0.5, 1.5, 3.5};
    double px = tp.x + tv.x, py = tp.y + tv.y, dx = px - aim.x, dy = py - aim.y, d2 = dx * dx + dy * dy;
    aimRegion = 0;
    for (int i = 0; i < 3; ++i) {
        if (d2 > TH2[i]) break;
        ++aimRegion;
    }
    shotTimer += STEP[aimRegion];
    aim.x += AIM[aimRegion] * dx;
    aim.y += AIM[aimRegion] * dy;
}

void Turret::think(Sim& s) {
    Ninja& n = s.ninja;
    if (drawTimer > 0) --drawTimer;
    if (tstate == IDLE) {
        int t = s.tryToAcquireTarget(pos);
        if (0 <= t) { aim = pos; shotTimer = 0; tstate = TARGETTING; target = t; }
        return;
    }
    if (tstate == TARGETTING) {
        if (n.isDead() || !s.raycastVsPlayer(pos, n.pos, n.r)) { tstate = IDLE; target = -1; return; }
        updateAim(n.pos, n.vel);
        if (fireTime < shotTimer) { shotTimer = 0; tstate = PREFIRE; s.playSfx(snd::TURRET_PREFIRE); }
        return;
    }
    if (tstate == PREFIRE) {
        ++shotTimer;
        if (!(prefireDelay <= shotTimer)) return;
        if (!n.isDead()) {
            double dx = aim.x - pos.x, dy = aim.y - pos.y, l = std::sqrt(dx * dx + dy * dy);
            if (l > 0) { dx /= l; dy /= l; } else { dx = 1; dy = 0; }
            double d = s.raycastDistance(pos.x, pos.y, dx, dy, hit);
            if (d < 0) { d = 2000; hit = V2(pos.x + dx * d, pos.y + dy * d); }
            if (overlapCircleSegment(n.pos, n.r, pos, hit, d)) {
                double t = dx * (n.pos.x - pos.x) + dy * (n.pos.y - pos.y);
                hit = V2(pos.x + t * dx, pos.y + t * dy);
                s.killPlayer(&n, K_TURRET, hit.x, hit.y, dx * 8, dy * 8);
            }
            drawTimer = 10;
            s.playSfx(snd::TURRET_FIRE);
            s.spawnFx(FX_TURRETBULLET, pos.x, pos.y, hit.x, hit.y);
        }
        shotTimer = 0;
        tstate = POSTFIRE;
        return;
    }
    ++shotTimer;
    if (!(postfireDelay <= shotTimer)) return;
    if (!n.isDead() && s.raycastVsPlayer(pos, n.pos, n.r)) { shotTimer = 0; tstate = TARGETTING; }
    else { tstate = IDLE; target = -1; }
}
