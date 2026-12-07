// N simulation: port of Metanet's simulation.* classes (N v2.0). 40 ticks per second.
#pragma once
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "nmath.h"
#include "ragdoll.h"
#include "segments.h"
#include "tiles.h"

struct Input { bool left = false, right = false, jump = false; };

class Sim;

struct LogicalResult { double vx = 0, vy = 0; };
struct PhysicalResult { double pen = 0, nx = 0, ny = 0; bool hard = false; };

enum EType {
    E_PLAYER = 0, E_MINE, E_GOLD, E_DOOR_REGULAR, E_DOOR_LOCKED, E_SWITCH_LOCKED, E_DOOR_TRAP, E_SWITCH_TRAP,
    E_ONEWAY, E_EXIT_DOOR, E_EXIT_SWITCH, E_CHAINGUN, E_LASER, E_ZAP, E_CHASER, E_FLOORGUARD, E_LAUNCHPAD,
    E_BOUNCEBLOCK, E_ROCKET, E_TURRET, E_THWOMP
};

// enemy types (sim_globals.ENEMYTYPE_*), used as death causes
enum Killer { K_SUICIDE = 0, K_FALL, K_CRUSH, K_TIME, K_ZAP, K_CHAINGUN, K_LASER, K_TURRET, K_ROCKET, K_FLOORGUARD, K_THWOMP, K_MINE };

struct Ninja;

// Particle effects (audiovisual.ParticleManager_Classic.Spawn_*), recorded by the simulation
// and turned into sprites by the platform layer. Arguments follow the original calls.
enum FxKind {
    FX_FLOORDUST,    // x, y, r, nx, ny, angleDeg, dir, speed
    FX_WALLDUST,     // x, y, r, nx, ny, speed
    FX_JUMPDUST,     // x, y, angleDeg
    FX_LANDDUST,     // x, y, angleDeg, speed
    FX_BLOOD,        // x, y, fx, fy, count
    FX_RAGBLOOD,     // x, y, fx, fy
    FX_RAGDUST,      // x, y, r, tx, ty, speed2
    FX_ROCKETSMOKE,  // x, y, angleDeg
    FX_EXPLOSION,    // x, y
    FX_TURRETBULLET, // x, y, hitx, hity
    FX_LASERCHARGE,  // x, y
    FX_ZAP,          // x, y, angleDeg
    FX_ZAPTHWOMPH,   // x, y, dx, h
    FX_ZAPTHWOMPV,   // x, y, w, dy
    FX_CHAINBULLET,  // x, y, hitx, hity
};
struct FxEvent { int kind; double a[8]; };

struct Entity {
    int type = 0;
    bool inGrid = true;  // objGrid membership: only listed entities collide
    V2 pos;
    virtual ~Entity() {}
    virtual void move(Sim&) {}
    virtual void think(Sim&) {}
    virtual bool collidePhysical(Sim&, PhysicalResult&, const V2& /*pos*/, const V2& /*vel*/, const V2& /*oldpos*/, double /*r*/) { return false; }
    // `player` is null when a ragdoll part is testing.
    virtual bool collideLogical(Sim&, Ninja* /*player*/, LogicalResult&, const V2& /*pos*/, const V2& /*vel*/, const V2& /*oldpos*/, double /*r*/, double /*extra*/) { return false; }
    virtual bool isThwomp() const { return false; }
};

struct Ninja {
    enum State { STANDING = 0, RUNNING, SKIDDING, JUMPING, FALLING, WALLSLIDING, DEAD, AWAITINGDEATH, CELEBRATING, DISABLED };
    V2 pos, vel, oldpos, oldv;
    double r = 10;
    double maxspeedAir, maxspeedGround, groundAccel, airAccel, normGrav, jumpGrav;
    double normDrag, winDrag, wallFriction, skidFriction, standFriction;
    double g, d, maxJumpTime, terminalVel, jumpAmt = 1, jumpYBias = 2, impulseScale = 1, crushThreshold = 0.05;
    int state = DISABLED, facingDir = 1, jumptimer = 0;
    bool wasJdown = false, wasInAir = false, inAir = false, nearWall = false;
    V2 wallN, floorN = V2(0, -1);
    int fcount = 1;
    V2 fvec, crushVec;
    double crushDist = 0;
    bool crushFlag = false;
    int deathType = K_TIME;
    V2 deathPos, deathForce;
    // events for audio/graphics this tick
    bool evJump = false, evLand = false;
    Ragdoll rag;  // active while DEAD
    // current animation pose (shoulder, pelvis, hands, feet) relative to pos, set by the
    // graphics layer each frame; the ragdoll starts from it (NINJA_GetCurrentPose)
    bool hasPose = false;
    V2 posePos[6], poseVel[6];

