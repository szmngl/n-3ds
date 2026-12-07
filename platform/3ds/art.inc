// ---------------------------------------------------------------- N's own art (sprites baked from the SWF)
// Included by render.cpp. Animation rules follow N's EntityGraphics_* classes.
#include "gfx.h"
#include <map>

namespace {

struct Anim {
    int frame = 0, stop = 0, key = -9999, aux = 0;
    bool playing = false;
    void play(int from, int to) { frame = from; stop = to; playing = true; }
    void set(int f) { frame = f; playing = false; }
    void step() { if (playing) { if (frame < stop) ++frame; else playing = false; } }
};

struct NinjaAnim {
    int anim = -1, frame = 0;
    bool playing = false;
    int stopAt = 0;
    double leftovers = 0, orn = 0;
    int facing = 1;
};

const Sim* gAnimSim = nullptr;
int gAnimFrame = 0, gLastSimFrame = -1;
std::map<const Entity*, Anim> gAnims;
NinjaAnim gNinja;

enum { A_STAND, A_RUN, A_SKID, A_AIR, A_WALL, A_DEAD, A_WIN };

void ninjaUpdate(const Sim& s) {
    const Ninja& n = s.ninja;
    NinjaAnim& a = gNinja;
    int anim;
    double vel = 0;
    if (n.isDead()) anim = A_DEAD;
    else if (n.state == Ninja::WALLSLIDING) { anim = A_WALL; a.orn = 0; a.facing = n.wallN.x > 0 ? -1 : 1; vel = n.vel.y; }
    else if (n.inAir) {
        anim = A_AIR;
        vel = n.vel.y;
        a.orn = n.state == Ninja::JUMPING ? 0 : a.orn - 0.1 * a.orn;
    } else {
        a.orn = std::atan2(n.floorN.y, n.floorN.x) + 0.5 * M_PI;
        double t = n.vel.x * -n.floorN.y + n.vel.y * n.floorN.x;
        if (n.state == Ninja::RUNNING) { anim = A_RUN; vel = std::fabs(t); }
        else if (n.state == Ninja::SKIDDING) { anim = A_SKID; vel = t; }
        else if (n.state == Ninja::CELEBRATING) anim = A_WIN;
        else anim = A_STAND;
    }
    if (anim != A_WALL && anim != A_DEAD) {
        if (n.vel.x < -0.01) a.facing = -1;
        else if (n.vel.x > 0.01) a.facing = 1;
    }
    if (a.playing) { if (a.frame < a.stopAt) ++a.frame; else a.playing = false; }
    if (anim != a.anim) {
        a.anim = anim;
        switch (anim) {
            case A_STAND: a.frame = 0; a.playing = true; a.stopAt = 10; break;
            case A_SKID: a.frame = 11; a.playing = false; break;
            case A_WALL: a.frame = 103; a.playing = false; break;
            case A_RUN: a.frame = 12; a.playing = false; break;
            case A_WIN: a.frame = 105; a.playing = true; a.stopAt = 165; break;  // CELEBRATE_NEW1
            default: break;
        }
    }
    if (anim == A_AIR) {
        const double lo = -1 * (40.0 / 60), hi = 2.5 * (40.0 / 60);
        double t;
        if (vel < 0) t = vel < lo ? -1 : -(vel / lo);
        else t = hi < vel ? 1 : std::sqrt(vel / hi);
        a.frame = 93 + (int)std::floor(t * 9);
        a.playing = false;
    } else if (anim == A_RUN) {
        int cur = a.frame - 12;
        double adv = vel / 0.9 + a.leftovers;
        int whole = (int)std::floor(adv);
        a.leftovers = adv - whole;
        a.frame = 12 + ((cur + whole) % 72 + 72) % 72;
    }
}

int doorAngleFlip(const Door* d) { return d->vertical ? 0 : 1; }

void entityUpdate(const Entity* e) {
    Anim& a = gAnims[e];
    a.step();
    int key = 0;
    switch (e->type) {
        case E_GOLD: key = static_cast<const Gold*>(e)->collected;
            if (key != a.key) { if (key) a.play(1, 17); else a.set(0); }
            break;
        case E_MINE: key = static_cast<const Mine*>(e)->exploded; if (key != a.key) a.set(key ? 1 : 0); break;
        case E_EXIT_DOOR: key = static_cast<const ExitDoor*>(e)->open;
            if (key != a.key) { if (key) a.play(1, 16); else a.set(0); }
            break;
        case E_EXIT_SWITCH: key = !e->inGrid; if (key != a.key) a.set(key ? 1 : 0); break;
        case E_DOOR_REGULAR: case E_DOOR_LOCKED: case E_DOOR_TRAP: {
            const Door* d = static_cast<const Door*>(e);
            key = d->open;
            if (key != a.key) {
                bool first = a.key == -9999;
                if (d->kind == E_DOOR_REGULAR) { if (first) a.set(key ? 8 : 17); else if (key) a.play(1, 8); else a.play(9, 17); }
                else if (d->kind == E_DOOR_LOCKED) { if (first || !key) a.set(key ? 10 : 0); else a.play(1, 10); }
                else { if (first || key) a.set(key ? 0 : 10); else a.play(1, 10); }
            }
            break;
        }
        case E_LAUNCHPAD: key = static_cast<const Launchpad*>(e)->fireCount;
            if (key != a.key) { if (a.key != -9999) a.play(1, 18); else a.set(0); }
            break;
        case E_LASER: {
            key = static_cast<const LaserDrone*>(e)->fstate;
            if (key != a.key) {
                if (key == ShooterDrone::PREFIRING) a.play(1, 13);
                else if (key == ShooterDrone::FIRING) a.set(14);
                else if (key == ShooterDrone::POSTFIRING) a.play(15, 25);
                else a.set(0);
            }
            break;
        }
        case E_CHAINGUN: {
            key = static_cast<const ChaingunDrone*>(e)->fstate;
            if (key != a.key) {
                if (key == ShooterDrone::PREFIRING) a.play(1, 2);
                else if (key == ShooterDrone::FIRING) a.set(3);
                else if (key == ShooterDrone::POSTFIRING) a.play(5, 6);
                else a.set(0);
            }
            if (key == ShooterDrone::FIRING && static_cast<const ChaingunDrone*>(e)->shotThisTick) a.play(3, 4);
            break;
        }
        case E_TURRET: {
            const Turret* t = static_cast<const Turret*>(e);
            key = t->tstate * 2 + (t->drawTimer == 10 ? 1 : 0);
            if (key != a.key) {
                if (t->drawTimer == 10) a.play(8, 9);
                else if (t->tstate == Turret::PREFIRE) a.play(1, 7);
                else if (t->tstate == Turret::POSTFIRE) { if (!a.playing) a.play(10, 16); }
                else if (t->tstate == Turret::IDLE) a.set(0);
            }
            break;
        }
        case E_ROCKET: {
            const RocketLauncher* r = static_cast<const RocketLauncher*>(e);
            key = r->rstate;
            if (key != a.key) {
                if (key == RocketLauncher::HOMING) a.play(1, 4);
                else if (a.key == RocketLauncher::HOMING) a.play(5, 7);
                else if (!a.playing) a.set(0);
            }
            a.aux = (a.aux + 1) % 13;  // rocket body animation
            break;
        }
        default: break;
    }
    a.key = key;
}

const char* symbolFor(int type) {
    switch (type) {
        case E_GOLD: return "asset_gfx_gold";
        case E_MINE: return "asset_gfx_mine";
        case E_EXIT_DOOR: return "asset_gfx_exitdoor";
        case E_EXIT_SWITCH: return "asset_gfx_exitswitch";
        case E_DOOR_REGULAR: return "asset_gfx_door_regular";
        case E_DOOR_LOCKED: return "asset_gfx_door_locked";
        case E_DOOR_TRAP: return "asset_gfx_door_trap";
        case E_ONEWAY: return "asset_gfx_oneway";
        case E_LAUNCHPAD: return "asset_gfx_launchpad";
        case E_BOUNCEBLOCK: return "asset_gfx_bounceblock";
        case E_THWOMP: return "asset_gfx_thwomp";
        case E_FLOORGUARD: return "asset_gfx_floorguard";
        case E_ZAP: return "asset_gfx_drone_zap";
        case E_CHASER: return "asset_gfx_drone_chaser";
        case E_LASER: return "asset_gfx_drone_laser";
        case E_CHAINGUN: return "asset_gfx_drone_chaingun";
        case E_TURRET: return "asset_gfx_turret";
        case E_ROCKET: return "asset_gfx_rocket_base";
        default: return nullptr;
    }
}

[[maybe_unused]] void artTiles(const Sim& s, const View& v) {
    const int W = tiles::W, H = tiles::H;
    float vw = 400 / v.zoom, vh = 240 / v.zoom;
    int cx0 = std::max(0, (int)(v.camX / 24) - 1), cy0 = std::max(0, (int)(v.camY / 24) - 1);
    int cx1 = std::min(W - 1, (int)((v.camX + vw) / 24) + 1), cy1 = std::min(H - 1, (int)((v.camY + vh) / 24) + 1);
    for (int y = cy0; y <= cy1; ++y)
        for (int x = cx0; x <= cx1; ++x) {
            int t = s.world[y * W + x];
            if (t == tiles::EMPTY || t >= tiles::NUM) continue;
            const gfx::Sprite* sp = gfx::get("asset_gfx_tiles", t, 1);
            gfx::draw(sp, v.sx(x * 24.0 + 12), v.sy(y * 24.0 + 12), v.zoom);
        }
}

void artEntities(const Sim& s, const View& v, bool overview) {
    for (auto& up : s.ents) {
        const Entity* e = up.get();
        const char* sym = symbolFor(e->type);
        if (!sym) continue;
        auto it = gAnims.find(e);
        int frame = (&s == gAnimSim && it != gAnims.end()) ? it->second.frame : -1;
        if (frame < 0) {  // not animated yet (e.g. menu preview): resting frame
            frame = 0;
            if (e->type == E_DOOR_REGULAR) frame = static_cast<const Door*>(e)->open ? 8 : 17;
            if (e->type == E_DOOR_TRAP) frame = static_cast<const Door*>(e)->open ? 0 : 10;
        }
        float angle = 0;
        double x = e->pos.x, y = e->pos.y;
        switch (e->type) {
            case E_ONEWAY: { const Oneway* o = static_cast<const Oneway*>(e); angle = (float)std::atan2(o->n.y, o->n.x); break; }
            case E_LAUNCHPAD: { const Launchpad* l = static_cast<const Launchpad*>(e); angle = (float)std::atan2(l->n.y, l->n.x); break; }
            case E_THWOMP: { const Thwomp* t = static_cast<const Thwomp*>(e); angle = t->horizontal ? (t->falldir > 0 ? 0 : (float)M_PI) : (t->falldir > 0 ? (float)M_PI / 2 : -(float)M_PI / 2); break; }
            case E_DOOR_REGULAR: case E_DOOR_LOCKED: case E_DOOR_TRAP: {
                const Door* d = static_cast<const Door*>(e);
                if (d->kind != E_DOOR_REGULAR && d->inGrid) {  // the switch
                    const char* sw = d->kind == E_DOOR_LOCKED ? "asset_gfx_door_locked_switch" : "asset_gfx_door_trap_switch";
                    int swf = d->kind == E_DOOR_LOCKED ? 0 : 0;
                    gfx::draw(gfx::get(sw, swf, 1), v.sx(d->pos.x), v.sy(d->pos.y), v.zoom);
                } else if (d->kind != E_DOOR_REGULAR) {
                    const char* sw = d->kind == E_DOOR_LOCKED ? "asset_gfx_door_locked_switch" : "asset_gfx_door_trap_switch";
                    gfx::draw(gfx::get(sw, 1, 1), v.sx(d->pos.x), v.sy(d->pos.y), v.zoom);
                }
                x = d->doorPos.x; y = d->doorPos.y;
                angle = doorAngleFlip(d) ? (float)M_PI / 2 : 0;
                break;
            }
            case E_FLOORGUARD: {
                const FloorGuard* f = static_cast<const FloorGuard*>(e);
                frame = f->state ? 1 + (gAnimFrame / 4) % 2 : 0;
                break;
            }
            case E_CHASER: frame = static_cast<const ChaserDrone*>(e)->chasing ? 1 + (gAnimFrame / 4) % 2 : 0; break;
            case E_TURRET: {
                const Turret* t = static_cast<const Turret*>(e);
                if (t->tstate != Turret::IDLE && !overview) {
                    int cf = t->tstate == Turret::PREFIRE ? 3 : t->tstate == Turret::POSTFIRE ? 4 : std::min(2, t->aimRegion);
                    gfx::draw(gfx::get("asset_gfx_turret_crosshair", cf, 1), v.sx(t->aim.x), v.sy(t->aim.y), v.zoom);
                }
                if (t->drawTimer > 0) C2D_DrawLine(v.sx(t->pos.x), v.sy(t->pos.y), C2D_Color32(255, 255, 255, 220), v.sx(t->hit.x),
                                                   v.sy(t->hit.y), C2D_Color32(255, 255, 255, 220), 1.5f, 0.5f);
                break;
            }
            case E_LASER: {
                const LaserDrone* l = static_cast<const LaserDrone*>(e);
                if (l->fstate == ShooterDrone::PREFIRING)
                    C2D_DrawLine(v.sx(l->pos.x), v.sy(l->pos.y), C2D_Color32(0xcb, 0x77, 0x79, 255), v.sx(l->hit.x), v.sy(l->hit.y), C2D_Color32(0xcb, 0x77, 0x79, 255), 1, 0.5f);
                if (l->fstate == ShooterDrone::FIRING)
                    C2D_DrawLine(v.sx(l->pos.x), v.sy(l->pos.y), C2D_Color32(255, 60, 60, 255), v.sx(l->hit.x), v.sy(l->hit.y), C2D_Color32(255, 230, 230, 255), 3 * v.zoom + 1, 0.5f);
                break;
            }
            case E_CHAINGUN: {
                const ChaingunDrone* c = static_cast<const ChaingunDrone*>(e);
                if (c->shotThisTick) C2D_DrawLine(v.sx(c->pos.x), v.sy(c->pos.y), C2D_Color32(255, 240, 160, 255), v.sx(c->hit.x), v.sy(c->hit.y), C2D_Color32(255, 240, 160, 120), 1.5f, 0.5f);
                break;
            }
            case E_ROCKET: {
                const RocketLauncher* r = static_cast<const RocketLauncher*>(e);
                if (r->rstate == RocketLauncher::HOMING) {
                    int rf = it != gAnims.end() ? it->second.aux : 0;
                    gfx::draw(gfx::get("asset_gfx_rocket", rf, 1), v.sx(r->rocketPos.x), v.sy(r->rocketPos.y), v.zoom,
                              (float)std::atan2(r->rocketDir.y, r->rocketDir.x));
                }
                break;
            }
            default: break;
        }
        if (e->type == E_GOLD && static_cast<const Gold*>(e)->collected && (it == gAnims.end() || !it->second.playing)) continue;
        gfx::draw(gfx::get(sym, frame, 1), v.sx(x), v.sy(y), v.zoom, angle);
        // drone eyes
        if (e->type == E_ZAP || e->type == E_CHASER || e->type == E_LASER || e->type == E_CHAINGUN) {
            const Drone* d = static_cast<const Drone*>(e);
            const char* eye = e->type == E_CHAINGUN ? "asset_gfx_drone_chaingun_eye" : "asset_gfx_drone_eye";
            gfx::draw(gfx::get(eye, 0, 1), v.sx(x), v.sy(y), v.zoom, (float)d->gfxorn);
        }
    }
}

// EntityGraphics_Ninja ANIM_DEAD: one limb sprite per ragdoll stick, its frame picked by the
// stick's stretch (frame 100 = fully extended), mirrored like the ninja was facing
const char* const RAG_SYM[5] = {"asset_gfx_ragdoll_body", "asset_gfx_ragdoll_arm", "asset_gfx_ragdoll_arm",
                                "asset_gfx_ragdoll_leg", "asset_gfx_ragdoll_leg"};
const int RAG_FLIP[5] = {-1, 1, 1, -1, -1};

void artRagdoll(const Ragdoll& r, const View& v, int facing) {
    for (int i = 0; i < Ragdoll::NS; ++i) {
        V2 a;
        double ang, stretch;
        r.limb(i, a, ang, stretch);
        int f = std::min(100, (int)std::floor(100 * stretch));
        gfx::drawAffine(gfx::get(RAG_SYM[i], f, 0.4f), v.sx(a.x), v.sy(a.y), v.zoom * 0.5f, 1, (float)(RAG_FLIP[i] * facing), (float)ang);
    }
}

void artNinja(const Sim& s, const View& v, V2 p) {
    if (s.ninja.state == Ninja::DEAD) { artRagdoll(s.ninja.rag, v, &s == gAnimSim ? gNinja.facing : 1); return; }
    if (s.ninja.state == Ninja::DISABLED) return;
    bool live = &s == gAnimSim;
    int frame = live ? gNinja.frame : 0;
    float orn = live ? (float)gNinja.orn : 0;
    bool flip = live ? gNinja.facing < 0 : false;
    const gfx::Sprite* sp = gfx::get("asset_gfx_ninja", frame, 0.4f);
    gfx::draw(sp, v.sx(p.x), v.sy(p.y), v.zoom * 0.5f, orn, flip);
}


// ---------------------------------------------------------------- ninja pose (NINJA_GetCurrentPose)
// The ninja's timeline carries marker clips (shoulder, pelvis, handR/L, footR/L); the ragdoll
// starts from where they are in the current frame, moving as they moved since the last frame.
const char* const POSE_MARKER[6] = {"shoulder", "pelvis", "handR", "handL", "footR", "footL"};
struct PoseFrame { bool ok = false; V2 p[6]; };
std::map<int, PoseFrame> gPoseCache;
int gPrevPoseFrame = -1, gPrevFacing = 1;
double gPrevOrn = 0;

const PoseFrame& poseFrame(int frame) {
    auto it = gPoseCache.find(frame);
    if (it != gPoseCache.end()) return it->second;
    PoseFrame& pf = gPoseCache[frame];
    pf.ok = true;
    for (int i = 0; i < 6; ++i) {
        float x, y;
        if (!gfx::marker("asset_gfx_ninja", frame, POSE_MARKER[i], x, y)) { pf.ok = false; break; }
        pf.p[i] = V2(x * 0.2, y * 0.2);  // scaling_factor
    }
    return pf;
}

V2 posePoint(const PoseFrame& pf, int i, int facing, double orn) {
    double x = pf.p[i].x * facing, y = pf.p[i].y, c = std::cos(orn), sn = std::sin(orn);
    return V2(x * c - y * sn, x * sn + y * c);
}

void updatePose(Sim& s) {
    Ninja& n = s.ninja;
    if (n.isDead() || n.state == Ninja::DISABLED || !gfx::available()) return;
    const PoseFrame& cur = poseFrame(gNinja.frame);
    if (!cur.ok) { n.hasPose = false; return; }
    const PoseFrame* prev = gPrevPoseFrame >= 0 ? &poseFrame(gPrevPoseFrame) : nullptr;
    if (prev && !prev->ok) prev = nullptr;
    for (int i = 0; i < 6; ++i) {
        n.posePos[i] = posePoint(cur, i, gNinja.facing, gNinja.orn);
        n.poseVel[i] = prev ? n.posePos[i] - posePoint(*prev, i, gPrevFacing, gPrevOrn) : V2();
    }
    n.hasPose = true;
    gPrevPoseFrame = gNinja.frame;
    gPrevFacing = gNinja.facing;
    gPrevOrn = gNinja.orn;
}

// ---------------------------------------------------------------- particles (ParticleManager_Classic)
enum {
    PT_SKIDDUST, PT_JUMPDUST, PT_BLOODSPURT, PT_RAGDUST, PT_CHAINBULLET, PT_CHAINDEBRIS, PT_CHAINFLASH, PT_LASERSPARK,
    PT_LASERCHARGE, PT_ZAP, PT_ZAPV, PT_TURRETBULLET, PT_TURRETDEBRIS, PT_FIREBURST, PT_FIREBALL, PT_ROCKETSMOKE, PT_NUM
};
struct FxType { const char* sym[3]; int n; bool back; };
const FxType FX_TYPES[PT_NUM] = {
    {{"asset_gfx_fx_dust0", "asset_gfx_fx_dust1"}, 2, true},
    {{"asset_gfx_fx_dust0", "asset_gfx_fx_dust1"}, 2, false},
    {{"asset_gfx_fx_blood0", "asset_gfx_fx_blood1"}, 2, false},
    {{"asset_gfx_fx_dust0", "asset_gfx_fx_dust1"}, 2, true},
    {{"asset_gfx_fx_chain_bullet"}, 1, false},
    {{"asset_gfx_fx_chain_debris0", "asset_gfx_fx_chain_debris1", "asset_gfx_fx_chain_debris2"}, 3, false},
    {{"asset_gfx_fx_chain_flash0", "asset_gfx_fx_chain_flash1"}, 2, false},
    {{"asset_gfx_fx_laser_spark0", "asset_gfx_fx_laser_spark1", "asset_gfx_fx_laser_spark2"}, 3, false},
    {{"asset_gfx_fx_laser_charge0", "asset_gfx_fx_laser_charge1", "asset_gfx_fx_laser_charge2"}, 3, false},
    {{"asset_gfx_fx_zap0", "asset_gfx_fx_zap1", "asset_gfx_fx_zap2"}, 3, false},
    {{"asset_gfx_fx_zapv0", "asset_gfx_fx_zapv1", "asset_gfx_fx_zapv2"}, 3, false},
    {{"asset_gfx_fx_turret_bullet"}, 1, false},
    {{"asset_gfx_fx_turret_debris0"}, 1, false},
    {{"asset_gfx_fx_fireburst0", "asset_gfx_fx_fireburst1"}, 2, false},
    {{"asset_gfx_fx_fireball0", "asset_gfx_fx_fireball1", "asset_gfx_fx_fireball2"}, 3, false},
    {{"asset_gfx_fx_rocket_smoke0", "asset_gfx_fx_rocket_smoke1", "asset_gfx_fx_rocket_smoke2"}, 3, false},
};
const int MAX_PARTICLES = 100;      // per layer, for the _Limit spawns
const double MAX_PARTICLE_SCALE = 64;
const float FX_BAKE = 0.5f;

struct Particle {
    const char* sym = nullptr;
    int frame = 0, last = 0;
    bool back = false, line = false;
    float x = 0, y = 0, sx = 1, sy = 1, rot = 0;  // Flash x, y, scaleX, scaleY, rotation (degrees)
    float x1 = 0, y1 = 0;                          // turret bullet end point
};
std::vector<Particle> gFx;
int gFxCount[2] = {0, 0};
unsigned gFxRng = 12345;

double rnd() { gFxRng = gFxRng * 1103515245u + 12345u; return ((gFxRng >> 8) & 0xFFFF) / 65536.0; }

Particle* spawnParticle(int type) {
    if (gFx.size() >= 400) return nullptr;
    const FxType& t = FX_TYPES[type];
    Particle p;
    p.sym = t.sym[t.n > 1 ? (int)(rnd() * t.n) % t.n : 0];
    int n = gfx::frames(p.sym);
    if (n <= 0) return nullptr;
    p.last = n - 1;
    p.back = t.back;
    gFx.push_back(p);
    ++gFxCount[p.back ? 0 : 1];
    return &gFx.back();
}
Particle* spawnRandom(int type, double chance) { return rnd() <= chance ? spawnParticle(type) : nullptr; }
Particle* spawnLimit(int type) { return gFxCount[FX_TYPES[type].back ? 0 : 1] < MAX_PARTICLES ? spawnParticle(type) : nullptr; }
double clampScale(double v) { return std::min(MAX_PARTICLE_SCALE, std::max(-MAX_PARTICLE_SCALE, v)); }
double rsign() { return rnd() * 2 - 1; }

// The Spawn_* rules of ParticleManager_Classic; arguments as recorded by the sim (sim.h FxKind)
void spawnFx(const FxEvent& e) {
    const double* a = e.a;
    Particle* p;
    switch (e.kind) {
        case FX_FLOORDUST:
            if (!(p = spawnRandom(PT_SKIDDUST, 0.2))) break;
            p->x = a[0] - a[3] * a[2]; p->y = a[1] - a[4] * a[2];
            p->rot = a[5] - a[6] * 8 + (rnd() * 10 - 5);
            p->sx = std::min(64.0, a[6] * std::min(MAX_PARTICLE_SCALE, 10 + a[7] * 10) / 100);
            p->sy = 0.1f;
            break;
        case FX_WALLDUST:
            if (!(p = spawnRandom(PT_SKIDDUST, 0.3))) break;
            p->x = a[0] - a[3] * a[2];
            p->y = a[1] - a[4] * a[2] - (rnd() * a[2] * 2 - a[2]);
            p->rot = 90 - a[3] * 8 + (rnd() * 10 - 5);
            p->sx = std::min(MAX_PARTICLE_SCALE, 10 + a[5] * 20) / 100;
            p->sy = 0.1f;
            break;
        case FX_JUMPDUST: {
            double side = 1;
            for (int i = 0; i <= 4; ++i) {
                if (!(p = spawnParticle(PT_JUMPDUST))) break;
                p->x = a[0]; p->y = a[1];
                p->rot = a[2] - side * 20 + (rnd() * 20 - 10);
                p->sx = side * (10 + rnd() * 8) / 100;
                p->sy = (10 + rnd() * 5) / 100;
                side = -side;
            }
            break;
        }
        case FX_LANDDUST: {
            double side = 1;
            for (int i = 0; i <= 4; ++i) {
                if (!(p = spawnParticle(PT_JUMPDUST))) break;
                p->x = a[0]; p->y = a[1];
                p->rot = a[2] - side * 40 + (rnd() * 20 - 10);
                p->sx = side * (5 + rnd() * 5 + a[3]) / 100;
                p->sy = (15 + a[3] * 2) / 100;
                side = -side;
            }
            break;
        }
        case FX_BLOOD:
            for (int i = 0; i <= (int)a[4]; ++i) {
                if (!(p = spawnLimit(PT_BLOODSPURT))) continue;
                p->x = a[0] - (rnd() * 8 - 4); p->y = a[1] - (rnd() * 8 - 4);
                p->sx = clampScale(a[2] * (6 + rnd() * 3) - (rnd() * 60 - 30)) / 100;
                p->sy = clampScale(a[3] * (6 + rnd() * 3) - (rnd() * 60 - 30)) / 100;
            }
            break;
        case FX_RAGBLOOD:
            if (!(p = spawnLimit(PT_BLOODSPURT))) break;
            p->x = a[0] - (rnd() * 8 - 4); p->y = a[1] - (rnd() * 8 - 4);
            p->sx = clampScale(a[2] * (6 + rnd() * 3) - (rnd() * 40 - 20)) / 100;
            p->sy = clampScale(a[3] * (6 + rnd() * 3) - (rnd() * 40 - 20)) / 100;
            break;
        case FX_RAGDUST: {
            if (!(p = spawnRandom(PT_RAGDUST, 0.2))) break;
            double tx = a[3] / a[5], ty = a[4] / a[5];
            p->x = a[0] - tx * a[2]; p->y = a[1] - ty * a[2];
            p->rot = std::atan2(ty, tx) / M_PI * 180 + (rnd() * 20 - 10);
            p->sx = std::min(MAX_PARTICLE_SCALE, 20 + 2 * a[5]) / 100;
            p->sy = 0.1f;
            break;
        }
        case FX_ROCKETSMOKE:
            if (!(p = spawnRandom(PT_ROCKETSMOKE, 0.2))) break;
            p->x = a[0]; p->y = a[1];
            p->rot = a[2] + 10 * rsign();
            p->sx = (20 + rnd() * 20) / 100;
            p->sy = (20 + rnd() * 20) / 100;
            break;
        case FX_EXPLOSION: {
            double r7 = rnd(), r8 = rnd(), r9 = rnd(), r10 = rnd(), r11 = rnd();
            Particle* b = spawnParticle(PT_FIREBURST);
            if (b) { b->x = a[0]; b->y = a[1]; b->sx = (15 + r7 * 15) / 100; b->sy = (15 + r8 * 15) / 100; }
            const double sxs[4] = {20 + r9 * 20, 20 + r9 * 20, 20 + r10 * 30, 20 + r10 * 30};
            const double sys[4] = {20 + r11 * 20, 20 + r7 * 10, 20 + r7 * 10, 20 + r11 * 20};
            const double rots[4] = {360 * r7, 360 * r8, 360 * r11, 360 * r9};
            for (int i = 0; i < 4; ++i) {
                if (!(p = spawnParticle(PT_FIREBALL))) break;
                p->x = a[0]; p->y = a[1];
                p->sx = sxs[i] / 100; p->sy = sys[i] / 100; p->rot = rots[i];
            }
            break;
        }
        case FX_TURRETBULLET: {
            // the bullet art is a hairline diagonal that Flash stretches with scaleX/Y; drawn as a line here
            Particle l;
            l.sym = FX_TYPES[PT_TURRETBULLET].sym[0];
            l.last = std::max(0, gfx::frames(l.sym) - 1);
            l.line = true;
            l.x = a[0]; l.y = a[1]; l.x1 = a[2]; l.y1 = a[3];
            gFx.push_back(l);
            ++gFxCount[1];
            double ang = std::atan2(a[1] - a[3], a[0] - a[2]) / M_PI * 180;
            Particle* d1 = spawnParticle(PT_TURRETDEBRIS);
            Particle* d2 = spawnParticle(PT_TURRETDEBRIS);
            if (d1) { d1->x = a[2]; d1->y = a[3]; d1->sx = (40 + rnd() * 20) / 100; d1->sy = (20 + rnd() * 40) / 100; d1->rot = ang + (5 + rnd() * 15); }
            if (d2) { d2->x = a[2]; d2->y = a[3]; d2->sy = (40 + rnd() * 20) / 100; d2->sx = (20 + rnd() * 40) / 100; d2->rot = ang - (5 + rnd() * 15); }
            break;
        }
        case FX_LASERCHARGE:
            if (!(p = spawnParticle(PT_LASERCHARGE))) break;
            p->x = a[0]; p->y = a[1];
            p->sx = (20 + rnd() * 20) / 100;
            p->sy = (10 + rnd() * 20) / 100;
            p->rot = rnd() * 360;
            break;
        case FX_ZAP:
            for (int i = 0; i <= 4; ++i) {
                if (!(p = spawnLimit(PT_ZAP))) continue;
                p->x = a[0]; p->y = a[1];
                p->sx = (30 + rnd() * 30) / 100;
                p->sy = (30 + rnd() * 20) / 100;
                p->rot = a[2] + 20 * rsign();
            }
            break;
        case FX_ZAPTHWOMPH:
            for (int i = 0; i <= 4; ++i) {
                if (!(p = spawnLimit(PT_ZAP))) continue;
                p->x = a[0] + a[2];
                p->y = a[1] - a[3] + a[3] * rnd();
                p->sx = (4 * a[2] + 20 * rsign()) / 100;
                p->sy = (60 + 60 * rnd()) / 100;
            }
            break;
        case FX_ZAPTHWOMPV:
            for (int i = 0; i <= 4; ++i) {
                if (!(p = spawnLimit(PT_ZAPV))) continue;
                p->y = a[1] + a[3];
                p->x = a[0] - a[2] + a[2] * rnd();
                p->sy = (4 * a[3] + 20 * rsign()) / 100;
                p->sx = (60 + 60 * rnd()) / 100;
            }
            break;
        case FX_CHAINBULLET: {
            double r3 = rsign(), r4 = rsign(), r5 = rsign();
            double dx = a[2] - a[0], dy = a[3] - a[1];
            double len = std::sqrt(dx * dx + dy * dy), ang = std::atan2(dy, dx) / M_PI * 180;
            Particle* fl = spawnParticle(PT_CHAINFLASH);
            if (fl) { fl->x = a[0]; fl->y = a[1]; fl->sx = (30 + r3 * 10) / 100; fl->sy = (20 + r4 * 20) / 100; fl->rot = ang; }
            Particle* bu = spawnParticle(PT_CHAINBULLET);
            if (bu) { bu->x = a[0]; bu->y = a[1]; bu->sx = len / 100; bu->sy = 1; bu->rot = ang; }
            Particle* d1 = spawnParticle(PT_CHAINDEBRIS);
            Particle* d2 = spawnParticle(PT_CHAINDEBRIS);
            if (d1) { d1->x = a[2]; d1->y = a[3]; d1->sx = (30 + 15 * r4) / 100; d1->sy = 1; d1->rot = ang - 180 + 15 * r3; }
            if (d2) { d2->x = a[2]; d2->y = a[3]; d2->sx = (30 + 15 * r5) / 100; d2->sy = 1; d2->rot = ang - 180 + 15 * r4; }
            break;
        }
        default: break;
    }
}

void drawParticle(const Particle& p, const View& v) {
    if (p.line) {
        float k = 1 - p.frame / (float)(p.last + 1);
        u32 c = C2D_Color32(90, 90, 100, (u8)(200 * k));
        C2D_DrawLine(v.sx(p.x), v.sy(p.y), c, v.sx(p.x1), v.sy(p.y1), c, std::max(1.0f, v.zoom), 0.5f);
        return;
    }
    gfx::drawAffine(gfx::get(p.sym, p.frame, FX_BAKE), v.sx(p.x), v.sy(p.y), v.zoom / FX_BAKE, p.sx, p.sy, p.rot * (float)(M_PI / 180));
}
}  // namespace

