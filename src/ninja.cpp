// Port of simulation.ninja.Ninja (N v2.0). Comments name the original methods.
#include <algorithm>
#include <cmath>
#include "sim.h"

static const double RATE = 40.0, K = 40.0 / RATE;  // sim_rate scaling, 1 at 40 Hz

Ninja::Ninja(double x, double y) : pos(x, y), oldpos(x, y) {
    maxspeedAir = r * 0.5 * K;
    maxspeedGround = r * 0.5 * K;
    groundAccel = 0.15 * K * K;
    airAccel = 0.1 * K * K;
    normGrav = 0.15 * K * K;
    jumpGrav = 0.025 * K * K;
    normDrag = std::pow(0.99, K);
    winDrag = std::pow(0.8, K);
    wallFriction = std::pow(0.87, K);
    skidFriction = std::pow(0.92, K);
    standFriction = std::pow(0.8, K);
    g = normGrav;
    d = normDrag;
    maxJumpTime = 30 * (RATE / 40);
    terminalVel = r * 0.9 * K;
    impulseScale = K;
}

void Ninja::integrate() {
    if (state == DISABLED || state == DEAD) return;
    vel.x *= d;
    vel.y *= d;
    vel.y += g;
    pos.x += vel.x;
    pos.y += vel.y;
}

void Ninja::preCollision() {
    if (state == DISABLED || state == DEAD) return;
    oldv = vel;
    fcount = 0;
    fvec = V2();
    crushVec = V2();
    crushDist = 0;
    crushFlag = false;
}

// RespondToCollision(nx, ny, pen, isHard, isThwomp)
void Ninja::respond(double nx, double ny, double pen, bool hard, bool crush) {
    pos.x += pen * nx;
    pos.y += pen * ny;
    if (crush) {
        crushFlag = true;
        crushVec.x += pen * nx;
        crushVec.y += pen * ny;
        crushDist += std::fabs(pen);
    }
    if (hard) {
        double vn = vel.x * nx + vel.y * ny;
        if (vn < 0) { vel.x -= vn * nx; vel.y -= vn * ny; }
    } else {
        vel.x += pen * nx;
        vel.y += pen * ny;
    }
    if (ny < 0) {
        ++fcount;
        fvec.x += nx;
        fvec.y += ny;
    }
}

void Ninja::collideVsObjects(Sim& s) {
    if (state == DISABLED || state == DEAD) return;
    PhysicalResult res;
    for (auto& e : s.ents) {
        if (!e->inGrid) continue;
        res = PhysicalResult();
        if (e->collidePhysical(s, res, pos, vel, oldpos, r))
            respond(res.nx, res.ny, res.pen, res.hard, e->isThwomp());
    }
}

void Ninja::collideVsTiles(Sim& s) {
    if (state == DISABLED || state == DEAD) return;
    V2 cp;
    for (int iter = 0; iter < 32; ++iter) {
        int sign = closestPointSigned(s.segs, pos, r, cp);
        if (sign == 0) return;
        double dx = pos.x - cp.x, dy = pos.y - cp.y;
        double dist = std::sqrt(dx * dx + dy * dy);
        double depth = r - sign * dist;
        if (depth < 1e-07) return;
        if (dist == 0) return;
        respond(dx / dist, dy / dist, sign * depth, true, false);
    }
}

