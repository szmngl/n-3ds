// NDSP playback of the sounds decoded from the user's copy of N.
#pragma once
#include "../../src/nv2data.h"

namespace audio {
bool init(const NV2Data& data);  // false when the DSP isn't available (no dspfirm.cdc): game runs silent
void play(int id, float volume = 1.0f);
void playRag(int id);  // ragdoll impact channel (restarts)
void loop(int slot, int id, bool on);  // slot 0 = skid, 1 = wallslide
void stopAll();
void exit();
}
