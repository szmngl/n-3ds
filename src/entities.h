// Ports of simulation.entities.* (N v2.0).
#pragma once
#include "sim.h"

struct Gold : Entity {
    double r = 6; bool collected = false;
    Gold(double x, double y) { type = E_GOLD; pos = V2(x, y); }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& ppos, const V2&, const V2&, double pr, double) override;
};

struct Mine : Entity {
    double r = 4; bool exploded = false;
    Mine(double x, double y) { type = E_MINE; pos = V2(x, y); }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& ppos, const V2&, const V2&, double pr, double) override;
};

struct ExitDoor : Entity {
    double r = 12; bool open = false;
    ExitDoor(double x, double y) { type = E_EXIT_DOOR; pos = V2(x, y); inGrid = false; }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& ppos, const V2&, const V2&, double pr, double) override;
};

struct ExitSwitch : Entity {
    double r = 6; ExitDoor* door;
    ExitSwitch(double x, double y, ExitDoor* d) : door(d) { type = E_EXIT_SWITCH; pos = V2(x, y); }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& ppos, const V2&, const V2&, double pr, double) override;
};

// Entity_Door_Base + Regular / Locked / Trap. pos = trigger position (door itself for regular doors).
struct Door : Entity {
    int kind;            // E_DOOR_REGULAR / E_DOOR_LOCKED / E_DOOR_TRAP
    double triggerR;
    int segIndex;        // index in Sim::segs
    V2 doorPos; bool vertical;  // for drawing
    bool open;
    int closeTimer = 0;
    int edges[2]; bool edgesX;  // Grid_Edges door counters
    Door(Sim& s, int kind, double dx, double dy, int dir, double tx, double ty);
    void setOpen(Sim& s, bool o);
    bool collideLogical(Sim& s, Ninja* p, LogicalResult&, const V2& ppos, const V2&, const V2&, double pr, double) override;
    void think(Sim& s) override;
};

struct Oneway : Entity {
    V2 n; double r = 12;
    Oneway(double x, double y, double nx, double ny) { type = E_ONEWAY; pos = V2(x, y); n = V2(nx, ny); }
    double penetration(const V2& p, const V2& v, const V2& oldp, double pr, double extra) const;
    bool collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr) override;
    bool collideLogical(Sim&, Ninja* pl, LogicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr, double extra) override;
};

struct Launchpad : Entity {
    V2 n; double r = 6, strength = 12.0 * 3 / 7; bool fired = false; int fireCount = 0;
    Launchpad(double x, double y, double nx, double ny) { type = E_LAUNCHPAD; pos = V2(x, y); n = V2(nx, ny); }
    bool collideLogical(Sim& s, Ninja* p, LogicalResult& res, const V2& ppos, const V2&, const V2&, double pr, double) override;
};

struct BounceBlock : Entity {
    V2 vel, anchor, n; double r = 0.8 * 12, stiff = 0.05, damp = 0.99, mass = 0.2; bool sleeping = true;
    BounceBlock(double x, double y) { type = E_BOUNCEBLOCK; pos = anchor = V2(x, y); }
    bool collidePhysical(Sim&, PhysicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr) override;
    bool collideLogical(Sim&, Ninja* pl, LogicalResult& res, const V2& p, const V2& v, const V2& oldp, double pr, double extra) override;
    void think(Sim&) override;
    void move(Sim&) override;
};

// Entities not ported yet: kept so they can be drawn, but inert.
struct Placeholder : Entity {
    int dir = 0, mode = 0;
    Placeholder(int t, double x, double y, int d, int m) { type = t; pos = V2(x, y); dir = d; mode = m; inGrid = false; }
};

double penetrationSquareVsPoint(const V2& c, double hw, const V2& p, V2& n);
V2 dirToVec(int dir);