void Ninja::postCollision(Sim& s) {
    if (state == DISABLED || state == DEAD) return;
    oldpos = pos;
    const double extra = 0.1;
    std::vector<V2> walls;
    LogicalResult lr;
    for (size_t i = 0; i < s.ents.size(); ++i) {
        Entity* e = s.ents[i].get();
        if (!e->inGrid) continue;
        lr = LogicalResult();
        if (e->collideLogical(s, this, lr, pos, vel, oldpos, r, extra) && lr.vy == 0)
            walls.push_back(V2(lr.vx, lr.vy));
    }
    double reach = r + extra;
    static std::vector<int> list;
    s.segs.gather(pos.x - reach, pos.y - reach, pos.x + reach, pos.y + reach, list);
    V2 cp;
    for (int i : list) {
        s.segs.segs[i].closestPoint(pos, cp);
        double dx = pos.x - cp.x, dy = pos.y - cp.y;
        double dist = std::sqrt(dx * dx + dy * dy);
        if (dy == 0 && dist <= reach && dist != 0) walls.push_back(V2(dx / dist, dy / dist));
    }
    wasInAir = inAir;
    inAir = true;
    nearWall = false;
    if (!walls.empty()) {
        nearWall = true;
        wallN = V2(walls[0].x, 0);
    }
    if (fcount > 0) {
        inAir = false;
        double l = fvec.len();
        if (l == 0) floorN = V2(0, -1);
        else floorN = V2(fvec.x / l, fvec.y / l);
        if (wasInAir) {
            double impact = oldv.x * floorN.x + oldv.y * floorN.y - 2 * std::fabs(floorN.y) * impulseScale;
            if (impact < -terminalVel) {
                vel = oldv;
                s.killPlayer(this, K_FALL, pos.x, pos.y, 0, 0);
            }
        }
    }
    if (crushFlag && crushDist > 0) {
        if (crushVec.len() / crushDist < crushThreshold) s.killPlayer(this, K_CRUSH, pos.x, pos.y, 0, 0);
    }
}

void Ninja::exitState() {
    if (state == JUMPING) g = normGrav;
}

// ACTION_Jump
void Ninja::doJump(double x, double y) {
    exitState();
    state = JUMPING;
    g = jumpGrav;
    if (vel.x * x < 0) vel.x = 0;
    if (vel.y * y < 0) vel.y = 0;
    pos.x += x * jumpAmt * impulseScale;
    pos.y += y * (jumpAmt + jumpYBias) * impulseScale;
    vel.x += x * jumpAmt * impulseScale;
    vel.y += y * (jumpAmt + jumpYBias) * impulseScale;
    jumptimer = 0;
    evJump = true;
}

bool Ninja::kill(int killer, double px, double py, double fx, double fy) {
    if (state == AWAITINGDEATH || state == DISABLED) return false;
    deathPos = V2(px, py);
    deathForce = V2(fx, fy);
    deathType = killer;
    setState(AWAITINGDEATH);
    return true;
}

bool Ninja::win() {
    if (state == DISABLED || state == CELEBRATING || state == AWAITINGDEATH || state == DEAD) return false;
    setState(CELEBRATING);
    return true;
}

void Ninja::launch(double vx, double vy) {
    if (state == AWAITINGDEATH) return;
    pos.x += vx * impulseScale;
    pos.y += vy * impulseScale;
    vel.x = vx * impulseScale;
    vel.y = vy * impulseScale;
    fcount = 0;
    if (state != CELEBRATING) setState(FALLING);
}