    explicit Ninja(double x = 0, double y = 0);
    bool isDead() const { return state == DEAD || state == AWAITINGDEATH; }
    void integrate();
    void preCollision();
    void collideVsObjects(Sim& s);
    void collideVsTiles(Sim& s);
    void postCollision(Sim& s);
    void think(Sim& s, const Input& in);
    void respond(double nx, double ny, double pen, bool hard, bool crush);
    bool kill(int killer, double px, double py, double fx, double fy);
    bool win();
    void launch(double vx, double vy);

  private:
    void exitState();
    void doJump(double x, double y);
    void setState(int s) { exitState(); state = s; }
};

struct LevelData {
    std::string name;
    uint8_t tiles[31 * 23];
    struct Obj { int etype; std::vector<int> p; };  // p = raw unsigned bytes (x,y in 6px units, dir, move)
    std::vector<Obj> objs;
};

bool parseLevel(const uint8_t* data, size_t len, LevelData& out);

class Sim {
  public:
    explicit Sim(const LevelData& lv);
    void tick(const Input& in);

    uint8_t world[tiles::W * tiles::H];
    SegGrid segs;
    std::vector<std::unique_ptr<Entity>> ents;
    Ninja ninja;
    int frame = 0;
    bool won = false;
    int goldThisTick = 0, goldTotal = 0, goldCollected = 0;
    std::vector<int> sfx;  // sound ids (nv2data.h snd::*) triggered since the app last cleared it
    void playSfx(int id) { sfx.push_back(id); }
    std::vector<FxEvent> fx;  // particle effects triggered since the app last cleared it
    void spawnFx(int kind, double a0 = 0, double a1 = 0, double a2 = 0, double a3 = 0, double a4 = 0, double a5 = 0,
                 double a6 = 0, double a7 = 0) {
        if (fx.size() < 256) fx.push_back(FxEvent{kind, {a0, a1, a2, a3, a4, a5, a6, a7}});
    }
    std::vector<int> ragSfx;  // ragdoll impact sounds (one clip in N: the newest restarts it)
    unsigned rng = 1;      // deterministic randomness for sound variants
    bool coin() { rng = rng * 1103515245u + 12345u; return (rng >> 16) & 1; }
    double rand01() { rng = rng * 1103515245u + 12345u; return ((rng >> 8) & 0xFFFF) / 65536.0; }

    // events used by entities
    bool goldHit(Ninja* p);
    void exitHit(Ninja* p) { won = true; if (p) p->win(); }
    void killPlayer(Ninja* p, int killer, double px, double py, double fx, double fy);
    void launchpadHit(Ninja* p, double vx, double vy);
    void suicide() { killPlayer(&ninja, K_SUICIDE, ninja.pos.x, ninja.pos.y, 0, 0); }
    void timeUp() { killPlayer(&ninja, K_TIME, ninja.pos.x, ninja.pos.y, 0, 0); }

    // tile occupancy helpers for enemies
    bool solidTileAt(double x, double y) const;

    // --- Grid_Edges: 12px half-cell grid of edge states used by enemy AI ---
    enum { EDGE_EMPTY = 0, EDGE_PARTIAL = 1, EDGE_SOLID = 2 };
    static const int EW = tiles::W * 2, EH = tiles::H * 2;
    uint8_t edgeX[EW * EH], edgeY[EW * EH];   // X: edge right of half-cell, Y: edge below half-cell
    int8_t doorX[EW * EH], doorY[EW * EH];
    static int gc(double v) { return (int)std::floor(v / 12); }
    int eidx(int x, int y) const;
    int edgeIndex(int x, int y, int ox, int oy) const;  // GetIndexFromGridspaceAndOffset
    bool isEmpty(int x, int y, int ox, int oy) const;
    bool isSolid(int x, int y, int ox, int oy) const;
    bool isSolidIgnoreDoors(int x, int y, int ox, int oy) const;
    bool isEmptyColumn(int col, int y0, int y1, int dir) const;
    bool isEmptyRow(int row, int x0, int x1, int dir) const;
    bool scanHorizontal(int y0, int y1, int x0, int x1) const;
    bool scanHorizontalDirected(int y0, int y1, int x0, int x1, int dir) const;
    bool scanVertical(int x0, int x1, int y0, int y1) const;
    bool scanVerticalDirected(int x0, int x1, int y0, int y1, int dir) const;
    int sweepHorizontal(int y0, int y1, int x, int dir) const;
    int sweepVertical(int x0, int x1, int y, int dir) const;
    static double edgeWorld(int g, int dir) { return (g + (dir > 0 ? dir : 0)) * 12.0; }

    // --- Grid_Segment raycasts ---
    double raycastDistance(double px, double py, double dx, double dy, V2& hit) const;  // -1 if nothing
    bool raycastVsPlayer(const V2& from, const V2& target, double tr) const;
    int tryToAcquireTarget(const V2& from) const;  // entity_helpers.TryToAquireTarget: 0 or -1
};

bool overlapCircleSegment(const V2& c, double r, const V2& a, const V2& b, double len);
