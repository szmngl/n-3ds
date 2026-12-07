// Enemy ports: drones (zap, chaser, laser, chaingun), floorguard, thwomp, rocket launcher, turret.
#pragma once
#include "sim.h"

struct Drone : Entity {
    double r = 9, speed, stepSize = 24, gfxorn = 0;
    V2 nextGoal;
    int facing, moveType;
    Drone(int t, double x, double y, double spd, int dir, int mt);
    void move(Sim& s) override;
    void moveForward(Sim& s);
    virtual bool chooseNextDirAndGoal(Sim& s);
    bool testDir(Sim& s, int dir, V2& goal);
};

struct ZapDrone : Drone {
    ZapDrone(int t, double x, double y, int dir, int mt, double spd = 12.0 / 14 * 2) : Drone(t, x, y, spd, dir, mt) {}
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) override;
};

struct ChaserDrone : ZapDrone {
    bool chasing = false; double speedRegular, speedChasing; int oldChaseDir = -1;
    ChaserDrone(double x, double y, int dir, int mt) : ZapDrone(E_CHASER, x, y, dir, mt) { speedRegular = speed; speedChasing = speed * 2; }
    bool chooseNextDirAndGoal(Sim& s) override;
};

struct ShooterDrone : Drone {
    enum { IDLE, PREFIRING, FIRING, POSTFIRING };
    int fstate = IDLE, timer = 0, target = -1, prefire, postfire;
    ShooterDrone(int t, double x, double y, double spd, int dir, int mt, int pre, int post) : Drone(t, x, y, spd, dir, mt), prefire(pre), postfire(post) {}
    void move(Sim& s) override { if (fstate == IDLE) Drone::move(s); }
    void think(Sim& s) override;
    virtual void startPrefiring(Sim&, const V2&) {}
    virtual void updatePrefiring(Sim&, const V2&) {}
    virtual void startFiring(Sim&, const V2&, const V2&) {}
    virtual bool updateFiring(Sim&) { return true; }
    void beginPrefire(Sim& s, int t, const V2& p) { timer = 0; fstate = PREFIRING; target = t; startPrefiring(s, p); }
};

struct LaserDrone : ShooterDrone {
    int duration = 80, ltimer = 0; V2 dir, hit;
    LaserDrone(double x, double y, int d, int mt) : ShooterDrone(E_LASER, x, y, 12.0 / 14 * 0.5, d, mt, 30, 40) {}
    void startPrefiring(Sim& s, const V2& p) override;
    void updatePrefiring(Sim& s, const V2&) override;
    void startFiring(Sim& s, const V2&, const V2&) override;
    bool updateFiring(Sim& s) override;
};

struct ChaingunDrone : ShooterDrone {
    int rate = 6, count = 0, ctimer = 0; V2 dir, sweep, hit; bool shotThisTick = false;
    ChaingunDrone(double x, double y, int d, int mt) : ShooterDrone(E_CHAINGUN, x, y, 12.0 / 14 * 0.75, d, mt, 35, 60) {}
    void updatePrefiring(Sim& s, const V2& p) override;
    void startFiring(Sim& s, const V2& p, const V2& v) override;
    bool updateFiring(Sim& s) override;
};

struct FloorGuard : Entity {
    double r = 6, speed = 12.0 * 3 / 7, margin = 0; int state = 0;
    FloorGuard(double x, double y) { type = E_FLOORGUARD; pos = V2(x, y); }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) override;
    void think(Sim& s) override;
    void move(Sim& s) override;
};

struct Thwomp : Entity {
    V2 anchor, n; double r = 9, fallspeed = 12.0 * 5 / 14, raisespeed = 12.0 / 7; int state = 0, falldir; bool horizontal;
    Thwomp(double x, double y, int fd, bool h) : falldir(fd), horizontal(h) { type = E_THWOMP; pos = anchor = V2(x, y); }
    bool isThwomp() const override { return true; }
    bool collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr) override;
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) override;
    void think(Sim& s) override;
    void move(Sim& s) override;
};

struct RocketLauncher : Entity {
    enum { IDLE, PREFIRE, HOMING };
    double maxspeed = 12.0 * 2 / 7, accelStart = 0.1, accelRate = 1.1, turnRate = 0.1;
    int prefireDelay = 10, rstate = IDLE, shotTimer = 0, target = -1;
    V2 rocketPos, rocketDir = V2(1, 0), rocketVel, oldPos; double rocketSpeed = 0, rocketAccel = 0.1;
    RocketLauncher(double x, double y) { type = E_ROCKET; pos = rocketPos = V2(x, y); inGrid = false; }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& pp, const V2&, const V2&, double pr, double) override;
    void think(Sim& s) override;
    void explode(Sim& s) { inGrid = false; rstate = IDLE; target = -1; s.spawnFx(FX_EXPLOSION, rocketPos.x, rocketPos.y); }
};

struct Turret : Entity {
    enum { IDLE, TARGETTING, PREFIRE, POSTFIRE };
    int tstate = IDLE, target = -1, aimRegion = 0, fireTime = 60, prefireDelay = 10, postfireDelay = 10, drawTimer = 0;
    double shotTimer = 0; V2 aim, hit;
    Turret(double x, double y) { type = E_TURRET; pos = aim = V2(x, y); inGrid = false; }
    void think(Sim& s) override;
    void updateAim(const V2& tp, const V2& tv);
};
