# N for 3DS

An unofficial, fan-made Nintendo 3DS port of **N v2.0**, the free ninja platformer by
[Metanet Software](https://www.metanetsoftware.com). Runs on every 3DS/2DS model (old and New).

The graphics are N's own vector art, rendered on the 3DS at startup from your copy of the game.
The physics, enemies and level format were re-implemented in C++ from how N v2.0 behaves,
so the ninja moves with N's own constants (40 ticks per second, same acceleration, drag,
friction, jump and fall-damage values).

**This repository contains no part of N.** The game reads the levels and sounds from your own
copy of `Nv2-PC.exe` at startup.

## Install

1. Download `n3ds.3dsx` from the [latest build](../../releases/tag/latest) and copy it to `/3ds/` on your SD card.
2. Get N v2.0 for PC (free from Metanet Software) and copy `Nv2-PC.exe` to `/3ds/n3ds/Nv2-PC.exe`.
3. Start **N** from the Homebrew Launcher.

Sound needs the DSP firmware dump (`/3ds/dspfirm.cdc`); without it the game runs silently.

## Controls

| Button | Action |
| --- | --- |
| D-pad / Circle Pad | run |
| A / B / X / Y / Up | jump (hold for a higher jump) |
| L / R | zoom the top screen out / in |
| SELECT | suicide (restart the level, N's "K") |
| START | pause (resume, restart level, quit episode) |

Menu: D-pad or touch to pick an episode, A to play, L/R to jump four rows, START to exit.

Top screen follows the ninja, the bottom screen shows the whole level.
Like the original, each episode is 5 levels on one 90 second timer; each gold piece adds 2 seconds.

## What's in

- Ninja: running, skidding, jumping, wall-sliding and wall-jumping, fall damage, crushing
- All 34 tile shapes (slopes and curved tiles)
- Gold, mines, exit door and switch, regular/locked/trap doors, one-way platforms, launchpads,
  bounce blocks, thwumps, floorguards, zap drones, chaser drones, laser drones, chaingun drones,
  rocket launchers and gauss turrets
- All 600 levels of N v2.0, best times saved to `/3ds/n3ds/save.txt`
- N's own art, animations and sounds, its particle effects (dust, blood, explosions, zaps,
  bullets, rocket smoke) and its verlet ragdoll, which breaks apart in explosions

Not yet: replays, the level editor.

## Building

Push to `main` and GitHub Actions builds `n3ds.3dsx` with devkitPro's `devkitarm` image and publishes it as the
`latest` release. Locally, with devkitPro installed: `make`.

Host tools (any C++11 compiler) for testing the simulation without a 3DS:

```
g++ -O2 -o fuzz tools/fuzz.cpp src/*.cpp            # random-input stress test on all levels
g++ -O2 -o ragtest tools/ragtest.cpp src/*.cpp      # ragdoll stress test on all levels
g++ -O2 -o nsim tools/nsim_test.cpp src/*.cpp       # scripted run with PPM frame dumps
g++ -O2 -o swf_test tools/swf_test.cpp src/*.cpp   # render N graphics to PPM
./fuzz Nv2-PC.exe
./nsim Nv2-PC.exe 0 "N10 R60 RJ20" frames/
```

## Legal

N, its levels, sounds and name belong to Metanet Software Inc. This project is not affiliated with or endorsed by
Metanet. It ships no Metanet code or data; you need your own copy of N v2.0. The port's own source code is under the MIT
license (see `LICENSE`). `third_party/minimp3.h` is public domain (CC0).
