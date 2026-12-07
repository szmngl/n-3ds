// Port of simulation.ninja.Ragdoll (N v2.0). Comments name the original methods.
#include "ragdoll.h"
#include <algorithm>
#include <cmath>
#include "entities.h"
#include "enemies.h"
#include "nv2data.h"
#include "sim.h"

static const double P_RADIUS[6] = {2.49, 2.49, 1.99, 1.99, 2.99, 2.99};
static const double P_DRAG[6] = {0.99, 0.995, 0.995, 0.99, 0.99, 0.995};
static const double S_WEIGHT[5] = {0.4, 0.2, 0.26, 0.32, 0.37};
static const double S_MINRATIO[5] = {0.8, 0.6, 0.6, 0.6, 0.6};
static const double HACKY_SCALE = 0.2;
static const double S_MAXLEN[5] = {30 * HACKY_SCALE, 40 * HACKY_SCALE, 40 * HACKY_SCALE, 60 * HACKY_SCALE, 60 * HACKY_SCALE};
// stick endpoints: body = pelvis->shoulder, arms = shoulder->hand, legs = pelvis->foot.
// Split: arms and legs get their own copies of the shoulder (6, 7) and pelvis (8, 9).
static const int S_INTACT[5][2] = {{1, 0}, {0, 2}, {0, 3}, {1, 4}, {1, 5}};
static const int S_SPLIT[5][2] = {{1, 0}, {6, 2}, {7, 3}, {8, 4}, {9, 5}};
static const int SPLIT_SRC[4] = {0, 0, 1, 1};

static RagStick makeStick(int i, const int (*ends)[2]) {
    RagStick s;
    s.p0 = ends[i][0];
    s.p1 = ends[i][1];
    s.w0 = S_WEIGHT[i];
    s.w1 = 1 - s.w0;
    s.maxlen = S_MAXLEN[i];
    s.minlen = S_MINRATIO[i] * s.maxlen;
    return s;
}

Ragdoll::Ragdoll() {
    for (int i = 0; i < NP; ++i) {
        pIntact[i].r = pSplit[i].r = P_RADIUS[i];
        pIntact[i].d = pSplit[i].d = P_DRAG[i];
    }
    for (int i = 0; i < 4; ++i) {
        pSplit[NP + i].r = P_RADIUS[SPLIT_SRC[i]];
        pSplit[NP + i].d = P_DRAG[SPLIT_SRC[i]];
    }
    for (int i = 0; i < NS; ++i) {
        sIntact[i] = makeStick(i, S_INTACT);
        sSplit[i] = makeStick(i, S_SPLIT);
    }
}

// standing pose (ninja frame 0 markers at the 0.2 sprite scale), used when no pose is given
static const V2 DEFAULT_POSE[6] = {V2(-1.7, -4.0), V2(0.0, 1.3), V2(4.8, -0.6), V2(-6.6, 1.4), V2(7.2, 9.7), V2(-1.0, 9.7)};

void Ragdoll::activate(const V2& pos, const V2& vel, const V2& deathPos, const V2& deathForce, const V2* posePos, const V2* poseVel) {
    exploded = false;
    explosionAcc = 0;
    for (int i = 0; i < NP; ++i) {
        V2 o = posePos ? posePos[i] : DEFAULT_POSE[i];
        V2 v = poseVel ? poseVel[i] : V2();
        pIntact[i].pos = pos + o;
        pIntact[i].vel = vel + v;
    }
    shove(deathPos, deathForce);
}

// ShoveRagdoll: particles near the hit get up to 2x the force, far ones half
void Ragdoll::shove(const V2& at, const V2& force) {
    const double range = 12, base = 0.5, extra = 1.5;
    for (int i = 0; i < numParts(); ++i) {
        RagParticle& p = parts()[i];
        double dx = p.pos.x - at.x, dy = p.pos.y - at.y;
        double t = std::min(1.0, std::sqrt(dx * dx + dy * dy) / range);
        double k = base + (1 - t) * extra;
        p.vel.x += force.x * k;
        p.vel.y += force.y * k;
    }
}

// ExplodeRagdoll + InitUnexplodedParticles
void Ragdoll::explode(Sim& s) {
    if (exploded) return;
    exploded = true;
    for (int i = 0; i < NP; ++i) { pSplit[i].pos = pIntact[i].pos; pSplit[i].vel = pIntact[i].vel; }
    for (int i = 0; i < 4; ++i) {
        pSplit[NP + i].pos = pIntact[SPLIT_SRC[i]].pos;
        pSplit[NP + i].vel = pIntact[SPLIT_SRC[i]].vel;
    }
    pSplit[6].vel.x += 2;
    pSplit[7].vel.y += 4;
    pSplit[8].vel.y -= 6;
    pSplit[9].vel.x -= 8;
    for (int i = 6; i < 10; ++i)
        s.spawnFx(FX_BLOOD, pSplit[i].pos.x, pSplit[i].pos.y, s.rand01() * 8 - 4, s.rand01() * 8 - 4, 3);
}