// Think: input handling and movement state machine
void Ninja::think(Sim& s, const Input& in) {
    evJump = evLand = false;
    bool R = in.right, L = in.left, J = in.jump;
    bool Jpress = J && !wasJdown;
    wasJdown = J;
    if (state == DISABLED || state == DEAD) return;
    if (state == AWAITINGDEATH) {
        rag.activate(pos, vel, deathPos, deathForce, hasPose ? posePos : nullptr, hasPose ? poseVel : nullptr);
        if (deathType == K_MINE || deathType == K_ROCKET || deathType == K_SUICIDE) rag.explode(s);
        s.spawnFx(FX_BLOOD, deathPos.x, deathPos.y, deathForce.x, deathForce.y, 3 + std::floor(s.rand01() * 4));
        state = DEAD;
        return;
    }
    if (state == CELEBRATING) { d = inAir ? normDrag : winDrag; return; }

    double vx = vel.x, vy = vel.y;
    double h = 0;
    if (L) h -= 1;
    if (R) h += 1;
    if (h != 0) facingDir = h > 0 ? 1 : -1;

    if (inAir) {
        double nvx = vx + h * airAccel;
        if (std::fabs(nvx) < maxspeedAir) vx = nvx;
        vel.x = vx;
        if (state < JUMPING) { setState(FALLING); return; }
        if (state == JUMPING) {
            ++jumptimer;
            if (!J || jumptimer > maxJumpTime) { setState(FALLING); return; }
            return;
        }
        if (nearWall) {
            if (Jpress) {
                s.spawnFx(FX_JUMPDUST, pos.x - wallN.x * r, pos.y - wallN.y * r, wallN.x * 90);
                double kx, ky;
                if (state == WALLSLIDING && h * wallN.x < 0) { kx = 1; ky = 0.5; }
                else { kx = 1.5; ky = 0.7; }
                doJump(wallN.x * kx, wallN.y - ky);
                return;
            }
            if (state == WALLSLIDING) {
                if (0 < h * wallN.x) { setState(FALLING); return; }
                vel.y *= wallFriction;
                s.spawnFx(FX_WALLDUST, pos.x, pos.y, r, wallN.x, wallN.y, std::min(4.0, std::fabs(vy)));
                return;
            }
            if (0 < vy && h * wallN.x < 0) { setState(WALLSLIDING); return; }
        } else if (state == WALLSLIDING) {
            setState(FALLING);
            return;
        }
        return;
    }

    // on the ground
    double nvx = vx + h * groundAccel;
    if (std::fabs(nvx) < maxspeedGround) vx = nvx;
    vel.x = vx;
    if (state > SKIDDING) {  // landing
        evLand = true;
        s.spawnFx(FX_LANDDUST, pos.x - floorN.x * r, pos.y - floorN.y * r,
                  90 + std::atan2(floorN.y, floorN.x) / M_PI * 180, std::fabs(vel.x) + vel.y);
        if (0 < vx * h) setState(RUNNING);
        else setState(SKIDDING);
        return;
    }
    if (Jpress) {
        s.spawnFx(FX_JUMPDUST, pos.x - floorN.x * r, pos.y - floorN.y * r, 90 + std::atan2(floorN.y, floorN.x) / M_PI * 180);
        if (h * floorN.x < 0) doJump(0, -0.7);
        else doJump(floorN.x, floorN.y);
        return;
    }
    double fx = floorN.x, fy = floorN.y;
    if (state == RUNNING) {
        double tang = std::fabs(vx * -fy + vy * fx);
        if (h * (vx * tang) <= 0) { setState(SKIDDING); return; }
        if (h * fx < 0) {  // running uphill: extra push along the slope
            double ax = -std::fabs(fx), ay = fy;
            if (fx < 0) ay = -fy;
            double afy = std::fabs(fy);
            ay *= 0.5 * afy;
            ax *= 0.5 * afy;
            // note the original names: L25 (x part) uses ay, L24 (y part) uses ax
            double nx2 = vx + ay * groundAccel, ny2 = vy + ax * groundAccel;
            if (std::fabs(nvx) < maxspeedGround) { vx = nx2; vy = ny2; }
            vel.x = vx;
            vel.y = vy;
        }
        return;
    }
    if (state == SKIDDING) {
        double tang = std::fabs(vx * -fy + vy * fx);
        double sv = vx * tang;
        if (0 < sv * h) { setState(RUNNING); return; }
        if (tang < 0.1 && floorN.x == 0) { setState(STANDING); return; }
        s.spawnFx(FX_FLOORDUST, pos.x, pos.y, r, floorN.x, floorN.y, std::atan2(floorN.x, -floorN.y) * (180 / M_PI),
                  sv >= 0 ? 1 : -1, tang);
        if (vy < 0 && floorN.x != 0) {
            double lost = std::fabs(vx * skidFriction - vx);
            double f = std::fabs(lost * fy) * (fy * fy);
            double sp = std::sqrt(vx * vx + vy * vy);
            double ns = sp - f;
            vx = vx / sp * ns;
            vy = vy / sp * ns;
        } else {
            vx *= skidFriction;
        }
        vel.x = vx;
        vel.y = vy;
        return;
    }
    // standing
    if (h != 0) { setState(RUNNING); return; }
    double tang = std::fabs(vx * -fy + vy * fx);
    if (0.1 <= tang) { setState(SKIDDING); return; }
    vx *= standFriction;
    vel.x = vx;
    vel.y = vy;
}