namespace render {
void fxClear() { gFx.clear(); gFxCount[0] = gFxCount[1] = 0; }

void fxTick(Sim& s) {
    // each particle plays its timeline once at the movie's rate (one frame per sim tick)
    size_t w = 0;
    for (size_t i = 0; i < gFx.size(); ++i) {
        Particle& p = gFx[i];
        if (++p.frame > p.last) { --gFxCount[p.back ? 0 : 1]; continue; }
        gFx[w++] = p;
    }
    gFx.resize(w);
    if (gfx::available())
        for (const FxEvent& e : s.fx) spawnFx(e);
    s.fx.clear();
}

void drawFx(const View& v, bool back) {
    if (!gfx::available()) return;
    for (const Particle& p : gFx)
        if (p.back == back) drawParticle(p, v);
}

void animate(Sim& s) {
    if (&s != gAnimSim || s.frame < gLastSimFrame) {  // new level (a new Sim can reuse the old address)
        gAnims.clear();
        gNinja = NinjaAnim();
        gAnimSim = &s;
        gPrevPoseFrame = -1;
    }
    gLastSimFrame = s.frame;
    ++gAnimFrame;
    for (auto& up : s.ents) entityUpdate(up.get());
    ninjaUpdate(s);
    updatePose(s);
}
}
