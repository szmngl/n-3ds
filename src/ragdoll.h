// Port of simulation.ninja.Ragdoll / RagParticle / RagStick (N v2.0): the dead ninja's
// verlet ragdoll. Six particles (shoulder, pelvis, hands, feet) joined by five sticks
// (body, arms, legs); an explosion splits it into separate limbs.
#pragma once
#include "nmath.h"

class Sim;

struct RagParticle {
    V2 pos, vel, solver;
    double r = 2, d = 0.99;
    void preIntegrate(double g) {
        vel = vel * d;
        vel.y += g;
        solver = pos + vel;
    }
    void postIntegrate() { vel = solver - pos; pos = solver; }
};

struct RagStick {
    int p0 = 0, p1 = 0;
    double w0 = 0.5, w1 = 0.5, minlen = 0, maxlen = 1;
};

struct Ragdoll {
    enum { NP = 6, NS = 5, SHOULDER = 0, PELVIS, HAND_R, HAND_L, FOOT_R, FOOT_L };
    enum { BODY = 0, ARM_R, ARM_L, LEG_R, LEG_L };
    bool exploded = false;
    double explosionAcc = 0;
    RagParticle pIntact[NP], pSplit[NP + 4];
    RagStick sIntact[NS], sSplit[NS];

    Ragdoll();
    RagParticle* parts() { return exploded ? pSplit : pIntact; }
    const RagParticle* parts() const { return exploded ? pSplit : pIntact; }
    int numParts() const { return exploded ? NP + 4 : NP; }
    const RagStick* sticks() const { return exploded ? sSplit : sIntact; }

    // pose: particle offsets from the ninja centre and their velocities (from the ninja's animation)
    void activate(const V2& pos, const V2& vel, const V2& deathPos, const V2& deathForce, const V2* posePos, const V2* poseVel);
    void shove(const V2& at, const V2& force);
    void explode(Sim& s);
    void integrate(double g) { for (int i = 0; i < numParts(); ++i) parts()[i].preIntegrate(g); }
    void solveConstraints();
    void collideVsObjects(Sim& s);
    void collideVsTiles(Sim& s);
    void postCollision(Sim& s);

    // GFX_UpdateState: for limb sprite i, its start point, angle (radians) and stretch 0..1
    void limb(int i, V2& start, double& angle, double& stretch) const;

  private:
    void respond(Sim& s, RagParticle& p, double nx, double ny, double pen);
};
