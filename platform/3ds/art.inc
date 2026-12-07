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

void artNinja(const Sim& s, const View& v, V2 p, const Ragdoll& rag) {
    if (rag.active) {
        u32 c = C2D_Color32(0, 0, 0, 255);
        float th = std::max(1.0f, 1.3f * v.zoom);
        for (auto& pt : rag.parts) {
            V2 a = pt.a(), b = pt.b();
            if (&pt == &rag.parts[0]) C2D_DrawCircleSolid(v.sx(pt.c.x), v.sy(pt.c.y), 0.5f, 2.2f * v.zoom, c);
            else C2D_DrawLine(v.sx(a.x), v.sy(a.y), c, v.sx(b.x), v.sy(b.y), c, th, 0.5f);
        }
        return;
    }
    if (s.ninja.state == Ninja::DISABLED) return;
    bool live = &s == gAnimSim;
    int frame = live ? gNinja.frame : 0;
    float orn = live ? (float)gNinja.orn : 0;
    bool flip = live ? gNinja.facing < 0 : false;
    const gfx::Sprite* sp = gfx::get("asset_gfx_ninja", frame, 0.4f);
    gfx::draw(sp, v.sx(p.x), v.sy(p.y), v.zoom * 0.5f, orn, flip);
}

}  // namespace

namespace render {
void animate(const Sim& s) {
    if (&s != gAnimSim || s.frame < gLastSimFrame) {  // new level (a new Sim can reuse the old address)
        gAnims.clear();
        gNinja = NinjaAnim();
        gAnimSim = &s;
    }
    gLastSimFrame = s.frame;
    ++gAnimFrame;
    for (auto& up : s.ents) entityUpdate(up.get());
    ninjaUpdate(s);
}
}