// RagStick.Solve: keep each stick between its min and max length
void Ragdoll::solveConstraints() {
    RagParticle* P = parts();
    const RagStick* S = exploded ? sSplit : sIntact;
    for (int i = 0; i < NS; ++i) {
        const RagStick& st = S[i];
        RagParticle& a = P[st.p0];
        RagParticle& b = P[st.p1];
        double dx = b.solver.x - a.solver.x, dy = b.solver.y - a.solver.y;
        double len = std::sqrt(dx * dx + dy * dy);
        if (st.minlen <= len && len <= st.maxlen) continue;
        double target = std::max(st.minlen, std::min(st.maxlen, len));
        double diff = len - target;
        double ux = 1, uy = 0;
        if (len != 0) { ux = dx / len; uy = dy / len; }
        a.solver.x -= st.w0 * -diff * ux;
        a.solver.y -= st.w0 * -diff * uy;
        b.solver.x += st.w1 * -diff * ux;
        b.solver.y += st.w1 * -diff * uy;
    }
}

void Ragdoll::collideVsObjects(Sim& s) {
    PhysicalResult res;
    for (int i = 0; i < numParts(); ++i) {
        RagParticle& p = parts()[i];
        for (auto& e : s.ents) {
            if (!e->inGrid) continue;
            res = PhysicalResult();
            if (e->collidePhysical(s, res, p.solver, p.vel, p.pos, p.r)) respond(s, p, res.nx, res.ny, res.pen);
        }
    }
}

void Ragdoll::collideVsTiles(Sim& s) {
    V2 cp;
    for (int i = 0; i < numParts(); ++i) {
        RagParticle& p = parts()[i];
        for (int iter = 0; iter < 32; ++iter) {
            int sign = closestPointSigned(s.segs, p.solver, p.r * 4, cp);
            if (sign == 0) break;
            double dx = p.solver.x - cp.x, dy = p.solver.y - cp.y;
            double dist = std::sqrt(dx * dx + dy * dy);
            double depth = p.r - sign * dist;
            if (!(depth >= 1e-07)) break;
            if (dist == 0) return;
            respond(s, p, dx / dist, dy / dist, sign * depth);
        }
    }
}

// RespondToCollision: push out, bounce on impact, scrape tangentially; impacts bleed and thud
void Ragdoll::respond(Sim& s, RagParticle& p, double nx, double ny, double pen) {
    p.solver.x += pen * nx;
    p.solver.y += pen * ny;
    double bounce = 0, fric = 0.05, push = 0;
    double vx = p.solver.x - p.pos.x, vy = p.solver.y - p.pos.y;
    double vn = vx * nx + vy * ny;
    double vt = vx * -ny + vy * nx;
    if (vn < 0) {
        bounce = 2;
        fric = 0.15;
        push = 1;
        if (vn < -3) {
            s.spawnFx(FX_RAGBLOOD, p.solver.x, p.solver.y, -vn * nx, -vn * ny);
            double r = s.rand01();
            s.ragSfx.push_back(r < 0.33 ? snd::RAG_HARD1 : r < 0.66 ? snd::RAG_HARD2 : snd::RAG_HARD3);
        } else {
            if (0.7 < vt * vt) s.spawnFx(FX_RAGDUST, p.solver.x, p.solver.y, p.r, vt * -ny, vt * nx, vt * vt);
            if (vn < -2) s.ragSfx.push_back(s.coin() ? snd::RAG_MED1 : snd::RAG_MED2);
            else if (vn < -1.2) s.ragSfx.push_back(s.coin() ? snd::RAG_SOFT1 : snd::RAG_SOFT2);
        }
    }
    p.pos.x += push * pen * nx + bounce * vn * nx + fric * vt * -ny;
    p.pos.y += push * pen * ny + bounce * vn * ny + fric * vt * nx;
}

// PostCollision: commit the solver positions, then logical hits (mines, zappers, launchpads...)
void Ragdoll::postCollision(Sim& s) {
    for (int i = 0; i < numParts(); ++i) parts()[i].postIntegrate();
    const double extra = 0.1;
    LogicalResult lr;
    for (int i = 0; i < numParts(); ++i) {
        RagParticle& p = parts()[i];
        for (size_t k = 0; k < s.ents.size(); ++k) {
            Entity* e = s.ents[k].get();
            if (!e->inGrid) continue;
            lr = LogicalResult();
            if (!e->collideLogical(s, nullptr, lr, p.pos, p.vel, p.pos, p.r, extra)) continue;
            p.vel.x += lr.vx;
            p.vel.y += lr.vy;
            if (e->type == E_MINE) {
                if (!exploded) {
                    explosionAcc += s.rand01() * 0.6;
                    if (s.rand01() < explosionAcc) explode(s);
                }
            } else if (e->type == E_ZAP || e->type == E_CHASER || e->type == E_FLOORGUARD || e->type == E_THWOMP) {
                s.ragSfx.push_back(s.coin() ? snd::ZAP1 : snd::ZAP2);
            }
        }
    }
}

void Ragdoll::limb(int i, V2& start, double& angle, double& stretch) const {
    const RagStick& st = sticks()[i];
    const RagParticle* P = parts();
    start = P[st.p0].pos;
    double dx = P[st.p1].pos.x - start.x, dy = P[st.p1].pos.y - start.y;
    angle = std::atan2(dy, dx);
    stretch = std::max(0.0, std::min(1.0, std::sqrt(dx * dx + dy * dy) / st.maxlen));
}
